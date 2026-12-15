#include "kbu/match/interactive.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <initializer_list>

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
    setup.script = scriptsOn ? this : nullptr;
    extra = extraSink;
    control = ctl;
    delegated = false;
    running = true;
    finished = false;
    nextSeq = 1;
    pending.reset();
    answer.reset();
    answerAi = false;
    orders.clear();
    inputs.clear();
    events.clear();
    scripts.clear();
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

void InteractiveGame::BeginExternal(const GameSetup& gameSetup, const ControlConfig& ctl)
{
    std::lock_guard<std::mutex> lock(mutex);
    setup = gameSetup;
    setup.human = this;
    setup.script = scriptsOn ? this : nullptr;
    extra = nullptr;
    control = ctl;
    delegated = false;
    running = true;
    finished = false;
    nextSeq = 1;
    pending.reset();
    answer.reset();
    answerAi = false;
    orders.clear();
    inputs.clear();
    events.clear();
    scripts.clear();
    summary.reset();
    cv.notify_all();
}

void InteractiveGame::EndExternal(const Result<GameSummary>& result)
{
    std::lock_guard<std::mutex> lock(mutex);
    running = false;
    finished = true;
    pending.reset();
    summary.emplace(result);
    cv.notify_all();
}

bool InteractiveGame::Active() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return running;
}

GameSetup InteractiveGame::CurrentSetup() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return setup;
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

namespace {

bool Matches(const std::optional<DecisionRequest>& p, std::uint32_t seq, std::initializer_list<RequestKind> kinds)
{
    return p && p->seq == seq && std::find(kinds.begin(), kinds.end(), p->kind) != kinds.end();
}

} // namespace

bool InteractiveGame::SubmitPitch(std::uint32_t seq, const HumanPitch& p)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!Matches(pending, seq, {RequestKind::Pitch})) {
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
    if (!Matches(pending, seq, {RequestKind::Swing})) {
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

bool InteractiveGame::SubmitPitching(std::uint32_t seq, const PitchingOrder& o)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!Matches(pending, seq, {RequestKind::Pitching})) {
        return false;
    }
    InputRecord rec;
    rec.seq = seq;
    rec.kind = RequestKind::Pitching;
    rec.pitching = o;
    answer = rec;
    pending.reset();
    cv.notify_all();
    return true;
}

bool InteractiveGame::SubmitSub(std::uint32_t seq, const SubOrder& o)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!Matches(pending, seq, {RequestKind::Sub})) {
        return false;
    }
    InputRecord rec;
    rec.seq = seq;
    rec.kind = RequestKind::Sub;
    rec.sub = o;
    answer = rec;
    pending.reset();
    cv.notify_all();
    return true;
}

bool InteractiveGame::SubmitFlag(std::uint32_t seq, bool yes)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!Matches(pending, seq, {RequestKind::IntentionalWalk, RequestKind::Bunt, RequestKind::Advance})) {
        return false;
    }
    InputRecord rec;
    rec.seq = seq;
    rec.kind = pending->kind;
    rec.flag = yes;
    answer = rec;
    pending.reset();
    cv.notify_all();
    return true;
}

bool InteractiveGame::SubmitAi(std::uint32_t seq)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!pending || pending->seq != seq) {
        return false;
    }
    answerAi = true;
    pending.reset();
    cv.notify_all();
    return true;
}

void InteractiveGame::QueueOrder(const TacticOrder& order)
{
    std::lock_guard<std::mutex> lock(mutex);
    // 같은 팀·같은 종류의 지시는 마지막 것만 남긴다
    orders.erase(std::remove_if(orders.begin(), orders.end(),
                                [&](const TacticOrder& o) { return o.team == order.team && o.kind == order.kind; }),
                 orders.end());
    orders.push_back(order);
}

std::vector<TacticOrder> InteractiveGame::Orders() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return {orders.begin(), orders.end()};
}

void InteractiveGame::ClearOrders(int team)
{
    std::lock_guard<std::mutex> lock(mutex);
    orders.erase(std::remove_if(orders.begin(), orders.end(), [&](const TacticOrder& o) { return o.team == team; }),
                 orders.end());
}

std::optional<TacticOrder> InteractiveGame::TakeOrder(OrderKind kind, int team)
{
    for (auto it = orders.begin(); it != orders.end(); ++it) {
        if (it->kind == kind && it->team == team) {
            TacticOrder o = *it;
            orders.erase(it);
            return o;
        }
    }
    return std::nullopt;
}

ControlConfig InteractiveGame::Control() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return control;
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

std::vector<PlayScript> InteractiveGame::TakePlayScripts()
{
    std::lock_guard<std::mutex> lock(mutex);
    std::vector<PlayScript> out;
    out.swap(scripts);
    return out;
}

void InteractiveGame::TakeStream(std::vector<GameEvent>& outEvents, std::vector<PlayScript>& outScripts)
{
    std::lock_guard<std::mutex> lock(mutex);
    outEvents.clear();
    outScripts.clear();
    outEvents.swap(events);
    outScripts.swap(scripts);
}

void InteractiveGame::EnablePlayScripts(bool on)
{
    std::lock_guard<std::mutex> lock(mutex);
    scriptsOn = on;
}

IPlayScriptSink* InteractiveGame::Scripts()
{
    std::lock_guard<std::mutex> lock(mutex);
    return scriptsOn ? this : nullptr;
}

void InteractiveGame::OnPlayScript(const PlayScript& script)
{
    std::lock_guard<std::mutex> lock(mutex);
    scripts.push_back(script);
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

// ---------------------------------------------------------------- 엔진 스레드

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

bool InteractiveGame::ControlsTactics(const GameState&, int team)
{
    std::lock_guard<std::mutex> lock(mutex);
    return !delegated && control.tactics[static_cast<std::size_t>(team)];
}

bool InteractiveGame::ControlsRunning(const GameState&, int team)
{
    std::lock_guard<std::mutex> lock(mutex);
    return !delegated && control.running[static_cast<std::size_t>(team)];
}

std::optional<InputRecord> InteractiveGame::Ask(std::unique_lock<std::mutex>& lock, DecisionRequest req)
{
    if (delegated) {
        return std::nullopt;
    }
    req.seq = nextSeq++;
    pending = std::move(req);
    answer.reset();
    answerAi = false;
    cv.notify_all();
    cv.wait(lock, [&] { return answer.has_value() || answerAi || delegated; });
    if (answerAi || !answer) {
        answerAi = false;
        return std::nullopt;
    }
    InputRecord rec = *answer;
    answer.reset();
    inputs.push_back(rec);
    return rec;
}

HumanPitch InteractiveGame::ChoosePitch(const PitchPrompt& prompt)
{
    std::unique_lock<std::mutex> lock(mutex);
    HumanPitch ai;
    ai.decision = prompt.suggestion;
    ai.input.neutral = true; // 위임 = AI 와 같은 판정
    DecisionRequest req;
    req.kind = RequestKind::Pitch;
    req.team = prompt.state->FieldingTeam();
    req.state = *prompt.state;
    req.pitch = prompt;
    req.pitch.state = nullptr;
    const auto rec = Ask(lock, std::move(req));
    return rec ? rec->pitch : ai;
}

HumanSwing InteractiveGame::ChooseSwing(const SwingPrompt& prompt)
{
    std::unique_lock<std::mutex> lock(mutex);
    HumanSwing ai;
    ai.choice = prompt.aiChoice;
    ai.input.neutral = true;
    DecisionRequest req;
    req.kind = RequestKind::Swing;
    req.team = prompt.state->BattingTeam();
    req.state = *prompt.state;
    req.swing = prompt;
    req.swing.state = nullptr;
    const auto rec = Ask(lock, std::move(req));
    return rec ? rec->swing : ai;
}

PitchingOrder InteractiveGame::ChoosePitching(const PitchingPrompt& p)
{
    std::unique_lock<std::mutex> lock(mutex);
    const PitchingOrder ai{p.aiChange || p.mustChange, p.aiReliever, p.aiMoundVisit};
    // AI 가 움직이려 할 때·반드시 바꿔야 할 때만 묻는다. 그 밖에는 미리 내린 지시를 쓴다.
    if (!p.mustChange && !p.aiChange && !p.aiMoundVisit) {
        if (auto o = TakeOrder(OrderKind::ChangePitcher, p.team)) {
            return PitchingOrder{true, o->player, false};
        }
        if (TakeOrder(OrderKind::MoundVisit, p.team)) {
            return PitchingOrder{false, PlayerId{}, true};
        }
        return PitchingOrder{};
    }
    DecisionRequest req;
    req.kind = RequestKind::Pitching;
    req.team = p.team;
    req.state = *p.state;
    req.pitching = p;
    req.pitching.state = nullptr;
    const auto rec = Ask(lock, std::move(req));
    return rec ? rec->pitching : ai;
}

SubOrder InteractiveGame::ChooseSub(const SubPrompt& p)
{
    std::unique_lock<std::mutex> lock(mutex);
    const SubOrder ai{p.base, p.aiChoice};
    if (!p.aiChoice.IsValid()) {
        const OrderKind k = p.kind == SubKindPrompt::PinchRunner ? OrderKind::PinchRun : OrderKind::PinchHit;
        if (auto o = TakeOrder(k, p.team)) {
            return SubOrder{o->base, o->player};
        }
        return SubOrder{};
    }
    DecisionRequest req;
    req.kind = RequestKind::Sub;
    req.team = p.team;
    req.state = *p.state;
    req.sub = p;
    req.sub.state = nullptr;
    const auto rec = Ask(lock, std::move(req));
    return rec ? rec->sub : ai;
}

bool InteractiveGame::ChooseIntentionalWalk(const GameState& s, int team, bool ai)
{
    std::unique_lock<std::mutex> lock(mutex);
    if (!ai) {
        return TakeOrder(OrderKind::IntentionalWalk, team).has_value();
    }
    DecisionRequest req;
    req.kind = RequestKind::IntentionalWalk;
    req.team = team;
    req.state = s;
    req.aiFlag = ai;
    const auto rec = Ask(lock, std::move(req));
    return rec ? rec->flag : ai;
}

bool InteractiveGame::ChooseBunt(const GameState& s, int team, bool ai, bool allowed)
{
    std::unique_lock<std::mutex> lock(mutex);
    if (!ai || !allowed) {
        const bool ordered = TakeOrder(OrderKind::Bunt, team).has_value();
        return ordered && allowed;
    }
    DecisionRequest req;
    req.kind = RequestKind::Bunt;
    req.team = team;
    req.state = s;
    req.aiFlag = ai;
    const auto rec = Ask(lock, std::move(req));
    return rec ? rec->flag : ai;
}

bool InteractiveGame::ChooseSteal(const GameState&, int team, int, bool ai)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (TakeOrder(OrderKind::Steal, team)) {
        return true;
    }
    return control.stealAi[static_cast<std::size_t>(team)] && ai;
}

bool InteractiveGame::ChoosePickoff(const GameState&, int team, bool ai)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (TakeOrder(OrderKind::Pickoff, team)) {
        return true;
    }
    return control.pickoffAi[static_cast<std::size_t>(team)] && ai;
}

DefenseAlignment InteractiveGame::Alignment(const GameState&, int team)
{
    std::lock_guard<std::mutex> lock(mutex);
    return control.alignment[static_cast<std::size_t>(team)];
}

bool InteractiveGame::ChooseAdvance(const AdvancePrompt& p)
{
    std::unique_lock<std::mutex> lock(mutex);
    DecisionRequest req;
    req.kind = RequestKind::Advance;
    req.team = p.state->BattingTeam();
    req.state = *p.state;
    req.advance = p;
    req.advance.state = nullptr;
    const auto rec = Ask(lock, std::move(req));
    return rec ? rec->flag : p.aiAttempt;
}

void InteractiveGame::OnPlateAppearanceStart(const GameState& s)
{
    std::unique_lock<std::mutex> lock(mutex);
    if (!control.pace || delegated) {
        return;
    }
    DecisionRequest req;
    req.kind = RequestKind::PaStart;
    req.team = s.BattingTeam();
    req.state = s;
    (void)Ask(lock, std::move(req));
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
