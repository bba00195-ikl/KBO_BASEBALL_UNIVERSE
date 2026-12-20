#pragma once

#include "kbu/base/result.hpp"
#include "kbu/data/pack.hpp"

#include <string_view>

// 확률 모델 계수 (06 §3.1). 모든 값은 데이터 팩 calibration.json 에서 온다 (코드 상수 금지).
// 능력치 편차는 (값 - 50) / 50 으로 정규화해 쓴다 (-1 ~ +1).
namespace kbu::match {

struct ModelParams
{
    // --- 환경 ---
    double homeAdvantageLogit = 0.0; // 홈 타자 컨택·타구 보정
    double timesThroughOrderLogit = 0.0; // 같은 투수 2·3회차 대면 시 타자 보정(회차당)

    // --- 제구 (cm) ---
    double controlSigmaCm = 0.0;     // CTL 50 기준 위치 오차 표준편차
    double controlCtlScale = 0.0;    // CTL 편차 1당 σ 배율 지수
    double controlFatigueScale = 0.0;
    double mistakeBase = 0.0;        // 실투 확률 (CTL 50)
    double mistakeCtlScale = 0.0;

    // --- 투수 AI ---
    double aiChaseBase = 0.0;        // 존 밖 유인구 목표 비율
    double aiChasePerStrike = 0.0;
    double aiChasePerBall = 0.0;
    double aiHeartBase = 0.0;        // 한가운데 목표 비율
    double aiFastballPerBall = 0.0;  // 볼 카운트 불리 시 직구 선호

    // --- 스윙 결정 ---
    double swingZoneLogit = 0.0;
    double swingChaseLogit = 0.0;
    double swingEyeCoef = 0.0;
    double swingTwoStrikeLogit = 0.0;
    double swingThreeBallLogit = 0.0;
    double swingChaseDistCoef = 0.0;  // 존 밖 10cm 당 감소
    double swingDeceptionCoef = 0.0;

    // --- 컨택 ---
    double contactZoneLogit = 0.0;
    double contactChaseLogit = 0.0;
    double contactConCoef = 0.0;
    double contactStuffCoef = 0.0;
    double stuffStfCoef = 0.0;      // 구위 값에서 STF 편차의 배율 (1 = 예전과 같음)
    double contactPlatoonCoef = 0.0;
    double contactMistakeLogit = 0.0;
    double contactVeloCoef = 0.0;     // 직구 구속 기준(veloRefKmh) 대비 10km/h 당
    double veloRefKmh = 145.0;        // 직구 구속 기준: 리그 평균 직구 근처 (구위·컨택·타구 방향이 이 값 대비로 계산됨)
    double veloSdKmh = 1.2;           // 투구마다 구속 흔들림 (표준편차). 시즌 최고 구속 ≈ 평균 + 3.2 × 이 값
    double foulLogit = 0.0;
    double foulDisCoef = 0.0;         // 2스트라이크 커트 능력
    double foulTipShare = 0.0;        // 파울 중 포수 포구 파울팁 비율

    // --- 타구 ---
    double evMeanKmh = 0.0;
    double evSdKmh = 0.0;
    double evPowCoef = 0.0;
    double evConCoef = 0.0;
    double evStuffCoef = 0.0;
    double evMistakeKmh = 0.0;
    double laMeanDeg = 0.0;
    double laSdDeg = 0.0;
    double laTendencyCoef = 0.0;
    double laPitchHeightCoef = 0.0;  // 높은 공일수록 발사각 증가
    double sprayPullDeg = 0.0;
    double sprayPullCoef = 0.0;
    double spraySdDeg = 0.0;

    // --- 비거리 ---
    double dragBase = 0.0;           // 진공 비거리 대비 비율 = dragBase - dragPerMs × 속도(m/s)
    double dragPerMs = 0.0;
    double dragHighAngle = 0.0;      // 발사각 45도 초과 1도 당 비거리 감소 비율 (오래 떠 있어 저항을 더 받는다)
    double carryPerDegC = 0.0;       // 20℃ 대비 1℃ 당 비거리 비율
    double windCarryCoef = 0.0;      // 순풍 1m/s 당 비거리 비율
    double hrHeightCoef = 0.0;       // 펜스 높이 1cm 당 추가로 필요한 비거리(cm)

    // --- 수비 ---
    double gbHitLogit = 0.0;
    double gbEvCoef = 0.0;           // 타구 속도 10km/h 당
    double gbGapCoef = 0.0;          // 가장 가까운 내야수와의 각도 1도 당
    double gbRangeCoef = 0.0;
    double gbSpeedCoef = 0.0;
    double airCatchBias = 0.0;
    double airCatchMarginCoef = 0.0; // 여유 시간 1초 당
    double airRangeCoef = 0.0;
    double fielderSpeedMs = 0.0;     // 평균 수비수 주력
    double fielderReactionSec = 0.0;
    double errorRate = 0.0;          // 처리 타구당 실책 (포구 50)
    double errorHandsScale = 0.0;
    double doublePlayRate = 0.0;     // 병살 가능 땅볼 아웃 중 병살 비율
    double doublePlaySpeedCoef = 0.0;
    double extraBaseHitDistM = 0.0;  // 이 거리 이상 빠진 타구는 장타 후보
    double tripleShare = 0.0;

    // --- 주루 ---
    double advanceScoreFromSecondOnSingle = 0.0;
    double advanceFirstToThirdOnSingle = 0.0;
    double advanceScoreFromFirstOnDouble = 0.0;
    double advanceSpeedCoef = 0.0;
    double advanceTwoOutBonus = 0.0;
    double advanceThrownOutRate = 0.0;
    double sacFlyMinDistM = 0.0;
    double tagUpSecondToThirdDistM = 0.0;
    double gbRunnerFromThirdScores = 0.0;
    double gbRunnerFromSecondAdvances = 0.0;

    // --- 도루·폭투·사구 ---
    double stealAttemptBase = 0.0;
    double stealAttemptStlCoef = 0.0;
    double stealSuccessLogit = 0.0;
    double stealStlCoef = 0.0;
    double stealHoldCoef = 0.0;
    double stealPopCoef = 0.0;
    double wildPitchRate = 0.0;      // 원바운드 투구당
    double passedBallRate = 0.0;     // 주자 있을 때 투구당
    double wildPitchBlockCoef = 0.0;
    double hitByPitchRate = 0.0;     // 몸쪽 깊은 공당
    double balkRate = 0.0;           // 주자 있을 때 투구당

    // --- 번트 ---
    double buntAttemptRate = 0.0;
    double buntSuccessLogit = 0.0;
    double buntSkillCoef = 0.0;

    // --- 체력·운용 ---
    double staminaBasePitches = 0.0; // STA 50 의 한계 투구 수
    double staminaPerPoint = 0.0;
    double fatiguePerPitch = 0.0;    // 한계 초과 1구당 피로 증가
    double relieverPitchTarget = 0.0;
    double pullRunsAllowed = 0.0;    // 선발 강판 실점 기준

    // --- 직접 플레이 입력 보정 (18 §4). 모두 "AI 기준 입력"에서 보정 0 ---
    double inputMeterRefQuality = 0.0;   // 보정 0 이 되는 투구 미터 품질
    double inputMeterPerfectMult = 0.0;  // 품질 1 의 제구 오차 배율
    double inputMeterWorstMult = 0.0;    // 품질 0 의 제구 오차 배율
    double inputEffortVeloKmh = 0.0;     // 전력 투구 구속 증가
    double inputEffortStuff = 0.0;       // 전력 투구 구위 증가
    double inputEffortSigmaMult = 0.0;   // 전력 투구 제구 오차 배율
    double inputEffortFatiguePitches = 0.0; // 전력 투구 1구당 추가 피로 (투구 수 환산)
    double inputTimingRefMs = 0.0;       // 보정 0 이 되는 타이밍 오차 (ms)
    double inputTimingContactMax = 0.0;  // 완벽한 타이밍의 컨택 로짓 보정
    double inputTimingContactMin = 0.0;
    double inputTimingEvMax = 0.0;       // 완벽한 타이밍의 타구 속도 보정 (km/h)
    double inputTimingEvMin = 0.0;
    double inputTimingSprayDegPerMs = 0.0; // 빠를수록 당겨침
    double inputCursorRefCm = 0.0;       // 보정 0 이 되는 커서 오차 (cm)
    double inputCursorContactMax = 0.0;
    double inputCursorContactMin = 0.0;
    double inputCursorLaPerCm = 0.0;     // 커서가 공보다 1cm 위 → 발사각 감소 (도)
    double inputContactSwingLogit = 0.0; // 컨택 스윙
    double inputContactSwingEvKmh = 0.0;
    double inputPowerSwingLogit = 0.0;   // 파워 스윙
    double inputPowerSwingEvKmh = 0.0;
    double inputBuntGoodDirLogit = 0.0;  // 번트 방향이 주자 상황에 맞을 때 (2루 주자 → 3루 쪽, 1루 주자만 → 1루 쪽)
    double inputBuntBadDirLogit = 0.0;   // 반대 방향

    // --- 작전·수비·주루 지시 (18 §3, 6단계 M2) ---
    double tacticSendOutCoef = 0.0;          // AI 가 보내지 않을 때 진루 시도: 송구 아웃 확률 += 계수 × (1 - AI 시도 확률)
    double tacticInfieldInHitLogit = 0.0;    // 내야 전진: 땅볼 안타 로짓
    double tacticInfieldInScoreMult = 0.0;   // 내야 전진: 땅볼 때 3루 주자 득점 확률 배율
    double tacticDpDepthMult = 0.0;          // 병살 대형: 병살 확률 배율
    double tacticDpDepthHitLogit = 0.0;      // 병살 대형: 땅볼 안타 로짓
    double tacticNoDoublesXbMult = 0.0;      // 외야 후진: 장타 확률 배율
    double tacticNoDoublesSingleDistM = 0.0; // 외야 후진: 이 거리 미만 안타는 단타

    // --- 시간 (피치클락) ---
    double pitchIntervalSec = 0.0;
    double pitchIntervalTempoSec = 0.0;
    double pitchIntervalRunnerSec = 0.0;
    double pitchIntervalSdSec = 0.0;
    double pitchDeadTimeSec = 0.0;   // 투구 후 공 반환 등 피치클락 밖 시간

    // 감독 AI: 대타·대주자·대수비·마운드 방문·견제
    double pinchHitMinGap = 0.0;      // 벤치 타자 공격력이 이만큼 높아야 대타 고려
    double pinchHitRate = 0.0;
    double doubleSwitchRate = 0.0;    // 지명타자 소멸 후 투수 교체 때 더블 스위치 확률 (투수 타순이 곧 돌아올 때)
    double pinchRunMinSpdGap = 0.0;   // 주자 대비 벤치 주력 차이
    double pinchRunRate = 0.0;
    double defensiveSubMinGap = 0.0;  // 수비 숙련 차이 (경기 후반 리드 시)
    double defensiveSubRate = 0.0;
    double moundVisitRate = 0.0;      // 위기(주자 2명 이상) 타석 시작 시 방문 확률
    double moundVisitSec = 0.0;
    double pickoffAttemptRate = 0.0;  // 1루 주자, 투구 전 견제 확률
    double pickoffOutRate = 0.0;      // 견제 1회당 견제사 확률 (평균 주자)
    double pickoffSec = 0.0;

    // 뜬공 포구: 수비수 이동 속도·반응 민감도
    double airSpeedSpdCoef = 0.0;    // 주력(SPD) 편차당 이동 속도 비율
    double airSpeedRangeCoef = 0.0;  // 수비 범위 편차당 이동 속도 비율
    double airReactCoef = 0.0;       // 반응(FLD_REACT) 편차당 반응 시간 감소 비율
    double betweenBattersSec = 0.0;
    double inningBreakSec = 0.0;
    double pitchingChangeSec = 0.0;

    // 5단계: 경기 전 우천 취소 = 구장 월별 강수 확률 × 이 비율 (돔 구장 제외)
    double rainoutShare = 0.0;
};

Result<ModelParams> LoadModelParams(const data::LoadedPack& pack);

} // namespace kbu::match
