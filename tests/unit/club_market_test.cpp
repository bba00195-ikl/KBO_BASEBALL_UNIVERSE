#include "kbu/cards/club_market.hpp"
#include "kbu/cards/club_reward.hpp"
#include "kbu/cards/packs.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <random>

namespace {

using namespace kbu;
using namespace kbu::cards;

const std::filesystem::path kPack = std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/kbo_2026";

const Catalog& Cat()
{
    static const Catalog c = [] {
        auto r = Catalog::Load(kPack);
        EXPECT_TRUE(r.Ok());
        return std::move(r).Value();
    }();
    return c;
}

const Season& S()
{
    static const Season s = [] {
        auto r = LoadSeason(kPack, Cat());
        EXPECT_TRUE(r.Ok());
        return std::move(r).Value();
    }();
    return s;
}

Club Fresh()
{
    auto c = StartClub(Cat(), "kbo:team_lotte", "부산 갈매기", 0x18212B, "", 11);
    EXPECT_TRUE(c.Ok());
    return std::move(c).Value();
}

bool InLineup(const Club& club, const std::string& id)
{
    const Lineup& l = club.lineup;
    auto In = [&](const auto& list) { return std::find(list.begin(), list.end(), id) != list.end(); };
    return In(l.order) || In(l.bench) || In(l.rotation) || In(l.bullpen);
}

// 편성에 없는 사고팔 수 있는 라이브 카드 하나 (등급 지정)
const Card& Loose(const Club& club, Tier tier)
{
    for (const Card& c : Cat().Cards()) {
        if (c.series == "live27" && c.tier == tier && Tradable(c) && !InLineup(club, c.id)) {
            return c;
        }
    }
    ADD_FAILURE() << "카드 없음";
    return Cat().Cards().front();
}

// AI 사용자만으로 1년: 값이 등급 범위 안, 하루 변동 ±15% 안 (반올림 한 단위는 허용) (docs/31 §10)
TEST(Cards_Market, PricesStayCalmForAYear)
{
    int checked = 0;
    for (const Card& c : Cat().Cards()) {
        if (!Tradable(c)) {
            continue;
        }
        const PriceRange r = RangeOf(c.tier);
        const std::vector<MarketDay> days = History(c, 11, 365, 366);
        ASSERT_EQ(days.size(), 366u);
        for (std::size_t d = 0; d < days.size(); ++d) {
            const MarketDay& m = days[d];
            ASSERT_GE(m.low, r.low) << c.id;
            ASSERT_LE(m.high, r.high) << c.id;
            ASSERT_LE(m.low, m.close);
            ASSERT_GE(m.high, m.close);
            if (d > 0) {
                const double before = static_cast<double>(days[d - 1].close);
                const double top = std::max(before, static_cast<double>(m.close)); // 반올림 단위는 큰 쪽 값 기준
                const double step = top < 100 ? 1 : top < 1000 ? 5 : top < 10000 ? 25 : 100;
                ASSERT_LE(std::abs(static_cast<double>(m.close) - before), before * kDayLimit + step) << c.id << " " << d;
            }
        }
        // 1년 뒤에도 기준값에서 크게 벗어나지 않는다 (평균 회귀)
        const double base = static_cast<double>(BaseValue(c));
        EXPECT_LT(std::abs(static_cast<double>(days.back().close) - base), base * 0.6) << c.id;
        ++checked;
    }
    EXPECT_GE(checked, 576); // 라이브 576장 + 새 유니폼 판매 카드
}

TEST(Cards_Market, OrderBookIsOrdered)
{
    for (const Card& c : Cat().Cards()) {
        if (!Tradable(c)) {
            continue;
        }
        const OrderBook b = BookOf(c, 11, 30);
        ASSERT_FALSE(b.sells.empty()) << c.id;
        ASSERT_FALSE(b.buys.empty()) << c.id;
        EXPECT_LT(b.BestBuy(), b.BestSell()) << c.id;
        for (std::size_t i = 1; i < b.sells.size(); ++i) {
            EXPECT_GT(b.sells[i].first, b.sells[i - 1].first) << c.id;
        }
        for (std::size_t i = 1; i < b.buys.size(); ++i) {
            EXPECT_LT(b.buys[i].first, b.buys[i - 1].first) << c.id;
        }
        EXPECT_EQ(b.recent.size(), 10u);
    }
    // 같은 시드·같은 날이면 같은 주문장
    const Card& any = Cat().Cards().front();
    EXPECT_EQ(BookOf(any, 5, 9).BestSell(), BookOf(any, 5, 9).BestSell());
}

// 시장 전체 코인이 계속 불어나지 않는다: AI 300명이 1년 동안 경기로 벌고, 팩을 사고, 카드를 사고판다
TEST(Cards_Market, CoinsDoNotBalloon)
{
    std::mt19937_64 rng(7);
    std::vector<const Card*> byTier[6];
    for (const Card& c : Cat().Cards()) {
        if (c.series == "live27" && Tradable(c)) {
            byTier[static_cast<int>(c.tier)].push_back(&c);
        }
    }
    std::vector<std::int64_t> coins(300, kStartCoins);
    auto Total = [&] {
        std::int64_t t = 0;
        for (const std::int64_t c : coins) {
            t += c;
        }
        return t;
    };
    std::int64_t in = 0;
    std::int64_t out = 0;
    std::int64_t mid = 0;
    std::uniform_real_distribution<double> u(0.0, 1.0);
    for (int day = 1; day <= 365; ++day) {
        for (std::size_t a = 0; a < coins.size(); ++a) {
            // 하루 경기 3판쯤: 코인 150~450 (docs/34 §4.11 초기안 보상)
            const std::int64_t earn = 150 + static_cast<std::int64_t>(u(rng) * 300);
            coins[a] += earn;
            in += earn;
            if (coins[a] < 1000) {
                continue;
            }
            coins[a] -= 1000; // 일반 팩
            out += 1000;
            for (int k = 0; k < 3; ++k) {
                double roll = u(rng);
                int tier = 0;
                for (int t = 0; t < 6; ++t) {
                    roll -= kBaseOdds[static_cast<std::size_t>(t)];
                    if (roll < 0) {
                        tier = t;
                        break;
                    }
                }
                const auto& pool = byTier[tier];
                if (pool.empty()) {
                    continue;
                }
                const Card& c = *pool[static_cast<std::size_t>(u(rng) * static_cast<double>(pool.size())) % pool.size()];
                if (tier >= static_cast<int>(Tier::Special)) {
                    // 다른 AI 에게 판다: 산 사람이 값을 내고, 판 사람은 수수료를 떼고 받는다
                    const std::int64_t price = BookOf(c, 11, day).BestSell();
                    const std::size_t buyer = static_cast<std::size_t>(u(rng) * 300.0) % coins.size();
                    if (coins[buyer] >= price) {
                        coins[buyer] -= price;
                        coins[a] += AfterFee(price);
                        out += price - AfterFee(price);
                        continue;
                    }
                }
                coins[a] += QuickSellValue(c.tier); // 즉시 처분
                in += QuickSellValue(c.tier);
            }
        }
        if (day == 180) {
            mid = Total();
        }
    }
    // 들어온 코인의 대부분이 팩·수수료로 빠져나가고, 하반기에 전체 코인이 크게 늘지 않는다
    EXPECT_GT(static_cast<double>(out) / static_cast<double>(in), 0.9);
    EXPECT_LT(static_cast<double>(Total()), static_cast<double>(mid) * 1.3);
}

TEST(Cards_Market, BuyAndSellNow)
{
    Club club = Fresh();
    club.coins = 100000;
    const Card& c = Loose(club, Tier::Special);
    const OrderBook b = BookOf(c, club.seed, club.marketDay);
    ASSERT_TRUE(BuyNow(Cat(), club, c.id).Ok());
    EXPECT_EQ(club.coins, 100000 - b.BestSell());
    EXPECT_EQ(club.owned[c.id], 1);
    const std::int64_t before = club.coins;
    ASSERT_TRUE(SellNow(Cat(), club, c.id).Ok());
    EXPECT_EQ(club.coins, before + AfterFee(b.BestBuy()));
    EXPECT_EQ(AfterFee(1000), 900); // 수수료 10%
    EXPECT_EQ(club.owned.count(c.id), 0u);
    EXPECT_EQ(club.deals.size(), 2u);

    // 보상 카드는 사고팔 수 없다
    const std::string reward = S().FindCollection("original82")->tiers.back().card;
    club.owned[reward] = 1;
    EXPECT_FALSE(SellNow(Cat(), club, reward).Ok());
    EXPECT_FALSE(BuyNow(Cat(), club, reward).Ok());
    // 편성에 든 마지막 한 장은 팔 수 없다
    const std::string used = club.lineup.order[0];
    ASSERT_EQ(club.owned[used], 1);
    EXPECT_FALSE(SellNow(Cat(), club, used).Ok());
    // 코인이 모자라면 못 산다
    club.coins = 0;
    EXPECT_FALSE(BuyNow(Cat(), club, c.id).Ok());
}

TEST(Cards_Market, OrdersFillAndCancel)
{
    Club club = Fresh();
    club.coins = 100000;
    const Card& c = Loose(club, Tier::Normal);
    const PriceRange r = RangeOf(c.tier);
    EXPECT_FALSE(PlaceOrder(Cat(), club, c.id, true, r.high + 1).Ok()); // 범위 밖
    ASSERT_TRUE(PlaceOrder(Cat(), club, c.id, true, r.high).Ok());
    EXPECT_FALSE(PlaceOrder(Cat(), club, c.id, true, r.high).Ok()); // 같은 주문 둘
    EXPECT_EQ(club.coins, 100000 - r.high); // 코인을 맡긴다
    const std::vector<MarketDeal> deals = AdvanceMarket(Cat(), club);
    ASSERT_EQ(deals.size(), 1u); // 범위 꼭대기 값이면 다음 날 반드시 산다
    EXPECT_EQ(club.owned[c.id], 1);
    EXPECT_TRUE(club.orders.empty());
    EXPECT_EQ(club.marketDay, 1);

    // 팔려는 주문: 카드를 맡기고, 취소하면 돌려받는다
    ASSERT_TRUE(PlaceOrder(Cat(), club, c.id, false, r.high).Ok());
    EXPECT_EQ(club.owned.count(c.id), 0u);
    ASSERT_TRUE(CancelOrder(club, 0).Ok());
    EXPECT_EQ(club.owned[c.id], 1);

    // 바닥 값에 팔려는 주문은 다음 날 팔린다 (수수료 뗀 값)
    ASSERT_TRUE(PlaceOrder(Cat(), club, c.id, false, r.low).Ok());
    const std::int64_t before = club.coins;
    ASSERT_EQ(AdvanceMarket(Cat(), club).size(), 1u);
    EXPECT_EQ(club.coins, before + AfterFee(r.low));

    // 저장했다 불러와도 주문·거래가 남는다
    ASSERT_TRUE(PlaceOrder(Cat(), club, c.id, true, r.low).Ok());
    const auto file = std::filesystem::temp_directory_path() / "kbu_market_test.kbc";
    ASSERT_TRUE(SaveClub(file, club).Ok());
    auto back = LoadClub(file);
    ASSERT_TRUE(back.Ok());
    EXPECT_EQ(back.Value().marketDay, 2);
    ASSERT_EQ(back.Value().orders.size(), 1u);
    EXPECT_EQ(back.Value().orders[0].price, r.low);
    EXPECT_EQ(back.Value().deals.size(), club.deals.size());
    std::filesystem::remove(file);
}

TEST(Cards_Exchange, PointsAndOffers)
{
    Club club = Fresh();
    const Card& epic = Loose(club, Tier::Epic);
    club.owned[epic.id] = 1;
    EXPECT_FALSE(ExchangeCards(Cat(), club, epic.id, 1).Ok()); // 에픽은 넣을 수 없다
    const Card& base = Loose(club, Tier::Base);
    club.owned[base.id] = 3;
    ASSERT_TRUE(ExchangeCards(Cat(), club, base.id, 3).Ok());
    EXPECT_EQ(club.exchangePoints, 30);
    EXPECT_EQ(club.owned.count(base.id), 0u);
    EXPECT_FALSE(ExchangeCards(Cat(), club, club.lineup.order[0], 1).Ok()); // 편성의 마지막 한 장

    const std::vector<ExchangeOffer> offers = ExchangeOffers(S());
    ASSERT_EQ(offers.size(), 4u);
    EXPECT_FALSE(TakeOffer(Cat(), club, offers[0]).Ok()); // 점수 모자람
    club.exchangePoints = 10000;
    ASSERT_TRUE(TakeOffer(Cat(), club, offers[0]).Ok());
    EXPECT_EQ(club.packs["tier_normal"], 1);
    EXPECT_EQ(club.exchangePoints, 10000 - offers[0].cost);
    const ExchangeOffer& card = offers.back();
    ASSERT_FALSE(card.card.empty());
    ASSERT_TRUE(TakeOffer(Cat(), club, card).Ok());
    EXPECT_EQ(club.owned[card.card], 1);
    EXPECT_TRUE(OfferTaken(club, card));
    EXPECT_FALSE(TakeOffer(Cat(), club, card).Ok()); // 교환 카드는 한 번만
}

} // namespace
