// ============================================================================
// PnordeRatchet.h - the RATCHET lane: rolls inside a step (v0.22.0)
// ============================================================================
// WHAT IT DOES
//   A cell of the RATCHET lane says how many hits fit into it: 3 = the note is struck three times. This file
//   works out when each hit comes and how loud it is, and what happens to the notes of SEQ meanwhile.
//
// WHO USES IT
//   PluginProcessor.cpp   plays it (notes, chords, held keys)
//   PnordeLaneLine.h      writes it down for LEARN > YOUR LINE
//   PluginEditor.cpp      draws the hits into the cells
//
// HOW IT WORKS
//   1. A cell is split, not a SEQ step. The lane has a SPEED like every lane, so x3 in a 1/4 cell = 1/8 triplets.
//   2. SWING: a lane without a swing of its own goes along with the swing of SEQ, as long as its cells fit onto the
//      steps of SEQ (Clock::follows). A lane with its own swing keeps that.
//   3. While a cell rolls, its hits decide when a note starts (Roller):
//        a SEQ step on a hit         plays there
//        a SEQ step between two hits  waits for the next hit
//        a SEQ step after a silence   starts where you put it, then the roll goes on
//        a SEQ step that is off       does not stop the roll. It ends with its cell
//      With the same SPEED as SEQ (that is how a new lane starts) all of this is simply: this step, so many times.
//   4. When the note is longer than the roll, the last hit rings on.
//   5. v0.23.0: every cell may have wishes of its own (Own): the little cog on the cell opens them. What a cell does not
//      wish for, it takes from the lane. Up to 16 hits are normal; UNLOCK (for the lane, or for one cell) allows 128.
//
// HOW TO CHANGE IT
//   A new way to get louder: a name in loudName() and a line in levelAt(). A new way to get faster: speedName() and place().
//
// BE CAREFUL
//   No JUCE, nothing is allocated: this runs on the audio thread.
//   The numbers in the enums are saved in songs. New ones go to the end.
//   A song from before v0.22.0 has no setting here (0 = off): its lane stays the old NOTE REPEAT, with the old sound.
// ============================================================================
#pragma once
#include "PnordeSwing.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace PnordeRatchet
{
constexpr int usualMost = 16;                // hits in one cell
constexpr int most = 128;                    // the same after UNLOCK (v0.23.0)
constexpr int places = most + 2;             // a cell that rolls only at its end has one long note before the hits
constexpr double shortestMs = 5.0;           // faster than this is a buzz: the number of hits is halved until it fits
constexpr double shortestOpen = 0.2;         // UNLOCK: a fifth of that. 1 ms = a tone of 1000 Hz
constexpr double same = 1.0e-6;              // two moments closer than this (beats) are the same one

// ---- the settings of the lane ---------------------------------------------------------------------
enum Hits { anyNumber = 0, straight, triplets, dotted, hitsCount };
enum Loud { even = 0, buildUp, fadeOut, firstLoud, loudMix, loudCount };
enum Speed { steady = 0, speedUp, slowDown, speedMix, speedCount };
inline const char* hitsName(int i) noexcept
{ static const char* n[hitsCount] { "ANY NUMBER", "STRAIGHT ONLY  (1/16, 1/32 ...)", "TRIPLETS ONLY  (1/16T, 1/32T ...)", "DOTTED  (long-long-short)" }; return n[std::clamp(i, 0, hitsCount - 1)]; }
inline const char* loudName(int i) noexcept
{ static const char* n[loudCount] { "ALL THE SAME", "BUILD UP", "FADE OUT", "FIRST HIT LOUD", "A MIX  (every cell its own)" }; return n[std::clamp(i, 0, loudCount - 1)]; }
inline const char* speedName(int i) noexcept
{ static const char* n[speedCount] { "STEADY", "SPEED UP", "SLOW DOWN", "A MIX  (every cell its own)" }; return n[std::clamp(i, 0, speedCount - 1)]; }

struct Setting
{
    bool on = false;                         // false = the old NOTE REPEAT of songs from before v0.22.0
    int hits = anyNumber, loud = even, speed = steady;
    bool chords = false;                     // roll the chords, too, when they have their own clock (BOTH)
    bool open = false;                       // v0.23.0 UNLOCK: every cell may have up to 128 hits
    bool operator==(const Setting& o) const noexcept { return on == o.on && hits == o.hits && loud == o.loud && speed == o.speed && chords == o.chords && open == o.open; }
};
constexpr int highestPacked = (1 << 12) - 1;
constexpr int usual = 1;                     // what a new lane starts with: on, everything else plain
inline int pack(const Setting& s) noexcept
{
    if (!s.on) return 0;
    return 1 | std::clamp(s.hits, 0, hitsCount - 1) << 1 | std::clamp(s.loud, 0, loudCount - 1) << 4 | std::clamp(s.speed, 0, speedCount - 1) << 7 | (s.chords ? 1 : 0) << 10 | (s.open ? 1 : 0) << 11;
}
inline Setting unpack(int v) noexcept
{
    Setting s;
    if (v < 0 || (v & 1) == 0) return s;
    s.on = true;
    s.hits = std::min((v >> 1) & 7, hitsCount - 1); s.loud = std::min((v >> 4) & 7, loudCount - 1); s.speed = std::min((v >> 7) & 7, speedCount - 1);
    s.chords = ((v >> 10) & 1) != 0; s.open = ((v >> 11) & 1) != 0;
    return s;
}

// ---- the wishes of one cell (v0.23.0) --------------------------------------------------------------
enum Pitch { sameNote = 0, climb, fall, octaveJumps, scramble, dive, rise, pitchCount };
enum Part { wholeCell = 0, lastHalf, lastQuarter, firstHalf, partCount };
inline const char* pitchName(int i) noexcept
{ static const char* n[pitchCount] { "SAME NOTE", "CLIMB", "FALL", "OCTAVE JUMPS", "SCRAMBLE", "DIVE", "RISE" }; return n[std::clamp(i, 0, pitchCount - 1)]; }
inline const char* partName(int i) noexcept
{ static const char* n[partCount] { "WHOLE STEP", "LAST HALF", "LAST QUARTER", "FIRST HALF" }; return n[std::clamp(i, 0, partCount - 1)]; }
constexpr int muteSwitches = 16;             // with more hits than this, one switch is for several of them
struct Own
{
    bool open = false;                       // UNLOCK for this cell alone
    int hits = 0, loud = 0, speed = 0;       // 0 = like the lane, otherwise the number of Hits, Loud, Speed + 1 (no MIX)
    int pitch = sameNote;
    int gate = 0;                            // how long a hit sounds: 0 = like the GATE lane, else 5..100 %, in steps of 5
    int part = wholeCell;                    // which part of the cell rolls
    int mutes = 0;                           // one bit per hit (or group of hits): silent
    bool plain() const noexcept { return !open && hits == 0 && loud == 0 && speed == 0 && pitch == 0 && gate == 0 && part == 0 && mutes == 0; }
    bool operator==(const Own& o) const noexcept { return open == o.open && hits == o.hits && loud == o.loud && speed == o.speed && pitch == o.pitch && gate == o.gate && part == o.part && mutes == o.mutes; }
};
// As one number, for the song. New wishes get new bits at the end (from bit 40).
inline std::int64_t packOwn(const Own& c) noexcept
{
    return static_cast<std::int64_t>(c.open ? 1 : 0) | static_cast<std::int64_t>(std::clamp(c.hits, 0, int(hitsCount))) << 1 | static_cast<std::int64_t>(std::clamp(c.loud, 0, int(loudMix))) << 4
         | static_cast<std::int64_t>(std::clamp(c.speed, 0, int(speedMix))) << 7 | static_cast<std::int64_t>(std::clamp(c.pitch, 0, pitchCount - 1)) << 10
         | static_cast<std::int64_t>(std::clamp((c.gate + 2) / 5, 0, 20)) << 14 | static_cast<std::int64_t>(std::clamp(c.part, 0, partCount - 1)) << 19
         | static_cast<std::int64_t>(c.mutes & 0xffff) << 24;
}
inline Own unpackOwn(std::int64_t v) noexcept
{
    Own c;
    if (v <= 0) return c;
    const auto bits = [v](int from, int n) { return static_cast<int>((v >> from) & ((1 << n) - 1)); };
    c.open = bits(0, 1) != 0; c.hits = std::min(bits(1, 3), int(hitsCount)); c.loud = std::min(bits(4, 3), int(loudMix)); c.speed = std::min(bits(7, 3), int(speedMix));
    c.pitch = std::min(bits(10, 4), pitchCount - 1); c.gate = std::min(bits(14, 5), 20) * 5; c.part = std::min(bits(19, 3), partCount - 1); c.mutes = bits(24, 16);
    return c;
}
// The number of hits a cell may have, and what the number in it means now. (After LOCK a higher number stays in the
// cell, but only 16 hits are played.)
inline int mostFor(const Setting& s, const Own& own) noexcept { return s.open || own.open ? most : usualMost; }

// ---- how one cell is split ------------------------------------------------------------------------
// Places go from 0 (the cell begins) to 1 (it is over); at[count] is always 1.
struct Split
{
    int count = 1;                           // 1 = no roll
    std::array<double, places + 1> at {};
    std::array<float, places> level {};
    int lead = 0;                            // 1 = the first one is no hit but the note before the roll (Own::part)
};
// "A mix" gives every cell its own way. Always the same one, so a song sounds the same every time.
inline int pick(int cell, int salt, int choices) noexcept
{
    auto x = static_cast<std::uint32_t>(cell + 1) * 2654435761u ^ static_cast<std::uint32_t>(salt) * 40503u;
    x ^= x >> 15; x *= 2246822519u; x ^= x >> 13;
    return static_cast<int>(x % static_cast<std::uint32_t>(std::max(1, choices)));
}
inline int nearestPower(int v) noexcept { return v < 3 ? 2 : v < 6 ? 4 : v < 12 ? 8 : v < 24 ? 16 : v < 48 ? 32 : v < 96 ? 64 : 128; }
// The number that is played for the number in the cell. timing: the lane is 0 straight, 1 triplet, 2 dotted.
inline int allowed(int value, int hits, int timing) noexcept
{
    const int v = std::clamp(value, 0, most);
    if (v < 2 || hits == anyNumber) return std::max(1, v);
    const auto threes = [v] { return v < 5 ? 3 : v < 9 ? 6 : v < 18 ? 12 : v < 36 ? 24 : v < 72 ? 48 : 96; };
    if (hits == straight) return timing == 2 ? threes() : nearestPower(v);      // 3 hits in a dotted cell are straight notes
    if (hits == triplets) return timing == 1 ? nearestPower(v) : timing == 2 ? (v < 17 ? 9 : v < 27 ? 18 : v < 54 ? 36 : v < 108 ? 72 : 108) : threes();
    return nearestPower(v);                                                     // dotted: into how many parts, see split()
}
// Where hit i of n stands, 0..1.
inline double place(int i, int n, int speed) noexcept
{
    const double x = static_cast<double>(i) / n;
    constexpr double last = 1.0 / 3.0;                                          // the last gap is about a third of the first
    if (speed == speedUp) return (1.0 - std::pow(last, x)) / (1.0 - last);
    if (speed == slowDown) return 1.0 - (1.0 - std::pow(last, 1.0 - x)) / (1.0 - last);
    return x;
}
inline float levelAt(int i, int n, int loud) noexcept
{
    const float x = n < 2 ? 1.0f : static_cast<float>(i) / static_cast<float>(n - 1);
    if (loud == buildUp) return 0.35f + 0.65f * x;
    if (loud == fadeOut) return 1.0f - 0.70f * x;
    if (loud == firstLoud) return i == 0 ? 1.0f : 0.62f;
    return 1.0f;
}
// span: how long the cell is, shortest: the smallest gap between two hits (both in beats).
inline Split split(const Setting& lane, const Own& own, int value, int timing, int cell, double span, double shortest) noexcept
{
    Split out; out.at[1] = 1.0; out.level[0] = 1.0f;
    Setting s = lane;
    if (own.hits > 0) s.hits = own.hits - 1;
    if (own.loud > 0) s.loud = own.loud - 1;
    if (own.speed > 0) s.speed = own.speed - 1;
    value = std::min(value, mostFor(lane, own));
    if (lane.open || own.open) shortest *= shortestOpen;
    const double from = own.part == lastHalf ? 0.5 : own.part == lastQuarter ? 0.75 : 0.0, wide = own.part == wholeCell ? 1.0 : own.part == lastQuarter ? 0.25 : 0.5;
    const auto lead = from > 0.0 ? 1 : 0;
    const int speed = s.speed == speedMix ? pick(cell, 11, speedMix) : s.speed;
    const int loud = s.loud == loudMix ? pick(cell, 5, loudMix) : s.loud;
    for (int parts = allowed(value, s.hits, timing); parts >= 2; parts /= 2)
    {
        int n = parts;
        const bool dots = s.hits == dotted && timing != 2;                      // in a dotted cell equal hits are dotted notes already
        if (dots) n = (2 * parts + 2) / 3;                                      // hits of one and a half parts; the last one is cut
        double smallest = 1.0;
        for (int i = 0; i < n; ++i) out.at[static_cast<size_t>(i)] = dots ? 1.5 * i / parts : place(i, n, speed);
        out.at[static_cast<size_t>(n)] = 1.0;
        for (int i = 0; i < n; ++i) smallest = std::min(smallest, out.at[static_cast<size_t>(i + 1)] - out.at[static_cast<size_t>(i)]);
        if (smallest * wide * span < shortest - 1.0e-9) continue;
        if (own.part != wholeCell)
        {   // only a part of the cell rolls: the note stands before the hits, or rings after them
            for (int i = n - 1; i >= 0; --i) out.at[static_cast<size_t>(i + lead)] = from + wide * out.at[static_cast<size_t>(i)];
            if (lead > 0) out.at[0] = 0.0;
        }
        out.count = n + lead; out.lead = lead;
        out.at[static_cast<size_t>(out.count)] = 1.0;
        for (int i = 0; i < n; ++i) out.level[static_cast<size_t>(i + lead)] = levelAt(i, n, loud);
        if (lead > 0) out.level[0] = 1.0f;
        return out;
    }
    out.count = 1; out.at[0] = 0.0; out.at[1] = 1.0; out.level[0] = 1.0f;
    return out;
}
inline Split split(const Setting& s, int value, int timing, int cell, double span, double shortest) noexcept { return split(s, Own {}, value, timing, cell, span, shortest); }
// Is hit i of n silent?
inline int switchOf(int i, int n) noexcept { return n <= muteSwitches ? i : i * muteSwitches / n; }
inline bool silent(const Own& own, int i, int n) noexcept { return own.mutes != 0 && ((own.mutes >> switchOf(i, n)) & 1) != 0; }
// How far hit i of n is from the note, in semitones. note: the note itself; scale: one bit per pitch class (C = 1).
inline int walk(int note, int degrees, int scale) noexcept
{
    if ((scale & 0xfff) == 0) scale = 0xfff;
    int at = note;
    for (int left = std::abs(degrees); left > 0; --left)
        do at += degrees > 0 ? 1 : -1; while (((scale >> (((at % 12) + 12) % 12)) & 1) == 0);
    return at - note;
}
inline int shift(int pitch, int i, int n, int cell, int note, int scale) noexcept
{
    if (pitch == sameNote || i <= 0 || n < 2) return 0;
    const int reach = std::min(n - 1, n > 16 ? 14 : 7);                         // up to one octave, long rolls two
    const int step = (2 * i * reach + (n - 1)) / (2 * (n - 1));
    if (pitch == climb) return walk(note, step, scale);
    if (pitch == fall) return walk(note, -step, scale);
    if (pitch == octaveJumps) return i % 2 == 0 ? 0 : 12;
    if (pitch == dive || pitch == rise) return (pitch == dive ? -1 : 1) * std::min(24, (2 * i * 24 + (n - 1)) / (2 * (n - 1)));   // semitone by semitone
    static constexpr int leaps[] { 0, 2, 4, 7, -3, 9, 7, 0, 11, -7, 4, 14 };
    return walk(note, leaps[pick(cell * 131 + i, 17, 12)], scale);
}
// "1/16", "1/8T" (triplet), "1/8." (dotted). "" = there is no usual name for it.
inline std::string noteName(double beats)
{
    if (!(beats > 0.0)) return {};
    const auto power = [](double b, int& below)
    {
        const double k = std::log2(4.0 / b);                                    // 1/2^k of a whole note
        below = static_cast<int>(std::lround(k));
        return std::abs(k - below) < 0.01 && below >= 0 && below <= 9;
    };
    int k = 0;
    if (power(beats, k)) return "1/" + std::to_string(1 << k);
    if (power(beats * 1.5, k)) return "1/" + std::to_string(1 << k) + "T";
    if (power(beats / 1.5, k)) return "1/" + std::to_string(1 << k) + ".";
    return {};
}

// ---- when the cells begin -------------------------------------------------------------------------
struct Clock
{
    double origin = 0.0, step = 0.25; int swing = PnordeSwing::straight;                 // of the RATCHET lane
    double seqOrigin = 0.0, seqStep = 0.25; int seqSwing = PnordeSwing::straight;        // of SEQ

    // Does it take over the swing of SEQ? Only when its cells fit onto SEQ's steps (as long, twice, half ...).
    bool follows() const noexcept
    {
        if (swing > PnordeSwing::straight || seqSwing <= PnordeSwing::straight || step <= 1.0e-9 || seqStep <= 1.0e-9) return false;
        const double ratio = step > seqStep ? step / seqStep : seqStep / step;
        return std::abs(ratio - std::round(ratio)) < 1.0e-6;
    }
    // A straight moment, moved the way SEQ's swing moves it.
    double bend(double straightTime) const noexcept
    {
        const double pair = 2.0 * seqStep, from = seqOrigin + std::floor((straightTime - seqOrigin) / pair + 1.0e-9) * pair;
        const double x = (straightTime - from) / seqStep, middle = seqSwing / 50.0;
        return from + seqStep * (x < 1.0 ? x * middle : middle + (x - 1.0) * (2.0 - middle));
    }
    double edge(std::int64_t tick) const noexcept
    { return follows() ? bend(PnordeRetainedTransport::boundaryAt(tick, origin, step)) : PnordeSwing::boundaryAt(tick, origin, step, swing); }
    std::int64_t tickAt(double at) const noexcept
    {
        auto tick = PnordeRetainedTransport::tickAt(at, origin, step);
        for (int k = 0; k < 4 && edge(tick) > at + 1.0e-9; ++k) --tick;          // swing moves an edge by less than a step
        for (int k = 0; k < 4 && edge(tick + 1) <= at + 1.0e-9; ++k) ++tick;
        return tick;
    }
};
// One cell in the song: when it begins and ends, and its hits in beats.
struct Cell
{
    std::int64_t tick = 0;
    double start = 0.0, end = 0.0;
    int count = 1, stored = 0;               // stored: which cell of the lane it is
    std::array<double, places + 1> at {};
    std::array<float, places> level {};
    Own own;
    bool rolls() const noexcept { return count >= 2; }
};
inline Cell cellOf(const Clock& clock, std::int64_t tick, const Setting& s, const Own& own, int value, int timing, int storedCell, double shortest) noexcept
{
    Cell c; c.tick = tick; c.own = own; c.stored = storedCell; c.start = clock.edge(tick); c.end = clock.edge(tick + 1);
    const auto parts = split(s, own, value, timing, storedCell, c.end - c.start, shortest);
    c.count = parts.count; c.level = parts.level;
    // A long cell under a swinging SEQ: when every step of SEQ inside it is a hit, the hits swing along. Otherwise they stay even.
    bool swings = clock.follows() && clock.step > clock.seqStep * 1.5 && parts.count >= 2;
    if (swings)
        for (int k = 1; k < static_cast<int>(std::lround(clock.step / clock.seqStep)) && swings; ++k)
        {
            bool found = false;
            for (int i = 1; i < parts.count; ++i) found |= std::abs(parts.at[static_cast<size_t>(i)] * clock.step - k * clock.seqStep) < 1.0e-6;
            swings = found;
        }
    const double plain = PnordeRetainedTransport::boundaryAt(tick, clock.origin, clock.step);
    for (int i = 0; i <= parts.count; ++i)
    {
        const auto k = static_cast<size_t>(i);
        c.at[k] = i == 0 ? c.start : i == parts.count ? c.end : swings ? clock.bend(plain + parts.at[k] * clock.step) : c.start + parts.at[k] * (c.end - c.start);
    }
    return c;
}
inline Cell cellOf(const Clock& clock, std::int64_t tick, const Setting& s, int value, int timing, int storedCell, double shortest) noexcept
{ return cellOf(clock, tick, s, Own {}, value, timing, storedCell, shortest); }

// ---- what happens to the notes --------------------------------------------------------------------
// Order at one moment: change() when a cell ends, then the step of SEQ, then hit().
struct Answer
{
    enum What { nothing = 0, play, wait, again, stop } what = nothing;           // again: the same note once more
    double until = 0.0;                      // where the next hit is (only when rolled)
    float level = 1.0f;                      // louder or quieter than VELOCITY says
    bool rolled = false;                     // part of a roll: its length is GATE of the time until `until`
    bool rings = false;                      // the last hit of a note that is longer than the roll
    int gate = 0;                            // v0.23.0: % of the time until `until`, 0 = as GATE says
    int pitch = sameNote, hit = 0, hits = 1, cell = 0;                           // v0.23.0: for shift()
    int shiftFrom(int note, int scale) const noexcept { return rolled ? shift(pitch, hit, hits, cell, note, scale) : 0; }
};
class Roller
{
public:
    bool ready() const noexcept { return isReady; }
    void forget() noexcept { isReady = false; voice = waits = false; next = 0; }
    const Cell& cell() const noexcept { return now; }
    bool rolls() const noexcept { return isReady && now.rolls(); }
    bool waiting() const noexcept { return waits; }
    bool holdsNote() const noexcept { return voice; }
    int hitIndex() const noexcept { return std::clamp(next - 1, 0, places - 1); }     // the hit that was just played
    bool lastWasHit() const noexcept { return onHit; }       // the last note began with a hit (not between two)
    double changesAt() const noexcept { return now.end; }
    double hitAt() const noexcept { return now.rolls() && next < now.count ? now.at[static_cast<size_t>(next)] : 1.0e300; }
    double nextTime() const noexcept { return std::min(hitAt(), changesAt()); }

    // Start in the middle of the song. cellAt(tick) gives a cell.
    template <typename CellAt> void begin(double at, const Clock& clock, CellAt&& cellAt) noexcept
    { forget(); now = cellAt(clock.tickAt(at)); isReady = true; skipTo(at); }
    // At the start of a block: somebody may have changed the cell or the speed of the lane.
    template <typename CellAt> void refresh(double at, const Clock& clock, CellAt&& cellAt) noexcept
    {
        if (!isReady) { begin(at, clock, cellAt); return; }
        const auto fresh = cellAt(now.tick);
        if (at < fresh.start - 1.0e-6 || at > fresh.end + 1.0e-6)
        {
            const bool held = voice; const double until = noteUntil;
            begin(at, clock, cellAt);
            voice = held && until > at; noteUntil = until;
            return;
        }
        if (fresh.count == now.count && fresh.end == now.end && fresh.start == now.start && fresh.at == now.at) { now.level = fresh.level; now.own = fresh.own; return; }
        now = fresh; skipTo(at);
        if (!now.rolls()) waits = false;
    }
    // A cell is over. play = the note that waited starts now.
    template <typename CellAt> Answer change(CellAt&& cellAt) noexcept
    {
        now = cellAt(now.tick + 1); next = 0;
        if (noteUntil <= now.start + same) voice = waits = false;
        if (now.rolls() || !waits) return {};
        waits = false;
        Answer a; a.what = Answer::play; a.until = noteUntil; return a;
    }
    // SEQ (or CHORD) has a note at this moment. mayWait false: it always starts at once.
    template <typename CellAt> Answer note(double at, double span, bool mayWait, CellAt&& cellAt) noexcept
    {
        Answer a; a.what = Answer::play;
        noteUntil = at + span; onHit = false;
        if (!now.rolls()) { voice = true; waits = false; return a; }
        if (next < now.count && std::abs(now.at[static_cast<size_t>(next)] - at) <= same) { ++next; onHit = true; }
        else if (voice && mayWait) { waits = true; a.what = Answer::wait; return a; }
        if (onHit && mayWait && silent(now.own, next - 1, now.count)) { voice = waits = true; a.what = Answer::wait; return a; }     // the first hit is silent
        voice = true; waits = false;
        fill(a, std::max(0, next - 1), cellAt);
        return a;
    }
    // Would note() answer "wait"? Asked before anything is changed.
    bool mustWait(double at) const noexcept
    {
        if (!now.rolls()) return false;
        const bool here = next < now.count && std::abs(now.at[static_cast<size_t>(next)] - at) <= same;
        return here ? silent(now.own, next, now.count) : voice;
    }
    // A step of SEQ without a note. stop = silence now.
    Answer rest(double at) noexcept
    {
        Answer a;
        if (now.rolls() && voice && at > now.start + same) return a;             // the roll goes on to the end of its cell
        voice = waits = false; a.what = Answer::stop; return a;
    }
    // The moment hitAt() is here.
    template <typename CellAt> Answer hit(CellAt&& cellAt) noexcept
    {
        Answer a;
        const int k = next++;
        onHit = true;
        if (!voice || silent(now.own, k, now.count)) return a;
        a.what = waits ? Answer::play : Answer::again;
        waits = false;
        fill(a, k, cellAt);
        return a;
    }

private:
    void skipTo(double at) noexcept { next = 0; while (next < now.count && now.at[static_cast<size_t>(next)] < at - same) ++next; }
    template <typename CellAt> void fill(Answer& a, int k, CellAt&& cellAt) noexcept
    {
        a.rolled = true; a.level = now.level[static_cast<size_t>(k)]; a.until = now.at[static_cast<size_t>(k + 1)];
        a.gate = now.own.gate; a.pitch = now.own.pitch; a.hit = k; a.hits = now.count; a.cell = now.stored;
        a.rings = a.gate == 0 && k == now.count - 1 && noteUntil > now.end + same && !cellAt(now.tick + 1).rolls();
    }
    Cell now;
    int next = 0;
    bool isReady = false, voice = false, waits = false, onHit = false;           // voice: there is a note to repeat
    double noteUntil = 0.0;                                                      // where its step of SEQ ends
};
}
