// v0.17.0 BASS: the maths of the bass line (PnordeBass.h, PnordeBassLines.h). No JUCE, no window.
#include "../Source/PnordeBassLines.h"
#include "../Source/PnordeBand.h"
#include "../Source/PnordeTheory.h"
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <tuple>
#include <utility>

static int failures = 0;
#define CHECK(c, text) do { if (!(c)) { if (++failures < 60) std::cout << "FAIL line " << __LINE__ << ": " << #c << "  " << text << "\n"; } } while (0)
using namespace PnordeBass;
using PnordeBassLines::Dice;

struct Heard { double at = 0.0, end = 0.0; int note = 0, velocity = 0; };
static std::string say(const std::vector<Heard>& list) { std::ostringstream s; for (const auto& h : list) s << std::lround(h.at * 1000) << "-" << std::lround(h.end * 1000) << ":" << h.note << "v" << h.velocity << " "; return s.str(); }
template <typename H, typename C>
static std::vector<Heard> play(const Lane& lane, const Tonality& song, double from, double to, double block, H&& harmony, C&& after)
{
    Player p; std::vector<Heard> out; int on = 0;
    const auto emit = [&](double at, bool start, int note, int velocity)
    {
        if (start) { CHECK(on == 0, "two bass notes at once at " << at); ++on; out.push_back({ at, -1.0, note, velocity }); CHECK(note >= 0 && note < 128 && velocity > 0 && velocity < 128, note << " " << velocity); }
        else { CHECK(on == 1, "an end without a start at " << at); --on; CHECK(!out.empty() && out.back().note == note, "the wrong note ends"); if (!out.empty()) { out.back().end = at; CHECK(at > out.back().at, "a note without length at " << at); } }
    };
    for (double at = from; at < to - 1.0e-9; at += block) p.process(lane, song, 0.0, at, std::min(to, at + block), harmony, after, emit);
    p.stop(to, emit); CHECK(on == 0, "a note hangs");
    return out;
}
static int turnedMask(int mask, int by) { by = pc(by); return ((mask << by) | (mask >> (12 - by))) & 0xfff; }

static void cells()
{
    int n = 0;
    for (int role = 1; role < roleCount; ++role) for (int o = -1; o < 3; ++o) for (int s : { 1, 45, 100, 127 }) for (int l : { 1, 50, 90, 100 })
    {
        Cell c; c.role = role; c.octave = o; c.strength = s; c.length = l; const int p = pack(c); const auto b = unpack(p); ++n;
        CHECK(p > 0 && p < (1 << 26), p);
        CHECK(b.role == role && (role == hold || (b.octave == o && b.strength == s && b.length == l)), "cell " << role);
    }
    CHECK(pack({}) == 0 && unpack(0).role == rest && !isNote(0) && isHold(1) && isNote(2), "the simplest cells");
    for (int bad : { -1, 31, 16, 0x3FFFFFF, 0x7FFFFFFF, -2147483647 - 1 }) { const auto c = unpack(bad); CHECK(c.role >= 0 && c.role < roleCount && c.strength > 0 && c.strength < 128 && c.length > 0 && c.length <= 100, "cell from " << bad); CHECK(isNote(bad) == (c.role > hold), bad); }
    std::cout << n << " cells\n";
}
// Does it find the root of chords nobody named?
static void roots()
{
    int all = 0, right = 0, low = 0, lowRight = 0; std::map<std::string, int> wrong;
    for (int q = 0; q < int(PnordeChordBuilder::Quality::Count); ++q)
        for (int bits = 0; bits < 512; ++bits)
        {
            const auto t = static_cast<PnordeChordExtensions::Mask>(bits); if (!PnordeChordExtensions::valid(q, t) || PnordeTheory::countNotes(bits) > 2) continue;
            const PnordeTheory::Chord c { 0, q, t, false, -1 }; if (!PnordeTheory::valid(c)) continue;
            const int set = PnordeTheory::notesOf(c);
            for (int bass = 0; bass < 12; ++bass)
            {
                if (!(set >> bass & 1)) continue;
                const int got = rootOf(turnedMask(set, 5), pc(bass + 5)); ++all; right += got == 5;
                if (bass == 0) { ++low; lowRight += got == 5; if (got != 5) ++wrong[PnordeBand::user::nameOf(0, q, t, -1)]; }
                const auto h = harmonyOf(5, turnedMask(set, 5), 0xfff);
                CHECK(h.root == 5, "root"); CHECK((set >> h.fifth & 1) || h.fifth == 7, "fifth of " << q);
                if (set & 0x18) CHECK(set >> h.third & 1, "third");
            }
        }
    std::cout << "roots found: " << lowRight << " of " << low << " chords with the root below, " << right << " of " << all << " in every inversion\n";
    for (const auto& [name, n] : wrong) std::cout << "   not found: " << name << "\n";
    CHECK(lowRight * 100 >= low * 92, "too many roots missed"); CHECK(right * 100 >= all * 42, "inversions");
    using Q = PnordeChordBuilder::Quality; for (Q q : { Q::Major, Q::Minor, Q::Diminished, Q::Dominant7, Q::Major7, Q::MinorMajor7 }) { const int set = PnordeTheory::notesOf({ 0, int(q), 0, false, -1 }); for (int b = 0; b < 12; ++b) if (set >> b & 1) CHECK(rootOf(set, b) == 0, "quality " << int(q) << " over " << b << " -> " << rootOf(set, b)); }
    for (const auto& [notes, lowest, root] : std::vector<std::tuple<std::vector<int>, int, int>> { { { 0, 4, 7 }, 0, 0 }, { { 0, 4, 7 }, 4, 0 }, { { 0, 4, 7 }, 7, 0 }, { { 9, 0, 4, 7 }, 9, 9 }, { { 0, 4, 7, 9 }, 0, 0 },
             { { 0, 4, 7, 11 }, 4, 0 }, { { 7, 11, 2, 5 }, 11, 7 }, { { 11, 2, 5, 9 }, 11, 11 }, { { 2, 5, 9, 0 }, 5, 5 }, { { 0, 7 }, 0, 0 }, { { 0, 7 }, 7, 0 }, { { 2, 7, 9 }, 2, 2 } })
    { int set = 0; for (int n : notes) set |= 1 << n; CHECK(rootOf(set, lowest) == root, "root of " << set << " is " << rootOf(set, lowest)); }
    CHECK(rootOf(0, 0) == -1, "no notes");
}
static Harmony chord(int root, int q, int scale, int bass = -1)
{ const PnordeTheory::Chord c { root, q, 0, false, -1 }; return harmonyOf(root, PnordeTheory::notesOf(c), scale, bass); }

static void notes()
{
    long n = 0;
    for (int scale : { 0xfff, 0xab5, 0x5ad, 0x295, 0, 1 }) for (int key = 0; key < 12; ++key) for (int lowest : { 12, 28, 40, 60, 127 })
        for (int root = -1; root < 12; ++root) for (int next = -1; next < 12; ++next)
        {
            const Tonality song { key, scale == 0 || scale == 1 ? scale : turnedMask(scale, key) };
            const auto now = root < 0 ? Harmony {} : chord(root, root % 15, song.scale, root % 3 == 0 ? pc(root + 4) : -1), then = next < 0 ? Harmony {} : chord(next, (next * 7) % 15, song.scale);
            for (int role = 0; role < roleCount; ++role) for (int o = -1; o < 3; ++o)
            {
                Cell c; c.role = role; c.octave = o; const int note = noteFor(c, now, then, song, lowest); ++n;
                CHECK(note >= std::min(lowest, 103) && note <= 127, "note " << note);
                CHECK(note <= std::min(lowest, 103) + 11 + 12 * std::max(o, 0) + 13, "too high: " << note << " role " << role << " octave " << o);
                if (o == 0 && root >= 0 && next >= 0 && now != then)
                {
                    Cell r; r.role = PnordeBass::root; const int goal = noteFor(r, then, then, song, lowest);
                    if (role == nextRoot) CHECK(note == goal, "the next root");
                    if (role == halfBelow || role == halfAbove) CHECK(std::abs(note - goal) == 1, "half a step: " << note << " " << goal);
                    if ((role == stepBelow || role == stepAbove) && scale != 0 && scale != 1 && scale != 0x295) CHECK(std::abs(note - goal) >= 1 && std::abs(note - goal) <= 3, "a step: " << note << " " << goal);
                    Cell led; led.role = role; if (role != keyNote) CHECK(noteFor(led, then, then, song, lowest, true) == goal, "it arrives");
                }
            }
            if (root >= 0) for (int want = std::min(lowest, 103); want < std::min(127, lowest + 24); ++want)
            {
                const auto c = cellFor(want, now, song, lowest); const int got = noteFor(c, now, now, song, lowest);
                CHECK(std::abs(got - want) <= 2, "drawn " << want << " heard " << got);
            }
        }
    std::cout << n << " notes\n";
}
static PnordeBassLines::Song randomSong(Dice& dice, int meter)
{
    PnordeBassLines::Song s; s.meter = meter; s.tonality = { dice.below(12), 0 }; static constexpr int scales[] { 0xab5, 0x5ad, 0xfff, 0x6ad }; s.tonality.scale = turnedMask(scales[dice.below(4)], s.tonality.key);
    const double bar = PnordeMeter::barBeats(meter); const int n = dice.below(9); double at = 0.0; static constexpr double part[] { 1.0, 1.0, 1.0, 0.5, 2.0, 0.25 }; const double each = part[dice.below(6)] * bar;
    for (int i = 0; i < n; ++i) { s.chords.push_back({ at, each, dice.below(12) == 0 ? Harmony {} : chord(dice.below(12), dice.below(15), s.tonality.scale, dice.below(5) == 0 ? dice.below(12) : -1) }); at += each; }
    if (dice.below(3) > 0) { s.hits.assign(static_cast<size_t>(PnordeMeter::steps16(meter)), 0); for (auto& h : s.hits) if (dice.below(3) == 0) h = 40 + dice.below(88); }
    return s;
}
static void lines()
{
    using namespace PnordeBassLines;
    for (const auto& i : ideas()) { CHECK(i.name != nullptr && std::string(i.name).size() < 16 && std::string(i.say).size() < 90, "text of " << i.name); CHECK(barsOf(i) > 0, i.name);
        for (const char* b : i.bars) if (b != nullptr) { CHECK(std::string(b).size() == 16, i.name << " " << b); Cell c; for (const char* p = b; *p != 0; ++p) CHECK(letter(*p, c), i.name << ": letter " << *p); }
        for (const char* b : i.threes) if (b != nullptr) { CHECK(std::string(b).size() == 12, i.name << " " << b); Cell c; for (const char* p = b; *p != 0; ++p) CHECK(letter(*p, c), i.name << ": letter " << *p); }
        for (size_t k = 1; k < i.bars.size(); ++k) CHECK(i.bars[k] == nullptr || i.bars[k - 1] != nullptr, "a gap in " << i.name);
        if (i.grid == 2) for (const char* b : i.bars) if (b != nullptr) for (int k = 1; k < 16; k += 2) CHECK(b[k] == '-' || b[k] == '.', i.name << " has a sixteenth");
    }
    std::set<std::string> names; for (const auto& i : ideas()) names.insert(i.name); CHECK(names.size() == ideaCount, "names");
    CHECK(genresKnown == PnordeBand::genreCount, "a genre without bass ideas"); for (int g = 0; g < genresKnown; ++g) { const auto f = fitsFor(g); CHECK(f[0] != f[1] && f[1] != f[2] && f[0] != f[2] && f[0] >= 0 && f[2] < ideaCount, "genre " << g); }
    CHECK(fitsFor(-1)[0] == longNotes && fitsFor(999)[0] == longNotes, "no genre");
    Dice dice(7); int written = 0, heard = 0, different = 0, asked = 0;
    for (int round = 0; round < 400; ++round)
    {
        const int meter = round % PnordeMeter::count; const auto song = randomSong(dice, meter);
        for (int i = 0; i < ideaCount; ++i)
        {
            Wish w; w.idea = i; w.seed = round % 3 == 0 ? 0 : dice.next(); w.twist = round % 4 == 0 ? dice.below(65) : 0; w.busy = round % 2 == 0 ? 50 : dice.below(101); w.length = round % 5 == 0 ? dice.below(101) : 50; w.lowest = 24 + dice.below(20);
            const auto line = write(song, w); ++written;
            const int bar = PnordeMeter::steps16(meter) / idea(i).grid;
            CHECK(line.lane.length > 0 && line.lane.length <= maxCells && line.lane.length % bar == 0, idea(i).name << " " << line.lane.length);
            CHECK(line.lane.anyNote(), idea(i).name << " is silent, busy " << w.busy);
            const double all = line.lane.length * line.lane.step, chords = song.beats();
            if (chords > 0.0 && w.twist == 0) CHECK(chords > 32.0 || std::abs(std::remainder(chords, all)) < 1.0e-6 || std::abs(std::remainder(all, chords)) < 1.0e-6 || std::abs(std::remainder(chords, PnordeMeter::barBeats(meter))) > 1.0e-6, idea(i).name << " " << all << " beats against " << chords);
            CHECK(write(song, w).lane.cells == line.lane.cells, "the same wish, another line");
            // the chord it plays under: every note belongs to the chord, to the scale, or leads into the next chord
            const auto h = [&](double at) { return song.at(at); }; const auto c = [&](double at) { return song.after(at); };
            const auto out = play(line.lane, song.tonality, 0.0, std::max(all, chords), 4.0, h, c); heard += static_cast<int>(out.size());
            for (const auto& note : out) CHECK(note.note >= w.lowest && note.note < w.lowest + 48, idea(i).name << " " << note.note);
            // blocks of any size give the same notes
            if (round % 8 == 0) { const auto small = play(line.lane, song.tonality, 0.0, std::max(all, chords), 0.01 + dice.below(300) / 1000.0, h, c); CHECK(say(small) == say(out), idea(i).name << "\n  " << say(small) << "\n  " << say(out)); }
            std::vector<Heard> picture; listen(line.lane, song.tonality, 0.0, std::max(all, chords), h, c, [&](double a, double b, int n, int v) { picture.push_back({ a, b, n, v }); });
            CHECK(say(picture) == say(out), idea(i).name << ": the picture differs");
            // a chord gets its root where the idea promises it
            if (idea(i).roots && w.twist == 0 && w.busy == 50 && !song.chords.empty())
                for (const auto& note : out) for (const auto& ch : song.chords) if (std::abs(note.at - ch.start) < 1.0e-6 && ch.harmony.root >= 0 && song.at(ch.start - 1.0e-6) != ch.harmony)
                { const int want = ch.harmony.bass >= 0 ? ch.harmony.bass : ch.harmony.root; ++asked; CHECK(pc(note.note) == want, idea(i).name << " at " << note.at << ": " << note.note << " for root " << want); }
            if (w.seed != 0) { auto other = w; other.seed = w.seed + 1; different += write(song, other).lane.cells != line.lane.cells; }
        }
    }
    std::cout << written << " lines, " << heard << " notes, " << asked << " roots where a chord begins, another seed gave another line " << different << " times\n";
    // MORE and LESS really are more and less; VARY changes something
    int more = 0, less = 0, varied = 0; for (int i = 0; i < ideaCount; ++i) for (int s = 0; s < 6; ++s)
    {
        PnordeBassLines::Song song; song.tonality = { 0, 0xab5 }; for (int k = 0; k < 4; ++k) song.chords.push_back({ k * 4.0, 4.0, chord(std::array<int, 4> { 0, 9, 5, 7 }[static_cast<size_t>(k)], std::array<int, 4> { 0, 1, 0, 0 }[static_cast<size_t>(k)], 0xab5) });
        song.hits = { 100, 0, 0, 60, 0, 0, 90, 0, 0, 0, 100, 0, 60, 0, 0, 0 };
        const auto count = [&](int busy, int twist) { Wish w; w.idea = i; w.seed = static_cast<std::uint32_t>(s); w.busy = busy; w.twist = twist; const auto l = write(song, w); int n = 0; for (int c = 0; c < l.lane.length; ++c) n += isNote(l.lane.cells[static_cast<size_t>(c)]); return std::pair { n, l.lane.cells }; };
        const auto normal = count(50, 0); more += count(100, 0).first > normal.first; less += count(0, 0).first < normal.first || i == longNotes; varied += count(50, 1).second != normal.second;
        CHECK(count(75, 0).first >= normal.first && count(25, 0).first <= normal.first, idea(i).name << ": BUSY goes the wrong way");
    }
    std::cout << "BUSY: more " << more << ", less " << less << ", VARY " << varied << " of " << ideaCount * 6 << "\n"; CHECK(more >= ideaCount * 6 - 6 && less >= ideaCount * 6 - 6 && varied >= ideaCount * 6 - 2, "a slider without effect (SHUFFLE plays every eighth already)");
}
// WALKING: how a bass player would do it
static void walkingLines()
{
    using namespace PnordeBassLines; long steps = 0, jump = 0, same = 0, big = 0, led = 0, changes = 0, strong = 0, strongAll = 0; std::set<std::string> lines_; Dice dice(3);
    for (int n = 0; n < 600; ++n)
    {
        PnordeBassLines::Song song; song.tonality = { 0, 0xab5 }; static constexpr int prog[4][4][2] { { { 2, 4 }, { 7, 2 }, { 0, 3 }, { 9, 2 } }, { { 0, 0 }, { 9, 1 }, { 5, 0 }, { 7, 0 } }, { { 9, 4 }, { 2, 4 }, { 7, 2 }, { 0, 3 } }, { { 0, 3 }, { 0, 3 }, { 2, 4 }, { 7, 2 } } };
        for (int k = 0; k < 4; ++k) song.chords.push_back({ k * 4.0, 4.0, chord(prog[n % 4][k][0], prog[n % 4][k][1], 0xab5) });
        Wish w; w.idea = walking; w.seed = static_cast<std::uint32_t>(n / 4); const auto line = write(song, w); CHECK(line.division == 2 && line.lane.length == 32, "walking runs in eighths");
        const auto out = play(line.lane, song.tonality, 0.0, 16.0, 4.0, [&](double at) { return song.at(at); }, [&](double at) { return song.after(at); });
        CHECK(out.size() == 16, "one note per beat, not " << out.size()); lines_.insert(say(out));
        for (size_t i = 0; i < out.size(); ++i)
        {
            const int next = out[(i + 1) % out.size()].note, d = std::abs(next - out[i].note); ++steps; jump += d; same += d == 0; big += d > 12;
            if (i % 4 == 3 && song.at(out[i].at + 0.5) != song.at(out[i].at + 1.1)) { ++changes; led += d <= 2; }
            if (i % 2 == 0) { const auto h = song.at(out[i].at); const int up = pc(out[i].note - h.root); ++strongAll; strong += up == 0 || up == h.third || up == h.fifth || up == h.seventh; }
        }
    }
    std::cout << "WALKING: " << lines_.size() << " different lines, mean step " << double(jump) / steps << " half steps, repeated " << 100.0 * same / steps << " %, over an octave " << 100.0 * big / steps << " %, leads in by a step "
              << 100.0 * led / changes << " %, chord notes on beats 1 and 3: " << 100.0 * strong / strongAll << " %\n";
    CHECK(lines_.size() > 300 && double(jump) / steps < 5.0 && same * 100 < steps * 4 && big * 100 < steps && led * 100 > changes * 80 && strong * 100 > strongAll * 85, "this does not walk well");
    PnordeBassLines::Song blues; blues.tonality = { 0, 0xab5 }; for (int k = 0; k < 12; ++k) blues.chords.push_back({ k * 4.0, 4.0, chord(std::array<int, 12> { 0, 5, 0, 0, 5, 5, 0, 0, 7, 5, 0, 7 }[static_cast<size_t>(k)], 2, 0xab5) });
    Wish w; w.idea = walking; CHECK(write(blues, w).lane.length == 96, "a twelve-bar blues in one piece"); w.idea = funk; CHECK(write(blues, w).lane.length == 96, "twelve bars of sixteenths: six at a time");
}
// Any lane, any chords, any place in the song: never two notes, never one that hangs, always the same.
static void anything()
{
    Dice dice(99); int notes = 0;
    for (int n = 0; n < 6000; ++n)
    {
        Lane lane; lane.length = 1 + dice.below(128); static constexpr double steps[] { 0.125, 0.25, 0.5, 1.0, 1.0 / 6.0, 0.375, 4.0, 0.03125 }; lane.step = steps[dice.below(8)]; lane.swing = 50 + dice.below(26); lane.lowest = dice.below(128);
        for (auto& c : lane.cells) c = dice.below(3) == 0 ? dice.below(0x3FFFFFF) : dice.below(4) == 0 ? hold : dice.below(3) == 0 ? 2 + dice.below(14) : 0;
        const Tonality song { dice.below(12), dice.below(4096) }; const double each = steps[dice.below(8)]; const int salt = dice.below(1000);
        const auto h = [&](double at) { Dice d(static_cast<std::uint64_t>(std::floor(at / each) + 100000) * 31u + static_cast<std::uint64_t>(salt)); return d.below(6) == 0 ? Harmony {} : harmonyOf(d.below(12), d.below(4096), song.scale, d.below(3) == 0 ? d.below(12) : -1); };
        const auto c = [&](double at) { return (std::floor(at / each + 1.0e-7) + 1.0) * each; };
        const double from = dice.below(3) == 0 ? -20.0 + dice.below(40) * 0.37 : 0.0, to = from + 1.0 + dice.below(12);
        const auto a = play(lane, song, from, to, 0.011 + dice.below(500) / 1000.0, h, c), b = play(lane, song, from, to, 1.0, h, c); notes += static_cast<int>(a.size());
        CHECK(a.size() == b.size(), "blocks matter: " << a.size() << " " << b.size()); if (failures > 5) return;
        if (a.size() == b.size()) for (size_t i = 0; i < a.size(); ++i) CHECK(a[i].note == b[i].note && std::abs(a[i].at - b[i].at) < 1.0e-5 && std::abs(a[i].end - b[i].end) < 1.0e-5, "blocks matter at " << a[i].at);
    }
    std::cout << notes << " notes from lanes full of anything\n";
    // jumping around in the song never leaves a note behind
    Player p; int on = 0; Lane lane; for (int i = 0; i < 16; ++i) lane.cells[static_cast<size_t>(i)] = i % 4 == 0 ? 2 : 1;
    for (int n = 0; n < 20000; ++n) { const double at = dice.below(4) == 0 ? dice.below(100000) / 7.0 : n * 0.02; p.process(lane, {}, 0.0, at, at + 0.02, [](double) { return Harmony {}; }, [](double) { return 1.0e300; }, [&](double, bool start, int, int) { on += start ? 1 : -1; CHECK(on == 0 || on == 1, "jump"); }); }
    p.stop(0.0, [&](double, bool, int, int) { --on; }); CHECK(on == 0, "a note is left");
}
int main()
{
    cells(); roots(); notes(); lines(); walkingLines(); anything();
    if (failures > 0) { std::cout << failures << " FAILURES\n"; return 1; }
    std::cout << "PASS: v0.17.0 bass line\n";
    return 0;
}
