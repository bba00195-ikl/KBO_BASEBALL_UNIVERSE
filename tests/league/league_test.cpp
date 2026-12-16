#include "kbu/data/pack.hpp"
#include "kbu/league/postseason.hpp"
#include "kbu/league/schedule.hpp"
#include "kbu/league/standings.hpp"
#include "kbu/rules/ruleset.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>

namespace {

using namespace kbu;
using namespace kbu::league;
using calendar::Date;

const data::LoadedPack& Pack()
{
    static const data::LoadedPack pack = [] {
        auto r = data::LoadPack(std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/test_league");
        KBU_ASSERT_MSG(r.Ok(), r.Ok() ? "" : r.GetError().message.c_str());
        return std::move(r).Value();
    }();
    return pack;
}

rules::SeasonRules Season2026()
{
    auto r = rules::ResolveRuleSet(Pack(), "KBO_2026");
    KBU_ASSERT(r.Ok());
    return r.Value().season;
}

std::vector<TeamId> Teams(int n)
{
    std::vector<TeamId> t;
    for (int i = 0; i < n; ++i) {
        t.push_back(TeamId(static_cast<std::uint32_t>(i)));
    }
    return t;
}

// ---------- 데이터 ----------

TEST(League_Data, LeaguesJsonLoaded)
{
    ASSERT_EQ(Pack().leagues.size(), 2u); // 1군 + 퓨처스
    const auto& l = Pack().leagues[0];
    EXPECT_EQ(l.teams.size(), 10u);
    ASSERT_EQ(l.postseason.rounds.size(), 4u);
    EXPECT_EQ(l.postseason.rounds[0].id, "WC");
    EXPECT_EQ(l.postseason.rounds[0].higherStartWins, 1);
    EXPECT_TRUE(l.postseason.rounds[0].tieAdvancesHigher);
    EXPECT_EQ(l.postseason.rounds[3].homePattern, "HHAAAHH");
    EXPECT_EQ(l.standings.tiebreakGameRanks, (std::vector<int>{1, 5}));
}

TEST(League_Data, SeasonRulesAndPostseasonRuleset)
{
    const auto s = Season2026();
    EXPECT_EQ(s.gamesPerTeam, 144);
    EXPECT_EQ(s.restWeekday, 0);
    auto ps = rules::ResolveRuleSet(Pack(), "KBO_2026_POSTSEASON");
    ASSERT_TRUE(ps.Ok());
    EXPECT_EQ(ps.Value().game.maxInnings, 15);
    EXPECT_EQ(ps.Value().season.gamesPerTeam, 144); // 상속
}

TEST(League_Data, FuturesLeagueHasTwoDivisions)
{
    const auto& f = Pack().leagues[1];
    EXPECT_EQ(f.teams.size(), 12u);
    ASSERT_EQ(f.divisions.size(), 2u);
    EXPECT_EQ(f.divisions[0].size(), 6u);
    EXPECT_EQ(f.divisions[1].size(), 6u);
    ASSERT_EQ(f.postseason.rounds.size(), 3u);
    EXPECT_EQ(f.postseason.rounds[0].slotA.kind, domain::BracketSlot::Kind::DivisionSeed);
    auto rs = rules::ResolveRuleSet(Pack(), "KBO_FUTURES_2026");
    ASSERT_TRUE(rs.Ok()) << rs.GetError().message;
    EXPECT_EQ(rs.Value().season.gamesPerTeam, 121);
    EXPECT_EQ(rs.Value().season.gamesVsOtherDivision, 6);
    EXPECT_EQ(rs.Value().game.doubleheaderInnings, 7);
}

TEST(League_Schedule, Futures121GamesWithDivisions)
{
    const auto& f = Pack().leagues[1];
    auto rs = rules::ResolveRuleSet(Pack(), "KBO_FUTURES_2026");
    ASSERT_TRUE(rs.Ok());
    const auto plan = MakePairPlan(f.teams, f.divisions, 121, 6);
    ASSERT_TRUE(plan.error.empty()) << plan.error;
    // 같은 지구 5팀 × 경기 + 다른 지구 6팀 × 6 = 121 → 같은 지구 상대 17경기 (85 = 5 × 17)
    EXPECT_EQ(plan.Games(f.divisions[0][0], f.divisions[0][1]), 17);
    EXPECT_EQ(plan.Games(f.divisions[0][0], f.divisions[1][0]), 6);
    for (std::uint64_t seed : {1ull, 2ull, 3ull}) {
        std::uint32_t next = 0;
        auto r = GenerateRegularSchedule(f.teams, rs.Value().season, 2026, 1, seed, next, f.divisions);
        ASSERT_TRUE(r.Ok()) << r.GetError().message;
        const auto issues = ValidateRegularSchedule(r.Value(), f.teams, 121, f.divisions, 6);
        EXPECT_TRUE(issues.empty()) << (issues.empty() ? "" : issues[0]);
    }
}

// 홈이나 원정이 한 팀에 계속 몰리지 않는다: 연속 3시리즈(최대 9경기)까지
// 2연전을 3일 칸에 넣지 않는다: 비 예비일을 뺀 편성은 9월 안에 끝난다 (포스트시즌이 10월 초에 시작)
TEST(League_Schedule, EndsInSeptember)
{
    for (int year = 2026; year <= 2032; ++year) {
        std::uint32_t next = 1;
        const auto games = GenerateRegularSchedule(Teams(10), Season2026(), year, 0, 7, next).Value();
        EXPECT_LE(games.back().date, kbu::calendar::Date::FromMmdd(year, 922)) << year << " " << games.back().date.ToString();
    }
}

TEST(League_Schedule, HomeAndAwayStreaksAreShort)
{
    auto longest = [](const std::vector<ScheduledGame>& games, TeamId team) {
        int best = 0;
        int run = 0;
        bool last = false;
        for (const auto& g : games) {
            if (g.home != team && g.away != team) {
                continue;
            }
            const bool home = g.home == team;
            run = run > 0 && home == last ? run + 1 : 1;
            last = home;
            best = std::max(best, run);
        }
        return best;
    };
    const auto& f = Pack().leagues[1];
    auto rs = rules::ResolveRuleSet(Pack(), "KBO_FUTURES_2026");
    ASSERT_TRUE(rs.Ok());
    for (std::uint64_t seed = 1; seed <= 20; ++seed) {
        std::uint32_t next = 0;
        const auto games = GenerateRegularSchedule(Teams(10), Season2026(), 2026, 0, seed, next).Value();
        for (TeamId t : Teams(10)) {
            EXPECT_LE(longest(games, t), 9) << "시드 " << seed << " 팀 " << t.value;
        }
        const auto futures = GenerateRegularSchedule(f.teams, rs.Value().season, 2026, 1, seed, next, f.divisions).Value();
        for (TeamId t : f.teams) {
            EXPECT_LE(longest(futures, t), 12) << "퓨처스 시드 " << seed << " 팀 " << t.value;
        }
    }
}
TEST(League_Postseason, DivisionSeedsPickDivisionLeaders)
{
    const auto& f = Pack().leagues[1];
    // 전체 순위: 남부 1위가 리그 1위, 북부 팀이 2·3위
    std::vector<TeamId> seeds = {f.divisions[1][2], f.divisions[0][4], f.divisions[0][1]};
    for (const auto& d : f.divisions) {
        for (TeamId t : d) {
            if (std::find(seeds.begin(), seeds.end(), t) == seeds.end()) {
                seeds.push_back(t);
            }
        }
    }
    auto series = InitBracket(f.postseason, seeds, f.divisions);
    ASSERT_EQ(series.size(), 3u);
    ASSERT_TRUE(series[0].ready);
    EXPECT_EQ(series[0].higher, f.divisions[0][4]); // 북부 1위 (전체 2위)
    EXPECT_EQ(series[0].lower, f.divisions[0][1]);  // 북부 2위
    EXPECT_EQ(series[0].higherSeed, 2);
    ASSERT_TRUE(series[1].ready);
    EXPECT_EQ(series[1].higher, f.divisions[1][2]); // 남부 1위 (전체 1위)
    EXPECT_FALSE(series[2].ready);
}

// ---------- 일정 ----------

TEST(League_Schedule, Kbo144GamesValid)
{
    const auto teams = Pack().leagues[0].teams;
    std::uint32_t next = 0;
    auto r = GenerateRegularSchedule(teams, Season2026(), 2026, 0, 77, next);
    ASSERT_TRUE(r.Ok()) << r.GetError().message;
    const auto& g = r.Value();
    EXPECT_EQ(g.size(), 720u);
    EXPECT_EQ(next, 720u);
    EXPECT_TRUE(ValidateRegularSchedule(g, teams, 144).empty());
    std::map<std::uint32_t, int> home;
    for (const auto& x : g) {
        ++home[x.home.value];
        EXPECT_NE(x.date.GetWeekday(), calendar::Weekday::Mon) << x.date.ToString();
        EXPECT_GE(x.date, Date::FromYmd(2026, 3, 28));
    }
    for (TeamId t : teams) {
        EXPECT_EQ(home[t.value], 72);
    }
    // 올스타 브레이크(7/10~7/13)에는 경기가 없다
    for (const auto& x : g) {
        EXPECT_FALSE(x.date >= Date::FromYmd(2026, 7, 10) && x.date < Date::FromYmd(2026, 7, 14));
    }
    // ID 는 날짜 순서
    for (std::size_t i = 1; i < g.size(); ++i) {
        EXPECT_LE(g[i - 1].date, g[i].date);
        EXPECT_EQ(g[i].id.value, g[i - 1].id.value + 1);
    }
}

TEST(League_Schedule, Deterministic)
{
    const auto teams = Pack().leagues[0].teams;
    std::uint32_t a = 0;
    std::uint32_t b = 0;
    auto x = GenerateRegularSchedule(teams, Season2026(), 2026, 0, 5, a).Value();
    auto y = GenerateRegularSchedule(teams, Season2026(), 2026, 0, 5, b).Value();
    ASSERT_EQ(x.size(), y.size());
    for (std::size_t i = 0; i < x.size(); ++i) {
        EXPECT_EQ(x[i].date, y[i].date);
        EXPECT_EQ(x[i].home, y[i].home);
        EXPECT_EQ(x[i].away, y[i].away);
    }
    std::uint32_t c = 0;
    auto z = GenerateRegularSchedule(teams, Season2026(), 2026, 0, 6, c).Value();
    int diff = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        diff += x[i].home != z[i].home || x[i].away != z[i].away;
    }
    EXPECT_GT(diff, 0); // 시드가 다르면 순서가 다르다
}

TEST(League_Schedule, OddTeamCountAndOtherSizes)
{
    auto rules = Season2026();
    for (int n : {3, 5, 8, 9, 12}) {
        rules.gamesPerTeam = (n - 1) * 8;
        std::uint32_t next = 100;
        auto r = GenerateRegularSchedule(Teams(n), rules, 2030, 0, 1, next);
        ASSERT_TRUE(r.Ok()) << n << ": " << r.GetError().message;
        EXPECT_EQ(r.Value().size(), static_cast<std::size_t>(n * rules.gamesPerTeam / 2)) << n;
        EXPECT_EQ(r.Value().front().id.value, 100u);
        EXPECT_TRUE(ValidateRegularSchedule(r.Value(), Teams(n), rules.gamesPerTeam).empty()) << n;
    }
}

TEST(League_Schedule, RejectsIndivisibleGameCount)
{
    auto rules = Season2026();
    rules.gamesPerTeam = 100; // 9로 나누어떨어지지 않음
    std::uint32_t next = 0;
    EXPECT_FALSE(GenerateRegularSchedule(Teams(10), rules, 2026, 0, 1, next).Ok());
    EXPECT_FALSE(GenerateRegularSchedule(Teams(1), rules, 2026, 0, 1, next).Ok());
}

TEST(League_Schedule, ValidatorCatchesProblems)
{
    const auto teams = Teams(4);
    auto rules = Season2026();
    rules.gamesPerTeam = 6;
    std::uint32_t next = 0;
    auto g = GenerateRegularSchedule(teams, rules, 2026, 0, 1, next).Value();
    ASSERT_TRUE(ValidateRegularSchedule(g, teams, 6).empty());
    auto bad = g;
    bad.pop_back();
    EXPECT_FALSE(ValidateRegularSchedule(bad, teams, 6).empty());
    bad = g;
    bad[1].date = bad[0].date;
    bad[1].away = bad[0].away;
    bad[1].home = bad[0].home == teams[3] ? teams[2] : teams[3];
    EXPECT_FALSE(ValidateRegularSchedule(bad, teams, 6).empty());
}

TEST(League_Schedule, SaturdayRainoutBecomesSundayDoubleheader)
{
    const auto teams = Pack().leagues[0].teams;
    const auto rules = Season2026();
    std::uint32_t next = 0;
    auto g = GenerateRegularSchedule(teams, rules, 2026, 0, 3, next).Value();
    const Date end = g.back().date;
    // 5월 첫 토요일 경기 중 같은 대진 일요일 경기가 있는 것
    std::size_t idx = g.size();
    for (std::size_t i = 0; i < g.size() && idx == g.size(); ++i) {
        if (g[i].date.Month() == 5 && g[i].date.GetWeekday() == calendar::Weekday::Sat) {
            for (const auto& o : g) {
                if (o.date == g[i].date.AddDays(1) && o.home == g[i].home && o.away == g[i].away) {
                    idx = i;
                }
            }
        }
    }
    ASSERT_LT(idx, g.size());
    const Date sat = g[idx].date;
    g[idx].status = GameStatus::Postponed;
    ReschedulePostponed(g, idx, rules, end);
    EXPECT_EQ(g[idx].status, GameStatus::Scheduled);
    EXPECT_EQ(g[idx].date, sat.AddDays(1));
    EXPECT_EQ(g[idx].doubleheader, 1);
    EXPECT_TRUE(ValidateRegularSchedule(g, teams, 144).empty());
}

TEST(League_Schedule, OtherRainoutGoesAfterRegularEnd)
{
    const auto teams = Pack().leagues[0].teams;
    const auto rules = Season2026();
    std::uint32_t next = 0;
    auto g = GenerateRegularSchedule(teams, rules, 2026, 0, 3, next).Value();
    const Date end = g.back().date;
    std::size_t idx = 0;
    while (g[idx].date.Month() != 8 || g[idx].date.GetWeekday() != calendar::Weekday::Wed) {
        ++idx;
    }
    g[idx].status = GameStatus::Postponed;
    ReschedulePostponed(g, idx, rules, end);
    EXPECT_GT(g[idx].date, end);
    EXPECT_EQ(g[idx].doubleheader, 0);
    // 두 번째 취소 경기도 다른 팀이면 같은 날, 같은 팀이면 다음 날
    std::size_t j = idx + 1;
    while (g[j].home != g[idx].home && g[j].away != g[idx].home && g[j].home != g[idx].away &&
           g[j].away != g[idx].away) {
        ++j;
    }
    g[j].status = GameStatus::Postponed;
    ReschedulePostponed(g, j, rules, end);
    EXPECT_NE(g[j].date, g[idx].date);
    EXPECT_TRUE(ValidateRegularSchedule(g, teams, 144).empty());
}

// ---------- 순위 ----------

GameOutcome G(int day, int away, int home, int ar, int hr)
{
    static std::uint32_t id = 0;
    GameOutcome g;
    g.id = GameId(id++);
    g.date = Date::FromYmd(2026, 4, 1).AddDays(day);
    g.away = TeamId(static_cast<std::uint32_t>(away));
    g.home = TeamId(static_cast<std::uint32_t>(home));
    g.awayRuns = ar;
    g.homeRuns = hr;
    g.tie = ar == hr;
    return g;
}

StandingsInput Input(int n, std::vector<GameOutcome> games)
{
    StandingsInput in;
    in.teams = Teams(n);
    in.games = std::move(games);
    in.rule = Pack().leagues[0].standings;
    return in;
}

TEST(League_Standings, BasicRecordAndTiesExcludedFromPct)
{
    auto rows = ComputeStandings(Input(3, {G(0, 0, 1, 5, 3), G(1, 0, 1, 2, 2), G(2, 2, 0, 1, 4), G(3, 1, 2, 6, 0)}));
    ASSERT_EQ(rows.size(), 3u);
    EXPECT_EQ(rows[0].team, TeamId(0));
    EXPECT_EQ(rows[0].wins, 2);
    EXPECT_EQ(rows[0].ties, 1);
    EXPECT_DOUBLE_EQ(rows[0].pct, 1.0);
    EXPECT_EQ(rows[0].awayW, 1);
    EXPECT_EQ(rows[0].homeW, 1);
    EXPECT_EQ(rows[0].runsFor, 11);
    EXPECT_EQ(rows[1].team, TeamId(1));
    EXPECT_DOUBLE_EQ(rows[1].gamesBehind, 1.0);
    EXPECT_EQ(rows[2].streak, "2패");
    EXPECT_EQ(rows[0].streak, "1승");
}

TEST(League_Standings, HeadToHeadBreaksTie)
{
    // 0과 1이 1승 1패로 같은 승률, 상대 전적은 1이 앞섬 (1이 0을 이김). 0의 득실이 더 좋아도 상대 전적 우선.
    auto rows =
        ComputeStandings(Input(4, {G(0, 0, 2, 9, 0), G(1, 0, 1, 1, 2), G(2, 1, 3, 0, 1)}));
    EXPECT_EQ(rows[0].team, TeamId(3));
    EXPECT_EQ(rows[1].team, TeamId(1));
    EXPECT_EQ(rows[2].team, TeamId(0));
    EXPECT_EQ(rows[1].displayRank, 2);
    EXPECT_EQ(rows[2].displayRank, 2); // 표시 순위는 공동
    // 세 팀이 서로 1승 1패면 그룹 안 상대 득점으로
    rows = ComputeStandings(Input(3, {G(0, 0, 2, 3, 1), G(1, 0, 1, 1, 2), G(2, 1, 2, 0, 5)}));
    EXPECT_EQ(rows[0].team, TeamId(2)); // 득점 6
    EXPECT_EQ(rows[1].team, TeamId(0)); // 4
    EXPECT_EQ(rows[2].team, TeamId(1)); // 2
}

TEST(League_Standings, HeadToHeadRunsThenPrevRank)
{
    // 상대 전적 1승 1패, 상대 득점 0: 9, 1: 4 → 0이 앞
    auto in = Input(2, {G(0, 0, 1, 8, 1), G(1, 0, 1, 1, 3)});
    auto rows = ComputeStandings(in);
    EXPECT_EQ(rows[0].team, TeamId(0));
    // 상대 득점도 같으면 전년도 순위
    in = Input(2, {G(0, 0, 1, 3, 1), G(1, 0, 1, 1, 3)});
    in.prevSeasonOrder = {TeamId(1), TeamId(0)};
    rows = ComputeStandings(in);
    EXPECT_EQ(rows[0].team, TeamId(1));
}

TEST(League_Standings, TiebreakGamesAtRank1And5)
{
    std::vector<GameOutcome> games;
    // 6팀: 0,1 동률 1위 / 4,5 동률 5위
    games.push_back(G(0, 0, 2, 5, 0));
    games.push_back(G(0, 1, 3, 5, 0));
    games.push_back(G(1, 0, 1, 5, 0));
    games.push_back(G(2, 1, 0, 5, 0));
    games.push_back(G(3, 4, 5, 1, 0));
    games.push_back(G(4, 5, 4, 1, 0));
    auto in = Input(6, games);
    auto rows = ComputeStandings(in);
    auto need = FindTiebreakGames(rows, in.rule, {});
    ASSERT_EQ(need.size(), 2u);
    EXPECT_EQ(need[0].rank, 1);
    EXPECT_EQ(need[1].rank, 5);
    // 순위결정전에서 원정 팀(규칙상 뒤 팀)이 이기면 자리가 바뀐다
    in.tiebreaks.push_back(TiebreakResult{need[0].away, need[0].home});
    rows = ComputeStandings(in);
    EXPECT_EQ(rows[0].team, need[0].away);
    EXPECT_EQ(FindTiebreakGames(rows, in.rule, in.tiebreaks).size(), 1u);
}

TEST(League_Standings, MagicAndTragicNumbers)
{
    std::vector<GameOutcome> games;
    for (int i = 0; i < 8; ++i) {
        games.push_back(G(i, 1, 0, 0, 1)); // 0이 1을 8번 이김
    }
    auto in = Input(2, games);
    in.gamesPerTeam = 10;
    in.postseasonSpots = 1;
    auto rows = ComputeStandings(in);
    // 0: 8-0, 1: 0-8, 남은 2경기씩 → 이미 확정
    EXPECT_EQ(rows[0].magicNumber, 0);
    EXPECT_EQ(rows[1].tragicNumber, 0);
    in.gamesPerTeam = 20; // 남은 12경기씩: 0이 x승 + 1이 y패 해서 x+y ≥ ?
    rows = ComputeStandings(in);
    EXPECT_GT(rows[0].magicNumber, 0);
    EXPECT_EQ(rows[0].magicNumber, rows[1].tragicNumber);
}

// ---------- 포스트시즌 ----------

TEST(League_Postseason, KboBracketFlow)
{
    const auto& fmt = Pack().leagues[0].postseason;
    const auto seeds = Teams(5);
    auto s = InitBracket(fmt, seeds);
    EXPECT_TRUE(s[0].ready);
    EXPECT_FALSE(s[1].ready);
    EXPECT_EQ(s[0].higher, TeamId(3));
    EXPECT_EQ(s[0].winsHigher, 1); // 1승 어드밴티지
    EXPECT_EQ(HomeTeamForGame(fmt.rounds[0], s[0], 0), TeamId(3));
    // WC 1차전 무승부 → 4위 진출
    RecordSeriesGame(fmt.rounds[0], s[0], TeamId{});
    EXPECT_TRUE(s[0].done);
    EXPECT_EQ(s[0].winner, TeamId(3));
    ResolveParticipants(fmt, seeds, s);
    ASSERT_TRUE(s[1].ready);
    EXPECT_EQ(s[1].higher, TeamId(2));
    EXPECT_EQ(s[1].lower, TeamId(3));
    // 준PO: 무승부는 승수에 포함되지 않음
    RecordSeriesGame(fmt.rounds[1], s[1], TeamId{});
    EXPECT_FALSE(s[1].done);
    for (int i = 0; i < 3; ++i) {
        RecordSeriesGame(fmt.rounds[1], s[1], TeamId(3));
    }
    EXPECT_TRUE(s[1].done);
    EXPECT_EQ(s[1].winner, TeamId(3));
    EXPECT_EQ(s[1].gamesPlayed, 4);
    // 예정 경기 수를 넘는 재경기는 마지막 예정 경기 구장
    EXPECT_EQ(HomeTeamForGame(fmt.rounds[1], s[1], 5), s[1].higher);
    ResolveParticipants(fmt, seeds, s);
    EXPECT_EQ(s[2].lower, TeamId(3));
    EXPECT_EQ(s[2].lowerSeed, 4);
    EXPECT_EQ(HomeTeamForGame(fmt.rounds[2], s[2], 2), TeamId(3)); // HHAAH
    for (int i = 0; i < 3; ++i) {
        RecordSeriesGame(fmt.rounds[2], s[2], TeamId(1));
    }
    ResolveParticipants(fmt, seeds, s);
    EXPECT_EQ(s[3].higher, TeamId(0));
    EXPECT_FALSE(Champion(s).IsValid());
    for (int i = 0; i < 4; ++i) {
        RecordSeriesGame(fmt.rounds[3], s[3], TeamId(1));
    }
    EXPECT_EQ(Champion(s), TeamId(1));
}

TEST(League_Postseason, WildCardLowerSeedMustWinTwice)
{
    const auto& fmt = Pack().leagues[0].postseason;
    auto s = InitBracket(fmt, Teams(5));
    RecordSeriesGame(fmt.rounds[0], s[0], TeamId(4));
    EXPECT_FALSE(s[0].done);
    RecordSeriesGame(fmt.rounds[0], s[0], TeamId(4));
    EXPECT_TRUE(s[0].done);
    EXPECT_EQ(s[0].winner, TeamId(4));
    ResolveParticipants(fmt, Teams(5), s);
    EXPECT_EQ(s[1].lowerSeed, 5);
}

} // namespace
