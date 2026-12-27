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
    std::string pitcherRole;     // 투수 역할 SP 선발 / RP 중계 / CP 마무리 (야수는 빈 값)
    std::vector<std::pair<std::string, int>> positions; // 수비할 수 있는 자리와 숙련도
    int ovr = 0;
    Tier tier = Tier::Base;
    bool pitcher = false;
    int stamina = 0; // 투수 체력 (선발·불펜 나누기)
    bool sellable = true;    // 시장·즉시 처분 가능 (보상 카드는 false)
    std::string acquireType; // pack(레전드 시리즈), shop, chase, xpPath, program, collection, exchange (라이브는 비어 있음)
    std::string acquirePack; // chase 카드의 팩 (chase1)
    std::string collectionType; // 컬렉션 보상 카드: team, dream, nanum, all (아니면 비움)
    std::string collectionTeam; // team 일 때 그 구단 (org)

    // 경기에 나갈 때 쓰는 능력치 (cards.json 그대로, 경기 선수로 바꾸는 곳: club_game.hpp)
    std::string throws = "R"; // R, L
    std::string bats = "R";   // R, L, S
    std::string birthDate;    // YYYY-MM-DD (없으면 비움)
    int uniform = 0;          // 등번호 (cards/uniform_numbers.json, 과거 선수는 그 시즌 번호). 0 = 없음, 표시는 domain::UniformText
    std::vector<std::pair<std::string, int>> batting;  // CON_L … LED
    std::vector<std::pair<std::string, int>> pitching; // STF … VS_R (야수는 비어 있음)
    double fastballKmh = 0.0;
    std::vector<std::pair<std::string, int>> arsenal; // 구종 키와 숙련도

    bool CanPlay(std::string_view pos) const;
    bool Starts() const { return pitcher && pitcherRole == "SP"; }    // 선발 투수
    bool Relieves() const { return pitcher && pitcherRole != "SP"; } // 불펜 투수 (RP·CP 를 가리지 않는다)
    // 화면에 쓰는 자리: 투수는 SP·RP·CP, 야수는 주 포지션
    const std::string& Spot() const { return pitcher && !pitcherRole.empty() ? pitcherRole : primaryPosition; }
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

// SP 카드가 모자랄 때 선발로 돌릴 수 있는 체력 (실제 2026 선발들은 47~63)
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

// 리그 (club_league.hpp, docs/34 §4.11): 나와 AI 9팀, 9·18경기 정규시즌 + 상위 4팀 포스트시즌.
// 팀 0 은 늘 나 (편성은 Club::lineup 을 쓴다)
struct LeagueTeam
{
    std::string org;    // 상대가 먼저 쓰는 구단 카드 (kbo:team_kia). 나는 시작 구단
    std::string nameKo; // KIA 카드 팀 (나는 클럽 이름)
    Lineup lineup;      // AI 편성 (나는 비어 있음)
    double score = 0.0;
    int wins = 0;
    int losses = 0;
    int ties = 0;
    int runsFor = 0;
    int runsAgainst = 0;
    int rotationSlot = 0;
    std::map<std::string, int, std::less<>> rest; // 불펜 투수 카드 → 쉬어야 할 남은 경기 (경기 사이 체력)
};

struct LeagueGame
{
    int round = 0;
    int away = 0;
    int home = 0;
    bool played = false;
    int awayRuns = 0;
    int homeRuns = 0;
};

// 포스트시즌 시리즈: 준결승 3판 2선승, 결승 5판 3선승. high 가 정규시즌 순위가 높은 팀
struct LeagueSeries
{
    int high = 0;
    int low = 0;
    int need = 2;
    int bonus = 0;  // 순위가 높은 팀이 안고 시작하는 승 (와일드카드 4위 1승). highWins 에 이미 들어 있다
    int highWins = 0;
    int lowWins = 0;
    int played = 0; // 무승부 포함 친 경기 수
    bool Done() const { return highWins >= need || lowWins >= need; }
    int Winner() const { return highWins >= need ? high : low; }
    int Loser() const { return highWins >= need ? low : high; }
};

struct League
{
    bool active = false;   // 진행 중
    bool finished = false; // 마지막 리그가 끝났고 결과를 볼 수 있음
    int length = 9;        // 팀당 정규시즌 경기 수 (9 = 다른 9팀과 한 번씩, 18 = 두 번씩. 예전 저장은 7 도 있음)
    int innings = 9;       // 3 또는 9
    std::uint64_t seed = 0;
    std::vector<LeagueTeam> teams;
    std::vector<LeagueGame> schedule;
    int round = 0; // 정규시즌에서 다음에 칠 라운드
    int phase = 0; // 0 정규시즌, 1 와일드카드, 2 준플레이오프, 3 플레이오프, 4 한국시리즈, 5 끝 (kLeagueDone)
    std::vector<int> standing; // 정규시즌 최종 순위 (팀 번호, 1위부터). 정규시즌이 끝나면 채운다
    std::vector<LeagueSeries> series; // 단계마다 하나: 와일드카드 · 준플레이오프 · 플레이오프 · 한국시리즈
    int place = 0; // 최종 순위 (1 우승, 2 준우승, 3 PO 탈락, 4 준PO 탈락, 5 와일드카드 탈락, 6~ 정규시즌 순위)
};

// 쇼다운 (club_showdown.hpp, docs/31 §7): 한 판 동안만 쓰는 드래프트 타선과 진행. 뽑은 카드는 내 것이 되지 않는다
struct ShowdownRun
{
    bool active = false;
    std::string id;         // starter
    std::uint64_t seed = 0;
    std::array<std::string, 9> spot; // kFieldSpots 자리마다 카드
    std::array<bool, 9> drafted{};   // 드래프트로 뽑은 자리 (아니면 처음 채운 기본 선수)
    int picks = 0;  // 남은 드래프트
    int draws = 0;  // 지금까지 보인 후보 묶음 수 (후보 시드)
    int stage = 0;  // 다음에 칠 관문 (0부터, 마지막이 보스)
    int won = 0;    // 이긴 관문 (비트)
    bool choosing = false; // 관문을 이겨 보상을 고르는 중
    int bonus = 0;  // 보스전에서 안고 시작하는 점수
    std::vector<std::pair<std::string, int>> perks; // 혜택: 능력치 키 앞부분과 더할 값
};

// 컨퀘스트 (club_conquest.hpp, docs/35)
enum class ConquestPhase : std::uint8_t
{
    Attack,
    Reinforce,
    Move,
};

// 본거지 공격 중: 경기를 마치면 FinishConquestBattle
struct ConquestBattle
{
    int from = -1;
    int to = -1;
    int send = 0;
};

struct Conquest
{
    bool active = false;
    int turn = 1;
    ConquestPhase phase = ConquestPhase::Attack;
    int me = 0;      // 내 구단 (ConquestOrgs 번호)
    int toPlace = 0; // 보충 단계에서 아직 놓지 않은 팬
    std::uint64_t seed = 0;
    std::vector<int> owner; // 칸 → 구단 번호, -1 주인 없음
    std::vector<int> fans;
    ConquestBattle battle;  // to < 0 이면 없음
    int maps = 0;           // 시작한 지도 수 (다음 지도 시드)
};

struct Club
{
    std::string name;
    std::string abbr; // 약자: 점수판·전광판의 짧은 이름 (TeamAbbr 규칙, 비면 팀 이름에서 만든다)
    std::uint32_t color = 0x18212B; // 유니폼 색
    std::string stadium;            // 홈 구장 (팩의 구장 id)
    std::string startTeam;          // 시작 때 고른 구단 (kbo:team_kia)
    std::uint64_t seed = 0;
    std::int64_t coins = 0;
    std::int64_t xp = 0;
    int difficulty = 2; // 직접 플레이 난이도: 0 루키, 1 베테랑, 2 올스타, 3 명예의 전당, 4 레전드 (club_game.hpp)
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
    League league;
    int leagues = 0; // 시작한 리그 수 (리그 시드)
    ShowdownRun showdown;
    int showdowns = 0; // 시작한 쇼다운 판 수 (판 시드)
    Conquest conquest;
};

// 보상으로 받은 카드는 No Sell: 시장·즉시 처분·교환소에 내놓을 수 없다 (2026-12-26 사용자 결정).
// 팩이나 시장에서도 얻는 카드일 수 있어 받은 장수를 따로 센다 (progress "nosell:<카드>")
void GrantCard(Club& club, const std::string& cardId);
int NoSellCount(const Club& club, std::string_view cardId);
int SellableCount(const Club& club, std::string_view cardId); // 가진 장수에서 No Sell 을 뺀 수

// 시작 팀: 고른 구단의 라이브 카드 중 스페셜 5장 + 베이스·노말 22장을 무작위로 (2026-12-20 사용자 결정), 시작 팩 일반 팩 10개.
// 같은 시드면 같은 팀. 포지션마다 수비할 사람이 있게 고른다.
Result<Club> StartClub(const Catalog& catalog, std::string_view orgTeamId, std::string name, std::uint32_t color, std::string stadium,
                       std::uint64_t seed);

// 팀 약자 규칙: 영문 최대 3글자(대문자로) 또는 한글 최대 2글자. 첫 글자의 종류를 따르고 나머지 글자는 뺀다. 쓸 글자가 없으면 빈 글
std::string TeamAbbr(std::string_view text);
// 정한 약자. 없으면(약자가 생기기 전 저장) 팀 이름의 앞 글자로 만든다
std::string AbbrOf(const Club& club);

// 가진 카드로 가장 좋은 27명을 자동으로 편성한다
Lineup AutoLineup(const Catalog& catalog, const Club& club);

// 편성의 문제를 한국어로 돌려준다. 비어 있으면 경기에 나갈 수 있다
std::vector<std::string> CheckLineup(const Catalog& catalog, const Club& club);

// 선발 타자 9명 · 선발 투수 5명 · 불펜 상위 4명의 OVR 평균 (docs/31 §6)
double TeamScore(const Catalog& catalog, const Lineup& lineup);

Status SaveClub(const std::filesystem::path& file, const Club& club);
Result<Club> LoadClub(const std::filesystem::path& file);

} // namespace kbu::cards
