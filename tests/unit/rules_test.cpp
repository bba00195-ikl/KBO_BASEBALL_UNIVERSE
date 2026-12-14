#include "kbu/data/pack.hpp"
#include "kbu/rules/abs.hpp"
#include "kbu/rules/pitch_clock.hpp"
#include "kbu/rules/ruleset.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>

namespace {

using namespace kbu::rules;

const kbu::data::LoadedPack& Pack()
{
    static const kbu::data::LoadedPack pack = [] {
        auto r = kbu::data::LoadPack(std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/test_league");
        KBU_ASSERT(r.Ok());
        return std::move(r).Value();
    }();
    return pack;
}

RuleSet Resolve(std::string_view id, const std::vector<RuleOverride>& o = {})
{
    auto r = ResolveRuleSet(Pack(), id, o);
    KBU_ASSERT_MSG(r.Ok(), r.Ok() ? "" : r.GetError().message.c_str());
    return std::move(r).Value();
}

TEST(Rules_RuleSet, Kbo2026InheritsAndOverrides)
{
    const RuleSet rs = Resolve("KBO_2026");
    EXPECT_EQ(rs.game.maxInnings, 11);         // KBO_2025 에서 상속
    EXPECT_TRUE(rs.abs.enabled);               // KBO_2025 에서 상속
    EXPECT_DOUBLE_EQ(rs.abs.topRatio, 0.5575); // 05 §8.1
    EXPECT_DOUBLE_EQ(rs.abs.bottomRatio, 0.2704);
    EXPECT_EQ(rs.pitchClock.noRunnerSec, 18);
    EXPECT_EQ(rs.pitchClock.runnerSec, 23);
    EXPECT_EQ(rs.pitchClock.betweenBattersSec, 33);
    EXPECT_EQ(rs.pitchClock.disengagementLimit, 0); // 1군 이탈 제한 없음
    EXPECT_EQ(rs.roster.activeMax, 29);
    EXPECT_EQ(rs.roster.asiaQuotaMax, 1);
    EXPECT_TRUE(rs.game.shiftRestriction);
}

TEST(Rules_RuleSet, BaseKeepsOldValues)
{
    const RuleSet rs = Resolve("KBO_BASE");
    EXPECT_FALSE(rs.abs.enabled);
    EXPECT_EQ(rs.pitchClock.noRunnerSec, 20);
    EXPECT_EQ(rs.game.maxInnings, 12);
}

TEST(Rules_RuleSet, FuturesHasDisengagementLimit)
{
    const RuleSet rs = Resolve("KBO_FUTURES_2026");
    EXPECT_EQ(rs.pitchClock.disengagementLimit, 3);
    EXPECT_EQ(rs.pitchClock.batterTimeoutsPerPA, 1);
    EXPECT_EQ(rs.pitchClock.betweenBattersSec, 30);
    EXPECT_EQ(rs.pitchClock.noRunnerSec, 18); // 1군 2026 에서 상속
}

TEST(Rules_RuleSet, TracksSourceAndAssumedFlags)
{
    const RuleSet rs = Resolve("KBO_2026");
    const auto assumed = rs.AssumedKeys();
    EXPECT_NE(std::find(assumed.begin(), assumed.end(), "roster.gameEligibleMax"), assumed.end());
    EXPECT_NE(std::find(assumed.begin(), assumed.end(), "abs.ballRadiusIncluded"), assumed.end());
    const auto it = std::find_if(rs.values.begin(), rs.values.end(),
                                 [](const ResolvedValue& v) { return v.key == "pitchClock.noRunnerSec"; });
    ASSERT_NE(it, rs.values.end());
    EXPECT_EQ(it->definedIn, "KBO_2026");
}

TEST(Rules_RuleSet, UserOverrideApplies)
{
    const RuleSet rs = Resolve("KBO_2026", {{"game.extraInningRunner", 1}, {"pitchClock.enabled", 0}});
    EXPECT_TRUE(rs.game.extraInningRunner);
    EXPECT_FALSE(rs.pitchClock.enabled);
}

TEST(Rules_RuleSet, RejectsUnknownOverrideAndMissingSet)
{
    EXPECT_FALSE(ResolveRuleSet(Pack(), "KBO_2026", {{"game.nonexistent", 1}}).Ok());
    EXPECT_FALSE(ResolveRuleSet(Pack(), "KBO_1982").Ok());
    EXPECT_FALSE(ResolveRuleSet(Pack(), "KBO_2026", {{"game.maxInnings", 5}}).Ok()); // 정규 이닝보다 작음
}

class AbsTest : public ::testing::Test
{
protected:
    AbsRules rules = Resolve("KBO_2026").abs;
    static constexpr double kHeight = 180.0; // 존 48.672 ~ 100.35 cm
};

TEST_F(AbsTest, ZoneFromHeight)
{
    const AbsZone z = ComputeAbsZone(rules, kHeight);
    EXPECT_NEAR(z.topCm, 100.35, 1e-9);
    EXPECT_NEAR(z.bottomCm, 48.672, 1e-9);
    EXPECT_NEAR(z.halfWidthCm, 23.59, 1e-9);
}

TEST_F(AbsTest, CenterIsStrike)
{
    EXPECT_TRUE(IsAbsStrike({0, 75, 0, 74}, kHeight, rules));
}

TEST_F(AbsTest, HorizontalEdgeWithBallRadius)
{
    // 중심이 존 경계 + 반지름 안쪽이면 스트라이크, 바깥이면 볼
    EXPECT_TRUE(IsAbsStrike({23.59 + 3.67, 75, 0, 75}, kHeight, rules));
    EXPECT_FALSE(IsAbsStrike({23.59 + 3.69, 75, 0, 75}, kHeight, rules));
    EXPECT_TRUE(IsAbsStrike({-(23.59 + 3.67), 75, 0, 75}, kHeight, rules));
    EXPECT_FALSE(IsAbsStrike({-(23.59 + 3.69), 75, 0, 75}, kHeight, rules));
}

TEST_F(AbsTest, HorizontalJudgedAtMidPlaneOnly)
{
    // 끝면에서 존을 벗어나도 중간면 기준이면 스트라이크
    EXPECT_TRUE(IsAbsStrike({0, 75, 40, 75}, kHeight, rules));
}

TEST_F(AbsTest, VerticalMustHoldAtBothPlanes)
{
    // 중간면에서는 하단 통과, 끝면에서 존 아래로 떨어지면 볼
    EXPECT_FALSE(IsAbsStrike({0, 50, 0, 44}, kHeight, rules));
    EXPECT_TRUE(IsAbsStrike({0, 50, 0, 46}, kHeight, rules));
    // 높은 공: 중간면에서 이미 존 위
    EXPECT_FALSE(IsAbsStrike({0, 104.1, 0, 100}, kHeight, rules));
    EXPECT_TRUE(IsAbsStrike({0, 103.9, 0, 100}, kHeight, rules));
}

TEST_F(AbsTest, WithoutBallRadius)
{
    rules.ballRadiusIncluded = false;
    EXPECT_FALSE(IsAbsStrike({23.6, 75, 0, 75}, kHeight, rules));
    EXPECT_TRUE(IsAbsStrike({23.58, 75, 0, 75}, kHeight, rules));
}

TEST_F(AbsTest, TallerBatterHasHigherZone)
{
    EXPECT_FALSE(IsAbsStrike({0, 105, 0, 105}, 180.0, rules));
    EXPECT_TRUE(IsAbsStrike({0, 105, 0, 105}, 195.0, rules));
}

TEST(Rules_PitchClock, LimitsDependOnRunners)
{
    PitchClockTracker clock(Resolve("KBO_2026").pitchClock);
    EXPECT_EQ(clock.PitchTimeLimitSec(false), 18);
    EXPECT_EQ(clock.PitchTimeLimitSec(true), 23);
    EXPECT_EQ(clock.JudgePitcher(18.0, false), ClockPenalty::None);
    EXPECT_EQ(clock.JudgePitcher(18.1, false), ClockPenalty::Ball);
    EXPECT_EQ(clock.JudgePitcher(22.9, true), ClockPenalty::None);
}

TEST(Rules_PitchClock, BatterReadyAndTimeouts)
{
    PitchClockTracker clock(Resolve("KBO_2026").pitchClock);
    EXPECT_EQ(clock.JudgeBatterReady(8.0), ClockPenalty::None);
    EXPECT_EQ(clock.JudgeBatterReady(7.9), ClockPenalty::Strike);
    EXPECT_EQ(clock.RequestBatterTimeout(), ClockPenalty::None);
    EXPECT_EQ(clock.RequestBatterTimeout(), ClockPenalty::None);
    EXPECT_EQ(clock.RequestBatterTimeout(), ClockPenalty::Strike); // 3번째
    clock.OnNewPlateAppearance();
    EXPECT_EQ(clock.RequestBatterTimeout(), ClockPenalty::None);
}

TEST(Rules_PitchClock, NoDisengagementLimitIn2026FirstTeam)
{
    PitchClockTracker clock(Resolve("KBO_2026").pitchClock);
    for (int i = 0; i < 10; ++i) {
        EXPECT_EQ(clock.OnDisengagement(false), ClockPenalty::None);
    }
}

TEST(Rules_PitchClock, FuturesDisengagementLimit)
{
    PitchClockTracker clock(Resolve("KBO_FUTURES_2026").pitchClock);
    EXPECT_EQ(clock.OnDisengagement(false), ClockPenalty::None);
    EXPECT_EQ(clock.OnDisengagement(false), ClockPenalty::None);
    EXPECT_EQ(clock.OnDisengagement(false), ClockPenalty::None);
    EXPECT_EQ(clock.OnDisengagement(true), ClockPenalty::None);  // 4번째지만 견제 아웃 → 면제
    EXPECT_EQ(clock.OnDisengagement(false), ClockPenalty::Balk); // 5번째
    clock.OnRunnerAdvanced();
    EXPECT_EQ(clock.OnDisengagement(false), ClockPenalty::None);
    EXPECT_EQ(clock.BatterTimeoutsUsed(), 0);
    EXPECT_EQ(clock.RequestBatterTimeout(), ClockPenalty::None);
    EXPECT_EQ(clock.RequestBatterTimeout(), ClockPenalty::Strike); // 퓨처스 타석당 1회
}

TEST(Rules_PitchClock, DisabledMeansNoPenalties)
{
    PitchClockTracker clock(Resolve("KBO_BASE", {{"pitchClock.enabled", 0}}).pitchClock);
    EXPECT_EQ(clock.JudgePitcher(99.0, false), ClockPenalty::None);
    EXPECT_EQ(clock.JudgeBatterReady(0.0), ClockPenalty::None);
}

} // namespace
