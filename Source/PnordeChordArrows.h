// ============================================================================
// PnordeChordArrows.h - v0.14.0 the arrows on a chord: semitone, scale, octave
// ============================================================================
// WHAT IT DOES
//   Moves ONE chord, and finds out how this player would hold the new one:
//     SEMITONE  the same kind of chord, a half step up or down        Cmaj7 -> C#maj7
//     SCALE     every note one step up or down in the scale           Cmaj7 -> Dm7 -> Em7
//               A chord with notes from outside the scale moves into it first.
//     OCTAVE    the same notes, 12 half steps higher or lower
//   After SEMITONE and SCALE the notes are chosen again (SMOOTH): a shape this player can
//   hold, close to the chord before and the chord after. It always goes the way of the arrow:
//   up sounds higher, down sounds lower. SAME SHAPE keeps the grip and slides it.
//
// WHO USES IT
//   PnordeLaneArrows.inl (the CHORD lane) and PnordeComposerPanel.inl (COMPOSITION). The
//   little strip with the arrows is PnordeChordStrip.inl.
//
// HOW IT WORKS
//   scaleMove()  which chord comes next in the scale: move every note, then nameOf() reads
//                which chord that is. No name for it? Then the ordinary chord of that step.
//   Walk         remembers where the walk began. Cmaj9 gets plain on E (Em7), because its ninth
//                does not fit there, and is a maj9 again on F. It also finds the way back.
//   reread()     the name of a chord after you moved one of its notes (v0.23.1, the VOICES page)
//   move()       the new chord and its notes. SMOOTH takes the list of shapes that the VOICES
//                page uses (PnordeVoiceLeading::candidates) and picks the cheapest one.
//
// HOW TO CHANGE IT
//   * what counts as "the smoothest": the prices in smoothest().
//   * how far down and up a chord may go: lowestNote, highestNote.
//
// BE CAREFUL
//   move() never changes a neighbour. It answers ok = false only when there is nothing left in
//   that direction (OCTAVE at the end of the instrument).
//
// No JUCE. Runs on the editor's thread only (it allocates).
// ============================================================================
#pragma once
#include "PnordeVoiceLeading.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <initializer_list>

// The arrows on a chord.
namespace PnordeChordArrows
{
using PnordeTheory::Chord;
using PnordeTheory::pc;
using PnordeVoiceLeading::Player;
using PnordeVoiceLeading::Voicing;
using Q = PnordeChordBuilder::Quality;
using E = PnordeChordExtensions::Tension;
enum Kind { semitone = 0, scaleStep, octave, kindCount };
constexpr int lowestNote = 21, highestNote = 108;       // the keys of a piano

// ---- reading chords ----------------------------------------------------------------------------
// Which chord has exactly these notes (a set of 12 bits) with this root? false = none that has a name.
inline bool nameOf(int notes, int root, Chord& out)
{
    const int in = PnordeTheory::turned(notes, 12 - root);                  // the same set, counted from the root
    if (!(in & 1)) return false;
    if (in == 0x81) { out = { root, int(Q::Major), 0, true, -1 }; return true; }     // root and fifth: a power chord
    bool found = false; int fewest = 99;
    for (int q = 0; q < int(Q::Count); ++q)
        for (const auto fifth : { E::Count, E::Flat5, E::Sharp5 })           // plain, or an altered fifth
        {
            PnordeTheory::Mask t = fifth == E::Count ? 0 : PnordeTheory::plus(fifth);
            if (!PnordeChordExtensions::valid(q, t)) continue;
            const int own = PnordeTheory::notesOf({ 0, q, t, false, -1 });
            if ((in & own) != own) continue;
            const int more = in & ~own;                                      // what is left are colour notes
            if (more != 0 && (q == int(Q::Sus2) || q == int(Q::Sus4))) continue;      // their names would hide it
            static constexpr std::pair<int, E> colours[] { { 1, E::Flat9 }, { 2, E::Nine }, { 3, E::Sharp9 }, { 5, E::Eleven }, { 6, E::Sharp11 }, { 8, E::Flat13 }, { 9, E::Thirteen } };
            for (const auto& [step, colour] : colours) if (more >> step & 1) t |= PnordeTheory::plus(colour);
            const Chord c { root, q, t, false, -1 };
            if (!PnordeTheory::valid(c) || PnordeTheory::notesOf(c) != notes) continue;
            const int size = PnordeTheory::countNotes(static_cast<int>(t));
            if (size < fewest) { fewest = size; out = c; found = true; }
        }
    return found;
}
// Which chord do these notes make? The lowest one counts as the root if it can be; else the chord
// gets it as its bass (C/E). false = PNORDE has no name for it.
inline bool readChord(const int* notes, int count, Chord& out)
{
    if (count < 2) return false;
    int set = 0;
    for (int i = 0; i < count; ++i) set |= 1 << pc(notes[i]);
    const int low = pc(*std::min_element(notes, notes + count));
    if (nameOf(set, low, out)) return true;
    for (int root : PnordeTheory::listNotes(set, low)) if (nameOf(set, root, out) && !out.power) { out.bass = low; return true; }
    // A note of its own under a whole chord (C/D).
    const int above = set & ~(1 << low);
    for (int root : PnordeTheory::listNotes(above, low)) if (nameOf(above, root, out) && !out.power) { out.bass = low; return true; }
    return false;
}

// v0.23.1: a note of this chord was moved, added or taken away by hand. What is the chord called now?
//   Nothing from outside, and only a root or a fifth went missing: it keeps its name (players leave those out).
//   Else: the same root if that gives a name, then any chord that has exactly these notes, then one whose fifth is
//   left out. When nothing fits: the nearest one, and exact = false.
// `was` with the notes `before`, now the notes `now`. A bass that nobody touched is not written after a slash.
inline Chord reread(const Chord& was, const int* before, int countBefore, const int* now, int count, bool* exact = nullptr)
{
    if (exact != nullptr) *exact = true;
    if (count < 2 || countBefore < 1) return was;
    const auto setOf = [](const int* n, int size) { int set = 0; for (int i = 0; i < size; ++i) set |= 1 << pc(n[i]); return set; };
    const int old = setOf(before, countBefore), set = setOf(now, count), own = PnordeTheory::notesOf(was);
    const int lowBefore = pc(*std::min_element(before, before + countBefore)), low = pc(*std::min_element(now, now + count));
    if (set == old) return was;
    const int loose = 1 << was.root | 1 << pc(was.root + 7), lost = own & old & ~set;
    if ((set & ~own) == 0 && (lost & ~loose) == 0) return was;
    const auto withBass = [&](Chord c)
    {
        c.bass = low == c.root ? -1 : c.root == was.root && low == lowBefore ? was.bass : low;
        return c;
    };
    Chord out;
    // The same root: as it sounds, or with what was missing before anyway. Another chord with exactly these notes. The
    // same root with a fifth nobody plays.
    const int silent = own & ~old & loose;
    const auto stays = [&](int more) { return ((set | more) >> was.root & 1) != 0 && nameOf(set | more, was.root, out); };
    if (stays(0) || (silent != 0 && stays(silent))) return withBass(out);
    if (readChord(now, count, out)) return out;
    if (stays(1 << pc(was.root + 7))) return withBass(out);
    for (const int root : PnordeTheory::listNotes(set, low)) if (nameOf(set | 1 << pc(root + 7), root, out) && !out.power) return withBass(out);
    // Nothing has these notes. The nearest: every note that is not in the chord counts most, then thirds and sevenths nobody plays.
    if (exact != nullptr) *exact = false;
    Chord best = was; int least = 1 << 20;
    auto roots = PnordeTheory::listNotes(set, low); roots.insert(roots.begin(), was.root);
    for (const int root : roots)
        for (int q = 0; q < int(Q::Count); ++q)
        {
            Chord c { root, q, 0, false, -1 };
            const int plain = PnordeTheory::notesOf(c), in = PnordeTheory::turned(set & ~plain, 12 - root);
            static constexpr std::pair<int, E> colours[] { { 2, E::Nine }, { 5, E::Eleven }, { 9, E::Thirteen }, { 6, E::Sharp11 }, { 1, E::Flat9 }, { 3, E::Sharp9 }, { 8, E::Flat13 } };
            for (const auto& [step, colour] : colours) if (in >> step & 1) { Chord x = c; x.tensions |= PnordeTheory::plus(colour); if (PnordeTheory::valid(x)) c = x; }
            c = withBass(c);
            const int its = PnordeTheory::notesOf(c), silentNow = its & ~set;
            const int price = PnordeTheory::countNotes(set & ~its) * 6 + PnordeTheory::countNotes(silentNow & ~(1 << root | 1 << pc(root + 7))) * 4 + PnordeTheory::countNotes(silentNow) + (root != was.root ? 2 : 0) + (c.bass >= 0 ? 1 : 0);
            if (price < least) { least = price; best = c; }
        }
    return best;
}

// ---- walking in a scale ----------------------------------------------------------------------------
// The scale for chords: seven notes. Pentatonic, chromatic, free: the everyday scale around it.
inline int chordScale(int notes, int key)
{
    const int own = PnordeTheory::turned(notes, 12 - pc(key));
    return PnordeTheory::turned(own == 0xfff || (own >> 4 & 1) ? 0xab5 : 0x5ad, key);
}
// The next note of the scale above (by = 1) or below (by = -1). Works for a MIDI note and for 0..11.
inline int nextNote(int note, int scale, int by)
{
    by = by > 0 ? 1 : -1;
    for (int k = 1; k <= 12; ++k) if (scale >> pc(note + by * k) & 1) return note + by * k;
    return note + by;
}
// Where one note of a chord goes, `steps` steps along. tidyFirst: the chord has notes from outside,
// only those move, and only onto the next note of the scale.
inline int walked(int note, int scale, int steps, bool tidyFirst)
{
    if (tidyFirst) return scale >> pc(note) & 1 ? note : nextNote(note, scale, steps);
    for (int k = std::abs(steps); k > 0; --k) note = nextNote(note, scale, steps > 0 ? 1 : -1);
    return note;
}

namespace detail
{
// The chord a scale has on this note, as rich as `like`.
inline Chord stacked(const Chord& like, int root, int scale)
{
    const auto has = [&](int step) { return (scale >> pc(root + step) & 1) != 0; };
    const bool wasSus = !like.power && (like.quality == int(Q::Sus2) || like.quality == int(Q::Sus4) || like.quality == int(Q::Dominant7Sus4));
    const bool rich = PnordeTheory::seventh(like.quality) || like.quality == int(Q::Major6) || like.quality == int(Q::Minor6);
    Chord c { root, int(Q::Major), 0, false, -1 };
    if (wasSus && has(7) && has(5)) c.quality = rich && has(10) ? int(Q::Dominant7Sus4) : int(Q::Sus4);
    else if (wasSus && has(7) && has(2)) c.quality = int(Q::Sus2);
    else
    {
        const bool major = has(4), minor = has(3) && !major;
        if (minor) c.quality = has(7) ? (rich ? has(10) ? int(Q::Minor7) : has(11) ? int(Q::MinorMajor7) : int(Q::Minor) : int(Q::Minor))
                                      : has(6) ? (rich ? has(10) ? int(Q::HalfDiminished7) : has(9) ? int(Q::Diminished7) : int(Q::Diminished) : int(Q::Diminished)) : int(Q::Minor);
        else if (major) c.quality = has(7) ? (rich ? has(11) ? int(Q::Major7) : has(10) ? int(Q::Dominant7) : int(Q::Major) : int(Q::Major)) : has(8) ? int(Q::Augmented) : rich && has(10) ? int(Q::Dominant7) : int(Q::Major);
        else c.quality = has(5) ? int(Q::Sus4) : int(Q::Sus2);
    }
    // Its colour notes come along when the scale has them there.
    const auto also = [&](E t) { Chord x = c; x.tensions |= PnordeTheory::plus(t); if (PnordeTheory::valid(x)) c = x; };
    const auto had = [&](std::initializer_list<E> list) { for (const E t : list) if (like.tensions & PnordeTheory::plus(t)) return true; return false; };
    if (had({ E::Flat9, E::Nine, E::Sharp9 }) && has(2)) also(E::Nine);
    if (had({ E::Eleven, E::Sharp11 })) { if (has(5)) also(E::Eleven); if (has(6) && has(4)) also(E::Sharp11); }
    if (had({ E::Flat13, E::Thirteen }) && has(9)) also(E::Thirteen);
    return c;
}
}
inline bool hasThird(const Chord& c) noexcept { return !c.power && c.quality != int(Q::Sus2) && c.quality != int(Q::Sus4) && c.quality != int(Q::Dominant7Sus4); }
// Has the chord notes from outside these ones?
inline bool isOutside(const Chord& c, int notes)
{ return c.power ? !(notes >> c.root & 1) || (c.bass >= 0 && !(notes >> c.bass & 1)) : (PnordeTheory::notesOf(c) & ~notes) != 0; }
namespace detail
{
// The chord `steps` steps along these notes. ordinary: a chord without a name becomes the plain chord
// of that step. Without it: false, unless the chord stays one of the same kind.
inline bool stepIn(const Chord& c, int notes, int steps, bool ordinary, Chord& out)
{
    const int low = c.bass >= 0 ? c.bass : c.root;
    const bool tidy = isOutside(c, notes);                                   // first into the scale
    const auto to = [&](int note) { return pc(walked(note, notes, steps, tidy)); };
    const int root = to(c.root), bass = to(low);
    const auto withBass = [&](Chord made) { made.bass = bass == made.root ? -1 : bass; return made; };
    if (c.power) { out = c; out.root = root; if (c.bass >= 0) out = withBass(out); return ordinary; }      // the root walks, the fifth goes along
    const int own = PnordeTheory::notesOf({ c.root, c.quality, c.tensions, false, -1 });
    int set = 0;
    for (int n = 0; n < 12; ++n) if (own >> n & 1) set |= 1 << to(n);
    Chord made;
    if (nameOf(set, root, made) && (ordinary || (hasThird(made) == hasThird(c) && PnordeTheory::countNotes(set) == PnordeTheory::countNotes(own)))) { out = withBass(made); return true; }
    if (!ordinary) return false;
    // Without colour notes it may be a well-known chord turned round: C6 -> Dm6 -> Cmaj7/E.
    if (c.tensions == 0) for (int other : PnordeTheory::listNotes(set, root)) if (nameOf(set, other, made) && !made.power && made.tensions == 0) { out = withBass(made); return true; }
    out = stacked(c, root, notes);
    if (c.bass >= 0) out = withBass(out);
    return true;
}
}
// The notes this chord walks along. A scale of seven notes: its own. Others (whole tone, diminished,
// blues ...) only when every step gives a chord of the same kind; else the everyday scale around it.
inline int pathOf(const Chord& c, int key, int scale)
{
    const int size = PnordeTheory::countNotes(scale);
    if (size == 7) return scale;
    bool good = size >= 6 && size < 12 && !c.power && !isOutside(c, scale);
    Chord x;
    for (int k = 1; good && k < size; ++k) good = detail::stepIn(c, scale, k, false, x);
    return good ? scale : chordScale(scale, key);
}
// The chord some steps further in the scale (`by` = 1: the next one). `scale` = its notes
// (PnordeTheory::scaleNotes).
inline Chord scaleMove(const Chord& c, int key, int scale, int by)
{ Chord out = c; detail::stepIn(c, pathOf(c, key, scale), by, true, out); return out; }
// Where a walk through the scale began. `place` = which chord of the song it is about.
struct Walk { int place = -1, key = 0, scale = 0, steps = 0; Chord from, now; };
// One more step of the walk (a new one, when the chord is not where the last step left it).
inline Chord walkOn(Walk& w, const Chord& c, int place, int key, int scale, int by)
{
    if (w.place != place || w.key != key || w.scale != scale || !(w.now == c)) w = { place, key, scale, 0, c, c };
    if (isOutside(w.from, pathOf(w.from, key, scale))) { const auto in = scaleMove(c, key, scale, by); w = { place, key, scale, 0, in, in }; return in; }
    w.steps += by;
    if (w.steps % 84 == 0) w.steps = 0;
    w.now = w.steps == 0 ? w.from : scaleMove(w.from, key, scale, w.steps);
    return w.now;
}

// ---- finding the notes -------------------------------------------------------------------------------
// How high a chord sounds: the middle of its notes.
inline double height(const Voicing& v) noexcept
{ double sum = 0.0; for (int i = 0; i < v.count; ++i) sum += v.notes[static_cast<size_t>(i)]; return v.count > 0 ? sum / v.count : 0.0; }

// What the arrows need to know about the place of the chord.
struct Around
{
    int key = 0;                             // 0..11
    int scale = 0xfff;                       // the notes of the scale (PnordeTheory::scaleNotes)
    Player who;
    const Voicing* before = nullptr;         // the chords next to it, nullptr = none
    const Voicing* after = nullptr;
    bool sameShape = false;                  // SAME SHAPE instead of SMOOTH
    Walk* walk = nullptr;                    // where the walk through the scale began, and ...
    int place = 0;                           // ... which chord this is
};
struct Answer
{
    bool ok = false;                         // false: nothing left in this direction
    bool named = false;                      // is `chord` a chord PNORDE knows?
    bool slid = false;                       // the old notes were moved just as they are
    Chord chord;
    Voicing voicing;
};
namespace detail
{
inline bool inRange(const Voicing& v) noexcept { return v.count > 0 && v.low() >= lowestNote && v.top() <= highestNote; }
// Every note of `v` really belongs to the chord.
inline bool belongs(const Voicing& v, const Chord& c) noexcept
{ const int notes = PnordeTheory::notesOf(c); for (int i = 0; i < v.count; ++i) if (!(notes >> pc(v.notes[static_cast<size_t>(i)]) & 1)) return false; return v.count > 1; }
// The best shape of `chord`: near `wanted` in height, smooth to its neighbours, and going the
// way of the arrow. Nothing goes that way any more (the end of the neck)? Then the best of all.
inline Voicing smoothest(const Chord& chord, const Voicing& now, double wanted, int by, const Around& at, double atLeast)
{
    Voicing best; double least = 1.0e9;
    const double here = height(now);
    for (const auto& shape : PnordeVoiceLeading::shapes(chord, at.who, at.before, at.after))
    {
        const auto& v = shape.voicing;
        if (!inRange(v)) continue;
        const double up = (height(v) - here) * by;
        double price = shape.price + 1.3 * std::abs(height(v) - wanted) + 0.8 * PnordeVoiceLeading::edge(now, v).travel;
        if (up < atLeast) price += 60.0 + (up < 0.0 ? -up * 2.0 : 0.0);      // would sound the wrong way round
        if ((v.top() - now.top()) * by < 0) price += 9.0;                    // the ear follows the top note ...
        if ((v.low() - now.low()) * by < 0) price += 5.0;                    // ... and the bass
        if (price < least) { least = price; best = v; }
    }
    return best;
}
}
// The arrow itself. `known` = the chord these notes belong to, nullptr = nobody knows (then its notes
// just move). `now` = what it plays now. by = 1 up, -1 down.
inline Answer move(const Chord* known, const Voicing& now, int kind, int by, const Around& at)
{
    Answer a;
    if (now.count < 1 || by == 0) return a;
    by = by > 0 ? 1 : -1;
    const int notesOfScale = known != nullptr ? pathOf(*known, at.key, at.scale) : PnordeTheory::countNotes(at.scale) >= 6 && at.scale != 0xfff ? at.scale : chordScale(at.scale, at.key);
    // 1. every note on its own way
    bool outside = false;
    for (int i = 0; i < now.count; ++i) outside = outside || !(notesOfScale >> pc(now.notes[static_cast<size_t>(i)]) & 1);
    std::array<int, 12> notes {};
    for (int i = 0; i < now.count; ++i)
    {
        const int n = now.notes[static_cast<size_t>(i)];
        notes[static_cast<size_t>(i)] = kind == octave ? n + 12 * by : kind == semitone ? n + by : walked(n, notesOfScale, by, outside);
    }
    std::sort(notes.begin(), notes.begin() + now.count);
    const int count = static_cast<int>(std::unique(notes.begin(), notes.begin() + now.count) - notes.begin());
    Voicing slid = PnordeVoiceLeading::ownNotes(notes.data(), count, at.who);
    // 2. which chord it is now
    if (known != nullptr)
    {
        a.named = true;
        a.chord = kind == octave ? *known : kind == semitone ? PnordeTheory::moved(*known, by)
                : at.walk != nullptr ? walkOn(*at.walk, *known, at.place, at.key, at.scale, by) : scaleMove(*known, at.key, at.scale, by);
    }
    // A grip that was never possible for this player does not have to become one.
    const bool holds = PnordeVoiceLeading::playable(slid, at.who) || !PnordeVoiceLeading::playable(now, at.who);
    if (!a.named)
    {
        a.voicing = slid; a.slid = true; a.ok = detail::inRange(slid);
        return a;
    }
    if (kind == octave)
    {
        if (detail::inRange(slid) && holds) { a.voicing = slid; a.slid = true; a.ok = true; return a; }
        const auto v = detail::smoothest(a.chord, now, height(now) + 12.0 * by, by, at, 2.5);
        a.ok = v.count > 0 && (height(v) - height(now)) * by >= 2.5;                      // else: the end of the instrument
        a.voicing = v;
        return a;
    }
    if (at.sameShape && detail::inRange(slid) && holds && detail::belongs(slid, a.chord)) { a.voicing = slid; a.slid = true; a.ok = true; return a; }
    a.voicing = detail::smoothest(a.chord, now, height(slid), by, at, 0.2);
    if (a.voicing.count == 0) { a.voicing = slid; a.slid = true; }                      // no shape at all: the notes as they are
    a.ok = detail::inRange(a.voicing);
    return a;
}
}
