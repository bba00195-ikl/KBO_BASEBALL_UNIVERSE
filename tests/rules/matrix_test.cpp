// 조합 표 규칙 케이스: 상황 전체를 나열해 규칙 경계를 빠짐없이 확인한다.
#include "rules_fixture.hpp"

namespace kbu::test {
namespace {

// 주자 상태(비트 1루=1, 2루=2, 3루=4)와 아웃 수를 만드는 픽스처
class SituationFixture : public RulesFixture
{
protected:
    void Setup(int mask, int outs)
    {
        for (int i = 0; i < outs; ++i) {
            K();
        }
        if (mask & 4) {
            Play(Hit(3));
        }
        if (mask & 2) {
            Play(Hit(2));
        }
        if (mask & 1) {
            Play(Hit(1));
        }
        ASSERT_EQ(S().outs, outs);
    }
};

// ---- 낫아웃 가능 여부: 8 주자 상태 × 3 아웃 ----
class DroppedThirdMatrix : public SituationFixture, public ::testing::WithParamInterface<std::tuple<int, int>>
{
};

TEST_P(DroppedThirdMatrix, BatterMayRunOnlyIfFirstOpenOrTwoOuts)
{
    const auto [mask, outs] = GetParam();
    Setup(mask, outs);
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::CalledStrike);
    auto r = rm->ApplyPitch(PitchCall::SwingingStrike, false);
    ASSERT_TRUE(r.Ok());
    const bool expected = (mask & 1) == 0 || outs == 2;
    EXPECT_EQ(r.Value().awaitingPlay, expected);
    EXPECT_EQ(r.Value().paEnded, !expected);
}

INSTANTIATE_TEST_SUITE_P(All, DroppedThirdMatrix, ::testing::Combine(::testing::Range(0, 8), ::testing::Range(0, 3)));

// ---- 인필드 플라이 상황: 8 × 3 ----
class InfieldFlyMatrix : public SituationFixture, public ::testing::WithParamInterface<std::tuple<int, int>>
{
};

TEST_P(InfieldFlyMatrix, FirstAndSecondOccupiedWithLessThanTwoOuts)
{
    const auto [mask, outs] = GetParam();
    Setup(mask, outs);
    EXPECT_EQ(rm->IsInfieldFlySituation(), (mask & 3) == 3 && outs < 2);
}

INSTANTIATE_TEST_SUITE_P(All, InfieldFlyMatrix, ::testing::Combine(::testing::Range(0, 8), ::testing::Range(0, 3)));

// ---- 세 번째 아웃과 득점 인정: 아웃 종류 × 득점 시각 ----
enum class ThirdOut
{
    RunnerTag,   // 주자 태그 아웃 → 타임 플레이
    RunnerForce, // 포스 아웃 → 득점 불인정
    BatterAtFirst,
};

class ThirdOutMatrix : public SituationFixture, public ::testing::WithParamInterface<std::tuple<ThirdOut, bool>>
{
};

TEST_P(ThirdOutMatrix, RunCountsOnlyOnTimePlayBeforeOut)
{
    const auto [kind, runFirst] = GetParam();
    Setup(5, 2); // 1·3루, 2사
    const int runTime = runFirst ? 500 : 1500;
    PlayResult p;
    p.battedBall = BattedBallType::GroundBall;
    switch (kind) {
    case ThirdOut::RunnerTag:
        p.cleanHitBases = 1;
        p.moves = {Adv(kBatter, 1, 900), Adv(3, 4, runTime), OutAt(1, 3, OutKind::Tag, 1000)};
        break;
    case ThirdOut::RunnerForce:
        p.moves = {Adv(kBatter, 1, 900), Adv(3, 4, runTime), OutAt(1, 2, OutKind::Force, 1000)};
        break;
    case ThirdOut::BatterAtFirst:
        p.moves = {OutAt(kBatter, 1, OutKind::Force, 1000), Adv(3, 4, runTime), Adv(1, 2, 800)};
        break;
    }
    Play(p);
    const bool expected = kind == ThirdOut::RunnerTag && runFirst;
    EXPECT_EQ(AwayRuns(), expected ? 1 : 0);
    EXPECT_EQ(S().half, Half::Bottom);
}

INSTANTIATE_TEST_SUITE_P(All, ThirdOutMatrix,
                         ::testing::Combine(::testing::Values(ThirdOut::RunnerTag, ThirdOut::RunnerForce,
                                                              ThirdOut::BatterAtFirst),
                                            ::testing::Bool()));

// 아웃 수별 비(非)3번째 아웃: 어떤 경우든 득점 인정
class NonThirdOutMatrix : public SituationFixture, public ::testing::WithParamInterface<std::tuple<int, bool>>
{
};

TEST_P(NonThirdOutMatrix, RunCountsWhenOutIsNotThird)
{
    const auto [outs, force] = GetParam();
    Setup(5, outs);
    PlayResult p;
    p.battedBall = BattedBallType::GroundBall;
    p.moves = {Adv(kBatter, 1, 900), Adv(3, 4, 1500),
               OutAt(1, 2, force ? OutKind::Force : OutKind::Tag, 1000)};
    Play(p);
    EXPECT_EQ(AwayRuns(), 1);
}

INSTANTIATE_TEST_SUITE_P(All, NonThirdOutMatrix, ::testing::Combine(::testing::Range(0, 2), ::testing::Bool()));

// ---- 끝내기 안타의 인정 루타: 안타 루 수 × 결승 주자 출발 루 ----
class WalkOffMatrix : public RulesFixture, public ::testing::WithParamInterface<std::tuple<int, int>>
{
};

TEST_P(WalkOffMatrix, BatterCreditedOnlyWinningRunnerAdvance)
{
    const auto [hitBases, runnerFrom] = GetParam();
    ScorelessInnings(8);
    EndHalf(); // 9회말 동점
    if (runnerFrom == 3) {
        Play(Hit(3));
    } else if (runnerFrom == 2) {
        Play(Hit(2));
    } else {
        Play(Hit(1));
    }
    Play(Hit(hitBases, {Adv(runnerFrom, 4, 100)}));
    ASSERT_TRUE(S().final);
    const int credited = hitBases == 4 ? 4 : std::min(hitBases, std::max(1, 4 - runnerFrom));
    const PaResult expected[] = {PaResult::Single, PaResult::Double, PaResult::Triple, PaResult::HomeRun};
    EXPECT_EQ(LastPa().result, expected[credited - 1]);
    EXPECT_EQ(HomeRuns(), hitBases == 4 ? 2 : 1);
}

INSTANTIATE_TEST_SUITE_P(All, WalkOffMatrix, ::testing::Combine(::testing::Range(1, 5), ::testing::Range(1, 4)));

// ---- 세이브 요건: 등판 리드 × 등판 시 주자 수 × 기록 아웃 ----
class SaveMatrix : public ::testing::TestWithParam<std::tuple<int, int, int>>
{
};

TEST_P(SaveMatrix, SaveRuleTable)
{
    const auto [lead, runners, outs] = GetParam();
    PitcherAppearance a;
    a.starter = false;
    a.entryLead = lead;
    a.entryRunnersOn = runners;
    a.outsRecorded = outs;
    const bool tyingRunNear = lead <= runners + 2;
    const bool situation = lead > 0 && (lead <= 3 || tyingRunNear);
    EXPECT_EQ(IsSaveSituationAtEntry(a), situation);
    const bool eligible = lead > 0 && outs >= 1 && ((lead <= 3 && outs >= 3) || tyingRunNear || outs >= 9);
    EXPECT_EQ(IsSaveEligible(a), eligible);
    a.leadLostWhilePitching = true;
    EXPECT_FALSE(IsSaveEligible(a));
    a.leadLostWhilePitching = false;
    a.starter = true;
    EXPECT_FALSE(IsSaveEligible(a));
}

INSTANTIATE_TEST_SUITE_P(All, SaveMatrix,
                         ::testing::Combine(::testing::Range(0, 7), ::testing::Range(0, 4),
                                            ::testing::Values(0, 1, 3, 9)));

// ---- 볼카운트: 모든 카운트에서 각 판정 결과 ----
class CountMatrix : public RulesFixture, public ::testing::WithParamInterface<std::tuple<int, int, PitchCall>>
{
};

TEST_P(CountMatrix, NextCountOrPaEnd)
{
    const auto [balls, strikes, call] = GetParam();
    for (int i = 0; i < balls; ++i) {
        Pitch(PitchCall::Ball);
    }
    for (int i = 0; i < strikes; ++i) {
        Pitch(PitchCall::Foul);
    }
    Pitch(call);
    const auto pas = All<PlateAppearanceEndData>(EventType::PlateAppearanceEnd);
    switch (call) {
    case PitchCall::Ball:
        if (balls == 3) {
            ASSERT_EQ(pas.size(), 1u);
            EXPECT_EQ(pas[0].result, PaResult::Walk);
        } else {
            EXPECT_EQ(S().balls, balls + 1);
        }
        break;
    case PitchCall::CalledStrike:
        if (strikes == 2) {
            ASSERT_EQ(pas.size(), 1u);
            EXPECT_EQ(pas[0].result, PaResult::Strikeout);
        } else {
            EXPECT_EQ(S().strikes, strikes + 1);
        }
        break;
    case PitchCall::Foul:
        EXPECT_TRUE(pas.empty());
        EXPECT_EQ(S().strikes, std::min(strikes + 1, 2));
        break;
    default:
        break;
    }
}

INSTANTIATE_TEST_SUITE_P(All, CountMatrix,
                         ::testing::Combine(::testing::Range(0, 4), ::testing::Range(0, 3),
                                            ::testing::Values(PitchCall::Ball, PitchCall::CalledStrike,
                                                              PitchCall::Foul)));

} // namespace
} // namespace kbu::test
