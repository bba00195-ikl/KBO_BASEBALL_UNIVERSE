#include "kbu/detmath/detmath.hpp"
#include "kbu/universe/universe.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <set>

// FA·보상, 트레이드·지명권, 스카우팅, 외국인 시장, 해외 진출 (15 §11.2~§11.4, Q13, Q16, 5단계 M3).
namespace kbu::universe {

using calendar::Date;
using domain::Position;
namespace dm = kbu::detmath;

namespace {

bool Top(const data::LoadedPack& pack, TeamId t)
{
    return t.IsValid() && t.value < pack.teams.size() && pack.teams[t.value].level == domain::TeamLevel::First;
}

Money RoundMoney(double v)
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

bool IsPitcherPl(const domain::Player& pl)
{
    return pl.role == domain::RegisteredRole::Pitcher;
}

// 포지션 그룹 (트레이드 필요 판단): 0 포수, 1 내야, 2 외야·지명, 3 선발, 4 불펜
int Group(const domain::Player& pl)
{
    if (IsPitcherPl(pl)) {
        return pl.Pit(domain::PitAttr::Sta) >= 50 ? 3 : 4;
    }
    switch (pl.primaryPosition) {
    case Position::Catcher: return 0;
    case Position::FirstBase:
    case Position::SecondBase:
    case Position::ThirdBase:
    case Position::Shortstop: return 1;
    default: return 2;
    }
}
constexpr int kGroupDepth[5] = {1, 4, 4, 5, 6};

// 다수 대 1 가치 체감: 큰 가치부터 1, d, d², ...
double PackageValue(std::vector<double> v, double discount)
{
    std::sort(v.begin(), v.end(), std::greater<>());
    double total = 0.0;
    double w = 1.0;
    for (double x : v) {
        total += x * w;
        w *= discount;
    }
    return total;
}

} // namespace

// ---------- 스카우팅 (Q13): 구단마다 다른 추정치. 결정론 (시드·구단·선수·연도) ----------

double Universe::ScoutedOverall(TeamId team, PlayerId id, int year) const
{
    const Person& p = state.people[id.value];
    const double truth = Overall(id);
    if (p.org == team && team.IsValid()) {
        return truth; // 자기 선수는 정확히 안다
    }
    double evaluation = 50.0;
    for (const Staff& s : state.staff) {
        if (s.team == team && s.role == StaffRole::Scout && !s.retired) {
            evaluation = s.evaluation;
        }
    }
    double observed = 0.0;
    for (const SeasonSummary& s : p.history) {
        observed += (s.level == 0 ? 1.0 : 0.5) * (s.pa + s.outs * 1.4);
    }
    if (!pack.players[id.value].market.Empty()) {
        observed += 2.0 * econ.scoutObservePa; // 외국인 시장 후보: 해외 기록을 두 시즌 지켜본 것으로 친다 (docs/30 §7.5, 가정)
    }
    double invest = 1.0;
    if (const TeamFinance* f = Finance(team); f != nullptr) {
        const double spent = static_cast<double>(-f->current.sum[static_cast<std::size_t>(LedgerCat::Scouting)]);
        const double base = static_cast<double>(Scaled(econ.scoutingPerYear, year));
        if (base > 0.0 && spent > 0.0) {
            invest = std::clamp(1.0 - econ.scoutInvestCoef * (spent / base - 1.0), 0.5, 1.5);
        }
    }
    const double sd = econ.scoutBaseSd * std::clamp(1.0 - econ.scoutEvalCoef * (evaluation - 50.0) / 50.0, 0.3, 1.7) * invest /
                      dm::Sqrt(1.0 + observed / std::max(1.0, econ.scoutObservePa));
    random::Rng rng = RngFor("scout", Date::FromYmd(year, 1, 1),
                             (static_cast<std::uint64_t>(team.IsValid() ? team.value + 1 : 0) << 32) | id.value);
    return truth + rng.Normal(0.0, sd);
}

double Universe::TradeValue(TeamId team, PlayerId id, int year) const
{
    const Person& p = state.people[id.value];
    const double est = ScoutedOverall(team, id, year);
    double v = dm::Pow(std::max(0.0, est - 45.0), 1.5) / 10.0;
    const int age = Age(id, year);
    if (age < 27) {
        // 젊은 선수: 잠재 여유분
        double head = 0.0;
        for (std::size_t k = 0; k < domain::kBatAttrCount; ++k) {
            head += p.potBat[k] - p.baseBat[k];
        }
        for (std::size_t k = 0; k < domain::kPitAttrCount; ++k) {
            head += p.potPit[k] - p.basePit[k];
        }
        v *= 1.0 + 0.04 * (27 - age) + head / 400.0;
    } else if (age > 31) {
        v *= std::max(0.3, 1.0 - 0.08 * (age - 31));
    }
    // 계약 부담: 연봉이 시장 가치보다 크면 감점
    const Money salary = p.econ.contract.SalaryFor(year);
    const Money fair = FaAnnualValue(id, year);
    if (salary > fair) {
        v -= static_cast<double>(salary - fair) / 50000.0 * std::max(1, p.econ.contract.endYear - year + 1);
    }
    return std::max(0.0, v);
}

TeamId Universe::PickOwner(int year, int round, TeamId original) const
{
    TeamId owner = original;
    for (const PickTrade& pt : state.pickTrades) {
        if (pt.year == year && pt.round == round && pt.original == original) {
            owner = pt.owner;
        }
    }
    return owner;
}

// ---------- FA (05 §3, 10 §8) ----------

FaGrade Universe::ComputeFaGrade(PlayerId id, int year) const
{
    const rules::EconomyRules& E = TopRules().economy;
    const Person& me = state.people[id.value];
    if (me.econ.faCount >= 2) {
        return FaGrade::C; // 3번째 이상
    }
    if (me.econ.faCount == 0 && Age(id, year + 1) >= E.faVeteranAge) {
        return FaGrade::C;
    }
    auto avg = [](const Person& p) {
        return static_cast<double>(p.econ.salaryHistory[0] + p.econ.salaryHistory[1] + p.econ.salaryHistory[2]) / 3.0;
    };
    const double mine = avg(me);
    int teamRank = 1;
    int leagueRank = 1;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (i == id.value || IsForeign(pack.players[i]) || p.status != PlayerStatus::Active || !Top(pack, p.org) ||
            p.econ.contract.type == ContractType::MultiYear) {
            continue;
        }
        const double a = avg(p);
        if (a > mine) {
            ++leagueRank;
            if (p.org == me.org) {
                ++teamRank;
            }
        }
    }
    FaGrade g = FaGrade::C;
    if (teamRank <= E.faGradeATeamRank && leagueRank <= E.faGradeALeagueRank) {
        g = FaGrade::A;
    } else if (teamRank <= E.faGradeBTeamRank && leagueRank <= E.faGradeBLeagueRank) {
        g = FaGrade::B;
    }
    if (me.econ.faCount == 1 && g == FaGrade::A) {
        g = FaGrade::B; // 2번째 FA 는 B
    }
    return g;
}

void Universe::FaOpen(Date today)
{
    const int year = today.Year();
    int filed = 0;
    std::vector<std::pair<PlayerId, FaGrade>> list;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const PlayerId id(static_cast<std::uint32_t>(i));
        if (!FaEligible(id)) {
            continue;
        }
        const Money market = FaAnnualValue(id, year + 1);
        const Money stay = FairSalary(id, year + 1);
        random::Rng rng = RngFor("fa-declare", today, i);
        const bool declare = static_cast<double>(market) >= static_cast<double>(stay) * econ.faDeclareMargin ||
                             (Age(id, year + 1) >= 33 && rng.Bernoulli(0.5)) || rng.Bernoulli(0.15);
        if (!declare) {
            continue;
        }
        list.emplace_back(id, ComputeFaGrade(id, year));
    }
    for (const auto& [id, grade] : list) {
        Person& p = state.people[id.value];
        Transaction t;
        t.date = today;
        t.type = TxnType::FaFile;
        t.player = id;
        t.team = p.org;
        t.value = static_cast<int>(grade);
        t.note = std::string("FA 신청 (") + std::string(FaGradeKo(grade)) + "등급)";
        if (ApplyTransaction(std::move(t)).Ok()) {
            p.econ.faGrade = grade;
            ++filed;
        }
    }
    for (TeamId t : pack.TopTeams()) {
        state.finance[t.value].faSignedThisWinter = 0;
    }
    notices.push_back(std::to_string(year) + " FA 승인 공시: " + std::to_string(filed) + "명");
}

void Universe::FaMarketDay(Date today)
{
    const rules::EconomyRules& E = TopRules().economy;
    const int season = today.Month() >= 7 ? today.Year() + 1 : today.Year();
    const int maxContracted = TopRules().roster.contractedMax;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        Person& p = state.people[i];
        if (p.status != PlayerStatus::FreeAgent || !p.econ.faFiled) {
            continue;
        }
        const PlayerId id(static_cast<std::uint32_t>(i));
        ++p.econ.faDays;
        random::Rng rng = RngFor("fa-day", today, i);
        if (!rng.Bernoulli(1.0 / std::max(1.0, econ.faAcceptDays))) {
            continue; // 오늘은 결정하지 않음
        }
        const domain::Player& pl = pack.players[i];
        const Money annualBase = FaAnnualValue(id, season);
        const int age = Age(id, season);
        // 시장이 길어질수록 눈높이를 낮춘다
        const double patience = std::max(0.6, 1.0 - 0.01 * std::max(0, p.econ.faDays - 20));
        struct Offer
        {
            TeamId team;
            Money annual = 0;
            int years = 0;
            double utility = 0.0;
        };
        std::vector<Offer> offers;
        for (TeamId t : pack.TopTeams()) {
            const TeamFinance& f = state.finance[t.value];
            const bool home = t == p.econ.faFrom;
            if (!home && f.faSignedThisWinter >= E.faIntakeMax) {
                continue;
            }
            if (ContractedCount(state, t, true) + 1 > maxContracted) {
                continue;
            }
            if (!AiHandles(t, 1)) { // 사용자 구단: 제시한 FA 계약만 (예산 엄격 적용)
                for (const UserFaOffer& fo : User(t)->faOffers) {
                    if (fo.player == id && Payroll(t, season) + fo.annual <= f.budget) {
                        Offer o{t, fo.annual, fo.years, 0.0};
                        o.utility = static_cast<double>(fo.annual) * fo.years * (home ? 1.0 + econ.faHomeDiscount : 1.0);
                        offers.push_back(o);
                    }
                }
                continue;
            }
            random::Rng r = RngFor("fa-offer", today, (static_cast<std::uint64_t>(t.value) << 32) | i);
            if (!home && !r.Bernoulli(econ.faOfferChance * (f.style == GmStyle::WinNow ? 1.5 : (f.style == GmStyle::Rebuild ? 0.5 : 1.0)))) {
                continue;
            }
            // 구단 평가 (스카우팅 추정치 기준)
            const double est = ScoutedOverall(t, id, season);
            const double ratio = std::clamp(dm::Pow(std::max(1.0, est - 40.0) / std::max(1.0, Overall(id) - 40.0), 1.5), 0.5, 1.6);
            Money annual = RoundMoney(static_cast<double>(annualBase) * ratio * r.Uniform(0.88, 1.12));
            if (f.style == GmStyle::WinNow) {
                annual = RoundMoney(static_cast<double>(annual) * 1.08);
            }
            // 필요도: 같은 포지션 그룹 주전보다 나은가
            int better = 0;
            for (PlayerId o : OrgPlayers(t)) {
                if (state.people[o.value].status == PlayerStatus::Active && Group(pack.players[o.value]) == Group(pl) &&
                    Overall(o) >= est) {
                    ++better;
                }
            }
            if (better >= kGroupDepth[Group(pl)] && !home) {
                continue;
            }
            // 예산 (Q19: AI 도 엄격 적용)
            if (Payroll(t, season) + annual > f.budget) {
                continue;
            }
            const int years = std::clamp(age <= 29 ? 4 + static_cast<int>(r.NextBelow(3)) : (age <= 32 ? 3 + static_cast<int>(r.NextBelow(2)) : 1 + static_cast<int>(r.NextBelow(2))),
                                         1, static_cast<int>(econ.faMaxYears));
            Offer o{t, annual, years, 0.0};
            o.utility = static_cast<double>(annual) * years * (home ? 1.0 + econ.faHomeDiscount : 1.0) *
                        (f.style == GmStyle::WinNow ? 1.03 : 1.0);
            offers.push_back(o);
        }
        if (offers.empty()) {
            continue;
        }
        const auto best = std::max_element(offers.begin(), offers.end(), [](const Offer& a, const Offer& b) {
            return a.utility < b.utility || (a.utility == b.utility && b.team < a.team);
        });
        if (static_cast<double>(best->annual) < static_cast<double>(annualBase) * 0.8 * patience) {
            continue; // 기대에 못 미침
        }
        Contract c;
        c.type = ContractType::FreeAgent;
        c.startYear = season;
        c.endYear = season + best->years - 1;
        c.signedYear = today.Year();
        c.team = best->team;
        const Money total = best->annual * best->years;
        c.bonusTotal = RoundMoney(static_cast<double>(total) * econ.faBonusShare);
        const Money perYear = std::max(MinSalary(season), RoundMoney(static_cast<double>(total - c.bonusTotal) / best->years));
        c.salary.assign(static_cast<std::size_t>(best->years), perYear);
        c.optionMax = RoundMoney(static_cast<double>(perYear) * 0.1);
        c.optionWar = 2.5;
        FaSigned(id, best->team, std::move(c), today);
    }
}

void Universe::FaSigned(PlayerId id, TeamId team, Contract c, Date today)
{
    Person& p = state.people[id.value];
    const TeamId from = p.econ.faFrom;
    const Money total = c.Total();
    Transaction t;
    t.date = today;
    t.type = TxnType::FaSign;
    t.player = id;
    t.team = team;
    t.team2 = from;
    t.value = static_cast<int>(std::min<Money>(total, 2000000000));
    t.note = std::to_string(c.Years()) + "년 총액 " + MoneyKo(total) + " (계약금 " + MoneyKo(c.bonusTotal) + ")";
    if (!ApplyTransaction(std::move(t)).Ok()) {
        return;
    }
    Book(team, LedgerCat::SigningBonus, -c.bonusTotal);
    const std::string msg = "FA 계약: " + pack.players[id.value].nameKo + " → " + pack.teams[team.value].shortName + " " +
                            std::to_string(c.Years()) + "년 " + MoneyKo(total) + (team == from ? " (잔류)" : "");
    notices.push_back(msg);
    SetContract(id, std::move(c));
    if (team != from && Top(pack, from)) {
        ++state.finance[team.value].faSignedThisWinter;
        FaCompensate(id, team, from, today);
    }
}

// 보상 (10 §8): A 보호 20인 외 1명 + 연봉 200% 또는 300%, B 보호 25인 외 1명 + 100% 또는 200%, C 150%
void Universe::FaCompensate(PlayerId id, TeamId newTeam, TeamId oldTeam, Date today)
{
    const rules::EconomyRules& E = TopRules().economy;
    const Person& fa = state.people[id.value];
    const FaGrade g = fa.econ.faGrade;
    const Money base = fa.econ.salaryHistory[0];
    const int season = today.Month() >= 7 ? today.Year() + 1 : today.Year();
    int playerPct = 0;
    int moneyPct = E.faCompCMoneyPct;
    int protect = 0;
    if (g == FaGrade::A) {
        playerPct = E.faCompAPlayerPct;
        moneyPct = E.faCompAMoneyPct;
        protect = E.faProtectA;
    } else if (g == FaGrade::B) {
        playerPct = E.faCompBPlayerPct;
        moneyPct = E.faCompBMoneyPct;
        protect = E.faProtectB;
    }
    PlayerId pick;
    if (protect > 0) {
        // 보호선수 명단: 새 구단 기준 가치 상위 (외국인·당해 FA 영입·신인·육성·군 복무 제외 대상 → 자동 보호)
        std::vector<std::pair<double, PlayerId>> pool;
        for (PlayerId o : OrgPlayers(newTeam)) {
            const Person& op = state.people[o.value];
            if (o == id || op.status != PlayerStatus::Active || op.developmental || IsForeign(pack.players[o.value]) ||
                pack.players[o.value].entryYear >= season - 1) {
                continue;
            }
            pool.emplace_back(TradeValue(newTeam, o, season), o);
        }
        std::stable_sort(pool.begin(), pool.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
        double bestEst = -1.0;
        for (std::size_t k = static_cast<std::size_t>(protect); k < pool.size(); ++k) {
            const double est = ScoutedOverall(oldTeam, pool[k].second, season);
            if (est > bestEst) {
                bestEst = est;
                pick = pool[k].second;
            }
        }
        if (bestEst < econ.faCompPlayerOvr || ContractedCount(state, oldTeam, true) + 1 > TopRules().roster.contractedMax) {
            pick = PlayerId{};
        }
    }
    Money money = RoundMoney(static_cast<double>(base) * moneyPct / 100.0);
    if (pick.IsValid()) {
        Transaction t;
        t.date = today;
        t.type = TxnType::FaCompensation;
        t.player = pick;
        t.team = oldTeam;
        t.team2 = newTeam;
        t.note = pack.players[id.value].nameKo + " FA 보상";
        if (ApplyTransaction(std::move(t)).Ok()) {
            money = RoundMoney(static_cast<double>(base) * playerPct / 100.0);
            notices.push_back("FA 보상 선수: " + pack.players[pick.value].nameKo + " (" + pack.teams[newTeam.value].shortName +
                              " → " + pack.teams[oldTeam.value].shortName + ")");
        }
    }
    Book(newTeam, LedgerCat::CompensationOut, -money);
    Book(oldTeam, LedgerCat::CompensationIn, money);
}

int Universe::PositionGroup(const domain::Player& pl)
{
    return Group(pl);
}

std::vector<int> Universe::TeamNeeds(TeamId team, std::size_t max) const
{
    // 그룹마다 주전 깊이의 마지막 선수를 리그 평균과 견준다 (TryTrade 의 필요 판단과 같은 기준, 흔들림 없이)
    const auto top = pack.TopTeams();
    std::array<double, 5> league{};
    std::array<double, 5> mine{};
    for (TeamId t : top) {
        std::array<std::vector<double>, 5> groups;
        for (PlayerId id : OrgPlayers(t)) {
            if (state.people[id.value].status == PlayerStatus::Active) {
                groups[static_cast<std::size_t>(Group(pack.players[id.value]))].push_back(Overall(id));
            }
        }
        for (std::size_t g = 0; g < groups.size(); ++g) {
            auto& v = groups[g];
            std::sort(v.begin(), v.end(), std::greater<>());
            const std::size_t k = static_cast<std::size_t>(kGroupDepth[g]);
            const double last = v.size() >= k ? v[k - 1] : 40.0;
            league[g] += last / static_cast<double>(top.size());
            if (t == team) {
                mine[g] = last;
            }
        }
    }
    std::vector<int> out;
    for (int g = 0; g < 5; ++g) {
        if (league[static_cast<std::size_t>(g)] - mine[static_cast<std::size_t>(g)] > 0.5) {
            out.push_back(g);
        }
    }
    std::stable_sort(out.begin(), out.end(), [&](int a, int b) {
        const auto x = static_cast<std::size_t>(a);
        const auto y = static_cast<std::size_t>(b);
        return league[x] - mine[x] > league[y] - mine[y];
    });
    if (out.size() > max) {
        out.resize(max);
    }
    return out;
}

Money Universe::ExpectedPayroll(TeamId team, int year) const
{
    Money total = Payroll(team, year);
    for (PlayerId id : OrgPlayers(team)) {
        const Person& p = state.people[id.value];
        const Contract& c = p.econ.contract;
        if (p.status != PlayerStatus::Active || p.developmental || c.Active(year)) {
            continue;
        }
        total += IsForeign(pack.players[id.value]) ? c.SalaryFor(c.endYear) : FairSalary(id, year);
    }
    return total;
}

Universe::FaView Universe::FaOutlook(PlayerId id) const
{
    // FaMarketDay 와 같은 기준이지만 난수 없이: 누가 제시할 만한지, 얼마면 받아들이는지
    const Person& p = state.people[id.value];
    const domain::Player& pl = pack.players[id.value];
    const int season = state.date.Month() >= 7 ? state.date.Year() + 1 : state.date.Year();
    const Money base = FaAnnualValue(id, season);
    const int age = Age(id, season);
    const double years = age <= 29 ? 5.0 : (age <= 32 ? 3.5 : 1.5);
    FaView view;
    view.floor = RoundMoney(static_cast<double>(base) * 0.8 * std::max(0.6, 1.0 - 0.01 * std::max(0, p.econ.faDays - 20)));
    for (TeamId t : pack.TopTeams()) {
        const TeamFinance& f = state.finance[t.value];
        const bool home = t == p.econ.faFrom;
        if (!AiHandles(t, 1) || (!home && f.faSignedThisWinter >= TopRules().economy.faIntakeMax) ||
            ContractedCount(state, t, true) + 1 > TopRules().roster.contractedMax || Payroll(t, season) + base > f.budget) {
            continue;
        }
        if (!home) {
            const double est = ScoutedOverall(t, id, season);
            int better = 0;
            for (PlayerId o : OrgPlayers(t)) {
                if (state.people[o.value].status == PlayerStatus::Active && Group(pack.players[o.value]) == Group(pl) && Overall(o) >= est) {
                    ++better;
                }
            }
            if (better >= kGroupDepth[Group(pl)]) {
                continue;
            }
        }
        view.suitors.push_back(t);
        view.rival = std::max(view.rival, static_cast<double>(base) * years * (home ? 1.0 + econ.faHomeDiscount : 1.0));
    }
    return view;
}

void Universe::FaClose(Date today)
{
    int left = 0;
    for (Person& p : state.people) {
        if (p.econ.faFiled && p.status == PlayerStatus::FreeAgent) {
            p.econ.faFiled = false; // 시장 종료: 일반 무소속 (독립 구단·정원 보충 영입 대상)
            ++left;
        }
    }
    notices.push_back("FA 시장 종료 (" + today.ToString() + "): 미계약 " + std::to_string(left) + "명");
}

// ---------- 트레이드 (04 §4, 15 §11.3) ----------

void Universe::TradeDay(Date today, bool offseason)
{
    random::Rng rng = RngFor("trade-day", today, 0);
    if (!rng.Bernoulli(offseason ? econ.tradeOffseasonChance : econ.tradeDailyChance)) {
        return;
    }
    const auto top = pack.TopTeams();
    if (top.size() < 2) {
        return;
    }
    const TeamId buyer = top[rng.NextBelow(static_cast<std::uint32_t>(top.size()))];
    if (!AiHandles(buyer, 1)) {
        return; // 사용자 구단은 직접 제안 (kbu cmd trade)
    }
    TryTrade(buyer, today, rng);
}

bool Universe::TryTrade(TeamId buyer, Date today, random::Rng& rng)
{
    const int year = today.Month() >= 11 ? today.Year() + 1 : today.Year();
    const int maxContracted = TopRules().roster.contractedMax;
    // 최근 1년 안에 이적(트레이드·FA·보상·2차 드래프트)한 선수는 다시 트레이드하지 않는다 (가정)
    std::set<std::uint32_t> recent;
    for (auto it = state.txns.rbegin(); it != state.txns.rend() && today - it->date <= 365; ++it) {
        if (it->player.IsValid() && (it->type == TxnType::Trade || it->type == TxnType::FaSign ||
                                     it->type == TxnType::FaCompensation || it->type == TxnType::SecondDraft)) {
            recent.insert(it->player.value);
        }
    }
    auto tradable = [&](PlayerId id) {
        if (recent.count(id.value) > 0) {
            return false;
        }
        const Person& p = state.people[id.value];
        const domain::Player& pl = pack.players[id.value];
        return p.status == PlayerStatus::Active && !p.developmental && !IsForeign(pl) && !p.econ.faFiled &&
               !(p.injury.Active(today) && p.injury.until.Days() - today.Days() > 30) &&
               !(p.econ.contract.type == ContractType::FreeAgent && p.econ.contract.signedYear >= today.Year() - (today.Month() >= 11 ? 0 : 1) &&
                 p.econ.contract.startYear >= year); // 이번 겨울 FA 계약 선수 제외 (가정)
    };
    // 그룹별 깊이 (구단이 아는 값: 자기 선수 정확, 상대 선수 스카우팅 추정)
    auto groupList = [&](TeamId t, int g) {
        std::vector<std::pair<double, PlayerId>> v;
        for (PlayerId id : OrgPlayers(t)) {
            if (state.people[id.value].status == PlayerStatus::Active && Group(pack.players[id.value]) == g) {
                v.emplace_back(Overall(id), id);
            }
        }
        std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
        return v;
    };
    // 1. 사는 쪽 필요: 주전 깊이 대비 가장 약한 그룹
    int need = -1;
    double needGap = 0.0;
    double needBar = 0.0;
    for (int g = 0; g < 5; ++g) {
        const auto mine = groupList(buyer, g);
        const std::size_t k = static_cast<std::size_t>(kGroupDepth[g]);
        const double myK = mine.size() >= k ? mine[k - 1].first : 40.0;
        double league = 0.0;
        int n = 0;
        for (TeamId t : pack.TopTeams()) {
            const auto v = groupList(t, g);
            league += v.size() >= k ? v[k - 1].first : 40.0;
            ++n;
        }
        const double gap = league / std::max(1, n) - myK + rng.Uniform(0.0, 2.0);
        if (gap > needGap) {
            needGap = gap;
            need = g;
            needBar = myK;
        }
    }
    if (need < 0) {
        return false;
    }
    // 2. 파는 쪽 후보: 그 그룹에서 깊이 밖 잉여, 또는 리빌딩 구단의 30세 이상
    struct Cand
    {
        TeamId seller;
        PlayerId id;
        double gain;
    };
    std::vector<Cand> cands;
    for (TeamId s : pack.TopTeams()) {
        if (s == buyer) {
            continue;
        }
        const auto v = groupList(s, need);
        const bool rebuild = state.finance[s.value].style == GmStyle::Rebuild;
        for (std::size_t k = 0; k < v.size(); ++k) {
            const PlayerId id = v[k].second;
            if (!tradable(id)) {
                continue;
            }
            const bool surplus = k >= static_cast<std::size_t>(kGroupDepth[need]) || (rebuild && Age(id, year) >= 30);
            if (!surplus) {
                continue;
            }
            const double est = ScoutedOverall(buyer, id, year);
            if (est > needBar + 2.0) {
                cands.push_back(Cand{s, id, est - needBar});
            }
        }
    }
    if (cands.empty()) {
        return false;
    }
    std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.gain > b.gain || (a.gain == b.gain && a.id < b.id); });
    const Cand c = cands[rng.NextBelow(static_cast<std::uint32_t>(std::min<std::size_t>(3, cands.size())))];
    const double sellerWants = TradeValue(c.seller, c.id, year) * econ.tradeMargin;
    const double buyerLimit = TradeValue(buyer, c.id, year) * 1.1;
    // 3. 패키지: 사는 쪽 잉여 선수 (파는 쪽 평가가 높은 순)
    std::vector<std::pair<double, PlayerId>> offerPool;
    for (int g = 0; g < 5; ++g) {
        const auto v = groupList(buyer, g);
        for (std::size_t k = static_cast<std::size_t>(kGroupDepth[g]); k < v.size(); ++k) {
            if (tradable(v[k].second)) {
                offerPool.emplace_back(TradeValue(c.seller, v[k].second, year), v[k].second);
            }
        }
    }
    std::stable_sort(offerPool.begin(), offerPool.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
    std::vector<PlayerId> pkg;
    std::vector<double> sellerVals;
    std::vector<double> buyerVals;
    for (const auto& [sv, id] : offerPool) {
        if (static_cast<int>(pkg.size()) >= static_cast<int>(econ.tradeMaxPlayers)) {
            break;
        }
        if (PackageValue(sellerVals, econ.tradeManyDiscount) >= sellerWants) {
            break;
        }
        const double bv = TradeValue(buyer, id, year);
        std::vector<double> tryB = buyerVals;
        tryB.push_back(bv);
        if (PackageValue(tryB, 1.0) > buyerLimit) {
            continue; // 사는 쪽이 과하게 내주지 않는다
        }
        pkg.push_back(id);
        sellerVals.push_back(sv);
        buyerVals.push_back(bv);
    }
    double got = PackageValue(sellerVals, econ.tradeManyDiscount);
    // 부족분: 지명권 → 현금
    std::vector<std::pair<int, int>> picks; // (연도, 라운드)
    Money cash = 0;
    const int draftYear = MmddOf(today) <= TopRules().draft.draftMmdd ? today.Year() : today.Year() + 1;
    for (int round = 2; round <= 5 && got < sellerWants && static_cast<int>(picks.size()) < 1 && TopRules().economy.pickTradeYears > 0; ++round) {
        if (PickOwner(draftYear, round, buyer) != buyer) {
            continue;
        }
        const double pv = econ.tradePickValue1 * dm::Pow(econ.tradePickDecay, round - 1);
        if (got + pv >= sellerWants * 0.9) {
            picks.emplace_back(draftYear, round);
            got += pv;
        }
    }
    if (got < sellerWants) {
        const double gap = sellerWants - got;
        cash = RoundMoney(std::min(econ.tradeCashMax, gap * 5000.0)); // 가치 1 ≈ 5,000만 원 (가정)
        if (state.finance[buyer.value].budget - Payroll(buyer, year) < cash || gap * 5000.0 > econ.tradeCashMax) {
            return false;
        }
        got = sellerWants;
    }
    if (pkg.empty() && picks.empty() && cash <= 0) {
        return false;
    }
    // 4. 정원
    const int nOut = static_cast<int>(pkg.size());
    if (ContractedCount(state, buyer, true) + 1 - nOut > maxContracted ||
        ContractedCount(state, c.seller, true) - 1 + nOut > maxContracted) {
        return false;
    }
    // 사용자 구단이 파는 쪽: 실행하지 않고 결정 요청 (선수 대 선수 제안만, 기한 3일, 응답 없으면 AI 판단 = 수락)
    if (!AiHandles(c.seller, 1)) {
        if (!picks.empty() || cash > 0 || pkg.empty()) {
            return false;
        }
        PendingDecision d;
        d.team = c.seller;
        d.other = buyer;
        d.kind = "trade_offer";
        d.give = {c.id};
        d.get = pkg;
        d.value = 1;
        d.deadline = today.AddDays(3);
        d.text = pack.teams[buyer.value].shortName + " 트레이드 제안: " + pack.players[c.id.value].nameKo + " ↔";
        for (PlayerId id : pkg) {
            d.text += " " + pack.players[id.value].nameKo;
        }
        AddDecision(std::move(d));
        return true;
    }
    // 5. 실행
    const std::uint32_t tradeId = state.nextTradeId++;
    auto move = [&](PlayerId id, TeamId to, TeamId from) {
        Transaction t;
        t.date = today;
        t.type = TxnType::Trade;
        t.player = id;
        t.team = to;
        t.team2 = from;
        t.value = static_cast<int>(tradeId);
        t.note = "트레이드 #" + std::to_string(tradeId);
        return ApplyTransaction(std::move(t)).Ok();
    };
    if (!move(c.id, buyer, c.seller)) {
        return false;
    }
    std::string desc = pack.teams[buyer.value].shortName + " " + pack.players[c.id.value].nameKo + " ↔ " +
                       pack.teams[c.seller.value].shortName;
    for (PlayerId id : pkg) {
        if (move(id, c.seller, buyer)) {
            desc += " " + pack.players[id.value].nameKo;
        }
    }
    for (const auto& [y, r] : picks) {
        state.pickTrades.push_back(PickTrade{y, r, buyer, c.seller});
        desc += " " + std::to_string(y) + " " + std::to_string(r) + "R 지명권";
    }
    if (cash > 0) {
        Book(buyer, LedgerCat::TradeCashOut, -cash);
        Book(c.seller, LedgerCat::TradeCashIn, cash);
        desc += " + 현금 " + MoneyKo(cash);
    }
    notices.push_back("트레이드: " + desc);
    return true;
}

// ---------- 외국인 시장 (03 §8, 05 §2.5, docs/30) ----------
// 후보 = 무소속 외국인·아시아쿼터 선수. 새 팩에는 실제 후보(미주권·아시아권)가 들어 있고, 모자라면 해마다 가상 후보로 채운다.
// 사용자 구단이 계약 업무를 직접 맡으면(위임 해제) 자동 재계약·빈자리 채우기·교체를 하지 않고 알림만 띄운다.

namespace {
constexpr int kAsiaChangesMax = 1;      // 아시아쿼터 교체 연 1회 (10 §아시아쿼터)
constexpr double kAsiaValueOffset = 10; // 아시아쿼터 재계약·부진 기준은 일반 외국인보다 10 낮다 (가상 후보 품질 차이와 같은 값, 가정)
constexpr int kPoolTargetRegular = 200; // 해마다 12/10 에 이 수까지 가상 후보로 채운다 (docs/30 §7.6)
constexpr int kPoolTargetAsia = 80;
constexpr int kPoolMaxAge = 35;
} // namespace

bool Universe::ForeignMarketOpen(Date d) const
{
    const int mmdd = MmddOf(d);
    return mmdd >= 1210 || mmdd <= 815;
}

bool Universe::ForeignInSeasonChange(Date today) const
{
    const LeagueSeason* top = Season(0);
    return top != nullptr && top->phase == Phase::Regular && today.Month() >= 3 && today.Month() <= 10;
}

int Universe::ForeignChangesLeft(TeamId team, bool asia) const
{
    const TeamFinance* f = Finance(team);
    if (f == nullptr) {
        return 0;
    }
    return asia ? kAsiaChangesMax - f->asiaChanges : TopRules().economy.foreignChangesMax - f->foreignChanges;
}

std::vector<PlayerId> Universe::ForeignCandidates(bool asia) const
{
    std::vector<PlayerId> out;
    const domain::Origin want = asia ? domain::Origin::AsiaQuota : domain::Origin::Foreign;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        if (state.people[i].status == PlayerStatus::FreeAgent && pack.players[i].origin == want) {
            out.emplace_back(static_cast<std::uint32_t>(i));
        }
    }
    return out;
}

int Universe::ForeignAsk(PlayerId id) const
{
    const rules::EconomyRules& E = TopRules().economy;
    const bool asia = pack.players[id.value].origin == domain::Origin::AsiaQuota;
    const int ovr = Overall(id);
    if (asia) { // 아시아쿼터: 일반 외국인 식을 상한 비율(20/100)로 줄인다 (가정)
        const double v = 0.2 * (30.0 + econ.foreignUsdPerValue * std::max(0.0, ovr + kAsiaValueOffset - 60.0));
        return std::clamp(static_cast<int>(std::floor(v + 0.5)), 5, E.asiaMaxUsd);
    }
    const double v = 30.0 + econ.foreignUsdPerValue * std::max(0, ovr - 60);
    return std::clamp(static_cast<int>(std::floor(v + 0.5)), 10, E.foreignNewMaxUsd);
}

int Universe::ForeignCapLeft(TeamId team, bool asia) const
{
    const rules::EconomyRules& E = TopRules().economy;
    if (asia) {
        return E.asiaMaxUsd;
    }
    // 신규 100만, 3명 총액 400만 + 재계약 연차 가산
    int usedUsd = 0;
    int extra = 0;
    for (PlayerId o : OrgPlayers(team)) {
        const Person& op = state.people[o.value];
        if (pack.players[o.value].origin == domain::Origin::Foreign && op.status == PlayerStatus::Active) {
            usedUsd += op.econ.contract.usdSalary;
            extra += E.foreignResignExtraUsd * std::max(0, op.econ.foreignYears - 1);
        }
    }
    return std::min(E.foreignNewMaxUsd, E.foreignTotalMaxUsd + extra - usedUsd);
}

bool Universe::ForeignSlotOpen(TeamId team, PlayerId id, std::string* why) const
{
    const rules::RosterRules& R = TopRules().roster;
    const domain::Player& cand = pack.players[id.value];
    int regular = 0;
    int samePos = 0;
    int asia = 0;
    for (PlayerId o : OrgPlayers(team)) {
        if (state.people[o.value].status != PlayerStatus::Active) {
            continue;
        }
        const domain::Player& pl = pack.players[o.value];
        if (pl.origin == domain::Origin::Foreign) {
            ++regular;
            samePos += IsPitcherPl(pl) == IsPitcherPl(cand) ? 1 : 0;
        } else if (pl.origin == domain::Origin::AsiaQuota) {
            ++asia;
        }
    }
    auto fail = [&](const char* m) {
        if (why != nullptr) {
            *why = m;
        }
        return false;
    };
    if (ContractedCount(state, team, true) + 1 > R.contractedMax) {
        return fail("소속 선수 정원이 찼음");
    }
    if (cand.origin == domain::Origin::AsiaQuota) {
        return asia < R.asiaQuotaMax ? true : fail("아시아쿼터 자리가 찼음");
    }
    if (regular >= R.foreignMax) {
        return fail("외국인 자리(3명)가 찼음");
    }
    if (samePos >= R.foreignSamePositionMax) {
        return fail(IsPitcherPl(cand) ? "외국인 투수 한도가 찼음" : "외국인 야수 한도가 찼음");
    }
    return true;
}

bool Universe::ForeignResignRule(PlayerId id, int year) const
{
    const bool asia = pack.players[id.value].origin == domain::Origin::AsiaQuota;
    return Overall(id) >= econ.foreignResignValue - (asia ? kAsiaValueOffset : 0.0) && Age(id, year + 1) <= 35;
}

int Universe::ForeignResignAsk(PlayerId id) const
{
    const Person& p = state.people[id.value];
    const rules::EconomyRules& E = TopRules().economy;
    const bool asia = pack.players[id.value].origin == domain::Origin::AsiaQuota;
    const int cap = asia ? E.asiaMaxUsd : E.foreignNewMaxUsd + E.foreignResignExtraUsd * (p.econ.foreignYears + 1) * 3;
    return std::min(cap, static_cast<int>(std::floor(std::max(p.econ.contract.usdSalary, 30) * 1.1 + 0.5)));
}

// 협상 최저선: 올해 연봉과 요구액 사이. 잘하는 선수일수록 요구액에 가깝다 (docs/30 §7.4, 가정)
int Universe::ForeignResignFloor(PlayerId id) const
{
    const bool asia = pack.players[id.value].origin == domain::Origin::AsiaQuota;
    const int ask = ForeignResignAsk(id);
    const int now = std::min(ask, state.people[id.value].econ.contract.usdSalary);
    const double leverage = std::clamp((Overall(id) + (asia ? kAsiaValueOffset : 0.0) - 60.0) / 20.0, 0.0, 1.0);
    return static_cast<int>(std::ceil(now + (ask - now) * leverage - 1e-9));
}

void Universe::ResignForeign(TeamId t, PlayerId id, Date today, int offer)
{
    const int year = today.Year();
    Person& p = state.people[id.value];
    const int usd = offer > 0 ? offer : ForeignResignAsk(id);
    Contract c;
    c.type = ContractType::Foreign;
    c.startYear = year + 1;
    c.endYear = year + 1;
    c.signedYear = year;
    c.team = t;
    c.usdSalary = usd;
    c.salary = {RoundMoney(usd * econ.usdKrw)};
    Transaction tx;
    tx.date = today;
    tx.type = TxnType::SalaryContract;
    tx.player = id;
    tx.team = t;
    tx.value = static_cast<int>(c.salary.front());
    tx.note = "외국인 재계약 " + std::to_string(usd) + "만 달러";
    if (ApplyTransaction(std::move(tx)).Ok()) {
        SetContract(id, std::move(c));
        ++p.econ.foreignYears;
    }
}

void Universe::ReleaseForeign(TeamId t, PlayerId id, Date today, const char* note)
{
    Transaction tx;
    tx.date = today;
    tx.type = TxnType::Release;
    tx.player = id;
    tx.team = t;
    tx.note = note;
    ApplyTransaction(std::move(tx));
}

void Universe::ForeignOffseason(Date today)
{
    const int year = today.Year();
    for (TeamId t : pack.TopTeams()) {
        const bool user = !AiHandles(t, 1);
        for (PlayerId id : OrgPlayers(t)) {
            const Person& p = state.people[id.value];
            const domain::Player& pl = pack.players[id.value];
            if (!IsForeign(pl) || p.status != PlayerStatus::Active || p.econ.contract.Active(year + 1)) {
                continue;
            }
            const bool keep = ForeignResignRule(id, year);
            if (user) { // 사용자 구단: 결정 요청. 12/20 까지 답이 없으면 지금 규칙대로 (docs/30 §7.4)
                PendingDecision d;
                d.deadline = Date::FromYmd(year, 12, 20);
                d.team = t;
                d.player = id;
                d.kind = "foreign_resign";
                d.value = keep ? 1 : 0;
                d.text = "외국인 재계약: " + pl.nameKo + " (OVR " + std::to_string(Overall(id)) + ", 올해 " +
                         std::to_string(p.econ.contract.usdSalary) + "만 달러) — 재계약하려면 yes";
                AddDecision(std::move(d));
                continue;
            }
            if (keep) {
                ResignForeign(t, id, today);
            } else {
                ReleaseForeign(t, id, today, "외국인 재계약 포기");
            }
        }
    }
}

PlayerId Universe::GenerateForeignPlayer(random::Rng& rng, bool pitcher, bool asia, int season)
{
    const double q = rng.Normal(econ.foreignQualityMean - (asia ? 10.0 : 0.0), econ.foreignQualitySd);
    Person person;
    domain::Player pl = GenerateProspect(rng, season - 1, domain::EntryPath::Foreign, q, pitcher, person);
    pl.origin = asia ? domain::Origin::AsiaQuota : domain::Origin::Foreign;
    pl.nameKo = MakeName(rng, pl.origin);
    for (int tries = 0; tries < 10; ++tries) { // 같은 이름 현역 선수와 겹치지 않게
        bool dup = false;
        for (std::size_t k = 0; k < pack.players.size() && !dup; ++k) {
            dup = pack.players[k].nameKo == pl.nameKo && state.people[k].status != PlayerStatus::Retired;
        }
        if (!dup) {
            break;
        }
        pl.nameKo = MakeName(rng, pl.origin);
    }
    pl.birthYear = season - (25 + static_cast<int>(rng.NextBelow(8)));
    pl.entryYear = season;
    pl.hidden[static_cast<std::size_t>(domain::HiddenAttr::Pot)] = 30;
    FillFielderPitching(pl);
    for (std::size_t a = 0; a < domain::kPitAttrCount; ++a) {
        person.basePit[a] = std::max(person.basePit[a], pl.pit[a]);
    }
    const std::uint64_t key = 2000000ULL + state.generatedPlayers;
    InitPotentials(person, pl, season, key);
    ++state.generatedPlayers;
    person.status = PlayerStatus::FreeAgent;
    person.military = data::MilitaryStatus::Exempt;
    const PlayerId id = AddPlayer(std::move(pl), std::move(person));
    ApplyEffective(id);
    return id;
}

bool Universe::SignForeignPlayer(TeamId team, PlayerId id, int usd, Date today, bool injuryReplacement, const char* how)
{
    const bool asia = pack.players[id.value].origin == domain::Origin::AsiaQuota;
    const int season = today.Month() >= 10 ? today.Year() + 1 : today.Year();
    Transaction t;
    t.date = today;
    t.type = TxnType::Sign;
    t.player = id;
    t.team = team;
    t.value = static_cast<int>(RoundMoney(usd * econ.usdKrw));
    t.note = std::string(asia ? "아시아쿼터" : "외국인") + (injuryReplacement ? " 부상 대체" : "") + " 계약 " + std::to_string(usd) + "만 달러";
    if (!ApplyTransaction(std::move(t)).Ok()) {
        return false;
    }
    Contract c;
    c.type = ContractType::Foreign;
    c.startYear = season;
    c.endYear = season;
    c.signedYear = today.Year();
    c.team = team;
    c.usdSalary = usd;
    // 시즌 중 계약은 남은 달수만큼 준다 (3~9월 7개월 기준, docs/30 §6)
    double share = 1.0;
    if (ForeignInSeasonChange(today)) {
        share = std::clamp((10 - today.Month()) / 7.0, 1.0 / 7.0, 1.0);
    }
    c.salary = {RoundMoney(usd * econ.usdKrw * share)};
    SetContract(id, std::move(c));
    state.people[id.value].econ.foreignYears = 1;
    Book(team, LedgerCat::ForeignFees, -RoundMoney(usd * econ.usdKrw * 0.1)); // 이적료·에이전트 비용 (가정)
    notices.push_back(std::string(asia ? "아시아쿼터 영입: " : "외국인 영입: ") + pack.teams[team.value].shortName + " " +
                      pack.players[id.value].nameKo + " (" + std::to_string(usd) + "만 달러" + (how != nullptr ? std::string(", ") + how : "") + ")");
    return true;
}

bool Universe::SignForeign(TeamId team, bool pitcher, bool asia, Date today, bool injuryReplacement)
{
    const int season = today.Month() >= 10 ? today.Year() + 1 : today.Year();
    const int cap = ForeignCapLeft(team, asia);
    if (cap < (asia ? 5 : 10)) {
        return false;
    }
    PlayerId best;
    double bestScore = -1e9;
    for (PlayerId id : ForeignCandidates(asia)) {
        if (IsPitcherPl(pack.players[id.value]) != pitcher || !ForeignSlotOpen(team, id, nullptr)) {
            continue;
        }
        const double s = ScoutedOverall(team, id, season) - 0.3 * std::max(0, Age(id, season) - 31);
        if (s > bestScore) {
            bestScore = s;
            best = id;
        }
    }
    if (!best.IsValid()) { // 후보가 없으면 가상 선수를 만든다
        random::Rng rng = RngFor("foreign-pool", today, (static_cast<std::uint64_t>(team.value) << 8) | (pitcher ? 1u : 0u) | (asia ? 2u : 0u));
        best = GenerateForeignPlayer(rng, pitcher, asia, season);
    }
    int usd = std::min(ForeignAsk(best), cap);
    if (injuryReplacement) {
        const int months = std::max(1, 10 - today.Month());
        usd = std::min(usd, 10 * months); // 부상 대체: 월 10만 달러 이하
    }
    usd = std::max(usd, std::min(cap, asia ? 5 : 10));
    return SignForeignPlayer(team, best, usd, today, injuryReplacement, nullptr);
}

void Universe::ForeignFill(Date today)
{
    const rules::RosterRules& R = TopRules().roster;
    for (TeamId t : pack.TopTeams()) {
        if (!AiHandles(t, 1)) {
            continue; // 사용자 구단은 직접 계약 (docs/30 §7.4)
        }
        for (int guard = 0; guard < 4; ++guard) {
            int regular = 0;
            int regularPitchers = 0;
            int asia = 0;
            for (PlayerId id : OrgPlayers(t)) {
                const Person& p = state.people[id.value];
                const domain::Player& pl = pack.players[id.value];
                if (p.status != PlayerStatus::Active) {
                    continue;
                }
                if (pl.origin == domain::Origin::Foreign) {
                    ++regular;
                    regularPitchers += IsPitcherPl(pl) ? 1 : 0;
                } else if (pl.origin == domain::Origin::AsiaQuota) {
                    ++asia;
                }
            }
            if (ContractedCount(state, t, true) + 1 > R.contractedMax) {
                break;
            }
            if (regular < R.foreignMax) {
                const bool pitcher = regularPitchers < 2 && regularPitchers < R.foreignSamePositionMax;
                if (!SignForeign(t, pitcher, false, today, false)) {
                    break;
                }
            } else if (asia < R.asiaQuotaMax) {
                random::Rng rng = RngFor("asia-role", today, t.value);
                if (!SignForeign(t, rng.Bernoulli(0.7), true, today, false)) {
                    break;
                }
            } else {
                break;
            }
        }
    }
}

void Universe::ForeignEmptySlotWarning()
{
    const rules::RosterRules& R = TopRules().roster;
    for (TeamId t : pack.TopTeams()) {
        if (AiHandles(t, 1)) {
            continue;
        }
        int regular = 0;
        int asia = 0;
        for (PlayerId id : OrgPlayers(t)) {
            if (state.people[id.value].status != PlayerStatus::Active) {
                continue;
            }
            regular += pack.players[id.value].origin == domain::Origin::Foreign ? 1 : 0;
            asia += pack.players[id.value].origin == domain::Origin::AsiaQuota ? 1 : 0;
        }
        const int empty = std::max(0, R.foreignMax - regular) + std::max(0, R.asiaQuotaMax - asia);
        if (empty > 0) {
            notices.push_back("[외국인] " + pack.teams[t.value].shortName + ": 외국인 빈자리 " + std::to_string(empty) +
                              "개를 채우지 않은 채 시즌을 시작합니다");
        }
    }
}

void Universe::ForeignInSeason(Date today)
{
    const LeagueSeason* top = Season(0);
    if (top == nullptr || top->phase != Phase::Regular || MmddOf(today) > 815 ||
        today.GetWeekday() != calendar::Weekday::Mon) {
        return;
    }
    const bool review = MmddOf(today) >= static_cast<int>(econ.foreignReplaceMmdd) &&
                        MmddOf(today.AddDays(-7)) < static_cast<int>(econ.foreignReplaceMmdd);
    for (TeamId t : pack.TopTeams()) {
        TeamFinance& f = state.finance[t.value];
        const bool user = !AiHandles(t, 1);
        for (PlayerId id : OrgPlayers(t)) {
            const Person& p = state.people[id.value];
            const domain::Player& pl = pack.players[id.value];
            if (!IsForeign(pl) || p.status != PlayerStatus::Active) {
                continue;
            }
            const bool asia = pl.origin == domain::Origin::AsiaQuota;
            const bool longInjury = p.injury.Active(today) && p.injury.until.Days() - today.Days() >= 42;
            const bool poor = review && Overall(id) < econ.foreignResignValue - (asia ? kAsiaValueOffset : 0.0) - econ.foreignReplaceGap;
            if (!longInjury && !poor) {
                continue;
            }
            if (user) { // 사용자 구단: 알림만 (부상은 다친 주에 한 번)
                if (poor || today.Days() - p.injury.start.Days() < 7) {
                    notices.push_back("[외국인] " + pl.nameKo + (longInjury ? " 6주 이상 부상" : " 부진") + " — 교체할 수 있습니다 (남은 교체 " +
                                      std::to_string(std::max(0, ForeignChangesLeft(t, asia))) + "회)");
                }
                continue;
            }
            if (ForeignChangesLeft(t, asia) <= 0) {
                continue;
            }
            Transaction tx;
            tx.date = today;
            tx.type = TxnType::Release;
            tx.player = id;
            tx.team = t;
            tx.note = longInjury ? "외국인 부상 교체" : "외국인 부진 교체";
            if (ApplyTransaction(std::move(tx)).Ok()) {
                ++(asia ? f.asiaChanges : f.foreignChanges);
                SignForeign(t, IsPitcherPl(pl), asia, today, longInjury);
            }
        }
    }
}

void Universe::ForeignPoolRefresh(Date today)
{
    const int year = today.Year();
    int regular = 0;
    int asia = 0;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        Person& p = state.people[i];
        const domain::Player& pl = pack.players[i];
        if (p.status != PlayerStatus::FreeAgent || !IsForeign(pl)) {
            continue;
        }
        if (Age(PlayerId(static_cast<std::uint32_t>(i)), year + 1) > kPoolMaxAge) {
            p.status = PlayerStatus::Retired; // 후보에서 빠진다 (docs/30 §7.6)
            p.retiredYear = year;
            continue;
        }
        (pl.origin == domain::Origin::AsiaQuota ? asia : regular) += 1;
    }
    random::Rng rng = RngFor("foreign-pool-refresh", today, 0);
    for (; regular < kPoolTargetRegular; ++regular) {
        GenerateForeignPlayer(rng, rng.Bernoulli(0.5), false, year + 1);
    }
    for (; asia < kPoolTargetAsia; ++asia) {
        GenerateForeignPlayer(rng, rng.Bernoulli(0.6), true, year + 1);
    }
}

void Universe::ForeignMarketDay(Date today)
{
    for (UserControl& u : state.users) {
        if (u.foreignOffers.empty()) {
            continue;
        }
        std::vector<UserForeignOffer> keep;
        std::vector<UserForeignOffer> due;
        for (const UserForeignOffer& o : u.foreignOffers) {
            (o.date <= today ? due : keep).push_back(o); // 제시한 날 밤에 처리 → 다음 날 아침에 결과
        }
        u.foreignOffers = keep;
        std::stable_sort(due.begin(), due.end(), [](const UserForeignOffer& a, const UserForeignOffer& b) {
            return a.date < b.date || (a.date == b.date && a.player < b.player);
        });
        const TeamId team = u.team;
        for (const UserForeignOffer& o : due) {
            const PlayerId id = o.player;
            const std::string& name = pack.players[id.value].nameKo;
            const bool asia = pack.players[id.value].origin == domain::Origin::AsiaQuota;
            std::string why;
            if (state.people[id.value].status != PlayerStatus::FreeAgent || !IsForeign(pack.players[id.value])) {
                notices.push_back("[외국인] " + name + ": 이미 다른 구단과 계약했습니다");
                continue;
            }
            if (!ForeignMarketOpen(today)) {
                notices.push_back("[외국인] " + name + ": 계약 기간(8/15)이 지나 제시가 취소되었습니다");
                continue;
            }
            if (!ForeignSlotOpen(team, id, &why) || o.usd > ForeignCapLeft(team, asia) ||
                (ForeignInSeasonChange(today) && ForeignChangesLeft(team, asia) <= 0)) {
                notices.push_back("[외국인] " + name + ": 계약할 수 없게 되었습니다 (" + (why.empty() ? "상한·교체 횟수" : why) + ")");
                continue;
            }
            // 같은 선수를 가장 원하는 AI 구단의 제시 (빈자리가 있고, 이 선수가 그 구단의 1순위일 때)
            const int season = today.Month() >= 10 ? today.Year() + 1 : today.Year();
            const int ask = ForeignAsk(id);
            TeamId bestTeam = team;
            int bestUsd = o.usd;
            double bestPop = Finance(team) != nullptr ? Finance(team)->popularity : 50.0;
            for (TeamId t : pack.TopTeams()) {
                if (t == team || !AiHandles(t, 1) || !ForeignSlotOpen(t, id, nullptr)) {
                    continue;
                }
                if (ForeignInSeasonChange(today)) {
                    continue; // 시즌 중 AI 는 부상·부진 교체 때만 계약한다
                }
                const int cap = ForeignCapLeft(t, asia);
                if (cap < ask) {
                    continue;
                }
                const bool pitcher = IsPitcherPl(pack.players[id.value]);
                double mine = ScoutedOverall(t, id, season) - 0.3 * std::max(0, Age(id, season) - 31);
                bool top = true;
                for (PlayerId c : ForeignCandidates(asia)) {
                    if (c != id && IsPitcherPl(pack.players[c.value]) == pitcher &&
                        ScoutedOverall(t, c, season) - 0.3 * std::max(0, Age(c, season) - 31) > mine) {
                        top = false;
                        break;
                    }
                }
                if (!top) {
                    continue;
                }
                random::Rng r = RngFor("foreign-bid", today, (static_cast<std::uint64_t>(t.value) << 32) | id.value);
                const int bid = std::min(cap, static_cast<int>(std::floor(ask * r.Uniform(1.0, 1.15) + 0.5)));
                const double pop = state.finance[t.value].popularity;
                if (bid > bestUsd || (bid == bestUsd && pop > bestPop)) {
                    bestTeam = t;
                    bestUsd = bid;
                    bestPop = pop;
                }
            }
            if (bestTeam != team) {
                SignForeignPlayer(bestTeam, id, bestUsd, today, false, "경쟁 제시");
                notices.push_back("[외국인] " + name + ": " + pack.teams[bestTeam.value].shortName + " 제시(" + std::to_string(bestUsd) +
                                  "만 달러)를 골랐습니다");
                continue;
            }
            const bool change = ForeignInSeasonChange(today);
            if (SignForeignPlayer(team, id, o.usd, today, false, "직접 계약")) {
                if (change) {
                    ++(asia ? state.finance[team.value].asiaChanges : state.finance[team.value].foreignChanges);
                }
                RecordUserCommand(team, id, "외국인 계약 " + std::to_string(o.usd) + "만 달러");
            } else {
                notices.push_back("[외국인] " + name + ": 규정 때문에 계약하지 못했습니다");
            }
        }
    }
}

// ---------- 해외 진출 (Q16) ----------

void Universe::OverseasDeparture(Date today)
{
    const rules::EconomyRules& E = TopRules().economy;
    const int year = today.Year();
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        const PlayerId id(static_cast<std::uint32_t>(i));
        const domain::Player& pl = pack.players[i];
        if (p.status != PlayerStatus::Active || IsForeign(pl) || !Top(pack, p.org) || p.developmental) {
            continue;
        }
        const int ovr = Overall(id);
        if (ovr < econ.overseasMinValue || Age(id, year + 1) > 31) {
            continue;
        }
        if (p.military == data::MilitaryStatus::Pending) {
            continue; // 병역 미필은 해외 진출 제한 (가정)
        }
        const int seasons = p.serviceDays / std::max(1, TopRules().roster.serviceDaysPerSeason);
        const bool fa = seasons >= E.overseasFaSeasons && FaEligible(id);
        const bool posting = !fa && seasons >= E.postingSeasons && !p.econ.contract.Active(year + 1);
        if (!fa && !posting) {
            continue;
        }
        random::Rng rng = RngFor("overseas", today, i);
        if (!rng.Bernoulli(econ.overseasChance * (fa ? 0.6 : 1.0))) {
            continue;
        }
        const TeamFinance& f = state.finance[p.org.value];
        if (posting && f.style == GmStyle::WinNow && !rng.Bernoulli(0.4)) {
            continue; // 구단 동의 거부
        }
        const TeamId from = p.org;
        const int league = ovr >= 90 ? 1 : (rng.Bernoulli(0.5) ? 1 : 2);
        Transaction t;
        t.date = today;
        t.type = TxnType::Posting;
        t.player = id;
        t.team2 = from;
        t.value = league;
        t.note = std::string(league == 1 ? "MLB" : "NPB") + (posting ? " 포스팅" : " 해외 FA");
        if (!ApplyTransaction(std::move(t)).Ok()) {
            continue;
        }
        Person& pm = state.people[i];
        pm.econ.overseasYear = year + 1;
        pm.econ.overseasReturn = year + 1 + static_cast<int>(econ.overseasYearsMin) +
                                 static_cast<int>(rng.NextBelow(static_cast<std::uint32_t>(econ.overseasYearsMax - econ.overseasYearsMin + 1)));
        pm.econ.overseasLeague = static_cast<std::uint8_t>(league);
        pm.econ.overseasRights = posting ? from : TeamId{};
        if (posting) {
            const Money fee = Scaled(econ.postingFeeCoef * dm::Pow(std::max(0, ovr - 80), 2.0), year);
            Book(from, LedgerCat::PostingIn, fee);
        }
        notices.push_back("해외 진출: " + pl.nameKo + " (" + pack.teams[from.value].shortName + ") → " +
                          (league == 1 ? "MLB" : "NPB") + (posting ? " 포스팅" : " FA"));
    }
}

// 해외 리그 간이 성적 (능력 기반, 기록은 level 2 = 해외)
void Universe::OverseasSeason(int year)
{
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        Person& p = state.people[i];
        if (p.status != PlayerStatus::Overseas) {
            continue;
        }
        const PlayerId id(static_cast<std::uint32_t>(i));
        random::Rng rng = RngFor("overseas-season", Date::FromYmd(year, 11, 1), i);
        SeasonSummary s;
        s.year = year;
        s.level = 2;
        const double rel = (Overall(id) - (p.econ.overseasLeague == 1 ? 88.0 : 80.0)) / 10.0; // 리그 수준 대비
        if (IsPitcherPl(pack.players[i])) {
            s.g = 25 + static_cast<int>(rng.NextBelow(10));
            s.outs = std::max(30, static_cast<int>(rng.Normal(420.0 + 120.0 * rel, 60.0)));
            s.er = std::max(0, static_cast<int>(s.outs / 27.0 * std::max(2.0, 4.2 - 0.8 * rel + rng.Normal(0.0, 0.6))));
            s.so = static_cast<int>(s.outs / 3.0 * std::max(0.5, 0.9 + 0.1 * rel));
            s.w = std::max(0, static_cast<int>(rng.Normal(8.0 + 2.0 * rel, 3.0)));
        } else {
            s.g = 100 + static_cast<int>(rng.NextBelow(40));
            s.pa = std::max(50, static_cast<int>(rng.Normal(450.0 + 80.0 * rel, 60.0)));
            s.h = static_cast<int>(s.pa * 0.9 * std::clamp(0.255 + 0.02 * rel + rng.Normal(0.0, 0.015), 0.18, 0.35));
            s.hr = std::max(0, static_cast<int>(s.pa * std::max(0.005, 0.025 + 0.008 * rel)));
            s.rbi = static_cast<int>(s.hr * 2.5 + s.h * 0.3);
        }
        s.war = std::max(-1.0, 1.0 + 1.5 * rel + rng.Normal(0.0, 0.8));
        p.history.push_back(s);
    }
}

void Universe::OverseasReturns(Date today)
{
    const int year = today.Year();
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        Person& p = state.people[i];
        if (p.status != PlayerStatus::Overseas) {
            continue;
        }
        const PlayerId id(static_cast<std::uint32_t>(i));
        if (p.econ.overseasReturn > year + 1 && Age(id, year + 1) < 36) {
            continue;
        }
        const TeamId rights = Top(pack, p.econ.overseasRights) ? p.econ.overseasRights : TeamId{};
        Transaction t;
        t.date = today;
        t.type = TxnType::OverseasReturn;
        t.player = id;
        t.team = rights;
        t.note = rights.IsValid() ? "보류권 구단 복귀" : "FA 시장 복귀";
        if (!ApplyTransaction(std::move(t)).Ok()) {
            continue;
        }
        if (rights.IsValid()) {
            const int season = year + 1;
            const int age = Age(id, season);
            const int years = age <= 32 ? 4 : (age <= 35 ? 2 : 1);
            const Money annual = FaAnnualValue(id, season);
            Contract c;
            c.type = ContractType::FreeAgent;
            c.startYear = season;
            c.endYear = season + years - 1;
            c.signedYear = year;
            c.team = rights;
            const Money total = annual * years;
            c.bonusTotal = RoundMoney(static_cast<double>(total) * econ.faBonusShare);
            c.salary.assign(static_cast<std::size_t>(years),
                            std::max(MinSalary(season), RoundMoney(static_cast<double>(total - c.bonusTotal) / years)));
            Book(rights, LedgerCat::SigningBonus, -c.bonusTotal);
            SetContract(id, std::move(c));
        } else {
            p.econ.faGrade = FaGrade::C;
        }
        notices.push_back("해외 복귀: " + pack.players[i].nameKo +
                          (rights.IsValid() ? " → " + pack.teams[rights.value].shortName : std::string(" (FA)")));
    }
}

} // namespace kbu::universe
