// ============================================================================
// PnordeChordVolume.h - the VOLUME of the chords, for BOTH (v0.20.0)
// ============================================================================
// WHAT IT DOES
//   Turns the loudness of a finished note (its MIDI velocity) up or down, the way a fader on a mixing
//   desk does it: the whole strum gets quieter or louder, and everything inside it stays as it was -
//   the accents, the light up-strokes, the human touch.
//
// WHO USES IT
//   PluginProcessor.cpp   the very last step before a chord note leaves PNORDE (CHORD PLAY: OWN CLOCK)
//   PnordeMidiExport.h    PLAY in COMPOSITION, so that it sounds like the song
//   PnordeChordFader.h    the slider in the header of the CHORD lane
//
// HOW IT WORKS
//   Nothing that is stored changes: not the strums, not the velocities. The volume is one number in the
//   song (0..150 %, 100 = as it always was) and is only used on the way out. So going back to an old
//   volume gives back exactly the old notes.
//
//   Quieter (below 100 %): every velocity times the same number. Synths turn velocity into loudness
//   roughly as a square, so "times 0.5" is about 12 dB less for a loud note AND for a soft one: the
//   distance between them, in dB, stays the same. That is what an audio fader does.
//
//   Louder (above 100 %): there is a ceiling, 127. Multiplying alone would push every loud note against it
//   and the accents would be gone. So the last part of the way bends:
//        out = k * v / (1 + (k - 1) * (v / 127)^2)
//   Soft notes get nearly all of k, a 127 stays 127, and a louder note always stays the louder one.
//
//   0 % is silence: no note is sent at all (a velocity of 0 would be a note-off, and 1 can still be heard).
//
// HOW TO CHANGE IT
//   how far it goes: `highest`. Stay below 200, or loud notes would become softer than less loud ones.
//
// BE CAREFUL
//   Runs on the audio thread: no memory, no locks. `asBefore` has to give back every velocity unchanged,
//   because songs that were made before v0.20.0 have no volume and must sound the same.
// ============================================================================
#pragma once
#include <cmath>

struct PnordeChordVolume
{
    static constexpr int silent = 0, asBefore = 100, highest = 150;
    // The velocity to send for a note that was played with `velocity`. 0 = send no note.
    static int apply(int velocity, int percent) noexcept
    {
        if (velocity <= 0 || percent <= silent) return 0;
        if (percent == asBefore) return velocity;
        const double k = (percent > highest ? highest : percent) / 100.0, v = velocity > 127 ? 127.0 : velocity, part = v / 127.0;
        const double out = k < 1.0 ? v * k : k * v / (1.0 + (k - 1.0) * part * part);
        const int note = static_cast<int>(std::lround(out));
        return note < 1 ? 1 : note > 127 ? 127 : note;
    }
    // About how much louder or quieter that is on most synths, in dB.
    static double decibels(int percent) noexcept { return percent <= silent ? -100.0 : 40.0 * std::log10(percent / 100.0); }
};
