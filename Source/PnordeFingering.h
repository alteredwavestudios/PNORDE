// ============================================================================
// PnordeFingering.h - which string, which fret, which finger (v0.21.0)
// ============================================================================
// WHAT IT DOES
//   Takes a line of single notes (a melody or a bass line) and finds a comfortable way to play it:
//     strings   string, fret and finger for every note, and which finger or pick direction strikes it
//     keys      the finger for every key, right hand or left hand
//   It also writes the line down as a TAB in plain letters (COPY TAB).
//
// WHO USES IT
//   PnordeComposerLine.inl: COMPOSITION > LEARN > YOUR LINE.
//
// HOW IT WORKS
//   Every note can be played in several places. Each place costs something: high frets, a stretched hand, a weak
//   finger. Going from one place to the next costs something, too: moving the hand, jumping over strings, and
//   more so when there is little time. The way with the lowest sum is found by dynamic programming: for every
//   place of a note we remember only the cheapest way to get there. So the result is the best of all ways, not
//   a guess note by note. Where the hand is = `position`, the fret under the first finger. An open string does
//   not need the hand, so it can stay or move on meanwhile.
//   Background: docs/LINE_RESEARCH_v0.21.0.md.
//
// HOW TO CHANGE IT
//   what is comfortable     the numbers in stay() and go(), and for the piano in keyCost()
//   another way to play     Way + wayName() + the places where `way` is asked
//   another bass tuning     one line at the end of bassTunings() (songs save its number: append only)
//
// BE CAREFUL
//   No JUCE. Strings are counted in the order of their tuning: 0 = the first one of PnordeStringTunings
//   (the thickest; on a banjo the short one). fromTop() turns them round for a TAB: thin one on top.
// ============================================================================
#pragma once
#include "PnordeStringTunings.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

namespace PnordeFingering
{
constexpr int bassGuitar = 100;                                 // beside PnordeStringTunings::Instrument
enum Way { easy = 0, handStays, noOpenStrings, wayCount };
inline const char* wayName(int w) noexcept { static constexpr const char* n[] { "EASY FINGERING", "HAND STAYS PUT", "NO OPEN STRINGS" }; return n[std::clamp(w, 0, wayCount - 1)]; }
inline const char* waySays(int w) noexcept
{
    static constexpr const char* n[] { "low frets and open strings where they help", "as few moves of the hand as possible", "every note is held by a finger: same sound everywhere, easy to move to another key" };
    return n[std::clamp(w, 0, wayCount - 1)];
}

struct Board
{
    int strings = 0;
    std::array<int, 6> open {};
    std::array<std::string, 6> name;
    int drone = -1, frets = 15, capo = 0;
    bool wide = false;                                           // a small neck: every finger reaches two frets (mandolin)
};
inline const std::vector<PnordeStringTunings::Tuning>& bassTunings()
{
    static const std::vector<PnordeStringTunings::Tuning> list {
        { "4 STRINGS  E A D G",     "4 STRINGS", 4, { 28, 33, 38, 43, 0, 0 },    { "E", "A", "D", "G", "", "" } },
        { "5 STRINGS  B E A D G",   "5 STRINGS", 5, { 23, 28, 33, 38, 43, 0 },   { "B", "E", "A", "D", "G", "" } },
        { "DROP D  D A D G",        "4 STRINGS", 4, { 26, 33, 38, 43, 0, 0 },    { "D", "A", "D", "G", "", "" } },
        { "HALF STEP DOWN",         "4 STRINGS", 4, { 27, 32, 37, 42, 0, 0 },    { "Eb", "Ab", "Db", "Gb", "", "" } },
        { "LOW TUNING  B E A D",    "4 STRINGS", 4, { 23, 28, 33, 38, 0, 0 },    { "B", "E", "A", "D", "", "" } },
        { "HIGH C  E A D G C",      "5 STRINGS", 5, { 28, 33, 38, 43, 48, 0 },   { "E", "A", "D", "G", "C", "" } },
        { "6 STRINGS  B E A D G C", "6 STRINGS", 6, { 23, 28, 33, 38, 43, 48 },  { "B", "E", "A", "D", "G", "C" } },
    };
    return list;
}
// setup: the number of the tuning; for the other instruments with the capo (PnordeStringTunings::pack).
inline Board board(int instrument, int setup)
{
    Board b;
    const PnordeStringTunings::Tuning* t = nullptr;
    if (instrument == bassGuitar) { const auto& all = bassTunings(); t = &all[static_cast<size_t>(std::clamp(setup, 0, static_cast<int>(all.size()) - 1))]; b.frets = 17; }
    else
    {
        const auto& all = PnordeStringTunings::tunings(instrument);
        if (all.empty()) return b;
        const int clean = PnordeStringTunings::clean(instrument, setup);
        t = &all[static_cast<size_t>(PnordeStringTunings::tuningOf(clean))]; b.capo = PnordeStringTunings::capoOf(clean);
        b.wide = instrument == PnordeStringTunings::mandolin && PnordeStringTunings::tuningOf(clean) < 4;
        b.frets = std::max(5, (instrument == PnordeStringTunings::ukulele ? 12 : instrument == PnordeStringTunings::oud ? 10 : 15) - b.capo);
    }
    b.strings = t->strings; b.drone = t->drone;
    for (int s = 0; s < b.strings; ++s) { b.open[static_cast<size_t>(s)] = t->open[static_cast<size_t>(s)] + b.capo; b.name[static_cast<size_t>(s)] = t->string[static_cast<size_t>(s)]; }
    return b;
}

// Beats. written: where the note stands on paper, without swing (-1 = the sixteenth that `start` belongs to).
struct Note { double start = 0.0, length = 0.5; int midi = 60; double written = -1.0; double onPaper() const noexcept { return written >= 0.0 ? written : std::floor(start * 4.0 + 0.26) / 4.0; } };
// Where a note is played. string -1: this instrument does not have it. finger: 0 = open string, 1 = first finger ... 4;
// on keys 1 = thumb ... 5. strike: 'i' 'm' = first and middle finger (bass), 'v' '^' = pick down and up.
struct Spot { int string = -1, fret = -1, finger = 0, position = 1; char strike = 0; };
struct Result
{
    std::vector<Spot> spots;
    int shift = 0;                                                // half steps: the whole line was moved by octaves to fit
    int folded = 0;                                               // so many single notes had to be moved by an octave, too
    std::vector<int> midi;                                        // what is really played
    double cost = 0.0;
};

namespace detail
{
// The finger that reaches this fret when the first finger is over `position`; 0 = none. stretched: it has to reach.
inline int fingerFor(const Board& b, int fret, int position, bool& stretched) noexcept
{
    const int up = fret - position;
    stretched = false;
    if (b.wide)
    {
        static constexpr int fingers[] { 1, 1, 2, 2, 3, 3, 4 };                 // from one fret below
        stretched = up == 5;
        return up < -1 || up > 5 ? 0 : fingers[up + 1];
    }
    if (up >= 0 && up <= 3) return up + 1;
    if (up == 4) { stretched = true; return 4; }
    return 0;
}
struct Place { int string, fret, position, finger; double cost; };
// What a place costs by itself.
inline double stay(int fret, int position, int finger, bool stretched, int way, bool bass) noexcept
{
    if (fret == 0) return way == noOpenStrings ? 7.0 : way == handStays ? 0.35 : 0.0;
    double c = 0.22 + 0.045 * fret + (fret > 12 ? 0.35 * (fret - 12) : 0.0);
    c += finger == 4 ? 0.16 : finger == 3 ? 0.06 : 0.0;
    if (stretched) c += bass && position < 6 ? 2.6 : 1.3;
    if (bass && position < 4 && finger == 4 && !stretched) c += 0.18;           // down there the frets are far apart
    return c;
}
// The price of going from one place to the next. gap = the time between them in beats: less time, higher price.
inline double go(const Place& a, const Place& z, double gap, int way, bool bass) noexcept
{
    const double hurry = std::clamp(0.5 / std::max(0.08, gap), 0.45, 2.6);
    const int move = std::abs(z.position - a.position), across = std::abs(z.string - a.string);
    double c = across == 0 ? 0.0 : across == 1 ? 0.20 : 0.35 + 0.35 * across;
    if (move > 0)
    {
        const bool free = a.fret == 0 || z.fret == 0;                             // an open string sounds while the hand moves
        c += (0.85 + 0.42 * move) * hurry * (free ? 0.55 : 1.0) * (way == handStays ? 3.2 : 1.0) * (bass ? 1.1 : 1.0);
    }
    if (a.fret > 0 && z.fret > 0 && a.finger == z.finger && a.string != z.string) c += 0.45 * hurry;      // the same finger hops over
    if (a.fret > 0 && z.fret > 0 && a.finger == z.finger && a.string == z.string && a.fret != z.fret && move == 0) c += 0.55 * hurry;
    return c;
}
}

// The octave in which most of the line fits on this board (0 = as it is).
inline int octaveFor(const std::vector<Note>& notes, int low, int high) noexcept
{
    int best = 0, fewest = std::numeric_limits<int>::max();
    for (int octave : { 0, 1, -1, 2, -2, 3, -3, 4, -4 })
    {
        int outside = 0;
        for (const auto& n : notes) if (n.midi + octave * 12 < low || n.midi + octave * 12 > high) ++outside;
        if (outside < fewest) { fewest = outside; best = octave; }
    }
    return best * 12;
}
// The lowest and the highest note of a board, and the octaves (in half steps) that put a line on it.
inline void range(const Board& b, int& low, int& high) noexcept
{ low = 127; high = 0; for (int s = 0; s < b.strings; ++s) { if (s == b.drone) continue; low = std::min(low, b.open[static_cast<size_t>(s)]); high = std::max(high, b.open[static_cast<size_t>(s)] + b.frets); } }
inline int octavesToFit(const std::vector<Note>& notes, const Board& b) noexcept { int low = 0, high = 127; range(b, low, high); return b.strings > 0 ? octaveFor(notes, low, high) : 0; }
// The best way to play the line on strings. bass: two fingers pluck, else a pick strikes.
inline Result onStrings(const std::vector<Note>& notes, const Board& b, int way = easy, bool bass = false)
{
    using namespace detail;
    Result out;
    if (notes.empty() || b.strings < 1) return out;
    int low = 127, high = 0;
    range(b, low, high);
    out.shift = octaveFor(notes, low, high);
    std::vector<std::vector<Place>> places(notes.size());
    for (size_t i = 0; i < notes.size(); ++i)
    {
        int midi = notes[i].midi + out.shift;
        if (midi < low || midi > high) ++out.folded;
        while (midi < low) midi += 12;
        while (midi > high) midi -= 12;
        out.midi.push_back(midi);
        for (int s = 0; s < b.strings; ++s)
        {
            const int fret = midi - b.open[static_cast<size_t>(s)];
            if (fret < 0 || fret > b.frets || (s == b.drone && fret != 0)) continue;
            if (fret == 0) { for (int p = 1; p <= std::max(1, b.frets - 3); ++p) places[i].push_back({ s, 0, p, 0, stay(0, p, 0, false, way, bass) }); continue; }
            for (int p = std::max(1, fret - (b.wide ? 5 : 4)); p <= std::min(fret + (b.wide ? 1 : 0), std::max(1, b.frets - 3)); ++p)
            {
                bool stretched = false;
                if (const int finger = fingerFor(b, fret, p, stretched); finger > 0) places[i].push_back({ s, fret, p, finger, stay(fret, p, finger, stretched, way, bass) });
            }
        }
    }
    // the cheapest way to every place
    std::vector<std::vector<double>> sum(notes.size());
    std::vector<std::vector<int>> from(notes.size());
    for (size_t i = 0; i < notes.size(); ++i)
    {
        sum[i].assign(places[i].size(), 0.0); from[i].assign(places[i].size(), -1);
        for (size_t z = 0; z < places[i].size(); ++z)
        {
            double best = i == 0 || places[i - 1].empty() ? 0.02 * places[i][z].position : std::numeric_limits<double>::max();
            if (i > 0) for (size_t a = 0; a < places[i - 1].size(); ++a)
            {
                const double c = sum[i - 1][a] + go(places[i - 1][a], places[i][z], notes[i].start - notes[i - 1].start, way, bass);
                if (c < best - 1.0e-9) { best = c; from[i][z] = static_cast<int>(a); }
            }
            sum[i][z] = best + places[i][z].cost;
        }
    }
    out.spots.assign(notes.size(), {});
    int at = -1;
    for (size_t i = notes.size(); i-- > 0;)
    {
        if (places[i].empty()) { at = -1; continue; }
        if (at < 0) { at = static_cast<int>(std::min_element(sum[i].begin(), sum[i].end()) - sum[i].begin()); out.cost += sum[i][static_cast<size_t>(at)]; }
        const auto& p = places[i][static_cast<size_t>(at)];
        out.spots[i] = { p.string, p.fret, p.finger, p.position, 0 };
        at = from[i][static_cast<size_t>(at)];
    }
    // the other hand
    bool sixteenths = false;
    for (const auto& n : notes) { const double x = n.start * 2.0; sixteenths = sixteenths || std::abs(x - std::round(x)) > 0.34; }
    int turn = 0;
    for (size_t i = 0; i < notes.size(); ++i)
    {
        if (bass)
        {   // two fingers take turns; after a rest the first one begins again
            if (i > 0 && notes[i].start - (notes[i - 1].start + notes[i - 1].length) > 0.9) turn = 0;
            out.spots[i].strike = turn++ % 2 == 0 ? 'i' : 'm';
        }
        else out.spots[i].strike = static_cast<long long>(std::llround(notes[i].start * (sixteenths ? 4.0 : 2.0))) % 2 == 0 ? 'v' : '^';      // on the beat down, between the beats up
    }
    return out;
}

// ---- keys ------------------------------------------------------------------------------------------------------------
inline bool black(int midi) noexcept { return ((0b010101001010 >> (midi % 12)) & 1) != 0; }
namespace detail
{
// From finger f to finger g while the melody goes `up` half steps (right hand; the left one is its mirror).
inline double keyCost(int f, int g, int up, bool toBlack) noexcept
{
    if (up == 0) return f == g ? 0.0 : 0.5;
    if (f == g) return 2.2 + 0.12 * std::abs(up);                                  // the hand jumps
    const int over = g - f;
    if ((up > 0) != (over > 0))
    {   // thumb under, or a finger over the thumb: only these, and only for small steps
        const bool under = up > 0 && g == 1 && f != 5, across = up < 0 && f == 1 && g != 5;
        if (!under && !across) return 6.0;
        return 0.9 + (std::abs(up) > 3 ? 0.9 * (std::abs(up) - 3) : 0.0) + (under && toBlack ? 0.8 : 0.0) + (std::max(f, g) == 4 ? 0.1 : 0.0);
    }
    const int fingers = std::abs(over), distance = std::abs(up);
    const bool thumb = f == 1 || g == 1;
    const double least = fingers == 1 ? 1.0 : fingers * 1.5 - 0.5, most = fingers * (thumb ? 2.6 : 2.2) + (thumb ? 2.4 : 0.3);
    return distance < least ? 0.8 * (least - distance) : distance > most ? 0.75 * (distance - most) : 0.0;
}
}
// Which finger plays which key: the cheapest way through all notes.
inline Result onKeys(const std::vector<Note>& notes, bool leftHand)
{
    Result out;
    if (notes.empty()) return out;
    const size_t n = notes.size();
    std::vector<std::array<double, 6>> sum(n); std::vector<std::array<int, 6>> from(n);
    const auto own = [&](size_t i, int f)
    { return (f == 4 ? 0.12 : f == 5 ? 0.10 : 0.0) + (black(notes[i].midi) ? (f == 1 ? 1.0 : f == 5 ? 0.45 : 0.0) : 0.0); };
    for (size_t i = 0; i < n; ++i) for (int g = 1; g <= 5; ++g)
    {
        double best = i == 0 ? 0.0 : 1.0e18; int before = 0;
        if (i > 0)
        {
            const double gap = notes[i].start - (notes[i - 1].start + notes[i - 1].length), ease = gap > 0.45 ? 0.35 : 1.0;      // a rest gives the hand time
            for (int f = 1; f <= 5; ++f)
            {
                const int up = (notes[i].midi - notes[i - 1].midi) * (leftHand ? -1 : 1);
                const double c = sum[i - 1][static_cast<size_t>(f)] + ease * detail::keyCost(f, g, up, black(notes[i].midi));
                if (c < best) { best = c; before = f; }
            }
        }
        sum[i][static_cast<size_t>(g)] = best + own(i, g); from[i][static_cast<size_t>(g)] = before;
    }
    int g = 1; for (int f = 2; f <= 5; ++f) if (sum[n - 1][static_cast<size_t>(f)] < sum[n - 1][static_cast<size_t>(g)]) g = f;
    out.cost = sum[n - 1][static_cast<size_t>(g)]; out.spots.assign(n, {});
    for (size_t i = n; i-- > 0;) { out.spots[i].finger = g; out.midi.push_back(notes[n - 1 - i].midi); g = from[i][static_cast<size_t>(g)]; }
    return out;
}

// ---- TAB in plain letters ---------------------------------------------------------------------------------------------
// The strings of a picture from top to bottom: the thin one on top, as in every TAB. By their place on the neck and not
// by their sound: the high g of a ukulele and the short string of a banjo are the lowest line.
inline std::vector<int> fromTop(const Board& b) { std::vector<int> order; for (int s = b.strings; --s >= 0;) order.push_back(s); return order; }
// So many equal parts of a beat that every note has a place of its own: 4 = sixteenths, 3 = triplets, 8 = thirty-seconds ...
inline int gridOf(const std::vector<Note>& notes) noexcept
{
    for (const int parts : { 4, 3, 8, 6, 12, 16 })
        if (std::all_of(notes.begin(), notes.end(), [parts](const Note& n) { const double x = n.onPaper() * parts; return std::abs(x - std::round(x)) < 0.02; })) return parts;
    return 24;
}
// Two characters for every sixteenth note (or for every part of a finer grid), two bars in a row, or one when they get
// too wide. barBeats: quarter notes in one bar, countBeats: in one count (0.5 in 6/8).
inline std::string tabText(const std::vector<Note>& notes, const std::vector<Spot>& spots, const Board& b, double barBeats, double total, const std::string& title, double countBeats = 1.0)
{
    std::string out = title + "\n";
    const int grid = gridOf(notes), perBar = std::max(1, static_cast<int>(std::lround(barBeats * grid))), bars = std::max(1, static_cast<int>(std::ceil(total / barBeats - 1.0e-6)));
    const int perCount = std::max(1, static_cast<int>(std::lround(countBeats * grid))), perRow = perBar * 2 <= 40 ? 2 : 1;
    size_t wide = 1; for (int s = 0; s < b.strings; ++s) wide = std::max(wide, b.name[static_cast<size_t>(s)].size());
    const auto order = fromTop(b);
    if (b.capo > 0) out += "capo " + std::to_string(b.capo) + "\n";
    for (int first = 0; first < bars; first += perRow)
    {
        const int last = std::min(bars, first + perRow);
        std::string count(wide + 1, ' ');
        for (int bar = first; bar < last; ++bar) for (int i = 0; i < perBar; ++i) { std::string c = i % perCount == 0 ? std::to_string(i / perCount + 1) : perCount >= 4 && perCount % 2 == 0 && i % perCount == perCount / 2 ? "&" : ""; c.resize(2, ' '); count += c; if (i == perBar - 1) count += " "; }
        out += "\n" + count + "\n";
        for (int s : order)
        {
            std::string row = b.name[static_cast<size_t>(s)]; row.resize(wide, ' '); row += "|";
            for (int bar = first; bar < last; ++bar)
            {
                std::string cells(static_cast<size_t>(perBar) * 2, '-');
                for (size_t i = 0; i < notes.size() && i < spots.size(); ++i)
                {
                    const int step = static_cast<int>(std::lround(notes[i].onPaper() * grid)) - bar * perBar;
                    if (spots[i].string != s || step < 0 || step >= perBar) continue;
                    const auto fret = std::to_string(spots[i].fret);
                    for (size_t k = 0; k < fret.size() && static_cast<size_t>(step) * 2 + k < cells.size(); ++k) cells[static_cast<size_t>(step) * 2 + k] = fret[k];
                }
                row += cells + "|";
            }
            out += row + "\n";
        }
    }
    return out;
}
}
