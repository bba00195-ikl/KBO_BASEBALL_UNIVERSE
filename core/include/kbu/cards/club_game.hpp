#pragma once

// 다이아몬드 클럽 경기 연결 (docs/31 §7, docs/34 4차례):
// 카드 27장 팀을 경기 엔진의 선수·구단으로 바꾸고, AI 상대 덱을 만들고, 도전 길·빠른 도전의 보상을 정한다.

#include "kbu/cards/club.hpp"
#include "kbu/data/pack.hpp"
#include "kbu/match/engine.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace kbu::cards {

// 경기에 나가는 한 쪽: 카드 편성 + 엔진에서 쓸 구단 (구장·감독 성향을 빌린다)
struct CardSide
{
    std::string teamId;  // kbo:team_kia
    Lineup lineup;       // 27장 (타순 9 · 후보 5 · 선발 5 · 불펜 8)
    int rotationSlot = 0; // 오늘 선발 (lineup.rotation 순번)
    std::string nameKo;   // 경기 화면에 보일 이름 (비면 구단 이름)
    std::vector<std::string> resting; // 오늘 쉬는 투수 카드 (리그 경기 사이 체력)
    // 타자 능력치에 더할 값 (쇼다운 혜택). 키 앞부분이 맞는 능력치에 모두 더한다 (CON → CON_L, CON_R)
    std::vector<std::pair<std::string, int>> boost;
    std::string shortName; // 점수판·전광판의 짧은 이름 (비면 nameKo)
};

// 카드 선수를 붙인 팩 사본과 엔진에 넣을 설정. 팩은 경기가 끝날 때까지 살아 있어야 한다
struct ClubGame
{
    data::LoadedPack pack;
    match::GameSetup setup;
};

// 카드 1장 → 경기 선수 (id 는 pack.players 끝 번호)
Result<domain::Player> CardToPlayer(const data::LoadedPack& pack, const Card& card);

// 두 편성을 팩 사본에 선수로 붙이고 GameSetup 을 만든다. 같은 구단끼리면 원정은 다른 구단을 빌린다.
// 편성의 빈 칸("")은 건너뛴다 (쇼다운은 후보·불펜이 덜 찬다).
// stadium: 홈 구장 (비면 홈 구단 구장). 같은 시드면 같은 경기.
Result<ClubGame> MakeClubGame(const data::LoadedPack& base, const Catalog& catalog, const CardSide& away, const CardSide& home,
                              std::string_view stadium, std::uint64_t seed);

// AI 상대 덱: 그 구단 카드를 먼저 쓰고 팀 점수가 target ± 1 에 가깝게 27장을 고른다. 같은 시드면 같은 덱
struct Opponent
{
    Lineup lineup;
    double score = 0.0;
    bool full = true; // 27장을 모두 채웠다
};
Opponent MakeOpponent(const Catalog& catalog, std::string_view orgTeamId, double target, std::uint64_t seed);
// allow 를 통과한 카드로만 (이벤트 조건)
Opponent MakeOpponentIf(const Catalog& catalog, std::string_view orgTeamId, double target, std::uint64_t seed,
                        const std::function<bool(const Card&)>& allow);

// 도전 길 (docs/31 §7): 구단마다 10단계, 상대 팀 점수 55 → 85
inline constexpr int kChallengeStages = 10;
double ChallengeTarget(int stage); // stage 1~10

// 경기 결과 → 보상 (초기안, docs/31 §8 시험으로 맞춘다)
enum class GameKind : std::uint8_t
{
    Quick,     // 빠른 도전 3이닝
    Challenge, // 도전 길 단계
    League,    // 리그 9이닝 경기 (3이닝 리그는 빠른 도전과 같은 보상)
    Event,     // 이벤트 3이닝 (stage 에 그때까지 이긴 수: 이길수록 보상이 커진다)
    Showdown,  // 쇼다운 관문 (stage 에 관문 번호 0부터)
};
struct GameReward
{
    std::int64_t coins = 0;
    std::int64_t xp = 0;
    std::string pack;      // 받는 팩 id (없으면 비움)
    int packCount = 0;
    bool firstClear = false; // 이 단계 첫 승리
    std::int64_t difficultyXp = 0; // xp 가운데 난이도로 더 받은 몫 (직접 플레이)
};
// 직접 플레이 난이도 (docs/31 §7.3). 능력치·확률은 그대로, 사람 입력의 허용 폭만 바꾼다 (Q08)
inline constexpr int kDifficulties = 5;
const char* DifficultyName(int difficulty); // 루키 · 베테랑 · 올스타 · 명예의 전당 · 레전드
double DifficultyEase(int difficulty);      // 타이밍·커서·미터 오차에 곱하는 배율 (올스타 1 = 지금 판정)
double DifficultyXpMult(int difficulty);    // 직접 플레이 경기 XP 배율

// won: 이겼는가, autoResult: 자동 결과(코인 50%), firstClear: 도전 길 단계 첫 승리, stage: 도전 단계
GameReward RewardFor(GameKind kind, bool won, bool autoResult, bool firstClear, int stage);

// 끝난 경기를 구단에 반영한다: 코인·XP·팩, 도전 길 진행, 경기 수, 다음 선발. 받은 보상을 돌려준다 (부르고 나서 저장).
// direct: 직접 플레이 (club.difficulty 의 XP 배율을 붙인다)
GameReward FinishGame(Club& club, GameKind kind, std::string_view orgTeamId, int stage, bool won, bool autoResult, bool direct = false);

// 도전 길에서 지금 칠 수 있는 단계 (이긴 단계 + 1, 최대 10)
int NextStage(const Club& club, std::string_view orgTeamId);

} // namespace kbu::cards
