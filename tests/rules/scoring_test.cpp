// 공식 기록 분류(Scorer)·타점·자책점·특수 규칙(인필드 플라이 등)·플레이 검증 케이스.
#include "rules_fixture.hpp"

namespace kbu::test {
namespace {

using ScoringTest = RulesFixture;

// ---- 안타 종류 ----
class HitTypeTest : public RulesFixture, public ::testing::WithParamInterface<int>
{
};

TEST_P(HitTypeTest, CleanHitBasesDecideHitType)
{
    const int bases = GetParam();
    Play(Hit(bases));
    const PaResult expected[] = {PaResult::Single, PaResult::Double, PaResult::Triple, PaResult::HomeRun};
    EXPECT_EQ(LastPa().result, expected[bases - 1]);
    EXPECT_EQ(S().teams[kAway].hits, 1);
    if (bases < 4) {
        EXPECT_TRUE(BaseIs(bases, kAwayBase));
    } else {
        EXPECT_EQ(AwayRuns(), 1);
    }
}

INSTANTIATE_TEST_SUITE_P(Bases, HitTypeTest, ::testing::Values(1, 2, 3, 4));

TEST_F(ScoringTest, SingleWithErrorAdvanceStaysSingle)
{
    PlayResult p = Hit(1);
    p.moves[0] = AdvErr(kBatter, 2);
    p.credits = {{Position::RightField, CreditKind::Error}};
    Play(p);
    EXPECT_EQ(LastPa().result, PaResult::Single);
    EXPECT_TRUE(BaseIs(2, kAwayBase));
    EXPECT_EQ(S().teams[kHome].errors, 1);
    EXPECT_TRUE(S().bases[1]->earned);
}

TEST_F(ScoringTest, ReachedOnError)
{
    PlayResult p;
    p.battedBall = BattedBallType::GroundBall;
    p.batterReachedOnError = true;
    p.moves = {AdvErr(kBatter, 1)};
    p.credits = {{Position::Shortstop, CreditKind::Error}};
    Play(p);
    EXPECT_EQ(LastPa().result, PaResult::ReachedOnError);
    EXPECT_TRUE(CountsAsAtBat(LastPa().result));
    EXPECT_FALSE(S().bases[0]->earned);
    EXPECT_EQ(S().earnedOuts, 1);
    EXPECT_EQ(S().teams[kAway].hits, 0);
}

TEST_F(ScoringTest, FieldersChoiceForceAtSecond)
{
    Walk();
    PlayResult p;
    p.battedBall = BattedBallType::GroundBall;
    p.moves = {Adv(kBatter, 1, 900), OutAt(1, 2, OutKind::Force, 700)};
    Play(p);
    EXPECT_EQ(LastPa().result, PaResult::FieldersChoice);
    EXPECT_TRUE(BaseIs(1, kAwayBase + 1));
    EXPECT_EQ(S().outs, 1);
}

TEST_F(ScoringTest, FieldersChoiceNoOutAttemptOnLeadRunner)
{
    Play(Hit(2));
    PlayResult p;
    p.battedBall = BattedBallType::GroundBall;
    p.moves = {Adv(kBatter, 1), Adv(2, 3)};
    Play(p);
    EXPECT_EQ(LastPa().result, PaResult::FieldersChoice);
}

TEST_F(ScoringTest, GroundIntoDoublePlay)
{
    Walk();
    PlayResult p;
    p.battedBall = BattedBallType::GroundBall;
    p.moves = {OutAt(kBatter, 1, OutKind::Force, 1500), OutAt(1, 2, OutKind::Force, 800)};
    Play(p);
    EXPECT_EQ(LastPa().result, PaResult::DoublePlay);
    EXPECT_TRUE(LastPa().groundIntoDoublePlay);
    EXPECT_EQ(S().outs, 2);
    EXPECT_EQ(S().appearances[1].outsRecorded, 2);
}

TEST_F(ScoringTest, LineDriveDoublePlayIsNotGidp)
{
    Walk();
    PlayResult p;
    p.battedBall = BattedBallType::LineDrive;
    p.moves = {OutAt(kBatter, 1, OutKind::Fly, 0), OutAt(1, 1, OutKind::Tag, 900)};
    Play(p);
    EXPECT_EQ(LastPa().result, PaResult::DoublePlay);
    EXPECT_FALSE(LastPa().groundIntoDoublePlay);
}

TEST_F(ScoringTest, NoRbiOnForceDoublePlayButRunCounts)
{
    Play(Hit(3));
    Walk(); // 1·3루 무사
    PlayResult p;
    p.battedBall = BattedBallType::GroundBall;
    p.moves = {OutAt(kBatter, 1, OutKind::Force, 1500), OutAt(1, 2, OutKind::Force, 800), Adv(3, 4, 600)};
    Play(p);
    EXPECT_EQ(AwayRuns(), 1);
    EXPECT_EQ(LastPa().rbi, 0);
    EXPECT_FALSE(Runs()[0].rbi);
}

TEST_F(ScoringTest, TriplePlayEndsInning)
{
    Walk();
    Walk();
    PlayResult p;
    p.battedBall = BattedBallType::GroundBall;
    p.moves = {OutAt(kBatter, 1, OutKind::Force, 1800), OutAt(1, 2, OutKind::Force, 1200),
               OutAt(2, 3, OutKind::Force, 700)};
    Play(p);
    EXPECT_EQ(S().half, Half::Bottom);
    EXPECT_EQ(S().appearances[1].outsRecorded, 3);
}

TEST_F(ScoringTest, SacrificeFly)
{
    Play(Hit(3));
    Play(FlyOut({Adv(3, 4, 3000)}));
    EXPECT_EQ(LastPa().result, PaResult::SacrificeFly);
    EXPECT_FALSE(CountsAsAtBat(PaResult::SacrificeFly));
    EXPECT_EQ(LastPa().rbi, 1);
    EXPECT_EQ(AwayRuns(), 1);
}

TEST_F(ScoringTest, NoSacrificeFlyWithTwoOuts)
{
    K();
    K();
    Play(Hit(3));
    Play(FlyOut({Adv(3, 4, 3000)}));
    EXPECT_EQ(AwayRuns(), 0);
    EXPECT_EQ(LastPa().result, PaResult::Out);
}

TEST_F(ScoringTest, FlyOutWithoutRunIsOut)
{
    Play(Hit(2));
    Play(FlyOut({Adv(2, 3, 3000)}));
    EXPECT_EQ(LastPa().result, PaResult::Out);
    EXPECT_TRUE(BaseIs(3, kAwayBase));
}

TEST_F(ScoringTest, SacrificeBunt)
{
    Walk();
    PlayResult p;
    p.bunt = true;
    p.battedBall = BattedBallType::GroundBall;
    p.moves = {OutAt(kBatter, 1, OutKind::Force, 1500), Adv(1, 2, 1200)};
    Play(p);
    EXPECT_EQ(LastPa().result, PaResult::SacrificeBunt);
    EXPECT_FALSE(CountsAsAtBat(PaResult::SacrificeBunt));
}

TEST_F(ScoringTest, SqueezeBuntGetsRbi)
{
    Play(Hit(3));
    PlayResult p;
    p.bunt = true;
    p.battedBall = BattedBallType::GroundBall;
    p.moves = {OutAt(kBatter, 1, OutKind::Force, 1500), Adv(3, 4, 1000)};
    Play(p);
    EXPECT_EQ(LastPa().result, PaResult::SacrificeBunt);
    EXPECT_EQ(LastPa().rbi, 1);
}

TEST_F(ScoringTest, BuntWithTwoOutsIsNotSacrifice)
{
    K();
    Walk();
    K();
    PlayResult p;
    p.bunt = true;
    p.battedBall = BattedBallType::GroundBall;
    p.moves = {OutAt(kBatter, 1, OutKind::Force, 1500), Adv(1, 2, 1200)};
    Play(p);
    EXPECT_EQ(LastPa().result, PaResult::Out);
}

TEST_F(ScoringTest, RbiOnHitExcludesRunScoringOnError)
{
    Play(Hit(3));
    Walk(); // 1·3루
    // 단타: 3루 주자 득점(타점), 1루 주자는 송구 실책으로 득점(타점 없음, 비자책)
    Play(Hit(1, {Adv(3, 4), AdvErr(1, 4)}));
    EXPECT_EQ(LastPa().rbi, 1);
    const auto runs = Runs();
    ASSERT_EQ(runs.size(), 2u);
    EXPECT_TRUE(runs[0].earned);
    EXPECT_FALSE(runs[1].earned);
}

// ---- 자책점 ----
TEST_F(ScoringTest, EarnedRunsBasic)
{
    Play(Hit(1));
    Play(Hit(4, {Adv(1, 4)}));
    ASSERT_EQ(Runs().size(), 2u);
    EXPECT_TRUE(Runs()[0].earned);
    EXPECT_TRUE(Runs()[1].earned);
    EXPECT_EQ(S().appearances[1].earnedRuns, 2);
    EXPECT_EQ(S().appearances[1].runsAllowed, 2);
}

TEST_F(ScoringTest, RunnerWhoReachedOnErrorScoresUnearned)
{
    PlayResult roe;
    roe.batterReachedOnError = true;
    roe.battedBall = BattedBallType::GroundBall;
    roe.moves = {AdvErr(kBatter, 1)};
    Play(roe);
    Play(Hit(4, {Adv(1, 4)}));
    ASSERT_EQ(Runs().size(), 2u);
    EXPECT_FALSE(Runs()[0].earned);
    EXPECT_TRUE(Runs()[1].earned);
    EXPECT_EQ(S().appearances[1].earnedRuns, 1);
}

TEST_F(ScoringTest, RunsAfterReconstructedThirdOutAreUnearned)
{
    K();
    K();
    PlayResult roe; // 실책이 없었다면 이닝 종료
    roe.batterReachedOnError = true;
    roe.battedBall = BattedBallType::GroundBall;
    roe.moves = {AdvErr(kBatter, 1)};
    Play(roe);
    Play(Hit(4, {Adv(1, 4)}));
    ASSERT_EQ(Runs().size(), 2u);
    EXPECT_FALSE(Runs()[0].earned);
    EXPECT_FALSE(Runs()[1].earned); // 홈런 타자도 비자책
    EXPECT_EQ(S().appearances[1].earnedRuns, 0);
    EXPECT_EQ(S().appearances[1].runsAllowed, 2);
}

TEST_F(ScoringTest, ErrorPreventedOutCountsTowardReconstruction)
{
    K();
    Play(Hit(1));
    PlayResult p; // 병살 가능 타구를 실책으로 1아웃만
    p.battedBall = BattedBallType::GroundBall;
    p.moves = {Adv(kBatter, 1, 1500), OutAt(1, 2, OutKind::Force, 800)};
    p.errorPreventedOuts = 1;
    p.credits = {{Position::SecondBase, CreditKind::Error}};
    Play(p);
    EXPECT_EQ(S().earnedOuts, 3);
    Play(Hit(4, {Adv(1, 4)}));
    EXPECT_FALSE(Runs()[0].earned);
    EXPECT_FALSE(Runs()[1].earned);
}

TEST_F(ScoringTest, RunScoringOnErrorIsUnearned)
{
    Play(Hit(2));
    Play(Hit(1, {AdvErr(2, 4)}));
    ASSERT_EQ(Runs().size(), 1u);
    EXPECT_FALSE(Runs()[0].earned);
    EXPECT_FALSE(Runs()[0].rbi);
}

TEST_F(ScoringTest, PassedBallRunIsUnearnedWildPitchRunIsEarned)
{
    Play(Hit(3));
    PlayResult pb;
    pb.kind = PlayKind::PassedBall;
    pb.moves = {Adv(3, 4)};
    ASSERT_TRUE(rm->ApplyPlay(pb).Ok());
    Play(Hit(3));
    PlayResult wp;
    wp.kind = PlayKind::WildPitch;
    wp.moves = {Adv(3, 4)};
    ASSERT_TRUE(rm->ApplyPlay(wp).Ok());
    ASSERT_EQ(Runs().size(), 2u);
    EXPECT_FALSE(Runs()[0].earned);
    EXPECT_TRUE(Runs()[1].earned);
    EXPECT_FALSE(Runs()[1].rbi);
}

TEST_F(ScoringTest, InheritedRunnerChargedToPreviousPitcher)
{
    Play(Hit(1));
    ChangePitcher(kHome, kHomeBase + 10);
    Play(Hit(4, {Adv(1, 4)}));
    const auto runs = Runs();
    ASSERT_EQ(runs.size(), 2u);
    EXPECT_EQ(runs[0].responsiblePitcher, P(kHomeBase + 9));
    EXPECT_EQ(runs[1].responsiblePitcher, P(kHomeBase + 10));
    EXPECT_EQ(S().appearances[1].runsAllowed, 1);
    EXPECT_EQ(S().appearances.back().runsAllowed, 1);
}

TEST_F(ScoringTest, FieldersChoiceBatterInheritsResponsiblePitcher)
{
    Play(Hit(1)); // 선발 책임 주자
    ChangePitcher(kHome, kHomeBase + 10);
    PlayResult fc; // 선행 주자 포스 아웃, 타자 1루
    fc.battedBall = BattedBallType::GroundBall;
    fc.moves = {Adv(kBatter, 1, 1500), OutAt(1, 2, OutKind::Force, 800)};
    Play(fc);
    EXPECT_EQ(S().bases[0]->responsiblePitcher, P(kHomeBase + 9)); // 9.16(g)
    Play(Hit(4, {Adv(1, 4)}));
    EXPECT_EQ(Runs()[0].responsiblePitcher, P(kHomeBase + 9));
}

// ---- 도루·견제·폭투 ----
TEST_F(ScoringTest, StolenBase)
{
    Play(Hit(1));
    PlayResult sb;
    sb.kind = PlayKind::StolenBase;
    sb.moves = {Adv(1, 2)};
    ASSERT_TRUE(rm->ApplyPlay(sb).Ok());
    EXPECT_TRUE(BaseIs(2, kAwayBase));
    EXPECT_EQ(S().CurrentBatter(), P(kAwayBase + 1)); // 타석 유지
}

TEST_F(ScoringTest, CaughtStealingThirdOutEndsInningAndBatterLeadsOffNext)
{
    K();
    K();
    Play(Hit(1));
    Pitch(PitchCall::Ball);
    PlayResult cs;
    cs.kind = PlayKind::CaughtStealing;
    cs.moves = {OutAt(1, 2, OutKind::Tag)};
    ASSERT_TRUE(rm->ApplyPlay(cs).Ok());
    EXPECT_EQ(S().half, Half::Bottom);
    EndHalf();
    EXPECT_EQ(S().CurrentBatter(), P(kAwayBase + 3)); // 타석 미완료 타자가 다음 이닝 선두
}

TEST_F(ScoringTest, PickoffOut)
{
    Play(Hit(1));
    PlayResult po;
    po.kind = PlayKind::Pickoff;
    po.moves = {OutAt(1, 1, OutKind::Tag)};
    ASSERT_TRUE(rm->ApplyPlay(po).Ok());
    EXPECT_EQ(S().outs, 1);
    EXPECT_TRUE(BaseEmpty(1));
}

TEST_F(ScoringTest, StealOfHomeScoresWithoutRbi)
{
    Play(Hit(3));
    PlayResult sb;
    sb.kind = PlayKind::StolenBase;
    sb.moves = {Adv(3, 4)};
    ASSERT_TRUE(rm->ApplyPlay(sb).Ok());
    EXPECT_EQ(AwayRuns(), 1);
    EXPECT_FALSE(Runs()[0].rbi);
}

// ---- 인필드 플라이 ----
TEST_F(ScoringTest, InfieldFlySituationRequiresFirstAndSecondWithLessThanTwoOuts)
{
    EXPECT_FALSE(rm->IsInfieldFlySituation());
    Walk();
    EXPECT_FALSE(rm->IsInfieldFlySituation());
    Walk();
    EXPECT_TRUE(rm->IsInfieldFlySituation());
    K();
    EXPECT_TRUE(rm->IsInfieldFlySituation());
    K();
    EXPECT_FALSE(rm->IsInfieldFlySituation());
}

TEST_F(ScoringTest, InfieldFlyBatterOutEvenIfDropped)
{
    Walk();
    Walk();
    PlayResult p; // 공을 떨어뜨려 타자가 1루에 간 것으로 보고돼도 자동 아웃
    p.battedBall = BattedBallType::PopUp;
    p.infieldCatchable = true;
    p.moves = {Adv(kBatter, 1), Adv(1, 2), Adv(2, 3)};
    // 위 이동은 타자 아웃으로 바뀌면 1루가 비므로 주자 이동은 각자 위험 부담 진루로 처리된다
    Play(p);
    EXPECT_EQ(S().outs, 1);
    EXPECT_EQ(LastPa().result, PaResult::Out);
    EXPECT_TRUE(BaseEmpty(1));
    EXPECT_TRUE(BaseIs(2, kAwayBase + 1));
    EXPECT_TRUE(BaseIs(3, kAwayBase));
}

TEST_F(ScoringTest, InfieldFlyRemovesForce)
{
    Walk();
    Walk();
    PlayResult p;
    p.battedBall = BattedBallType::PopUp;
    p.infieldCatchable = true;
    p.moves = {Adv(kBatter, 1), OutAt(1, 2, OutKind::Force)};
    EXPECT_FALSE(TryPlay(p).Ok());
}

TEST_F(ScoringTest, LineDriveIsNotInfieldFly)
{
    Walk();
    Walk();
    PlayResult p;
    p.battedBall = BattedBallType::LineDrive;
    p.infieldCatchable = true;
    p.cleanHitBases = 1;
    p.moves = {Adv(kBatter, 1), Adv(1, 2), Adv(2, 3)};
    Play(p);
    EXPECT_EQ(LastPa().result, PaResult::Single);
}

TEST_F(ScoringTest, NoInfieldFlyWithTwoOuts)
{
    Walk();
    Walk();
    K();
    K();
    PlayResult p;
    p.battedBall = BattedBallType::PopUp;
    p.infieldCatchable = true;
    p.batterReachedOnError = true;
    p.moves = {AdvErr(kBatter, 1), Adv(1, 2), Adv(2, 3)};
    Play(p);
    EXPECT_EQ(LastPa().result, PaResult::ReachedOnError);
    EXPECT_EQ(S().RunnersOn(), 3);
}

// ---- 플레이 검증 ----
TEST_F(ScoringTest, RejectsTwoRunnersOnSameBase)
{
    Walk();
    EXPECT_FALSE(TryPlay(Hit(1)).Ok()); // 1루 주자가 그대로인데 타자도 1루
}

TEST_F(ScoringTest, RejectsPassingRunner)
{
    Walk();
    EXPECT_FALSE(TryPlay(Hit(3, {Adv(1, 2)})).Ok());
}

TEST_F(ScoringTest, RejectsMoveFromEmptyBase)
{
    EXPECT_FALSE(TryPlay(Hit(1, {Adv(2, 3)})).Ok());
}

TEST_F(ScoringTest, RejectsBackwardMove)
{
    Play(Hit(2));
    EXPECT_FALSE(TryPlay(Hit(1, {Adv(2, 1)})).Ok());
}

TEST_F(ScoringTest, RejectsOutWithoutKind)
{
    PlayResult p;
    p.moves = {RunnerMove{kBatter, 1, true, OutKind::None, false, 0}};
    EXPECT_FALSE(TryPlay(p).Ok());
}

TEST_F(ScoringTest, RejectsBatterMoveOnStolenBase)
{
    Play(Hit(1));
    PlayResult sb;
    sb.kind = PlayKind::StolenBase;
    sb.moves = {Adv(1, 2), Adv(kBatter, 1)};
    EXPECT_FALSE(rm->ApplyPlay(sb).Ok());
}

TEST_F(ScoringTest, RejectsInPlayWithoutBatterMove)
{
    Play(Hit(1));
    PlayResult p;
    p.moves = {Adv(1, 2)};
    EXPECT_FALSE(TryPlay(p).Ok());
}

TEST_F(ScoringTest, RejectsDuplicateRunner)
{
    Play(Hit(1));
    EXPECT_FALSE(TryPlay(Hit(1, {Adv(1, 2), Adv(1, 3)})).Ok());
}

} // namespace
} // namespace kbu::test
