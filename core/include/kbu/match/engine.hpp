#pragma once

#include "kbu/base/result.hpp"
#include "kbu/data/pack.hpp"
#include "kbu/match/human.hpp"
#include "kbu/match/play_model.hpp"
#include "kbu/match/play_script.hpp"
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
    std::vector<PlayerId> roster;         // 비어 있으면 팩의 구단 로스터 (서스펜디드 재개 때는 중단 시점 명단)
    std::vector<std::pair<PlayerId, double>> lineupBonus; // 선발 출전 가산점 (퓨처스 유망주 육성 우선), ID 오름차순
    // 사용자 지정 (18 M3). userLineup = false 면 AI. 출전 불가·중복·포지션 누락이면 AI 라인업으로 (선발은 따로 판단).
    bool userLineup = false;
    std::array<PlayerId, 9> userOrder{};
    std::array<domain::Position, 9> userPositions{};
    PlayerId userStarter; // 무효·출전 불가면 AI 로테이션
};

// 경기 중 부상 확률 (15 §2.2, §10.3). enabled = false 면 부상 판정 없음 (4단계 보정과 같은 경기).
// 부상 판정은 전용 난수 스트림(Injury)을 써서 다른 판정의 난수 순서를 바꾸지 않는다.
struct InjuryRates
{
    bool enabled = false;
    double hitByPitch = 0.0;      // 사구당
    double runningPerPlay = 0.0;  // 타자 주자 인플레이·도루 시도당
    double fieldingPerBip = 0.0;  // 인플레이 타구당 (처리 야수)
    double pitchingPerPitch = 0.0;
    double pitchingFatigueMult = 0.0; // 경기 중 피로 1당 배율 증가
    std::vector<std::pair<PlayerId, double>> multiplier; // 선수별 배율 (내구성·나이·피로·재발), ID 오름차순
    double Multiplier(PlayerId id) const;
};

struct GameSetup
{
    TeamSetup away;
    TeamSetup home;
    std::uint64_t seed = 0;
    int month = 6;
    InjuryRates injuries;
    // 경기 중 강우 중단 (05 §5). 타석마다 Weather 스트림으로 판정 (0 이면 판정 없음 = 4단계 보정과 같은 경기).
    double rainStopPerPa = 0.0;
    bool suspendedOnly = false; // 포스트시즌: 강우 콜드·노게임 없이 서스펜디드만
    int resumeAfterPa = -1;     // 서스펜디드 재개: 이 타석 번호까지는 중단 판정을 무시하고 그대로 재현
    IHumanController* human = nullptr; // 직접 플레이 (18 §2). nullptr = 자동 경기 (기존 경로와 비트 단위 동일)
    IPlayScriptSink* script = nullptr; // 연출 채널 (20 §3.4). 있어도 이벤트·결과는 같다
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
    bool called = false;    // 강우 콜드 (정식 경기)
    bool noGame = false;    // 정식 경기 성립 전 중단 → 재편성
    bool suspended = false; // 서스펜디드 → 이후 재개 (이벤트는 재개 때 처음부터 재현)
    int suspendedAtPa = -1; // 중단된 타석 번호 (1부터)
};

// 감독 AI 의 경기 전 구성 (라인업, 선발, 불펜 순위)
struct TeamPlan
{
    LineupData lineup;
    std::vector<PlayerId> rotation; // 선발 5인 (품질 순)
    std::vector<PlayerId> bullpen;  // 구원 (품질 내림차순: 0 = 마무리)
};

// opposingHand: 상대 선발 투수의 손 — 좌우 상성(플래툰)으로 선발 야수·타순을 정한다
TeamPlan BuildTeamPlan(const data::LoadedPack& pack, TeamId team, const std::vector<PlayerId>& unavailable,
                       int rotationSlot, bool designatedHitter, domain::Hand opposingHand = domain::Hand::Right);
TeamPlan BuildTeamPlan(const data::LoadedPack& pack, const std::vector<PlayerId>& roster,
                       const std::vector<PlayerId>& unavailable, int rotationSlot, bool designatedHitter,
                       domain::Hand opposingHand = domain::Hand::Right,
                       const std::vector<std::pair<PlayerId, double>>& lineupBonus = {});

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
