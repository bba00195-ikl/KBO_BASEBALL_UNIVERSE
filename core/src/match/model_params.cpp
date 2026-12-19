#include "kbu/match/model_params.hpp"

#include <array>

namespace kbu::match {
namespace {

// 보정 키 = 필드 이름. 모든 키가 calibration.json 에 있어야 하고, 모르는 키는 오류.
#define KBU_MODEL_PARAMS(X)                                                                                          \
    X(homeAdvantageLogit)                                                                                            \
    X(timesThroughOrderLogit)                                                                                        \
    X(controlSigmaCm)                                                                                                \
    X(controlCtlScale)                                                                                               \
    X(controlFatigueScale)                                                                                           \
    X(mistakeBase)                                                                                                   \
    X(mistakeCtlScale)                                                                                               \
    X(aiChaseBase)                                                                                                   \
    X(aiChasePerStrike)                                                                                              \
    X(aiChasePerBall)                                                                                                \
    X(aiHeartBase)                                                                                                   \
    X(aiFastballPerBall)                                                                                             \
    X(swingZoneLogit)                                                                                                \
    X(swingChaseLogit)                                                                                               \
    X(swingEyeCoef)                                                                                                  \
    X(swingTwoStrikeLogit)                                                                                           \
    X(swingThreeBallLogit)                                                                                           \
    X(swingChaseDistCoef)                                                                                            \
    X(swingDeceptionCoef)                                                                                            \
    X(contactZoneLogit)                                                                                              \
    X(contactChaseLogit)                                                                                             \
    X(contactConCoef)                                                                                                \
    X(contactStuffCoef)                                                                                              \
    X(stuffStfCoef)                                                                                              \
    X(contactPlatoonCoef)                                                                                            \
    X(contactMistakeLogit)                                                                                           \
    X(contactVeloCoef)                                                                                               \
    X(veloRefKmh)                                                                                                    \
    X(veloSdKmh)                                                                                                     \
    X(foulLogit)                                                                                                     \
    X(foulDisCoef)                                                                                                   \
    X(foulTipShare)                                                                                                  \
    X(evMeanKmh)                                                                                                     \
    X(evSdKmh)                                                                                                       \
    X(evPowCoef)                                                                                                     \
    X(evConCoef)                                                                                                     \
    X(evStuffCoef)                                                                                                   \
    X(evMistakeKmh)                                                                                                  \
    X(laMeanDeg)                                                                                                     \
    X(laSdDeg)                                                                                                       \
    X(laTendencyCoef)                                                                                                \
    X(laPitchHeightCoef)                                                                                             \
    X(sprayPullDeg)                                                                                                  \
    X(sprayPullCoef)                                                                                                 \
    X(spraySdDeg)                                                                                                    \
    X(dragBase)                                                                                                      \
    X(dragPerMs)                                                                                                     \
    X(dragHighAngle)                                                                                                 \
    X(carryPerDegC)                                                                                                  \
    X(windCarryCoef)                                                                                                 \
    X(hrHeightCoef)                                                                                                  \
    X(gbHitLogit)                                                                                                    \
    X(gbEvCoef)                                                                                                      \
    X(gbGapCoef)                                                                                                     \
    X(gbRangeCoef)                                                                                                   \
    X(gbSpeedCoef)                                                                                                   \
    X(airCatchBias)                                                                                                  \
    X(airCatchMarginCoef)                                                                                            \
    X(airRangeCoef)                                                                                                  \
    X(fielderSpeedMs)                                                                                                \
    X(fielderReactionSec)                                                                                            \
    X(errorRate)                                                                                                     \
    X(errorHandsScale)                                                                                               \
    X(doublePlayRate)                                                                                                \
    X(doublePlaySpeedCoef)                                                                                           \
    X(extraBaseHitDistM)                                                                                             \
    X(tripleShare)                                                                                                   \
    X(advanceScoreFromSecondOnSingle)                                                                                \
    X(advanceFirstToThirdOnSingle)                                                                                   \
    X(advanceScoreFromFirstOnDouble)                                                                                 \
    X(advanceSpeedCoef)                                                                                              \
    X(advanceTwoOutBonus)                                                                                            \
    X(advanceThrownOutRate)                                                                                          \
    X(sacFlyMinDistM)                                                                                                \
    X(tagUpSecondToThirdDistM)                                                                                       \
    X(gbRunnerFromThirdScores)                                                                                       \
    X(gbRunnerFromSecondAdvances)                                                                                    \
    X(stealAttemptBase)                                                                                              \
    X(stealAttemptStlCoef)                                                                                           \
    X(stealSuccessLogit)                                                                                             \
    X(stealStlCoef)                                                                                                  \
    X(stealHoldCoef)                                                                                                 \
    X(stealPopCoef)                                                                                                  \
    X(wildPitchRate)                                                                                                 \
    X(passedBallRate)                                                                                                \
    X(wildPitchBlockCoef)                                                                                            \
    X(hitByPitchRate)                                                                                                \
    X(balkRate)                                                                                                      \
    X(buntAttemptRate)                                                                                               \
    X(buntSuccessLogit)                                                                                              \
    X(buntSkillCoef)                                                                                                 \
    X(staminaBasePitches)                                                                                            \
    X(staminaPerPoint)                                                                                               \
    X(fatiguePerPitch)                                                                                               \
    X(relieverPitchTarget)                                                                                           \
    X(pullRunsAllowed)                                                                                               \
    X(pitchIntervalSec)                                                                                              \
    X(pitchIntervalTempoSec)                                                                                         \
    X(pitchIntervalRunnerSec)                                                                                        \
    X(pitchIntervalSdSec)                                                                                            \
    X(pitchDeadTimeSec)                                                                                              \
    X(pinchHitMinGap)                                                                                                \
    X(pinchHitRate)                                                                                                  \
    X(doubleSwitchRate)                                                                                              \
    X(pinchRunMinSpdGap)                                                                                             \
    X(pinchRunRate)                                                                                                  \
    X(defensiveSubMinGap)                                                                                            \
    X(defensiveSubRate)                                                                                              \
    X(moundVisitRate)                                                                                                \
    X(moundVisitSec)                                                                                                 \
    X(pickoffAttemptRate)                                                                                            \
    X(pickoffOutRate)                                                                                                \
    X(pickoffSec)                                                                                                    \
    X(airSpeedSpdCoef)                                                                                               \
    X(airSpeedRangeCoef)                                                                                             \
    X(airReactCoef)                                                                                                  \
    X(betweenBattersSec)                                                                                             \
    X(inningBreakSec)                                                                                                \
    X(pitchingChangeSec)                                                                                             \
    X(rainoutShare)                                                                                                  \
    X(inputMeterRefQuality)                                                                                          \
    X(inputMeterPerfectMult)                                                                                         \
    X(inputMeterWorstMult)                                                                                           \
    X(inputEffortVeloKmh)                                                                                            \
    X(inputEffortStuff)                                                                                              \
    X(inputEffortSigmaMult)                                                                                          \
    X(inputEffortFatiguePitches)                                                                                     \
    X(inputTimingRefMs)                                                                                              \
    X(inputTimingContactMax)                                                                                         \
    X(inputTimingContactMin)                                                                                         \
    X(inputTimingEvMax)                                                                                              \
    X(inputTimingEvMin)                                                                                              \
    X(inputTimingSprayDegPerMs)                                                                                      \
    X(inputCursorRefCm)                                                                                              \
    X(inputCursorContactMax)                                                                                         \
    X(inputCursorContactMin)                                                                                         \
    X(inputCursorLaPerCm)                                                                                            \
    X(inputContactSwingLogit)                                                                                        \
    X(inputContactSwingEvKmh)                                                                                        \
    X(inputPowerSwingLogit)                                                                                          \
    X(inputPowerSwingEvKmh)                                                                                          \
    X(inputBuntGoodDirLogit)                                                                                         \
    X(inputBuntBadDirLogit)                                                                                          \
    X(tacticSendOutCoef)                                                                                             \
    X(tacticInfieldInHitLogit)                                                                                       \
    X(tacticInfieldInScoreMult)                                                                                      \
    X(tacticDpDepthMult)                                                                                             \
    X(tacticDpDepthHitLogit)                                                                                         \
    X(tacticNoDoublesXbMult)                                                                                         \
    X(tacticNoDoublesSingleDistM)

struct Binding
{
    std::string_view key;
    double ModelParams::*field;
};

#define KBU_BIND(name) Binding{#name, &ModelParams::name},
constexpr Binding kBindings[] = {KBU_MODEL_PARAMS(KBU_BIND)};
#undef KBU_BIND

} // namespace

Result<ModelParams> LoadModelParams(const data::LoadedPack& pack)
{
    ModelParams p;
    for (const Binding& b : kBindings) {
        const auto v = pack.FindCalibration(b.key);
        if (!v) {
            return MakeError(ErrorCode::ValidationError, "calibration.json: 모델 계수 누락 " + std::string(b.key));
        }
        p.*(b.field) = *v;
    }
    for (const auto& [key, value] : pack.calibration) {
        bool known = false;
        for (const Binding& b : kBindings) {
            known = known || b.key == key;
        }
        if (!known) {
            return MakeError(ErrorCode::ValidationError, "calibration.json: 알 수 없는 키 " + key);
        }
    }
    return p;
}

} // namespace kbu::match
