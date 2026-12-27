#include "kbu/cards/club_conquest.hpp"

#include "kbu/random/rng.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

namespace kbu::cards {

namespace {

struct MapCell
{
    int row;
    int col;
    double x;
    double y;
};
#include "conquest_map.inc"

constexpr int kCells = static_cast<int>(sizeof(kMapCells) / sizeof(kMapCells[0]));

GameReward Prize(std::int64_t coins, std::int64_t xp, const char* pack, int packCount)
{
    GameReward r;
    r.coins = coins;
    r.xp = xp;
    r.pack = pack;
    r.packCount = packCount;
    return r;
}

bool Valid(const Conquest& c, int cell)
{
    return cell >= 0 && cell < kCells && static_cast<int>(c.owner.size()) == kCells && static_cast<int>(c.fans.size()) == kCells;
}

bool Adjacent(int a, int b)
{
    const std::vector<int>& n = ConquestNeighbors(a);
    return std::find(n.begin(), n.end(), b) != n.end();
}

// 주인 있는 칸 중 옆에 남의 칸(주인 없음 포함)이 있는 칸: 보충·공격할 자리
bool Frontier(const Conquest& c, int cell)
{
    for (const int n : ConquestNeighbors(cell)) {
        if (c.owner[static_cast<size_t>(n)] != c.owner[static_cast<size_t>(cell)]) {
            return true;
        }
    }
    return false;
}

} // namespace

const std::vector<ConquestCell>& ConquestCells()
{
    static const std::vector<ConquestCell> cells = [] {
        std::vector<ConquestCell> v;
        for (const MapCell& m : kMapCells) {
            v.push_back(ConquestCell{m.row, m.col, m.x, m.y});
        }
        return v;
    }();
    return cells;
}

const std::vector<int>& ConquestNeighbors(int cell)
{
    static const std::vector<std::vector<int>> all = [] {
        std::map<std::pair<int, int>, int> at;
        for (int i = 0; i < kCells; ++i) {
            at[{kMapCells[i].row, kMapCells[i].col}] = i;
        }
        std::vector<std::vector<int>> v(static_cast<size_t>(kCells));
        for (int i = 0; i < kCells; ++i) {
            const int r = kMapCells[i].row;
            const int c = kMapCells[i].col;
            // 홀수 행은 반 칸 오른쪽으로 밀린 줄 (make_map.py 와 같은 이웃)
            const int even[6][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}, {-1, -1}, {1, -1}};
            const int odd[6][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}, {-1, 1}, {1, 1}};
            const auto& d = (r % 2 == 0) ? even : odd;
            for (const auto& o : d) {
                const auto f = at.find({r + o[0], c + o[1]});
                if (f != at.end()) {
                    v[static_cast<size_t>(i)].push_back(f->second);
                }
            }
        }
        return v;
    }();
    static const std::vector<int> none;
    return cell >= 0 && cell < kCells ? all[static_cast<size_t>(cell)] : none;
}

double ConquestMapAspect() { return kMapAspect; }
double ConquestMapHex() { return kMapHex; }

const std::array<const char*, kConquestTeams>& ConquestOrgs()
{
    static const std::array<const char*, kConquestTeams> orgs = {"kbo:team_kia", "kbo:team_lg", "kbo:team_hanwha", "kbo:team_kiwoom", "kbo:team_nc",
                                                                "kbo:team_samsung", "kbo:team_lotte", "kbo:team_doosan", "kbo:team_ssg", "kbo:team_kt"};
    return orgs;
}

int ConquestHome(int team)
{
    return team >= 0 && team < kConquestTeams ? kMapHomes[team] : -1;
}

int ConquestHomeOwner(int cell)
{
    for (int t = 0; t < kConquestTeams; ++t) {
        if (kMapHomes[t] == cell) {
            return t;
        }
    }
    return -1;
}

int ConquestTeamOf(std::string_view org)
{
    for (int t = 0; t < kConquestTeams; ++t) {
        if (org == ConquestOrgs()[static_cast<size_t>(t)]) {
            return t;
        }
    }
    return -1;
}

Conquest StartConquest(std::string_view myOrg, std::uint64_t seed, int maps)
{
    Conquest c;
    c.active = true;
    c.me = std::max(0, ConquestTeamOf(myOrg));
    c.seed = seed;
    c.maps = maps;
    c.owner.assign(static_cast<size_t>(kCells), -1);
    c.fans.assign(static_cast<size_t>(kCells), 1);
    for (int t = 0; t < kConquestTeams; ++t) {
        c.owner[static_cast<size_t>(kMapHomes[t])] = t;
        c.fans[static_cast<size_t>(kMapHomes[t])] = kConquestHomeFans;
    }
    // 시작 땅: 본거지 옆 빈 칸 (내 구단이 먼저 고른다)
    std::vector<int> order;
    order.push_back(c.me);
    for (int t = 0; t < kConquestTeams; ++t) {
        if (t != c.me) {
            order.push_back(t);
        }
    }
    for (const int t : order) {
        for (const int n : ConquestNeighbors(kMapHomes[t])) {
            if (c.owner[static_cast<size_t>(n)] < 0) {
                c.owner[static_cast<size_t>(n)] = t;
                c.fans[static_cast<size_t>(n)] = kConquestStartFans;
            }
        }
    }
    return c;
}

int ConquestCellsOf(const Conquest& c, int team)
{
    return static_cast<int>(std::count(c.owner.begin(), c.owner.end(), team));
}

int ConquestFansOf(const Conquest& c, int team)
{
    int sum = 0;
    for (size_t i = 0; i < c.owner.size() && i < c.fans.size(); ++i) {
        if (c.owner[i] == team) {
            sum += c.fans[i];
        }
    }
    return sum;
}

int ConquestHomesTaken(const Conquest& c)
{
    int n = 0;
    for (int t = 0; t < kConquestTeams; ++t) {
        if (t != c.me && Valid(c, kMapHomes[t]) && c.owner[static_cast<size_t>(kMapHomes[t])] == c.me) {
            ++n;
        }
    }
    return n;
}

bool ConquestAllHomes(const Conquest& c)
{
    return ConquestHomesTaken(c) == kConquestTeams - 1;
}

bool ConquestAlive(const Conquest& c, int team)
{
    const int h = ConquestHome(team);
    return Valid(c, h) && c.owner[static_cast<size_t>(h)] == team;
}

int ConquestMaxSend(const Conquest& c, int from)
{
    if (!Valid(c, from) || c.owner[static_cast<size_t>(from)] != c.me) {
        return 0;
    }
    return std::max(0, c.fans[static_cast<size_t>(from)] - 1);
}

bool ConquestCanAttack(const Conquest& c, int from, int to)
{
    return c.active && c.phase == ConquestPhase::Attack && c.battle.to < 0 && Valid(c, from) && Valid(c, to) &&
           c.owner[static_cast<size_t>(from)] == c.me && c.owner[static_cast<size_t>(to)] != c.me && Adjacent(from, to) && ConquestMaxSend(c, from) >= 1;
}

AttackResult ConquestAttack(Conquest& c, int from, int to, int send)
{
    if (!ConquestCanAttack(c, from, to) || send < 1 || send > ConquestMaxSend(c, from)) {
        return AttackResult::Refused;
    }
    const auto t = static_cast<size_t>(to);
    const int homeOf = ConquestHomeOwner(to);
    if (homeOf >= 0 && c.owner[t] == homeOf) { // 아직 원래 주인이 지키는 본거지: 경기로
        c.battle = ConquestBattle{from, to, send};
        return AttackResult::NeedGame;
    }
    if (send <= c.fans[t]) {
        return AttackResult::TooFew;
    }
    c.fans[static_cast<size_t>(from)] -= send;
    c.fans[t] = std::max(1, send - c.fans[t]);
    c.owner[t] = c.me;
    return AttackResult::Captured;
}

double ConquestTarget(double myScore, const Conquest& c)
{
    return std::round(myScore) - 3.0 + std::min(6, ConquestHomesTaken(c));
}

const std::vector<ConquestGoal>& ConquestGoals()
{
    static const std::vector<ConquestGoal> goals = [] {
        std::vector<ConquestGoal> g;
        auto add = [&g](int fans, int homes, bool all, GameReward r) { g.push_back(ConquestGoal{fans, homes, all, std::move(r)}); };
        add(30, 0, false, Prize(0, 0, "normal", 2));
        add(0, 3, false, Prize(2000, 0, "tier_normal", 1));
        add(60, 0, false, Prize(0, 1500, "tier_special", 1));
        add(0, 6, false, Prize(5000, 0, "tier_special", 2));
        add(0, kConquestTeams - 1, false, Prize(0, 0, "tier_rare", 2));
        add(0, 0, true, Prize(0, 5000, "tier_rare", 1));
        return g;
    }();
    return goals;
}

bool ConquestGoalGot(const Club& club, int goal)
{
    const auto f = club.progress.find("cq:goal:" + std::to_string(goal));
    return f != club.progress.end() && f->second > 0;
}

std::vector<int> ClaimConquestGoals(Club& club)
{
    std::vector<int> got;
    const Conquest& c = club.conquest;
    if (!c.active) {
        return got;
    }
    const int fans = ConquestFansOf(c, c.me);
    const int homes = ConquestHomesTaken(c);
    const bool all = ConquestCellsOf(c, c.me) == static_cast<int>(c.owner.size());
    const std::vector<ConquestGoal>& goals = ConquestGoals();
    for (int i = 0; i < static_cast<int>(goals.size()); ++i) {
        const ConquestGoal& g = goals[static_cast<size_t>(i)];
        const bool reached = g.all ? all : g.fans > 0 ? fans >= g.fans : homes >= g.homes;
        if (!reached || ConquestGoalGot(club, i)) {
            continue;
        }
        club.progress["cq:goal:" + std::to_string(i)] = 1;
        club.coins += g.reward.coins;
        club.xp += g.reward.xp;
        if (!g.reward.pack.empty()) {
            club.packs[g.reward.pack] += g.reward.packCount;
        }
        got.push_back(i);
    }
    return got;
}

ConquestOutcome FinishConquestBattle(Club& club, bool won, bool autoResult, bool direct)
{
    ConquestOutcome out;
    Conquest& c = club.conquest;
    const ConquestBattle b = c.battle;
    c.battle = ConquestBattle{};
    out.game = FinishGame(club, GameKind::Quick, "", 0, won, autoResult, direct);
    if (!Valid(c, b.from) || !Valid(c, b.to) || b.send < 1) {
        return out;
    }
    const int send = std::min(b.send, ConquestMaxSend(c, b.from));
    if (send < 1) {
        return out;
    }
    if (won) {
        c.fans[static_cast<size_t>(b.from)] -= send;
        c.owner[static_cast<size_t>(b.to)] = c.me;
        c.fans[static_cast<size_t>(b.to)] = send;
        out.captured = true;
    } else {
        out.lost = (send + 1) / 2;
        c.fans[static_cast<size_t>(b.from)] = std::max(1, c.fans[static_cast<size_t>(b.from)] - out.lost);
    }
    out.goals = ClaimConquestGoals(club);
    return out;
}

bool ConquestPlace(Conquest& c, int cell)
{
    if (!c.active || c.phase != ConquestPhase::Reinforce || c.toPlace <= 0 || !Valid(c, cell) || c.owner[static_cast<size_t>(cell)] != c.me) {
        return false;
    }
    ++c.fans[static_cast<size_t>(cell)];
    --c.toPlace;
    return true;
}

bool ConquestMove(Conquest& c, int from, int to)
{
    if (!c.active || c.phase != ConquestPhase::Move || !Valid(c, from) || !Valid(c, to) || !Adjacent(from, to) ||
        c.owner[static_cast<size_t>(from)] != c.me || c.owner[static_cast<size_t>(to)] != c.me || c.fans[static_cast<size_t>(from)] < 2) {
        return false;
    }
    --c.fans[static_cast<size_t>(from)];
    ++c.fans[static_cast<size_t>(to)];
    return true;
}

void ConquestAiTurn(Conquest& c)
{
    if (static_cast<int>(c.owner.size()) != kCells) {
        return;
    }
    random::Rng rng(random::DeriveSeed(c.seed, static_cast<std::uint64_t>(c.turn) * 31 + 7));
    for (int t = 0; t < kConquestTeams; ++t) {
        if (t == c.me || !ConquestAlive(c, t)) {
            continue;
        }
        // 보충: 칸 수만큼 1씩, 남과 닿은 칸에 무작위로
        std::vector<int> front;
        for (int i = 0; i < kCells; ++i) {
            if (c.owner[static_cast<size_t>(i)] == t && Frontier(c, i)) {
                front.push_back(i);
            }
        }
        if (front.empty()) {
            continue;
        }
        const int add = ConquestCellsOf(c, t);
        for (int k = 0; k < add; ++k) {
            ++c.fans[static_cast<size_t>(front[rng.NextBelow(static_cast<std::uint32_t>(front.size()))])];
        }
        // 공격: 팬이 넉넉한 칸에서 옆의 약한 보통 칸으로 (본거지는 치지 않는다)
        for (size_t i = front.size(); i > 1; --i) {
            std::swap(front[i - 1], front[rng.NextBelow(static_cast<std::uint32_t>(i))]);
        }
        int attacks = 0;
        for (const int from : front) {
            if (attacks >= kConquestAiAttacks) {
                break;
            }
            const auto f = static_cast<size_t>(from);
            if (c.owner[f] != t || c.fans[f] < 3) {
                continue;
            }
            int best = -1;
            for (const int n : ConquestNeighbors(from)) {
                const auto m = static_cast<size_t>(n);
                if (c.owner[m] == t || ConquestHomeOwner(n) >= 0) {
                    continue;
                }
                if (c.fans[m] < c.fans[f] - 1 && (best < 0 || c.fans[m] < c.fans[static_cast<size_t>(best)])) {
                    best = n;
                }
            }
            if (best < 0) {
                continue;
            }
            const auto b = static_cast<size_t>(best);
            const int send = c.fans[f] - 1;
            c.fans[f] = 1;
            c.fans[b] = std::max(1, send - c.fans[b]);
            c.owner[b] = t;
            ++attacks;
        }
    }
}

void ConquestNextPhase(Conquest& c)
{
    if (!c.active || c.battle.to >= 0) {
        return;
    }
    switch (c.phase) {
    case ConquestPhase::Attack:
        c.phase = ConquestPhase::Reinforce;
        c.toPlace = ConquestCellsOf(c, c.me);
        break;
    case ConquestPhase::Reinforce:
        if (c.toPlace > 0 && Valid(c, ConquestHome(c.me))) { // 남은 팬은 내 본거지에
            c.fans[static_cast<size_t>(ConquestHome(c.me))] += c.toPlace;
        }
        c.toPlace = 0;
        c.phase = ConquestPhase::Move;
        break;
    case ConquestPhase::Move:
        ConquestAiTurn(c);
        ++c.turn;
        c.phase = ConquestPhase::Attack;
        break;
    }
}

} // namespace kbu::cards
