#pragma once

#include "kbu/match/engine.hpp"
#include "kbu/match/human.hpp"

#include <array>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

// Step 방식 경기 진행 (18 §2, 08 §2): 경기를 별도 스레드에서 돌리고, 사람 결정이 필요하면 멈춘다.
// 화면(UI 스레드)은 Pending() 으로 요청을 보고 Submit*() 으로 응답한다. 이벤트는 TakeEvents() 로 받는다.
namespace kbu::match {

// 사람이 맡을 범위 (02 §6 부분 직접 플레이, 18 §3)
struct ControlConfig
{
    std::array<bool, 2> pitching{false, false}; // 팀별 (kAway, kHome)
    std::array<bool, 2> batting{false, false};
    std::array<bool, 2> tactics{false, false};  // 작전 (감독)
    std::array<bool, 2> running{false, false};  // 주루 판단 (추가 진루·태그업)
    bool clutchOnly = false; // 투구·타격을 주요 상황만: 득점권 주자 또는 7회 이후 3점 차 이내
    // 작전을 맡을 때의 상시 지시
    std::array<bool, 2> stealAi{true, true};   // 도루는 AI 판단 (끄면 지시할 때만)
    std::array<bool, 2> pickoffAi{true, true}; // 견제는 AI 판단
    std::array<DefenseAlignment, 2> alignment{DefenseAlignment::Normal, DefenseAlignment::Normal};
    bool pace = false; // 타석마다 PaStart 요청으로 화면을 기다린다 (관전 속도·중간 개입)
};

bool IsClutch(const GameState& s);

enum class RequestKind : std::uint8_t
{
    Pitch,
    Swing,
    Pitching,        // 투수 교체·마운드 방문 (AI 가 바꾸려 할 때·반드시 바꿔야 할 때)
    Sub,             // 대주자·대타 (AI 추천이 있을 때)
    IntentionalWalk, // AI 가 고의4구를 추천할 때
    Bunt,            // AI 가 번트를 추천할 때
    Advance,         // 추가 진루·태그업
    PaStart,         // 타석 시작 동기화 (pace): SubmitAi 로 진행
};

// 화면에 넘기는 요청. 엔진 상태는 복사본이다 (엔진 스레드와 공유하지 않음). 프롬프트 안의 state 포인터는 비운다.
struct DecisionRequest
{
    std::uint32_t seq = 0; // 1부터. 응답은 이 번호에 대해서만 받는다
    RequestKind kind = RequestKind::Pitch;
    int team = kAway; // 결정하는 팀
    GameState state;
    PitchPrompt pitch;
    SwingPrompt swing;
    PitchingPrompt pitching;
    SubPrompt sub;
    AdvancePrompt advance;
    bool aiFlag = false; // IntentionalWalk·Bunt: AI 추천
};

// 사람 입력 기록 (리플레이·경기 중 저장, 18 §7)
struct InputRecord
{
    std::uint32_t seq = 0;
    RequestKind kind = RequestKind::Pitch;
    HumanPitch pitch;
    HumanSwing swing;
    PitchingOrder pitching;
    SubOrder sub;
    bool flag = false;
};

// 화면에서 미리 내리는 작전 지시 (다음 결정 지점에서 쓰인다)
enum class OrderKind : std::uint8_t
{
    ChangePitcher, // player = 투입할 투수
    MoundVisit,
    PinchHit,      // player
    PinchRun,      // base, player
    IntentionalWalk,
    Bunt,
    Steal,   // 다음 투구 전에 도루
    Pickoff, // 다음 투구 전에 견제
};

struct TacticOrder
{
    OrderKind kind = OrderKind::Steal;
    int team = kAway;
    PlayerId player;
    int base = 0;
};

class InteractiveGame : private IHumanController, private IEventSink, private IPlayScriptSink
{
public:
    InteractiveGame(const data::LoadedPack& pack, const rules::RuleSet& ruleSet, const IPlayModel& model,
                    const ModelParams& params);
    ~InteractiveGame() override;
    InteractiveGame(const InteractiveGame&) = delete;
    InteractiveGame& operator=(const InteractiveGame&) = delete;

    // 경기 시작 (setup.human 은 무시하고 이 객체로 바꾼다). extraSink 는 엔진 스레드에서 호출된다.
    Status Start(const GameSetup& setup, const ControlConfig& control, IEventSink* extraSink = nullptr);

    std::optional<DecisionRequest> Pending() const;                  // 대기 중인 요청 (없으면 nullopt)
    std::optional<DecisionRequest> WaitPending(int timeoutMs) const; // 요청·종료까지 기다림
    bool SubmitPitch(std::uint32_t seq, const HumanPitch& p);
    bool SubmitSwing(std::uint32_t seq, const HumanSwing& s);
    bool SubmitPitching(std::uint32_t seq, const PitchingOrder& o);
    bool SubmitSub(std::uint32_t seq, const SubOrder& o);
    bool SubmitFlag(std::uint32_t seq, bool yes); // IntentionalWalk·Bunt·Advance
    bool SubmitAi(std::uint32_t seq);             // 이 요청만 AI 추천대로

    void QueueOrder(const TacticOrder& order);
    std::vector<TacticOrder> Orders() const;
    void ClearOrders(int team);

    ControlConfig Control() const;
    void SetControl(const ControlConfig& control); // 경기 중 위임·직접 전환
    void DelegateAll();                            // 남은 경기 전부 AI (대기 중 요청은 AI 추천으로 응답)

    std::vector<GameEvent> TakeEvents(); // 지난 호출 이후 이벤트
    std::vector<PlayScript> TakePlayScripts(); // 지난 호출 이후 연출 자료 (EnablePlayScripts 를 켠 경우만)
    // 둘을 한 번에 (같은 시점까지). out 은 덮어쓴다
    void TakeStream(std::vector<GameEvent>& outEvents, std::vector<PlayScript>& outScripts);
    void EnablePlayScripts(bool on);           // Start·BeginExternal 전에 부른다
    bool Finished() const;
    Result<GameSummary> Summary() const; // Finished() 이후
    std::vector<InputRecord> Inputs() const;
    void Wait(); // 경기 종료까지 기다림

    // 외부 엔진 모드 (18 M3): 유니버스가 경기를 돌리고 이 객체는 사람 결정·이벤트 창구만 맡는다.
    // 엔진 스레드에서 BeginExternal → 엔진에 Human()·Sink() 전달 → EndExternal.
    void BeginExternal(const GameSetup& setup, const ControlConfig& control);
    void EndExternal(const Result<GameSummary>& result);
    bool Active() const; // BeginExternal 이후 EndExternal 전 (또는 Start 진행 중)
    GameSetup CurrentSetup() const;
    IHumanController* Human() { return this; }
    IEventSink* Sink() { return this; }
    IPlayScriptSink* Scripts(); // 꺼져 있으면 nullptr

private:
    // IHumanController (엔진 스레드)
    bool ControlsPitching(const GameState& s, int fieldingTeam) override;
    bool ControlsBatting(const GameState& s, int battingTeam) override;
    bool ControlsTactics(const GameState& s, int team) override;
    bool ControlsRunning(const GameState& s, int team) override;
    HumanPitch ChoosePitch(const PitchPrompt& prompt) override;
    HumanSwing ChooseSwing(const SwingPrompt& prompt) override;
    PitchingOrder ChoosePitching(const PitchingPrompt& p) override;
    SubOrder ChooseSub(const SubPrompt& p) override;
    bool ChooseIntentionalWalk(const GameState& s, int team, bool ai) override;
    bool ChooseBunt(const GameState& s, int team, bool ai, bool allowed) override;
    bool ChooseSteal(const GameState& s, int team, int from, bool ai) override;
    bool ChoosePickoff(const GameState& s, int team, bool ai) override;
    DefenseAlignment Alignment(const GameState& s, int team) override;
    bool ChooseAdvance(const AdvancePrompt& p) override;
    void OnPlateAppearanceStart(const GameState& s) override;
    // IEventSink (엔진 스레드)
    void OnEvent(const GameEvent& event) override;
    void OnPlayScript(const PlayScript& script) override;

    // 요청을 올리고 응답을 기다린다. 위임·AI 응답이면 nullopt.
    std::optional<InputRecord> Ask(std::unique_lock<std::mutex>& lock, DecisionRequest req);
    std::optional<TacticOrder> TakeOrder(OrderKind kind, int team); // lock 보유 상태에서

    const data::LoadedPack& pack;
    const rules::RuleSet& ruleSet;
    const IPlayModel& model;
    const ModelParams& params;

    mutable std::mutex mutex;
    mutable std::condition_variable cv;
    std::thread worker;
    GameSetup setup;
    IEventSink* extra = nullptr;
    ControlConfig control;
    bool delegated = false;
    bool running = false;
    bool finished = false;
    std::uint32_t nextSeq = 1;
    std::optional<DecisionRequest> pending;
    std::optional<InputRecord> answer;
    bool answerAi = false;
    std::deque<TacticOrder> orders;
    std::vector<InputRecord> inputs;
    std::vector<GameEvent> events;
    bool scriptsOn = false;
    std::vector<PlayScript> scripts;
    std::optional<Result<GameSummary>> summary;
};

} // namespace kbu::match
