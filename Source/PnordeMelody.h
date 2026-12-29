// ============================================================================
// PnordeMelody.h - v0.15.0 a melody that follows the chords
// ============================================================================
// WHAT IT DOES
//   You give it chords (which notes, when they change, their highest note) and a few wishes
//   (how many notes, how many of them from the chord, how much tension, which shape). It
//   answers with a melody in which EVERY note has a job:
//     CHORD NOTE     belongs to the chord that sounds
//     PASSING        steps through between two notes, in one direction
//     NEIGHBOUR      steps away and comes straight back
//     SUSPENSION     stays from the chord before (preparation), rubs against the new chord
//                    on the strong beat, then steps DOWN into it (resolution)
//     RETARDATION    the same, but steps UP
//     LEANING        jumps in on a strong beat, steps out the other way (appoggiatura)
//     ESCAPE         steps away on a weak beat, then jumps back the other way
//     EARLY          a note of the next chord that comes too soon (anticipation)
//     COLOUR         a 7th, 9th, 11th or 13th that may stay, because you asked for that colour (v0.21.0)
//   A note that fits none of these is never written.
//
// WHO USES IT
//   PnordeBand::generate() (the COMPOSITION window), the MELODY page (pictures: jobsOf()) and
//   tests/test_v1500_melody.cpp, which checks all rules again with code of its own.
//
// HOW IT WORKS
//   1. rhythm()  bars get rhythms built from beats, with a form like A A B C (a thought, the
//                same again, something else, an end). Changes that shall hold a suspension
//                get the three moments it needs: before, on, after.
//   2. path()    for every note the scale gives about ten possible pitches. Every possibility
//                has a price: big jumps, no way back after a jump, far from the wished shape,
//                wrong job ... The cheapest way through ALL notes wins (dynamic programming
//                over pairs of notes, because a job needs the note before and after).
//   3. make()    runs path() several times and turns the price of "outside the chord" until
//                the share of chord notes is the one you asked for; the second round also
//                pays for repeating the first bar's movement, so the ear hears a motif.
//
// HOW TO CHANGE IT
//   * taste: the numbers in detail::leap() (jumps) and detail::price() (jobs).
//   * rhythms: detail::cells4() and cells6(), one line per way to fill a beat.
//   * a new shape of the line: a name in shapeNames() and a line in detail::height().
//   * a colour (v0.21.0): likes() says which notes it wants, tinted() which of them may stay.
//   * where the rules come from: docs/MELODY_RESEARCH_v0.15.0.md and docs/LINE_RESEARCH_v0.21.0.md.
//
// BE CAREFUL
//   Songs keep only the seed and the wishes, not the notes. If you change a number here, a saved
//   composition shows another melody when it is opened (what is already in the lanes stays).
//   Pitches are TENTHS of a semitone (600 = middle C), so quarter-tone scales work too.
// No JUCE. Editor thread only.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <type_traits>
#include <utility>

namespace PnordeMelody
{
// What a note does. The order is saved nowhere, but the pictures use it for their colours.
enum Job { chordNote = 0, passing, neighbour, suspension, retardation, leaning, escaping, early, unexplained, colourNote, jobCount };
inline const char* jobName(int job) noexcept
{
    static const char* names[jobCount] { "CHORD NOTE", "PASSING", "NEIGHBOUR", "SUSPENSION", "RETARDATION", "LEANING", "ESCAPE", "EARLY", "FREE", "COLOUR" };
    return names[std::clamp(job, 0, jobCount - 1)];
}
// The same in one plain sentence (tooltips).
inline const char* jobSays(int job) noexcept
{
    static const char* text[jobCount] {
        "belongs to the chord",
        "steps through between two notes",
        "steps away and comes back",
        "held over from the chord before, then steps down into the new chord",
        "held over from the chord before, then steps up into the new chord",
        "jumps in on the beat, then steps into the chord",
        "steps away, then jumps back the other way",
        "already belongs to the next chord",
        "a free note",
        "is not in the chord, but it colours it and may stay" };
    return text[std::clamp(job, 0, jobCount - 1)];
}
// The curve of the whole line. Saved by number: add new ones at the end.
enum Shape { arch = 0, wave, rising, falling, shapeCount };
inline const char* shapeName(int s) noexcept
{
    static const char* names[shapeCount] { "ONE BIG ARCH", "WAVES", "RISING", "FALLING" };
    return names[std::clamp(s, 0, shapeCount - 1)];
}
// How the strong notes sit above the chord's highest note. Saved by number.
enum Above { aboveFree = 0, aboveThirds, aboveSixths, aboveCount };
inline const char* aboveName(int a) noexcept
{
    static const char* names[aboveCount] { "FREE", "THIRDS", "SIXTHS" };
    return names[std::clamp(a, 0, aboveCount - 1)];
}

// v0.21.0 COLOUR: what the strong and the long notes like to be, counted from the root of their chord.
// Saved by number: add new ones at the end. `sweet` is how every melody was made before v0.21.0.
enum Colour { sweet = 0, openColour, strong, dreamy, floating, freeColour, colourCount };
inline const char* colourName(int c) noexcept
{
    static const char* names[colourCount] { "SWEET", "OPEN", "STRONG", "DREAMY", "FLOATING", "FREE" };
    return names[std::clamp(c, 0, colourCount - 1)];
}
inline const char* colourSays(int c) noexcept
{
    static const char* text[colourCount] { "3rds + 6ths", "4ths + 5ths", "roots, octaves", "7ths + 9ths", "11ths + 13ths", "anything" };
    return text[std::clamp(c, 0, colourCount - 1)];
}
// v0.21.0 MOVES IN: which jumps are cheap. Saved by number. `aMix` is how it was before.
enum Moves { aMix = 0, inSteps, bigLeaps, movesCount };
inline const char* movesName(int m) noexcept
{
    static const char* names[movesCount] { "A MIX", "STEPS", "BIG LEAPS" };
    return names[std::clamp(m, 0, movesCount - 1)];
}

// One chord under the melody. Times are sixteenth notes from the start.
struct ChordIn
{
    int start = 0, length = 16;
    int notes = 0;          // the notes it has, one bit per note name (bit 0 = C)
    int root = 0;           // 0..11
    int top = 72;           // its highest sounding note (MIDI)
};
// What you want. 0..100 are percent.
struct Wishes
{
    int key = 0;                        // 0..11
    std::vector<int> scale { 0, 20, 40, 50, 70, 90, 110 };   // tenths of a semitone above the key
    int chordNotes = 72;                // 60..100: how many notes belong to the chord. With fewer there is no room left for
                                        // the solutions every rub needs; 100 = only chord notes
    int tension = 45;                   // how many chord changes get a suspension (or its relatives)
    int busy = 45;                      // how many notes
    int shape = arch;
    int above = aboveSixths;
    int height = 0;                     // -1 lower, 0, +1 higher; -2 = the whole melody one octave down (v0.21.0)
    int colour = sweet, moves = aMix;   // v0.21.0. The first ones cost exactly what they did before: older songs keep their melody
    int reach = 50;                     // v0.21.0 how wide the melody may go: 50 = an octave and a half
    int repeats = 50;                   // v0.21.0 how strictly later bars move like the first one
    std::vector<std::pair<int, int>> given;         // v0.21.0 a rhythm of your own (start, length): one note each, `busy` is not used
    bool borrow = true;                 // may use notes of a chord that are not in the scale (the C# of A7 in C major)
    std::uint32_t seed = 1;
    int length = 64;                    // sixteenths, the whole piece
    int barSteps = 16;                  // sixteenths in one bar
    int grid = 1;                       // 1 = sixteenth notes, 2 = nothing shorter than an eighth
    std::vector<int> beats { 4, 4, 4, 4 };          // the beats of one bar, in sixteenths (6/8 = 6 6)
    std::vector<std::string> rhythms;   // the genre's own bars: 16 characters, x = a note starts
};
struct Note
{
    int start = 0, length = 4;          // sixteenths
    int pitch = 600;                    // tenths of a semitone, 600 = middle C
    int job = chordNote;
    int chord = 0;                      // which chord sounds when it starts
    bool held = false;                  // the note before goes on: no new stroke
    int velocity = 80;                  // 1..100
    int end() const noexcept { return start + length; }
};
struct Line
{
    std::vector<Note> notes;
    std::array<int, jobCount> count {}; // how many notes have which job
    int low = 0, high = 0;              // range it was allowed to use (tenths)
    bool borrowed = false;              // it uses a note that the scale does not have
    bool empty() const noexcept { return notes.empty(); }
    // Percent of all notes that belong to their chord.
    int share() const noexcept { return notes.empty() ? 0 : (100 * (count[chordNote] + count[colourNote]) + static_cast<int>(notes.size()) / 2) / static_cast<int>(notes.size()); }
};

namespace detail
{
constexpr double never = 1.0e6;
// Same dice for the same seed, on every computer.
struct Dice
{
    std::uint32_t s;
    explicit Dice(std::uint32_t seed) noexcept : s(seed * 2654435761u ^ 0x9E3779B9u) { if (s == 0) s = 1; for (int i = 0; i < 4; ++i) next(); }
    std::uint32_t next() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    int below(int n) noexcept { return n <= 1 ? 0 : static_cast<int>((next() >> 8) % static_cast<std::uint32_t>(n)); }
    double unit() noexcept { return (next() >> 8) / 16777216.0; }
    bool chance(int percent) noexcept { return below(100) < percent; }
};
inline int wrap(int v, int by) noexcept { return ((v % by) + by) % by; }

// ---- which notes are possible over a chord -------------------------------------------------
struct Pitch { int at = 0; bool inChord = false; int above = 0; bool tint = false; };   // above = semitones over the chord's root, 0..11; tint = a colour note
// How much does this colour like a note so far above the root? 0 = not at all, 1 = this is it.
inline double likes(int colour, int above) noexcept
{
    switch (colour)
    {
        case openColour: return above == 7 ? 1.0 : above == 5 ? 0.9 : 0.0;
        case strong:     return above == 0 ? 1.0 : above == 7 ? 0.25 : 0.0;
        case dreamy:     return above == 10 || above == 11 || above == 2 ? 1.0 : 0.0;
        case floating:   return above == 5 || above == 6 || above == 9 ? 1.0 : above == 8 ? 0.7 : 0.0;
        default:         return 0.0;
    }
}
// May a note that is NOT in the chord stay there as a colour? Not half a step above a note of the chord: that is
// the rub nobody wants to hold (the 4th over a major chord). And no flat 7th against a major one.
inline bool tinted(int colour, int above, int chordNotes, int root) noexcept
{
    if (colour == sweet || (colour != freeColour && likes(colour, above) <= 0.0)) return false;
    const auto has = [&](int up) { return (chordNotes >> wrap(root + up, 12) & 1) != 0; };
    return !has(above) && !has(above + 11) && !(above == 10 && has(11));
}
// Some chords bring a note the scale does not have (A7 in C major has C#). Then that note takes
// the place of its neighbour of the same letter: C# replaces C, but Ab replaces A.
inline bool raised(int x, const ChordIn& c, const std::vector<int>& scaleNames) noexcept
{
    const auto has = [&](int up) { return (c.notes >> wrap(c.root + up, 12) & 1) != 0; };
    const bool rootOutside = std::find(scaleNames.begin(), scaleNames.end(), c.root) == scaleNames.end();
    switch (wrap(x - c.root, 12))
    {
        case 0: return has(3) && has(6);                    // #ivo: a raised root; bVII, bVI ...: a lowered one
        case 2: case 4: case 11: return true;
        case 6: return !(has(3) && !has(7));                // #11 up, b5 down
        case 7: return !rootOutside;                        // Bm7 in C: F#.  Ab: Eb
        case 8: return has(4) && !has(7);                   // augmented up, b13 down
        case 9: return !(has(3) && has(6));                 // 13 up, the 7th of a dim7 down
        default: return false;                              // b9, minor 3rd, 11, b7
    }
}
inline std::vector<Pitch> choices(const ChordIn& c, const Wishes& w, int low, int high)
{
    // 1. The scale as note names in tenths (0..119), measured from C.
    std::vector<int> scale, names;
    for (int t : w.scale) scale.push_back(wrap(w.key * 10 + t, 120));
    std::sort(scale.begin(), scale.end());
    scale.erase(std::unique(scale.begin(), scale.end()), scale.end());
    for (int t : scale) if (t % 10 == 0) names.push_back(t / 10);
    const auto near = [](int a, int b) { const int d = wrap(a - b, 120); return std::min(d, 120 - d); };
    // 2. The chord's notes: the scale's own version when there is one (quarter tones), else as they are.
    std::vector<std::pair<int, int>> chord;                  // tenths, semitones above the root
    std::vector<int> extra;
    for (int n = 0; n < 12; ++n)
    {
        if (!(c.notes >> n & 1)) continue;
        int best = -1;
        for (int t : scale) if (near(t, n * 10) <= 5 && (best < 0 || near(t, n * 10) < near(best, n * 10))) best = t;
        chord.push_back({ best >= 0 ? best : n * 10, wrap(n - c.root, 12) });
        if (best < 0) extra.push_back(n);
    }
    if (!w.borrow)
    {   // only notes of the scale. A borrowed chord may have none or one of them (Gb in C major): then the notes
        // that do not rub count as well, those with no chord note a half step away (its 6th, its 9th ...).
        const auto whole = chord;
        chord.erase(std::remove_if(chord.begin(), chord.end(), [&](const auto& k) { return std::find(scale.begin(), scale.end(), k.first) == scale.end(); }), chord.end());
        // (And if every note of the scale rubs, there is no better and no worse: all of them.)
        const auto add = [&](int distance)
        {
            for (int t : scale)
                if (std::none_of(whole.begin(), whole.end(), [&](const auto& k) { return near(t, k.first) <= distance; }))
                    chord.push_back({ t, wrap(static_cast<int>(std::lround(t / 10.0)) - c.root, 12) });
        };
        if (chord.size() < 2) add(15);
        if (chord.empty()) add(-1);
    }
    const auto isChord = [&](int t) { for (const auto& k : chord) if (k.first == t) return true; return false; };
    std::vector<int> gone;
    for (int x : extra)
    {
        const int from = raised(x, c, names) ? -15 : 5, to = raised(x, c, names) ? -5 : 15;
        for (int t : scale)
        {
            int d = wrap(t - x * 10, 120); if (d > 60) d -= 120;
            if (d >= from && d <= to && !isChord(t)) gone.push_back(t);
        }
    }
    std::vector<int> all;
    for (int t : scale) if (std::find(gone.begin(), gone.end(), t) == gone.end()) all.push_back(t);
    if (w.borrow) for (int x : extra) all.push_back(x * 10);
    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());
    // 3. The same in every octave of the range.
    std::vector<Pitch> out;
    for (int octave = low / 120 * 120; octave <= high; octave += 120)
        for (int t : all)
        {
            const int at = octave + t;
            if (at < low || at > high) continue;
            Pitch p; p.at = at; p.above = wrap(static_cast<int>(std::lround(t / 10.0)) - c.root, 12);
            for (const auto& k : chord) if (k.first == t) { p.inChord = true; p.above = k.second; }
            if (!p.inChord && tinted(w.colour, p.above, c.notes, c.root)) p.inChord = p.tint = true;      // it may stay, like a note of the chord
            out.push_back(p);
        }
    return out;
}
// Is this one step of the scale? Two semitones at most; scales with five or six notes step wider.
inline bool isStep(int a, int b, bool wide) noexcept { const int d = std::abs(a - b); return d > 0 && d <= (wide ? 30 : 20); }

// ---- the rhythm --------------------------------------------------------------------------------------
struct Onset
{
    int start = 0, length = 4, chord = 0;
    int weight = 0;                 // 3 = one, 2 = the middle of the bar, 1 = another beat, 0 = "and", -1 = a sixteenth
    bool change = false;            // a new chord starts with it
    bool split = false;             // only here because the chord changes: the note before may simply go on
    bool wanted = false;            // a suspension is planned here
    bool gapAfter = false;          // a rest follows
    int bar = 0, place = 0;         // its bar and its place in it (to find the motif again)
    int like = -1;                  // the note of the first bar it answers to
};
struct Cell { const char* hits; int common; };      // common = how usual it is
inline const std::vector<Cell>& cells4()
{
    static const std::vector<Cell> list { { "x...", 10 }, { "....", 5 }, { "x.x.", 12 }, { "x..x", 5 }, { "..x.", 6 }, { ".x..", 1 },
                                          { "x.xx", 6 }, { "xxx.", 4 }, { "xx.x", 3 }, { "xxxx", 7 }, { "..xx", 2 } };
    return list;
}
inline const std::vector<Cell>& cells6()
{
    static const std::vector<Cell> list { { "x.....", 9 }, { "......", 4 }, { "x...x.", 10 }, { "x.x.x.", 9 }, { "x..x..", 3 }, { "..x.x.", 4 },
                                          { "x.xxx.", 3 }, { "x.x.xx", 3 }, { "xxxxxx", 2 } };
    return list;
}
// One bar as a row of x and dots.
inline std::string bar(const Wishes& w, Dice& dice)
{
    const double perBeat = 0.45 + 2.1 * std::clamp(w.busy, 0, 100) / 100.0;
    std::string best;
    // The genre's own rhythm, when it has about as many notes as you asked for.
    if (w.barSteps == 16 && !w.rhythms.empty() && dice.chance(55))
    {
        const auto& r = w.rhythms[static_cast<size_t>(dice.below(static_cast<int>(w.rhythms.size())))];
        if (r.size() >= 16 && std::abs(std::count(r.begin(), r.begin() + 16, 'x') - perBeat * 4.0) <= 1.6) best = r.substr(0, 16);
    }
    if (best.empty())
        for (int beat : w.beats)
        {
            const auto& cells = beat == 6 ? cells6() : cells4();
            const double want = perBeat * beat / 4.0;
            std::vector<double> price;
            double sum = 0.0;
            for (const auto& c : cells)
            {
                const std::string hits = c.hits;
                const double n = static_cast<double>(std::count(hits.begin(), hits.end(), 'x'));
                double p = c.common * std::exp(-(n - want) * (n - want) * 1.4);
                if (w.grid == 2) for (size_t i = 1; i < hits.size(); i += 2) if (hits[i] == 'x') p = 0.0;
                if (best.empty() && hits[0] != 'x') p *= 0.35;                   // most phrases start on the beat
                price.push_back(p); sum += p;
            }
            double roll = dice.unit() * sum;
            size_t k = 0;
            while (k + 1 < price.size() && (roll -= price[k]) > 0.0) ++k;
            std::string hits = cells[k].hits;
            hits.resize(static_cast<size_t>(beat), '.');
            best += hits;
        }
    best.resize(static_cast<size_t>(w.barSteps), '.');
    if (w.grid == 2) for (size_t i = 1; i < best.size(); i += 2) if (best[i] == 'x') { best[i] = '.'; best[i - 1] = 'x'; }
    if (best.find('x') == std::string::npos) best[0] = 'x';
    return best;
}
// How strong a place in the bar is.
inline int weightOf(const Wishes& w, int inBar) noexcept
{
    if (inBar == 0) return 3;
    int at = 0, number = 0;
    for (int beat : w.beats)
    {
        if (inBar == at) return number * 2 == static_cast<int>(w.beats.size()) ? 2 : 1;
        at += beat; ++number;
    }
    return inBar % 2 == 0 ? 0 : -1;
}
inline int chordAt(const std::vector<ChordIn>& chords, int at) noexcept
{
    int k = 0;
    for (size_t i = 0; i < chords.size(); ++i) if (chords[i].start <= at) k = static_cast<int>(i);
    return k;
}
inline bool sameHarmony(const ChordIn& a, const ChordIn& b) noexcept { return a.notes == b.notes && a.root == b.root; }

// Can a note of the old chord hang over into the new one and step down into it?
inline bool canHang(const ChordIn& old, const ChordIn& now, const Wishes& w)
{
    const auto before = choices(old, w, 600, 840), after = choices(now, w, 580, 840);
    for (const auto& a : before)
    {
        if (!a.inChord) continue;
        bool there = false, clash = false, lands = false;
        for (const auto& b : after)
        {
            if (b.at == a.at) { there = true; clash = !b.inChord; }
            lands |= b.inChord && b.at < a.at && isStep(a.at, b.at, w.scale.size() < 7);
        }
        if (there && clash && lands) return true;
    }
    return false;
}
// Which changes of chord hold a suspension: as many of the possible ones as TENSION asks for.
inline std::vector<char> hanging(const std::vector<ChordIn>& chords, const Wishes& w, Dice& dice)
{
    std::vector<char> out(chords.size(), 0);
    std::vector<size_t> can;
    for (size_t c = 1; c < chords.size(); ++c)
        if (!sameHarmony(chords[c - 1], chords[c]) && std::min(chords[c].length, w.length - chords[c].start) >= 4 * w.grid && canHang(chords[c - 1], chords[c], w)) can.push_back(c);
    int left = static_cast<int>(std::lround(can.size() * std::clamp(w.tension, 0, 100) / 100.0));
    if (left == 0 && w.tension >= 20 && !can.empty()) left = 1;
    for (; left > 0; --left)
    {
        const auto k = static_cast<size_t>(dice.below(static_cast<int>(can.size())));
        out[can[k]] = 1; can.erase(can.begin() + static_cast<std::ptrdiff_t>(k));
    }
    return out;
}

inline std::vector<Onset> rhythm(const std::vector<ChordIn>& chords, const Wishes& w, Dice& dice)
{
    const int bars = std::max(1, (w.length + w.barSteps - 1) / w.barSteps);
    // The form: letters of four bars. A = the thought, B = something else, C = the end.
    static const char* forms[] { "AABC", "ABAC", "AAAC", "ABBC" };
    const std::string form = forms[dice.below(3 + (w.busy > 40))];
    const std::string a = bar(w, dice), b = bar(w, dice);
    const auto letterOf = [&](int i) { return bars == 1 ? 'A' : i == bars - 1 ? 'C' : bars == 2 ? 'A' : form[static_cast<size_t>(i % 4)]; };
    std::vector<char> hit(static_cast<size_t>(w.length), 0);
    std::vector<int> rests;                                     // where the singer breathes
    const int half = [&] { int at = 0; for (size_t i = 0; i < w.beats.size() / 2; ++i) at += w.beats[i]; return std::max(4, at); }();
    for (int i = 0; i < bars; ++i)
    {
        std::string r = letterOf(i) == 'B' ? b : a;
        if (letterOf(i) == 'C')
        {   // the end of a phrase: the first half moves, then one long note
            for (int k = half; k < w.barSteps; ++k) r[static_cast<size_t>(k)] = '.';
            r[static_cast<size_t>(half)] = 'x';
            rests.push_back((i + 1) * w.barSteps - (w.busy < 25 ? 2 : 4));
        }
        else if (letterOf(i + 1 < bars ? i + 1 : i) != 'C' && i % 2 == 1 && dice.chance(45)) rests.push_back((i + 1) * w.barSteps - 2);
        for (int k = 0; k < w.barSteps && i * w.barSteps + k < w.length; ++k) hit[static_cast<size_t>(i * w.barSteps + k)] = r[static_cast<size_t>(k)] == 'x';
    }
    // Every change of chord needs a moment, so that nothing sounds on over a chord it does not fit.
    std::vector<char> split(hit.size(), 0), change(hit.size(), 0), wanted(hit.size(), 0);
    if (!hit.empty()) hit[0] = 1;
    const auto hang = hanging(chords, w, dice);
    for (size_t c = 1; c < chords.size(); ++c)
    {
        const int at = chords[c].start;
        if (at <= 0 || at >= w.length || sameHarmony(chords[c - 1], chords[c])) continue;
        change[static_cast<size_t>(at)] = 1;
        if (!hit[static_cast<size_t>(at)]) { hit[static_cast<size_t>(at)] = 1; split[static_cast<size_t>(at)] = 1; }
        const int room = std::min(chords[c].length, w.length - at);
        if (!hang[c]) continue;
        // A suspension: held over the change, its solution on a weaker place after it.
        const int inBar = at % w.barSteps;
        int wait = room >= 16 && w.busy < 60 && dice.chance(50) ? 8 : room >= 8 ? 4 : 2;
        if (w.busy > 65 && dice.chance(50)) wait = std::max(2, wait / 2);
        if (w.beats.front() == 6) wait = wait >= 4 ? 6 : 2;
        if (wait >= room || weightOf(w, (inBar + wait) % w.barSteps) >= 3) wait = std::max(w.grid, 2);
        if (wait >= room) continue;
        for (int k = 1; k < wait; ++k) hit[static_cast<size_t>(at + k)] = 0;
        hit[static_cast<size_t>(at + wait)] = 1;
        wanted[static_cast<size_t>(at)] = 1;
        // The note before must reach the change without a rest.
        rests.erase(std::remove_if(rests.begin(), rests.end(), [&](int rest) { return rest < at && rest >= at - w.barSteps / 2; }), rests.end());
    }
    std::vector<Onset> out;
    int bar = -1, place = 0;
    for (int at = 0; at < w.length; ++at)
    {
        if (!hit[static_cast<size_t>(at)]) continue;
        Onset o;
        o.start = at; o.chord = chordAt(chords, at); o.weight = weightOf(w, at % w.barSteps);
        o.change = at == 0 || change[static_cast<size_t>(at)] != 0;
        o.split = split[static_cast<size_t>(at)] != 0; o.wanted = wanted[static_cast<size_t>(at)] != 0;
        if (at / w.barSteps != bar) { bar = at / w.barSteps; place = 0; }
        o.bar = bar; o.place = place++;
        out.push_back(o);
    }
    for (size_t i = 0; i < out.size(); ++i)
    {
        const int next = i + 1 < out.size() ? out[i + 1].start : w.length;
        int end = next;
        for (int rest : rests) if (rest > out[i].start && rest < end && rest - out[i].start >= 2) end = rest;
        if (i + 1 < out.size() && !out[i + 1].split && !out[i + 1].wanted && end - out[i].start > w.barSteps) end = out[i].start + w.barSteps - 4;
        if (i + 1 < out.size() && out[i + 1].wanted) end = next;
        out[i].length = std::max(1, end - out[i].start);
        out[i].gapAfter = end < next || i + 1 == out.size();
    }
    // Which bars answer the first one, note for note?
    for (size_t i = 0; i < out.size(); ++i)
    {
        if (out[i].bar == 0) continue;
        const char letter = letterOf(out[i].bar);
        int first = -1;
        for (int k = 0; k < out[i].bar && first < 0; ++k) if (letterOf(k) == letter || (letter == 'C' && letterOf(k) == 'A')) first = k;
        if (first < 0) continue;
        for (size_t k = 0; k < i; ++k)
            if (out[k].bar == first && out[k].start - first * w.barSteps == out[i].start - out[i].bar * w.barSteps) out[i].like = static_cast<int>(k);
    }
    return out;
}

// v0.21.0: the rhythm is yours already (the hits of the RHYTHM window). One note for every hit.
inline std::vector<Onset> ownRhythm(const std::vector<ChordIn>& chords, const Wishes& w)
{
    std::vector<Onset> out;
    int bar = -1, place = 0;
    for (const auto& [start, length] : w.given)
    {
        if (start < 0 || start >= w.length || (!out.empty() && start <= out.back().start)) continue;
        Onset o;
        o.start = start; o.length = std::max(1, length); o.chord = chordAt(chords, start); o.weight = weightOf(w, start % w.barSteps);
        o.change = out.empty() || !sameHarmony(chords[static_cast<size_t>(o.chord)], chords[static_cast<size_t>(out.back().chord)]);
        if (start / w.barSteps != bar) { bar = start / w.barSteps; place = 0; }
        o.bar = bar; o.place = place++;
        out.push_back(o);
    }
    for (size_t i = 0; i < out.size(); ++i)
    {
        const int next = i + 1 < out.size() ? out[i + 1].start : w.length;
        out[i].length = std::min(out[i].length, std::max(1, next - out[i].start));
        out[i].gapAfter = i + 1 == out.size() || next - out[i].start > w.barSteps / 2;       // a short hole is not a rest
        if (out[i].bar > 0)
            for (size_t k = 0; k < i; ++k)
                if (out[k].bar == out[i].bar % 2 && out[k].bar < out[i].bar && out[k].start - out[k].bar * w.barSteps == out[i].start - out[i].bar * w.barSteps) out[i].like = static_cast<int>(k);
    }
    return out;
}

// ---- what a note does between its neighbours ----------------------------------------------------------
struct Around
{
    bool hasBefore = true, hasAfter = true;
    int before = 0, at = 0, after = 0;
    bool beforeInOld = false;       // the note before belongs to the chord BEFORE (the one it started in)
    bool inChord = false, afterInChord = false;
    bool change = false;            // the chord changes with this note
    bool changeAfter = false;       // ... with the next one
    bool strong = false;            // on a beat, or with the new chord
    bool wide = false;              // five- and six-note scales step wider
    bool gap = false;               // a rest follows
};
inline int jobOf(const Around& a) noexcept
{
    if (a.inChord) return chordNote;
    if (a.gap || !a.hasAfter) return unexplained;                       // outside the chord and never resolved
    const bool stepOut = isStep(a.at, a.after, a.wide), up = a.after > a.at;
    if (a.change && a.hasBefore && a.before == a.at && a.beforeInOld && stepOut && a.afterInChord && !a.changeAfter)
        return up ? retardation : suspension;
    if (a.changeAfter && a.after == a.at && a.afterInChord && !a.strong && a.hasBefore && a.before != a.at) return early;
    if (!a.hasBefore) return unexplained;
    const bool stepIn = isStep(a.before, a.at, a.wide), cameUp = a.at > a.before;
    if (a.before == a.at) return unexplained;
    if (stepIn && stepOut && cameUp == up && (a.beforeInOld || a.afterInChord)) return passing;
    if (stepIn && stepOut && cameUp != up && a.beforeInOld && a.afterInChord) return neighbour;
    if (!stepIn && stepOut && cameUp != up && a.afterInChord && a.strong && !a.changeAfter) return leaning;
    if (stepIn && !stepOut && a.after != a.at && cameUp != up && a.beforeInOld && a.afterInChord && !a.strong && std::abs(a.after - a.at) <= 70) return escaping;
    return unexplained;
}

// ---- prices -------------------------------------------------------------------------------------------
// A jump of so many tenths. Steps are free; a tritone and sevenths are hard to sing; more than an octave: no.
inline double leap(int tenths, bool quick, int moves = aMix) noexcept
{
    const double s = std::abs(tenths) / 10.0;
    if (moves == inSteps) return s <= 2.05 ? 0.0 : (s <= 3.05 ? 1.7 : s <= 4.05 ? 2.0 : s <= 5.05 ? 3.2 : s <= 6.05 ? 7.0 : s <= 7.05 ? 4.2 : s <= 9.05 ? 6.0 : s <= 11.05 ? 10.0 : s <= 12.05 ? 7.0 : 500.0) * (quick ? 1.6 : 1.0);
    if (moves == bigLeaps) return tenths == 0 ? 0.6 : s <= 2.05 ? 1.9 : s <= 4.05 ? 0.8 : s <= 5.05 ? 0.0 : s <= 6.05 ? 2.4 : s <= 9.05 ? 0.0 : s <= 11.05 ? 1.6 : s <= 12.05 ? 0.2 : s <= 16.05 ? 3.5 : 500.0;
    double p = s <= 2.05 ? 0.0 : s <= 4.05 ? 0.55 : s <= 5.05 ? 1.0 : s <= 6.05 ? 4.0 : s <= 7.05 ? 1.3 : s <= 9.05 ? 2.3 : s <= 11.05 ? 6.0 : s <= 12.05 ? 2.4 : 500.0;   // 500: only when there is no other way at all
    if (s > 2.05 && quick) p *= 1.6;
    return p;
}
// Where the line should be at this moment, 0 = bottom, 1 = top.
inline double height(const Wishes& w, double t) noexcept
{
    const double pi = 3.14159265358979;
    const double phraseBars = w.length / std::max(1, w.barSteps) >= 4 ? 4.0 : 2.0;
    const double p = std::fmod(t * w.length / (phraseBars * w.barSteps), 1.0);
    switch (w.shape)
    {
        case wave: return 0.25 + 0.6 * std::sin(pi * std::fmod(t * w.length / (2.0 * w.barSteps), 1.0));
        case rising: return 0.12 + 0.78 * t;
        case falling: return 0.88 - 0.76 * t;
        default: return 0.12 + 0.55 * std::sin(pi * std::pow(t, 1.35)) + 0.23 * std::sin(pi * p);   // one highest place, after the middle
    }
}
struct Setting
{
    const std::vector<ChordIn>& chords;
    const Wishes& w;
    const std::vector<Onset>& on;
    std::vector<std::vector<Pitch>> pitch;                 // per chord
    std::vector<std::vector<double>> dice;                 // per note, per pitch: what makes two melodies different
    int low = 0, high = 0;
    bool wide = false;
    double outside = 0.0;                                  // price of a note outside the chord (turned until the share fits)
    std::vector<int> motif;                                // the movement wished for before note i (tenths), or never
    const std::vector<Pitch>& of(size_t i) const { return pitch[static_cast<size_t>(on[i].chord)]; }
};
constexpr int noWish = 100000;

// The note alone: shape, how it sits over the chord's top note, how well it shows the harmony.
inline double alone(const Setting& s, size_t i, size_t k)
{
    const auto& o = s.on[i];
    const auto& p = s.of(i)[k];
    const auto& c = s.chords[static_cast<size_t>(o.chord)];
    const double range = std::max(10, s.high - s.low);
    const double away = (p.at - s.low) / range - height(s.w, (o.start + 0.5 * o.length) / std::max(1.0, static_cast<double>(s.w.length)));
    double cost = 7.0 * away * away + s.dice[i][k];
    const bool strong = o.weight >= 1 || o.change;
    const int over = static_cast<int>(std::lround((p.at - c.top * 10) / 10.0));
    if (over <= 0) cost += 0.8 + 0.25 * std::min(8, -over);                    // the melody is on top
    if (s.w.colour != sweet)
    {   // v0.21.0: the strong and the long notes show the colour, the short ones between them may do what they want
        const double weight = (o.weight >= 2 || o.change ? 1.0 : strong ? 0.8 : 0.25) * (o.length >= 3 ? 1.0 : 0.6), like = likes(s.w.colour, p.above);
        if (s.w.colour != freeColour && p.inChord) cost += weight * (like > 0.0 ? -4.6 * like : 0.9);
    }
    else if (strong && p.inChord)
    {
        const int in = wrap(over, 12);
        const bool third = in == 3 || in == 4, sixth = in == 8 || in == 9;
        if (over > 0 && s.w.above == aboveSixths) cost += sixth ? -4.0 : third ? -0.9 : 0.6;
        if (over > 0 && s.w.above == aboveThirds) cost += third ? -4.0 : sixth ? -0.9 : 0.6;
        // The 3rd and the 7th tell the ear which chord it is; the root says the least.
        if (p.above == 3 || p.above == 4 || p.above == 10 || p.above == 11) cost -= 0.55;
        else if (p.above == 0) cost += 0.35;
    }
    if (i == 0 && !p.inChord) cost += never;
    if (i + 1 == s.on.size())
    {   // the last note: home if the chord has it
        if (!p.inChord) cost += never;
        const int tonic = wrap(p.at - s.w.key * 10, 120);
        cost += tonic == 0 ? -2.2 : p.above == 4 || p.above == 3 || p.above == 7 || p.above == 0 ? -0.8 : 0.4;
    }
    return cost;
}
// The job of the note in the middle, and what it costs.
inline double price(const Setting& s, size_t i, const Pitch* before, const Pitch& at, const Pitch* after, int& job)
{
    const auto& o = s.on[i];
    Around a;
    a.hasBefore = before != nullptr; a.hasAfter = after != nullptr;
    a.at = at.at; a.inChord = at.inChord; a.change = o.change; a.strong = o.weight >= 1 || o.change; a.wide = s.wide; a.gap = o.gapAfter;
    if (before != nullptr) { a.before = before->at; a.beforeInOld = before->inChord; if (s.on[i - 1].gapAfter && !at.inChord) { job = unexplained; return never; } }
    if (after != nullptr) { a.after = after->at; a.afterInChord = after->inChord; a.changeAfter = s.on[i + 1].change; }
    job = jobOf(a);
    double cost = 0.0;
    const double length = o.length;
    switch (job)
    {
        case chordNote: cost = o.wanted ? 1.2 : 0.0; if (at.tint) job = colourNote; break;
        case passing: cost = (a.strong ? 1.1 : 0.15) + 0.35 * std::max(0.0, length - 4.0) + s.outside; break;
        case neighbour: cost = (a.strong ? 1.6 : 0.45) + 0.35 * std::max(0.0, length - 4.0) + s.outside; break;
        case suspension: cost = o.wanted ? -10.0 : s.w.tension > 0 ? 2.5 + s.outside : 60.0; break;
        case retardation: cost = o.wanted ? -3.2 : s.w.tension > 0 ? 3.5 + s.outside : 60.0; break;
        case leaning: cost = o.wanted ? -4.2 : s.w.tension > 0 ? 2.2 + s.outside : 60.0; break;
        case escaping: cost = 1.9 + 0.35 * std::max(0.0, length - 4.0) + s.outside; break;
        case early: cost = 1.1 + 0.35 * std::max(0.0, length - 4.0) + s.outside; break;
        default: return never;
    }
    if (before != nullptr && after != nullptr)
    {   // after a big jump the line turns round and steps back
        const int in = at.at - before->at, out = after->at - at.at;
        if (std::abs(in) >= 50 && out != 0 && (in > 0) == (out > 0)) cost += (std::abs(out) <= 20 ? 1.6 : 3.6) * (s.w.moves == bigLeaps ? 0.4 : 1.0);
        if (std::abs(in) >= 50 && out != 0 && (in > 0) != (out > 0) && std::abs(out) <= 20) cost -= 0.4;
        if (in == 0 && out == 0) cost += 1.6;                                                    // three times the same note
    }
    return cost;
}
// From one note to the next: the jump, notes that want to go somewhere, the motif.
inline double move(const Setting& s, size_t i, const Pitch& from, const Pitch& to)
{
    const auto& n = s.on[i + 1];
    double cost = leap(to.at - from.at, s.on[i].length <= 2, s.w.moves);
    if (from.at == to.at) cost += n.split ? 0.1 : n.wanted ? 0.0 : 0.95;
    if (n.change && from.inChord)
    {
        const auto& c = s.chords[static_cast<size_t>(s.on[i].chord)];
        const auto& d = s.chords[static_cast<size_t>(n.chord)];
        const bool dominant = (c.notes >> wrap(c.root + 4, 12) & 1) && (c.notes >> wrap(c.root + 10, 12) & 1);
        const int step = to.at - from.at;
        if (dominant && from.above == 4 && wrap(d.root - c.root, 12) == 5) cost += step == 10 ? -0.9 : 0.8;   // the leading note goes up
        else if ((from.above == 10 || from.above == 11) && step != 0) cost += step < 0 && step >= -20 ? -0.7 : 0.8;   // a 7th steps down
    }
    if (const int wish = s.motif.empty() ? noWish : s.motif[i + 1]; wish != noWish) cost += (s.w.repeats == 50 ? 0.7 : 0.014 * std::clamp(s.w.repeats, 0, 100)) * std::min(3.0, std::abs((to.at - from.at) - wish) / 20.0);
    return cost;
}
// The cheapest way through all notes. State = the last two notes.
inline std::vector<int> path(const Setting& s)
{
    const size_t n = s.on.size();
    std::vector<std::vector<double>> own(n);
    for (size_t i = 0; i < n; ++i) for (size_t k = 0; k < s.of(i).size(); ++k) own[i].push_back(alone(s, i, k));
    if (n == 1)
    {
        const auto best = std::min_element(own[0].begin(), own[0].end());
        return { static_cast<int>(best - own[0].begin()) };
    }
    int job = 0;
    std::vector<std::vector<std::vector<int>>> from(n);        // from[i][b][c]: the note before b
    std::vector<std::vector<double>> cost(s.of(0).size(), std::vector<double>(s.of(1).size()));
    for (size_t b = 0; b < s.of(0).size(); ++b)
        for (size_t c = 0; c < s.of(1).size(); ++c)
            cost[b][c] = own[0][b] + own[1][c] + move(s, 0, s.of(0)[b], s.of(1)[c]) + price(s, 0, nullptr, s.of(0)[b], &s.of(1)[c], job);
    for (size_t i = 1; i + 1 < n; ++i)
    {
        const auto &A = s.of(i - 1), &B = s.of(i), &C = s.of(i + 1);
        std::vector<std::vector<double>> next(B.size(), std::vector<double>(C.size(), never * 100.0));
        from[i + 1].assign(B.size(), std::vector<int>(C.size(), 0));
        for (size_t b = 0; b < B.size(); ++b)
            for (size_t c = 0; c < C.size(); ++c)
            {
                const double there = own[i + 1][c] + move(s, i, B[b], C[c]);
                if (there >= never * 0.5) continue;
                for (size_t a = 0; a < A.size(); ++a)
                {
                    if (cost[a][b] >= never * 0.5) continue;
                    const double total = cost[a][b] + there + price(s, i, &A[a], B[b], &C[c], job);
                    if (total < next[b][c]) { next[b][c] = total; from[i + 1][b][c] = static_cast<int>(a); }
                }
            }
        cost = std::move(next);
    }
    size_t b = 0, c = 0;
    double best = never * 1000.0;
    for (size_t x = 0; x < cost.size(); ++x)
        for (size_t y = 0; y < cost[x].size(); ++y)
        {
            const double total = cost[x][y] + price(s, n - 1, &s.of(n - 2)[x], s.of(n - 1)[y], nullptr, job);
            if (total < best) { best = total; b = x; c = y; }
        }
    std::vector<int> way(n, 0);
    way[n - 1] = static_cast<int>(c); way[n - 2] = static_cast<int>(b);
    for (size_t i = n - 1; i >= 2; --i) way[i - 2] = from[i][static_cast<size_t>(way[i - 1])][static_cast<size_t>(way[i])];
    return way;
}
}

// What every note of a finished melody does. Works for any melody, also one PNORDE did not write
// (older songs): a note that follows no rule is called FREE.
inline void jobsOf(std::vector<Note>& notes, const std::vector<ChordIn>& chords, const Wishes& w)
{
    using namespace detail;
    if (chords.empty()) return;
    const bool wide = w.scale.size() < 7;
    const auto belongs = [&](int pitch, int chord)
    { for (const auto& p : choices(chords[static_cast<size_t>(chord)], w, pitch, pitch)) if (p.at == pitch) return p.inChord;
      return (chords[static_cast<size_t>(chord)].notes >> wrap(static_cast<int>(std::lround(pitch / 10.0)), 12) & 1) != 0; };
    for (auto& n : notes) n.chord = chordAt(chords, n.start);
    for (size_t i = 0; i < notes.size(); ++i)
    {
        Around a;
        auto& n = notes[i];
        a.hasBefore = i > 0 && notes[i - 1].end() >= n.start; a.hasAfter = i + 1 < notes.size();
        a.at = n.pitch; a.inChord = belongs(n.pitch, n.chord); a.wide = wide;
        const auto harmony = [&](size_t k) -> const ChordIn& { return chords[static_cast<size_t>(notes[k].chord)]; };
        a.change = i == 0 || (n.start == harmony(i).start && !sameHarmony(harmony(i), harmony(i - 1)));
        a.strong = weightOf(w, n.start % w.barSteps) >= 1 || a.change;
        if (i > 0) { a.before = notes[i - 1].pitch; a.beforeInOld = belongs(a.before, notes[i - 1].chord); }
        if (a.hasAfter)
        {
            a.after = notes[i + 1].pitch; a.afterInChord = belongs(a.after, notes[i + 1].chord);
            a.changeAfter = !sameHarmony(harmony(i), harmony(i + 1)); a.gap = notes[i + 1].start > n.end();
        }
        n.job = jobOf(a);
        if (n.job == chordNote && w.colour != sweet)
            for (const auto& p : choices(harmony(i), w, n.pitch, n.pitch)) if (p.at == n.pitch && p.tint) n.job = colourNote;
    }
}

// The whole job: chords and wishes in, a melody out. Empty when there is nothing to stand on.
inline Line make(const std::vector<ChordIn>& chords, const Wishes& wishes)
{
    using namespace detail;
    Line line;
    Wishes w = wishes;
    w.length = std::clamp(w.length, 1, 256); w.barSteps = std::clamp(w.barSteps, 2, 32); w.grid = w.grid == 2 ? 2 : 1;
    if (w.beats.empty()) w.beats = { 4 };
    if (w.chordNotes >= 100) w.tension = 0;                    // only chord notes: nothing may rub
    if (chords.empty() || w.scale.size() < 3) return line;
    for (const auto& c : chords) if (c.notes == 0) return line;
    Dice dice(w.seed);
    const auto on = w.given.empty() ? rhythm(chords, w, dice) : ownRhythm(chords, w);
    if (on.empty()) return line;
    // The range: about a tenth and a half, just above the chords' top notes.
    double top = 0.0;
    for (const auto& c : chords) top += c.top;
    top /= static_cast<double>(chords.size());
    const double centre = std::clamp(top + (w.above == aboveSixths ? 7.0 : w.above == aboveThirds ? 5.0 : 6.0), 67.0, 81.0) + 5.0 * (w.height == -2 ? 0 : std::clamp(w.height, -1, 1));
    const int width = w.reach == 50 && w.moves != bigLeaps ? 170 : static_cast<int>(std::lround((w.moves == bigLeaps ? 200.0 : 170.0) * (0.6 + 0.008 * std::clamp(w.reach, 0, 100))));      // v0.21.0
    Setting s { chords, w, on, {}, {}, 0, 0, false, 0.0, {} };
    s.low = static_cast<int>(std::lround(centre)) * 10 - width / 2; s.high = s.low + width;
    s.wide = w.scale.size() < 7;
    for (const auto& c : chords)
    {
        s.pitch.push_back(choices(c, w, s.low, s.high));
        if (s.pitch.back().empty()) return line;
    }
    for (size_t i = 0; i < on.size(); ++i)
    {
        std::vector<double> d;
        for (size_t k = 0; k < s.of(i).size(); ++k) d.push_back(1.7 * dice.unit());
        s.dice.push_back(d);
    }
    const int want = std::clamp(w.chordNotes, 0, 100);
    std::vector<int> best;
    const auto shareOf = [&](const std::vector<int>& way)
    { int in = 0; for (size_t i = 0; i < way.size(); ++i) in += s.of(i)[static_cast<size_t>(way[i])].inChord; return 100.0 * in / static_cast<double>(way.size()); };
    // Turns the price of notes outside the chord until the share fits.
    const auto search = [&](int rounds)
    {
        double low = -4.0, high = 9.0, bestMiss = 1000.0;
        for (int r = 0; r < rounds; ++r)
        {
            s.outside = r == 0 && want >= 100 ? 500.0 : 0.5 * (low + high);
            const auto way = path(s);
            const double share = shareOf(way), miss = std::abs(share - want);
            if (miss < bestMiss - 1.0e-9) { bestMiss = miss; best = way; }
            if (want >= 100 || miss < 1.0) break;
            if (share < want) low = s.outside; else high = s.outside;
        }
    };
    search(5);
    // Second round: the bars that answer the first bar move like it.
    s.motif.assign(on.size(), noWish);
    for (size_t i = 1; i < on.size(); ++i)
        if (const int k = on[i].like; k > 0 && on[i - 1].like == k - 1)
            s.motif[i] = s.of(static_cast<size_t>(k))[static_cast<size_t>(best[static_cast<size_t>(k)])].at
                       - s.of(static_cast<size_t>(k - 1))[static_cast<size_t>(best[static_cast<size_t>(k - 1)])].at;
    search(7);

    line.low = s.low; line.high = s.high;
    std::vector<int> own;
    for (int t : w.scale) own.push_back(wrap(w.key * 10 + t, 120));
    int highest = 0;
    for (size_t i = 0; i < on.size(); ++i) highest = std::max(highest, s.of(i)[static_cast<size_t>(best[i])].at);
    for (size_t i = 0; i < on.size(); ++i)
    {
        const auto& o = on[i];
        const auto pitchAt = [&](size_t k) -> const Pitch& { return s.of(k)[static_cast<size_t>(best[k])]; };
        Note n;
        n.start = o.start; n.length = o.length; n.pitch = pitchAt(i).at; n.chord = o.chord;
        price(s, i, i > 0 ? &pitchAt(i - 1) : nullptr, pitchAt(i), i + 1 < on.size() ? &pitchAt(i + 1) : nullptr, n.job);
        // Held over: the same pitch goes on across the change of chord.
        n.held = i > 0 && o.change && !on[i - 1].gapAfter && line.notes.back().pitch == n.pitch
            && (o.split || ((n.job == suspension || n.job == retardation) && dice.chance(75)));
        // Loudness: the beat, the height, and the old rule "the rub is louder than its solution".
        int v = 70 + (o.weight >= 3 ? 9 : o.weight == 2 ? 6 : o.weight == 1 ? 3 : o.weight == 0 ? -2 : -6);
        v += static_cast<int>(std::lround(10.0 * (n.pitch - s.low) / std::max(1, s.high - s.low))) - 3 + (n.pitch == highest ? 4 : 0);
        if (n.job == suspension || n.job == retardation || n.job == leaning) v += 8;
        if (n.job == passing || n.job == neighbour || n.job == escaping) v -= 5;
        if (i > 0 && (line.notes.back().job == suspension || line.notes.back().job == retardation || line.notes.back().job == leaning)) v -= 9;
        if (o.gapAfter) v -= 4;
        n.velocity = n.held ? line.notes.back().velocity : std::clamp(v + dice.below(5) - 2, 30, 100);
        line.borrowed = line.borrowed || std::find(own.begin(), own.end(), wrap(n.pitch, 120)) == own.end();
        ++line.count[static_cast<size_t>(n.job)];
        line.notes.push_back(n);
    }
    if (w.height == -2)
    {   // v0.21.0: the same melody, an octave down
        for (auto& n : line.notes) n.pitch -= 120;
        line.low -= 120; line.high -= 120;
    }
    return line;
}

// ---- into the lanes ------------------------------------------------------------------------------------
// One step of SEQ / PITCH / OCTAVE holds at most one step of sound. A longer note is written as several
// steps with the same pitch, GATE 100 % and SLIDE 1: PNORDE then does not strike it again (this is what
// `held` in PluginProcessor.cpp calls legato). PLAY and DRAG MELODY read it back with runs().
struct Step { bool on = false; int pitch = 600; int velocity = 0, gate = 90, slide = 0; };
// The line as cells for the lanes. A long note is several cells, tied together.
inline std::vector<Step> toSteps(const Line& line, int length, int grid, int shortGate = 88)
{
    grid = grid == 2 ? 2 : 1;
    std::vector<Step> out(static_cast<size_t>(std::max(1, length / grid)));
    int pitch = line.notes.empty() ? 600 : line.notes.front().pitch;
    size_t written = 0;
    for (size_t i = 0; i < line.notes.size(); ++i)
    {
        const auto& n = line.notes[i];
        const int from = n.start / grid, to = std::max(from + 1, (n.end() + grid - 1) / grid);
        for (; written < static_cast<size_t>(from) && written < out.size(); ++written) out[written].pitch = pitch;     // rests keep the last pitch
        const bool more = i + 1 < line.notes.size() && line.notes[i + 1].held;
        const bool again = i + 1 < line.notes.size() && line.notes[i + 1].pitch == n.pitch && !more;
        for (int k = from; k < to && k < static_cast<int>(out.size()); ++k)
        {
            auto& s = out[static_cast<size_t>(k)];
            s.on = true; s.pitch = n.pitch; s.velocity = n.velocity;
            s.slide = k > from || n.held ? 1 : 0;
            s.gate = k + 1 < to || more ? 100 : again ? std::min(80, shortGate) : shortGate;
        }
        pitch = n.pitch;
        written = std::max(written, static_cast<size_t>(std::min(to, static_cast<int>(out.size()))));
    }
    for (; written < out.size(); ++written) out[written].pitch = pitch;
    return out;
}
// Does this step carry on the note before it? The same question the sound engine asks.
inline bool carriesOn(bool beforeOn, int beforePitch, int beforeGate, bool on, int pitch, int slide) noexcept
{ return beforeOn && on && beforePitch == pitch && beforeGate >= 100 && slide > 0; }
}
