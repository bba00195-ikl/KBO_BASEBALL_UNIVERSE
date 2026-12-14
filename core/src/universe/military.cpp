#include "kbu/universe/universe.hpp"

#include <algorithm>
#include <map>

// 군 복무: 상무 지원·선발·입대, 일반 입대, 전역 (05 §6, 15 §10.4).
namespace kbu::universe {

using calendar::Date;

namespace {

int Mmdd(Date d)
{
    const auto ymd = d.ToYmd();
    return ymd.month * 100 + ymd.day;
}

// 만 나이 (생일 기준)
int AgeOnDate(const domain::Player& pl, Date d)
{
    const auto ymd = d.ToYmd();
    int age = ymd.year - pl.birthYear;
    if (ymd.month < pl.birthMonth || (ymd.month == pl.birthMonth && ymd.day < pl.birthDay)) {
        --age;
    }
    return age;
}

} // namespace

void Universe::MilitaryEvents(Date today)
{
    if (Season(0) == nullptr) {
        return;
    }
    const rules::MilitaryRules& M = TopRules().military;
    const int mmdd = Mmdd(today);

    // 전역 (매일). 복귀로 소속선수 정원을 넘으면 구단이 가치 낮은 선수를 방출한다.
    std::vector<TeamId> returned;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (p.status != PlayerStatus::Military || today < p.discharge) {
            continue;
        }
        Transaction t;
        t.date = today;
        t.type = TxnType::Discharge;
        t.player = PlayerId(static_cast<std::uint32_t>(i));
        t.team = p.org;
        t.value = p.military == data::MilitaryStatus::ServingSangmu ? 1 : 0;
        if (ApplyTransaction(std::move(t)).Ok() && p.org.IsValid() &&
            std::find(returned.begin(), returned.end(), p.org) == returned.end()) {
            returned.push_back(p.org);
        }
    }
    for (TeamId team : returned) {
        if (pack.teams[team.value].level == domain::TeamLevel::First) {
            TrimContracted(team, today, TopRules().roster.contractedMax, "전역 복귀 정원 정리");
        }
    }

    // 상무 지원: 구단별 핵심 선수(가치 상위 N명)는 지원하지 않는다
    if (mmdd == M.applyMmdd) {
        for (TeamId team : pack.TopTeams()) {
            std::vector<PlayerId> org = OrgPlayers(team);
            std::vector<std::pair<double, PlayerId>> byValue;
            for (PlayerId id : org) {
                byValue.emplace_back(PlayerValue(id), id);
            }
            std::stable_sort(byValue.begin(), byValue.end(),
                             [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
            for (std::size_t r = 0; r < byValue.size(); ++r) {
                const PlayerId id = byValue[r].second;
                const Person& p = state.people[id.value];
                const domain::Player& pl = pack.players[id.value];
                if (p.status != PlayerStatus::Active || p.military != data::MilitaryStatus::Pending ||
                    pl.origin != domain::Origin::Domestic) {
                    continue;
                }
                const int age = AgeOnDate(pl, today);
                if (age < M.sangmuMinAge || age > M.sangmuMaxAge) {
                    continue;
                }
                // 핵심 선수는 늦출 수 있는 한 늦춘다 (지원 상한 나이에 다다르면 지원)
                if (r < static_cast<std::size_t>(career.sangmuCoreRank) && age < M.sangmuMaxAge) {
                    continue;
                }
                Transaction t;
                t.date = today;
                t.type = TxnType::SangmuApply;
                t.player = id;
                t.team = team;
                ApplyTransaction(std::move(t));
            }
        }
    }

    // 상무 최종 발표: 지원자 중 가치 순 (투수 비율 유지)
    if (mmdd == M.announceMmdd) {
        std::vector<std::pair<double, PlayerId>> pitchers;
        std::vector<std::pair<double, PlayerId>> fielders;
        for (std::size_t i = 0; i < state.people.size(); ++i) {
            const Person& p = state.people[i];
            if (!p.sangmuApplied || p.sangmuAccepted || p.military != data::MilitaryStatus::Pending) {
                continue;
            }
            const PlayerId id(static_cast<std::uint32_t>(i));
            // 선발 심사: 실력 + 체력검정 변동
            random::Rng rng = RngFor("sangmu", today, i);
            const double score = PlayerValue(id) + rng.Normal(0.0, 4.0);
            (pack.players[i].role == domain::RegisteredRole::Pitcher ? pitchers : fielders).emplace_back(score, id);
        }
        auto byScore = [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); };
        std::stable_sort(pitchers.begin(), pitchers.end(), byScore);
        std::stable_sort(fielders.begin(), fielders.end(), byScore);
        const auto slots = static_cast<std::size_t>(M.sangmuSlotsPerYear);
        const std::size_t nPit = std::min(pitchers.size(), static_cast<std::size_t>(slots * career.sangmuPitcherShare + 0.5));
        const std::size_t nFld = std::min(fielders.size(), slots - nPit);
        std::vector<PlayerId> accepted;
        for (std::size_t k = 0; k < nPit; ++k) {
            accepted.push_back(pitchers[k].second);
        }
        for (std::size_t k = 0; k < nFld; ++k) {
            accepted.push_back(fielders[k].second);
        }
        std::sort(accepted.begin(), accepted.end());
        for (PlayerId id : accepted) {
            Transaction t;
            t.date = today;
            t.type = TxnType::SangmuAccept;
            t.player = id;
            t.team = state.people[id.value].org;
            ApplyTransaction(std::move(t));
        }
        if (!accepted.empty()) {
            notices.push_back("상무 합격자 " + std::to_string(accepted.size()) + "명 발표");
        }
        // 불합격자: 지원 표시 해제 (다음 해 재지원 가능)
        for (Person& p : state.people) {
            if (p.sangmuApplied && !p.sangmuAccepted) {
                p.sangmuApplied = false;
            }
        }
    }

    // 입대: 상무 합격자 + 의무 나이 도달 미필자 (일반 복무)
    if (mmdd == M.enlistMmdd) {
        int sangmu = 0;
        int active = 0;
        for (std::size_t i = 0; i < state.people.size(); ++i) {
            const Person& p = state.people[i];
            const domain::Player& pl = pack.players[i];
            if (p.military != data::MilitaryStatus::Pending ||
                (p.status != PlayerStatus::Active && p.status != PlayerStatus::FreeAgent) ||
                pl.origin != domain::Origin::Domestic) {
                continue;
            }
            const int age = AgeOnDate(pl, today);
            const bool toSangmu = p.sangmuAccepted;
            // 상무 지원 나이를 넘긴 미필 선수: 가치가 낮으면 일반 입대, 의무 나이면 반드시
            const bool mandatory = age >= M.mandatoryAge;
            const bool lateLowValue = age >= career.activeDutyAge && age > M.sangmuMaxAge && PlayerValue(PlayerId(static_cast<std::uint32_t>(i))) < 55.0;
            if (!toSangmu && !mandatory && !lateLowValue) {
                continue;
            }
            Transaction t;
            t.date = today;
            t.type = TxnType::Enlist;
            t.player = PlayerId(static_cast<std::uint32_t>(i));
            t.team = p.org;
            t.value = toSangmu ? 1 : 0;
            if (ApplyTransaction(std::move(t)).Ok()) {
                (toSangmu ? sangmu : active) += 1;
            }
        }
        if (sangmu + active > 0) {
            notices.push_back("입대: 상무 " + std::to_string(sangmu) + "명, 일반 " + std::to_string(active) + "명");
        }
    }
}

} // namespace kbu::universe
