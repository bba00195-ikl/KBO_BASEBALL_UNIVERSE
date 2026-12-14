#include "kbu/match/box_score.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/random/rng.hpp"
#include "../rules/rules_fixture.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>

namespace kbu::test {
namespace {

struct SimEnv
{
    rules::RuleSet rs;
    ModelParams params;
};

const SimEnv& Env()
{
    static const SimEnv env = [] {
        auto rs = rules::ResolveRuleSet(TestPack(), "KBO_2026");
        KBU_ASSERT(rs.Ok());
        auto mp = LoadModelParams(TestPack());
        KBU_ASSERT(mp.Ok());
        return SimEnv{std::move(rs).Value(), mp.Value()};
    }();
    return env;
}

GameSetup MakeSetup(std::uint64_t seed, std::size_t gameIndex)
{
    const auto teams = TestPack().TopTeams();
    const std::size_t a = gameIndex % teams.size();
    const std::size_t h = (gameIndex / teams.size() + 1 + a) % teams.size();
    GameSetup s;
    s.away.team = teams[a];
    s.home.team = teams[h == a ? (a + 1) % teams.size() : h];
    s.away.rotationSlot = static_cast<int>(gameIndex % 5);
    s.home.rotationSlot = static_cast<int>((gameIndex + 2) % 5);
    s.seed = random::DeriveSeed(seed, gameIndex);
    return s;
}

TEST(Sim_Engine, PlaysManyGamesWithoutError)
{
    const auto& env = Env();
    StatisticalModel model(TestPack(), env.params);
    MatchEngine engine(TestPack(), env.rs, model, env.params);
    double runs = 0, pa = 0, ab = 0, h = 0, d2 = 0, d3 = 0, hr = 0, bb = 0, hbp = 0, so = 0, sf = 0, sb = 0, cs = 0, err = 0;
    double pitches = 0, minutes = 0;
    int games = 0;
    for (std::size_t g = 0; g < 200; ++g) {
        EventLog log;
        auto r = engine.Play(MakeSetup(77, g), &log);
        ASSERT_TRUE(r.Ok()) << "game " << g << ": " << r.GetError().message;
        const BoxScore box = BuildBoxScore(log.events);
        const auto issues = CheckConsistency(box, log.events);
        ASSERT_TRUE(issues.empty()) << "game " << g << ": " << issues.front();
        runs += r.Value().awayRuns + r.Value().homeRuns;
        pitches += r.Value().totalPitches;
        minutes += r.Value().durationMin;
        for (const auto& b : box.batters) {
            pa += b.pa; ab += b.ab; h += b.h; d2 += b.d2; d3 += b.d3; hr += b.hr; bb += b.bb + b.ibb; hbp += b.hbp;
            so += b.so; sf += b.sf; sb += b.sb; cs += b.cs;
        }
        err += box.teams[0].errors + box.teams[1].errors;
        ++games;
    }
    const double tg = 2.0 * games;
    std::printf("[sim] R/G=%.2f AVG=%.3f OBP=%.3f SLG=%.3f K%%=%.1f BB%%=%.1f HR/G=%.2f 2B/G=%.2f 3B/G=%.2f\n",
                runs / tg, h / ab, (h + bb + hbp) / (ab + bb + hbp + sf), (h + d2 + 2 * d3 + 3 * hr) / ab,
                100 * so / pa, 100 * bb / pa, hr / tg, d2 / tg, d3 / tg);
    std::printf("[sim] SB/G=%.2f CS/G=%.2f E/G=%.2f P/G=%.1f time=%.0fmin PA/G=%.1f\n", sb / tg, cs / tg, err / tg,
                pitches / tg, minutes / games, pa / tg);
}

TEST(Sim_Engine, SameSeedSameEvents)
{
    const auto& env = Env();
    StatisticalModel model(TestPack(), env.params);
    MatchEngine engine(TestPack(), env.rs, model, env.params);
    EventLog a;
    EventLog b;
    ASSERT_TRUE(engine.Play(MakeSetup(5, 3), &a).Ok());
    ASSERT_TRUE(engine.Play(MakeSetup(5, 3), &b).Ok());
    ASSERT_EQ(a.events.size(), b.events.size());
    for (std::size_t i = 0; i < a.events.size(); ++i) {
        ASSERT_EQ(a.events[i].type, b.events[i].type) << i;
        ASSERT_EQ(a.events[i].snap.scoreAway, b.events[i].snap.scoreAway) << i;
    }
}

// 서스펜디드: 같은 구성으로 처음부터 재현해 중단 타석부터 이어 치르면, 강우 판정만 다른 같은 경기가 된다
// (강우 판정은 전용 Weather 스트림이라 다른 판정의 난수 순서를 바꾸지 않는다)
TEST(Sim_Engine, SuspendedGameResumesDeterministically)
{
    const auto& env = Env();
    StatisticalModel model(TestPack(), env.params);
    MatchEngine engine(TestPack(), env.rs, model, env.params);
    int checked = 0;
    for (std::size_t g = 0; g < 60 && checked < 3; ++g) {
        GameSetup s = MakeSetup(31, g);
        s.rainStopPerPa = 0.03;
        s.suspendedOnly = true;
        EventLog first;
        auto a = engine.Play(s, &first);
        ASSERT_TRUE(a.Ok()) << a.GetError().message;
        if (!a.Value().suspended) {
            continue;
        }
        EXPECT_GT(a.Value().suspendedAtPa, 0);
        GameSetup resume = s;
        resume.resumeAfterPa = a.Value().suspendedAtPa;
        resume.rainStopPerPa = 1e-12; // 재개 뒤에는 더 중단되지 않게 (판정 자체는 계속 한다)
        EventLog resumed;
        auto b = engine.Play(resume, &resumed);
        ASSERT_TRUE(b.Ok()) << b.GetError().message;
        ASSERT_FALSE(b.Value().suspended);
        GameSetup plain = s;
        plain.rainStopPerPa = 0.0;
        plain.suspendedOnly = false;
        EventLog full;
        auto c = engine.Play(plain, &full);
        ASSERT_TRUE(c.Ok());
        EXPECT_EQ(EventHash(resumed.events), EventHash(full.events)) << "game " << g;
        EXPECT_EQ(b.Value().awayRuns, c.Value().awayRuns);
        EXPECT_EQ(b.Value().homeRuns, c.Value().homeRuns);
        ++checked;
    }
    EXPECT_EQ(checked, 3);
}

// 강우 중단: 정식 경기 성립 전이면 노게임, 성립 후면 강우 콜드 (05 §5)
TEST(Sim_Engine, RainStopsGivesNoGameOrCalledGame)
{
    const auto& env = Env();
    StatisticalModel model(TestPack(), env.params);
    MatchEngine engine(TestPack(), env.rs, model, env.params);
    int noGame = 0;
    int called = 0;
    for (std::size_t g = 0; g < 80; ++g) {
        GameSetup s = MakeSetup(41, g);
        s.rainStopPerPa = 0.02;
        EventLog log;
        auto r = engine.Play(s, &log);
        ASSERT_TRUE(r.Ok()) << r.GetError().message;
        const auto& sum = r.Value();
        if (sum.noGame) {
            ++noGame;
            EXPECT_LT(sum.innings, env.rs.game.calledGameMinInnings + 1);
        } else if (sum.called) {
            ++called;
            EXPECT_GE(sum.innings, env.rs.game.calledGameMinInnings);
            const BoxScore box = BuildBoxScore(log.events);
            const auto issues = CheckConsistency(box, log.events);
            EXPECT_TRUE(issues.empty()) << (issues.empty() ? "" : issues.front());
        }
    }
    EXPECT_GT(noGame, 0);
    EXPECT_GT(called, 0);
}

// 투수가 모두 소진되고 투수가 다쳐 반드시 바꿔야 하면 벤치 야수가 마운드에 오른다
TEST(Sim_Engine, PositionPlayerPitchesWhenNoPitcherLeft)
{
    const auto& env = Env();
    // 유니버스가 하는 것처럼 야수에게 비상 투구 능력(직구)을 준 팩
    data::LoadedPack pack = TestPack();
    const auto ff = pack.FindPitchType("FF");
    ASSERT_TRUE(ff.has_value());
    for (auto& pl : pack.players) {
        if (pl.role == domain::RegisteredRole::Fielder && pl.arsenal.empty()) {
            pl.arsenal.push_back(domain::PitchSkill{*ff, 20});
            pl.fastballKmh = 125.0;
        }
    }
    StatisticalModel model(pack, env.params);
    MatchEngine engine(pack, env.rs, model, env.params);
    bool sawFielderPitching = false;
    for (std::size_t g = 0; g < 20 && !sawFielderPitching; ++g) {
        GameSetup s = MakeSetup(53, g);
        // 홈 팀: 선발 1명 빼고 투수 전원 출전 불가
        const auto plan = BuildTeamPlan(TestPack(), s.home.team, {}, s.home.rotationSlot, true);
        for (PlayerId id : TestPack().GetTeam(s.home.team).roster) {
            if (TestPack().GetPlayer(id).role == domain::RegisteredRole::Pitcher && id != plan.lineup.pitcher) {
                s.home.unavailable.push_back(id);
            }
        }
        std::sort(s.home.unavailable.begin(), s.home.unavailable.end());
        s.injuries.enabled = true;
        s.injuries.pitchingPerPitch = 0.01;
        EventLog log;
        auto r = engine.Play(s, &log);
        ASSERT_TRUE(r.Ok()) << r.GetError().message;
        for (const auto& e : log.events) {
            if (e.type != EventType::Substitution) {
                continue;
            }
            const auto& d = std::get<SubstitutionData>(e.data);
            if (d.kind == SubKind::Pitcher && d.team == kHome &&
                TestPack().GetPlayer(d.in).role != domain::RegisteredRole::Pitcher) {
                sawFielderPitching = true;
            }
        }
        const BoxScore box = BuildBoxScore(log.events);
        const auto issues = CheckConsistency(box, log.events);
        EXPECT_TRUE(issues.empty()) << (issues.empty() ? "" : issues.front());
    }
    EXPECT_TRUE(sawFielderPitching);
}

} // namespace
} // namespace kbu::test
