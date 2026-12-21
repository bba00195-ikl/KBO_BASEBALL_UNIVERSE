#include "kbu/cards/club.hpp"

#include <gtest/gtest.h>

#include <filesystem>

namespace {

using namespace kbu::cards;

const std::filesystem::path kPack = std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/kbo_2026";
const char* const kClubs[] = {"kbo:team_kia", "kbo:team_lg", "kbo:team_hanwha", "kbo:team_kiwoom", "kbo:team_nc",
                              "kbo:team_samsung", "kbo:team_lotte", "kbo:team_doosan", "kbo:team_ssg", "kbo:team_kt"};

const Catalog& Cards()
{
    static const Catalog catalog = [] {
        auto loaded = Catalog::Load(kPack);
        EXPECT_TRUE(loaded.Ok()) << (loaded.Ok() ? "" : loaded.GetError().message);
        return loaded.Ok() ? std::move(loaded).Value() : Catalog();
    }();
    return catalog;
}

TEST(Cards_Catalog, LoadsEverySeries)
{
    EXPECT_GE(Cards().Cards().size(), 646u);
    const Card* c = Cards().Find("kbo:card:live27:p62404");
    ASSERT_NE(c, nullptr);
    EXPECT_FALSE(c->pitcher);
}

// 시작 팀: 고른 구단 라이브 카드 27장, 스페셜 5장 + 베이스·노말 22장, 편성 문제 없음 (docs/31 §8)
TEST(Cards_Start, EveryClubGetsAPlayableTeam)
{
    for (const char* team : kClubs) {
        auto club = StartClub(Cards(), team, "시험", 0x18212B, "kbo:stadium_jamsil", 7);
        ASSERT_TRUE(club.Ok()) << team << ": " << club.GetError().message;
        int total = 0;
        int special = 0;
        for (const auto& [id, count] : club.Value().owned) {
            const Card* c = Cards().Find(id);
            ASSERT_NE(c, nullptr);
            if (c->tier != Tier::Special) { // 스페셜은 그 구단 것이 모자라면 다른 구단 것으로 채운다
                EXPECT_EQ(c->orgTeamId, team);
            }
            EXPECT_EQ(c->series, "live27");
            EXPECT_LE(c->tier, Tier::Special);
            special += c->tier == Tier::Special ? count : 0;
            total += count;
        }
        EXPECT_EQ(total, 27) << team;
        EXPECT_EQ(special, 5) << team;
        const auto issues = CheckLineup(Cards(), club.Value());
        EXPECT_TRUE(issues.empty()) << team << ": " << (issues.empty() ? "" : issues.front());
        for (const std::string& id : club.Value().lineup.rotation) { // 선발 다섯은 모두 선발 체력
            EXPECT_GE(Cards().Find(id)->stamina, kStarterStamina) << team << " " << Cards().Find(id)->nameKo;
        }
        const double score = TeamScore(Cards(), club.Value().lineup);
        EXPECT_GT(score, 50.0) << team;
        EXPECT_LT(score, 70.0) << team;
    }
}

TEST(Cards_Start, SameSeedSameTeam)
{
    auto a = StartClub(Cards(), "kbo:team_lotte", "A", 0, "", 11);
    auto b = StartClub(Cards(), "kbo:team_lotte", "B", 0, "", 11);
    auto c = StartClub(Cards(), "kbo:team_lotte", "C", 0, "", 12);
    ASSERT_TRUE(a.Ok() && b.Ok() && c.Ok());
    EXPECT_EQ(a.Value().owned, b.Value().owned);
    EXPECT_NE(a.Value().owned, c.Value().owned);
}

TEST(Cards_Lineup, CheckFindsProblems)
{
    auto club = StartClub(Cards(), "kbo:team_kia", "시험", 0, "", 3);
    ASSERT_TRUE(club.Ok());
    Club bad = club.Value();
    bad.lineup.bench[0] = bad.lineup.order[0]; // 같은 선수 두 번
    bad.lineup.rotation[0] = bad.lineup.order[1]; // 투수 자리에 타자
    bad.lineup.spot[1] = bad.lineup.spot[0]; // 한 자리에 두 사람
    const auto issues = CheckLineup(Cards(), bad);
    EXPECT_GE(issues.size(), 3u);
}

TEST(Cards_Save, RoundTrip)
{
    auto club = StartClub(Cards(), "kbo:team_ssg", "인천 다이아몬드", 0xCE0E2D, "kbo:stadium_munhak", 99);
    ASSERT_TRUE(club.Ok());
    club.Value().coins = 12340;
    const auto file = std::filesystem::temp_directory_path() / "kbu_club_test.kbc";
    ASSERT_TRUE(SaveClub(file, club.Value()).Ok());
    auto back = LoadClub(file);
    ASSERT_TRUE(back.Ok()) << back.GetError().message;
    EXPECT_EQ(back.Value().name, "인천 다이아몬드");
    EXPECT_EQ(back.Value().color, 0xCE0E2Du);
    EXPECT_EQ(back.Value().coins, 12340);
    EXPECT_EQ(back.Value().seed, 99u);
    EXPECT_EQ(back.Value().owned, club.Value().owned);
    EXPECT_EQ(back.Value().packs.at("normal"), 10);
    EXPECT_EQ(back.Value().lineup.order, club.Value().lineup.order);
    EXPECT_EQ(back.Value().lineup.bullpen, club.Value().lineup.bullpen);
    std::filesystem::remove(file);
}

} // namespace
