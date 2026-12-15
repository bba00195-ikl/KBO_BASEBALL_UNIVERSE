#include "kbu/match/interactive.hpp"

#include <chrono>
#include <cstdlib>

namespace kbu::match {

bool IsClutch(const GameState& s)
{
    const bool risp = s.bases[1].has_value() || s.bases[2].has_value();
    const int margin = s.teams[kAway].runs - s.teams[kHome].runs;
    return risp || (s.inning >= 7 && std::abs(margin) <= 3);
}

InteractiveGame::InteractiveGame(const data::LoadedPack& pack, const rules::RuleSet& ruleSet, const IPlayModel& model,
                                 const ModelParams& params)
    : pack(pack), ruleSet(ruleSet), model(model), params(params)
{
}

InteractiveGame::~InteractiveGame()
{
    DelegateAll();
    if (worker.joinable()) {
        worker.join();
    }
}

Status InteractiveGame::Start(const GameSetup& gameSetup, const ControlConfig& ctl, IEventSink* extraSink)
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (running) {
            return MakeError(ErrorCode::InvalidArgument, "이미 진행 중인 경기");
        }
    }
    if (worker.joinable()) {
        worker.join();
    }
    std::lock_guard<std::mutex> lock(mutex);
    setup = gameSetup;
    setup.human = this;
    extra = extraSink;
    control = ctl;
    delegated = false;
    running = true;
    finished = false;
    nextSeq = 1;
    pending.reset();
    answer.reset();
    inputs.clear();
    events.clear();
    summary.reset();
    worker = std::thread([this] {
        const MatchEngine engine(pack, ruleSet, model, params);
        Result<GameSummary> r = engine.Play(setup, this);
        std::lock_guard<std::mutex> done(mutex);
        summary.emplace(std::move(r));
        finished = true;
        running = false;
        pending.reset();
        cv.notify_all();
    });
    return Status::Success();
}

std::optional<DecisionRequest> InteractiveGame::Pending() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return pending;
}

std::optional<DecisionRequest> InteractiveGame::WaitPending(int timeoutMs) const
{
    std::unique_lock<std::mutex> lock(mutex);
    cv.wait_for(lock, std::chrono::milliseconds(timeoutMs), [&] { return pending.has_value() || finished; });
    return pending;
}

bool InteractiveGame::SubmitPitch(std::uint32_t seq, const HumanPitch& p)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!pending || pending->seq != seq || pending->kind != RequestKind::Pitch) {
        return false;
    }
    InputRecord rec;
    rec.seq = seq;
    rec.kind = RequestKind::Pitch;
    rec.pitch = p;
    answer = rec;
    pending.reset();
    cv.notify_all();
    return true;
}

bool InteractiveGame::SubmitSwing(std::uint32_t seq, const HumanSwing& s)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!pending || pending->seq != seq || pending->kind != RequestKind::Swing) {
        return false;
    }
    InputRecord rec;
    rec.seq = seq;
    rec.kind = RequestKind::Swing;
    rec.swing = s;
    answer = rec;
    pending.reset();
    cv.notify_all();
    return true;
}

void InteractiveGame::SetControl(const ControlConfig& ctl)
{
    std::lock_guard<std::mutex> lock(mutex);
    control = ctl;
}

void InteractiveGame::DelegateAll()
{
    std::lock_guard<std::mutex> lock(mutex);
    delegated = true;
    pending.reset();
    cv.notify_all();
}

std::vector<GameEvent> InteractiveGame::TakeEvents()
{
    std::lock_guard<std::mutex> lock(mutex);
    std::vector<GameEvent> out;
    out.swap(events);
    return out;
}

bool InteractiveGame::Finished() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return finished;
}

Result<GameSummary> InteractiveGame::Summary() const
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!summary) {
        return MakeError(ErrorCode::InvalidArgument, "경기가 끝나지 않음");
    }
    return *summary;
}

std::vector<InputRecord> InteractiveGame::Inputs() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return inputs;
}

void InteractiveGame::Wait()
{
    std::unique_lock<std::mutex> lock(mutex);
    cv.wait(lock, [&] { return finished; });
}

bool InteractiveGame::ControlsPitching(const GameState& s, int fieldingTeam)
{
    std::lock_guard<std::mutex> lock(mutex);
    return !delegated && control.pitching[static_cast<std::size_t>(fieldingTeam)] && (!control.clutchOnly || IsClutch(s));
}

bool InteractiveGame::ControlsBatting(const GameState& s, int battingTeam)
{
    std::lock_guard<std::mutex> lock(mutex);
    return !delegated && control.batting[static_cast<std::size_t>(battingTeam)] && (!control.clutchOnly || IsClutch(s));
}

void InteractiveGame::WaitAnswer(std::unique_lock<std::mutex>& lock)
{
    cv.notify_all();
    cv.wait(lock, [&] { return answer.has_value() || delegated; });
}

HumanPitch InteractiveGame::ChoosePitch(const PitchPrompt& prompt)
{
    std::unique_lock<std::mutex> lock(mutex);
    HumanPitch ai;
    ai.decision = prompt.suggestion;
    ai.input.neutral = true; // 위임 = AI 와 같은 판정
    if (delegated) {
        return ai;
    }
    DecisionRequest req;
    req.seq = nextSeq++;
    req.kind = RequestKind::Pitch;
    req.state = *prompt.state;
    req.pitch = prompt;
    req.pitch.state = nullptr;
    pending = std::move(req);
    answer.reset();
    WaitAnswer(lock);
    if (!answer) {
        return ai;
    }
    InputRecord rec = *answer;
    answer.reset();
    inputs.push_back(rec);
    return rec.pitch;
}

HumanSwing InteractiveGame::ChooseSwing(const SwingPrompt& prompt)
{
    std::unique_lock<std::mutex> lock(mutex);
    HumanSwing ai;
    ai.choice = prompt.aiChoice;
    ai.input.neutral = true;
    if (delegated) {
        return ai;
    }
    DecisionRequest req;
    req.seq = nextSeq++;
    req.kind = RequestKind::Swing;
    req.state = *prompt.state;
    req.swing = prompt;
    req.swing.state = nullptr;
    pending = std::move(req);
    answer.reset();
    WaitAnswer(lock);
    if (!answer) {
        return ai;
    }
    InputRecord rec = *answer;
    answer.reset();
    inputs.push_back(rec);
    return rec.swing;
}

void InteractiveGame::OnEvent(const GameEvent& event)
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        events.push_back(event);
    }
    if (extra != nullptr) {
        extra->OnEvent(event);
    }
}

} // namespace kbu::match
