// ============================================================================
// PnordeBass.h - v0.17.0 the BASS lane: notes that follow your chords
// ============================================================================
// WHAT IT DOES
//   A bass line is a row of cells, like every other lane. But a cell does not hold a note, it holds
//   a PART TO PLAY: "the root", "the fifth", "half a step below the root that comes next". Which note
//   that is gets decided at the moment it sounds, from the chord that sounds then. So a bass line
//   stays right when you change, move or replace your chords.
//
// WHO USES IT
//   PluginProcessor.cpp        plays the lane (Player::process), sample for sample
//   PnordeBassPanel.inl        draws it: listen() asks the SAME Player what it would play, so the picture,
//                              PLAY and DRAG BASS cannot differ
//   PnordeBassLines.h          writes lines (the ideas of the BASS tab)
//
// HOW IT WORKS
//   Harmony      what a bass player needs to know about a chord: its root, a bass note of its own (C/E),
//                and how far away its second, third ... seventh are
//   noteFor()    part + chord + chord that comes next -> MIDI note. Everything sits just above `lowest`:
//                the root is the first one from there upwards, the other parts are counted up from it.
//   Player       walks through time: a cell begins, a note ends, a chord changes under a long note
//                (then the note moves to the root of the new chord at that moment)
//
// HOW TO CHANGE IT
//   a new part to play     its name at the END of enum Role (before roleCount), a line in noteFor(),
//                          a letter in PnordeBassLines.h if the ideas shall use it
//
// BE CAREFUL
//   * Cells are saved in songs as numbers (pack). Never reorder enum Role, never move the bits.
//   * Player runs on the audio thread: no memory, no locks, no JUCE, and every loop has an end.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================
#pragma once
#include "PnordeSwing.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace PnordeBass
{
constexpr int maxCells = 128;

// ---- cells ---------------------------------------------------------------------------------------
enum Role
{
    rest = 0,       // silence
    hold,           // the note before goes on
    root,           // the root of the chord, or its own bass note (the E of C/E)
    second, third, fourth, fifth, sixth, seventh,      // counted up from the root, as this chord has them
    keyNote,        // the key note, whatever the chord is
    nextRoot,       // the root of the chord that comes next, early
    halfBelow,      // half a step below the next root ...
    halfAbove,      // ... or above it: they lead into the new chord
    stepBelow,      // the same with the nearest note of the scale
    stepAbove,
    plainRoot,      // the root, also when the chord has a bass note of its own
    roleCount
};
struct Cell
{
    int role = rest;
    int octave = 0;         // -1, 0, 1 or 2 octaves away
    int strength = 100;     // how hard, 1..127
    int length = 90;        // how much of its last step it sounds, 1..100 %
};
// Bits 0-4 role, 5-6 octave, 7-13 strength, 14-20 length. A zero means "the normal value", so a rest is 0.
inline int pack(const Cell& c) noexcept
{
    if (c.role <= rest || c.role >= roleCount) return 0;
    if (c.role == hold) return hold;
    const int octave = c.octave < 0 ? 3 : std::min(c.octave, 2), strength = std::clamp(c.strength, 1, 127), length = std::clamp(c.length, 1, 100);
    return c.role | octave << 5 | (strength == 100 ? 0 : strength) << 7 | (length == 90 ? 0 : length) << 14;
}
inline Cell unpack(int packed) noexcept
{
    Cell c;
    if (packed <= 0) return c;
    c.role = packed & 31;
    if (c.role >= roleCount) return {};                  // written by a newer PNORDE: silence, not a wrong note
    const int octave = packed >> 5 & 3, strength = packed >> 7 & 127, length = packed >> 14 & 127;
    c.octave = octave == 3 ? -1 : octave;
    if (strength > 0) c.strength = strength;
    if (length > 0) c.length = std::min(length, 100);
    return c;
}
inline bool isNote(int packed) noexcept { const int r = packed > 0 ? packed & 31 : 0; return r > hold && r < roleCount; }
inline bool isHold(int packed) noexcept { return packed > 0 && (packed & 31) == hold; }

struct Lane
{
    std::array<int, maxCells> cells {};      // packed
    int length = 16;                         // cells
    double step = 0.25;                      // beats per cell
    int swing = PnordeSwing::straight;
    int lowest = 28;                         // the lowest note of the instrument: 28 = the low E of a bass

    int count() const noexcept { return std::clamp(length, 1, maxCells); }
    int at(std::int64_t tick) const noexcept
    { const std::int64_t n = count(); return cells[static_cast<size_t>((tick % n + n) % n)]; }
    bool anyNote() const noexcept
    { for (int i = 0; i < count(); ++i) if (isNote(cells[static_cast<size_t>(i)])) return true; return false; }
};

// ---- chords ----------------------------------------------------------------------------------------
inline int pc(int note) noexcept { return ((note % 12) + 12) % 12; }

// What a bass player needs to know about a chord. root = -1: there is no chord.
struct Harmony
{
    int root = -1, bass = -1;                                                        // 0..11; bass = -1: the root
    int second = 2, third = 4, fourth = 5, fifth = 7, sixth = 9, seventh = 10;       // half steps above the root
    bool operator==(const Harmony& o) const noexcept
    { return root == o.root && bass == o.bass && second == o.second && third == o.third && fourth == o.fourth && fifth == o.fifth && sixth == o.sixth && seventh == o.seventh; }
    bool operator!=(const Harmony& o) const noexcept { return !(*this == o); }
};

// The parts of a chord whose root is known. `notes` and `scale` are sets of 12 bits (bit 0 = C). What the
// chord does not say (the seventh of a plain triad) comes from the scale of the song.
inline Harmony harmonyOf(int root, int notes, int scale, int bass = -1) noexcept
{
    root = pc(root);
    const auto turned = [root](int set) { return ((set >> root) | (set << (12 - root))) & 0xfff; };
    const int in = turned(notes & 0xfff), key = turned(scale & 0xfff);
    const auto has = [in](int step) { return (in >> step & 1) != 0; };
    const auto fits = [key](int step) { return (key >> step & 1) != 0; };
    Harmony h;
    h.root = root;
    h.bass = bass >= 0 && pc(bass) != root ? pc(bass) : -1;
    h.third = has(4) ? 4 : has(3) ? 3 : has(5) ? 5 : has(2) ? 2 : fits(4) || !fits(3) ? 4 : 3;          // a sus chord: the note it has instead
    h.fifth = has(7) ? 7 : has(6) ? 6 : has(8) ? 8 : 7;
    h.seventh = has(10) ? 10 : has(11) ? 11 : has(9) ? 9 : fits(10) || !fits(11) ? 10 : 11;             // a sixth chord: its sixth
    h.second = has(2) ? 2 : has(1) ? 1 : fits(2) || !fits(1) ? 2 : 1;
    h.fourth = has(5) ? 5 : has(6) && has(7) ? 6 : fits(5) || !fits(6) ? 5 : 6;
    h.sixth = has(9) ? 9 : has(8) && has(7) ? 8 : fits(9) || !fits(8) ? 9 : 8;
    return h;
}
// The root of a handful of notes nobody named: the note under which most of the others make sense. The lowest
// note gets a head start, because that is where players put the root. 0..11, or -1 for no notes.
inline int rootOf(int notes, int lowestPc) noexcept
{
    int best = -1, most = -1000;
    for (int r = 0; r < 12; ++r)
    {
        if (!(notes >> r & 1)) continue;
        const int in = ((notes >> r) | (notes << (12 - r))) & 0xfff;
        const auto has = [in](int step) { return (in >> step & 1) != 0; };
        int s = 0;
        s += has(7) ? 8 : has(3) && has(6) ? 5 : has(4) && has(8) ? 1 : has(4) && has(10) ? 0 : -4;      // a fifth of any kind
        s += has(4) ? 8 : has(3) ? 6 : has(7) && has(5) ? 4 : has(7) && has(2) ? 3 : 0;          // a third, or sus
        s += has(10) ? 3 : has(11) ? 2 : has(9) ? -1 : 0;                                           // a seventh; C6 is rather Am7
        if (has(1) && !(has(4) && has(10))) s -= 6;                                              // a flat nine only fits dominant chords
        if (has(8) && has(7) && !(has(4) && has(10))) s -= 5;                                    // that fifth and sixth: rather another root
        if (has(3) && has(4) && !has(10)) s -= 3;
        if (has(10) && has(11)) s -= 3;
        if (has(6) && has(7) && has(3)) s -= 3;
        if (r == lowestPc) s += 6;
        if (s > most) { most = s; best = r; }
    }
    return best;
}

// ---- from a part to a note ---------------------------------------------------------------------------
// The first `pitch class` from the lowest note upwards.
inline int place(int pitchClass, int lowest) noexcept { return lowest + pc(pitchClass - lowest); }
struct Tonality { int key = 0, scale = 0xfff; };          // the key note, and the notes of the scale (12 bits, bit 0 = C)

// Which MIDI note is this cell now? `next` is the chord under the NEXT bass note. arrived = the chord has
// changed since the note began: then it moves to the new root (only the key note stays where it is).
inline int noteFor(const Cell& c, const Harmony& chord, const Harmony& next, const Tonality& song, int lowest, bool arrived = false) noexcept
{
    lowest = std::clamp(lowest, 0, 103);
    Harmony now = chord, then = next;
    if (now.root < 0) now = harmonyOf(song.key, 0, song.scale);          // no chord: the key note is the root
    if (then.root < 0) then = now;
    const bool moves = then != now;
    const auto low = [lowest](const Harmony& h) { return place(h.bass >= 0 ? h.bass : h.root, lowest); };
    const auto step = [&](int from, int way)                             // the neighbour in the scale; every note is in it: a whole step
    {
        if ((song.scale & 0xfff) == 0xfff || (song.scale & 0xfff) == 0) return from + 2 * way;
        for (int d = 1; d <= 4; ++d) if (song.scale >> pc(from + d * way) & 1) return from + d * way;
        return from + 2 * way;
    };
    int n = low(now);
    const int base = place(now.root, lowest), target = moves ? low(then) : n;
    if (!arrived || c.role == keyNote)
        switch (c.role)
        {
            case plainRoot: n = base; break;
            case second:    n = base + now.second; break;
            case third:     n = base + now.third; break;
            case fourth:    n = base + now.fourth; break;
            case fifth:     n = base + now.fifth; break;
            case sixth:     n = base + now.sixth; break;
            case seventh:   n = base + now.seventh; break;
            case keyNote:   n = place(song.key, lowest); break;
            case nextRoot:  n = target; break;
            // Over a chord that stays, half a step would sound like a mistake: the scale leads back instead.
            // Below the lowest note there is nothing, so the line comes from above.
            case halfBelow: n = !moves ? step(target, -1) : target - 1; if (n < lowest) n = moves ? target + 1 : step(target, 1); break;
            case halfAbove: n = !moves ? step(target, 1) : target + 1; break;
            case stepBelow: n = step(target, -1); if (n < lowest) n = step(target, 1); break;
            case stepAbove: n = step(target, 1); break;
            default: break;
        }
    n += 12 * std::clamp(c.octave, -1, 2);
    while (n < lowest) n += 12;
    while (n > 127) n -= 12;
    return n;
}
// The part that gives this note over this chord, for a note drawn by hand. A note that is no part of
// anything becomes the nearest one that is.
inline Cell cellFor(int note, const Harmony& chord, const Tonality& song, int lowest) noexcept
{
    Cell best; int nearest = 1000;
    for (const int role : { int(root), int(fifth), int(third), int(seventh), int(second), int(fourth), int(sixth), int(plainRoot) })
        for (const int octave : { 0, 1, 2, -1 })
        {
            Cell c; c.role = role; c.octave = octave;
            const int away = std::abs(noteFor(c, chord, chord, song, lowest) - note);
            if (away < nearest) { nearest = away; best = c; }
        }
    return best;
}

// ---- time ----------------------------------------------------------------------------------------------
inline double beatOf(const Lane& lane, std::int64_t tick, double origin) noexcept { return PnordeSwing::boundaryAt(tick, origin, lane.step, lane.swing); }
// Where does the note begin that sounds in this cell? false = it is a rest.
inline bool headOf(const Lane& lane, std::int64_t tick, std::int64_t& head) noexcept
{
    for (int back = 0; back < lane.count(); ++back)
        if (const int cell = lane.at(tick - back); !isHold(cell)) { head = tick - back; return isNote(cell); }
    return false;
}
// When does a note end that begins in cell `head`?
inline double endOf(const Lane& lane, std::int64_t head, double origin) noexcept
{
    std::int64_t last = head;
    while (last - head < lane.count() - 1 && isHold(lane.at(last + 1))) ++last;
    const double from = beatOf(lane, last, origin), to = beatOf(lane, last + 1, origin);
    return from + (to - from) * unpack(lane.at(head)).length / 100.0;
}
// The cell of the next note after this one (the same one again when the lane has only one).
inline std::int64_t nextNote(const Lane& lane, std::int64_t head) noexcept
{
    for (int i = 1; i <= lane.count(); ++i) if (isNote(lane.at(head + i))) return head + i;
    return head + lane.count();
}

// ---- the player -------------------------------------------------------------------------------------------
// Plays the lane for one stretch of time after the other. It remembers only the note that sounds.
//   harmonyAt(beat) -> Harmony     the chord at that moment (also asked for moments in the future)
//   chordAfter(beat) -> double     when the next CHORD cell begins
//   emit(beat, on, note, velocity)
class Player
{
public:
    bool sounding() const noexcept { return note >= 0; }
    double endsAt() const noexcept { return off; }                                       // v0.25.0 KEYS: MOVE: when the note that sounds is over
    template <typename Emit> void stop(double at, Emit&& emit) noexcept
    {
        if (note >= 0) emit(at, false, note, 0);
        note = -1;
    }
    void forget() noexcept { last = std::numeric_limits<std::int64_t>::min(); }          // the next stretch starts afresh

    // Plays the lane between two moments. It asks harmonyAt() for the chord under every note, and gives each note to emit().
    template <typename HarmonyAt, typename ChordAfter, typename Emit>
    void process(const Lane& lane, const Tonality& song, double origin, double start, double end,
                 HarmonyAt&& harmonyAt, ChordAfter&& chordAfter, Emit&& emit) noexcept
    {
        constexpr double eps = 1.0e-9, inside = 1.0e-7, never = 1.0e300;
        if (!(lane.step > 1.0e-6) || !(end > start)) return;
        const auto sound = [&](double at, bool arrived)
        {
            const auto next = nextNote(lane, head);
            const auto cell = unpack(lane.at(head));
            under = harmonyAt(at + inside);
            return noteFor(cell, under, harmonyAt(beatOf(lane, next, origin) + inside), song, lane.lowest, arrived);
        };
        const auto strike = [&](std::int64_t tick, double at)
        {
            last = tick;
            std::int64_t from = 0;
            const bool plays = headOf(lane, tick, from);
            if (plays && note >= 0 && from == head) return;            // it is still ringing
            stop(at, emit);
            if (!plays) return;
            head = from;
            off = endOf(lane, head, origin);
            if (off <= at + inside) return;
            note = sound(at, at > beatOf(lane, head, origin) + 1.0e-5);
            emit(at, true, note, unpack(lane.at(head)).strength);
        };
        // A chord changes under a note that is still ringing: the note moves along.
        const auto follow = [&](double at)
        {
            if (note < 0 || harmonyAt(at + inside) == under) return;
            const int moved = sound(at, true);
            if (moved == note) return;
            stop(at, emit);
            // Too short to be a note, or the cell that belongs to this chord is about to begin (SWING makes it late).
            if (off - at < 0.05 || (beatOf(lane, last + 1, origin) - at < 0.51 * lane.step && isNote(lane.at(last + 1)))) return;
            note = moved;
            emit(at, true, note, unpack(lane.at(head)).strength);
        };
        // The song starts, or jumps: into the middle of a note, too.
        if (const auto tick = PnordeSwing::tickAt(start + inside, origin, lane.step, lane.swing); tick != last) strike(tick, start);
        follow(start);                                                 // the chord changed exactly between two stretches
        double cursor = start;
        for (int guard = 0; guard < 4096; ++guard)
        {
            const double cellAt = beatOf(lane, last + 1, origin), offAt = note >= 0 ? off : never, chordAt = note >= 0 ? chordAfter(cursor) : never;
            const double t = std::min({ cellAt, offAt, chordAt });
            if (!(t < end - eps)) break;
            cursor = std::max(cursor, t);
            if (offAt <= t + eps) { stop(cursor, emit); continue; }
            if (cellAt <= t + eps) { strike(last + 1, cursor); follow(cursor); continue; }
            follow(cursor);
        }
    }

private:
    int note = -1;                                                       // what sounds
    std::int64_t last = std::numeric_limits<std::int64_t>::min(), head = 0;     // the cell we are in / where the note began
    double off = 0.0;                                                    // when it ends
    Harmony under;                                                       // the chord it was chosen for
};

// Everything the lane plays between two moments, for pictures and tests: out(start, end, note, velocity).
template <typename HarmonyAt, typename ChordAfter, typename Out>
void listen(const Lane& lane, const Tonality& song, double from, double to, HarmonyAt&& harmonyAt, ChordAfter&& chordAfter, Out&& out)
{
    Player player;
    double since = from; int strength = 0;
    const auto hear = [&](double at, bool on, int note, int velocity) { if (on) { since = at; strength = velocity; } else out(since, at, note, strength); };
    for (double at = from; at < to - 1.0e-9; at += 4.0) player.process(lane, song, 0.0, at, std::min(to, at + 4.0), harmonyAt, chordAfter, hear);
    player.stop(to, hear);
}
} // namespace PnordeBass
