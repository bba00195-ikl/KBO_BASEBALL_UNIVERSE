#include "kbu/cards/club_event.hpp"

#include <algorithm>
#include <cmath>

namespace kbu::cards {

namespace {

GameReward Prize(std::int64_t coins, std::int64_t xp, const char* pack, int packCount)
{
    GameReward r;
    r.coins = coins;
    r.xp = xp;
    r.pack = pack;
    r.packCount = packCount;
    return r;
}

bool TeamRule(const EventDef& e)
{
    return e.kind == EventRule::StartTeam || e.kind == EventRule::PickTeam;
}

std::string Key(const EventDef& e)
{
    return "ev:" + e.id;
}

} // namespace

const std::vector<EventDef>& Events()
{
    static const std::vector<EventDef> list = [] {
        std::vector<EventDef> v;
        v.push_back({"live_only", "라이브 한정", "라이브 2027 카드만", EventRule::Series, 0, "live27"});
        v.push_back({"normal_max", "노말 리그", "노말 이하 등급만", EventRule::MaxTier, static_cast<int>(Tier::Normal), ""});
        v.push_back({"special_max", "스페셜 이하", "스페셜 이하 등급만", EventRule::MaxTier, static_cast<int>(Tier::Special), ""});
        v.push_back({"pitch70", "투수 70", "투수는 OVR 70 이하만", EventRule::PitcherOvr, 70, ""});
        v.push_back({"my_team", "내 구단 프라이드", "시작한 구단 카드만", EventRule::StartTeam, 0, ""});
        v.push_back({"team_vs", "구단 대항전", "고른 한 구단 카드만", EventRule::PickTeam, 0, ""});
        return v;
    }();
    return list;
}

const EventDef* FindEvent(std::string_view id)
{
    for (const EventDef& e : Events()) {
        if (e.id == id) {
            return &e;
        }
    }
    return nullptr;
}

std::string EventOrg(const EventDef& e, const Club& club, std::string_view picked)
{
    if (e.kind == EventRule::StartTeam) {
        return club.startTeam;
    }
    if (e.kind == EventRule::PickTeam) {
        return std::string(picked);
    }
    return {};
}

bool EventAllows(const EventDef& e, const Card& card, std::string_view org)
{
    switch (e.kind) {
    case EventRule::Series:
        return card.series == e.series;
    case EventRule::MaxTier:
        return static_cast<int>(card.tier) <= e.value;
    case EventRule::PitcherOvr:
        return !card.pitcher || card.ovr <= e.value;
    case EventRule::StartTeam:
    case EventRule::PickTeam:
        return !org.empty() && card.orgTeamId == org;
    }
    return false;
}

EventLineup MakeEventLineup(const Catalog& catalog, const Club& club, const EventDef& e, std::string_view org)
{
    Club only;
    only.startTeam = club.startTeam;
    for (const auto& [id, n] : club.owned) {
        const Card* c = n > 0 ? catalog.Find(id) : nullptr;
        if (c != nullptr && EventAllows(e, *c, org)) {
            only.owned[id] = n;
        }
    }
    EventLineup out;
    out.lineup = AutoLineup(catalog, only);
    int bats = 0;
    int arms = 0;
    for (const std::string& id : out.lineup.order) {
        bats += id.empty() ? 1 : 0;
    }
    for (const std::string& id : out.lineup.bench) {
        bats += id.empty() ? 1 : 0;
    }
    for (const std::string& id : out.lineup.rotation) {
        arms += id.empty() ? 1 : 0;
    }
    for (const std::string& id : out.lineup.bullpen) {
        arms += id.empty() ? 1 : 0;
    }
    if (bats > 0) {
        out.missing.push_back("타자 " + std::to_string(bats) + "장");
    }
    if (arms > 0) {
        out.missing.push_back("투수 " + std::to_string(arms) + "장");
    }
    if (out.missing.empty()) {
        only.lineup = out.lineup;
        for (const std::string& issue : CheckLineup(catalog, only)) {
            out.missing.push_back(issue);
        }
    }
    out.ok = out.missing.empty();
    out.score = out.ok ? TeamScore(catalog, out.lineup) : 0.0;
    return out;
}

namespace {
int ProgressOf(const Club& club, const std::string& key)
{
    const auto it = club.progress.find(key);
    return it == club.progress.end() ? 0 : it->second;
}
} // namespace

int EventWins(const Club& club, const EventDef& e)
{
    return ProgressOf(club, Key(e));
}

int EventLosses(const Club& club, const EventDef& e)
{
    return ProgressOf(club, Key(e) + ":l");
}

int EventBest(const Club& club, const EventDef& e)
{
    return std::max(ProgressOf(club, Key(e) + ":best"), EventWins(club, e)); // 판 제도 전 저장은 이긴 수가 곧 최고
}

double EventTarget(double myScore, int wins)
{
    return std::round(myScore) - 6.0 + std::clamp(wins, 0, kEventGoal) * (6.0 * 2 / kEventGoal);
}

Opponent MakeEventOpponent(const Catalog& catalog, const EventDef& e, std::string_view oppOrg, double target, std::uint64_t seed)
{
    const std::string org(oppOrg);
    Opponent o = MakeOpponentIf(catalog, oppOrg, target, seed,
                                [&e, &org](const Card& c) { return TeamRule(e) ? c.orgTeamId == org : EventAllows(e, c, ""); });
    if (!o.full) {
        o = MakeOpponent(catalog, oppOrg, target, seed);
    }
    return o;
}

const std::vector<EventStep>& EventSteps()
{
    static const std::vector<EventStep> steps = {
        {1, Prize(0, 0, "normal", 2)},
        {3, Prize(2000, 0, "tier_normal", 1)},
        {5, Prize(0, 1500, "tier_special", 1)},
        {8, Prize(5000, 0, "tier_special", 2)},
        {kEventGoal, Prize(0, 5000, "tier_rare", 2)},
    };
    return steps;
}

EventOutcome FinishEventGame(Club& club, const EventDef& e, bool won, bool autoResult, bool direct)
{
    EventOutcome out;
    const int before = EventWins(club, e);
    const int bestBefore = EventBest(club, e);
    out.game = FinishGame(club, GameKind::Event, "", before, won, autoResult, direct);
    out.wins = before + (won ? 1 : 0);
    out.losses = EventLosses(club, e) + (won ? 0 : 1);
    out.best = std::max(bestBefore, out.wins);
    club.progress[Key(e) + ":best"] = out.best;
    if (out.losses >= kEventLosses) { // 판 끝: 다음 경기는 0승 0패부터
        out.runOver = true;
        club.progress[Key(e)] = 0;
        club.progress[Key(e) + ":l"] = 0;
    } else {
        club.progress[Key(e)] = out.wins;
        club.progress[Key(e) + ":l"] = out.losses;
    }
    if (won) {
        for (const EventStep& s : EventSteps()) {
            if (s.wins == out.wins && s.wins > bestBefore) { // 이벤트마다 한 번
                club.coins += s.reward.coins;
                club.xp += s.reward.xp;
                if (!s.reward.pack.empty()) {
                    club.packs[s.reward.pack] += s.reward.packCount;
                }
                out.reached.push_back(s);
            }
        }
    }
    return out;
}

} // namespace kbu::cards
