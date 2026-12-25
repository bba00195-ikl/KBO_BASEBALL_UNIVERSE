#include "kbu/cards/club_league.hpp"

#include "kbu/match/types.hpp"

#include <string>

// 미니시즌(리그) 미션 보상 (2026-12-24 사용자 지정). 기록은 Club::progress 에 "ms:a:번호"(모든 리그), "ms:s:번호"(이번 리그)로 둔다.
namespace kbu::cards {
namespace {

GameReward Packs(const char* pack, int count)
{
    GameReward r;
    r.pack = pack;
    r.packCount = count;
    return r;
}

GameReward XpCoins(std::int64_t xp, std::int64_t coins)
{
    GameReward r;
    r.xp = xp;
    r.coins = coins;
    return r;
}

std::string Key(MiniStat s, bool season)
{
    return std::string(season ? "ms:s:" : "ms:a:") + std::to_string(static_cast<int>(s));
}

int Get(const Club& club, const std::string& key)
{
    const auto it = club.progress.find(key);
    return it == club.progress.end() ? 0 : it->second;
}

void Grant(Club& club, const GameReward& r, int times)
{
    club.xp += r.xp * times;
    club.coins += r.coins * times;
    if (!r.pack.empty() && r.packCount > 0) {
        club.packs[r.pack] += r.packCount * times;
    }
}

} // namespace

const std::vector<MiniMission>& MiniMissions()
{
    // "Ballin' is a Habit" 팩은 우리 게임의 레어 팩 (docs/31 §17 더쇼 팩 바꾸기와 같음)
    static const std::vector<MiniMission> v = {
        // 반복
        {MiniStat::Wins, 5, MiniKind::Repeat, false, Packs("normal", 1)},
        {MiniStat::Hits, 45, MiniKind::Repeat, true, Packs("tier_rare", 1)},
        {MiniStat::Hits, 100, MiniKind::Repeat, false, Packs("tier_rare", 3)},
        {MiniStat::ExtraBase, 25, MiniKind::Repeat, true, Packs("normal", 5)},
        {MiniStat::HomeRuns, 10, MiniKind::Repeat, true, Packs("normal", 3)},
        {MiniStat::Strikeouts, 65, MiniKind::Repeat, false, Packs("normal", 5)},
        {MiniStat::Saves, 3, MiniKind::PerSeason, true, Packs("normal", 1)},
        {MiniStat::Postseason, 1, MiniKind::PerSeason, true, Packs("normal", 1)},
        {MiniStat::KoreanSeries, 1, MiniKind::PerSeason, true, Packs("normal", 3)},
        {MiniStat::Champion, 1, MiniKind::PerSeason, true, Packs("normal", 10)},
        // 처음 한 번
        {MiniStat::Wins, 7, MiniKind::First, false, XpCoins(7000, 500)},
        {MiniStat::AllStarWins, 14, MiniKind::First, false, Packs("normal", 10)},
        {MiniStat::Hits, 30, MiniKind::First, false, Packs("normal", 1)},
        {MiniStat::ExtraBase, 15, MiniKind::First, false, XpCoins(3000, 0)},
        {MiniStat::HomeRuns, 5, MiniKind::First, false, Packs("normal", 1)},
        {MiniStat::Strikeouts, 9, MiniKind::First, false, Packs("normal", 1)},
        {MiniStat::Steals, 20, MiniKind::First, false, Packs("normal", 5)},
        {MiniStat::Rbi, 75, MiniKind::First, false, Packs("normal", 10)},
        {MiniStat::Postseason, 1, MiniKind::First, false, XpCoins(5000, 1000)},
        {MiniStat::Champion, 1, MiniKind::First, false, XpCoins(10000, 3000)},
    };
    return v;
}

const char* MiniStatName(MiniStat s)
{
    switch (s) {
    case MiniStat::Wins: return "승리";
    case MiniStat::AllStarWins: return "올스타 이상 승리";
    case MiniStat::Hits: return "안타";
    case MiniStat::ExtraBase: return "장타";
    case MiniStat::HomeRuns: return "홈런";
    case MiniStat::Strikeouts: return "삼진";
    case MiniStat::Saves: return "세이브";
    case MiniStat::Steals: return "도루";
    case MiniStat::Rbi: return "타점";
    case MiniStat::Postseason: return "포스트시즌 진출";
    case MiniStat::KoreanSeries: return "한국시리즈 진출";
    case MiniStat::Champion: return "한국시리즈 우승";
    }
    return "";
}

std::string MiniMissionName(const MiniMission& m)
{
    const std::string stat = MiniStatName(m.stat);
    const bool once = m.stat == MiniStat::Postseason || m.stat == MiniStat::KoreanSeries || m.stat == MiniStat::Champion;
    const std::string unit = m.stat == MiniStat::Wins || m.stat == MiniStat::AllStarWins ? "경기" : "개";
    const std::string count = once ? stat : stat + " " + std::to_string(m.need) + unit;
    switch (m.kind) {
    case MiniKind::Repeat: return (m.season ? "시즌 " : "") + count + "마다";
    case MiniKind::PerSeason: return "시즌 " + count;
    case MiniKind::First: return "처음 " + count;
    }
    return count;
}

MiniStats MiniStatsOf(const match::BoxScore& box, int side)
{
    MiniStats s;
    for (const match::BatterLine& b : box.batters) {
        if (b.team != side) {
            continue;
        }
        s[MiniStat::Hits] += b.h;
        s[MiniStat::ExtraBase] += b.d2 + b.d3 + b.hr;
        s[MiniStat::HomeRuns] += b.hr;
        s[MiniStat::Steals] += b.sb;
        s[MiniStat::Rbi] += b.rbi;
    }
    for (const match::PitcherLine& p : box.pitchers) {
        if (p.team != side) {
            continue;
        }
        s[MiniStat::Strikeouts] += p.so;
        s[MiniStat::Saves] += p.save ? 1 : 0;
    }
    return s;
}

int MiniCount(const Club& club, MiniStat s, bool season)
{
    return Get(club, Key(s, season));
}

void AddMini(Club& club, const MiniStats& add, std::vector<MiniGot>& out)
{
    MiniStats beforeAll, beforeSeason;
    for (int i = 0; i < kMiniStats; ++i) {
        const MiniStat s = static_cast<MiniStat>(i);
        beforeAll[s] = Get(club, Key(s, false));
        beforeSeason[s] = Get(club, Key(s, true));
        if (add[s] > 0) {
            club.progress[Key(s, false)] = beforeAll[s] + add[s];
            club.progress[Key(s, true)] = beforeSeason[s] + add[s];
        }
    }
    const auto& list = MiniMissions();
    for (std::size_t i = 0; i < list.size(); ++i) {
        const MiniMission& m = list[i];
        const bool season = m.kind == MiniKind::PerSeason || m.season;
        const int before = season ? beforeSeason[m.stat] : beforeAll[m.stat];
        const int after = before + add[m.stat];
        int times = 0;
        if (m.kind == MiniKind::Repeat) {
            times = after / m.need - before / m.need;
        }
        else {
            times = before < m.need && after >= m.need ? 1 : 0;
        }
        if (times > 0) {
            Grant(club, m.reward, times);
            out.push_back({static_cast<int>(i), times});
        }
    }
}

void ResetMiniSeason(Club& club)
{
    for (int i = 0; i < kMiniStats; ++i) {
        club.progress.erase(Key(static_cast<MiniStat>(i), true));
    }
}

GameReward LeaguePrize(int /*length*/, int place)
{
    GameReward r;
    if (place < 1 || place > kLeaguePlayoffTeams) {
        return r;
    }
    r.pack = "normal";
    for (const MiniMission& m : MiniMissions()) {
        if (m.kind != MiniKind::PerSeason) {
            continue;
        }
        if (m.stat == MiniStat::Postseason || (m.stat == MiniStat::KoreanSeries && place <= 2) || (m.stat == MiniStat::Champion && place == 1)) {
            r.packCount += m.reward.packCount;
        }
    }
    return r;
}

} // namespace kbu::cards
