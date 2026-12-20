#include "kbu/cards/packs.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>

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
            ++seen[static_cast<int>(p.tier)];
        }
    }
    for (int t = 0; t < 6; ++t) {
        EXPECT_NEAR(seen[t] / (kOpens * 3.0), kBaseOdds[t], 0.003) << t;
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

TEST(Cards_Pack, BuyOpenAndSell)
{
    Club club = Fresh();
    EXPECT_EQ(club.coins, kStartCoins);
    EXPECT_EQ(club.packs["normal"], 10);
    ASSERT_TRUE(BuyPack(club, "normal").Ok());
    EXPECT_EQ(club.coins, kStartCoins - 1000);
    EXPECT_EQ(club.packs["normal"], 11);
    EXPECT_FALSE(BuyPack(club, "chase1").Ok()); // 상점에 없음
    club.coins = 11999;
    EXPECT_FALSE(BuyPack(club, "normal40").Ok()); // 코인 모자람
    club.coins = 12000;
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
