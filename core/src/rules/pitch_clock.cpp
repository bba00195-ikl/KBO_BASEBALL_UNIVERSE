#include "kbu/rules/pitch_clock.hpp"

namespace kbu::rules {

void PitchClockTracker::OnNewPlateAppearance()
{
    disengagements = 0;
    batterTimeouts = 0;
}

ClockPenalty PitchClockTracker::JudgePitcher(double elapsedSec, bool runnersOn) const
{
    if (!rules.enabled) {
        return ClockPenalty::None;
    }
    return elapsedSec > static_cast<double>(PitchTimeLimitSec(runnersOn)) ? ClockPenalty::Ball : ClockPenalty::None;
}

ClockPenalty PitchClockTracker::JudgeBatterReady(double remainingSecWhenReady) const
{
    if (!rules.enabled) {
        return ClockPenalty::None;
    }
    return remainingSecWhenReady < static_cast<double>(rules.batterReadySec) ? ClockPenalty::Strike
                                                                              : ClockPenalty::None;
}

ClockPenalty PitchClockTracker::RequestBatterTimeout()
{
    if (!rules.enabled) {
        return ClockPenalty::None;
    }
    ++batterTimeouts;
    return batterTimeouts > rules.batterTimeoutsPerPA ? ClockPenalty::Strike : ClockPenalty::None;
}

ClockPenalty PitchClockTracker::OnDisengagement(bool pickoffRecordedOut)
{
    if (!rules.enabled || rules.disengagementLimit == 0) {
        return ClockPenalty::None;
    }
    ++disengagements;
    if (disengagements > rules.disengagementLimit && !pickoffRecordedOut) {
        return ClockPenalty::Balk;
    }
    return ClockPenalty::None;
}

} // namespace kbu::rules
