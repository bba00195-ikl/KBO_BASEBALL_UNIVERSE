#include "kbu/domain/uniform.hpp"
#include "kbu/base/assert.hpp"
#include "kbu/detmath/detmath.hpp"
#include "kbu/universe/universe.hpp"

#include <algorithm>
#include <cmath>
#include <map>

// 선수 생애: 컨디션·사기·피로, 성장·노화, 부상, 은퇴·명예 (15 §10).
namespace kbu::universe {

using calendar::Date;
using domain::BatAttr;
using domain::HiddenAttr;
using domain::PitAttr;
using domain::Position;
namespace dm = kbu::detmath;

namespace {

// 노화 그룹: 0 속도, 1 힘, 2 기술, 3 지능, 4 체력, -1 성향(변화 없음) (15 §10.2)
constexpr std::array<int, domain::kBatAttrCount> kBatGroup = {
    2, 2, 1, 1, 3, 3, 0, 3, 0, 0, 2, 0, 1, 2, 2, -1, -1, 2, 1, 3,
};
constexpr std::array<int, domain::kPitAttrCount> kPitGroup = {
    2, 3, 1, 4, 4, 2, 3, 2, 0, 2, 2, 2,
};

int StochasticRound(double v, random::Rng& rng)
{
    const double f = std::floor(v);
    return static_cast<int>(f) + (rng.NextDouble01() < v - f ? 1 : 0);
}

std::uint8_t ClampAttr(int v)
{
    return static_cast<std::uint8_t>(std::clamp(v, domain::kAttrMin, 99));
}

data::InjuryCause ToCause(match::InjuryCauseCode c)
{
    switch (c) {
    case match::InjuryCauseCode::Pitching: return data::InjuryCause::Pitching;
    case match::InjuryCauseCode::HitByPitch: return data::InjuryCause::HitByPitch;
    case match::InjuryCauseCode::Fielding: return data::InjuryCause::Fielding;
    case match::InjuryCauseCode::Running: return data::InjuryCause::Running;
    }
    return data::InjuryCause::NonGame;
}

} // namespace

double Universe::CoachTeaching(TeamId org, StaffRole role) const
{
    for (const Staff& s : state.staff) {
        if (s.team == org && s.role == role && !s.retired) {
            return s.teaching;
        }
    }
    return 50.0;
}

// 선수별 부상 배율: 내구성·나이·피로·재발 위험 (15 §10.3)
double Universe::InjuryMultiplier(PlayerId id, Date today) const
{
    const Person& p = state.people[id.value];
    const domain::Player& pl = pack.players[id.value];
    const double dur = (pl.Hidden(HiddenAttr::Dur) - 50) / 50.0;
    double m = dm::Exp(-career.injuryDurCoef * dur);
    const int age = Age(id, today.Year());
    m *= 1.0 + career.injuryAgeCoef * std::max(0, age - 30);
    if (pl.role == domain::RegisteredRole::Pitcher) {
        m *= 1.0 + career.injuryFatigueCoef * p.fatigue / 100.0;
    } else {
        m *= 1.0 + career.injuryFatigueCoef * std::max(0, p.streakStarts - 6) / 10.0;
    }
    if (p.lastInjuryDef >= 0 && p.lastInjuryEnd.Days() != 0 &&
        today - p.lastInjuryEnd < static_cast<int>(career.reinjuryWindowDays)) {
        m *= 1.0 + pack.injuries[static_cast<std::size_t>(p.lastInjuryDef)].reinjuryRisk;
    }
    return m;
}

match::InjuryRates Universe::GameInjuryRates(const match::GameSetup& setup, Date date) const
{
    match::InjuryRates r;
    if (pack.injuries.empty()) {
        return r;
    }
    r.enabled = true;
    r.hitByPitch = career.injuryHbpChance;
    r.runningPerPlay = career.injuryRunningPerPa;
    r.fieldingPerBip = career.injuryFieldingPerBip;
    r.pitchingPerPitch = career.injuryPitchingPerPitch;
    r.pitchingFatigueMult = career.injuryPitchingFatigueMult;
    for (const TeamId t : {setup.away.team, setup.home.team}) {
        for (PlayerId id : pack.teams[t.value].roster) {
            r.multiplier.emplace_back(id, InjuryMultiplier(id, date));
        }
    }
    std::sort(r.multiplier.begin(), r.multiplier.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    return r;
}

void Universe::DailyCareer(Date today)
{
    // 팀 승률 (사기)
    std::map<std::uint32_t, double> winPct;
    if (const LeagueSeason* top = Season(0); top != nullptr && top->phase != Phase::Preseason) {
        for (const auto& row : Standings(0)) {
            const int g = row.wins + row.losses;
            winPct[row.team.value] = g > 0 ? static_cast<double>(row.wins) / g : 0.5;
        }
    }
    // 1군급 기준: 구단별 등록 선수 가치 하위값
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        Person& p = state.people[i];
        if (p.status != PlayerStatus::Active && p.status != PlayerStatus::Military) {
            continue;
        }
        const PlayerId id(static_cast<std::uint32_t>(i));
        const domain::Player& pl = pack.players[i];
        // 부상 경과
        if (p.injury.def >= 0 && today >= p.injury.until) {
            p.lastInjuryEnd = p.injury.until;
            p.lastInjuryDef = p.injury.def;
            p.injury = Injury{};
        }
        // 투수 피로 회복
        if (p.fatigue > 0) {
            const double rec =
                career.fatigueRecoveryBase + career.fatigueRecoveryRecCoef * (p.basePit[static_cast<std::size_t>(PitAttr::Rec)] - 50);
            p.fatigue = std::max(0, p.fatigue - static_cast<int>(std::max(1.0, rec)));
        }
        if (p.lastPitched.Days() != 0 && today - p.lastPitched > 1) {
            p.pitchDayStreak = 0;
        }
        if (p.lastStart.Days() != 0 && today - p.lastStart > 1) {
            p.streakStarts = 0;
        }
        // 감각 저하 회복
        if (p.rust > 0 && p.discharge.Days() != 0 && career.rustRecoveryDays > 0 &&
            (today - p.discharge) > 0 && (today - p.discharge) % static_cast<int>(career.rustRecoveryDays) == 0) {
            --p.rust;
        }
        // 컨디션·사기 (15 §10.1)
        random::Rng rng = RngFor("condition", today, i);
        double dMorale = career.moraleRevert * (career.moraleBase - p.morale);
        if (p.status == PlayerStatus::Active && p.org.IsValid()) {
            if (p.registered) {
                dMorale += career.moralePlayDaily;
                const auto w = winPct.find(p.org.value);
                if (w != winPct.end()) {
                    dMorale += career.moraleTeamWinCoef * (w->second - 0.5);
                }
            } else if (!p.developmental && !IsInjured(p, today) && PlayerValue(id) >= 60.0) {
                dMorale += career.moraleBenchDaily; // 1군급인데 퓨처스
            }
        }
        p.morale = std::clamp(p.morale + StochasticRound(dMorale, rng), 0, 100);
        const double target = (p.morale - career.moraleBase) * career.moraleToCondition;
        const double dCond = career.conditionRevert * (target - p.condition) + rng.Normal(0.0, career.conditionSd);
        p.condition = std::clamp(p.condition + StochasticRound(dCond, rng), -10, 10);
        (void)pl;
    }
    NonGameInjuries(today);
}

void Universe::NonGameInjuries(Date today)
{
    if (pack.injuries.empty()) {
        return;
    }
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (p.status != PlayerStatus::Active || IsInjured(p, today)) {
            continue;
        }
        const PlayerId id(static_cast<std::uint32_t>(i));
        random::Rng rng = RngFor("injury-daily", today, i);
        if (rng.Bernoulli(dm::Clamp(career.injuryNonGameDaily * InjuryMultiplier(id, today), 0.0, 0.2))) {
            InflictInjury(id, p.org, data::InjuryCause::NonGame, today, false, rng);
        }
    }
}

void Universe::InflictInjury(PlayerId id, TeamId team, data::InjuryCause cause, Date today, bool inGame,
                             random::Rng& rng)
{
    Person& p = state.people[id.value];
    const domain::Player& pl = pack.players[id.value];
    const bool pitcher = pl.role == domain::RegisteredRole::Pitcher;
    std::vector<double> w;
    for (const data::InjuryDef& d : pack.injuries) {
        const bool ok = d.cause == cause && !(d.pitcherOnly && !pitcher) && !(d.fielderOnly && pitcher);
        w.push_back(ok ? d.weight : 0.0);
    }
    double total = 0.0;
    for (double x : w) {
        total += x;
    }
    if (total <= 0.0) {
        return;
    }
    const auto di = static_cast<std::size_t>(rng.Categorical(w));
    const data::InjuryDef& def = pack.injuries[di];
    // 회복 일수: 로그 균등 분포 × 트레이너 보정
    const double lo = dm::Log(std::max(1, def.minDays));
    const double hi = dm::Log(std::max(def.minDays, def.maxDays));
    double days = dm::Exp(rng.Uniform(lo, hi));
    const TeamId org = p.org.IsValid() ? p.org : team;
    days *= 1.0 - career.trainerCoef * (CoachTeaching(org, StaffRole::Trainer) - 50.0) / 50.0;
    const int nDays = std::max(1, static_cast<int>(std::floor(days + 0.5)));
    const Date until = today.AddDays(inGame ? nDays : nDays);
    if (IsInjured(p, today)) {
        if (until > p.injury.until) { // 더 긴 부상이면 갱신
            p.injury.until = until;
            p.injury.def = static_cast<int>(di);
        }
    } else {
        p.injury = Injury{static_cast<int>(di), today, until, inGame};
    }
    ++p.injuryCount;
    // 영구 손상 (잠재 상한·기본값 감소)
    if (def.permanentChance > 0.0 && rng.Bernoulli(def.permanentChance)) {
        for (const std::string& key : def.permanentAttrs) {
            if (const auto b = domain::ParseBatAttr(key)) {
                const auto k = static_cast<std::size_t>(*b);
                p.potBat[k] = ClampAttr(p.potBat[k] - def.permanentLoss);
                p.baseBat[k] = std::min(p.baseBat[k], p.potBat[k]);
            } else if (const auto q = domain::ParsePitAttr(key)) {
                const auto k = static_cast<std::size_t>(*q);
                p.potPit[k] = ClampAttr(p.potPit[k] - def.permanentLoss);
                p.basePit[k] = std::min(p.basePit[k], p.potPit[k]);
            } else if (key == "VELO") {
                p.potVelo -= def.permanentLoss * 0.5;
                p.baseVelo = std::min(p.baseVelo, p.potVelo);
            }
        }
    }
    state.injuryLog.push_back(InjuryRecord{id, org, static_cast<int>(di), today, until, inGame});
    if (org.IsValid() && pack.teams[org.value].level == domain::TeamLevel::First && nDays >= 7) {
        notices.push_back("부상: " + pack.teams[org.value].shortName + " " + pl.nameKo + " — " + def.nameKo + " (" +
                          std::to_string(nDays) + "일)");
    }
}

void Universe::ProcessInGameInjuries(const GameRecord& rec, const std::vector<match::GameEvent>& events)
{
    std::uint64_t k = 0;
    for (const match::GameEvent& e : events) {
        if (e.type != match::EventType::Injury) {
            continue;
        }
        const auto& d = std::get<match::InjuryData>(e.data);
        random::Rng rng = RngFor("injury-game", rec.date, static_cast<std::uint64_t>(rec.id.value) * 64 + k++);
        InflictInjury(d.player, d.team == match::kAway ? rec.away : rec.home, ToCause(d.cause), rec.date, true, rng);
    }
}

// 성장·노화 (15 §10.2). share = 이번 적용분이 연간 성장에서 차지하는 몫.
void Universe::GrowPlayer(PlayerId id, int year, double share, bool aging, random::Rng& rng)
{
    Person& p = state.people[id.value];
    domain::Player& pl = pack.players[id.value];
    const int age = year - pl.birthYear;
    const double wrk = (pl.Hidden(HiddenAttr::Wrk) - 50) / 50.0;
    const bool activeDuty = p.status == PlayerStatus::Military && p.military == data::MilitaryStatus::ServingActive;

    // 성장 속도
    double rate = 0.0;
    if (age < career.growthEndAge && !activeDuty) {
        rate = career.growthRateMax *
               std::clamp((career.growthEndAge - age) / (career.growthEndAge - career.growthStartAge), 0.0, 1.0);
        rate *= std::max(0.2, 1.0 + career.workEthicCoef * wrk);
        const double play = std::min(1.0, p.serviceThisSeason / 100.0);
        rate *= 1.0 + career.playTimeCoef * play;
        const bool pitcher = pl.role == domain::RegisteredRole::Pitcher;
        StaffRole coach = pitcher ? StaffRole::PitchingCoach : StaffRole::HittingCoach;
        if (!p.registered) {
            coach = StaffRole::FuturesCoach;
        }
        const double teaching = p.org.IsValid() ? CoachTeaching(p.org, coach) : 45.0;
        rate *= std::max(0.2, 1.0 + career.coachCoef * (teaching - 50.0) / 50.0);
        if (IsYoungProspect(id, year)) {
            rate *= career.youngGrowthMult; // 저 OVR 신인급은 성장 폭 확대 (2026-12-15 사용자 지시)
        }
    }
    // 노화 하락 (그룹별 시작 나이)
    const double starts[5] = {career.declineStartSpeed, career.declineStartPower, career.declineStartSkill,
                              career.declineStartIntel, career.declineStartStamina};
    auto decline = [&](int group) -> double {
        if (!aging || group < 0) {
            return 0.0;
        }
        double d = std::max(0.0, (age - starts[group] + 1.0) * career.declineBase);
        d = std::min(d, career.declineCap);
        if (d > 0.0) {
            d *= std::max(0.3, 1.0 - career.declineWrkCoef * wrk);
            d *= 1.0 + career.declineInjuryCoef * p.injuryCount;
        }
        if (activeDuty) {
            d += career.activeDutyDecline;
        }
        return d;
    };
    const double groupDecline[5] = {decline(0), decline(1), decline(2), decline(3), decline(4)};
    auto apply = [&](std::uint8_t& base, std::uint8_t& pot, int group) {
        if (group < 0) {
            return;
        }
        const double gain = std::max(0, pot - base) * rate * share + rng.Normal(0.0, career.growthNoiseSd * share);
        const double loss = groupDecline[group] > 0.0 ? groupDecline[group] + rng.Normal(0.0, career.declineNoiseSd) : 0.0;
        const int delta = StochasticRound(gain - std::max(0.0, loss), rng);
        const int newBase = std::clamp(base + delta, domain::kAttrMin, std::max<int>(pot, base));
        base = ClampAttr(newBase);
        if (loss > 0.0) { // 노화는 상한도 낮춘다
            pot = ClampAttr(std::max<int>(base, pot - StochasticRound(loss, rng)));
        }
    };
    const bool batGrows = pl.role != domain::RegisteredRole::Pitcher;
    const bool pitGrows = pl.role != domain::RegisteredRole::Fielder;
    for (std::size_t k = 0; k < domain::kBatAttrCount; ++k) {
        if (batGrows) {
            apply(p.baseBat[k], p.potBat[k], kBatGroup[k]);
        }
    }
    const int stfBefore = p.basePit[static_cast<std::size_t>(PitAttr::Stf)];
    for (std::size_t k = 0; k < domain::kPitAttrCount; ++k) {
        if (pitGrows) {
            apply(p.basePit[k], p.potPit[k], kPitGroup[k]);
        }
    }
    if (pitGrows) {
        const int dStf = p.basePit[static_cast<std::size_t>(PitAttr::Stf)] - stfBefore;
        p.baseVelo = std::min(std::max(p.potVelo, p.baseVelo), p.baseVelo + dStf * career.veloPerPowerPoint);
        if (dStf < 0) {
            p.potVelo = std::max(p.baseVelo, p.potVelo + dStf * career.veloPerPowerPoint);
        }
    }
    if (!aging) {
        return;
    }
    // ---- 연간 이벤트 ----
    // 수비 숙련도: 주 포지션은 젊을 때 조금씩 오르고 나이 들면 내려간다
    if (batGrows && pl.primaryPosition != Position::DesignatedHitter) {
        auto& skill = pl.positionSkill[domain::PositionIndex(pl.primaryPosition)];
        if (age <= career.positionChangeMaxAge && skill < 80) {
            skill = ClampAttr(skill + StochasticRound(career.positionChangeGain * rate / std::max(1e-9, career.growthRateMax), rng));
        } else if (groupDecline[0] > 0.0) {
            skill = ClampAttr(skill - StochasticRound(groupDecline[0] * 0.5, rng));
        }
    }
    // 각성·정체 (잠재 상한 변화)
    if (age < career.growthEndAge) {
        double potMult = 1.0;
        if (rng.Bernoulli(career.breakoutChance)) {
            potMult = career.breakoutMult;
            if (p.org.IsValid()) {
                notices.push_back("각성: " + pl.nameKo);
            }
        } else if (rng.Bernoulli(career.stagnationChance)) {
            potMult = career.stagnationMult;
        }
        if (potMult != 1.0) {
            for (std::size_t k = 0; k < domain::kBatAttrCount; ++k) {
                if (batGrows && kBatGroup[k] >= 0) {
                    p.potBat[k] = ClampAttr(p.baseBat[k] + static_cast<int>((p.potBat[k] - p.baseBat[k]) * potMult + 0.5));
                }
            }
            for (std::size_t k = 0; k < domain::kPitAttrCount; ++k) {
                if (pitGrows) {
                    p.potPit[k] = ClampAttr(p.basePit[k] + static_cast<int>((p.potPit[k] - p.basePit[k]) * potMult + 0.5));
                }
            }
        }
    }
    // 새 구종 습득 (젊은 투수)
    if (pitGrows && pl.role == domain::RegisteredRole::Pitcher && age <= career.learnPitchMaxAge &&
        rng.Bernoulli(career.learnPitchChance) && pl.arsenal.size() < 6) {
        std::vector<std::uint16_t> cand;
        for (std::size_t t = 0; t < pack.pitchTypes.size(); ++t) {
            const bool has = std::any_of(pl.arsenal.begin(), pl.arsenal.end(),
                                         [&](const domain::PitchSkill& s) { return s.typeIndex == t; });
            if (!has) {
                cand.push_back(static_cast<std::uint16_t>(t));
            }
        }
        if (!cand.empty()) {
            const std::uint16_t t = cand[rng.NextBelow(static_cast<std::uint32_t>(cand.size()))];
            pl.arsenal.push_back(domain::PitchSkill{t, static_cast<int>(career.learnPitchStart)});
        }
    }
    // 보유 구종 숙련도
    for (auto& s : pl.arsenal) {
        if (age < career.growthEndAge && pitGrows) {
            s.proficiency = ClampAttr(s.proficiency + StochasticRound(2.0 * rate / std::max(1e-9, career.growthRateMax), rng));
        } else if (groupDecline[2] > 0.0) {
            s.proficiency = ClampAttr(s.proficiency - StochasticRound(groupDecline[2] * 0.5, rng));
        }
    }
}

void Universe::MonthlyGrowth(Date today)
{
    const double share = career.inSeasonGrowthShare / 6.0; // 4~9월
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (p.status != PlayerStatus::Active && p.status != PlayerStatus::Military) {
            continue;
        }
        random::Rng rng = RngFor("growth-month", today, i);
        GrowPlayer(PlayerId(static_cast<std::uint32_t>(i)), today.Year(), share, false, rng);
    }
}

bool Universe::IsYoungProspect(PlayerId id, int year) const
{
    const domain::Player& pl = pack.players[id.value];
    const int entry = pl.entryYear > 0 ? pl.entryYear : year;
    return year - entry + 1 <= static_cast<int>(career.youngMaxYears) && Overall(id) <= static_cast<int>(career.youngMaxOvr);
}

// 월간 성적 반영 (15 §24): 지난달 성적이 '능력치로 기대되는 성적'보다 좋으면 능력치가 오르고 나쁘면 내린다.
// 리그·월별로 지표와 능력치를 각각 표준화하고, 지표를 능력치로 회귀한 잔차만 쓴다
// (잔차 평균 0 → 리그 전체가 부풀거나 스타가 평균으로 끌려 내려가지 않음). 영구 반영, 상한(잠재)도 따라 오른다.
void Universe::MonthlyForm(Date today)
{
    const int month = today.Month() - 1;
    if (month < 3 || month > 11) {
        return;
    }
    const std::size_t sp = static_cast<std::size_t>(stats::Split::MonthFirst) + static_cast<std::size_t>(month - 3);
    const int year = today.Year();

    struct Sample
    {
        std::uint32_t id;
        double n;    // 타석 (상대 타자)
        double perf; // 지표 (클수록 좋게)
        double rate; // 능력치
    };
    // 지표 하나: 표준화 → 회귀 잔차 → 능력치 변화
    auto adjust = [&](std::vector<Sample>& s, bool batting, const std::vector<std::size_t>& attrs, double weight) {
        if (s.size() < 8) {
            return;
        }
        double mp = 0, mr = 0;
        for (const Sample& x : s) {
            mp += x.perf;
            mr += x.rate;
        }
        mp /= static_cast<double>(s.size());
        mr /= static_cast<double>(s.size());
        double vp = 0, vr = 0, cv = 0;
        for (const Sample& x : s) {
            vp += (x.perf - mp) * (x.perf - mp);
            vr += (x.rate - mr) * (x.rate - mr);
            cv += (x.perf - mp) * (x.rate - mr);
        }
        if (vp <= 1e-12 || vr <= 1e-12) {
            return;
        }
        const double sp2 = std::sqrt(vp / static_cast<double>(s.size()));
        const double sr = std::sqrt(vr / static_cast<double>(s.size()));
        const double slope = cv / std::sqrt(vp * vr); // 표준화 지표 ~ 표준화 능력치 (상관계수)
        for (const Sample& x : s) {
            const PlayerId id(x.id);
            Person& p = state.people[id.value];
            const double res = (x.perf - mp) / sp2 - slope * (x.rate - mr) / sr;
            const double rel = x.n / (x.n + career.formRelK);
            const double mult = IsYoungProspect(id, year) ? career.youngFormMult : 1.0;
            const double step = std::clamp(career.formGain * weight * mult * rel * res, -career.formMaxStep * mult,
                                           career.formMaxStep * mult);
            random::Rng rng = RngFor(batting ? "form-bat" : "form-pit", today, id.value * 16u + attrs.front());
            const int d = StochasticRound(step, rng);
            if (d == 0) {
                continue;
            }
            for (std::size_t k : attrs) {
                std::uint8_t& base = batting ? p.baseBat[k] : p.basePit[k];
                std::uint8_t& pot = batting ? p.potBat[k] : p.potPit[k];
                // 상한(잠재)도 같은 만큼 움직인다: 오르면 상한 돌파, 내리면 성장으로 바로 되돌아가지 않음 (대칭 → 리그 평균 유지)
                base = ClampAttr(base + d);
                pot = ClampAttr(std::max<int>(base, pot + d));
            }
        }
    };

    using BA = BatAttr;
    using PA = PitAttr;
    auto bi = [](BA a) { return static_cast<std::size_t>(a); };
    auto pi = [](PA a) { return static_cast<std::size_t>(a); };
    for (const LeagueSeason& ls : state.seasons) {
        std::map<std::uint32_t, stats::SplitLine> bat, pit;
        for (const auto& [key, line] : ls.regularBook.Lines()) {
            bat[line.player.value].Add(line.batSplits[sp]);
            pit[line.player.value].Add(line.pitSplits[sp]);
        }
        std::vector<Sample> con, pow, eye, stf, ctl, cmd, brk;
        for (const auto& [pid, l] : bat) {
            const Person& p = state.people[pid];
            if (l.pa < career.formMinPa || p.status != PlayerStatus::Active ||
                pack.players[pid].role == domain::RegisteredRole::Pitcher) {
                continue;
            }
            const double n = l.pa;
            const double bip = std::max(1, l.ab - l.so - l.hr + l.sf);
            const double kRate = l.so / n;
            const double babip = (l.h - l.hr) / bip;
            const double iso = l.ab > 0 ? (l.h + l.d2 + 2.0 * l.d3 + 3.0 * l.hr) / l.ab - static_cast<double>(l.h) / l.ab : 0.0;
            auto b = [&](BA a) { return static_cast<double>(p.baseBat[bi(a)]); };
            con.push_back({pid, n, -kRate + babip, 0.5 * (b(BA::ConL) + b(BA::ConR))});
            pow.push_back({pid, n, iso, 0.5 * (b(BA::PowL) + b(BA::PowR))});
            eye.push_back({pid, n, (l.bb + l.hbp) / n, b(BA::Eye)});
        }
        for (const auto& [pid, l] : pit) {
            const Person& p = state.people[pid];
            if (l.pa < career.formMinPa || p.status != PlayerStatus::Active ||
                pack.players[pid].role == domain::RegisteredRole::Fielder) {
                continue;
            }
            const double n = l.pa;
            const double bip = std::max(1, l.ab - l.so - l.hr + l.sf);
            auto q = [&](PA a) { return static_cast<double>(p.basePit[pi(a)]); };
            stf.push_back({pid, n, l.so / n, q(PA::Stf)});
            ctl.push_back({pid, n, -(l.bb + l.hbp) / n, q(PA::Ctl)});
            cmd.push_back({pid, n, -l.hr / n, q(PA::Cmd)});
            brk.push_back({pid, n, -(l.h - l.hr) / bip, q(PA::Brk)});
        }
        adjust(con, true, {bi(BA::ConL), bi(BA::ConR)}, 1.0);
        adjust(pow, true, {bi(BA::PowL), bi(BA::PowR)}, 1.0);
        adjust(eye, true, {bi(BA::Eye)}, 1.0);
        adjust(stf, false, {pi(PA::Stf)}, 1.0);
        adjust(ctl, false, {pi(PA::Ctl)}, 1.0);
        adjust(cmd, false, {pi(PA::Cmd)}, 1.0);
        adjust(brk, false, {pi(PA::Brk)}, career.formBabipWeight);
    }
}

void Universe::AnnualGrowthAndAging(Date today)
{
    const double share = 1.0 - career.inSeasonGrowthShare;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (p.status == PlayerStatus::Retired || p.status == PlayerStatus::Drafted) {
            continue;
        }
        random::Rng rng = RngFor("growth-year", today, i);
        GrowPlayer(PlayerId(static_cast<std::uint32_t>(i)), today.Year(), share, true, rng);
    }
    // 투타 전향 (드묾): 다른 역할 가치가 훨씬 높은 젊은 선수
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        Person& p = state.people[i];
        domain::Player& pl = pack.players[i];
        const PlayerId id(static_cast<std::uint32_t>(i));
        if (p.status != PlayerStatus::Active || !p.org.IsValid() || Age(id, today.Year()) > 24 ||
            pl.role == domain::RegisteredRole::TwoWay) {
            continue;
        }
        auto q = [&](PitAttr a) { return static_cast<double>(p.potPit[static_cast<std::size_t>(a)]); };
        auto b = [&](BatAttr a) { return static_cast<double>(p.potBat[static_cast<std::size_t>(a)]); };
        const double pitV = 0.3 * q(PitAttr::Stf) + 0.25 * q(PitAttr::Ctl) + 0.2 * q(PitAttr::Brk) + 0.15 * q(PitAttr::Cmd) +
                            0.1 * q(PitAttr::Sta);
        const double batV = 0.35 * b(BatAttr::ConR) + 0.3 * b(BatAttr::PowR) + 0.2 * b(BatAttr::Eye) + 0.15 * b(BatAttr::Spd);
        const bool toPitcher = pl.role == domain::RegisteredRole::Fielder && pitV > batV + career.roleChangeMargin;
        const bool toFielder = pl.role == domain::RegisteredRole::Pitcher && batV > pitV + career.roleChangeMargin;
        random::Rng rng = RngFor("role-change", today, i);
        if ((toPitcher || toFielder) && rng.Bernoulli(career.roleChangeChance)) {
            const domain::RegisteredRole newRole = toPitcher ? domain::RegisteredRole::Pitcher : domain::RegisteredRole::Fielder;
            if (toPitcher) {
                for (std::size_t k = 0; k < domain::kPitAttrCount; ++k) {
                    p.basePit[k] = ClampAttr(static_cast<int>(p.potPit[k] * career.roleChangeStartRatio));
                }
            } else {
                for (std::size_t k = 0; k < domain::kBatAttrCount; ++k) {
                    if (kBatGroup[k] >= 0) {
                        p.baseBat[k] = ClampAttr(static_cast<int>(p.potBat[k] * career.roleChangeStartRatio));
                    }
                }
            }
            Transaction t;
            t.date = today;
            t.type = TxnType::RoleChange;
            t.player = id;
            t.team = p.org;
            t.value = static_cast<int>(newRole);
            t.note = toPitcher ? "야수 → 투수" : "투수 → 야수";
            if (newRole == domain::RegisteredRole::Pitcher && pl.arsenal.empty()) {
                pl.arsenal.push_back(domain::PitchSkill{0, 40});
            }
            ApplyTransaction(std::move(t));
        }
    }
}

// 시즌 기록 → 선수별 시즌 요약 (통산·영구결번·명예의 전당 판단)
void Universe::AppendHistory(const SeasonArchive& a)
{
    const stats::SeasonReport rep = stats::BuildSeasonReport(a.regular, statsParams);
    std::map<std::pair<std::uint32_t, std::uint32_t>, SeasonSummary> rows;
    for (const auto& [key, line] : a.regular.Lines()) {
        SeasonSummary& s = rows[key];
        s.year = a.year;
        s.team = line.team;
        s.level = static_cast<std::uint8_t>(a.league == 0 ? 0 : 1);
        s.g = std::max(line.bat.g, line.pit.g);
        s.pa = line.bat.pa;
        s.h = line.bat.h;
        s.hr = line.bat.hr;
        s.rbi = line.bat.rbi;
        s.sb = line.bat.sb;
        s.outs = line.pit.outs;
        s.w = line.pit.w;
        s.sv = line.pit.sv;
        s.hld = line.pit.hld;
        s.er = line.pit.er;
        s.so = line.pit.so;
    }
    // WAR 은 1군 기록만, 선수 단위로 구한 값을 출전 비중대로 나눈다
    for (auto& [key, s] : rows) {
        if (a.league == 0) {
            if (const stats::PlayerReport* pr = rep.Find(PlayerId(key.first)); pr != nullptr) {
                int total = 0;
                for (const auto& [k2, s2] : rows) {
                    total += k2.first == key.first ? s2.pa + s2.outs : 0;
                }
                s.war = total > 0 ? pr->war * (s.pa + s.outs) / total : 0.0;
            }
        }
        if (key.first < state.people.size()) {
            state.people[key.first].history.push_back(s);
        }
    }
}

void Universe::Retirements(Date today)
{
    const int year = today.Year();
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (p.status != PlayerStatus::Active && p.status != PlayerStatus::FreeAgent) {
            continue;
        }
        const PlayerId id(static_cast<std::uint32_t>(i));
        const domain::Player& pl = pack.players[i];
        const int age = Age(id, year);
        const double z = career.retireBase + career.retireAgeCoef * (age - career.retireAgeMid) -
                         career.retireAbilityCoef * (PlayerValue(id) - career.retireAbilityMid) +
                         career.retireUnsignedCoef * (p.status == PlayerStatus::FreeAgent ? p.unsignedYears + 1 : 0) +
                         career.retireMenCoef * (50 - pl.Hidden(HiddenAttr::Men)) / 50.0 +
                         career.retireInjuryCoef * (IsInjured(p, today) ? 1.0 : 0.0);
        random::Rng rng = RngFor("retire", today, i);
        const bool retire = age >= career.retireMaxAge || rng.Bernoulli(dm::Sigmoid(z));
        if (!retire) {
            continue;
        }
        // 영구결번: 한 구단에서의 업적
        std::map<std::uint32_t, double> score;
        for (const SeasonSummary& s : p.history) {
            if (s.level == 0 && s.team.IsValid()) {
                score[s.team.value] += s.war + 0.5;
            }
        }
        const TeamId org = p.org;
        const int uniform = p.uniform;
        Transaction t;
        t.date = today;
        t.type = TxnType::Retire;
        t.player = id;
        t.team = org;
        t.value = age;
        const bool topPlayer = org.IsValid() && pack.teams[org.value].level == domain::TeamLevel::First;
        if (ApplyTransaction(std::move(t)).Ok() && topPlayer) {
            notices.push_back("은퇴: " + pl.nameKo + " (" + std::to_string(age) + "세)");
        }
        for (const auto& [team, sc] : score) {
            if (sc >= career.retireNumberScore && team == org.value && uniform > 0) {
                Transaction rn;
                rn.date = today;
                rn.type = TxnType::RetireNumber;
                rn.player = id;
                rn.team = TeamId(team);
                rn.value = uniform;
                if (ApplyTransaction(std::move(rn)).Ok()) {
                    notices.push_back("영구결번: " + pack.teams[team].nameKo + " " + domain::UniformText(uniform) + "번 " +
                                      pl.nameKo);
                }
            }
        }
    }
    // 무소속 연수 (은퇴 판단 후 증가)
    for (Person& p : state.people) {
        if (p.status == PlayerStatus::FreeAgent) {
            ++p.unsignedYears;
        }
    }
}

void Universe::HallOfFame(Date today)
{
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (p.status != PlayerStatus::Retired || p.hallOfFame ||
            p.retiredYear + static_cast<int>(career.hofWaitYears) != today.Year()) {
            continue;
        }
        double war = 0.0;
        for (const SeasonSummary& s : p.history) {
            war += s.war;
        }
        if (war < career.hofWar) {
            continue;
        }
        Transaction t;
        t.date = today;
        t.type = TxnType::HallOfFame;
        t.player = PlayerId(static_cast<std::uint32_t>(i));
        t.value = static_cast<int>(war * 10.0);
        if (ApplyTransaction(std::move(t)).Ok()) {
            notices.push_back("명예의 전당: " + pack.players[i].nameKo);
        }
    }
}

} // namespace kbu::universe
