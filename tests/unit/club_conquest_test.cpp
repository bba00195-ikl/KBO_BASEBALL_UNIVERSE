#include "kbu/cards/club_conquest.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <set>

namespace {

using namespace kbu;
using namespace kbu::cards;

const std::filesystem::path kPack = std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/kbo_2026";

const Catalog& Cat()
{
    static const Catalog cat = [] {
        auto c = Catalog::Load(kPack);
        EXPECT_TRUE(c.Ok());
        return std::move(c).Value();
    }();
    return cat;
}

Club NewClub()
{
    auto club = StartClub(Cat(), "kbo:team_lotte", "시험 클럽", 0x18212B, "kbo:stadium_sajik", 7);
    EXPECT_TRUE(club.Ok());
    Club c = std::move(club).Value();
    c.conquest = StartConquest(c.startTeam, 99);
    return c;
}

int Lotte() { return ConquestTeamOf("kbo:team_lotte"); }

// 내 칸 옆의 남의 칸 하나 (본거지면 home 이 참일 때만)
std::pair<int, int> Front(const Conquest& c, bool home)
{
    for (int i = 0; i < static_cast<int>(c.owner.size()); ++i) {
        if (c.owner[static_cast<size_t>(i)] != c.me) {
            continue;
        }
        for (const int n : ConquestNeighbors(i)) {
            const bool isHome = ConquestHomeOwner(n) >= 0 && c.owner[static_cast<size_t>(n)] == ConquestHomeOwner(n);
            if (c.owner[static_cast<size_t>(n)] != c.me && isHome == home) {
                return {i, n};
            }
        }
    }
    return {-1, -1};
}

} // namespace

TEST(ClubConquest, MapIsSouthKoreaWithTenSpacedHomes)
{
    const auto& cells = ConquestCells();
    EXPECT_EQ(cells.size(), 147u);
    std::set<int> homes;
    for (int t = 0; t < kConquestTeams; ++t) {
        homes.insert(ConquestHome(t));
        EXPECT_EQ(ConquestHomeOwner(ConquestHome(t)), t);
    }
    EXPECT_EQ(homes.size(), 10u);
    // 이웃은 서로 이웃이고, 칸마다 6개 이하
    for (int i = 0; i < static_cast<int>(cells.size()); ++i) {
        EXPECT_LE(ConquestNeighbors(i).size(), 6u);
        for (const int n : ConquestNeighbors(i)) {
            const auto& back = ConquestNeighbors(n);
            EXPECT_NE(std::find(back.begin(), back.end(), i), back.end());
        }
    }
    // 본거지끼리 붙어 있지 않다 (사이에 빈 칸이 하나 이상)
    for (int a = 0; a < kConquestTeams; ++a) {
        for (const int n : ConquestNeighbors(ConquestHome(a))) {
            EXPECT_LT(ConquestHomeOwner(n), 0);
        }
    }
}

TEST(ClubConquest, StartsWithOneFanEverywhereAndFiveAtHomes)
{
    const Conquest c = StartConquest("kbo:team_lotte", 1);
    EXPECT_TRUE(c.active);
    EXPECT_EQ(c.me, Lotte());
    EXPECT_EQ(c.turn, 1);
    EXPECT_EQ(c.phase, ConquestPhase::Attack);
    for (size_t i = 0; i < c.fans.size(); ++i) {
        const int want = ConquestHomeOwner(static_cast<int>(i)) >= 0 ? kConquestHomeFans : c.owner[i] >= 0 ? kConquestStartFans : 1;
        EXPECT_EQ(c.fans[i], want);
    }
    EXPECT_EQ(c.owner[static_cast<size_t>(ConquestHome(c.me))], c.me);
    EXPECT_GE(ConquestCellsOf(c, c.me), 3);
    EXPECT_EQ(ConquestHomesTaken(c), 0);
    // 1턴부터 공격할 칸이 있다
    bool any = false;
    for (int i = 0; i < static_cast<int>(c.owner.size()); ++i) {
        for (const int n : ConquestNeighbors(i)) {
            any = any || ConquestCanAttack(c, i, n);
        }
    }
    EXPECT_TRUE(any);
}

TEST(ClubConquest, AttackNeedsMoreFansThanDefendersAndLeavesOne)
{
    Club club = NewClub();
    Conquest& c = club.conquest;
    const auto [from, to] = Front(c, false);
    ASSERT_GE(from, 0);
    c.fans[static_cast<size_t>(to)] = 3;
    c.fans[static_cast<size_t>(from)] = 4;
    EXPECT_EQ(ConquestMaxSend(c, from), 3);
    EXPECT_EQ(ConquestAttack(c, from, to, 4), AttackResult::Refused); // 1은 남긴다
    EXPECT_EQ(ConquestAttack(c, from, to, 3), AttackResult::TooFew);  // 3 대 3
    c.fans[static_cast<size_t>(from)] = 6;
    EXPECT_EQ(ConquestAttack(c, from, to, 5), AttackResult::Captured);
    EXPECT_EQ(c.owner[static_cast<size_t>(to)], c.me);
    EXPECT_EQ(c.fans[static_cast<size_t>(to)], 2);
    EXPECT_EQ(c.fans[static_cast<size_t>(from)], 1);
}

TEST(ClubConquest, HomeNeedsAGameAndLosingCostsHalf)
{
    Club club = NewClub();
    Conquest& c = club.conquest;
    // 본거지 옆에 내 칸을 만든다
    const int target = ConquestHome(ConquestTeamOf("kbo:team_nc"));
    ASSERT_FALSE(ConquestNeighbors(target).empty());
    const int from = ConquestNeighbors(target).front();
    c.owner[static_cast<size_t>(from)] = c.me;
    c.fans[static_cast<size_t>(from)] = 9;
    EXPECT_EQ(ConquestAttack(c, from, target, 8), AttackResult::NeedGame);
    EXPECT_EQ(c.battle.to, target);
    EXPECT_FALSE(ConquestCanAttack(c, from, target)); // 경기 중에는 다른 공격 없음
    const std::int64_t coins = club.coins;
    ConquestOutcome lost = FinishConquestBattle(club, false, true);
    EXPECT_FALSE(lost.captured);
    EXPECT_EQ(lost.lost, 4);
    EXPECT_EQ(c.fans[static_cast<size_t>(from)], 5);
    EXPECT_EQ(c.battle.to, -1);
    EXPECT_GE(club.coins, coins);

    EXPECT_EQ(ConquestAttack(c, from, target, 4), AttackResult::NeedGame);
    ConquestOutcome won = FinishConquestBattle(club, true, true);
    EXPECT_TRUE(won.captured);
    EXPECT_EQ(c.owner[static_cast<size_t>(target)], c.me);
    EXPECT_EQ(c.fans[static_cast<size_t>(target)], 4);
    EXPECT_EQ(ConquestHomesTaken(c), 1);
    EXPECT_FALSE(ConquestAlive(c, ConquestTeamOf("kbo:team_nc")));
}

TEST(ClubConquest, TurnGoesAttackReinforceMoveThenAi)
{
    Club club = NewClub();
    Conquest& c = club.conquest;
    const int cells = ConquestCellsOf(c, c.me);
    ConquestNextPhase(c);
    EXPECT_EQ(c.phase, ConquestPhase::Reinforce);
    EXPECT_EQ(c.toPlace, cells); // 칸 수만큼 1씩
    const int home = ConquestHome(c.me);
    EXPECT_TRUE(ConquestPlace(c, home));
    EXPECT_EQ(c.fans[static_cast<size_t>(home)], kConquestHomeFans + 1);
    EXPECT_FALSE(ConquestPlace(c, ConquestHome(0) == home ? ConquestHome(1) : ConquestHome(0))); // 남의 칸에는 못 놓는다
    const int before = ConquestFansOf(c, c.me);
    ConquestNextPhase(c); // 남은 팬은 본거지에
    EXPECT_EQ(c.phase, ConquestPhase::Move);
    EXPECT_EQ(ConquestFansOf(c, c.me), before + cells - 1);
    const int next = ConquestNeighbors(home).front();
    ASSERT_EQ(c.owner[static_cast<size_t>(next)], c.me);
    const int had = c.fans[static_cast<size_t>(next)];
    EXPECT_TRUE(ConquestMove(c, home, next));
    EXPECT_EQ(c.fans[static_cast<size_t>(next)], had + 1);
    const int aiFans = ConquestFansOf(c, ConquestTeamOf("kbo:team_kia"));
    ConquestNextPhase(c);
    EXPECT_EQ(c.turn, 2);
    EXPECT_EQ(c.phase, ConquestPhase::Attack);
    EXPECT_GT(ConquestFansOf(c, ConquestTeamOf("kbo:team_kia")), aiFans); // AI 도 보충했다
}

TEST(ClubConquest, AiIsDeterministicAndNeverTakesHomes)
{
    Conquest a = StartConquest("kbo:team_lotte", 5);
    Conquest b = StartConquest("kbo:team_lotte", 5);
    for (int t = 0; t < 30; ++t) {
        ConquestAiTurn(a);
        ConquestAiTurn(b);
        ++a.turn;
        ++b.turn;
    }
    EXPECT_EQ(a.owner, b.owner);
    EXPECT_EQ(a.fans, b.fans);
    for (int t = 0; t < kConquestTeams; ++t) {
        EXPECT_EQ(a.owner[static_cast<size_t>(ConquestHome(t))], t);
    }
    EXPECT_GT(ConquestCellsOf(a, ConquestTeamOf("kbo:team_kia")), 3); // AI 가 땅을 넓혔다
}

TEST(ClubConquest, GoalsPayOnce)
{
    Club club = NewClub();
    Conquest& c = club.conquest;
    c.fans[static_cast<size_t>(ConquestHome(c.me))] = 40;
    const auto packs = club.packs["normal"];
    const std::vector<int> got = ClaimConquestGoals(club);
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0], 0);
    EXPECT_EQ(club.packs["normal"], packs + 2);
    EXPECT_TRUE(ClaimConquestGoals(club).empty());
    EXPECT_TRUE(ConquestGoalGot(club, 0));
}

TEST(ClubConquest, SavesAndLoads)
{
    Club club = NewClub();
    ConquestNextPhase(club.conquest);
    ConquestPlace(club.conquest, ConquestHome(club.conquest.me));
    const auto file = std::filesystem::temp_directory_path() / "kbu_conquest_test.json";
    ASSERT_TRUE(SaveClub(file, club).Ok());
    auto back = LoadClub(file);
    ASSERT_TRUE(back.Ok());
    const Conquest& c = back.Value().conquest;
    EXPECT_TRUE(c.active);
    EXPECT_EQ(c.phase, ConquestPhase::Reinforce);
    EXPECT_EQ(c.toPlace, club.conquest.toPlace);
    EXPECT_EQ(c.seed, club.conquest.seed);
    EXPECT_EQ(c.owner, club.conquest.owner);
    EXPECT_EQ(c.fans, club.conquest.fans);
    EXPECT_EQ(c.battle.to, -1);
    std::filesystem::remove(file);
}
