// 별도 프로세스 모드 (20 §3.2 B): 줄로 주고받아도 같은 경기가 되고, 끊겨도 이어지고, 잘못된 입력에 멈추지 않는다
#include "kbu/match/engine.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/match/interactive.hpp"
#include "kbu/match/wire.hpp"
#include "kbu/random/rng.hpp"
#include "../rules/rules_fixture.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <set>
#include <thread>

namespace kbu::test {
namespace {

struct World
{
    rules::RuleSet rs;
    ModelParams params;
    StatisticalModel model;
};

const World& W()
{
    static const World w = [] {
        auto rs = rules::ResolveRuleSet(TestPack(), "KBO_2026");
        auto mp = LoadModelParams(TestPack());
        KBU_ASSERT(rs.Ok() && mp.Ok());
        return World{std::move(rs).Value(), mp.Value(), StatisticalModel(TestPack(), mp.Value())};
    }();
    return w;
}

GameSetup MakeGame(std::size_t g)
{
    const auto teams = TestPack().TopTeams();
    GameSetup s;
    s.away.team = teams[g % teams.size()];
    s.home.team = teams[(g + 1) % teams.size()];
    s.away.rotationSlot = static_cast<int>(g % 5);
    s.home.rotationSlot = static_cast<int>((g + 2) % 5);
    s.seed = random::DeriveSeed(7310, g);
    return s;
}

ControlConfig FullControl()
{
    ControlConfig c;
    c.pitching = c.batting = c.tactics = c.running = {true, true};
    c.pace = true;
    return c;
}

// 요청 내용만으로 정하는 응답 (같은 요청 = 같은 답). 화면 쪽에서 온 값처럼 AI 추천과 조금 다르게 한다
HumanPitch PitchFor(const DecisionRequest& q)
{
    HumanPitch p;
    p.decision = q.pitch.suggestion;
    p.decision.targetX += 1.0 / 3.0;
    p.input.meterQuality = 0.3 + 0.6 * static_cast<double>(q.seq % 7) / 7.0;
    p.input.fullEffort = q.seq % 11 == 0;
    return p;
}
HumanSwing SwingFor(const DecisionRequest& q)
{
    HumanSwing s;
    s.choice = q.swing.aiChoice;
    s.input.type = static_cast<SwingType>(q.seq % 3);
    s.input.timingMs = static_cast<double>(static_cast<int>(q.seq % 41) - 20) * 1.1;
    s.input.hasCursor = q.seq % 2 == 0;
    s.input.cursorDxCm = static_cast<double>(q.seq % 5) / 3.0;
    s.input.buntDir = static_cast<int>(q.seq % 3) - 1;
    return s;
}
PitchingOrder PitchingFor(const DecisionRequest& q)
{
    PitchingOrder o;
    o.change = q.pitching.aiChange || q.pitching.mustChange;
    o.reliever = q.pitching.options.empty() ? PlayerId{} : q.pitching.options.back();
    o.moundVisit = q.pitching.aiMoundVisit;
    return o;
}
SubOrder SubFor(const DecisionRequest& q)
{
    return SubOrder{q.sub.base, q.sub.bench.empty() ? PlayerId{} : q.sub.bench.front()};
}

struct Played
{
    std::vector<GameEvent> events;
    std::vector<std::string> scripts;
};

// 같은 프로세스에서 직접
Played PlayLocal(std::size_t g)
{
    InteractiveGame game(TestPack(), W().rs, W().model, W().params);
    game.EnablePlayScripts(true);
    EXPECT_TRUE(game.Start(MakeGame(g), FullControl()).Ok());
    while (!game.Finished()) {
        const auto q = game.WaitPending(100);
        if (!q) {
            continue;
        }
        switch (q->kind) {
        case RequestKind::Pitch: EXPECT_TRUE(game.SubmitPitch(q->seq, PitchFor(*q))); break;
        case RequestKind::Swing: EXPECT_TRUE(game.SubmitSwing(q->seq, SwingFor(*q))); break;
        case RequestKind::Pitching: EXPECT_TRUE(game.SubmitPitching(q->seq, PitchingFor(*q))); break;
        case RequestKind::Sub: EXPECT_TRUE(game.SubmitSub(q->seq, SubFor(*q))); break;
        case RequestKind::PaStart: EXPECT_TRUE(game.SubmitAi(q->seq)); break;
        default: EXPECT_TRUE(game.SubmitFlag(q->seq, q->seq % 2 == 0)); break;
        }
    }
    Played p;
    p.events = game.TakeEvents();
    for (const auto& s : game.TakePlayScripts()) {
        p.scripts.push_back(PlayScriptToJson(s));
    }
    return p;
}

struct WireStats
{
    int drops = 0;
    std::set<RequestKind> kinds;
};

// 줄로만 주고받기. dropRate: 줄을 하나 보낼 때마다 이 확률로 끊고 다시 연결 (가던 줄은 사라진다)
Played PlayWire(std::size_t g, double dropRate, WireStats& stats)
{
    InteractiveGame game(TestPack(), W().rs, W().model, W().params);
    game.EnablePlayScripts(true);
    EXPECT_TRUE(game.Start(MakeGame(g), FullControl()).Ok());
    const std::uint64_t fp = PackFingerprint(TestPack());
    WireServer server(game, "g" + std::to_string(g), fp);
    WireClient client(fp);
    random::Rng rng(random::DeriveSeed(99, g));
    Played p;

    bool connected = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (!client.End()) {
        if (std::chrono::steady_clock::now() > deadline) {
            ADD_FAILURE() << "경기가 끝나지 않음";
            break;
        }
        auto deliver = [&](const std::vector<std::string>& lines) {
            for (const auto& l : lines) {
                if (rng.Bernoulli(dropRate)) {
                    connected = false;
                    ++stats.drops;
                    return;
                }
                const auto st = client.Receive(l);
                ASSERT_TRUE(st.Ok()) << st.GetError().message;
            }
        };
        if (!connected) {
            server.Connected();
            EXPECT_TRUE(server.Poll().empty()); // hello 전에는 보내지 않는다
            connected = true;
            deliver(server.Receive(client.Hello()));
            continue;
        }
        deliver(server.Poll());
        if (!connected || !client.Pending()) {
            std::this_thread::yield();
            continue;
        }
        const DecisionRequest q = *client.Pending();
        stats.kinds.insert(q.kind);
        std::string answer;
        switch (q.kind) {
        case RequestKind::Pitch: answer = client.SubmitPitch(q.seq, PitchFor(q)); break;
        case RequestKind::Swing: answer = client.SubmitSwing(q.seq, SwingFor(q)); break;
        case RequestKind::Pitching: answer = client.SubmitPitching(q.seq, PitchingFor(q)); break;
        case RequestKind::Sub: answer = client.SubmitSub(q.seq, SubFor(q)); break;
        case RequestKind::PaStart: answer = client.SubmitAi(q.seq); break;
        default: answer = client.SubmitFlag(q.seq, q.seq % 2 == 0); break;
        }
        EXPECT_FALSE(client.Pending());
        if (rng.Bernoulli(dropRate)) { // 답이 가다가 끊김 → 서버가 요청을 다시 보내야 한다
            connected = false;
            ++stats.drops;
            continue;
        }
        const auto reply = server.Receive(answer);
        EXPECT_TRUE(reply.empty()) << reply.front();
    }
    p.events = client.TakeEvents();
    for (const auto& s : client.TakePlayScripts()) {
        p.scripts.push_back(PlayScriptToJson(s));
    }
    if (client.End()) {
        EXPECT_TRUE(client.End()->ok);
        EXPECT_EQ(client.End()->hash, EventHash(p.events));
    }
    return p;
}

TEST(Wire, SameGameAsInProcess)
{
    WireStats stats;
    std::size_t lines = 0;
    for (std::size_t g = 0; g < 30; ++g) {
        const Played a = PlayLocal(g);
        const Played b = PlayWire(g, 0.0, stats);
        ASSERT_EQ(EventHash(a.events), EventHash(b.events)) << g;
        ASSERT_EQ(a.scripts, b.scripts) << g;
        lines += b.events.size() + b.scripts.size();
    }
    std::printf("[wire] 30경기 %zu줄, 요청 종류 %zu가지\n", lines, stats.kinds.size());
    EXPECT_EQ(stats.kinds.size(), 8u); // 모든 요청 종류가 오갔다
}

TEST(Wire, ReconnectLosesNothing)
{
    WireStats stats;
    for (std::size_t g = 0; g < 15; ++g) {
        const Played a = PlayLocal(g);
        const Played b = PlayWire(g, 0.01, stats);
        ASSERT_EQ(EventHash(a.events), EventHash(b.events)) << g;
        ASSERT_EQ(a.scripts, b.scripts) << g;
    }
    std::printf("[wire] 15경기 동안 %d번 끊김\n", stats.drops);
    EXPECT_GT(stats.drops, 100);
}

TEST(Wire, RequestRoundTripIsExact)
{
    InteractiveGame game(TestPack(), W().rs, W().model, W().params);
    ASSERT_TRUE(game.Start(MakeGame(3), FullControl()).Ok());
    int n = 0;
    while (!game.Finished()) {
        const auto q = game.WaitPending(100);
        if (!q) {
            continue;
        }
        const std::string json = RequestToJson(*q);
        const auto back = RequestFromJson(json);
        ASSERT_TRUE(back.Ok()) << back.GetError().message;
        ASSERT_EQ(RequestToJson(back.Value()), json);
        if (q->kind == RequestKind::Pitch) {
            ASSERT_EQ(back.Value().pitch.suggestion.targetX, q->pitch.suggestion.targetX); // 비트 단위로 같다
        }
        ++n;
        ASSERT_TRUE(game.SubmitAi(q->seq));
    }
    EXPECT_GT(n, 300);
}

// 스크립트가 기준 이벤트 바로 뒤에 온다
TEST(Wire, ScriptsFollowTheirAnchor)
{
    InteractiveGame game(TestPack(), W().rs, W().model, W().params);
    game.EnablePlayScripts(true);
    ASSERT_TRUE(game.Start(MakeGame(5), ControlConfig{}).Ok());
    WireServer server(game, "g", 1);
    WireClient client(1);
    server.Connected();
    for (const auto& l : server.Receive(client.Hello())) {
        ASSERT_TRUE(client.Receive(l).Ok());
    }
    std::uint32_t lastSeq = 0;
    int scripts = 0;
    while (!client.End()) {
        for (const auto& l : server.Poll()) {
            ASSERT_TRUE(client.Receive(l).Ok());
            for (const auto& e : client.TakeEvents()) {
                lastSeq = e.seq;
            }
            for (const auto& s : client.TakePlayScripts()) {
                ASSERT_EQ(s.anchorSeq, lastSeq);
                ++scripts;
            }
        }
    }
    EXPECT_GT(scripts, 40);
}

TEST(Wire, BadInputDoesNotStopTheGame)
{
    InteractiveGame game(TestPack(), W().rs, W().model, W().params);
    game.EnablePlayScripts(true);
    ASSERT_TRUE(game.Start(MakeGame(7), FullControl()).Ok());
    WireServer server(game, "g", 1);
    server.Connected();
    EXPECT_FALSE(server.Receive(R"({"t":"delegate"})").empty()); // hello 전에는 거절
    EXPECT_FALSE(server.Receive(R"({"t":"hello","v":99,"game":"","from":0})").empty());
    EXPECT_FALSE(server.Greeted());
    EXPECT_FALSE(server.Receive("GET / HTTP/1.1").empty());

    WireClient client(1);
    auto feed = [&](const std::vector<std::string>& lines) {
        for (const auto& l : lines) {
            ASSERT_TRUE(client.Receive(l).Ok());
        }
    };
    feed(server.Receive(client.Hello()));
    ASSERT_TRUE(server.Greeted());

    const char* bad[] = {
        "",
        "[]",
        "{",
        "\xff\xfe",
        R"({"t":5})",
        R"({"t":"nope","seq":1})",
        R"({"t":"pitch"})",
        R"({"t":"pitch","seq":-1,"d":{}})",
        R"({"t":"pitch","seq":99999999999,"d":{}})",
        R"({"t":"pitch","seq":1,"d":null})",
        R"({"t":"swing","seq":1,"d":{"choice":77}})",
        R"({"t":"order","d":{"kind":200,"team":0,"player":1,"base":0}})",
        R"({"t":"order","d":{"kind":0,"team":9,"player":1,"base":0}})",
        R"({"t":"control","d":{"pitching":[true]}})",
        R"({"t":"ai","seq":12345678})",
    };
    for (const char* b : bad) {
        EXPECT_EQ(server.Receive(b).size(), 1u) << b;
    }
    EXPECT_EQ(server.Receive(std::string(kMaxClientLine + 1, 'x')).size(), 1u);

    // 없는 선수·범위 밖 값은 엔진까지 가도 무시되거나 잘린다. 경기는 끝까지 간다
    EXPECT_TRUE(server.Receive(WireClient::QueueOrder({OrderKind::ChangePitcher, kAway, PlayerId{4000000}, 0})).empty());
    EXPECT_TRUE(server.Receive(WireClient::QueueOrder({OrderKind::PinchHit, kHome, PlayerId{4000000}, 0})).empty());
    EXPECT_TRUE(server.Receive(WireClient::QueueOrder({OrderKind::PinchRun, kAway, PlayerId{}, 3})).empty());
    int n = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (!client.End() && std::chrono::steady_clock::now() < deadline) {
        feed(server.Poll());
        if (!client.Pending()) {
            std::this_thread::yield();
            continue;
        }
        const DecisionRequest q = *client.Pending();
        ++n;
        std::string answer;
        if (q.kind == RequestKind::Pitch) {
            HumanPitch p;
            p.decision.arsenalIndex = 65535;
            p.decision.targetX = 1e300;
            p.input.meterQuality = -1e300;
            answer = client.SubmitPitch(q.seq, p);
        } else if (q.kind == RequestKind::Swing) {
            HumanSwing s;
            s.choice = n % 3 == 0 ? SwingChoice::Bunt : SwingChoice::Swing;
            s.input.timingMs = 1e300;
            s.input.hasCursor = true;
            s.input.cursorDxCm = -1e300;
            s.input.buntDir = 2000000000;
            answer = client.SubmitSwing(q.seq, s);
        } else if (q.kind == RequestKind::Pitching) {
            answer = client.SubmitPitching(q.seq, PitchingOrder{true, PlayerId{4000000}, true});
        } else if (q.kind == RequestKind::Sub) {
            answer = client.SubmitSub(q.seq, SubOrder{-7, PlayerId{4000000}});
        } else {
            answer = client.SubmitAi(q.seq);
        }
        ASSERT_TRUE(server.Receive(answer).empty());
        ASSERT_EQ(server.Receive(answer).size(), 1u); // 같은 답을 두 번 보내면 두 번째는 거절
        if (n == 300) { // 나머지는 위임 (이 입력으로는 타자가 거의 다 헛스윙이라 경기가 길어질 수 있다)
            ASSERT_TRUE(server.Receive(client.DelegateAll()).empty());
        }
    }
    ASSERT_TRUE(client.End().has_value());
    EXPECT_TRUE(client.End()->ok) << client.End()->message;
}

TEST(Wire, ClientChecksServer)
{
    // 팩이 다르면 거절
    InteractiveGame game(TestPack(), W().rs, W().model, W().params);
    game.EnablePlayScripts(true);
    ASSERT_TRUE(game.Start(MakeGame(1), ControlConfig{}).Ok());
    game.Wait();
    WireServer server(game, "first", 1);
    server.Connected();
    WireClient other(2);
    const auto welcome = server.Receive(other.Hello());
    ASSERT_EQ(welcome.size(), 1u);
    EXPECT_FALSE(other.Receive(welcome[0]).Ok());

    // 빠진 줄은 오류, 겹친 줄은 무시
    WireClient client(1);
    ASSERT_TRUE(client.Receive(server.Receive(client.Hello())[0]).Ok());
    const auto lines = server.Poll();
    ASSERT_GT(lines.size(), 10u);
    ASSERT_TRUE(client.Receive(lines[0]).Ok());
    ASSERT_TRUE(client.Receive(lines[0]).Ok());
    EXPECT_EQ(client.TakeEvents().size(), 1u);
    EXPECT_FALSE(client.Receive(lines[2]).Ok());
    EXPECT_EQ(client.NextLine(), 1u);
    for (std::size_t i = 1; i < lines.size(); ++i) {
        ASSERT_TRUE(client.Receive(lines[i]).Ok());
    }
    ASSERT_TRUE(client.End().has_value());

    // 서버가 다른 경기로 바뀌었으면 처음부터 다시
    InteractiveGame game2(TestPack(), W().rs, W().model, W().params);
    ASSERT_TRUE(game2.Start(MakeGame(2), ControlConfig{}).Ok());
    game2.Wait();
    WireServer server2(game2, "second", 1);
    server2.Connected();
    ASSERT_TRUE(client.Receive(server2.Receive(client.Hello())[0]).Ok());
    EXPECT_TRUE(client.GameChanged());
    EXPECT_FALSE(client.End());
    for (const auto& l : server2.Poll()) {
        ASSERT_TRUE(client.Receive(l).Ok());
    }
    ASSERT_TRUE(client.End().has_value());
    EXPECT_EQ(client.End()->hash, EventHash(client.TakeEvents()));
}

} // namespace
} // namespace kbu::test
