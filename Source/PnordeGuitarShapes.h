// ============================================================================
// PnordeGuitarShapes.h - real guitar chord shapes (PNORDE v0.9.1)
// ============================================================================
// WHAT IT DOES
//   The Guitar comp / Guitar shell voicings used to search for "any notes of
//   the chord, one per string". The result was playable, but often not what a
//   guitarist would actually play - especially with extensions (9, 11, 13 ...).
//
//   Now they start from a database of the shapes guitarists really use:
//   the CAGED shapes (E, A, D, C and G forms), the movable barre chords, and
//   the jazz "root on the 6th / 5th string" voicings and shells. Each shape is
//   moved up the neck to the chord's root.
//
//   Extensions are then added the way a guitarist does it - by moving one
//   finger, not by stacking notes:
//     9   replaces a doubled root (or the 5th)      e.g. C9  = x3233x
//     11  replaces the 3rd (so it doesn't clash)    e.g. C11 = x3333x
//     13  replaces the 5th, usually on the top      e.g. G13 = 3x3455
//     b9 / #9 / #11 / b13 / b5 / #5 the same way    e.g. C7#9 = x3234x
//   The bass note stays the root, the 3rd and 7th are kept, and the shape has
//   to fit under four fingers within a few frets. Shapes on the lower frets
//   (and open chords) are preferred.
//
//   This header is pure C++17 and runs on the GUI thread only.
//
// HOW TO ADD A SHAPE
//   One line in shapes(): kind of chord, the string with the root (0 = low E), and the fret of
//   every string counted from the root (X = not played). true = a small shape for comping.
//
// WHO USES IT
//   PnordeAdvancedVoicings.h (Guitar comp, Guitar shell) and PnordeChordDiagram.h.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cmath>

namespace PnordeGuitarShapes
{
// Standard tuning, low E string first.
constexpr std::array<int, 6> tuning { 40, 45, 50, 55, 59, 64 };
constexpr int X = -99;   // muted string

// Quality numbers follow PnordeChordBuilder::Quality.
enum Q { Maj = 0, Min, Dom7, Maj7, Min7, MinMaj7, Maj6, Min6, Dim, Dim7, HalfDim7, Aug, Sus2, Sus4, Dom7Sus4, QCount };

struct Shape
{
    int quality;
    int rootString;              // 0 = low E, 1 = A, 2 = D
    std::array<int, 6> offset;   // fret relative to the root fret, X = muted
    bool shell;                  // sparse comping shape (Guitar shell)
    const char* name;
};

inline const Shape* shapes(int& count) noexcept
{
    static const Shape table[] {
        // ---- Major --------------------------------------------------------
        { Maj, 0, { 0, 2, 2, 1, 0, 0 }, false, "E shape" },
        { Maj, 1, { X, 0, 2, 2, 2, 0 }, false, "A shape" },
        { Maj, 2, { X, X, 0, 2, 3, 2 }, false, "D shape" },
        { Maj, 1, { X, 0, -1, -3, -2, -3 }, false, "C shape" },
        { Maj, 0, { 0, -1, -3, -3, -3, 0 }, false, "G shape" },
        { Maj, 2, { X, X, 0, 2, 3, 2 }, true, "D-shape triad" },
        { Maj, 1, { X, 0, 2, 2, 2, X }, true, "A-shape triad" },
        // ---- Minor --------------------------------------------------------
        { Min, 0, { 0, 2, 2, 0, 0, 0 }, false, "Em shape" },
        { Min, 1, { X, 0, 2, 2, 1, 0 }, false, "Am shape" },
        { Min, 2, { X, X, 0, 2, 3, 1 }, false, "Dm shape" },
        { Min, 2, { X, X, 0, 2, 3, 1 }, true, "Dm-shape triad" },
        { Min, 1, { X, 0, 2, 2, 1, X }, true, "Am-shape triad" },
        // ---- Dominant 7 -------------------------------------------------------
        { Dom7, 0, { 0, 2, 0, 1, 0, 0 }, false, "E7 shape" },
        { Dom7, 0, { 0, 2, 2, 1, 3, 0 }, false, "E7 shape (7th on B string)" },
        { Dom7, 1, { X, 0, 2, 0, 2, 0 }, false, "A7 shape" },
        { Dom7, 1, { X, 0, 2, 2, 2, 3 }, false, "A7 shape (7th on top)" },
        { Dom7, 2, { X, X, 0, 2, 1, 2 }, false, "D7 shape" },
        { Dom7, 1, { X, 0, -1, 0, -2, -3 }, false, "C7 shape" },
        { Dom7, 0, { 0, X, 0, 1, 0, X }, false, "jazz 7, root on 6th" },
        { Dom7, 1, { X, 0, 2, 0, 2, X }, false, "jazz 7, root on 5th" },
        { Dom7, 0, { 0, X, 0, 1, X, X }, true, "shell R-b7-3 (6th)" },
        { Dom7, 1, { X, 0, -1, 0, X, X }, true, "shell R-3-b7 (5th)" },
        // ---- Major 7 ------------------------------------------------------------
        { Maj7, 0, { 0, 2, 1, 1, 0, 0 }, false, "Emaj7 shape" },
        { Maj7, 0, { 0, X, 1, 1, 0, X }, false, "jazz maj7, root on 6th" },
        { Maj7, 1, { X, 0, 2, 1, 2, 0 }, false, "Amaj7 shape" },
        { Maj7, 2, { X, X, 0, 2, 2, 2 }, false, "Dmaj7 shape" },
        { Maj7, 1, { X, 0, -1, -3, -3, -3 }, false, "Cmaj7 shape" },
        { Maj7, 0, { 0, X, 1, 1, X, X }, true, "shell R-7-3 (6th)" },
        { Maj7, 1, { X, 0, -1, 1, X, X }, true, "shell R-3-7 (5th)" },
        // ---- Minor 7 ------------------------------------------------------------
        { Min7, 0, { 0, 2, 0, 0, 0, 0 }, false, "Em7 shape" },
        { Min7, 0, { 0, X, 0, 0, 0, X }, false, "jazz m7, root on 6th" },
        { Min7, 1, { X, 0, 2, 0, 1, 0 }, false, "Am7 shape" },
        { Min7, 2, { X, X, 0, 2, 1, 1 }, false, "Dm7 shape" },
        { Min7, 0, { 0, X, 0, 0, X, X }, true, "shell R-b7-b3 (6th)" },
        { Min7, 1, { X, 0, -2, 0, X, X }, true, "shell R-b3-b7 (5th)" },
        // ---- Minor-major 7 ------------------------------------------------------
        { MinMaj7, 0, { 0, X, 1, 0, 0, X }, false, "jazz m(maj7), root on 6th" },
        { MinMaj7, 1, { X, 0, 2, 1, 1, 0 }, false, "Am(maj7) shape" },
        { MinMaj7, 2, { X, X, 0, 2, 2, 1 }, false, "Dm(maj7) shape" },
        { MinMaj7, 0, { 0, X, 1, 0, X, X }, true, "shell R-7-b3 (6th)" },
        { MinMaj7, 1, { X, 0, -2, 1, X, X }, true, "shell R-b3-7 (5th)" },
        // ---- 6 -------------------------------------------------------------------
        { Maj6, 0, { 0, X, -1, 1, 0, X }, false, "jazz 6, root on 6th" },
        { Maj6, 1, { X, 0, 2, 2, 2, 2 }, false, "A6 shape" },
        { Maj6, 2, { X, X, 0, 2, 0, 2 }, false, "D6 shape" },
        { Maj6, 0, { 0, -1, -3, -3, -3, -3 }, false, "G6 shape" },
        { Maj6, 0, { 0, X, -1, 1, X, X }, true, "shell R-6-3 (6th)" },
        { Maj6, 1, { X, 0, -1, -1, X, X }, true, "shell R-3-6 (5th)" },
        // ---- Minor 6 ---------------------------------------------------------------
        { Min6, 0, { 0, X, -1, 0, 0, X }, false, "jazz m6, root on 6th" },
        { Min6, 1, { X, 0, 2, 2, 1, 2 }, false, "Am6 shape" },
        { Min6, 2, { X, X, 0, 2, 0, 1 }, false, "Dm6 shape" },
        { Min6, 0, { 0, X, -1, 0, X, X }, true, "shell R-6-b3 (6th)" },
        { Min6, 1, { X, 0, -2, -1, X, X }, true, "shell R-b3-6 (5th)" },
        // ---- Diminished triad ------------------------------------------------------
        { Dim, 0, { 0, 1, 2, 0, X, X }, false, "dim, root on 6th" },
        { Dim, 1, { X, 0, 1, 2, 1, X }, false, "dim, root on 5th" },
        { Dim, 2, { X, X, 0, 1, 3, 1 }, false, "dim, root on 4th" },
        { Dim, 2, { X, X, 0, 1, 3, 1 }, true, "dim triad" },
        // ---- Diminished 7 ----------------------------------------------------------
        { Dim7, 0, { 0, X, -1, 0, -1, X }, false, "dim7, root on 6th" },
        { Dim7, 1, { X, 0, 1, -1, 1, X }, false, "dim7, root on 5th" },
        { Dim7, 2, { X, X, 0, 1, 0, 1 }, false, "dim7, root on 4th" },
        { Dim7, 0, { 0, X, -1, 0, X, X }, true, "shell R-bb7-b3 (6th)" },
        // ---- Half-diminished (m7b5) -----------------------------------------------
        { HalfDim7, 0, { 0, X, 0, 0, -1, X }, false, "m7b5, root on 6th" },
        { HalfDim7, 1, { X, 0, 1, 0, 1, X }, false, "m7b5, root on 5th" },
        { HalfDim7, 2, { X, X, 0, 1, 1, 1 }, false, "m7b5, root on 4th" },
        { HalfDim7, 0, { 0, X, 0, 0, -1, X }, true, "shell m7b5 (6th)" },
        // ---- Augmented --------------------------------------------------------------
        { Aug, 1, { X, 0, -1, -2, -2, -3 }, false, "C+ shape" },
        { Aug, 0, { 0, X, 2, 1, 1, 0 }, false, "E+ shape" },
        { Aug, 2, { X, X, 0, 3, 3, 2 }, false, "D+ shape" },
        { Aug, 2, { X, X, 0, 3, 3, 2 }, true, "aug triad" },
        // ---- Sus2 / Sus4 / 7sus4 -------------------------------------------------
        { Sus2, 1, { X, 0, 2, 2, 0, 0 }, false, "Asus2 shape" },
        { Sus2, 2, { X, X, 0, 2, 3, 0 }, false, "Dsus2 shape" },
        { Sus2, 1, { X, 0, 2, 2, 0, X }, true, "sus2 triad" },
        { Sus4, 0, { 0, 2, 2, 2, 0, 0 }, false, "Esus4 shape" },
        { Sus4, 1, { X, 0, 2, 2, 3, 0 }, false, "Asus4 shape" },
        { Sus4, 2, { X, X, 0, 2, 3, 3 }, false, "Dsus4 shape" },
        { Sus4, 2, { X, X, 0, 2, 3, 3 }, true, "sus4 triad" },
        { Dom7Sus4, 0, { 0, 2, 0, 2, 0, 0 }, false, "E7sus4 shape" },
        { Dom7Sus4, 1, { X, 0, 2, 0, 3, 0 }, false, "A7sus4 shape" },
        { Dom7Sus4, 2, { X, X, 0, 2, 1, 3 }, false, "D7sus4 shape" },
        { Dom7Sus4, 1, { X, 0, 0, 0, X, X }, true, "shell R-4-b7 (5th)" },
        { Dom7Sus4, 0, { 0, X, 0, 2, X, X }, true, "shell R-b7-4 (6th)" },
    };
    count = static_cast<int>(sizeof(table) / sizeof(table[0]));
    return table;
}

// Interval masks (bit n = n semitones above the root).
inline int maskOf(const int* intervals, int count) noexcept
{
    int m = 0;
    for (int i = 0; i < count; ++i) m |= 1 << (((intervals[i] % 12) + 12) % 12);
    return m;
}

struct Result
{
    bool valid = false;
    std::array<int, 6> frets { X, X, X, X, X, X };
    std::array<int, 6> notes {};
    int count = 0;
    int score = -100000;
    const char* shapeName = "";
};

namespace detail
{
inline int intervalOn(int string, int fret, int root) noexcept
{
    return (((tuning[static_cast<size_t>(string)] + fret - root) % 12) + 12) % 12;
}
// Four fingers, a barre counts as one finger, span at most 4 frets.
inline bool playable(const std::array<int, 6>& f, int& span) noexcept
{
    int lo = 99, hi = -1, fretted = 0;
    for (int fret : f) if (fret > 0) { lo = std::min(lo, fret); hi = std::max(hi, fret); ++fretted; }
    span = hi < 0 ? 0 : hi - lo;
    if (span > 4) return false;
    int atLowest = 0;
    for (int fret : f) if (fret > 0 && fret == lo) ++atLowest;
    const int fingers = atLowest >= 2 ? fretted - atLowest + 1 : fretted;
    if (fingers > 4) return false;
    for (int fret : f) if (fret != X && (fret < 0 || fret > 17)) return false;
    return true;
}
}

// Voice a chord on guitar.
//   root      pitch class 0..11
//   quality   PnordeChordBuilder::Quality
//   wanted    interval mask of every tone the chord asks for (with extensions)
//   shell     sparse comping voicings instead of full shapes
inline Result voice(int root, int quality, int wanted, bool shell) noexcept
{
    Result best;
    if (quality < 0 || quality >= QCount) return best;
    root = ((root % 12) + 12) % 12;
    // The chord's base tones, by quality.
    static const int baseIntervals[QCount][4] {
        { 0, 4, 7, -1 }, { 0, 3, 7, -1 }, { 0, 4, 7, 10 }, { 0, 4, 7, 11 }, { 0, 3, 7, 10 }, { 0, 3, 7, 11 },
        { 0, 4, 7, 9 }, { 0, 3, 7, 9 }, { 0, 3, 6, -1 }, { 0, 3, 6, 9 }, { 0, 3, 6, 10 }, { 0, 4, 8, -1 },
        { 0, 2, 7, -1 }, { 0, 5, 7, -1 }, { 0, 5, 7, 10 } };
    int base = 0;
    for (int v : baseIntervals[quality]) if (v >= 0) base |= 1 << v;
    const int third = (base >> 4 & 1) ? 4 : (base >> 3 & 1) ? 3 : (base >> 5 & 1) ? 5 : 2;
    // The "colour" tone that must stay: 7th, or the 6th of 6 / dim7 chords.
    const int seventh = (base >> 10 & 1) ? 10 : (base >> 11 & 1) ? 11 : (base >> 9 & 1) ? 9 : -1;
    // Extensions = wanted tones that are not part of the base chord.
    const int extensions = wanted & ~base & 0xFFF;
    // Natural extensions under a higher one are optional (G13 is played
    // without its 9 and 11; an 11 with a major 3rd is an "avoid" note).
    const bool has13 = (extensions >> 9) & 1, has11 = (extensions >> 5) & 1;
    int optional = 0;
    if (has13) optional |= (1 << 2) | (third != 4 ? (1 << 5) : 0);
    else if (has11 && third != 4) optional |= 1 << 2;
    // A natural 11 against a major 3rd is a minor 9th apart: under a 13 it is
    // simply left out (G13 = G-F-B-E, no C).
    const int avoid = (has13 && third == 4) ? (1 << 5) : 0;
    const int required = extensions & ~optional & ~avoid;
    // An 11 over a major 3rd replaces that 3rd (C11 = C-F-Bb-D, no E).
    const bool elevenReplacesThird = has11 && third == 4 && !has13;

    int shapeCount = 0;
    const Shape* table = shapes(shapeCount);
    for (int si = 0; si < shapeCount; ++si)
    {
        const Shape& sh = table[si];
        if (sh.quality != quality || sh.shell != shell) continue;
        const int rootFret0 = ((root - tuning[static_cast<size_t>(sh.rootString)]) % 12 + 12) % 12;
        for (int rootFret : { rootFret0, rootFret0 + 12 })
        {
            std::array<int, 6> frets {};
            bool ok = true;
            for (int s = 0; s < 6; ++s)
            {
                const int o = sh.offset[static_cast<size_t>(s)];
                frets[static_cast<size_t>(s)] = o == X ? X : rootFret + o;
                if (o != X && (frets[static_cast<size_t>(s)] < 0 || frets[static_cast<size_t>(s)] > 17)) ok = false;
            }
            if (!ok) continue;
            // Try every way of placing the extensions (each by moving one
            // finger on a replaceable string, or adding a muted string).
            std::array<int, 12> extList {};
            int extCount = 0;
            for (int e = 0; e < 12; ++e) if (((required | (extensions & optional)) >> e) & 1) extList[static_cast<size_t>(extCount++)] = e;
            const auto evaluate = [&](std::array<int, 6> f, int moves)
            {
                // An 11 that replaces the 3rd: any other string still holding
                // the 3rd is muted (the player lifts it / damps it).
                if (elevenReplacesThird)
                {
                    bool eleven = false;
                    int lowestString = -1;
                    for (int s = 0; s < 6; ++s)
                        if (f[static_cast<size_t>(s)] != X)
                        {
                            if (lowestString < 0) lowestString = s;
                            if (detail::intervalOn(s, f[static_cast<size_t>(s)], root) == 5) eleven = true;
                        }
                    if (eleven)
                        for (int s = lowestString + 1; s < 6; ++s)
                            if (f[static_cast<size_t>(s)] != X && detail::intervalOn(s, f[static_cast<size_t>(s)], root) == third)
                            { f[static_cast<size_t>(s)] = X; ++moves; }
                }
                int span = 0;
                if (!detail::playable(f, span)) return;
                int present = 0, sounding = 0, bass = -1, open = 0, maxFret = 0;
                std::array<int, 6> notes {};
                for (int s = 0; s < 6; ++s)
                {
                    const int fret = f[static_cast<size_t>(s)];
                    if (fret == X) continue;
                    const int note = tuning[static_cast<size_t>(s)] + fret;
                    for (int k = 0; k < sounding; ++k) if (notes[static_cast<size_t>(k)] == note) return;   // no unison doubles
                    notes[static_cast<size_t>(sounding++)] = note;
                    present |= 1 << detail::intervalOn(s, fret, root);
                    if (bass < 0) bass = detail::intervalOn(s, fret, root);
                    if (fret == 0) ++open;
                    maxFret = std::max(maxFret, fret);
                }
                if (sounding < (shell ? 3 : 3)) return;
                if ((present & ~wanted & 0xFFF) != 0) return;   // nothing outside the chord
                if ((present & avoid) != 0) return;
                int score = 0;
                for (int e = 0; e < 12; ++e)
                {
                    if (!((required >> e) & 1)) continue;
                    score += ((present >> e) & 1) ? 60 : -220;
                }
                for (int e = 0; e < 12; ++e)
                    if (((extensions & optional) >> e) & 1 && ((present >> e) & 1)) score += 12;
                if (elevenReplacesThird && ((present >> 5) & 1) && ((present >> third) & 1)) return;   // 3rd under the 11 clashes
                if ((present >> third) & 1) score += 30;
                else if (!(elevenReplacesThird && ((present >> 5) & 1))) score -= 80;
                if (seventh >= 0) score += ((present >> seventh) & 1) ? 26 : -70;
                if (present & 1) score += 10;
                if ((present >> 7) & 1 && (base >> 7) & 1) score += 3;
                if ((base >> 6) & 1) score += ((present >> 6) & 1) ? 20 : -60;   // dim / m7b5 need the b5
                if ((base >> 8) & 1) score += ((present >> 8) & 1) ? 20 : -60;   // aug needs the #5
                score += bass == 0 ? 25 : -45;
                // Tensions sit ABOVE the guide tones (3rd / 7th; the 11 when it
                // stands in for the 3rd). A 9 or #9 down in the bass is mud.
                {
                    const auto isGuide = [&](int interval)
                    { return interval == third || interval == seventh || (elevenReplacesThird && interval == 5); };
                    int lowestGuide = 999;
                    for (int k = 0; k < sounding; ++k)
                        if (isGuide(((notes[static_cast<size_t>(k)] - root) % 12 + 12) % 12))
                            lowestGuide = std::min(lowestGuide, notes[static_cast<size_t>(k)]);
                    for (int k = 0; k < sounding; ++k)
                    {
                        const int interval = ((notes[static_cast<size_t>(k)] - root) % 12 + 12) % 12;
                        if (((extensions >> interval) & 1) && !isGuide(interval) && notes[static_cast<size_t>(k)] < lowestGuide)
                            score -= 30;
                    }
                }
                // Extension chords are four-note grips more often than full barres.
                score += shell ? (sounding <= 4 ? 10 : -15 * (sounding - 4)) : (extensions != 0 ? 2 : 4) * sounding;
                score -= rootFret * 3;                     // stay near the nut / low positions
                score -= std::max(0, span - 2) * 4;
                score -= moves * 3;
                if (rootFret0 == rootFret && rootFret <= 3) score += open * 4;   // open chords are lovely
                if (maxFret > 14) score -= 10;
                if (score > best.score)
                {
                    best.valid = true;
                    best.score = score;
                    best.frets = f;
                    best.count = sounding;
                    std::sort(notes.begin(), notes.begin() + sounding);
                    best.notes = notes;
                    best.shapeName = sh.name;
                }
            };
            // Depth-first over extensions (at most 4, usually 1-2).
            const auto place = [&](auto&& self, std::array<int, 6> f, int index, int moves) -> void
            {
                if (index == extCount) { evaluate(f, moves); return; }
                const int e = extList[static_cast<size_t>(index)];
                // Already there?
                for (int s = 0; s < 6; ++s)
                    if (f[static_cast<size_t>(s)] != X && detail::intervalOn(s, f[static_cast<size_t>(s)], root) == e)
                    { self(self, f, index + 1, moves); return; }
                const bool isOptional = (optional >> e) & 1;
                if (isOptional) self(self, f, index + 1, moves);   // may also simply be left out
                int lowest = -1;
                for (int s = 0; s < 6; ++s) if (f[static_cast<size_t>(s)] != X) { lowest = s; break; }
                int counts[12] {};
                for (int s = 0; s < 6; ++s)
                    if (f[static_cast<size_t>(s)] != X) ++counts[detail::intervalOn(s, f[static_cast<size_t>(s)], root)];
                for (int s = 0; s < 6; ++s)
                {
                    const int fret = f[static_cast<size_t>(s)];
                    if (s == lowest) continue;   // the bass stays
                    if (fret == X)
                    {
                        // Add on a muted string above the bass, near the shape.
                        if (s < lowest) continue;
                        int lo = 99, hi = 0;
                        for (int k = 0; k < 6; ++k) if (f[static_cast<size_t>(k)] > 0) { lo = std::min(lo, f[static_cast<size_t>(k)]); hi = std::max(hi, f[static_cast<size_t>(k)]); }
                        if (lo == 99) lo = hi = 0;
                        for (int candidate = std::max(0, hi - 4); candidate <= lo + 4; ++candidate)
                            if (detail::intervalOn(s, candidate, root) == e)
                            {
                                auto next = f; next[static_cast<size_t>(s)] = candidate;
                                self(self, next, index + 1, moves + 1);
                            }
                        continue;
                    }
                    const int i = detail::intervalOn(s, fret, root);
                    // Which tones may give way: a doubled tone, the root (not in
                    // the bass), the plain 5th - or the 3rd, only for an 11.
                    const bool replaceable = counts[i] > 1 || i == 0 || (i == 7 && ((base >> 7) & 1))
                        || (i == third && e == 5 && elevenReplacesThird);
                    if (!replaceable) continue;
                    int d = ((e - i) % 12 + 12) % 12;
                    if (d > 6) d -= 12;
                    if (std::abs(d) > 4 || fret + d < 0) continue;
                    auto next = f; next[static_cast<size_t>(s)] = fret + d;
                    self(self, next, index + 1, moves + 1);
                }
            };
            place(place, frets, 0, 0);
        }
    }
    return best;
}
}
