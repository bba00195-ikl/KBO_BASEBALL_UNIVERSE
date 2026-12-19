#pragma once

#include "kbu/calendar/date.hpp"
#include "kbu/league/postseason.hpp"
#include "kbu/league/schedule.hpp"
#include "kbu/league/standings.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/rules/ruleset.hpp"
#include "kbu/stats/stats.hpp"
#include "kbu/universe/people.hpp"

#include <map>
#include <string>
#include <vector>

// 유니버스 상태 (데이터만). 진행 로직은 Universe, 규정 검증은 roster.hpp (15 §5.1).
namespace kbu::universe {

enum class Phase : std::uint8_t
{
    Preseason,  // 1/1 ~ 개막 전날
    Regular,    // 정규시즌 (잔여 일정 포함)
    Tiebreak,   // 순위결정전
    Postseason, // 포스트시즌
    Offseason,  // 포스트시즌 종료 ~ 12/31
};
std::string_view PhaseName(Phase p);
std::optional<Phase> ParsePhase(std::string_view key);

struct GameRecord
{
    GameId id;
    int league = 0;
    int year = 0;
    calendar::Date date;
    TeamId away;
    TeamId home;
    league::GameType type = league::GameType::Regular;
    std::string roundId;
    int seriesGame = 0;
    int doubleheader = 0;
    int awayRuns = 0;
    int homeRuns = 0;
    bool tie = false;
    int innings = 0;
    int attendance = 0; // 관중 (5단계 M3)
    int totalPitches = 0;
    double durationMin = 0.0;
    std::vector<match::PitcherUsage> usage;
    std::uint64_t eventHash = 0;
    std::string eventBlob; // zstd 압축 바이너리 이벤트 (S3). 지난 시즌 퓨처스 경기는 비울 수 있다 (15 §5.3)
};

// 서스펜디드 경기 (05 §5): 중단 시점 출전 명단·시드를 그대로 보관했다가 재개일에 같은 경기를 처음부터 재현해
// 중단된 타석부터 이어서 치른다 (결정론이므로 앞부분은 똑같이 나온다).
struct SuspendedGame
{
    std::size_t index = 0; // schedule 색인
    calendar::Date suspendedOn;
    calendar::Date resumeDate;
    std::string rulesetId; // 중단 당시 적용 RuleSet (더블헤더 계층 포함)
    match::GameSetup setup;
    int atPa = 0;
};

// 리그 하나의 한 시즌 진행 상태
struct LeagueSeason
{
    int league = 0;
    int year = 0;
    std::string rulesetId;
    std::string postseasonRulesetId;
    Phase phase = Phase::Preseason;
    std::vector<league::ScheduledGame> schedule; // 정규시즌 + 순위결정전 + 포스트시즌 (편성된 것)
    calendar::Date regularEnd;                   // 원래 일정의 마지막 날
    std::vector<league::TiebreakResult> tiebreaks;
    std::vector<TeamId> seeds; // 정규시즌 최종 순위 (순위결정전 반영)
    std::vector<league::SeriesState> series;
    TeamId champion;
    int rainouts = 0;
    int doubleheaders = 0;
    int calledGames = 0; // 강우 콜드
    int noGames = 0;     // 노게임 (재편성)
    std::vector<SuspendedGame> suspended; // 재개 대기 서스펜디드 경기
    std::vector<TeamId> teams;                  // 이 시즌 소속 팀 (5단계 M4)
    std::vector<std::vector<TeamId>> divisions; // 이 시즌 지구
    std::uint64_t seasonHash = 0; // 이 리그 이번 시즌 경기 해시 결합
    // 기록 캐시 (저장하지 않고 이벤트에서 다시 만든다)
    stats::SeasonStatBook regularBook;
    stats::SeasonStatBook postseasonBook;
};

// 끝난 시즌 보관 (순위·우승·시즌 기록 원본)
// 시상 (5단계 M4, 15 §12.3)
enum class AwardType : std::uint8_t
{
    Mvp,
    Rookie,
    GoldenGlove,
    Defense,    // 수비상
    Title,      // 개인 타이틀 (key = 기록 부문)
    KsMvp,      // 한국시리즈 MVP
    AllStarMvp,
    HrDerby,
    Count,
};

struct AwardRecord
{
    int year = 0;
    int league = 0;
    AwardType type = AwardType::Mvp;
    std::string key; // 포지션 키 (골든글러브·수비상) 또는 기록 부문 (타이틀)
    PlayerId player;
    TeamId team;
    double value = 0.0; // 기록 값 또는 점수
    int votes = 0;      // 득표 (투표 시상)
};

// 리그 소속 (5단계 M4): 승강제·사용자 리그로 시즌마다 바뀔 수 있어 팩이 아니라 상태에 둔다.
struct LeagueMembership
{
    std::vector<TeamId> teams;
    std::vector<std::vector<TeamId>> divisions;
};

// 에디터 변경 기록 (15 §12.4). 팩에 있는 값(이름·구단·구장·규정)은 불러올 때 순서대로 다시 적용한다.
struct EditRecord
{
    calendar::Date date;
    std::string target; // player | team | stadium | rule | league
    std::uint32_t id = 0;
    std::string field;
    std::string before;
    std::string after;
};

struct UserFaOffer
{
    PlayerId player;
    int years = 1;
    Money annual = 0;
};

// 외국인 시장 제시 (docs/30 §7.2): 제시한 다음 날, 같은 선수를 원하는 다른 구단과 금액으로 경쟁해 결정
struct UserForeignOffer
{
    PlayerId player;
    int usd = 0;          // 만 달러
    calendar::Date date;  // 제시한 날
};

// 사용자 구단 (15 §12.4): 영역별 위임 (true = AI 가 처리)
struct UserControl
{
    TeamId team;
    bool aiRoster = true;   // 1군 등록·말소·부상자 명단
    bool aiContract = true; // 연봉 협상·FA·트레이드·외국인
    bool aiDraft = true;    // 신인·2차 드래프트
    bool aiGame = true;     // 경기 운영 (6단계 직접 지휘 전까지 항상 AI)
    std::vector<PlayerId> draftList;               // 지명 희망 순서 (없거나 소진되면 AI)
    std::vector<std::pair<PlayerId, Money>> offers; // 연봉 제시 (협상 시작 때 구단 제시액으로)
    std::vector<UserFaOffer> faOffers;              // FA 계약 제시 (시장에서 다른 구단 제시와 경쟁)
    std::vector<UserForeignOffer> foreignOffers;    // 외국인 시장 제시 (docs/30)
    // 경기 운영이 사용자일 때 (18 M3): 선발 로테이션(비면 AI)·라인업(lineupSet = false 면 AI)
    std::vector<PlayerId> rotation;
    bool lineupSet = false;
    std::array<PlayerId, 9> lineupOrder{};
    std::array<domain::Position, 9> lineupPositions{};
};

// 사용자 결정 대기 (15 §12.4): 기한 안에 응답이 없으면 위임 규칙(AI 기본값) 적용
struct PendingDecision
{
    std::uint32_t id = 0;
    calendar::Date created;
    calendar::Date deadline;
    TeamId team;
    PlayerId player;
    std::string kind; // trade_offer | enlist | ...
    std::string text;
    int value = 0;           // 종류별 값 (트레이드 번호 등)
    std::vector<PlayerId> give; // 트레이드 제안: 사용자 구단이 내줄 선수
    std::vector<PlayerId> get;  // 받을 선수
    TeamId other;
    int answer = -1;         // -1 대기, 0 거절, 1 수락
};

// 국제대회 결과 (5단계 M4)
struct TournamentResult
{
    int year = 0;
    std::string id;
    int wins = 0;
    int losses = 0;
    int medal = 0; // 1 금, 2 은, 3 동, 0 없음
    std::vector<PlayerId> roster;
};

// 올스타전 결과
struct AllStarResult
{
    int year = 0;
    int runs[2] = {0, 0}; // 그룹 0, 1
    std::vector<PlayerId> rosters[2];
};

struct SeasonArchive
{
    int year = 0;
    int league = 0;
    std::vector<league::StandingRow> standings;
    std::vector<league::SeriesState> series;
    TeamId champion;
    stats::SeasonStatBook regular;
    stats::SeasonStatBook postseason;
    std::uint64_t hash = 0; // 그 시즌 경기 해시 결합
};

struct UniverseState
{
    std::uint64_t seed = 0;
    calendar::Date date; // 다음에 처리할 날짜
    Phase phase = Phase::Preseason; // 1군(리그 0) 단계 — 표시·진행 명령용
    int year = 0;                   // 진행 중(또는 직전) 시즌 연도
    std::uint32_t nextGameId = 0;
    std::uint64_t hash = 0;        // 모든 경기 이벤트 해시를 순서대로 결합 (결정론 검증)
    std::uint64_t seasonHash = 0;  // 이번 시즌 경기만 (모든 리그)
    std::vector<LeagueSeason> seasons; // 리그별 이번 시즌
    std::vector<GameRecord> games;     // 이번 시즌 경기 (지난 시즌은 저장소에만)
    std::map<std::uint32_t, int> teamGamesThisSeason;   // 로테이션 순번
    std::map<int, std::vector<TeamId>> prevSeasonOrder; // 리그별 전년도 최종 순위
    // 오버롤 변환표 (종합 가치 → OVR, 가치 오름차순). 유니버스 생성 시 한 번 만들어 고정한다 (15 §21)
    std::vector<std::pair<double, double>> ovrKnots;
    std::vector<SeasonArchive> archives;                // 메모리에 두는 지난 시즌 (불러오기 시 저장소에서)

    // ---- 선수 생애·로스터 (M2) ----
    std::vector<Person> people;             // pack.players 와 같은 인덱스
    std::vector<Staff> staff;
    std::vector<Transaction> txns;          // 이번 시즌 거래 (지난 시즌은 저장소에만)
    std::uint32_t nextTxnId = 0;
    std::uint32_t savedTxnId = 0;           // 이 ID 미만 거래는 저장소에 있음
    std::vector<InjuryRecord> injuryLog;    // 이번 시즌 부상 (지난 시즌은 저장소에만)
    std::size_t savedInjuries = 0;          // injuryLog 중 저장된 개수
    std::map<std::uint32_t, std::vector<int>> retiredNumbers; // 구단 → 영구결번
    std::uint32_t nextStaffId = 0;
    std::uint32_t generatedPlayers = 0;     // 생성 선수 일련번호 (sourceId)

    // ---- 경제와 거래 (M3) ----
    std::vector<TeamFinance> finance;       // 구단 ID 색인 (1군 구단만 사용)
    std::vector<PickTrade> pickTrades;      // 지명권 양도
    std::uint32_t nextTradeId = 1;
    // 5단계 M4 (형식 6)
    std::vector<AwardRecord> awards;
    std::vector<TournamentResult> tournaments;
    std::vector<AllStarResult> allStars;
    std::vector<LeagueMembership> membership; // 팩 리그 순서
    std::vector<EditRecord> edits;
    std::vector<rules::RuleOverride> ruleOverrides; // 에디터 규정 오버라이드 (모든 RuleSet 에 적용)
    std::vector<UserControl> users;
    std::vector<PendingDecision> decisions;
    std::uint32_t nextDecisionId = 1;
};

} // namespace kbu::universe
