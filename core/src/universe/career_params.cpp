#include "kbu/universe/career_params.hpp"

#include <set>
#include <string>
#include <utility>

namespace kbu::universe {
namespace {

using Field = std::pair<std::string_view, double CareerParams::*>;

const std::vector<Field>& Fields()
{
    static const std::vector<Field> f = {
        {"condition.sd", &CareerParams::conditionSd},
        {"condition.revert", &CareerParams::conditionRevert},
        {"condition.attrPerPoint", &CareerParams::conditionAttrPerPoint},
        {"morale.base", &CareerParams::moraleBase},
        {"morale.toCondition", &CareerParams::moraleToCondition},
        {"morale.revert", &CareerParams::moraleRevert},
        {"morale.playDaily", &CareerParams::moralePlayDaily},
        {"morale.benchDaily", &CareerParams::moraleBenchDaily},
        {"morale.teamWinCoef", &CareerParams::moraleTeamWinCoef},
        {"fatigue.recoveryBase", &CareerParams::fatigueRecoveryBase},
        {"fatigue.recoveryRecCoef", &CareerParams::fatigueRecoveryRecCoef},
        {"fatigue.available", &CareerParams::fatigueAvailable},
        {"fatigue.staPenalty", &CareerParams::fatigueStaPenalty},
        {"fatigue.emergencyPitchersMin", &CareerParams::emergencyPitchersMin},
        {"fatigue.restAfterStarts", &CareerParams::restAfterStarts},
        {"fatigue.catcherRestAfterStarts", &CareerParams::catcherRestAfterStarts},
        {"growth.rateMax", &CareerParams::growthRateMax},
        {"growth.startAge", &CareerParams::growthStartAge},
        {"growth.endAge", &CareerParams::growthEndAge},
        {"growth.noiseSd", &CareerParams::growthNoiseSd},
        {"growth.inSeasonShare", &CareerParams::inSeasonGrowthShare},
        {"growth.workEthicCoef", &CareerParams::workEthicCoef},
        {"growth.playTimeCoef", &CareerParams::playTimeCoef},
        {"growth.coachCoef", &CareerParams::coachCoef},
        {"decline.startSpeed", &CareerParams::declineStartSpeed},
        {"decline.startPower", &CareerParams::declineStartPower},
        {"decline.startSkill", &CareerParams::declineStartSkill},
        {"decline.startIntel", &CareerParams::declineStartIntel},
        {"decline.startStamina", &CareerParams::declineStartStamina},
        {"decline.base", &CareerParams::declineBase},
        {"decline.cap", &CareerParams::declineCap},
        {"decline.noiseSd", &CareerParams::declineNoiseSd},
        {"decline.wrkCoef", &CareerParams::declineWrkCoef},
        {"decline.injuryCoef", &CareerParams::declineInjuryCoef},
        {"potential.headroomMax", &CareerParams::potHeadroomMax},
        {"potential.ageFull", &CareerParams::potAgeFull},
        {"potential.ageZero", &CareerParams::potAgeZero},
        {"event.breakoutChance", &CareerParams::breakoutChance},
        {"event.breakoutMult", &CareerParams::breakoutMult},
        {"event.stagnationChance", &CareerParams::stagnationChance},
        {"event.stagnationMult", &CareerParams::stagnationMult},
        {"event.learnPitchChance", &CareerParams::learnPitchChance},
        {"event.learnPitchStart", &CareerParams::learnPitchStart},
        {"event.learnPitchMaxAge", &CareerParams::learnPitchMaxAge},
        {"growth.veloPerPowerPoint", &CareerParams::veloPerPowerPoint},
        {"military.activeDutyDecline", &CareerParams::activeDutyDecline},
        {"military.rustOnDischarge", &CareerParams::rustOnDischarge},
        {"military.rustRecoveryDays", &CareerParams::rustRecoveryDays},
        {"event.positionChangeMaxAge", &CareerParams::positionChangeMaxAge},
        {"event.positionChangeGain", &CareerParams::positionChangeGain},
        {"event.roleChangeChance", &CareerParams::roleChangeChance},
        {"event.roleChangeMargin", &CareerParams::roleChangeMargin},
        {"event.roleChangeStartRatio", &CareerParams::roleChangeStartRatio},
        {"injury.hbpChance", &CareerParams::injuryHbpChance},
        {"injury.runningPerPa", &CareerParams::injuryRunningPerPa},
        {"injury.fieldingPerBip", &CareerParams::injuryFieldingPerBip},
        {"injury.pitchingPerPitch", &CareerParams::injuryPitchingPerPitch},
        {"injury.pitchingFatigueMult", &CareerParams::injuryPitchingFatigueMult},
        {"injury.nonGameDaily", &CareerParams::injuryNonGameDaily},
        {"injury.durCoef", &CareerParams::injuryDurCoef},
        {"injury.ageCoef", &CareerParams::injuryAgeCoef},
        {"injury.fatigueCoef", &CareerParams::injuryFatigueCoef},
        {"injury.reinjuryWindowDays", &CareerParams::reinjuryWindowDays},
        {"injury.trainerCoef", &CareerParams::trainerCoef},
        {"injury.ilMinRemainingDays", &CareerParams::ilMinRemainingDays},
        {"retire.mmdd", &CareerParams::retireMmdd},
        {"retire.base", &CareerParams::retireBase},
        {"weather.inGameStopShare", &CareerParams::weatherInGameStopShare},
        {"ai.futuresProspectBonus", &CareerParams::futuresProspectBonus},
        {"weather.paPerGame", &CareerParams::weatherPaPerGame},
        {"retire.ageCoef", &CareerParams::retireAgeCoef},
        {"retire.ageMid", &CareerParams::retireAgeMid},
        {"retire.abilityCoef", &CareerParams::retireAbilityCoef},
        {"retire.abilityMid", &CareerParams::retireAbilityMid},
        {"retire.unsignedCoef", &CareerParams::retireUnsignedCoef},
        {"retire.menCoef", &CareerParams::retireMenCoef},
        {"retire.injuryCoef", &CareerParams::retireInjuryCoef},
        {"retire.maxAge", &CareerParams::retireMaxAge},
        {"retire.numberScore", &CareerParams::retireNumberScore},
        {"retire.hofWar", &CareerParams::hofWar},
        {"retire.hofWaitYears", &CareerParams::hofWaitYears},
        {"ai.pitchersTarget", &CareerParams::aiPitchersTarget},
        {"ai.catchersMin", &CareerParams::aiCatchersMin},
        {"ai.swapThreshold", &CareerParams::aiSwapThreshold},
        {"ai.swapsPerWeek", &CareerParams::aiSwapsPerWeek},
        {"ai.convertMargin", &CareerParams::aiConvertMargin},
        {"ai.futuresProspectAge", &CareerParams::futuresProspectAge},
        {"ai.futuresProspectPot", &CareerParams::futuresProspectPot},
        {"draft.classSize", &CareerParams::draftClassSize},
        {"draft.shareHighSchool", &CareerParams::draftShareHighSchool},
        {"draft.shareCollege", &CareerParams::draftShareCollege},
        {"draft.shareOverseas", &CareerParams::draftShareOverseas},
        {"draft.qualityHighSchool", &CareerParams::draftQualityHighSchool},
        {"draft.qualityCollege", &CareerParams::draftQualityCollege},
        {"draft.qualityOther", &CareerParams::draftQualityOther},
        {"draft.qualitySd", &CareerParams::draftQualitySd},
        {"draft.potMean", &CareerParams::draftPotMean},
        {"draft.potSd", &CareerParams::draftPotSd},
        {"draft.pitcherShare", &CareerParams::draftPitcherShare},
        {"draft.scoutNoiseSd", &CareerParams::scoutNoiseSd},
        {"draft.independentRosterTarget", &CareerParams::independentRosterTarget},
        {"draft.contractedMinTarget", &CareerParams::contractedMinTarget},
        {"military.sangmuCoreRank", &CareerParams::sangmuCoreRank},
        {"military.sangmuPitcherShare", &CareerParams::sangmuPitcherShare},
        {"military.sangmuRosterMin", &CareerParams::sangmuRosterMin},
        {"military.sangmuOutsideQuality", &CareerParams::sangmuOutsideQuality},
        {"military.activeDutyAge", &CareerParams::activeDutyAge},
        {"staff.mmdd", &CareerParams::staffMmdd},
        {"staff.managerFireRank", &CareerParams::managerFireRank},
        {"staff.managerFireChance", &CareerParams::managerFireChance},
        {"staff.coachFireChance", &CareerParams::coachFireChance},
        {"staff.poolMin", &CareerParams::staffPoolMin},
        {"staff.retireAge", &CareerParams::staffRetireAge},
        {"staff.contractYears", &CareerParams::staffContractYears},
        {"staff.fromPlayerChance", &CareerParams::staffFromPlayerChance},
        {"growth.agingMmdd", &CareerParams::agingMmdd},
        {"form.gain", &CareerParams::formGain},
        {"form.maxStep", &CareerParams::formMaxStep},
        {"form.minPa", &CareerParams::formMinPa},
        {"form.relK", &CareerParams::formRelK},
        {"form.babipWeight", &CareerParams::formBabipWeight},
        {"young.maxYears", &CareerParams::youngMaxYears},
        {"young.maxOvr", &CareerParams::youngMaxOvr},
        {"young.growthMult", &CareerParams::youngGrowthMult},
        {"young.formMult", &CareerParams::youngFormMult},
    };
    return f;
}

} // namespace

std::vector<std::string_view> CareerParamKeys()
{
    std::vector<std::string_view> keys;
    for (const auto& [k, m] : Fields()) {
        keys.push_back(k);
    }
    return keys;
}

Result<CareerParams> LoadCareerParams(const data::LoadedPack& pack)
{
    CareerParams cp;
    std::set<std::string_view> known;
    for (const auto& [key, member] : Fields()) {
        known.insert(key);
        const auto v = data::LoadedPack::FindNumber(pack.careerParams, key);
        if (!v) {
            return MakeError(ErrorCode::ValidationError, "career_params.json: 키 누락 '" + std::string(key) + "'");
        }
        cp.*member = *v;
    }
    for (const auto& [k, v] : pack.careerParams) {
        if (known.count(k) == 0) {
            return MakeError(ErrorCode::ValidationError, "career_params.json: 알 수 없는 키 '" + k + "'");
        }
    }
    if (cp.growthEndAge <= cp.growthStartAge || cp.potAgeZero <= cp.potAgeFull) {
        return MakeError(ErrorCode::ValidationError, "career_params.json: 나이 구간 오류");
    }
    if (cp.fatigueRecoveryBase <= 0 || cp.rustRecoveryDays <= 0) {
        return MakeError(ErrorCode::ValidationError, "career_params.json: 회복 계수는 양수");
    }
    return cp;
}

} // namespace kbu::universe
