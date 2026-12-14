// 승리·패전·세이브·홀드·블론세이브 투수 판정 케이스 (9.17~9.19, KBO 홀드 규정).
#include "rules_fixture.hpp"

#include <algorithm>

namespace kbu::test {
namespace {

class DecisionTest : public RulesFixture
{
protected:
    // 지금 반 이닝을 끝내고 다음 반 이닝도 끝낸다 (= 공수 한 번씩)
    void Halves(int n)
    {
        for (int i = 0; i < n; ++i) {
            EndHalf();
        }
    }
    static bool Has(const std::vector<PlayerId>& v, std::uint32_t id)
    {
        return std::find(v.begin(), v.end(), P(id)) != v.end();
    }
};

TEST_F(DecisionTest, StarterWinHoldsAndSave)
{
    Play(Hit(4)); // 1회초 원정 1:0
    Halves(1 + 12); // 1회초 종료 + 1~6회말·2~7회초 → 7회말 시작
    ASSERT_EQ(S().inning, 7);
    ASSERT_EQ(S().half, Half::Bottom);
    ChangePitcher(kAway, kAwayBase + 10);
    Halves(2);
    ChangePitcher(kAway, kAwayBase + 11);
    Halves(2);
    ChangePitcher(kAway, kAwayBase + 12);
    Halves(1);
    ASSERT_TRUE(S().final);
    const auto d = End().decisions;
    EXPECT_EQ(d.win, P(kAwayBase + 9));
    EXPECT_EQ(d.loss, P(kHomeBase + 9));
    EXPECT_EQ(d.save, P(kAwayBase + 12));
    EXPECT_TRUE(Has(d.holds, kAwayBase + 10));
    EXPECT_TRUE(Has(d.holds, kAwayBase + 11));
    EXPECT_FALSE(Has(d.holds, kAwayBase + 12));
    EXPECT_TRUE(d.blownSaves.empty());
}

TEST_F(DecisionTest, StarterShortOfFiveInningsWinGoesToBestReliever)
{
    Play(Hit(4));
    Halves(1 + 8); // 5회말 시작 (선발 4이닝)
    ASSERT_EQ(S().inning, 5);
    ChangePitcher(kAway, kAwayBase + 10);
    Halves(4); // 5·6회말
    ChangePitcher(kAway, kAwayBase + 11);
    Halves(5); // 7·8·9회말
    ASSERT_TRUE(S().final);
    const auto d = End().decisions;
    EXPECT_EQ(d.win, P(kAwayBase + 11)); // 9아웃 > 6아웃
    EXPECT_FALSE(d.save.IsValid());      // 마무리가 승리 투수
    EXPECT_TRUE(Has(d.holds, kAwayBase + 10));
}

TEST_F(DecisionTest, BlownSaveThenWinForReliever)
{
    Play(Hit(4));
    Halves(1 + 12);
    ChangePitcher(kAway, kAwayBase + 10);
    Play(Hit(4)); // 7회말 동점 허용
    Halves(1);    // 8회초
    Play(Hit(4)); // 원정 재역전
    Halves(1);
    ChangePitcher(kAway, kAwayBase + 11);
    Halves(3);
    ASSERT_TRUE(S().final);
    const auto d = End().decisions;
    EXPECT_EQ(d.win, P(kAwayBase + 10));
    EXPECT_EQ(d.loss, P(kHomeBase + 9));
    EXPECT_EQ(d.save, P(kAwayBase + 11));
    EXPECT_TRUE(Has(d.blownSaves, kAwayBase + 10));
    EXPECT_FALSE(Has(d.holds, kAwayBase + 10));
}

TEST_F(DecisionTest, WalkOffLossToClosersRunner)
{
    Play(Hit(4));
    Halves(1 + 16); // 9회말 시작
    ASSERT_EQ(S().inning, 9);
    ChangePitcher(kAway, kAwayBase + 12);
    Walk();
    Play(Hit(4, {Adv(1, 4)}));
    ASSERT_TRUE(S().final);
    const auto d = End().decisions;
    EXPECT_EQ(d.win, P(kHomeBase + 9));
    EXPECT_EQ(d.loss, P(kAwayBase + 12));
    EXPECT_TRUE(Has(d.blownSaves, kAwayBase + 12));
    EXPECT_FALSE(d.save.IsValid());
}

TEST_F(DecisionTest, LossChargedToPitcherOfGoAheadRunnerEvenAfterRemoval)
{
    Play(Hit(1)); // 1회초 원정 주자 (홈 선발 책임)
    ChangePitcher(kHome, kHomeBase + 10, true);
    Play(Hit(2, {Adv(1, 4)})); // 결승 득점 = 홈 선발 책임 주자
    Halves(1 + 17);
    ASSERT_TRUE(S().final);
    EXPECT_EQ(End().decisions.loss, P(kHomeBase + 9));
}

TEST_F(DecisionTest, SaveWithTyingRunOnDeck)
{
    Walk();
    Walk();
    Walk();
    Play(Hit(4, {Adv(1, 4), Adv(2, 4), Adv(3, 4)})); // 4:0
    Halves(1 + 16);
    Walk();
    Walk(); // 9회말 무사 1·2루, 리드 4 = 주자 2 + 타자 + 대기 타자
    ChangePitcher(kAway, kAwayBase + 12);
    K();
    K();
    K();
    ASSERT_TRUE(S().final);
    EXPECT_EQ(End().decisions.save, P(kAwayBase + 12));
}

TEST_F(DecisionTest, NoSaveWithBigLeadShortOutingNoTyingRun)
{
    Walk();
    Walk();
    Walk();
    Play(Hit(4, {Adv(1, 4), Adv(2, 4), Adv(3, 4)})); // 4:0
    Halves(1 + 16);
    ChangePitcher(kAway, kAwayBase + 12);
    K();
    K();
    K();
    EXPECT_FALSE(End().decisions.save.IsValid());
}

TEST_F(DecisionTest, ThreeInningSaveWithBigLead)
{
    for (int i = 0; i < 3; ++i) {
        Walk();
    }
    Play(Hit(4, {Adv(1, 4), Adv(2, 4), Adv(3, 4)}));
    Play(Hit(4)); // 5:0
    Halves(1 + 12); // 7회말
    ChangePitcher(kAway, kAwayBase + 12);
    Halves(5);
    ASSERT_TRUE(S().final);
    EXPECT_EQ(End().decisions.save, P(kAwayBase + 12));
    EXPECT_TRUE(End().decisions.holds.empty());
}

TEST_F(DecisionTest, HoldRequiresAnOut)
{
    Play(Hit(4));
    Halves(1 + 12);
    ChangePitcher(kAway, kAwayBase + 10);
    Walk(); // 아웃 없이 강판
    ChangePitcher(kAway, kAwayBase + 11);
    Halves(5);
    ASSERT_TRUE(S().final);
    const auto d = End().decisions;
    EXPECT_FALSE(Has(d.holds, kAwayBase + 10));
}

TEST_F(DecisionTest, HomeWinCompleteGame)
{
    Halves(1);
    Play(Hit(4));
    Halves(1 + 15);
    ASSERT_TRUE(S().final);
    const auto d = End().decisions;
    EXPECT_EQ(d.win, P(kHomeBase + 9));
    EXPECT_EQ(d.loss, P(kAwayBase + 9));
    EXPECT_FALSE(d.save.IsValid());
    EXPECT_EQ(S().appearances[1].outsRecorded, 27);
}

} // namespace
} // namespace kbu::test
