// ============================================================================
// PnordeChordClock.h - where the CHORD lane is right now
// ============================================================================
// WHAT IT DOES
//   tickAt()       how many steps have passed since the start
//   stepAt()       which step that is, with the length and the beginning of the lane
//   progressAt()   how far the step is, from 0 to 1
// WHO USES IT
//   PluginProcessor.cpp plays with it, PluginEditor.cpp draws the moving light with it.
// BE CAREFUL
//   Both must ask here, so the light can never be on another step than the sound.
//   Runs on the audio thread: no memory, no locks, no files.
// ============================================================================
#pragma once
#include "PnordePlayback.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace PnordeChordClock
{
inline std::int64_t tickAt(double beat, double origin, double duration) noexcept
{
    if (!std::isfinite(beat) || !std::isfinite(origin) ||
        !std::isfinite(duration) || duration <= 1.0e-9) return 0;
    // v0.25.0: a step begins exactly where the step of SEQ begins, also when the two were counted in different ways and differ
    // by the last digit (after a RESET in the middle of a beat). Without this a chord could come one step of SEQ too late.
    return static_cast<std::int64_t>(std::floor(std::max(0.0, beat - origin) / duration + 1.0e-9));
}
inline int stepAt(double beat, double origin, double duration,
                  int length, int startStep) noexcept
{
    return PnordePlayback::indexWithStart(tickAt(beat, origin, duration),
        length, PnordePlayback::forward, startStep);
}
inline float progressAt(double beat, double origin, double duration) noexcept
{
    if (!std::isfinite(beat) || !std::isfinite(origin) ||
        !std::isfinite(duration) || duration <= 1.0e-9) return 0.0f;
    const double phase = std::max(0.0, beat - origin) / duration;
    return static_cast<float>(phase - std::floor(phase));
}
}
