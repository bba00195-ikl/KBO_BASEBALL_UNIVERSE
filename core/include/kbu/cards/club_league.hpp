#pragma once

// 다이아몬드 클럽 리그 (docs/34 §4.11, 2026-12-22 사용자 승인):
// 나와 AI 9팀 10팀 리그. 팀당 9경기(9팀과 한 번씩) 또는 18경기(두 번씩, 2026-12-25 사용자 결정), 3이닝 또는 9이닝.
// 포스트시즌은 KBO 처럼 상위 5팀 사다리 (2026-12-23 사용자 결정): 와일드카드 4위-5위 (4위 1승 안고 시작, 4위는 1승, 5위는 2승),
// 준플레이오프 3위-WC 승자 3판 2선승, 플레이오프 2위-준PO 승자 3판 2선승, 한국시리즈 1위-PO 승자 5판 3선승.
// 내 경기는 화면에서 치고(직접·관전·자동), 같은 날 다른 경기는 여기서 자동으로 계산한다.
// 불펜 투수는 많이 던지면 다음 경기를 쉰다 (선발은 5명 로테이션). 리그 상태는 Club::league 로 저장된다.

#include "kbu/cards/club_game.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/play_model.hpp"
#include "kbu/rules/ruleset.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace kbu::cards {

inline constexpr int kLeagueTeams = 10;
inline constexpr int kLeaguePlayoffTeams = 5;
inline constexpr int kLeagueDone = 5; // League::phase: 포스트시즌까지 끝남

// 새 리그를 연다 (진행 중인 리그가 있으면 실패). length 9 또는 18, innings 3 또는 9.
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

// ── 미니시즌 미션 보상 (2026-12-24 사용자 지정, 더쇼 미니시즌과 같은 꼴, docs/34 §4.11) ──
// 리그 경기의 내 팀 기록으로 센다. 시즌 한정은 이번 리그에서만 세고, 나머지는 모든 리그를 합쳐 센다.
enum class MiniStat
{
    Wins,        // 이긴 경기 (포스트시즌 포함)
    AllStarWins, // 올스타 이상 난이도로 직접 플레이해 이긴 경기
    Hits,        // 안타
    ExtraBase,   // 장타 (2루타·3루타·홈런)
    HomeRuns,
    Strikeouts,  // 내 투수가 잡은 삼진
    Saves,
    Steals,
    Rbi,
    Postseason,  // 포스트시즌 진출 (시즌마다 1)
    KoreanSeries, // 한국시리즈 진출
    Champion,    // 우승
};
inline constexpr int kMiniStats = 12;
enum class MiniKind
{
    Repeat,    // need 마다 반복
    PerSeason, // 시즌마다 한 번
    First,     // 처음 한 번만
};
struct MiniMission
{
    MiniStat stat = MiniStat::Wins;
    int need = 0;
    MiniKind kind = MiniKind::Repeat;
    bool season = false; // 이번 시즌 기록으로 센다 (PerSeason 은 언제나 시즌)
    GameReward reward;
};
const std::vector<MiniMission>& MiniMissions();
std::string MiniMissionName(const MiniMission& m); // "시즌 안타 45개마다" 같은 한 줄
const char* MiniStatName(MiniStat s);

// 한 경기에서 한 팀(match::kAway / kHome) 기록
struct MiniStats
{
    std::array<int, kMiniStats> n{};
    int& operator[](MiniStat s) { return n[static_cast<std::size_t>(s)]; }
    int operator[](MiniStat s) const { return n[static_cast<std::size_t>(s)]; }
};
MiniStats MiniStatsOf(const match::BoxScore& box, int side);
int MiniCount(const Club& club, MiniStat s, bool season); // 지금까지 센 값

struct MiniGot
{
    int mission = 0; // MiniMissions() 번호
    int times = 1;   // 이번에 받은 번 수 (반복)
};
// 기록을 더하고 새로 닿은 미션 보상을 클럽에 넣는다 (FinishLeagueGame 이 부른다)
void AddMini(Club& club, const MiniStats& add, std::vector<MiniGot>& out);
// 새 리그를 열 때 시즌 한정 기록을 지운다 (StartLeague 가 부른다)
void ResetMiniSeason(Club& club);

struct LeagueOutcome
{
    GameReward game;            // 이 경기 보상 (FinishGame 과 같음)
    bool finished = false;      // 리그가 끝났다
    int place = 0;              // 끝났으면 최종 순위
    GameReward finish;          // 끝났으면 순위 보상 (포스트시즌·한국시리즈·우승 미션의 합, 이미 missions 로 받음)
    std::vector<MiniGot> missions;  // 이 경기로 받은 미니시즌 미션 보상 (클럽에 이미 넣음)
    std::vector<LeagueGame> others; // 같은 날 계산한 다른 경기 (정규시즌)
};

// 내 경기 결과를 넣는다: 순위·시리즈, 투수 휴식, 같은 날 다른 경기 계산, 다음 라운드·포스트시즌·끝. 부르고 나서 저장.
// summary 는 LeagueSide 로 만든 그 경기의 결과 (투구 수로 휴식을 정한다). box 는 그 경기 박스스코어 (없으면 승리만 센다)
Result<LeagueOutcome> FinishLeagueGame(Club& club, const LeagueSim& sim, const match::GameSummary& summary, bool autoResult, bool direct = false,
                                       const match::BoxScore* box = nullptr);

// 최종 순위로 받는 반복 미션 보상의 합 (보여 주기용): 포스트시즌 일반 팩 1, 한국시리즈 진출 +3, 우승 +10.
// 처음 진출·처음 우승 보상은 넣지 않는다. length 는 예전 이름 그대로 두지만 보상에 영향 없음
GameReward LeaguePrize(int length, int place);

// 지금 순위표 (팀 번호, 1위부터): 승률 → 득실차 → 득점 → 리그 시드 순
std::vector<int> LeagueStanding(const League& league);

} // namespace kbu::cards
