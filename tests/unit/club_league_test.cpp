#include "kbu/cards/club_league.hpp"
#include "kbu/match/events.hpp"
#include "kbu/rules/ruleset.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <tuple>
#include <map>
#include <set>

namespace {

using namespace kbu;
using namespace kbu::cards;

const std::filesystem::path kPack = std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/kbo_2026";

struct Env
{
    data::LoadedPack pack;
    Catalog catalog;
    rules::RuleSet rules;
    match::ModelParams params;
};

const Env& E()
{
    static const Env env = [] {
        Env e;
        auto p = data::LoadPack(kPack);
        EXPECT_TRUE(p.Ok());
        e.pack = std::move(p).Value();
        auto c = Catalog::Load(kPack);
        EXPECT_TRUE(c.Ok());
        e.catalog = std::move(c).Value();
        auto r = rules::ResolveRuleSet(e.pack, "KBO_2026");
        EXPECT_TRUE(r.Ok());
        e.rules = std::move(r).Value();
        auto m = match::LoadModelParams(e.pack);
        EXPECT_TRUE(m.Ok());
        e.params = m.Value();
        return e;
    }();
    return env;
}

LeagueSim Sim()
{
    return LeagueSim{E().pack, E().catalog, E().rules, E().params};
}

Club NewClub(std::uint64_t seed = 11)
{
    auto club = StartClub(E().catalog, "kbo:team_lg", "시험 클럽", 0x18212B, "kbo:stadium_jamsil", seed);
    EXPECT_TRUE(club.Ok());
    return std::move(club).Value();
}

// 화면이 하는 것처럼 내 경기를 자동으로 친다
match::GameSummary PlayMine(const Club& club)
{
    const auto m = NextLeagueMatch(club.league);
    EXPECT_TRUE(m.has_value());
    auto game = MakeClubGame(E().pack, E().catalog, LeagueSide(club.league, club, m->away), LeagueSide(club.league, club, m->home),
                             LeagueStadium(club, *m), m->seed);
    EXPECT_TRUE(game.Ok()) << (game.Ok() ? "" : game.GetError().message);
    const rules::RuleSet rules = LeagueRules(club.league, E().rules, m->postseason);
    match::StatisticalModel model(game.Value().pack, E().params);
    match::MatchEngine engine(game.Value().pack, rules, model, E().params);
    match::EventLog log;
    auto r = engine.Play(game.Value().setup, &log);
    EXPECT_TRUE(r.Ok()) << (r.Ok() ? "" : r.GetError().message);
    return r.Ok() ? r.Value() : match::GameSummary{};
}

// 리그를 끝까지 (경기 수 상한으로 멈춤)
int PlayOut(Club& club)
{
    int games = 0;
    while (club.league.active && games < 60) {
        const match::GameSummary s = PlayMine(club);
        auto out = FinishLeagueGame(club, Sim(), s, true);
        EXPECT_TRUE(out.Ok()) << (out.Ok() ? "" : out.GetError().message);
        if (!out.Ok()) {
            break;
        }
        ++games;
    }
    return games;
}

// 일정: 10팀, 라운드마다 모든 팀이 한 경기, 팀당 정해진 경기 수, 18경기면 모든 상대와 홈·원정 한 번씩
TEST(Cards_League, ScheduleIsFair)
{
    for (const int length : {9, 18}) {
        Club club = NewClub();
        ASSERT_TRUE(StartLeague(club, E().catalog, length, 9).Ok());
        const League& l = club.league;
        ASSERT_EQ(l.teams.size(), 10u);
        EXPECT_EQ(l.schedule.size(), static_cast<std::size_t>(length * 5));
        std::set<std::string> orgs;
        for (const LeagueTeam& t : l.teams) {
            orgs.insert(t.org);
        }
        EXPECT_EQ(orgs.size(), 10u); // 구단이 겹치지 않는다
        std::map<int, int> games;
        std::map<int, int> homes;
        std::map<std::pair<int, int>, int> met;
        for (int r = 0; r < length; ++r) {
            std::set<int> seen;
            for (const LeagueGame& g : l.schedule) {
                if (g.round != r) {
                    continue;
                }
                EXPECT_TRUE(seen.insert(g.away).second);
                EXPECT_TRUE(seen.insert(g.home).second);
                ++games[g.away];
                ++games[g.home];
                ++homes[g.home];
                ++met[{std::min(g.away, g.home), std::max(g.away, g.home)}];
            }
            EXPECT_EQ(seen.size(), 10u);
        }
        for (int t = 0; t < 10; ++t) {
            EXPECT_EQ(games[t], length);
            if (length == 18) {
                EXPECT_EQ(homes[t], 9);
            }
            else {
                EXPECT_GE(homes[t], 4); // 9경기면 홈 4~5번
                EXPECT_LE(homes[t], 5);
            }
        }
        for (const auto& [pair, n] : met) {
            EXPECT_EQ(n, length == 18 ? 2 : 1);
        }
        // AI 팀은 내 팀 점수 ±4 근처, 모두 경기에 나갈 수 있는 편성
        const double mine = TeamScore(E().catalog, club.lineup);
        for (std::size_t t = 1; t < l.teams.size(); ++t) {
            EXPECT_NEAR(l.teams[t].score, mine, 6.0) << l.teams[t].org;
            Club temp;
            for (const std::string& id : l.teams[t].lineup.order) {
                ++temp.owned[id];
            }
            for (const auto* list : {&l.teams[t].lineup.bench}) {
                for (const std::string& id : *list) {
                    ++temp.owned[id];
                }
            }
            for (const std::string& id : l.teams[t].lineup.rotation) {
                ++temp.owned[id];
            }
            for (const std::string& id : l.teams[t].lineup.bullpen) {
                ++temp.owned[id];
            }
            temp.lineup = l.teams[t].lineup;
            EXPECT_TRUE(CheckLineup(E().catalog, temp).empty()) << l.teams[t].org;
        }
    }
}

// 시드가 달라도 9경기 리그의 홈 경기는 팀마다 4~5번
TEST(Cards_League, HomeGamesBalancedForAnySeed)
{
    Club club = NewClub();
    for (int k = 0; k < 30; ++k) {
        club.league = League{};
        club.leagues = k;
        ASSERT_TRUE(StartLeague(club, E().catalog, 9, 3).Ok());
        std::map<int, int> homes;
        for (const LeagueGame& g : club.league.schedule) {
            ++homes[g.home];
        }
        for (int t = 0; t < 10; ++t) {
            EXPECT_GE(homes[t], 4) << "리그 " << k << " 팀 " << t;
            EXPECT_LE(homes[t], 5) << "리그 " << k << " 팀 " << t;
        }
    }
}

TEST(Cards_League, RejectsBadStart)
{
    Club club = NewClub();
    EXPECT_FALSE(StartLeague(club, E().catalog, 10, 9).Ok());
    EXPECT_FALSE(StartLeague(club, E().catalog, 9, 5).Ok());
    EXPECT_FALSE(StartLeague(club, E().catalog, 7, 3).Ok()); // 10구단이라 9경기(한 번씩)·18경기(두 번씩)만
    ASSERT_TRUE(StartLeague(club, E().catalog, 9, 3).Ok());
    EXPECT_FALSE(StartLeague(club, E().catalog, 9, 3).Ok()); // 진행 중
    QuitLeague(club);
    EXPECT_FALSE(club.league.active);
    EXPECT_TRUE(StartLeague(club, E().catalog, 9, 3).Ok());
}

// 7경기 3이닝 리그를 끝까지: 순위·포스트시즌·순위 보상, 같은 시드면 같은 결과
TEST(Cards_League, PlaysToTheEnd)
{
    auto Run = [] {
        Club club = NewClub(21);
        EXPECT_TRUE(StartLeague(club, E().catalog, 9, 3).Ok());
        const std::int64_t xp0 = club.xp;
        const int games = PlayOut(club);
        return std::tuple{club, games, xp0};
    };
    auto [a, gamesA, xpA] = Run();
    auto [b, gamesB, xpB] = Run();
    const League& l = a.league;
    EXPECT_FALSE(l.active);
    EXPECT_TRUE(l.finished);
    EXPECT_EQ(l.phase, kLeagueDone);
    EXPECT_GE(l.place, 1);
    EXPECT_LE(l.place, 10);
    EXPECT_GE(gamesA, 9);
    EXPECT_LE(gamesA, 7 + 2 + 3 + 3 + 5 + 6); // 정규 7 + 와일드카드 2 + 준PO 3 + PO 3 + 한국시리즈 5 (+무승부 재경기 여유)
    // 정규시즌: 모든 경기를 쳤고 승패 합이 맞다
    int w = 0;
    int lo = 0;
    int t = 0;
    for (const LeagueTeam& x : l.teams) {
        w += x.wins;
        lo += x.losses;
        t += x.ties;
        EXPECT_EQ(x.wins + x.losses + x.ties, 9);
    }
    EXPECT_EQ(w, lo);
    EXPECT_EQ(t % 2, 0);
    for (const LeagueGame& g : l.schedule) {
        EXPECT_TRUE(g.played);
    }
    // 포스트시즌 사다리: 와일드카드 4·5위 (4위 1승 안고), 준PO 3위, PO 2위, 한국시리즈 1위가 앞 단계 승자를 기다린다
    ASSERT_EQ(l.standing.size(), 10u);
    ASSERT_EQ(l.series.size(), 4u);
    EXPECT_EQ(l.series[0].high, l.standing[3]);
    EXPECT_EQ(l.series[0].low, l.standing[4]);
    EXPECT_EQ(l.series[0].bonus, 1);
    EXPECT_EQ(l.series[0].need, 2);
    for (std::size_t i = 1; i < 4; ++i) {
        EXPECT_EQ(l.series[i].high, l.standing[3 - i]);
        EXPECT_EQ(l.series[i].low, l.series[i - 1].Winner());
        EXPECT_EQ(l.series[i].need, i == 3 ? 3 : 2);
        EXPECT_EQ(l.series[i].bonus, 0);
    }
    for (const LeagueSeries& s : l.series) {
        EXPECT_TRUE(s.Done());
    }
    // 와일드카드는 많아야 2경기 (4위가 한 번 이기거나 비기면 끝)
    EXPECT_LE(l.series[0].played, 2);
    // 순위 보상은 클럽에 들어갔다
    const GameReward prize = LeaguePrize(9, l.place);
    EXPECT_GE(a.xp - xpA, prize.xp);
    EXPECT_GE(a.packs[prize.pack], prize.packCount);
    // 결정론
    EXPECT_EQ(gamesA, gamesB);
    EXPECT_EQ(a.league.place, b.league.place);
    EXPECT_EQ(a.league.standing, b.league.standing);
    EXPECT_EQ(a.xp, b.xp);
    EXPECT_EQ(a.coins, b.coins);
    // 끝나면 새 리그를 열 수 있다
    EXPECT_TRUE(StartLeague(a, E().catalog, 9, 3).Ok());
}

// 리그 도중에 저장하고 읽어도 그대로 이어진다
TEST(Cards_League, SurvivesSaveAndLoad)
{
    Club club = NewClub(31);
    ASSERT_TRUE(StartLeague(club, E().catalog, 9, 3).Ok());
    for (int i = 0; i < 3; ++i) {
        ASSERT_TRUE(FinishLeagueGame(club, Sim(), PlayMine(club), true).Ok());
    }
    const auto file = std::filesystem::temp_directory_path() / "kbu_league_test.json";
    ASSERT_TRUE(SaveClub(file, club).Ok());
    auto back = LoadClub(file);
    ASSERT_TRUE(back.Ok());
    const League& a = club.league;
    const League& b = back.Value().league;
    EXPECT_EQ(b.active, a.active);
    EXPECT_EQ(b.seed, a.seed);
    EXPECT_EQ(b.round, 3);
    EXPECT_EQ(back.Value().leagues, club.leagues);
    ASSERT_EQ(b.teams.size(), a.teams.size());
    for (std::size_t i = 0; i < a.teams.size(); ++i) {
        EXPECT_EQ(b.teams[i].org, a.teams[i].org);
        EXPECT_EQ(b.teams[i].wins, a.teams[i].wins);
        EXPECT_EQ(b.teams[i].runsFor, a.teams[i].runsFor);
        EXPECT_EQ(b.teams[i].rest, a.teams[i].rest);
        EXPECT_EQ(b.teams[i].lineup.bullpen, a.teams[i].lineup.bullpen);
        EXPECT_EQ(b.teams[i].rotationSlot, a.teams[i].rotationSlot);
    }
    ASSERT_EQ(b.schedule.size(), a.schedule.size());
    for (std::size_t i = 0; i < a.schedule.size(); ++i) {
        EXPECT_EQ(b.schedule[i].played, a.schedule[i].played);
        EXPECT_EQ(b.schedule[i].homeRuns, a.schedule[i].homeRuns);
    }
    // 읽은 클럽으로 이어서 끝까지 쳐도 원래 클럽과 결과가 같다
    Club c = back.Value();
    PlayOut(club);
    PlayOut(c);
    EXPECT_EQ(c.league.place, club.league.place);
    EXPECT_EQ(c.league.standing, club.league.standing);
    std::filesystem::remove(file);
}

// 많이 던진 불펜 투수는 다음 경기를 쉬고, 그 경기에 나오지 않는다
TEST(Cards_League, TiredRelieversRest)
{
    Club club = NewClub(41);
    ASSERT_TRUE(StartLeague(club, E().catalog, 18, 9).Ok());
    int checked = 0;
    for (int i = 0; i < 8 && club.league.active; ++i) {
        const auto m = NextLeagueMatch(club.league);
        ASSERT_TRUE(m.has_value());
        const CardSide mine = LeagueSide(club.league, club, 0);
        EXPECT_LE(mine.resting.size(), 4u);
        const match::GameSummary s = PlayMine(club);
        if (!mine.resting.empty()) {
            // 쉬는 투수는 공을 던지지 않았다 (원정 27장, 홈 27장 순서로 팩 끝에 붙는다)
            const std::size_t base = E().pack.players.size() + (m->home == 0 ? 27 : 0);
            const Lineup& l = club.lineup;
            for (const match::PitcherUsage& u : s.usage) {
                if (u.pitcher.value >= base && u.pitcher.value < base + 27 && u.pitcher.value - base >= 19) {
                    const std::string& card = l.bullpen[u.pitcher.value - base - 19];
                    EXPECT_EQ(std::count(mine.resting.begin(), mine.resting.end(), card), 0) << card;
                }
            }
            ++checked;
        }
        ASSERT_TRUE(FinishLeagueGame(club, Sim(), s, true).Ok());
    }
    EXPECT_GT(checked, 0); // 8경기 동안 쉰 투수가 한 번은 나온다
}

// 최종 순위는 사다리에서 진 단계로 정한다: 한국시리즈 승자 1, 진 팀 2, PO 3, 준PO 4, 와일드카드 5, 나머지는 정규시즌 순위
TEST(Cards_League, PlaceFollowsLadder)
{
    std::set<int> seen;
    for (std::uint64_t seed = 51; seed < 57; ++seed) {
        Club club = NewClub(seed);
        ASSERT_TRUE(StartLeague(club, E().catalog, 9, 3).Ok());
        PlayOut(club);
        const League& l = club.league;
        ASSERT_EQ(l.phase, kLeagueDone);
        ASSERT_EQ(l.series.size(), 4u);
        int expect = static_cast<int>(std::find(l.standing.begin(), l.standing.end(), 0) - l.standing.begin()) + 1;
        if (l.series[3].Winner() == 0) {
            expect = 1;
        }
        else {
            for (int i = 3; i >= 0; --i) {
                if (l.series[static_cast<std::size_t>(i)].Loser() == 0) {
                    expect = 5 - i;
                    break;
                }
            }
        }
        EXPECT_EQ(l.place, expect) << seed;
        seen.insert(l.place);
    }
    EXPECT_GE(seen.size(), 2u);
}

// 예전 4팀 방식으로 저장된 포스트시즌은 정규시즌 순위로 와일드카드부터 다시 시작한다
TEST(Cards_League, OldPostseasonSaveStartsLadder)
{
    Club club = NewClub(61);
    ASSERT_TRUE(StartLeague(club, E().catalog, 9, 3).Ok());
    for (int i = 0; i < 9; ++i) {
        ASSERT_TRUE(FinishLeagueGame(club, Sim(), PlayMine(club), true).Ok());
    }
    ASSERT_GE(club.league.phase, 1);
    const auto file = std::filesystem::temp_directory_path() / "kbu_league_old.json";
    ASSERT_TRUE(SaveClub(file, club).Ok());
    std::string text;
    {
        std::ifstream in(file, std::ios::binary);
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const auto at = text.find("\"post\": 2");
    ASSERT_NE(at, std::string::npos);
    text.replace(at, 9, "\"post\": 0");
    if (club.league.active) { // 내 순위에 따라 단계가 달라지므로 예전 방식의 준결승(1단계) 저장으로 맞춘다
        const std::string phase = "\"phase\": " + std::to_string(club.league.phase);
        const auto where = text.rfind(phase, at);
        ASSERT_NE(where, std::string::npos);
        text.replace(where, phase.size(), "\"phase\": 1");
    }
    {
        std::ofstream out(file, std::ios::binary);
        out << text;
    }
    auto back = LoadClub(file);
    ASSERT_TRUE(back.Ok());
    const League& b = back.Value().league;
    if (club.league.active) {
        EXPECT_EQ(b.phase, 1);
        ASSERT_EQ(b.series.size(), 1u);
        EXPECT_EQ(b.series[0].high, b.standing[3]);
        EXPECT_EQ(b.series[0].low, b.standing[4]);
        EXPECT_EQ(b.series[0].highWins, 1);
    }
    else {
        EXPECT_EQ(b.phase, kLeagueDone);
    }
    std::filesystem::remove(file);
}

TEST(Cards_League, PrizeTable)
{
    // 반복 미션 합: 포스트시즌 일반 팩 1, 한국시리즈 진출 +3, 우승 +10 (2026-12-24)
    EXPECT_EQ(LeaguePrize(9, 1).pack, "normal");
    EXPECT_EQ(LeaguePrize(9, 1).packCount, 14);
    EXPECT_EQ(LeaguePrize(9, 2).packCount, 4);
    EXPECT_EQ(LeaguePrize(9, 3).packCount, 1);
    EXPECT_EQ(LeaguePrize(9, 5).packCount, 1); // 와일드카드에서 진 5위도 포스트시즌 진출
    EXPECT_EQ(LeaguePrize(9, 6).packCount, 0);
    EXPECT_EQ(LeaguePrize(18, 1).packCount, 14);
    EXPECT_EQ(LeaguePrize(9, 1).xp, 0);
}

TEST(Cards_League, MiniMissionsRepeatAndFirst)
{
    EXPECT_EQ(MiniMissions().size(), 20u);
    Club club = NewClub(71);
    const auto xp0 = club.xp;
    const int rare0 = club.packs["tier_rare"];
    const int normal0 = club.packs["normal"];
    std::vector<MiniGot> got;
    MiniStats add;
    add[MiniStat::Hits] = 50;
    AddMini(club, add, got);
    // 시즌 안타 45마다 레어 1, 처음 안타 30 일반 1
    EXPECT_EQ(club.packs["tier_rare"] - rare0, 1);
    EXPECT_EQ(club.packs["normal"] - normal0, 1);
    EXPECT_EQ(got.size(), 2u);
    got.clear();
    AddMini(club, add, got); // 안타 100: 모든 리그 100마다 레어 3, 시즌 90 → 45마다 한 번 더
    EXPECT_EQ(club.packs["tier_rare"] - rare0, 1 + 1 + 3);
    EXPECT_EQ(club.packs["normal"] - normal0, 1); // 처음 보상은 다시 주지 않는다
    // 새 시즌: 시즌 기록만 지운다
    ResetMiniSeason(club);
    EXPECT_EQ(MiniCount(club, MiniStat::Hits, true), 0);
    EXPECT_EQ(MiniCount(club, MiniStat::Hits, false), 100);
    // 세이브 3 은 시즌마다 한 번
    MiniStats sv;
    sv[MiniStat::Saves] = 3;
    got.clear();
    AddMini(club, sv, got);
    AddMini(club, sv, got);
    EXPECT_EQ(got.size(), 1u);
    ResetMiniSeason(club);
    AddMini(club, sv, got);
    EXPECT_EQ(got.size(), 2u);
    // 처음 7승: XP 7,000 + 코인 500, 5승마다 일반 팩
    MiniStats w;
    w[MiniStat::Wins] = 7;
    const auto coins0 = club.coins;
    got.clear();
    AddMini(club, w, got);
    EXPECT_EQ(club.xp - xp0, 7000);
    EXPECT_EQ(club.coins - coins0, 500);
    EXPECT_EQ(got.size(), 2u);
}

TEST(Cards_League, MiniMissionsFromBoxScore)
{
    Club club = NewClub(81);
    ASSERT_TRUE(StartLeague(club, E().catalog, 9, 3).Ok());
    int wins = 0;
    int hits = 0;
    int got = 0;
    for (int games = 0; club.league.active && games < 60; ++games) {
        const auto m = NextLeagueMatch(club.league);
        ASSERT_TRUE(m.has_value());
        auto game = MakeClubGame(E().pack, E().catalog, LeagueSide(club.league, club, m->away), LeagueSide(club.league, club, m->home),
                                 LeagueStadium(club, *m), m->seed);
        ASSERT_TRUE(game.Ok());
        match::StatisticalModel model(game.Value().pack, E().params);
        match::MatchEngine engine(game.Value().pack, LeagueRules(club.league, E().rules, m->postseason), model, E().params);
        match::EventLog log;
        auto r = engine.Play(game.Value().setup, &log);
        ASSERT_TRUE(r.Ok());
        const match::BoxScore box = match::BuildBoxScore(log.events);
        const int side = m->home == 0 ? match::kHome : match::kAway;
        hits += MiniStatsOf(box, side)[MiniStat::Hits];
        const bool won = (side == match::kHome ? r.Value().homeRuns > r.Value().awayRuns : r.Value().awayRuns > r.Value().homeRuns);
        wins += won ? 1 : 0;
        auto out = FinishLeagueGame(club, Sim(), r.Value(), false, true, &box);
        ASSERT_TRUE(out.Ok());
        got += static_cast<int>(out.Value().missions.size());
    }
    EXPECT_FALSE(club.league.active);
    EXPECT_GT(hits, 0);
    EXPECT_EQ(MiniCount(club, MiniStat::Hits, true), hits);
    EXPECT_EQ(MiniCount(club, MiniStat::Wins, false), wins);
    EXPECT_EQ(MiniCount(club, MiniStat::AllStarWins, false), wins); // 처음 난이도는 올스타
    EXPECT_EQ(MiniCount(club, MiniStat::Postseason, true), club.league.place <= kLeaguePlayoffTeams ? 1 : 0);
    EXPECT_EQ(MiniCount(club, MiniStat::KoreanSeries, true), club.league.place <= 2 ? 1 : 0);
    EXPECT_EQ(MiniCount(club, MiniStat::Champion, true), club.league.place == 1 ? 1 : 0);
    EXPECT_GT(got, 0);
    // 새 리그는 시즌 기록을 지운다
    ASSERT_TRUE(StartLeague(club, E().catalog, 9, 3).Ok());
    EXPECT_EQ(MiniCount(club, MiniStat::Hits, true), 0);
    EXPECT_EQ(MiniCount(club, MiniStat::Wins, false), wins);
}

} // namespace
