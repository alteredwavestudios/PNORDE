// v0.9.9 RENDER tests (JUCE-free): DRAG SEQUENCE clip cleaning + file writing,
// and the new genres. The processor-level render (a copy of the
// whole PNORDE played ahead) is tested in test_juce_strum_midi.cpp.
#include "PnordeSequenceRender.h"
#include "PnordeBand.h"
#include "PnordeRelativePitch.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <cstdint>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using namespace PnordeSequenceRender;

static Event ev(double beat, int a, int b, int c, int size = 3)
{
    Event e; e.beat = beat; e.size = size;
    e.data[0] = static_cast<std::uint8_t>(a); e.data[1] = static_cast<std::uint8_t>(b); e.data[2] = static_cast<std::uint8_t>(c);
    return e;
}

// Minimal SMF reader: (tick, status, d1, d2) of every channel event + EOT tick + division.
struct Parsed { int division = 0; std::uint32_t endTick = 0; int numerator = 0, power = 0; std::uint32_t tempo = 0;
                std::vector<std::array<std::uint32_t, 4>> events; bool ok = false; };
static Parsed parse(const std::vector<std::uint8_t>& f)
{
    Parsed p;
    if (f.size() < 22 || f[0] != 'M' || f[1] != 'T' || f[2] != 'h' || f[3] != 'd') return p;
    p.division = (f[12] << 8) | f[13];
    size_t i = 22;   // after MTrk + length
    std::uint32_t tick = 0;
    int running = 0;
    while (i < f.size())
    {
        std::uint32_t delta = 0;
        while (i < f.size()) { const auto b = f[i++]; delta = (delta << 7) | (b & 0x7F); if (!(b & 0x80)) break; }
        tick += delta;
        if (i >= f.size()) return p;
        const int status = f[i];
        if (status == 0xFF)
        {
            const int type = f[i + 1];
            const int len = f[i + 2];
            if (type == 0x2F) { p.endTick = tick; p.ok = true; return p; }
            if (type == 0x51) p.tempo = (static_cast<std::uint32_t>(f[i + 3]) << 16) | (f[i + 4] << 8) | f[i + 5];
            if (type == 0x58) { p.numerator = f[i + 3]; p.power = f[i + 4]; }
            i += 3 + static_cast<size_t>(len);
            continue;
        }
        running = status; ++i;
        const int type = running & 0xF0;
        const int d1 = f[i++];
        const int d2 = type == 0xC0 || type == 0xD0 ? 0 : f[i++];
        p.events.push_back({ tick, static_cast<std::uint32_t>(running), static_cast<std::uint32_t>(d1), static_cast<std::uint32_t>(d2) });
    }
    return p;
}

static void testLengths()
{
    CHECK(lengthInQuarters(4, 0, 4, 4) == 16.0);
    CHECK(lengthInQuarters(2, 3, 4, 4) == 11.0);
    CHECK(lengthInQuarters(1, 0, 7, 8) == 3.5);
    CHECK(lengthInQuarters(3, 2, 6, 8) == 10.0);
    CHECK(lengthInQuarters(0, 1, 5, 4) == 1.0);
    CHECK(lengthInQuarters(9999, 99, 4, 4) == (maxBars * 4.0 + maxBeats));   // clamped
    CHECK(lengthInQuarters(1, 0, 4, 3) == 4.0);                               // a bad denominator counts in 4
    CHECK(describe(8, 0) == "8 bars" && describe(1, 3) == "1 bar + 3 beats" && describe(0, 2) == "2 beats");
}

static void testFinish()
{
    std::vector<Event> raw {
        ev(0.0, 0xC0, 5, 0, 2),            // program change: dropped
        ev(0.0, 0xB0, 123, 0),             // all notes off: dropped
        ev(0.0, 0x90, 60, 100),
        ev(0.5, 0x80, 60, 0),
        ev(0.5, 0x81, 61, 0),              // an off with no on (began before the clip): dropped
        ev(1.0, 0x90, 64, 90),             // still sounding at the end: closed
        ev(1.0, 0xB0, 64, 127),            // pedal down: lifted at the end
        ev(1.5, 0xE0, 0, 80),              // bent: back to centre at the end
        ev(1.5, 0xD0, 70, 0, 2),           // pressure: back to 0 at the end
        ev(4.0, 0x90, 67, 90),             // at / after the end: dropped
        ev(1.0, 0xF8, 0, 0, 1),            // clock: dropped
    };
    const auto out = finish(raw, 4.0);
    int programs = 0, modes = 0, ons = 0, offs = 0, pedalUp = 0, centre = 0, pressureZero = 0;
    for (const auto& e : out)
    {
        const int type = e.data[0] & 0xF0;
        programs += type == 0xC0;
        modes += type == 0xB0 && e.data[1] >= 120;
        ons += type == 0x90 && e.data[2] > 0;
        offs += type == 0x80;
        pedalUp += type == 0xB0 && e.data[1] == 64 && e.data[2] == 0 && e.beat == 4.0;
        centre += type == 0xE0 && e.data[1] == 0 && e.data[2] == 64 && e.beat == 4.0;
        pressureZero += type == 0xD0 && e.data[1] == 0 && e.beat == 4.0;
        CHECK(e.beat <= 4.0);
    }
    CHECK(programs == 0 && modes == 0);
    CHECK(ons == 2 && offs == 2);      // 60 ended by its own off, 64 closed at the end
    CHECK(pedalUp == 1 && centre == 1 && pressureZero == 1);
}

static void testFile()
{
    // A note that would end on its start tick gets one tick; EOT = exact length; meter + tempo written.
    std::vector<Event> events { ev(0.0, 0x90, 60, 100), ev(0.0001, 0x80, 60, 0), ev(1.0, 0x92, 62, 90), ev(1.25, 0x82, 62, 0) };
    const auto bytes = writeFile(finish(events, 3.5), 97.0, 3.5, 7, 8, "test");
    const auto p = parse(bytes);
    CHECK(p.ok);
    CHECK(p.division == ticksPerQuarter);
    CHECK(p.endTick == static_cast<std::uint32_t>(3.5 * ticksPerQuarter));
    CHECK(p.numerator == 7 && p.power == 3);
    CHECK(p.tempo == static_cast<std::uint32_t>(60000000.0 / 97.0 + 0.5));
    CHECK(p.events.size() == 4);
    if (p.events.size() == 4)
    {
        CHECK(p.events[0][0] == 0 && p.events[1][0] == 1);                    // bumped off
        CHECK(p.events[2][1] == 0x92 && p.events[2][0] == static_cast<std::uint32_t>(ticksPerQuarter));   // channel 3 kept
        CHECK(p.events[3][0] == static_cast<std::uint32_t>(1.25 * ticksPerQuarter));
    }
    // An empty render is still a valid, correctly long clip.
    const auto empty = parse(writeFile({}, 120.0, 16.0, 4, 4, "empty"));
    CHECK(empty.ok && empty.endTick == 16u * ticksPerQuarter && empty.events.empty());
}


// ---- new genres ------------------------------------------------------------------
static void testGenres()
{
    using namespace PnordeBand;
    CHECK(genreCount == 52 && PnordeFlow::genreCount == genreCount);
    CHECK(std::string(genreName(JRock)) == "J-Rock" && std::string(genreName(Disco)) == "Disco"
          && std::string(genreName(ProgRock)) == "Progressive Rock");
    CHECK(JRock == 22 && Disco == 23 && ProgRock == 24);   // appended: saved genres keep their numbers
    CHECK(Ballad == 25 && PostPunk == 26 && Ska == 27 && PsychRock == 28);   // v0.10.0
    for (int g : { int(JRock), int(Disco), int(ProgRock), int(Ballad), int(PostPunk), int(Ska), int(PsychRock) })
    {
        CHECK(progressionCount(g) == (g == PostPunk ? 13 : 14));
        for (int who = 0; who < performerCount; ++who)
            for (int prog = 0; prog < progressionCount(g); ++prog)
                for (int meter : { 0, 4 })
                {
                    Options o;
                    o.genre = g; o.performer = who; o.progression = prog; o.bars = 4; o.meter = meter;
                    o.seed = 77u + static_cast<std::uint32_t>(prog * 13 + who);
                    o.mode = chordsOnly; o.extensions = 55;
                    const auto r = generate(o);
                    CHECK(r.valid);
                    if (!r.valid) continue;
                    CHECK(!r.chords.empty());
                    const int family = PnordeStrum::pattern(r.mainPattern).family;
                    if (r.performer >= 1) CHECK(PnordeFlow::playerUses(r.performer, family));
                }
        // the grammar works for the new families too
        for (std::uint32_t seed = 1; seed <= 30; ++seed)
        {
            Options o; o.genre = g; o.progression = -2; o.bars = 8; o.seed = seed; o.mode = chordsOnly;
            const auto r = generate(o);
            CHECK(r.valid && r.grammar);
        }
    }
    CHECK(PnordeFeel::presetFor(ProgRock, 1) >= 0 && PnordeFeel::presetFor(Disco, 2) >= 0);
    CHECK(std::string(PnordeFlow::instrumentation(Disco).ensemble).find("Disco") == 0);
}

int main()
{
    testLengths();
    testGenres();
    testFinish();
    testFile();
    if (failures) { std::printf("v0.9.9 RENDER TESTS FAILED: %d\n", failures); return 1; }
    std::printf("v0.9.9 RENDER TESTS PASSED\n");
    return 0;
}
