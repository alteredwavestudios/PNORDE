// ============================================================================
// PnordeChordTransform.h - a chord in another key, scale or octave, just for playing
// ============================================================================
// WHAT IT DOES
//   pitch()        where one note of a chord lands with KEY, SCALE and GLOBAL OCTAVE
//   pitchExact()   the same with everything after the decimal point, for scales between the keys
// WHO USES IT
//   PluginProcessor.cpp when it plays a chord, PluginEditor.cpp when it shows one.
// BE CAREFUL
//   The notes in the song are never changed here. Runs on the audio thread: no memory, no locks, no files.
// ============================================================================
#pragma once
#include "PnordeRelativePitch.h"
#include <cmath>
namespace PnordeChordTransform
{
// MIDI output is bounded 0..127: return -1 instead of creating a clipped,
// potentially duplicated pitch when a chord is shifted out of the keyboard.
// v0.9.4: the EXACT pitch in semitones (maqam scales keep their fraction);
// -1.0 when out of range. pitch() below is this, rounded - unchanged.
inline double pitchExact(int original, int semis, int octaves, bool followOctave,
                         int octaveLane, bool followScale, int recordedKey,
                         int currentKey, int currentScale) noexcept
{
    if (original < 0 || original > 127) return -1.0;
    int note = original + semis + 12 * octaves;
    if (followOctave) note += 12 * octaveLane;
    double exact = note;
    // Chromatic has ALL twelve pitches, so following a key should not
    // transpose the recorded chord merely because the global key moved.
    // Explicit semitone/octave adjustments (above) are still respected.
    if (followScale && currentScale != 0)
    {
        const int diff = currentKey - recordedKey;
        note += diff;
        // Snap relative to the CURRENT key, not C. Preserve register.
        // The generic pitch quantizer limits input to +/-12; decompose into
        // an octave and a 0..11 degree before calling it.
        const int relative = note - currentKey;
        const int octave = static_cast<int>(std::floor(relative / 12.0));
        const int degree = relative - octave * 12;
        exact = currentKey + octave * 12
              + PnordeRelativePitch::scaleRelativeSemitones(degree * 10, currentScale);
    }
    return exact >= -0.5 && exact < 127.5 ? exact : -1.0;
}
inline int pitch(int original, int semis, int octaves, bool followOctave,
                 int octaveLane, bool followScale, int recordedKey,
                 int currentKey, int currentScale) noexcept
{
    const double exact = pitchExact(original, semis, octaves, followOctave, octaveLane,
                                    followScale, recordedKey, currentKey, currentScale);
    if (exact < 0.0) return -1;
    const int note = static_cast<int>(std::lround(exact));
    return note >= 0 && note <= 127 ? note : -1;
}
} // namespace PnordeChordTransform
