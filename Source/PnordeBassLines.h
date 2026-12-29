// ============================================================================
// PnordeBassLines.h - v0.17.0 the ideas of the BASS tab, and how a line is written
// ============================================================================
// WHAT IT DOES
//   write() makes a bass line out of an idea (WALKING, OCTAVES, 3 - 3 - 2 ...), your chords, the meter and
//   three wishes: how busy, how long the notes are, and a seed. The same wishes always give the same line.
//   fitsFor() says which three ideas suit a genre best.
//
// WHO USES IT
//   PnordeBassPanel.inl (the BASS tab of RHYTHM). The line then goes into the BASS lane (PnordeBass.h).
//
// HOW IT WORKS
//   An idea is a few bars written as text, 16 letters = 16 sixteenths of a 4/4 bar:
//       1 root   2 3 4 5 6 7 the other notes of the chord   8 the root, an octave up   v the fifth, below
//       b a      half a step below / above the next root    s S the same with a note of the scale
//       n        the next root, early                       k the key note
//       x        a very soft, short root (ghost note)       - the note goes on       . silence
//   `bars`: the first is the plain one, the last is played at the end of a phrase. `threes`: 12 letters for
//   bars that count in three. Other meters are cut or stretched out of these (fit()).
//   WALKING and LIKE THE STRUM are not written down: walk() and follow() make them from the chords, and
//   from what your STRUM or SEQ plays.
//
// HOW TO CHANGE IT
//   a new idea          one entry at the END of ideas() (songs save its number), then name it in fitsFor()
//   which genre gets    fitsFor(): three ideas for every genre, the best one first
//   what BUSY does      busier() and calmer()
//
// BE CAREFUL
//   No JUCE; runs on the editor's thread only (it allocates). Every letter must be one of the list above:
//   the test reads all of them.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================
#pragma once
#include "PnordeBass.h"
#include "PnordeMeter.h"
#include <string>
#include <vector>
#include <utility>

namespace PnordeBassLines
{
using PnordeBass::Harmony;
using PnordeBass::Lane;
using PnordeBass::Cell;

// ---- the ideas -------------------------------------------------------------------------------------
enum Id { longNotes = 0, onTheBeat, eighths, octaves, offbeat, rootFive, bossa, walking, shuffle, funk, tumbao, threeThreeTwo, reggae,
          sub, gallop, oneNote, singing, rolling, soul, bounce, likeTheStrum, ideaCount };
struct Idea
{
    const char* name;
    const char* say;                    // one line, plain English
    int grid;                           // sixteenths per cell: 1, or 2 (swing works on eighths then)
    int swing;                          // 50 = straight
    int length;                         // how much of its last step a note sounds, %
    bool roots;                         // a chord that begins inside a bar gets its root
    bool free;                          // another seed may swap notes (never the first one of a chord)
    std::array<const char*, 5> bars;    // nullptr = unused; the last one that is used ends a phrase
    std::array<const char*, 2> threes;  // the plain one, the one that ends a phrase
};
// All ideas for a bass line. Songs save their number: new ones only at the end.
inline const std::array<Idea, ideaCount>& ideas() noexcept
{
    static const std::array<Idea, ideaCount> list {{
        { "LONG NOTES", "One long note under every chord. Leaves all the room to everybody else.", 1, 50, 96, true, false,
          {{ "1---------------", "1-------1-------", "1-----------5---", "1-----------s---", nullptr }}, {{ "1-----------", "1-------s---" }} },
        { "ON THE BEAT", "One note on every beat. Steady, and always right.", 1, 50, 85, true, true,
          {{ "1---1---1---1---", "1---1---5---5---", "1---1---1---5---", "1---1---5---b---", nullptr }}, {{ "1---1---1---", "1---5---b---" }} },
        { "EIGHTHS", "Two notes on every beat. Pushes the song forward.", 1, 50, 80, true, false,
          {{ "1-1-1-1-1-1-1-1-", "1-1-1-1-1-1-1-5-", "1-1-1-1-1-1-5-1-", "1-1-1-1-1-1-s-b-", nullptr }}, {{ "1-1-1-1-1-1-", "1-1-1-1-s-b-" }} },
        { "OCTAVES", "Low, high, low, high. Makes people dance.", 1, 50, 70, true, false,
          {{ "1-8-1-8-1-8-1-8-", "1-8-1-881-8-1-8-", "1-8-1-8-1-8-5-8-", "1-8-1-8-1-8-s-b-", nullptr }}, {{ "1-8-1-8-1-8-", "1-8-1-8-s-b-" }} },
        { "OFFBEAT", "Between the beats, where the kick drum is not.", 1, 50, 80, true, false,
          {{ "..1-..1-..1-..1-", "..1-..1-..1-..11", "..1-..1-..1-..8-", "..1-..1-..1-5-b-", nullptr }}, {{ "..1-..1-..1-", "..1-..1-..b-" }} },
        { "ROOT + FIVE", "Root, then fifth. Walks with the drums.", 1, 50, 88, true, false,
          {{ "1-------5-------", "1-------v-------", "1---5---1---5---", "1-------5---s-b-", nullptr }}, {{ "1-------5---", "1---5---b---" }} },
        { "BOSSA", "Long, short, long - and the next chord a little early.", 1, 50, 90, false, false,
          {{ "1-----5-5-----1-", "1-----v-v-----1-", "1-----5-5-----n-", nullptr, nullptr }}, {{ "1-----5-5---", "1-----5-5-n-" }} },
        { "WALKING", "One note per beat, always on its way to the next chord.", 2, 60, 92, true, true,
          {{ "1---3---5---b---", nullptr, nullptr, nullptr, nullptr }}, {{ "1---3---b---", nullptr }} },
        { "SHUFFLE", "Rolling eighths that swing: root, fifth, sixth and back.", 2, 66, 78, true, false,
          {{ "1-1-5-5-6-6-5-5-", "1-1-3-3-5-5-6-6-", "8-8-7-7-6-6-5-5-", "1-1-5-5-6-5-s-b-", nullptr }}, {{ "1-1-5-5-6-5-", "1-1-5-5-s-b-" }} },
        { "FUNK", "Short notes with holes and ghost notes. The holes are the groove.", 1, 50, 62, true, true,
          {{ "1..1..x.x.1.7.5x", "1.x1..8...x1.7.8", "1..x..1.x.5x7.8.", "1...x.1..x1..5.8", "1..1..8..x5.7sbx" }}, {{ "1..x1.x.5x7.", "1..x1.8.x5sb" }} },
        { "TUMBAO", "Skips beat one: the next chord has already arrived.", 1, 50, 92, false, false,
          {{ "------5-----n---", "------3-----n---", "------5---5-n---", nullptr, nullptr }}, {{ "----5---n---", "----5-5-n---" }} },
        { "3 - 3 - 2", "Two long steps and a short one, over and over.", 1, 50, 82, true, true,
          {{ "1-----1-----1---", "1-----1-----5---", "1--1--1-1--1--5-", "1-----5-----b---", nullptr }}, {{ "1-----1---1-", "1-----5---b-" }} },
        { "REGGAE", "Leaves the first beat empty, then sings.", 1, 50, 80, false, true,
          {{ "....1-5-1---3-1-", "....1---5-3-1---", "....1-1-3---5-3-", "....1-5-1---s-b-", nullptr }}, {{ "....1-5-1---", "....1---5-b-" }} },
        { "SUB / 808", "Very low and very long, with a few late hits.", 1, 50, 100, true, true,
          {{ "1---------1-----", "1-----1---------", "1-------..1---8-", "1---------..1-1-", "1-------1-----b-" }}, {{ "1-------1---", "1-----1---b-" }} },
        { "GALLOP", "Long, short-short. Like a horse.", 1, 50, 68, true, false,
          {{ "1-111-111-111-11", "1-111-111-115-55", "1-111-111-11s-b-", nullptr, nullptr }}, {{ "1-111-111-11", "1-111-11s-b-" }} },
        { "ONE NOTE", "Stays on the key note while the chords move above it.", 1, 50, 85, false, false,
          {{ "k-k-k-k-k-k-k-k-", "k-----k-k-----k-", "k---------------", "k-k-k-k-k-k-k-kk", nullptr }}, {{ "k-k-k-k-k-k-", "k-----k-k-k-" }} },
        { "SINGING", "A small tune of its own, made of chord notes.", 1, 50, 94, true, true,
          {{ "1-----3-5---6-5-", "1---5---3---2---", "1-----5-8---7-5-", "1---3---5---3-2-", "1-------3-5-s-b-" }}, {{ "1---3-5-6-5-", "1---5-3-s-b-" }} },
        { "ROLLING", "Sixteenths that fill the gaps of the kick drum.", 1, 50, 66, true, false,
          {{ "..11..11..11..11", ".111.111.111.111", "..1.1.1...1.1.1.", "..11..11..118.11", nullptr }}, {{ "..11..11..11", "..11..11..b1" }} },
        { "SOUL", "A busy, friendly line that climbs up to the next chord.", 1, 50, 80, true, true,
          {{ "1---..1-3-5-6-5-", "1--1x.1-5-..6-8-", "1---x-1-5-6-8-5-", "1--1..3-5-..5-1-", "1---..1-3-5-s-b-" }}, {{ "1---x-1-3-5-", "1---1-3-s-b-" }} },
        { "BOUNCE", "A few well-placed notes and a lot of air.", 1, 50, 74, true, true,
          {{ "1--1....1-..1-..", "1-..1--1..5-....", "1--1..1-....8-1-", "..1-..1--.1-..5-", "1--1....1-..5-b-" }}, {{ "1--1..1-..5-", "1--1..1-..b-" }} },
        { "LIKE THE STRUM", "Plays together with your STRUM. No strum? Then with SEQ.", 1, 50, 85, true, true,
          {{ "1--1--1-..1-1-5-", nullptr, nullptr, nullptr, nullptr }}, {{ "1--1--1-5-..", nullptr }} },
    }};
    return list;
}
inline const Idea& idea(int index) noexcept { return ideas()[static_cast<size_t>(std::clamp(index, 0, ideaCount - 1))]; }

// Three ideas for a genre (numbers of PnordeBand::Genre), the best one first. Unknown: what always works.
inline std::array<int, 3> fitsFor(int genre) noexcept
{
    static constexpr std::array<int, 3> list[] {
        /* Funk */ { funk, octaves, soul },              /* J-Pop */ { singing, eighths, octaves },          /* Metal */ { gallop, eighths, oneNote },
        /* Hip Hop */ { sub, longNotes, soul },          /* Jazz */ { walking, rootFive, oneNote },          /* EDM */ { offbeat, longNotes, eighths },
        /* Techno */ { rolling, offbeat, oneNote },      /* House */ { offbeat, octaves, bounce },           /* Math Rock */ { likeTheStrum, singing, eighths },
        /* Classical */ { longNotes, rootFive, onTheBeat }, /* Pop */ { eighths, longNotes, threeThreeTwo }, /* R&B */ { soul, sub, longNotes },
        /* Rock */ { eighths, onTheBeat, likeTheStrum }, /* Soul */ { soul, funk, walking },                 /* Bossa */ { bossa, rootFive, walking },
        /* Flamenco */ { likeTheStrum, longNotes, rootFive }, /* Afro-Cuban */ { tumbao, threeThreeTwo, bossa }, /* Highlife */ { threeThreeTwo, singing, bounce },
        /* Orchestral */ { longNotes, oneNote, onTheBeat }, /* Cinematic */ { oneNote, longNotes, onTheBeat }, /* Blues */ { shuffle, walking, rootFive },
        /* Gospel */ { walking, soul, singing },         /* J-Rock */ { eighths, singing, gallop },          /* Disco */ { octaves, funk, eighths },
        /* Prog Rock */ { singing, oneNote, likeTheStrum }, /* Ballad */ { longNotes, onTheBeat, singing },  /* Post-Punk */ { eighths, singing, oneNote },
        /* Ska */ { walking, eighths, reggae },          /* Psych Rock */ { oneNote, singing, longNotes },   /* Indie Rock */ { eighths, singing, onTheBeat },
        /* Indie Pop */ { singing, octaves, eighths },   /* Folk */ { rootFive, longNotes, onTheBeat },      /* Country */ { rootFive, walking, onTheBeat },
        /* Shoegaze */ { eighths, oneNote, longNotes },  /* Dream Pop */ { longNotes, singing, eighths },    /* Midwest Emo */ { singing, likeTheStrum, eighths },
        /* Punk */ { eighths, onTheBeat, gallop },       /* Grunge */ { eighths, likeTheStrum, onTheBeat },  /* Lo-Fi */ { longNotes, walking, soul },
        /* Neo Soul */ { soul, funk, longNotes },        /* City Pop */ { octaves, funk, soul },             /* Synthwave */ { eighths, octaves, onTheBeat },
        /* Trap */ { sub, longNotes, likeTheStrum },     /* Drum & Bass */ { rolling, longNotes, sub },      /* UK Garage */ { bounce, offbeat, sub },
        /* Ambient */ { longNotes, oneNote, onTheBeat }, /* Reggae */ { reggae, longNotes, likeTheStrum },   /* Afrobeats */ { bounce, threeThreeTwo, sub },
        /* Amapiano */ { bounce, sub, offbeat },         /* Reggaeton */ { threeThreeTwo, sub, longNotes },  /* K-Pop */ { octaves, sub, eighths },
        /* Trip Hop */ { longNotes, soul, oneNote } };
    constexpr int known = static_cast<int>(sizeof(list) / sizeof(list[0]));
    return genre >= 0 && genre < known ? list[genre] : std::array<int, 3> { longNotes, eighths, rootFive };
}
constexpr int genresKnown = 52;

// ---- what a line is made from ----------------------------------------------------------------------------
struct Chord { double start = 0.0, beats = 4.0; Harmony harmony; };       // in quarter notes
struct Song
{
    std::vector<Chord> chords;            // one round of the CHORD lane; empty = no chords
    int meter = 0;                        // PnordeMeter
    PnordeBass::Tonality tonality;
    std::vector<int> hits;                // strum or SEQ: strength per sixteenth, 0 = nothing. Repeats.
    double beats() const noexcept { return chords.empty() ? 0.0 : chords.back().start + chords.back().beats; }
    Harmony at(double beat) const noexcept
    {
        const double round = beats();
        if (round <= 0.0) return {};
        beat -= std::floor(beat / round) * round;
        for (auto c = chords.rbegin(); c != chords.rend(); ++c) if (beat >= c->start - 1.0e-9) return c->harmony;
        return chords.front().harmony;
    }
    double after(double beat) const noexcept               // when the next chord begins
    {
        const double round = beats();
        if (round <= 0.0) return 1.0e300;
        const double base = std::floor((beat + 1.0e-7) / round) * round;
        for (const auto& c : chords) if (base + c.start > beat + 1.0e-7) return base + c.start;
        return base + round;
    }
};
struct Wish
{
    int idea = longNotes;
    std::uint32_t seed = 0;               // 0 = as written down
    int twist = 0;                        // so many small changes (VARY)
    int busy = 50, length = 50;           // 50 = as the idea wants it
    int lowest = 28;
    int lead = 50;                        // v0.21.0 how often a note leads into the next chord: 50 = as the idea does it
};

struct Dice
{
    std::uint64_t s;
    explicit Dice(std::uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) { next(); next(); }
    std::uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return static_cast<std::uint32_t>(s >> 16); }
    int below(int n) { return n <= 1 ? 0 : static_cast<int>(next() % static_cast<std::uint32_t>(n)); }
    bool chance(int percent) { return below(100) < percent; }
};

// ---- reading an idea ----------------------------------------------------------------------------------------
inline bool letter(char c, Cell& out) noexcept
{
    out = {};
    using namespace PnordeBass;
    switch (c)
    {
        case '.': out.role = rest; return true;
        case '-': out.role = hold; return true;
        case '1': out.role = root; return true;
        case '2': out.role = second; return true;
        case '3': out.role = third; return true;
        case '4': out.role = fourth; return true;
        case '5': out.role = fifth; return true;
        case '6': out.role = sixth; return true;
        case '7': out.role = seventh; return true;
        case '8': out.role = root; out.octave = 1; return true;
        case 'v': out.role = fifth; out.octave = -1; return true;
        case 'b': out.role = halfBelow; return true;
        case 'a': out.role = halfAbove; return true;
        case 's': out.role = stepBelow; return true;
        case 'S': out.role = stepAbove; return true;
        case 'n': out.role = nextRoot; return true;
        case 'k': out.role = keyNote; return true;
        case 'x': out.role = root; out.strength = 45; out.length = 40; return true;
        default: return false;
    }
}
// A bar of 16 (or 12) letters becomes a bar of `sixteenths`. The end of the bar stays: it leads on.
inline std::string fit(const Idea& from, int variant, bool ending, int sixteenths)
{
    if (sixteenths % 12 == 0)
    {
        const std::string plain = from.threes[0], last = from.threes[1] != nullptr && ending ? from.threes[1] : from.threes[0];
        std::string bar;
        while (static_cast<int>(bar.size()) + 12 < sixteenths) bar += plain;
        return bar + last;
    }
    std::string bar = from.bars[static_cast<size_t>(variant)];
    const int extra = sixteenths - 16;
    if (extra < 0) bar.erase(8, static_cast<size_t>(-extra));                                        // 7/8: two sixteenths less in the middle
    else if (extra > 0) bar.insert(12, bar.substr(static_cast<size_t>(12 - extra), static_cast<size_t>(extra)));      // 5/4, 9/8: a beat again
    return bar;
}
inline int barsOf(const Idea& i) noexcept { int n = 0; for (const char* b : i.bars) n += b != nullptr ? 1 : 0; return n; }

// The beats of one bar in cells of an eighth note, for WALKING: 4/4 = 2 2 2 2, 6/8 = 3 3, 7/8 = 2 2 3.
inline std::vector<int> beatsOf(int meter)
{
    const auto& m = PnordeMeter::get(meter);
    std::vector<int> out;
    if (m.unitDivision == 3) out.assign(static_cast<size_t>(m.units), 2);
    else for (int g : m.groups) if (g > 0) out.push_back(g);
    return out;
}

// ---- writing --------------------------------------------------------------------------------------------------
namespace detail
{
using Cells = std::vector<Cell>;
inline bool note(const Cell& c) noexcept { return c.role > PnordeBass::hold; }

// What the cells would sound like, for choosing: the note of `c` in the middle of the line.
inline int sounds(const Cell& c, const Song& song, double at, double next, int lowest)
{ return PnordeBass::noteFor(c, song.at(at + 1.0e-6), song.at(next + 1.0e-6), song.tonality, lowest); }

// Does a chord begin here? A line that is shorter than your chords comes by several times: any time counts.
inline bool begins(const Song& song, double at, double line)
{
    if (song.chords.empty()) return false;
    const int rounds = std::max(1, static_cast<int>(std::lround(song.beats() / line)));
    for (int k = 0; k < rounds; ++k) if (song.at(at + k * line + 1.0e-6) != song.at(at + k * line - 1.0e-6)) return true;
    return false;
}

// WALKING: a little path for every chord. All the paths there are get a price - big jumps and repeated notes
// are expensive - and the seed picks one of the cheap ones.
inline Cells walk(const Song& song, const Wish& wish, int cells)
{
    using namespace PnordeBass;
    Cells out(static_cast<size_t>(cells));
    for (auto& c : out) c.role = hold;
    std::vector<int> beats;                                           // the cells on which a beat begins
    const auto bar = beatsOf(song.meter);
    for (int at = 0, i = 0; at < cells; at += bar[static_cast<size_t>(i++ % static_cast<int>(bar.size()))]) beats.push_back(at);
    const auto timeOf = [](int cell) { return cell * 0.5; };
    const auto beatAt = [&](size_t i) { return i < beats.size() ? timeOf(beats[i]) : timeOf(cells); };
    Dice dice(wish.seed + 77u);
    int before = -1;
    for (size_t i = 0; i < beats.size();)
    {
        // How long does this chord stay? At most a bar at a time.
        size_t n = 1;
        while (i + n < beats.size() && n < 4 && !detail::begins(song, beatAt(i + n), timeOf(cells)) && (bar.size() < 2 || (i + n) % bar.size() != 0)) ++n;
        const bool begins = i == 0 || detail::begins(song, beatAt(i), timeOf(cells)), leaves = detail::begins(song, beatAt(i + n), timeOf(cells));
        static constexpr const char* four[] { "13$", "15$", "18$", "123", "135", "153", "187", "176", "158", "132", "165" };
        static constexpr const char* later[] { "875", "535", "567", "853", "358", "543", "313", "765" };
        std::vector<std::pair<int, std::vector<Cell>>> found;
        const auto consider = [&](std::vector<Cell> path)
        {
            int price = 0, last = before;
            for (size_t k = 0; k < path.size(); ++k)
            {
                const int now = sounds(path[k], song, beatAt(i + k), k + 1 < path.size() ? beatAt(i + k + 1) : beatAt(i + n), wish.lowest);
                if (last >= 0) { const int jump = std::abs(now - last); price += jump == 0 ? 9 : jump <= 2 ? 0 : jump <= 5 ? 2 : jump == 7 || jump == 12 ? 4 : jump > 12 ? 40 : jump; }
                if (k == 2 && path.size() == 4 && (path[k].role == second || path[k].role == fourth || path[k].role == sixth)) price += 4;      // beat 3 is strong, too
                last = now;
            }
            const int goal = sounds(Cell { root }, song, beatAt(i + n), beatAt(i + n), wish.lowest);
            price += last == goal ? 9 : std::abs(last - goal) <= 2 ? 0 : 5;
            found.push_back({ price, std::move(path) });
        };
        const auto cell = [](char c) { Cell x; letter(c, x); return x; };
        const std::vector<char> ends = leaves ? std::vector<char> { 'b', 'a', 's', 'S', '5' } : std::vector<char> { 's', '5', '3', '6' };
        if (n == 1) consider({ cell('1') });
        else if (begins || n < 4) for (const char* middle : four)
        {
            if (n < 4 && middle[2] != '$' && n != 3) continue;
            for (char last : ends)
            {
                std::vector<Cell> path { cell(begins || middle[1] == '$' ? '1' : middle[1] == '5' ? '3' : '5') };
                for (size_t k = 1; k + 1 < n; ++k) path.push_back(cell(middle[k] == '$' ? '5' : middle[k]));
                path.push_back(cell(last));
                consider(std::move(path));
            }
        }
        else for (const char* middle : later) for (char last : ends) consider({ cell(middle[0]), cell(middle[1]), cell(middle[2]), cell(last) });
        std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        int good = 0;
        while (good < static_cast<int>(found.size()) && found[static_cast<size_t>(good)].first <= found.front().first + 5) ++good;
        const auto& path = found[static_cast<size_t>(wish.seed == 0 ? 0 : dice.below(good))].second;
        for (size_t k = 0; k < path.size(); ++k)
        {
            out[static_cast<size_t>(beats[i + k])] = path[k];
            before = sounds(path[k], song, beatAt(i + k), k + 1 < path.size() ? beatAt(i + k + 1) : beatAt(i + n), wish.lowest);
        }
        i += n;
    }
    return out;
}

// LIKE THE STRUM: a note wherever you strum (or SEQ plays), the loud ones first when there are many.
inline Cells follow(const Song& song, const Wish& wish, int cells, int barCells)
{
    using namespace PnordeBass;
    Cells out(static_cast<size_t>(cells));
    std::vector<int> sorted;
    for (int h : song.hits) if (h > 0) sorted.push_back(h);
    std::sort(sorted.rbegin(), sorted.rend());
    const int size = static_cast<int>(song.hits.size());
    const auto most = static_cast<size_t>(std::max(1, size * 9 / 16));                 // at most nine notes in sixteen steps
    const int loud = sorted.size() > most ? sorted[most - 1] : 1;
    Dice dice(wish.seed + 131u);
    bool ringing = false; int since = 0;
    for (int i = 0; i < cells; ++i)
    {
        auto& c = out[static_cast<size_t>(i)];
        const int hit = size > 0 ? song.hits[static_cast<size_t>(i % size)] : 0;
        if (hit < loud || hit <= 0) { c.role = ringing && ++since < barCells ? hold : rest; continue; }
        const bool first = i % barCells == 0 || begins(song, i * 0.25, cells * 0.25);
        c.role = root;
        if (!first && wish.seed != 0) { const int pick = dice.below(10); if (pick < 2) c.role = fifth; else if (pick == 2) c.octave = 1; else if (pick == 3) c.role = third; }
        ringing = true; since = 0;
    }
    return out;
}

// How important is this cell? 3 = a bar begins, 2 = a beat, 1 = an eighth, 0 = a sixteenth between them.
inline int weight(int cell, int barCells, int grid) noexcept
{ const int at = cell % barCells * grid; return at == 0 ? 3 : at % 4 == 0 ? 2 : at % 2 == 0 ? 1 : 0; }
// One small change somewhere in the line, never on the first note of a bar or of a chord. That is VARY.
template <typename Important>
inline void smallChange(Cells& line, int barCells, int grid, Important&& important, Dice& small)
{
    using namespace PnordeBass;
    const int cells = static_cast<int>(line.size());
    for (int again = 0; again < 40; ++again)
    {
        const int i = small.below(cells);
        auto& c = line[static_cast<size_t>(i)];
        if (important(i)) continue;
        if (!note(c) && small.chance(55) && weight(i, barCells, grid) > 0) { c = {}; c.role = small.chance(60) ? root : fifth; if (small.chance(30)) c.octave = c.role == root ? 1 : -1; return; }
        if (note(c) && small.chance(35)) { c.role = i > 0 && line[static_cast<size_t>(i - 1)].role != rest ? hold : rest; return; }
        if (note(c)) { static constexpr int other[] { PnordeBass::root, PnordeBass::third, PnordeBass::fifth, PnordeBass::sixth, PnordeBass::seventh }; const int r = other[small.below(5)]; if (r == c.role) continue; c.role = r; c.octave = 0; return; }
    }
}
// A note that was taken away takes its tail with it: a HOLD needs a note before it (the lane is a circle).
inline void tidyTails(Cells& line)
{
    using namespace PnordeBass;
    bool rings = false;
    for (int round = 0; round < 2; ++round)
        for (auto& c : line)
            if (c.role != hold) rings = note(c);
            else if (!rings && round == 1) { c = {}; c.role = rest; }
}
} // namespace detail

// LENGTH 0..100 as the part of its last step that a note sounds: very short, as the idea wants it, all joined up.
inline int soundingPart(int ideaLength, int wish) noexcept
{
    wish = std::clamp(wish, 0, 100);
    return wish <= 50 ? 12 + (ideaLength - 12) * wish / 50 : ideaLength + (100 - ideaLength) * (wish - 50) / 50;
}

struct Line { Lane lane; int division = 1, timing = 0; };          // division: 1 = sixteenths, 2 = eighths

// Everything the BASS lane of a song holds, as the tab gets it and gives it back.
struct Setting
{
    std::array<int, PnordeBass::maxCells> cells {};
    int length = 16, division = 1, timing = 0, swing = 50, channel = 0, lowest = 28, part = 0;
    bool on = false, chordLane = false;             // chordLane: is the CHORD lane shown? The bass is silent without it
    std::string memory;                             // what the tab was set to
    bool operator==(const Setting& o) const noexcept
    { return cells == o.cells && length == o.length && division == o.division && timing == o.timing && swing == o.swing && channel == o.channel
          && lowest == o.lowest && part == o.part && on == o.on && chordLane == o.chordLane && memory == o.memory; }
    bool operator!=(const Setting& o) const noexcept { return !(*this == o); }
    bool anyNote() const noexcept { for (int i = 0; i < std::clamp(length, 1, PnordeBass::maxCells); ++i) if (PnordeBass::isNote(cells[static_cast<size_t>(i)])) return true; return false; }
    // Beats per cell when the CLOCK of the whole instrument is x1.
    double step() const noexcept
    {
        static constexpr double beats[] { 0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0, 128.0 }, factors[] { 1.0, 2.0 / 3.0, 1.5 };
        return beats[std::clamp(division, 0, 10)] * factors[std::clamp(timing, 0, 2)];
    }
    Lane lane() const noexcept { Lane l; l.cells = cells; l.length = length; l.step = step(); l.swing = swing; l.lowest = lowest; return l; }
};
// The song around it. All times as if the CLOCK of the whole instrument were x1; `clock` is what it really is.
struct Around
{
    Song song;
    std::vector<std::string> names;                 // of song.chords, UTF-8
    double clock = 1.0;
    int genre = -1;                                 // PnordeBand::Genre, -1 = nobody chose one
    bool strummed = false;                          // is there a strum on the chords?
    std::array<int, 3> fits() const noexcept
    { return genre < 0 && strummed ? std::array<int, 3> { likeTheStrum, eighths, rootFive } : fitsFor(genre); }
};

// Writes a bass line for this song, from one idea and your wishes.
inline Line write(const Song& song, const Wish& wish)
{
    using namespace PnordeBass;
    using namespace detail;
    const Idea& idea = PnordeBassLines::idea(wish.idea);
    const int barSixteenths = PnordeMeter::steps16(song.meter), barCells = barSixteenths / idea.grid;
    const double step = 0.25 * idea.grid, barBeats = PnordeMeter::barBeats(song.meter);
    // How many bars? One round of your chords, but at least two bars; when that is too long, a part of it that fits in evenly.
    const double round = song.beats() / barBeats;
    int bars = round > 0.99 && std::abs(round - std::round(round)) < 1.0e-6 ? static_cast<int>(std::lround(round)) : 2;
    if (bars == 1) bars = 2;
    if (bars * barCells > maxCells)
    {
        int part = maxCells / barCells;
        while (part > 1 && bars % part != 0) --part;
        bars = part;
    }
    const int cells = bars * barCells;
    Cells line;
    Dice dice(wish.seed);
    const bool alone = song.hits.empty() || std::none_of(song.hits.begin(), song.hits.end(), [](int h) { return h > 0; });
    if (wish.idea == walking) line = walk(song, wish, cells);
    else if (wish.idea == likeTheStrum && !alone) line = follow(song, wish, cells, barCells);
    else
    {
        // A phrase: the plain bar, an answer, the plain bar again, the one that leads on.
        const int variants = barsOf(idea);
        const int a = wish.seed == 0 ? 0 : dice.below(std::max(1, variants - 1)), b = wish.seed == 0 ? std::min(1, variants - 1) : dice.below(variants);
        for (int bar = 0; bar < bars; ++bar)
        {
            const bool ending = bar == bars - 1 || bar % 4 == 3;
            const auto text = fit(idea, ending ? variants - 1 : bar % 2 == 0 ? a : b, ending, barSixteenths);
            for (int i = 0; i < barCells; ++i) { Cell c; letter(text[static_cast<size_t>(i * idea.grid)], c); line.push_back(c); }
        }
    }
    const auto starts = [&](int cell) { return begins(song, cell * step, cells * step); };
    const auto important = [&](int cell) { return cell % barCells == 0 || starts(cell); };
    for (int i = 0; i < cells; ++i)
    {
        auto& c = line[static_cast<size_t>(i)];
        if (idea.roots && note(c) && starts(i)) { c.role = root; c.octave = 0; }
        if (idea.free && wish.seed != 0 && wish.idea != walking && note(c) && !important(i) && c.role < keyNote && c.strength > 60 && dice.chance(22))
        { static constexpr int other[] { root, fifth, root, third, fifth, seventh }; const int pick = dice.below(6); c.role = other[pick]; c.octave = pick == 2 ? 1 : 0; }
    }
    // LEAD (v0.21.0): before a new chord comes a note that wants to go there. Fewer: such notes become root or fifth.
    // More: the last note before the chord turns into one, or an extra one is put on the last eighth.
    if (wish.lead != 50)
    {
        Dice way(wish.seed + 8209u);
        const int often = std::abs(std::clamp(wish.lead, 0, 100) - 50) * 2;
        const auto leads = [](const Cell& c) { return c.role == halfBelow || c.role == halfAbove || c.role == stepBelow || c.role == stepAbove || c.role == nextRoot; };
        for (int i = 0; i < cells; ++i)
        {
            const int next = (i + 1) % cells;
            if (wish.lead < 50) { auto& c = line[static_cast<size_t>(i)]; if (leads(c) && way.chance(often)) { c.role = way.chance(60) ? root : fifth; c.octave = 0; } continue; }
            if (!starts(next) || !way.chance(often)) continue;
            int last = i;
            while (last > 0 && line[static_cast<size_t>(last)].role == hold) --last;
            const int eighth = std::max(1, 2 / idea.grid), put = i + 1 - eighth;
            if (put < 0 || important(put)) continue;
            if (last < put) last = put;                               // a long note, or a rest: a new one on the last eighth
            auto& c = line[static_cast<size_t>(last)];
            if (leads(c) || important(last)) continue;
            static constexpr int ways[] { halfBelow, stepBelow, stepAbove, halfBelow, halfAbove };
            c = {}; c.role = ways[way.below(5)];
            for (int k = last + 1; k <= i; ++k) line[static_cast<size_t>(k)].role = hold;
        }
    }
    // VARY: one small change after the other.
    for (int t = 1; t <= std::min(wish.twist, 64); ++t)
    {
        Dice small(wish.seed * 31u + static_cast<std::uint32_t>(t) * 977u);
        smallChange(line, barCells, idea.grid, important, small);
    }
    // BUSY: fewer notes (the least important go first, one in every bar stays) or more (the best places first).
    {
        std::vector<int> left(static_cast<size_t>(bars));
        for (int i = 0; i < cells; ++i) left[static_cast<size_t>(i / barCells)] += note(line[static_cast<size_t>(i)]) ? 1 : 0;
        std::vector<std::pair<int, int>> places;                     // how good a place, which cell
        Dice order(wish.seed + 4099u);
        const bool more = wish.busy > 50;
        for (int i = 0; i < cells; ++i)
        {
            const auto& c = line[static_cast<size_t>(i)];
            const int w = weight(i, barCells, idea.grid) * 10 + order.below(9) - (c.strength < 60 ? 15 : 0);
            if (!important(i) && note(c) != more) places.push_back({ more ? -w : w, i });
        }
        std::stable_sort(places.begin(), places.end());
        const int change = std::abs(std::clamp(wish.busy, 0, 100) - 50);
        const int count = static_cast<int>(places.size()) * change / (more ? 100 : 50);
        for (int k = 0; k < count; ++k)
        {
            const int i = places[static_cast<size_t>(k)].second;
            auto& c = line[static_cast<size_t>(i)];
            if (!more && left[static_cast<size_t>(i / barCells)]-- <= 1) { ++left[static_cast<size_t>(i / barCells)]; continue; }
            if (!more) { c = {}; c.role = i > 0 && line[static_cast<size_t>(i - 1)].role != rest && idea.length > 70 ? hold : rest; continue; }
            const int w = weight(i, barCells, idea.grid), pick = order.below(10);
            c = {};
            c.role = wish.idea == oneNote ? int(keyNote) : pick < 6 || w == 0 ? int(root) : pick < 8 ? int(fifth) : int(root);
            if (pick >= 8 && w > 0 && wish.idea != oneNote) c.octave = 1;
            if (w == 0) { c.strength = 62; c.length = 60; }
        }
    }
    // Strength: the first note of a bar leads, ghosts stay soft. LENGTH: from very short to all joined up.
    const int length = soundingPart(idea.length, wish.length);
    for (int i = 0; i < cells; ++i)
    {
        auto& c = line[static_cast<size_t>(i)];
        if (!note(c)) continue;
        if (c.strength == 100) c.strength = std::array<int, 4> { 88, 94, 101, 110 }[static_cast<size_t>(weight(i, barCells, idea.grid))] + (wish.seed != 0 ? dice.below(7) - 3 : 0);
        c.length = c.length == 40 ? std::min(40, length) : length;
    }
    for (int i = 0; i < cells; ++i)
    {
        auto& c = line[static_cast<size_t>(i)];
        if (wish.length < 20 && c.role == hold && idea.grid == 1) c.role = rest;                                     // only the first sixteenth is left
        else if (wish.length > 80 && c.role == rest && i > 0 && line[static_cast<size_t>(i - 1)].role != rest) c.role = hold;
    }
    Line out;
    out.division = idea.grid == 2 ? 2 : 1;
    out.lane.length = cells; out.lane.step = step; out.lane.swing = idea.swing; out.lane.lowest = wish.lowest;
    tidyTails(line);
    for (int i = 0; i < cells; ++i) out.lane.cells[static_cast<size_t>(i)] = pack(line[static_cast<size_t>(i)]);
    return out;
}

// VARY for a line that was drawn by hand: one small change in the cells as they are.
inline void nudge(Lane& lane, const Song& song, std::uint32_t seed)
{
    using namespace detail;
    const int cells = lane.count(), barCells = std::max(1, static_cast<int>(std::lround(PnordeMeter::barBeats(song.meter) / lane.step)));
    Cells line;
    for (int i = 0; i < cells; ++i) line.push_back(PnordeBass::unpack(lane.cells[static_cast<size_t>(i)]));
    Dice small(seed * 31u + 977u);
    smallChange(line, barCells, lane.step > 0.3 ? 2 : 1, [&](int cell) { return cell % barCells == 0 || begins(song, cell * lane.step, cells * lane.step); }, small);
    tidyTails(line);
    for (int i = 0; i < cells; ++i) lane.cells[static_cast<size_t>(i)] = PnordeBass::pack(line[static_cast<size_t>(i)]);
}
} // namespace PnordeBassLines
