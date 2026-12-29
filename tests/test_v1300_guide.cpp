// v0.13.0 without JUCE: the preview tape (PnordeHearLoop.h), the tape made from a real
// progression (PnordeMidiExport.h), the shapes and inversions of one chord, the plain
// words of the VOICES page and the rhythm you choose for one chord.
#include "../Source/PnordeMidiExport.h"
#include "../Source/PnordeProgression.h"
#include "../Source/PnordeTuningOutput.h"
#include "../Source/PnordeVoiceLeading.h"
#include <cstdio>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <string>

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++failures; std::printf("FAIL line %d: %s  ", __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

namespace H = PnordeHearLoop;
namespace M = PnordeMidiExport;

// Plays a tape in blocks of random length and writes down everything that comes out.
struct Heard { double at; H::Event e; };
struct Listener
{
    H::Player player;
    std::mt19937 dice { 7 };
    double now = 0.0;
    std::vector<Heard> heard;
    std::map<std::pair<int, int>, int> on;
    void run(double beats, double song = -1.0)
    {
        const double end = now + beats;
        while (now < end - 1.0e-9)
        {
            const double block = std::min(end - now, 0.004 + 0.03 * (dice() % 1000) / 1000.0);
            player.process(block, song < 0.0 ? -1.0 : song, [&](double offset, const H::Event& e)
            {
                CHECK(offset >= -1.0e-9 && offset <= block + 1.0e-9, "offset %f of %f", offset, block);
                heard.push_back({ now + offset, e });
                if (e.code < 128)
                {
                    auto& n = on[{ e.part, e.code }];
                    n += e.on ? 1 : -1;
                    CHECK(n == 0 || n == 1, "note %d is on %d times", e.code, n);
                }
            });
            now += block;
            if (song >= 0.0) song += block;
        }
    }
    bool rings(int note, int part = 0) const { const auto it = on.find({ part, note }); return it != on.end() && it->second > 0; }
    int sounding() const { int n = 0; for (const auto& [key, v] : on) n += v; return n; }
    int starts() const { int n = 0; for (const auto& h : heard) n += h.e.code < 128 && h.e.on; return n; }
};

static H::Loop scaleTape()
{
    H::Loop l; l.length = 4.0; l.barBeats = 4.0;
    for (int i = 0; i < 4; ++i) { l.add(i, true, 60 + i, 90); l.add(i + 1.0, false, 60 + i, 0); }
    return l;
}
static void tape()
{
    {   // Every note starts when it should, round and round, and nothing hangs at the end.
        Listener l;
        l.run(1.0); CHECK(l.heard.empty(), "nothing before start");
        l.player.start(scaleTape()); l.run(9.0);
        std::vector<Heard> starts;
        for (const auto& h : l.heard) if (h.e.on) starts.push_back(h);
        CHECK(starts.size() == 9, "9 beats = 9 notes, got %d", int(starts.size()));
        for (size_t i = 0; i < starts.size(); ++i)
            CHECK(std::abs(starts[i].at - 1.0 - double(i)) < 1.0e-6 && starts[i].e.code == 60 + int(i % 4), "note %d at %f", int(i), starts[i].at);
        CHECK(l.sounding() == 1 && l.player.playing(), "one note is on");
        CHECK(l.player.beat() > 0.9 && l.player.beat() < 1.1, "where it is: %f", l.player.beat());
        l.player.stop(); l.run(0.1);
        CHECK(l.sounding() == 0 && l.player.beat() < 0.0 && !l.player.busyNow(), "silent after stop");
    }
    {   // From the middle; then a new tape while it plays.
        Listener l;
        l.player.start(scaleTape(), 2.0); l.run(0.5);
        CHECK(l.starts() == 1 && l.heard.front().e.code == 62, "starts at beat 3");
        auto same = scaleTape(); same.events[4].value = 50;
        l.player.replace(same); l.run(0.25);
        CHECK(l.starts() == 1 && l.sounding() == 1, "the same note goes on ringing");
        H::Loop other; other.length = 4.0; other.add(0.0, true, 40, 80); other.add(4.0, false, 40, 0);
        l.player.replace(other); l.run(0.1);
        CHECK(l.starts() == 2 && !l.rings(62) && l.rings(40), "another note takes over at once");
        l.player.replace({}); l.run(0.1);
        CHECK(l.sounding() == 0 && !l.player.playing(), "an empty tape = stop");
    }
    {   // Once only.
        Listener l; auto once = scaleTape(); once.again = false;
        l.player.start(once); l.run(6.0);
        CHECK(l.starts() == 4 && l.sounding() == 0 && !l.player.playing(), "plays once, %d", l.starts());
    }
    {   // In time with the song: it joins in the middle of a bar, with the note that belongs there.
        Listener l;
        l.player.start(scaleTape()); l.run(4.0, 17.5);                 // the song is at beat 2 and a half of its fifth bar
        CHECK(!l.heard.empty() && l.heard.front().e.code == 61, "joins with the second note, got %d", l.heard.front().e.code);
        CHECK(std::abs(l.heard[1].at - 0.5) < 1.0e-6 || std::abs(l.heard[2].at - 0.5) < 1.0e-6, "next note on the song's beat 3");
        l.heard.clear(); l.run(2.0, 40.0);                               // the song jumps
        const bool jumped = std::any_of(l.heard.begin(), l.heard.end(), [](const Heard& h) { return h.e.on && h.e.code == 60; });
        CHECK(jumped, "follows a jump");
        l.player.stop(); l.run(0.1); CHECK(l.sounding() == 0, "nothing hangs");
    }
    {   // The same moment, written a hair apart: the old note must not cut the new one.
        H::Loop l; l.length = 2.0;
        l.add(0.0, true, 60, 90); l.add(1.0 + 1.0e-13, false, 60, 0); l.add(1.0, true, 60, 90); l.add(2.0, false, 60, 0);
        Listener p; p.player.start(l); p.run(1.5);
        CHECK(p.sounding() == 1, "the second note rings");
    }
    {   // The song jumps in the middle of a slide: the voice that rings on goes back in tune.
        H::Loop l; l.length = 8.0; l.barBeats = 4.0;
        l.add(0.0, true, 60, 90); l.add(1.0, true, H::slideCode + 60, 7000); l.add(3.0, true, H::slideCode + 60, 8192); l.add(8.0, false, 60, 0);
        Listener p; p.player.start(l); p.run(2.0, 16.0); p.run(0.5, 21.0);
        int bend = 0; for (const auto& h : p.heard) if (h.e.code == H::slideCode + 60) bend = h.e.value;
        CHECK(p.sounding() == 1 && p.starts() == 1 && bend == 8192, "it is still bent: %d", bend);
    }
    {   // Bend, slides and pedal go back to rest.
        H::Loop l; l.length = 4.0;
        l.add(0.0, true, H::pedalCode, 127); l.add(0.0, true, H::bendCode, 9000); l.add(0.0, true, H::slideCode + 60, 7000); l.add(0.0, true, 60, 90);
        Listener p; p.player.start(l); p.run(0.5); p.player.stop(); p.run(0.1);
        std::map<int, int> last;
        for (const auto& h : p.heard) last[h.e.code] = h.e.code < 128 ? int(h.e.on) : h.e.value;
        CHECK(last[H::pedalCode] == 0 && last[H::bendCode] == 8192 && last[H::slideCode + 60] == 8192 && last[60] == 0, "everything at rest");
    }
}
// The tape of a real progression says the same as the .mid file.
static void progressions()
{
    int melodies = 0, checked = 0;
    for (int g = 0; g < PnordeBand::genreCount; ++g)
        for (int m : { 0, 1, 2, 4 })
        {
            PnordeBand::Options o;
            o.genre = g; o.meter = m; o.bars = 4; o.seed = 77u + unsigned(g); o.mode = g % 2 == 0 ? PnordeBand::chordsOnly : PnordeBand::chordsAndMelody;
            const auto r = PnordeBand::generate(o);
            CHECK(r.valid, "%s", PnordeBand::genreName(g)); if (!r.valid) continue;
            const auto file = M::renderChords(r, 110.0);
            const auto tape = M::hearLoop(r, 110.0, {}, true, false);
            const auto both = M::hearLoop(r, 110.0, {});
            CHECK(std::abs(tape.length - double(r.chords.size()) * M::slotBeatsOf(r)) < 1.0e-9, "length");
            std::multiset<std::pair<long long, int>> a, b;
            for (const auto& n : file) a.insert({ std::llround(n.start * 10000.0), n.note });
            for (const auto& e : tape.events) if (e.code < 128 && e.on) b.insert({ std::llround(e.beat * 10000.0), e.code });
            CHECK(a == b, "%s meter %d: %d notes in the file, %d on the tape", PnordeBand::genreName(g), m, int(a.size()), int(b.size()));
            int tune = 0;
            for (const auto& e : both.events) tune += e.part == H::melodyPart && e.on && e.code < 128;
            if (r.hasMelody) { CHECK(tune > 0, "%s: a melody", PnordeBand::genreName(g)); ++melodies; } else CHECK(tune == 0, "no melody");
            // Play it twice through: every note that starts also ends.
            Listener l; l.player.start(both); l.run(both.length * 2.0 + 0.5); l.player.stop(); l.run(0.05);
            CHECK(l.sounding() == 0, "%s: %d notes hang", PnordeBand::genreName(g), l.sounding());
            // Every stroke of the picture lies in the piece.
            const auto marks = H::strokes(tape);
            CHECK(!marks.empty(), "%s: strokes", PnordeBand::genreName(g));
            for (const auto& s : marks) CHECK(s.beat >= -0.01 && s.beat < tape.length && s.velocity > 0 && s.notes > 0, "stroke at %f", s.beat);
            ++checked;
        }
    CHECK(checked >= 100 && melodies > 20, "%d checked, %d melodies", checked, melodies);
    {   // Ropes: the whole chord slides in. One bend for all on a plain synth, one slide per note with MPE.
        PnordeBand::Options o; o.genre = PnordeBand::Pop; o.bars = 4; o.seed = 5;
        auto r = PnordeBand::generate(o);
        CHECK(r.chords.size() >= 2, "chords");
        for (int i = 0; i < r.chords[1].count; ++i) r.chords[1].slideFrom[size_t(i)] = -2;
        r.chords[1].held = false;
        for (const bool mpe : { false, true })
        {
            M::Playing how; how.noteBends = mpe; how.bendRange = mpe ? 48 : 12;
            const auto loop = M::hearLoop(r, 100.0, how);
            int whole = 0, single = 0, deepest = 8192;
            for (const auto& e : loop.events)
            {
                if (e.code == H::bendCode) { ++whole; deepest = std::min(deepest, e.value); }
                single += e.code >= H::slideCode && e.code < H::slideCode + 128;
            }
            CHECK(mpe ? whole == 0 && single > 4 : whole > 4 && single == 0, "mpe %d: %d bends, %d slides", int(mpe), whole, single);
            if (!mpe) CHECK(std::abs(deepest - (8192 - 2 * 8192 / 12)) < 8, "two semitones of a 12 semitone bend: %d", deepest);
        }
    }
    // A strummed pattern shows its down and up strokes.
    PnordeBand::Options o; o.genre = PnordeBand::Pop; o.performer = PnordeBand::guitar; o.humanise = 0;
    const auto r = PnordeBand::generate(o);
    const int chord[] { 40, 47, 52, 56, 59, 64 };
    int down = 0, up = 0;
    for (int k = 0; k < PnordeStrum::libraryCount(); ++k)
    {
        const int i = PnordeStrum::libraryIndex(k);
        const auto loop = M::patternLoop(r, chord, 6, PnordeStrum::pack(i, -1), 2, 120.0, {});
        CHECK(!loop.empty(), "pattern %d", i);
        const double bar = PnordeMeter::barBeats(PnordeFlow::barAlone(i, r.meter, false));      // v0.25.0: its own bars, when it is in another time signature
        CHECK(std::abs(loop.length - 2.0 * bar) < 1.0e-9, "two bars");
        for (const auto& s : H::strokes(loop)) { down += s.direction > 0; up += s.direction < 0; }
        Listener l; l.player.start(loop); l.run(loop.length * 1.5); l.player.stop(); l.run(0.05);
        CHECK(l.sounding() == 0 && l.starts() > 0, "pattern %s", PnordeStrum::pattern(i).name);
    }
    CHECK(down > 50 && up > 20, "%d down, %d up", down, up);
    // Chords without a rhythm.
    const std::vector<M::Held> held { { { 60, 64, 67 }, 3, 4.0 }, { { 60, 65, 69 }, 3, 2.0 } };
    const auto plain = M::plainLoop(held, 4.0, false);
    Listener l; l.player.start(plain); l.run(7.0);
    CHECK(l.starts() == 6 && l.sounding() == 0 && !l.player.playing() && std::abs(plain.length - 6.0) < 1.0e-9, "plain chords");
}

// One chord, every shape: only its own notes, every inversion, sorted by how well it fits.
static void shapesOfOneChord()
{
    namespace V = PnordeVoiceLeading;
    const auto& kinds = PnordeTheory::kinds();
    int lists = 0, all = 0;
    for (int player = PnordeBand::guitar; player < PnordeBand::performerCount; ++player)
    {
        const V::Player who { player, PnordeBand::Pop, 0, -1 };
        for (size_t k = 0; k < kinds.size(); k += player == PnordeBand::guitar || player == PnordeBand::piano ? 1 : 3)
            for (int root : { 0, 7 })
            {
                const auto chord = PnordeTheory::chordOf(kinds[k], root);
                const auto before = V::candidates(PnordeTheory::chordOf(kinds[0], 5), who), after = V::candidates(PnordeTheory::chordOf(kinds[1], 9), who);
                if (before.empty() || after.empty()) continue;
                const auto list = V::shapes(chord, who, &before[0], &after[0]);
                CHECK(!list.empty(), "player %d, %s", player, kinds[k].label);
                ++lists; all += static_cast<int>(list.size());
                double last = -1.0e9;
                for (const auto& s : list)
                {
                    CHECK(!s.name.empty() && s.lowest >= 0 && s.lowest <= 4 && s.rating >= 0 && s.rating <= 2, "%s", s.name.c_str());
                    CHECK(s.price >= last - 1.0e-9, "best first"); last = s.price;
                    for (int i = 0; i < s.voicing.count; ++i) CHECK(PnordeTheory::notesOf(chord) >> PnordeTheory::pc(s.voicing.notes[static_cast<size_t>(i)]) & 1, "player %d: a foreign note in %s", player, kinds[k].label);
                }
            }
    }
    CHECK(lists > 150 && all / lists >= 6, "%d lists, %d shapes each", lists, all / std::max(1, lists));
    // Every inversion of a triad and of a seventh chord, on the piano and on the guitar.
    for (int player : { int(PnordeBand::piano), int(PnordeBand::synth), int(PnordeBand::guitar) })
        for (int kind : { 0, 1 })
        {
            const V::Player who { player, PnordeBand::Pop, 0, -1 };
            std::set<int> lowest;
            for (const auto& s : V::shapes(PnordeTheory::chordOf(kinds[static_cast<size_t>(kind)], 0), who, nullptr, nullptr)) lowest.insert(s.lowest);
            CHECK(lowest.count(0) && lowest.count(1) && lowest.count(2), "player %d, %s: root, third and fifth at the bottom", player, kinds[static_cast<size_t>(kind)].label);
        }
    {   // up and down, one shape at a time
        const V::Player who { PnordeBand::piano, PnordeBand::Pop, 0, -1 };
        const auto list = V::shapes(PnordeTheory::chordOf(kinds[0], 0), who, nullptr, nullptr);
        auto now = list[0].voicing;
        int climbs = 0;
        for (int at = V::neighbourShape(list, now, 1); at >= 0 && climbs < 60; at = V::neighbourShape(list, now, 1)) { now = list[static_cast<size_t>(at)].voicing; ++climbs; }
        CHECK(climbs >= 3 && climbs < 60, "up %d times", climbs);
        int falls = 0;
        for (int at = V::neighbourShape(list, now, -1); at >= 0 && falls < 60; at = V::neighbourShape(list, now, -1)) { now = list[static_cast<size_t>(at)].voicing; ++falls; }
        CHECK(falls >= climbs, "and all the way down again: %d", falls);
    }
    {   // voice leading saves steps: this is what the explanation on the VOICES page shows
        PnordeProgression::Progression p;
        for (const auto& [kind, root] : { std::pair { 0, 0 }, { 1, 9 }, { 0, 5 }, { 0, 7 } }) p.add(PnordeTheory::chordOf(kinds[static_cast<size_t>(kind)], root), 4, 4);
        const V::Player who { PnordeBand::piano, PnordeBand::Pop, 0, -1 };
        std::vector<V::Voicing> plain;
        for (const auto& b : p.blocks) { const int root = 48 + b.chord.root; const int third = b.chord.quality == int(PnordeChordBuilder::Quality::Minor) ? 3 : 4; const int notes[] { root, root + third, root + 7 }; plain.push_back(V::ownNotes(notes, 3, who)); }
        const auto ways = V::variations(p, who);
        CHECK(!ways.empty() && V::journey(ways[0].chords, true) < V::journey(plain, true), "%d half steps instead of %d", ways.empty() ? 0 : V::journey(ways[0].chords, true), V::journey(plain, true));
    }
}
// Notes are named as a musician would write them, and the pictures agree with the lists.
static void noteNames()
{
    const auto& kinds = PnordeTheory::kinds();
    const auto name = [&](size_t kind, int root, int note) { return PnordeTheory::spell(PnordeTheory::chordOf(kinds[kind], root), note); };
    CHECK(name(0, 4, 8) == "G\xe2\x99\xaf" && name(0, 9, 1) == "C\xe2\x99\xaf" && name(0, 5, 9) == "A" && name(1, 0, 3) == "E\xe2\x99\xad" && name(1, 7, 10) == "B\xe2\x99\xad", "E: G#, A: C#, F: A, Cm: Eb, Gm: Bb");
    CHECK(name(0, 2, 6) == "F\xe2\x99\xaf" && name(0, 11, 3) == "D\xe2\x99\xaf" && name(1, 1, 4) == "E", "D: F#, B: D#, and no F flat in Dbm");
    int differ = 0, all = 0;
    for (size_t k = 0; k < kinds.size(); ++k)
        for (int root = 0; root < 12; ++root)
        {
            const auto c = PnordeTheory::chordOf(kinds[k], root);
            CHECK(PnordeTheory::spell(c, root) == PnordeChordBuilder::rootName(root), "the root keeps its name");
            std::vector<int> midi; for (int n : PnordeTheory::listNotes(PnordeTheory::notesOf(c), root)) midi.push_back(60 + n);
            const auto guess = PnordeChordDiagram::Spelling::of(midi);         // pictures in windows that only know the notes
            for (int m : midi)
            {
                const auto word = PnordeTheory::spell(c, m);
                CHECK(!word.empty() && word != "E\xe2\x99\xaf" && word != "F\xe2\x99\xad" && word != "B\xe2\x99\xaf" && word != "C\xe2\x99\xad", "easy to read: %s", word.c_str());
                ++all; differ += word.substr(0, 1) != guess.name(m, false).substr(0, 1);
            }
        }
    CHECK(differ * 10 < all, "the guess is right in more than nine of ten cases: %d of %d differ", differ, all);
}
// A rhythm this player can never play.
// A rhythm this player can never play.
static int foreign(int player)
{
    for (int k = 0; k < PnordeStrum::libraryCount(); ++k) if (const int i = PnordeStrum::libraryIndex(k); !PnordeFlow::playerUses(player, PnordeStrum::pattern(i).family)) return i;
    return 0;
}
// A rhythm for one chord: in the text of the project, in the result, and only where it can be played.
static void strumPerChord()
{
    using P = PnordeProgression::Progression;
    CHECK(P::decode("0,0,0,0,-1,4,,;9,1,0,0,-1,4,,").encode() == P::decode(P::decode("0,0,0,0,-1,4,,;9,1,0,0,-1,4,,").encode()).encode(), "projects from v0.12.0");
    auto p = P::decode("0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,");
    p.blocks[1].rhythm = 3; p.blocks[2].rhythm = 1;
    CHECK(P::decode(p.encode()).encode() == p.encode() && P::decode(p.encode()).blocks[1].rhythm == 3, "%s", p.encode().c_str());
    for (int player = PnordeBand::guitar; player < PnordeBand::performerCount; ++player)
        for (int meter = 0; meter < PnordeMeter::count; ++meter)
        {
            PnordeBand::Options o; o.genre = PnordeBand::Pop; o.performer = player; o.meter = meter; o.seed = 5; o.complexity = 60; o.mode = PnordeBand::chordsOnly;
            int own = -1;
            const auto plain = [&] { o.blocks = p.forGenerator(); return PnordeBand::generate(o); }();
            for (int k = 0; k < PnordeStrum::libraryCount(); ++k)
                if (const int i = PnordeStrum::libraryIndex(k); PnordeFlow::usable(i, player, meter) && i != plain.mainPattern && i != plain.fillPattern && i != plain.variationPattern) own = i;
            if (own < 0) continue;
            auto q = p; q.blocks[0].rhythm = PnordeBand::ownRhythm + own; q.blocks[3].rhythm = PnordeBand::ownRhythm + foreign(player);
            o.blocks = q.forGenerator();
            const auto r = PnordeBand::generate(o);
            CHECK(r.valid, "player %d meter %d", player, meter);
            int block = -1;
            for (size_t s = 0; s < r.chords.size(); ++s)
            {
                const auto& c = r.chords[s];
                if (!c.held || s == 0) ++block;
                const int pattern = PnordeStrum::patternOf(c.strumPacked);
                if (block == 0) CHECK(pattern == own && c.role == 3, "player %d meter %d: its own", player, meter);
                if (block == 1) CHECK(pattern == r.fillPattern && c.role == 2, "FILL");
                if (block == 2) CHECK(pattern == r.mainPattern && c.role == 0, "MAIN");
                CHECK(PnordeFlow::usable(pattern, player, meter), "player %d meter %d slot %d: %s", player, meter, int(s), PnordeStrum::pattern(pattern).name);
            }
            CHECK(PnordeStrum::patternOf(PnordeBand::packedFor(r, 0, r.mainPattern)) == r.mainPattern, "the cell of MAIN");
            for (const auto& c : r.chords) if (c.role < 3) CHECK(c.strumPacked == PnordeBand::packedFor(r, c.role, c.role == 2 ? r.fillPattern : c.role == 1 ? r.variationPattern : r.mainPattern), "the pictures show what is played");
        }
}

// ---- EXPRESS --------------------------------------------------------------------------------------
namespace tone = PnordeTuningOutput;
static double at(const tone::Express& e, int rank, int count, double beat, double from = 0.0) { return tone::shape(e, rank, count, beat, from, 77u); }

static void expressMovements()
{
    std::set<std::string> names;
    for (int m = 0; m < tone::motionCount; ++m)
    {
        CHECK(names.insert(tone::motionName(m)).second && std::string(tone::motionAbout(m)).size() > 20, "motion %d has a name and a sentence", m);
        for (int rate = 0; rate < tone::rateCount; ++rate)
            for (int spread : { 0, 50, 100 })
                for (int restart = 0; restart < 2; ++restart)
                {
                    tone::Express e; e.depth = 100; e.motion = m; e.rate = rate; e.spread = spread; e.restart = restart != 0;
                    const double period = tone::rateBeats(rate);
                    const bool smooth = m != tone::pulse && m != tone::pump;
                    for (int count : { 1, 4 })
                        for (int rank = 0; rank < count; ++rank)
                        {
                            double last = at(e, rank, count, 0.0), most = 0.0;
                            bool inside = true;
                            for (int i = 0; i <= 900; ++i)
                            {
                                const double beat = period * i / 300.0, v = at(e, rank, count, beat);
                                inside = inside && v >= 0.0 && v <= 1.0;
                                most = std::max(most, std::abs(v - last)); last = v;
                            }
                            CHECK(inside, "%s stays between 0 and 1", tone::motionName(m));
                            CHECK(!smooth || most < (m == tone::shimmer || m == tone::heartbeat ? 0.06 : m == tone::steps ? 0.08 : 0.04), "%s has no jumps: %f", tone::motionName(m), most);
                            // RESTART: only the time since the note began counts
                            if (e.restart)
                                for (double b : { 0.1, 0.9, 2.3, 7.7 })
                                    CHECK(std::abs(at(e, rank, count, 3.0 + b, 3.0) - at(e, rank, count, 400.25 + b, 400.25)) < 1.0e-6, "%s begins again with every chord", tone::motionName(m));
                        }
                }
    }
    tone::Express e; e.depth = 100; e.rate = 2; e.spread = 100;            // one round = one bar
    e.motion = tone::fade;
    CHECK(at(e, 0, 4, 0.0) == 1.0 && at(e, 0, 4, 4.0) == 0.0 && at(e, 3, 4, 2.0) == 1.0 && at(e, 3, 4, 6.0) == 0.0, "FADE: full, then gone, the high notes later");
    e.motion = tone::swell;
    CHECK(at(e, 0, 4, 0.0) == 0.0 && at(e, 0, 4, 4.0) == 1.0, "SWELL grows");
    e.motion = tone::pump;
    CHECK(at(e, 1, 4, 0.0) == 0.0 && at(e, 1, 4, 3.99) == 1.0 && at(e, 1, 4, 4.0) == 0.0, "PUMP: down on the beat, back before the next one");
    e.motion = tone::ripple;
    double before = -1.0;
    for (int rank = 0; rank < 4; ++rank)
    {
        double best = 0.0, when = 0.0;
        for (int i = 0; i < 400; ++i) if (const double v = at(e, rank, 4, i * 0.01); v > best) { best = v; when = i * 0.01; }
        CHECK(best > 0.99 && when > before, "RIPPLE: the wave reaches note %d after the one below it (%f)", rank, when);
        before = when;
    }
    e.motion = tone::heartbeat; e.spread = 0;
    int bumps = 0;
    for (int i = 1; i < 399; ++i) bumps += at(e, 0, 1, i * 0.01) > at(e, 0, 1, (i - 1) * 0.01) && at(e, 0, 1, i * 0.01) >= at(e, 0, 1, (i + 1) * 0.01) ? 1 : 0;
    CHECK(bumps == 2, "HEARTBEAT: two bumps in a round, not %d", bumps);
    e.motion = tone::steps; e.spread = 100;
    std::set<int> levels;
    for (int i = 0; i < 16; ++i) levels.insert(int(at(e, 2, 4, i * 4.0 + 3.0) * 100.0));
    CHECK(levels.size() > 10, "STEPS: a new level every round (%d of 16)", int(levels.size()));
}

struct Sent { int kind, channel, a, b; };
static void expressController()
{
    using R = tone::Router;
    for (int cc = 0; cc < 128; ++cc) CHECK(tone::restingValue(cc) >= 0 && tone::restingValue(cc) <= 127, "cc %d", cc);
    CHECK(!tone::usableController(0) && !tone::usableController(64) && !tone::usableController(6) && !tone::usableController(100) && !tone::usableController(123), "controllers with a job of their own stay alone");
    for (int i = 0; i < tone::alsoCount; ++i) CHECK(tone::usableController(tone::also(i).cc), "%s", tone::also(i).name);
    for (int mode = 0; mode < tone::modeCount; ++mode)
    {
        std::vector<Sent> sent;
        const auto out = [&](int kind, int channel, int a, int b, int) { sent.push_back({ kind, channel, a, b }); };
        const auto values = [&] { std::vector<int> v; for (const auto& s : sent) if (s.kind == R::controllerMsg && s.a == 11) { CHECK(s.channel == (mode == tone::mpe ? 1 : 5), "%s: channel %d", tone::modeName(mode), s.channel); v.push_back(s.b); } return v; };
        R r; R::Settings s; s.mode = mode; s.express.depth = 100; s.express.motion = tone::swell; s.express.rate = 3; s.express.spread = 0; s.express.cc = 11;
        r.configure(s);
        const int chord[] { 60, 64, 67 };
        r.setChord(0, chord, 3);
        for (int n : chord) r.noteOn(0, 5, n, 100, 0, 8.0, out);
        size_t cc = sent.size(), on = sent.size();
        for (size_t i = 0; i < sent.size(); ++i) { if (sent[i].kind == R::controllerMsg && sent[i].a == 11) cc = std::min(cc, i); if (sent[i].kind == R::noteOnMsg) on = std::min(on, i); }
        CHECK(cc < on && values().size() == 1 && values()[0] == 0, "%s: the volume is down before the first note sounds", tone::modeName(mode));
        for (int i = 1; i <= 100; ++i) r.tick(8.0 + i * 0.02, 64, 0, out);
        auto v = values();
        CHECK(v.back() == 127 && std::is_sorted(v.begin(), v.end()) && std::adjacent_find(v.begin(), v.end()) == v.end(), "%s: it grows, and nothing is sent twice", tone::modeName(mode));
        for (int n : chord) r.noteOff(0, 5, n, 0, out);
        // another chord: down again; then a long rest: back to its place
        sent.clear();
        for (int n : chord) r.noteOn(0, 5, n, 100, 0, 10.0, out);
        r.tick(10.5, 64, 0, out);
        for (int n : chord) r.noteOff(0, 5, n, 0, out);
        CHECK(values().size() == 2 && values().back() == 32, "%s: a quarter of the way", tone::modeName(mode));
        for (double b = 10.52; b < 14.4; b += 0.02) r.tick(b, 64, 0, out);
        CHECK(values().size() == 2, "%s: it waits while the chord rings out", tone::modeName(mode));
        r.tick(15.0, 64, 0, out); r.tick(16.0, 64, 0, out);
        CHECK(values().size() == 3 && values().back() == 127, "%s: back to rest, once", tone::modeName(mode));
        // switched off while it is somewhere else
        for (int n : chord) r.noteOn(0, 5, n, 100, 0, 20.0, out);
        sent.clear();
        s.express.depth = 0; r.configure(s);
        CHECK(r.alsoLeft(), "%s: wants to go home", tone::modeName(mode));
        r.restAlso(0, out);
        CHECK(values().size() == 1 && values()[0] == 127 && !r.alsoLeft(), "%s: EXPRESS off = volume back", tone::modeName(mode));
        sent.clear(); r.tick(20.5, 64, 0, out); CHECK(values().empty(), "%s: and it stays quiet", tone::modeName(mode));
    }
    // plain KEYS: the keys that are held together are the chord, so SPREAD can tell them apart
    std::vector<Sent> sent;
    const auto out = [&](int kind, int channel, int a, int b, int) { sent.push_back({ kind, channel, a, b }); };
    R r; R::Settings s; s.mode = tone::polyAT; s.express.depth = 100; s.express.spread = 100; r.configure(s);
    for (int n : { 72, 60, 65 }) r.noteOn(3, 1, n, 100, 0, 0.0, out);
    r.tick(0.1, 64, 0, out);
    std::map<int, int> pressed;
    for (const auto& x : sent) if (x.kind == R::polyPressureMsg) pressed[x.a] = x.b;
    CHECK(pressed[60] == 0 || pressed.count(60) == 0, "the lowest key"); CHECK(pressed[65] == 64 && pressed[72] == 127, "low %d middle %d high %d", pressed[60], pressed[65], pressed[72]);
    r.noteOff(3, 1, 72, 0, out); sent.clear(); r.tick(0.2, 64, 0, out);
    for (const auto& x : sent) if (x.kind == R::polyPressureMsg) pressed[x.a] = x.b;
    CHECK(pressed[65] == 127, "now 65 is the top (%d)", pressed[65]);
    // the song jumps back (a loop): a held note goes on growing, it does not start again
    s.express.motion = tone::swell; s.express.rate = 2; s.express.spread = 0; r.configure(s);
    r.allOff(-1, 0, out); sent.clear(); pressed.clear();
    r.noteOn(3, 1, 60, 100, 0, 6.0, out);
    for (double b = 6.0; b < 8.0; b += 0.02) r.tick(b, 64, 0, out);
    const auto last = [&] { int v = -1; for (const auto& x : sent) if (x.kind == R::polyPressureMsg) v = x.b; return v; };
    const int half = last(); CHECK(half > 55 && half < 66, "half way: %d", half);
    for (double b = 4.0; b < 5.0; b += 0.02) r.tick(b, 64, 0, out);
    CHECK(last() > half + 25 && last() < half + 36, "after the loop it went on: %d -> %d", half, last());
}

int main()
{
    expressMovements();
    expressController();
    tape();
    progressions();
    noteNames();
    shapesOfOneChord();
    strumPerChord();
    if (failures) { std::printf("%d failures\n", failures); return 1; }
    std::cout << "PASS v0.13.0: preview tape, strum marks, shapes of one chord, strum per chord, EXPRESS\n";
    return 0;
}
