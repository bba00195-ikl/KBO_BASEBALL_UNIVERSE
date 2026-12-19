#include "kbu/universe/universe.hpp"

#include "kbu/base/assert.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/persist/event_codec.hpp"
#include "kbu/random/rng.hpp"

#include <algorithm>
#include <climits>
#include <set>
#include <thread>

namespace kbu::universe {

using calendar::Date;
using league::GameStatus;
using league::GameType;
using league::ScheduledGame;

namespace {

std::uint64_t Combine(std::uint64_t h, std::uint64_t v)
{
    return random::Mix64(h ^ (v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2)));
}

int Mmdd(Date d)
{
    const auto ymd = d.ToYmd();
    return ymd.month * 100 + ymd.day;
}

} // namespace

std::string_view PhaseName(Phase p)
{
    switch (p) {
    case Phase::Preseason: return "preseason";
    case Phase::Regular: return "regular";
    case Phase::Tiebreak: return "tiebreak";
    case Phase::Postseason: return "postseason";
    case Phase::Offseason: return "offseason";
    }
    return "?";
}

std::optional<Phase> ParsePhase(std::string_view key)
{
    for (Phase p : {Phase::Preseason, Phase::Regular, Phase::Tiebreak, Phase::Postseason, Phase::Offseason}) {
        if (PhaseName(p) == key) {
            return p;
        }
    }
    return std::nullopt;
}

Status Universe::Init(const std::filesystem::path& dir)
{
    packDir = dir;
    auto p = data::LoadPack(dir);
    if (!p) {
        return p.GetError();
    }
    pack = std::move(p).Value();
    if (pack.leagues.empty()) {
        return MakeError(ErrorCode::ValidationError, "데이터 팩에 leagues.json 이 없음 (5단계 유니버스에 필요)");
    }
    auto mp = match::LoadModelParams(pack);
    if (!mp) {
        return mp.GetError();
    }
    params = mp.Value();
    model = std::make_unique<match::StatisticalModel>(pack, params);
    auto sp = stats::LoadStatsParams(pack);
    if (!sp) {
        return sp.GetError();
    }
    statsParams = sp.Value();
    auto cp = LoadCareerParams(pack);
    if (!cp) {
        return cp.GetError();
    }
    career = cp.Value();
    auto ep = LoadEconomyParams(pack);
    if (!ep) {
        return ep.GetError();
    }
    econ = ep.Value();
    auto lp = LoadLeagueParams(dir, pack);
    if (!lp) {
        return lp.GetError();
    }
    leagueParams = std::move(lp).Value();
    // 1군 연도별 RuleSet 미리 해석 (경제 규정은 미래 연도 값을 const 조회한다)
    const std::string& prefix = pack.leagues.front().rulesetPrefix;
    for (const data::RuleSetDef& def : pack.rulesets) {
        if (def.id.rfind(prefix, 0) == 0 && def.id.size() == prefix.size() + 4) {
            auto r = rules::ResolveRuleSet(pack, def.id);
            if (!r) {
                return r.GetError();
            }
            ruleSets.emplace(def.id, std::move(r).Value());
        }
    }
    return Status::Success();
}

const rules::RuleSet& Universe::RuleSetFor(const std::string& id)
{
    auto it = ruleSets.find(id);
    if (it == ruleSets.end()) {
        auto r = rules::ResolveRuleSet(pack, id, state.ruleOverrides);
        KBU_ASSERT_MSG(r.Ok(), "RuleSet 해석 실패");
        it = ruleSets.emplace(id, std::move(r).Value()).first;
    }
    return it->second;
}

const rules::RuleSet& Universe::RuleSetFor(const std::string& id) const
{
    const auto it = ruleSets.find(id);
    KBU_ASSERT_MSG(it != ruleSets.end(), "RuleSet 미해석");
    return it->second;
}

// 더블헤더 경기 규정: 정규 이닝 = doubleheaderInnings, 연장 허용 이닝 수는 유지 (가정, 15 §20)
const rules::RuleSet& Universe::DoubleheaderRuleSet(const std::string& id)
{
    const rules::RuleSet& base = RuleSetFor(id);
    if (base.game.doubleheaderInnings == base.game.regulationInnings) {
        return base;
    }
    const std::string key = id + "#DH";
    auto it = ruleSets.find(key);
    if (it == ruleSets.end()) {
        rules::RuleSet r = base;
        r.id = key;
        const int extra = base.game.maxInnings - base.game.regulationInnings;
        r.game.regulationInnings = base.game.doubleheaderInnings;
        r.game.maxInnings = base.game.doubleheaderInnings + extra;
        r.game.calledGameMinInnings = std::min(r.game.calledGameMinInnings, r.game.regulationInnings - 2);
        it = ruleSets.emplace(key, std::move(r)).first;
    }
    return it->second;
}

const LeagueSeason* Universe::Season(int league) const
{
    for (const LeagueSeason& ls : state.seasons) {
        if (ls.league == league) {
            return &ls;
        }
    }
    return nullptr;
}

const rules::RuleSet& Universe::TopRules() const
{
    const LeagueSeason* ls = Season(0);
    KBU_ASSERT_MSG(ls != nullptr, "1군 시즌 없음");
    return RuleSetFor(ls->rulesetId);
}

// 해당 연도 RuleSet: 접두어 + 연도, 없으면 가장 가까운 이전 연도 (미래 시즌은 직전 규정 상속, 02 결정)
static std::string FindYearRuleSet(const data::LoadedPack& pack, const std::string& prefix, const std::string& suffix,
                                   int year)
{
    for (int y = year; y >= year - 200; --y) {
        const std::string id = prefix + std::to_string(y) + suffix;
        if (pack.FindRuleSet(id) != nullptr) {
            return id;
        }
    }
    return {};
}

const rules::RuleSet& Universe::TopRulesFor(int year) const
{
    const std::string id = FindYearRuleSet(pack, pack.leagues.front().rulesetPrefix, "", year);
    return id.empty() ? TopRules() : RuleSetFor(id);
}

Result<std::unique_ptr<Universe>> Universe::Create(const std::filesystem::path& packDir, std::uint64_t seed,
                                                   int startYear)
{
    std::unique_ptr<Universe> u(new Universe());
    if (auto st = u->Init(packDir); !st) {
        return st.GetError();
    }
    u->state.seed = seed;
    if (startYear <= 0) { // 0 = 팩이 정한 시작 연도 (없으면 2026)
        startYear = u->pack.manifest.startYear > 0 ? u->pack.manifest.startYear : 2026;
    }
    u->state.date = Date::FromYmd(startYear, 1, 1);
    u->state.year = startYear;
    u->FillFielderPitching();
    u->InitPeople(startYear);
    u->InitStaff(startYear);
    if (auto st = u->StartSeason(startYear); !st) {
        return st.GetError();
    }
    u->ApplyManagers();
    u->ApplyEffectiveAll();
    u->RebuildRosters(u->state.date);
    u->BuildOverallCurve(); // 시작 명단 확정 뒤 (15 §21)
    u->InitEconomy(startYear);
    return u;
}

Result<std::unique_ptr<Universe>> Universe::FromState(const std::filesystem::path& packDir, UniverseState state,
                                                      std::vector<domain::Player> players)
{
    std::unique_ptr<Universe> u(new Universe());
    if (auto st = u->Init(packDir); !st) {
        return st.GetError();
    }
    u->state = std::move(state);
    // 에디터 기록 (팩 값) 재적용 → 리그 소속 → 규정 오버라이드 (5단계 M4)
    if (auto st = u->ReplayPackEdits(); !st) {
        return st.GetError();
    }
    for (LeagueSeason& ls : u->state.seasons) {
        if (ls.teams.empty() && static_cast<std::size_t>(ls.league) < u->state.membership.size()) {
            ls.teams = u->state.membership[static_cast<std::size_t>(ls.league)].teams; // 형식 6 이전
            ls.divisions = u->state.membership[static_cast<std::size_t>(ls.league)].divisions;
        }
    }
    if (!u->state.ruleOverrides.empty()) {
        if (auto st = u->RebuildRuleSets(); !st) {
            return st.GetError();
        }
    }
    if (players.empty()) {
        // 스키마 1 저장 파일: 선수 상태를 팩에서 만든다 (15 §5.3 마이그레이션)
        u->FillFielderPitching();
        u->InitPeople(u->state.year);
        u->InitStaff(u->state.year);
    } else {
        if (players.size() != u->state.people.size()) {
            return MakeError(ErrorCode::ValidationError, "저장 파일 선수 수 불일치");
        }
        u->pack.players = std::move(players);
        u->pack.playerIndex.clear();
        for (const domain::Player& pl : u->pack.players) {
            u->pack.playerIndex[pl.sourceId] = pl.id.value;
        }
        u->pack.careers.resize(u->pack.players.size());
    }
    if (u->state.ovrKnots.empty()) {
        u->BuildOverallCurve(); // 형식 4 이전 저장 파일: 불러온 시점 기준으로 만든다
    }
    if (u->state.finance.empty()) {
        u->InitEconomy(u->state.year); // 형식 5 이전 저장 파일: 계약·재정을 불러온 시점에 만든다
    }
    // 스키마 1 저장 파일: 그때 없던 리그(퓨처스)는 이번 시즌을 쉬고 다음 시즌부터 진행 (15 §5.3)
    for (std::size_t li = 0; li < u->pack.leagues.size(); ++li) {
        const bool have = std::any_of(u->state.seasons.begin(), u->state.seasons.end(),
                                      [&](const LeagueSeason& ls) { return ls.league == static_cast<int>(li); });
        if (!have) {
            const domain::LeagueDef& def = u->pack.leagues[li];
            LeagueSeason ls;
            ls.league = static_cast<int>(li);
            ls.year = u->state.year;
            ls.rulesetId = FindYearRuleSet(u->pack, def.rulesetPrefix, "", u->state.year);
            ls.postseasonRulesetId = FindYearRuleSet(u->pack, def.rulesetPrefix, def.postseasonRulesetSuffix, u->state.year);
            if (ls.rulesetId.empty()) {
                return MakeError(ErrorCode::NotFound, def.sourceId + ": RuleSet 없음");
            }
            if (ls.postseasonRulesetId.empty()) {
                ls.postseasonRulesetId = ls.rulesetId;
            }
            ls.phase = Phase::Offseason;
            u->state.seasons.push_back(std::move(ls));
        }
    }
    std::sort(u->state.seasons.begin(), u->state.seasons.end(),
              [](const LeagueSeason& a, const LeagueSeason& b) { return a.league < b.league; });
    for (const LeagueSeason& ls : u->state.seasons) {
        u->RuleSetFor(ls.rulesetId);
        u->RuleSetFor(ls.postseasonRulesetId);
    }
    for (InjuryRecord& r : u->state.injuryLog) {
        for (std::size_t k = 0; k < u->pack.injuries.size() && r.def < 0; ++k) {
            if (u->pack.injuries[k].id == r.defId) {
                r.def = static_cast<int>(k);
            }
        }
        r.defId.clear();
    }
    // 기록 캐시는 이벤트에서 다시 만든다 (15 §5.3)
    std::vector<stats::SeasonStatBook> reg;
    std::vector<stats::SeasonStatBook> post;
    if (auto st = u->RebuildCurrentStats(reg, post); !st) {
        return st.GetError();
    }
    for (LeagueSeason& ls : u->state.seasons) {
        ls.regularBook = std::move(reg[static_cast<std::size_t>(ls.league)]);
        ls.postseasonBook = std::move(post[static_cast<std::size_t>(ls.league)]);
    }
    u->SyncPhase();
    u->ApplyManagers();
    u->ApplyEffectiveAll();
    u->RebuildRosters(u->state.date);
    return u;
}

Status Universe::StartSeason(int year)
{
    state.year = year;
    state.seasons.clear();
    state.teamGamesThisSeason.clear();
    state.seasonHash = 0;
    InitMembership();
    ApplyPromotion(year); // 승강제 (5단계 M4): 직전 시즌 순위로 소속 변경
    for (std::size_t li = 0; li < pack.leagues.size(); ++li) {
        const domain::LeagueDef& def = pack.leagues[li];
        LeagueSeason ls;
        ls.league = static_cast<int>(li);
        ls.year = year;
        ls.teams = state.membership[li].teams;
        ls.divisions = state.membership[li].divisions;
        if (ls.teams.size() < 2) {
            continue; // 팀이 2개 미만인 리그는 이번 시즌 쉼
        }
        ls.rulesetId = FindYearRuleSet(pack, def.rulesetPrefix, "", year);
        if (ls.rulesetId.empty()) {
            return MakeError(ErrorCode::NotFound, def.sourceId + ": " + std::to_string(year) + "년 이전 RuleSet 없음");
        }
        ls.postseasonRulesetId = FindYearRuleSet(pack, def.rulesetPrefix, def.postseasonRulesetSuffix, year);
        if (ls.postseasonRulesetId.empty()) {
            ls.postseasonRulesetId = ls.rulesetId;
        }
        const rules::RuleSet& rs = RuleSetFor(ls.rulesetId);
        RuleSetFor(ls.postseasonRulesetId);
        const std::uint64_t seed =
            random::DeriveSeed(random::DeriveSeed(state.seed, "schedule"), static_cast<std::uint64_t>(year * 64 + li));
        auto sch = league::GenerateRegularSchedule(ls.teams, rs.season, year, ls.league, seed, state.nextGameId,
                                                   ls.divisions);
        if (!sch) {
            return MakeError(sch.GetError().code, def.sourceId + ": " + sch.GetError().message);
        }
        ls.schedule = std::move(sch).Value();
        ls.regularEnd = ls.schedule.empty() ? Date::FromYmd(year, 10, 1) : ls.schedule.back().date;
        state.seasons.push_back(std::move(ls));
    }
    for (Person& p : state.people) {
        p.serviceThisSeason = 0;
        p.ilCreditThisSeason = 0;
    }
    SyncPhase();
    notices.push_back(std::to_string(year) + " 시즌 일정 생성");
    return Status::Success();
}

void Universe::SyncPhase()
{
    const LeagueSeason* top = Season(0);
    state.phase = top != nullptr ? top->phase : Phase::Offseason;
}

std::vector<league::GameOutcome> Universe::Outcomes(int leagueIdx, GameType type) const
{
    std::vector<league::GameOutcome> out;
    for (const GameRecord& g : state.games) {
        if (g.year == state.year && g.league == leagueIdx && g.type == type) {
            out.push_back(league::GameOutcome{g.id, g.date, g.away, g.home, g.awayRuns, g.homeRuns, g.tie});
        }
    }
    return out;
}

std::vector<league::StandingRow> Universe::Standings(int leagueIdx) const
{
    const domain::LeagueDef& def = pack.leagues[static_cast<std::size_t>(leagueIdx)];
    league::StandingsInput in;
    in.teams = def.teams;
    for (const LeagueSeason& ls : state.seasons) {
        if (ls.league == leagueIdx && !ls.teams.empty()) {
            in.teams = ls.teams;
        }
    }
    in.games = Outcomes(leagueIdx, GameType::Regular);
    in.rule = def.standings;
    const auto prev = state.prevSeasonOrder.find(leagueIdx);
    if (prev != state.prevSeasonOrder.end()) {
        in.prevSeasonOrder = prev->second;
    }
    for (const LeagueSeason& ls : state.seasons) {
        if (ls.league == leagueIdx) {
            in.tiebreaks = ls.tiebreaks;
            const auto it = ruleSets.find(ls.rulesetId);
            in.gamesPerTeam = it != ruleSets.end() ? it->second.season.gamesPerTeam : 0;
        }
    }
    int spots = 0;
    for (const auto& r : def.postseason.rounds) {
        for (const auto* s : {&r.slotA, &r.slotB}) {
            if (s->kind == domain::BracketSlot::Kind::Seed) {
                spots = std::max(spots, s->seed);
            }
        }
    }
    in.postseasonSpots = spots;
    return league::ComputeStandings(in);
}

void Universe::Postpone(LeagueSeason& ls, std::size_t i, Date today, const char* why)
{
    const rules::RuleSet& rs = RuleSetFor(ls.rulesetId);
    ScheduledGame& g = ls.schedule[i];
    g.status = GameStatus::Postponed;
    if (g.type == GameType::Regular) {
        league::ReschedulePostponed(ls.schedule, i, rs.season, ls.regularEnd);
        if (ls.schedule[i].doubleheader == 1) {
            ++ls.doubleheaders;
        }
        if (ls.league == 0) {
            notices.push_back(std::string(why) + ": " + pack.GetTeam(g.away).nameKo + " @ " +
                              pack.GetTeam(g.home).nameKo + " → " + ls.schedule[i].date.ToString() +
                              (ls.schedule[i].doubleheader == 1 ? " 더블헤더" : ""));
        }
    } else {
        g.date = today.AddDays(1); // 순위결정전·포스트시즌: 다음 날로 순연
        g.status = GameStatus::Scheduled;
        notices.push_back(std::string(why) + " 순연: " + g.roundId + " → " + g.date.ToString());
    }
}

void Universe::CollectGames(LeagueSeason& ls, Date today, std::vector<std::size_t>& wave0,
                            std::vector<std::size_t>& wave1, std::vector<std::size_t>& wave2)
{
    // 서스펜디드 재개 경기는 그날 다른 경기보다 먼저 (05 §5)
    for (const SuspendedGame& sg : ls.suspended) {
        if (ls.schedule[sg.index].date == today && ls.schedule[sg.index].status == GameStatus::Suspended) {
            wave0.push_back(sg.index);
        }
    }
    const std::size_t count = ls.schedule.size();
    for (std::size_t i = 0; i < count; ++i) {
        ScheduledGame& g = ls.schedule[i];
        if (g.date != today || g.status != GameStatus::Scheduled) {
            continue;
        }
        const domain::Stadium& st = pack.GetStadium(pack.GetTeam(g.home).homeStadium);
        const double p = st.roof == domain::Roof::Dome
                             ? 0.0
                             : st.monthlyRainProb[static_cast<std::size_t>(today.Month() - 1)] * params.rainoutShare;
        random::Rng rng(random::DeriveSeed(random::DeriveSeed(random::DeriveSeed(state.seed, "rainout"), g.id.value),
                                           static_cast<std::uint64_t>(static_cast<std::uint32_t>(today.Days()))));
        const bool rainedOut = g.doubleheader != 2 && rng.Bernoulli(p);
        if (rainedOut) {
            ++ls.rainouts;
            Postpone(ls, i, today, "우천 취소");
            continue;
        }
        (g.doubleheader == 2 ? wave2 : wave1).push_back(i);
    }
    // 더블헤더 1차전이 우천 취소된 경우 2차전은 단독 경기로
    std::vector<std::size_t> wave2Final;
    for (std::size_t i : wave2) {
        bool firstPlaying = false;
        for (std::size_t j : wave1) {
            const auto& a = ls.schedule[j];
            firstPlaying = firstPlaying || (a.doubleheader == 1 && a.home == ls.schedule[i].home);
        }
        if (!firstPlaying) {
            ls.schedule[i].doubleheader = 0;
            wave1.push_back(i);
        } else {
            wave2Final.push_back(i);
        }
    }
    wave2 = std::move(wave2Final);
    std::sort(wave1.begin(), wave1.end(),
              [&](std::size_t a, std::size_t b) { return ls.schedule[a].id < ls.schedule[b].id; });
}

Status Universe::PlayGames(const std::vector<std::pair<int, std::size_t>>& games, const AdvanceOptions& opt)
{
    if (games.empty()) {
        return Status::Success();
    }
    struct Job
    {
        match::GameSetup setup;
        const rules::RuleSet* rs = nullptr;
        bool ok = false;
        std::string error;
        match::GameSummary summary;
        std::vector<match::GameEvent> events;
        bool live = false; // 사용자 구단 경기를 화면에서 진행 (18 M3)
    };
    std::vector<Job> jobs(games.size());
    for (std::size_t k = 0; k < games.size(); ++k) {
        LeagueSeason& ls = state.seasons[static_cast<std::size_t>(games[k].first)];
        const ScheduledGame& g = ls.schedule[games[k].second];
        Job& j = jobs[k];
        const std::string& rsId = g.type == GameType::Postseason ? ls.postseasonRulesetId : ls.rulesetId;
        j.rs = g.doubleheader != 0 ? &DoubleheaderRuleSet(rsId) : &RuleSetFor(rsId);
        const auto sg = std::find_if(ls.suspended.begin(), ls.suspended.end(),
                                     [&](const SuspendedGame& x) { return x.index == games[k].second; });
        if (sg != ls.suspended.end()) {
            // 서스펜디드 재개: 중단 당시 구성 그대로 처음부터 재현, 중단된 타석부터는 실제 진행
            j.rs = sg->rulesetId.size() > 3 && sg->rulesetId.ends_with("#DH")
                       ? &DoubleheaderRuleSet(sg->rulesetId.substr(0, sg->rulesetId.size() - 3))
                       : &RuleSetFor(sg->rulesetId);
            j.setup = sg->setup;
            j.setup.resumeAfterPa = sg->atPa;
            continue;
        }
        for (int side = 0; side < 2; ++side) {
            match::TeamSetup& ts = side == 0 ? j.setup.away : j.setup.home;
            ts.team = side == 0 ? g.away : g.home;
            ts.rotationSlot = state.teamGamesThisSeason[ts.team.value] % 5;
            int eligible = INT_MAX;
            if (pack.teams[ts.team.value].level == domain::TeamLevel::First) {
                eligible = ComputeEntryLimits(RuleSetFor(ls.rulesetId).roster, g.date, g.doubleheader != 0).gameEligible;
            }
            ts.unavailable = Unavailable(ts.team, g.date, eligible);
            ts.roster = pack.teams[ts.team.value].roster; // 서스펜디드 재개용 명단 고정
            if (const UserControl* uc = User(ts.team); uc != nullptr && !uc->aiGame) {
                // 사용자 경기 운영: 지정 라인업·로테이션 (출전 불가면 엔진이 AI 구성으로)
                ts.userLineup = uc->lineupSet;
                ts.userOrder = uc->lineupOrder;
                ts.userPositions = uc->lineupPositions;
                if (!uc->rotation.empty()) {
                    ts.userStarter = uc->rotation[static_cast<std::size_t>(state.teamGamesThisSeason[ts.team.value]) %
                                                  uc->rotation.size()];
                }
            }
            j.live = j.live || (liveGame != nullptr && User(ts.team) != nullptr); // 라인업을 AI 에게 맡겨도 경기는 직접 하거나 볼 수 있다
            if (pack.teams[ts.team.value].level == domain::TeamLevel::Futures) {
                // 퓨처스: 육성 우선 — 젊고 성장 여지가 큰 선수에게 선발 출전 가산점 (15 §11)
                for (PlayerId id : ts.roster) {
                    if (Age(id, g.date.Year()) > static_cast<int>(career.futuresProspectAge)) {
                        continue;
                    }
                    // 잠재력: 핵심 능력치 상한 평균 (투수 제구·구위·변화구, 야수 컨택트·파워·선구안)
                    const Person& p = state.people[id.value];
                    const bool pitcher = pack.players[id.value].role == domain::RegisteredRole::Pitcher;
                    const double pot =
                        pitcher ? (p.potPit[static_cast<std::size_t>(domain::PitAttr::Ctl)] + p.potPit[static_cast<std::size_t>(domain::PitAttr::Stf)] +
                                   p.potPit[static_cast<std::size_t>(domain::PitAttr::Brk)]) / 3.0
                                : (p.potBat[static_cast<std::size_t>(domain::BatAttr::ConR)] + p.potBat[static_cast<std::size_t>(domain::BatAttr::PowR)] +
                                   p.potBat[static_cast<std::size_t>(domain::BatAttr::Eye)]) / 3.0;
                    if (pot >= career.futuresProspectPot) {
                        ts.lineupBonus.emplace_back(id, career.futuresProspectBonus);
                    }
                }
                std::sort(ts.lineupBonus.begin(), ts.lineupBonus.end());
            }
        }
        // 경기 중 강우 중단 (05 §5): 그날 구장 강수 확률 × 경기 중 중단 비율을 타석당으로
        {
            const domain::Stadium& stad = pack.GetStadium(pack.GetTeam(g.home).homeStadium);
            const double rainProb =
                stad.roof == domain::Roof::Dome ? 0.0 : stad.monthlyRainProb[static_cast<std::size_t>(g.date.Month() - 1)];
            j.setup.rainStopPerPa = rainProb * career.weatherInGameStopShare / career.weatherPaPerGame;
            j.setup.suspendedOnly = g.type == GameType::Postseason; // 포스트시즌: 노게임·강우 콜드 없이 서스펜디드만
        }
        j.setup.seed = random::DeriveSeed(random::DeriveSeed(state.seed, "game"), g.id.value);
        if (g.date != g.originalDate) { // 재편성 경기 (노게임 후 다시 치르는 경기는 다른 경기)
            j.setup.seed = random::DeriveSeed(j.setup.seed, static_cast<std::uint64_t>(static_cast<std::uint32_t>(g.date.Days())));
        }
        j.setup.month = g.date.Month();
        j.setup.injuries = GameInjuryRates(j.setup, g.date);
    }
    auto work = [&](std::size_t k) {
        Job& j = jobs[k];
        match::MatchEngine engine(pack, *j.rs, *model, params);
        match::EventLog log;
        auto r = engine.Play(j.setup, &log);
        if (!r) {
            j.error = r.GetError().message;
            return;
        }
        j.ok = true;
        j.summary = r.Value();
        j.events = std::move(log.events);
    };
    // 사용자 구단 경기: 다른 경기를 다 치른 뒤 이 스레드에서 화면과 함께 진행
    auto workLive = [&](std::size_t k) {
        Job& j = jobs[k];
        const ScheduledGame& g = state.seasons[static_cast<std::size_t>(games[k].first)].schedule[games[k].second];
        match::GameSetup setup = j.setup;
        setup.human = liveGame->BeginLiveGame(setup, g);
        setup.script = setup.human != nullptr ? liveGame->LiveScripts() : nullptr;
        struct Tee : match::IEventSink
        {
            match::EventLog log;
            match::IEventSink* other = nullptr;
            void OnEvent(const match::GameEvent& e) override
            {
                log.OnEvent(e);
                if (other != nullptr) {
                    other->OnEvent(e);
                }
            }
        } tee;
        tee.other = liveGame->LiveSink();
        match::MatchEngine engine(pack, *j.rs, *model, params);
        auto r = engine.Play(setup, &tee);
        liveGame->EndLiveGame(r);
        if (!r) {
            j.error = r.GetError().message;
            return;
        }
        j.ok = true;
        j.summary = r.Value();
        j.events = std::move(tee.log.events);
    };
    const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
    const unsigned threads = opt.threads > 0 ? static_cast<unsigned>(opt.threads) : hw;
    if (threads <= 1 || jobs.size() <= 1) {
        for (std::size_t k = 0; k < jobs.size(); ++k) {
            if (!jobs[k].live) {
                work(k);
            }
        }
    } else {
        std::vector<std::thread> pool;
        for (std::size_t k = 0; k < jobs.size(); ++k) {
            if (jobs[k].live) {
                continue;
            }
            pool.emplace_back(work, k);
            if (pool.size() >= threads) {
                for (auto& t : pool) {
                    t.join();
                }
                pool.clear();
            }
        }
        for (auto& t : pool) {
            t.join();
        }
    }
    for (std::size_t k = 0; k < jobs.size(); ++k) {
        if (jobs[k].live) {
            workLive(k);
        }
    }
    // 리그 순서 → 일정 순서로 반영 (S9)
    for (std::size_t k = 0; k < jobs.size(); ++k) {
        Job& j = jobs[k];
        LeagueSeason& ls = state.seasons[static_cast<std::size_t>(games[k].first)];
        ScheduledGame& g = ls.schedule[games[k].second];
        if (!j.ok) {
            return MakeError(ErrorCode::Internal,
                             "경기 " + std::to_string(g.id.value) + " (" + g.date.ToString() + " " +
                                 pack.GetTeam(g.away).shortName + " @ " + pack.GetTeam(g.home).shortName +
                                 ", 로스터 " + std::to_string(pack.GetTeam(g.away).roster.size()) + "/" +
                                 std::to_string(pack.GetTeam(g.home).roster.size()) + ", 출전 불가 " +
                                 std::to_string(j.setup.away.unavailable.size()) + "/" +
                                 std::to_string(j.setup.home.unavailable.size()) + ") 실패: " + j.error);
        }
        if (j.summary.noGame) {
            ++ls.noGames;
            Postpone(ls, games[k].second, g.date, "노게임");
            continue;
        }
        if (j.summary.suspended) {
            auto it = std::find_if(ls.suspended.begin(), ls.suspended.end(),
                                   [&](const SuspendedGame& x) { return x.index == games[k].second; });
            if (it == ls.suspended.end()) {
                SuspendedGame sg;
                sg.index = games[k].second;
                sg.suspendedOn = g.date;
                sg.rulesetId = j.rs->id;
                sg.setup = j.setup;
                ls.suspended.push_back(std::move(sg));
                it = std::prev(ls.suspended.end());
            }
            it->atPa = j.summary.suspendedAtPa;
            // 재개일: 다음 같은 대진 날 (그 경기 전), 없으면 다음 날 (05 §5)
            Date resume = g.date.AddDays(1);
            if (g.type == GameType::Regular) {
                Date best;
                for (const ScheduledGame& o : ls.schedule) {
                    const bool samePair = (o.away == g.away && o.home == g.home) || (o.away == g.home && o.home == g.away);
                    if (samePair && o.status == GameStatus::Scheduled && o.date > g.date &&
                        (best.Days() == 0 || o.date < best)) {
                        best = o.date;
                    }
                }
                if (best.Days() != 0) {
                    resume = best;
                }
            }
            it->resumeDate = resume;
            notices.push_back("서스펜디드: " + pack.GetTeam(g.away).nameKo + " @ " + pack.GetTeam(g.home).nameKo + " (" +
                              std::to_string(j.summary.suspendedAtPa) + "번째 타석) → " + resume.ToString() + " 재개");
            g.status = GameStatus::Suspended;
            g.resumed = resume != g.date;
            g.date = resume;
            continue;
        }
        ls.suspended.erase(std::remove_if(ls.suspended.begin(), ls.suspended.end(),
                                          [&](const SuspendedGame& x) { return x.index == games[k].second; }),
                           ls.suspended.end());
        if (j.summary.called) {
            ++ls.calledGames;
            if (ls.league == 0) {
                notices.push_back("강우 콜드: " + pack.GetTeam(g.away).nameKo + " " + std::to_string(j.summary.awayRuns) +
                                  " : " + std::to_string(j.summary.homeRuns) + " " + pack.GetTeam(g.home).nameKo + " (" +
                                  std::to_string(j.summary.innings) + "회)");
            }
        }
        const match::BoxScore box = match::BuildBoxScore(j.events);
        const auto issues = match::CheckConsistency(box, j.events);
        if (!issues.empty()) {
            return MakeError(ErrorCode::Internal, "경기 " + std::to_string(g.id.value) + " 기록 정합성: " + issues.front());
        }
        GameRecord rec;
        rec.id = g.id;
        rec.league = ls.league;
        rec.year = ls.year;
        rec.date = g.date;
        rec.away = g.away;
        rec.home = g.home;
        rec.type = g.type;
        rec.roundId = g.roundId;
        rec.seriesGame = g.seriesGame;
        rec.doubleheader = g.doubleheader;
        rec.awayRuns = j.summary.awayRuns;
        rec.homeRuns = j.summary.homeRuns;
        rec.tie = j.summary.tie;
        rec.innings = j.summary.innings;
        rec.totalPitches = j.summary.totalPitches;
        rec.durationMin = j.summary.durationMin;
        rec.usage = j.summary.usage;
        rec.eventHash = match::EventHash(j.events);
        rec.eventBlob = persist::PackEvents(j.events);
        g.status = GameStatus::Final;

        const stats::GameStats gs = stats::BuildGameStats(pack, j.events, box, g.date.Month());
        if (g.type == GameType::Postseason) {
            ls.postseasonBook.AddGame(gs);
        } else {
            ls.regularBook.AddGame(gs); // 순위결정전은 정규시즌 기록에 포함 (KBO 관례 — 가정)
        }
        state.hash = Combine(state.hash, rec.eventHash);
        state.seasonHash = Combine(state.seasonHash, rec.eventHash);
        ls.seasonHash = Combine(ls.seasonHash, rec.eventHash);
        ++state.teamGamesThisSeason[g.away.value];
        ++state.teamGamesThisSeason[g.home.value];
        AfterGameUsage(rec, j.events);
        ProcessInGameInjuries(rec, j.events);
        GameFinance(rec);
        state.games.push_back(std::move(rec));
    }
    return Status::Success();
}

void Universe::SchedulePostseasonGame(LeagueSeason& ls, std::size_t round, Date date)
{
    const domain::LeagueDef& def = pack.leagues[static_cast<std::size_t>(ls.league)];
    const auto& r = def.postseason.rounds[round];
    const auto& s = ls.series[round];
    ScheduledGame g;
    g.id = GameId(state.nextGameId++);
    g.league = ls.league;
    g.date = date;
    g.originalDate = date;
    g.home = league::HomeTeamForGame(r, s, s.gamesPlayed);
    g.away = g.home == s.higher ? s.lower : s.higher;
    g.type = GameType::Postseason;
    g.roundId = r.id;
    g.seriesGame = s.gamesPlayed + 1;
    ls.schedule.push_back(g);
}

void Universe::StartPostseason(LeagueSeason& ls, Date firstDay)
{
    const domain::LeagueDef& def = pack.leagues[static_cast<std::size_t>(ls.league)];
    std::vector<league::StandingRow> rows = Standings(ls.league);
    ls.seeds.clear();
    for (const auto& r : rows) {
        ls.seeds.push_back(r.team);
    }
    ls.series = league::InitBracket(PostseasonFor(ls), ls.seeds, ls.divisions);
    ls.phase = Phase::Postseason;
    notices.push_back(std::to_string(ls.year) + " " + def.nameKo + " 정규시즌 종료 → 포스트시즌");
    bool any = false;
    for (std::size_t r = 0; r < ls.series.size(); ++r) {
        if (ls.series[r].ready && !ls.series[r].done) {
            SchedulePostseasonGame(ls, r, firstDay);
            any = true;
            break; // 한 번에 한 시리즈 (KBO 단계식 브래킷)
        }
    }
    if (!any) {
        FinishSeason(ls);
    }
}

void Universe::FinishSeason(LeagueSeason& ls)
{
    const domain::LeagueDef& def = pack.leagues[static_cast<std::size_t>(ls.league)];
    ls.champion = league::Champion(ls.series);
    SeasonArchive a;
    a.year = ls.year;
    a.league = ls.league;
    a.standings = Standings(ls.league);
    a.series = ls.series;
    a.champion = ls.champion;
    a.regular = ls.regularBook;
    a.postseason = ls.postseasonBook;
    a.hash = ls.seasonHash;
    std::vector<TeamId> order;
    for (const auto& r : a.standings) {
        order.push_back(r.team);
    }
    state.prevSeasonOrder[ls.league] = order;
    if (ls.league == 0) {
        // 시즌 종료: 확대 엔트리로 늘어난 인원을 기본 정원까지 말소 (재등록 제한 없음, 가정 — 10 §14)
        const int cap = TopRules().roster.activeMax;
        for (TeamId t : pack.TopTeams()) {
            std::vector<std::pair<double, PlayerId>> reg;
            for (PlayerId id : OrgPlayers(t)) {
                if (state.people[id.value].registered) {
                    reg.emplace_back(RegistrationValue(id), id);
                }
            }
            std::stable_sort(reg.begin(), reg.end(), [](const auto& x, const auto& y) {
                return x.first < y.first || (x.first == y.first && x.second < y.second);
            });
            for (std::size_t i = 0; i + static_cast<std::size_t>(cap) < reg.size(); ++i) {
                Transaction tx;
                tx.date = state.date;
                tx.type = TxnType::Deregister;
                tx.player = reg[i].second;
                tx.team = t;
                tx.value = 1;
                tx.note = "시즌 종료 확대 엔트리 정리";
                ApplyTransaction(std::move(tx));
            }
        }
        if (!state.finance.empty()) {
            SeasonEndEconomy(ls.year);
            OverseasSeason(ls.year);
        }
    }
    AppendHistory(a);
    if (ls.league == 0) {
        for (std::size_t i = 0; i < state.people.size(); ++i) {
            if (state.people[i].status != PlayerStatus::Retired) {
                state.people[i].ovrHistory.push_back({ls.year, Overall(PlayerId(static_cast<std::uint32_t>(i)))});
            }
        }
    }
    SeasonAwards(ls); // 시상 (5단계 M4)
    state.archives.push_back(std::move(a));
    ls.phase = Phase::Offseason;
    notices.push_back(std::to_string(ls.year) + " " + def.nameKo + " 시즌 종료" +
                      (ls.champion.IsValid() ? " — 우승: " + pack.GetTeam(ls.champion).nameKo : ""));
}

void Universe::AfterRegularDay(LeagueSeason& ls, Date today)
{
    for (const ScheduledGame& g : ls.schedule) {
        if ((g.type == GameType::Regular || g.type == GameType::Tiebreak) && g.status != GameStatus::Final) {
            return; // 아직 남은 정규시즌·순위결정전 경기
        }
    }
    const domain::LeagueDef& def = pack.leagues[static_cast<std::size_t>(ls.league)];
    const rules::RuleSet& rs = RuleSetFor(ls.rulesetId);
    const Date next = today.AddDays(1);
    const auto rows = Standings(ls.league);
    const auto need = league::FindTiebreakGames(rows, def.standings, ls.tiebreaks);
    if (!need.empty()) {
        // 한 번에 하나씩 (위 순위부터). 3팀 이상 동률은 사다리식으로 이어진다 (가정, 10 §14).
        ScheduledGame g;
        g.id = GameId(state.nextGameId++);
        g.league = ls.league;
        g.date = next;
        g.originalDate = next;
        g.home = need.front().home;
        g.away = need.front().away;
        g.type = GameType::Tiebreak;
        g.roundId = "TB" + std::to_string(need.front().rank);
        ls.schedule.push_back(g);
        ls.phase = Phase::Tiebreak;
        notices.push_back(std::to_string(need.front().rank) + "위 순위결정전 편성: " + pack.GetTeam(g.away).nameKo +
                          " @ " + pack.GetTeam(g.home).nameKo + " (" + next.ToString() + ")");
        return;
    }
    StartPostseason(ls, next.AddDays(rs.season.postseasonGapDays));
}

void Universe::AfterGames(LeagueSeason& ls, const std::vector<std::size_t>& played, Date today)
{
    const rules::RuleSet& rs = RuleSetFor(ls.rulesetId);
    for (std::size_t i : played) {
        ScheduledGame& g = ls.schedule[i];
        if (g.status != GameStatus::Final) {
            continue; // 노게임·서스펜디드
        }
        const GameRecord* rec = nullptr;
        for (auto it = state.games.rbegin(); it != state.games.rend(); ++it) {
            if (it->id == g.id) {
                rec = &*it;
                break;
            }
        }
        KBU_ASSERT(rec != nullptr);
        if (g.type == GameType::Tiebreak) {
            if (rec->tie) {
                // 무승부 → 다음 날 재경기 (가정)
                ScheduledGame re = g;
                re.id = GameId(state.nextGameId++);
                re.date = today.AddDays(1);
                re.originalDate = re.date;
                re.status = GameStatus::Scheduled;
                ls.schedule.push_back(re);
                notices.push_back("순위결정전 무승부 → 재경기 " + re.date.ToString());
            } else {
                const TeamId w = rec->homeRuns > rec->awayRuns ? rec->home : rec->away;
                const TeamId l = w == rec->home ? rec->away : rec->home;
                ls.tiebreaks.push_back(league::TiebreakResult{w, l});
                notices.push_back(g.roundId + " 순위결정전: " + pack.GetTeam(w).nameKo + " 승");
            }
        } else if (g.type == GameType::Postseason) {
            const domain::LeagueDef& def = pack.leagues[static_cast<std::size_t>(ls.league)];
            std::size_t r = 0;
            while (def.postseason.rounds[r].id != g.roundId) {
                ++r;
            }
            const auto& round = def.postseason.rounds[r];
            league::SeriesState& s = ls.series[r];
            const TeamId winner = rec->tie ? TeamId{} : (rec->homeRuns > rec->awayRuns ? rec->home : rec->away);
            league::RecordSeriesGame(round, s, winner);
            if (!s.done) {
                // 다음 경기: 홈 구장이 바뀌면 이동일 (가정)
                const TeamId nextHome = league::HomeTeamForGame(round, s, s.gamesPlayed);
                const int gap = (rs.season.postseasonTravelDay && nextHome != g.home) ? 2 : 1;
                SchedulePostseasonGame(ls, r, today.AddDays(gap));
            } else {
                notices.push_back(round.nameKo + ": " + pack.GetTeam(s.winner).nameKo + " 승리 (" +
                                  std::to_string(s.winsHigher) + "-" + std::to_string(s.winsLower) + ")");
                league::ResolveParticipants(PostseasonFor(ls), ls.seeds, ls.series, ls.divisions);
                bool scheduled = false;
                for (std::size_t n = 0; n < ls.series.size(); ++n) {
                    if (ls.series[n].ready && !ls.series[n].done && ls.series[n].gamesPlayed == 0) {
                        SchedulePostseasonGame(ls, n, today.AddDays(1 + rs.season.postseasonGapDays));
                        scheduled = true;
                        break;
                    }
                }
                if (!scheduled) {
                    FinishSeason(ls);
                }
            }
        }
    }
}

Status Universe::PlayDay(Date today, const AdvanceOptions& opt)
{
    // 1) 리그별 오늘 경기 수집 (우천 취소 판정 포함)
    std::vector<std::vector<std::size_t>> w0(state.seasons.size());
    std::vector<std::vector<std::size_t>> w1(state.seasons.size());
    std::vector<std::vector<std::size_t>> w2(state.seasons.size());
    for (std::size_t li = 0; li < state.seasons.size(); ++li) {
        LeagueSeason& ls = state.seasons[li];
        if (ls.phase == Phase::Regular || ls.phase == Phase::Tiebreak || ls.phase == Phase::Postseason) {
            CollectGames(ls, today, w0[li], w1[li], w2[li]);
        }
    }
    // 2) 1군 + 퓨처스 하루 경기를 한꺼번에 병렬 (15 §2.2): 서스펜디드 재개 → 1차전·단독 → 더블헤더 2차전
    for (int wave = 0; wave < 3; ++wave) {
        std::vector<std::pair<int, std::size_t>> all;
        for (std::size_t li = 0; li < state.seasons.size(); ++li) {
            for (std::size_t i : (wave == 0 ? w0 : wave == 1 ? w1 : w2)[li]) {
                all.emplace_back(static_cast<int>(li), i);
            }
        }
        if (auto st = PlayGames(all, opt); !st) {
            return st;
        }
    }
    // 3) 결과 처리
    for (std::size_t li = 0; li < state.seasons.size(); ++li) {
        LeagueSeason& ls = state.seasons[li];
        std::vector<std::size_t> played = w0[li];
        played.insert(played.end(), w1[li].begin(), w1[li].end());
        played.insert(played.end(), w2[li].begin(), w2[li].end());
        AfterGames(ls, played, today);
        if (ls.phase == Phase::Regular || ls.phase == Phase::Tiebreak) {
            AfterRegularDay(ls, today);
        }
    }
    return Status::Success();
}

Status Universe::AdvanceDay(const AdvanceOptions& opt)
{
    notices.clear();
    const Date today = state.date;
    const int mmdd = Mmdd(today);
    ApplyEffectiveAll(); // 저장된 상태 → 실효 능력치 (불러오기 직후와 같은 출발점)
    EndSpecialEntries(today);

    // 1. 날짜 이벤트 (15 §6.2)
    if (mmdd == 101) {
        JoinDraftees(today);
        IndependentTeamAi(today);
    }
    MilitaryEvents(today);
    EconomyDaily(today); // 연봉·FA·트레이드·외국인·재정 (5단계 M3)
    if (mmdd == static_cast<int>(leagueParams.p.allStarMmdd)) {
        RunAllStar(today); // 올스타전·홈런 더비 (5단계 M4)
    }
    TournamentDay(today); // 국제대회 (5단계 M4)
    DecisionsDaily(today); // 사용자 결정 기한 (5단계 M4)
    if (today.ToYmd().day == 1 && today.Month() >= 4 && today.Month() <= 9) {
        MonthlyGrowth(today);
    }
    if (today.ToYmd().day == 1 && today.Month() >= 5 && today.Month() <= 10) {
        MonthlyForm(today); // 지난달 성적 → 능력치 (15 §24)
    }
    if (const LeagueSeason* top = Season(0); top != nullptr) {
        const rules::RuleSet& rs = TopRules();
        // 사용자가 지명을 맡은 구단이 있으면 지명일 30일 전부터 지원자를 공개한다 (희망 순서를 정할 수 있게)
        const bool userDraft = std::any_of(state.users.begin(), state.users.end(), [](const UserControl& u) { return !u.aiDraft; });
        if (const Date day = NextDraftDay(); userDraft && day > today && day - today <= 30 && DraftPool().empty()) {
            OpenDraftClass(day);
            notices.push_back(std::to_string(day.Year()) + " 신인 드래프트 지원자 공개: " + std::to_string(DraftPool().size()) + "명 (지명일 " + day.ToString() + ")");
        }
        if (mmdd == rs.draft.draftMmdd) {
            RunDraft(today);
        }
        if (mmdd == rs.draft.secondDraftMmdd) {
            RunSecondDraft(today);
        }
        if (mmdd == rs.roster.reserveListMmdd) {
            SettleDraftDuties(today);
            ReserveList(today);
        }
    }
    if (mmdd == static_cast<int>(career.retireMmdd)) {
        Retirements(today);
        HallOfFame(today);
    }
    if (mmdd == static_cast<int>(career.staffMmdd)) {
        StaffOffseason(today);
    }
    if (mmdd == static_cast<int>(career.agingMmdd)) {
        AnnualGrowthAndAging(today);
    }

    // 2. 회복·상태치 (부상 경과, 피로, 컨디션·사기, 비경기 부상)
    DailyCareer(today);
    // 오버롤 변환표는 유니버스 생성 시점(기초 베이스)에만 사용자 지정 분포로 만든다. 이후에는 다시 맞추지 않고
    // 능력치 변화(성장·노화·월간 성적)가 그대로 OVR 에 드러난다 (2026-12-15 사용자 지시, 15 §24)

    // 리그별 개막
    for (LeagueSeason& ls : state.seasons) {
        if (ls.phase == Phase::Preseason && !ls.schedule.empty() && today >= ls.schedule.front().date) {
            ls.phase = Phase::Regular;
            notices.push_back(std::to_string(ls.year) + " " + pack.leagues[static_cast<std::size_t>(ls.league)].nameKo +
                              " 정규시즌 개막");
        }
    }

    // 3. AI 구단 로스터 운영 (구단 ID 순)
    RosterAiDaily(today);

    // 5·6. 경기 → 경기 후 처리
    ApplyManagers();
    RebuildRosters(today);
    ApplyEffectiveAll();
    if (auto st = PlayDay(today, opt); !st) {
        return st;
    }
    AccrueServiceDays(today);

    state.date = today.AddDays(1);
    // 연도 전환: 모든 리그가 끝난 뒤 1월 1일이 되면 새 시즌 일정 생성
    bool allDone = true;
    for (const LeagueSeason& ls : state.seasons) {
        allDone = allDone && ls.phase == Phase::Offseason;
    }
    if (state.date.Year() > state.year && allDone) {
        if (auto st = StartSeason(state.date.Year()); !st) {
            return st;
        }
    }
    SyncPhase();
    return Status::Success();
}

Status Universe::AdvanceDays(int days, const AdvanceOptions& opt)
{
    std::vector<std::string> all;
    for (int i = 0; i < days; ++i) {
        if (auto st = AdvanceDay(opt); !st) {
            return st;
        }
        all.insert(all.end(), notices.begin(), notices.end());
    }
    notices = std::move(all);
    return Status::Success();
}

Status Universe::AdvanceTo(Date date, const AdvanceOptions& opt)
{
    return AdvanceDays(std::max(0, date - state.date), opt);
}

Status Universe::AdvanceToPhase(Phase phase, const AdvanceOptions& opt)
{
    std::vector<std::string> all;
    for (int guard = 0; guard < 800; ++guard) {
        if (state.phase == phase && guard > 0) {
            notices = std::move(all);
            return Status::Success();
        }
        if (auto st = AdvanceDay(opt); !st) {
            return st;
        }
        all.insert(all.end(), notices.begin(), notices.end());
    }
    notices = std::move(all);
    return MakeError(ErrorCode::Internal, "단계 전환을 찾지 못함: " + std::string(PhaseName(phase)));
}

Status Universe::AdvanceSeasons(int seasons, const AdvanceOptions& opt)
{
    // 1군 시즌 n개가 끝날 때(한국시리즈 종료)까지 진행
    auto topArchives = [&]() {
        return std::count_if(state.archives.begin(), state.archives.end(),
                             [](const SeasonArchive& a) { return a.league == 0; });
    };
    std::vector<std::string> all;
    const auto target = topArchives() + std::max(0, seasons);
    for (int guard = 0; topArchives() < target; ++guard) {
        if (guard > 400 * (seasons + 1)) {
            return MakeError(ErrorCode::Internal, "시즌 종료에 도달하지 못함");
        }
        if (auto st = AdvanceDay(opt); !st) {
            return st;
        }
        all.insert(all.end(), notices.begin(), notices.end());
    }
    notices = std::move(all);
    return Status::Success();
}

Result<std::vector<match::GameEvent>> Universe::GameEvents(const GameRecord& g) const
{
    return persist::UnpackEvents(g.eventBlob);
}

Status Universe::RebuildCurrentStats(std::vector<stats::SeasonStatBook>& regular,
                                     std::vector<stats::SeasonStatBook>& postseason) const
{
    regular.assign(pack.leagues.size(), stats::SeasonStatBook{});
    postseason.assign(pack.leagues.size(), stats::SeasonStatBook{});
    for (const GameRecord& g : state.games) {
        if (g.year != state.year) {
            continue; // 저장 전 지난 시즌 경기
        }
        auto ev = GameEvents(g);
        if (!ev) {
            return MakeError(ErrorCode::ParseError, "경기 " + std::to_string(g.id.value) + ": " + ev.GetError().message);
        }
        if (match::EventHash(ev.Value()) != g.eventHash) {
            return MakeError(ErrorCode::ValidationError, "경기 " + std::to_string(g.id.value) + ": 이벤트 해시 불일치");
        }
        const match::BoxScore box = match::BuildBoxScore(ev.Value());
        const stats::GameStats gs = stats::BuildGameStats(pack, ev.Value(), box, g.date.Month());
        const auto li = static_cast<std::size_t>(g.league);
        (g.type == GameType::Postseason ? postseason[li] : regular[li]).AddGame(gs);
    }
    return Status::Success();
}

stats::SeasonReport Universe::RegularReport(int league) const
{
    const LeagueSeason* ls = Season(league);
    return stats::BuildSeasonReport(ls != nullptr ? ls->regularBook : stats::SeasonStatBook{}, statsParams);
}

std::vector<std::string> Universe::CheckIntegrity(bool full) const
{
    std::vector<std::string> out;
    for (const LeagueSeason& ls : state.seasons) {
        const domain::LeagueDef& def = pack.leagues[static_cast<std::size_t>(ls.league)];
        const std::string tag = "[" + def.nameKo + "] ";
        const auto it = ruleSets.find(ls.rulesetId);
        if (it != ruleSets.end()) {
            for (const auto& p : league::ValidateRegularSchedule(ls.schedule, ls.teams, it->second.season.gamesPerTeam,
                                                                 ls.divisions, it->second.season.gamesVsOtherDivision)) {
                out.push_back(tag + "일정: " + p);
            }
        }
        // 경기 기록 ↔ 일정 상태
        std::set<std::uint32_t> recorded;
        for (const GameRecord& g : state.games) {
            if (g.year != ls.year || g.league != ls.league) {
                continue;
            }
            if (!recorded.insert(g.id.value).second) {
                out.push_back(tag + "경기 기록 중복: " + std::to_string(g.id.value));
            }
            if (g.date >= state.date) {
                out.push_back(tag + "미래 날짜 경기 기록: " + std::to_string(g.id.value));
            }
        }
        for (const ScheduledGame& g : ls.schedule) {
            const bool hasRec = recorded.count(g.id.value) > 0;
            if ((g.status == GameStatus::Final) != hasRec) {
                out.push_back(tag + "일정 상태와 경기 기록 불일치: " + std::to_string(g.id.value));
            }
            if (g.status == GameStatus::Scheduled && g.date < state.date) {
                out.push_back(tag + "지난 날짜에 치르지 않은 경기: " + std::to_string(g.id.value) + " " +
                              g.date.ToString());
            }
        }
        // 포스트시즌 브래킷 정합성
        for (std::size_t r = 0; r < ls.series.size(); ++r) {
            const auto& s = ls.series[r];
            int wins[2] = {0, 0};
            for (const GameRecord& g : state.games) {
                if (g.year == ls.year && g.league == ls.league && g.type == GameType::Postseason &&
                    g.roundId == def.postseason.rounds[r].id && !g.tie) {
                    const TeamId w = g.homeRuns > g.awayRuns ? g.home : g.away;
                    ++wins[w == s.higher ? 0 : 1];
                }
            }
            if (s.ready &&
                (wins[0] + def.postseason.rounds[r].higherStartWins != s.winsHigher || wins[1] != s.winsLower)) {
                out.push_back(tag + "포스트시즌 " + def.postseason.rounds[r].id + " 승수 불일치");
            }
        }
        // 순위표 합계: 승 = 패, 득점 = 실점
        int w = 0;
        int l = 0;
        int rf = 0;
        int ra = 0;
        for (const auto& r : Standings(ls.league)) {
            w += r.wins, l += r.losses, rf += r.runsFor, ra += r.runsAgainst;
        }
        if (w != l || rf != ra) {
            out.push_back(tag + "순위표 합계 불일치 (승 " + std::to_string(w) + " 패 " + std::to_string(l) + ")");
        }
    }
    // 선수·로스터 (15 §13 규정·상태·거래)
    if (state.people.size() != pack.players.size()) {
        out.push_back("선수 상태 수 ≠ 선수 수");
        return out;
    }
    if (Season(0) != nullptr) {
        for (auto& p : CheckRosterRules(View(state.date, TeamId{}))) {
            out.push_back(p);
        }
    }
    for (std::size_t i = 0; i < state.people.size(); ++i) {
        const Person& p = state.people[i];
        const domain::Player& pl = pack.players[i];
        const int age = state.year - pl.birthYear;
        if ((p.status == PlayerStatus::Active || p.status == PlayerStatus::Military) && (age < 15 || age > 50)) {
            out.push_back("나이 범위 오류: " + pl.nameKo + " " + std::to_string(age));
        }
        if (p.status == PlayerStatus::Military && p.discharge < state.date) {
            out.push_back("전역일 지난 복무 선수: " + pl.nameKo);
        }
        const bool applicant = p.status == PlayerStatus::Drafted && NextDraftDay() - state.date <= 31; // 지명 전 공개된 지원자
        if ((p.status == PlayerStatus::Active || p.status == PlayerStatus::Drafted) && !p.org.IsValid() && !applicant) {
            out.push_back("소속 없는 현역 선수: " + pl.nameKo);
        }
        if ((p.status == PlayerStatus::Retired || p.status == PlayerStatus::FreeAgent) && (p.org.IsValid() || p.registered)) {
            out.push_back("은퇴·무소속 선수의 소속·등록: " + pl.nameKo);
        }
    }
    // 거래 재생: 이번 시즌 마지막 등록 관련 거래와 현재 등록 상태가 맞는지
    {
        std::map<std::uint32_t, bool> lastReg;
        for (const Transaction& t : state.txns) {
            if (!t.player.IsValid()) {
                continue;
            }
            switch (t.type) {
            case TxnType::Register:
            case TxnType::IlActivate: lastReg[t.player.value] = true; break;
            case TxnType::Deregister:
            case TxnType::IlPlace:
            case TxnType::Release:
            case TxnType::Enlist:
            case TxnType::Retire:
            case TxnType::SecondDraft:
            case TxnType::Trade:
            case TxnType::FaCompensation:
            case TxnType::FaFile:
            case TxnType::Posting: lastReg[t.player.value] = false; break;
            default: break;
            }
        }
        for (const auto& [pid, reg] : lastReg) {
            if (state.people[pid].registered != reg) {
                out.push_back("거래 기록과 등록 상태 불일치: " + pack.players[pid].nameKo);
            }
        }
    }
    // 경제 (5단계 M3): 장부 = 기초 + 수입·지출, 계약 구단 = 소속, 최저 연봉, FA·해외 상태
    if (!state.finance.empty()) {
        for (TeamId t : pack.TopTeams()) {
            const TeamFinance& f = state.finance[t.value];
            Money flow = f.current.opening;
            for (Money m : f.current.sum) {
                flow += m;
            }
            if (flow != f.balance) {
                out.push_back("재정 장부 불일치: " + pack.teams[t.value].shortName);
            }
        }
        const int year = state.date.Year();
        const int mmdd = Mmdd(state.date);
        const bool contractSeason = mmdd >= 201 && mmdd <= 1031; // 연봉 협상 기간 밖
        for (std::size_t i = 0; i < state.people.size(); ++i) {
            const Person& p = state.people[i];
            const domain::Player& pl = pack.players[i];
            const Contract& c = p.econ.contract;
            if (p.status == PlayerStatus::Active && p.org.IsValid() &&
                pack.teams[p.org.value].level == domain::TeamLevel::First) {
                if (c.type != ContractType::None && c.team != p.org) {
                    out.push_back("계약 구단과 소속 불일치: " + pl.nameKo);
                }
                if (contractSeason && !c.Active(year)) {
                    out.push_back("이번 시즌 계약 없는 소속 선수: " + pl.nameKo);
                }
                if (c.Active(year) && pl.origin == domain::Origin::Domestic && c.SalaryFor(year) < MinSalary(year)) {
                    out.push_back("최저 연봉 미만: " + pl.nameKo + " (" + std::to_string(year) + " " + MoneyKo(c.SalaryFor(year)) +
                                  ", 계약 " + std::to_string(c.startYear) + "~" + std::to_string(c.endYear) + " 유형 " +
                                  std::to_string(static_cast<int>(c.type)) + ")");
                }
            }
            if (p.econ.faFiled && p.status != PlayerStatus::FreeAgent) {
                out.push_back("FA 신청 상태 불일치: " + pl.nameKo);
            }
            if (p.status == PlayerStatus::Overseas && (p.org.IsValid() || p.registered)) {
                out.push_back("해외 진출 선수의 소속·등록: " + pl.nameKo);
            }
        }
    }
    // 기록 캐시 = 이벤트 재계산
    if (full) {
        std::vector<stats::SeasonStatBook> reg;
        std::vector<stats::SeasonStatBook> post;
        if (auto st = RebuildCurrentStats(reg, post); !st) {
            out.push_back("기록 재계산 실패: " + st.GetError().message);
        } else {
            auto same = [](const stats::SeasonStatBook& a, const stats::SeasonStatBook& b) {
                if (a.Lines().size() != b.Lines().size() || a.Games() != b.Games() ||
                    a.League().runs != b.League().runs || a.League().outs != b.League().outs) {
                    return false;
                }
                for (const auto& [k, la] : a.Lines()) {
                    const auto f = b.Lines().find(k);
                    if (f == b.Lines().end()) {
                        return false;
                    }
                    const auto& lb = f->second;
                    if (la.bat.pa != lb.bat.pa || la.bat.h != lb.bat.h || la.bat.hr != lb.bat.hr ||
                        la.bat.rbi != lb.bat.rbi || la.pit.outs != lb.pit.outs || la.pit.er != lb.pit.er ||
                        la.pit.w != lb.pit.w || la.fld.TotalOuts() != lb.fld.TotalOuts()) {
                        return false;
                    }
                }
                return true;
            };
            for (const LeagueSeason& ls : state.seasons) {
                const auto li = static_cast<std::size_t>(ls.league);
                if (!same(reg[li], ls.regularBook)) {
                    out.push_back("정규시즌 기록 캐시 ≠ 이벤트 재계산 (리그 " + std::to_string(ls.league) + ")");
                }
                if (!same(post[li], ls.postseasonBook)) {
                    out.push_back("포스트시즌 기록 캐시 ≠ 이벤트 재계산 (리그 " + std::to_string(ls.league) + ")");
                }
                long long runs = 0;
                for (const GameRecord& g : state.games) {
                    if (g.year == state.year && g.league == ls.league && g.type != GameType::Postseason) {
                        runs += g.awayRuns + g.homeRuns;
                    }
                }
                if (runs != ls.regularBook.League().runs) {
                    out.push_back("시즌 기록 득점 합계 ≠ 경기 득점 합계 (리그 " + std::to_string(ls.league) + ")");
                }
            }
        }
    }
    return out;
}

} // namespace kbu::universe
