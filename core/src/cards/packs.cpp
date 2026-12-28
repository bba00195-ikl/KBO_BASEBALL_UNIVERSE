#include "kbu/cards/packs.hpp"

#include "kbu/cards/club_market.hpp"
#include "kbu/random/rng.hpp"

#include <algorithm>

namespace kbu::cards {
namespace {

int TierIndex(Tier t) { return static_cast<int>(t); }

PackKind Kind(std::string id, std::string nameKo, std::string note, int cards, std::optional<Tier> guarantee, std::int64_t price, bool inShop)
{
    PackKind k;
    k.id = std::move(id);
    k.nameKo = std::move(nameKo);
    k.note = std::move(note);
    k.cards = cards;
    k.guarantee = guarantee;
    k.price = price;
    k.inShop = inShop;
    return k;
}

// 보통 장을 뽑는 곳: 라이브 카드 (시리즈 카드는 시리즈 팩·Chase 에서만)
bool InBasePool(const Card& c) { return c.series == "live27"; }

} // namespace

const std::vector<PackKind>& PackKinds()
{
    static const std::vector<PackKind> kinds = [] {
        std::vector<PackKind> v;
        // 출시일 상점 (docs/31 §5.2 "처음엔 적게 연다")
        v.push_back(Kind("normal", "일반 팩", "카드 3장 · 기본 확률", 3, std::nullopt, 1500, true));
        v.back().legendOdds = kLegendOdds;
        PackKind forty = Kind("normal40", "일반 팩 40", "선수 카드 40장 · Chase 팩 1개 덤", 40, std::nullopt, 50000, true);
        forty.bonus = "chase1";
        forty.legendOdds = kLegendOdds;
        v.push_back(forty);
        // 헤드라이너: 한 장짜리 특집 대신 레전드 시리즈 39장이 보장 칸에서 5% (2026-12-25 사용자 결정)
        auto Headliner = [](std::string id, std::string nameKo, bool inShop) {
            PackKind k = Kind(std::move(id), std::move(nameKo), "카드 3장 · 레어 이상 1장 보장", 3, Tier::Rare, 9000, inShop);
            k.legendOdds = kLegendOdds;
            k.legendGuardOdds = kLegendGuardOdds;
            return k;
        };
        v.push_back(Headliner("headliner01", "헤드라이너 팩 01", true));
        // 시즌 중 시리즈 팩 (2026-12-28): 보장 칸에서 낮은 확률로 그 시리즈 카드, 아니면 레어 이상
        auto Moment = [](std::string series, std::string nameKo, std::string note, double odds, std::int64_t price) {
            PackKind k = Kind("series_" + series, std::move(nameKo), std::move(note), 3, Tier::Rare, price, true);
            k.guaranteeSeries = std::move(series);
            k.seriesOdds = odds;
            return k;
        };
        v.push_back(Moment("weekly27", "주간 명장면 팩", "카드 3장 · 레어 이상 1장 보장", 0.08, 10000));
        v.push_back(Moment("spotlight27", "스포트라이트 팩 3월", "카드 3장 · 레어 이상 1장 보장", 0.05, 12000));
        // 보상으로만 받는 팩
        v.push_back(Kind("tier_normal", "노말 팩", "카드 3장 · 노말 이상 1장 보장", 3, Tier::Normal, 0, false));
        v.push_back(Kind("tier_special", "스페셜 팩", "카드 3장 · 스페셜 이상 1장 보장", 3, Tier::Special, 0, false));
        v.push_back(Kind("tier_rare", "레어 팩", "카드 3장 · 레어 이상 1장 보장", 3, Tier::Rare, 0, false));
        PackKind chase1 = Kind("chase1", "Chase 팩 1", "에픽 이상 1장 · 2% 백인천", 1, Tier::Epic, 0, false);
        chase1.featured = "kbo:card:original82:p96480";
        chase1.featuredOdds = 0.02;
        v.push_back(chase1);
        PackKind chase2 = Kind("chase2", "Chase 팩 2", "에픽 이상 1장 · 2% 구자욱", 1, Tier::Epic, 0, false);
        chase2.featured = "kbo:card:newuniform27:p62404";
        chase2.featuredOdds = 0.02;
        v.push_back(chase2);
        // 2주차부터 상점 (지금은 목록에만)
        v.push_back(Headliner("headliner02", "헤드라이너 팩 02", false));
        PackKind series = Kind("series_newuniform27", "새 유니폼 팩", "카드 3장 · 새 유니폼 판매 카드 1장", 3, std::nullopt, 7000, false);
        series.guaranteeSeries = "newuniform27";
        v.push_back(series);
        PackKind deluxe = Kind("deluxe_newuniform27", "새 유니폼 디럭스 팩", "새 유니폼 판매 카드 1장", 1, std::nullopt, 15000, false);
        deluxe.guaranteeSeries = "newuniform27";
        v.push_back(deluxe);
        return v;
    }();
    return kinds;
}

const PackKind* FindPack(std::string_view id)
{
    for (const PackKind& k : PackKinds()) {
        if (k.id == id) {
            return &k;
        }
    }
    return nullptr;
}

std::array<double, 6> SlotOdds(std::optional<Tier> atLeast)
{
    std::array<double, 6> odds = kBaseOdds;
    if (!atLeast) {
        return odds;
    }
    double sum = 0.0;
    for (int t = 0; t < 6; ++t) {
        if (t < TierIndex(*atLeast)) {
            odds[t] = 0.0;
        }
        sum += odds[t];
    }
    if (sum <= 0.0) { // 레전더리 보장처럼 기본 확률이 0 인 칸
        odds[TierIndex(*atLeast)] = 1.0;
        return odds;
    }
    for (double& o : odds) {
        o /= sum;
    }
    return odds;
}

Result<std::vector<PulledCard>> DrawPack(const Catalog& catalog, std::uint64_t seed, std::int64_t index, std::string_view packId)
{
    const PackKind* kind = FindPack(packId);
    if (kind == nullptr) {
        return MakeError(ErrorCode::NotFound, "없는 팩: " + std::string(packId));
    }
    // 카드 목록이 같으면 등급별 카드 묶음을 다시 만들지 않는다
    thread_local const Catalog* cachedFor = nullptr;
    thread_local std::size_t cachedSize = 0;
    thread_local std::array<std::vector<const Card*>, 6> pool;
    thread_local std::vector<const Card*> legends;
    thread_local std::array<std::vector<double>, 6> weight; // 에픽 이상은 시장 값에 반비례해 나온다: 스타일수록 드물다 (등급 확률은 그대로)
    thread_local std::vector<double> legendWeight;
    if (cachedFor != &catalog || cachedSize != catalog.Cards().size()) {
        for (auto& p : pool) {
            p.clear();
        }
        legends.clear();
        legendWeight.clear();
        for (auto& w : weight) {
            w.clear();
        }
        for (const Card& c : catalog.Cards()) {
            if (InBasePool(c)) {
                pool[TierIndex(c.tier)].push_back(&c);
                weight[TierIndex(c.tier)].push_back(1.0 / static_cast<double>(BaseValue(c)));
            } else if (c.acquireType == "pack") {
                legends.push_back(&c);
                legendWeight.push_back(1.0 / static_cast<double>(BaseValue(c)));
            }
        }
        cachedFor = &catalog;
        cachedSize = catalog.Cards().size();
    }
    std::vector<const Card*> seriesPool;
    if (!kind->guaranteeSeries.empty()) {
        for (const Card& c : catalog.Cards()) {
            if (c.series == kind->guaranteeSeries && c.acquireType == "shop") {
                seriesPool.push_back(&c);
            }
        }
    }
    random::Rng rng(random::DeriveSeed(random::DeriveSeed(seed, "club.pack"), static_cast<std::uint64_t>(index)));
    auto FromTier = [&](const std::array<double, 6>& odds) -> const Card* {
        std::array<double, 6> w = odds;
        for (int t = 0; t < 6; ++t) {
            if (pool[t].empty()) {
                w[t] = 0.0;
            }
        }
        const auto t = rng.Categorical(w);
        if (static_cast<int>(t) >= TierIndex(Tier::Epic)) {
            return pool[t][rng.Categorical(weight[t])];
        }
        return pool[t][rng.NextBelow(static_cast<std::uint32_t>(pool[t].size()))];
    };
    const bool guaranteed = kind->guarantee.has_value() || !kind->guaranteeSeries.empty();
    std::vector<PulledCard> out;
    for (int i = 0; i < kind->cards; ++i) {
        const bool last = guaranteed && i == kind->cards - 1; // 보장 칸은 마지막에 뒤집는다
        const Card* card = nullptr;
        bool featured = false;
        if (last && !kind->guaranteeSeries.empty() && (kind->seriesOdds >= 1.0 || rng.Bernoulli(kind->seriesOdds))) {
            if (seriesPool.empty()) {
                return MakeError(ErrorCode::ValidationError, "시리즈 판매 카드가 없음: " + kind->guaranteeSeries);
            }
            card = seriesPool[rng.NextBelow(static_cast<std::uint32_t>(seriesPool.size()))];
            featured = kind->seriesOdds < 1.0;
        } else if (last && !kind->featured.empty() && rng.Bernoulli(kind->featuredOdds)) {
            card = catalog.Find(kind->featured);
            featured = card != nullptr;
        }
        const double legend = last ? kind->legendGuardOdds : kind->legendOdds;
        if (card == nullptr && legend > 0.0 && !legends.empty() && rng.Bernoulli(legend)) {
            card = legends[rng.Categorical(legendWeight)];
            featured = true;
        }
        if (card == nullptr) {
            card = FromTier(SlotOdds(last ? kind->guarantee : std::nullopt));
        }
        PulledCard p;
        p.id = card->id;
        p.tier = card->tier;
        p.featured = featured;
        out.push_back(std::move(p));
    }
    return out;
}

Status BuyPack(Club& club, std::string_view packId)
{
    const PackKind* kind = FindPack(packId);
    if (kind == nullptr || kind->price <= 0 || !kind->inShop) {
        return MakeError(ErrorCode::InvalidArgument, "상점에 없는 팩: " + std::string(packId));
    }
    if (club.coins < kind->price) {
        return MakeError(ErrorCode::RuleViolation, "코인이 모자람");
    }
    club.coins -= kind->price;
    ++club.packs[kind->id];
    if (!kind->bonus.empty()) {
        ++club.packs[kind->bonus];
    }
    return Status::Success();
}

Result<std::vector<PulledCard>> OpenPack(const Catalog& catalog, Club& club, std::string_view packId)
{
    const auto have = club.packs.find(packId);
    if (have == club.packs.end() || have->second <= 0) {
        return MakeError(ErrorCode::RuleViolation, "가진 팩이 없음: " + std::string(packId));
    }
    auto drawn = DrawPack(catalog, club.seed, club.opened, packId);
    if (!drawn) {
        return drawn.GetError();
    }
    std::vector<PulledCard> cards = std::move(drawn).Value();
    for (PulledCard& p : cards) {
        int& count = club.owned[p.id];
        p.fresh = count == 0;
        ++count;
    }
    if (--have->second == 0) {
        club.packs.erase(have);
    }
    ++club.opened;
    return cards;
}

std::int64_t QuickSellValue(Tier tier)
{
    switch (tier) {
    case Tier::Base: return 5;
    case Tier::Normal: return 25;
    case Tier::Special: return 100;
    case Tier::Rare: return 500;
    case Tier::Epic: return 3000;
    case Tier::Legendary: return 10000;
    }
    return 0;
}

Status QuickSell(const Catalog& catalog, Club& club, std::string_view cardId, int count)
{
    const Card* card = catalog.Find(cardId);
    const auto have = club.owned.find(cardId);
    if (card == nullptr || have == club.owned.end() || count <= 0 || have->second < count) {
        return MakeError(ErrorCode::InvalidArgument, "팔 카드가 모자람: " + std::string(cardId));
    }
    if (!card->sellable || SellableCount(club, cardId) < count) {
        return MakeError(ErrorCode::RuleViolation, "보상 카드는 판매할 수 없습니다 (No Sell)");
    }
    const Lineup& l = club.lineup;
    auto In = [&](const auto& list) { return std::find(list.begin(), list.end(), card->id) != list.end(); };
    const bool used = In(l.order) || In(l.bench) || In(l.rotation) || In(l.bullpen);
    if (used && have->second - count < 1) {
        return MakeError(ErrorCode::RuleViolation, "편성에 든 카드는 마지막 한 장을 판매할 수 없습니다");
    }
    have->second -= count;
    if (have->second == 0) {
        club.owned.erase(have);
    }
    club.coins += QuickSellValue(card->tier) * count;
    return Status::Success();
}

std::int64_t SellDuplicates(const Catalog& catalog, Club& club, const std::vector<PulledCard>& pulled)
{
    const std::int64_t before = club.coins;
    for (const PulledCard& p : pulled) {
        const auto have = club.owned.find(p.id);
        if (have != club.owned.end() && have->second > 1) {
            const int spare = std::min(have->second - 1, SellableCount(club, p.id));
            if (spare > 0) {
                (void)QuickSell(catalog, club, p.id, spare);
            }
        }
    }
    return club.coins - before;
}

std::string_view TierKo(Tier tier)
{
    switch (tier) {
    case Tier::Base: return "베이스";
    case Tier::Normal: return "노말";
    case Tier::Special: return "스페셜";
    case Tier::Rare: return "레어";
    case Tier::Epic: return "에픽";
    case Tier::Legendary: return "레전더리";
    }
    return "";
}

} // namespace kbu::cards
