#include "kbu/universe/universe.hpp"

#include <algorithm>
#include <map>

// AI 구단 로스터 운영 (15 §9.3): 부상자 명단, 1군 등록·말소, 육성 전환, 더블헤더 특별 엔트리,
// 독립 구단·정원 미달 구단의 무소속 선수 영입. 모든 변경은 거래 관문을 거친다 (S6).
namespace kbu::universe {

using calendar::Date;
using domain::Position;

namespace {

bool IsPitcher(const domain::Player& pl)
{
    return pl.role == domain::RegisteredRole::Pitcher;
}

} // namespace

double Universe::RegistrationValue(PlayerId id) const
{
    const Person& p = state.people[id.value];
    return PlayerValue(id) + 0.3 * p.condition;
}

bool Universe::TryRegister(TeamId team, PlayerId id, Date today, const std::string& note)
{
    Transaction t;
    t.date = today;
    t.type = state.people[id.value].il.active ? TxnType::IlActivate : TxnType::Register;
    t.player = id;
    t.team = team;
    t.note = note;
    return ApplyTransaction(std::move(t)).Ok();
}

// 더블헤더 특별 엔트리: 다음 날 말소 (재등록 제한 없음)
void Universe::EndSpecialEntries(Date today)
{
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (!p.registered || p.specialEntry.Days() == 0 || p.specialEntry >= today) {
            continue;
        }
        Transaction t;
        t.date = today;
        t.type = TxnType::Deregister;
        t.player = PlayerId(static_cast<std::uint32_t>(i));
        t.team = p.org;
        t.value = 1;
        t.note = "더블헤더 특별 엔트리 종료";
        ApplyTransaction(std::move(t));
    }
}

void Universe::RosterAiDaily(Date today)
{
    const LeagueSeason* top = Season(0);
    if (top == nullptr) {
        return;
    }
    // 개막 2주 전부터 포스트시즌까지 운영 (비시즌에는 등록 상태를 유지)
    const bool active = top->phase == Phase::Regular || top->phase == Phase::Tiebreak ||
                        top->phase == Phase::Postseason ||
                        (top->phase == Phase::Preseason && !top->schedule.empty() &&
                         top->schedule.front().date - today <= 14);
    if (!active) {
        return;
    }
    for (TeamId t : pack.TopTeams()) {
        if (AiHandles(t, 0)) {
            RosterAiTeam(t, today);
            continue;
        }
        // 사용자 구단 (로스터 직접): 출전 가능한 1군 등록 선수가 모자라면 그날만 AI 가 보정 (경기 성립 보장)
        int pitchers = 0;
        int fielders = 0;
        for (PlayerId id : OrgPlayers(t)) {
            const Person& p = state.people[id.value];
            if (p.registered && !IsInjured(p, today)) {
                (pack.players[id.value].role == domain::RegisteredRole::Pitcher ? pitchers : fielders) += 1;
            }
        }
        if (pitchers < 10 || fielders < 12) {
            RosterAiTeam(t, today);
            notices.push_back(pack.teams[t.value].shortName + ": 1군 엔트리 부족 — 자동 보정 (투수 " + std::to_string(pitchers) +
                              ", 야수 " + std::to_string(fielders) + ")");
        }
    }
}

void Universe::RosterAiTeam(TeamId team, Date today)
{
    const rules::RosterRules& R = TopRules().roster;
    const bool dhDay = DoubleheaderDay(team, today);
    const EntryLimits lim = ComputeEntryLimits(R, today, false);
    std::vector<PlayerId> org = OrgPlayers(team);

    // 1. 부상 선수: 회복이 길면 부상자 명단, 짧으면 그대로 (출전만 불가)
    for (PlayerId id : org) {
        const Person& p = state.people[id.value];
        if (!p.registered || !IsInjured(p, today)) {
            continue;
        }
        const int remaining = p.injury.until - today;
        if (remaining < career.ilMinRemainingDays) {
            continue;
        }
        Transaction t;
        t.date = today;
        t.type = TxnType::IlPlace;
        t.player = id;
        t.team = team;
        t.value = remaining <= R.ilShortDays ? R.ilShortDays : (remaining <= R.ilMidDays ? R.ilMidDays : R.ilLongDays);
        t.note = p.injury.def >= 0 ? pack.injuries[static_cast<std::size_t>(p.injury.def)].nameKo : "";
        ApplyTransaction(std::move(t));
    }
    // 2. 부상자 명단 연장: 최소 기간이 지났는데 아직 부상 (연장 한도까지)
    for (PlayerId id : org) {
        const Person& p = state.people[id.value];
        if (!p.il.active || today < p.il.earliestReturn || !IsInjured(p, today) || p.il.extensions >= R.ilExtensions) {
            continue;
        }
        Transaction t;
        t.date = today;
        t.type = TxnType::IlExtend;
        t.player = id;
        t.team = team;
        t.value = std::max(1, std::min(p.il.days, p.injury.until - today));
        ApplyTransaction(std::move(t));
    }

    // 후보: 등록 가능한 선수 (가치 내림차순)
    auto candidates = [&]() {
        std::vector<std::pair<double, PlayerId>> c;
        for (PlayerId id : OrgPlayers(team)) {
            const Person& p = state.people[id.value];
            if (p.registered || p.status != PlayerStatus::Active || p.developmental || IsInjured(p, today)) {
                continue;
            }
            if (p.il.active && today < p.il.earliestReturn) {
                continue;
            }
            if (!p.il.active && p.lastDeregistered.Days() != 0 && today - p.lastDeregistered < R.reregisterDays) {
                continue;
            }
            c.emplace_back(RegistrationValue(id) + (p.il.active ? 5.0 : 0.0), id); // 부상 복귀 선수 우선
        }
        std::stable_sort(c.begin(), c.end(), [](const auto& a, const auto& b) {
            return a.first > b.first || (a.first == b.first && a.second < b.second);
        });
        return c;
    };
    auto registered = [&]() {
        std::vector<PlayerId> r;
        for (PlayerId id : OrgPlayers(team)) {
            if (state.people[id.value].registered) {
                r.push_back(id);
            }
        }
        return r;
    };
    auto countRole = [&](const std::vector<PlayerId>& v, bool pitchers) {
        return static_cast<int>(std::count_if(v.begin(), v.end(), [&](PlayerId id) {
            return IsPitcher(pack.players[id.value]) == pitchers;
        }));
    };
    auto countCatchers = [&](const std::vector<PlayerId>& v) {
        return static_cast<int>(std::count_if(v.begin(), v.end(), [&](PlayerId id) {
            return pack.players[id.value].primaryPosition == Position::Catcher && !IsInjured(state.people[id.value], today);
        }));
    };

    // 3. 빈자리 채우기: 투수 목표 인원·포수 최소 인원을 먼저 맞춘다
    for (int guard = 0; guard < 40; ++guard) {
        const std::vector<PlayerId> reg = registered();
        if (static_cast<int>(reg.size()) >= lim.active) {
            break;
        }
        const int pitchers = countRole(reg, true);
        const bool needCatcher = countCatchers(reg) < static_cast<int>(career.aiCatchersMin);
        const bool needPitcher = pitchers < static_cast<int>(career.aiPitchersTarget);
        const bool needHitter = static_cast<int>(reg.size()) - pitchers < lim.active - static_cast<int>(career.aiPitchersTarget);
        bool done = false;
        for (const auto& [v, id] : candidates()) {
            const domain::Player& pl = pack.players[id.value];
            if (needCatcher && pl.primaryPosition != Position::Catcher) {
                continue;
            }
            if (!needCatcher && needPitcher && !needHitter && !IsPitcher(pl)) {
                continue;
            }
            if (!needCatcher && needHitter && !needPitcher && IsPitcher(pl)) {
                continue;
            }
            if (TryRegister(team, id, today, "AI 등록")) {
                done = true;
                break;
            }
        }
        if (!done) {
            // 조건을 풀고 아무나
            for (const auto& [v, id] : candidates()) {
                if (TryRegister(team, id, today, "AI 등록")) {
                    done = true;
                    break;
                }
            }
        }
        if (!done) {
            break;
        }
    }

    // 4. 주간 교체 (휴식일 = 월요일): 퓨처스에서 잘하는 선수와 1군 약한 선수 맞교환
    if (static_cast<int>(today.GetWeekday()) == TopRules().season.restWeekday) {
        int swaps = 0;
        for (int guard = 0; guard < 10 && swaps < static_cast<int>(career.aiSwapsPerWeek); ++guard) {
            const auto cand = candidates();
            if (cand.empty()) {
                break;
            }
            const std::vector<PlayerId> reg = registered();
            // 같은 역할(투수/야수)의 가장 약한 등록 선수 (부상 선수 제외, 포수 최소 인원 유지)
            const PlayerId up = cand.front().second;
            const bool upPitcher = IsPitcher(pack.players[up.value]);
            std::pair<double, PlayerId> worst{1e9, PlayerId{}};
            for (PlayerId id : reg) {
                const domain::Player& pl = pack.players[id.value];
                if (IsPitcher(pl) != upPitcher || IsInjured(state.people[id.value], today)) {
                    continue;
                }
                if (pl.primaryPosition == Position::Catcher && countCatchers(reg) <= static_cast<int>(career.aiCatchersMin) &&
                    pack.players[up.value].primaryPosition != Position::Catcher) {
                    continue;
                }
                const double v = RegistrationValue(id);
                if (v < worst.first) {
                    worst = {v, id};
                }
            }
            if (!worst.second.IsValid() || cand.front().first < worst.first + career.aiSwapThreshold) {
                break;
            }
            Transaction down;
            down.date = today;
            down.type = TxnType::Deregister;
            down.player = worst.second;
            down.team = team;
            down.note = "AI 교체 말소";
            if (!ApplyTransaction(std::move(down)).Ok()) {
                break;
            }
            if (!TryRegister(team, up, today, "AI 교체 등록")) {
                break;
            }
            ++swaps;
        }
        // 육성선수 정식 전환: 1군급 기량이면
        if (today.ToYmd().month * 100 + today.ToYmd().day >= R.developmentalConvertMmdd) {
            for (PlayerId id : OrgPlayers(team)) {
                const Person& p = state.people[id.value];
                if (!p.developmental || p.status != PlayerStatus::Active) {
                    continue;
                }
                std::vector<PlayerId> reg = registered();
                double weakest = 1e9;
                for (PlayerId r : reg) {
                    weakest = std::min(weakest, RegistrationValue(r));
                }
                if (PlayerValue(id) < weakest + career.aiConvertMargin) {
                    continue;
                }
                Transaction t;
                t.date = today;
                t.type = TxnType::DevelopmentalConvert;
                t.player = id;
                t.team = team;
                ApplyTransaction(std::move(t));
            }
        }
    }

    // 5. 더블헤더 특별 엔트리 (투수 우선)
    if (dhDay) {
        const EntryLimits dh = ComputeEntryLimits(R, today, true);
        for (int k = static_cast<int>(registered().size()); k < dh.active; ++k) {
            bool done = false;
            for (const auto& [v, id] : candidates()) {
                if (!IsPitcher(pack.players[id.value]) || state.people[id.value].il.active) {
                    continue;
                }
                Transaction t;
                t.date = today;
                t.type = TxnType::Register;
                t.player = id;
                t.team = team;
                t.value = 1;
                t.note = "더블헤더 특별 엔트리";
                if (ApplyTransaction(std::move(t)).Ok()) {
                    done = true;
                    break;
                }
            }
            if (!done) {
                break;
            }
        }
    }
}

// 1월 1일: 독립 구단과 정원이 부족한 구단이 무소속 선수를 영입한다
void Universe::IndependentTeamAi(Date today)
{
    const int year = today.Year();
    auto freeAgents = [&]() {
        std::vector<std::pair<double, PlayerId>> v;
        for (std::size_t i = 0; i < state.people.size(); ++i) {
            const Person& p = state.people[i];
            if (p.status != PlayerStatus::FreeAgent || pack.players[i].origin != domain::Origin::Domestic) {
                continue; // 외국인 후보는 외국인 시장(한도·연봉 상한)으로만 계약한다 (docs/30)
            }
            const PlayerId id(static_cast<std::uint32_t>(i));
            v.emplace_back(PlayerValue(id) - 0.5 * std::max(0, Age(id, year) - 30), id);
        }
        std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) {
            return a.first > b.first || (a.first == b.first && a.second < b.second);
        });
        return v;
    };
    auto sign = [&](TeamId team, PlayerId id, const char* note) {
        Transaction t;
        t.date = today;
        t.type = TxnType::Sign;
        t.player = id;
        t.team = team;
        t.note = note;
        return ApplyTransaction(std::move(t)).Ok();
    };
    // 1군 구단: 소속 정원 최소 목표 (투수·야수 균형)
    for (TeamId t : pack.TopTeams()) {
        for (int guard = 0; guard < 30 && ContractedCount(state, t, true) < static_cast<int>(career.contractedMinTarget); ++guard) {
            int pitchers = 0;
            int total = 0;
            for (PlayerId id : OrgPlayers(t)) {
                if (state.people[id.value].status == PlayerStatus::Active) {
                    pitchers += IsPitcher(pack.players[id.value]) ? 1 : 0;
                    ++total;
                }
            }
            const bool wantPitcher = pitchers * 2 < total;
            bool done = false;
            for (const auto& [v, id] : freeAgents()) {
                if (IsPitcher(pack.players[id.value]) == wantPitcher && sign(t, id, "무소속 영입")) {
                    done = true;
                    break;
                }
            }
            if (!done) {
                break;
            }
        }
    }
    // 독립 구단
    for (const domain::Team& team : pack.teams) {
        if (team.level != domain::TeamLevel::Independent) {
            continue;
        }
        for (int guard = 0; guard < 40; ++guard) {
            int count = 0;
            int pitchers = 0;
            for (PlayerId id : OrgPlayers(team.id)) {
                if (state.people[id.value].status == PlayerStatus::Active) {
                    ++count;
                    pitchers += IsPitcher(pack.players[id.value]) ? 1 : 0;
                }
            }
            if (count >= static_cast<int>(career.independentRosterTarget)) {
                break;
            }
            const bool wantPitcher = pitchers * 2 < count;
            bool done = false;
            for (const auto& [v, id] : freeAgents()) {
                if (IsPitcher(pack.players[id.value]) == wantPitcher && sign(team.id, id, "독립 구단 입단")) {
                    done = true;
                    break;
                }
            }
            if (!done) {
                break;
            }
        }
    }
}

} // namespace kbu::universe
