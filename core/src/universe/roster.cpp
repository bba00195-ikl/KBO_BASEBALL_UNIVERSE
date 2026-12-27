#include "kbu/domain/uniform.hpp"
#include "kbu/universe/roster.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace kbu::universe {

using calendar::Date;

namespace {

ValidationResult Fail(const RosterView& v, std::string_view ruleId, std::string message)
{
    ValidationResult r;
    r.outcome = Outcome::Fail;
    r.ruleId = std::string(ruleId);
    r.message = std::move(message);
    r.assumed = v.rules.IsAssumed(ruleId);
    return r;
}

ValidationResult Pass()
{
    return ValidationResult{};
}

bool IsTopTeam(const data::LoadedPack& pack, TeamId t)
{
    return t.IsValid() && t.value < pack.teams.size() && pack.teams[t.value].level == domain::TeamLevel::First;
}

// 만 나이 (생일 기준)
int AgeOn(const domain::Player& p, Date d)
{
    const auto ymd = d.ToYmd();
    int age = ymd.year - p.birthYear;
    if (ymd.month < p.birthMonth || (ymd.month == p.birthMonth && ymd.day < p.birthDay)) {
        --age;
    }
    return age;
}

struct ForeignCount
{
    int foreign = 0;
    int asia = 0;
    int foreignPitchers = 0;
    int foreignFielders = 0;
};

ForeignCount CountForeign(const RosterView& v, TeamId team)
{
    ForeignCount c;
    for (std::size_t i = 0; i < v.state.people.size(); ++i) {
        const Person& p = v.state.people[i];
        if (!p.registered || p.org != team) {
            continue;
        }
        const domain::Player& pl = v.pack.players[i];
        if (pl.origin == domain::Origin::Foreign) {
            ++c.foreign;
            (pl.role == domain::RegisteredRole::Pitcher ? c.foreignPitchers : c.foreignFielders) += 1;
        } else if (pl.origin == domain::Origin::AsiaQuota) {
            ++c.asia;
        }
    }
    return c;
}

// 등록(또는 IL 해제 복귀) 공통 검사: 정원·외국인
ValidationResult CheckRegistrationLimits(const RosterView& v, const Transaction& t, const domain::Player& pl)
{
    const auto lim = ComputeEntryLimits(v.rules.roster, v.date, v.doubleheaderDay);
    const int count = RegisteredCount(v.state, t.team);
    if (count + 1 > lim.active) {
        return Fail(v, "roster.activeMax",
                    "1군 등록 인원 초과 (" + std::to_string(count) + "/" + std::to_string(lim.active) + ")");
    }
    const ForeignCount fc = CountForeign(v, t.team);
    if (pl.origin == domain::Origin::Foreign) {
        if (fc.foreign + 1 > v.rules.roster.foreignMax) {
            return Fail(v, "roster.foreignMax", "외국인 선수 등록 한도 초과");
        }
        const bool pitcher = pl.role == domain::RegisteredRole::Pitcher;
        if ((pitcher ? fc.foreignPitchers : fc.foreignFielders) + 1 > v.rules.roster.foreignSamePositionMax) {
            return Fail(v, "roster.foreignSamePositionMax", "외국인 선수 같은 포지션(투수/야수) 등록 한도 초과");
        }
    } else if (pl.origin == domain::Origin::AsiaQuota) {
        if (fc.asia + 1 > v.rules.roster.asiaQuotaMax) {
            return Fail(v, "roster.asiaQuotaMax", "아시아쿼터 선수 등록 한도 초과");
        }
    }
    return Pass();
}

} // namespace

std::string ValidationResult::Describe() const
{
    if (outcome == Outcome::Pass) {
        return "통과";
    }
    return "[" + ruleId + "] " + message + (assumed ? " (가정 규정)" : "");
}

EntryLimits ComputeEntryLimits(const rules::RosterRules& r, Date date, bool doubleheaderDay)
{
    EntryLimits l;
    l.active = r.activeMax;
    l.gameEligible = r.gameEligibleMax;
    if (r.expandedStartMmdd > 0 && date >= Date::FromMmdd(date.Year(), r.expandedStartMmdd)) {
        l.active += r.expandedExtra;
        l.gameEligible += r.expandedExtra;
    }
    if (doubleheaderDay) {
        l.active += r.doubleheaderExtra;
        l.gameEligible += r.doubleheaderExtra;
    }
    return l;
}

int RegisteredCount(const UniverseState& s, TeamId team)
{
    int n = 0;
    for (const Person& p : s.people) {
        n += (p.registered && p.org == team) ? 1 : 0;
    }
    return n;
}

int ContractedCount(const UniverseState& s, TeamId team, bool includeDrafted)
{
    int n = 0;
    for (const Person& p : s.people) {
        if (p.org != team || p.developmental) {
            continue;
        }
        if (p.status == PlayerStatus::Active || (includeDrafted && p.status == PlayerStatus::Drafted)) {
            ++n;
        }
    }
    return n;
}

bool IsInjured(const Person& p, Date d)
{
    return p.injury.Active(d);
}

bool IsRegistrable(const Person& p)
{
    return p.status == PlayerStatus::Active && !p.developmental && !p.registered && !p.il.active;
}

ValidationResult Validate(const Transaction& t, const RosterView& v)
{
    if (t.player.IsValid() && t.player.value >= v.state.people.size()) {
        return Fail(v, "status.player", "선수 없음");
    }
    const Person* pp = t.player.IsValid() ? &v.state.people[t.player.value] : nullptr;
    const domain::Player* pl = t.player.IsValid() ? &v.pack.players[t.player.value] : nullptr;
    const rules::RosterRules& R = v.rules.roster;
    switch (t.type) {
    case TxnType::Register: {
        if (!IsTopTeam(v.pack, t.team)) {
            return Fail(v, "status.team", "1군 구단이 아님");
        }
        if (pp->status != PlayerStatus::Active || pp->org != t.team) {
            return Fail(v, "status.org", "구단 소속 선수가 아님");
        }
        if (pp->registered) {
            return Fail(v, "status.registered", "이미 1군 등록");
        }
        if (pp->developmental) {
            return Fail(v, "roster.developmentalConvertMmdd", "육성선수는 정식 전환 전 1군 등록 불가");
        }
        if (pp->il.active) {
            return Fail(v, "roster.ilShortDays", "부상자 명단 선수는 해제로 복귀");
        }
        if (IsInjured(*pp, v.date)) {
            return Fail(v, "status.injured", "부상 중");
        }
        if (pp->lastDeregistered.Days() != 0 && v.date - pp->lastDeregistered < R.reregisterDays) {
            return Fail(v, "roster.reregisterDays",
                        "말소 후 " + std::to_string(R.reregisterDays) + "일 재등록 제한 (" +
                            pp->lastDeregistered.ToString() + " 말소)");
        }
        return CheckRegistrationLimits(v, t, *pl);
    }
    case TxnType::IlActivate: {
        if (!pp->il.active || pp->org != t.team) {
            return Fail(v, "status.il", "부상자 명단 선수가 아님");
        }
        if (v.date < pp->il.earliestReturn) {
            const std::string_view key = pp->il.days >= R.ilLongDays  ? "roster.ilLongDays"
                                         : pp->il.days >= R.ilMidDays ? "roster.ilMidDays"
                                                                      : "roster.ilShortDays";
            return Fail(v, key, "부상자 명단 최소 기간 미달 (" + pp->il.earliestReturn.ToString() + " 부터)");
        }
        if (IsInjured(*pp, v.date)) {
            return Fail(v, "status.injured", "부상 중");
        }
        return CheckRegistrationLimits(v, t, *pl);
    }
    case TxnType::Deregister:
        if (pp->org != t.team || (!pp->registered && !pp->il.active)) {
            return Fail(v, "status.registered", "1군 등록·부상자 명단 선수가 아님");
        }
        return Pass();
    case TxnType::IlPlace:
        if (!pp->registered || pp->org != t.team) {
            return Fail(v, "status.registered", "1군 등록 선수만 부상자 명단에 오를 수 있음");
        }
        if (!IsInjured(*pp, v.date)) {
            return Fail(v, "status.injured", "부상이 없는 선수");
        }
        if (t.value != R.ilShortDays && t.value != R.ilMidDays && t.value != R.ilLongDays) {
            return Fail(v, "roster.ilShortDays", "부상자 명단 기간은 " + std::to_string(R.ilShortDays) + "/" +
                                                     std::to_string(R.ilMidDays) + "/" +
                                                     std::to_string(R.ilLongDays) + "일");
        }
        return Pass();
    case TxnType::IlExtend:
        if (!pp->il.active) {
            return Fail(v, "status.il", "부상자 명단 선수가 아님");
        }
        if (pp->il.extensions >= R.ilExtensions) {
            return Fail(v, "roster.ilExtensions", "부상자 명단 연장 횟수 초과");
        }
        return Pass();
    case TxnType::DevelopmentalConvert:
        if (!pp->developmental || pp->status != PlayerStatus::Active || pp->org != t.team) {
            return Fail(v, "status.developmental", "소속 육성선수가 아님");
        }
        if (v.date < Date::FromMmdd(v.date.Year(), R.developmentalConvertMmdd)) {
            return Fail(v, "roster.developmentalConvertMmdd", "육성선수 정식 전환 가능일 이전");
        }
        if (ContractedCount(v.state, t.team, false) + 1 > R.contractedMax) {
            return Fail(v, "roster.contractedMax", "소속선수 정원 초과");
        }
        return Pass();
    case TxnType::Sign:
        if (pp->status != PlayerStatus::FreeAgent && pp->status != PlayerStatus::Drafted) {
            return Fail(v, "status.freeAgent", "계약 가능한 선수가 아님");
        }
        if (IsTopTeam(v.pack, t.team) && ContractedCount(v.state, t.team, true) + 1 > R.contractedMax) {
            return Fail(v, "roster.contractedMax", "소속선수 정원 초과");
        }
        return Pass();
    case TxnType::Draft:
    case TxnType::SignDevelopmental:
        if (!IsTopTeam(v.pack, t.team)) {
            return Fail(v, "status.team", "1군 구단이 아님");
        }
        if (pp->status != PlayerStatus::Drafted) {
            return Fail(v, "status.drafted", "지명 대상 선수가 아님");
        }
        if (t.type == TxnType::Draft && (t.value < 1 || t.value > v.rules.draft.rounds * 64)) {
            return Fail(v, "draft.rounds", "지명 순번 오류");
        }
        return Pass();
    case TxnType::Join:
        if (pp->status != PlayerStatus::Drafted) {
            return Fail(v, "status.drafted", "입단 대기 선수가 아님");
        }
        return Pass();
    case TxnType::Release:
        if ((pp->status != PlayerStatus::Active && pp->status != PlayerStatus::Drafted) || pp->org != t.team) {
            return Fail(v, "status.org", "구단 소속 선수가 아님");
        }
        return Pass();
    case TxnType::SecondDraft:
        if (pp->status != PlayerStatus::Active || pp->org != t.team2 || t.team == t.team2) {
            return Fail(v, "status.org", "지명 대상 구단 소속 선수가 아님");
        }
        if (pp->developmental || pl->origin != domain::Origin::Domestic) {
            return Fail(v, "draft.secondDraftExcludeYears", "2차 드래프트 지명 대상이 아님");
        }
        if (pl->entryYear > 0 && v.date.Year() - pl->entryYear + 1 <= v.rules.draft.secondDraftExcludeYears) {
            return Fail(v, "draft.secondDraftExcludeYears",
                        "입단 " + std::to_string(v.rules.draft.secondDraftExcludeYears) + "년차 이하 지명 제외");
        }
        if (ContractedCount(v.state, t.team, true) + 1 > R.contractedMax) {
            return Fail(v, "roster.contractedMax", "소속선수 정원 초과");
        }
        return Pass();
    case TxnType::SangmuApply: {
        if (pp->military != data::MilitaryStatus::Pending || pl->origin != domain::Origin::Domestic) {
            return Fail(v, "status.military", "미필 국내 선수가 아님");
        }
        const int age = AgeOn(*pl, v.date);
        if (age < v.rules.military.sangmuMinAge) {
            return Fail(v, "military.sangmuMinAge", "상무 지원 나이 미달 (만 " + std::to_string(age) + "세)");
        }
        if (age > v.rules.military.sangmuMaxAge) {
            return Fail(v, "military.sangmuMaxAge", "상무 지원 나이 초과 (만 " + std::to_string(age) + "세)");
        }
        return Pass();
    }
    case TxnType::SangmuAccept:
        if (!pp->sangmuApplied || pp->military != data::MilitaryStatus::Pending) {
            return Fail(v, "status.military", "상무 지원자가 아님");
        }
        return Pass();
    case TxnType::Enlist:
        if (pp->military != data::MilitaryStatus::Pending ||
            (pp->status != PlayerStatus::Active && pp->status != PlayerStatus::FreeAgent)) {
            return Fail(v, "status.military", "입대 대상이 아님");
        }
        if (t.value == 1 && !pp->sangmuAccepted) {
            return Fail(v, "military.sangmuSlotsPerYear", "상무 합격자가 아님");
        }
        return Pass();
    case TxnType::Discharge:
        if (pp->status != PlayerStatus::Military) {
            return Fail(v, "status.military", "복무 중이 아님");
        }
        return Pass();
    case TxnType::Retire:
        if (pp->status == PlayerStatus::Retired || pp->status == PlayerStatus::Military) {
            return Fail(v, "status.retire", "은퇴할 수 없는 상태");
        }
        return Pass();
    case TxnType::RetireNumber: {
        const auto it = v.state.retiredNumbers.find(t.team.value);
        if (t.value <= 0 || (it != v.state.retiredNumbers.end() &&
                             std::find(it->second.begin(), it->second.end(), t.value) != it->second.end())) {
            return Fail(v, "status.numberRetired", "이미 영구결번이거나 번호 없음");
        }
        return Pass();
    }
    case TxnType::HallOfFame:
        if (pp->status != PlayerStatus::Retired || pp->hallOfFame) {
            return Fail(v, "status.hallOfFame", "명예의 전당 대상이 아님");
        }
        return Pass();
    case TxnType::PositionChange:
    case TxnType::RoleChange:
        if (pp->status != PlayerStatus::Active) {
            return Fail(v, "status.org", "현역 선수가 아님");
        }
        return Pass();
    case TxnType::SalaryContract:
    case TxnType::Arbitration:
    case TxnType::ContractExtend:
        if ((pp->status != PlayerStatus::Active && pp->status != PlayerStatus::Military) || pp->org != t.team) {
            return Fail(v, "status.org", "구단 소속 선수가 아님");
        }
        if (pl->origin == domain::Origin::Domestic && t.type != TxnType::ContractExtend &&
            t.value < v.rules.economy.minSalary) {
            return Fail(v, "economy.minSalary", "최저 연봉 미만 (" + std::to_string(t.value) + "만 원)");
        }
        return Pass();
    case TxnType::FaFile:
        if (pp->status != PlayerStatus::Active || pp->org != t.team || pl->origin != domain::Origin::Domestic) {
            return Fail(v, "status.org", "FA 신청 대상이 아님");
        }
        return Pass();
    case TxnType::FaSign:
        if (pp->status != PlayerStatus::FreeAgent || !pp->econ.faFiled) {
            return Fail(v, "status.freeAgent", "FA 신청 선수가 아님");
        }
        if (!IsTopTeam(v.pack, t.team)) {
            return Fail(v, "status.team", "1군 구단이 아님");
        }
        if (ContractedCount(v.state, t.team, true) + 1 > R.contractedMax) {
            return Fail(v, "roster.contractedMax", "소속선수 정원 초과");
        }
        if (t.team != t.team2 && t.team.value < v.state.finance.size() &&
            v.state.finance[t.team.value].faSignedThisWinter >= v.rules.economy.faIntakeMax) {
            return Fail(v, "economy.faIntakeMax", "외부 FA 영입 한도 초과");
        }
        return Pass();
    case TxnType::FaCompensation:
    case TxnType::Trade:
        if (pp->status != PlayerStatus::Active || pp->org != t.team2 || t.team == t.team2 || !IsTopTeam(v.pack, t.team)) {
            return Fail(v, "status.org", "이적 대상 구단 소속 선수가 아님");
        }
        if (t.type == TxnType::Trade && pl->origin != domain::Origin::Domestic) {
            return Fail(v, "roster.foreignMax", "외국인 선수 트레이드 미지원 (가정)");
        }
        if (t.type == TxnType::Trade) {
            const int mmdd = v.date.Month() * 100 + v.date.ToYmd().day;
            if (mmdd > v.rules.economy.tradeDeadlineMmdd && mmdd < 1101) {
                return Fail(v, "economy.tradeDeadlineMmdd", "트레이드 마감 이후");
            }
        }
        return Pass(); // 소속 정원은 패키지 단위로 실행 전에 확인 (TryTrade)
    case TxnType::Posting:
        if (pp->status != PlayerStatus::Active || pp->org != t.team2 || pl->origin != domain::Origin::Domestic) {
            return Fail(v, "status.org", "해외 진출 대상이 아님");
        }
        return Pass();
    case TxnType::OverseasReturn:
        if (pp->status != PlayerStatus::Overseas) {
            return Fail(v, "status.overseas", "해외 진출 선수가 아님");
        }
        if (t.team.IsValid() && ContractedCount(v.state, t.team, true) + 1 > R.contractedMax) {
            return Fail(v, "roster.contractedMax", "소속선수 정원 초과");
        }
        return Pass();
    case TxnType::StaffHire:
    case TxnType::StaffFire:
    case TxnType::DutyUnmet:
    case TxnType::LeagueChange: // 상태 변경은 Universe 가 직접 (기록용 거래)
    case TxnType::EditorChange:
    case TxnType::UserCommand:
    case TxnType::Count:
        return Pass();
    }
    return Pass();
}

std::vector<std::string> CheckRosterRules(const RosterView& v)
{
    std::vector<std::string> out;
    const rules::RosterRules& R = v.rules.roster;
    // 날짜 경계(확대 엔트리 시작·더블헤더 다음 날 오전) 때문에 전날·오늘 한도 중 큰 값 기준
    const auto limToday = ComputeEntryLimits(R, v.date, false);
    const auto limPrev = ComputeEntryLimits(R, v.date.AddDays(-1), false);
    const int baseLimit = std::max(limToday.active, limPrev.active);
    std::map<std::uint32_t, int> registered;
    std::map<std::uint32_t, int> special;
    std::map<std::uint32_t, std::set<int>> numbers;
    for (std::size_t i = 0; i < v.state.people.size(); ++i) {
        const Person& p = v.state.people[i];
        const domain::Player& pl = v.pack.players[i];
        if (p.registered) {
            if (p.status != PlayerStatus::Active || !IsTopTeam(v.pack, p.org)) {
                out.push_back("1군 등록 선수 상태 오류: " + pl.nameKo);
                continue;
            }
            if (p.developmental) {
                out.push_back("[roster.developmentalConvertMmdd] 육성선수 1군 등록: " + pl.nameKo);
            }
            if (p.il.active) {
                out.push_back("부상자 명단과 1군 등록 동시: " + pl.nameKo);
            }
            const bool isSpecial = p.specialEntry.Days() != 0 && v.date - p.specialEntry <= 1;
            ++(isSpecial ? special : registered)[p.org.value];
        }
        if ((p.status == PlayerStatus::Active || p.status == PlayerStatus::Drafted) && p.org.IsValid() &&
            p.uniform > 0) {
            if (!numbers[p.org.value].insert(p.uniform).second) {
                out.push_back("등번호 중복: " + v.pack.teams[p.org.value].shortName + " " + domain::UniformText(p.uniform));
            }
            const auto it = v.state.retiredNumbers.find(p.org.value);
            if (it != v.state.retiredNumbers.end() &&
                std::find(it->second.begin(), it->second.end(), p.uniform) != it->second.end()) {
                out.push_back("영구결번 사용: " + pl.nameKo + " " + domain::UniformText(p.uniform));
            }
        }
        if (p.status == PlayerStatus::Military && p.registered) {
            out.push_back("복무 중 선수 1군 등록: " + pl.nameKo);
        }
    }
    for (TeamId t : v.pack.TopTeams()) {
        const std::string& name = v.pack.teams[t.value].shortName;
        if (registered[t.value] > baseLimit) {
            out.push_back("[roster.activeMax] " + name + " 1군 등록 " + std::to_string(registered[t.value]) + "명");
        }
        if (special[t.value] > R.doubleheaderExtra) {
            out.push_back("[roster.doubleheaderExtra] " + name + " 특별 엔트리 " + std::to_string(special[t.value]));
        }
        const ForeignCount fc = CountForeign(v, t);
        if (fc.foreign > R.foreignMax) {
            out.push_back("[roster.foreignMax] " + name);
        }
        if (fc.asia > R.asiaQuotaMax) {
            out.push_back("[roster.asiaQuotaMax] " + name);
        }
        if (fc.foreignPitchers > R.foreignSamePositionMax || fc.foreignFielders > R.foreignSamePositionMax) {
            out.push_back("[roster.foreignSamePositionMax] " + name);
        }
        const int contracted = ContractedCount(v.state, t, false);
        if (contracted > R.contractedMax) {
            out.push_back("[roster.contractedMax] " + name + " 소속 " + std::to_string(contracted) + "명");
        }
    }
    return out;
}

} // namespace kbu::universe
