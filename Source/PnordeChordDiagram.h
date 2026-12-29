// ============================================================================
// PnordeChordDiagram.h - chords and strum patterns you can play yourself (v0.10.0)
// ============================================================================
// WHAT IT DOES
//   Works out WHERE a chord sits on a real instrument and WHAT the hands do in a
//   strum pattern. PnordeDiagramView.h draws the result; nothing here draws.
//
//     fretboard()  a chord -> strings and frets. EXACT = the very notes PNORDE
//                  plays; if no hand can hold those, the nearest shape with the
//                  same note names (exact == false, the picture says so).
//     strip()      a pattern + a chord -> one column per slot: frets (tab), notes
//                  by hand (piano), the stroke, and the count ("1 e & a").
//     text()       the same as plain text tab, for COPY TAB.
//
//   Pure C++17, GUI thread only.
//
// WHO USES IT
//   PnordeDiagramView.h draws it, PnordeSheetMusic.h and PnordeVoiceLeading.h ask it for grips.
// HOW TO CHANGE IT
//   What counts as a comfortable grip: shapeCost(). Smaller is better.
// ============================================================================
#pragma once
#include "PnordeAdvancedVoicings.h"
#include "PnordeHands.h"
#include "PnordeStringTunings.h"
#include "PnordeStrumEdit.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>
#include <utility>

namespace PnordeChordDiagram
{
using PnordeStringTunings::Instrument;
using PnordeStringTunings::guitar; using PnordeStringTunings::piano; using PnordeStringTunings::ukulele; using PnordeStringTunings::banjo;
using PnordeStringTunings::mandolin; using PnordeStringTunings::oud; using PnordeStringTunings::instrumentCount;
// The instruments that have pictures.
inline const char* instrumentName(int i) noexcept
{
    static const char* names[] { "GUITAR", "PIANO", "UKULELE", "BANJO", "MANDOLIN", "OUD" };
    return names[std::clamp(i, 0, instrumentCount - 1)];
}
// Strings and frets of an instrument in one tuning.
struct Neck
{
    int strings = 0;
    std::array<int, 6> open {};          // as you look at a chord chart: left to right, capo included
    std::array<const char*, 6> name {};
    int drone = -1;                      // a string that is never fretted (banjo 5th), -1 = none
    bool frets = true;                   // false: fretless, the lines are only a guide
    int capo = 0;                        // fret numbers count from here
};
inline Neck neck(int instrument, int setup = 0) noexcept
{
    Neck k;
    const auto* t = PnordeStringTunings::tuning(instrument, setup);
    if (t == nullptr) { k.frets = false; return k; }
    k.strings = t->strings; k.open = t->open; k.name = t->string; k.drone = t->drone;
    k.frets = instrument != oud;
    k.capo = PnordeStringTunings::capoOf(PnordeStringTunings::clean(instrument, setup));
    for (int s = 0; s < k.strings; ++s) k.open[static_cast<size_t>(s)] += k.capo;
    return k;
}
// Frets (tab), or keys?
inline bool isStringed(int instrument) noexcept { return !PnordeStringTunings::tunings(instrument).empty(); }

// The instrument a voicing / a strum pattern belongs to.
inline int forFamily(int family) noexcept
{
    using namespace PnordeStrum;
    switch (family)
    {
        case PnordeStrum::guitar: return guitar;
        case PnordeStrum::ukulele: return ukulele;
        case PnordeStrum::banjo: return banjo;
        case PnordeStrum::mandolin: return mandolin;
        case PnordeStrum::oud: return oud;
        default: return piano;
    }
}
// The instrument a voicing was made for.
inline int forVoicing(int kind) noexcept
{
    using namespace PnordeAdvancedVoicings;
    return kind == GuitarComp || kind == GuitarShell ? guitar : kind == Ukulele ? ukulele : piano;
}

// One grip: which fret on which string, and which finger.
struct Fretboard
{
    bool valid = false, exact = false;
    int instrument = guitar, setup = 0;
    Neck neck;                                                  // its strings, as they are tuned
    std::array<int, 6> fret { { -1, -1, -1, -1, -1, -1 } };     // -1 = not played, 0 = open
    std::array<int, 6> finger {};                               // 1..4, 0 = open / none
    int base = 1;                                               // the first fret drawn
    int barreFret = 0, barreFrom = 0, barreTo = 0;              // a finger laid across
    std::array<int, 12> wanted {}; int wantedCount = 0;         // v0.20.0: the notes that were asked for (not `exact`: they sound, the shape is only near them)
    int sounding() const noexcept { int n = 0; for (int f : fret) n += f >= 0; return n; }
    int note(int s) const noexcept { return fret[static_cast<size_t>(s)] < 0 ? -1 : neck.open[static_cast<size_t>(s)] + fret[static_cast<size_t>(s)]; }
};
namespace detail
{
constexpr int highestFret = 15, reach = 4;   // a hand covers `reach` frets above its first (fewer is better)
// Fingers: a barre (one finger, two or more strings at the lowest fret, no open
// string between them) + one finger for every other fretted string. > 4 = impossible.
inline int fingers(Fretboard& b) noexcept
{
    const int n = b.neck.strings;
    int low = 99, high = 0;
    for (int s = 0; s < n; ++s) if (b.fret[size_t(s)] > 0) { low = std::min(low, b.fret[size_t(s)]); high = std::max(high, b.fret[size_t(s)]); }
    b.finger.fill(0);
    b.barreFret = 0;
    if (high == 0) { b.base = 1; return 0; }
    int first = -1, last = -1, atLow = 0, fretted = 0;
    for (int s = 0; s < n; ++s)
    {
        fretted += b.fret[size_t(s)] > 0;
        if (b.fret[size_t(s)] == low) { if (first < 0) first = s; last = s; ++atLow; }
    }
    bool barre = atLow >= 2;
    for (int s = first; s <= last && barre; ++s) barre = b.fret[size_t(s)] != 0;
    // Two or three neighbours with fingers to spare are fretted one by one.
    if (barre && fretted <= 4 && atLow < 4 && !(low > 3 && atLow >= 2)) barre = fretted - atLow > 1;
    if (!barre && fretted > 4) return 5;
    int next = 1;
    if (barre)
    {
        b.barreFret = low; b.barreFrom = first; b.barreTo = last;
        for (int s = 0; s < n; ++s) if (b.fret[size_t(s)] == low) b.finger[size_t(s)] = 1;
        next = 2;
    }
    const int spare = 4 - (barre ? 1 + fretted - atLow : fretted);
    int skipped = 0, previous = low;
    for (int f = barre ? low + 1 : low; f <= high; ++f)
        for (int s = 0; s < n; ++s)
        {
            if (b.fret[size_t(s)] != f) continue;
            // A stretch over an empty fret uses the next finger along.
            while (skipped < spare && f - previous > 1 && next < f - low + 1) { ++next; ++skipped; }
            previous = f;
            b.finger[size_t(s)] = std::min(4, next++);
        }
    b.base = high <= 4 ? 1 : low;
    return barre ? 1 + fretted - atLow : fretted;
}
// How uncomfortable a grip is. The search keeps the cheapest.
inline double shapeCost(const Fretboard& b) noexcept
{
    const int n = b.neck.strings;
    int low = 99, high = 0, first = -1, last = -1, open = 0;
    for (int s = 0; s < n; ++s)
    {
        const int f = b.fret[size_t(s)];
        if (f < 0) continue;
        if (first < 0) first = s;
        last = s;
        if (f == 0) ++open; else { low = std::min(low, f); high = std::max(high, f); }
    }
    int gaps = 0;
    for (int s = first; s >= 0 && s <= last; ++s) gaps += b.fret[size_t(s)] < 0;
    const int span = high > 0 ? high - low : 0;
    return span * 1.5 + gaps * 2.0 + (high > 0 ? low * 0.5 : 0.0) + (open > 0 && low > 4 && high > 0 ? 4.0 : 0.0);
}
}

// Guitar and ukulele in standard tuning have voicings of their own (the shapes in
// every chord book). In any other tuning, and on banjo, mandolin and oud, the shape
// found here IS the voicing.
inline bool shapeIsVoicing(int instrument, int setup) noexcept
{ return isStringed(instrument) && (setup != 0 || (instrument != guitar && instrument != ukulele)); }

// The shape for a chord. `notes` ascending (MIDI).
inline Fretboard fretboard(const int* notes, int count, int instrument, int setup = 0, bool handsOnly = false)
{   // handsOnly: skip step 1, find the shape a player would choose for these note names
    using namespace detail;
    setup = PnordeStringTunings::clean(instrument, setup);
    const auto k = neck(instrument, setup);
    Fretboard best;
    best.instrument = instrument; best.setup = setup; best.neck = k;
    const bool tuned = shapeIsVoicing(instrument, setup);
    if (k.strings == 0 || count <= 0) return best;
    best.wantedCount = std::min(count, 12);
    for (int i = 0; i < best.wantedCount; ++i) best.wanted[size_t(i)] = notes[i];
    const Fretboard empty = best;
    double bestCost = 1.0e9;
    // A chord rings on every string it can; a power chord (two note names) stays on three.
    std::array<bool, 12> names {};
    for (int i = 0; i < count; ++i) names[size_t(((notes[i] % 12) + 12) % 12)] = true;
    const bool power = tuned && std::count(names.begin(), names.end(), true) <= 2;
    const double silent = power ? 0.0 : tuned && k.strings < 6 ? 10.0 / k.strings : 1.2, few = power ? 1.2 : 0.0;
    const auto consider = [&](Fretboard b, double extra)
    {
        int low = 99, high = 0;
        for (int s = 0; s < k.strings; ++s) if (b.fret[size_t(s)] > 0) { low = std::min(low, b.fret[size_t(s)]); high = std::max(high, b.fret[size_t(s)]); }
        if (high > 0 && high - low > reach) return;
        if (fingers(b) > 4) return;
        const double cost = shapeCost(b) + extra;
        if (cost < bestCost - 1.0e-9) { bestCost = cost; best = b; best.valid = true; }
    };
    // 1. The very notes, one per string.
    if (count <= k.strings && !handsOnly)
    {
        Fretboard b = empty;
        const bool unison = (instrument == ukulele || tuned) && count < k.strings;   // G = 0232: two strings on one pitch
        const auto place = [&](const auto& self, int s, unsigned used, int low, int high) -> void
        {
            if (high > 0 && high - low > reach) return;
            int left = 0;
            for (int i = 0; i < count; ++i) left += !((used >> i) & 1u);
            if (left > k.strings - s) return;
            if (s == k.strings) { consider(b, unison ? (k.strings - b.sounding()) * (tuned ? silent : 4.0) + std::abs(b.sounding() - 3) * few : 0.0); return; }
            for (int i = 0; i < count; ++i)
            {
                if (((used >> i) & 1u) && !unison) continue;
                const int f = notes[i] - k.open[size_t(s)];
                if (f < 0 || f > highestFret || (s == k.drone && f != 0)) continue;
                b.fret[size_t(s)] = f;
                self(self, s + 1, used | (1u << i), f > 0 ? std::min(low, f) : low, std::max(high, f));
            }
            b.fret[size_t(s)] = -1;
            self(self, s + 1, used, low, high);
        };
        place(place, 0, 0u, 99, 0);
        if (best.valid) { best.exact = true; return best; }
    }
    // 2. The same note NAMES in a shape a hand can hold.
    std::array<bool, 12> wanted {};
    double centre = 0.0;
    for (int i = 0; i < count; ++i) { wanted[size_t(notes[i] % 12)] = true; centre += notes[i]; }
    centre /= count;
    const int bass = notes[0] % 12;
    // What the chord can lose first: its 5th, then the other names above the bass.
    const auto worth = [&](int pc) { const int i = (pc - bass + 12) % 12; return i == 0 ? 14.0 : i == 7 ? 5.0 : i == 3 || i == 4 || i == 10 || i == 11 ? 16.0 : 12.0; };
    for (int from = 1; from <= 10; ++from)
    {
        Fretboard b = empty;
        const auto fill = [&](const auto& self, int s) -> void
        {
            if (s == k.strings)
            {
                std::array<bool, 12> has {};
                int lowest = 999, sounding = 0;
                double mean = 0.0;
                for (int t = 0; t < k.strings; ++t)
                {
                    const int m = b.note(t);
                    if (m < 0) continue;
                    has[size_t(m % 12)] = true; lowest = std::min(lowest, m); ++sounding; mean += m;
                }
                if (sounding < std::min(3, count)) return;
                double extra = 100.0 + std::abs(mean / sounding - centre) * (tuned && k.strings < 6 ? 0.03 : 0.15) + (k.strings - sounding) * silent + std::abs(sounding - 3) * few;
                if (tuned) for (int t = 0; t < k.strings; ++t) extra += b.fret[size_t(t)] > 0 ? 0.25 : 0.0;   // open strings ring
                for (int pc = 0; pc < 12; ++pc) if (wanted[size_t(pc)] && !has[size_t(pc)]) extra += worth(pc);
                if (instrument != ukulele && k.drone < 0 && lowest % 12 != bass) extra += tuned && k.strings < 6 ? 1.0 : 6.0;   // re-entrant: the bass is not theirs
                consider(b, extra);
                return;
            }
            const int open = k.open[size_t(s)];
            if (wanted[size_t(open % 12)]) { b.fret[size_t(s)] = 0; self(self, s + 1); }
            if (s != k.drone)
                for (int f = from; f < from + 4; ++f)
                    if (wanted[size_t((open + f) % 12)]) { b.fret[size_t(s)] = f; self(self, s + 1); }
            b.fret[size_t(s)] = -1;
            self(self, s + 1);
        };
        fill(fill, 0);
    }
    return best;
}

// The notes this chord has when a player fingers it in the chosen tuning (sorted,
// no doubles). False: a piano, a standard guitar / ukulele or no shape - keep the notes.
inline bool retune(int instrument, int setup, std::array<int, 12>& notes, int& count)
{
    setup = PnordeStringTunings::clean(instrument, setup);
    if (count <= 0 || !shapeIsVoicing(instrument, setup)) return false;
    std::sort(notes.begin(), notes.begin() + count);
    const auto b = fretboard(notes.data(), count, instrument, setup, true);
    if (!b.valid) return false;
    std::vector<int> made;
    for (int s = 0; s < b.neck.strings; ++s) if (b.note(s) >= 0) made.push_back(b.note(s));
    std::sort(made.begin(), made.end());
    made.erase(std::unique(made.begin(), made.end()), made.end());
    if (made.size() < 2) return false;
    count = static_cast<int>(made.size());
    std::copy(made.begin(), made.end(), notes.begin());
    return true;
}

// ---- The pattern ------------------------------------------------------------------
enum Stroke { none = 0, down, up, together, stop };
// One moment of a rhythm.
struct Column
{
    Stroke stroke = none;
    float power = 0.0f;                       // 0..1.5: how hard
    std::array<int, 6> fret { { -1, -1, -1, -1, -1, -1 } };
    std::vector<int> left, right;             // piano: MIDI notes
    std::vector<int> sounds;                  // v0.20.0: every note that really sounds (sheet music), whatever the shape is
    float length = 1.0f;                      // in slots
    std::string count;                        // "1", "e", "&", "a" ...
    bool onBeat = false;
    bool muted = false;                       // v0.16.0: a scratch (X x), more noise than note
};
// A whole rhythm, ready to be drawn as tab.
struct Strip
{
    int instrument = guitar;
    Neck neck;
    double slotBeats = 0.5;
    int meter = 0;                                    // v0.25.0: how it is counted (a PnordeMeter::Index), 0 = in four
    bool swung = false, once = false, more = false;   // more: longer than what is shown
    bool rings = false;                               // v0.20.0: a stroke sounds until the next one (sheet music writes it that long)
    std::vector<Column> columns;
};
// Which string plays voice v (0 = lowest) of a chord of n notes.
inline int stringOf(const Fretboard& b, const int* notes, int n, int v)
{
    const int strings = b.neck.strings;
    if (v < 0) v = 0;
    std::vector<int> order;
    for (int s = 0; s < strings; ++s) if (b.fret[size_t(s)] >= 0) order.push_back(s);
    if (order.empty()) return -1;
    if (b.exact && v < n)
        for (int s : order) if (b.note(s) == notes[v]) return s;
    std::sort(order.begin(), order.end(), [&b](int x, int y) { return b.note(x) < b.note(y); });
    const int have = static_cast<int>(order.size());
    const int i = n <= 1 ? 0 : v >= n ? have - 1 : have == n ? v : static_cast<int>(std::lround(double(v) * (have - 1) / (n - 1)));
    return order[size_t(std::clamp(i, 0, have - 1))];
}
// From a rhythm and a chord to that picture.
// noteLength (v0.13.1) = the NOTE LENGTH of the song, so that the picture shows what you hear.
// meter (v0.25.0) = the time signature the strum is written in: PnordeFlow::barOf().
inline Strip strip(const PnordeStrum::Pattern& p, int grid, const int* notes, int count, const Fretboard* board, int instrument, int maxColumns = 32, int noteLength = 0, int meter = 0)
{
    using namespace PnordeStrum;
    Strip out;
    out.instrument = instrument;
    out.neck = board != nullptr ? board->neck : neck(instrument);
    const auto& k = out.neck;
    if (count <= 0) return out;
    const int n = std::min(count, maxVoices);
    grid = std::clamp(grid, 1, static_cast<int>(gridCount) - 1);
    out.slotBeats = gridBeats(grid);
    out.meter = meter;
    out.swung = p.swing > 0.52f;
    out.once = p.oneShot;
    out.rings = p.letRing;
    const int length = p.oneShot ? 1 : std::max(1, scoreLength(p.score, n));
    // Short patterns are shown for a whole bar, so the counting makes sense.
    const int bar = static_cast<int>(std::lround(PnordeMeter::barBeats(meter) / out.slotBeats));
    int shown = p.oneShot ? 1 : length;
    if (!p.oneShot && length < bar && bar % length == 0) shown = bar;
    out.more = shown > maxColumns;
    shown = std::min(shown, maxColumns);
    const int hands = PnordeHands::splitHands(notes, n);
    for (int s = 0; s < shown; ++s)
    {
        const auto h = hitAt(p.score, s, n, notes);
        Column c;
        c.count = PnordeStrumEdit::countName(grid, s);
        const double at = out.slotBeats * s;
        c.onBeat = std::abs(at - std::round(at)) < 1.0e-6;
        if (meter != PnordeMeter::m44) c.count = PnordeStrumEdit::countIn(meter, grid, s, c.onBeat);
        c.power = h.velocity; c.muted = h.muted;
        float own = 0.0f;                                    // a length written for single notes ("A:90:45")
        for (int i = 0; i < h.voiceCount; ++i) own = std::max(own, h.lengthOf(h.voices[size_t(i)]));
        c.length = p.oneShot ? 1.0f : own > 0.0f ? own : h.lengthSlots > 0.0f ? h.lengthSlots : 0.92f;
        if (noteLength > 0 && !p.oneShot && (!p.letRing || own > 0.0f || h.lengthSlots > 0.0f))
            c.length = static_cast<float>(strokeBeats(c.length * out.slotBeats, slotsToNext(p.score, s, n) * out.slotBeats, h.muted, noteLength) / out.slotBeats);
        if (h.kind == Hit::stop) c.stroke = stop;
        else if (h.kind == Hit::strike)
        {
            // Low string first = the hand moves DOWN (guitar); high string first = UP.
            c.stroke = h.spreadScale >= 0.75f && h.voiceCount > 1 ? (h.descending ? up : down) : together;
            for (int i = 0; i < h.voiceCount; ++i)
            {
                const int v = h.voices[size_t(i)];
                const int midi = noteFor(notes, n, v);
                if (midi >= 0 && midi < 128) c.sounds.push_back(midi);
                if (board != nullptr && board->valid)
                {
                    int s2 = v == voiceDrone && k.drone >= 0 ? k.drone : -1, fret = 0;
                    if (s2 < 0 && v >= voiceSemitone && v < voiceDrone)
                    {   // a walking bass: on the string that reaches it
                        for (int t = k.strings - 1; t >= 0 && s2 < 0; --t)
                            if (t != k.drone && midi - k.open[size_t(t)] >= 0 && midi - k.open[size_t(t)] <= 7) { s2 = t; fret = midi - k.open[size_t(t)]; }
                    }
                    else if (s2 < 0) { s2 = stringOf(*board, notes, n, v); fret = s2 >= 0 ? board->fret[size_t(s2)] : 0; }
                    if (s2 >= 0) c.fret[size_t(s2)] = std::max(0, fret);
                }
                else
                {
                    const bool isLeft = v == voiceOctaveBelow || v >= voiceSemitone || (v >= 0 && v < hands);
                    auto& hand = isLeft ? c.left : c.right;
                    if (std::find(hand.begin(), hand.end(), midi) == hand.end()) hand.push_back(midi);
                }
            }
            // Strings tuned / fretted to the same pitch are strummed together.
            if (board != nullptr && board->valid && h.voiceCount > 1)
                for (int s2 = 0; s2 < k.strings; ++s2)
                    for (int t = 0; t < k.strings && c.fret[size_t(s2)] < 0; ++t)
                        if (c.fret[size_t(t)] >= 0 && board->fret[size_t(s2)] >= 0 && board->note(t) == board->note(s2)) c.fret[size_t(s2)] = board->fret[size_t(s2)];
            std::sort(c.left.begin(), c.left.end());
            std::sort(c.right.begin(), c.right.end());
        }
        out.columns.push_back(std::move(c));
    }
    return out;
}

// "C4", "F#".
inline std::string noteName(int midi, bool octave = true, bool sharp = false)
{
    static const char* names[] { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    static const char* sharps[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (midi < 0) return "";
    return std::string((sharp ? sharps : names)[midi % 12]) + (octave ? std::to_string(midi / 12 - 1) : std::string());
}
// v0.11.0: black keys named to fit the chord: E is E G# B, C minor is C Eb G.
struct Spelling
{
    std::array<bool, 12> sharp {};
    std::string name(int midi, bool octave) const
    { return midi >= 0 && midi % 12 == 6 && !sharp[6] ? "Gb" + (octave ? std::to_string(midi / 12 - 1) : std::string()) : noteName(midi, octave, midi >= 0 && sharp[size_t(midi % 12)]); }
    static Spelling of(const std::vector<int>& notes)
    {
        std::array<bool, 12> h {};
        for (int n : notes) if (n >= 0) h[size_t(n % 12)] = true;
        Spelling s;
        s.sharp[1] = (h[9] && !(h[10] && h[5])) || (h[4] && h[11]) || (h[6] && h[10] && !h[3]);
        s.sharp[3] = h[11] && !h[0] && (!h[8] || h[4]);
        s.sharp[6] = !(h[3] && (h[10] || h[0]));
        s.sharp[8] = h[4] && !h[5] && !(h[1] && !h[11] && !h[9]);
        s.sharp[10] = h[6] && h[1] && !h[3];
        return s;
    }
    static Spelling of(const int* notes, int count) { return of(std::vector<int>(notes, notes + std::max(0, count))); }
};
// "x32010" (frets above 9 are separated: "x-10-12-12-11-10").
inline std::string shapeText(const Fretboard& b)
{
    const int n = b.neck.strings;
    const bool wide = *std::max_element(b.fret.begin(), b.fret.begin() + n) > 9;
    std::string s;
    for (int i = 0; i < n; ++i)
    {
        if (wide && i) s += '-';
        s += b.fret[size_t(i)] < 0 ? std::string("x") : std::to_string(b.fret[size_t(i)]);
    }
    return s;
}
// The strokes in one line: "v . v ^ . ^ v ^" (v = down, ^ = up, o = together, x = stop).
inline std::string strokeLine(const Strip& s)
{
    std::string line;
    for (const auto& c : s.columns) { if (!line.empty()) line += ' '; line += c.stroke == down ? 'v' : c.stroke == up ? '^' : c.stroke == together ? 'o' : c.stroke == stop ? 'x' : '.'; }
    return line;
}
// The same as text, for the clipboard.
inline std::string text(const std::string& title, const int* notes, int count, const Fretboard* board, const Strip& s)
{
    std::string out = title + "\n", margin = "  ";
    const auto cell = [](std::string t, char fill) { while (t.size() < 4) t += fill; return t; };
    if (board != nullptr && board->valid)
    {
        const auto& k = board->neck;
        out += std::string(instrumentName(board->instrument)) + "   Tuning: " + PnordeStringTunings::describe(board->instrument, board->setup) + "\n";
        out += "Shape: " + shapeText(*board) + (k.capo > 0 ? "   (frets count from the capo)" : "") + (board->exact ? "" : "   (nearest shape: same note names)") + "\n\n";
        size_t widest = 1;
        for (int i = 0; i < k.strings; ++i) widest = std::max(widest, std::string(k.name[size_t(i)]).size());
        margin = std::string(widest + 1, ' ');
        for (int i = k.strings - 1; i >= 0; --i)
        {
            std::string label = k.name[size_t(i)];
            label.resize(widest, ' ');
            out += label + "|";
            for (const auto& c : s.columns)
                out += cell(c.stroke == stop ? "-x" : c.fret[size_t(i)] < 0 ? "-" : "-" + std::to_string(c.fret[size_t(i)]), '-');
            out += "|\n";
        }
    }
    else
    {
        const int hands = PnordeHands::splitHands(notes, count);
        std::string leftHand, rightHand;
        const auto spell = Spelling::of(notes, count);
        for (int i = 0; i < count; ++i) (i < hands ? leftHand : rightHand) += spell.name(notes[i], true) + " ";
        out += "RIGHT  " + rightHand + "\n" + (leftHand.empty() ? "" : "LEFT   " + leftHand + "\n") + "\n";
        for (int side = 0; side < 2; ++side)
        {
            out += side == 0 ? "R|" : "L|";
            for (const auto& c : s.columns)
            {
                const auto& hand = side == 0 ? c.right : c.left;
                out += cell(c.stroke == stop ? "x" : hand.empty() ? "." : hand.size() > 1 ? "O" + std::to_string(hand.size()) : spell.name(hand[0], true), ' ');
            }
            out += "|\n";
        }
        out += "(O3 = three notes of that hand together)\n";
    }
    out += margin;
    for (const auto& c : s.columns) out += cell(c.stroke == down ? " v" : c.stroke == up ? " ^" : "", ' ');
    out += "\n" + margin;
    for (const auto& c : s.columns) out += cell(" " + c.count, ' ');
    return out + "\n" + (s.swung ? "(swung)\n" : "");
}
}
