#include "kbu/universe/economy.hpp"

#include <set>
#include <string>
#include <utility>

namespace kbu::universe {
namespace {

using Field = std::pair<std::string_view, double EconomyParams::*>;

const std::vector<Field>& Fields()
{
    static const std::vector<Field> f = {
        {"salaryWarValue", &EconomyParams::salaryWarValue},
        {"salaryBaseRaise", &EconomyParams::salaryBaseRaise},
        {"salaryRaiseCap", &EconomyParams::salaryRaiseCap},
        {"salaryCutCap", &EconomyParams::salaryCutCap},
        {"salaryServiceCoef", &EconomyParams::salaryServiceCoef},
        {"salaryDemandSpread", &EconomyParams::salaryDemandSpread},
        {"salaryOfferSpread", &EconomyParams::salaryOfferSpread},
        {"salaryHoldoutDays", &EconomyParams::salaryHoldoutDays},
        {"arbitrationChance", &EconomyParams::arbitrationChance},
        {"initialValueCoef", &EconomyParams::initialValueCoef},
        {"initialValueMid", &EconomyParams::initialValueMid},
        {"initialValueExp", &EconomyParams::initialValueExp},
        {"rookieBonusRound1", &EconomyParams::rookieBonusRound1},
        {"rookieBonusDecay", &EconomyParams::rookieBonusDecay},
        {"multiYearChance", &EconomyParams::multiYearChance},
        {"faDeclareMargin", &EconomyParams::faDeclareMargin},
        {"faMarketWarValue", &EconomyParams::faMarketWarValue},
        {"faAgeDecline", &EconomyParams::faAgeDecline},
        {"faBonusShare", &EconomyParams::faBonusShare},
        {"faMaxYears", &EconomyParams::faMaxYears},
        {"faOfferChance", &EconomyParams::faOfferChance},
        {"faAcceptDays", &EconomyParams::faAcceptDays},
        {"faHomeDiscount", &EconomyParams::faHomeDiscount},
        {"faCompPlayerOvr", &EconomyParams::faCompPlayerOvr},
        {"faMarketEndMmdd", &EconomyParams::faMarketEndMmdd},
        {"tradeDailyChance", &EconomyParams::tradeDailyChance},
        {"tradeOffseasonChance", &EconomyParams::tradeOffseasonChance},
        {"tradeMargin", &EconomyParams::tradeMargin},
        {"tradeMaxPlayers", &EconomyParams::tradeMaxPlayers},
        {"tradeManyDiscount", &EconomyParams::tradeManyDiscount},
        {"tradeCashMax", &EconomyParams::tradeCashMax},
        {"tradePickValue1", &EconomyParams::tradePickValue1},
        {"tradePickDecay", &EconomyParams::tradePickDecay},
        {"scoutBaseSd", &EconomyParams::scoutBaseSd},
        {"scoutEvalCoef", &EconomyParams::scoutEvalCoef},
        {"scoutObservePa", &EconomyParams::scoutObservePa},
        {"scoutInvestCoef", &EconomyParams::scoutInvestCoef},
        {"foreignPoolSize", &EconomyParams::foreignPoolSize},
        {"foreignQualityMean", &EconomyParams::foreignQualityMean},
        {"foreignQualitySd", &EconomyParams::foreignQualitySd},
        {"foreignResignValue", &EconomyParams::foreignResignValue},
        {"foreignUsdPerValue", &EconomyParams::foreignUsdPerValue},
        {"foreignReplaceMmdd", &EconomyParams::foreignReplaceMmdd},
        {"foreignReplaceGap", &EconomyParams::foreignReplaceGap},
        {"usdKrw", &EconomyParams::usdKrw},
        {"overseasMinValue", &EconomyParams::overseasMinValue},
        {"overseasChance", &EconomyParams::overseasChance},
        {"overseasYearsMin", &EconomyParams::overseasYearsMin},
        {"overseasYearsMax", &EconomyParams::overseasYearsMax},
        {"postingFeeCoef", &EconomyParams::postingFeeCoef},
        {"ticketPrice", &EconomyParams::ticketPrice},
        {"attendanceBase", &EconomyParams::attendanceBase},
        {"attendanceWinCoef", &EconomyParams::attendanceWinCoef},
        {"attendancePopCoef", &EconomyParams::attendancePopCoef},
        {"attendanceWeekendBonus", &EconomyParams::attendanceWeekendBonus},
        {"attendanceStarCoef", &EconomyParams::attendanceStarCoef},
        {"attendanceRainPenalty", &EconomyParams::attendanceRainPenalty},
        {"broadcastTotal", &EconomyParams::broadcastTotal},
        {"broadcastPerfShare", &EconomyParams::broadcastPerfShare},
        {"sponsorBase", &EconomyParams::sponsorBase},
        {"sponsorPopCoef", &EconomyParams::sponsorPopCoef},
        {"merchPerFan", &EconomyParams::merchPerFan},
        {"postseasonGateShare", &EconomyParams::postseasonGateShare},
        {"stadiumPerGame", &EconomyParams::stadiumPerGame},
        {"staffCostPerYear", &EconomyParams::staffCostPerYear},
        {"facilityPerYear", &EconomyParams::facilityPerYear},
        {"scoutingPerYear", &EconomyParams::scoutingPerYear},
        {"parentSupportDefault", &EconomyParams::parentSupportDefault},
        {"popularityDefault", &EconomyParams::popularityDefault},
        {"popularityWinCoef", &EconomyParams::popularityWinCoef},
        {"popularityRevert", &EconomyParams::popularityRevert},
        {"budgetRevenueShare", &EconomyParams::budgetRevenueShare},
        {"budgetMin", &EconomyParams::budgetMin},
        {"deficitSupportCoef", &EconomyParams::deficitSupportCoef},
        {"inflationPct", &EconomyParams::inflationPct},
    };
    return f;
}

} // namespace

std::string_view ContractTypeKo(ContractType t)
{
    switch (t) {
    case ContractType::None: return "없음";
    case ContractType::Rookie: return "신인";
    case ContractType::Reserve: return "연봉";
    case ContractType::MultiYear: return "비FA 다년";
    case ContractType::FreeAgent: return "FA";
    case ContractType::Foreign: return "외국인";
    case ContractType::Developmental: return "육성";
    }
    return "?";
}

std::string_view FaGradeKo(FaGrade g)
{
    switch (g) {
    case FaGrade::None: return "-";
    case FaGrade::A: return "A";
    case FaGrade::B: return "B";
    case FaGrade::C: return "C";
    }
    return "?";
}

std::string_view GmStyleKo(GmStyle s)
{
    switch (s) {
    case GmStyle::Balanced: return "균형";
    case GmStyle::WinNow: return "윈나우";
    case GmStyle::Rebuild: return "리빌딩";
    }
    return "?";
}

std::string_view LedgerCatKo(LedgerCat c)
{
    switch (c) {
    case LedgerCat::ParentSupport: return "모기업 지원";
    case LedgerCat::Tickets: return "입장 수입";
    case LedgerCat::Broadcast: return "중계권";
    case LedgerCat::Sponsor: return "스폰서";
    case LedgerCat::Merchandise: return "상품";
    case LedgerCat::Postseason: return "포스트시즌";
    case LedgerCat::PostingIn: return "포스팅 이적료";
    case LedgerCat::CompensationIn: return "FA 보상금 수입";
    case LedgerCat::TradeCashIn: return "트레이드 현금 수입";
    case LedgerCat::Payroll: return "연봉";
    case LedgerCat::SigningBonus: return "계약금";
    case LedgerCat::Options: return "옵션";
    case LedgerCat::Staff: return "스태프";
    case LedgerCat::Stadium: return "구장 운영";
    case LedgerCat::Facility: return "시설 투자";
    case LedgerCat::Scouting: return "스카우팅";
    case LedgerCat::ForeignFees: return "외국인 영입비";
    case LedgerCat::BalanceTax: return "샐러리캡 제재금";
    case LedgerCat::CompensationOut: return "FA 보상금 지출";
    case LedgerCat::TradeCashOut: return "트레이드 현금 지출";
    case LedgerCat::Count: break;
    }
    return "?";
}

double EconomyParams::TeamValue(const std::string& sourceId, std::string_view key, double fallback) const
{
    const auto it = teamValues.find("team." + sourceId + "." + std::string(key));
    return it == teamValues.end() ? fallback : it->second;
}

std::vector<std::string_view> EconomyParamKeys()
{
    std::vector<std::string_view> keys;
    for (const auto& [k, m] : Fields()) {
        keys.push_back(k);
    }
    return keys;
}

std::string MoneyKo(Money m)
{
    const bool neg = m < 0;
    const Money a = neg ? -m : m;
    std::string s;
    if (a >= 10000) {
        s = std::to_string(a / 10000) + "억";
        if (a % 10000 != 0) {
            s += " " + std::to_string(a % 10000) + "만";
        }
    } else {
        s = std::to_string(a) + "만";
    }
    return (neg ? "-" : "") + s + " 원";
}

Result<EconomyParams> LoadEconomyParams(const data::LoadedPack& pack)
{
    EconomyParams ep;
    if (pack.economyParams.empty()) {
        return MakeError(ErrorCode::ValidationError, "economy_params.json 이 필요함 (5단계 M3)");
    }
    std::set<std::string_view> known;
    for (const auto& [key, member] : Fields()) {
        known.insert(key);
        const auto v = data::LoadedPack::FindNumber(pack.economyParams, key);
        if (!v) {
            return MakeError(ErrorCode::ValidationError, "economy_params.json: 키 누락 '" + std::string(key) + "'");
        }
        ep.*member = *v;
    }
    for (const auto& [k, v] : pack.economyParams) {
        if (k.rfind("team.", 0) == 0) {
            ep.teamValues[k] = v;
            continue;
        }
        if (known.count(k) == 0) {
            return MakeError(ErrorCode::ValidationError, "economy_params.json: 알 수 없는 키 '" + k + "'");
        }
    }
    if (ep.usdKrw <= 0 || ep.faMaxYears < 1 || ep.overseasYearsMax < ep.overseasYearsMin || ep.ticketPrice <= 0) {
        return MakeError(ErrorCode::ValidationError, "economy_params.json: 값 범위 오류");
    }
    return ep;
}

} // namespace kbu::universe