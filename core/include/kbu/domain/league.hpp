#pragma once

#include "kbu/base/ids.hpp"

#include <cstdint>
#include <string>
#include <vector>

// 리그 정의 (04 §6, 07 §3.4, 15 §7). 구조(브래킷·동률 규칙)는 데이터 팩 leagues.json,
// 수치 규정(경기 수·날짜)은 RuleSet 의 season 모듈에서 온다.
namespace kbu::domain {

enum class LeagueLevel : std::uint8_t
{
    First,   // 1군
    Futures, // 퓨처스
    Custom,  // 사용자 리그
};

// 순위 동률 처리 규칙 (05 §1.3). 목록 순서대로 적용한다.
enum class Tiebreaker : std::uint8_t
{
    HeadToHeadWinPct, // 상대 전적 승률
    HeadToHeadRuns,   // 상대 전 다득점
    PrevSeasonRank,   // 전년도 순위
    RunDifferential,  // 득실차 (사용자 리그용)
};

struct StandingsRule
{
    std::vector<int> tiebreakGameRanks; // 동률이면 단판 순위결정전을 치르는 순위 (KBO: 1, 5)
    std::vector<Tiebreaker> tiebreakers;
};

// 포스트시즌 참가자 지정: 정규시즌 순위(seed) 또는 이전 라운드 승자.
struct BracketSlot
{
    enum class Kind : std::uint8_t
    {
        Seed,         // 리그 전체 순위
        DivisionSeed, // 지구 안 순위 (퓨처스 북부·남부)
        Winner,
    };
    Kind kind = Kind::Seed;
    int seed = 0;        // Kind::Seed, DivisionSeed (지구 안 순위)
    int division = 0;    // Kind::DivisionSeed
    std::string roundId; // Kind::Winner
};

struct PostseasonRound
{
    std::string id;
    std::string nameKo;
    BracketSlot slotA;
    BracketSlot slotB;
    int winsNeeded = 1;          // 시리즈 승리에 필요한 승수 (어드밴티지 포함)
    int higherStartWins = 0;     // 상위 시드가 안고 시작하는 승수 (KBO 와일드카드 1)
    int maxGames = 1;            // 예정 경기 수 (무승부 재경기는 별도)
    bool tieAdvancesHigher = false; // 무승부가 나오면 상위 시드 진출 (KBO 와일드카드)
    std::string homePattern;     // 경기별 홈: 'H' = 상위 시드 홈, 'A' = 하위 시드 홈
};

struct PostseasonFormat
{
    std::vector<PostseasonRound> rounds; // 진행 순서 (마지막 = 결승)
};

struct LeagueDef
{
    std::string sourceId;
    std::string nameKo;
    LeagueLevel level = LeagueLevel::First;
    std::string rulesetPrefix;           // 시즌 규정 ID = prefix + 연도 (없으면 직전 연도 규정 상속, 05 §1.5)
    std::string postseasonRulesetSuffix; // 포스트시즌 규정 = 시즌 규정 ID + suffix
    std::vector<TeamId> teams;
    std::vector<std::string> divisionNames;      // 지구 (없으면 단일 리그)
    std::vector<std::vector<TeamId>> divisions;  // 지구별 팀 (teams 의 분할)
    StandingsRule standings;
    PostseasonFormat postseason;
};

} // namespace kbu::domain
