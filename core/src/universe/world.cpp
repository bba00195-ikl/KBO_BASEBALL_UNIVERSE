#include "kbu/base/assert.hpp"
#include "kbu/detmath/detmath.hpp"
#include "kbu/universe/universe.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <functional>
#include <map>
#include <set>

// 세계·선수 상태: 초기화, 실효 능력치, 매일 로스터, 거래 관문 (15 §5.1, §9, S6).
namespace kbu::universe {

using calendar::Date;
using domain::BatAttr;
using domain::PitAttr;
using domain::Position;
namespace dm = kbu::detmath;

namespace {

bool IsTendency(std::size_t batIndex)
{
    return batIndex == static_cast<std::size_t>(BatAttr::Lau) || batIndex == static_cast<std::size_t>(BatAttr::Pul);
}

std::uint8_t ClampAttr(double v)
{
    return static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::floor(v + 0.5)), domain::kAttrMin, 99));
}

} // namespace

random::Rng Universe::RngFor(std::string_view purpose, Date date, std::uint64_t id) const
{
    const std::uint64_t s = random::DeriveSeed(random::DeriveSeed(state.seed, purpose),
                                               static_cast<std::uint64_t>(static_cast<std::uint32_t>(date.Days())));
    return random::Rng(random::DeriveSeed(s, id));
}

int Universe::Age(PlayerId id, int year) const
{
    return year - pack.players[id.value].birthYear;
}

double Universe::PlayerValue(PlayerId id) const
{
    const Person& p = state.people[id.value];
    return CompositeValue(pack.players[id.value], p.baseBat, p.basePit);
}

double Universe::CompositeValue(const domain::Player& pl, const std::array<std::uint8_t, domain::kBatAttrCount>& bat,
                                const std::array<std::uint8_t, domain::kPitAttrCount>& pit)
{
    auto b = [&](BatAttr a) { return static_cast<double>(bat[static_cast<std::size_t>(a)]); };
    auto q = [&](PitAttr a) { return static_cast<double>(pit[static_cast<std::size_t>(a)]); };
    if (pl.role == domain::RegisteredRole::Pitcher) {
        // 체력은 선발 가치에만: 구원투수가 체력 때문에 같은 구위의 선발보다 크게 낮아지지 않게 하한 55 (2026-12-15 사용자 지적)
        return 0.3 * q(PitAttr::Stf) + 0.25 * q(PitAttr::Ctl) + 0.2 * q(PitAttr::Brk) + 0.15 * q(PitAttr::Cmd) +
               0.1 * std::max(q(PitAttr::Sta), 55.0);
    }
    int fld = 0;
    for (std::size_t k = 1; k < domain::kPositionCount - 1; ++k) {
        fld = std::max(fld, static_cast<int>(pl.positionSkill[k]));
    }
    const double off = 0.25 * b(BatAttr::ConR) + 0.1 * b(BatAttr::ConL) + 0.25 * b(BatAttr::PowR) +
                       0.05 * b(BatAttr::PowL) + 0.15 * b(BatAttr::Eye) + 0.1 * b(BatAttr::Spd);
    // 포지션 가치 (WAR 포지션 보정과 같은 방향, 가정): 같은 타격이면 포수·유격수가 1루·지명타자보다 귀하다
    double posAdj = 0.0;
    switch (pl.primaryPosition) {
    case domain::Position::Catcher: posAdj = 3.0; break;
    case domain::Position::Shortstop: posAdj = 3.0; break;
    case domain::Position::CenterField: posAdj = 2.0; break;
    case domain::Position::SecondBase: posAdj = 1.5; break;
    case domain::Position::ThirdBase: posAdj = 1.0; break;
    case domain::Position::LeftField:
    case domain::Position::RightField: posAdj = -1.0; break;
    case domain::Position::FirstBase: posAdj = -2.5; break;
    case domain::Position::DesignatedHitter: posAdj = -3.5; break;
    default: break;
    }
    const double v = off + 0.1 * fld + posAdj;
    if (pl.role == domain::RegisteredRole::TwoWay) {
        const double pv = 0.3 * q(PitAttr::Stf) + 0.25 * q(PitAttr::Ctl) + 0.2 * q(PitAttr::Brk) +
                          0.15 * q(PitAttr::Cmd) + 0.1 * q(PitAttr::Sta);
        return std::max(v, pv) + 0.3 * std::min(v, pv);
    }
    return v;
}

// 오버롤(OVR, 40~99): 종합 가치를 팩 초기 모집단 기준의 고정 변환표로 바꾼다 (사용자 지정 분포, 15 §21).
// 모집단 = 프로 구단(1군 구단 소속) 소속선수, 육성·군 복무·독립 구단 제외 (OverallPopulation).
// 순위별 목표: 최상위 17명 92·91·90·89×2·88×3·87×3·86×3·85×3,
// 이후 누적 비율 7.5%까지 84→75, 17.7%까지 74→65, 54.7%까지 64→55, 나머지 54→40.
// 유니버스 생성 때 한 번 만들어 저장하고(고정 기준), 이후 능력치가 바뀌면 같은 기준으로 OVR 이 오르내린다.
bool Universe::InOverallPopulation(PlayerId id) const
{
    const Person& p = state.people[id.value];
    if (p.status != PlayerStatus::Active || p.developmental || !p.org.IsValid()) {
        return false;
    }
    return pack.teams[p.org.value].level == domain::TeamLevel::First;
}

void Universe::BuildOverallCurve()
{
    if (pack.ovrKnots.size() >= 40) { // 팩에 카드와 같은 기준선이 있으면 그것으로 고정 (cards/ovr_curve.json)
        state.ovrKnots = pack.ovrKnots;
        return;
    }
    std::vector<double> v;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const PlayerId id(static_cast<std::uint32_t>(i));
        if (InOverallPopulation(id)) {
            v.push_back(OverallKey(id));
        }
    }
    auto& ovrKnots = state.ovrKnots;
    ovrKnots.clear();
    if (v.size() < 40) {
        return;
    }
    std::sort(v.begin(), v.end(), std::greater<double>());
    static constexpr int kTop[] = {92, 91, 90, 89, 89, 88, 88, 88, 87, 87, 87, 86, 86, 86, 85, 85, 85};
    constexpr std::size_t kTopN = sizeof(kTop) / sizeof(kTop[0]);
    struct Band
    {
        double upto;
        double hi;
        double lo;
    };
    static constexpr Band kBands[] = {{0.075, 84.0, 75.0}, {0.177, 74.0, 65.0}, {0.547, 64.0, 55.0}, {1.0, 54.0, 40.0}};
    const double n = static_cast<double>(v.size());
    double from = static_cast<double>(kTopN) / n;
    std::vector<std::pair<double, double>> knots; // (가치, OVR), 가치 내림차순
    for (std::size_t r = 0; r < v.size(); ++r) {
        double ovr = 40.0;
        if (r < kTopN) {
            ovr = kTop[r];
        } else {
            const double f = (static_cast<double>(r) + 0.5) / n;
            double lo = from;
            for (const Band& b : kBands) {
                if (f <= b.upto || &b == &kBands[3]) {
                    const double t = std::clamp((f - lo) / std::max(1e-9, b.upto - lo), 0.0, 1.0);
                    ovr = b.hi - t * (b.hi - b.lo);
                    break;
                }
                lo = b.upto;
            }
        }
        if (!knots.empty() && std::abs(knots.back().first - v[r]) < 1e-12) {
            continue; // 같은 가치는 높은 순위의 OVR
        }
        knots.emplace_back(v[r], ovr);
    }
    std::reverse(knots.begin(), knots.end()); // 가치 오름차순
    ovrKnots = std::move(knots);
}

int Universe::OverallOf(double value) const
{
    const auto& ovrKnots = state.ovrKnots;
    if (ovrKnots.empty()) {
        return static_cast<int>(std::lround(std::clamp(value, 40.0, 99.0)));
    }
    const auto& k = ovrKnots;
    double ovr = 0.0;
    if (value <= k.front().first) {
        ovr = k.front().second - (k.front().first - value) * 0.8;
    } else if (value >= k.back().first) {
        // 최고점 위: 상위 17명 구간의 기울기로 연장
        const std::size_t ref = k.size() > 17 ? k.size() - 17 : 0;
        const double slope = (k.back().second - k[ref].second) / std::max(1e-6, k.back().first - k[ref].first);
        ovr = k.back().second + (value - k.back().first) * slope;
    } else {
        const auto it = std::lower_bound(k.begin(), k.end(), value, [](const auto& e, double x) { return e.first < x; });
        const auto& hi = *it;
        const auto& lo = *(it - 1);
        const double t = (value - lo.first) / std::max(1e-9, hi.first - lo.first);
        ovr = lo.second + t * (hi.second - lo.second);
    }
    return static_cast<int>(std::lround(std::clamp(ovr, 40.0, 99.0)));
}

// 가치가 같은 선수의 순서를 선수 번호로 정한다 (가치 단위 0.05 보다 훨씬 작은 차이)
double Universe::OverallKey(PlayerId id) const
{
    return PlayerValue(id) - static_cast<double>(id.value % 20000u) * 1e-6;
}

int Universe::Overall(PlayerId id) const
{
    return OverallOf(OverallKey(id));
}

std::vector<PlayerId> Universe::OrgPlayers(TeamId org) const
{
    std::vector<PlayerId> out;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (p.org == org && (p.status == PlayerStatus::Active || p.status == PlayerStatus::Military ||
                             p.status == PlayerStatus::Drafted)) {
            out.push_back(PlayerId(static_cast<std::uint32_t>(i)));
        }
    }
    return out;
}

// 야수의 투수 능력치: "미설정 = 생성 규칙의 하위값" (15 §5.1, 12 §6). 야수 등판에 쓴다.
void Universe::FillFielderPitching()
{
    for (domain::Player& pl : pack.players) {
        FillFielderPitching(pl);
    }
}

// 야수의 비상 투구 능력 (야수 등판용): 어깨 힘·정확도 기반, 직구만
void Universe::FillFielderPitching(domain::Player& pl) const
{
    const auto ff = pack.FindPitchType("FF");
    {
        if (pl.role != domain::RegisteredRole::Fielder || !pl.arsenal.empty()) {
            return;
        }
        const int arm = pl.Bat(BatAttr::ArmStr);
        const int acc = pl.Bat(BatAttr::ArmAcc);
        auto set = [&](PitAttr a, int v) { pl.pit[static_cast<std::size_t>(a)] = ClampAttr(v); };
        set(PitAttr::Ctl, 12 + acc / 5);
        set(PitAttr::Cmd, 10 + acc / 8);
        set(PitAttr::Stf, 8 + arm / 5);
        set(PitAttr::Sta, 15);
        set(PitAttr::Rec, 40);
        set(PitAttr::Brk, 8);
        set(PitAttr::Clu, 30);
        set(PitAttr::Hld, 15);
        set(PitAttr::Pfd, pl.Bat(BatAttr::FldHands) / 2);
        set(PitAttr::Dec, 10);
        set(PitAttr::VsL, 30);
        set(PitAttr::VsR, 30);
        pl.fastballKmh = 112.0 + 0.3 * arm;
        if (ff) {
            pl.arsenal.push_back(domain::PitchSkill{*ff, 20});
        }
    }
}

void Universe::InitPotentials(Person& p, const domain::Player& pl, int year, std::uint64_t key) const
{
    const int age = year - pl.birthYear;
    const double ageFactor =
        std::clamp((career.potAgeZero - age) / (career.potAgeZero - career.potAgeFull), 0.0, 1.0);
    const double head = career.potHeadroomMax * pl.Hidden(domain::HiddenAttr::Pot) / 100.0 * ageFactor;
    random::Rng rng(random::DeriveSeed(random::DeriveSeed(state.seed, "potential"), key));
    for (std::size_t i = 0; i < domain::kBatAttrCount; ++i) {
        const bool grows = !IsTendency(i) && pl.role != domain::RegisteredRole::Pitcher;
        p.potBat[i] = grows ? ClampAttr(p.baseBat[i] + head * rng.Uniform(0.5, 1.5)) : p.baseBat[i];
    }
    for (std::size_t i = 0; i < domain::kPitAttrCount; ++i) {
        const bool grows = pl.role != domain::RegisteredRole::Fielder;
        p.potPit[i] = grows ? ClampAttr(p.basePit[i] + head * rng.Uniform(0.5, 1.5)) : p.basePit[i];
    }
    p.potVelo = p.baseVelo + (pl.role != domain::RegisteredRole::Fielder ? head * 0.25 * rng.Uniform(0.5, 1.5) : 0.0);
}

Person Universe::MakePerson(std::size_t index, const data::InitialCareer& c, int year) const
{
    const domain::Player& pl = pack.players[index];
    Person p;
    p.military = c.military;
    p.org = c.org;
    p.developmental = c.developmental;
    if (c.military == data::MilitaryStatus::ServingSangmu || c.military == data::MilitaryStatus::ServingActive) {
        p.status = PlayerStatus::Military;
        p.enlist = Date::Parse(c.enlistDate).value_or(Date::FromYmd(year - 1, 12, 1));
        p.discharge = Date::Parse(c.dischargeDate).value_or(Date::FromYmd(year + 1, 6, 15));
    } else {
        p.status = c.org.IsValid() ? PlayerStatus::Active : PlayerStatus::FreeAgent;
    }
    p.serviceDays = c.serviceDays;
    p.uniform = c.uniformNumber;
    p.baseBat = pl.bat;
    p.basePit = pl.pit;
    p.baseVelo = pl.fastballKmh;
    p.morale = static_cast<int>(career.moraleBase);
    InitPotentials(p, pl, year, index);
    return p;
}

void Universe::InitPeople(int year)
{
    state.people.clear();
    state.people.reserve(pack.players.size());
    for (std::size_t i = 0; i < pack.players.size(); ++i) {
        const data::InitialCareer c = i < pack.careers.size() ? pack.careers[i] : data::InitialCareer{};
        state.people.push_back(MakePerson(i, c, year));
    }
    // 데이터 팩의 1군 로스터 = 시작 시점 1군 등록 선수
    for (TeamId t : pack.TopTeams()) {
        for (PlayerId id : pack.teams[t.value].roster) {
            Person& p = state.people[id.value];
            if (p.status == PlayerStatus::Active && p.org == t && !p.developmental) {
                p.registered = true;
                p.registeredSince = Date::FromYmd(year, 1, 1);
            }
        }
    }
    // 등번호가 없거나 겹치면 배정
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        Person& p = state.people[i];
        if (p.status == PlayerStatus::Active && p.org.IsValid()) {
            const PlayerId id(static_cast<std::uint32_t>(i));
            bool clash = false;
            for (std::size_t j = 0; j < i && p.uniform > 0; ++j) {
                clash = clash || (state.people[j].org == p.org && state.people[j].uniform == p.uniform &&
                                  state.people[j].status == PlayerStatus::Active);
            }
            if (p.uniform == 0 || clash) {
                p.uniform = FreeUniformNumber(p.org, pack.players[i].role == domain::RegisteredRole::Pitcher, id);
            }
        }
    }
}

int Universe::FreeUniformNumber(TeamId org, bool pitcher, PlayerId self) const
{
    std::set<int> used;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (i != self.value && p.org == org &&
            (p.status == PlayerStatus::Active || p.status == PlayerStatus::Drafted)) {
            used.insert(p.uniform);
        }
    }
    const auto it = state.retiredNumbers.find(org.value);
    if (it != state.retiredNumbers.end()) {
        used.insert(it->second.begin(), it->second.end());
    }
    const int start = pitcher ? 11 : 2;
    for (int n = start; n < 100; ++n) {
        if (used.count(n) == 0) {
            return n;
        }
    }
    for (int n = 1; n < start; ++n) {
        if (used.count(n) == 0) {
            return n;
        }
    }
    return 0; // 번호 소진 (육성선수 등은 세 자리 번호 — 0 = 미배정)
}

void Universe::ApplyEffective(PlayerId id)
{
    domain::Player& pl = pack.players[id.value];
    const Person& p = state.people[id.value];
    const double bonus = p.condition * career.conditionAttrPerPoint - p.rust;
    for (std::size_t i = 0; i < domain::kBatAttrCount; ++i) {
        pl.bat[i] = IsTendency(i) ? p.baseBat[i] : ClampAttr(p.baseBat[i] + bonus);
    }
    for (std::size_t i = 0; i < domain::kPitAttrCount; ++i) {
        double v = p.basePit[i] + bonus;
        if (i == static_cast<std::size_t>(PitAttr::Sta)) {
            v -= p.fatigue * career.fatigueStaPenalty;
        }
        pl.pit[i] = ClampAttr(v);
    }
    pl.fastballKmh = p.baseVelo + 0.2 * bonus;
}

void Universe::ApplyEffectiveAll()
{
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (p.status == PlayerStatus::Active || p.status == PlayerStatus::Military) {
            ApplyEffective(PlayerId(static_cast<std::uint32_t>(i)));
        }
    }
}

void Universe::RebuildRosters(Date today)
{
    std::map<std::uint32_t, TeamId> futuresOf; // 모구단 → 퓨처스 팀
    TeamId military;
    for (domain::Team& t : pack.teams) {
        t.roster.clear();
        if (t.level == domain::TeamLevel::Futures) {
            futuresOf[t.parent.value] = t.id;
        } else if (t.level == domain::TeamLevel::Military && !military.IsValid()) {
            military = t.id;
        }
    }
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        const PlayerId id(static_cast<std::uint32_t>(i));
        if (p.status == PlayerStatus::Military) {
            if (p.military == data::MilitaryStatus::ServingSangmu && military.IsValid() && !IsInjured(p, today)) {
                pack.teams[military.value].roster.push_back(id);
            }
            continue;
        }
        if (p.status != PlayerStatus::Active || !p.org.IsValid()) {
            continue;
        }
        const domain::Team& org = pack.teams[p.org.value];
        if (org.level == domain::TeamLevel::First) {
            if (p.registered) {
                pack.teams[p.org.value].roster.push_back(id); // 부상(단기) 선수도 로스터에는 남는다 (출전 불가 처리)
            } else if (!p.il.active && !IsInjured(p, today)) {
                const auto f = futuresOf.find(p.org.value);
                if (f != futuresOf.end()) {
                    pack.teams[f->second.value].roster.push_back(id);
                }
            }
        } else if (org.level == domain::TeamLevel::Independent && !IsInjured(p, today)) {
            pack.teams[p.org.value].roster.push_back(id);
        }
    }
}

bool Universe::DoubleheaderDay(TeamId team, Date date) const
{
    for (const LeagueSeason& ls : state.seasons) {
        for (const league::ScheduledGame& g : ls.schedule) {
            if (g.date == date && g.doubleheader != 0 && (g.away == team || g.home == team) &&
                g.status != league::GameStatus::Postponed) {
                return true;
            }
        }
    }
    return false;
}

std::vector<PlayerId> Universe::Unavailable(TeamId team, Date date, int gameEligibleMax) const
{
    const domain::Team& t = pack.teams[team.value];
    std::vector<PlayerId> out;
    int hitters = 0;
    for (PlayerId id : t.roster) {
        hitters += pack.players[id.value].role != domain::RegisteredRole::Pitcher ? 1 : 0;
    }
    int restingHitters = 0;
    for (PlayerId id : t.roster) {
        const Person& p = state.people[id.value];
        const domain::Player& pl = pack.players[id.value];
        if (IsInjured(p, date)) {
            out.push_back(id);
            continue;
        }
        if (pl.role == domain::RegisteredRole::Pitcher) {
            const bool tired = p.fatigue > career.fatigueAvailable;
            const bool pitchedToday = p.lastPitched == date;
            const bool threeInRow = p.pitchDayStreak >= 2 && p.lastPitched == date.AddDays(-1);
            if (tired || pitchedToday || threeInRow) {
                out.push_back(id);
            }
        } else {
            // 연속 선발 출전 휴식 (벤치에 대신할 야수가 충분할 때)
            const bool catcher = pl.primaryPosition == Position::Catcher;
            const double limit = catcher ? career.catcherRestAfterStarts : career.restAfterStarts;
            if (p.lastStart == date.AddDays(-1) && p.streakStarts >= limit && hitters - restingHitters > 11) {
                out.push_back(id);
                ++restingHitters;
            }
        }
    }
    // 긴급 투입: 출전 가능한 투수가 너무 적으면 덜 지친 투수부터 다시 쓴다
    int available = 0;
    std::vector<std::pair<int, PlayerId>> tired; // (피로, 선수)
    for (PlayerId id : t.roster) {
        if (pack.players[id.value].role != domain::RegisteredRole::Pitcher) {
            continue;
        }
        const bool out1 = std::find(out.begin(), out.end(), id) != out.end();
        if (!out1) {
            ++available;
        } else if (!IsInjured(state.people[id.value], date)) {
            const Person& p = state.people[id.value];
            tired.emplace_back(p.fatigue + (p.lastPitched == date ? 1000 : 0), id);
        }
    }
    std::stable_sort(tired.begin(), tired.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first || (a.first == b.first && a.second < b.second); });
    for (std::size_t k = 0; available < static_cast<int>(career.emergencyPitchersMin) && k < tired.size(); ++k) {
        out.erase(std::find(out.begin(), out.end(), tired[k].second));
        ++available;
    }
    // 1군 출전 가능 인원(28명) 초과분: 가장 지친 투수부터 경기 제외 선수로 지정
    const int playable = static_cast<int>(t.roster.size()) - static_cast<int>(out.size());
    if (playable > gameEligibleMax) {
        std::vector<std::pair<int, PlayerId>> cand;
        for (PlayerId id : t.roster) {
            if (std::find(out.begin(), out.end(), id) != out.end()) {
                continue;
            }
            const Person& p = state.people[id.value];
            const bool pitcher = pack.players[id.value].role == domain::RegisteredRole::Pitcher;
            // 지친 투수 > 야수 (가치 낮은 순)
            const int key = pitcher ? 100000 + p.fatigue * 10 : static_cast<int>(1000 - PlayerValue(id) * 10);
            cand.emplace_back(key, id);
        }
        std::stable_sort(cand.begin(), cand.end(),
                         [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
        for (int k = 0; k < playable - gameEligibleMax && k < static_cast<int>(cand.size()); ++k) {
            out.push_back(cand[static_cast<std::size_t>(k)].second);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

void Universe::AfterGameUsage(const GameRecord& rec, const std::vector<match::GameEvent>& events)
{
    for (const auto& u : rec.usage) {
        Person& p = state.people[u.pitcher.value];
        p.fatigue += u.pitches;
        if (p.lastPitched != rec.date) {
            p.pitchDayStreak = p.lastPitched == rec.date.AddDays(-1) ? p.pitchDayStreak + 1 : 1;
        }
        p.lastPitched = rec.date;
    }
    for (const auto& e : events) {
        if (e.type != match::EventType::LineupSet) {
            continue;
        }
        const auto& lu = std::get<match::LineupData>(e.data);
        for (std::size_t s = 0; s < 9; ++s) {
            if (lu.positions[s] == Position::Pitcher || !lu.order[s].IsValid()) {
                continue;
            }
            Person& p = state.people[lu.order[s].value];
            if (p.lastStart != rec.date) {
                p.streakStarts = p.lastStart == rec.date.AddDays(-1) ? p.streakStarts + 1 : 1;
            }
            p.lastStart = rec.date;
        }
    }
}

void Universe::AccrueServiceDays(Date today)
{
    const LeagueSeason* top = Season(0);
    if (top == nullptr || (top->phase != Phase::Regular && top->phase != Phase::Tiebreak)) {
        return;
    }
    const rules::RosterRules& R = TopRules().roster;
    for (Person& p : state.people) {
        if (p.status != PlayerStatus::Active) {
            continue;
        }
        bool credit = false;
        if (p.registered) {
            credit = true;
        } else if (p.il.active && p.ilCreditThisSeason < R.ilServiceCreditDays) {
            ++p.ilCreditThisSeason;
            credit = true;
        }
        if (credit && p.serviceThisSeason < R.serviceDaysPerSeason) {
            ++p.serviceThisSeason;
            ++p.serviceDays;
        }
        if (p.registered && p.duty.requiredDays > 0 && !p.duty.settled && p.org == p.duty.team) {
            ++p.duty.registeredDays;
        }
    }
    (void)today;
}

RosterView Universe::View(Date date, TeamId team) const
{
    return RosterView{pack, state, TopRules(), date, team.IsValid() && DoubleheaderDay(team, date)};
}

ValidationResult Universe::ValidateTransaction(const Transaction& t) const
{
    return Validate(t, View(t.date, t.team));
}

ValidationResult Universe::ApplyTransaction(Transaction t)
{
    if (t.date.Days() == 0) {
        t.date = state.date;
    }
    ValidationResult r = ValidateTransaction(t);
    if (!r.Ok()) {
        return r;
    }
    Mutate(t);
    Record(std::move(t));
    return r;
}

void Universe::Record(Transaction t)
{
    t.id = state.nextTxnId++;
    state.txns.push_back(std::move(t));
}

void Universe::Mutate(const Transaction& t)
{
    Person* p = t.player.IsValid() ? &state.people[t.player.value] : nullptr;
    const bool pitcher = p != nullptr && pack.players[t.player.value].role == domain::RegisteredRole::Pitcher;
    switch (t.type) {
    case TxnType::Register:
    case TxnType::IlActivate:
        p->registered = true;
        p->registeredSince = t.date;
        p->il = IlStint{};
        p->specialEntry = t.value == 1 ? t.date : Date();
        break;
    case TxnType::Deregister:
        p->registered = false;
        if (t.value != 1) { // 1 = 더블헤더 특별 엔트리 종료 (재등록 제한 없음)
            p->lastDeregistered = t.date;
        }
        p->il = IlStint{};
        p->specialEntry = Date();
        break;
    case TxnType::IlPlace:
        p->registered = false;
        p->il.active = true;
        p->il.start = t.date;
        p->il.days = t.value;
        p->il.earliestReturn = t.date.AddDays(t.value);
        p->il.extensions = 0;
        p->specialEntry = Date();
        break;
    case TxnType::IlExtend:
        p->il.earliestReturn = p->il.earliestReturn.AddDays(t.value);
        ++p->il.extensions;
        break;
    case TxnType::DevelopmentalConvert:
        p->developmental = false;
        break;
    case TxnType::Draft:
    case TxnType::SignDevelopmental:
        p->status = PlayerStatus::Drafted;
        p->org = t.team;
        p->developmental = t.type == TxnType::SignDevelopmental;
        break;
    case TxnType::Sign:
        p->status = p->status == PlayerStatus::Drafted ? PlayerStatus::Drafted : PlayerStatus::Active;
        p->org = t.team;
        p->unsignedYears = 0;
        p->econ.faFiled = false;
        if (p->status == PlayerStatus::Active) {
            p->uniform = FreeUniformNumber(t.team, pitcher, t.player);
        }
        if (!state.finance.empty()) {
            // 기본 계약: 그 시즌 (10월 이후면 다음 시즌) 최저 연봉. 외국인은 호출자가 덮어쓴다.
            const int year = t.date.Month() >= 10 ? t.date.Year() + 1 : t.date.Year();
            Contract c;
            c.type = ContractType::Reserve;
            c.startYear = year;
            c.endYear = year;
            c.signedYear = t.date.Year();
            c.team = t.team;
            c.salary = {std::max<Money>(MinSalary(year), t.value > 0 ? t.value : 0)};
            p->econ.contract = std::move(c);
        }
        break;
    case TxnType::Join:
        p->status = PlayerStatus::Active;
        p->uniform = FreeUniformNumber(p->org, pitcher, t.player);
        break;
    case TxnType::Release:
        p->status = PlayerStatus::FreeAgent;
        p->org = TeamId{};
        p->registered = false;
        p->il = IlStint{};
        p->developmental = false;
        p->unsignedYears = 0;
        p->uniform = 0;
        p->duty = DraftDuty{};
        p->econ.contract = Contract{}; // 잔여 연봉 지급 의무는 두지 않는다 (가정, 15 §22)
        p->econ.faFiled = false;
        break;
    case TxnType::SecondDraft:
        p->org = t.team;
        p->registered = false;
        p->il = IlStint{};
        p->uniform = FreeUniformNumber(t.team, pitcher, t.player);
        p->duty = DraftDuty{};
        p->econ.contract.team = t.team;
        if (t.value == 1 || t.value == 2) {
            const auto& D = TopRules().draft;
            p->duty.requiredDays = t.value == 1 ? D.secondDraftDuty1 : D.secondDraftDuty2;
            p->duty.deadlineYear = t.date.Year() + D.secondDraftDutySeasons;
            p->duty.team = t.team;
        }
        break;
    case TxnType::SangmuApply:
        p->sangmuApplied = true;
        break;
    case TxnType::SangmuAccept:
        p->sangmuAccepted = true;
        break;
    case TxnType::Enlist: {
        const auto& M = TopRules().military;
        p->status = PlayerStatus::Military;
        p->military = t.value == 1 ? data::MilitaryStatus::ServingSangmu : data::MilitaryStatus::ServingActive;
        p->registered = false;
        p->il = IlStint{};
        p->enlist = t.date;
        if (t.value == 1) {
            const int months = M.serviceMonths;
            p->discharge = Date::FromMmdd(t.date.Year() + (t.date.Month() + months - 1) / 12, M.dischargeMmdd);
        } else {
            const auto ymd = t.date.ToYmd();
            const int total = ymd.month - 1 + M.activeServiceMonths;
            p->discharge = Date::FromYmd(ymd.year + total / 12, total % 12 + 1, std::min(ymd.day, 28));
        }
        p->sangmuApplied = false;
        p->sangmuAccepted = false;
        p->econ.faFiled = false; // FA 신청 중 입대: 신청 철회 (복무 후 무소속)
        break;
    }
    case TxnType::Discharge:
        p->status = p->org.IsValid() ? PlayerStatus::Active : PlayerStatus::FreeAgent;
        if (p->military == data::MilitaryStatus::ServingActive) {
            p->rust = static_cast<int>(career.rustOnDischarge);
        }
        p->military = data::MilitaryStatus::Completed;
        if (p->status == PlayerStatus::Active) {
            p->uniform = FreeUniformNumber(p->org, pitcher, t.player);
        }
        break;
    case TxnType::Retire:
        p->status = PlayerStatus::Retired;
        p->registered = false;
        p->il = IlStint{};
        p->retiredYear = t.date.Year();
        p->org = TeamId{};
        p->duty = DraftDuty{};
        p->econ.contract = Contract{};
        p->econ.faFiled = false;
        break;
    case TxnType::SalaryContract:
    case TxnType::Arbitration:
    case TxnType::ContractExtend:
        break; // 계약 내용은 호출자가 SetContract 로 기록
    case TxnType::FaFile:
        p->status = PlayerStatus::FreeAgent;
        p->econ.faFrom = p->org;
        p->econ.faFiled = true;
        p->econ.faDays = 0;
        p->econ.serviceAtLastFa = p->serviceDays;
        ++p->econ.faCount;
        p->org = TeamId{};
        p->registered = false;
        p->il = IlStint{};
        p->uniform = 0;
        p->econ.contract = Contract{};
        break;
    case TxnType::FaSign:
        p->status = PlayerStatus::Active;
        p->org = t.team;
        p->econ.faFiled = false;
        p->unsignedYears = 0;
        p->uniform = FreeUniformNumber(t.team, pitcher, t.player);
        break;
    case TxnType::FaCompensation:
    case TxnType::Trade:
        p->org = t.team;
        p->registered = false;
        p->il = IlStint{};
        p->specialEntry = Date();
        p->uniform = FreeUniformNumber(t.team, pitcher, t.player);
        p->econ.contract.team = t.team;
        p->duty = DraftDuty{};
        break;
    case TxnType::Posting:
        p->status = PlayerStatus::Overseas;
        p->org = TeamId{};
        p->registered = false;
        p->il = IlStint{};
        p->uniform = 0;
        p->econ.contract = Contract{};
        break;
    case TxnType::OverseasReturn:
        p->status = t.team.IsValid() ? PlayerStatus::Active : PlayerStatus::FreeAgent;
        p->org = t.team;
        p->econ.faFiled = !t.team.IsValid();
        p->econ.faFrom = TeamId{};
        p->econ.faDays = 0;
        p->econ.serviceAtLastFa = p->serviceDays;
        if (t.team.IsValid()) {
            p->uniform = FreeUniformNumber(t.team, pitcher, t.player);
        }
        break;
    case TxnType::RetireNumber:
        state.retiredNumbers[t.team.value].push_back(t.value);
        break;
    case TxnType::HallOfFame:
        p->hallOfFame = true;
        break;
    case TxnType::StaffHire:
        for (Staff& s : state.staff) {
            if (s.id == static_cast<std::uint32_t>(t.value)) {
                s.team = t.team;
                s.hiredYear = t.date.Year();
                s.contractUntil = t.date.Year() + static_cast<int>(career.staffContractYears);
            }
        }
        break;
    case TxnType::StaffFire:
        for (Staff& s : state.staff) {
            if (s.id == static_cast<std::uint32_t>(t.value)) {
                s.team = TeamId{};
            }
        }
        break;
    case TxnType::DutyUnmet:
        p->duty.settled = true;
        break;
    case TxnType::PositionChange:
        pack.players[t.player.value].primaryPosition = static_cast<Position>(t.value);
        break;
    case TxnType::RoleChange:
        pack.players[t.player.value].role = static_cast<domain::RegisteredRole>(t.value);
        break;
    case TxnType::Count:
        break;
    }
}

PlayerId Universe::AddPlayer(domain::Player pl, Person person)
{
    const PlayerId id(static_cast<std::uint32_t>(pack.players.size()));
    pl.id = id;
    pack.playerIndex[pl.sourceId] = id.value;
    pack.players.push_back(std::move(pl));
    pack.careers.push_back(data::InitialCareer{});
    state.people.push_back(std::move(person));
    return id;
}

std::string Universe::MakeName(random::Rng& rng, domain::Origin origin) const
{
    const data::GeneratorPools& g = pack.generators;
    auto pick = [&](const std::vector<std::string>& v) -> std::string {
        return v.empty() ? std::string("?") : v[rng.NextBelow(static_cast<std::uint32_t>(v.size()))];
    };
    switch (origin) {
    case domain::Origin::Foreign: return pick(g.foreignGiven) + " " + pick(g.foreignFamily);
    case domain::Origin::AsiaQuota: return pick(g.asiaFamily) + " " + pick(g.asiaGiven);
    case domain::Origin::Domestic: break;
    }
    return pick(g.surnames) + pick(g.givenSyllables) + pick(g.givenSyllables);
}

} // namespace kbu::universe
