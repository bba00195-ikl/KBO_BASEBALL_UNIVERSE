#pragma once

#include "kbu/match/engine.hpp"
#include "kbu/match/human.hpp"

#include <array>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

// Step 방식 경기 진행 (18 §2, 08 §2): 경기를 별도 스레드에서 돌리고, 사람 결정이 필요하면 멈춘다.
// 화면(UI 스레드)은 Pending() 으로 요청을 보고 Submit*() 으로 응답한다. 이벤트는 TakeEvents() 로 받는다.
namespace kbu::match {

// 사람이 맡을 범위 (02 §6 부분 직접 플레이)
struct ControlConfig
{
    std::array<bool, 2> pitching{false, false}; // 팀별 (kAway, kHome)
    std::array<bool, 2> batting{false, false};
    bool clutchOnly = false; // 주요 상황만: 득점권 주자 또는 7회 이후 3점 차 이내
};

bool IsClutch(const GameState& s);

enum class RequestKind : std::uint8_t
{
    Pitch,
    Swing,
};

// 화면에 넘기는 요청. 엔진 상태는 복사본이다 (엔진 스레드와 공유하지 않음).
struct DecisionRequest
{
    std::uint32_t seq = 0; // 1부터. 응답은 이 번호에 대해서만 받는다
    RequestKind kind = RequestKind::Pitch;
    GameState state;
    PitchPrompt pitch; // kind == Pitch (state 포인터는 비움 — 위의 state 를 쓴다)
    SwingPrompt swing; // kind == Swing
};

// 사람 입력 기록 (리플레이·경기 중 저장, 18 §7)
struct InputRecord
{
    std::uint32_t seq = 0;
    RequestKind kind = RequestKind::Pitch;
    HumanPitch pitch;
    HumanSwing swing;
};

class InteractiveGame : private IHumanController, private IEventSink
{
public:
    InteractiveGame(const data::LoadedPack& pack, const rules::RuleSet& ruleSet, const IPlayModel& model,
                    const ModelParams& params);
    ~InteractiveGame() override;
    InteractiveGame(const InteractiveGame&) = delete;
    InteractiveGame& operator=(const InteractiveGame&) = delete;

    // 경기 시작 (setup.human 은 무시하고 이 객체로 바꾼다). extraSink 는 엔진 스레드에서 호출된다.
    Status Start(const GameSetup& setup, const ControlConfig& control, IEventSink* extraSink = nullptr);

    std::optional<DecisionRequest> Pending() const;              // 대기 중인 요청 (없으면 nullopt)
    std::optional<DecisionRequest> WaitPending(int timeoutMs) const; // 요청·종료까지 기다림
    bool SubmitPitch(std::uint32_t seq, const HumanPitch& p);
    bool SubmitSwing(std::uint32_t seq, const HumanSwing& s);
    void SetControl(const ControlConfig& control);  // 경기 중 위임·직접 전환
    void DelegateAll();                             // 남은 경기 전부 AI (대기 중 요청은 AI 추천으로 응답)

    std::vector<GameEvent> TakeEvents(); // 지난 호출 이후 이벤트
    bool Finished() const;
    Result<GameSummary> Summary() const; // Finished() 이후
    std::vector<InputRecord> Inputs() const;
    void Wait(); // 경기 종료까지 기다림

private:
    // IHumanController (엔진 스레드)
    bool ControlsPitching(const GameState& s, int fieldingTeam) override;
    bool ControlsBatting(const GameState& s, int battingTeam) override;
    HumanPitch ChoosePitch(const PitchPrompt& prompt) override;
    HumanSwing ChooseSwing(const SwingPrompt& prompt) override;
    // IEventSink (엔진 스레드)
    void OnEvent(const GameEvent& event) override;

    void WaitAnswer(std::unique_lock<std::mutex>& lock);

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
    std::vector<InputRecord> inputs;
    std::vector<GameEvent> events;
    std::optional<Result<GameSummary>> summary;
};

} // namespace kbu::match
