#pragma once

#include "kbu/base/ids.hpp"
#include "kbu/base/result.hpp"
#include "kbu/calendar/date.hpp"
#include "kbu/rules/ruleset.hpp"

#include <cstdint>
#include <string>
#include <vector>

// 일정 (04 §7.2, 15 §7.2).
namespace kbu::league {

enum class GameType : std::uint8_t
{
    Regular,
    Tiebreak,   // 순위결정전
    Postseason,
};

enum class GameStatus : std::uint8_t
{
    Scheduled,
    Final,
    Postponed, // 우천 취소 후 재편성 대기 (재편성되면 Scheduled 로 돌아간다)
};

struct ScheduledGame
{
    GameId id;
    int league = 0; // LoadedPack::leagues 인덱스
    calendar::Date date;
    calendar::Date originalDate;
    TeamId away;
    TeamId home;
    GameType type = GameType::Regular;
    GameStatus status = GameStatus::Scheduled;
    int doubleheader = 0; // 0 = 아님, 1·2 = 더블헤더 1·2차전
    std::string roundId;  // 포스트시즌 라운드
    int seriesGame = 0;   // 포스트시즌 시리즈 안 경기 번호 (1부터)
};

// 정규시즌 일정 생성. teams 순서·시드가 같으면 결과가 같다.
// 팀 수가 홀수면 매 라운드 1팀이 쉰다. 상대별 경기 수 = gamesPerTeam / (팀 수 - 1) (나누어떨어져야 함).
Result<std::vector<ScheduledGame>> GenerateRegularSchedule(const std::vector<TeamId>& teams,
                                                            const rules::SeasonRules& rules, int year, int league,
                                                            std::uint64_t seed, std::uint32_t& nextGameId);

// 일정 검증: 팀당 경기 수, 상대별 경기 수, 홈/원정 균형, 같은 날 중복 출전(더블헤더 제외). 위반 목록 반환.
std::vector<std::string> ValidateRegularSchedule(const std::vector<ScheduledGame>& games,
                                                 const std::vector<TeamId>& teams, int gamesPerTeam);

// 우천 취소 경기 재편성 (05 §1.3, 15 §7.2).
// ① 더블헤더 기간의 토요일 취소 경기는 같은 대진의 일요일 경기가 있으면 일요일 더블헤더 (같은 팀 2주 연속 금지)
// ② 그 외는 원래 일정의 마지막 날 이후 '잔여 일정'에 두 팀 모두 경기가 없는 가장 이른 날로 편성
// games 안의 game(인덱스)을 재편성한다. 성공하면 game.date 가 바뀌고 Scheduled 상태가 된다.
void ReschedulePostponed(std::vector<ScheduledGame>& games, std::size_t index, const rules::SeasonRules& rules,
                         calendar::Date regularEnd);

} // namespace kbu::league
