#pragma once

#include "kbu/base/result.hpp"
#include "kbu/data/pack.hpp"

#include <string>
#include <string_view>
#include <vector>

// 확정 RuleSet (05 §1.1, 12 §4.6). 데이터의 평면 키를 타입이 정해진 구조체로 바꾼다.
// 코드에 규정 상수를 두지 않는다 (13 문서 R11): 모든 값은 데이터에서 온다.
namespace kbu::rules {

struct GameRules
{
    int regulationInnings = 9;
    int maxInnings = 12;           // 이 이닝까지 동점이면 무승부
    bool designatedHitter = true;
    bool autoIntentionalWalk = true; // 자동 고의사구 (투구 없이 출루)
    bool extraInningRunner = false;  // 연장 승부치기 (무사 2루 주자)
    int calledGameMinInnings = 5;    // 강우 콜드 성립 최소 이닝
    int coachVisitsBeforeRemoval = 2;
    bool shiftRestriction = false;
};

struct AbsRules
{
    bool enabled = false;
    double topRatio = 0.0;    // 존 상단 = 신장 × topRatio
    double bottomRatio = 0.0; // 존 하단 = 신장 × bottomRatio
    double plateWidthCm = 0.0;
    double sideMarginCm = 0.0;
    bool ballRadiusIncluded = true;
    double ballRadiusCm = 0.0;
    double midPlaneYCm = 0.0;  // 판정 중간면의 y (홈플레이트 뒤 꼭짓점 원점)
    double backPlaneYCm = 0.0; // 판정 끝면의 y
};

struct PitchClockRules
{
    bool enabled = false;
    int noRunnerSec = 0;
    int runnerSec = 0;
    int betweenBattersSec = 0;
    int batterReadySec = 0;
    int batterTimeoutsPerPA = 0;
    int disengagementLimit = 0; // 0 = 제한 없음
};

struct RosterRulesLite
{
    int activeMax = 0;
    int gameEligibleMax = 0;
    int foreignMax = 0;
    int asiaQuotaMax = 0;
};

// 시즌 운영 규정 (05 §1.3~1.4, 15 §6.2). 날짜는 MMDD 정수.
struct SeasonRules
{
    int gamesPerTeam = 0;
    int seriesLength = 3;
    int openingDayMmdd = 0;
    int restWeekday = 0;            // 0 = 월요일
    int allStarBreakMmdd = 0;
    int allStarBreakDays = 0;
    int doubleheaderStartMmdd = 0;  // 토요일 취소 경기의 일요일 더블헤더 편성 기간
    int doubleheaderEndMmdd = 0;
    bool makeupOnRestDay = false;   // 잔여 경기 편성 시 휴식 요일 경기 허용
    int postseasonGapDays = 1;      // 시리즈 사이 최소 휴식일
    bool postseasonTravelDay = true; // 시리즈 안에서 홈 구장이 바뀌면 이동일
};

struct ResolvedValue
{
    std::string key;
    double value = 0.0;
    bool assumed = false;
    std::string source;
    std::string definedIn; // 값을 마지막으로 정한 RuleSet ID
};

struct RuleSet
{
    std::string id;
    GameRules game;
    AbsRules abs;
    PitchClockRules pitchClock;
    RosterRulesLite roster;
    SeasonRules season;
    std::vector<ResolvedValue> values; // 키 오름차순, 출처 추적용

    // 가정값(assumed)으로 남아 있는 키 목록 (10 문서 §14 대조용).
    std::vector<std::string> AssumedKeys() const;
};

// 사용자 규칙 계층 (05 §1.1 override).
struct RuleOverride
{
    std::string key;
    double value = 0.0;
};

// 상속을 따라 병합한 뒤 타입 구조체로 확정한다. 알 수 없는 키, 누락 키, 범위 오류는 실패.
Result<RuleSet> ResolveRuleSet(const data::LoadedPack& pack, std::string_view id,
                               const std::vector<RuleOverride>& overrides = {});

} // namespace kbu::rules
