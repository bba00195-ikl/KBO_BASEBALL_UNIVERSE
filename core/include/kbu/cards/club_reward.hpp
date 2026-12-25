#pragma once

// 다이아몬드 클럽 프로그램·컬렉션 (docs/31 §7.1·§7.2·§17, docs/34 §4.7·§4.8).
// 보상표는 cards/season1.json(시즌 1)과 컬렉션 보상 카드(cards/collection)에서 읽는다.
// 받은 보상·점수·미션 횟수는 Club::progress 에 쌓는다 (pts:<길>, m:<길>:<미션>, got:<보상>).

#include "kbu/cards/club.hpp"
#include "kbu/cards/club_game.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace kbu::cards {

struct Prize
{
    std::string card;  // 카드 한 장
    std::string pack;  // 팩 (normal, tier_special, chase1 …)
    int packCount = 0;
    std::int64_t coins = 0;
};

struct RewardStep
{
    int need = 0;                    // XP 또는 점수
    Prize prize;
    std::vector<std::string> choice; // 보스: 둘 중 하나 고르기 (카드 id)
};

enum class MissionKind : std::uint8_t
{
    AnyWin,     // 아무 경기 이기기
    LineupWin,  // 이 시리즈(또는 구단) 카드를 선발에 count 장 이상 넣고 이기기
    Own,        // 이 시리즈 카드를 count 장 모으기
    TeamGame,   // 구단 프로그램: 그 구단 카드를 선발에 넣고 경기 (이기면 넣은 장수의 절반, 지면 5분의 1)
};

struct Mission
{
    std::string id;
    std::string textKo;
    MissionKind kind = MissionKind::AnyWin;
    int count = 0;  // 장수 조건
    int points = 0; // 한 번에 받는 점수
    int times = 1;  // 최대 횟수
};

struct Track
{
    std::string id;      // xp1, prog:original82, team:kbo:team_kia
    std::string nameKo;  // 1회 XP 보상 길
    std::string kind;    // xp, series, team
    std::string series;  // series 일 때
    std::string org;     // team 일 때
    int maxPoints = 100;
    std::vector<RewardStep> steps;
    std::vector<Mission> missions;
};

struct CollectionTier
{
    int need = 0;      // 모은 장수 (하위 컬렉션이면 완성한 하위 수)
    std::string card;  // 보상 카드 (코인 보상이면 비움)
    std::int64_t coins = 0; // 중간 보상 코인 (구단 컬렉션 10장마다)
};

struct Collection
{
    std::string id;     // live:kbo:team_kia, live:dream, live:all, original82, newuniform27
    std::string nameKo; // KIA, 드림 리그, 원년 1982
    std::string tab;    // live, original82, newuniform27
    std::string org;    // 구단 컬렉션의 구단
    std::vector<std::string> cards; // 모을 카드
    std::vector<std::string> parts; // 하위 컬렉션 id (드림·나눔·전체)
    std::vector<CollectionTier> tiers;
};

struct Season
{
    std::vector<Track> tracks;            // XP 길 1개 → 시리즈 프로그램 2개 → 구단 프로그램 10개
    std::vector<Collection> collections;  // 라이브(구단 10, 드림, 나눔, 전체) → 원년 1982 → 새 유니폼
    std::vector<std::string> exchange;    // 교환소에서만 받는 카드 (인호봉)
    const Track* FindTrack(std::string_view id) const;
    const Collection* FindCollection(std::string_view id) const;
};

Result<Season> LoadSeason(const std::filesystem::path& packDir, const Catalog& catalog);

// 길의 지금 점수 (XP 길은 Club::xp)
std::int64_t TrackPoints(const Club& club, const Track& track);
int MissionDone(const Club& club, const Track& track, const Mission& mission);
bool StepClaimed(const Club& club, const Track& track, int step);
bool StepReady(const Club& club, const Track& track, int step);

// 컬렉션 등록 (2026-12-26 사용자 결정): 등록한 카드 1장은 보관함에서 사라지고 되돌릴 수 없다. 다시 팔 수도 쓸 수도 없다.
// 등록한 카드는 progress "reg:<카드>". No Sell 카드가 있으면 그것부터 쓴다
bool Registered(const Club& club, std::string_view cardId);
// 지금 등록할 수 있는 카드: 가졌고, 아직 등록하지 않았고, 편성에 든 마지막 한 장이 아닌 것
std::vector<std::string> Registrable(const Club& club, const Collection& collection);
Status RegisterCard(Club& club, const Collection& collection, std::string_view cardId);
int RegisterAll(Club& club, const Collection& collection); // 등록한 장수

// 컬렉션에 등록한 수 (하위 컬렉션이면 완성한 수)
int CollectionHave(const Club& club, const Season& season, const Collection& collection);
int CollectionNeed(const Season& season, const Collection& collection); // 다 모으는 데 필요한 수
bool TierClaimed(const Club& club, const Collection& collection, int tier);
bool TierReady(const Club& club, const Season& season, const Collection& collection, int tier);

// 받을 수 있는 보상 수 (홈 알림용)
int ReadyCount(const Club& club, const Season& season);

// 보상 받기. choice 는 보스 칸에서 고른 카드 id. 받은 카드 id 를 돌려준다 (팩·코인이면 빈 값)
Result<std::string> ClaimStep(Club& club, const Track& track, int step, std::string_view choice = {});
// 받은 카드 id 를 돌려준다 (코인이면 빈 값)
Result<std::string> ClaimTier(Club& club, const Season& season, const Collection& collection, int tier);

// 경기 한 판의 결과로 미션 점수를 올린다 (FinishGame 다음에 부른다). 오른 길과 점수를 돌려준다
// 프로그램 점수 1점마다 XP 길에 더하는 XP (2026-12-24 보상 속도 시험: 프로그램 12개 1,200점 = 24만 XP)
inline constexpr std::int64_t kProgramXpPerPoint = 200;

struct Gain
{
    std::string track;
    int points = 0;
};
std::vector<Gain> RecordGame(Club& club, const Catalog& catalog, const Season& season, bool won);

// 카드를 새로 얻은 뒤 (팩·보상) "모으기" 미션을 다시 센다
std::vector<Gain> RefreshOwnMissions(Club& club, const Catalog& catalog, const Season& season);

} // namespace kbu::cards
