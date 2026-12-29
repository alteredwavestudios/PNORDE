// ============================================================================
// PnordeVoiceLeading.h - v0.12.0 how one chord turns into the next
// ============================================================================
// WHAT IT DOES
//   The same four chords can be played in thousands of ways. This file finds the
//   good ones for one player (guitar in your tuning, piano, strings ...) and
//   returns a short list of complete VARIATIONS of the whole progression: the
//   smoothest one, the easiest one, one whose top line climbs, one with big jumps
//   and so on. Every one of them can be played by that player.
//
// HOW IT WORKS (three steps)
//   1. candidates(): every way this player can hold ONE chord, each with a price
//      `own` (hard to grip, muddy, out of the player's usual range = expensive).
//   2. edge(): what happens between two of them: how far the voices travel, how far
//      the hand jumps, which notes stay, where bass and top line go.
//   (THIS CHORD on the VOICES page uses 1 and 2 for a single chord: shapes().)
//   3. variations(): for each TASTE (a set of prices, see tastes()) the cheapest
//      route through all chords, found with dynamic programming, and closed as a
//      loop so that the last chord also leads back to the first.
//
// HOW TO CHANGE IT
//   * a new variation: a line in tastes(). Bigger number = matters more. Negative
//     = is looked for (held -3 = "keep notes where they are").
//   * another player: instrumentOf() + PnordeBand::hands().
//   * what counts as smooth / hard: rate() and hardness() at the bottom.
//
// WHO USES IT: COMPOSITION, page VOICES (PnordeComposerVoices.inl, PnordeComposerPanel.inl).
// No JUCE. Runs on the editor's thread only (it allocates); a few milliseconds.
// ============================================================================
#pragma once
#include "PnordeChordDiagram.h"
#include "PnordeHands.h"
#include "PnordePiano.h"
#include "PnordeProgression.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>
#include <vector>
#include <type_traits>

// Which notes a chord uses, so that every voice has a short way to the next chord.
namespace PnordeVoiceLeading
{
using PnordeTheory::Chord;
using PnordeTheory::pc;
using PnordeChordDiagram::Fretboard;

// Who plays: instrument, tuning, range.
struct Player
{
    int performer = PnordeBand::piano;     // who plays (PnordeBand::Performer)
    int genre = PnordeBand::Pop;           // decides register, number of notes, favourite voicing
    int setup = 0;                         // string tuning + capo (PnordeStringTunings)
    int voicing = -1;                      // a voicing kind you insist on, -1 = the genre's
};
// The picture that belongs to a player: a neck, or a keyboard for everybody else.
inline int instrumentOf(int performer) noexcept
{
    switch (performer)
    {
        case PnordeBand::guitar: return PnordeChordDiagram::guitar;
        case PnordeBand::ukulele: return PnordeChordDiagram::ukulele;
        case PnordeBand::banjo: return PnordeChordDiagram::banjo;
        case PnordeBand::mandolin: return PnordeChordDiagram::mandolin;
        case PnordeBand::oud: return PnordeChordDiagram::oud;
        default: return PnordeChordDiagram::piano;
    }
}

// One way to hold one chord.
struct Voicing
{
    std::array<int, 12> notes {};      // low to high
    int count = 0;
    int left = 0;                      // PIANO: how many of them the left hand takes
    double own = 0.0;                  // price: 0 = lies perfectly under the hand
    bool strings = false;              // true: `board` shows the grip (or the nearest one, when it is not `exact`)
    Fretboard board;
    int low() const noexcept { return count > 0 ? notes[0] : 0; }
    int top() const noexcept { return count > 0 ? notes[static_cast<size_t>(count - 1)] : 0; }
    bool same(const Voicing& o) const noexcept
    { return count == o.count && std::equal(notes.begin(), notes.begin() + count, o.notes.begin()); }
};

namespace detail
{
// ---- 1a. necks: every grip a hand can hold -----------------------------------------
inline std::vector<Voicing> grips(const Chord& chord, const Player& who, size_t most)
{
    using namespace PnordeChordDiagram;
    const int instrument = instrumentOf(who.performer), setup = PnordeStringTunings::clean(instrument, who.setup);
    const auto k = neck(instrument, setup);
    const auto hand = PnordeBand::hands(who.genre, who.performer);
    const int wanted = PnordeTheory::notesOf(chord), bass = chord.bass >= 0 ? chord.bass : chord.root;
    const bool upsideDown = instrument == ukulele || k.drone >= 0;            // their lowest string is not the bass
    const int fewest = chord.power ? 2 : std::min(3, PnordeTheory::countNotes(wanted));
    std::map<std::vector<int>, Voicing> found;                                 // by sounding notes: the best grip for each
    Fretboard b;
    b.instrument = instrument; b.setup = setup; b.neck = k;
    // What a chord misses when a note is left out: the 5th first, the 3rd and 7th last.
    const auto missing = [&](int note)
    {
        const int i = pc(note - chord.root);
        return chord.power ? 30.0 : i == 0 ? 9.0 : i == 7 ? 3.5 : i == 3 || i == 4 ? 15.0 : i == 10 || i == 11 ? 12.0 : 8.0;
    };
    const auto weigh = [&]
    {
        int sounding = 0, has = 0, lowest = 999, highest = 0;
        double mean = 0.0;
        for (int s = 0; s < k.strings; ++s)
        {
            const int m = b.note(s);
            if (m < 0) continue;
            ++sounding; has |= 1 << pc(m); lowest = std::min(lowest, m); highest = std::max(highest, m); mean += m;
        }
        if (sounding < fewest) return;
        double cost = 0.0;
        for (int n = 0; n < 12; ++n) if ((wanted >> n & 1) && !(has >> n & 1)) cost += missing(n);
        if (cost > 14.0) return;                                                 // no longer the same chord
        const int needed = PnordeChordDiagram::detail::fingers(b);
        if (needed > 4) return;
        cost += PnordeChordDiagram::detail::shapeCost(b) + 0.35 * needed + (b.barreFret > 0 ? 0.8 : 0.0);
        if (!upsideDown && pc(lowest) != bass) cost += chord.bass >= 0 ? 12.0 : 4.5;
        cost += std::abs(mean / sounding - hand.centre) * 0.12 + 0.5 * std::max(0, hand.low - lowest) + 0.5 * std::max(0, highest - hand.high);
        cost += 2.2 * std::max(0, sounding - hand.maxNotes);
        if (!chord.power && hand.maxNotes >= std::min(5, k.strings)) cost += 0.9 * (k.strings - sounding);   // full chords ring on every string
        if (chord.power) cost += 1.5 * std::abs(sounding - 3);
        // A muted string BETWEEN sounding ones is hard to strum over.
        for (int s = 1, seen = b.note(0) >= 0, silent = 0; s < k.strings; ++s)
        {
            if (b.note(s) < 0) { silent += seen; continue; }
            cost += silent * (chord.power ? 5.0 : 2.0); silent = 0; seen = 1;
        }
        Voicing v;
        v.strings = true; v.board = b; v.board.valid = true; v.board.exact = true; v.own = cost;
        std::vector<int> made;
        for (int s = 0; s < k.strings; ++s) if (b.note(s) >= 0) made.push_back(b.note(s));
        std::sort(made.begin(), made.end());
        made.erase(std::unique(made.begin(), made.end()), made.end());
        v.count = static_cast<int>(made.size());
        std::copy(made.begin(), made.end(), v.notes.begin());
        const auto old = found.find(made);
        if (old == found.end() || cost < old->second.own) found[made] = v;
    };
    for (int from = 1; from <= 12; ++from)
    {   // a hand covers four frets; open strings are always there
        const auto fill = [&](const auto& self, int s) -> void
        {
            if (s == k.strings) { weigh(); return; }
            auto& fret = b.fret[static_cast<size_t>(s)];
            const int open = k.open[static_cast<size_t>(s)];
            fret = -1; self(self, s + 1);
            if (wanted >> pc(open) & 1) { fret = 0; self(self, s + 1); }
            if (s != k.drone)
                for (int f = from; f < from + 4; ++f) if (wanted >> pc(open + f) & 1) { fret = f; self(self, s + 1); }
            fret = -1;
        };
        fill(fill, 0);
    }
    std::vector<Voicing> list;
    for (auto& f : found) list.push_back(std::move(f.second));
    std::stable_sort(list.begin(), list.end(), [](const Voicing& a, const Voicing& c) { return a.own < c.own; });
    // The best of every region of the neck, not forty versions of one grip.
    std::array<int, 20> region {};
    std::vector<Voicing> out;
    for (const auto& v : list)
    {
        auto& here = region[static_cast<size_t>(std::clamp(v.low() / 3 - 8, 0, 19))];
        if (here >= 5) continue;
        ++here;
        out.push_back(v);
        if (out.size() >= most) break;
    }
    return out;
}

// ---- 1b. keyboards, sections, synths ---------------------------------------------------
inline void give(std::vector<Voicing>& list, const PnordeChordBuilder::Chord& c, int left, double own)
{
    if (!c.valid || c.count < 2) return;
    Voicing v;
    v.count = std::min(c.count, 12); v.left = left; v.own = own;
    for (int i = 0; i < v.count; ++i) v.notes[static_cast<size_t>(i)] = c.notes[static_cast<size_t>(i)];
    std::sort(v.notes.begin(), v.notes.begin() + v.count);
    v.count = static_cast<int>(std::unique(v.notes.begin(), v.notes.begin() + v.count) - v.notes.begin());
    if (v.low() < 24 || v.top() > 100) return;
    for (auto& old : list) if (old.same(v)) { old.own = std::min(old.own, v.own); return; }
    list.push_back(v);
}
// Every way this player can hold a chord, the best ones only.
inline std::vector<Voicing> positions(const Chord& chord, const Player& who, size_t most)
{
    std::vector<Voicing> list;
    const auto hand = PnordeBand::hands(who.genre, who.performer);
    const int pick = who.voicing >= 0 ? who.voicing : PnordeBand::planFor(who.genre, who.performer).voicing;
    if (chord.power)
    {
        for (int octave : { 24, 36, 48, 60 })
        {
            PnordeChordBuilder::Chord c;
            c.valid = true; c.count = 3;
            c.notes[0] = octave + chord.root; c.notes[1] = c.notes[0] + 7; c.notes[2] = c.notes[0] + 12;
            give(list, c, 0, std::abs(c.notes[1] - hand.centre) * 0.4);
            const auto full = c;
            c.notes[0] = full.notes[1]; c.notes[1] = full.notes[2]; c.notes[2] = full.notes[1] + 12;
            give(list, c, 0, std::abs(c.notes[1] - hand.centre) * 0.4 + 3.0);
        }
        return list;
    }
    const auto choices = PnordeBand::voicingChoices(who.performer, pick);
    const auto full = PnordeChordExtensions::generate(chord.quality, chord.root, 0, chord.tensions);
    for (size_t rank = 0; rank < choices.size(); ++rank)
    {
        const int kind = choices[rank];
        const double unusual = static_cast<double>(std::min<size_t>(rank, 4)) * 0.9 + (who.voicing >= 0 && rank > 0 ? 6.0 : 0.0);
        if (PnordeAdvancedVoicings::isPiano(kind))
        {
            const int style = kind - int(PnordeAdvancedVoicings::PianoTwoHands);
            if (style == PnordePiano::shell && !PnordeTheory::seventh(chord.quality)) continue;
            for (const auto& p : PnordePiano::positions(full, chord.root, chord.quality, style, chord.bass, hand.maxNotes, hand.centre))
                give(list, p.chord, p.left, p.cost + unusual);
            continue;
        }
        const int inversions = kind < 4 ? PnordeChordBuilder::voicingCount(chord.quality) : 1;
        for (int inversion = 0; inversion < inversions; ++inversion)
        {
            auto c = PnordeBand::detail::build(chord.quality, chord.root, chord.tensions, kind < 4 ? 0 : kind, inversion);
            if (!c.valid || c.count <= 0) continue;
            PnordeBand::trimTo(c, chord.root, hand.maxNotes);
            for (int shift : { -12, 0, 12 })
            {
                auto m = c;
                for (int i = 0; i < m.count; ++i) m.notes[static_cast<size_t>(i)] += shift;
                if (chord.bass >= 0)
                    if (const auto with = PnordeAdvancedVoicings::addBass(m, chord.root, chord.bass, 2); with.valid) m = with;
                std::sort(m.notes.begin(), m.notes.begin() + m.count);
                double cost = unusual + 3.0 * PnordeHands::roughness(m.notes.data(), m.count) + inversion * 0.7;
                double mean = 0.0;
                for (int i = 0; i < m.count; ++i)
                {
                    const int n = m.notes[static_cast<size_t>(i)];
                    mean += n;
                    cost += 1.5 * (std::max(0, hand.low - n) + std::max(0, n - hand.high));
                }
                cost += std::abs(mean / m.count - hand.centre) * 0.35;
                if (who.performer == PnordeBand::keys && !PnordeHands::playable(m.notes.data(), m.count)) continue;
                give(list, m, 0, cost);
            }
        }
    }
    // Some stacks (fourths, "So What") bring a note of their own. Here a chord is
    // exactly the chord you wrote, so those are left out.
    const int wanted = PnordeTheory::notesOf(chord);
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Voicing& v)
    { for (int i = 0; i < v.count; ++i) if (!(wanted >> pc(v.notes[static_cast<size_t>(i)]) & 1)) return true; return false; }), list.end());
    std::stable_sort(list.begin(), list.end(), [](const Voicing& a, const Voicing& b) { return a.own < b.own; });
    if (list.size() > most) list.resize(most);
    return list;
}
}

// Every good way for this player to hold this chord, best first.
inline std::vector<Voicing> candidates(const Chord& chord, const Player& who, size_t most = 36)
{
    return instrumentOf(who.performer) == PnordeChordDiagram::piano ? detail::positions(chord, who, most) : detail::grips(chord, who, most);
}
// Notes you chose by hand. board.exact / playable() tell whether this player can do it. When nobody can hold exactly
// these notes, `board` is the nearest shape with the same note names (exact == false): a picture shows it and says so.
// (Until v0.19.0 it was thrown away, and a ukulele or a mandolin song got pictures of a piano.)
inline Voicing ownNotes(const int* notes, int count, const Player& who)
{
    Voicing v;
    v.count = std::clamp(count, 0, 12);
    std::copy(notes, notes + v.count, v.notes.begin());
    std::sort(v.notes.begin(), v.notes.begin() + v.count);
    const int instrument = instrumentOf(who.performer);
    if (instrument != PnordeChordDiagram::piano)
    {
        v.strings = true;
        v.board = PnordeChordDiagram::fretboard(v.notes.data(), v.count, instrument, who.setup);
    }
    else if (who.performer == PnordeBand::piano) v.left = PnordeHands::splitHands(v.notes.data(), v.count);
    return v;
}
// Can the hand really do it?
inline bool playable(const Voicing& v, const Player& who) noexcept
{
    if (v.strings) return v.board.valid && v.board.exact;
    return who.performer != PnordeBand::piano && who.performer != PnordeBand::keys ? v.count > 0 : PnordeHands::playable(v.notes.data(), v.count);
}

// ---- 2. between two chords --------------------------------------------------------------------
struct Edge
{
    double travel = 0.0;     // semitones an average voice moves
    double hand = 0.0;       // how far the hand jumps (frets, or keys / 3)
    int held = 0;            // notes that simply stay
    int bass = 0, top = 0;   // where the outer voices go, in semitones
    bool sameShape = false;  // the whole grip slides
    bool oneHand = false;    // PIANO: the left hand plays only one of the two chords
};
// Where on the neck the hand is.
inline double gripCentre(const Fretboard& b) noexcept
{
    double sum = 0.0; int n = 0;
    for (int s = 0; s < b.neck.strings; ++s) if (b.fret[static_cast<size_t>(s)] > 0) { sum += b.fret[static_cast<size_t>(s)]; ++n; }
    return n > 0 ? sum / n : -1.0;           // -1 = only open strings: the hand is free
}
// The way from one voicing to the next: who moves, how far, how hard it is.
inline Edge edge(const Voicing& a, const Voicing& b) noexcept
{
    Edge e;
    const int skipA = a.left < a.count ? a.left : 0, skipB = b.left < b.count ? b.left : 0;   // a pianist's left hand jumps on purpose
    e.travel = PnordeHands::motion(a.notes.data() + skipA, a.count - skipA, b.notes.data() + skipB, b.count - skipB);
    for (int i = 0; i < a.count; ++i) for (int j = 0; j < b.count; ++j) e.held += a.notes[static_cast<size_t>(i)] == b.notes[static_cast<size_t>(j)];
    e.bass = b.low() - a.low(); e.top = b.top() - a.top();
    e.oneHand = (a.left > 0) != (b.left > 0);
    e.sameShape = a.count == b.count && a.count > 1;
    for (int i = 1; e.sameShape && i < a.count; ++i) e.sameShape = b.notes[static_cast<size_t>(i)] - a.notes[static_cast<size_t>(i)] == e.bass;
    if (a.strings && b.strings)
    {
        const double ca = gripCentre(a.board), cb = gripCentre(b.board);
        int kept = 0;
        for (int s = 0; s < a.board.neck.strings; ++s) kept += a.board.fret[static_cast<size_t>(s)] > 0 && a.board.fret[static_cast<size_t>(s)] == b.board.fret[static_cast<size_t>(s)];
        e.hand = (ca < 0.0 || cb < 0.0 ? 0.0 : std::abs(ca - cb)) + (kept > 0 ? 0.0 : 0.6);
    }
    else if (a.count > skipA && b.count > skipB)
        e.hand = (std::abs(a.notes[static_cast<size_t>(skipA)] - b.notes[static_cast<size_t>(skipB)]) + std::abs(e.top)) / 6.0;
    return e;
}
// Which voice becomes which: every voice of the smaller chord gets one partner, no
// lines cross, as little movement as possible. Pairs are {voice here, voice there}.
inline std::vector<std::pair<int, int>> pairs(const Voicing& a, const Voicing& b)
{
    const int na = a.count, nb = b.count;
    if (na == 0 || nb == 0) return {};
    const bool flip = na > nb;
    const auto& s = flip ? b : a;            // s = the smaller chord
    const auto& l = flip ? a : b;
    const int n = s.count, m = l.count;
    std::array<std::array<double, 13>, 13> cost {};
    std::array<std::array<bool, 13>, 13> take {};
    for (int i = 1; i <= n; ++i)
        for (int j = 0; j <= m; ++j)
        {
            const auto I = static_cast<size_t>(i), J = static_cast<size_t>(j);
            cost[I][J] = 1.0e9;
            if (j == 0) continue;
            const double with = cost[I - 1][J - 1] + std::abs(s.notes[I - 1] - l.notes[J - 1]), without = cost[I][J - 1];
            take[I][J] = with <= without;
            cost[I][J] = std::min(with, without);
        }
    std::vector<std::pair<int, int>> out;
    for (int i = n, j = m; i > 0 && j > 0;)
    {
        if (take[static_cast<size_t>(i)][static_cast<size_t>(j)]) { --i; --j; out.push_back(flip ? std::pair { j, i } : std::pair { i, j }); }
        else --j;
    }
    std::reverse(out.begin(), out.end());
    return out;
}

// ---- 3. tastes and routes ------------------------------------------------------------------------
struct Taste
{
    const char* name; const char* say;
    double travel, hand, own, held, rootless, together, climb, fall, shape, narrow;
    // travel    price per semitone the voices move       hand    price per fret / key jump
    // own       price of an awkward grip                 held    price per note that stays (negative = wanted)
    // rootless  price when the bass is not the root      together  price when bass and top move the same way
    // climb / fall  price when the top line goes the other way    shape  price when the grip changes
    // narrow    price for a chord that is packed together
};
// SMOOTHEST, EASIEST TO PLAY, WIDE OPEN ...: the same rules with different prices.
// A new way through the chords is one more line here.
inline const std::vector<Taste>& tastes()
{
    static const std::vector<Taste> list {
        { "SMOOTHEST",        "every voice moves as little as it can",       8.0, 0.3, 0.35, -0.5,  0,  0,   0,   0,   0,  0 },
        { "EASIEST TO PLAY",  "simple grips, the hand hardly moves",         0.5, 1.6, 1.80,  0.0,  0,  0,   0,   0,   0,  0 },
        { "NOTES THAT STAY",  "shared notes ring through the change",        1.0, 0.4, 0.40, -3.2,  0,  0,   0,   0,   0,  0 },
        { "ROOTS BELOW",      "the bass plays the root of every chord",      1.3, 0.4, 0.60,  0.0, 40,  0,   0,   0,   0,  0 },
        { "TOP LINE CLIMBS",  "the highest notes make a rising melody",      0.8, 0.3, 0.45,  0.0,  0,  0, 5.0,   0,   0,  0 },
        { "TOP LINE FALLS",   "the highest notes make a falling melody",     0.8, 0.3, 0.45,  0.0,  0,  0,   0, 5.0,   0,  0 },
        { "OPPOSITE WAYS",    "bass and top move against each other",        0.9, 0.3, 0.45,  0.0,  0, 6.0,  0,   0,   0,  0 },
        { "ONE SHAPE SLIDES", "the same grip moves up and down",             0.3, 0.3, 0.50,  0.0,  0,  0,   0,   0, 9.0,  0 },
        { "WIDE OPEN",        "big spaces between the notes",                0.7, 0.3, 0.40,  0.0,  8,  0,   0,   0,   0, 0.45 },
        { "BIG JUMPS",        "every chord somewhere new",                  -0.9, 0.0, 1.10,  0.6, 10,  0,   0,   0,   0,  0 } };
    return list;
}
// One complete way through the progression.
struct Change { Edge edge; int rating = 0; };        // 0 smooth, 1 fine, 2 a jump
// One way through the whole song: its name, its chords, how smooth and how hard it is.
struct Variation
{
    std::string name, say;
    std::vector<Voicing> chords;                      // one per block
    std::vector<Change> changes;                      // chord i -> i + 1; the last one leads back to the start
    int smooth = 0;                                   // 0..100
    int hardest = 0;                                  // 0 easy, 1 medium, 2 hard
    bool canPlay = true;
};
// How hard a single grip is.
inline int hardness(const Voicing& v, const Player& who) noexcept
{
    if (v.strings)
    {
        if (!v.board.valid || !v.board.exact) return 3;
        auto b = v.board;
        const int fingers = PnordeChordDiagram::detail::fingers(b);
        int low = 99, high = 0;
        for (int f : b.fret) if (f > 0) { low = std::min(low, f); high = std::max(high, f); }
        const int points = (fingers >= 4) + (b.barreFret > 0) + (high > 0 && high - low >= 3) + (high >= 10);
        return points <= 1 ? 0 : points == 2 ? 1 : 2;
    }
    if (who.performer != PnordeBand::piano && who.performer != PnordeBand::keys) return 0;
    if (!PnordeHands::playable(v.notes.data(), v.count)) return 3;
    const int left = PnordeHands::splitHands(v.notes.data(), v.count);
    const int spanL = left > 1 ? v.notes[static_cast<size_t>(left - 1)] - v.notes[0] : 0, spanR = v.count > left ? v.top() - v.notes[static_cast<size_t>(left)] : 0;
    const int most = std::max(spanL, spanR);
    return most <= 12 ? 0 : most <= 14 ? 1 : 2;
}
// 0 = smooth, 1 = fine, 2 = a jump.
inline int rate(const Edge& e, bool strings) noexcept
{
    const double distance = strings ? std::max(e.hand * 0.75, e.travel * 0.55) : std::max(e.hand, e.travel * 0.75);
    return distance <= 2.0 ? 0 : distance <= 3.8 ? 1 : 2;
}
// Measure a finished row of voicings.
inline Variation measure(std::string name, std::string say, std::vector<Voicing> chords, const Player& who)
{
    Variation v;
    v.name = std::move(name); v.say = std::move(say); v.chords = std::move(chords);
    const size_t n = v.chords.size();
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        v.hardest = std::max(v.hardest, hardness(v.chords[i], who));
        v.canPlay = v.canPlay && playable(v.chords[i], who);
        if (n < 2) break;
        Change c;
        c.edge = edge(v.chords[i], v.chords[(i + 1) % n]);
        c.rating = rate(c.edge, v.chords[i].strings);
        sum += c.edge.travel;
        v.changes.push_back(c);
    }
    v.smooth = v.changes.empty() ? 100 : std::clamp(static_cast<int>(std::lround(100.0 - 13.0 * sum / static_cast<double>(v.changes.size()))), 0, 100);
    v.hardest = std::min(v.hardest, 2);
    return v;
}
// All variations of a progression for one player, the smoothest first. `first`: what
// the genre itself would play (offered as "THE GENRE'S OWN"), may be empty.
inline std::vector<Variation> variations(const PnordeProgression::Progression& p, const Player& who, const std::vector<Voicing>& first = {})
{
    std::vector<Variation> out;
    const size_t n = p.blocks.size();
    if (n == 0) return out;
    // Equal chords share their candidates.
    std::vector<std::vector<Voicing>> pool;
    std::vector<size_t> at(n);
    std::vector<std::string> known;
    for (size_t i = 0; i < n; ++i)
    {
        const auto& b = p.blocks[i];
        std::string key = PnordeTheory::romanText(b.chord, 0);
        for (int v = 0; v < b.count; ++v) key += "," + std::to_string(b.notes[static_cast<size_t>(v)]);
        const auto seen = std::find(known.begin(), known.end(), key);
        at[i] = static_cast<size_t>(seen - known.begin());
        if (seen != known.end()) continue;
        known.push_back(key);
        pool.push_back(b.count > 0 ? std::vector<Voicing> { ownNotes(b.notes.data(), b.count, who) } : candidates(b.chord, who));
        if (pool.back().empty()) return out;
    }
    // Every pair of neighbours is measured once, whatever the taste.
    std::map<std::pair<size_t, size_t>, std::vector<Edge>> edges;
    for (size_t i = 0; i < n && n > 1; ++i)
    {
        const std::pair key { at[i], at[(i + 1) % n] };
        auto& e = edges[key];
        if (!e.empty()) continue;
        for (const auto& a : pool[key.first]) for (const auto& b : pool[key.second]) e.push_back(edge(a, b));
    }
    const auto addUnlessKnown = [&](Variation v)
    {
        for (const auto& old : out)
        {
            bool same = true;
            for (size_t i = 0; i < n && same; ++i) same = old.chords[i].same(v.chords[i]);
            if (same) return;
        }
        out.push_back(std::move(v));
    };
    for (const auto& t : tastes())
    {
        const auto price = [&](const Edge& e, bool loop)
        {
            double c = t.travel * e.travel + t.hand * e.hand + t.held * e.held;
            if (t.together > 0.0 && e.bass != 0 && e.top != 0 && (e.bass > 0) == (e.top > 0)) c += t.together;
            if (t.shape > 0.0 && !e.sameShape) c += t.shape;
            if (e.oneHand) c += 90.0;                              // a left hand (the bass!) does not come and go
            if (loop) return c;                                    // the way back may break the line
            if (t.climb > 0.0) c += e.top <= 0 ? t.climb - e.top * 0.6 : std::max(0, e.top - 5) * 0.8;
            if (t.fall > 0.0) c += e.top >= 0 ? t.fall + e.top * 0.6 : std::max(0, -e.top - 5) * 0.8;
            return c;
        };
        const auto alone = [&](size_t i, const Voicing& v)
        {
            const auto& chord = p.blocks[i].chord;
            const int bass = chord.bass >= 0 ? chord.bass : chord.root;
            double c = t.own * v.own + (pc(v.low()) != bass ? t.rootless : 0.0);
            if (t.narrow > 0.0) c += t.narrow * std::max(0, 26 - (v.top() - v.low()));
            return c;
        };
        std::vector<int> route(n, 0);
        const auto& start = pool[at[0]];
        if (n == 1)
        {
            for (size_t c = 1; c < start.size(); ++c) if (alone(0, start[c]) < alone(0, start[static_cast<size_t>(route[0])]) - 1.0e-9) route[0] = static_cast<int>(c);
        }
        else
        {
            // Close the loop: try the most promising first chords one by one.
            std::vector<size_t> starts(start.size());
            for (size_t i = 0; i < starts.size(); ++i) starts[i] = i;
            std::stable_sort(starts.begin(), starts.end(), [&](size_t a, size_t b) { return alone(0, start[a]) < alone(0, start[b]); });
            if (starts.size() > 7) starts.resize(7);
            double bestTotal = 1.0e18;
            for (const size_t first_ : starts)
            {
                std::vector<double> total(start.size(), 1.0e18);
                total[first_] = alone(0, start[first_]);
                std::vector<std::vector<int>> back(n);
                for (size_t i = 1; i < n; ++i)
                {
                    const auto& here = pool[at[i]];
                    const auto& e = edges[{ at[i - 1], at[i] }];
                    std::vector<double> now(here.size(), 1.0e18);
                    back[i].assign(here.size(), 0);
                    for (size_t b = 0; b < here.size(); ++b)
                    {
                        const double self = alone(i, here[b]);
                        for (size_t a = 0; a < total.size(); ++a)
                        {
                            if (total[a] > 1.0e17) continue;
                            const double c = total[a] + self + price(e[a * here.size() + b], false);
                            if (c < now[b] - 1.0e-9) { now[b] = c; back[i][b] = static_cast<int>(a); }
                        }
                    }
                    total = std::move(now);
                }
                const auto& home = edges[{ at[n - 1], at[0] }];
                for (size_t a = 0; a < total.size(); ++a)
                {
                    const double c = total[a] + price(home[a * start.size() + first_], true);
                    if (c >= bestTotal - 1.0e-9) continue;
                    bestTotal = c;
                    int k = static_cast<int>(a);
                    for (size_t i = n; i-- > 1;) { route[i] = k; k = back[i][static_cast<size_t>(k)]; }
                    route[0] = k;
                }
            }
        }
        std::vector<Voicing> chords;
        for (size_t i = 0; i < n; ++i) chords.push_back(pool[at[i]][static_cast<size_t>(route[i])]);
        addUnlessKnown(measure(t.name, t.say, std::move(chords), who));
    }
    // SMOOTHEST keeps its promise: when another taste happened to find less movement, it gets
    // those chords (and the other name goes, because it would be the same thing twice).
    if (!out.empty() && out.front().name == tastes().front().name)
        for (size_t i = 1; i < out.size(); ++i)
            if (out[i].smooth > out.front().smooth)
            {
                out[i].name = out.front().name; out[i].say = out.front().say;
                out.front() = std::move(out[i]);
                out.erase(out.begin() + static_cast<std::ptrdiff_t>(i--));
            }
    std::stable_sort(out.begin(), out.end(), [](const Variation& a, const Variation& b) { return a.smooth > b.smooth; });
    if (first.size() == n) out.insert(out.begin(), measure("THE GENRE'S OWN", "how this style usually plays it", first, who));
    return out;
}

// ---- ropes ---------------------------------------------------------------------------------------
constexpr int farthestSlide = 12;      // semitones: beyond an octave it is a jump, not a slide
// For every voice of `to`: where it comes from, in semitones (-3 = from 3 below, 0 = no rope).
inline std::array<int, 12> slides(const Voicing& from, const Voicing& to, const std::vector<std::pair<int, int>>& joins) noexcept
{
    std::array<int, 12> out {};
    for (const auto& [a, b] : joins)
    {
        if (a >= from.count || b >= to.count) continue;
        const int by = from.notes[static_cast<size_t>(a)] - to.notes[static_cast<size_t>(b)];
        if (std::abs(by) <= farthestSlide) out[static_cast<size_t>(b)] = by;
    }
    return out;
}
// Ropes that sound natural: voices that move by one to four semitones.
inline std::vector<std::pair<int, int>> naturalJoins(const Voicing& from, const Voicing& to)
{
    std::vector<std::pair<int, int>> out;
    for (const auto& p : pairs(from, to))
    {
        const int by = std::abs(from.notes[static_cast<size_t>(p.first)] - to.notes[static_cast<size_t>(p.second)]);
        if (by >= 1 && by <= 4) out.push_back(p);
    }
    return out;
}

// ---- v0.13.0: one chord, every shape ---------------------------------------------------------------
// The THIS CHORD side of the VOICES page. variations() finds ways for the whole song; this lists the
// inversions and shapes of ONE chord, each with how well it joins the chord before and the one after.
struct Shape
{
    Voicing voicing;
    int lowest = 0;                 // the chord note at the bottom: 0 root, 1 third, 2 fifth, 3 seventh, 4 a colour
    int rating = 0;                 // 0 smooth, 1 fine, 2 a jump: the worse of the two sides
    int effort = 0;                 // hardness()
    double price = 0.0;             // small = near its neighbours and easy to hold
    std::string name;               // "1st inversion, close", "barre, fret 5"
};
// Half steps that all voices together travel from chord to chord. again: the last one leads back.
inline int journey(const std::vector<Voicing>& chords, bool again)
{
    int sum = 0;
    const size_t n = chords.size();
    for (size_t i = 0; i + (again ? 0 : 1) < n && n > 1; ++i)
    {
        const auto& a = chords[i]; const auto& b = chords[(i + 1) % n];
        for (const auto& [x, y] : pairs(a, b)) sum += std::abs(a.notes[static_cast<size_t>(x)] - b.notes[static_cast<size_t>(y)]);
    }
    return sum;
}
// The same chords twice, for the explanation on the VOICES page: every chord built up from its root
// (joined = false), or every chord turned so that it begins where the last one was (joined = true).
inline std::vector<Voicing> example(const std::vector<Chord>& chords, bool joined)
{
    std::vector<Voicing> out;
    for (const auto& c : chords)
    {
        std::vector<int> steps;                            // root, third, fifth, seventh above the root
        for (int n : PnordeTheory::listNotes(PnordeTheory::notesOf({ c.root, c.quality, c.tensions, c.power, -1 }), c.root))
            if (PnordeTheory::partOf(c, n) < 4 && steps.size() < 4) steps.push_back(pc(n - c.root));
        Voicing best; double least = 1.0e9;
        const int size = static_cast<int>(steps.size());
        for (int turn = 0; turn < (joined && !out.empty() ? size : 1); ++turn)
            for (int octave = joined && !out.empty() ? 36 : 48; octave <= (joined && !out.empty() ? 72 : 48); octave += 12)
            {
                Voicing v; v.count = size;
                for (int i = 0; i < size; ++i) { const int k = turn + i; v.notes[static_cast<size_t>(i)] = octave + c.root + steps[static_cast<size_t>(k % size)] + (k >= size ? 12 : 0); }
                double cost = 0.0;
                if (!out.empty()) for (const auto& [a, b] : pairs(out.back(), v)) cost += std::abs(out.back().notes[static_cast<size_t>(a)] - v.notes[static_cast<size_t>(b)]);
                if (cost < least) { least = cost; best = v; }
            }
        out.push_back(best);
    }
    return out;
}
// What a player would call this shape.
inline std::string shapeName(const Chord& chord, const Voicing& v)
{
    if (v.strings)
    {
        int low = 99; bool open = false;
        for (int s = 0; s < v.board.neck.strings; ++s) { const int f = v.board.fret[static_cast<size_t>(s)]; if (f > 0) low = std::min(low, f); open = open || (f == 0 && s != v.board.neck.drone); }
        if (low == 99) return "open strings";
        if (v.board.barreFret > 0) return "barre, fret " + std::to_string(v.board.barreFret);
        return open && low <= 3 ? "open shape" : "fret " + std::to_string(low);
    }
    static const char* turn[] { "root position", "1st inversion", "2nd inversion", "3rd inversion", "colour in the bass" };
    const int span = v.top() - v.low();
    return std::string(turn[std::clamp(PnordeTheory::partOf(chord, v.low()), 0, 4)]) + (chord.power ? "" : span <= 12 ? ", close" : span <= 19 ? ", open" : ", wide");
}
// How one shape does between its neighbours. before / after may be null.
inline Shape judge(const Chord& chord, const Player& who, Voicing v, const Voicing* before, const Voicing* after)
{
    const bool turned = instrumentOf(who.performer) == PnordeChordDiagram::ukulele || instrumentOf(who.performer) == PnordeChordDiagram::banjo;   // their lowest string is not the bass
    Shape s;
    if (who.performer == PnordeBand::piano && v.left == 0) v.left = PnordeHands::splitHands(v.notes.data(), v.count);
    if (v.strings)
    {   // the picture shows the grip you get when you take these notes
        const auto grip = ownNotes(v.notes.data(), v.count, who);
        if (grip.board.valid && grip.board.exact) v.board = grip.board;
    }
    s.lowest = PnordeTheory::partOf(chord, v.low());
    s.effort = hardness(v, who);
    s.price = v.own * 0.35 + (chord.bass < 0 && s.lowest > 0 && !turned ? 0.2 : 0.0);
    for (const auto* other : { before, after })
    {
        if (other == nullptr || other->count == 0) continue;
        const auto e = other == before ? edge(*other, v) : edge(v, *other);
        s.price += e.travel * 2.0 + e.hand * 0.3 - e.held * 0.3;
        s.rating = std::max(s.rating, rate(e, v.strings));
    }
    s.name = shapeName(chord, v);
    s.voicing = std::move(v);
    return s;
}
// Every shape this player has for the chord, the best fitting one first.
inline std::vector<Shape> shapes(const Chord& chord, const Player& who, const Voicing* before, const Voicing* after, size_t most = 48)
{
    std::vector<Shape> list;
    for (auto& v : candidates(chord, who, most)) list.push_back(judge(chord, who, std::move(v), before, after));
    std::stable_sort(list.begin(), list.end(), [](const Shape& a, const Shape& b) { return a.price < b.price; });
    return list;
}
// The next shape up (by = 1) or down (by = -1) from `now`: first by where the notes lie, then by the
// top note. -1 = there is none. This is what "inversion up / down" does on a real instrument.
inline int neighbourShape(const std::vector<Shape>& list, const Voicing& now, int by)
{
    const auto height = [](const Voicing& v) { double sum = 0.0; for (int i = 0; i < v.count; ++i) sum += v.notes[static_cast<size_t>(i)]; return v.count > 0 ? sum / v.count + v.top() * 0.001 : 0.0; };
    const double here = height(now);
    int best = -1; double nearest = 1.0e9;
    for (size_t i = 0; i < list.size(); ++i)
    {
        const double away = (height(list[i].voicing) - here) * by;
        if (away > 0.05 && away + list[i].voicing.own * 0.02 < nearest) { nearest = away + list[i].voicing.own * 0.02; best = static_cast<int>(i); }
    }
    return best;
}
}
