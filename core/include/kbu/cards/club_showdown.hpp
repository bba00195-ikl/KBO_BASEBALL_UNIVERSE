#pragma once

// 다이아몬드 클럽 쇼다운 (docs/31 §7, 2026-12-24 사용자 요청 "스타터 쇼다운, 상대 투수·수비는 라이브 에픽 이상"):
// 더쇼 26 쇼다운처럼 한 판 동안만 쓰는 타선을 드래프트로 꾸리고, 관문(미니 보스)을 차례로 친 뒤 마지막 보스와 붙는다.
// 내 팀만 공격한다 (상대는 치지 않는다). 관문은 "아웃 n개 안에 m점". 관문을 이기면 드래프트 1번 · 혜택 · 보스전
// 보너스 점수 가운데 하나를 고른다. 관문에서 지면 보상만 없고 다음 관문으로 간다. 보스에게 지거나 이기면 판이 끝난다.
// 보스를 처음 이기면 보스 카드를 준다. 드래프트한 카드는 판이 끝나면 사라진다 (내 카드가 아님).

#include "kbu/cards/club_game.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace kbu::cards {

struct ShowdownStage
{
    std::string nameKo; // 중간 보스 1 … 최종 보스
    std::string boss;   // 상대 선발 카드 id
    int outs = 0;       // 이 아웃 안에
    int runs = 0;       // 이만큼 내면 이긴다 (보스는 보너스 점수를 빼고)
    bool final = false;
};

struct ShowdownDef
{
    std::string id;     // starter
    std::string nameKo; // 스타터 쇼다운
    std::string rule;   // 화면에 보일 한 줄
    std::vector<ShowdownStage> stages;
    int firstPicks = 0;  // 처음 드래프트 수 (나머지 자리는 베이스 등급 기본 선수)
    GameReward clear;    // 보스 첫 승리 (카드는 stages.back().boss)
    GameReward again;    // 그 뒤 보스 승리
};

const std::vector<ShowdownDef>& Showdowns();
const ShowdownDef* FindShowdown(std::string_view id);

// 상대 수비·투수로 쓰는 카드: 라이브 시리즈 에픽 이상
bool ShowdownOppCard(const Card& card);

// 관문 상대: 에픽 이상 야수로 수비 8자리 + 지명, 에픽 이상 투수 (그 관문 보스가 선발). 같은 관문이면 같은 팀
Opponent ShowdownOpponent(const Catalog& catalog, const ShowdownDef& def, int stage);

// 새 판: 자리마다 라이브 베이스 등급 기본 선수를 넣고 드래프트 firstPicks 번을 준다 (이전 판은 버린다)
void StartShowdown(const Catalog& catalog, Club& club, const ShowdownDef& def);
void QuitShowdown(Club& club);

// 드래프트 후보 5장 (자리와 함께). 아직 기본 선수인 자리를 먼저 채운다. 같은 판·같은 차례면 같은 후보
struct ShowdownChoice
{
    const Card* card = nullptr;
    int spot = 0; // kFieldSpots 번호
};
std::vector<ShowdownChoice> ShowdownChoices(const Catalog& catalog, const Club& club);
// 후보 하나를 그 자리에 넣는다. 후보가 아니면 false
bool ShowdownDraft(const Catalog& catalog, Club& club, int choice);

// 경기에 나갈 내 편성: 드래프트 타선 9명(OVR 순 타순) + 내 투수 (치지 않으니 던지지도 않는다)
Lineup ShowdownLineup(const Catalog& catalog, const Club& club);
double ShowdownScore(const Catalog& catalog, const Club& club); // 타선 9명 OVR 평균

// 관문을 이긴 뒤 고를 보상 셋
enum class ShowdownPrize : std::uint8_t
{
    Draft, // 드래프트 1번 더
    Perk,  // 타선 전체 능력치
    Bonus, // 보스전 보너스 점수
};
struct ShowdownOffer
{
    ShowdownPrize kind = ShowdownPrize::Draft;
    std::string nameKo; // "드래프트 1번", "파워 +5", "보너스 +1점"
    std::vector<std::pair<std::string, int>> perk; // Perk 일 때
    int bonus = 0;                                  // Bonus 일 때
};
std::vector<ShowdownOffer> ShowdownOffers(const Club& club);
void ShowdownTake(Club& club, int choice); // 고르고 다음 관문으로

// 이번 관문에서 경기 엔진이 끝낼 목표 득점 (보스는 보너스 점수를 빼고, 1점 이상)
int ShowdownNeed(const Club& club, const ShowdownDef& def);

struct ShowdownOutcome
{
    GameReward game;   // 경기 보상
    bool won = false;
    bool final = false;      // 보스전이었다
    int stage = 0;           // 친 관문
    bool firstClear = false; // 보스 첫 승리
    GameReward clear;        // 보스 승리 보상 (이미 클럽에 넣었다)
    std::string clearCard;   // 첫 승리로 받은 카드
    bool runOver = false;    // 판이 끝났다
};
// 끝난 관문 경기를 클럽에 반영한다 (runs: 내가 낸 점수, 보너스는 이 안에서 더한다). 부르고 나서 저장
ShowdownOutcome FinishShowdownGame(Club& club, const ShowdownDef& def, int runs, bool autoResult, bool direct = false);

int ShowdownClears(const Club& club, const ShowdownDef& def); // 보스를 이긴 횟수

} // namespace kbu::cards
