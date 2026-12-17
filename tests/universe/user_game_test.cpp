// 6단계 M3 (18 §6): 사용자 구단 경기 운영 — 라인업·로테이션 지정, 우리 경기를 화면(ILiveGame)에서 진행
#include "kbu/match/interactive.hpp"
#include "kbu/persist/save.hpp"
#include "kbu/universe/universe.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

namespace {

using namespace kbu;
using namespace kbu::universe;
using calendar::Date;
namespace fs = std::filesystem;

const fs::path kPack = fs::path(KBU_SOURCE_DIR) / "data/packs/test_league";

// AI 추천을 그대로 따르는 화면 (IHumanController 기본 구현 = AI 와 같은 결정)
class EchoLive : public ILiveGame
{
public:
    struct Echo : match::IHumanController
    {
        bool ControlsPitching(const match::GameState&, int) override { return true; }
        bool ControlsBatting(const match::GameState&, int) override { return true; }
        bool ControlsTactics(const match::GameState&, int) override { return true; }
        bool ControlsRunning(const match::GameState&, int) override { return true; }
        match::HumanPitch ChoosePitch(const match::PitchPrompt& p) override
        {
            match::HumanPitch h;
            h.decision = p.suggestion;
            h.input.neutral = true;
            return h;
        }
        match::HumanSwing ChooseSwing(const match::SwingPrompt& p) override
        {
            match::HumanSwing h;
            h.choice = p.aiChoice;
            h.input.neutral = true;
            return h;
        }
    } echo;
    struct Count : match::IEventSink
    {
        int events = 0;
        void OnEvent(const match::GameEvent&) override { ++events; }
    } sink;
    int begun = 0;
    int ended = 0;
    TeamId team;
    match::IHumanController* BeginLiveGame(const match::GameSetup& s, const league::ScheduledGame&) override
    {
        EXPECT_TRUE(s.away.team == team || s.home.team == team);
        ++begun;
        return &echo;
    }
    match::IEventSink* LiveSink() override { return &sink; }
    void EndLiveGame(const Result<match::GameSummary>& r) override
    {
        EXPECT_TRUE(r.Ok());
        ++ended;
    }
};

std::uint64_t CombinedHash(const Universe& u)
{
    return u.State().hash;
}

// 우리 경기를 화면 통로로 치러도 AI 와 같은 결정이면 세계가 똑같이 흘러간다 (결정론 유지)
TEST(User_Game, LiveGameEchoKeepsWorldIdentical)
{
    auto a = Universe::Create(kPack, 77, 2026);
    auto b = Universe::Create(kPack, 77, 2026);
    ASSERT_TRUE(a.Ok() && b.Ok());
    Universe& ua = *a.Value();
    Universe& ub = *b.Value();
    const TeamId team = ua.Pack().TopTeams()[2];
    for (Universe* u : {&ua, &ub}) {
        ASSERT_TRUE(u->UserCommandRun(team, "control", {"on"}).Ok());
        ASSERT_TRUE(u->UserCommandRun(team, "delegate", {"game", "user"}).Ok());
    }
    EchoLive live;
    live.team = team;
    ub.SetLiveGame(&live);
    ASSERT_TRUE(ua.AdvanceTo(Date::FromYmd(2026, 4, 20)).Ok());
    ASSERT_TRUE(ub.AdvanceTo(Date::FromYmd(2026, 4, 20)).Ok());
    EXPECT_GT(live.begun, 5);
    EXPECT_EQ(live.begun, live.ended);
    EXPECT_GT(live.sink.events, live.begun * 100);
    EXPECT_EQ(CombinedHash(ua), CombinedHash(ub));
    EXPECT_EQ(ua.State().games.size(), ub.State().games.size());
    EXPECT_TRUE(ub.CheckIntegrity(true).empty());
}

// 라인업을 AI 에게 맡긴 구단도 경기는 화면으로 직접 하거나 볼 수 있다
TEST(User_Game, LiveGameStartsEvenWhenAiPicksLineup)
{
    auto a = Universe::Create(kPack, 77, 2026);
    ASSERT_TRUE(a.Ok());
    Universe& u = *a.Value();
    const TeamId team = u.Pack().TopTeams()[2];
    ASSERT_TRUE(u.UserCommandRun(team, "control", {"on"}).Ok());
    ASSERT_TRUE(std::as_const(u).User(team)->aiGame);
    EchoLive live;
    live.team = team;
    u.SetLiveGame(&live);
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2026, 4, 5)).Ok());
    EXPECT_GT(live.begun, 0);
    EXPECT_EQ(live.begun, live.ended);
}

// 라인업·로테이션 지정이 경기에 쓰이고, 저장·불러오기 뒤에도 남는다
TEST(User_Game, LineupAndRotationApplyAndPersist)
{
    auto a = Universe::Create(kPack, 78, 2026);
    ASSERT_TRUE(a.Ok());
    Universe& u = *a.Value();
    const TeamId team = u.Pack().TopTeams()[1];
    ASSERT_TRUE(u.UserCommandRun(team, "control", {"on"}).Ok());
    ASSERT_TRUE(u.UserCommandRun(team, "delegate", {"game", "user"}).Ok());
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2026, 4, 5)).Ok());
    // 오늘 AI 가 쓰는 라인업을 거꾸로 한 타순 + 로테이션은 투수 2명만 번갈아
    const auto& roster = u.Pack().GetTeam(team).roster;
    std::vector<PlayerId> pitchers;
    for (PlayerId id : roster) {
        if (u.Pack().players[id.value].role == domain::RegisteredRole::Pitcher && pitchers.size() < 2) {
            pitchers.push_back(id);
        }
    }
    ASSERT_EQ(pitchers.size(), 2u);
    // 마지막 경기의 라인업 이벤트에서 우리 팀 라인업을 얻는다
    const GameRecord* last = nullptr;
    for (const auto& g : u.State().games) {
        if (g.away == team || g.home == team) {
            last = &g;
        }
    }
    ASSERT_NE(last, nullptr);
    auto ev = u.GameEvents(*last);
    ASSERT_TRUE(ev.Ok());
    match::LineupData lineup;
    for (const auto& e : ev.Value()) {
        if (e.type == match::EventType::LineupSet) {
            const auto& d = std::get<match::LineupData>(e.data);
            if ((d.team == match::kAway) == (last->away == team)) {
                lineup = d;
            }
        }
    }
    std::vector<std::string> args;
    for (int k = 8; k >= 0; --k) {
        const auto pos = lineup.positions[static_cast<std::size_t>(k)];
        const std::string key = std::string(domain::kPositionKeys[domain::PositionIndex(pos)]);
        args.push_back(pos == domain::Position::Pitcher ? "-:P" : u.Pack().players[lineup.order[static_cast<std::size_t>(k)].value].sourceId + ":" + key);
    }
    auto lr = u.UserCommandRun(team, "lineup", args);
    ASSERT_TRUE(lr.Ok()) << (lr.Ok() ? "" : lr.GetError().message);
    auto rr = u.UserCommandRun(team, "rotation", {u.Pack().players[pitchers[0].value].sourceId,
                                                  u.Pack().players[pitchers[1].value].sourceId});
    ASSERT_TRUE(rr.Ok()) << (rr.Ok() ? "" : rr.GetError().message);
    EXPECT_FALSE(u.UserCommandRun(team, "lineup", {"x:C"}).Ok()); // 9명 아님

    const fs::path dir = fs::temp_directory_path() / "kbu_tests" / "user_game";
    fs::remove_all(dir);
    fs::create_directories(dir);
    ASSERT_TRUE(persist::SaveUniverse(u, dir / "u.kbu").Ok());
    auto loaded = persist::LoadUniverse(dir / "u.kbu");
    ASSERT_TRUE(loaded.Ok()) << (loaded.Ok() ? "" : loaded.GetError().message);
    Universe& v = *loaded.Value();
    const UserControl* uc = static_cast<const Universe&>(v).User(team);
    ASSERT_NE(uc, nullptr);
    EXPECT_FALSE(uc->aiGame);
    EXPECT_TRUE(uc->lineupSet);
    EXPECT_EQ(uc->rotation.size(), 2u);

    const std::size_t before = v.State().games.size();
    ASSERT_TRUE(v.AdvanceDays(8).Ok());
    int ours = 0;
    int reversed = 0;
    int starterFromRotation = 0;
    for (std::size_t i = before; i < v.State().games.size(); ++i) {
        const GameRecord& g = v.State().games[i];
        if (g.away != team && g.home != team) {
            continue;
        }
        ++ours;
        auto evs = v.GameEvents(g);
        ASSERT_TRUE(evs.Ok());
        for (const auto& e : evs.Value()) {
            if (e.type != match::EventType::LineupSet) {
                continue;
            }
            const auto& d = std::get<match::LineupData>(e.data);
            if ((d.team == match::kAway) != (g.away == team)) {
                continue;
            }
            bool same = true;
            for (std::size_t k = 0; k < 9; ++k) {
                same = same && d.positions[k] == lineup.positions[8 - k] &&
                       (d.positions[k] == domain::Position::Pitcher || d.order[k] == lineup.order[8 - k]);
            }
            reversed += same ? 1 : 0;
            starterFromRotation += (d.pitcher == pitchers[0] || d.pitcher == pitchers[1]) ? 1 : 0;
        }
    }
    EXPECT_GT(ours, 3);
    EXPECT_GT(reversed, 0);           // 출전 불가 선수가 없는 날은 지정 라인업
    EXPECT_GT(starterFromRotation, 0); // 휴식 중이 아니면 지정 로테이션
    EXPECT_TRUE(v.CheckIntegrity(true).empty());
}

} // namespace
