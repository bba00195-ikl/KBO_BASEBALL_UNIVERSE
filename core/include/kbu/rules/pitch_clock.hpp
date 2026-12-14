#pragma once

#include "kbu/rules/ruleset.hpp"

// 피치클락 상태 추적·위반 판정 (05 §9). 시간 생성(투수 템포)은 match 모듈이 맡는다.
namespace kbu::rules {

enum class ClockPenalty
{
    None,
    Ball,   // 투수 위반
    Strike, // 타자 위반
    Balk,   // 투수판 이탈 제한 초과
};

class PitchClockTracker
{
public:
    explicit PitchClockTracker(const PitchClockRules& rules) : rules(rules) {}

    bool Enabled() const { return rules.enabled; }

    // 이번 투구에 허용되는 시간 (초).
    int PitchTimeLimitSec(bool runnersOn) const { return runnersOn ? rules.runnerSec : rules.noRunnerSec; }

    void OnNewPlateAppearance();
    // 주자가 진루하면 이탈 횟수가 초기화된다 (05 §9 퓨처스 규정).
    void OnRunnerAdvanced() { disengagements = 0; }

    // 투구까지 걸린 시간으로 투수 위반 판정.
    ClockPenalty JudgePitcher(double elapsedSec, bool runnersOn) const;
    // 타자가 준비 시한을 넘겼는지.
    ClockPenalty JudgeBatterReady(double remainingSecWhenReady) const;
    // 타자 타임 요청. 허용 횟수를 넘으면 스트라이크.
    ClockPenalty RequestBatterTimeout();
    // 투수판 이탈(견제 포함). 제한 초과 시 보크. 견제로 아웃되면 면제 (05 §9).
    ClockPenalty OnDisengagement(bool pickoffRecordedOut);

    int DisengagementsUsed() const { return disengagements; }
    int BatterTimeoutsUsed() const { return batterTimeouts; }

private:
    PitchClockRules rules;
    int disengagements = 0;
    int batterTimeouts = 0;
};

} // namespace kbu::rules
