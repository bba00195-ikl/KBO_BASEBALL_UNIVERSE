#include "kbu/match/game_state.hpp"

#include <algorithm>

namespace kbu::match {

std::string_view PaResultCode(PaResult r)
{
    switch (r) {
    case PaResult::Single: return "1B";
    case PaResult::Double: return "2B";
    case PaResult::Triple: return "3B";
    case PaResult::HomeRun: return "HR";
    case PaResult::Walk: return "BB";
    case PaResult::IntentionalWalk: return "IBB";
    case PaResult::HitByPitch: return "HBP";
    case PaResult::Strikeout: return "K";
    case PaResult::Out: return "OUT";
    case PaResult::DoublePlay: return "DP";
    case PaResult::SacrificeFly: return "SF";
    case PaResult::SacrificeBunt: return "SH";
    case PaResult::FieldersChoice: return "FC";
    case PaResult::ReachedOnError: return "ROE";
    case PaResult::CatcherInterference: return "CI";
    }
    return "?";
}

std::string_view EventTypeName(EventType t)
{
    switch (t) {
    case EventType::GameStart: return "GameStart";
    case EventType::LineupSet: return "LineupSet";
    case EventType::InningStart: return "InningStart";
    case EventType::PitchThrown: return "PitchThrown";
    case EventType::PitchResult: return "PitchResult";
    case EventType::BattedBall: return "BattedBall";
    case EventType::RunnerAdvance: return "RunnerAdvance";
    case EventType::Out: return "Out";
    case EventType::Run: return "Run";
    case EventType::PlateAppearanceEnd: return "PlateAppearanceEnd";
    case EventType::Substitution: return "Substitution";
    case EventType::StolenBaseAttempt: return "StolenBaseAttempt";
    case EventType::PickoffAttempt: return "PickoffAttempt";
    case EventType::PitchClockViolation: return "PitchClockViolation";
    case EventType::MoundVisit: return "MoundVisit";
    case EventType::Balk: return "Balk";
    case EventType::FieldingCredit: return "FieldingCredit";
    case EventType::InningEnd: return "InningEnd";
    case EventType::GameEnd: return "GameEnd";
    case EventType::Injury: return "Injury";
    }
    return "?";
}

int TeamState::SlotOf(PlayerId player) const
{
    for (int i = 0; i < 9; ++i) {
        if (order[static_cast<std::size_t>(i)] == player) {
            return i;
        }
    }
    return -1;
}

bool TeamState::IsInGame(PlayerId player) const
{
    return SlotOf(player) >= 0 || pitcher == player;
}

bool TeamState::IsRemoved(PlayerId player) const
{
    return std::find(removed.begin(), removed.end(), player) != removed.end();
}

PlayerId TeamState::FielderAt(domain::Position position) const
{
    if (position == domain::Position::Pitcher) {
        return pitcher;
    }
    for (std::size_t i = 0; i < 9; ++i) {
        if (positions[i] == position) {
            return order[i];
        }
    }
    return PlayerId{};
}

int GameState::RunnersOn() const
{
    int n = 0;
    for (const auto& b : bases) {
        n += b.has_value() ? 1 : 0;
    }
    return n;
}

EventSnapshot GameState::Snapshot() const
{
    EventSnapshot s;
    s.inning = inning;
    s.half = half;
    s.outs = outs;
    s.balls = balls;
    s.strikes = strikes;
    for (std::size_t i = 0; i < 3; ++i) {
        s.bases[i] = bases[i] ? bases[i]->player : PlayerId{};
    }
    s.scoreAway = teams[kAway].runs;
    s.scoreHome = teams[kHome].runs;
    if (started) {
        s.batter = CurrentBatter();
        s.pitcher = CurrentPitcher();
    }
    return s;
}

} // namespace kbu::match
