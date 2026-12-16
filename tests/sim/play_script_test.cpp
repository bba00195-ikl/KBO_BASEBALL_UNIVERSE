// 연출 채널 (20 §3.4): 켜도 경기가 같고, 시간·위치가 판정 결과와 모순되지 않는다
#include "kbu/match/engine.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/match/interactive.hpp"
#include "kbu/random/rng.hpp"
#include "../rules/rules_fixture.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

namespace kbu::test {
namespace {

struct ScriptLog : IPlayScriptSink
{
    std::vector<PlayScript> scripts;
    void OnPlayScript(const PlayScript& s) override { scripts.push_back(s); }
};

struct Env
{
    rules::RuleSet rs;
    ModelParams params;
};

const Env& TheEnv()
{
    static const Env env = [] {
        auto rs = rules::ResolveRuleSet(TestPack(), "KBO_2026");
        KBU_ASSERT(rs.Ok());
        auto mp = LoadModelParams(TestPack());
        KBU_ASSERT(mp.Ok());
        return Env{std::move(rs).Value(), mp.Value()};
    }();
    return env;
}

GameSetup MakeGame(std::size_t g)
{
    const auto teams = TestPack().TopTeams();
    GameSetup s;
    s.away.team = teams[g % teams.size()];
    s.home.team = teams[(g + 1 + g / teams.size() % (teams.size() - 1)) % teams.size()];
    s.away.rotationSlot = static_cast<int>(g % 5);
    s.home.rotationSlot = static_cast<int>((g + 2) % 5);
    s.seed = random::DeriveSeed(7303, g);
    return s;
}

struct Played
{
    EventLog log;
    ScriptLog scripts;
};

Played PlayOne(std::size_t g)
{
    const StatisticalModel model(TestPack(), TheEnv().params);
    const MatchEngine engine(TestPack(), TheEnv().rs, model, TheEnv().params);
    Played p;
    GameSetup s = MakeGame(g);
    s.script = &p.scripts;
    const auto r = engine.Play(s, &p.log);
    EXPECT_TRUE(r.Ok()) << (r.Ok() ? "" : r.GetError().message);
    return p;
}

double D(double ax, double ay, double bx, double by)
{
    return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)) / 100.0;
}

TEST(Play_Script, EventsAreIdenticalWithScripts)
{
    const StatisticalModel model(TestPack(), TheEnv().params);
    const MatchEngine engine(TestPack(), TheEnv().rs, model, TheEnv().params);
    for (std::size_t g = 0; g < 40; ++g) {
        EventLog plain;
        ASSERT_TRUE(engine.Play(MakeGame(g), &plain).Ok());
        const Played p = PlayOne(g);
        ASSERT_EQ(EventHash(plain.events), EventHash(p.log.events)) << "경기 " << g;
        EXPECT_GT(p.scripts.scripts.size(), 30u);
    }
}

// 이닝 하나만 넣어도 전체 중계와 같은 문장이 나온다 (화면은 이닝·타석 단위로 나눠 보여 준다)
TEST(Play_Script, TextLogByInning)
{
    for (std::size_t g = 0; g < 20; ++g) {
        const auto ev = PlayOne(g).log.events;
        const std::string whole = RenderTextLog(TestPack(), ev);
        for (std::size_t i = 1; i < ev.size(); ++i) {
            if (ev[i].type != EventType::InningStart) {
                continue;
            }
            std::vector<GameEvent> part{ev.front()};
            std::size_t k = i;
            do {
                part.push_back(ev[k++]);
            } while (k < ev.size() && ev[k - 1].type != EventType::InningEnd);
            const std::string text = RenderTextLog(TestPack(), part);
            const std::string body = text.substr(text.find("\n---") + 1);
            ASSERT_NE(whole.find(body), std::string::npos) << "경기 " << g << "\n" << body;
        }
    }
}

// 이벤트만으로 다시 만든 연출 자료가 경기 중에 나온 것과 같다 (지난 경기 다시 보기)
TEST(Play_Script, RebuiltFromEvents)
{
    int plays = 0;
    int uncounted = 0; // 득점으로 인정되지 않은 주자가 있어 다른 것
    for (std::size_t g = 0; g < 200; ++g) {
        const Played p = PlayOne(g);
        const auto again = RebuildPlayScripts(TestPack(), p.log.events);
        ASSERT_EQ(again.size(), p.scripts.scripts.size()) << "경기 " << g;
        for (std::size_t i = 0; i < again.size(); ++i) {
            const PlayScript& a = p.scripts.scripts[i];
            const PlayScript& b = again[i];
            const std::string where = "경기 " + std::to_string(g) + " 이벤트 " + std::to_string(a.anchorSeq);
            ++plays;
            ASSERT_EQ(a.anchorSeq, b.anchorSeq) << where;
            if (a.kind != b.kind) { // 폭투와 포일은 움직임이 같다
                ASSERT_TRUE(a.kind == PlayKind::WildPitch || a.kind == PlayKind::PassedBall) << where;
                ASSERT_TRUE(b.kind == PlayKind::WildPitch || b.kind == PlayKind::PassedBall) << where;
            }
            ASSERT_EQ(a.bunt, b.bunt) << where;
            ASSERT_EQ(a.homeRun, b.homeRun) << where;
            ASSERT_EQ(a.caught, b.caught) << where;
            for (std::size_t f = 0; f < 9; ++f) {
                ASSERT_EQ(a.fielders[f].player, b.fielders[f].player) << where;
            }
            if (a.runners.size() != b.runners.size()) {
                ASSERT_GT(a.runners.size(), b.runners.size()) << where;
                ++uncounted;
                continue;
            }
            ASSERT_EQ(a.hasFielder, b.hasFielder) << where;
            ASSERT_EQ(a.fieldedBy, b.fieldedBy) << where;
            ASSERT_NEAR(a.fieldSec, b.fieldSec, 0.06) << where; // 저장된 타구는 0.001 단위로 맞춘 값이다
            ASSERT_EQ(a.throws.size(), b.throws.size()) << where;
            ASSERT_NEAR(a.durationSec, b.durationSec, 0.2) << where;
        }
    }
    std::printf("플레이 %d, 인정되지 않은 주자 %d\n", plays, uncounted);
    EXPECT_LT(uncounted * 20, plays);
}

TEST(Play_Script, TimesAgreeWithResults)
{
    int plays = 0;
    int shifted = 0;
    int handled = 0;
    std::map<std::string, std::pair<double, int>> avg;
    auto add = [&](const char* k, double v) {
        avg[k].first += v;
        ++avg[k].second;
    };
    for (std::size_t g = 0; g < 300; ++g) {
        const Played p = PlayOne(g);
        const auto& ev = p.log.events;
        for (const PlayScript& s : p.scripts.scripts) {
            ++plays;
            const std::string where = "경기 " + std::to_string(g) + " 이벤트 " + std::to_string(s.anchorSeq);
            ASSERT_LT(s.anchorSeq, ev.size()) << where;
            const GameEvent& anchor = ev[s.anchorSeq];
            ASSERT_EQ(anchor.seq, s.anchorSeq);
            if (s.kind == PlayKind::InPlay) {
                ASSERT_EQ(anchor.type, s.bunt ? EventType::PitchResult : EventType::BattedBall) << where;
            }
            ASSERT_TRUE(std::isfinite(s.durationSec)) << where;
            ASSERT_LT(s.durationSec, 30.0) << where;

            // 이벤트에서 이 플레이의 결과를 모은다
            std::vector<OutData> outs;
            std::vector<PlayerId> runs;
            std::vector<RunnerAdvanceData> advances;
            std::vector<domain::Position> putouts;
            bool walkoff = false;
            for (std::size_t k = s.anchorSeq + 1; k < ev.size(); ++k) {
                const EventType t = ev[k].type;
                if (t == EventType::Out) {
                    outs.push_back(std::get<OutData>(ev[k].data));
                } else if (t == EventType::Run) {
                    runs.push_back(std::get<RunData>(ev[k].data).runner);
                } else if (t == EventType::RunnerAdvance) {
                    advances.push_back(std::get<RunnerAdvanceData>(ev[k].data));
                } else if (t == EventType::FieldingCredit) {
                    const auto& c = std::get<FieldingCreditData>(ev[k].data);
                    if (c.kind == CreditKind::Putout) {
                        putouts.push_back(c.position);
                    }
                } else if (t == EventType::GameEnd) {
                    walkoff = true;
                    break;
                } else if (t != EventType::PlateAppearanceEnd) {
                    break;
                }
            }
            // 주자 이동 = 이벤트
            std::size_t scriptOuts = 0;
            for (const ScriptRunner& r : s.runners) {
                ASSERT_TRUE(r.player.IsValid()) << where;
                ASSERT_GE(r.arriveSec, r.startSec) << where;
                if (r.out) {
                    ++scriptOuts;
                    bool found = false;
                    for (const OutData& o : outs) {
                        found = found || (o.player == r.player && o.base == r.to);
                    }
                    EXPECT_TRUE(found) << where;
                } else if (r.to <= 3 && r.to > r.from) {
                    bool found = false;
                    for (const auto& a : advances) {
                        found = found || (a.runner == r.player && a.to == r.to);
                    }
                    EXPECT_TRUE(found) << where;
                }
            }
            EXPECT_EQ(scriptOuts, outs.size()) << where;
            for (const PlayerId id : runs) {
                bool found = false;
                for (const ScriptRunner& r : s.runners) {
                    found = found || (r.player == id && !r.out && r.to == 4);
                }
                EXPECT_TRUE(found) << where;
            }

            // 송구: 이어지고, 아웃이면 주자보다 빠르고, 세이프면 늦다
            double prev = s.fieldSec;
            for (const ScriptThrow& t : s.throws) {
                EXPECT_GE(t.releaseSec, prev - 1e-9) << where;
                EXPECT_GT(t.arriveSec, t.releaseSec) << where;
                EXPECT_NE(t.from, t.to) << where;
                prev = t.arriveSec;
                bool outAtBase = false;
                for (const ScriptRunner& r : s.runners) {
                    if (r.to != t.base || r.outKind == OutKind::Fly) {
                        continue;
                    }
                    if (r.out && t.forOut) {
                        outAtBase = true;
                        EXPECT_GT(r.arriveSec, t.arriveSec) << where;
                    } else if (!r.out && !t.forOut) {
                        EXPECT_LT(r.arriveSec, t.arriveSec) << where;
                    }
                }
                if (t.forOut) {
                    EXPECT_TRUE(outAtBase) << where;
                    bool credited = false;
                    for (const auto pos : putouts) {
                        credited = credited || pos == t.to;
                    }
                    EXPECT_TRUE(credited) << where;
                }
                EXPECT_GE(t.arriveSec - t.releaseSec, 0.149) << where;
            }

            // 야수 이동은 사람이 낼 수 있는 속도
            ASSERT_EQ(s.fielders.size(), 9u);
            for (const ScriptFielder& f : s.fielders) {
                const double d = D(f.startX, f.startY, f.toX, f.toY);
                if (f.role == FielderRole::Idle) {
                    EXPECT_EQ(d, 0.0);
                } else if (d > 0.01) {
                    ASSERT_GT(f.arriveSec, 0.0) << where;
                    EXPECT_LT(d / f.arriveSec, 9.0) << where;
                }
            }
            // 타임 플레이: 태그 3아웃이면 인정된 득점이 먼저
            if (!outs.empty() && anchor.snap.outs + static_cast<int>(outs.size()) == 3 && outs.back().kind == OutKind::Tag) {
                double outAt = 0.0;
                for (const ScriptRunner& r : s.runners) {
                    outAt = r.out ? std::max(outAt, r.arriveSec) : outAt;
                }
                for (const ScriptRunner& r : s.runners) {
                    if (!r.out && r.to == 4 && !walkoff) {
                        const bool counted = std::find(runs.begin(), runs.end(), r.player) != runs.end();
                        EXPECT_EQ(counted, r.arriveSec < outAt) << where;
                    }
                }
            }
            if (s.kind == PlayKind::InPlay && s.hasFielder) {
                ++handled;
                const ScriptFielder& f = s.fielders[static_cast<std::size_t>(s.fieldedBy) - 1];
                if (f.shifted) {
                    ++shifted;
                }
                for (const ScriptRunner& r : s.runners) {
                    if (r.from != 0) {
                        continue;
                    }
                    if (r.out && r.outKind == OutKind::Force && !s.bunt) {
                        add("땅볼 아웃: 타자 1루", r.arriveSec);
                    } else if (!r.out && r.to == 1 && !s.bunt) {
                        add("1루타·실책 등: 타자 1루", r.arriveSec);
                    } else if (!r.out && r.to == 2) {
                        add("2루타: 타자 2루", r.arriveSec);
                    } else if (!r.out && r.to == 3) {
                        add("3루타: 타자 3루", r.arriveSec);
                    }
                }
                for (const ScriptThrow& t : s.throws) {
                    if (t.forOut && t.base == 1 && s.throws.size() == 1 && !s.bunt) {
                        add("땅볼 1루 송구 도착", t.arriveSec);
                    }
                }
                if (!s.caught) {
                    add("안타·땅볼 처리 시각", s.fieldSec);
                }
            }
        }
        if (HasFatalFailure()) {
            return;
        }
    }
    EXPECT_GT(plays, 10000);
    std::printf("[script] 플레이 %d, 야수 시작 위치 조정 %.1f%%\n", plays, 100.0 * shifted / handled);
    for (const auto& [k, v] : avg) {
        std::printf("[script] %s 평균 %.2f초 (%d)\n", k.c_str(), v.first / v.second, v.second);
    }
}

TEST(Play_Script, InteractiveGameDeliversScripts)
{
    const StatisticalModel model(TestPack(), TheEnv().params);
    InteractiveGame off(TestPack(), TheEnv().rs, model, TheEnv().params);
    ASSERT_TRUE(off.Start(MakeGame(3), ControlConfig{}).Ok());
    off.Wait();
    EXPECT_TRUE(off.TakePlayScripts().empty());

    InteractiveGame on(TestPack(), TheEnv().rs, model, TheEnv().params);
    on.EnablePlayScripts(true);
    ASSERT_TRUE(on.Start(MakeGame(3), ControlConfig{}).Ok());
    on.Wait();
    const auto scripts = on.TakePlayScripts();
    EXPECT_EQ(scripts.size(), PlayOne(3).scripts.scripts.size());
    EXPECT_EQ(EventHash(off.TakeEvents()), EventHash(on.TakeEvents()));
}

} // namespace
} // namespace kbu::test
