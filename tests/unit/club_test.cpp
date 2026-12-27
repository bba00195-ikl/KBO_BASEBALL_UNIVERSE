#include "kbu/cards/club.hpp"

#include <gtest/gtest.h>

#include <algorithm>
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
        for (const std::string& id : club.Value().lineup.rotation) { // 선발 다섯은 SP, 모자라면 선발 체력이 되는 투수
            const Card* c = Cards().Find(id);
            EXPECT_TRUE(c->Starts() || c->stamina >= kStarterStamina) << team << " " << c->nameKo;
        }
        for (const std::string& id : club.Value().lineup.bullpen) { // 불펜에 SP 가 있으면 선발 다섯은 모두 SP
            if (Cards().Find(id)->Starts()) {
                for (const std::string& sp : club.Value().lineup.rotation) {
                    EXPECT_TRUE(Cards().Find(sp)->Starts()) << team << " " << Cards().Find(sp)->nameKo;
                }
            }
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

// 자동 편성: 선발은 SP, 불펜은 RP·CP 를 가리지 않고 OVR 순 (사용자 결정 2026-12-26)
TEST(Cards_Lineup, PitcherRoles)
{
    int sp = 0;
    for (const Card& c : Cards().Cards()) {
        EXPECT_EQ(c.pitcher, !c.pitcherRole.empty()) << c.id;
        EXPECT_NE(c.Spot(), "P") << c.id;
        sp += c.Starts() ? 1 : 0;
    }
    EXPECT_GE(sp, 90);
    auto club = StartClub(Cards(), "kbo:team_ssg", "시험", 0, "", 5);
    ASSERT_TRUE(club.Ok());
    Club all = club.Value();
    for (const Card& c : Cards().Cards()) {
        all.owned[c.id] = 1;
    }
    const Lineup l = AutoLineup(Cards(), all);
    int worst = 99;
    int closers = 0;
    for (const std::string& id : l.rotation) {
        EXPECT_TRUE(Cards().Find(id)->Starts()) << id;
    }
    for (const std::string& id : l.bullpen) {
        const Card* c = Cards().Find(id);
        EXPECT_TRUE(c->Relieves()) << id;
        worst = std::min(worst, c->ovr);
        closers += c->pitcherRole == "CP" ? 1 : 0;
    }
    EXPECT_GE(closers, 2); // CP 도 한 명만이 아니라 OVR 이 되면 여럿
    for (const Card& c : Cards().Cards()) { // 불펜에 못 든 RP·CP 가 불펜보다 좋으면 안 된다 (같은 선수의 다른 카드는 빼고)
        const std::string who = c.id.substr(c.id.rfind(':') + 1);
        const bool in = std::any_of(l.bullpen.begin(), l.bullpen.end(), [&who](const std::string& id) { return id.ends_with(":" + who); });
        EXPECT_TRUE(!c.Relieves() || in || c.ovr <= worst) << c.id;
    }
    // 불펜 투수가 하나도 없으면 남은 SP 라도 넣는다
    Club only = all;
    std::erase_if(only.owned, [](const auto& o) { return Cards().Find(o.first)->Relieves(); });
    only.lineup = AutoLineup(Cards(), only);
    EXPECT_TRUE(CheckLineup(Cards(), only).empty());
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

// 약자: 영문 3글자 또는 한글 2글자까지
TEST(Cards_Club, TeamAbbreviation)
{
    EXPECT_EQ(TeamAbbr("lotte"), "LOT");
    EXPECT_EQ(TeamAbbr("KT"), "KT");
    EXPECT_EQ(TeamAbbr("부산 갈매기"), "부산");
    EXPECT_EQ(TeamAbbr(" 나 "), "나");
    EXPECT_EQ(TeamAbbr("L부G"), "LG");   // 섞어 쓰면 첫 글자의 종류만
    EXPECT_EQ(TeamAbbr("부ㅅ산"), "부산"); // 덜 쓴 글자는 뺀다
    EXPECT_EQ(TeamAbbr("12-!"), "");
    Club c;
    c.name = "부산 갈매기";
    EXPECT_EQ(AbbrOf(c), "부산"); // 약자가 없던 저장
    c.abbr = "BSG";
    EXPECT_EQ(AbbrOf(c), "BSG");
    c.name = "123";
    c.abbr.clear();
    EXPECT_EQ(AbbrOf(c), "내팀");
}

TEST(Cards_Save, RoundTrip)
{
    auto club = StartClub(Cards(), "kbo:team_ssg", "인천 다이아몬드", 0xCE0E2D, "kbo:stadium_munhak", 99);
    ASSERT_TRUE(club.Ok());
    club.Value().coins = 12340;
    club.Value().abbr = "ICN";
    const auto file = std::filesystem::temp_directory_path() / "kbu_club_test.kbc";
    ASSERT_TRUE(SaveClub(file, club.Value()).Ok());
    auto back = LoadClub(file);
    ASSERT_TRUE(back.Ok()) << back.GetError().message;
    EXPECT_EQ(back.Value().name, "인천 다이아몬드");
    EXPECT_EQ(back.Value().abbr, "ICN");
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
