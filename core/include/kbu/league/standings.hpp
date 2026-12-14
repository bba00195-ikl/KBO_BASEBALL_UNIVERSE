#pragma once

#include "kbu/base/ids.hpp"
#include "kbu/calendar/date.hpp"
#include "kbu/domain/league.hpp"

#include <string>
#include <utility>
#include <vector>

// 순위 (04 §7.3, 05 §1.3, 15 §7.3).
namespace kbu::league {

struct GameOutcome
{
    GameId id;
    calendar::Date date;
    TeamId away;
    TeamId home;
    int awayRuns = 0;
    int homeRuns = 0;
    bool tie = false;
};

struct StandingRow
{
    TeamId team;
    int wins = 0, losses = 0, ties = 0;
    int runsFor = 0, runsAgainst = 0;
    int homeW = 0, homeL = 0, homeT = 0;
    int awayW = 0, awayL = 0, awayT = 0;
    int last10W = 0, last10L = 0, last10T = 0;
    std::string streak;     // "3승", "2패", "1무"
    double pct = 0.0;       // 승 ÷ (승 + 패), 무승부 제외
    double gamesBehind = 0.0;
    int displayRank = 0;    // 승률이 같으면 같은 순위 (공동)
    int magicNumber = -1;   // 1위 팀의 1위 확정 매직넘버 (-1 = 해당 없음, 0 = 확정)
    int tragicNumber = -1;  // 포스트시즌 진출권 밖 팀의 탈락 트래직넘버 (-1 = 해당 없음, 0 = 탈락)
    int Games() const { return wins + losses + ties; }
};

struct TiebreakResult
{
    TeamId winner;
    TeamId loser;
};

struct StandingsInput
{
    std::vector<TeamId> teams;
    std::vector<GameOutcome> games;      // 정규시즌 경기만
    domain::StandingsRule rule;
    std::vector<TeamId> prevSeasonOrder; // 전년도 최종 순위 (없으면 teams 순서)
    std::vector<TiebreakResult> tiebreaks; // 치른 순위결정전 결과
    int gamesPerTeam = 0;                // 매직·트래직넘버용
    int postseasonSpots = 0;             // 트래직넘버 기준 (0 = 계산 안 함)
};

// 동률 처리 규칙과 순위결정전 결과까지 반영한 순위표 (시드 순서).
std::vector<StandingRow> ComputeStandings(const StandingsInput& input);

struct TiebreakNeed
{
    int rank = 0; // 결정할 순위
    TeamId home;  // 동률 규칙상 앞선 팀
    TeamId away;
};

// 정규시즌 종료 순위표에서 순위결정전이 필요한 경우를 찾는다 (이미 치른 경기는 제외).
std::vector<TiebreakNeed> FindTiebreakGames(const std::vector<StandingRow>& rows, const domain::StandingsRule& rule,
                                            const std::vector<TiebreakResult>& done);

} // namespace kbu::league
