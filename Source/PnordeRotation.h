// ============================================================================
// PnordeRotation.h - shifting a lane left or right
// ============================================================================
// WHAT IT DOES
//   Reads the cells from a shifted position. Nothing is moved in memory, so 0 brings the original back.
// WHO USES IT
//   the engine and the editor, for every lane.
// HOW TO CHANGE IT
//   sourceIndex() = which stored cell is shown here, visibleIndex() = the opposite.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once
// ===========================================================================
// PNORDE PATTERN ROTATION -- A tiny, JUCE-INDEPENDENT maths helper.
// ===========================================================================
// Imagine the eight stored cells as cards numbered 0, 1, 2, ... 7.
// Setting rotation to +2 DOES NOT move or rewrite any card. Instead, when
// the sequencer reaches visible position 2, it READS stored card 0.
// Every note, probability, CC glide and vibrato depth stays attached to its
// original card. Setting rotation back to zero reveals the exact originals.
//
// This helper makes positive rotations move the pattern to the RIGHT.
// All maths stays bounded: no heap allocation, no locks, no slow GUI work.
namespace PnordeRotation
{
    constexpr int wrap(int step, int length) noexcept
    {
        if (length <= 0) return 0;
        const int wrapped = step % length;
        return wrapped < 0 ? wrapped + length : wrapped;
    }

    // Position in the pattern -> the stored cell we should actually read.
    constexpr int sourceIndex(int visibleStep, int length, int rotation) noexcept
    {
        return wrap(visibleStep - rotation, length);
    }

    // v0.23.0: the same when the lane has a BEGINNING marker: only the steps from `begin` on are turned.
    constexpr int sourceFrom(int visibleStep, int begin, int length, int rotation) noexcept
    {
        return begin <= 0 || visibleStep < begin ? (begin <= 0 ? sourceIndex(visibleStep, length, rotation) : visibleStep)
                                                 : begin + wrap(visibleStep - begin - rotation, length - begin);
    }
    constexpr int visibleFrom(int storedStep, int begin, int length, int rotation) noexcept
    {
        return begin <= 0 || storedStep < begin ? (begin <= 0 ? wrap(storedStep + rotation, length) : storedStep)
                                                : begin + wrap(storedStep - begin + rotation, length - begin);
    }
    // Stored cell -> where it appears in the rotated on-screen pattern.
    constexpr int visibleIndex(int storedStep, int length, int rotation) noexcept
    {
        return wrap(storedStep + rotation, length);
    }
}
