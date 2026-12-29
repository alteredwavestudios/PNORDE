// ============================================================================
// PnordeShapeBook.h - v0.15.0 the chord shapes every guitarist learns, and their names
// ============================================================================
// WHAT IT DOES
//   forms()       the movable shapes of the guitar: E shape, A shape, C shape, D shape, G shape ... for
//                 many kinds of chords. Slide one up the neck and it is another chord of the same kind.
//   nameOf()      what a player calls the shape in front of them: "A shape, fret 5", "open C shape",
//                 "drop 2", "1st inversion, close".
//   choices()     a chord in all shapes of the book that fit. THIS CHORD on the VOICES page lists them
//                 next to the ones PNORDE worked out itself.
//
// WHO USES IT
//   COMPOSITION: YOUR CHORDS (PnordeComposerYours.inl), THIS CHORD (PnordeComposerShapes.inl).
//   PNORDE's own way of choosing notes does NOT look in here, so older songs sound as they always did.
//
// THE NUMBERS
//   A form is written as on a chord chart, thickest string first: "x32010" is C major. x = not played.
//   The lowest note is always the root. Strings are E A D G B E, or tuned lower or higher all together,
//   or with a capo: what counts are the distances between them (5 5 5 4 5 half steps).
//   Drop 2: a chord with all its notes within one octave whose second highest note went down an octave.
//   Drop 3: the same with the third highest one.
//
// HOW TO CHANGE IT
//   another shape: a line in forms(). tests/test_v1500_theory.cpp checks that its notes ARE that chord.
// ============================================================================
#pragma once
#include "PnordeVoiceLeading.h"
#include <string>
#include <vector>

namespace PnordeShapeBook
{
using Chord = PnordeTheory::Chord;
using Voicing = PnordeVoiceLeading::Voicing;
using Q = PnordeChordBuilder::Quality;
using E = PnordeChordExtensions::Tension;
using Mask = PnordeChordExtensions::Mask;

struct Form { const char* letter; int quality; Mask tensions; bool power; const char* frets; };
inline const std::vector<Form>& forms()
{
    using PnordeTheory::plus;
    static const std::vector<Form> list {
        // the root on the thickest string
        { "E", int(Q::Major), 0, false, "022100" }, { "E", int(Q::Minor), 0, false, "022000" }, { "E", int(Q::Dominant7), 0, false, "020100" },
        { "E", int(Q::Major7), 0, false, "021100" }, { "E", int(Q::Minor7), 0, false, "020000" }, { "E", int(Q::MinorMajor7), 0, false, "021000" },
        { "E", int(Q::Major6), 0, false, "022120" }, { "E", int(Q::Minor6), 0, false, "022020" }, { "E", int(Q::Sus4), 0, false, "022200" },
        { "E", int(Q::Dominant7Sus4), 0, false, "020200" }, { "E", int(Q::Augmented), 0, false, "032110" }, { "E", int(Q::Major), 0, true, "022xxx" },
        { "E", int(Q::Major), plus(E::Nine), false, "022102" }, { "E", int(Q::Minor), plus(E::Nine), false, "022002" },
        { "E", int(Q::Dominant7), plus(E::Nine), false, "020102" }, { "E", int(Q::Minor7), plus(E::Nine), false, "020002" }, { "E", int(Q::Major7), plus(E::Nine), false, "021102" },
        { "E", int(Q::Dominant7), plus(E::Nine) | plus(E::Thirteen), false, "020122" }, { "E", int(Q::Dominant7), plus(E::Sharp9), false, "020103" }, { "E", int(Q::Dominant7), plus(E::Flat9), false, "020101" },
        // the same without the middle ones: what jazz guitarists play
        { "E", int(Q::Dominant7), 0, false, "0x010x" }, { "E", int(Q::Major7), 0, false, "0x110x" }, { "E", int(Q::Minor7), 0, false, "0x000x" },
        { "E", int(Q::Dominant7), 0, false, "0x01xx" }, { "E", int(Q::Major7), 0, false, "0x11xx" }, { "E", int(Q::Minor7), 0, false, "0x00xx" },
        { "E", int(Q::HalfDiminished7), 0, false, "1x110x" }, { "E", int(Q::Diminished7), 0, false, "1x010x" },
        // the root on the second string
        { "A", int(Q::Major), 0, false, "x02220" }, { "A", int(Q::Minor), 0, false, "x02210" }, { "A", int(Q::Dominant7), 0, false, "x02020" },
        { "A", int(Q::Major7), 0, false, "x02120" }, { "A", int(Q::Minor7), 0, false, "x02010" }, { "A", int(Q::MinorMajor7), 0, false, "x02110" },
        { "A", int(Q::Major6), 0, false, "x02222" }, { "A", int(Q::Minor6), 0, false, "x02212" }, { "A", int(Q::Sus2), 0, false, "x02200" },
        { "A", int(Q::Sus4), 0, false, "x02230" }, { "A", int(Q::Dominant7Sus4), 0, false, "x02030" }, { "A", int(Q::Major), 0, true, "x022xx" },
        { "A", int(Q::HalfDiminished7), 0, false, "x0101x" }, { "A", int(Q::Diminished7), 0, false, "x01212" }, { "A", int(Q::Diminished), 0, false, "x0121x" }, { "A", int(Q::Augmented), 0, false, "x03221" },
        { "A", int(Q::Dominant7), plus(E::Nine), false, "x32333" }, { "A", int(Q::Minor7), plus(E::Nine), false, "x3133x" }, { "A", int(Q::Major7), plus(E::Nine), false, "x3243x" },
        { "A", int(Q::Dominant7), plus(E::Sharp9), false, "x3234x" }, { "A", int(Q::Dominant7), plus(E::Flat9), false, "x3232x" }, { "A", int(Q::Major6), plus(E::Nine), false, "x32233" },
        { "A", int(Q::Dominant7), plus(E::Nine) | plus(E::Thirteen), false, "x32335" },
        // C, G, B, D and F, as you play them at the first frets
        { "C", int(Q::Major), 0, false, "x32010" }, { "C", int(Q::Dominant7), 0, false, "x32310" }, { "C", int(Q::Major7), 0, false, "x32000" },
        { "C", int(Q::Major), plus(E::Nine), false, "x32030" }, { "C", int(Q::Major6), 0, false, "x32210" },
        { "G", int(Q::Major), 0, false, "320003" }, { "G", int(Q::Major), 0, false, "320033" }, { "G", int(Q::Dominant7), 0, false, "320001" }, { "G", int(Q::Major7), 0, false, "320002" },
        { "G", int(Q::Major6), 0, false, "320000" }, { "G", int(Q::Sus4), 0, false, "330013" }, { "G", int(Q::Major), plus(E::Nine), false, "320203" }, { "G", int(Q::Major), 0, true, "3x0033" },
        { "B7", int(Q::Dominant7), 0, false, "x21202" }, { "F", int(Q::Major7), 0, false, "xx3210" },
        { "D", int(Q::Major), 0, false, "xx0232" }, { "D", int(Q::Minor), 0, false, "xx0231" }, { "D", int(Q::Dominant7), 0, false, "xx0212" },
        { "D", int(Q::Major7), 0, false, "xx0222" }, { "D", int(Q::Minor7), 0, false, "xx0211" }, { "D", int(Q::MinorMajor7), 0, false, "xx0221" },
        { "D", int(Q::Major6), 0, false, "xx0202" }, { "D", int(Q::Minor6), 0, false, "xx0201" }, { "D", int(Q::Sus2), 0, false, "xx0230" }, { "D", int(Q::Sus4), 0, false, "xx0233" },
        { "D", int(Q::Dominant7Sus4), 0, false, "xx0213" }, { "D", int(Q::Diminished7), 0, false, "xx0101" }, { "D", int(Q::HalfDiminished7), 0, false, "xx0111" },
        { "D", int(Q::Diminished), 0, false, "xx0131" }, { "D", int(Q::Augmented), 0, false, "xx0332" }, { "D", int(Q::Major), 0, true, "xx023x" } };
    return list;
}
// A form as fret numbers, -1 = not played.
inline std::array<int, 6> fretsOf(const Form& f) noexcept
{ std::array<int, 6> out {}; for (size_t s = 0; s < 6; ++s) out[s] = f.frets[s] == 'x' ? -1 : f.frets[s] - '0'; return out; }
// Are these six strings as far apart as on a normal guitar?
inline bool guitarStrings(const PnordeChordDiagram::Neck& k) noexcept
{
    static constexpr int apart[5] { 5, 5, 5, 4, 5 };
    if (k.strings != 6 || !k.frets) return false;
    for (size_t s = 0; s < 5; ++s) if (k.open[s + 1] - k.open[s] != apart[s]) return false;
    return true;
}
// Drop 2 or drop 3: 0 = neither. (Four different notes.)
inline int drop(const Voicing& v) noexcept
{
    if (v.count != 4) return 0;
    const int a = v.notes[0], b = v.notes[1], c = v.notes[2], d = v.notes[3], up = a + 12;      // the dropped note, back in its place
    if (b == c || d - b >= 12) return 0;
    return c < up && up < d ? 2 : b < up && up < c ? 3 : 0;
}
// The form of the book that this grip is, or nullptr. `at` = how many frets it was moved up.
inline const Form* formOf(const Chord& chord, const Voicing& v, int& at) noexcept
{
    if (!v.strings || !v.board.valid || !v.board.exact || v.board.instrument != PnordeChordDiagram::guitar || !guitarStrings(v.board.neck)) return nullptr;
    for (const auto& f : forms())
    {
        if (f.power != chord.power || (!f.power && (f.quality != chord.quality || f.tensions != chord.tensions))) continue;
        const auto frets = fretsOf(f);
        int moved = -99; bool same = true;
        for (size_t s = 0; s < 6 && same; ++s)
        {
            const int now = v.board.fret[s];
            if ((now < 0) != (frets[s] < 0)) { same = false; break; }
            if (now < 0) continue;
            if (moved == -99) moved = now - frets[s];
            same = now - frets[s] == moved;
        }
        if (same && moved >= 0) { at = moved; return &f; }
    }
    return nullptr;
}
// What a player calls this shape.
inline std::string nameOf(const Chord& chord, const Voicing& v)
{
    int at = 0;
    if (const auto* f = formOf(chord, v, at))
    {
        const bool open = std::string(f->frets).find('0') != std::string::npos;
        if (at == 0 && open) return std::string("open ") + f->letter + " shape";
        int low = 99; for (int fret : v.board.fret) if (fret > 0) low = std::min(low, fret);
        return std::string(f->letter) + " shape, fret " + std::to_string(low);
    }
    const int d = PnordeTheory::seventh(chord.quality) || chord.quality == int(Q::Major6) || chord.quality == int(Q::Minor6) ? drop(v) : 0;
    const auto plain = PnordeVoiceLeading::shapeName(chord, v);
    return d == 0 ? plain : v.strings ? "drop " + std::to_string(d) + ", " + plain : plain.substr(0, plain.find(',')) + ", drop " + std::to_string(d);
}
// The chord in every form of the book, as notes for this player. Only for a guitar with normal distances.
inline std::vector<Voicing> choices(const Chord& chord, const PnordeVoiceLeading::Player& who)
{
    std::vector<Voicing> out;
    const auto k = PnordeChordDiagram::neck(PnordeVoiceLeading::instrumentOf(who.performer), who.setup);
    if (PnordeVoiceLeading::instrumentOf(who.performer) != PnordeChordDiagram::guitar || !guitarStrings(k) || (chord.bass >= 0 && chord.bass != chord.root)) return out;
    for (const auto& f : forms())
    {
        if (f.power != chord.power || (!f.power && (f.quality != chord.quality || f.tensions != chord.tensions))) continue;
        const auto frets = fretsOf(f);
        size_t low = 0; while (low < 5 && frets[low] < 0) ++low;
        const int move = PnordeTheory::pc(chord.root - k.open[low] - frets[low]);
        std::array<int, 12> notes {}; int count = 0; bool fits = true;
        for (size_t s = 0; s < 6; ++s) if (frets[s] >= 0) { fits = fits && frets[s] + move <= 12; notes[static_cast<size_t>(count++)] = k.open[s] + frets[s] + move; }
        if (!fits) continue;
        std::sort(notes.begin(), notes.begin() + count);
        count = static_cast<int>(std::unique(notes.begin(), notes.begin() + count) - notes.begin());
        const auto v = PnordeVoiceLeading::ownNotes(notes.data(), count, who);
        if (v.board.valid && v.board.exact && std::none_of(out.begin(), out.end(), [&](const Voicing& o) { return o.same(v); })) out.push_back(v);
    }
    return out;
}
}
