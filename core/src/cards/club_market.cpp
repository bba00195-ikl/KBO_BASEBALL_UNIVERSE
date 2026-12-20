#include "kbu/cards/club_market.hpp"

#include "kbu/cards/club_reward.hpp"
#include "kbu/cards/packs.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace kbu::cards {

namespace {

std::uint64_t Mix(std::uint64_t x)
{
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27U)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31U);
}

std::uint64_t Fnv(std::string_view s)
{
    std::uint64_t h = 1469598103934665603ULL;
    for (const char c : s) {
        h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
    }
    return h;
}

// 0~1 사이 고른 수: 구단 시드·카드·날짜·쓰임새로 정해진다
double Unit(std::uint64_t seed, std::uint64_t card, int day, std::uint64_t salt)
{
    const std::uint64_t h = Mix(seed ^ Mix(card ^ Mix(static_cast<std::uint64_t>(day) * 0x2545F4914F6CDD1DULL ^ salt)));
    return static_cast<double>(h >> 11U) * (1.0 / 9007199254740992.0);
}

// 등급별 OVR 구간 (tools/datapack/build_cards.py 의 TIERS)
constexpr std::array<std::pair<int, int>, 6> kBands = {{{40, 54}, {55, 64}, {65, 74}, {75, 84}, {85, 94}, {95, 99}}};
constexpr std::array<PriceRange, 6> kRanges = {{{5, 200}, {25, 1000}, {100, 3000}, {500, 15000}, {3000, 60000}, {10000, 250000}}};
// 주문장 한 줄의 장수 (드문 등급일수록 적게 나온다)
constexpr std::array<int, 6> kDepth = {12, 9, 6, 4, 2, 1};

// 값 단위 (RoundPrice 와 같은 구간)
std::int64_t Step(std::int64_t price)
{
    return price < 100 ? 1 : price < 1000 ? 5 : price < 10000 ? 25 : 100;
}

std::int64_t Clamp(const Card& card, double value)
{
    const PriceRange r = RangeOf(card.tier);
    return std::clamp(RoundPrice(static_cast<std::int64_t>(std::llround(value))), r.low, r.high);
}

// 0일부터 day 날까지 마감값 (반올림 전)
std::vector<double> Path(const Card& card, std::uint64_t seed, int day)
{
    const PriceRange r = RangeOf(card.tier);
    const double base = static_cast<double>(BaseValue(card));
    const std::uint64_t id = Fnv(card.id);
    std::vector<double> out;
    out.reserve(static_cast<std::size_t>(std::max(day, 0)) + 1);
    double p = base * (0.92 + 0.16 * Unit(seed, id, 0, 1));
    out.push_back(p);
    for (int d = 1; d <= day; ++d) {
        // 기준값으로 돌아오려는 힘 + 그날의 사고팔기 + 가끔 큰 소식
        double change = 0.12 * (base - p) / p + 0.05 * (2.0 * Unit(seed, id, d, 2) - 1.0);
        if (Unit(seed, id, d, 3) < 0.03) {
            change += Unit(seed, id, d, 4) < 0.5 ? -0.10 : 0.10;
        }
        change = std::clamp(change, -kDayLimit + 0.005, kDayLimit - 0.005);
        p = std::clamp(p * (1.0 + change), static_cast<double>(r.low), static_cast<double>(r.high));
        out.push_back(p);
    }
    return out;
}

MarketDay MakeDay(const Card& card, std::uint64_t seed, int day, double before, double close)
{
    const std::uint64_t id = Fnv(card.id);
    MarketDay m;
    m.day = day;
    m.close = Clamp(card, close);
    m.low = Clamp(card, std::min(before, close) * (1.0 - 0.02 * Unit(seed, id, day, 5)));
    m.high = Clamp(card, std::max(before, close) * (1.0 + 0.02 * Unit(seed, id, day, 6)));
    return m;
}

bool InList(const auto& list, std::string_view id)
{
    return std::find(list.begin(), list.end(), id) != list.end();
}

void Keep(Club& club, MarketDeal deal)
{
    club.deals.push_back(std::move(deal));
    if (club.deals.size() > kKeepDeals) {
        club.deals.erase(club.deals.begin(), club.deals.begin() + static_cast<std::ptrdiff_t>(club.deals.size() - kKeepDeals));
    }
}

void Take(Club& club, std::string_view cardId, int count)
{
    const auto it = club.owned.find(cardId);
    it->second -= count;
    if (it->second <= 0) {
        club.owned.erase(it);
    }
}

} // namespace

PriceRange RangeOf(Tier tier)
{
    return kRanges[static_cast<std::size_t>(tier)];
}

bool Tradable(const Card& card)
{
    return card.sellable;
}

std::int64_t BaseValue(const Card& card)
{
    const auto t = static_cast<std::size_t>(card.tier);
    const PriceRange r = kRanges[t];
    const auto [lo, hi] = kBands[t];
    const double where = std::clamp(static_cast<double>(card.ovr - lo) / static_cast<double>(std::max(hi - lo, 1)), 0.0, 1.0);
    double value = static_cast<double>(r.low) * std::pow(static_cast<double>(r.high) / static_cast<double>(r.low), 0.08 + 0.5 * where);
    // 쓸모 있는 카드에 수요가 몰린다: 포수·유격수·선발 투수
    const bool starter = card.primaryPosition == "P" && card.stamina >= kStarterStamina;
    if (card.primaryPosition == "C" || card.primaryPosition == "SS" || starter) {
        value *= 1.15;
    }
    return Clamp(card, value);
}

std::int64_t RoundPrice(std::int64_t price)
{
    const std::int64_t step = Step(price);
    return std::max<std::int64_t>((price + step / 2) / step * step, 1);
}

std::int64_t AfterFee(std::int64_t price)
{
    return price - static_cast<std::int64_t>(std::ceil(static_cast<double>(price) * kSellFee));
}

std::vector<MarketDay> History(const Card& card, std::uint64_t seed, int day, int n)
{
    const std::vector<double> path = Path(card, seed, day);
    std::vector<MarketDay> out;
    for (int d = std::max(day - n + 1, 0); d <= day; ++d) {
        out.push_back(MakeDay(card, seed, d, path[static_cast<std::size_t>(std::max(d - 1, 0))], path[static_cast<std::size_t>(d)]));
    }
    return out;
}

MarketDay DayOf(const Card& card, std::uint64_t seed, int day)
{
    return History(card, seed, day, 1).back();
}

std::int64_t OrderBook::RecentAverage() const
{
    if (recent.empty()) {
        return 0;
    }
    std::int64_t sum = 0;
    for (const std::int64_t v : recent) {
        sum += v;
    }
    return RoundPrice(sum / static_cast<std::int64_t>(recent.size()));
}

OrderBook BookOf(const Card& card, std::uint64_t seed, int day)
{
    const std::vector<double> path = Path(card, seed, day);
    const double close = path.back();
    const std::uint64_t id = Fnv(card.id);
    const int depth = kDepth[static_cast<std::size_t>(card.tier)];
    OrderBook book;
    for (int i = 0; i < 5; ++i) {
        const auto k = static_cast<std::uint64_t>(i);
        std::int64_t sell = Clamp(card, close * (1.02 + 0.02 * i + 0.005 * Unit(seed, id, day, 10 + k)));
        std::int64_t buy = Clamp(card, close * (0.96 - 0.02 * i - 0.005 * Unit(seed, id, day, 20 + k)));
        // 반올림으로 줄이 겹치면 한 단위씩 벌린다 (범위 끝에서는 겹친 줄을 뺀다)
        if (!book.sells.empty() && sell <= book.sells.back().first) {
            sell = book.sells.back().first + Step(book.sells.back().first);
        }
        if (!book.buys.empty() && buy >= book.buys.back().first) {
            buy = book.buys.back().first - Step(book.buys.back().first - 1);
        }
        const PriceRange r = RangeOf(card.tier);
        if (sell <= r.high && (book.sells.empty() || sell > book.sells.back().first)) {
            book.sells.emplace_back(sell, 1 + static_cast<int>(Unit(seed, id, day, 30 + k) * depth));
        }
        if (buy >= r.low && (book.buys.empty() || buy < book.buys.back().first) && (book.sells.empty() || buy < book.sells.front().first)) {
            book.buys.emplace_back(buy, 1 + static_cast<int>(Unit(seed, id, day, 40 + k) * depth));
        }
    }
    for (int i = 0; i < 10; ++i) {
        book.recent.push_back(Clamp(card, close * (1.0 + 0.03 * (2.0 * Unit(seed, id, day, 50 + static_cast<std::uint64_t>(i)) - 1.0))));
    }
    return book;
}

bool LastInLineup(const Club& club, std::string_view cardId)
{
    const Lineup& l = club.lineup;
    const bool used = InList(l.order, cardId) || InList(l.bench, cardId) || InList(l.rotation, cardId) || InList(l.bullpen, cardId);
    const auto it = club.owned.find(cardId);
    return used && (it == club.owned.end() || it->second <= 1);
}

Status BuyNow(const Catalog& catalog, Club& club, std::string_view cardId)
{
    const Card* card = catalog.Find(cardId);
    if (card == nullptr || !Tradable(*card)) {
        return MakeError(ErrorCode::RuleViolation, "시장에서 살 수 없는 카드: " + std::string(cardId));
    }
    const std::int64_t price = BookOf(*card, club.seed, club.marketDay).BestSell();
    if (price <= 0) {
        return MakeError(ErrorCode::RuleViolation, "팔려는 주문이 없음");
    }
    if (club.coins < price) {
        return MakeError(ErrorCode::RuleViolation, "코인이 모자람");
    }
    club.coins -= price;
    ++club.owned[card->id];
    Keep(club, {card->id, true, price, club.marketDay});
    return Status::Success();
}

Status SellNow(const Catalog& catalog, Club& club, std::string_view cardId)
{
    const Card* card = catalog.Find(cardId);
    if (card == nullptr || !Tradable(*card)) {
        return MakeError(ErrorCode::RuleViolation, "보상 카드는 팔 수 없음");
    }
    if (club.owned.find(cardId) == club.owned.end()) {
        return MakeError(ErrorCode::InvalidArgument, "가진 카드가 아님");
    }
    if (LastInLineup(club, cardId)) {
        return MakeError(ErrorCode::RuleViolation, "편성에 든 카드는 마지막 한 장을 팔 수 없음");
    }
    const std::int64_t price = BookOf(*card, club.seed, club.marketDay).BestBuy();
    if (price <= 0) {
        return MakeError(ErrorCode::RuleViolation, "사려는 주문이 없음");
    }
    Take(club, cardId, 1);
    club.coins += AfterFee(price);
    Keep(club, {card->id, false, AfterFee(price), club.marketDay});
    return Status::Success();
}

Status PlaceOrder(const Catalog& catalog, Club& club, std::string_view cardId, bool buy, std::int64_t price)
{
    const Card* card = catalog.Find(cardId);
    if (card == nullptr || !Tradable(*card)) {
        return MakeError(ErrorCode::RuleViolation, "시장에서 사고팔 수 없는 카드");
    }
    const PriceRange r = RangeOf(card->tier);
    if (price < r.low || price > r.high) {
        return MakeError(ErrorCode::RuleViolation, "등급 값 범위를 벗어남");
    }
    if (static_cast<int>(club.orders.size()) >= kMaxOrders) {
        return MakeError(ErrorCode::RuleViolation, "주문은 한 번에 20개까지");
    }
    for (const MarketOrder& o : club.orders) {
        if (o.card == card->id && o.buy == buy) {
            return MakeError(ErrorCode::RuleViolation, "이 카드에 같은 주문이 이미 있음");
        }
    }
    if (buy) {
        if (club.coins < price) {
            return MakeError(ErrorCode::RuleViolation, "코인이 모자람");
        }
        club.coins -= price;
    } else {
        if (club.owned.find(cardId) == club.owned.end()) {
            return MakeError(ErrorCode::InvalidArgument, "가진 카드가 아님");
        }
        if (LastInLineup(club, cardId)) {
            return MakeError(ErrorCode::RuleViolation, "편성에 든 카드는 마지막 한 장을 팔 수 없음");
        }
        Take(club, cardId, 1);
    }
    club.orders.push_back({card->id, buy, price, club.marketDay});
    return Status::Success();
}

Status CancelOrder(Club& club, std::size_t index)
{
    if (index >= club.orders.size()) {
        return MakeError(ErrorCode::InvalidArgument, "없는 주문");
    }
    const MarketOrder o = club.orders[index];
    if (o.buy) {
        club.coins += o.price;
    } else {
        ++club.owned[o.card];
    }
    club.orders.erase(club.orders.begin() + static_cast<std::ptrdiff_t>(index));
    return Status::Success();
}

std::vector<MarketDeal> AdvanceMarket(const Catalog& catalog, Club& club)
{
    ++club.marketDay;
    std::vector<MarketDeal> done;
    std::vector<MarketOrder> left;
    for (const MarketOrder& o : club.orders) {
        const Card* card = catalog.Find(o.card);
        if (card == nullptr) {
            continue;
        }
        const MarketDay day = DayOf(*card, club.seed, club.marketDay);
        if (o.buy && o.price >= day.low) {
            ++club.owned[o.card];
            done.push_back({o.card, true, o.price, club.marketDay});
        } else if (!o.buy && o.price <= day.high) {
            club.coins += AfterFee(o.price);
            done.push_back({o.card, false, AfterFee(o.price), club.marketDay});
        } else {
            left.push_back(o);
        }
    }
    club.orders = std::move(left);
    for (const MarketDeal& d : done) {
        Keep(club, d);
    }
    return done;
}

int ExchangeValue(Tier tier)
{
    switch (tier) {
    case Tier::Base: return 10;
    case Tier::Normal: return 25;
    case Tier::Special: return 100;
    case Tier::Rare: return 400;
    default: return 0;
    }
}

Status ExchangeCards(const Catalog& catalog, Club& club, std::string_view cardId, int count)
{
    const Card* card = catalog.Find(cardId);
    const auto have = club.owned.find(cardId);
    if (card == nullptr || have == club.owned.end() || count <= 0 || have->second < count) {
        return MakeError(ErrorCode::InvalidArgument, "넣을 카드가 모자람");
    }
    if (ExchangeValue(card->tier) == 0) {
        return MakeError(ErrorCode::RuleViolation, "에픽·레전더리는 교환소에 넣을 수 없음");
    }
    if (!card->sellable) {
        return MakeError(ErrorCode::RuleViolation, "보상 카드는 교환소에 넣을 수 없음");
    }
    const Lineup& l = club.lineup;
    const bool used = InList(l.order, cardId) || InList(l.bench, cardId) || InList(l.rotation, cardId) || InList(l.bullpen, cardId);
    if (used && have->second - count < 1) {
        return MakeError(ErrorCode::RuleViolation, "편성에 든 카드는 마지막 한 장을 넣을 수 없음");
    }
    Take(club, cardId, count);
    club.exchangePoints += ExchangeValue(card->tier) * count;
    return Status::Success();
}

std::vector<ExchangeOffer> ExchangeOffers(const Season& season)
{
    // 초기안: 노말 팩 150, 스페셜 팩 600, 레어 팩 2,000, 교환 카드 3,000 (한 번만)
    std::vector<ExchangeOffer> out;
    for (const auto& [pack, cost] : std::array<std::pair<const char*, int>, 3>{{{"tier_normal", 150}, {"tier_special", 600}, {"tier_rare", 2000}}}) {
        const PackKind* kind = FindPack(pack);
        out.push_back({std::string("pack:") + pack, kind != nullptr ? kind->nameKo : pack, pack, "", cost});
    }
    for (const std::string& id : season.exchange) {
        out.push_back({"card:" + id, "", "", id, 3000});
    }
    return out;
}

bool OfferTaken(const Club& club, const ExchangeOffer& offer)
{
    if (offer.card.empty()) {
        return false;
    }
    const auto it = club.progress.find("got:xch:" + offer.card);
    return it != club.progress.end() && it->second > 0;
}

Status TakeOffer(const Catalog& catalog, Club& club, const ExchangeOffer& offer)
{
    if (OfferTaken(club, offer)) {
        return MakeError(ErrorCode::RuleViolation, "이미 받은 교환 카드");
    }
    if (club.exchangePoints < offer.cost) {
        return MakeError(ErrorCode::RuleViolation, "교환 점수가 모자람");
    }
    if (!offer.card.empty()) {
        if (catalog.Find(offer.card) == nullptr) {
            return MakeError(ErrorCode::InvalidArgument, "없는 카드: " + offer.card);
        }
        ++club.owned[offer.card];
        club.progress["got:xch:" + offer.card] = 1;
    } else if (FindPack(offer.pack) != nullptr) {
        ++club.packs[offer.pack];
    } else {
        return MakeError(ErrorCode::InvalidArgument, "없는 팩: " + offer.pack);
    }
    club.exchangePoints -= offer.cost;
    return Status::Success();
}

} // namespace kbu::cards
