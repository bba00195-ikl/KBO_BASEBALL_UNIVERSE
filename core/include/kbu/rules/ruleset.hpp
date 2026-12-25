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
    int doubleheaderInnings = 9;     // 더블헤더 경기 정규 이닝 (퓨처스 7)
    // 쇼다운 (카드 모드, docs/31 §7): 홈 팀만 공격한다 (초 공격 없음). 데이터 키가 아니라 카드 모드가 경기마다 정한다.
    // outsLimit 아웃을 채우거나 홈이 runTarget 점을 내면 바로 끝 (0 이면 그 조건 없음)
    bool homeBatsOnly = false;
    int outsLimit = 0;
    int runTarget = 0;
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

// 로스터 규정 (05 §2, 15 §9.2). 날짜는 MMDD 정수.
struct RosterRules
{
    int activeMax = 0;              // 1군 등록 인원
    int gameEligibleMax = 0;        // 1군 출전 가능 인원
    int foreignMax = 0;             // 일반 외국인 보유·출전
    int asiaQuotaMax = 0;           // 아시아쿼터
    int foreignSamePositionMax = 0; // 일반 외국인 중 같은 포지션(투수/야수) 최대 인원
    int contractedMax = 0;          // 소속선수 정원 (육성·군보류 제외)
    int reregisterDays = 0;         // 말소 후 재등록 제한 일수
    int expandedStartMmdd = 0;      // 확대 엔트리 시작일
    int expandedExtra = 0;          // 확대 엔트리 추가 인원
    int doubleheaderExtra = 0;      // 더블헤더 특별 엔트리
    int developmentalConvertMmdd = 0; // 육성선수 정식 전환 가능일
    int serviceDaysPerSeason = 0;   // 등록일수 1시즌 인정 기준
    int ilShortDays = 0;            // 부상자 명단 기간 (짧음·중간·긺)
    int ilMidDays = 0;
    int ilLongDays = 0;
    int ilServiceCreditDays = 0;    // 시즌 중 IL 기간 등록일수 인정 한도
    int ilExtensions = 0;           // IL 연장 횟수
    int reserveListMmdd = 0;        // 보류선수 명단 제출 마감
};

// 신인 드래프트·2차 드래프트 (05 §4)
struct DraftRules
{
    int draftMmdd = 0;            // 신인 드래프트 날짜
    int rounds = 0;               // 라운드 수 (전년 순위 역순, 매 라운드 같은 순서)
    int developmentalPerTeam = 0; // 드래프트 후 구단별 육성선수 계약 최대
    int secondDraftMmdd = 0;      // 2차 드래프트 날짜 (0 = 시행 안 함)
    int secondDraftInterval = 0;  // 시행 주기 (년)
    int secondDraftBaseYear = 0;  // 시행 기준 연도 (기준 연도 + 주기 배수)
    int secondDraftProtected = 0; // 보호 선수 수
    int secondDraftRounds = 0;
    int secondDraftExtraRoundTeams = 0; // 추가 라운드 참가 하위 팀 수
    int secondDraftExcludeYears = 0;    // 입단 n년차 이하 지명 제외
    int secondDraftMaxLoss = 0;         // 한 팀 최대 피지명 수
    int secondDraftDuty1 = 0;           // 1라운드 지명 선수 1군 등록 의무 일수
    int secondDraftDuty2 = 0;           // 2라운드
    int secondDraftDutySeasons = 0;     // 의무 이행 기간 (시즌)
};

// 군 복무 (05 §6)
struct MilitaryRules
{
    int sangmuMinAge = 0;          // 지원 나이 (만)
    int sangmuMaxAge = 0;
    int sangmuSlotsPerYear = 0;    // 해마다 선발 인원
    int applyMmdd = 0;             // 지원(서류·체력검정)
    int announceMmdd = 0;          // 최종 발표
    int enlistMmdd = 0;            // 입대
    int serviceMonths = 0;         // 상무 복무 기간
    int activeServiceMonths = 0;   // 일반 복무 기간
    int dischargeMmdd = 0;         // 상무 전역일 (입대 + 복무 기간 → 이 날짜)
    int mandatoryAge = 0;          // 이 나이(만)까지 입대하지 않은 미필 선수는 일반 입대
};

// 경제 규정 (05 §3, 10 §7~§8, 15 §11). 금액은 만 원(외국인은 만 달러), 기준 연도 이후는 물가 조정.
struct EconomyRules
{
    int baseYear = 0;             // 금액 기준 연도 (이후 시즌은 economy_params inflationPct 로 조정)
    int minSalary = 0;            // 최저 연봉
    int capUpper = 0;             // 샐러리캡 상한
    int capLower = 0;             // 샐러리캡 하한 (0 = 없음)
    int capListSize = 0;          // 산정 대상 상위 인원
    double capFranchiseShare = 0; // 프랜차이즈 선수 반영 비율
    int capFranchiseSeasons = 0;  // 프랜차이즈 인정 시즌 수
    int capPenalty1 = 0;          // 초과분 제재금 비율 % (1회·2회 연속·3회 이상 연속)
    int capPenalty2 = 0;
    int capPenalty3 = 0;
    int capDraftPenalty = 0;      // 3회 연속 초과 시 1라운드 지명 순번 하락
    int faSeasonsHighSchool = 0;  // 최초 FA 자격 시즌 (고졸)
    int faSeasonsCollege = 0;     // (4년제 대졸)
    int reFaSeasons = 0;          // 재FA
    int faGradeATeamRank = 0;     // 등급 A: 구단 내 연봉 순위 이내
    int faGradeALeagueRank = 0;   //          리그 순위 이내
    int faGradeBTeamRank = 0;
    int faGradeBLeagueRank = 0;
    int faVeteranAge = 0;         // 이 나이 이상 신규 FA 는 C
    int faProtectA = 0;           // 보호선수 수 (A/B)
    int faProtectB = 0;
    int faCompAPlayerPct = 0;     // 보상: 선수 + 연봉 %, 또는 연봉 %
    int faCompAMoneyPct = 0;
    int faCompBPlayerPct = 0;
    int faCompBMoneyPct = 0;
    int faCompCMoneyPct = 0;
    int faIntakeMax = 0;          // 구단당 타 구단 FA 영입 한도
    int faOpenMmdd = 0;           // FA 공시 (시즌 종료 후)
    int arbitrationMinSeasons = 0; // 연봉 중재 신청 자격 (등록 시즌)
    int arbitrationMmdd = 0;      // 중재 신청 마감
    int salaryDeadlineMmdd = 0;   // 연봉 계약 마감 (보류 선수)
    int foreignNewMaxUsd = 0;     // 신규 외국인 상한 (만 달러)
    int asiaMaxUsd = 0;           // 아시아쿼터 상한
    int foreignTotalMaxUsd = 0;   // 일반 외국인 3명 총액
    int foreignResignExtraUsd = 0; // 재계약 연차별 1명당 추가 한도
    int foreignChangesMax = 0;    // 시즌 중 교체 횟수
    int postingSeasons = 0;       // 포스팅 자격 시즌
    int overseasFaSeasons = 0;    // 해외 FA 자격 시즌
    int tradeDeadlineMmdd = 0;    // 트레이드 마감
    int pickTradeYears = 0;       // 지명권 트레이드 가능 연도 수 (다음 n개 드래프트)
    int salaryPaymentMonths = 0;  // 연봉 분할 지급 개월 (2월부터)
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
    int gamesVsOtherDivision = 0;    // 지구가 있는 리그: 다른 지구 상대 팀당 경기 수 (같은 지구는 나머지 균등)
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
    RosterRules roster;
    SeasonRules season;
    DraftRules draft;
    MilitaryRules military;
    EconomyRules economy;
    std::vector<ResolvedValue> values; // 키 오름차순, 출처 추적용

    // 가정값(assumed)으로 남아 있는 키 목록 (10 문서 §14 대조용).
    std::vector<std::string> AssumedKeys() const;
    // 키가 가정값인지 (규정 검증 메시지 표시용)
    bool IsAssumed(std::string_view key) const;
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
