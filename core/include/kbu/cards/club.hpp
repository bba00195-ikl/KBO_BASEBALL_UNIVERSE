#pragma once

// 다이아몬드 클럽 (docs/31, docs/34): 카드 목록, 내 구단(보유 카드·편성), 편성 검사, 팀 점수.
// 시즌 모드와 완전히 따로 돈다 (docs/31 §9).

#include "kbu/base/result.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kbu::cards {

enum class Tier : std::uint8_t
{
    Base,
    Normal,
    Special,
    Rare,
    Epic,
    Legendary,
};

struct Card
{
    std::string id;     // kbo:card:live27:p62404
    std::string series; // live27
    std::string nameKo;
    std::string teamId;    // 그 시즌 구단
    std::string orgTeamId; // 지금 구단
    std::string primaryPosition; // P, C, 1B …
    std::vector<std::pair<std::string, int>> positions; // 수비할 수 있는 자리와 숙련도
    int ovr = 0;
    Tier tier = Tier::Base;
    bool pitcher = false;
    int stamina = 0; // 투수 체력 (선발·불펜 나누기)
    bool sellable = true;    // 시장·즉시 처분 가능 (보상 카드는 false)
    std::string acquireType; // shop, chase, xpPath, program, collection, exchange (라이브는 비어 있음)
    std::string acquirePack; // chase 카드의 팩 (chase1)
    std::string collectionType; // 컬렉션 보상 카드: team, dream, nanum, all (아니면 비움)
    std::string collectionTeam; // team 일 때 그 구단 (org)

    // 경기에 나갈 때 쓰는 능력치 (cards.json 그대로, 경기 선수로 바꾸는 곳: club_game.hpp)
    std::string throws = "R"; // R, L
    std::string bats = "R";   // R, L, S
    std::string birthDate;    // YYYY-MM-DD (없으면 비움)
    std::vector<std::pair<std::string, int>> batting;  // CON_L … LED
    std::vector<std::pair<std::string, int>> pitching; // STF … VS_R (야수는 비어 있음)
    double fastballKmh = 0.0;
    std::vector<std::pair<std::string, int>> arsenal; // 구종 키와 숙련도

    bool CanPlay(std::string_view pos) const;
};

class Catalog
{
public:
    // packDir/cards/series.json 과 그 안의 시리즈 파일을 읽는다
    static Result<Catalog> Load(const std::filesystem::path& packDir);

    const std::vector<Card>& Cards() const { return cards; }
    const Card* Find(std::string_view id) const;

private:
    std::vector<Card> cards;
    std::map<std::string, std::size_t, std::less<>> index;
};

// 시작 코인 (초기안, docs/31 §8): 상점에서 일반 팩 몇 개를 바로 사 볼 수 있을 만큼
inline constexpr std::int64_t kStartCoins = 5000;

// 선발 투수로 쓸 수 있는 체력 (실제 2026 선발들은 47~63)
inline constexpr int kStarterStamina = 45;

// 27명: 타자 선발 9(지명 포함) · 후보 5, 투수 선발 5 · 불펜 8 (docs/31 §6)
inline constexpr std::array<const char*, 9> kFieldSpots = {"C", "1B", "2B", "3B", "SS", "LF", "CF", "RF", "DH"};

struct Lineup
{
    std::array<std::string, 9> order;  // 타순 1~9번의 카드 id
    std::array<std::string, 9> spot;   // 타순 각자의 수비 자리 (kFieldSpots 의 값)
    std::array<std::string, 5> bench;
    std::array<std::string, 5> rotation;
    std::array<std::string, 8> bullpen;
};

// 시장에 걸어 둔 주문 (club_market.hpp). 사려는 주문은 코인을, 팔려는 주문은 카드를 미리 맡겨 둔다
struct MarketOrder
{
    std::string card;
    bool buy = true;
    std::int64_t price = 0;
    int day = 0; // 건 날 (시장 날짜)
};

// 체결된 거래 (최근 것만 남긴다)
struct MarketDeal
{
    std::string card;
    bool buy = true;
    std::int64_t price = 0; // 사면 낸 값, 팔면 수수료 뺀 받은 값
    int day = 0;
};

struct Club
{
    std::string name;
    std::uint32_t color = 0x18212B; // 유니폼 색
    std::string stadium;            // 홈 구장 (팩의 구장 id)
    std::string startTeam;          // 시작 때 고른 구단 (kbo:team_kia)
    std::uint64_t seed = 0;
    std::int64_t coins = 0;
    std::int64_t xp = 0;
    int exchangePoints = 0;
    std::int64_t opened = 0; // 지금까지 연 팩 수 (팩 결과 시드)
    std::map<std::string, int, std::less<>> owned; // 카드 id → 장수
    std::map<std::string, int, std::less<>> packs; // 아직 안 연 팩 (normal → 10)
    Lineup lineup;
    std::map<std::string, int, std::less<>> cleared; // 도전 길: 구단(org) → 이긴 가장 높은 단계
    int games = 0;      // 친 경기 수
    int wins = 0;
    int rotationSlot = 0; // 다음 경기 선발 순번
    // 프로그램·컬렉션 (club_reward.hpp): pts:<길> 점수, m:<길>:<미션> 해낸 횟수, got:<보상> 받음, win:* 경기 누적
    std::map<std::string, int, std::less<>> progress;
    // 시장 (club_market.hpp): 시장 날짜는 경기를 마칠 때마다 하루씩 간다
    int marketDay = 0;
    std::vector<MarketOrder> orders;
    std::vector<MarketDeal> deals;
};

// 시작 팀: 고른 구단의 라이브 카드 중 스페셜 5장 + 베이스·노말 22장을 무작위로 (2026-12-20 사용자 결정), 시작 팩 일반 팩 10개.
// 같은 시드면 같은 팀. 포지션마다 수비할 사람이 있게 고른다.
Result<Club> StartClub(const Catalog& catalog, std::string_view orgTeamId, std::string name, std::uint32_t color, std::string stadium,
                       std::uint64_t seed);

// 가진 카드로 가장 좋은 27명을 자동으로 편성한다
Lineup AutoLineup(const Catalog& catalog, const Club& club);

// 편성의 문제를 한국어로 돌려준다. 비어 있으면 경기에 나갈 수 있다
std::vector<std::string> CheckLineup(const Catalog& catalog, const Club& club);

// 선발 타자 9명 · 선발 투수 5명 · 불펜 상위 4명의 OVR 평균 (docs/31 §6)
double TeamScore(const Catalog& catalog, const Lineup& lineup);

Status SaveClub(const std::filesystem::path& file, const Club& club);
Result<Club> LoadClub(const std::filesystem::path& file);

} // namespace kbu::cards
