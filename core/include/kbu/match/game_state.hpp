#pragma once

#include "kbu/match/events.hpp"
#include "kbu/match/types.hpp"

#include <array>
#include <optional>
#include <vector>

// 경기 상태 (12 §4.7). RulesModule 만 변경한다.
namespace kbu::match {

struct Runner
{
    PlayerId player;
    PlayerId responsiblePitcher; // 출루 당시 투수 (실점 책임, 9.16(g) 야수선택 승계 포함)
    bool earned = true;          // 실책·타격방해·승부치기 주자 = false
};

struct TeamState
{
    TeamId team;
    std::array<PlayerId, 9> order{};
    std::array<domain::Position, 9> positions{};
    PlayerId pitcher;
    bool dhActive = true;
    int nextSlot = 0; // 다음 타자의 타순 인덱스
    std::vector<PlayerId> removed;
    int runs = 0;
    int hits = 0;
    int errors = 0;
    std::vector<int> lineScore;

    int SlotOf(PlayerId player) const;
    bool IsInGame(PlayerId player) const;
    bool IsRemoved(PlayerId player) const;
    PlayerId FielderAt(domain::Position position) const;
};

struct PitcherAppearance
{
    PlayerId pitcher;
    int team = kAway;
    bool starter = false;
    int entryLead = 0;      // 등판 시점 자기 팀 리드 (음수 = 열세)
    int entryRunnersOn = 0;
    int entryHalfIndex = 0;
    int entryOuts = 0;       // 등판 시점 실제 아웃 (이닝 중 교체)
    int entryEarnedOuts = 0; // 등판 시점 자책점 재구성 아웃 — 9.16(i): 구원 투수는 앞선 실책의 혜택을 받지 않는다
    int outsRecorded = 0;
    int battersFaced = 0;
    int pitches = 0;
    int runsAllowed = 0; // 책임 주자 기준
    int earnedRuns = 0;
    bool leadLostWhilePitching = false;
    bool active = true;
    int visitsThisInning = 0;
};

struct LeadChange
{
    int team = kAway;       // 리드를 잡은 팀
    PlayerId pitcherOfRecord; // 리드를 잡은 시점 그 팀의 투수
    PlayerId losingPitcher;   // 역전·결승 주자의 책임 투수
};

struct GameState
{
    int inning = 1;
    Half half = Half::Top;
    int halfIndex = 0; // 0 = 1회초, 1 = 1회말 ...
    int outs = 0;
    int balls = 0;
    int strikes = 0;
    std::array<std::optional<Runner>, 3> bases{};
    std::array<TeamState, 2> teams{};
    bool started = false;
    bool final = false;
    bool tie = false;
    bool called = false;
    bool noGame = false;
    int earnedOuts = 0; // 실책이 없었다면 기록됐을 아웃 수 (자책점 재구성, 06 §4.3)
    int paPitches = 0;
    std::vector<PitcherAppearance> appearances;
    std::array<int, 2> currentAppearance{-1, -1};
    std::vector<LeadChange> leadChanges;

    int BattingTeam() const { return half == Half::Top ? kAway : kHome; }
    int FieldingTeam() const { return half == Half::Top ? kHome : kAway; }
    TeamState& Offense() { return teams[BattingTeam()]; }
    TeamState& Defense() { return teams[FieldingTeam()]; }
    const TeamState& Offense() const { return teams[BattingTeam()]; }
    const TeamState& Defense() const { return teams[FieldingTeam()]; }
    PlayerId CurrentBatter() const { return Offense().order[Offense().nextSlot]; }
    PlayerId CurrentPitcher() const { return Defense().pitcher; }
    int RunnersOn() const;
    int Lead(int team) const { return teams[team].runs - teams[1 - team].runs; }
    EventSnapshot Snapshot() const;
};

} // namespace kbu::match
