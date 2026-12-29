// PNORDE v0.9.6 DRAG tests (pure C++17, no JUCE):
// section-tagged progressions per genre, each genre's players (register +
// note count), MY PATTERNS hardening, DRAG MIDI rendering / the .mid writer,
// and reading dropped .mid files back into chords (incl. garbage input).
#include "PnordeBand.h"
#include "PnordeMidiExport.h"
#include <cmath>
#include <cstdio>
#include <limits>
#include <set>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <string>

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

using namespace PnordeBand;
using Q = PnordeChordBuilder::Quality;

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // ---- 1. progressions: 8 section-tagged extras per genre, all valid ----------
    {
        int total = 0;
        for (int g = 0; g < genreCount; ++g)
        {
            const auto& more = extras(g);
            CHECK(more.size() == 8, "%s has 8 extras", genreName(g));
            for (const auto& p : more)
            {
                CHECK(progressionValid(p), "%s: '%s' (%s) parses", genreName(g), p.chords, p.name);
                const std::string name = p.name;
                CHECK(name.find(": ") != std::string::npos && name.find(": ") <= 12, "%s: '%s' has a section tag", genreName(g), p.name);
            }
            const int count = progressionCount(g);
            CHECK(count >= 12, "%s offers %d progressions", genreName(g), count);
            total += count;
            // The classics keep their numbers.
            int classic = 0;
            for (const auto& p : profile(g).progressions)
                if (progressionValid(p)) { CHECK(progressionAt(g, classic) == &p, "%s classic %d kept its index", genreName(g), classic); ++classic; }
            CHECK(progressionAt(g, count) == nullptr, "past the end");
        }
        CHECK(total >= 22 * 12, "library size %d", total);
        std::printf("progressions: %d across %d genres\n", total, int(genreCount));
    }

    // ---- 2. every genre x player x progression: valid, in the player's hands ---
    {
        int tried = 0, outside = 0, notes = 0, overCount = 0;
        double centreError = 0.0;
        for (int g = 0; g < genreCount; ++g)
            for (int who = guitar; who <= strings; ++who)
                for (int prog = 0; prog < progressionCount(g); ++prog)
                {
                    Options o;
                    o.genre = g; o.performer = who; o.progression = prog; o.bars = 4; o.seed = 1234u + static_cast<std::uint32_t>(prog);
                    o.mode = chordsOnly; o.extensions = 60;
                    const auto r = generate(o);
                    CHECK(r.valid, "%s / %s / %d valid", genreName(g), performerName(who), prog);
                    if (!r.valid) continue;
                    ++tried;
                    const auto h = hands(g, who);
                    CHECK(std::string(r.handRule) == h.rule, "rule shown");
                    double sum = 0; int n = 0;
                    for (const auto& c : r.chords)
                    {
                        if (c.power) continue;
                        const int extraBass = c.bass >= 0 ? 1 : 0;
                        if (c.count > h.maxNotes + extraBass) ++overCount;
                        for (int v = 0; v < c.count; ++v)
                        {
                            const int note = c.notes[static_cast<size_t>(v)];
                            ++notes; sum += note; ++n;
                            if (note < h.low - 12 || note > h.high + 7) ++outside;
                        }
                    }
                    if (n > 0) centreError += std::abs(sum / n - h.centre);
                }
        CHECK(tried >= 22 * 4 * 12, "combinations tried (%d)", tried);
        CHECK(overCount == 0, "no chord over the player's note count (%d)", overCount);
        CHECK(outside * 200 < notes, "notes well outside the player's range: %d of %d", outside, notes);
        CHECK(centreError / tried < 7.5, "average distance from the player's centre %.2f", centreError / tried);
        std::printf("hands: %d arrangements, %d notes, %d outside, centre error %.2f\n", tried, notes, outside, centreError / tried);
        CHECK(hands(Metal, guitar).maxNotes == 3 && hands(Jazz, keys).maxNotes == 5 && hands(Gospel, keys).maxNotes == 7, "genre hands");
        CHECK(hands(Pop, guitar).low == 40, "guitar low E");
    }
    // trimTo keeps the bass and the top voice.
    {
        PnordeChordBuilder::Chord c;
        const int notes[] { 36, 43, 48, 52, 55, 62 };   // C G C E G D
        for (int v = 0; v < 6; ++v) c.notes[static_cast<size_t>(v)] = notes[v];
        c.count = 6;
        trimTo(c, 0, 4);
        CHECK(c.count == 4 && c.notes[0] == 36 && c.notes[3] == 62, "trim keeps bass + top (%d: %d..%d)", c.count, c.notes[0], c.notes[3]);
        std::set<int> pcs;
        for (int v = 0; v < c.count; ++v) pcs.insert(c.notes[static_cast<size_t>(v)] % 12);
        CHECK(pcs.count(4) == 1, "the 3rd survives");
    }

    // ---- 3. MY PATTERNS hardening ----------------------------------------------
    {
        PnordeStrum::UserBank bank;
        PnordeStrum::UserSlot s;
        s.used = true; std::snprintf(s.score, sizeof(s.score), "D");
        s.swing = std::numeric_limits<float>::quiet_NaN();
        s.strumMs = std::numeric_limits<float>::infinity();
        s.family = -40; s.grid = 9999;
        bank.set(3, s);
        const auto back = bank.get(3);
        CHECK(std::isfinite(back.swing) && back.swing >= 0.5f && back.swing <= 0.75f, "NaN swing made safe (%f)", back.swing);
        CHECK(std::isfinite(back.strumMs) && back.strumMs >= 0.0f && back.strumMs <= 80.0f, "inf strum ms made safe (%f)", back.strumMs);
        CHECK(back.family >= 0 && back.family < PnordeStrum::familyCount && back.grid >= 1 && back.grid < PnordeStrum::gridCount, "family / grid clamped");
        s.swing = -std::numeric_limits<float>::infinity(); s.strumMs = std::numeric_limits<float>::quiet_NaN();
        bank.set(4, s);
        CHECK(bank.get(4).swing == 0.5f && bank.get(4).strumMs == 14.0f, "-inf / NaN -> defaults");
        CHECK(PnordeStrum::UserBank::same(bank.get(3), bank.get(3)) && !PnordeStrum::UserBank::same(bank.get(3), bank.get(5)), "same()");
    }

    // ---- 4. DRAG MIDI: the chord part as PNORDE plays it --------------------------
    {
        Options o;
        o.genre = Pop; o.performer = guitar; o.progression = 0; o.bars = 4; o.seed = 77u; o.mode = chordsOnly; o.humanise = 0;
        auto r = generate(o);
        r.humanise = 0; r.groove = 0; r.grooveDepth = 0;
        CHECK(r.valid, "pop result");
        const auto notes = PnordeMidiExport::renderChords(r, 120.0);
        CHECK(!notes.empty(), "chord notes rendered (%d)", int(notes.size()));
        const double total = 4.0 * r.bars;
        bool inRange = true, inTime = true;
        double first = 1.0e9;
        for (const auto& n : notes)
        {
            inRange &= n.note >= 0 && n.note <= 127 && n.velocity >= 1 && n.velocity <= 127;
            inTime &= n.start >= -1.0e-9 && n.start + n.length <= total + 1.0e-6 && n.length > 0.0;
            first = std::min(first, n.start);
        }
        CHECK(inRange && inTime, "notes in range and in the clip");
        CHECK(first < 0.05, "first chord starts on beat 1 (%.3f)", first);
        // Each note belongs to the chord of its slot.
        const double slotBeats = 4.0 / r.perBar;
        int foreign = 0;
        for (const auto& n : notes)
        {
            const auto s = static_cast<size_t>(std::min<double>(static_cast<double>(r.chords.size() - 1), std::floor((n.start + 1.0e-6) / slotBeats)));
            bool member = false;
            for (int v = 0; v < r.chords[s].count; ++v) member |= r.chords[s].notes[static_cast<size_t>(v)] == n.note;
            foreign += member ? 0 : 1;
        }
        CHECK(foreign == 0, "notes outside their chord: %d", foreign);
        // HUMAN + GROOVE: later, never earlier; same input = same file.
        auto human = r; human.humanise = 60; human.groove = PnordeGroove::laidBack; human.grooveDepth = 80;
        const auto a = PnordeMidiExport::renderChords(human, 120.0), b = PnordeMidiExport::renderChords(human, 120.0);
        CHECK(a.size() == b.size(), "deterministic size");
        bool same = a.size() == b.size();
        for (size_t i = 0; same && i < a.size(); ++i) same = a[i].start == b[i].start && a[i].velocity == b[i].velocity && a[i].note == b[i].note;
        CHECK(same, "deterministic notes");
        std::set<int> velocities;
        for (const auto& n : a) velocities.insert(n.velocity);
        CHECK(velocities.size() >= 4, "humanised velocities vary (%d values)", int(velocities.size()));

        // The file: a valid SMF header + reads back as the same chords.
        const auto file = PnordeMidiExport::writeFile(notes, 120.0, "test");
        CHECK(file.size() > 22 && file[0] == 'M' && file[1] == 'T' && file[2] == 'h' && file[3] == 'd' && file[9] == 0 && file[11] == 1, "SMF format 0, 1 track");
        std::printf("read back...\n");
        const auto halves = PnordeMidiExport::chordsFromFile(file);
        std::printf("read %d halves\n", int(halves.size()));
        CHECK(!halves.empty(), "reads back");
        for (size_t h = 0; h < halves.size(); ++h)
        {
            const auto slot = std::min(r.chords.size() - 1, static_cast<size_t>(h * 2.0 / slotBeats));
            std::set<int> pcs;
            for (int v = 0; v < r.chords[slot].count; ++v) pcs.insert(r.chords[slot].notes[static_cast<size_t>(v)] % 12);
            for (int pc : halves[h]) CHECK(pcs.count(pc) == 1, "half %d pc %d belongs to %s", int(h), pc, r.chords[slot].symbol.c_str());
        }
    }
    // Block chords round trip exactly (bass first).
    {
        std::vector<PnordeMidiExport::Note> block;
        const int chords[4][4] { { 48, 52, 55, 60 }, { 45, 52, 57, 60 }, { 41, 53, 57, 60 }, { 43, 55, 59, 62 } };
        for (int c = 0; c < 4; ++c)
            for (int v = 0; v < 4; ++v) block.push_back({ c * 4.0, 3.9, chords[c][v], 90 });
        const auto halves = PnordeMidiExport::chordsFromFile(PnordeMidiExport::writeFile(block, 96.0, "block"));
        CHECK(halves.size() == 8, "8 half bars (%d)", int(halves.size()));
        if (halves.size() == 8)
        {
            CHECK(halves[0].size() == 3 && halves[0][0] == 0, "C: bass C, 3 pcs");
            CHECK(halves[2].size() == 3 && halves[2][0] == 9, "Am: bass A");
            CHECK(halves[4][0] == 5 && halves[6][0] == 7, "F, G");
            CHECK(halves[1] == halves[0], "second half the same chord");
        }
        // Running status + note-on velocity 0 as note-off.
        std::vector<std::uint8_t> f { 'M','T','h','d', 0,0,0,6, 0,0, 0,1, 0x01,0xE0, 'M','T','r','k', 0,0,0,0 };
        const std::vector<std::uint8_t> body { 0x00, 0x90, 50, 100, 0x00, 53, 100, 0x00, 57, 100, 0x87, 0x40, 50, 0, 0x00, 53, 0, 0x00, 57, 0, 0x00, 0xFF, 0x2F, 0x00 };
        f[21] = static_cast<std::uint8_t>(body.size());
        f.insert(f.end(), body.begin(), body.end());
        const auto dm = PnordeMidiExport::chordsFromFile(f);
        CHECK(dm.size() == 1 && dm[0].size() == 3 && dm[0][0] == 2, "running-status Dm read (%d halves)", int(dm.size()));
    }
    // Garbage, truncated and hostile files never crash or run away.
    {
        std::uint32_t seed = 12345u;
        auto next = [&] { seed = seed * 1664525u + 1013904223u; return seed >> 24; };
        int maxHalves = 0;
        for (int round = 0; round < 3000; ++round)
        {
            std::vector<std::uint8_t> f { 'M','T','h','d', 0,0,0,6, 0,1, 0, static_cast<std::uint8_t>(1 + next() % 3), 0x01, 0xE0 };
            const int length = static_cast<int>(next() % 300);
            for (int i = 0; i < length; ++i) f.push_back(static_cast<std::uint8_t>(next()));
            if (round % 3 == 0 && f.size() > 22) { f[14] = 'M'; f[15] = 'T'; f[16] = 'r'; f[17] = 'k'; f[18] = 0xFF; f[19] = 0xFF; f[20] = 0xFF; f[21] = 0xFF; }
            const auto halves = PnordeMidiExport::chordsFromFile(f);
            maxHalves = std::max(maxHalves, static_cast<int>(halves.size()));
        }
        CHECK(maxHalves <= 16, "never more than 16 half bars (%d)", maxHalves);
        CHECK(PnordeMidiExport::chordsFromFile({}).empty() && PnordeMidiExport::chordsFromFile({ 'M', 'T' }).empty(), "empty / short");
        std::vector<std::uint8_t> smpte { 'M','T','h','d', 0,0,0,6, 0,0, 0,1, 0xE7,0x28 };
        CHECK(PnordeMidiExport::chordsFromFile(smpte).empty(), "SMPTE timing refused");
    }
    // Melody export.
    {
        Options o;
        o.genre = Jazz; o.mode = melodyOnly; o.bars = 4; o.seed = 4242u;
        const auto r = generate(o);
        CHECK(r.valid && r.hasMelody, "melody result");
        int gates = 0;
        for (int i = 0; i < r.melody.length; ++i) gates += r.melody.gates[static_cast<size_t>(i)] ? 1 : 0;
        const auto m = PnordeMidiExport::renderMelody(r);
        CHECK(static_cast<int>(m.size()) == gates && gates > 0, "one MIDI note per melody gate (%d / %d)", int(m.size()), gates);
        bool ok = true;
        for (const auto& n : m) ok &= n.note >= 48 && n.note <= 108 && n.length > 0.0;
        CHECK(ok, "melody register");
        CHECK(PnordeMidiExport::writeFile(m, 140.0, "melody").size() > 30, "melody file");
    }
    // ---- 5. slot text the panel writes parses -----------------------------------
    {
        for (const char* text : { "C | - G | Am F | G", "Dm7(9,11) G7(9,13) | Cmaj7", "F#m7b5 B7 | Em", "C5 | Bb5 F5" })
        {
            const auto p = user::parse(text, 0);
            CHECK(p.ok, "'%s' parses (%s)", text, p.error.c_str());
        }
        std::string why;
        const auto t = user::parseName(user::nameOf(2, int(Q::Minor7), PnordeChordExtensions::bit(PnordeChordExtensions::Tension::Nine), -1), 0, why);
        CHECK(t.ok && why.empty() && t.quality == int(Q::Minor7), "menu-built names parse");
    }

    if (failures == 0) std::printf("PNORDE v0.9.6 DRAG tests passed\n");
    return failures == 0 ? 0 : 1;
}
