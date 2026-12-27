#pragma once

#include "kbu/base/result.hpp"
#include "kbu/match/game_state.hpp"
#include "kbu/rules/pitch_clock.hpp"
#include "kbu/rules/ruleset.hpp"

// 규칙 상태 기계 (06 §2, §4.2.1). 판정기가 만든 "사실"을 받아 규정에 따라 상태를 바꾸고
// 공식 기록 분류(Scorer)와 이벤트 발행을 한다. 자동 시뮬레이션·직접 플레이·3D 가 공유한다.
namespace kbu::match {

// 세이브 상황으로 등판했는지 (9.19: 3점 이하 리드, 또는 동점 주자가 루상·타석·대기 타석).
bool IsSaveSituationAtEntry(const PitcherAppearance& a);
// 경기를 끝낸 구원 투수의 세이브 요건 (승리 투수 여부는 호출자가 확인).
bool IsSaveEligible(const PitcherAppearance& a);

struct PitchApplied
{
    bool paEnded = false;
    bool awaitingPlay = false; // 인플레이 또는 낫아웃 진행: ApplyPlay 필요
};

class RulesModule
{
public:
    RulesModule(const rules::RuleSet& ruleSet, IEventSink* sink);

    Status StartGame(const GameStartData& start, const LineupData& away, const LineupData& home);

    const GameState& State() const { return state; }
    const rules::RuleSet& Rules() const { return ruleSet; }
    bool IsFinal() const { return state.final; }

    // 투구 판정 적용. thirdStrikeCaught = false 이고 낫아웃 조건이면 awaitingPlay.
    Result<PitchApplied> ApplyPitch(const PitchResultData& pitch, bool thirdStrikeCaught = true);
    Result<PitchApplied> ApplyPitch(PitchCall call, bool thirdStrikeCaught = true)
    {
        PitchResultData pitch;
        pitch.call = call;
        return ApplyPitch(pitch, thirdStrikeCaught);
    }
    // 인플레이·낫아웃·도루·견제·폭투 등 주자 이동이 있는 플레이 적용.
    Status ApplyPlay(const PlayResult& play);
    Status ApplyIntentionalWalk();
    Status ApplyCatcherInterference();
    Status ApplyBalk();
    Status ApplyClockViolation(rules::ClockPenalty penalty);

    Status Substitute(int team, SubKind kind, PlayerId out, PlayerId in, domain::Position position,
                      bool forced = false);
    // 더블 스위치 (지명타자가 없을 때): 새 투수는 나가는 야수의 타순에, 새 야수는 원래 투수 타순에 들어가
    // 나간 야수의 수비 위치를 맡는다. 교체 이벤트 2개 (투수 교체 + 대수비) 로 기록한다.
    Status DoubleSwitch(int team, PlayerId newPitcher, PlayerId outFielder, PlayerId newFielder);
    // 마운드 방문. true 면 규정상 투수를 바꿔야 한다 (05 §3 같은 이닝 2번째 방문).
    Result<bool> MoundVisit(int team);
    // 강우 등으로 경기 중단 확정. 정식 경기 요건 미달이면 노게임.
    Status CallGame();

    // 엔진이 만든 이벤트(투구 궤적, 타구, 도루 시도 등)를 같은 순번 체계로 기록한다.
    void Record(EventType type, EventPayload data) { Emit(type, std::move(data)); }
    std::uint32_t LastSeq() const { return seq == 0 ? 0 : seq - 1; } // 마지막으로 낸 이벤트 번호

    bool IsInfieldFlySituation() const;
    bool CanBatterRunOnDroppedThirdStrike() const;

private:
    void Emit(EventType type, EventPayload data);
    Status CheckPlayable() const;
    Status ForcedAdvance(PaResult result, bool batterEarned, std::vector<FieldingCredit> credits);
    Status ApplyStrike(bool thirdStrikeCaught, bool canDrop, PitchApplied& applied);
    Status ApplyMoves(const PlayResult& play, bool batterPlay, std::optional<PaResult> forcedResult,
                      bool batterEarned = true);
    void ScoreRun(const Runner& runner, bool rbi, bool earned, PlayerId batter);
    void EndPlateAppearance(PaResult result, int rbi, BattedBallType battedBall, bool gidp);
    void EndHalfInning();
    void StartHalfInning();
    void CheckWalkOff();
    void FinishGame();
    bool ShowdownDone() const; // 쇼다운: 아웃 한도 또는 목표 득점에 닿았다
    PitcherDecisions DecidePitchers() const;
    PitcherAppearance& CurrentAppearance(int team);
    void OpenAppearance(int team, PlayerId pitcher, bool starter);

    rules::RuleSet ruleSet;
    IEventSink* sink;
    GameState state;
    std::uint32_t seq = 0;
    bool awaitingPlay = false;
    bool awaitingDroppedThird = false;
};

} // namespace kbu::match
