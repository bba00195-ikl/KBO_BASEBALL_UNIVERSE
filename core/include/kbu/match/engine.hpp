#pragma once

#include "kbu/base/result.hpp"
#include "kbu/data/pack.hpp"
#include "kbu/match/play_model.hpp"
#include "kbu/match/rules_module.hpp"
#include "kbu/rules/ruleset.hpp"

#include <vector>

// 경기 엔진 (06 §2.1 투구 처리 루프, 12 §4.7). 결정(AI)과 판정(IPlayModel)을 조합해
// RulesModule 에 사실을 넘긴다. 같은 입력·시드 = 같은 이벤트 (결정론).
namespace kbu::match {

struct TeamSetup
{
    TeamId team;
    int rotationSlot = 0;                 // 선발 로테이션 순번
    std::vector<PlayerId> unavailable;    // 휴식·부상 등으로 출전 불가
};

struct GameSetup
{
    TeamSetup away;
    TeamSetup home;
    std::uint64_t seed = 0;
    int month = 6;
};

struct PitcherUsage
{
    PlayerId pitcher;
    int team = kAway;
    int pitches = 0;
    bool starter = false;
};

struct GameSummary
{
    int awayRuns = 0;
    int homeRuns = 0;
    bool tie = false;
    int innings = 0;
    int totalPitches = 0;
    double durationMin = 0.0;
    std::vector<PitcherUsage> usage;
};

// 감독 AI 의 경기 전 구성 (라인업, 선발, 불펜 순위)
struct TeamPlan
{
    LineupData lineup;
    std::vector<PlayerId> rotation; // 선발 5인 (품질 순)
    std::vector<PlayerId> bullpen;  // 구원 (품질 내림차순: 0 = 마무리)
};

TeamPlan BuildTeamPlan(const data::LoadedPack& pack, TeamId team, const std::vector<PlayerId>& unavailable,
                       int rotationSlot, bool designatedHitter);

class MatchEngine
{
public:
    MatchEngine(const data::LoadedPack& pack, const rules::RuleSet& ruleSet, const IPlayModel& model,
                const ModelParams& params)
        : pack(pack), ruleSet(ruleSet), model(model), params(params)
    {
    }

    Result<GameSummary> Play(const GameSetup& setup, IEventSink* sink) const;

private:
    const data::LoadedPack& pack;
    const rules::RuleSet& ruleSet;
    const IPlayModel& model;
    const ModelParams& params;
};

} // namespace kbu::match
