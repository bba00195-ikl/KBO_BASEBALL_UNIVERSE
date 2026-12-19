#include "kbu/detmath/detmath.hpp"
#include "kbu/universe/universe.hpp"

#include <algorithm>
#include <cmath>
#include <map>

// 계약·연봉·중재·샐러리캡·재정 (15 §11.1, §11.2 샐러리캡, §11.5, 5단계 M3).
namespace kbu::universe {

using calendar::Date;
namespace dm = kbu::detmath;

namespace {

bool Top(const data::LoadedPack& pack, TeamId t)
{
    return t.IsValid() && t.value < pack.teams.size() && pack.teams[t.value].level == domain::TeamLevel::First;
}

Money RoundMoney(double v) // 100만 원 단위
{
    return static_cast<Money>(std::floor(v / 100.0 + 0.5)) * 100;
}

int MmddOf(Date d)
{
    const auto ymd = d.ToYmd();
    return ymd.month * 100 + ymd.day;
}

bool IsForeign(const domain::Player& pl)
{
    return pl.origin != domain::Origin::Domestic;
}

} // namespace

// ---------- 조회 ----------

Money Universe::Scaled(double amount, int year) const
{
    const int base = TopRulesFor(year).economy.baseYear;
    const int n = std::max(0, year - base);
    return RoundMoney(amount * dm::Pow(1.0 + econ.inflationPct / 100.0, n));
}

Money Universe::MinSalary(int year) const
{
    return Scaled(TopRulesFor(year).economy.minSalary, year);
}

Money Universe::CapUpper(int year) const
{
    return Scaled(TopRulesFor(year).economy.capUpper, year);
}

Money Universe::CapLower(int year) const
{
    return Scaled(TopRulesFor(year).economy.capLower, year);
}

const TeamFinance* Universe::Finance(TeamId team) const
{
    if (!team.IsValid() || team.value >= state.finance.size() || !Top(pack, team)) {
        return nullptr;
    }
    return &state.finance[team.value];
}

int Universe::FaSeasons(PlayerId id) const
{
    const int per = std::max(1, TopRules().roster.serviceDaysPerSeason);
    const Person& p = state.people[id.value];
    return (p.serviceDays - p.econ.serviceAtLastFa) / per;
}

int Universe::FaRequiredSeasons(PlayerId id) const
{
    const rules::EconomyRules& E = TopRules().economy;
    const Person& p = state.people[id.value];
    if (p.econ.faCount > 0) {
        return E.reFaSeasons;
    }
    return pack.players[id.value].entryPath == domain::EntryPath::College ? E.faSeasonsCollege : E.faSeasonsHighSchool;
}

bool Universe::FaEligible(PlayerId id) const
{
    const Person& p = state.people[id.value];
    const domain::Player& pl = pack.players[id.value];
    if (IsForeign(pl) || p.developmental || p.status != PlayerStatus::Active || !Top(pack, p.org)) {
        return false;
    }
    // 비FA 다년 계약 기간 중 행사 불가 (마지막 해 종료 후 가능)
    if (p.econ.contract.type == ContractType::MultiYear && p.econ.contract.endYear > state.year) {
        return false;
    }
    if (p.econ.contract.type == ContractType::FreeAgent && p.econ.contract.endYear > state.year) {
        return false;
    }
    return FaSeasons(id) >= FaRequiredSeasons(id);
}

double Universe::ProjectedWar(PlayerId id, int year) const
{
    // 최근 3시즌 1군 WAR 가중 평균(5/4/3) + 능력 기반 추정으로 회귀
    const Person& p = state.people[id.value];
    double num = 0.0;
    double den = 0.0;
    double pa = 0.0;
    for (const SeasonSummary& s : p.history) {
        if (s.level != 0 || s.year < year - 3 || s.year >= year) {
            continue;
        }
        const double w = s.year == year - 1 ? 5.0 : (s.year == year - 2 ? 4.0 : 3.0);
        num += w * s.war;
        den += w;
        pa += s.pa + s.outs * 1.4;
    }
    const double fromOvr = std::max(-0.5, (Overall(id) - 52.0) * 0.18); // OVR 85 ≈ 6, 75 ≈ 4, 65 ≈ 2.3 WAR
    if (den <= 0.0) {
        return fromOvr;
    }
    const double recent = num / den;
    const double rel = std::clamp(pa / 1200.0, 0.0, 0.7); // 관찰량이 많을수록 기록 비중
    double war = rel * recent + (1.0 - rel) * fromOvr;
    const int age = Age(id, year);
    if (age > 33) {
        war -= 0.2 * (age - 33); // 노화 기대치
    }
    return war;
}

Money Universe::FairSalary(PlayerId id, int year) const
{
    const Person& p = state.people[id.value];
    const Money minS = MinSalary(year);
    const double war = ProjectedWar(id, year);
    const int seasons = FaSeasons(id) + (p.econ.faCount > 0 ? 8 : 0);
    double target = static_cast<double>(minS) +
                    econ.salaryWarValue * std::max(0.0, war) * (1.0 + econ.salaryServiceCoef * seasons);
    target = std::max(target, static_cast<double>(minS));
    const Money prev = p.econ.contract.SalaryFor(year - 1) > 0 ? p.econ.contract.SalaryFor(year - 1) : p.econ.salaryHistory[0];
    if (prev > 0) {
        const double moved = static_cast<double>(prev) * (1.0 + econ.salaryBaseRaise) +
                             0.6 * (target - static_cast<double>(prev) * (1.0 + econ.salaryBaseRaise));
        const double lo = static_cast<double>(prev) * (1.0 - econ.salaryCutCap);
        const double hi = static_cast<double>(prev) * econ.salaryRaiseCap;
        target = std::clamp(moved, lo, hi);
    }
    return std::max(minS, RoundMoney(target));
}

Money Universe::FaAnnualValue(PlayerId id, int year) const
{
    const int age = Age(id, year);
    double war = ProjectedWar(id, year);
    double ageFactor = 1.0;
    if (age > 32) {
        ageFactor = std::max(0.4, 1.0 - econ.faAgeDecline * (age - 32));
    }
    const double v = static_cast<double>(MinSalary(year)) + econ.faMarketWarValue * std::max(0.0, war) * ageFactor;
    return std::max(MinSalary(year), RoundMoney(v));
}

Money Universe::Payroll(TeamId team, int year) const
{
    Money total = 0;
    for (const Person& p : state.people) {
        if (p.econ.contract.team == team && p.econ.contract.Active(year) &&
            (p.status == PlayerStatus::Active || p.status == PlayerStatus::Drafted)) {
            total += p.econ.contract.SalaryFor(year);
        }
    }
    return total;
}

// 샐러리캡 산정액 (10 §8): 외국인·신인 제외 상위 N명, 연봉 + 옵션 실지급(직전 지급분 근사) + FA 계약금 연평균,
// 프랜차이즈 선수 1명 반영 비율 적용. 비FA 다년 계약은 연평균.
Money Universe::CapPayroll(TeamId team, int year) const
{
    const rules::EconomyRules& E = TopRules().economy;
    std::vector<std::pair<Money, PlayerId>> rows;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        const domain::Player& pl = pack.players[i];
        if (p.org != team || p.status != PlayerStatus::Active || IsForeign(pl) || p.developmental) {
            continue;
        }
        const Contract& c = p.econ.contract;
        if (!c.Active(year) || c.type == ContractType::Rookie) {
            continue;
        }
        double amount = static_cast<double>(c.SalaryFor(year));
        if (c.type == ContractType::MultiYear || c.type == ContractType::FreeAgent) {
            Money sum = 0;
            for (Money s : c.salary) {
                sum += s;
            }
            amount = static_cast<double>(sum) / std::max(1, c.Years());
        }
        if (c.bonusTotal > 0) {
            amount += static_cast<double>(c.bonusTotal) / std::max(1, c.Years());
        }
        amount += static_cast<double>(c.optionMax) * 0.5; // 옵션 실지급 기대치 (가정)
        rows.emplace_back(RoundMoney(amount), PlayerId(static_cast<std::uint32_t>(i)));
    }
    std::stable_sort(rows.begin(), rows.end(),
                     [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
    if (rows.size() > static_cast<std::size_t>(E.capListSize)) {
        rows.resize(static_cast<std::size_t>(E.capListSize));
    }
    Money total = 0;
    bool franchiseUsed = false;
    for (const auto& [amount, id] : rows) {
        const Person& p = state.people[id.value];
        const bool franchise = !franchiseUsed && p.draftTeam == team &&
                               p.serviceDays / std::max(1, TopRules().roster.serviceDaysPerSeason) >= E.capFranchiseSeasons;
        if (franchise) {
            franchiseUsed = true;
            total += RoundMoney(static_cast<double>(amount) * E.capFranchiseShare);
        } else {
            total += amount;
        }
    }
    return total;
}

// ---------- 계약 ----------

void Universe::SetContract(PlayerId id, Contract c)
{
    Person& p = state.people[id.value];
    p.econ.contract = std::move(c);
}

// 초기 계약 (유니버스 생성·이전 저장 파일). 실제 연봉 자료가 없어 능력·연차 기반으로 만든다 (가정, 15 §21).
void Universe::InitialContract(PlayerId id, int year)
{
    Person& p = state.people[id.value];
    const domain::Player& pl = pack.players[id.value];
    if (!p.org.IsValid() || (p.status != PlayerStatus::Active && p.status != PlayerStatus::Military &&
                             p.status != PlayerStatus::Drafted)) {
        return;
    }
    random::Rng rng = RngFor("contract-init", Date::FromYmd(year, 1, 1), id.value);
    const Money minS = MinSalary(year);
    Contract c;
    c.startYear = year;
    c.endYear = year;
    c.signedYear = year - 1;
    c.team = p.org;
    const int ovr = Overall(id);
    const double base = static_cast<double>(minS) +
                        econ.initialValueCoef * dm::Pow(std::max(0.0, ovr - econ.initialValueMid), econ.initialValueExp);
    if (IsForeign(pl)) {
        c.type = ContractType::Foreign;
        const bool asia = pl.origin == domain::Origin::AsiaQuota;
        const rules::EconomyRules& E = TopRules().economy;
        const int cap = asia ? E.asiaMaxUsd : E.foreignNewMaxUsd + E.foreignResignExtraUsd * 3;
        c.usdSalary = std::clamp(static_cast<int>(std::floor(30.0 + econ.foreignUsdPerValue * std::max(0, ovr - 60) + 0.5)),
                                 std::min(cap, asia ? 10 : 30), cap);
        c.salary = {RoundMoney(c.usdSalary * econ.usdKrw / 1.0)};
        p.econ.foreignYears = 1 + static_cast<int>(rng.NextBelow(3));
    } else if (p.developmental) {
        c.type = ContractType::Developmental;
        c.salary = {minS};
    } else if (pl.entryYear >= year) {
        c.type = ContractType::Rookie;
        c.salary = {minS};
    } else {
        const int seasons = p.serviceDays / std::max(1, TopRules().roster.serviceDaysPerSeason);
        const int need = pl.entryPath == domain::EntryPath::College ? TopRules().economy.faSeasonsCollege
                                                                     : TopRules().economy.faSeasonsHighSchool;
        double factor = 1.0;
        if (seasons < need) {
            factor = std::clamp(0.3 + 0.1 * seasons, 0.3, 1.0); // FA 이전 선수는 고과 연봉 (낮게)
        }
        const Money s = std::max(minS, RoundMoney(base * factor));
        if (seasons >= need && ovr >= 65 && rng.Bernoulli(econ.multiYearChance)) {
            // FA 계약 중인 베테랑: 남은 기간 1~3년
            c.type = ContractType::FreeAgent;
            const int left = 1 + static_cast<int>(rng.NextBelow(3));
            c.endYear = year + left - 1;
            c.signedYear = year - static_cast<int>(rng.NextBelow(3)) - 1;
            for (int y = 0; y < left; ++y) {
                c.salary.push_back(s);
            }
            c.bonusTotal = RoundMoney(static_cast<double>(s) * left * econ.faBonusShare);
            p.econ.faCount = 1;
            p.econ.serviceAtLastFa = std::max(0, p.serviceDays - (year - c.signedYear) * TopRules().roster.serviceDaysPerSeason);
        } else {
            c.type = ContractType::Reserve;
            c.salary = {s};
        }
    }
    const Money s0 = c.salary.front();
    p.econ.salaryHistory = {s0, RoundMoney(static_cast<double>(s0) * 0.9), RoundMoney(static_cast<double>(s0) * 0.8)};
    p.econ.contract = std::move(c);
}

void Universe::RookieContract(PlayerId id, TeamId team, int year, int round, bool developmental, Date today)
{
    Contract c;
    c.type = developmental ? ContractType::Developmental : ContractType::Rookie;
    c.startYear = year + 1;
    c.endYear = year + 1;
    c.signedYear = year;
    c.team = team;
    c.salary = {MinSalary(year + 1)};
    if (!developmental && round >= 1) {
        c.bonusTotal = std::max<Money>(0, Scaled(econ.rookieBonusRound1 * dm::Pow(1.0 - econ.rookieBonusDecay, round - 1), year));
        Book(team, LedgerCat::SigningBonus, -c.bonusTotal);
    }
    (void)today;
    SetContract(id, std::move(c));
}

// ---------- 재정 ----------

void Universe::Book(TeamId team, LedgerCat cat, Money amount)
{
    if (!Top(pack, team) || team.value >= state.finance.size() || amount == 0) {
        return;
    }
    TeamFinance& f = state.finance[team.value];
    f.balance += amount;
    f.current.sum[static_cast<std::size_t>(cat)] += amount;
}

void Universe::UpdateBudget(TeamId team, int year)
{
    TeamFinance& f = state.finance[team.value];
    // 예상 수입 = 지난 시즌 수입 (없으면 모기업 지원 + 스폰서 + 중계권 + 입장 추정)
    Money revenue = 0;
    if (!f.history.empty()) {
        const SeasonLedger& last = f.history.back();
        for (std::size_t c = 0; c < kLedgerCatCount; ++c) {
            if (last.sum[c] > 0) {
                revenue += last.sum[c];
            }
        }
    } else {
        const auto cap = pack.GetStadium(pack.GetTeam(team).homeStadium).capacity;
        revenue = f.parentSupport + RoundMoney(econ.sponsorBase + econ.sponsorPopCoef * (f.popularity - 50.0)) +
                  RoundMoney(econ.broadcastTotal / std::max<std::size_t>(1, pack.TopTeams().size())) +
                  RoundMoney(72.0 * cap * econ.attendanceBase * (econ.ticketPrice + econ.merchPerFan));
    }
    double share = econ.budgetRevenueShare;
    if (f.style == GmStyle::WinNow) {
        share *= 1.1;
    } else if (f.style == GmStyle::Rebuild) {
        share *= 0.9;
    }
    const Money floorBudget = RoundMoney(econ.budgetMin * static_cast<double>(std::max(CapLower(year), CapUpper(year) / 2)));
    f.budget = std::max(floorBudget, RoundMoney(static_cast<double>(revenue) * share));
}

void Universe::InitEconomy(int year)
{
    state.finance.assign(pack.teams.size(), TeamFinance{});
    for (TeamId t : pack.TopTeams()) {
        TeamFinance& f = state.finance[t.value];
        const std::string& sid = pack.teams[t.value].sourceId;
        f.popularity = econ.TeamValue(sid, "popularity", econ.popularityDefault);
        f.parentSupport = RoundMoney(econ.TeamValue(sid, "parentSupport", econ.parentSupportDefault));
        f.current.year = year;
        f.current.opening = 0;
    }
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        InitialContract(PlayerId(static_cast<std::uint32_t>(i)), year);
    }
    UpdateGmStyles(year);
    for (TeamId t : pack.TopTeams()) {
        UpdateBudget(t, year);
    }
    // 시작 연도 1월 1일 수입·지출 (진행이 1월 1일부터 시작하면 NewYearFinance 가 다시 하지 않도록 여기서)
    for (TeamId t : pack.TopTeams()) {
        TeamFinance& f = state.finance[t.value];
        Book(t, LedgerCat::ParentSupport, f.parentSupport);
        Book(t, LedgerCat::Sponsor, RoundMoney(econ.sponsorBase + econ.sponsorPopCoef * (f.popularity - 50.0)));
        Book(t, LedgerCat::Staff, -Scaled(econ.staffCostPerYear, year));
        Book(t, LedgerCat::Facility, -Scaled(econ.facilityPerYear, year));
        Book(t, LedgerCat::Scouting, -Scaled(econ.scoutingPerYear, year));
    }
}

void Universe::NewYearFinance(int year)
{
    for (TeamId t : pack.TopTeams()) {
        TeamFinance& f = state.finance[t.value];
        if (f.current.year == year) {
            continue; // 이미 처리 (생성 연도)
        }
        f.history.push_back(f.current);
        f.current = SeasonLedger{};
        f.current.year = year;
        f.current.opening = f.balance;
        f.faSignedThisWinter = 0;
        f.foreignChanges = 0;
        f.asiaChanges = 0;
        // 모기업 지원: 기본 + 적자 보전 (Q19)
        const std::string& sid = pack.teams[t.value].sourceId;
        const Money baseSupport = Scaled(econ.TeamValue(sid, "parentSupport", econ.parentSupportDefault), year);
        // 적자는 보전하고, 흑자가 쌓이면 지원을 줄인다 (모기업 지원 규모 = 손익 균형 근처, Q19 가정)
        f.parentSupport = std::max<Money>(0, baseSupport - RoundMoney(static_cast<double>(f.balance) * econ.deficitSupportCoef));
        Book(t, LedgerCat::ParentSupport, f.parentSupport);
        Book(t, LedgerCat::Sponsor,
             Scaled(econ.sponsorBase + econ.sponsorPopCoef * (f.popularity - 50.0), year));
        Book(t, LedgerCat::Staff, -Scaled(econ.staffCostPerYear, year));
        Book(t, LedgerCat::Facility, -Scaled(econ.facilityPerYear, year));
        Book(t, LedgerCat::Scouting, -Scaled(econ.scoutingPerYear, year));
        UpdateBudget(t, year);
    }
}

// 연봉 분할 지급 (2월부터 salaryPaymentMonths 개월, 05 §3 / 가정)
void Universe::PayMonthly(Date today)
{
    const int months = TopRules().economy.salaryPaymentMonths;
    const int m = today.Month();
    if (m < 2 || m >= 2 + months) {
        return;
    }
    const int year = today.Year();
    std::map<std::uint32_t, Money> due;
    for (const Person& p : state.people) {
        const Contract& c = p.econ.contract;
        if (!c.Active(year) || !Top(pack, c.team) || p.org != c.team) {
            continue;
        }
        if (p.status != PlayerStatus::Active) {
            continue; // 군 복무(군보류)·해외·무소속은 지급 없음
        }
        due[c.team.value] += c.SalaryFor(year) / months;
    }
    for (const auto& [team, amount] : due) {
        Book(TeamId(team), LedgerCat::Payroll, -amount);
    }
}

// 경기 관중·입장 수입 (04 §3 관중 모델)
void Universe::GameFinance(GameRecord& rec)
{
    if (rec.league != 0 || !Top(pack, rec.home)) {
        return;
    }
    TeamFinance& f = state.finance[rec.home.value];
    const domain::Stadium& st = pack.GetStadium(pack.GetTeam(rec.home).homeStadium);
    random::Rng rng = RngFor("attendance", rec.date, rec.id.value);
    double fill = 0.0;
    if (rec.type == league::GameType::Postseason) {
        fill = rng.Uniform(0.97, 1.0);
    } else {
        // 승률 (오늘 경기 전까지)
        int w = 0;
        int l = 0;
        for (auto gi = state.games.rbegin(); gi != state.games.rend() && gi->year == rec.year; ++gi) {
            const GameRecord& g = *gi;
            if (g.league != 0 || g.type == league::GameType::Postseason || g.tie) {
                continue;
            }
            const bool homeWon = g.homeRuns > g.awayRuns;
            if (g.home == rec.home) {
                (homeWon ? w : l) += 1;
            } else if (g.away == rec.home) {
                (homeWon ? l : w) += 1;
            }
        }
        const double pct = w + l > 0 ? static_cast<double>(w) / (w + l) : 0.5;
        const calendar::Weekday wd = rec.date.GetWeekday();
        const bool weekend = wd == calendar::Weekday::Sat || wd == calendar::Weekday::Sun;
        int stars = 0;
        for (const TeamId t : {rec.home, rec.away}) {
            for (PlayerId id : pack.GetTeam(t).roster) {
                stars += Overall(id) >= 85 ? 1 : 0;
            }
        }
        fill = econ.attendanceBase + econ.attendanceWinCoef * (pct - 0.5) + econ.attendancePopCoef * (f.popularity - 50.0) +
               (weekend ? econ.attendanceWeekendBonus : 0.0) + econ.attendanceStarCoef * stars + rng.Normal(0.0, 0.06);
        if (rec.innings < 9 && !rec.tie) {
            fill -= econ.attendanceRainPenalty; // 강우 콜드: 궂은 날씨
        }
        fill = std::clamp(fill, 0.15, 1.0);
    }
    rec.attendance = static_cast<int>(std::floor(st.capacity * fill + 0.5));
    f.current.attendance += rec.attendance;
    ++f.current.homeGames;
    const double price = Scaled(econ.ticketPrice * 1000.0, rec.year) / 1000.0;
    const Money gate = RoundMoney(rec.attendance * price);
    if (rec.type == league::GameType::Postseason) {
        Book(rec.home, LedgerCat::Postseason, RoundMoney(static_cast<double>(gate) * 1.5 * econ.postseasonGateShare));
    } else {
        Book(rec.home, LedgerCat::Tickets, gate);
        Book(rec.home, LedgerCat::Merchandise, RoundMoney(rec.attendance * econ.merchPerFan));
        Book(rec.home, LedgerCat::Stadium, -Scaled(econ.stadiumPerGame, rec.year));
    }
}

// 시즌 종료 정산: 옵션, 중계권 배분, 샐러리캡 제재, 인기도, 연봉 이력
void Universe::SeasonEndEconomy(int year)
{
    const rules::EconomyRules& E = TopRules().economy;
    const auto top = pack.TopTeams();
    // 옵션 지급
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        const Contract& c = p.econ.contract;
        if (!c.Active(year) || c.optionMax <= 0 || !Top(pack, c.team) || p.org != c.team) {
            continue;
        }
        double war = 0.0;
        for (const SeasonSummary& s : p.history) {
            if (s.year == year && s.level == 0) {
                war += s.war;
            }
        }
        if (war >= c.optionWar) {
            Book(c.team, LedgerCat::Options, -c.optionMax);
        }
    }
    // 중계권 (균등 + 성적 배분)
    const auto it = state.prevSeasonOrder.find(0);
    const Money total = Scaled(econ.broadcastTotal, year);
    const double n = static_cast<double>(top.size());
    double wSum = 0.0; // 승강제 하위 리그 구단은 균등 몫 비중이 낮다 (15 §7.5)
    for (TeamId t : top) {
        wSum += BroadcastWeight(t);
    }
    for (std::size_t k = 0; k < top.size(); ++k) {
        double share = (1.0 - econ.broadcastPerfShare) * BroadcastWeight(top[k]) / std::max(1e-9, wSum);
        if (it != state.prevSeasonOrder.end()) {
            const auto pos = std::find(it->second.begin(), it->second.end(), top[k]);
            const double rank = pos == it->second.end() ? n : static_cast<double>(pos - it->second.begin());
            share += econ.broadcastPerfShare * 2.0 * (n - rank) / (n * (n + 1.0));
        } else {
            share += econ.broadcastPerfShare / n;
        }
        Book(top[k], LedgerCat::Broadcast, RoundMoney(static_cast<double>(total) * share));
    }
    // 샐러리캡 (상한 초과 제재·하한 미달 납부)
    for (TeamId t : top) {
        TeamFinance& f = state.finance[t.value];
        const Money capPay = CapPayroll(t, year);
        f.current.capPayroll = capPay;
        f.current.capUpper = CapUpper(year);
        f.current.capLower = CapLower(year);
        if (capPay > f.current.capUpper) {
            ++f.capOverStreak;
            const int pct = f.capOverStreak >= 3 ? E.capPenalty3 : (f.capOverStreak == 2 ? E.capPenalty2 : E.capPenalty1);
            const Money fine = RoundMoney(static_cast<double>(capPay - f.current.capUpper) * pct / 100.0);
            Book(t, LedgerCat::BalanceTax, -fine);
            if (f.capOverStreak >= 3) {
                f.draftPenalty = E.capDraftPenalty;
            }
            notices.push_back("샐러리캡 초과: " + pack.teams[t.value].shortName + " " +
                              MoneyKo(capPay - f.current.capUpper) + " 초과, 제재금 " + MoneyKo(fine));
        } else {
            f.capOverStreak = 0;
            f.draftPenalty = 0;
        }
        if (f.current.capLower > 0 && capPay < f.current.capLower) {
            Book(t, LedgerCat::BalanceTax, -(f.current.capLower - capPay));
        }
    }
    // 인기도 (성적 반영, 기본값으로 회귀)
    if (it != state.prevSeasonOrder.end()) {
        for (std::size_t r = 0; r < it->second.size(); ++r) {
            const TeamId t = it->second[r];
            if (!Top(pack, t)) {
                continue;
            }
            TeamFinance& f = state.finance[t.value];
            const double base = econ.TeamValue(pack.teams[t.value].sourceId, "popularity", econ.popularityDefault);
            const double perf = (static_cast<double>(it->second.size()) - 1.0) / 2.0 - static_cast<double>(r);
            f.popularity += econ.popularityWinCoef * perf / static_cast<double>(it->second.size()) * 0.5;
            f.popularity += econ.popularityRevert * (base - f.popularity);
            f.popularity = std::clamp(f.popularity, 10.0, 100.0);
        }
    }
    // 연봉 이력 (FA 등급 산정)
    for (Person& p : state.people) {
        if (p.econ.contract.Active(year)) {
            p.econ.salaryHistory = {p.econ.contract.SalaryFor(year), p.econ.salaryHistory[0], p.econ.salaryHistory[1]};
        }
    }
    UpdateGmStyles(year + 1);
}

void Universe::UpdateGmStyles(int year)
{
    // 팀 전력 = 소속 상위 25명 OVR 평균, 나이 = 그 평균 나이
    std::vector<std::pair<double, TeamId>> strength;
    std::map<std::uint32_t, double> age;
    for (TeamId t : pack.TopTeams()) {
        std::vector<std::pair<int, PlayerId>> ovr;
        for (PlayerId id : OrgPlayers(t)) {
            if (state.people[id.value].status == PlayerStatus::Active) {
                ovr.emplace_back(Overall(id), id);
            }
        }
        std::sort(ovr.begin(), ovr.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
        double s = 0.0;
        double a = 0.0;
        const std::size_t n = std::min<std::size_t>(25, ovr.size());
        for (std::size_t k = 0; k < n; ++k) {
            s += ovr[k].first;
            a += Age(ovr[k].second, year);
        }
        strength.emplace_back(n > 0 ? s / n : 0.0, t);
        age[t.value] = n > 0 ? a / n : 28.0;
    }
    std::sort(strength.begin(), strength.end(), [](const auto& x, const auto& y) { return x.first > y.first || (x.first == y.first && x.second < y.second); });
    const std::size_t n = strength.size();
    for (std::size_t r = 0; r < n; ++r) {
        TeamFinance& f = state.finance[strength[r].second.value];
        if (r < 3) {
            f.style = GmStyle::WinNow;
        } else if (r + 3 >= n && age[strength[r].second.value] >= 28.0) {
            f.style = GmStyle::Rebuild;
        } else {
            f.style = GmStyle::Balanced;
        }
    }
}

// ---------- 연봉 협상·중재 (15 §11.1) ----------

void Universe::SalaryNegotiationStart(Date today)
{
    const int next = today.Year() + 1;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        Person& p = state.people[i];
        const PlayerId id(static_cast<std::uint32_t>(i));
        const domain::Player& pl = pack.players[i];
        if ((p.status != PlayerStatus::Active && p.status != PlayerStatus::Military) || !Top(pack, p.org) || IsForeign(pl)) {
            continue;
        }
        const Contract& c = p.econ.contract;
        if (c.Active(next)) {
            continue; // 다년 계약·신인 계약 중
        }
        const Money fair = FairSalary(id, next);
        random::Rng rng = RngFor("salary-talk", today, i);
        const double moraleAdj = (p.morale - 50) / 200.0;
        p.econ.demand = std::max(MinSalary(next), RoundMoney(static_cast<double>(fair) * (1.0 + econ.salaryDemandSpread * rng.Uniform(0.2, 1.2) - moraleAdj * 0.1)));
        p.econ.offer = std::max(MinSalary(next), RoundMoney(static_cast<double>(fair) * (1.0 - econ.salaryOfferSpread * rng.Uniform(0.2, 1.2))));
        if (!AiHandles(p.org, 1)) { // 사용자 구단 연봉 제시 (15 §12.4)
            for (const auto& [pid, m] : User(p.org)->offers) {
                if (pid == id) {
                    p.econ.offer = std::max(MinSalary(next), m);
                }
            }
        }
        if (p.econ.offer > p.econ.demand) {
            p.econ.offer = p.econ.demand;
        }
        p.econ.holdoutDays = 0;
        p.econ.arbitration = false;
        // 군 복무 중·육성 선수는 바로 최저 수준으로 계약 (보류)
        if (p.status == PlayerStatus::Military || p.developmental) {
            p.econ.demand = p.econ.offer = p.developmental ? MinSalary(next) : p.econ.offer;
        }
    }
    for (UserControl& u : state.users) {
        u.offers.clear(); // 이번 협상에 반영했으므로 다음 해로 넘기지 않는다
    }
}

void Universe::SalaryNegotiationDay(Date today)
{
    const rules::EconomyRules& E = TopRules().economy;
    const int mmdd = MmddOf(today);
    // 협상 연도: 12월이면 다음 해, 1월이면 올해
    const int target = today.Month() >= 12 ? today.Year() + 1 : today.Year();
    const bool deadline = mmdd == E.salaryDeadlineMmdd;
    const bool arbitrationDay = mmdd == E.arbitrationMmdd;
    const bool decisionDay = MmddOf(today.AddDays(-10)) == E.arbitrationMmdd;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        Person& p = state.people[i];
        if (p.econ.demand <= 0 || !Top(pack, p.org) ||
            (p.status != PlayerStatus::Active && p.status != PlayerStatus::Military)) {
            continue;
        }
        const PlayerId id(static_cast<std::uint32_t>(i));
        random::Rng rng = RngFor("salary-day", today, i);
        ++p.econ.holdoutDays;
        Money agreed = 0;
        TxnType type = TxnType::SalaryContract;
        if (p.econ.arbitration) {
            if (!decisionDay) {
                continue;
            }
            // 중재: 양측 금액 중 공정가에 가까운 쪽 (중간값 불가)
            const Money fair = FairSalary(id, target);
            const Money dDemand = p.econ.demand > fair ? p.econ.demand - fair : fair - p.econ.demand;
            const Money dOffer = p.econ.offer > fair ? p.econ.offer - fair : fair - p.econ.offer;
            agreed = dDemand < dOffer ? p.econ.demand : p.econ.offer;
            type = TxnType::Arbitration;
        } else {
            const double gap = static_cast<double>(p.econ.demand - p.econ.offer) / std::max<Money>(1, p.econ.offer);
            if (gap <= 0.02 || rng.Bernoulli(std::min(0.5, 1.0 / std::max(1.0, econ.salaryHoldoutDays)))) {
                agreed = RoundMoney(static_cast<double>(p.econ.demand + p.econ.offer) / 2.0);
            } else {
                // 양측 양보
                const double step = 1.0 / std::max(1.0, econ.salaryHoldoutDays);
                p.econ.demand = std::max(p.econ.offer, RoundMoney(static_cast<double>(p.econ.demand) - step * static_cast<double>(p.econ.demand - p.econ.offer) * 0.5));
                p.econ.offer = std::min(p.econ.demand, RoundMoney(static_cast<double>(p.econ.offer) + step * static_cast<double>(p.econ.demand - p.econ.offer) * 0.5));
                if (arbitrationDay && FaSeasons(id) >= E.arbitrationMinSeasons && rng.Bernoulli(econ.arbitrationChance)) {
                    p.econ.arbitration = true;
                    notices.push_back("연봉 조정 신청: " + pack.players[i].nameKo + " (요구 " +
                                      std::to_string(p.econ.demand) + "만 / 제시 " + std::to_string(p.econ.offer) + "만)");
                    continue;
                }
                if (!deadline) {
                    continue;
                }
                agreed = p.econ.offer; // 마감: 구단 제시액으로 계약 (보류권)
            }
        }
        Transaction t;
        t.date = today;
        t.type = type;
        t.player = id;
        t.team = p.org;
        t.value = static_cast<int>(agreed);
        t.note = std::to_string(target) + " 연봉 " + std::to_string(agreed) + "만 원";
        if (ApplyTransaction(std::move(t)).Ok()) {
            Contract c;
            c.type = p.developmental ? ContractType::Developmental : ContractType::Reserve;
            c.startYear = target;
            c.endYear = target;
            c.signedYear = today.Year();
            c.team = p.org;
            c.salary = {agreed};
            SetContract(id, std::move(c));
            p.econ.demand = 0;
            p.econ.offer = 0;
            p.econ.arbitration = false;
        }
    }
}

// 비FA 다년 계약: FA 1년 전 핵심 선수 (2024 신설, 계약금 없음)
void Universe::ContractExtensions(Date today)
{
    const int next = today.Year() + 1;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        Person& p = state.people[i];
        const PlayerId id(static_cast<std::uint32_t>(i));
        if (p.status != PlayerStatus::Active || !Top(pack, p.org) || IsForeign(pack.players[i]) || p.developmental ||
            p.econ.contract.type == ContractType::MultiYear || p.econ.contract.Active(next)) {
            continue;
        }
        if (FaSeasons(id) + 1 != FaRequiredSeasons(id) || Overall(id) < 70 || Age(id, next) > 31) {
            continue;
        }
        const TeamFinance& f = state.finance[p.org.value];
        random::Rng rng = RngFor("extension", today, i);
        if (!rng.Bernoulli(f.style == GmStyle::Rebuild ? 0.2 : 0.45)) {
            continue;
        }
        const int years = 4 + static_cast<int>(rng.NextBelow(2));
        const Money annual = RoundMoney(static_cast<double>(FaAnnualValue(id, next)) * 0.85);
        Contract c;
        c.type = ContractType::MultiYear;
        c.startYear = next;
        c.endYear = next + years - 1;
        c.signedYear = today.Year();
        c.team = p.org;
        c.salary.assign(static_cast<std::size_t>(years), annual);
        c.optionMax = RoundMoney(static_cast<double>(annual) * 0.1);
        c.optionWar = 3.0;
        Transaction t;
        t.date = today;
        t.type = TxnType::ContractExtend;
        t.player = id;
        t.team = p.org;
        t.value = static_cast<int>(std::min<Money>(c.Total(), 2000000000));
        t.note = "비FA 다년 " + std::to_string(years) + "년 " + MoneyKo(c.Total());
        if (ApplyTransaction(std::move(t)).Ok()) {
            notices.push_back("다년 계약: " + pack.teams[p.org.value].shortName + " " + pack.players[i].nameKo + " " +
                              std::to_string(years) + "년 " + MoneyKo(c.Total()));
            SetContract(id, std::move(c));
            p.econ.demand = 0;
            p.econ.offer = 0;
        }
    }
}

// ---------- 날짜 이벤트 ----------

void Universe::EconomyDaily(Date today)
{
    if (state.finance.empty()) {
        return;
    }
    const rules::EconomyRules& E = TopRules().economy;
    const int mmdd = MmddOf(today);
    if (mmdd == 101) {
        NewYearFinance(today.Year());
    }
    // 최저 연봉 보장: 물가 지수로 최저 연봉이 오르면 다년 계약의 그해 연봉도 최저로 올린다 (KBO 규약 최저 연봉, M5 50시즌 검증에서 발견)
    {
        const int year = today.Year();
        const Money minSal = MinSalary(year);
        for (std::size_t i = 0; i < state.people.size(); ++i) {
            Person& p = state.people[i];
            Contract& c = p.econ.contract;
            if (pack.players[i].origin != domain::Origin::Domestic || !c.Active(year) || c.salary.empty() ||
                c.SalaryFor(year) >= minSal) {
                continue;
            }
            const auto k = static_cast<std::size_t>(year - c.startYear);
            if (k >= c.salary.size()) {
                c.salary.resize(k + 1, c.salary.back());
            }
            c.salary[k] = minSal;
        }
    }
    if (today.ToYmd().day == 1) {
        PayMonthly(today);
    }
    if (mmdd == 1201) {
        ContractExtensions(today);
        SalaryNegotiationStart(today);
    }
    if (today.Month() == 12 || (today.Month() == 1 && mmdd <= E.salaryDeadlineMmdd)) {
        SalaryNegotiationDay(today);
    }
    // FA: 공시 → 시장 → 종료 (다음 해 faMarketEndMmdd)
    if (mmdd == E.faOpenMmdd) {
        OverseasDeparture(today);
        FaOpen(today);
    }
    const int end = static_cast<int>(econ.faMarketEndMmdd);
    if (mmdd > E.faOpenMmdd || mmdd < end) {
        FaMarketDay(today);
    }
    if (mmdd == end) {
        FaClose(today);
    }
    // 외국인
    if (mmdd == 1210) {
        ForeignOffseason(today);
        ForeignPoolRefresh(today);
    }
    ForeignMarketDay(today); // 사용자 제시 결정 (제시한 다음 날)
    if (mmdd >= 1215 || mmdd <= 220) {
        if (today.GetWeekday() == calendar::Weekday::Mon) {
            ForeignFill(today);
        }
    }
    if (mmdd == 220) {
        ForeignEmptySlotWarning();
    }
    ForeignInSeason(today);
    if (mmdd == 1202) {
        OverseasReturns(today);
    }
    // 트레이드: 시즌 중(개막 전 1개월 ~ 마감) + 오프시즌(12월 ~ 2월)
    const int open = TopRules().season.openingDayMmdd;
    const bool inSeason = mmdd >= std::max(101, open - 100) && mmdd <= E.tradeDeadlineMmdd;
    const bool offseason = mmdd >= 1201 || mmdd <= 228;
    if (inSeason || offseason) {
        TradeDay(today, offseason && !inSeason);
    }
}

} // namespace kbu::universe
