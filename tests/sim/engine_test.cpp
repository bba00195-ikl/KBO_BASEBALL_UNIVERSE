#include "kbu/match/box_score.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/random/rng.hpp"
#include "../rules/rules_fixture.hpp"

#include <gtest/gtest.h>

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
    const auto& teams = TestPack().teams;
    const std::size_t a = gameIndex % teams.size();
    const std::size_t h = (gameIndex / teams.size() + 1 + a) % teams.size();
    GameSetup s;
    s.away.team = teams[a].id;
    s.home.team = teams[h == a ? (a + 1) % teams.size() : h].id;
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

} // namespace
} // namespace kbu::test
