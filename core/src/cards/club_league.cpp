#include "kbu/cards/club_league.hpp"

#include "kbu/match/engine.hpp"
#include "kbu/match/events.hpp"
#include "kbu/random/rng.hpp"

#include <algorithm>
#include <array>
#include <set>

namespace kbu::cards {
namespace {

constexpr int kCardsPerSide = 27; // MakeClubGame 이 한 쪽마다 붙이는 카드 선수 수 (타순 9 · 후보 5 · 선발 5 · 불펜 8)

// 경기에서 던진 투수의 카드 id (MakeClubGame 은 원정 27장, 홈 27장 순서로 팩 끝에 붙인다)
std::string CardOf(const Lineup& away, const Lineup& home, std::size_t baseSize, PlayerId id)
{
    if (id.value < baseSize) {
        return {};
    }
    const std::size_t k = id.value - baseSize;
    if (k >= 2 * kCardsPerSide) {
        return {};
    }
    const Lineup& l = k < kCardsPerSide ? away : home;
    std::size_t i = k % kCardsPerSide;
    if (i < 9) {
        return l.order[i];
    }
    i -= 9;
    if (i < 5) {
        return l.bench[i];
    }
    i -= 5;
    if (i < 5) {
        return l.rotation[i];
    }
    return l.bullpen[i - 5];
}

// 쉬는 경기: 불펜이 20구 이상이면 1경기, 40구 이상이면 2경기 (선발은 로테이션으로 쉰다)
int RestAfter(int pitches)
{
    return pitches >= 40 ? 2 : pitches >= 20 ? 1 : 0;
}

void Rest(LeagueTeam& t, const std::vector<std::pair<std::string, int>>& relief)
{
    for (auto it = t.rest.begin(); it != t.rest.end();) {
        if (--it->second <= 0) {
            it = t.rest.erase(it);
        }
        else {
            ++it;
        }
    }
    for (const auto& [card, pitches] : relief) {
        const int r = RestAfter(pitches);
        if (r > 0) {
            int& slot = t.rest[card];
            slot = std::max(slot, r);
        }
    }
}

const Lineup& LineupOf(const League& league, const Club& club, int team)
{
    return team == 0 ? club.lineup : league.teams[static_cast<std::size_t>(team)].lineup;
}

// 한 경기 결과를 리그에 반영한다: 성적(정규시즌), 투수 휴식, AI 로테이션. 내 로테이션은 FinishGame 이 돌린다
void Apply(League& league, const Club& club, int away, int home, const match::GameSummary& s, std::size_t baseSize, bool postseason)
{
    const Lineup& la = LineupOf(league, club, away);
    const Lineup& lh = LineupOf(league, club, home);
    std::array<std::vector<std::pair<std::string, int>>, 2> relief;
    for (const match::PitcherUsage& u : s.usage) {
        if (u.starter) {
            continue;
        }
        const std::string card = CardOf(la, lh, baseSize, u.pitcher);
        if (!card.empty()) {
            relief[u.team == match::kHome ? 1 : 0].emplace_back(card, u.pitches);
        }
    }
    LeagueTeam& a = league.teams[static_cast<std::size_t>(away)];
    LeagueTeam& h = league.teams[static_cast<std::size_t>(home)];
    Rest(a, relief[0]);
    Rest(h, relief[1]);
    for (int t : {away, home}) {
        if (t != 0) {
            LeagueTeam& x = league.teams[static_cast<std::size_t>(t)];
            x.rotationSlot = (x.rotationSlot + 1) % 5;
        }
    }
    if (postseason) {
        return;
    }
    a.runsFor += s.awayRuns;
    a.runsAgainst += s.homeRuns;
    h.runsFor += s.homeRuns;
    h.runsAgainst += s.awayRuns;
    if (s.awayRuns == s.homeRuns) {
        ++a.ties;
        ++h.ties;
    }
    else if (s.awayRuns > s.homeRuns) {
        ++a.wins;
        ++h.losses;
    }
    else {
        ++h.wins;
        ++a.losses;
    }
}

// 시리즈 한 경기의 홈: 준결승(2선승) 1·3차전, 결승(3선승) 1·2·5차전은 순위가 높은 팀 홈
bool HighIsHome(const LeagueSeries& s, int game)
{
    if (s.need <= 2) {
        return game != 2;
    }
    return game != 3 && game != 4;
}

void ScoreSeries(LeagueSeries& s, int away, const match::GameSummary& g)
{
    ++s.played;
    if (g.awayRuns == g.homeRuns) {
        if (s.played >= s.need * 2 + 3) { // 무승부가 끝없이 이어지면 순위가 높은 팀이 올라간다
            s.highWins = s.need;
        }
        return;
    }
    const int winner = (g.awayRuns > g.homeRuns) == (away == s.high) ? s.high : s.low;
    (winner == s.high ? s.highWins : s.lowWins) += 1;
}

std::pair<std::size_t, std::size_t> PhaseSeries(int phase)
{
    return phase == 1 ? std::pair<std::size_t, std::size_t>{0, 2} : std::pair<std::size_t, std::size_t>{2, 3};
}

std::uint64_t PostSeed(const League& league, std::size_t series, int played)
{
    return random::DeriveSeed(league.seed, 5000 + series * 50 + static_cast<std::uint64_t>(played));
}

Result<match::GameSummary> Play(const LeagueSim& sim, const League& league, const Club& club, int away, int home, bool postseason,
                                std::uint64_t seed)
{
    LeagueMatch m;
    m.away = away;
    m.home = home;
    auto game = MakeClubGame(sim.pack, sim.catalog, LeagueSide(league, club, away), LeagueSide(league, club, home),
                             LeagueStadium(club, m), seed);
    if (!game) {
        return game.GetError();
    }
    const rules::RuleSet rules = LeagueRules(league, sim.rules, postseason);
    match::StatisticalModel model(game.Value().pack, sim.params);
    match::MatchEngine engine(game.Value().pack, rules, model, sim.params);
    match::EventLog log;
    return engine.Play(game.Value().setup, &log);
}

// 포스트시즌 하루: 지금 단계에서 아직 안 끝난 시리즈마다 한 경기 (skipMine 이면 내 시리즈는 뺀다)
Status PlayPostDay(League& league, const Club& club, const LeagueSim& sim, bool skipMine)
{
    const auto [from, to] = PhaseSeries(league.phase);
    for (std::size_t i = from; i < to && i < league.series.size(); ++i) {
        LeagueSeries& s = league.series[i];
        if (s.Done() || (skipMine && (s.high == 0 || s.low == 0))) {
            continue;
        }
        const int game = s.played + 1;
        const bool highHome = HighIsHome(s, game);
        const int home = highHome ? s.high : s.low;
        const int away = highHome ? s.low : s.high;
        auto r = Play(sim, league, club, away, home, true, PostSeed(league, i, s.played));
        if (!r) {
            return r.GetError();
        }
        Apply(league, club, away, home, r.Value(), sim.pack.players.size(), true);
        ScoreSeries(s, away, r.Value());
    }
    return Status::Success();
}

// 단계가 끝났으면 다음 단계로 (준결승 → 결승 → 끝)
void Advance(League& league)
{
    if (league.phase == 1 && league.series.size() >= 2 && league.series[0].Done() && league.series[1].Done()) {
        const int a = league.series[0].Winner();
        const int b = league.series[1].Winner();
        const auto rank = [&league](int t) { return std::find(league.standing.begin(), league.standing.end(), t) - league.standing.begin(); };
        LeagueSeries f;
        f.high = rank(a) < rank(b) ? a : b;
        f.low = f.high == a ? b : a;
        f.need = 3;
        league.series.push_back(f);
        league.phase = 2;
    }
    else if (league.phase == 2 && league.series.size() >= 3 && league.series[2].Done()) {
        league.phase = 3;
    }
}

bool StillIn(const League& league)
{
    if (league.phase == 0) {
        return true;
    }
    const auto [from, to] = PhaseSeries(league.phase);
    for (std::size_t i = from; i < to && i < league.series.size(); ++i) {
        const LeagueSeries& s = league.series[i];
        if (!s.Done() && (s.high == 0 || s.low == 0)) {
            return true;
        }
    }
    return false;
}

int PlaceOf(const League& league, int team)
{
    if (league.series.size() >= 3 && league.series[2].Done()) {
        if (league.series[2].Winner() == team) {
            return 1;
        }
        if (league.series[2].Loser() == team) {
            return 2;
        }
        const int l0 = league.series[0].Loser();
        const int l1 = league.series[1].Loser();
        if (team == l0 || team == l1) {
            const auto rank = [&league](int t) { return std::find(league.standing.begin(), league.standing.end(), t) - league.standing.begin(); };
            const int other = team == l0 ? l1 : l0;
            return rank(team) < rank(other) ? 3 : 4;
        }
    }
    const auto it = std::find(league.standing.begin(), league.standing.end(), team);
    return static_cast<int>(it - league.standing.begin()) + 1;
}

} // namespace

Status StartLeague(Club& club, const Catalog& catalog, int length, int innings)
{
    if (club.league.active) {
        return MakeError(ErrorCode::ValidationError, "진행 중인 리그가 있습니다");
    }
    if ((length != 7 && length != 18) || (innings != 3 && innings != 9)) {
        return MakeError(ErrorCode::ValidationError, "리그는 7·18경기, 3·9이닝만 고를 수 있습니다");
    }
    std::set<std::string> orgSet;
    for (const Card& c : catalog.Cards()) {
        if (c.series == "live27" && c.orgTeamId != club.startTeam) {
            orgSet.insert(c.orgTeamId);
        }
    }
    std::vector<std::string> orgs(orgSet.begin(), orgSet.end());
    if (orgs.size() < kLeagueTeams - 1) {
        return MakeError(ErrorCode::ValidationError, "리그 상대 구단이 모자랍니다");
    }
    League l;
    l.seed = random::DeriveSeed(club.seed, 70000 + static_cast<std::uint64_t>(club.leagues));
    l.length = length;
    l.innings = innings;
    l.active = true;
    random::Rng rng(l.seed);
    auto Shuffle = [&rng](auto& v) {
        for (std::size_t i = v.size(); i > 1; --i) {
            std::swap(v[i - 1], v[rng.NextBelow(static_cast<std::uint32_t>(i))]);
        }
    };
    Shuffle(orgs);
    orgs.resize(kLeagueTeams - 1);
    std::array<int, kLeagueTeams - 1> offsets = {-4, -3, -2, -1, 0, 1, 2, 3, 4};
    Shuffle(offsets);
    const double mine = TeamScore(catalog, club.lineup);
    LeagueTeam me;
    me.org = club.startTeam;
    me.nameKo = club.name;
    me.score = mine;
    l.teams.push_back(me);
    for (std::size_t i = 0; i < orgs.size(); ++i) {
        const double target = std::clamp(mine + offsets[i], 45.0, 95.0);
        const Opponent opp = MakeOpponent(catalog, orgs[i], target, random::DeriveSeed(l.seed, 100 + i));
        LeagueTeam t;
        t.org = orgs[i];
        t.lineup = opp.lineup;
        t.score = opp.score;
        t.rotationSlot = static_cast<int>(rng.NextBelow(5));
        l.teams.push_back(std::move(t));
    }
    // 일정: 원형 돌리기 (팀 0 고정)로 9라운드에 모두 한 번씩 만나고, 18경기는 홈·원정을 바꿔 한 번 더.
    // 홈은 지금까지 홈 경기가 적은 팀에 준다 (같으면 지난 라운드 원정이었던 팀, 그래도 같으면 시드)
    std::array<int, kLeagueTeams> homes{};
    std::array<int, kLeagueTeams> lastHome{};
    lastHome.fill(-1);
    std::vector<LeagueGame> first;
    for (int r = 0; r < std::min(length, kLeagueTeams - 1); ++r) {
        std::array<int, kLeagueTeams> arr{};
        for (int k = 0; k < kLeagueTeams - 1; ++k) {
            arr[static_cast<std::size_t>(k + 1)] = 1 + (k + r) % (kLeagueTeams - 1);
        }
        for (int i = 0; i < kLeagueTeams / 2; ++i) {
            const int a = arr[static_cast<std::size_t>(i)];
            const int b = arr[static_cast<std::size_t>(kLeagueTeams - 1 - i)];
            const auto ua = static_cast<std::size_t>(a);
            const auto ub = static_cast<std::size_t>(b);
            bool aHome = false;
            if (homes[ua] != homes[ub]) {
                aHome = homes[ua] < homes[ub];
            }
            else if ((lastHome[ua] == r - 1) != (lastHome[ub] == r - 1)) {
                aHome = lastHome[ub] == r - 1;
            }
            else {
                aHome = rng.NextBelow(2) == 0;
            }
            LeagueGame g;
            g.round = r;
            g.home = aHome ? a : b;
            g.away = aHome ? b : a;
            ++homes[static_cast<std::size_t>(g.home)];
            lastHome[static_cast<std::size_t>(g.home)] = r;
            first.push_back(g);
        }
    }
    l.schedule = first;
    for (int r = kLeagueTeams - 1; r < length; ++r) {
        for (const LeagueGame& f : first) {
            if (f.round == r - (kLeagueTeams - 1)) {
                LeagueGame g = f;
                g.round = r;
                std::swap(g.home, g.away);
                l.schedule.push_back(g);
            }
        }
    }
    ++club.leagues;
    club.league = std::move(l);
    return Status::Success();
}

void QuitLeague(Club& club)
{
    club.league = League{};
}

std::optional<LeagueMatch> NextLeagueMatch(const League& league)
{
    if (!league.active) {
        return std::nullopt;
    }
    if (league.phase == 0) {
        for (std::size_t i = 0; i < league.schedule.size(); ++i) {
            const LeagueGame& g = league.schedule[i];
            if (g.round == league.round && !g.played && (g.away == 0 || g.home == 0)) {
                LeagueMatch m;
                m.away = g.away;
                m.home = g.home;
                m.seed = random::DeriveSeed(league.seed, 1000 + i);
                return m;
            }
        }
        return std::nullopt;
    }
    if (league.phase >= 3) {
        return std::nullopt;
    }
    const auto [from, to] = PhaseSeries(league.phase);
    for (std::size_t i = from; i < to && i < league.series.size(); ++i) {
        const LeagueSeries& s = league.series[i];
        if (s.Done() || (s.high != 0 && s.low != 0)) {
            continue;
        }
        LeagueMatch m;
        m.postseason = true;
        m.series = static_cast<int>(i);
        m.game = s.played + 1;
        const bool highHome = HighIsHome(s, m.game);
        m.home = highHome ? s.high : s.low;
        m.away = highHome ? s.low : s.high;
        m.seed = PostSeed(league, i, s.played);
        return m;
    }
    return std::nullopt;
}

CardSide LeagueSide(const League& league, const Club& club, int team)
{
    const LeagueTeam& t = league.teams[static_cast<std::size_t>(team)];
    CardSide side;
    side.teamId = t.org;
    side.lineup = LineupOf(league, club, team);
    side.rotationSlot = team == 0 ? club.rotationSlot : t.rotationSlot;
    side.nameKo = t.nameKo;
    // 불펜에서 쉬어야 할 투수 (많이 쉬어야 할 사람부터 4명까지: 불펜이 비지 않게)
    std::vector<std::pair<int, std::string>> tired;
    for (const std::string& id : side.lineup.bullpen) {
        if (const auto it = t.rest.find(id); it != t.rest.end() && it->second > 0) {
            tired.emplace_back(-it->second, id);
        }
    }
    std::sort(tired.begin(), tired.end());
    for (std::size_t i = 0; i < tired.size() && i < 4; ++i) {
        side.resting.push_back(tired[i].second);
    }
    return side;
}

std::string LeagueStadium(const Club& club, const LeagueMatch& m)
{
    return m.home == 0 ? club.stadium : std::string();
}

rules::RuleSet LeagueRules(const League& league, const rules::RuleSet& base, bool postseason)
{
    rules::RuleSet r = base;
    r.game.regulationInnings = league.innings;
    if (league.innings < 9) {
        r.game.maxInnings = league.innings + (postseason ? 4 : 2);
    }
    else if (postseason) {
        r.game.maxInnings = 15;
    }
    return r;
}

GameReward LeaguePrize(int length, int place)
{
    const int mult = length >= 18 ? 2 : 1;
    GameReward r;
    if (place == 1) {
        r.pack = "tier_rare";
        r.packCount = 1;
        r.xp = 5000;
    }
    else if (place == 2) {
        r.pack = "tier_special";
        r.packCount = 1;
        r.xp = 3000;
    }
    else if (place <= kLeaguePlayoffTeams) {
        r.pack = "normal";
        r.packCount = 3;
        r.xp = 2000;
    }
    else {
        r.pack = "normal";
        r.packCount = 1;
        r.xp = 1000;
    }
    r.packCount *= mult;
    r.xp *= mult;
    return r;
}

std::vector<int> LeagueStanding(const League& league)
{
    std::vector<int> order;
    for (int i = 0; i < static_cast<int>(league.teams.size()); ++i) {
        order.push_back(i);
    }
    auto Pct = [](const LeagueTeam& t) { return t.wins + t.losses > 0 ? static_cast<double>(t.wins) / (t.wins + t.losses) : 0.5; };
    std::stable_sort(order.begin(), order.end(), [&league, &Pct](int a, int b) {
        const LeagueTeam& x = league.teams[static_cast<std::size_t>(a)];
        const LeagueTeam& y = league.teams[static_cast<std::size_t>(b)];
        if (Pct(x) != Pct(y)) {
            return Pct(x) > Pct(y);
        }
        const int dx = x.runsFor - x.runsAgainst;
        const int dy = y.runsFor - y.runsAgainst;
        if (dx != dy) {
            return dx > dy;
        }
        if (x.runsFor != y.runsFor) {
            return x.runsFor > y.runsFor;
        }
        return random::DeriveSeed(league.seed, 9000 + static_cast<std::uint64_t>(a)) < random::DeriveSeed(league.seed, 9000 + static_cast<std::uint64_t>(b));
    });
    return order;
}

Result<LeagueOutcome> FinishLeagueGame(Club& club, const LeagueSim& sim, const match::GameSummary& summary, bool autoResult, bool direct)
{
    League& league = club.league;
    const auto m = NextLeagueMatch(league);
    if (!m) {
        return MakeError(ErrorCode::ValidationError, "칠 리그 경기가 없습니다");
    }
    LeagueOutcome out;
    const bool mineHome = m->home == 0;
    const int mineRuns = mineHome ? summary.homeRuns : summary.awayRuns;
    const int theirRuns = mineHome ? summary.awayRuns : summary.homeRuns;
    // 결과를 반영하기 전에 휴식을 정한다 (FinishGame 이 내 로테이션을 돌리기 전 편성 그대로)
    Apply(league, club, m->away, m->home, summary, sim.pack.players.size(), m->postseason);
    out.game = FinishGame(club, league.innings < 9 ? GameKind::Quick : GameKind::League, "", 0, mineRuns > theirRuns, autoResult, direct);
    if (!m->postseason) {
        for (std::size_t i = 0; i < league.schedule.size(); ++i) {
            LeagueGame& g = league.schedule[i];
            if (g.round != league.round || g.played) {
                continue;
            }
            if (g.away == 0 || g.home == 0) {
                g.played = true;
                g.awayRuns = summary.awayRuns;
                g.homeRuns = summary.homeRuns;
                continue;
            }
            auto r = Play(sim, league, club, g.away, g.home, false, random::DeriveSeed(league.seed, 1000 + i));
            if (!r) {
                return r.GetError();
            }
            Apply(league, club, g.away, g.home, r.Value(), sim.pack.players.size(), false);
            g.played = true;
            g.awayRuns = r.Value().awayRuns;
            g.homeRuns = r.Value().homeRuns;
            out.others.push_back(g);
        }
        ++league.round;
        if (league.round >= league.length) {
            league.standing = LeagueStanding(league);
            league.phase = 1;
            league.series.clear();
            const auto& st = league.standing;
            league.series.push_back(LeagueSeries{st[0], st[3], 2});
            league.series.push_back(LeagueSeries{st[1], st[2], 2});
        }
    }
    else {
        ScoreSeries(league.series[static_cast<std::size_t>(m->series)], m->away, summary);
        if (auto s = PlayPostDay(league, club, sim, true); !s) {
            return s.GetError();
        }
        Advance(league);
    }
    // 내가 떨어졌으면 남은 포스트시즌은 모두 자동으로
    for (int guard = 0; league.phase >= 1 && league.phase < 3 && !StillIn(league) && guard < 64; ++guard) {
        if (auto s = PlayPostDay(league, club, sim, false); !s) {
            return s.GetError();
        }
        Advance(league);
    }
    if (league.phase >= 3) {
        out.finished = true;
        out.place = league.place = PlaceOf(league, 0);
        out.finish = LeaguePrize(league.length, league.place);
        club.xp += out.finish.xp;
        if (!out.finish.pack.empty()) {
            club.packs[out.finish.pack] += out.finish.packCount;
        }
        league.active = false;
        league.finished = true;
    }
    return out;
}

} // namespace kbu::cards
