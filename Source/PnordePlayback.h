// ============================================================================
// PnordePlayback.h - which cell comes next
// ============================================================================
// WHAT IT DOES
//   FORWARD, BACKWARD, PING-PONG and RANDOM: from "this is tick 37" to "read cell 5".
// WHO USES IT
//   every lane of the engine, the CHORD clock and the playhead of the window.
// HOW TO CHANGE IT
//   a new direction gets the next free number and one branch in the function that picks the cell.
// BE CAREFUL
//   RANDOM must give the same answer for the same tick: the DAW may ask twice.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once
#include <algorithm>
#include <cstdint>

// This file decides WHICH cell a lane reads on each of its clock ticks.
// It NEVER rearranges, edits, or saves the cell values themselves.
//
// The direction numbers 0, 1 and 2 are intentionally unchanged because old
// Ableton sets and older presets already use those numbers. RANDOM is number 3.
namespace PnordePlayback
{
enum Direction : int { forward = 0, backward = 1, pingPong = 2, randomStep = 3 };

// Convert a whole-number lane tick into a well-mixed, repeatable pseudo-random
// 64-bit number. "Pseudo-random" means it LOOKS random but the same input always
// gives the same output. That is useful for music: if Ableton asks us to render
// the same moment twice, we MUST pick the same cell both times.
//
// This uses a mathematical mixing function, NOT JUCE's shared Random object.
// No memory is allocated, no locks are taken, and the audio thread keeps no
// extra random state. unsigned arithmetic wraps around safely by C++ rules.
inline std::uint64_t mixedRandom(std::int64_t tick, int lane) noexcept
{
    std::uint64_t number = static_cast<std::uint64_t>(tick);
    // Give every physical lane its own distinct random pattern.
    number += 0x9e3779b97f4a7c15ULL
            * (static_cast<std::uint64_t>(lane < 0 ? 0 : lane) + 1ULL);
    number = (number ^ (number >> 30)) * 0xbf58476d1ce4e5b9ULL;
    number = (number ^ (number >> 27)) * 0x94d049bb133111ebULL;
    return number ^ (number >> 31);
}

// tick: which clock step the lane has reached (NOT an audio sample count).
// length: the number of active cells (between 1 and 128).
// direction: 0=forward, 1=backward, 2=ping-pong, 3=random.
// lane: each lane's permanent row number; prevents identical random streams.
inline int index(std::int64_t tick, int length, int direction, int lane = 0) noexcept
{
    length = std::max(1, std::min(128, length));
    if (length == 1) return 0;
    if (direction == randomStep)
        return static_cast<int>(mixedRandom(tick, lane)
                                % static_cast<std::uint64_t>(length));
    const int fwd = static_cast<int>((tick % length + length) % length);
    if (direction == backward) return length - 1 - fwd;
    if (direction == pingPong)
    {
        const int period = 2 * (length - 1);
        const int phase = static_cast<int>((tick % period + period) % period);
        return phase < length ? phase : period - phase;
    }
    return fwd;
}

// startStep shifts where the selected cell appears within the lane's pattern.
// For RANDOM this shifts the result but never changes the original cell data.
// Repeated calls with the same tick, lane and settings select the SAME cell;
// this matters when MIDI notes and 200-Hz modulation share the same lane.
inline int indexWithStart(std::int64_t tick, int length, int direction,
                          int startStep, int lane = 0) noexcept
{
    length = std::max(1, std::min(128, length));
    startStep = std::max(0, std::min(startStep, length - 1));
    if (length == 1) return 0;
    const int base = index(tick, length, direction, lane);
    if (direction == backward)
        return (startStep - static_cast<int>((tick % length + length) % length) + length) % length;
    return (base + startStep) % length;
}

// v0.14.0: is a lane on its way BACK at this tick? `tick` = its place after REVERSE
// (PnordeGlobalReverse::Phase::position), reversed = is REVERSE on? RANDOM has no way back.
// v0.23.0: the lane has a BEGINNING marker. Only the steps from `begin` to `length` - 1 take part; the ones before it
// stay in the lane, silent. begin 0 = exactly indexWithStart().
inline int indexFrom(std::int64_t tick, int begin, int length, int direction, int startStep, int lane = 0) noexcept
{
    if (begin <= 0) return indexWithStart(tick, length, direction, startStep, lane);
    begin = std::min(begin, std::max(1, length) - 1);
    return begin + indexWithStart(tick, length - begin, direction, startStep - begin, lane);
}
inline bool goesBack(std::int64_t tick, int length, int direction, bool reversed) noexcept
{
    if (length <= 1 || direction == randomStep) return false;
    if (direction == pingPong) return index(tick + (reversed ? -1 : 1), length, pingPong) < index(tick, length, pingPong);
    return (direction == backward) != reversed;
}
}
