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
        {"roster.activeMax", Kind::Int, 1, 99, Set(&RuleSet::roster, &RosterRulesLite::activeMax)},
        {"roster.gameEligibleMax", Kind::Int, 1, 99, Set(&RuleSet::roster, &RosterRulesLite::gameEligibleMax)},
        {"roster.foreignMax", Kind::Int, 0, 20, Set(&RuleSet::roster, &RosterRulesLite::foreignMax)},
        {"roster.asiaQuotaMax", Kind::Int, 0, 20, Set(&RuleSet::roster, &RosterRulesLite::asiaQuotaMax)},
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
    if (rs.abs.bottomRatio >= rs.abs.topRatio) {
        return MakeError(ErrorCode::ValidationError, "RuleSet " + rs.id + ": ABS 하단이 상단보다 높음");
    }
    return rs;
}

} // namespace kbu::rules
