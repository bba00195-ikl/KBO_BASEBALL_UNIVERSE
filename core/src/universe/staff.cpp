#include "kbu/universe/universe.hpp"

#include <algorithm>
#include <map>

// 스태프: 감독·코치·트레이너·스카우트 생성, 경질·영입, 감독 성향 반영 (15 §10.5).
namespace kbu::universe {

using calendar::Date;

namespace {

constexpr StaffRole kTopRoles[] = {StaffRole::Manager,     StaffRole::PitchingCoach, StaffRole::HittingCoach,
                                   StaffRole::FieldingCoach, StaffRole::BatteryCoach, StaffRole::Trainer,
                                   StaffRole::Scout,       StaffRole::FuturesManager, StaffRole::FuturesCoach};

double Quality(const Staff& s)
{
    switch (s.role) {
    case StaffRole::Manager:
    case StaffRole::FuturesManager: return 0.6 * s.tactics + 0.4 * s.teaching;
    case StaffRole::Trainer: return s.medical;
    case StaffRole::Scout: return s.evaluation;
    default: return s.teaching;
    }
}

} // namespace

Staff Universe::MakeStaff(random::Rng& rng, StaffRole role, int year) const
{
    Staff s;
    s.id = 0;
    s.name = MakeName(rng, domain::Origin::Domestic);
    s.role = role;
    const bool manager = role == StaffRole::Manager || role == StaffRole::FuturesManager;
    s.birthYear = year - static_cast<int>(rng.Uniform(manager ? 42.0 : 34.0, manager ? 63.0 : 60.0));
    auto attr = [&]() { return static_cast<int>(rng.TruncNormal(50.0, 12.0, 20.0, 90.0) + 0.5); };
    s.teaching = attr();
    s.tactics = attr();
    s.medical = attr();
    s.evaluation = attr();
    s.aggression = rng.TruncNormal(0.5, 0.15, 0.1, 0.9);
    s.buntTendency = rng.TruncNormal(0.5, 0.15, 0.1, 0.9);
    s.quickHook = rng.TruncNormal(0.5, 0.15, 0.1, 0.9);
    return s;
}

void Universe::InitStaff(int year)
{
    state.staff.clear();
    state.nextStaffId = 0;
    random::Rng rng(random::DeriveSeed(state.seed, "staff-init"));
    for (TeamId t : pack.TopTeams()) {
        for (StaffRole role : kTopRoles) {
            Staff s = MakeStaff(rng, role, year);
            s.id = state.nextStaffId++;
            s.team = t;
            s.hiredYear = year - static_cast<int>(rng.NextBelow(3));
            s.contractUntil = year + static_cast<int>(rng.NextBelow(static_cast<std::uint32_t>(std::max(1.0, career.staffContractYears))));
            if (role == StaffRole::Manager) {
                // 시작 감독 성향 = 데이터 팩 값 (4단계 보정과 같은 출발점)
                const domain::ManagerProfile& m = pack.teams[t.value].manager;
                s.aggression = m.aggression;
                s.buntTendency = m.buntTendency;
                s.quickHook = m.quickHook;
            }
            state.staff.push_back(std::move(s));
        }
    }
    for (int k = 0; k < static_cast<int>(career.staffPoolMin); ++k) {
        Staff s = MakeStaff(rng, kTopRoles[static_cast<std::size_t>(k) % std::size(kTopRoles)], year);
        s.id = state.nextStaffId++;
        state.staff.push_back(std::move(s));
    }
}

// 감독 성향을 경기 엔진이 읽는 구단 프로필에 반영 (퓨처스 팀은 모구단의 퓨처스 감독)
void Universe::ApplyManagers()
{
    for (domain::Team& team : pack.teams) {
        TeamId org;
        StaffRole role = StaffRole::Manager;
        if (team.level == domain::TeamLevel::First) {
            org = team.id;
        } else if (team.level == domain::TeamLevel::Futures) {
            org = team.parent;
            role = StaffRole::FuturesManager;
        } else {
            continue;
        }
        for (const Staff& s : state.staff) {
            if (s.team == org && s.role == role && !s.retired) {
                team.manager.aggression = s.aggression;
                team.manager.buntTendency = s.buntTendency;
                team.manager.quickHook = s.quickHook;
                break;
            }
        }
    }
}

void Universe::StaffOffseason(Date today)
{
    const int year = today.Year();
    // 1군 최종 순위 (하위 팀 감독 경질 위험)
    std::map<std::uint32_t, int> rank;
    if (const auto it = state.prevSeasonOrder.find(0); it != state.prevSeasonOrder.end()) {
        for (std::size_t r = 0; r < it->second.size(); ++r) {
            rank[it->second[r].value] = static_cast<int>(r) + 1;
        }
    }
    const int nTop = static_cast<int>(pack.TopTeams().size());
    // 1. 은퇴 (무소속 고령 스태프)
    for (Staff& s : state.staff) {
        if (!s.retired && !s.team.IsValid() && year - s.birthYear >= career.staffRetireAge) {
            s.retired = true;
        }
    }
    // 2. 경질·계약 만료
    for (Staff& s : state.staff) {
        if (s.retired || !s.team.IsValid()) {
            continue;
        }
        random::Rng rng = RngFor("staff-fire", today, s.id);
        bool fire = s.contractUntil < year + 1 && rng.Bernoulli(0.5);
        if (s.role == StaffRole::Manager) {
            const auto r = rank.find(s.team.value);
            if (r != rank.end() && r->second > nTop - static_cast<int>(career.managerFireRank) &&
                rng.Bernoulli(career.managerFireChance)) {
                fire = true;
            }
        } else if (rng.Bernoulli(career.coachFireChance)) {
            fire = true;
        }
        if (year - s.birthYear >= career.staffRetireAge + 5) {
            fire = true;
        }
        if (!fire) {
            if (s.contractUntil < year + 1) {
                s.contractUntil = year + static_cast<int>(career.staffContractYears);
            }
            continue;
        }
        Transaction t;
        t.date = today;
        t.type = TxnType::StaffFire;
        t.team = s.team;
        t.value = static_cast<int>(s.id);
        t.note = std::string(StaffRoleKo(s.role)) + " " + s.name;
        if (s.role == StaffRole::Manager) {
            notices.push_back(pack.teams[s.team.value].nameKo + " 감독 " + s.name + " 교체");
        }
        Mutate(t);
        Record(std::move(t));
    }
    // 3. 후보 풀 보충 (은퇴 선수 출신 포함)
    random::Rng pool = RngFor("staff-pool", today, 0);
    std::vector<PlayerId> retiredThisYear;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (p.status == PlayerStatus::Retired && p.retiredYear == year) {
            retiredThisYear.push_back(PlayerId(static_cast<std::uint32_t>(i)));
        }
    }
    for (PlayerId id : retiredThisYear) {
        if (pool.Bernoulli(career.staffFromPlayerChance)) {
            Staff s = MakeStaff(pool, kTopRoles[1 + pool.NextBelow(5)], year);
            s.id = state.nextStaffId++;
            s.name = pack.players[id.value].nameKo;
            s.birthYear = pack.players[id.value].birthYear;
            s.formerPlayer = id;
            state.staff.push_back(std::move(s));
        }
    }
    auto freeCount = [&]() {
        return std::count_if(state.staff.begin(), state.staff.end(),
                             [](const Staff& s) { return !s.retired && !s.team.IsValid(); });
    };
    while (freeCount() < static_cast<std::ptrdiff_t>(career.staffPoolMin)) {
        Staff s = MakeStaff(pool, kTopRoles[pool.NextBelow(static_cast<std::uint32_t>(std::size(kTopRoles)))], year);
        s.id = state.nextStaffId++;
        state.staff.push_back(std::move(s));
    }
    // 4. 빈자리 영입 (구단 ID 순, 역할 순, 후보 중 능력 최고)
    for (TeamId t : pack.TopTeams()) {
        for (StaffRole role : kTopRoles) {
            const bool filled = std::any_of(state.staff.begin(), state.staff.end(), [&](const Staff& s) {
                return s.team == t && s.role == role && !s.retired;
            });
            if (filled) {
                continue;
            }
            const Staff* best = nullptr;
            for (const Staff& s : state.staff) {
                // 역할이 달라도 영입 가능 (코치 → 감독 승격 등), 같은 역할 우선
                if (s.retired || s.team.IsValid()) {
                    continue;
                }
                const double q = Quality(s) + (s.role == role ? 10.0 : 0.0);
                if (best == nullptr || q > Quality(*best) + (best->role == role ? 10.0 : 0.0)) {
                    best = &s;
                }
            }
            if (best == nullptr) {
                continue;
            }
            const std::uint32_t sid = best->id;
            for (Staff& s : state.staff) {
                if (s.id == sid) {
                    s.role = role;
                }
            }
            Transaction h;
            h.date = today;
            h.type = TxnType::StaffHire;
            h.team = t;
            h.value = static_cast<int>(sid);
            h.note = std::string(StaffRoleKo(role));
            if (role == StaffRole::Manager) {
                notices.push_back(pack.teams[t.value].nameKo + " 새 감독 선임");
            }
            Mutate(h);
            Record(std::move(h));
        }
    }
}

} // namespace kbu::universe
