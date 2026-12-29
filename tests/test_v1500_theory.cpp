// ============================================================================
// test_v1500_theory.cpp - v0.15.0: is the music theory right?
// ============================================================================
// Pure C++, no window. Everything is worked out a second time here, in another way than the plug-in
// does it, and compared:
//   chords     the notes of every kind of chord, from a table of intervals written down here
//   strings    (a 7alt has too many notes for one grip on four strings: there PNORDE has no shape)
//              open strings, and the frets of every shape on every instrument = the notes that sound
//   shape book every form IS the chord it says; the open shapes come out as on every chord chart
//   song book  every line can be read; the table of moves fits the numbers printed in the paper;
//              LIKE REAL SONGS draws exactly the odds that the table gives
//   melody     what the lanes play = what the picture shows, in every genre, metre and scale
// ============================================================================
#include "../Source/PnordeSongBook.h"
#include "../Source/PnordeShapeBook.h"
#include "../Source/PnordeMidiExport.h"
#include <cstdio>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

static int failures = 0;
#define CHECK(ok, what) do { if (!(ok)) { if (++failures <= 40) std::cout << "FAIL line " << __LINE__ << ": " << what << "\n"; } } while (false)
using namespace PnordeTheory;
using Quality = PnordeChordBuilder::Quality;

// ---- the notes of a chord, written down again: half steps above the root -------------------------------
static std::set<int> notesByHand(const std::string& label)
{
    static const std::map<std::string, std::set<int>> table {
        { "major", { 0, 4, 7 } }, { "minor", { 0, 3, 7 } }, { "sus2", { 0, 2, 7 } }, { "sus4", { 0, 5, 7 } }, { "5", { 0, 7 } }, { "add9", { 0, 2, 4, 7 } }, { "m add9", { 0, 2, 3, 7 } },
        { "6", { 0, 4, 7, 9 } }, { "m6", { 0, 3, 7, 9 } }, { "dim", { 0, 3, 6 } }, { "aug", { 0, 4, 8 } },
        { "maj7", { 0, 4, 7, 11 } }, { "m7", { 0, 3, 7, 10 } }, { "7", { 0, 4, 7, 10 } }, { "7sus4", { 0, 5, 7, 10 } }, { "m7b5", { 0, 3, 6, 10 } }, { "dim7", { 0, 3, 6, 9 } }, { "m maj7", { 0, 3, 7, 11 } },
        { "maj7#11", { 0, 4, 6, 7, 11 } }, { "maj9", { 0, 2, 4, 7, 11 } }, { "m9", { 0, 2, 3, 7, 10 } }, { "9", { 0, 2, 4, 7, 10 } }, { "6/9", { 0, 2, 4, 7, 9 } }, { "m11", { 0, 2, 3, 5, 7, 10 } },
        { "13", { 0, 2, 4, 7, 9, 10 } }, { "9sus4", { 0, 2, 5, 7, 10 } }, { "7b9", { 0, 1, 4, 7, 10 } }, { "7#9", { 0, 3, 4, 7, 10 } }, { "7b13", { 0, 4, 7, 8, 10 } }, { "7alt", { 0, 1, 4, 6, 8, 10 } } };
    const auto it = table.find(label);
    return it == table.end() ? std::set<int> {} : it->second;
}
static void chords()
{
    int seen = 0;
    for (const auto& k : kinds())
    {
        auto want = notesByHand(k.label);
        CHECK(!want.empty(), "no entry for " << k.label);
        for (int root = 0; root < 12; ++root)
        {
            const int mask = notesOf(chordOf(k, root));
            std::set<int> got;
            for (int n = 0; n < 12; ++n) if (mask >> ((root + n) % 12) & 1) got.insert(n);
            auto without = want; without.erase(7);                       // an altered chord may leave its 5th out
            CHECK(got == want || (std::string(k.label) == "7alt" && got == without) || (std::string(k.label) == "7alt" && got.size() >= 6 && std::includes(got.begin(), got.end(), want.begin(), want.end())),
                  k.label << " on " << root << " has other notes");
            ++seen;
        }
    }
    std::cout << "chords: " << seen << " chords have the notes of the book\n";
}

// ---- strings ------------------------------------------------------------------------------------------------
static void strings()
{
    using namespace PnordeChordDiagram;
    const std::map<int, std::vector<int>> open { { guitar, { 40, 45, 50, 55, 59, 64 } }, { ukulele, { 67, 60, 64, 69 } }, { mandolin, { 55, 62, 69, 76 } }, { banjo, { 67, 50, 55, 59, 62 } } };
    for (const auto& [instrument, notes] : open)
    {
        const auto k = neck(instrument);
        CHECK(k.strings == static_cast<int>(notes.size()), instrumentName(instrument) << " strings");
        for (size_t s = 0; s < notes.size(); ++s) CHECK(k.open[s] == notes[s], instrumentName(instrument) << " string " << s << " is " << k.open[s] << ", should be " << notes[s]);
    }
    long shapes = 0; int hardest = 0; std::map<int, int> perPlayer;
    for (int who : { int(PnordeBand::guitar), int(PnordeBand::ukulele), int(PnordeBand::banjo), int(PnordeBand::mandolin), int(PnordeBand::oud), int(PnordeBand::piano) })
        for (const auto& k : kinds())
            for (int root = 0; root < 12; ++root)
            {
                const auto c = chordOf(k, root);
                const PnordeVoiceLeading::Player player { who, PnordeBand::Pop, 0, -1 };
                const auto list = PnordeVoiceLeading::shapes(c, player, nullptr, nullptr, 24);
                CHECK(!list.empty() || (std::string(k.label) == "7alt" && who != PnordeBand::guitar && who != PnordeBand::piano), "nothing for " << symbol(c) << ", player " << who);
                for (const auto& s : list)
                {
                    const auto& v = s.voicing;
                    std::set<int> pcs, sound, fretted;
                    for (int i = 0; i < v.count; ++i) { pcs.insert(pc(v.notes[size_t(i)] - root)); sound.insert(v.notes[size_t(i)]); CHECK(i == 0 || v.notes[size_t(i)] > v.notes[size_t(i - 1)], "notes in order"); }
                    const auto want = notesByHand(k.label);
                    for (int n : pcs) CHECK(want.count(n) != 0 || std::string(k.label) == "7alt", symbol(c) << " contains a wrong note " << n);
                    if (v.strings && v.board.valid)
                    {
                        int low = 99, high = 0;
                        for (int t = 0; t < v.board.neck.strings; ++t)
                        {
                            const int f = v.board.fret[size_t(t)];
                            if (f >= 0) fretted.insert(neck(v.board.instrument).open[size_t(t)] + f);
                            if (f > 0) { low = std::min(low, f); high = std::max(high, f); }
                        }
                        CHECK(fretted == sound, symbol(c) << ": the picture shows other notes than the ones that sound, player " << who);
                        CHECK(high == 0 || high - low <= 4, symbol(c) << ": no hand is that wide, player " << who);
                        auto board = v.board; const int used = PnordeChordDiagram::detail::fingers(board);
                        CHECK(used <= 4, symbol(c) << " needs " << used << " fingers, player " << who);
                        hardest = std::max(hardest, high == 0 ? 0 : high - low);
                    }
                    ++shapes; ++perPlayer[who];
                }
            }
    std::cout << "strings: " << shapes << " shapes sound as they are drawn, widest stretch " << hardest << " frets\n";
}
static void shapeBook()
{
    using namespace PnordeShapeBook;
    static constexpr int open[6] { 40, 45, 50, 55, 59, 64 };
    const PnordeVoiceLeading::Player guitarist { PnordeBand::guitar, PnordeBand::Pop, 0, -1 };
    int charts = 0, known = 0, offered = 0;
    for (const auto& f : forms())
    {
        const auto frets = fretsOf(f);
        int low = -1; std::set<int> pcs, sound;
        for (size_t s = 0; s < 6; ++s) if (frets[s] >= 0) { const int n = open[s] + frets[s]; if (low < 0) low = n; pcs.insert(n % 12); sound.insert(n); }
        const Chord c { low % 12, f.quality, f.tensions, f.power, -1 };
        const int mask = notesOf(c); int have = 0;
        for (int n : pcs) { CHECK(mask >> n & 1, f.letter << " " << f.frets << ": note " << n << " is not in " << symbol(c)); have |= 1 << n; }
        for (int n = 0; n < 12; ++n) if ((mask & ~have) >> n & 1) CHECK((n - low % 12 + 12) % 12 == 7, f.letter << " " << f.frets << ": " << symbol(c) << " misses more than its fifth");
        CHECK(*sound.begin() == low, "the root is at the bottom of " << f.frets);
        // the way back: from notes to a grip
        std::vector<int> notes(sound.begin(), sound.end());
        const auto v = PnordeVoiceLeading::ownNotes(notes.data(), static_cast<int>(notes.size()), guitarist);
        CHECK(v.board.valid, f.frets << ": no grip found for these notes");
        if (std::string(f.frets).find('0') != std::string::npos && v.board.valid)
        {
            ++charts; int at = -1;
            const bool same = PnordeChordDiagram::shapeText(v.board) == std::string(f.frets);
            known += same;
            if (same) CHECK(formOf(c, v, at) != nullptr && at == 0 && nameOf(c, v).rfind("open ", 0) == 0, f.frets << " is called " << nameOf(c, v));
            else std::cout << "  " << symbol(c) << ": chart " << f.frets << ", PNORDE " << PnordeChordDiagram::shapeText(v.board) << "\n";
        }
    }
    // the ones on every wall chart
    const std::pair<const char*, const char*> wall[] { { "I", "x32010" }, { "II", "xx0232" }, { "III", "022100" }, { "V", "320003" }, { "VI", "x02220" }, { "ii", "xx0231" }, { "iii", "022000" }, { "vi", "x02210" } };
    for (const auto& [roman, chart] : wall)
    {
        const auto c = fromToken(PnordeBand::parseToken(roman), 0);
        bool found = false;
        for (const auto& v : choices(c, guitarist)) found = found || PnordeChordDiagram::shapeText(v.board) == chart;
        CHECK(found, symbol(c) << " as " << chart << " is offered");
    }
    for (const auto& k : kinds())
        for (int root = 0; root < 12; ++root)
            for (const auto& v : choices(chordOf(k, root), guitarist))
            {
                const auto want = notesByHand(k.label);
                for (int i = 0; i < v.count; ++i) CHECK(want.count(pc(v.notes[size_t(i)] - root)), "book shape of " << symbol(chordOf(k, root)));
                CHECK(pc(v.low()) == root, "root at the bottom"); ++offered;
            }
    // drop voicings, from the definition
    for (int root = 48; root < 60; ++root)
        for (const auto& steps : { std::array<int, 4> { 0, 4, 7, 11 }, { 0, 3, 7, 10 }, { 0, 4, 7, 10 }, { 0, 3, 6, 9 }, { 0, 3, 6, 10 }, { 0, 4, 7, 9 } })
            for (int turn = 0; turn < 4; ++turn)
            {
                std::array<int, 4> close {}; for (int i = 0; i < 4; ++i) close[size_t(i)] = root + steps[size_t((turn + i) % 4)] + (turn + i >= 4 ? 12 : 0);
                for (int which : { 0, 2, 3 })
                {
                    auto n = close; if (which > 0) n[size_t(4 - which)] -= 12;
                    std::sort(n.begin(), n.end());
                    Voicing v; v.count = 4; std::copy(n.begin(), n.end(), v.notes.begin());
                    CHECK(drop(v) == which, "drop " << which << " is called drop " << drop(v));
                }
            }
    std::cout << "shape book: " << forms().size() << " forms are right, " << known << " of " << charts << " open charts come back exactly, " << offered << " shapes offered\n";
}

// ---- songs ----------------------------------------------------------------------------------------------------
static void songBook()
{
    using namespace PnordeSongBook;
    std::set<std::string> names, texts; std::array<int, moodCount> perMood {}; int total = 0;
    for (const auto& l : lines())
    {
        std::istringstream words(l.romans); std::string w; int count = 0;
        while (words >> w) { ++count; const auto t = PnordeBand::parseToken(w); CHECK(t.ok, l.name << ": can't read " << w); }
        const auto c = chordsOf(l, 0);
        CHECK(static_cast<int>(c.size()) == count && count >= 2 && count <= 12, l.name << ": " << c.size() << " of " << count);
        for (const auto& x : c) CHECK(valid(x), l.name);
        CHECK(names.insert(l.name).second, "two are called " << l.name);
        CHECK(texts.insert(std::to_string(l.mood) + l.romans).second, "twice in one mood: " << l.romans);
        CHECK(l.scale > 0 && l.scale < PnordeScales::count, l.name << " scale"); ++perMood[size_t(l.mood)]; total += count;
        // the scale fits: most notes belong to it
        int in = 0, all = 0; for (const auto& x : c) { in += countNotes(notesOf(x) & scaleNotes(0, l.scale)); all += countNotes(notesOf(x)); }
        CHECK(in * 10 >= all * 5, l.name << ": only " << in << " of " << all << " notes are in its scale");
    }
    for (int m = 0; m < moodCount; ++m) CHECK(perMood[size_t(m)] >= 9, moodName(m) << " has " << perMood[size_t(m)]);
    for (int g = 0; g < PnordeBand::genreCount; ++g) CHECK(!moodsFor(g).empty(), "genre " << g);
    std::cout << "song book: " << lines().size() << " progressions, " << total << " chords\n";

    // The paper also prints how often each root occurs. Arriving somewhere and being there is nearly the same.
    const double printed[12] { .328, .005, .036, .026, .019, .226, .003, .163, .040, .072, .081, .004 };
    double all = 0.0, worst = 0.0; std::array<double, 12> come {}, go {};
    for (size_t a = 0; a < 12; ++a) { CHECK(counted[a][a] == 0, "no move stays"); for (size_t b = 0; b < 12; ++b) { all += counted[a][b]; go[a] += counted[a][b]; come[b] += counted[a][b]; } }
    for (size_t s = 0; s < 12; ++s) { const double is = (come[s] + go[s]) / (2.0 * all); worst = std::max(worst, std::abs(is - printed[s])); CHECK(std::abs(is - printed[s]) < 0.02, "root " << s << ": " << is << " against " << printed[s]); }
    CHECK(share(7, 0) == static_cast<int>(std::lround(100.0 * 788 / go[7])) && share(0, 0) == -1 && share(6, 0) == -1, "share: " << share(7, 0));
    std::cout << "corpus: " << all << " moves; root shares differ from the printed ones by at most " << worst << "; V goes to I in " << share(7, 0) << " of 100\n";

    // LIKE REAL SONGS with three chords: I x y (I). The odds are move(I,x) move(x,y) move(y,I), shared out.
    std::array<bool, 12> may {}; Chord unused; for (int s = 0; s < 12; ++s) may[size_t(s)] = chordOn(s, 0, 1, unused);
    std::map<std::pair<int, int>, double> odds; double sum = 0.0;
    for (int x = 0; x < 12; ++x) for (int y = 0; y < 12; ++y)
        if (may[size_t(x)] && may[size_t(y)]) sum += odds[{ x, y }] = counted[0][x] / go[0] * counted[x][y] / go[size_t(x)] * counted[y][0] / go[size_t(y)];
    std::map<std::pair<int, int>, int> drawn; constexpr int rounds = 200000;
    for (int i = 0; i < rounds; ++i) { const auto c = likeSongs(3, 0, 1, static_cast<std::uint32_t>(i)); if (c.size() != 3 || c[0].root != 0) { CHECK(false, "three chords from home"); break; } ++drawn[{ c[1].root, c[2].root }]; }
    double furthest = 0.0;
    for (const auto& [k, p] : odds) furthest = std::max(furthest, std::abs(drawn[k] / double(rounds) - p / sum));
    CHECK(furthest < 0.005, "odds differ by " << furthest);
    int made = 0;
    for (int scale : { 1, 2, 3, 12 }) for (int key = 0; key < 12; ++key) for (int n : { 2, 4, 8, 16 }) for (std::uint32_t seed = 1; seed < 20; ++seed)
    {
        const auto c = likeSongs(n, key, scale, seed);
        CHECK(static_cast<int>(c.size()) == n, "scale " << scale << ", " << n << " chords: " << c.size());
        for (size_t i = 0; i < c.size(); ++i) CHECK(counted[pc(c[i].root - key)][pc(c[(i + 1) % c.size()].root - key)] > 0, "a move no song makes");
        ++made;
    }
    std::cout << "like real songs: odds right to " << furthest << ", " << made << " progressions go round\n";
}

// ---- the melody, all the way into the lanes ------------------------------------------------------------------------
static void melody()
{
    int songs = 0; long notes = 0, chordTones = 0;
    for (int genre = 0; genre < PnordeBand::genreCount; ++genre)
        for (int round = 0; round < 6; ++round)
        {
            PnordeBand::Options o;
            o.genre = genre; o.key = (genre * 5 + round * 7) % 12; o.meter = round == 4 ? 3 : round == 5 ? 2 : 0; o.bars = round % 2 ? 8 : 4; o.seed = static_cast<std::uint32_t>(genre * 100 + round);
            o.mode = round == 3 ? PnordeBand::melodyOnly : PnordeBand::chordsAndMelody; o.tuneOn = true; o.scale = round == 2 ? 1 : -1;
            o.tune.seed = o.seed + 9; o.tune.chordNotes = 60 + round * 8; o.tune.tension = round * 20; o.tune.busy = 100 - round * 18; o.tune.above = round % 3; o.tune.borrow = round != 1;
            const auto r = PnordeBand::generate(o);
            CHECK(r.valid, "genre " << genre); if (!r.valid || !r.hasMelody) { CHECK(false, "no melody, genre " << genre << " round " << round); continue; }
            ++songs;
            // the lanes, read back without the list of notes
            auto lanes = r; lanes.line = {};
            const auto read = PnordeBand::melodyNotes(lanes); const auto& made = r.line.notes;
            // (two tied pieces of one note are one note in the lanes)
            std::vector<PnordeMelody::Note> joined; for (const auto& n : made) if (n.held && !joined.empty() && joined.back().pitch == n.pitch && joined.back().end() == n.start) joined.back().length += n.length; else joined.push_back(n);
            CHECK(read.size() == joined.size(), "genre " << genre << " round " << round << ": lanes have " << read.size() << " notes, the picture " << joined.size());
            for (size_t i = 0; i < std::min(read.size(), joined.size()); ++i) CHECK(read[i].start == joined[i].start && std::abs(read[i].pitch - joined[i].pitch) <= 1, "genre " << genre << " round " << round << " note " << i << ": " << read[i].start << "/" << read[i].pitch << " against " << joined[i].start << "/" << joined[i].pitch);
            for (const auto& n : made) { ++notes; chordTones += n.job == PnordeMelody::chordNote; CHECK(n.job != PnordeMelody::unexplained, "a note without a job, genre " << genre << " round " << round); }
            // DRAG MELODY writes the same notes
            const auto file = PnordeMidiExport::renderMelody(r);
            CHECK(file.size() == joined.size(), "genre " << genre << " round " << round << ": the .mid has " << file.size() << " notes, the picture " << joined.size());
            for (size_t i = 0; i < std::min(file.size(), joined.size()); ++i) CHECK(PnordeBand::microtonal(r.scale) || file[i].note == (joined[i].pitch + 5) / 10, "genre " << genre << " round " << round << " .mid note " << i);
            // STAY IN THE SCALE stays there; without it the lanes' scale has every note
            const auto mask = PnordeBand::scaleMask(r.melody.scale);
            if (!PnordeBand::microtonal(r.scale)) for (const auto& n : made) CHECK(mask >> pc(n.pitch / 10 - r.key) & 1, "genre " << genre << " round " << round << ": PITCH would bend this note, scale " << r.melody.scale);
            if (!o.tune.borrow) CHECK(r.melody.scale == r.scale, "stay in the scale");
        }
    std::cout << "melody: " << songs << " songs, " << notes << " notes, " << 100 * chordTones / std::max(1l, notes) << " % chord notes; lanes = picture = .mid\n";
}

int main()
{
    chords(); strings(); shapeBook(); songBook(); melody();
    if (failures) { std::cout << "FAILED: " << failures << "\n"; return 1; }
    std::cout << "PASS: v0.15.0 theory\n"; return 0;
}
