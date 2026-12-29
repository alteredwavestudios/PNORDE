// ============================================================================
// PnordeCompositionEngine.h - a melody, and counting in scale degrees
// ============================================================================
// WHAT IT DOES
//   Phrase is a container for one generated melody (gates, pitches, octaves, velocities ...).
//   The functions below it translate "third note of the scale" into semitones.
// WHO USES IT
//   every generator: COMPOSITION (PnordeBand.h), RHYTHM and the EUCLIDEAN tab.
// HOW TO CHANGE IT
//   a new property of generated notes becomes one more array in Phrase.
// BE CAREFUL
//   the first 14 scales use the same tables as the PITCH lane, so a melody never sounds other notes than the lane shows.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once
#include "PnordeScales.h"
#include "PnordePatternLibrary.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

// The melody container and the scale-degree helpers every generator shares.
// (v0.10.0: the v0.6 recipe generators and "composition" list that also lived
// here had not been reachable from any menu since v0.6.35 and were removed.)
namespace PnordeCompositionEngine
{
constexpr int maxSteps = 128;
struct Phrase
{
    int length = 16;
    int scale = 1;
    std::array<bool,maxSteps> gates{};
    std::array<int,maxSteps> pitch{}, octave{}, velocity{}, duration{}, slide{}, pressure{};
};
inline int clamp(int v,int lo,int hi) noexcept {return std::max(lo,std::min(hi,v));}
// The first 13 legacy scales (indices 0..12) now use EXACTLY the same
// original note masks as the PITCH editor and MIDI playback. Do not change
// those masks to "fix" the generator: older songs depend on their meaning.
inline int degreeCount(int scale) noexcept
{
    scale = PnordeTunings::effective(scale);
    if (PnordeTunings::isTuned(scale)) return PnordeTunings::sizeOf(scale);
    if (scale >= 0 && scale < 13)
        return PnordeScales::legacyDegreeCount(scale);
    if (scale == 13) return 12; // FREE: no scale quantisation.
    if (scale == 29) return 6;
    if (scale >= 14 && scale < 22) return 5;
    if (scale == 27 || scale == 28) return 8;
    return 7;
}

// Convert a scale degree (e.g. "third note in Pelog") to a semitone offset.
// Positive and negative degrees may span octaves: -1 is the last note of the
// PREVIOUS octave. This preserves the previous octave arithmetic unchanged.
inline double degreeSemis(int scale,int degree) noexcept
{
    scale = PnordeTunings::effective(scale);
    const int n = degreeCount(scale);
    const int oct = degree >= 0 ? degree / n : (degree - n + 1) / n;
    const int d = degree - oct * n;
    if (PnordeTunings::isTuned(scale)) return oct * 12.0 + PnordeTunings::degreeSemitones(scale, d);
    if (scale >= 0 && scale < 13)
    {
        // No duplicate Bebop/Pelog arrays. The mask decides the notes.
        // This changes only the previously inconsistent newly-generated
        // phrases; saved cell pitches and their playback are untouched.
        return oct * 12.0 + PnordeScales::legacyDegreeSemitone(scale, d);
    }
    if (scale == 13) return oct * 12.0 + d; // FREE: chromatic generator.
    if (scale >= 14 && scale < 34)
    {
        const auto& s = PnordeScales::extras[static_cast<size_t>(scale - 14)];
        return oct * 12.0 + s.offsetsTenths[static_cast<size_t>(d)] / 10.0;
    }
    // Preserve the old major-scale fallback for an unsupported index.
    static constexpr int major[7] = {0,2,4,5,7,9,11};
    return oct * 12.0 + major[d];
}

// Turn a generated musical interval into two editable cells: PITCH and
// OCTAVE. IMPORTANT: 'semis' is relative to the key, not absolute C.
//
// Older versions added 'key' here, meaning the saved cells already included
// key transposition. Our new playback adds the key ONCE, at note generation.
// Therefore generated patterns must now save the original interval only.
// The 'key' argument is retained for compatibility with existing calls.
inline void encodePitch(double semis,int key,int& pitch,int& octave) noexcept
{
    (void) key;
    const double target=semis;
    octave=clamp(static_cast<int>(std::floor((target+6.0)/12.0)),-4,4);
    pitch=clamp(static_cast<int>(std::lround((target-12.0*octave)*10.0)),-120,120);
}
}
