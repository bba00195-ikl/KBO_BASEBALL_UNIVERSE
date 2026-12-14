#pragma once

#include "kbu/base/result.hpp"
#include "kbu/data/pack.hpp"

#include <string_view>
#include <vector>

// 선수 생애·로스터 AI·드래프트·군 복무·스태프 계수 (career_params.json, 15 §10). 모든 키 필수.
namespace kbu::universe {

struct CareerParams
{
    // 컨디션·사기·피로 (15 §10.1)
    double futuresProspectBonus = 0;  // 퓨처스 유망주 선발 출전 가산점 (15 §11)
    double weatherInGameStopShare = 0; // 강수 확률 중 경기 도중 중단으로 이어지는 비율 (05 §5)
    double weatherPaPerGame = 0;       // 경기당 타석 수 (타석당 중단 확률 환산)
    double conditionSd = 0;          // 일일 변동 표준편차 (단계)
    double conditionRevert = 0;      // 기준점으로 돌아가는 비율 (일)
    double conditionAttrPerPoint = 0; // 컨디션 1단계당 능력치 보정
    double moraleBase = 0;
    double moraleToCondition = 0;    // (사기 - 기준) × 계수 = 컨디션 기준점
    double moraleRevert = 0;         // 기준으로 돌아가는 비율 (일)
    double moralePlayDaily = 0;      // 1군 등록 시 일일 변화
    double moraleBenchDaily = 0;     // 1군급인데 퓨처스에 있을 때 일일 변화
    double moraleTeamWinCoef = 0;    // (팀 승률 - 0.5) × 계수 (일)
    double fatigueRecoveryBase = 0;  // 투수 피로 일일 회복 (투구 수)
    double fatigueRecoveryRecCoef = 0; // 회복력(REC) 1점당 추가 회복
    double fatigueAvailable = 0;     // 이 이하면 등판 가능
    double fatigueStaPenalty = 0;    // 잔여 피로 1당 체력(STA) 감소
    double emergencyPitchersMin = 0; // 출전 가능 투수가 이보다 적으면 덜 지친 투수 투입
    double restAfterStarts = 0;      // 야수 연속 선발 후 휴식
    double catcherRestAfterStarts = 0;
    // 성장·노화 (15 §10.2)
    double growthRateMax = 0;        // 19세 연간 성장률 (상한까지 여유분 대비)
    double growthStartAge = 0;
    double growthEndAge = 0;         // 이 나이부터 성장 없음
    double growthNoiseSd = 0;
    double inSeasonGrowthShare = 0;  // 시즌 중 월별 성장 몫 (나머지는 12월)
    double workEthicCoef = 0;        // 성실성 (WRK-50)/50 당 성장 배율
    double playTimeCoef = 0;         // 1군 출전 보정
    double coachCoef = 0;            // 코치 지도력 (teaching-50)/50 당 배율
    double declineStartSpeed = 0, declineStartPower = 0, declineStartSkill = 0, declineStartIntel = 0,
           declineStartStamina = 0;
    double declineBase = 0;          // (나이 - 시작 + 1) × 이 값 = 연간 하락
    double declineCap = 0;           // 연간 하락 상한
    double declineNoiseSd = 0;
    double declineWrkCoef = 0;       // 성실성이 노화를 늦추는 정도
    double declineInjuryCoef = 0;    // 통산 부상 1회당 노화 가속
    double potHeadroomMax = 0;       // 잠재 상한 생성: POT 100 기준 최대 여유분
    double potAgeFull = 0;           // 이 나이 이하 여유분 전부
    double potAgeZero = 0;           // 이 나이 이상 여유분 없음
    double breakoutChance = 0, breakoutMult = 0, stagnationChance = 0, stagnationMult = 0;
    double learnPitchChance = 0, learnPitchStart = 0, learnPitchMaxAge = 0;
    double veloPerPowerPoint = 0;    // 구위(STF) 1점 변화당 직구 구속 변화 (km/h)
    double activeDutyDecline = 0;    // 일반 복무 연간 능력 하락
    double rustOnDischarge = 0;      // 일반 복무 전역 직후 감각 저하
    double rustRecoveryDays = 0;     // 감각 1점 회복에 걸리는 일수
    double positionChangeMaxAge = 0; // 포지션 전향 지시 나이 상한
    double positionChangeGain = 0;   // 전향 포지션 연간 숙련도 상승
    double roleChangeChance = 0;     // 투타 전향 후보의 연간 전향 확률
    double roleChangeMargin = 0;     // 다른 역할 가치가 이만큼 높을 때 후보
    double roleChangeStartRatio = 0; // 전향 직후 새 역할 능력치 = 잠재 상한 × 비율
    // 부상 (15 §10.3)
    double injuryHbpChance = 0;      // 사구당
    double injuryRunningPerPa = 0;   // 타석당 주루 부상
    double injuryFieldingPerBip = 0; // 인플레이 타구당 수비 부상
    double injuryPitchingPerPitch = 0;
    double injuryPitchingFatigueMult = 0; // 경기 중 피로 1당 배율 증가
    double injuryNonGameDaily = 0;   // 비경기 일일
    double injuryDurCoef = 0;        // 내구성 (DUR-50)/50 당 지수 계수
    double injuryAgeCoef = 0;        // 30세 초과 1년당 배율 증가
    double injuryFatigueCoef = 0;    // 투수 잔여 피로·야수 연속 출전의 배율 증가
    double reinjuryWindowDays = 0;
    double trainerCoef = 0;          // 트레이너 의무 능력 (medical-50)/50 당 회복 기간 감소
    double ilMinRemainingDays = 0;   // 남은 회복 일수가 이 이상이면 IL 등재
    // 은퇴·명예 (15 §10.5)
    double retireMmdd = 0;
    double retireBase = 0, retireAgeCoef = 0, retireAgeMid = 0, retireAbilityCoef = 0, retireAbilityMid = 0;
    double retireUnsignedCoef = 0, retireMenCoef = 0, retireInjuryCoef = 0, retireMaxAge = 0;
    double retireNumberScore = 0;    // 구단 업적 점수 (구단 WAR + 시즌 수 × 0.5)
    double hofWar = 0, hofWaitYears = 0;
    // AI 로스터 운영 (15 §9.3)
    double aiPitchersTarget = 0, aiCatchersMin = 0, aiSwapThreshold = 0, aiSwapsPerWeek = 0, aiConvertMargin = 0;
    double futuresProspectAge = 0;   // 퓨처스 유망주 우선 출전 나이 상한
    double futuresProspectPot = 0;   // 퓨처스 유망주 우선 출전 POT 하한
    // 드래프트 (15 §12.1)
    double draftClassSize = 0, draftShareHighSchool = 0, draftShareCollege = 0, draftShareOverseas = 0;
    double draftQualityHighSchool = 0, draftQualityCollege = 0, draftQualityOther = 0, draftQualitySd = 0;
    double draftPotMean = 0, draftPotSd = 0, draftPitcherShare = 0, scoutNoiseSd = 0;
    double independentRosterTarget = 0, contractedMinTarget = 0;
    // 군 복무 (15 §10.4)
    double sangmuCoreRank = 0;       // 구단 가치 상위 N명은 상무 지원하지 않음
    double sangmuPitcherShare = 0;   // 상무 선발 중 투수 비율
    double sangmuRosterMin = 0;      // 상무 팀 최소 인원: 모자라면 KBO 밖(대학·실업) 출신 입대자로 채운다
    double sangmuOutsideQuality = 0; // 그 입대자의 수준 (1군 평균 50 대비)
    double activeDutyAge = 0;        // 상무 미선발 시 이 나이 이상이면 일반 입대
    // 스태프 (15 §10.5)
    double staffMmdd = 0, managerFireRank = 0, managerFireChance = 0, coachFireChance = 0;
    double staffPoolMin = 0, staffRetireAge = 0, staffContractYears = 0, staffFromPlayerChance = 0;
    // 날짜
    double agingMmdd = 0;            // 연간 성장·노화 적용일
    // 월간 성적 반영 (15 §24): 능력치로 기대되는 성적 대비 잔차 × gain × 표본 신뢰도, 한 달 ±maxStep
    double formGain = 0, formMaxStep = 0, formMinPa = 0, formRelK = 0, formBabipWeight = 0;
    // 유망주 (입단 youngMaxYears 년차 이하 + OVR youngMaxOvr 이하): 성장·성적 반영 배율
    double youngMaxYears = 0, youngMaxOvr = 0, youngGrowthMult = 0, youngFormMult = 0;
};

Result<CareerParams> LoadCareerParams(const data::LoadedPack& pack);

// 키 목록 (테스트·문서용)
std::vector<std::string_view> CareerParamKeys();

} // namespace kbu::universe
