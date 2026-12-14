// 선수 교체·재출전 금지·DH 소멸·투수 교체 제한·마운드 방문 규칙 케이스.
#include "rules_fixture.hpp"

namespace kbu::test {
namespace {

using SubTest = RulesFixture;

TEST_F(SubTest, PinchHitterTakesSlotAndPosition)
{
    Sub(kAway, SubKind::PinchHitter, kAwayBase, 150, Position::CenterField);
    EXPECT_EQ(S().CurrentBatter(), P(150));
    EXPECT_EQ(S().teams[kAway].positions[0], Position::CenterField);
    EXPECT_TRUE(S().teams[kAway].IsRemoved(P(kAwayBase)));
    Walk();
    EXPECT_TRUE(BaseIs(1, 150));
}

TEST_F(SubTest, PinchHitterOnlyForCurrentBatter)
{
    EXPECT_FALSE(rm->Substitute(kAway, SubKind::PinchHitter, P(kAwayBase + 1), P(150), Position::Shortstop).Ok());
    EXPECT_FALSE(rm->Substitute(kHome, SubKind::PinchHitter, P(kHomeBase), P(250), Position::CenterField).Ok());
}

TEST_F(SubTest, RemovedPlayerCannotReenter)
{
    Sub(kAway, SubKind::PinchHitter, kAwayBase, 150, Position::CenterField);
    K();
    K();
    K();
    EndHalf();
    // 원정 수비 때 빠진 선수를 다시 넣으려 하면 실패
    EXPECT_FALSE(rm->Substitute(kAway, SubKind::Defensive, P(150), P(kAwayBase), Position::CenterField).Ok());
}

TEST_F(SubTest, PlayerAlreadyInGameCannotSubIn)
{
    EXPECT_FALSE(
        rm->Substitute(kAway, SubKind::PinchHitter, P(kAwayBase), P(kAwayBase + 3), Position::CenterField).Ok());
}

TEST_F(SubTest, PinchRunnerReplacesRunnerKeepsResponsibility)
{
    Play(Hit(1));
    Sub(kAway, SubKind::PinchRunner, kAwayBase, 151, Position::CenterField);
    EXPECT_TRUE(BaseIs(1, 151));
    EXPECT_EQ(S().bases[0]->responsiblePitcher, P(kHomeBase + 9));
    EXPECT_EQ(S().teams[kAway].order[0], P(151));
}

TEST_F(SubTest, PinchRunnerRequiresRunner)
{
    EXPECT_FALSE(rm->Substitute(kAway, SubKind::PinchRunner, P(kAwayBase), P(151), Position::CenterField).Ok());
}

TEST_F(SubTest, DefensiveSubstitution)
{
    Sub(kHome, SubKind::Defensive, kHomeBase + 1, 250, Position::Shortstop);
    EXPECT_EQ(S().teams[kHome].FielderAt(Position::Shortstop), P(250));
}

TEST_F(SubTest, DefensiveSubMustTakeSamePosition)
{
    EXPECT_FALSE(rm->Substitute(kHome, SubKind::Defensive, P(kHomeBase + 1), P(250), Position::ThirdBase).Ok());
}

TEST_F(SubTest, PositionSwitchSwapsFielders)
{
    ASSERT_TRUE(rm->Substitute(kHome, SubKind::PositionSwitch, P(kHomeBase + 1), PlayerId{}, Position::ThirdBase).Ok());
    EXPECT_EQ(S().teams[kHome].FielderAt(Position::ThirdBase), P(kHomeBase + 1));
    EXPECT_EQ(S().teams[kHome].FielderAt(Position::Shortstop), P(kHomeBase + 2));
}

TEST_F(SubTest, PitcherBatsForDhEndsDh)
{
    for (int i = 0; i < 4; ++i) {
        Walk(); // 5번 타자(지명타자)까지
    }
    ASSERT_EQ(S().CurrentBatter(), P(kAwayBase + 4));
    Sub(kAway, SubKind::PinchHitter, kAwayBase + 4, kAwayBase + 9, Position::Pitcher);
    EXPECT_FALSE(S().teams[kAway].dhActive);
    EXPECT_EQ(S().teams[kAway].positions[4], Position::Pitcher);
    EXPECT_EQ(S().CurrentBatter(), P(kAwayBase + 9));
    EXPECT_TRUE(S().teams[kAway].IsRemoved(P(kAwayBase + 4)));
}

TEST_F(SubTest, DhMovingToFieldEndsDhAndPitcherBatsInPlaceOfReplaced)
{
    ASSERT_TRUE(
        rm->Substitute(kHome, SubKind::PositionSwitch, P(kHomeBase + 4), PlayerId{}, Position::LeftField).Ok());
    const TeamState& t = S().teams[kHome];
    EXPECT_FALSE(t.dhActive);
    EXPECT_EQ(t.FielderAt(Position::LeftField), P(kHomeBase + 4));
    EXPECT_EQ(t.order[5], P(kHomeBase + 9)); // 좌익수 타순에 투수
    EXPECT_TRUE(t.IsRemoved(P(kHomeBase + 5)));
}

TEST_F(SubTest, PitcherChangeWithDh)
{
    Walk();
    ChangePitcher(kHome, kHomeBase + 10);
    EXPECT_EQ(S().CurrentPitcher(), P(kHomeBase + 10));
    EXPECT_EQ(S().appearances.size(), 3u);
    EXPECT_FALSE(S().appearances[2].starter);
    EXPECT_EQ(S().appearances[2].entryRunnersOn, 1);
    EXPECT_FALSE(S().appearances[1].active);
}

TEST_F(SubTest, RelieverMustFaceOneBatter)
{
    Walk();
    ChangePitcher(kHome, kHomeBase + 10);
    EXPECT_FALSE(rm->Substitute(kHome, SubKind::Pitcher, P(kHomeBase + 10), P(kHomeBase + 11), Position::Pitcher).Ok());
    // 부상 등 강제 교체는 허용
    EXPECT_TRUE(
        rm->Substitute(kHome, SubKind::Pitcher, P(kHomeBase + 10), P(kHomeBase + 11), Position::Pitcher, true).Ok());
}

TEST_F(SubTest, StarterMustFaceOneBatter)
{
    EXPECT_FALSE(rm->Substitute(kHome, SubKind::Pitcher, P(kHomeBase + 9), P(kHomeBase + 10), Position::Pitcher).Ok());
}

TEST_F(SubTest, RelieverAfterOneBatterCanBeReplaced)
{
    Walk();
    ChangePitcher(kHome, kHomeBase + 10);
    K();
    ChangePitcher(kHome, kHomeBase + 11);
    EXPECT_EQ(S().CurrentPitcher(), P(kHomeBase + 11));
}

TEST_F(SubTest, RemovedPitcherCannotReturn)
{
    Walk();
    ChangePitcher(kHome, kHomeBase + 10);
    K();
    EXPECT_FALSE(rm->Substitute(kHome, SubKind::Pitcher, P(kHomeBase + 10), P(kHomeBase + 9), Position::Pitcher).Ok());
}

TEST_F(SubTest, MoundVisitSecondInSameInningRequiresRemoval)
{
    auto first = rm->MoundVisit(kHome);
    ASSERT_TRUE(first.Ok());
    EXPECT_FALSE(first.Value());
    auto second = rm->MoundVisit(kHome);
    ASSERT_TRUE(second.Ok());
    EXPECT_TRUE(second.Value());
}

TEST_F(SubTest, MoundVisitsResetEachInning)
{
    ASSERT_TRUE(rm->MoundVisit(kHome).Ok());
    EndHalf();
    EndHalf();
    auto v = rm->MoundVisit(kHome);
    ASSERT_TRUE(v.Ok());
    EXPECT_FALSE(v.Value());
}

TEST_F(SubTest, OnlyDefenseCanVisitMound)
{
    EXPECT_FALSE(rm->MoundVisit(kAway).Ok());
}

// ---- DH 없는 경기 ----
class NoDhTest : public RulesFixture
{
protected:
    void SetUp() override { Start({{"game.designatedHitter", 0}}); }
};

TEST_F(NoDhTest, PitcherBatsNinth)
{
    EXPECT_FALSE(S().teams[kAway].dhActive);
    EXPECT_EQ(S().teams[kAway].order[8], P(kAwayBase + 9));
}

TEST_F(NoDhTest, PinchHitForPitcherRequiresPitchingChange)
{
    for (int i = 0; i < 8; ++i) {
        Walk();
    }
    ASSERT_EQ(S().CurrentBatter(), P(kAwayBase + 9));
    Sub(kAway, SubKind::PinchHitter, kAwayBase + 9, 150, Position::Pitcher);
    EndHalf();
    // 원정 수비: 대타로 빠진 투수는 던질 수 없음
    EXPECT_FALSE(rm->ApplyPitch(PitchCall::Ball).Ok());
    ChangePitcher(kAway, kAwayBase + 10);
    EXPECT_TRUE(rm->ApplyPitch(PitchCall::Ball).Ok());
    EXPECT_EQ(S().teams[kAway].order[8], P(kAwayBase + 10));
    EXPECT_TRUE(S().teams[kAway].IsRemoved(P(150)));
}

TEST_F(NoDhTest, PitchingChangeReplacesPitcherSlot)
{
    Walk();
    ChangePitcher(kHome, kHomeBase + 10);
    EXPECT_EQ(S().teams[kHome].order[8], P(kHomeBase + 10));
}

// 더블 스위치: 새 투수는 나간 유격수 타순(2번), 새 유격수는 투수 타순(9번)
TEST_F(NoDhTest, DoubleSwitchSwapsBattingSlots)
{
    // 첫 타자를 상대하기 전에는 불가
    EXPECT_FALSE(rm->DoubleSwitch(kHome, P(kHomeBase + 10), P(kHomeBase + 1), P(250)).Ok());
    Walk();
    ASSERT_EQ(S().teams[kHome].positions[1], Position::Shortstop);
    ASSERT_TRUE(rm->DoubleSwitch(kHome, P(kHomeBase + 10), P(kHomeBase + 1), P(250)).Ok());
    const TeamState& t = S().teams[kHome];
    EXPECT_EQ(t.pitcher, P(kHomeBase + 10));
    EXPECT_EQ(t.order[1], P(kHomeBase + 10));
    EXPECT_EQ(t.positions[1], Position::Pitcher);
    EXPECT_EQ(t.order[8], P(250));
    EXPECT_EQ(t.positions[8], Position::Shortstop);
    EXPECT_TRUE(t.IsRemoved(P(kHomeBase + 1)));
    EXPECT_TRUE(t.IsRemoved(P(kHomeBase + 9)));
    EXPECT_TRUE(rm->ApplyPitch(PitchCall::Ball).Ok());
    // 빠진 선수는 다시 못 들어온다
    EXPECT_FALSE(rm->Substitute(kHome, SubKind::Defensive, P(250), P(kHomeBase + 1), Position::Shortstop).Ok());
}

TEST_F(SubTest, DoubleSwitchNeedsNoDh)
{
    Walk();
    EXPECT_FALSE(rm->DoubleSwitch(kHome, P(kHomeBase + 10), P(kHomeBase + 1), P(250)).Ok());
}

TEST(Rules_Lineup, RejectsInvalidLineups)
{
    auto rs = rules::ResolveRuleSet(TestPack(), "KBO_2026");
    ASSERT_TRUE(rs.Ok());
    RulesModule rm(rs.Value(), nullptr);
    LineupData a;
    LineupData h;
    const Position layout[9] = {Position::CenterField, Position::Shortstop, Position::ThirdBase,
                                Position::FirstBase,   Position::DesignatedHitter, Position::LeftField,
                                Position::RightField,  Position::Catcher, Position::SecondBase};
    for (std::size_t i = 0; i < 9; ++i) {
        a.order[i] = P(kAwayBase + static_cast<std::uint32_t>(i));
        h.order[i] = P(kHomeBase + static_cast<std::uint32_t>(i));
        a.positions[i] = layout[i];
        h.positions[i] = layout[i];
    }
    a.pitcher = P(kAwayBase + 9);
    h.pitcher = P(kHomeBase + 9);

    LineupData dup = a;
    dup.order[1] = dup.order[0];
    EXPECT_FALSE(rm.StartGame({}, dup, h).Ok());

    LineupData twoSs = a;
    twoSs.positions[2] = Position::Shortstop;
    EXPECT_FALSE(rm.StartGame({}, twoSs, h).Ok());

    LineupData pitcherInOrder = a;
    pitcherInOrder.order[4] = a.pitcher;
    EXPECT_FALSE(rm.StartGame({}, pitcherInOrder, h).Ok());

    LineupData shared = h;
    shared.order[0] = a.order[0];
    EXPECT_FALSE(rm.StartGame({}, a, shared).Ok());

    EXPECT_TRUE(rm.StartGame({}, a, h).Ok());
    EXPECT_FALSE(rm.StartGame({}, a, h).Ok()); // 두 번 시작 불가
}

} // namespace
} // namespace kbu::test
