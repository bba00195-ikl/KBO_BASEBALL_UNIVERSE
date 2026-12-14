#include "kbu/detmath/detmath.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/universe/universe.hpp"

#include <algorithm>
#include <map>
#include <set>

// 올스타전·홈런 더비·국제대회 (15 §12.3, 5단계 M4)
namespace kbu::universe {

using calendar::Date;
using domain::Position;

namespace {

int MmddOf(Date d)
{
    const auto ymd = d.ToYmd();
    return ymd.month * 100 + ymd.day;
}

bool IsPitcherPl(const domain::Player& pl)
{
    return pl.role == domain::RegisteredRole::Pitcher;
}

} // namespace

// 올스타 그룹: 팩의 allStarGroups (없으면 1군 구단을 반으로)
std::array<std::vector<TeamId>, 2> Universe::AllStarGroups() const
{
    std::array<std::vector<TeamId>, 2> g;
    for (std::size_t k = 0; k < 2; ++k) {
        for (const std::string& sid : leagueParams.allStarGroups[k]) {
            if (auto t = pack.FindTeam(sid)) {
                g[k].push_back(*t);
            }
        }
    }
    if (g[0].empty() || g[1].empty()) {
        g[0].clear();
        g[1].clear();
        const auto top = pack.TopTeams();
        for (std::size_t i = 0; i < top.size(); ++i) {
            g[i < top.size() / 2 ? 0 : 1].push_back(top[i]);
        }
    }
    return g;
}

// 올스타 선발: 포지션별 베스트(팬 투표 + 선수단 투표) → 감독 추천으로 정원
std::vector<PlayerId> Universe::SelectAllStars(const std::vector<TeamId>& teams, const stats::SeasonReport& rep,
                                               random::Rng& rng) const
{
    const LeagueParams& P = leagueParams.p;
    struct C
    {
        PlayerId id;
        double stat;
        double fan;
    };
    std::vector<C> all;
    for (TeamId t : teams) {
        const double pop = state.finance.empty() ? 50.0 : state.finance[t.value].popularity;
        for (PlayerId id : OrgPlayers(t)) {
            const Person& p = state.people[id.value];
            if (p.status != PlayerStatus::Active || IsInjured(p, state.date)) {
                continue;
            }
            const stats::PlayerReport* r = rep.Find(id);
            const double war = r == nullptr ? 0.0 : r->war;
            const double stat = war + (Overall(id) - 60.0) / 10.0;
            const double fan = stat + (pop - 50.0) / 15.0 + rng.Normal(0.0, 0.8);
            all.push_back({id, stat, fan});
        }
    }
    std::set<std::uint32_t> chosen;
    std::vector<PlayerId> out;
    auto best = [&](auto pred, double fanShare) {
        const C* b = nullptr;
        double bs = -1e9;
        for (const C& c : all) {
            if (chosen.count(c.id.value) || !pred(c.id)) {
                continue;
            }
            const double s = fanShare * c.fan + (1.0 - fanShare) * c.stat;
            if (s > bs) {
                bs = s;
                b = &c;
            }
        }
        if (b != nullptr) {
            chosen.insert(b->id.value);
            out.push_back(b->id);
        }
    };
    // 베스트 12: 포수·1루·2루·3루·유격·외야 3·지명, 선발·중간·마무리 투수
    const Position fieldPos[] = {Position::Catcher,   Position::FirstBase,  Position::SecondBase, Position::ThirdBase,
                                 Position::Shortstop, Position::LeftField,  Position::CenterField, Position::RightField};
    for (Position pos : fieldPos) {
        best([&](PlayerId id) { const auto& pl = pack.players[id.value]; return !IsPitcherPl(pl) && pl.primaryPosition == pos; },
             P.allStarFanShare);
    }
    best([&](PlayerId id) { return !IsPitcherPl(pack.players[id.value]); }, P.allStarFanShare); // 지명타자
    best([&](PlayerId id) { const auto& pl = pack.players[id.value]; return IsPitcherPl(pl) && pl.Pit(domain::PitAttr::Sta) >= 50; }, P.allStarFanShare);
    best([&](PlayerId id) { const auto& pl = pack.players[id.value]; return IsPitcherPl(pl) && pl.Pit(domain::PitAttr::Sta) < 50; }, P.allStarFanShare);
    best([&](PlayerId id) { return IsPitcherPl(pack.players[id.value]); }, P.allStarFanShare);
    // 감독 추천: 투수 절반 가까이 채우고 나머지는 야수
    const std::size_t size = static_cast<std::size_t>(P.allStarRosterSize);
    while (out.size() < size) {
        int pitchers = 0;
        for (PlayerId id : out) {
            pitchers += IsPitcherPl(pack.players[id.value]) ? 1 : 0;
        }
        const bool wantPitcher = pitchers < static_cast<int>(size) * 11 / 25;
        const std::size_t before = out.size();
        best([&](PlayerId id) { return IsPitcherPl(pack.players[id.value]) == wantPitcher; }, 0.0);
        if (out.size() == before) {
            best([](PlayerId) { return true; }, 0.0);
            if (out.size() == before) {
                break;
            }
        }
    }
    return out;
}

void Universe::RunAllStar(Date today)
{
    const int year = today.Year();
    const LeagueSeason* ls = Season(0);
    if (ls == nullptr || ls->phase != Phase::Regular) {
        return;
    }
    const auto groups = AllStarGroups();
    const stats::SeasonReport rep = stats::BuildSeasonReport(ls->regularBook, statsParams);
    random::Rng rng = RngFor("allstar", today, 0);
    AllStarResult res;
    res.year = year;
    res.rosters[0] = SelectAllStars(groups[0], rep, rng);
    res.rosters[1] = SelectAllStars(groups[1], rep, rng);
    // 경기: 같은 엔진, 기록은 정규시즌과 분리 (부상·강우 판정 없음)
    match::GameSetup setup;
    setup.away.team = groups[0].front();
    setup.home.team = groups[1][static_cast<std::size_t>(year) % groups[1].size()]; // 개최 구단 순환 (가정)
    setup.away.roster = res.rosters[0];
    setup.home.roster = res.rosters[1];
    std::sort(setup.away.roster.begin(), setup.away.roster.end());
    std::sort(setup.home.roster.begin(), setup.home.roster.end());
    setup.seed = random::DeriveSeed(random::DeriveSeed(state.seed, "allstar"), static_cast<std::uint64_t>(year));
    setup.month = today.Month();
    match::MatchEngine engine(pack, TopRules(), *model, params);
    match::EventLog log;
    auto r = engine.Play(setup, &log);
    if (!r) {
        notices.push_back("올스타전 진행 실패: " + r.GetError().message);
        return;
    }
    res.runs[0] = r.Value().awayRuns;
    res.runs[1] = r.Value().homeRuns;
    // MVP: 루타 + 타점 + 득점, 투수는 아웃/3 - 자책 (승리 그룹 우선)
    const match::BoxScore box = match::BuildBoxScore(log.events);
    const stats::GameStats gs = stats::BuildGameStats(pack, log.events, box, today.Month());
    const int winner = res.runs[1] > res.runs[0] ? 1 : 0;
    PlayerId mvp;
    double bestScore = -1e9;
    for (const stats::PlayerLine& l : gs.players) {
        const bool inWinner = std::find(res.rosters[winner].begin(), res.rosters[winner].end(), l.player) != res.rosters[winner].end();
        const double s = l.bat.TotalBases() + l.bat.rbi + l.bat.r + l.pit.outs / 3.0 - l.pit.er + (inWinner ? 1.5 : 0.0);
        if (s > bestScore) {
            bestScore = s;
            mvp = l.player;
        }
    }
    const std::string g0 = leagueParams.allStarNames[0].empty() ? "올스타 1" : leagueParams.allStarNames[0];
    const std::string g1 = leagueParams.allStarNames[1].empty() ? "올스타 2" : leagueParams.allStarNames[1];
    notices.push_back(std::to_string(year) + " 올스타전: " + g0 + " " + std::to_string(res.runs[0]) + " : " +
                      std::to_string(res.runs[1]) + " " + g1);
    if (mvp.IsValid()) {
        GiveAward({year, 0, AwardType::AllStarMvp, "", mvp, state.people[mvp.value].org, bestScore, 0});
        notices.push_back("  올스타전 MVP: " + pack.players[mvp.value].nameKo);
    }
    state.allStars.push_back(std::move(res));
    HomeRunDerby(today);
}

// 홈런 더비: 배팅볼 투수 상대, 타구 모델로 스윙마다 판정. 아웃(홈런이 아닌 스윙) N개까지. 예선 → 결승 2명.
void Universe::HomeRunDerby(Date today)
{
    const LeagueParams& P = leagueParams.p;
    const int year = today.Year();
    const auto groups = AllStarGroups();
    // 참가자: 올스타 야수 중 장타력 상위
    std::vector<std::pair<double, PlayerId>> pool;
    for (const auto& roster : state.allStars.back().rosters) {
        for (PlayerId id : roster) {
            const domain::Player& pl = pack.players[id.value];
            if (!IsPitcherPl(pl)) {
                pool.emplace_back((pl.Bat(domain::BatAttr::PowL) + pl.Bat(domain::BatAttr::PowR)) / 2.0, id);
            }
        }
    }
    std::sort(pool.begin(), pool.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
    pool.resize(std::min<std::size_t>(pool.size(), static_cast<std::size_t>(P.hrDerbyEntrants)));
    if (pool.size() < 2) {
        return;
    }
    const TeamId host = groups[1][static_cast<std::size_t>(year) % groups[1].size()];
    const domain::Stadium& stad = pack.GetStadium(pack.GetTeam(host).homeStadium);
    // 배팅볼 투수: 가상의 평균 이하 투수 (구위 낮음, 제구 좋음)
    domain::Player bp;
    bp.role = domain::RegisteredRole::Pitcher;
    bp.throws = domain::Hand::Right;
    bp.pit.fill(30);
    bp.pit[static_cast<std::size_t>(domain::PitAttr::Ctl)] = 80;
    bp.pit[static_cast<std::size_t>(domain::PitAttr::Cmd)] = 80;
    for (std::size_t k = 0; k < pack.pitchTypes.size(); ++k) {
        if (pack.pitchTypes[k].isFastball) {
            bp.arsenal = {domain::PitchSkill{static_cast<std::uint16_t>(k), 30}}; // 직구 한 가지
            break;
        }
    }
    bp.fastballKmh = 110.0; // 배팅볼 (가정)
    match::GameState gst;
    random::Rng rng = RngFor("hr-derby", today, 0);
    auto round = [&](PlayerId id) {
        const domain::Player& b = pack.players[id.value];
        match::PlateContext ctx;
        ctx.batter = &b;
        ctx.pitcher = &bp;
        ctx.stadium = &stad;
        ctx.state = &gst;
        for (auto& f : ctx.fielders) {
            f = &bp;
        }
        ctx.batterLeft = b.bats != domain::BatSide::Right; // 우투 배팅볼: 스위치는 좌타석
        int hr = 0;
        int outs = 0;
        int guard = 0;
        while (outs < static_cast<int>(P.hrDerbySwings) && ++guard < 300) {
            match::PitchDecision d;
            d.intent = match::PitchIntent::Heart;
            const match::PitchOutcome po = model->ResolvePitch(ctx, d, rng);
            if (model->ResolveSwing(ctx, po, true, rng) != match::ContactResult::InPlay) {
                continue; // 헛스윙·파울은 아웃이 아니다 (다시 던짐)
            }
            match::BattedBallData ball = model->ResolveBattedBall(ctx, po, true, rng);
            // 풀스윙 (가정): 타구 속도는 판정기 값 + 가산, 발사각은 띄우는 스윙 분포. 비거리는 판정기와 같은 간이 탄도.
            const match::ModelParams& mp = model->Params();
            const double v = (ball.exitVeloKmh + P.hrDerbyExitBonusKmh) / 3.6;
            const double la = std::clamp(rng.Normal(P.hrDerbyLaunchDeg, 9.0), -10.0, 70.0);
            ball.exitVeloKmh = v * 3.6;
            ball.launchAngleDeg = la;
            if (la < 10.0) {
                ++outs; // 땅볼
                continue;
            }
            ball.type = la < 25.0 ? match::BattedBallType::LineDrive : la < 50.0 ? match::BattedBallType::FlyBall : match::BattedBallType::PopUp;
            const double theta = la * detmath::kDegToRad;
            const double distM = v * v * detmath::Sin(2.0 * theta) / 9.80665 * std::max(0.3, mp.dragBase - mp.dragPerMs * v);
            ball.landingX = distM * 100.0 * detmath::Sin(ball.sprayDeg * detmath::kDegToRad);
            ball.landingY = distM * 100.0 * detmath::Cos(ball.sprayDeg * detmath::kDegToRad);
            ball.hangTimeSec = 2.0 * v * detmath::Sin(theta) / 9.80665 * 0.95;
            random::Rng running = rng;
            const match::PlayResult pr = model->ResolveFielding(ctx, ball, rng, running);
            if (pr.cleanHitBases == 4) {
                ++hr;
            } else {
                ++outs;
            }
        }        return hr;
    };
    std::vector<std::pair<int, PlayerId>> first;
    for (const auto& [v, id] : pool) {
        first.emplace_back(round(id), id);
    }
    std::stable_sort(first.begin(), first.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    int a = round(first[0].second);
    int b = round(first[1].second);
    for (int k = 0; a == b && k < 5; ++k) { // 동률: 스윙오프 (최대 5회, 이후 예선 성적·장타력 순)
        a += round(first[0].second);
        b += round(first[1].second);
    }
    if (a == b) {
        ++a;
    }
    const PlayerId champ = a > b ? first[0].second : first[1].second;
    GiveAward({year, 0, AwardType::HrDerby, "", champ, state.people[champ.value].org, static_cast<double>(std::max(a, b)), 0});
    notices.push_back("  홈런 더비 우승: " + pack.players[champ.value].nameKo + " (결승 " + std::to_string(std::max(a, b)) + " : " +
                      std::to_string(std::min(a, b)) + ")");
}

// ---------- 국제대회 ----------

void Universe::TournamentDay(Date today)
{
    const int year = today.Year();
    for (const TournamentDef& d : leagueParams.tournaments) {
        if (year < d.firstYear || (year - d.firstYear) % d.cycleYears != 0 || MmddOf(today) != d.startMmdd) {
            continue;
        }
        RunTournament(d, today);
    }
}

void Universe::RunTournament(const TournamentDef& d, Date today)
{
    const LeagueParams& P = leagueParams.p;
    const int year = today.Year();
    random::Rng rng = RngFor("intl-" + d.id, today, 0);
    // 1. 선발: 국내 선수 (현역·상무 복무), 나이 제한 + 와일드카드, 구단당 상한. 투수 13 / 야수 나머지
    std::vector<std::pair<double, PlayerId>> cand;
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        const domain::Player& pl = pack.players[i];
        const bool sangmu = p.status == PlayerStatus::Military && p.military == data::MilitaryStatus::ServingSangmu;
        if (pl.origin != domain::Origin::Domestic || !(p.status == PlayerStatus::Active || sangmu) || !p.org.IsValid() ||
            IsInjured(p, today)) {
            continue;
        }
        const PlayerId id(static_cast<std::uint32_t>(i));
        cand.emplace_back(Overall(id) + rng.Normal(0.0, 1.5), id); // 대표팀 코칭스태프 평가 편차
    }
    std::sort(cand.begin(), cand.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
    const int size = static_cast<int>(P.intlRosterSize);
    const int pitchersWanted = size * 13 / 28;
    std::map<std::uint32_t, int> perTeam;
    int over = 0;
    int pitchers = 0;
    TournamentResult res;
    res.year = year;
    res.id = d.id;
    for (const auto& [v, id] : cand) {
        if (static_cast<int>(res.roster.size()) >= size) {
            break;
        }
        const Person& p = state.people[id.value];
        const bool pitcher = IsPitcherPl(pack.players[id.value]);
        if ((pitcher && pitchers >= pitchersWanted) || (!pitcher && static_cast<int>(res.roster.size()) - pitchers >= size - pitchersWanted)) {
            continue;
        }
        const bool overAge = d.maxAge > 0 && Age(id, year) > d.maxAge;
        if (overAge && over >= d.overAgeSlots) {
            continue;
        }
        if (perTeam[p.org.value] >= static_cast<int>(P.intlTeamCap)) {
            continue;
        }
        ++perTeam[p.org.value];
        over += overAge ? 1 : 0;
        pitchers += pitcher ? 1 : 0;
        res.roster.push_back(id);
    }
    if (res.roster.empty()) {
        return;
    }
    // 2. 전력: 야수 상위 9 + 투수 상위 6 평균 OVR
    std::vector<double> bat;
    std::vector<double> pit;
    for (PlayerId id : res.roster) {
        (IsPitcherPl(pack.players[id.value]) ? pit : bat).push_back(Overall(id));
    }
    std::sort(bat.rbegin(), bat.rend());
    std::sort(pit.rbegin(), pit.rend());
    double strength = 0.0;
    int n = 0;
    for (std::size_t k = 0; k < bat.size() && k < 9; ++k, ++n) {
        strength += bat[k];
    }
    for (std::size_t k = 0; k < pit.size() && k < 6; ++k, ++n) {
        strength += pit[k];
    }
    strength /= std::max(1, n);
    auto play = [&](double opp) {
        const double pWin = detmath::Sigmoid(P.intlStrengthCoef * (strength - opp));
        const bool win = rng.Bernoulli(pWin);
        (win ? res.wins : res.losses) += 1;
        return win;
    };
    // 3. 조별 리그 (모든 상대와 1경기) → 상위면 준결승 → 결승/동메달전
    std::vector<std::pair<double, std::string>> opps;
    for (const auto& [name, s] : d.opponents) {
        opps.emplace_back(s, name);
    }
    std::sort(opps.rbegin(), opps.rend());
    int groupWins = 0;
    for (const auto& [s, nm] : opps) {
        groupWins += play(s) ? 1 : 0;
    }
    std::string path = "조별 " + std::to_string(groupWins) + "승 " + std::to_string(opps.size() - groupWins) + "패";
    if (groupWins * 2 >= static_cast<int>(opps.size()) && opps.size() >= 3) {
        if (play(opps[1].first)) {
            res.medal = play(opps[0].first) ? 1 : 2;
            path += res.medal == 1 ? " → 결승 승리" : " → 결승 패배";
        } else {
            res.medal = play(opps[2].first) ? 3 : 0;
            path += res.medal == 3 ? " → 동메달" : " → 4위";
        }
    }
    static const char* medalKo[] = {"메달 없음", "금메달", "은메달", "동메달"};
    notices.push_back(std::to_string(year) + " " + d.nameKo + ": " + medalKo[res.medal] + " (" + path + ", 대표팀 전력 " +
                      std::to_string(static_cast<int>(strength + 0.5)) + ")");
    // 4. 결과: 병역 특례, 포상 등록일수, 부상
    for (PlayerId id : res.roster) {
        Person& p = state.people[id.value];
        if (res.medal > 0) {
            p.serviceDays += static_cast<int>(P.intlServiceDaysAward); // 국가대표 포상 (가정)
        }
        if (res.medal == 1 && d.exemptionOnGold &&
            (p.military == data::MilitaryStatus::Pending || p.military == data::MilitaryStatus::ServingSangmu ||
             p.military == data::MilitaryStatus::ServingActive)) {
            const bool serving = p.status == PlayerStatus::Military;
            p.military = data::MilitaryStatus::Exempt;
            p.sangmuApplied = false;
            p.sangmuAccepted = false;
            if (serving) {
                Transaction t;
                t.date = today;
                t.type = TxnType::Discharge;
                t.player = id;
                t.team = p.org;
                t.note = d.nameKo + " 금메달 병역 특례 (조기 전역)";
                ApplyTransaction(std::move(t));
                p.military = data::MilitaryStatus::Exempt;
            }
            notices.push_back("  병역 특례: " + pack.players[id.value].nameKo);
        }
        if (rng.Bernoulli(P.intlInjuryChance) && p.status == PlayerStatus::Active) {
            InflictInjury(id, p.org, data::InjuryCause::NonGame, today, false, rng);
        }
    }
    state.tournaments.push_back(std::move(res));
}

} // namespace kbu::universe
