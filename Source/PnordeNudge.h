// ============================================================================
// PnordeNudge.h - one step of SEQ a little early or a little late (v0.25.0)
// ============================================================================
//
// WHAT IT DOES
//   A step can be pushed forward or pulled back by hand: a snare that drags, a bass note that comes just before the
//   beat. The step keeps its place in the pattern, only the moment it is played moves.
//
// WHO USES IT
//   PluginProcessor.cpp     the notes of SEQ (seqTimeOf in processBlock)
//   PnordeCellWindow.inl    the window of a cell (right-click): EARLY / LATE
//   PluginEditor.cpp        the little arrow in a cell that was moved
//
// HOW IT WORKS
//   One number per step of SEQ, in percent of the way to its neighbour: -45 = almost half way to the step before,
//   +45 = almost half way to the next one, 0 = on the beat. Percent and not milliseconds: the feel stays the same
//   when the tempo changes. Because no step goes further than 45 %, two steps never swap their places.
//   Which notes it plays is still asked for the moment on the beat, so PITCH, VELOCITY and all others stay together
//   with it.
//
// HOW TO CHANGE IT
//   How far a step may go: `most`. It has to stay below 50, or two steps could swap their places. A smaller number also
//   shortens what is saved in the songs, so rather leave it.
//
// BE CAREFUL
//   A step that is cut up by the RATCHET lane is played on the beat: its hits have a place of their own.
//   Pure C++17, no JUCE: the audio thread uses it.
// ============================================================================
#pragma once
#include "PnordeSwing.h"
#include <algorithm>
#include <cstdint>

namespace PnordeNudge
{
constexpr int most = 45;                                     // percent of the distance to the neighbour

inline int keep(int percent) noexcept { return std::max(-most, std::min(most, percent)); }

// When step `tick` of SEQ is played, in beats. Swing is counted first, then the nudge.
inline double timeOf(std::int64_t tick, int percent, double origin, double duration, int swing) noexcept
{
    const double onTheBeat = PnordeSwing::boundaryAt(tick, origin, duration, swing);
    if (percent == 0) return onTheBeat;
    const double neighbour = PnordeSwing::boundaryAt(percent > 0 ? tick + 1 : tick - 1, origin, duration, swing);
    return onTheBeat + (percent > 0 ? neighbour - onTheBeat : onTheBeat - neighbour) * keep(percent) / 100.0;
}
}
