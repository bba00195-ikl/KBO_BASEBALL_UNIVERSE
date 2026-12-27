#include "kbu/cards/club_event.hpp"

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

Club NewClub(std::uint64_t seed = 7)
{
    auto club = StartClub(Cat(), "kbo:team_lg", "시험 클럽", 0x18212B, "kbo:stadium_jamsil", seed);
    EXPECT_TRUE(club.Ok());
    return std::move(club).Value();
}

// 모든 카드를 한 장씩 가진 클럽 (조건 편성이 늘 채워진다)
Club RichClub()
{
    Club c = NewClub();
    for (const Card& card : Cat().Cards()) {
        c.owned[card.id] = 1;
    }
    return c;
}

std::vector<std::string> Ids(const Lineup& l)
{
    std::vector<std::string> v(l.order.begin(), l.order.end());
    v.insert(v.end(), l.bench.begin(), l.bench.end());
    v.insert(v.end(), l.rotation.begin(), l.rotation.end());
    v.insert(v.end(), l.bullpen.begin(), l.bullpen.end());
    return v;
}

TEST(Cards_Event, ListHasSixEvents)
{
    ASSERT_EQ(Events().size(), 6u);
    std::set<std::string> ids;
    for (const EventDef& e : Events()) {
        ids.insert(e.id);
        EXPECT_EQ(FindEvent(e.id), &e);
    }
    EXPECT_EQ(ids.size(), 6u);
    EXPECT_EQ(FindEvent("nope"), nullptr);
}

// 조건 편성에는 조건에 맞는 카드만 들어가고, 27장을 채운다
TEST(Cards_Event, LineupKeepsRule)
{
    const Club club = RichClub();
    for (const EventDef& e : Events()) {
        const std::string org = EventOrg(e, club, "kbo:team_kia");
        const EventLineup l = MakeEventLineup(Cat(), club, e, org);
        ASSERT_TRUE(l.ok) << e.id << " " << (l.missing.empty() ? "" : l.missing.front());
        for (const std::string& id : Ids(l.lineup)) {
            const Card* c = Cat().Find(id);
            ASSERT_NE(c, nullptr) << e.id;
            EXPECT_TRUE(EventAllows(e, *c, org)) << e.id << " " << id;
        }
        EXPECT_GT(l.score, 40.0) << e.id;
    }
}

// 시작 팀(27장, LG)만 있으면 내 구단 이벤트는 들어가고, 다른 구단 이벤트는 모자란 것을 알려 준다
TEST(Cards_Event, StartTeamCanEnterTeamEvent)
{
    const Club club = NewClub();
    const EventDef* mine = FindEvent("my_team");
    ASSERT_NE(mine, nullptr);
    EXPECT_TRUE(MakeEventLineup(Cat(), club, *mine, EventOrg(*mine, club, "")).ok);
    // 다른 구단 카드는 없으니 구단 대항전(KIA)은 모자란 것을 알려 준다
    const EventDef* pick = FindEvent("team_vs");
    const EventLineup kia = MakeEventLineup(Cat(), club, *pick, "kbo:team_kia");
    EXPECT_FALSE(kia.ok);
    ASSERT_FALSE(kia.missing.empty());
    EXPECT_NE(kia.missing.front().find("장"), std::string::npos);
}

// 이길수록 상대가 세진다: -6 에서 1승마다 +1, 12승부터 +6
TEST(Cards_Event, TargetRampsWithWins)
{
    EXPECT_DOUBLE_EQ(EventTarget(70.2, 0), 64.0);
    EXPECT_DOUBLE_EQ(EventTarget(70.2, 6), 70.0);
    EXPECT_DOUBLE_EQ(EventTarget(70.2, 12), 76.0);
    EXPECT_DOUBLE_EQ(EventTarget(70.2, 30), 76.0);
    for (int w = 1; w <= kEventGoal; ++w) {
        EXPECT_GT(EventTarget(65.0, w), EventTarget(65.0, w - 1));
    }
}

// 상대도 조건 안에서 만들고 목표 점수에 가깝다
TEST(Cards_Event, OpponentKeepsRuleAndTarget)
{
    for (const char* id : {"normal_max", "pitch70", "team_vs"}) {
        const EventDef* e = FindEvent(id);
        const std::string org = "kbo:team_doosan";
        const Opponent o = MakeEventOpponent(Cat(), *e, org, 58.0, 99);
        EXPECT_TRUE(o.full) << id;
        for (const std::string& cid : Ids(o.lineup)) {
            const Card* c = Cat().Find(cid);
            ASSERT_NE(c, nullptr) << id;
            EXPECT_TRUE(e->kind == EventRule::PickTeam ? c->orgTeamId == org : EventAllows(*e, *c, "")) << id << " " << cid;
        }
        EXPECT_NEAR(o.score, 58.0, 3.0) << id;
        const Opponent again = MakeEventOpponent(Cat(), *e, org, 58.0, 99);
        EXPECT_EQ(Ids(again.lineup), Ids(o.lineup)); // 같은 시드면 같은 덱
    }
}

// 승리 단계 보상은 그 승리에 한 번, 경기 보상은 이길수록 커지고, 12승 뒤에도 계속 할 수 있다
TEST(Cards_Event, StepsPayOnceAndGrow)
{
    Club club = NewClub();
    const EventDef& e = *FindEvent("live_only");
    std::int64_t lastCoins = 0;
    int steps = 0;
    for (int g = 0; g < 16; ++g) {
        const std::int64_t packs = club.packs["tier_rare"];
        const EventOutcome o = FinishEventGame(club, e, true, false);
        EXPECT_EQ(o.wins, g + 1);
        EXPECT_GE(o.game.coins, lastCoins);
        lastCoins = o.game.coins;
        steps += static_cast<int>(o.reached.size());
        if (o.wins == kEventGoal) {
            ASSERT_EQ(o.reached.size(), 1u);
            EXPECT_EQ(club.packs["tier_rare"], packs + 2);
        }
    }
    EXPECT_EQ(steps, static_cast<int>(EventSteps().size()));
    EXPECT_EQ(EventWins(club, e), 16);
    // 1패는 판이 이어진다
    const EventOutcome lost = FinishEventGame(club, e, false, false);
    EXPECT_EQ(lost.wins, 16);
    EXPECT_EQ(lost.losses, 1);
    EXPECT_FALSE(lost.runOver);
    EXPECT_TRUE(lost.reached.empty());
    EXPECT_EQ(lost.game.coins, 50);
    // 다른 이벤트는 따로 센다
    EXPECT_EQ(EventWins(club, *FindEvent("pitch70")), 0);
}

// 이긴 수는 저장된다
TEST(Cards_Event, TwoLossesStartOver)
{
    Club club = NewClub();
    const EventDef& e = *FindEvent("special_max");
    FinishEventGame(club, e, true, false);
    FinishEventGame(club, e, false, false);
    const std::int64_t normal = club.packs["normal"];
    EventOutcome o = FinishEventGame(club, e, true, false);
    EXPECT_EQ(o.wins, 2);
    EXPECT_EQ(o.losses, 1);
    EXPECT_GT(EventTarget(60.0, EventWins(club, e)), EventTarget(60.0, 0));
    o = FinishEventGame(club, e, false, false); // 2패: 판 끝
    EXPECT_TRUE(o.runOver);
    EXPECT_EQ(o.wins, 2);
    EXPECT_EQ(o.losses, kEventLosses);
    EXPECT_EQ(EventWins(club, e), 0);
    EXPECT_EQ(EventLosses(club, e), 0);
    EXPECT_EQ(EventBest(club, e), 2);
    // 새 판 1승: 상대는 다시 약하고, 1승 보상은 이미 받아서 또 안 준다
    o = FinishEventGame(club, e, true, false);
    EXPECT_EQ(o.wins, 1);
    EXPECT_TRUE(o.reached.empty());
    EXPECT_EQ(club.packs["normal"], normal);
    // 새 판에서 3승에 처음 닿으면 3승 보상
    FinishEventGame(club, e, true, false);
    o = FinishEventGame(club, e, true, false);
    ASSERT_EQ(o.reached.size(), 1u);
    EXPECT_EQ(o.reached[0].wins, 3);
    EXPECT_EQ(EventBest(club, e), 3);
}

TEST(Cards_Event, WinsSurviveSave)
{
    Club club = NewClub();
    const EventDef& e = *FindEvent("pitch70");
    FinishEventGame(club, e, true, true);
    FinishEventGame(club, e, false, true);
    FinishEventGame(club, e, true, true);
    const auto file = std::filesystem::temp_directory_path() / "kbu_event_test.json";
    ASSERT_TRUE(SaveClub(file, club).Ok());
    auto back = LoadClub(file);
    ASSERT_TRUE(back.Ok());
    EXPECT_EQ(EventWins(back.Value(), e), 2);
    EXPECT_EQ(EventBest(back.Value(), e), 2);
    EXPECT_EQ(EventLosses(back.Value(), e), 1);
    std::filesystem::remove(file);
}

} // namespace
