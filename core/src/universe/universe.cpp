#include "kbu/universe/universe.hpp"

#include "kbu/base/assert.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/persist/event_codec.hpp"
#include "kbu/random/rng.hpp"

#include <algorithm>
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

constexpr int kPitcherLogDays = 7;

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
    return Status::Success();
}

const rules::RuleSet& Universe::RuleSetFor(const std::string& id)
{
    auto it = ruleSets.find(id);
    if (it == ruleSets.end()) {
        auto r = rules::ResolveRuleSet(pack, id);
        KBU_ASSERT_MSG(r.Ok(), "RuleSet 해석 실패");
        it = ruleSets.emplace(id, std::move(r).Value()).first;
    }
    return it->second;
}

Result<std::unique_ptr<Universe>> Universe::Create(const std::filesystem::path& packDir, std::uint64_t seed,
                                                   int startYear)
{
    std::unique_ptr<Universe> u(new Universe());
    if (auto st = u->Init(packDir); !st) {
        return st.GetError();
    }
    u->state.seed = seed;
    u->state.date = Date::FromYmd(startYear, 1, 1);
    u->state.year = startYear;
    if (auto st = u->StartSeason(startYear); !st) {
        return st.GetError();
    }
    return u;
}

Result<std::unique_ptr<Universe>> Universe::FromState(const std::filesystem::path& packDir, UniverseState state)
{
    std::unique_ptr<Universe> u(new Universe());
    if (auto st = u->Init(packDir); !st) {
        return st.GetError();
    }
    u->state = std::move(state);
    for (const LeagueSeason& ls : u->state.seasons) {
        u->RuleSetFor(ls.rulesetId);
        u->RuleSetFor(ls.postseasonRulesetId);
    }
    // 기록 캐시는 이벤트에서 다시 만든다 (15 §5.3)
    stats::SeasonStatBook reg;
    stats::SeasonStatBook post;
    if (auto st = u->RebuildCurrentStats(reg, post); !st) {
        return st.GetError();
    }
    u->state.regularBook = std::move(reg);
    u->state.postseasonBook = std::move(post);
    return u;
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

Status Universe::StartSeason(int year)
{
    state.year = year;
    state.seasons.clear();
    state.teamGamesThisSeason.clear();
    state.regularBook.Clear();
    state.postseasonBook.Clear();
    state.seasonHash = 0;
    for (std::size_t li = 0; li < pack.leagues.size(); ++li) {
        const domain::LeagueDef& def = pack.leagues[li];
        LeagueSeason ls;
        ls.league = static_cast<int>(li);
        ls.year = year;
        ls.rulesetId = FindYearRuleSet(pack, def.rulesetPrefix, "", year);
        if (ls.rulesetId.empty()) {
            return MakeError(ErrorCode::NotFound, def.sourceId + ": " + std::to_string(year) + "년 이전 RuleSet 없음");
        }
        ls.postseasonRulesetId = FindYearRuleSet(pack, def.rulesetPrefix, def.postseasonRulesetSuffix, year);
        if (ls.postseasonRulesetId.empty()) {
            ls.postseasonRulesetId = ls.rulesetId;
        }
        const rules::RuleSet& rs = RuleSetFor(ls.rulesetId);
        const std::uint64_t seed =
            random::DeriveSeed(random::DeriveSeed(state.seed, "schedule"), static_cast<std::uint64_t>(year * 64 + li));
        auto sch = league::GenerateRegularSchedule(def.teams, rs.season, year, ls.league, seed, state.nextGameId);
        if (!sch) {
            return sch.GetError();
        }
        ls.schedule = std::move(sch).Value();
        ls.regularEnd = ls.schedule.empty() ? Date::FromYmd(year, 10, 1) : ls.schedule.back().date;
        state.seasons.push_back(std::move(ls));
    }
    notices.push_back(std::to_string(year) + " 시즌 일정 생성");
    return Status::Success();
}

std::vector<PlayerId> Universe::Unavailable(TeamId team, Date date) const
{
    // 4단계 간이 시즌과 같은 휴식 규칙 (12 §4.10): 50구 이상 → 4일 휴식, 전날 30구 이상 → 휴식, 이틀 연속 → 휴식
    std::vector<PlayerId> out;
    for (PlayerId id : pack.GetTeam(team).roster) {
        const auto it = state.pitcherLog.find(id.value);
        if (it == state.pitcherLog.end()) {
            continue;
        }
        bool rest = false;
        bool yesterday = false;
        bool twoDaysAgo = false;
        bool today = false;
        for (const auto& a : it->second) {
            const int ago = date - a.date;
            if (ago == 0) {
                today = true; // 더블헤더 1차전 등판
            }
            if (a.pitches >= 50 && ago <= 4) {
                rest = true;
            }
            if (ago == 1) {
                yesterday = true;
                rest = rest || a.pitches >= 30;
            }
            if (ago == 2) {
                twoDaysAgo = true;
            }
        }
        if (rest || today || (yesterday && twoDaysAgo)) {
            out.push_back(id);
        }
    }
    // 긴급 투입: 출전 가능한 투수가 너무 적으면(더블헤더·연전) 가장 많이 쉰 투수부터 다시 쓴다.
    // (KBO 더블헤더 특별 엔트리 +1 등 엔트리 운영은 M2 로스터 모듈에서)
    constexpr int kMinPitchersAvailable = 5;
    int available = 0;
    std::vector<std::pair<long long, PlayerId>> tired; // (휴식 점수, 선수) — 클수록 덜 지침
    for (PlayerId id : pack.GetTeam(team).roster) {
        if (pack.GetPlayer(id).role != domain::RegisteredRole::Pitcher) {
            continue;
        }
        if (std::find(out.begin(), out.end(), id) == out.end()) {
            ++available;
            continue;
        }
        int lastAgo = 99;
        int recent = 0;
        for (const auto& a : state.pitcherLog.at(id.value)) {
            lastAgo = std::min(lastAgo, date - a.date);
            recent += a.pitches;
        }
        tired.emplace_back(static_cast<long long>(lastAgo) * 1000 - recent, id);
    }
    std::stable_sort(tired.begin(), tired.end(), [](const auto& a, const auto& b) {
        return a.first > b.first || (a.first == b.first && a.second < b.second);
    });
    for (std::size_t k = 0; available < kMinPitchersAvailable && k < tired.size(); ++k, ++available) {
        out.erase(std::find(out.begin(), out.end(), tired[k].second));
    }
    return out;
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

Status Universe::PlayGames(const std::vector<std::size_t>& idx, LeagueSeason& ls, const AdvanceOptions& opt)
{
    if (idx.empty()) {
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
    };
    std::vector<Job> jobs(idx.size());
    const rules::RuleSet& regular = RuleSetFor(ls.rulesetId);
    const rules::RuleSet& post = RuleSetFor(ls.postseasonRulesetId);
    for (std::size_t k = 0; k < idx.size(); ++k) {
        const ScheduledGame& g = ls.schedule[idx[k]];
        Job& j = jobs[k];
        j.setup.away.team = g.away;
        j.setup.home.team = g.home;
        j.setup.away.rotationSlot = state.teamGamesThisSeason[g.away.value] % 5;
        j.setup.home.rotationSlot = state.teamGamesThisSeason[g.home.value] % 5;
        j.setup.away.unavailable = Unavailable(g.away, g.date);
        j.setup.home.unavailable = Unavailable(g.home, g.date);
        j.setup.seed = random::DeriveSeed(random::DeriveSeed(state.seed, "game"), g.id.value);
        j.setup.month = g.date.Month();
        j.rs = g.type == GameType::Postseason ? &post : &regular;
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
    const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
    const unsigned threads = opt.threads > 0 ? static_cast<unsigned>(opt.threads) : hw;
    if (threads <= 1 || jobs.size() <= 1) {
        for (std::size_t k = 0; k < jobs.size(); ++k) {
            work(k);
        }
    } else {
        std::vector<std::thread> pool;
        for (std::size_t k = 0; k < jobs.size(); ++k) {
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
    // 일정 순서로 반영 (S9)
    for (std::size_t k = 0; k < jobs.size(); ++k) {
        Job& j = jobs[k];
        ScheduledGame& g = ls.schedule[idx[k]];
        if (!j.ok) {
            return MakeError(ErrorCode::Internal,
                             "경기 " + std::to_string(g.id.value) + " (" + g.date.ToString() + " " +
                                 pack.GetTeam(g.away).shortName + " @ " + pack.GetTeam(g.home).shortName +
                                 ", 출전 불가 " + std::to_string(j.setup.away.unavailable.size()) + "/" +
                                 std::to_string(j.setup.home.unavailable.size()) + ") 실패: " + j.error);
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
            state.postseasonBook.AddGame(gs);
        } else {
            state.regularBook.AddGame(gs); // 순위결정전은 정규시즌 기록에 포함 (KBO 관례 — 가정)
        }
        state.hash = Combine(state.hash, rec.eventHash);
        state.seasonHash = Combine(state.seasonHash, rec.eventHash);
        ++state.teamGamesThisSeason[g.away.value];
        ++state.teamGamesThisSeason[g.home.value];
        for (const auto& u : rec.usage) {
            state.pitcherLog[u.pitcher.value].push_back(PitcherOuting{g.date, u.pitches});
        }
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
    ls.series = league::InitBracket(def.postseason, ls.seeds);
    state.phase = Phase::Postseason;
    notices.push_back(std::to_string(ls.year) + " 정규시즌 종료 → 포스트시즌");
    // 참가자가 정해진 첫 라운드(들) 1차전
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
    ls.champion = league::Champion(ls.series);
    SeasonArchive a;
    a.year = ls.year;
    a.league = ls.league;
    a.standings = Standings(ls.league);
    a.series = ls.series;
    a.champion = ls.champion;
    a.regular = state.regularBook;
    a.postseason = state.postseasonBook;
    a.hash = state.seasonHash;
    std::vector<TeamId> order;
    for (const auto& r : a.standings) {
        order.push_back(r.team);
    }
    state.prevSeasonOrder[ls.league] = order;
    state.archives.push_back(std::move(a));
    state.phase = Phase::Offseason;
    notices.push_back(std::to_string(ls.year) + " 시즌 종료" +
                      (ls.champion.IsValid() ? " — 우승: " + pack.GetTeam(ls.champion).nameKo : ""));
}

void Universe::AfterRegularDay(LeagueSeason& ls)
{
    for (const ScheduledGame& g : ls.schedule) {
        if (g.type == GameType::Regular && g.status != GameStatus::Final) {
            return; // 아직 남은 정규시즌 경기
        }
        if (g.type == GameType::Tiebreak && g.status != GameStatus::Final) {
            return;
        }
    }
    const domain::LeagueDef& def = pack.leagues[static_cast<std::size_t>(ls.league)];
    const rules::RuleSet& rs = RuleSetFor(ls.rulesetId);
    const Date next = state.date.AddDays(1);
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
        state.phase = Phase::Tiebreak;
        notices.push_back(std::to_string(need.front().rank) + "위 순위결정전 편성: " + pack.GetTeam(g.away).nameKo +
                          " @ " + pack.GetTeam(g.home).nameKo + " (" + next.ToString() + ")");
        return;
    }
    StartPostseason(ls, next.AddDays(rs.season.postseasonGapDays));
}

Status Universe::PlayDay(const AdvanceOptions& opt)
{
    const Date today = state.date;
    for (LeagueSeason& ls : state.seasons) {
        const rules::RuleSet& rs = RuleSetFor(ls.rulesetId);
        // 1) 오늘 경기 수집 + 우천 취소 판정 (경기 전, 무상태 난수)
        std::vector<std::size_t> wave1;
        std::vector<std::size_t> wave2; // 더블헤더 2차전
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
            random::Rng rng(random::DeriveSeed(
                random::DeriveSeed(random::DeriveSeed(state.seed, "rainout"), g.id.value),
                static_cast<std::uint64_t>(static_cast<std::uint32_t>(today.Days()))));
            const bool rainedOut = g.doubleheader != 2 && rng.Bernoulli(p);
            if (rainedOut) {
                ++ls.rainouts;
                g.status = GameStatus::Postponed;
                if (g.type == GameType::Regular) {
                    league::ReschedulePostponed(ls.schedule, i, rs.season, ls.regularEnd);
                    if (ls.schedule[i].doubleheader == 1) {
                        ++ls.doubleheaders;
                    }
                    notices.push_back("우천 취소: " + pack.GetTeam(g.away).nameKo + " @ " +
                                      pack.GetTeam(g.home).nameKo + " → " + ls.schedule[i].date.ToString() +
                                      (ls.schedule[i].doubleheader == 1 ? " 더블헤더" : ""));
                } else {
                    g.date = today.AddDays(1); // 순위결정전·포스트시즌: 다음 날로 순연
                    g.status = GameStatus::Scheduled;
                    notices.push_back("우천 순연: " + g.roundId + " → " + g.date.ToString());
                }
                continue;
            }
            (g.doubleheader == 2 ? wave2 : wave1).push_back(i);
        }
        // 더블헤더 1차전이 우천 취소된 경우 2차전은 단독 경기로
        for (std::size_t i : wave2) {
            bool firstPlaying = false;
            for (std::size_t j : wave1) {
                const auto& a = ls.schedule[j];
                firstPlaying = firstPlaying || (a.doubleheader == 1 && a.home == ls.schedule[i].home);
            }
            if (!firstPlaying) {
                ls.schedule[i].doubleheader = 0;
            }
        }
        std::sort(wave1.begin(), wave1.end(), [&](std::size_t a, std::size_t b) {
            return ls.schedule[a].id < ls.schedule[b].id;
        });
        std::vector<std::size_t> wave2Final;
        for (std::size_t i : wave2) {
            if (ls.schedule[i].doubleheader == 0) {
                wave1.push_back(i);
            } else {
                wave2Final.push_back(i);
            }
        }
        if (auto st = PlayGames(wave1, ls, opt); !st) {
            return st;
        }
        if (auto st = PlayGames(wave2Final, ls, opt); !st) {
            return st;
        }

        // 2) 결과 처리
        std::vector<std::size_t> played = wave1;
        played.insert(played.end(), wave2Final.begin(), wave2Final.end());
        for (std::size_t i : played) {
            ScheduledGame& g = ls.schedule[i];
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
                const TeamId winner =
                    rec->tie ? TeamId{} : (rec->homeRuns > rec->awayRuns ? rec->home : rec->away);
                league::RecordSeriesGame(round, s, winner);
                if (!s.done) {
                    // 다음 경기: 홈 구장이 바뀌면 이동일 (가정)
                    const TeamId nextHome = league::HomeTeamForGame(round, s, s.gamesPlayed);
                    const int gap = (rs.season.postseasonTravelDay && nextHome != g.home) ? 2 : 1;
                    SchedulePostseasonGame(ls, r, today.AddDays(gap));
                } else {
                    notices.push_back(round.nameKo + ": " + pack.GetTeam(s.winner).nameKo + " 승리 (" +
                                      std::to_string(s.winsHigher) + "-" + std::to_string(s.winsLower) + ")");
                    league::ResolveParticipants(def.postseason, ls.seeds, ls.series);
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
        if (state.phase == Phase::Regular || state.phase == Phase::Tiebreak) {
            AfterRegularDay(ls);
        }
    }
    return Status::Success();
}

Status Universe::AdvanceDay(const AdvanceOptions& opt)
{
    notices.clear();
    const Date today = state.date;
    if (state.phase == Phase::Preseason) {
        for (const LeagueSeason& ls : state.seasons) {
            if (!ls.schedule.empty() && today >= ls.schedule.front().date) {
                state.phase = Phase::Regular;
                notices.push_back(std::to_string(ls.year) + " 정규시즌 개막");
            }
        }
    }
    if (state.phase == Phase::Regular || state.phase == Phase::Tiebreak || state.phase == Phase::Postseason) {
        if (auto st = PlayDay(opt); !st) {
            return st;
        }
    }
    // 최근 등판 기록 정리
    for (auto it = state.pitcherLog.begin(); it != state.pitcherLog.end();) {
        auto& v = it->second;
        v.erase(std::remove_if(v.begin(), v.end(),
                               [&](const PitcherOuting& o) { return today - o.date >= kPitcherLogDays; }),
                v.end());
        it = v.empty() ? state.pitcherLog.erase(it) : std::next(it);
    }
    state.date = today.AddDays(1);
    // 연도 전환: 1월 1일이 되면 새 시즌 일정 생성 (6.2 의 1월 이벤트는 M2·M3)
    if (state.date.Year() > state.year && state.phase == Phase::Offseason) {
        if (auto st = StartSeason(state.date.Year()); !st) {
            return st;
        }
        state.phase = Phase::Preseason;
    }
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
    // 시즌 n개가 끝날 때(한국시리즈 종료)까지 진행
    std::vector<std::string> all;
    const std::size_t target = state.archives.size() + static_cast<std::size_t>(std::max(0, seasons));
    for (int guard = 0; state.archives.size() < target; ++guard) {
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

Status Universe::RebuildCurrentStats(stats::SeasonStatBook& regular, stats::SeasonStatBook& postseason) const
{
    regular.Clear();
    postseason.Clear();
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
        (g.type == GameType::Postseason ? postseason : regular).AddGame(gs);
    }
    return Status::Success();
}

stats::SeasonReport Universe::RegularReport() const
{
    return stats::BuildSeasonReport(state.regularBook, statsParams);
}

std::vector<std::string> Universe::CheckIntegrity(bool full) const
{
    std::vector<std::string> out;
    for (const LeagueSeason& ls : state.seasons) {
        const domain::LeagueDef& def = pack.leagues[static_cast<std::size_t>(ls.league)];
        const auto it = ruleSets.find(ls.rulesetId);
        if (it != ruleSets.end()) {
            for (const auto& p : league::ValidateRegularSchedule(ls.schedule, def.teams, it->second.season.gamesPerTeam)) {
                out.push_back("일정: " + p);
            }
        }
        // 경기 기록 ↔ 일정 상태
        std::set<std::uint32_t> recorded;
        for (const GameRecord& g : state.games) {
            if (g.year != ls.year || g.league != ls.league) {
                continue;
            }
            if (!recorded.insert(g.id.value).second) {
                out.push_back("경기 기록 중복: " + std::to_string(g.id.value));
            }
            if (g.date >= state.date) {
                out.push_back("미래 날짜 경기 기록: " + std::to_string(g.id.value));
            }
        }
        std::set<std::pair<std::uint32_t, std::int32_t>> busy;
        for (const ScheduledGame& g : ls.schedule) {
            const bool hasRec = recorded.count(g.id.value) > 0;
            if ((g.status == GameStatus::Final) != hasRec) {
                out.push_back("일정 상태와 경기 기록 불일치: " + std::to_string(g.id.value));
            }
            if (g.status == GameStatus::Scheduled && g.date < state.date) {
                out.push_back("지난 날짜에 치르지 않은 경기: " + std::to_string(g.id.value) + " " + g.date.ToString());
            }
        }
        // 포스트시즌 브래킷 정합성
        for (std::size_t r = 0; r < ls.series.size(); ++r) {
            const auto& s = ls.series[r];
            int wins[2] = {0, 0};
            for (const GameRecord& g : state.games) {
                if (g.year == ls.year && g.type == GameType::Postseason && g.roundId == def.postseason.rounds[r].id && !g.tie) {
                    const TeamId w = g.homeRuns > g.awayRuns ? g.home : g.away;
                    ++wins[w == s.higher ? 0 : 1];
                }
            }
            if (s.ready && (wins[0] + def.postseason.rounds[r].higherStartWins != s.winsHigher ||
                            wins[1] != s.winsLower)) {
                out.push_back("포스트시즌 " + def.postseason.rounds[r].id + " 승수 불일치");
            }
        }
    }
    // 순위표 합계: 승 = 패, 득점 = 실점
    for (const LeagueSeason& ls : state.seasons) {
        int w = 0;
        int l = 0;
        int rf = 0;
        int ra = 0;
        for (const auto& r : Standings(ls.league)) {
            w += r.wins, l += r.losses, rf += r.runsFor, ra += r.runsAgainst;
        }
        if (w != l || rf != ra) {
            out.push_back("순위표 합계 불일치 (승 " + std::to_string(w) + " 패 " + std::to_string(l) + ")");
        }
    }
    // 기록 캐시 = 이벤트 재계산
    if (full) {
        stats::SeasonStatBook reg;
        stats::SeasonStatBook post;
        if (auto st = RebuildCurrentStats(reg, post); !st) {
            out.push_back("기록 재계산 실패: " + st.GetError().message);
        } else {
            auto same = [](const stats::SeasonStatBook& a, const stats::SeasonStatBook& b) {
                if (a.Lines().size() != b.Lines().size() || a.Games() != b.Games() ||
                    a.League().runs != b.League().runs || a.League().outs != b.League().outs) {
                    return false;
                }
                for (const auto& [k, la] : a.Lines()) {
                    const auto it = b.Lines().find(k);
                    if (it == b.Lines().end()) {
                        return false;
                    }
                    const auto& lb = it->second;
                    if (la.bat.pa != lb.bat.pa || la.bat.h != lb.bat.h || la.bat.hr != lb.bat.hr ||
                        la.bat.rbi != lb.bat.rbi || la.pit.outs != lb.pit.outs || la.pit.er != lb.pit.er ||
                        la.pit.w != lb.pit.w || la.fld.TotalOuts() != lb.fld.TotalOuts()) {
                        return false;
                    }
                }
                return true;
            };
            if (!same(reg, state.regularBook)) {
                out.push_back("정규시즌 기록 캐시 ≠ 이벤트 재계산");
            }
            if (!same(post, state.postseasonBook)) {
                out.push_back("포스트시즌 기록 캐시 ≠ 이벤트 재계산");
            }
        }
        // 기록 합계 = 경기 합계 (팀 득점)
        long long runs = 0;
        for (const GameRecord& g : state.games) {
            if (g.year == state.year && g.type != GameType::Postseason) {
                runs += g.awayRuns + g.homeRuns;
            }
        }
        if (runs != state.regularBook.League().runs) {
            out.push_back("시즌 기록 득점 합계 ≠ 경기 득점 합계");
        }
    }
    return out;
}

} // namespace kbu::universe
