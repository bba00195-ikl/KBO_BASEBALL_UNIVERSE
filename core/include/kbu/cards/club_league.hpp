#pragma once

// 다이아몬드 클럽 리그 (docs/34 §4.11, 2026-12-22 사용자 승인):
// 나와 AI 9팀 10팀 리그. 팀당 7경기 또는 18경기, 3이닝 또는 9이닝.
// 포스트시즌은 KBO 처럼 상위 5팀 사다리 (2026-12-23 사용자 결정): 와일드카드 4위-5위 (4위 1승 안고 시작, 4위는 1승, 5위는 2승),
// 준플레이오프 3위-WC 승자 3판 2선승, 플레이오프 2위-준PO 승자 3판 2선승, 한국시리즈 1위-PO 승자 5판 3선승.
// 내 경기는 화면에서 치고(직접·관전·자동), 같은 날 다른 경기는 여기서 자동으로 계산한다.
// 불펜 투수는 많이 던지면 다음 경기를 쉰다 (선발은 5명 로테이션). 리그 상태는 Club::league 로 저장된다.

#include "kbu/cards/club_game.hpp"
#include "kbu/match/play_model.hpp"
#include "kbu/rules/ruleset.hpp"

#include <optional>

namespace kbu::cards {

inline constexpr int kLeagueTeams = 10;
inline constexpr int kLeaguePlayoffTeams = 5;
inline constexpr int kLeagueDone = 5; // League::phase: 포스트시즌까지 끝남

// 새 리그를 연다 (진행 중인 리그가 있으면 실패). length 7 또는 18, innings 3 또는 9.
// AI 9팀은 내 팀 점수 -4 ~ +4 에 맞춰 9개 구단 카드로 만든다. 같은 클럽·같은 리그 번호면 같은 리그
Status StartLeague(Club& club, const Catalog& catalog, int length, int innings);

// 진행 중인 리그를 그만둔다 (보상 없음)
void QuitLeague(Club& club);

// 내 다음 경기
struct LeagueMatch
{
    int away = 0;
    int home = 0;
    bool postseason = false;
    int series = -1; // 포스트시즌 시리즈 번호
    int game = 0;    // 포스트시즌 그 시리즈의 몇 번째 경기 (1부터)
    std::uint64_t seed = 0;
};
std::optional<LeagueMatch> NextLeagueMatch(const League& league);

// 경기에 나가는 한 쪽 (팀 0 은 내 클럽 편성·로테이션). 쉬어야 할 불펜 투수를 resting 에 넣는다
CardSide LeagueSide(const League& league, const Club& club, int team);

// 홈 구장: 내가 홈이면 내 구장, 아니면 비움 (상대 구단 구장)
std::string LeagueStadium(const Club& club, const LeagueMatch& m);

// 리그 경기 규칙: 이닝 수, 포스트시즌은 15회까지
rules::RuleSet LeagueRules(const League& league, const rules::RuleSet& base, bool postseason);

// 다른 경기를 계산할 때 쓰는 것
struct LeagueSim
{
    const data::LoadedPack& pack;
    const Catalog& catalog;
    const rules::RuleSet& rules;
    const match::ModelParams& params;
};

struct LeagueOutcome
{
    GameReward game;            // 이 경기 보상 (FinishGame 과 같음)
    bool finished = false;      // 리그가 끝났다
    int place = 0;              // 끝났으면 최종 순위
    GameReward finish;          // 끝났으면 순위 보상
    std::vector<LeagueGame> others; // 같은 날 계산한 다른 경기 (정규시즌)
};

// 내 경기 결과를 넣는다: 순위·시리즈, 투수 휴식, 같은 날 다른 경기 계산, 다음 라운드·포스트시즌·끝. 부르고 나서 저장.
// summary 는 LeagueSide 로 만든 그 경기의 결과 (투구 수로 휴식을 정한다)
Result<LeagueOutcome> FinishLeagueGame(Club& club, const LeagueSim& sim, const match::GameSummary& summary, bool autoResult, bool direct = false);

// 순위 보상 (끝났을 때 자동으로 준다): 우승 레어 팩 + XP 5,000, 준우승 스페셜 팩 + 3,000, 포스트시즌 3~5위 일반 팩 3 + 2,000,
// 그 밖 일반 팩 1 + 1,000. 18경기 리그는 팩 수와 XP 두 배
GameReward LeaguePrize(int length, int place);

// 지금 순위표 (팀 번호, 1위부터): 승률 → 득실차 → 득점 → 리그 시드 순
std::vector<int> LeagueStanding(const League& league);

} // namespace kbu::cards
