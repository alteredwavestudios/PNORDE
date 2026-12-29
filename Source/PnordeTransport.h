// ============================================================================
// PnordeTransport.h - what makes PNORDE play: the DAW, its own button, or a key you hold   (v0.25.1)
// ============================================================================
// WHAT IT DOES
//   Until now PNORDE played when the DAW played, and never otherwise. Two switches in the bottom row change that:
//     WITH DAW ONLY  on (normal): exactly as before.
//                    off: PNORDE can ALSO play by itself. While the DAW plays it stays in time with it, as always. While
//                    the DAW stands still, the play button starts PNORDE's own clock, in the tempo of the DAW.
//     HOLD A KEY     on: it plays only while a key of your MIDI keyboard is down. With the DAW running, the sequence
//                    comes in on the grid of the song. With WITH DAW ONLY off, a key alone is enough to start it.
// WHO USES IT
//   PluginProcessor.cpp: transportNow() answers "are we playing, and where?" for the whole engine. Nothing else asks the
//   DAW. playPiece() watches the keys. PnordeFooter.inl has the buttons.
// HOW IT WORKS
//   Both switches off/normal = 0 = the answer of the DAW goes through untouched, so old songs play as they always did.
//   The own clock is one number (beats), counted up by the samples of every block.
//   "Playing by itself" is never saved. A song that opens is silent until you press play.
// HOW TO CHANGE IT
//   a new switch gets the next free bit. Then PnordeLimits.h ("PnordePlayback") has to allow the higher number.
// BE CAREFUL
//   the audio thread uses all of this: no memory, no locks. A clip that is dragged out (renderTwin) ignores both switches.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once
#include <array>
#include <cmath>
#include <cstdint>

struct PnordeTransport
{
    // ---- the two switches, saved as one number ----------------------------------
    enum Switch : int { alsoAlone = 1, whileKeyIsDown = 2, allSwitches = 3 };

    // Who makes it play right now?
    enum Source : int { nobody = 0, daw = 1, itself = 2 };

    // ---- the keys that are down -------------------------------------------------
    // One bit for every MIDI channel, so the same key on two channels counts twice.
    struct Keys
    {
        std::array<std::uint16_t, 128> down {};
        int count = 0;
        bool fresh = false;                                  // was one pressed since the DAW stopped?
        void press(int note, int channel) noexcept
        {
            auto& k = down[static_cast<std::size_t>(note & 127)];
            const auto bit = static_cast<std::uint16_t>(1u << ((channel - 1) & 15));
            if ((k & bit) == 0) { k = static_cast<std::uint16_t>(k | bit); ++count; }
            fresh = true;
        }
        void release(int note, int channel) noexcept
        {
            auto& k = down[static_cast<std::size_t>(note & 127)];
            const auto bit = static_cast<std::uint16_t>(1u << ((channel - 1) & 15));
            if ((k & bit) != 0) { k = static_cast<std::uint16_t>(k & ~bit); --count; }
        }
        void clear() noexcept { down.fill(0); count = 0; fresh = false; }
        bool any() const noexcept { return count > 0; }
    };

    // ---- HOLD A KEY while the DAW plays: how far is the sequence behind the grid of the song? -------
    // Nobody presses a key exactly on a 1/16. The first note comes at once, and then the clock catches up (or waits)
    // for the blink of an eye until the sequence is on the grid. song and sequence are beats.
    static double behindTheSong(double song, double sequence, double line) noexcept
    {
        const double apart = song - sequence;
        if (!std::isfinite(apart) || !(line > 0.0)) return 0.0;
        return apart - std::round(apart / line) * line;
    }
};
