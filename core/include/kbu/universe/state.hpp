#pragma once

#include "kbu/calendar/date.hpp"
#include "kbu/league/postseason.hpp"
#include "kbu/league/schedule.hpp"
#include "kbu/league/standings.hpp"
#include "kbu/match/engine.hpp"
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
    std::uint64_t seasonHash = 0; // 이 리그 이번 시즌 경기 해시 결합
    // 기록 캐시 (저장하지 않고 이벤트에서 다시 만든다)
    stats::SeasonStatBook regularBook;
    stats::SeasonStatBook postseasonBook;
};

// 끝난 시즌 보관 (순위·우승·시즌 기록 원본)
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
};

} // namespace kbu::universe
