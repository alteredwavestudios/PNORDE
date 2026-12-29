// ============================================================================
// PnordeChordBuilder.h -- simple, non-destructive MIDI chord construction.
// ============================================================================
// WHAT IT DOES
// This deliberately has NO dependency on JUCE. It is used by the GUI to
// generate notes, and by the offline unit tests to verify musical correctness.
// It is NOT called from the real-time audio callback.
//
// Vocabulary for beginners:
//   Pitch class: which of the 12 semitones (C through B) a note belongs to.
//   Interval: semitone distance above the selected root.
//   Inversion: moving the LOWEST chord tone up an octave, repeatedly.
//   Slash chord: a chord name with its lowest note shown after '/'.
// The generated notes always fit in MIDI 0..127, and are unique and ordered.
//
// WHO USES IT
//   The chord window, PnordeAdvancedVoicings.h, PnordeChordExtensions.h, PnordePiano.h.
// HOW TO CHANGE IT
//   A new kind of chord: its name in enum Quality and one line in recipes[], in the same order. How far each note is above the root: 4 = a major third.
// BE CAREFUL
//   Songs save the number of a kind of chord: new ones only before Count.
//   Never used from the audio thread.
// ============================================================================
#pragma once
#include <array>
#include <cstddef>
#include <string>

namespace PnordeChordBuilder
{
    constexpr int maxVoices = 12;
    enum class Quality : int {
        Major, Minor, Dominant7, Major7, Minor7, MinorMajor7,
        Major6, Minor6, Diminished, Diminished7, HalfDiminished7,
        Augmented, Sus2, Sus4, Dominant7Sus4, Count
    };
    struct Recipe
    {
        const char* name;
        const char* suffix;
        std::array<int, 4> intervals;
        int voices;
    };
    inline constexpr Recipe recipes[] = {
        {"Major",       "",      {{0,4,7,0}}, 3},
        {"Minor",       "m",     {{0,3,7,0}}, 3},
        {"Dominant 7",  "7",     {{0,4,7,10}},4},
        {"Major 7",     "Δ7",   {{0,4,7,11}},4},
        {"Minor 7",     "m7",    {{0,3,7,10}},4},
        {"Minor Maj 7", "mΔ7", {{0,3,7,11}},4},
        {"Major 6",     "6",     {{0,4,7,9}}, 4},
        {"Minor 6",     "m6",    {{0,3,7,9}}, 4},
        {"Diminished",  "°",     {{0,3,6,0}}, 3},
        {"Dim 7",      "°7",   {{0,3,6,9}}, 4},
        {"Half Dim 7", "ø7",   {{0,3,6,10}},4},
        {"Augmented",   "+",     {{0,4,8,0}}, 3},
        {"Sus 2",       "sus2",  {{0,2,7,0}}, 3},
        {"Sus 4",       "sus4",  {{0,5,7,0}}, 3},
        {"7 Sus 4",     "7sus4", {{0,5,7,10}},4}
    };
    static_assert(sizeof(recipes)/sizeof(recipes[0]) ==
                  static_cast<int>(Quality::Count), "Keep quality and recipe rows aligned");

    constexpr int qualityCount() noexcept { return static_cast<int>(Quality::Count); }
    constexpr bool validQuality(int quality) noexcept
    { return quality >= 0 && quality < qualityCount(); }
    constexpr int voicingCount(int quality) noexcept
    { return validQuality(quality) ? recipes[quality].voices : 0; }
    inline const char* rootName(int pitchClass) noexcept
    {
        static constexpr const char* spellings[] = {
            "C", "D♭", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"
        };
        return pitchClass >= 0 && pitchClass < 12 ? spellings[pitchClass] : "?";
    }
    inline const char* inversionName(int index) noexcept
    {
        static constexpr const char* names[] = {
            "Root position", "1st inversion", "2nd inversion", "3rd inversion"
        };
        return index >= 0 && index < 4 ? names[index] : "?";
    }
    struct Chord
    {
        std::array<int, maxVoices> notes {};
        int count = 0;
        std::string symbol;
        bool valid = false;
    };

    // MIDI 48 is C3. We start simple chords in the third octave and move
    // the bottom voice up by 12 semitones for each inversion. Crucially,
    // this constructs NEW notes; it never touches any recorded chord memory.
    inline Chord generate(int quality, int rootPitchClass, int inversion)
    {
        Chord result;
        result.notes.fill(-1);
        if (!validQuality(quality) || rootPitchClass < 0 || rootPitchClass >= 12 ||
            inversion < 0 || inversion >= voicingCount(quality)) return result;
        const auto& recipe = recipes[quality];
        for (int i = 0; i < recipe.voices; ++i)
            result.notes[static_cast<size_t>(i)] =
                48 + rootPitchClass + recipe.intervals[static_cast<size_t>(i)];
        // Move each bottom voice above the current highest note to produce
        // true ascending inversions. The initial array is sorted by interval.
        for (int i = 0; i < inversion; ++i)
        {
            const int moved = result.notes[0] + 12;
            for (int v = 0; v < recipe.voices - 1; ++v)
                result.notes[static_cast<size_t>(v)] = result.notes[static_cast<size_t>(v+1)];
            result.notes[static_cast<size_t>(recipe.voices-1)] = moved;
        }
        result.count = recipe.voices;
        result.symbol = std::string(rootName(rootPitchClass)) + recipe.suffix;
        if (inversion > 0 && result.notes[0] % 12 != rootPitchClass)
            result.symbol += std::string("/") + rootName(result.notes[0] % 12);
        result.valid = true;
        return result;
    }
}
