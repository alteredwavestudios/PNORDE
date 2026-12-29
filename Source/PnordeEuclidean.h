// ============================================================================
// PnordeEuclidean.h — A tiny, deterministic rhythm *pattern generator*
// ============================================================================
// WHAT IT DOES
// Beginner explanation:
//   A Euclidean rhythm spreads K attacks across N steps as evenly as possible.
//   E(8,3) is three notes in eight steps: X . . X . . X .
//
// This code does NOT send MIDI, create clocks, or run in processBlock().
// It creates a fixed-size array for the EXISTING SEQ lane. The plugin editor
// previews that array and commits it only when the user presses APPLY.
//
// Rotation moves the rhythm within its own N-step cycle. Importantly it does
// NOT change the existing SEQ lane rotation or its independent clock.
//
// WHO USES IT
//   PnordeEuclidLanes.h (the rings in RHYTHM) and PnordeRhythm.h.
// ============================================================================
#pragma once
#include <array>

namespace PnordeEuclidean
{
constexpr int maxSteps = 128;
using Pattern = std::array<bool, maxSteps>;

// Constrain an integer without requiring JUCE, a heap allocation, or a lock.
constexpr int clamp(int value, int low, int high) noexcept
{
    return value < low ? low : value > high ? high : value;
}

// True means the chosen step contains a note attack. Multiplication is
// bounded by 128*128, so there is no integer overflow for valid arguments.
//
// The modulo operation is what distributes pulses evenly. A change of
// rotation shifts their starting position, never their spacing or count.
constexpr bool pulseAt(int step, int steps, int pulses, int rotation) noexcept
{
    if (steps < 1 || steps > maxSteps || pulses <= 0) return false;
    if (pulses >= steps) return true;
    const int phase = (step % steps + steps - (rotation % steps + steps) % steps) % steps;
    return (phase * pulses) % steps < pulses;
}

// Fill a complete SEQ output pattern in one of two ways:
//   repeatPattern=true: loop the N-step rhythm across an existing lane length.
//   repeatPattern=false: return only the original N steps (the editor can also
//                        set the SEQ length to N when the user opts in).
// The array is always cleared in its entirety, including unused steps.
inline Pattern generate(int steps, int pulses, int rotation,
                        int outputLength) noexcept
{
    Pattern result {};
    const int n = clamp(steps, 1, maxSteps);
    const int hits = clamp(pulses, 0, n);
    const int length = clamp(outputLength, 1, maxSteps);
    for (int i = 0; i < length; ++i)
        result[static_cast<std::size_t>(i)] = pulseAt(i, n, hits, rotation);
    return result;
}
}
