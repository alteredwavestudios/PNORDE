// ============================================================================
// PnordeChordNaming.h — NON-DESTRUCTIVE chord names for the GUI (C++17 only)
// ============================================================================
// WHAT IT DOES
// Analysis takes *sounding* notes and never changes stored MIDI or playback.
// No allocations or costly searching are permitted in processBlock(): call
// this only from the GUI/message thread. Ambiguous chords retain an N fallback.
// Symbols are UTF-8, converted to juce::String::fromUTF8 by the editor.
//
// WHO USES IT
//   The names in the CHORD lane and in the chord window (chordLabelForStep in PluginEditor.cpp), PnordeChordArrows.h.
// HOW TO CHANGE IT
//   What a set of notes is called: the table in detect(). The first line that fits best wins.
// ============================================================================
#pragma once
#include "PnordeChordTransform.h"
#include "PnordeScales.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <string>

namespace PnordeChordNaming
{
constexpr unsigned bit(int semitone) noexcept { return 1u << semitone; }
constexpr unsigned mask(std::initializer_list<int> intervals) noexcept
{
    unsigned result = 0;
    for (int n : intervals) result |= bit(n);
    return result;
}
struct Pattern
{
    unsigned intervals;
    const char* suffix;
    int rank;
    bool omitFifth = false; // for jazz voicings with an implied perfect fifth
};
// Exact patterns precede the limited omission rule. Keep naming conservative:
// we never invent absent thirds, sevenths or extensions. A C13 symbol means a
// dominant 7th + 13th; it does NOT require every lower extension to be voiced.
constexpr Pattern patterns[] = {
    {mask({0,4,7}), "", 85}, {mask({0,3,7}), "m", 85},
    {mask({0,3,6}), "°", 86}, {mask({0,4,8}), "+", 86},
    {mask({0,5,7}), "sus4", 82}, {mask({0,2,7}), "sus2", 82},
    {mask({0,4,7,11}), "Δ7", 100, true},
    {mask({0,3,7,10}), "m7", 100, true},
    {mask({0,4,7,10}), "7", 103, true},
    {mask({0,3,7,11}), "mΔ7", 100, true},
    {mask({0,3,6,10}), "ø7", 104},
    {mask({0,3,6,9}), "°7", 104},
    {mask({0,4,8,10}), "+7", 102},
    {mask({0,4,8,11}), "+Δ7", 102},
    {mask({0,4,7,9}), "6", 92},
    {mask({0,3,7,9}), "m6", 92},
    {mask({0,2,4,7,9}), "6/9", 109},
    {mask({0,2,3,7,9}), "m6/9", 109},
    {mask({0,2,4,7}), "add9", 90},
    {mask({0,2,3,7}), "madd9", 90},
    {mask({0,4,5,7}), "add11", 85},
    {mask({0,2,5,7,10}), "9sus4", 110},
    {mask({0,5,7,10}), "7sus4", 104},
    {mask({0,2,7,10}), "7sus2", 101},
    {mask({0,2,4,7,10}), "9", 118, true},
    {mask({0,2,3,7,10}), "m9", 118, true},
    {mask({0,2,4,7,11}), "Δ9", 118, true},
    {mask({0,2,3,7,11}), "mΔ9", 118, true},
    {mask({0,1,4,7,10}), "7♭9", 120, true},
    {mask({0,1,4,6,7,10}), "7♭9♯11", 126, true},
    {mask({0,1,4,7,8,10}), "7♭9♭13", 126, true},
    {mask({0,3,4,7,8,10}), "7♯9♭13", 126, true},
    {mask({0,3,4,6,7,10}), "7♯9♯11", 126, true},
    {mask({0,3,4,7,10}), "7♯9", 120, true},
    {mask({0,4,6,7,10}), "7♯11", 120, true},
    {mask({0,4,7,8,10}), "7♭13", 120, true},
    {mask({0,1,3,4,6,10}), "7alt", 128},
    {mask({0,1,3,4,8,10}), "7alt", 128},
    {mask({0,2,4,5,7,10}), "11", 122, true},
    {mask({0,2,3,5,7,10}), "m11", 122, true},
    {mask({0,2,4,5,7,11}), "Δ11", 122, true},
    {mask({0,2,4,7,9,10}), "13", 130, true},
    {mask({0,2,3,7,9,10}), "m13", 130, true},
    {mask({0,2,4,7,9,11}), "Δ13", 130, true},
    {mask({0,2,4,5,7,9,10}), "13", 131, true},
    {mask({0,2,3,5,7,9,10}), "m13", 131, true},
    {mask({0,2,4,5,7,9,11}), "Δ13", 131, true},
    // Jazz shorthand when the ninth is omitted but 7th + 13th are voiced.
    {mask({0,4,7,9,10}), "13", 118, true},
    {mask({0,3,7,9,10}), "m13", 118, true},
};
struct Result
{
    std::string compact;
    std::string full;
    bool recognised = false;
    bool micro = false;
    // A suggestion only: rootless jazz voicings are inherently ambiguous.
    std::string alternative = {};
};
inline const char* pcName(int pc, bool flats) noexcept
{
    static constexpr const char* sharp[] = {"C","C♯","D","D♯","E","F","F♯","G","G♯","A","A♯","B"};
    static constexpr const char* flat[] = {"C","D♭","D","E♭","E","F","G♭","G","A♭","A","B♭","B"};
    return flats ? flat[pc] : sharp[pc];
}
// The best name for these notes. Not sure = recognised is false, and the notes themselves are shown.
inline Result detect(const int* midiNotes, int count, bool microtonal = false)
{
    Result result;
    if (microtonal)
    {
        result.compact = "MIC";
        result.full = "Microtonal scale/voicing (MIC)";
        result.micro = true;
        return result;
    }
    if (count <= 0 || midiNotes == nullptr) return {"OFF", "No recorded notes", false, false};
    unsigned pcs = 0;
    int bass = 128;
    for (int i = 0; i < count; ++i)
    {
        if (midiNotes[i] < 0 || midiNotes[i] > 127) continue;
        pcs |= bit(midiNotes[i] % 12);
        bass = std::min(bass, midiNotes[i]);
    }
    int distinct = 0;
    for (int n=0;n<12;++n) distinct += (pcs & bit(n)) ? 1 : 0;
    const std::string fallback = std::to_string(count) + "N";
    if (distinct < 3 || bass == 128)
        return {fallback,"Not enough distinct pitches to identify a chord",false,false};
    int best = -100000;
    int bestRoot = -1;
    const Pattern* bestPattern = nullptr;
    for (int root=0;root<12;++root)
    {
        if (!(pcs & bit(root))) continue; // Don't invent a missing root.
        unsigned relative = 0;
        for (int n=0;n<12;++n) if (pcs & bit(n)) relative |= bit((n-root+12)%12);
        for (const auto& pattern : patterns)
        {
            const bool exact = relative == pattern.intervals;
            const bool omittedFifth = pattern.omitFifth &&
                (pattern.intervals & bit(7)) &&
                (relative == (pattern.intervals & ~bit(7)));
            if (!exact && !omittedFifth) continue;
            // A genuine lowest ROOT with an identifiable third + seventh is
            // stronger evidence than a symmetric upper-structure interpretation.
            // Not absolute: an inversion with no credible bass-root pattern
            // still receives the correct slash-chord interpretation.
            const bool hasThird = (pattern.intervals & (bit(3)|bit(4))) != 0;
            const bool hasSeventh = (pattern.intervals & (bit(10)|bit(11))) != 0;
            const int bassBonus = root == bass%12 ?
                (hasThird && hasSeventh ? 60 : 28) : 0;
            const int rank = pattern.rank + bassBonus
                - (omittedFifth ? 13 : 0);
            if (rank > best)
            {
                best = rank;
                bestRoot = root;
                bestPattern = &pattern;
            }
        }
    }
    if (!bestPattern)
        return {fallback,"Ambiguous or non-tertian voicing ("+fallback+")",false,false};
    const int bassPc = bass%12;
    // A sensible enharmonic default without claiming to know an absent key:
    // common flat bass notes take flats; otherwise choose sharps.
    const bool flats = bassPc == 1 || bassPc == 3 || bassPc == 8 || bassPc == 10;
    std::string symbol = std::string(pcName(bestRoot, flats)) + bestPattern->suffix;
    if (bestRoot != bassPc) symbol += "/" + std::string(pcName(bassPc, flats));
    Result named {symbol, symbol + " (detected from sounding notes)", true, false};
    // Any complete diminished-seventh pitch-class set is also the upper
    // structure of FOUR different rootless dominant 7b9 chords. MIDI notes
    // alone cannot identify which missing root was intended. Show one plausible
    // alternative in the editor but never silently re-label the cell as fact.
    if (std::string(bestPattern->suffix) == "°7" && distinct == 4)
    {
        const int possibleRoot = (bassPc + 11) % 12;
        named.alternative = std::string(pcName(possibleRoot, flats)) + "7♭9 (rootless?)";
        named.full += "; possible " + named.alternative;
    }
    return named;
}
// The GUI derives the same transformed MIDI integer pitches as playback. It
// removes duplicate pitches created by scale quantisation and rejects notes
// shifted outside 0..127. The original stored chord is never touched.
struct PlaybackNotes
{
    std::array<int,12> notes{};
    int count = 0;
    bool micro = false;
};
// The notes of a chord as they are heard with this key, scale and octave.
inline PlaybackNotes sounding(const std::array<int,12>& recorded, int count,
    int semis, int octaves, bool followOctave, int octaveLane,
    bool followScale, int recordedKey, int currentKey, int scale) noexcept
{
    PlaybackNotes out;
    count = std::max(0,std::min(12,count));
    for (int i=0;i<count;++i)
    {
        int original = recorded[static_cast<std::size_t>(i)];
        int transformed = PnordeChordTransform::pitch(original,semis,octaves,
            followOctave,octaveLane,followScale,recordedKey,currentKey,scale);
        if (transformed < 0) continue;
        bool exists = false;
        for (int j=0;j<out.count;++j) exists |= out.notes[static_cast<std::size_t>(j)]==transformed;
        if (!exists) out.notes[static_cast<std::size_t>(out.count++)] = transformed;
        // Detect fractional tuning BEFORE the existing chord MIDI converter
        // rounds it. MIC is an honest indication of the requested scale, not
        // a claim that per-note microtonal bend is implemented yet.
        if (followScale && scale >= 32 && scale != 13)
        {
            const int shifted = original + semis + 12*octaves +
                (followOctave ? octaveLane*12 : 0) + currentKey-recordedKey;
            const int relative = shifted - currentKey;
            const int octave = static_cast<int>(std::floor(relative / 12.0));
            const int degree = relative - octave*12;
            const double exact = currentKey + octave*12 +
                PnordeRelativePitch::scaleRelativeSemitones(degree*10,scale);
            if (std::abs(exact-std::round(exact)) > 0.001) out.micro = true;
        }
    }
    return out;
}
} // namespace PnordeChordNaming
