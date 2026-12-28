#include "kbu/cards/club_market.hpp"
#include "kbu/cards/packs.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <cstdio>
#include <map>
#include <set>

namespace {

using namespace kbu::cards;

const std::filesystem::path kPack = std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/kbo_2026";

const Catalog& Cards()
{
    static const Catalog catalog = [] {
        auto loaded = Catalog::Load(kPack);
        EXPECT_TRUE(loaded.Ok()) << (loaded.Ok() ? "" : loaded.GetError().message);
        return loaded.Ok() ? std::move(loaded).Value() : Catalog();
    }();
    return catalog;
}

Club Fresh()
{
    auto club = StartClub(Cards(), "kbo:team_lotte", "시험", 0x18212B, "kbo:stadium_sajik", 11);
    EXPECT_TRUE(club.Ok());
    return std::move(club).Value();
}

// 10만 번 열어 등급 비율이 확률표와 ±0.3%p 안 (docs/31 §10)
TEST(Cards_Pack, OddsMatchTable)
{
    struct Case
    {
        const char* pack;
        int slot; // 이 장의 등급을 센다 (마지막 장 = 보장 칸)
        std::optional<Tier> atLeast;
    };
    const Case cases[] = {{"normal", 0, std::nullopt}, {"headliner01", 2, Tier::Rare}, {"tier_special", 2, Tier::Special},
                          {"tier_normal", 2, Tier::Normal}, {"chase1", 0, Tier::Epic}};
    constexpr int kOpens = 100000;
    for (const Case& c : cases) {
        std::array<int, 6> seen{};
        int featured = 0;
        for (int i = 0; i < kOpens; ++i) {
            auto cards = DrawPack(Cards(), 2027, i, c.pack);
            ASSERT_TRUE(cards.Ok()) << c.pack;
            const PulledCard& p = cards.Value()[static_cast<std::size_t>(c.slot)];
            if (p.featured) {
                ++featured;
                continue;
            }
            ++seen[static_cast<int>(p.tier)];
        }
        const auto odds = SlotOdds(c.atLeast);
        const double counted = kOpens - featured;
        for (int t = 0; t < 6; ++t) {
            EXPECT_NEAR(seen[t] / counted, odds[t], 0.003) << c.pack << " tier " << t;
        }
        if (std::string_view(c.pack) == "chase1") {
            EXPECT_NEAR(featured / static_cast<double>(kOpens), 0.02, 0.003);
        }
    }
}

// 일반 팩은 세 장 모두 기본 확률
TEST(Cards_Pack, EverySlotOfNormalPack)
{
    std::array<int, 6> seen{};
    constexpr int kOpens = 40000;
    for (int i = 0; i < kOpens; ++i) {
        auto cards = DrawPack(Cards(), 99, i, "normal");
        ASSERT_TRUE(cards.Ok());
        for (const PulledCard& p : cards.Value()) {
            if (p.featured) { // 뜻밖의 레전드 시리즈 카드는 따로 센다
                continue;
            }
            ++seen[static_cast<int>(p.tier)];
        }
    }
    for (int t = 0; t < 6; ++t) {
        EXPECT_NEAR(seen[t] / (kOpens * 3.0), kBaseOdds[t], 0.003) << t;
    }
}

// 레전드 시리즈 39장: 일반 팩은 장마다 0.2%, 헤드라이너 보장 칸은 5%. 39장이 모두 나오고 다른 팩에서는 안 나온다
TEST(Cards_Pack, LegendSeriesOdds)
{
    std::size_t legends = 0;
    for (const Card& c : Cards().Cards()) {
        legends += c.acquireType == "pack" ? 1 : 0;
    }
    EXPECT_EQ(legends, 39u);
    std::set<std::string> found;
    auto Count = [&](const char* pack, int opens, int from, int to) {
        int hit = 0;
        for (int i = 0; i < opens; ++i) {
            auto cards = DrawPack(Cards(), 31, i, pack);
            EXPECT_TRUE(cards.Ok());
            for (int k = from; k < to; ++k) {
                const PulledCard& p = cards.Value()[static_cast<std::size_t>(k)];
                if (Cards().Find(p.id)->acquireType == "pack") {
                    EXPECT_TRUE(p.featured);
                    found.insert(p.id);
                    ++hit;
                }
            }
        }
        return hit / static_cast<double>(opens * (to - from));
    };
    EXPECT_NEAR(Count("normal", 100000, 0, 3), 0.002, 0.0005);
    EXPECT_NEAR(Count("normal40", 40000, 0, 40), 0.002, 0.0005);
    EXPECT_NEAR(Count("headliner01", 50000, 0, 2), 0.002, 0.0007);
    EXPECT_NEAR(Count("headliner01", 50000, 2, 3), 0.05, 0.004);
    EXPECT_EQ(found.size(), 39u);
    EXPECT_EQ(Count("tier_rare", 20000, 0, 3), 0.0);
}

// 팩을 사서 나온 카드를 모두 팔아도 평균으로는 손해다 (코인이 저절로 불어나지 않게). 너무 비싸지도 않다
TEST(Cards_Pack, ResellingPacksLosesCoins)
{
    std::map<std::string, double> net; // 카드 → 바로 팔아 받는 값
    for (const Card& c : Cards().Cards()) {
        net[c.id] = Tradable(c) ? static_cast<double>(AfterFee(BookOf(c, 77, 0).BestBuy())) : 0.0;
    }
    auto Worth = [&](const std::string& pack, int opens) {
        double sum = 0;
        for (int i = 0; i < opens; ++i) {
            auto cards = DrawPack(Cards(), 4242, i, pack);
            EXPECT_TRUE(cards.Ok());
            for (const PulledCard& p : cards.Value()) {
                sum += net[p.id];
            }
        }
        return sum / opens;
    };
    for (const PackKind& k : PackKinds()) {
        if (k.price <= 0) {
            continue;
        }
        const double worth = Worth(k.id, k.cards > 10 ? 6000 : 60000) + (k.bonus.empty() ? 0.0 : Worth(k.bonus, 60000));
        RecordProperty(k.id, std::to_string(static_cast<int>(worth)));
        std::printf("[팩 되팔기] %s 값 %lld, 평균 %.0f (%.0f%%)\n", k.id.c_str(), static_cast<long long>(k.price), worth, 100.0 * worth / static_cast<double>(k.price));
        EXPECT_LT(worth, 0.95 * static_cast<double>(k.price)) << k.id;
        if (k.inShop) {
            EXPECT_GT(worth, 0.60 * static_cast<double>(k.price)) << k.id;
        }
    }
}

// 레전드 시리즈 카드는 이적시장에서 바로 사고 팔 수 있다
TEST(Cards_Pack, LegendSeriesOnMarket)
{
    Club club = Fresh();
    for (const Card& c : Cards().Cards()) {
        if (c.acquireType != "pack") {
            continue;
        }
        club.coins = 1000000;
        ASSERT_TRUE(BuyNow(Cards(), club, c.id).Ok()) << c.nameKo;
        EXPECT_LT(club.coins, 1000000);
        EXPECT_EQ(club.owned[c.id], 1);
        EXPECT_TRUE(SellNow(Cards(), club, c.id).Ok()) << c.nameKo;
    }
}

TEST(Cards_Pack, SeriesPackGivesSaleCard)
{
    for (int i = 0; i < 2000; ++i) {
        auto cards = DrawPack(Cards(), 5, i, "series_newuniform27");
        ASSERT_TRUE(cards.Ok());
        const Card* c = Cards().Find(cards.Value().back().id);
        ASSERT_NE(c, nullptr);
        EXPECT_EQ(c->series, "newuniform27");
        EXPECT_EQ(c->acquireType, "shop");
    }
}

// 주간 명장면·스포트라이트 팩: 보장 칸에서 정한 확률로 그 시리즈 카드, 아니면 레어 이상 라이브. 카드가 모두 나온다
TEST(Cards_Pack, MomentPackOdds)
{
    const std::pair<const char*, std::size_t> cases[] = {{"weekly27", 3}, {"spotlight27", 2}};
    for (const auto& [series, count] : cases) {
        const PackKind* k = FindPack(std::string("series_") + series);
        ASSERT_NE(k, nullptr);
        EXPECT_TRUE(k->inShop);
        std::set<std::string> found;
        int hit = 0;
        constexpr int kOpens = 50000;
        for (int i = 0; i < kOpens; ++i) {
            auto cards = DrawPack(Cards(), 7, i, k->id);
            ASSERT_TRUE(cards.Ok());
            ASSERT_EQ(cards.Value().size(), 3u);
            const PulledCard& p = cards.Value().back();
            EXPECT_GE(static_cast<int>(p.tier), static_cast<int>(Tier::Rare));
            const Card* c = Cards().Find(p.id);
            ASSERT_NE(c, nullptr);
            EXPECT_EQ(p.featured, c->series == series);
            if (c->series == series) {
                found.insert(c->id);
                ++hit;
            }
        }
        EXPECT_EQ(found.size(), count) << series;
        EXPECT_NEAR(hit / static_cast<double>(kOpens), k->seriesOdds, 0.005) << series;
    }
}

TEST(Cards_Pack, BuyOpenAndSell)
{
    Club club = Fresh();
    EXPECT_EQ(club.coins, kStartCoins);
    EXPECT_EQ(club.packs["normal"], 10);
    ASSERT_TRUE(BuyPack(club, "normal").Ok());
    EXPECT_EQ(club.coins, kStartCoins - 1500);
    EXPECT_EQ(club.packs["normal"], 11);
    EXPECT_FALSE(BuyPack(club, "chase1").Ok()); // 상점에 없음
    club.coins = 49999;
    EXPECT_FALSE(BuyPack(club, "normal40").Ok()); // 코인 모자람
    club.coins = 50000;
    ASSERT_TRUE(BuyPack(club, "normal40").Ok());
    EXPECT_EQ(club.packs["chase1"], 1); // 덤

    auto big = OpenPack(Cards(), club, "normal40");
    ASSERT_TRUE(big.Ok());
    EXPECT_EQ(big.Value().size(), 40u);
    EXPECT_EQ(club.packs.count("normal40"), 0u);
    EXPECT_EQ(club.opened, 1);
    EXPECT_FALSE(OpenPack(Cards(), club, "normal40").Ok());

    const std::int64_t before = club.coins;
    const std::int64_t got = SellDuplicates(Cards(), club, big.Value());
    EXPECT_EQ(club.coins, before + got);
    for (const PulledCard& p : big.Value()) {
        EXPECT_EQ(club.owned[p.id], 1) << p.id;
    }
    // 편성에 든 마지막 한 장은 못 판다
    EXPECT_FALSE(QuickSell(Cards(), club, club.lineup.order[0], 1).Ok());
}

// 연 순간 저장하면, 꺼졌다 다시 불러와도 결과가 같고 다음 팩도 같다 (강제 종료 시험)
TEST(Cards_Pack, SavedRightAfterOpening)
{
    const auto file = std::filesystem::temp_directory_path() / "kbu_card_pack_test.kbc";
    Club a = Fresh();
    Club b = Fresh();
    auto first = OpenPack(Cards(), a, "normal");
    ASSERT_TRUE(first.Ok());
    ASSERT_TRUE(SaveClub(file, a).Ok());
    // 여기서 게임이 꺼졌다고 친다
    auto loaded = LoadClub(file);
    ASSERT_TRUE(loaded.Ok());
    Club c = std::move(loaded).Value();
    EXPECT_EQ(c.owned, a.owned);
    EXPECT_EQ(c.packs, a.packs);
    EXPECT_EQ(c.coins, a.coins);
    EXPECT_EQ(c.opened, 1);
    // 같은 구단을 다시 만들어 열어도 같은 카드 (다시 불러와 결과를 바꿀 수 없음)
    auto again = OpenPack(Cards(), b, "normal");
    ASSERT_TRUE(again.Ok());
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(first.Value()[i].id, again.Value()[i].id);
    }
    auto nextA = OpenPack(Cards(), a, "normal");
    auto nextC = OpenPack(Cards(), c, "normal");
    ASSERT_TRUE(nextA.Ok() && nextC.Ok());
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(nextA.Value()[i].id, nextC.Value()[i].id);
    }
    std::filesystem::remove(file);
}

} // namespace
