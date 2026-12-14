#pragma once

#include "kbu/data/pack.hpp"
#include "kbu/match/rules_module.hpp"
#include "kbu/rules/ruleset.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <vector>

// 규칙 케이스 테스트 공용 픽스처 (12 §9). Scripted 방식: 판정 결과를 직접 지정해 RulesModule 만 검증한다.
namespace kbu::test {

using namespace kbu::match;
using domain::Position;

inline const data::LoadedPack& TestPack()
{
    static const data::LoadedPack pack = [] {
        auto r = data::LoadPack(std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/test_league");
        KBU_ASSERT(r.Ok());
        return std::move(r).Value();
    }();
    return pack;
}

inline PlayerId P(std::uint32_t v)
{
    return PlayerId(v);
}

// 원정 타자 100~108, 원정 선발 109, 원정 구원 110~119
// 홈   타자 200~208, 홈   선발 209, 홈   구원 210~219, 벤치 야수 원정 150~, 홈 250~
inline constexpr std::uint32_t kAwayBase = 100;
inline constexpr std::uint32_t kHomeBase = 200;

inline RunnerMove Adv(int from, int to, int timeMs = 0)
{
    return RunnerMove{from, to, false, OutKind::None, false, timeMs};
}

inline RunnerMove AdvErr(int from, int to, int timeMs = 0)
{
    return RunnerMove{from, to, false, OutKind::None, true, timeMs};
}

inline RunnerMove OutAt(int from, int base, OutKind kind, int timeMs = 0)
{
    return RunnerMove{from, base, true, kind, false, timeMs};
}

inline PlayResult Hit(int bases, std::vector<RunnerMove> runners = {})
{
    PlayResult p;
    p.cleanHitBases = bases;
    p.battedBall = bases == 4 ? BattedBallType::FlyBall : BattedBallType::LineDrive;
    p.moves.push_back(Adv(kBatter, bases));
    for (const auto& r : runners) {
        p.moves.push_back(r);
    }
    return p;
}

inline PlayResult GroundOut(std::vector<RunnerMove> runners = {})
{
    PlayResult p;
    p.battedBall = BattedBallType::GroundBall;
    p.moves.push_back(OutAt(kBatter, 1, OutKind::Force, 500));
    for (const auto& r : runners) {
        p.moves.push_back(r);
    }
    p.credits = {{Position::Shortstop, CreditKind::Assist}, {Position::FirstBase, CreditKind::Putout}};
    return p;
}

inline PlayResult FlyOut(std::vector<RunnerMove> runners = {})
{
    PlayResult p;
    p.battedBall = BattedBallType::FlyBall;
    p.moves.push_back(OutAt(kBatter, 1, OutKind::Fly, 0));
    for (const auto& r : runners) {
        p.moves.push_back(r);
    }
    p.credits = {{Position::CenterField, CreditKind::Putout}};
    return p;
}

class RulesFixture : public ::testing::Test
{
protected:
    void SetUp() override { Start(); }

    void Start(const std::vector<rules::RuleOverride>& overrides = {})
    {
        auto r = rules::ResolveRuleSet(TestPack(), "KBO_2026", overrides);
        ASSERT_TRUE(r.Ok()) << r.GetError().message;
        ruleSet = std::move(r).Value();
        log = std::make_unique<EventLog>();
        rm = std::make_unique<RulesModule>(ruleSet, log.get());
        const bool dh = ruleSet.game.designatedHitter;
        LineupData lineups[2];
        const std::uint32_t bases[2] = {kAwayBase, kHomeBase};
        for (int t = 0; t < 2; ++t) {
            LineupData& l = lineups[t];
            l.pitcher = P(bases[t] + 9);
            const Position dhLayout[9] = {Position::CenterField, Position::Shortstop, Position::ThirdBase,
                                          Position::FirstBase,   Position::DesignatedHitter, Position::LeftField,
                                          Position::RightField,  Position::Catcher, Position::SecondBase};
            const Position noDhLayout[9] = {Position::CenterField, Position::Shortstop, Position::ThirdBase,
                                            Position::FirstBase,   Position::SecondBase, Position::LeftField,
                                            Position::RightField,  Position::Catcher,   Position::Pitcher};
            for (std::size_t i = 0; i < 9; ++i) {
                l.order[i] = P(bases[t] + static_cast<std::uint32_t>(i));
                l.positions[i] = dh ? dhLayout[i] : noDhLayout[i];
            }
            if (!dh) {
                l.order[8] = l.pitcher;
            }
        }
        GameStartData start;
        start.away = TeamId(0);
        start.home = TeamId(1);
        Status st = rm->StartGame(start, lineups[0], lineups[1]);
        ASSERT_TRUE(st.Ok()) << st.GetError().message;
    }

    const GameState& S() const { return rm->State(); }

    void Pitch(PitchCall c, bool caught = true)
    {
        auto r = rm->ApplyPitch(c, caught);
        ASSERT_TRUE(r.Ok()) << r.GetError().message;
    }
    void Walk()
    {
        for (int i = 0; i < 4; ++i) {
            Pitch(PitchCall::Ball);
        }
    }
    void K()
    {
        for (int i = 0; i < 3; ++i) {
            Pitch(PitchCall::CalledStrike);
        }
    }
    void Play(const PlayResult& p)
    {
        Pitch(PitchCall::InPlay);
        Status st = rm->ApplyPlay(p);
        ASSERT_TRUE(st.Ok()) << st.GetError().message;
    }
    Status TryPlay(const PlayResult& p)
    {
        auto r = rm->ApplyPitch(PitchCall::InPlay);
        if (!r) {
            return r.GetError();
        }
        return rm->ApplyPlay(p);
    }
    // 현재 반 이닝이 끝날 때까지 삼진
    void EndHalf()
    {
        const int half = S().halfIndex;
        while (!S().final && S().halfIndex == half) {
            K();
        }
    }
    // 원정·홈 모두 무득점으로 n 이닝 진행
    void ScorelessInnings(int n)
    {
        for (int i = 0; i < 2 * n && !S().final; ++i) {
            EndHalf();
        }
    }
    void Sub(int team, SubKind kind, std::uint32_t out, std::uint32_t in, Position pos = Position::Pitcher,
             bool forced = false)
    {
        Status st = rm->Substitute(team, kind, P(out), P(in), pos, forced);
        ASSERT_TRUE(st.Ok()) << st.GetError().message;
    }
    void ChangePitcher(int team, std::uint32_t in, bool forced = false)
    {
        Sub(team, SubKind::Pitcher, S().teams[static_cast<std::size_t>(team)].pitcher.value, in, Position::Pitcher,
            forced);
    }

    template <typename T>
    std::vector<T> All(EventType type) const
    {
        std::vector<T> out;
        for (const auto& e : log->events) {
            if (e.type == type) {
                out.push_back(std::get<T>(e.data));
            }
        }
        return out;
    }
    PlateAppearanceEndData LastPa() const
    {
        auto pas = All<PlateAppearanceEndData>(EventType::PlateAppearanceEnd);
        KBU_ASSERT(!pas.empty());
        return pas.back();
    }
    std::vector<RunData> Runs() const { return All<RunData>(EventType::Run); }
    GameEndData End() const
    {
        auto ends = All<GameEndData>(EventType::GameEnd);
        KBU_ASSERT(ends.size() == 1);
        return ends.back();
    }
    bool BaseIs(int base, std::uint32_t player) const
    {
        const auto& b = S().bases[static_cast<std::size_t>(base - 1)];
        return b.has_value() && b->player == P(player);
    }
    bool BaseEmpty(int base) const { return !S().bases[static_cast<std::size_t>(base - 1)].has_value(); }
    int AwayRuns() const { return S().teams[kAway].runs; }
    int HomeRuns() const { return S().teams[kHome].runs; }

    rules::RuleSet ruleSet;
    std::unique_ptr<EventLog> log;
    std::unique_ptr<RulesModule> rm;
};

} // namespace kbu::test
