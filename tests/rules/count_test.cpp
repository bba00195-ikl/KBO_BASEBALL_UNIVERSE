// 카운트·타석 종료·밀어내기·낫아웃 규칙 케이스.
#include "rules_fixture.hpp"

namespace kbu::test {
namespace {

using CountTest = RulesFixture;

TEST_F(CountTest, FourBallsIsWalk)
{
    Walk();
    EXPECT_EQ(LastPa().result, PaResult::Walk);
    EXPECT_TRUE(BaseIs(1, kAwayBase));
    EXPECT_EQ(S().balls, 0);
    EXPECT_EQ(S().Offense().nextSlot, 1);
}

TEST_F(CountTest, ThreeStrikesIsStrikeout)
{
    K();
    EXPECT_EQ(LastPa().result, PaResult::Strikeout);
    EXPECT_EQ(S().outs, 1);
}

TEST_F(CountTest, SwingingStrikeCounts)
{
    Pitch(PitchCall::SwingingStrike);
    Pitch(PitchCall::SwingingStrike);
    Pitch(PitchCall::SwingingStrike);
    EXPECT_EQ(LastPa().result, PaResult::Strikeout);
}

TEST_F(CountTest, FoulWithTwoStrikesDoesNotAddStrike)
{
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::Foul);
    EXPECT_EQ(S().strikes, 2);
    for (int i = 0; i < 10; ++i) {
        Pitch(PitchCall::Foul);
    }
    EXPECT_EQ(S().strikes, 2);
    EXPECT_EQ(S().outs, 0);
    EXPECT_TRUE(All<PlateAppearanceEndData>(EventType::PlateAppearanceEnd).empty());
}

TEST_F(CountTest, FoulTipWithTwoStrikesIsStrikeout)
{
    Pitch(PitchCall::Foul);
    Pitch(PitchCall::Foul);
    Pitch(PitchCall::FoulTip);
    EXPECT_EQ(LastPa().result, PaResult::Strikeout);
    EXPECT_EQ(S().outs, 1);
}

TEST_F(CountTest, FoulBuntWithTwoStrikesIsStrikeout)
{
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::FoulBunt);
    EXPECT_EQ(LastPa().result, PaResult::Strikeout);
}

TEST_F(CountTest, FoulBuntBeforeTwoStrikesIsStrike)
{
    Pitch(PitchCall::FoulBunt);
    EXPECT_EQ(S().strikes, 1);
    EXPECT_EQ(S().outs, 0);
}

TEST_F(CountTest, HitByPitch)
{
    Pitch(PitchCall::Ball);
    Pitch(PitchCall::HitByPitch);
    EXPECT_EQ(LastPa().result, PaResult::HitByPitch);
    EXPECT_EQ(LastPa().pitches, 2);
    EXPECT_TRUE(BaseIs(1, kAwayBase));
}

TEST_F(CountTest, IntentionalWalkNoPitches)
{
    ASSERT_TRUE(rm->ApplyIntentionalWalk().Ok());
    EXPECT_EQ(LastPa().result, PaResult::IntentionalWalk);
    EXPECT_EQ(LastPa().pitches, 0);
    EXPECT_EQ(S().appearances[1].pitches, 0);
}

TEST_F(CountTest, CatcherInterferenceBatterToFirstWithError)
{
    ASSERT_TRUE(rm->ApplyCatcherInterference().Ok());
    EXPECT_EQ(LastPa().result, PaResult::CatcherInterference);
    EXPECT_TRUE(BaseIs(1, kAwayBase));
    EXPECT_FALSE(S().bases[0]->earned);
    EXPECT_EQ(S().teams[kHome].errors, 1);
}

TEST_F(CountTest, PitchCountTracked)
{
    Pitch(PitchCall::Ball);
    Pitch(PitchCall::Foul);
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::SwingingStrike);
    EXPECT_EQ(LastPa().pitches, 4);
    EXPECT_EQ(S().appearances[1].pitches, 4); // 홈 선발이 원정 타자 상대
}

TEST_F(CountTest, ThreeOutsSwitchesHalfAndKeepsOrder)
{
    Walk();
    K();
    K();
    K();
    EXPECT_EQ(S().half, Half::Bottom);
    EXPECT_EQ(S().inning, 1);
    EXPECT_EQ(S().outs, 0);
    EXPECT_TRUE(BaseEmpty(1));
    EXPECT_EQ(S().teams[kAway].nextSlot, 4);
    EXPECT_EQ(S().CurrentBatter(), P(kHomeBase));
    EndHalf();
    EXPECT_EQ(S().inning, 2);
    EXPECT_EQ(S().CurrentBatter(), P(kAwayBase + 4));
}

TEST_F(CountTest, BattingOrderWrapsAround)
{
    for (int i = 0; i < 9; ++i) {
        Walk(); // 4번째 볼넷부터 밀어내기 득점
    }
    EXPECT_EQ(S().teams[kAway].nextSlot, 0);
    EXPECT_EQ(AwayRuns(), 6);
}

// ---- 밀어내기: 8가지 주자 상태 × 볼넷/사구 ----
struct ForceCase
{
    int occupied; // 비트: 1루=1, 2루=2, 3루=4
    int expectedOccupied;
    int runs;
};

class ForcedAdvanceTest : public RulesFixture, public ::testing::WithParamInterface<std::tuple<ForceCase, bool>>
{
protected:
    void SetUpRunners(int mask)
    {
        // 1) 필요한 주자를 상황에 맞게 배치: 루타로 주자를 만든 뒤 앞 주자는 진루시키지 않는 방식
        if (mask & 4) {
            Play(Hit(3));
        }
        if (mask & 2) {
            Play(Hit(2));
        }
        if (mask & 1) {
            Play(Hit(1));
        }
    }
};

TEST_P(ForcedAdvanceTest, AdvancesOnlyForcedRunners)
{
    const auto [c, hbp] = GetParam();
    // 3루타 → 2루타 순서로 만들면 앞 주자가 밀려나므로, 각 안타에서 기존 주자는 그대로 둔다.
    SetUpRunners(c.occupied);
    const int runsBefore = AwayRuns();
    if (hbp) {
        Pitch(PitchCall::HitByPitch);
    } else {
        Walk();
    }
    int mask = 0;
    for (int b = 1; b <= 3; ++b) {
        mask |= BaseEmpty(b) ? 0 : (1 << (b - 1));
    }
    EXPECT_EQ(mask, c.expectedOccupied);
    EXPECT_EQ(AwayRuns() - runsBefore, c.runs);
    EXPECT_EQ(LastPa().rbi, c.runs);
}

INSTANTIATE_TEST_SUITE_P(AllBaseStates, ForcedAdvanceTest,
                         ::testing::Combine(::testing::Values(ForceCase{0, 1, 0}, ForceCase{1, 3, 0},
                                                              ForceCase{2, 3, 0}, ForceCase{4, 5, 0},
                                                              ForceCase{3, 7, 0}, ForceCase{5, 7, 0},
                                                              ForceCase{6, 7, 0}, ForceCase{7, 7, 1}),
                                            ::testing::Bool()));

// ---- 낫아웃 ----
TEST_F(CountTest, DroppedThirdStrikeFirstBaseEmptyBatterSafe)
{
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::CalledStrike);
    auto r = rm->ApplyPitch(PitchCall::SwingingStrike, false);
    ASSERT_TRUE(r.Ok());
    EXPECT_TRUE(r.Value().awaitingPlay);
    PlayResult p;
    p.kind = PlayKind::DroppedThirdStrike;
    p.moves.push_back(Adv(kBatter, 1));
    ASSERT_TRUE(rm->ApplyPlay(p).Ok());
    EXPECT_EQ(LastPa().result, PaResult::Strikeout);
    EXPECT_TRUE(BaseIs(1, kAwayBase));
    EXPECT_EQ(S().outs, 0);
}

TEST_F(CountTest, DroppedThirdStrikeBatterThrownOut)
{
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::SwingingStrike, false);
    PlayResult p;
    p.kind = PlayKind::DroppedThirdStrike;
    p.moves.push_back(OutAt(kBatter, 1, OutKind::Force));
    ASSERT_TRUE(rm->ApplyPlay(p).Ok());
    EXPECT_EQ(LastPa().result, PaResult::Strikeout);
    EXPECT_EQ(S().outs, 1);
}

TEST_F(CountTest, DroppedThirdStrikeFirstOccupiedLessThanTwoOutsIsOut)
{
    Walk();
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::CalledStrike);
    auto r = rm->ApplyPitch(PitchCall::SwingingStrike, false);
    ASSERT_TRUE(r.Ok());
    EXPECT_FALSE(r.Value().awaitingPlay);
    EXPECT_TRUE(r.Value().paEnded);
    EXPECT_EQ(S().outs, 1);
    EXPECT_TRUE(BaseIs(1, kAwayBase));
}

TEST_F(CountTest, DroppedThirdStrikeFirstOccupiedTwoOutsCanRun)
{
    Walk();
    K();
    K();
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::CalledStrike);
    auto r = rm->ApplyPitch(PitchCall::SwingingStrike, false);
    ASSERT_TRUE(r.Ok());
    EXPECT_TRUE(r.Value().awaitingPlay);
    PlayResult p;
    p.kind = PlayKind::DroppedThirdStrike;
    p.moves = {Adv(kBatter, 1), Adv(1, 2)};
    ASSERT_TRUE(rm->ApplyPlay(p).Ok());
    EXPECT_TRUE(BaseIs(1, kAwayBase + 3));
    EXPECT_TRUE(BaseIs(2, kAwayBase));
}

TEST_F(CountTest, DroppedThirdStrikeOnPassedBallBatterUnearned)
{
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::SwingingStrike, false);
    PlayResult p;
    p.kind = PlayKind::DroppedThirdStrike;
    p.moves.push_back(AdvErr(kBatter, 1));
    ASSERT_TRUE(rm->ApplyPlay(p).Ok());
    EXPECT_FALSE(S().bases[0]->earned);
}

TEST_F(CountTest, CannotPitchWhileAwaitingPlay)
{
    Pitch(PitchCall::InPlay);
    EXPECT_FALSE(rm->ApplyPitch(PitchCall::Ball).Ok());
    EXPECT_FALSE(rm->Substitute(kAway, SubKind::PinchHitter, P(kAwayBase), P(150), Position::CenterField).Ok());
}

TEST_F(CountTest, InPlayResultRequiresInPlayCall)
{
    EXPECT_FALSE(rm->ApplyPlay(Hit(1)).Ok());
}

// ---- 피치클락 위반 ----
TEST_F(CountTest, PitchClockPitcherViolationIsBall)
{
    ASSERT_TRUE(rm->ApplyClockViolation(rules::ClockPenalty::Ball).Ok());
    EXPECT_EQ(S().balls, 1);
    EXPECT_EQ(S().appearances[1].pitches, 0);
}

TEST_F(CountTest, PitchClockViolationCanCompleteWalk)
{
    Pitch(PitchCall::Ball);
    Pitch(PitchCall::Ball);
    Pitch(PitchCall::Ball);
    ASSERT_TRUE(rm->ApplyClockViolation(rules::ClockPenalty::Ball).Ok());
    EXPECT_EQ(LastPa().result, PaResult::Walk);
}

TEST_F(CountTest, PitchClockBatterViolationStrikeThreeIsStrikeout)
{
    Pitch(PitchCall::CalledStrike);
    Pitch(PitchCall::CalledStrike);
    ASSERT_TRUE(rm->ApplyClockViolation(rules::ClockPenalty::Strike).Ok());
    EXPECT_EQ(LastPa().result, PaResult::Strikeout);
    EXPECT_EQ(S().outs, 1);
}

TEST_F(CountTest, BalkWithoutRunnersIsBall)
{
    ASSERT_TRUE(rm->ApplyBalk().Ok());
    EXPECT_EQ(S().balls, 1);
}

TEST_F(CountTest, BalkAdvancesAllRunnersAndScoresWithoutRbi)
{
    Play(Hit(3));
    Walk();
    ASSERT_TRUE(rm->ApplyBalk().Ok());
    EXPECT_EQ(AwayRuns(), 1);
    EXPECT_TRUE(BaseIs(2, kAwayBase + 1));
    EXPECT_TRUE(BaseEmpty(1));
    ASSERT_EQ(Runs().size(), 1u);
    EXPECT_FALSE(Runs()[0].rbi);
    EXPECT_TRUE(Runs()[0].earned);
}

} // namespace
} // namespace kbu::test
