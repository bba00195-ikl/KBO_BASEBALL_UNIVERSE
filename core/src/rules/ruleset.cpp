#include "kbu/rules/ruleset.hpp"

#include <algorithm>
#include <functional>
#include <map>

namespace kbu::rules {
namespace {

enum class Kind
{
    Bool,
    Int,
    Real,
};

struct Binding
{
    std::string_view key;
    Kind kind;
    double lo;
    double hi;
    std::function<void(RuleSet&, double)> apply;
};

template <typename Section, typename Field>
std::function<void(RuleSet&, double)> Set(Section RuleSet::*section, Field Section::*field)
{
    return [section, field](RuleSet& rs, double v) {
        if constexpr (std::is_same_v<Field, bool>) {
            (rs.*section).*field = v != 0.0;
        } else if constexpr (std::is_same_v<Field, int>) {
            (rs.*section).*field = static_cast<int>(v);
        } else {
            (rs.*section).*field = v;
        }
    };
}

const std::vector<Binding>& Bindings()
{
    static const std::vector<Binding> kBindings = {
        {"game.regulationInnings", Kind::Int, 1, 9, Set(&RuleSet::game, &GameRules::regulationInnings)},
        {"game.maxInnings", Kind::Int, 1, 99, Set(&RuleSet::game, &GameRules::maxInnings)},
        {"game.designatedHitter", Kind::Bool, 0, 1, Set(&RuleSet::game, &GameRules::designatedHitter)},
        {"game.autoIntentionalWalk", Kind::Bool, 0, 1, Set(&RuleSet::game, &GameRules::autoIntentionalWalk)},
        {"game.extraInningRunner", Kind::Bool, 0, 1, Set(&RuleSet::game, &GameRules::extraInningRunner)},
        {"game.calledGameMinInnings", Kind::Int, 1, 9, Set(&RuleSet::game, &GameRules::calledGameMinInnings)},
        {"game.coachVisitsBeforeRemoval", Kind::Int, 1, 9,
         Set(&RuleSet::game, &GameRules::coachVisitsBeforeRemoval)},
        {"game.shiftRestriction", Kind::Bool, 0, 1, Set(&RuleSet::game, &GameRules::shiftRestriction)},
        {"abs.enabled", Kind::Bool, 0, 1, Set(&RuleSet::abs, &AbsRules::enabled)},
        {"abs.topRatio", Kind::Real, 0.3, 0.8, Set(&RuleSet::abs, &AbsRules::topRatio)},
        {"abs.bottomRatio", Kind::Real, 0.1, 0.5, Set(&RuleSet::abs, &AbsRules::bottomRatio)},
        {"abs.plateWidthCm", Kind::Real, 30, 60, Set(&RuleSet::abs, &AbsRules::plateWidthCm)},
        {"abs.sideMarginCm", Kind::Real, 0, 10, Set(&RuleSet::abs, &AbsRules::sideMarginCm)},
        {"abs.ballRadiusIncluded", Kind::Bool, 0, 1, Set(&RuleSet::abs, &AbsRules::ballRadiusIncluded)},
        {"abs.ballRadiusCm", Kind::Real, 3, 4, Set(&RuleSet::abs, &AbsRules::ballRadiusCm)},
        {"abs.midPlaneYCm", Kind::Real, 0, 50, Set(&RuleSet::abs, &AbsRules::midPlaneYCm)},
        {"abs.backPlaneYCm", Kind::Real, 0, 50, Set(&RuleSet::abs, &AbsRules::backPlaneYCm)},
        {"pitchClock.enabled", Kind::Bool, 0, 1, Set(&RuleSet::pitchClock, &PitchClockRules::enabled)},
        {"pitchClock.noRunnerSec", Kind::Int, 5, 60, Set(&RuleSet::pitchClock, &PitchClockRules::noRunnerSec)},
        {"pitchClock.runnerSec", Kind::Int, 5, 60, Set(&RuleSet::pitchClock, &PitchClockRules::runnerSec)},
        {"pitchClock.betweenBattersSec", Kind::Int, 5, 120,
         Set(&RuleSet::pitchClock, &PitchClockRules::betweenBattersSec)},
        {"pitchClock.batterReadySec", Kind::Int, 0, 30, Set(&RuleSet::pitchClock, &PitchClockRules::batterReadySec)},
        {"pitchClock.batterTimeoutsPerPA", Kind::Int, 0, 9,
         Set(&RuleSet::pitchClock, &PitchClockRules::batterTimeoutsPerPA)},
        {"pitchClock.disengagementLimit", Kind::Int, 0, 9,
         Set(&RuleSet::pitchClock, &PitchClockRules::disengagementLimit)},
        {"game.doubleheaderInnings", Kind::Int, 1, 9, Set(&RuleSet::game, &GameRules::doubleheaderInnings)},
        {"roster.activeMax", Kind::Int, 1, 99, Set(&RuleSet::roster, &RosterRules::activeMax)},
        {"roster.gameEligibleMax", Kind::Int, 1, 99, Set(&RuleSet::roster, &RosterRules::gameEligibleMax)},
        {"roster.foreignMax", Kind::Int, 0, 20, Set(&RuleSet::roster, &RosterRules::foreignMax)},
        {"roster.asiaQuotaMax", Kind::Int, 0, 20, Set(&RuleSet::roster, &RosterRules::asiaQuotaMax)},
        {"roster.foreignSamePositionMax", Kind::Int, 0, 20, Set(&RuleSet::roster, &RosterRules::foreignSamePositionMax)},
        {"roster.contractedMax", Kind::Int, 1, 999, Set(&RuleSet::roster, &RosterRules::contractedMax)},
        {"roster.reregisterDays", Kind::Int, 0, 60, Set(&RuleSet::roster, &RosterRules::reregisterDays)},
        {"roster.expandedStartMmdd", Kind::Int, 101, 1231, Set(&RuleSet::roster, &RosterRules::expandedStartMmdd)},
        {"roster.expandedExtra", Kind::Int, 0, 20, Set(&RuleSet::roster, &RosterRules::expandedExtra)},
        {"roster.doubleheaderExtra", Kind::Int, 0, 10, Set(&RuleSet::roster, &RosterRules::doubleheaderExtra)},
        {"roster.developmentalConvertMmdd", Kind::Int, 101, 1231,
         Set(&RuleSet::roster, &RosterRules::developmentalConvertMmdd)},
        {"roster.serviceDaysPerSeason", Kind::Int, 1, 366, Set(&RuleSet::roster, &RosterRules::serviceDaysPerSeason)},
        {"roster.ilShortDays", Kind::Int, 1, 120, Set(&RuleSet::roster, &RosterRules::ilShortDays)},
        {"roster.ilMidDays", Kind::Int, 1, 120, Set(&RuleSet::roster, &RosterRules::ilMidDays)},
        {"roster.ilLongDays", Kind::Int, 1, 180, Set(&RuleSet::roster, &RosterRules::ilLongDays)},
        {"roster.ilServiceCreditDays", Kind::Int, 0, 366, Set(&RuleSet::roster, &RosterRules::ilServiceCreditDays)},
        {"roster.ilExtensions", Kind::Int, 0, 9, Set(&RuleSet::roster, &RosterRules::ilExtensions)},
        {"roster.reserveListMmdd", Kind::Int, 101, 1231, Set(&RuleSet::roster, &RosterRules::reserveListMmdd)},
        {"draft.draftMmdd", Kind::Int, 101, 1231, Set(&RuleSet::draft, &DraftRules::draftMmdd)},
        {"draft.rounds", Kind::Int, 1, 50, Set(&RuleSet::draft, &DraftRules::rounds)},
        {"draft.developmentalPerTeam", Kind::Int, 0, 30, Set(&RuleSet::draft, &DraftRules::developmentalPerTeam)},
        {"draft.secondDraftMmdd", Kind::Int, 0, 1231, Set(&RuleSet::draft, &DraftRules::secondDraftMmdd)},
        {"draft.secondDraftInterval", Kind::Int, 1, 10, Set(&RuleSet::draft, &DraftRules::secondDraftInterval)},
        {"draft.secondDraftBaseYear", Kind::Int, 1900, 3000, Set(&RuleSet::draft, &DraftRules::secondDraftBaseYear)},
        {"draft.secondDraftProtected", Kind::Int, 1, 99, Set(&RuleSet::draft, &DraftRules::secondDraftProtected)},
        {"draft.secondDraftRounds", Kind::Int, 0, 10, Set(&RuleSet::draft, &DraftRules::secondDraftRounds)},
        {"draft.secondDraftExtraRoundTeams", Kind::Int, 0, 30,
         Set(&RuleSet::draft, &DraftRules::secondDraftExtraRoundTeams)},
        {"draft.secondDraftExcludeYears", Kind::Int, 0, 10, Set(&RuleSet::draft, &DraftRules::secondDraftExcludeYears)},
        {"draft.secondDraftMaxLoss", Kind::Int, 0, 20, Set(&RuleSet::draft, &DraftRules::secondDraftMaxLoss)},
        {"draft.secondDraftDuty1", Kind::Int, 0, 200, Set(&RuleSet::draft, &DraftRules::secondDraftDuty1)},
        {"draft.secondDraftDuty2", Kind::Int, 0, 200, Set(&RuleSet::draft, &DraftRules::secondDraftDuty2)},
        {"draft.secondDraftDutySeasons", Kind::Int, 0, 5, Set(&RuleSet::draft, &DraftRules::secondDraftDutySeasons)},
        {"military.sangmuMinAge", Kind::Int, 15, 40, Set(&RuleSet::military, &MilitaryRules::sangmuMinAge)},
        {"military.sangmuMaxAge", Kind::Int, 15, 40, Set(&RuleSet::military, &MilitaryRules::sangmuMaxAge)},
        {"military.sangmuSlotsPerYear", Kind::Int, 0, 100, Set(&RuleSet::military, &MilitaryRules::sangmuSlotsPerYear)},
        {"military.applyMmdd", Kind::Int, 101, 1231, Set(&RuleSet::military, &MilitaryRules::applyMmdd)},
        {"military.announceMmdd", Kind::Int, 101, 1231, Set(&RuleSet::military, &MilitaryRules::announceMmdd)},
        {"military.enlistMmdd", Kind::Int, 101, 1231, Set(&RuleSet::military, &MilitaryRules::enlistMmdd)},
        {"military.serviceMonths", Kind::Int, 1, 48, Set(&RuleSet::military, &MilitaryRules::serviceMonths)},
        {"military.activeServiceMonths", Kind::Int, 1, 48,
         Set(&RuleSet::military, &MilitaryRules::activeServiceMonths)},
        {"military.dischargeMmdd", Kind::Int, 101, 1231, Set(&RuleSet::military, &MilitaryRules::dischargeMmdd)},
        {"military.mandatoryAge", Kind::Int, 18, 45, Set(&RuleSet::military, &MilitaryRules::mandatoryAge)},
        {"economy.baseYear", Kind::Int, 1900, 3000, Set(&RuleSet::economy, &EconomyRules::baseYear)},
        {"economy.minSalary", Kind::Int, 0, 100000000, Set(&RuleSet::economy, &EconomyRules::minSalary)},
        {"economy.capUpper", Kind::Int, 0, 100000000, Set(&RuleSet::economy, &EconomyRules::capUpper)},
        {"economy.capLower", Kind::Int, 0, 100000000, Set(&RuleSet::economy, &EconomyRules::capLower)},
        {"economy.capListSize", Kind::Int, 1, 200, Set(&RuleSet::economy, &EconomyRules::capListSize)},
        {"economy.capFranchiseShare", Kind::Real, 0, 1, Set(&RuleSet::economy, &EconomyRules::capFranchiseShare)},
        {"economy.capFranchiseSeasons", Kind::Int, 0, 30, Set(&RuleSet::economy, &EconomyRules::capFranchiseSeasons)},
        {"economy.capPenalty1", Kind::Int, 0, 1000, Set(&RuleSet::economy, &EconomyRules::capPenalty1)},
        {"economy.capPenalty2", Kind::Int, 0, 1000, Set(&RuleSet::economy, &EconomyRules::capPenalty2)},
        {"economy.capPenalty3", Kind::Int, 0, 1000, Set(&RuleSet::economy, &EconomyRules::capPenalty3)},
        {"economy.capDraftPenalty", Kind::Int, 0, 30, Set(&RuleSet::economy, &EconomyRules::capDraftPenalty)},
        {"economy.faSeasonsHighSchool", Kind::Int, 1, 20, Set(&RuleSet::economy, &EconomyRules::faSeasonsHighSchool)},
        {"economy.faSeasonsCollege", Kind::Int, 1, 20, Set(&RuleSet::economy, &EconomyRules::faSeasonsCollege)},
        {"economy.reFaSeasons", Kind::Int, 1, 20, Set(&RuleSet::economy, &EconomyRules::reFaSeasons)},
        {"economy.faGradeATeamRank", Kind::Int, 0, 100, Set(&RuleSet::economy, &EconomyRules::faGradeATeamRank)},
        {"economy.faGradeALeagueRank", Kind::Int, 0, 1000, Set(&RuleSet::economy, &EconomyRules::faGradeALeagueRank)},
        {"economy.faGradeBTeamRank", Kind::Int, 0, 100, Set(&RuleSet::economy, &EconomyRules::faGradeBTeamRank)},
        {"economy.faGradeBLeagueRank", Kind::Int, 0, 1000, Set(&RuleSet::economy, &EconomyRules::faGradeBLeagueRank)},
        {"economy.faVeteranAge", Kind::Int, 18, 60, Set(&RuleSet::economy, &EconomyRules::faVeteranAge)},
        {"economy.faProtectA", Kind::Int, 0, 100, Set(&RuleSet::economy, &EconomyRules::faProtectA)},
        {"economy.faProtectB", Kind::Int, 0, 100, Set(&RuleSet::economy, &EconomyRules::faProtectB)},
        {"economy.faCompAPlayerPct", Kind::Int, 0, 1000, Set(&RuleSet::economy, &EconomyRules::faCompAPlayerPct)},
        {"economy.faCompAMoneyPct", Kind::Int, 0, 1000, Set(&RuleSet::economy, &EconomyRules::faCompAMoneyPct)},
        {"economy.faCompBPlayerPct", Kind::Int, 0, 1000, Set(&RuleSet::economy, &EconomyRules::faCompBPlayerPct)},
        {"economy.faCompBMoneyPct", Kind::Int, 0, 1000, Set(&RuleSet::economy, &EconomyRules::faCompBMoneyPct)},
        {"economy.faCompCMoneyPct", Kind::Int, 0, 1000, Set(&RuleSet::economy, &EconomyRules::faCompCMoneyPct)},
        {"economy.faIntakeMax", Kind::Int, 0, 30, Set(&RuleSet::economy, &EconomyRules::faIntakeMax)},
        {"economy.faOpenMmdd", Kind::Int, 101, 1231, Set(&RuleSet::economy, &EconomyRules::faOpenMmdd)},
        {"economy.arbitrationMinSeasons", Kind::Int, 0, 30, Set(&RuleSet::economy, &EconomyRules::arbitrationMinSeasons)},
        {"economy.arbitrationMmdd", Kind::Int, 101, 1231, Set(&RuleSet::economy, &EconomyRules::arbitrationMmdd)},
        {"economy.salaryDeadlineMmdd", Kind::Int, 101, 1231, Set(&RuleSet::economy, &EconomyRules::salaryDeadlineMmdd)},
        {"economy.foreignNewMaxUsd", Kind::Int, 0, 100000, Set(&RuleSet::economy, &EconomyRules::foreignNewMaxUsd)},
        {"economy.asiaMaxUsd", Kind::Int, 0, 100000, Set(&RuleSet::economy, &EconomyRules::asiaMaxUsd)},
        {"economy.foreignTotalMaxUsd", Kind::Int, 0, 100000, Set(&RuleSet::economy, &EconomyRules::foreignTotalMaxUsd)},
        {"economy.foreignResignExtraUsd", Kind::Int, 0, 100000, Set(&RuleSet::economy, &EconomyRules::foreignResignExtraUsd)},
        {"economy.foreignChangesMax", Kind::Int, 0, 10, Set(&RuleSet::economy, &EconomyRules::foreignChangesMax)},
        {"economy.postingSeasons", Kind::Int, 1, 30, Set(&RuleSet::economy, &EconomyRules::postingSeasons)},
        {"economy.overseasFaSeasons", Kind::Int, 1, 30, Set(&RuleSet::economy, &EconomyRules::overseasFaSeasons)},
        {"economy.tradeDeadlineMmdd", Kind::Int, 101, 1231, Set(&RuleSet::economy, &EconomyRules::tradeDeadlineMmdd)},
        {"economy.pickTradeYears", Kind::Int, 0, 10, Set(&RuleSet::economy, &EconomyRules::pickTradeYears)},
        {"economy.salaryPaymentMonths", Kind::Int, 1, 12, Set(&RuleSet::economy, &EconomyRules::salaryPaymentMonths)},
        {"season.gamesPerTeam", Kind::Int, 1, 300, Set(&RuleSet::season, &SeasonRules::gamesPerTeam)},
        {"season.seriesLength", Kind::Int, 1, 7, Set(&RuleSet::season, &SeasonRules::seriesLength)},
        {"season.openingDayMmdd", Kind::Int, 101, 1231, Set(&RuleSet::season, &SeasonRules::openingDayMmdd)},
        {"season.restWeekday", Kind::Int, -1, 6, Set(&RuleSet::season, &SeasonRules::restWeekday)},
        {"season.allStarBreakMmdd", Kind::Int, 101, 1231, Set(&RuleSet::season, &SeasonRules::allStarBreakMmdd)},
        {"season.allStarBreakDays", Kind::Int, 0, 14, Set(&RuleSet::season, &SeasonRules::allStarBreakDays)},
        {"season.doubleheaderStartMmdd", Kind::Int, 101, 1231,
         Set(&RuleSet::season, &SeasonRules::doubleheaderStartMmdd)},
        {"season.doubleheaderEndMmdd", Kind::Int, 101, 1231, Set(&RuleSet::season, &SeasonRules::doubleheaderEndMmdd)},
        {"season.makeupOnRestDay", Kind::Bool, 0, 1, Set(&RuleSet::season, &SeasonRules::makeupOnRestDay)},
        {"season.postseasonGapDays", Kind::Int, 0, 7, Set(&RuleSet::season, &SeasonRules::postseasonGapDays)},
        {"season.postseasonTravelDay", Kind::Bool, 0, 1, Set(&RuleSet::season, &SeasonRules::postseasonTravelDay)},
        {"season.gamesVsOtherDivision", Kind::Int, 0, 100, Set(&RuleSet::season, &SeasonRules::gamesVsOtherDivision)},
    };
    return kBindings;
}

const Binding* FindBinding(std::string_view key)
{
    for (const auto& b : Bindings()) {
        if (b.key == key) {
            return &b;
        }
    }
    return nullptr;
}

} // namespace

std::vector<std::string> RuleSet::AssumedKeys() const
{
    std::vector<std::string> out;
    for (const auto& v : values) {
        if (v.assumed) {
            out.push_back(v.key);
        }
    }
    return out;
}

bool RuleSet::IsAssumed(std::string_view key) const
{
    for (const auto& v : values) {
        if (v.key == key) {
            return v.assumed;
        }
    }
    return false;
}

Result<RuleSet> ResolveRuleSet(const data::LoadedPack& pack, std::string_view id,
                               const std::vector<RuleOverride>& overrides)
{
    // 리프 → 루트 순서로 모은 뒤 루트부터 적용한다.
    std::vector<const data::RuleSetDef*> chain;
    const data::RuleSetDef* cur = pack.FindRuleSet(id);
    if (cur == nullptr) {
        return MakeError(ErrorCode::NotFound, "RuleSet 없음: " + std::string(id));
    }
    while (cur != nullptr) {
        chain.push_back(cur);
        if (chain.size() > 64) {
            return MakeError(ErrorCode::ValidationError, "RuleSet 상속이 너무 깊음: " + std::string(id));
        }
        cur = cur->extends.empty() ? nullptr : pack.FindRuleSet(cur->extends);
    }

    std::map<std::string, ResolvedValue, std::less<>> merged;
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        for (const auto& v : (*it)->values) {
            merged[v.key] = ResolvedValue{v.key, v.value, v.assumed, v.source, (*it)->id};
        }
    }
    for (const auto& o : overrides) {
        auto found = merged.find(o.key);
        if (found == merged.end()) {
            return MakeError(ErrorCode::ValidationError, "사용자 규칙: 알 수 없는 키 " + o.key);
        }
        found->second.value = o.value;
        found->second.assumed = false;
        found->second.source = "user_override";
        found->second.definedIn = "user";
    }

    RuleSet rs;
    rs.id = std::string(id);
    for (const auto& [key, v] : merged) {
        const Binding* b = FindBinding(key);
        if (b == nullptr) {
            return MakeError(ErrorCode::ValidationError, "RuleSet " + rs.id + ": 알 수 없는 키 " + key);
        }
        if (v.value < b->lo || v.value > b->hi) {
            return MakeError(ErrorCode::ValidationError, "RuleSet " + rs.id + ": " + key + " 범위 초과");
        }
        if ((b->kind == Kind::Int || b->kind == Kind::Bool) && v.value != static_cast<double>(static_cast<int>(v.value))) {
            return MakeError(ErrorCode::ValidationError, "RuleSet " + rs.id + ": " + key + " 정수가 필요함");
        }
        b->apply(rs, v.value);
        rs.values.push_back(v);
    }
    for (const auto& b : Bindings()) {
        if (!merged.contains(b.key)) {
            return MakeError(ErrorCode::ValidationError, "RuleSet " + rs.id + ": 필수 키 누락 " + std::string(b.key));
        }
    }
    if (rs.game.maxInnings < rs.game.regulationInnings) {
        return MakeError(ErrorCode::ValidationError, "RuleSet " + rs.id + ": maxInnings < regulationInnings");
    }
    if (rs.game.doubleheaderInnings > rs.game.regulationInnings) {
        return MakeError(ErrorCode::ValidationError, "RuleSet " + rs.id + ": 더블헤더 이닝 > 정규 이닝");
    }
    if (rs.roster.gameEligibleMax > rs.roster.activeMax) {
        return MakeError(ErrorCode::ValidationError, "RuleSet " + rs.id + ": 출전 인원 > 등록 인원");
    }
    if (rs.military.sangmuMinAge > rs.military.sangmuMaxAge) {
        return MakeError(ErrorCode::ValidationError, "RuleSet " + rs.id + ": 상무 지원 나이 범위 오류");
    }
    if (rs.economy.capLower > rs.economy.capUpper) {
        return MakeError(ErrorCode::ValidationError, "RuleSet " + rs.id + ": 샐러리캡 하한 > 상한");
    }
    if (rs.abs.bottomRatio >= rs.abs.topRatio) {
        return MakeError(ErrorCode::ValidationError, "RuleSet " + rs.id + ": ABS 하단이 상단보다 높음");
    }
    return rs;
}

} // namespace kbu::rules
