#pragma once

#include "kbu/data/pack.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/match/interactive.hpp"
#include "kbu/rules/ruleset.hpp"
#include "kbu/stats/stats.hpp"
#include "kbu/universe/universe.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

struct ImFont;
struct ImDrawList;
struct ImVec2;

// 2D 클라이언트 화면 (18 §5): 경기 설정 → 경기(관전·직접 투구·타격·작전·주루) → 박스스코어
namespace kbu::play {

struct AppOptions
{
    std::string packDir;
    std::string scenario; // 자동 확인용: setup | watch | pitch | swing | tactics | title | franchise | roster | lineup | live
    bool warp = false;
    ImFont* bigFont = nullptr;
};

enum class Screen
{
    Title,     // 첫 화면: 새 구단 운영 / 불러오기 / 친선 경기
    Setup,     // 친선 경기 설정
    Game,      // 경기 (친선 또는 구단 운영 중 우리 경기)
    NewFranchise,
    Franchise, // 구단 운영 (18 M3)
};

enum class FranchiseTab
{
    Home,
    Roster,
    Lineup,
    Schedule,
    Standings,
    Records,
    Player,
    Transactions,
};

enum class Speed
{
    PerPitch, // 투구별
    PerPa,    // 타석별
    Instant,  // 즉시
};

// 투구 미터 진행 단계
enum class MeterPhase
{
    Idle,
    Start,    // 3단계: 시작 눌림 대기 중 막대 상승
    Power,
    Accuracy,
    Done,
};

// 타격 진행 단계
enum class SwingPhase
{
    Ready,  // 준비 (스윙 유형·번트 선택)
    Windup, // 투구 동작
    Flight, // 공이 날아오는 중
    Done,
};

// 조작 방식 비교 기록 (18 M4, 완료 조건 5): 방식별 입력 품질과 결과. input_log.csv 에 쌓아 다음 실행에도 이어 본다.
struct InputStats
{
    int pitches = 0;
    double qualitySum = 0.0;
    int balls = 0;
    int strikes = 0; // 스트라이크·파울·인플레이 (볼·몸에 맞는 공 제외)
    int swings = 0;
    double absTimingSum = 0.0;
    int whiffs = 0;
    int contacts = 0;
    double evSum = 0.0;
    int evN = 0;
};

class PlayApp
{
public:
    explicit PlayApp(const AppOptions& options);
    ~PlayApp();
    bool Frame(); // false = 종료
    bool ReadyForShot() const { return shotReady; }

private:
    using Clock = std::chrono::steady_clock;
    double Now() const;

    bool LoadWorld();
    void TitleScreen();
    void SetupScreen();
    void ResetDisplay();

    // 구단 운영 (franchise.cpp)
    class LiveBridge;
    void NewFranchiseScreen();
    void FranchiseScreen();
    bool CreateFranchise(TeamId team, std::uint64_t worldSeed);
    bool OpenFranchise(const std::string& file);
    bool SaveFranchise();
    void StartAdvance(int mode); // 0 하루, 1 다음 우리 경기, 2 일주일, 3 정규시즌 끝, 4 다음 시즌 개막
    void StopAdvanceThread();
    void PollLive();             // 진행 스레드가 우리 경기를 시작했는지
    void FinishLiveGame();       // 경기 화면 → 구단 화면 (진행 계속)
    void FrHeader();
    void FrHome();
    void FrRoster();
    void FrLineup();
    void FrSchedule();
    void FrStandings();
    void FrRecords();
    void FrPlayer();
    void FrTransactions();
    void FrRefreshLineupEditor();
    std::string FrTeamName(TeamId t) const;
    std::string FrResult(const Result<std::string>& r);
    const stats::SeasonReport& FrReport(); // 올해 1군 기록 (경기 수가 바뀔 때만 다시 계산)
    void FranchiseScenarioStart();
    void StartGame();
    void GameScreen();
    void PumpGame();
    void AdvanceDisplay();
    double EventCost(const match::GameEvent& e) const;
    void OnDisplayed(const match::GameEvent& e);
    void RebuildDerived();

    // 화면 조각
    void Scoreboard();
    void ZoneView(ImVec2 size);
    void FieldView(ImVec2 size);
    void LogView(ImVec2 size);
    void ControlPanel();
    void TacticsPanel();
    void PitchControls(const match::DecisionRequest& r);
    void SwingControls(const match::DecisionRequest& r);
    void PitchingControls(const match::DecisionRequest& r);
    void SubControls(const match::DecisionRequest& r);
    void FlagControls(const match::DecisionRequest& r);
    void EndOfGame();
    void ScenarioTick();
    void InputStatsPanel();
    void ControlKindRadios(bool compact); // 투구·타격 방식 고르기 (설정 화면·경기 중 공통)
    void RecordInputResult(const match::GameEvent& e);
    void LoadInputLog();
    void AppendInputLog(const std::string& line);

    // 공통
    std::string PlayerName(PlayerId id) const;
    std::string PlayerLine(PlayerId id) const; // 이름 + 포지션·핵심 능력
    std::string TeamName(int side) const;
    bool UserSide(int side) const;
    void ApplyControl();
    const data::LoadedPack& Pk() const { return *packPtr; }
    bool CaughtUp() const { return shown >= events.size(); }

    AppOptions opt;
    bool loaded = false;
    std::string loadError;
    std::string packDir;
    data::LoadedPack ownPack;
    const data::LoadedPack* packPtr = &ownPack; // 구단 운영 중 우리 경기는 유니버스 팩
    rules::RuleSet ruleSet;
    match::ModelParams params;
    std::unique_ptr<match::StatisticalModel> model;
    std::unique_ptr<match::InteractiveGame> game;
    Clock::time_point t0;
    Screen screen = Screen::Title;
    bool quit = false;
    bool shotReady = false;

    // 설정
    std::vector<TeamId> teams;
    int awayIdx = 0;
    int homeIdx = 1;
    int mySide = 1; // 0 원정, 1 홈, 2 양 팀, 3 관전
    bool ctlPitch = true;
    bool ctlBat = true;
    bool ctlTactics = true;
    bool ctlRunning = true;
    bool clutchOnly = false;
    // 조작 방식 (사용자가 설정에서 고른다). 번호는 input_log.csv 의 방식 번호와 같다.
    int pitchKind = 0;  // 0 미터 2단계, 1 미터 3단계, 2 핀포인트, 3 클래식(마우스 위치 + 구종 키)
    int batKind = 0;    // 0 타이밍만(스페이스), 1 커서 타격(마우스 + A 파워·S 일반·D 컨택), 2 존 타격(왼쪽·가운데·오른쪽)
    int zoneGuess = 1;  // 존 타격: 0 왼쪽, 1 가운데, 2 오른쪽 (포수 시점 화면 기준)
    int slowIdx = 0;    // 공 속도: 0 = 실제, 1 = 1.5배 느리게, 2 = 2배 느리게
    Speed speed = Speed::PerPitch;
    unsigned long long seed = 0;

    // 경기 표시
    match::GameSetup setup;
    std::vector<match::GameEvent> events;
    std::size_t shown = 0;
    double nextShowAt = 0.0;
    bool paused = false;
    match::BoxScore box;
    std::string logText;
    bool derivedDirty = true;
    match::EventSnapshot snap;
    std::optional<match::GameState> lastState; // 마지막 요청의 엔진 상태 (작전 패널용)
    struct PitchMark
    {
        double x, z;
        int call;
        int n;
    };
    std::vector<PitchMark> paPitches;
    std::optional<match::PitchThrownData> flightPitch; // 화면에서 날아가는 공
    double flightStart = 0.0;
    double flightDur = 0.0;
    std::optional<match::BattedBallData> lastBall;
    std::string lastResult;
    double lastZoneTop = 100.0;
    double lastZoneBottom = 50.0;
    std::optional<match::DecisionRequest> req;
    std::uint32_t uiSeq = 0; // 화면 상태를 초기화한 요청 번호
    bool finished = false;
    std::string summaryText;

    // 투구 입력 상태
    int pickArsenal = 0;
    double targetX = 0.0;
    double targetZ = 0.0;
    bool fullEffort = false;
    MeterPhase meter = MeterPhase::Idle;
    double meterT0 = 0.0;
    double meterPower = 0.0;
    double meterAcc = 0.0;
    double meterQuality = 0.0;

    // 타격 입력 상태
    SwingPhase swing = SwingPhase::Ready;
    int swingType = 0; // 0 일반, 1 컨택, 2 파워
    double releaseAt = 0.0;
    double arriveAt = 0.0;
    double lastTimingMs = 0.0;
    bool lastSwung = false;

    // 스트라이크존 화면 좌표 (타격 커서 계산)
    float zoneOx = 0, zoneOy = 0, zoneW = 1, zoneH = 1;

    // 작전 패널 상태
    int pickPitcher = 0;
    int pickBench = 0;
    int pickRunBase = 1;
    int pickReq = 0;

    // 조작 방식 비교 기록
    std::array<InputStats, 4> pitchStats{}; // pitchKind 번호
    std::array<InputStats, 3> batStats{};   // batKind 번호
    int pendingUserPitch = -1;              // 결과를 기다리는 사람 투구의 미터 방식
    int pendingUserSwing = -1;              // 결과를 기다리는 사람 스윙의 타격 방식
    double pendingQuality = 0.0;
    double pendingTiming = 0.0;

    // ---- 구단 운영 (18 M3) ----
    std::unique_ptr<universe::Universe> uni;
    TeamId myTeam;
    std::string savePath = "saves/my_team.kbu";
    char savePathBuf[260] = "saves/my_team.kbu";
    std::uint64_t worldSeed = 2026;
    int newTeamIdx = 0;
    FranchiseTab tab = FranchiseTab::Home;
    bool liveGame = false;            // 지금 경기 화면이 구단 운영 중 우리 경기
    std::atomic<int> liveMode{0};     // 우리 경기: 0 직접, 1 관전, 2 자동
    std::unique_ptr<LiveBridge> bridge;
    std::thread advThread;
    std::atomic<bool> advancing{false};
    std::atomic<bool> advCancel{false};
    std::atomic<bool> liveReady{false}; // 진행 스레드가 경기 객체를 준비함
    std::mutex liveMutex;
    std::condition_variable liveCv;
    bool liveAck = false;               // 화면이 경기를 다 보여 줌 (진행 계속)
    std::string advStatus;              // 진행 결과·오류 (UI 스레드에서만 읽기, 진행 끝난 뒤)
    std::string frMessage;              // 마지막 명령 결과
    std::vector<std::string> frNotices;
    PlayerId frPlayer;                  // 선수 상세
    int frRosterFilter = 0;             // 0 1군, 1 퓨처스, 2 전체
    int frTxnFilter = 0;                // 0 우리 구단, 1 전체
    int frRecordsWhat = 0;              // 0 우리 타자, 1 우리 투수, 2 리그 순위
    // 라인업 편집 (9 자리) · 로테이션 편집 (5 자리)
    bool edLineupAi = true;
    std::array<PlayerId, 9> edOrder{};
    std::array<int, 9> edPos{};         // domain::Position 값
    std::array<PlayerId, 5> edRot{};
    bool edRotAi = true;
    bool edDirty = true;
    std::optional<stats::SeasonReport> repCache;
    std::size_t repGames = 0;
    int repYear = 0;
};

} // namespace kbu::play
