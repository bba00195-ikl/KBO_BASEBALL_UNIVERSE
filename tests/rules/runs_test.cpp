// 득점 인정(타임 플레이·포스), 끝내기, 경기 종료, 연장, 콜드 규칙 케이스.
#include "rules_fixture.hpp"

namespace kbu::test {
namespace {

using RunsTest = RulesFixture;

TEST_F(RunsTest, HomeRunScoresAllRunners)
{
    Walk();
    Walk();
    Play(Hit(4, {Adv(1, 4), Adv(2, 4)}));
    EXPECT_EQ(AwayRuns(), 3);
    EXPECT_EQ(LastPa().result, PaResult::HomeRun);
    EXPECT_EQ(LastPa().rbi, 3);
    EXPECT_EQ(S().RunnersOn(), 0);
}

TEST_F(RunsTest, TimePlayRunScoresBeforeThirdOutTag)
{
    K();
    Play(Hit(3));
    Walk(); // 1·3루, 1사
    K();    // 2사
    // 안타: 3루 주자 1.0초 득점, 1루 주자 3루에서 2.0초 태그 아웃 → 득점 인정
    Play(Hit(1, {Adv(3, 4, 1000), OutAt(1, 3, OutKind::Tag, 2000)}));
    EXPECT_EQ(AwayRuns(), 1);
    EXPECT_EQ(S().half, Half::Bottom);
}

TEST_F(RunsTest, TimePlayRunAfterThirdOutTagDoesNotCount)
{
    K();
    Play(Hit(3));
    Walk();
    K();
    Play(Hit(1, {Adv(3, 4, 2500), OutAt(1, 3, OutKind::Tag, 2000)}));
    EXPECT_EQ(AwayRuns(), 0);
}

TEST_F(RunsTest, NoRunWhenThirdOutIsForce)
{
    K();
    Play(Hit(3));
    Walk();
    K();
    // 땅볼: 3루 주자는 먼저 홈인했지만 2루 포스 아웃이 세 번째 아웃
    PlayResult p;
    p.battedBall = BattedBallType::GroundBall;
    p.moves = {Adv(kBatter, 1, 900), Adv(3, 4, 500), OutAt(1, 2, OutKind::Force, 800)};
    Play(p);
    EXPECT_EQ(AwayRuns(), 0);
    EXPECT_EQ(LastPa().result, PaResult::FieldersChoice);
}

TEST_F(RunsTest, NoRunWhenBatterOutBeforeFirstForThirdOut)
{
    K();
    K();
    Play(Hit(3));
    Play(GroundOut({Adv(3, 4, 100)}));
    EXPECT_EQ(AwayRuns(), 0);
}

TEST_F(RunsTest, RunCountsWithLessThanTwoOutsOnGroundOut)
{
    Play(Hit(3));
    Play(GroundOut({Adv(3, 4, 100)}));
    EXPECT_EQ(AwayRuns(), 1);
    EXPECT_EQ(LastPa().result, PaResult::Out);
    EXPECT_EQ(LastPa().rbi, 1);
}

TEST_F(RunsTest, HomeLeadingAfterTopNineEndsGame)
{
    ScorelessInnings(1);
    EndHalf();
    Play(Hit(4)); // 1회말 홈 1점
    ScorelessInnings(8);
    EXPECT_TRUE(S().final);
    EXPECT_EQ(S().inning, 9);
    EXPECT_EQ(S().half, Half::Top);
    EXPECT_EQ(End().scoreHome, 1);
    EXPECT_EQ(S().teams[kHome].lineScore.size(), 8u); // 9회말 미실시
}

TEST_F(RunsTest, AwayWinsAfterBottomNine)
{
    Play(Hit(4));
    ScorelessInnings(9);
    EXPECT_TRUE(S().final);
    EXPECT_EQ(End().scoreAway, 1);
    EXPECT_EQ(S().teams[kHome].lineScore.size(), 9u);
}

TEST_F(RunsTest, TieGoesToExtraInnings)
{
    ScorelessInnings(9);
    EXPECT_FALSE(S().final);
    EXPECT_EQ(S().inning, 10);
}

TEST_F(RunsTest, TieAfterMaxInningsIsDraw)
{
    ScorelessInnings(11); // KBO_2026 정규시즌 연장 11회
    EXPECT_TRUE(S().final);
    EXPECT_TRUE(End().tie);
    EXPECT_EQ(End().innings, 11);
    EXPECT_FALSE(End().decisions.win.IsValid());
}

TEST_F(RunsTest, MaxInningsOverrideChangesExtraLimit)
{
    Start({{"game.maxInnings", 12}});
    ScorelessInnings(11);
    EXPECT_FALSE(S().final);
    ScorelessInnings(1);
    EXPECT_TRUE(End().tie);
}

TEST_F(RunsTest, WalkOffSingleCountsOnlyWinningRun)
{
    ScorelessInnings(8);
    EndHalf(); // 9회초
    Play(Hit(2));
    Play(Hit(3, {Adv(2, 4, 1000)})); // 2루 주자 홈인 → 끝내기
    EXPECT_TRUE(S().final);
    EXPECT_EQ(HomeRuns(), 1);
    // 결승 주자가 2루에서 2개 루 진루 → 타자는 2루타까지만 인정 (9.06(f))
    EXPECT_EQ(LastPa().result, PaResult::Double);
}

TEST_F(RunsTest, WalkOffWithRunnerOnThirdIsSingle)
{
    ScorelessInnings(8);
    EndHalf();
    Play(Hit(3));
    Play(Hit(2, {Adv(3, 4)}));
    EXPECT_EQ(LastPa().result, PaResult::Single);
    EXPECT_EQ(HomeRuns(), 1);
}

TEST_F(RunsTest, WalkOffTruncatesExtraRuns)
{
    ScorelessInnings(8);
    EndHalf();
    Walk();
    Walk();
    Walk();
    Play(Hit(2, {Adv(3, 4, 500), Adv(2, 4, 900), Adv(1, 4, 1500)}));
    EXPECT_TRUE(S().final);
    EXPECT_EQ(HomeRuns(), 1);
    EXPECT_EQ(LastPa().rbi, 1);
    EXPECT_EQ(LastPa().result, PaResult::Single);
}

TEST_F(RunsTest, WalkOffHomeRunCountsAllRuns)
{
    Play(Hit(4)); // 원정 1점
    ScorelessInnings(8);
    EndHalf();
    Walk();
    Walk();
    Play(Hit(4, {Adv(1, 4), Adv(2, 4)}));
    EXPECT_TRUE(S().final);
    EXPECT_EQ(HomeRuns(), 3);
    EXPECT_EQ(LastPa().result, PaResult::HomeRun);
}

TEST_F(RunsTest, WalkOffBasesLoadedWalk)
{
    ScorelessInnings(8);
    EndHalf();
    Walk();
    Walk();
    Walk();
    Walk();
    EXPECT_TRUE(S().final);
    EXPECT_EQ(HomeRuns(), 1);
    EXPECT_EQ(LastPa().rbi, 1);
}

TEST_F(RunsTest, BottomNineTyingRunDoesNotEndGame)
{
    Play(Hit(4));
    ScorelessInnings(8);
    EndHalf();
    Play(Hit(4));
    EXPECT_FALSE(S().final);
    EXPECT_EQ(HomeRuns(), 1);
}

TEST_F(RunsTest, ExtraInningRunnerRule)
{
    Start({{"game.extraInningRunner", 1}});
    ScorelessInnings(9);
    EXPECT_EQ(S().inning, 10);
    ASSERT_FALSE(BaseEmpty(2));
    // 직전 이닝 마지막 타자가 2루 주자
    const auto& off = S().Offense();
    EXPECT_EQ(S().bases[1]->player, off.order[static_cast<std::size_t>((off.nextSlot + 8) % 9)]);
    EXPECT_FALSE(S().bases[1]->earned);
    Play(Hit(1, {Adv(2, 4)}));
    ASSERT_EQ(Runs().size(), 1u);
    EXPECT_FALSE(Runs()[0].earned);
    EXPECT_TRUE(Runs()[0].rbi);
}

TEST_F(RunsTest, NoExtraRunnerInRegulation)
{
    Start({{"game.extraInningRunner", 1}});
    ScorelessInnings(1);
    EXPECT_TRUE(BaseEmpty(2));
}

TEST_F(RunsTest, CalledGameBeforeFiveInningsIsNoGame)
{
    Play(Hit(4));
    ScorelessInnings(3);
    ASSERT_TRUE(rm->CallGame().Ok());
    EXPECT_TRUE(S().final);
    EXPECT_TRUE(S().noGame);
    EXPECT_FALSE(End().decisions.win.IsValid());
}

TEST_F(RunsTest, CalledGameAfterFiveInningsIsOfficial)
{
    Play(Hit(4));
    ScorelessInnings(5);
    ASSERT_TRUE(rm->CallGame().Ok());
    EXPECT_TRUE(End().called);
    EXPECT_FALSE(S().noGame);
    EXPECT_EQ(End().decisions.win, P(kAwayBase + 9));
}

TEST_F(RunsTest, CalledGameHomeLeadingInBottomFifthIsOfficial)
{
    ScorelessInnings(4);
    EndHalf(); // 5회초 종료
    Play(Hit(4));
    ASSERT_TRUE(rm->CallGame().Ok());
    EXPECT_FALSE(S().noGame);
    EXPECT_EQ(End().decisions.win, P(kHomeBase + 9));
}

TEST_F(RunsTest, CalledTiedGameIsTie)
{
    ScorelessInnings(6);
    ASSERT_TRUE(rm->CallGame().Ok());
    EXPECT_TRUE(End().tie);
}

TEST_F(RunsTest, LineScoreMatchesRuns)
{
    Play(Hit(4));
    Play(Hit(4));
    EndHalf();
    EndHalf();
    Play(Hit(4));
    int sum = 0;
    for (int r : S().teams[kAway].lineScore) {
        sum += r;
    }
    EXPECT_EQ(sum, AwayRuns());
    EXPECT_EQ(S().teams[kAway].lineScore[0], 2);
    EXPECT_EQ(S().teams[kAway].lineScore[1], 1);
}

TEST_F(RunsTest, EventSequenceIsMonotonicAndEndsWithGameEnd)
{
    Play(Hit(4));
    ScorelessInnings(9);
    ASSERT_FALSE(log->events.empty());
    for (std::size_t i = 1; i < log->events.size(); ++i) {
        EXPECT_EQ(log->events[i].seq, log->events[i - 1].seq + 1);
    }
    EXPECT_EQ(log->events.back().type, EventType::GameEnd);
    EXPECT_EQ(log->events.front().type, EventType::GameStart);
}

TEST_F(RunsTest, NoActionsAfterFinal)
{
    Play(Hit(4));
    ScorelessInnings(9);
    EXPECT_FALSE(rm->ApplyPitch(PitchCall::Ball).Ok());
    EXPECT_FALSE(rm->CallGame().Ok());
}

} // namespace
} // namespace kbu::test
