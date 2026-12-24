#pragma once

// 다이아몬드 클럽 컨퀘스트 (docs/35, 2026-12-24 사용자 결정): 남한 육각형 지도 147칸에서 10구단이 땅을 다툰다.
// 팬은 1씩 늘어난다 (더쇼처럼 50만씩이 아니라). 모든 칸 팬 1, 본거지 팬 5로 시작한다.
// 한 턴은 공격 → 보충 → 이동, 그다음 AI 9구단 차례. 숨은 보상 칸은 없다 (2026-12-24 사용자 결정).
// 보통 칸은 보낸 팬이 지키는 팬보다 많으면 자동으로 차지하고, 본거지는 그 구단 카드 팀과 3이닝 경기로 빼앗는다.

#include "kbu/cards/club_game.hpp"

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace kbu::cards {

inline constexpr int kConquestTeams = 10;
inline constexpr int kConquestHomeFans = 5;
inline constexpr int kConquestStartFans = 2; // 본거지 옆 시작 땅: 1턴부터 공격할 수 있게
inline constexpr int kConquestAiAttacks = 3; // AI 구단 하나가 한 턴에 하는 공격 수

struct ConquestCell
{
    int row = 0;  // 행 (위가 북쪽, 큰 값)
    int col = 0;
    double x = 0; // 지도 안 위치 0~1 (가로)
    double y = 0; // 0~1 (세로, 위가 0)
};

const std::vector<ConquestCell>& ConquestCells();
const std::vector<int>& ConquestNeighbors(int cell);
double ConquestMapAspect(); // 지도 가로/세로
double ConquestMapHex();    // 육각형 반지름 (지도 세로에 대한 비율)
const std::array<const char*, kConquestTeams>& ConquestOrgs(); // kbo:team_kia … (화면 ClubTeamIds 와 같은 순서)
int ConquestHome(int team);       // 그 구단 본거지 칸
int ConquestHomeOwner(int cell);  // 본거지 칸이면 원래 주인 구단, 아니면 -1
int ConquestTeamOf(std::string_view org); // 없으면 -1

// 새 지도: 본거지와 그 옆 칸 (내 구단 먼저), 나머지 칸은 주인 없음
Conquest StartConquest(std::string_view myOrg, std::uint64_t seed, int maps = 0);

int ConquestCellsOf(const Conquest& c, int team);
int ConquestFansOf(const Conquest& c, int team);
int ConquestHomesTaken(const Conquest& c); // 내가 가진 다른 구단 본거지 수
bool ConquestAllHomes(const Conquest& c);  // 다른 구단 본거지 9곳을 모두 가졌다
bool ConquestAlive(const Conquest& c, int team); // 자기 본거지를 가진 구단만 보충·공격한다

// 공격: 내 칸(팬 2 이상)에서 옆의 남의 칸으로 send 명 (칸마다 1은 남김)
bool ConquestCanAttack(const Conquest& c, int from, int to);
int ConquestMaxSend(const Conquest& c, int from);
enum class AttackResult : std::uint8_t
{
    Refused,  // 공격할 수 없음 (옆 칸 아님, 팬 모자람 …)
    Captured, // 보통 칸을 차지했다
    TooFew,   // 보통 칸인데 보낸 팬이 지키는 팬보다 많지 않다
    NeedGame, // 본거지: 경기 뒤 FinishConquestBattle
};
AttackResult ConquestAttack(Conquest& c, int from, int to, int send);

// 본거지 경기 상대 점수: 내 팀 점수 -3 에서 빼앗은 본거지마다 +1 (최대 +6)
double ConquestTarget(double myScore, const Conquest& c);
// 본거지 경기 결과: 이기면 보낸 팬으로 그 칸 차지, 지면 보낸 팬 절반(올림)을 잃는다
struct ConquestGoal
{
    int fans = 0;  // 이만큼 팬 (0 이면 안 봄)
    int homes = 0; // 이만큼 본거지 (0 이면 안 봄)
    bool all = false; // 모든 칸
    GameReward reward;
};
const std::vector<ConquestGoal>& ConquestGoals();
struct ConquestOutcome
{
    GameReward game;
    bool captured = false;
    int lost = 0;
    std::vector<int> goals; // 이번에 받은 목표 (ConquestGoals 번호)
};
ConquestOutcome FinishConquestBattle(Club& club, bool won, bool autoResult, bool direct = false);

// 보충: 내 칸에 팬 1
bool ConquestPlace(Conquest& c, int cell);
// 이동: 옆의 내 칸으로 팬 1 (칸마다 1은 남김)
bool ConquestMove(Conquest& c, int from, int to);

// 다음 단계. 이동 다음이면 AI 차례를 치르고 다음 턴 공격 단계로. 남은 보충 팬은 본거지에 놓는다
void ConquestNextPhase(Conquest& c);
// AI 9구단 차례 (보충 + 공격). 같은 시드·턴이면 같은 결과
void ConquestAiTurn(Conquest& c);

// 새로 닿은 목표 보상을 클럽에 넣고 번호를 돌려준다 (목표마다 한 번: progress "cq:goal:<n>")
std::vector<int> ClaimConquestGoals(Club& club);
bool ConquestGoalGot(const Club& club, int goal);

} // namespace kbu::cards
