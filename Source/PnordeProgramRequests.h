// ============================================================================
// PnordeProgramRequests.h - the note the audio thread leaves
// ============================================================================
// WHAT IT DOES
//   Packs "please load program 3" into one number, together with a counter. When the user has
//   picked a program by hand in the meantime, the older note is ignored.
// WHO USES IT
//   PluginProcessor.cpp: pack() on the audio thread, unpack() on the timer.
// HOW TO CHANGE IT
//   normally never.
// BE CAREFUL
//   changing the layout or the order can bring back programs that jump by themselves.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once
#include <cstdint>

// A PROGRAM lane request is valid only if no manual program selection occurred
// after that audio-block request was generated. Pure integer operations: safe
// in the audio callback. Zero is the empty mailbox.
namespace PnordeProgramRequests
{
    inline std::uint64_t pack(std::uint32_t manualEpoch, int programOneBased) noexcept
    {
        return (programOneBased >= 1 && programOneBased <= 4)
            ? (static_cast<std::uint64_t>(manualEpoch) << 3)
                | static_cast<std::uint64_t>(programOneBased) : 0;
    }
    inline bool unpack(std::uint64_t packet, std::uint32_t latestManualEpoch,
                       int& zeroBasedProgram) noexcept
    {
        if (packet == 0 || (packet >> 3) != latestManualEpoch) return false;
        const auto slot = static_cast<int>(packet & 7u);
        if (slot < 1 || slot > 4) return false;
        zeroBasedProgram = slot - 1;
        return true;
    }
}
