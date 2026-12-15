// 직접 플레이 (18 §1.2): 통로 동일성, 입력 분포 일치, 입력 단조성, InteractiveGame (Step 방식)
#include "kbu/detmath/detmath.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/match/interactive.hpp"
#include "kbu/random/rng.hpp"
#include "../rules/rules_fixture.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <thread>

namespace kbu::test {
namespace {

namespace dm = kbu::detmath;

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

// 시험용 사람: AI 결정을 그대로 따르고, 입력만 정해진 방식으로 만든다
class ScriptedHuman : public IHumanController
{
public:
    enum class Mode
    {
        Neutral,   // 보정 0 (통로 동일성)
        Reference, // AI 기준 입력 분포 (보정 기댓값 0)
        Fixed,     // 고정 입력
    };

    explicit ScriptedHuman(Mode m, std::uint64_t seed = 1) : mode(m), rng(seed) {}

    bool pitch = true;
    bool bat = true;
    double meter = 0.75;
    double timingMs = 0.0;
    SwingType swingType = SwingType::Normal;
    int pitchPrompts = 0;
    int swingPrompts = 0;

    bool ControlsPitching(const GameState&, int) override { return pitch; }
    bool ControlsBatting(const GameState&, int) override { return bat; }

    HumanPitch ChoosePitch(const PitchPrompt& p) override
    {
        ++pitchPrompts;
        HumanPitch h;
        h.decision = p.suggestion;
        h.input.neutral = mode == Mode::Neutral;
        h.input.meterQuality = mode == Mode::Fixed ? meter : 0.75;
        return h;
    }

    HumanSwing ChooseSwing(const SwingPrompt& p) override
    {
        ++swingPrompts;
        HumanSwing h;
        h.choice = p.aiChoice;
        h.input.neutral = mode == Mode::Neutral;
        h.input.type = swingType;
        if (mode == Mode::Reference) {
            h.input.timingMs = rng.Normal(0.0, 40.0); // E[(t/40)^2] = 1 → 컨택·타구 속도 보정 기댓값 0
        } else if (mode == Mode::Fixed) {
            h.input.timingMs = timingMs;
        }
        return h;
    }

private:
    Mode mode;
    random::Rng rng;
};

struct Totals
{
    double games = 0, runs = 0, pa = 0, ab = 0, h = 0, hr = 0, bb = 0, so = 0, hbp = 0, sf = 0;
    double swings = 0, whiffs = 0, ev = 0, bip = 0;

    void Add(const GameSummary& s, const std::vector<GameEvent>& events)
    {
        games += 1;
        runs += s.awayRuns + s.homeRuns;
        const BoxScore box = BuildBoxScore(events);
        for (const auto& b : box.batters) {
            pa += b.pa; ab += b.ab; h += b.h; hr += b.hr; bb += b.bb + b.ibb; so += b.so; hbp += b.hbp; sf += b.sf;
        }
        for (const auto& e : events) {
            if (e.type == EventType::PitchResult) {
                const auto& d = std::get<PitchResultData>(e.data);
                const bool sw = d.call == PitchCall::SwingingStrike || d.call == PitchCall::Foul ||
                                d.call == PitchCall::FoulTip || d.call == PitchCall::InPlay;
                swings += sw ? 1 : 0;
                whiffs += d.call == PitchCall::SwingingStrike ? 1 : 0;
            } else if (e.type == EventType::BattedBall) {
                ev += std::get<BattedBallData>(e.data).exitVeloKmh;
                bip += 1;
            }
        }
    }
    double RunsPerTeamGame() const { return runs / (2.0 * games); }
    double Avg() const { return h / ab; }
    double KRate() const { return so / pa; }
    double BbRate() const { return bb / pa; }
    double HrRate() const { return hr / pa; }
    double WhiffRate() const { return whiffs / swings; }
    double MeanEv() const { return ev / bip; }
    double Obp() const { return (h + bb + hbp) / (ab + bb + hbp + sf); }
};

Totals PlayGames(std::uint64_t seed, int games, IHumanController* human)
{
    const auto& env = Env();
    StatisticalModel model(TestPack(), env.params);
    MatchEngine engine(TestPack(), env.rs, model, env.params);
    Totals t;
    for (int g = 0; g < games; ++g) {
        GameSetup s = MakeSetup(seed, static_cast<std::size_t>(g));
        s.human = human;
        EventLog log;
        auto r = engine.Play(s, &log);
        KBU_ASSERT_MSG(r.Ok(), "경기 실패");
        const auto issues = CheckConsistency(BuildBoxScore(log.events), log.events);
        KBU_ASSERT_MSG(issues.empty(), "정합성 오류");
        t.Add(r.Value(), log.events);
    }
    return t;
}

// 완료 조건 1: 중립 입력 = 자동 경기 (이벤트 해시 동일)
TEST(Human_Play, NeutralInputMatchesAutoSimulationExactly)
{
    const auto& env = Env();
    StatisticalModel model(TestPack(), env.params);
    MatchEngine engine(TestPack(), env.rs, model, env.params);
    for (std::size_t g = 0; g < 25; ++g) {
        EventLog autoLog;
        ASSERT_TRUE(engine.Play(MakeSetup(91, g), &autoLog).Ok());
        ScriptedHuman human(ScriptedHuman::Mode::Neutral);
        GameSetup s = MakeSetup(91, g);
        s.human = &human;
        EventLog humanLog;
        ASSERT_TRUE(engine.Play(s, &humanLog).Ok());
        EXPECT_GT(human.pitchPrompts, 100);
        EXPECT_GT(human.swingPrompts, 100);
        EXPECT_EQ(EventHash(humanLog.events), EventHash(autoLog.events)) << "game " << g;
    }
}

// 완료 조건 2 (축소판): AI 기준 입력 분포의 리그 지표가 자동 경기와 보정 허용 오차 안에서 같다.
// 전체 판정(1,000경기 이상, 허용 오차 절반)은 `kbu inputcheck` 로 한다.
TEST(Human_Play, ReferenceInputDistributionMatchesAuto)
{
    const int games = 240;
    const Totals a = PlayGames(404, games, nullptr);
    ScriptedHuman human(ScriptedHuman::Mode::Reference, 7);
    const Totals h = PlayGames(404, games, &human);
    std::printf("[input] auto R/G=%.2f AVG=%.3f K%%=%.1f BB%%=%.1f HR%%=%.2f whiff=%.3f EV=%.1f\n",
                a.RunsPerTeamGame(), a.Avg(), 100 * a.KRate(), 100 * a.BbRate(), 100 * a.HrRate(), a.WhiffRate(),
                a.MeanEv());
    std::printf("[input] ref  R/G=%.2f AVG=%.3f K%%=%.1f BB%%=%.1f HR%%=%.2f whiff=%.3f EV=%.1f\n",
                h.RunsPerTeamGame(), h.Avg(), 100 * h.KRate(), 100 * h.BbRate(), 100 * h.HrRate(), h.WhiffRate(),
                h.MeanEv());
    EXPECT_NEAR(h.RunsPerTeamGame(), a.RunsPerTeamGame(), 0.30);
    EXPECT_NEAR(h.Avg(), a.Avg(), 0.010);
    EXPECT_NEAR(h.KRate(), a.KRate(), 0.015);
    EXPECT_NEAR(h.WhiffRate(), a.WhiffRate(), 0.015);
    EXPECT_NEAR(h.MeanEv(), a.MeanEv(), 1.0);
}

// 완료 조건 3: 투구 미터 품질이 좋을수록 볼넷·출루 허용이 줄어든다
TEST(Human_Play, BetterMeterMeansBetterControl)
{
    auto run = [](double q) {
        ScriptedHuman human(ScriptedHuman::Mode::Fixed);
        human.bat = false;
        human.meter = q;
        return PlayGames(515, 120, &human);
    };
    const Totals bad = run(0.15);
    const Totals ref = run(0.75);
    const Totals good = run(1.0);
    EXPECT_GT(bad.BbRate(), ref.BbRate());
    EXPECT_GT(ref.BbRate(), good.BbRate());
    EXPECT_GT(bad.Obp(), good.Obp());
}

// 완료 조건 3: 타이밍이 정확할수록 헛스윙이 줄고 타구가 빨라진다
TEST(Human_Play, BetterTimingMeansBetterContact)
{
    auto run = [](double t) {
        ScriptedHuman human(ScriptedHuman::Mode::Fixed);
        human.pitch = false;
        human.timingMs = t;
        return PlayGames(616, 120, &human);
    };
    const Totals perfect = run(0.0);
    const Totals ref = run(40.0);
    const Totals late = run(90.0);
    EXPECT_LT(perfect.WhiffRate(), ref.WhiffRate());
    EXPECT_LT(ref.WhiffRate(), late.WhiffRate());
    EXPECT_GT(perfect.MeanEv(), ref.MeanEv());
    EXPECT_GT(ref.MeanEv(), late.MeanEv());
}

// 입력이 완벽해도 능력치 차이는 남는다 (02 §3.4): 같은 완벽한 타이밍이면 강타자 쪽 타구가 더 빠르다
TEST(Human_Play, AbilityStillMattersWithPerfectInput)
{
    const auto& p = Env().params;
    SwingInput perfect;
    perfect.human = true;
    perfect.timingMs = 0.0;
    EXPECT_NEAR(TimingQuality(0.0, p), 1.0, 1e-12);
    EXPECT_NEAR(TimingQuality(p.inputTimingRefMs, p), 0.0, 1e-12);
    // 컨택 능력 40 타자가 완벽한 타이밍으로 쳐도, 컨택 능력 90 타자의 평범한(기준) 타이밍보다 컨택 확률이 낮다
    const double base = p.contactZoneLogit;
    const double weak = AdjustContactProb(dm::Sigmoid(base + p.contactConCoef * Dev(40)), &perfect, p);
    const double strong = dm::Sigmoid(base + p.contactConCoef * Dev(90));
    EXPECT_LT(weak, strong);
    SwingInput neutral = perfect;
    neutral.neutral = true;
    EXPECT_EQ(AdjustContactProb(0.8, &neutral, p), 0.8);
    EXPECT_NEAR(MeterMultiplier(p.inputMeterRefQuality, p), 1.0, 1e-12);
    EXPECT_NEAR(MeterMultiplier(1.0, p), p.inputMeterPerfectMult, 1e-12);
    EXPECT_GT(MeterMultiplier(1.0, p), 0.0); // 완벽한 입력으로도 오차가 0 이 되지 않는다
}

// Step 방식: 별도 스레드 경기에 화면 역할로 응답한다. 중립 응답이면 자동 경기와 같다.
TEST(Human_Play, InteractiveGameStepApi)
{
    const auto& env = Env();
    StatisticalModel model(TestPack(), env.params);
    MatchEngine engine(TestPack(), env.rs, model, env.params);
    for (std::size_t g = 0; g < 3; ++g) {
        EventLog autoLog;
        ASSERT_TRUE(engine.Play(MakeSetup(23, g), &autoLog).Ok());

        InteractiveGame game(TestPack(), env.rs, model, env.params);
        ControlConfig ctl;
        ctl.pitching = {true, false};
        ctl.batting = {false, true};
        ASSERT_TRUE(game.Start(MakeSetup(23, g), ctl).Ok());
        std::vector<GameEvent> events;
        int answered = 0;
        while (!game.Finished()) {
            const auto req = game.WaitPending(1000);
            auto batch = game.TakeEvents();
            events.insert(events.end(), batch.begin(), batch.end());
            if (!req) {
                continue;
            }
            EXPECT_EQ(req->seq, static_cast<std::uint32_t>(answered + 1));
            if (req->kind == RequestKind::Pitch) {
                EXPECT_EQ(req->state.FieldingTeam(), kAway);
                HumanPitch p;
                p.decision = req->pitch.suggestion;
                p.input.neutral = true;
                EXPECT_FALSE(game.SubmitPitch(req->seq + 5, p)); // 다른 번호는 거절
                ASSERT_TRUE(game.SubmitPitch(req->seq, p));
            } else {
                EXPECT_EQ(req->state.BattingTeam(), kHome);
                EXPECT_GT(req->swing.flightMs, 300.0);
                HumanSwing s;
                s.choice = req->swing.aiChoice;
                s.input.neutral = true;
                ASSERT_TRUE(game.SubmitSwing(req->seq, s));
            }
            ++answered;
        }
        game.Wait();
        auto rest = game.TakeEvents();
        events.insert(events.end(), rest.begin(), rest.end());
        ASSERT_TRUE(game.Summary().Ok());
        EXPECT_GT(answered, 100);
        EXPECT_EQ(static_cast<int>(game.Inputs().size()), answered);
        EXPECT_EQ(EventHash(events), EventHash(autoLog.events)) << "game " << g;
    }
}

// 위임: 대기 중에 전부 위임하면 경기가 AI 로 끝까지 진행된다 (중립 = 자동 경기와 같음)
TEST(Human_Play, DelegateAllFinishesGame)
{
    const auto& env = Env();
    StatisticalModel model(TestPack(), env.params);
    MatchEngine engine(TestPack(), env.rs, model, env.params);
    EventLog autoLog;
    ASSERT_TRUE(engine.Play(MakeSetup(29, 1), &autoLog).Ok());
    InteractiveGame game(TestPack(), env.rs, model, env.params);
    ControlConfig ctl;
    ctl.pitching = {true, true};
    ctl.batting = {true, true};
    ASSERT_TRUE(game.Start(MakeSetup(29, 1), ctl).Ok());
    ASSERT_TRUE(game.WaitPending(5000).has_value());
    game.DelegateAll();
    game.Wait();
    ASSERT_TRUE(game.Summary().Ok());
    EXPECT_EQ(EventHash(game.TakeEvents()), EventHash(autoLog.events));
}

} // namespace
} // namespace kbu::test
