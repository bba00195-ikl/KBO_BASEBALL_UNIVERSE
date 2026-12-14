#include "kbu/match/event_io.hpp"
#include "kbu/season/responsiveness.hpp"
#include "kbu/season/season_lite.hpp"
#include "../rules/rules_fixture.hpp"

#include <gtest/gtest.h>

#include <map>

namespace kbu::test {
namespace {

struct World
{
    rules::RuleSet rs;
    ModelParams params;
};

const World& W()
{
    static const World w = [] {
        auto rs = rules::ResolveRuleSet(TestPack(), "KBO_2026");
        KBU_ASSERT(rs.Ok());
        auto mp = LoadModelParams(TestPack());
        KBU_ASSERT(mp.Ok());
        return World{std::move(rs).Value(), mp.Value()};
    }();
    return w;
}

std::vector<TeamId> TeamIds()
{
    std::vector<TeamId> ids;
    for (const auto& t : TestPack().teams) {
        ids.push_back(t.id);
    }
    return ids;
}

TEST(Season_Schedule, EveryTeamPlays144AndMeetsEachOpponent16Times)
{
    const auto games = season::MakeSchedule(TeamIds(), 144);
    ASSERT_EQ(games.size(), 720u);
    std::map<std::uint32_t, int> played, home;
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> pair;
    std::map<int, std::map<std::uint32_t, int>> perDay;
    for (const auto& g : games) {
        ++played[g.away.value];
        ++played[g.home.value];
        ++home[g.home.value];
        ++pair[{std::min(g.away.value, g.home.value), std::max(g.away.value, g.home.value)}];
        ++perDay[g.day][g.away.value];
        ++perDay[g.day][g.home.value];
        EXPECT_NE(g.away, g.home);
    }
    for (const auto& [team, n] : played) {
        EXPECT_EQ(n, 144) << team;
        EXPECT_EQ(home[team], 72) << team;
    }
    EXPECT_EQ(pair.size(), 45u);
    for (const auto& [p, n] : pair) {
        EXPECT_EQ(n, 16);
    }
    for (const auto& [day, teams] : perDay) {
        for (const auto& [team, n] : teams) {
            EXPECT_EQ(n, 1) << "day " << day << " team " << team; // 하루 한 경기
        }
    }
}

TEST(Season_Schedule, OddTeamCountGivesOneRestPerRound)
{
    auto ids = TeamIds();
    ids.pop_back(); // 9팀
    const auto games = season::MakeSchedule(ids, 16);
    std::map<std::uint32_t, int> played;
    for (const auto& g : games) {
        ++played[g.away.value];
        ++played[g.home.value];
    }
    ASSERT_EQ(played.size(), 9u);
    for (const auto& [team, n] : played) {
        EXPECT_EQ(n, 16) << team;
    }
}

TEST(Season_Lite, ShortSeasonConsistentAndThreadIndependent)
{
    season::SeasonRunner runner(TestPack(), W().rs, W().params);
    season::SeasonConfig cfg;
    cfg.seed = 99;
    cfg.gamesPerTeam = 18;
    cfg.threads = 1;
    auto a = runner.Run(cfg);
    ASSERT_TRUE(a.Ok()) << a.GetError().message;
    cfg.threads = 4;
    auto b = runner.Run(cfg);
    ASSERT_TRUE(b.Ok());
    EXPECT_EQ(a.Value().gamesPlayed, 90);
    EXPECT_TRUE(a.Value().problems.empty()) << a.Value().problems.front();
    EXPECT_EQ(a.Value().hash, b.Value().hash);
    cfg.seed = 100;
    auto c = runner.Run(cfg);
    ASSERT_TRUE(c.Ok());
    EXPECT_NE(a.Value().hash, c.Value().hash);
}

TEST(Season_Lite, PitchersRestBetweenStarts)
{
    // 선발은 4일 휴식: 같은 투수가 5일 안에 두 번 선발하지 않는다
    const auto schedule = season::MakeSchedule(TeamIds(), 18);
    std::map<std::uint32_t, int> lastStart;
    std::map<std::uint32_t, int> teamGames;
    // 로테이션 순번만으로 선발이 정해지면 5경기마다 같은 투수
    for (const auto& g : schedule) {
        for (TeamId t : {g.away, g.home}) {
            const auto plan = BuildTeamPlan(TestPack(), t, {}, teamGames[t.value] % 5, true);
            const auto it = lastStart.find(plan.lineup.pitcher.value);
            if (it != lastStart.end()) {
                EXPECT_GE(g.day - it->second, 5);
            }
            lastStart[plan.lineup.pitcher.value] = g.day;
            ++teamGames[t.value];
        }
    }
}

TEST(Event_Io, JsonlOneLinePerEventAndStableHash)
{
    season::SeasonRunner runner(TestPack(), W().rs, W().params);
    GameSetup s;
    s.away.team = TestPack().teams[0].id;
    s.home.team = TestPack().teams[1].id;
    s.seed = 1234;
    EventLog a, b;
    ASSERT_TRUE(runner.PlayOne(s, &a).Ok());
    ASSERT_TRUE(runner.PlayOne(s, &b).Ok());
    const std::string jsonl = EventsToJsonl(a.events);
    std::size_t lines = 0;
    for (char ch : jsonl) {
        lines += ch == '\n' ? 1 : 0;
    }
    EXPECT_EQ(lines, a.events.size());
    EXPECT_EQ(EventHash(a.events), EventHash(b.events));
    EXPECT_EQ(jsonl.rfind("{\"seq\":0,\"type\":\"GameStart\"", 0), 0u);
    const std::string text = RenderTextLog(TestPack(), a.events);
    EXPECT_NE(text.find("경기 종료"), std::string::npos);
    const std::string boxText = RenderBoxScore(TestPack(), BuildBoxScore(a.events));
    EXPECT_NE(boxText.find("타격"), std::string::npos);
}

TEST(Model_Fence, InterpolatesBetweenFencePoints)
{
    const auto& st = TestPack().stadiums.front();
    const double left = StatisticalModel::FenceDistanceCm(st, -45.0);
    const double center = StatisticalModel::FenceDistanceCm(st, 0.0);
    EXPECT_NEAR(left, st.fence.front().distanceCm, 1e-6);
    EXPECT_GT(center, left);
    EXPECT_NEAR(StatisticalModel::FenceDistanceCm(st, -90.0), left, 1e-6); // 범위 밖은 끝값
}

TEST(Model_Params, MissingOrUnknownKeyIsError)
{
    data::LoadedPack copy = TestPack();
    ASSERT_TRUE(LoadModelParams(copy).Ok());
    copy.calibration.push_back({"noSuchCoefficient", 1.0});
    EXPECT_FALSE(LoadModelParams(copy).Ok());
    copy = TestPack();
    copy.calibration.erase(copy.calibration.begin());
    EXPECT_FALSE(LoadModelParams(copy).Ok());
}

TEST(Season_Responsiveness, AttributesMoveMetricsInExpectedDirection)
{
    // 빠른 버전: 수준별 40경기, 양 끝(20 vs 80) 방향만 확인. 전체 단조성은 kbu respond (수준별 600경기).
    const auto report = season::RunResponsiveness(TestPack(), W().rs, W().params, 40, 7);
    ASSERT_EQ(report.rows.size(), 12u);
    for (const auto& r : report.rows) {
        EXPECT_GT((r.values.back() - r.values.front()) * r.direction, 0.0) << r.attribute << " / " << r.metric;
    }
    for (const auto& e : report.extremes) {
        EXPECT_TRUE(e.within) << e.label << " 타율 " << e.avg;
    }
}

} // namespace
} // namespace kbu::test
