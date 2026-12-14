#pragma once

#include "kbu/base/ids.hpp"
#include "kbu/domain/league.hpp"

#include <string>
#include <vector>

// 포스트시즌 브래킷 진행 (04 §7.4, 05 §1.4, 15 §7.4).
namespace kbu::league {

struct SeriesState
{
    TeamId higher;
    TeamId lower;
    int higherSeed = 0;
    int lowerSeed = 0;
    int winsHigher = 0; // 어드밴티지 포함
    int winsLower = 0;
    int gamesPlayed = 0; // 무승부 포함 치른 경기 수
    int ties = 0;
    bool ready = false; // 두 참가자가 정해짐
    bool done = false;
    TeamId winner;
};

// 시드(정규시즌 순위 순 팀 목록)로 라운드별 시리즈 상태를 만든다. 참가자가 정해진 시리즈는 ready.
std::vector<SeriesState> InitBracket(const domain::PostseasonFormat& format, const std::vector<TeamId>& seeds,
                                     const std::vector<std::vector<TeamId>>& divisions = {});

// 끝난 라운드의 승자를 다음 라운드 참가자로 채운다.
void ResolveParticipants(const domain::PostseasonFormat& format, const std::vector<TeamId>& seeds,
                         std::vector<SeriesState>& series, const std::vector<std::vector<TeamId>>& divisions = {});

// 시리즈의 k번째 경기(0부터) 홈 팀. 예정 경기 수를 넘는 재경기는 마지막 예정 경기와 같은 구장.
TeamId HomeTeamForGame(const domain::PostseasonRound& round, const SeriesState& s, int gameIndex);

// 경기 결과 반영. winner 가 무효 ID면 무승부.
void RecordSeriesGame(const domain::PostseasonRound& round, SeriesState& s, TeamId winner);

// 결승 라운드 승자 (아직이면 무효 ID)
TeamId Champion(const std::vector<SeriesState>& series);

} // namespace kbu::league
