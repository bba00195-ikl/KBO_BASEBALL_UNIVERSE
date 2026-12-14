#pragma once

#include "kbu/base/result.hpp"
#include "kbu/calendar/date.hpp"
#include "kbu/data/pack.hpp"
#include "kbu/league/postseason.hpp"
#include "kbu/league/schedule.hpp"
#include "kbu/league/standings.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/match/model_params.hpp"
#include "kbu/match/play_model.hpp"
#include "kbu/rules/ruleset.hpp"
#include "kbu/stats/stats.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

// 유니버스: 메모리의 세계 상태가 권위 원본이고 SQLite 는 저장소다 (15 §3 S1, §5, §6).
// 모든 무작위 결정은 (유니버스 시드, 용도, 날짜, 대상)에서 유도한 난수로 한다 (S4) —
// 저장 → 불러오기 → 이어서 진행한 결과가 끊지 않고 진행한 결과와 같다.
namespace kbu::universe {

enum class Phase : std::uint8_t
{
    Preseason,  // 1/1 ~ 개막 전날
    Regular,    // 정규시즌 (잔여 일정 포함)
    Tiebreak,   // 순위결정전
    Postseason, // 포스트시즌
    Offseason,  // 한국시리즈 종료 ~ 12/31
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
    std::string eventBlob; // zstd 압축 바이너리 이벤트 (S3)
};

struct PitcherOuting
{
    calendar::Date date;
    int pitches = 0;
};

// 리그 하나의 한 시즌 진행 상태
struct LeagueSeason
{
    int league = 0;
    int year = 0;
    std::string rulesetId;
    std::string postseasonRulesetId;
    std::vector<league::ScheduledGame> schedule; // 정규시즌 + 순위결정전 + 포스트시즌 (편성된 것)
    calendar::Date regularEnd;                   // 원래 일정의 마지막 날
    std::vector<league::TiebreakResult> tiebreaks;
    std::vector<TeamId> seeds; // 정규시즌 최종 순위 (순위결정전 반영)
    std::vector<league::SeriesState> series;
    TeamId champion;
    int rainouts = 0;
    int doubleheaders = 0;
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
    Phase phase = Phase::Preseason;
    int year = 0;        // 진행 중(또는 직전) 시즌 연도
    std::uint32_t nextGameId = 0;
    std::uint64_t hash = 0;        // 모든 경기 이벤트 해시를 순서대로 결합 (결정론 검증)
    std::uint64_t seasonHash = 0;  // 이번 시즌 경기만
    std::vector<LeagueSeason> seasons; // 리그별 이번 시즌
    std::vector<GameRecord> games;     // 이번 시즌 경기 (지난 시즌은 저장소에만)
    std::map<std::uint32_t, std::vector<PitcherOuting>> pitcherLog; // 최근 등판 (7일)
    std::map<std::uint32_t, int> teamGamesThisSeason;               // 로테이션 순번
    std::map<int, std::vector<TeamId>> prevSeasonOrder;             // 리그별 전년도 최종 순위
    std::vector<SeasonArchive> archives;                            // 메모리에 두는 지난 시즌 (불러오기 시 저장소에서)
    stats::SeasonStatBook regularBook;    // 이번 시즌 정규시즌 기록 (리그 0 기준; 다중 리그는 M4)
    stats::SeasonStatBook postseasonBook; // 이번 시즌 포스트시즌 기록
    std::uint32_t savedGameId = 0; // 이 ID 미만 경기는 저장소에 이미 있음
};

struct AdvanceOptions
{
    int threads = 0; // 0 = 하드웨어 스레드 수
};

class Universe
{
public:
    // 데이터 팩을 읽어 새 유니버스를 만든다. 날짜 = startYear 1월 1일, 첫 시즌 일정까지 생성.
    static Result<std::unique_ptr<Universe>> Create(const std::filesystem::path& packDir, std::uint64_t seed,
                                                    int startYear);
    // 저장소에서 읽은 상태로 만든다 (persist 모듈 사용)
    static Result<std::unique_ptr<Universe>> FromState(const std::filesystem::path& packDir, UniverseState state);

    Status AdvanceDay(const AdvanceOptions& opt = {});
    Status AdvanceDays(int days, const AdvanceOptions& opt = {});
    Status AdvanceTo(calendar::Date date, const AdvanceOptions& opt = {});
    Status AdvanceToPhase(Phase phase, const AdvanceOptions& opt = {});
    Status AdvanceSeasons(int seasons, const AdvanceOptions& opt = {}); // 시즌 n개가 끝날 때(한국시리즈 종료)까지

    // 조회
    const UniverseState& State() const { return state; }
    UniverseState& MutableState() { return state; }
    const data::LoadedPack& Pack() const { return pack; }
    const std::filesystem::path& PackDir() const { return packDir; }
    const stats::StatsParams& StatsParams() const { return statsParams; }
    std::vector<league::StandingRow> Standings(int league) const;
    // 이번 시즌 정규시즌 기록 리포트 (지난 시즌은 archive 의 book 으로 직접)
    stats::SeasonReport RegularReport() const;
    // 경기 이벤트 복원
    Result<std::vector<match::GameEvent>> GameEvents(const GameRecord& g) const;

    // 이번 시즌 경기들의 이벤트로 기록을 다시 만든다 (불러오기·무결성 검사)
    Status RebuildCurrentStats(stats::SeasonStatBook& regular, stats::SeasonStatBook& postseason) const;

    // 빠른 무결성 검사 (15 §13 중 M1 범위). 위반 목록.
    std::vector<std::string> CheckIntegrity(bool full) const;

    // 시즌 단계 전환 알림 (CLI 출력용). 마지막 AdvanceDay 에서 생긴 일.
    const std::vector<std::string>& Notices() const { return notices; }

private:
    Universe() = default;
    Status Init(const std::filesystem::path& dir);
    Status StartSeason(int year);
    Status PlayDay(const AdvanceOptions& opt);
    Status PlayGames(const std::vector<std::size_t>& scheduleIdx, LeagueSeason& ls, const AdvanceOptions& opt);
    void AfterRegularDay(LeagueSeason& ls);
    void StartPostseason(LeagueSeason& ls, calendar::Date firstDay);
    void SchedulePostseasonGame(LeagueSeason& ls, std::size_t round, calendar::Date date);
    void FinishSeason(LeagueSeason& ls);
    std::vector<PlayerId> Unavailable(TeamId team, calendar::Date date) const;
    const rules::RuleSet& RuleSetFor(const std::string& id);
    std::vector<league::GameOutcome> Outcomes(int league, league::GameType type) const;

    std::filesystem::path packDir;
    data::LoadedPack pack;
    match::ModelParams params;
    std::unique_ptr<match::StatisticalModel> model;
    stats::StatsParams statsParams;
    std::map<std::string, rules::RuleSet> ruleSets;
    UniverseState state;
    std::vector<std::string> notices;
};

} // namespace kbu::universe
