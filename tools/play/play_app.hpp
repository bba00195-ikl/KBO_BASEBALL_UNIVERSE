#pragma once

#include "kbu/data/pack.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/match/interactive.hpp"
#include "kbu/rules/ruleset.hpp"

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct ImFont;
struct ImDrawList;
struct ImVec2;

// 2D 클라이언트 화면 (18 §5): 경기 설정 → 경기(관전·직접 투구·타격·작전·주루) → 박스스코어
namespace kbu::play {

struct AppOptions
{
    std::string packDir;
    std::string scenario; // 자동 확인용: setup | watch | pitch | swing | tactics
    bool warp = false;
    ImFont* bigFont = nullptr;
};

enum class Screen
{
    Setup,
    Game,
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
    void SetupScreen();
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

    // 공통
    std::string PlayerName(PlayerId id) const;
    std::string PlayerLine(PlayerId id) const; // 이름 + 포지션·핵심 능력
    std::string TeamName(int side) const;
    bool UserSide(int side) const;
    void ApplyControl();
    bool CaughtUp() const { return shown >= events.size(); }

    AppOptions opt;
    bool loaded = false;
    std::string loadError;
    data::LoadedPack pack;
    rules::RuleSet ruleSet;
    match::ModelParams params;
    std::unique_ptr<match::StatisticalModel> model;
    std::unique_ptr<match::InteractiveGame> game;
    Clock::time_point t0;
    Screen screen = Screen::Setup;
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
    int meterKind = 0;  // 0 = 2단계, 1 = 3단계
    int batKind = 0;    // 0 = 타이밍, 1 = 타이밍 + 커서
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
    bool buntArmed = false;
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
};

} // namespace kbu::play
