#include "kbu/detmath/detmath.hpp"
#include "kbu/universe/universe.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

// 신인 드래프트·육성선수 계약·입단, 보류선수 명단, 2차 드래프트 (05 §4, 15 §12.1).
namespace kbu::universe {

using calendar::Date;
using domain::BatAttr;
using domain::PitAttr;
using domain::Position;
namespace dm = kbu::detmath;

namespace {

std::uint8_t Attr(random::Rng& rng, double mean, double sd = 10.0)
{
    return static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::floor(rng.Normal(mean, sd) + 0.5)), 1, 99));
}

std::uint8_t ClampU8(double v)
{
    return static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::floor(v + 0.5)), 1, 99));
}

bool BetterPick(const std::pair<double, PlayerId>& a, const std::pair<double, PlayerId>& b)
{
    return a.first > b.first || (a.first == b.first && a.second < b.second);
}

} // namespace

std::vector<TeamId> Universe::DraftOrder(int year) const
{
    (void)year;
    std::vector<TeamId> order;
    const auto it = state.prevSeasonOrder.find(0);
    if (it != state.prevSeasonOrder.end() && !it->second.empty()) {
        order.assign(it->second.rbegin(), it->second.rend()); // 전년 순위 역순
    } else {
        const auto top = pack.TopTeams();
        order.assign(top.rbegin(), top.rend());
    }
    return order;
}

// 신인 선수 생성 (가상). quality = 1군 평균(50) 대비 현재 수준 차이.
domain::Player Universe::GenerateProspect(random::Rng& rng, int year, domain::EntryPath path, double quality,
                                          bool pitcher, Person& person) const
{
    domain::Player pl;
    pl.sourceId = "gen:player_" + std::to_string(state.generatedPlayers + 1);
    pl.origin = domain::Origin::Domestic;
    pl.entryPath = path;
    pl.entryYear = year + 1;
    int age = 18;
    switch (path) {
    case domain::EntryPath::HighSchool: age = 18; break;
    case domain::EntryPath::College: age = 22; break;
    case domain::EntryPath::Overseas: age = 20 + static_cast<int>(rng.NextBelow(5)); break;
    case domain::EntryPath::Independent: age = 20 + static_cast<int>(rng.NextBelow(6)); break;
    case domain::EntryPath::Foreign: age = 24; break;
    }
    // 드래프트 해 기준 나이 → 출생 연도
    pl.birthYear = year - age;
    pl.birthMonth = 1 + static_cast<int>(rng.NextBelow(12));
    pl.birthDay = 1 + static_cast<int>(rng.NextBelow(28));
    pl.nameKo = MakeName(rng, domain::Origin::Domestic);
    pl.hidden[static_cast<std::size_t>(domain::HiddenAttr::Dur)] = Attr(rng, 55, 12);
    pl.hidden[static_cast<std::size_t>(domain::HiddenAttr::Wrk)] = Attr(rng, 55, 13);
    pl.hidden[static_cast<std::size_t>(domain::HiddenAttr::Men)] = Attr(rng, 52, 12);
    const double upside = std::max(0.0, (27.0 - age) * 2.2);
    pl.hidden[static_cast<std::size_t>(domain::HiddenAttr::Pot)] =
        static_cast<std::uint8_t>(std::clamp(static_cast<int>(50.0 + quality + upside + career.draftPotMean +
                                                              rng.Normal(0.0, career.draftPotSd) + 0.5),
                                             20, 95));
    const double m = 50.0 + quality;
    if (pitcher) {
        const bool starter = rng.Bernoulli(0.45);
        pl.role = domain::RegisteredRole::Pitcher;
        pl.primaryPosition = Position::Pitcher;
        pl.positionSkill[domain::PositionIndex(Position::Pitcher)] = Attr(rng, 55);
        for (std::size_t k = 0; k < domain::kPitAttrCount; ++k) {
            pl.pit[k] = Attr(rng, m);
        }
        pl.pit[static_cast<std::size_t>(PitAttr::Sta)] = Attr(rng, starter ? 62 : 38);
        pl.pit[static_cast<std::size_t>(PitAttr::VsL)] = Attr(rng, 50, 8);
        pl.pit[static_cast<std::size_t>(PitAttr::VsR)] = Attr(rng, 50, 8);
        for (std::size_t k = 0; k < domain::kBatAttrCount; ++k) {
            pl.bat[k] = Attr(rng, 22, 6);
        }
        pl.throws = rng.Bernoulli(0.3) ? domain::Hand::Left : domain::Hand::Right;
        pl.bats = pl.throws == domain::Hand::Left ? domain::BatSide::Left : domain::BatSide::Right;
        pl.heightCm = std::clamp(static_cast<int>(rng.Normal(184, 5)), 168, 200);
        pl.weightKg = std::clamp(static_cast<int>(rng.Normal(86, 8)), 65, 120);
        pl.fastballKmh = std::clamp(rng.Normal(starter ? 140.0 : 142.0, 4.0) + quality * 0.15, 125.0, 156.0);
        pl.tendencies.tempo = rng.Uniform(0.2, 0.8);
        const auto ff = pack.FindPitchType("FF");
        pl.arsenal.push_back(domain::PitchSkill{ff.value_or(0), static_cast<int>(Attr(rng, m + 5))});
        std::vector<std::uint16_t> others;
        for (std::size_t t = 0; t < pack.pitchTypes.size(); ++t) {
            if (!ff || t != *ff) {
                others.push_back(static_cast<std::uint16_t>(t));
            }
        }
        const int extra = starter ? 2 + static_cast<int>(rng.NextBelow(2)) : 1 + static_cast<int>(rng.NextBelow(2));
        for (int k = 0; k < extra && !others.empty(); ++k) {
            const std::size_t j = rng.NextBelow(static_cast<std::uint32_t>(others.size()));
            pl.arsenal.push_back(domain::PitchSkill{others[j], static_cast<int>(Attr(rng, m))});
            others.erase(others.begin() + static_cast<std::ptrdiff_t>(j));
        }
    } else {
        static constexpr Position kPos[] = {Position::Catcher,   Position::FirstBase, Position::SecondBase,
                                            Position::ThirdBase, Position::Shortstop, Position::LeftField,
                                            Position::CenterField, Position::RightField};
        static constexpr double kWeight[] = {1.4, 0.8, 1.1, 1.0, 1.3, 0.9, 1.1, 0.9};
        const Position pos = kPos[rng.Categorical(kWeight)];
        pl.role = domain::RegisteredRole::Fielder;
        pl.primaryPosition = pos;
        for (std::size_t k = 0; k < domain::kBatAttrCount; ++k) {
            pl.bat[k] = Attr(rng, m);
        }
        auto set = [&](BatAttr a, double v) { pl.bat[static_cast<std::size_t>(a)] = ClampU8(v); };
        const double con = rng.Normal(m, 10);
        set(BatAttr::ConL, con + rng.Normal(0, 5));
        set(BatAttr::ConR, con + rng.Normal(0, 5));
        double pw = rng.Normal(m, 10);
        if (pos == Position::FirstBase || pos == Position::LeftField || pos == Position::RightField ||
            pos == Position::ThirdBase) {
            pw += 8;
        } else if (pos != Position::ThirdBase) {
            pw -= 6;
        }
        set(BatAttr::PowL, pw + rng.Normal(0, 5));
        set(BatAttr::PowR, pw + rng.Normal(0, 5));
        if (pos == Position::Shortstop || pos == Position::SecondBase || pos == Position::CenterField) {
            set(BatAttr::FldRange, pl.Bat(BatAttr::FldRange) + 10);
            set(BatAttr::Spd, pl.Bat(BatAttr::Spd) + 8);
        }
        if (pos == Position::Catcher) {
            set(BatAttr::Spd, pl.Bat(BatAttr::Spd) - 15);
            set(BatAttr::Blk, rng.Normal(54, 10));
            set(BatAttr::Pop, rng.Normal(54, 10));
            set(BatAttr::Led, rng.Normal(54, 10));
        } else {
            set(BatAttr::Blk, rng.Normal(30, 8));
            set(BatAttr::Pop, rng.Normal(30, 8));
            set(BatAttr::Led, rng.Normal(30, 8));
        }
        set(BatAttr::Stl, pl.Bat(BatAttr::Spd) * 0.7 + rng.Normal(15, 8));
        set(BatAttr::Lau, rng.Normal(50, 10));
        set(BatAttr::Pul, rng.Normal(50, 10));
        pl.positionSkill[domain::PositionIndex(pos)] = Attr(rng, 60);
        pl.positionSkill[domain::PositionIndex(Position::DesignatedHitter)] = 60;
        // 보조 포지션
        const Position alt = pos == Position::Shortstop    ? Position::SecondBase
                             : pos == Position::SecondBase ? Position::Shortstop
                             : pos == Position::ThirdBase  ? Position::FirstBase
                             : pos == Position::Catcher    ? Position::FirstBase
                             : pos == Position::FirstBase  ? Position::LeftField
                                                           : Position::RightField;
        if (alt != pos && rng.Bernoulli(0.7)) {
            pl.positionSkill[domain::PositionIndex(alt)] = Attr(rng, 46);
        }
        const bool rThrow = pos == Position::Shortstop || pos == Position::SecondBase || pos == Position::ThirdBase ||
                            pos == Position::Catcher || rng.Bernoulli(0.75);
        pl.throws = rThrow ? domain::Hand::Right : domain::Hand::Left;
        const double r = rng.NextDouble01();
        pl.bats = r < 0.35 ? domain::BatSide::Left : (r < 0.4 ? domain::BatSide::Switch : domain::BatSide::Right);
        pl.heightCm = std::clamp(static_cast<int>(rng.Normal(180, 5)), 165, 198);
        pl.weightKg = std::clamp(static_cast<int>(rng.Normal(82, 8)), 62, 115);
    }
    person = Person{};
    person.status = PlayerStatus::Drafted;
    person.military = data::MilitaryStatus::Pending;
    person.baseBat = pl.bat;
    person.basePit = pl.pit;
    person.baseVelo = pl.fastballKmh;
    person.morale = static_cast<int>(career.moraleBase);
    return pl;
}

Date Universe::NextDraftDay() const
{
    const int mmdd = TopRules().draft.draftMmdd;
    const Date d = Date::FromMmdd(state.date.Year(), mmdd);
    return d >= state.date ? d : Date::FromMmdd(state.date.Year() + 1, mmdd);
}

std::vector<PlayerId> Universe::DraftPool() const
{
    std::vector<PlayerId> out;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        if (state.people[i].status == PlayerStatus::Drafted && !state.people[i].org.IsValid()) {
            out.emplace_back(static_cast<std::uint32_t>(i));
        }
    }
    return out;
}

// 구단별 스카우팅 평가: 현재 가치 + 잠재 여유분 일부 + 스카우트 능력에 따른 오차
double Universe::DraftScout(TeamId team, PlayerId id, Date draftDay) const
{
    double evaluation = 50.0;
    for (const Staff& s : state.staff) {
        if (s.team == team && s.role == StaffRole::Scout && !s.retired) {
            evaluation = s.evaluation;
        }
    }
    const double sd = career.scoutNoiseSd * std::clamp(1.5 - evaluation / 100.0, 0.5, 1.5);
    random::Rng r = RngFor("draft-scout", draftDay, static_cast<std::uint64_t>(team.value) * 1000003ULL + id.value);
    const Person& p = state.people[id.value];
    double future = PlayerValue(id);
    double head = 0.0;
    for (std::size_t k = 0; k < domain::kBatAttrCount; ++k) {
        head += p.potBat[k] - p.baseBat[k];
    }
    for (std::size_t k = 0; k < domain::kPitAttrCount; ++k) {
        head += p.potPit[k] - p.basePit[k];
    }
    future += 0.6 * head / (pack.players[id.value].role == domain::RegisteredRole::Pitcher ? 5.0 : 12.0);
    return future + r.Normal(0.0, sd);
}

bool Universe::GenerationalYear(std::uint64_t seed, int year)
{
    random::Rng rng(random::DeriveSeed(random::DeriveSeed(seed, "generational"), static_cast<std::uint64_t>(year / 10)));
    return year % 10 == 2 + static_cast<int>(rng.NextBelow(6));
}

void Universe::ShiftProspect(PlayerId id, int by)
{
    domain::Player& pl = pack.players[id.value];
    Person& p = state.people[id.value];
    auto move = [by](std::uint8_t& v) { v = static_cast<std::uint8_t>(std::clamp(static_cast<int>(v) + by, 1, 99)); };
    if (pl.role == domain::RegisteredRole::Pitcher) {
        for (const PitAttr a : {PitAttr::Stf, PitAttr::Ctl, PitAttr::Brk, PitAttr::Cmd}) {
            const auto k = static_cast<std::size_t>(a);
            move(p.basePit[k]);
            pl.pit[k] = p.basePit[k];
            p.potPit[k] = std::max(p.potPit[k], p.basePit[k]);
        }
        p.baseVelo = std::clamp(p.baseVelo + 0.15 * by, 125.0, 158.0);
        pl.fastballKmh = p.baseVelo;
        p.potVelo = std::max(p.potVelo, p.baseVelo);
        return;
    }
    for (const BatAttr a : {BatAttr::ConL, BatAttr::ConR, BatAttr::PowL, BatAttr::PowR, BatAttr::Eye}) {
        const auto k = static_cast<std::size_t>(a);
        move(p.baseBat[k]);
        pl.bat[k] = p.baseBat[k];
        p.potBat[k] = std::max(p.potBat[k], p.baseBat[k]);
    }
}

void Universe::OpenDraftClass(Date draftDay)
{
    const std::size_t first = pack.players.size();
    const int year = draftDay.Year();
    random::Rng rng = RngFor("draft-class", draftDay, 0);
    const int n = static_cast<int>(career.draftClassSize);
    const double shares[] = {career.draftShareHighSchool, career.draftShareCollege, career.draftShareOverseas,
                             std::max(0.0, 1.0 - career.draftShareHighSchool - career.draftShareCollege -
                                               career.draftShareOverseas)};
    for (int k = 0; k < n; ++k) {
        const std::size_t pathIdx = rng.Categorical(shares);
        const domain::EntryPath path = pathIdx == 0   ? domain::EntryPath::HighSchool
                                       : pathIdx == 1 ? domain::EntryPath::College
                                       : pathIdx == 2 ? domain::EntryPath::Overseas
                                                      : domain::EntryPath::Independent;
        const double qMean = path == domain::EntryPath::HighSchool ? career.draftQualityHighSchool
                             : path == domain::EntryPath::College  ? career.draftQualityCollege
                                                                   : career.draftQualityOther;
        const double quality = rng.Normal(qMean, career.draftQualitySd);
        const bool pitcher = rng.Bernoulli(career.draftPitcherShare);
        Person person;
        domain::Player pl = GenerateProspect(rng, year, path, quality, pitcher, person);
        FillFielderPitching(pl);
        for (std::size_t a = 0; a < domain::kPitAttrCount; ++a) {
            person.basePit[a] = std::max(person.basePit[a], pl.pit[a]); // 야수 비상 투구 능력을 기본값에 반영
        }
        const std::uint64_t key = 1000000ULL + state.generatedPlayers;
        InitPotentials(person, pl, year + 1, key);
        ++state.generatedPlayers;
        AddPlayer(std::move(pl), std::move(person));
    }
    // 신인은 입단 때 OVR 80 까지 (사용자 지정 2026-12-16). 잠재력은 남겨 두어 커서 스타가 될 수 있다.
    // 예외로 10년에 한 번꼴로 첫해부터 리그를 휩쓸 신인이 한 명 나온다.
    random::Rng pick = RngFor("draft-top", draftDay, 0);
    PlayerId star;
    if (GenerationalYear(state.seed, year)) {
        for (std::size_t i = first; i < pack.players.size(); ++i) {
            const PlayerId id(static_cast<std::uint32_t>(i));
            star = !star.IsValid() || OverallKey(id) > OverallKey(star) ? id : star;
        }
        const int goal = 88 + static_cast<int>(pick.NextBelow(5));
        for (int k = 0; k < 99 && Overall(star) < goal; ++k) {
            ShiftProspect(star, 1);
        }
        notices.push_back(std::to_string(year) + " 신인 드래프트에 10년에 한 번 나올 선수: " + pack.players[star.value].nameKo);
    }
    for (std::size_t i = first; i < pack.players.size(); ++i) {
        const PlayerId id(static_cast<std::uint32_t>(i));
        if (id == star || Overall(id) <= 80) {
            continue;
        }
        const int cap = 76 + static_cast<int>(pick.NextBelow(5)); // 모두 80 에 몰리지 않게
        for (int k = 0; k < 99 && Overall(id) > cap; ++k) {
            ShiftProspect(id, -1);
        }
    }
}

void Universe::RunDraft(Date today)
{
    const int year = today.Year();
    const rules::DraftRules& D = TopRules().draft;
    // 1. 지원자 (가상 신인): 사용자가 지명을 맡으면 미리 공개되어 있다
    if (DraftPool().empty()) {
        OpenDraftClass(today);
    }
    const std::vector<PlayerId> pool = DraftPool();
    // 2. 구단별 스카우팅 평가
    std::map<std::uint32_t, std::map<std::uint32_t, double>> scouted;
    for (TeamId t : pack.TopTeams()) {
        for (PlayerId id : pool) {
            scouted[t.value][id.value] = DraftScout(t, id, today);
        }
    }
    // 3. 지명: 라운드마다 같은 순서 (전년 순위 역순)
    const std::vector<TeamId> order = DraftOrder(year);
    std::set<std::uint32_t> taken;
    int overall = 0;
    for (int round = 1; round <= D.rounds; ++round) {
        // 라운드 순서: 샐러리캡 3회 연속 초과 구단은 1라운드 순번 하락 (10 §8), 지명권 트레이드 반영 (11.3)
        std::vector<TeamId> roundOrder = order;
        if (round == 1 && !state.finance.empty()) {
            for (std::size_t k = 0; k < order.size(); ++k) {
                const int drop = state.finance[order[k].value].draftPenalty;
                if (drop > 0) {
                    auto it = std::find(roundOrder.begin(), roundOrder.end(), order[k]);
                    const std::size_t from = static_cast<std::size_t>(it - roundOrder.begin());
                    roundOrder.erase(it);
                    roundOrder.insert(roundOrder.begin() + static_cast<std::ptrdiff_t>(std::min(roundOrder.size(), from + drop)), order[k]);
                }
            }
        }
        for (TeamId original : roundOrder) {
            const TeamId t = PickOwner(year, round, original);
            std::pair<double, PlayerId> best{-1e9, PlayerId{}};
            if (!AiHandles(t, 2)) { // 사용자 구단: 지명 희망 목록 순서 (뽑혔거나 대상이 아니면 다음, 소진되면 AI)
                for (PlayerId id : User(t)->draftList) {
                    if (taken.count(id.value) == 0 && std::find(pool.begin(), pool.end(), id) != pool.end()) {
                        best = {1e9, id};
                        break;
                    }
                }
            }
            for (PlayerId id : pool) {
                if (taken.count(id.value) == 0) {
                    const std::pair<double, PlayerId> c{scouted[t.value][id.value], id};
                    if (!best.second.IsValid() || BetterPick(c, best)) {
                        best = c;
                    }
                }
            }
            if (!best.second.IsValid()) {
                break;
            }
            ++overall;
            Transaction tx;
            tx.date = today;
            tx.type = TxnType::Draft;
            tx.player = best.second;
            tx.team = t;
            tx.value = overall;
            tx.note = std::to_string(round) + "라운드";
            if (ApplyTransaction(std::move(tx)).Ok()) {
                taken.insert(best.second.value);
                Person& p = state.people[best.second.value];
                p.draftYear = year;
                p.draftRound = round;
                p.draftPick = overall;
                p.draftTeam = t;
                if (!state.finance.empty()) {
                    RookieContract(best.second, t, year, round, false, today);
                }
            }
        }
    }
    // 4. 육성선수 계약 (지명받지 못한 선수 중)
    for (TeamId t : order) {
        for (int k = 0; k < D.developmentalPerTeam; ++k) {
            std::pair<double, PlayerId> best{-1e9, PlayerId{}};
            for (PlayerId id : pool) {
                if (taken.count(id.value) == 0) {
                    const std::pair<double, PlayerId> c{scouted[t.value][id.value], id};
                    if (!best.second.IsValid() || BetterPick(c, best)) {
                        best = c;
                    }
                }
            }
            if (!best.second.IsValid()) {
                break;
            }
            Transaction tx;
            tx.date = today;
            tx.type = TxnType::SignDevelopmental;
            tx.player = best.second;
            tx.team = t;
            if (ApplyTransaction(std::move(tx)).Ok()) {
                taken.insert(best.second.value);
                if (!state.finance.empty()) {
                    RookieContract(best.second, t, year, 0, true, today);
                }
            }
        }
    }
    for (UserControl& u : state.users) {
        u.draftList.clear(); // 올해 지원자 목록이므로 다음 해로 넘기지 않는다
    }
    // 5. 남은 지원자: 무소속 (독립 구단 영입 후보)
    for (PlayerId id : pool) {
        if (taken.count(id.value) == 0) {
            Person& p = state.people[id.value];
            p.status = PlayerStatus::FreeAgent;
            p.org = TeamId{};
        }
    }
    notices.push_back(std::to_string(year) + " 신인 드래프트: " + std::to_string(overall) + "명 지명");
}

void Universe::JoinDraftees(Date today)
{
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        if (p.status != PlayerStatus::Drafted) {
            continue;
        }
        if (!p.org.IsValid()) {
            state.people[i].status = PlayerStatus::FreeAgent;
            continue;
        }
        Transaction t;
        t.date = today;
        t.type = TxnType::Join;
        t.player = PlayerId(static_cast<std::uint32_t>(i));
        t.team = p.org;
        ApplyTransaction(std::move(t));
    }
}

// 보유 가치 (방출 판단): 현재 가치 + 젊은 선수의 성장 여지
static double KeepValue(const Universe& u, PlayerId id, int year)
{
    const Person& p = u.GetPerson(id);
    const int age = u.Age(id, year);
    double v = u.PlayerValue(id);
    if (age <= 24) {
        double head = 0.0;
        for (std::size_t k = 0; k < domain::kBatAttrCount; ++k) {
            head += p.potBat[k] - p.baseBat[k];
        }
        for (std::size_t k = 0; k < domain::kPitAttrCount; ++k) {
            head += p.potPit[k] - p.basePit[k];
        }
        const bool pitcher = u.Pack().players[id.value].role == domain::RegisteredRole::Pitcher;
        v += 0.5 * head / (pitcher ? 5.0 : 12.0);
    }
    v -= std::max(0, age - 34) * 1.0; // 베테랑 선호 하락 (M5 분포 보정: 35세 이상 비율 유지)
    return v;
}

void Universe::ReserveList(Date today)
{
    const int year = today.Year();
    const rules::RosterRules& R = TopRules().roster;
    int released = 0;
    for (TeamId t : pack.TopTeams()) {
        // 육성선수: 나이 많고 가치 낮으면 방출
        std::vector<std::pair<double, PlayerId>> cands;
        for (PlayerId id : OrgPlayers(t)) {
            const Person& p = state.people[id.value];
            if (p.status != PlayerStatus::Active) {
                continue;
            }
            const double kv = KeepValue(*this, id, year);
            if (p.developmental && Age(id, year) >= 26 && kv < 35.0) {
                Transaction tx;
                tx.date = today;
                tx.type = TxnType::Release;
                tx.player = id;
                tx.team = t;
                tx.note = "육성선수 방출";
                released += ApplyTransaction(std::move(tx)).Ok() ? 1 : 0;
                continue;
            }
            if (!p.developmental) {
                cands.emplace_back(kv, id);
            }
        }
        // 정원: 소속(입단 예정 포함) ≤ 정원 - 여유 2명
        const int target = R.contractedMax - 2;
        int over = ContractedCount(state, t, true) - target;
        std::stable_sort(cands.begin(), cands.end(),
                         [](const auto& a, const auto& b) { return a.first < b.first || (a.first == b.first && a.second < b.second); });
        for (std::size_t k = 0; k < cands.size() && over > 0; ++k) {
            Transaction tx;
            tx.date = today;
            tx.type = TxnType::Release;
            tx.player = cands[k].second;
            tx.team = t;
            tx.note = "보류선수 명단 제외";
            if (ApplyTransaction(std::move(tx)).Ok()) {
                --over;
                ++released;
            }
        }
    }
    notices.push_back("보류선수 명단 제출: " + std::to_string(released) + "명 방출");
}

int Universe::TrimContracted(TeamId team, Date today, int target, const char* note)
{
    int over = ContractedCount(state, team, true) - target;
    if (over <= 0) {
        return 0;
    }
    std::vector<std::pair<double, PlayerId>> cands;
    for (PlayerId id : OrgPlayers(team)) {
        const Person& p = state.people[id.value];
        if (p.status == PlayerStatus::Active && !p.developmental && !p.registered && !p.il.active) {
            cands.emplace_back(KeepValue(*this, id, today.Year()), id);
        }
    }
    std::stable_sort(cands.begin(), cands.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first || (a.first == b.first && a.second < b.second); });
    int released = 0;
    for (std::size_t k = 0; k < cands.size() && over > 0; ++k) {
        Transaction tx;
        tx.date = today;
        tx.type = TxnType::Release;
        tx.player = cands[k].second;
        tx.team = team;
        tx.note = note;
        if (ApplyTransaction(std::move(tx)).Ok()) {
            --over;
            ++released;
        }
    }
    return released;
}

void Universe::SettleDraftDuties(Date today)
{
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        Person& p = state.people[i];
        if (p.duty.requiredDays <= 0 || p.duty.settled) {
            continue;
        }
        if (p.duty.registeredDays >= p.duty.requiredDays) {
            p.duty.settled = true;
            continue;
        }
        if (today.Year() >= p.duty.deadlineYear || p.org != p.duty.team) {
            Transaction t;
            t.date = today;
            t.type = TxnType::DutyUnmet;
            t.player = PlayerId(static_cast<std::uint32_t>(i));
            t.team = p.duty.team;
            t.value = p.duty.requiredDays - p.duty.registeredDays;
            t.note = "2차 드래프트 1군 등록 의무 미이행";
            Mutate(t);
            Record(std::move(t));
        }
    }
}

void Universe::RunSecondDraft(Date today)
{
    const rules::DraftRules& D = TopRules().draft;
    const int year = today.Year();
    if (D.secondDraftMmdd == 0 || D.secondDraftInterval <= 0 || year < D.secondDraftBaseYear ||
        (year - D.secondDraftBaseYear) % D.secondDraftInterval != 0) {
        return;
    }
    // 보호 명단: 구단별 가치 상위 N명 + 대상 제외 선수
    std::set<std::uint32_t> eligible;
    for (TeamId t : pack.TopTeams()) {
        std::vector<std::pair<double, PlayerId>> v;
        for (PlayerId id : OrgPlayers(t)) {
            v.emplace_back(KeepValue(*this, id, year), id);
        }
        std::stable_sort(v.begin(), v.end(), BetterPick);
        for (std::size_t k = static_cast<std::size_t>(D.secondDraftProtected); k < v.size(); ++k) {
            const PlayerId id = v[k].second;
            const Person& p = state.people[id.value];
            const domain::Player& pl = pack.players[id.value];
            const bool excluded = p.status != PlayerStatus::Active || p.developmental ||
                                  pl.origin != domain::Origin::Domestic ||
                                  (pl.entryYear > 0 && year - pl.entryYear + 1 <= D.secondDraftExcludeYears);
            if (!excluded) {
                eligible.insert(id.value);
            }
        }
    }
    const std::vector<TeamId> order = DraftOrder(year);
    std::map<std::uint32_t, int> lost;
    int picks = 0;
    const int rounds = D.secondDraftRounds + (D.secondDraftExtraRoundTeams > 0 ? 1 : 0);
    for (int round = 1; round <= rounds; ++round) {
        for (std::size_t oi = 0; oi < order.size(); ++oi) {
            const TeamId t = order[oi];
            if (round > D.secondDraftRounds && static_cast<int>(oi) >= D.secondDraftExtraRoundTeams) {
                continue; // 추가 라운드: 하위 팀만
            }
            std::pair<double, PlayerId> best{-1e9, PlayerId{}};
            for (std::uint32_t pid : eligible) {
                const Person& p = state.people[pid];
                if (p.org == t || lost[p.org.value] >= D.secondDraftMaxLoss) {
                    continue;
                }
                const std::pair<double, PlayerId> c{KeepValue(*this, PlayerId(pid), year), PlayerId(pid)};
                if (!best.second.IsValid() || BetterPick(c, best)) {
                    best = c;
                }
            }
            // 지명은 선택: 데려올 만한 선수(가치 기준)만
            if (!best.second.IsValid() || best.first < 42.0) {
                continue;
            }
            const TeamId from = state.people[best.second.value].org;
            Transaction tx;
            tx.date = today;
            tx.type = TxnType::SecondDraft;
            tx.player = best.second;
            tx.team = t;
            tx.team2 = from;
            tx.value = round;
            tx.note = std::to_string(round) + "라운드";
            if (ApplyTransaction(std::move(tx)).Ok()) {
                eligible.erase(best.second.value);
                ++lost[from.value];
                ++picks;
            }
        }
    }
    notices.push_back(std::to_string(year) + " 2차 드래프트: " + std::to_string(picks) + "명 이적");
}

} // namespace kbu::universe
