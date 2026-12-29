// PNORDE v0.9.8 FLOW tests (pure C++17, no JUCE):
// the bigger library and its numbering, instrument-locked players, density
// flow, meters, hand offsets, the THIS SONG playback fix, DRAG MIDI controls
// and dropped-file parts.
#include "PnordeBand.h"
#include "PnordeMidiExport.h"
#include "PnordeStrumEdit.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <initializer_list>

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; if (failures < 40) { std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } } while (0)

struct Ev { double at; bool on; int note; int value; };
static std::vector<Ev> perform(PnordeStrum::Performer::Setup s, double until)
{
    PnordeStrum::Performer p;
    std::vector<Ev> out;
    auto emit = [&](double at, bool on, int note, int value) { out.push_back({ at, on, note, value }); };
    p.begin(s);
    p.fire(s.start, emit);
    for (int guard = 0; guard < 20000; ++guard)
    {
        const double t = p.nextTime();
        if (t > until) break;
        p.fire(t, emit);
    }
    p.stop(until, emit);
    return out;
}
static const int four[4] { 48, 55, 60, 64 };
static PnordeStrum::Performer::Setup setupFor(int pattern, double grid)
{
    PnordeStrum::Performer::Setup s;
    s.notes = four; s.count = 4; s.velocity = 90; s.patternIndex = pattern;
    s.grid = grid; s.swing = 0.5; s.origin = 0.0; s.stepEnd = 64.0;
    s.strumBeatsPerMs = 120.0 / 60000.0; s.strumSpeed = 1.0f; s.start = 0.0; s.end = 64.0; s.gate = 0.9f;
    s.humanise = 0; s.seed = 77u; s.driftSeed = 0x50d0u;
    return s;
}

int main()
{
    using namespace PnordeStrum;
    // ---- 1. library + numbering --------------------------------------------------
    {
        CHECK(classicCount == 218 && libraryCount() == 394, "394 patterns, 218 of them from before v0.14.0 (%d)", libraryCount());
        std::set<int> indices;
        for (int k = 0; k < libraryCount(); ++k)
        {
            const int i = libraryIndex(k);
            const auto& p = pattern(i);
            indices.insert(i);
            CHECK(libraryPosition(i) == k && isLibrary(i) && !isEditable(i), "position %d <-> index %d", k, i);
            CHECK(i < userFirst || i >= 128, "index %d avoids MY PATTERNS / THIS SONG", i);
            CHECK(p.name && p.shortName && p.style && p.score && std::strlen(p.shortName) <= 7, "pattern %d text", i);
            CHECK(p.family >= 0 && p.family < familyCount, "family %d", i);
            CHECK(scoreLength(p.score, 6) >= 1 && patternOf(pack(i, -1)) == i && validPacked(pack(i, g8)), "pack %d", i);
            if (k < 83) CHECK(i == k, "old pattern %d keeps its number", k);
        }
        CHECK(static_cast<int>(indices.size()) == libraryCount(), "unique numbers");
        for (int i = userFirst; i < songFirst + songCount; ++i) CHECK(!isLibrary(i) && validPacked(pack(i, -1)), "editable %d", i);
        CHECK(!validPacked(((libraryIndex(libraryCount() - 1) + 1) & 255) | (((libraryIndex(libraryCount() - 1) + 1) >> 8) << 12)) && !validPacked(1 << 14) && !validPacked(1 | (15 << 8)), "limits");
        int ouds = 0, bows = 0;
        for (int k = 0; k < libraryCount(); ++k) { ouds += pattern(libraryIndex(k)).family == oud; bows += pattern(libraryIndex(k)).family == bowed; }
        CHECK(ouds >= 10 && bows >= 10, "oud %d, bowed %d", ouds, bows);
        CHECK(PnordeMeter::fits(PnordeMeter::m78, PnordeFlow::lengthBeats(findPattern("7/8", guitar))), "7/8 fits 7/8");
        CHECK(PnordeFlow::fitsMeter(findPattern("SAMAI", oud), PnordeMeter::m54), "sama'i (10/8) fits 5/4");
        CHECK(!PnordeFlow::fitsMeter(findPattern("FOLK", guitar), PnordeMeter::m78), "FOLK does not fit 7/8");
        CHECK(PnordeFlow::fitsMeter(findPattern("WALTZ", guitar), PnordeMeter::m34) && PnordeFlow::fitsMeter(findPattern("6/8", guitar), PnordeMeter::m68), "waltz / 6/8");
    }
    // ---- 2. each player its own instrument, smooth density, fits the bar -----------
    {
        int checked = 0;
        for (int g = 0; g < PnordeBand::genreCount; ++g)
            for (int player = 1; player < PnordeFlow::playerCount; ++player)
                for (int m = 0; m < PnordeMeter::count; ++m)
                    for (std::uint32_t seed : { 1u, 99u, 12345u })
                    {
                        const auto c = PnordeFlow::choose(g, player, m, seed, PnordeBand::genreName(g));
                        for (int i : { c.main, c.variation, c.fill })
                        {
                            CHECK(PnordeFlow::playerUses(player, pattern(i).family), "genre %d player %d meter %d: %s is %s", g, player, m,
                                  pattern(i).shortName, familyName(pattern(i).family));
                            CHECK(PnordeFlow::fitsMeter(i, m), "genre %d player %d meter %d: %s does not fit", g, player, m, pattern(i).shortName);
                        }
                        const double d = PnordeFlow::density(c.main);
                        CHECK(PnordeFlow::smooth(d, PnordeFlow::density(c.variation), PnordeFlow::variationRatio), "variation jump g%d p%d m%d", g, player, m);
                        CHECK(PnordeFlow::smooth(d, PnordeFlow::density(c.fill), PnordeFlow::fillRatio), "fill jump g%d p%d m%d", g, player, m);
                        ++checked;
                    }
        // The genre data names real patterns of the right instrument.
        for (int g = 0; g < PnordeBand::genreCount; ++g)
            for (int player = 1; player < PnordeFlow::playerCount; ++player)
                CHECK(PnordeFlow::findFor(player, PnordeFlow::pickName(PnordeFlow::instrumentation(g).picks[static_cast<size_t>(player - 1)], 0)) >= 0,
                      "genre %d player %d main pick exists", g, player);
        std::printf("FLOW choices checked: %d\n", checked);
    }
    // ---- 3. generated parts: valid, instrument-locked, no jumps, meter fields -----
    {
        int parts = 0;
        for (int g = 0; g < PnordeBand::genreCount; ++g)
            for (int player = 1; player < PnordeBand::performerCount; ++player)
                for (int m = 0; m < PnordeMeter::count; ++m)
                    for (int mode : { PnordeBand::chordsOnly, PnordeBand::chordsAndMelody })
                    {
                        PnordeBand::Options o;
                        o.genre = g; o.performer = player; o.meter = m; o.mode = mode; o.bars = 8; o.complexity = 80; o.seed = 4242u + g;
                        const auto r = PnordeBand::generate(o);
                        CHECK(r.valid, "g%d p%d m%d valid", g, player, m);
                        if (!r.valid) continue;
                        ++parts;
                        const auto& meter = PnordeMeter::get(m);
                        CHECK(r.meter == m && r.barSteps == PnordeMeter::steps16(m), "meter fields");
                        CHECK(m == 0 ? r.stepsPerSlot == 1 : r.stepsPerSlot * r.perBar == meter.units, "steps per slot g%d m%d", g, m);
                        CHECK(r.bars * std::max(1, r.stepsPerSlot) * r.perBar <= 128, "lane fits");
                        if (r.hasMelody) CHECK(r.melody.length == std::max(1, std::min(128, r.bars * r.barSteps) / (r.melodyDivision == 2 ? 2 : 1)), "melody length g%d m%d (%d)", g, m, r.melody.length);
                        double last = -1.0;
                        for (const auto& c : r.chords)
                        {
                            const int i = patternOf(c.strumPacked);
                            CHECK(PnordeFlow::playerUses(player, pattern(i).family), "g%d p%d m%d: %s", g, player, m, pattern(i).shortName);
                            const double d = PnordeFlow::density(i);
                            if (last > 0.0) CHECK(PnordeFlow::smooth(last, d, PnordeFlow::fillRatio), "g%d p%d m%d: density jump %.2f -> %.2f", g, player, m, last, d);
                            last = d;
                        }
                    }
        std::printf("FLOW parts generated: %d\n", parts);
        for (int g = 0; g < PnordeBand::genreCount; ++g)
            for (int player = 1; player < PnordeBand::performerCount; ++player)
            {   // the editor's VOICING menu reads this for every player (v0.9.8 read past the 4 plans)
                const int v = PnordeBand::planFor(g, player).voicing;
                CHECK(player <= PnordeBand::strings ? v == PnordeBand::profile(g).plans[static_cast<size_t>(player - 1)].voicing
                                                    : player == PnordeBand::piano ? PnordeAdvancedVoicings::isPiano(v)
                                                    : v == (player == PnordeBand::oud ? 0 : static_cast<int>(PnordeAdvancedVoicings::Ukulele)),
                      "plan voicing g%d p%d", g, player);
            }
        PnordeBand::Options o; o.genre = PnordeBand::Flamenco; o.performer = PnordeBand::guitar; o.seed = 3u;
        const auto r = PnordeBand::generate(o);
        CHECK(std::string(pattern(r.mainPattern).shortName) == "RUMBA", "flamenco main");
        o.performer = PnordeBand::oud;
        const auto ro = PnordeBand::generate(o);
        CHECK(pattern(ro.mainPattern).family == oud && ro.slides, "oud plays oud rhythms and slides");
        o.performer = PnordeBand::keys; o.genre = PnordeBand::Funk;
        CHECK(pattern(PnordeBand::generate(o).mainPattern).family == keys, "funk keys no longer play a guitar pattern");
    }
    // ---- 4. meter accents ---------------------------------------------------------------
    {
        UserSlot u; u.used = true; u.family = block; u.grid = g8;
        std::snprintf(u.name, sizeof u.name, "SEVEN"); std::snprintf(u.score, sizeof u.score, "A A A A A A A");
        userBank().set(9, u);
        auto s = setupFor(userFirst + 9, 0.5);
        s.meter = PnordeMeter::m78; s.feel = { 0, 100, -1, -1, -1, -1 };
        // Average 16 bars per position: the player's slow loudness drift evens out.
        std::map<long, double> byUnit;
        int hits = 0;
        for (const auto& e : perform(s, 16 * 3.5 - 0.01)) if (e.on && e.note == 48) { byUnit[std::lround(e.at * 2.0) % 7] += e.value / 16.0; ++hits; }
        CHECK(hits == 7 * 16, "7 hits a bar (%d)", hits);
        CHECK(byUnit[0] > byUnit[2] && byUnit[2] > byUnit[1] && byUnit[4] > byUnit[5] && byUnit[4] > byUnit[6], "7/8 accents ONE-two THREE-four FIVE-six-seven: %.1f %.1f %.1f %.1f %.1f %.1f %.1f",
              byUnit[0], byUnit[1], byUnit[2], byUnit[3], byUnit[4], byUnit[5], byUnit[6]);
        auto plain = setupFor(userFirst + 9, 0.5);
        plain.feel = { 0, 100, -1, -1, -1, -1 };
        std::map<long, double> four4;
        for (const auto& e : perform(plain, 16 * 4.0 - 0.01)) if (e.on && e.note == 48) four4[std::lround(e.at * 2.0) % 8] += e.value / 16.0;
        CHECK(four4[0] > four4[2] && four4[2] > four4[1] && std::abs(four4[4] - four4[2]) < 3.0, "4/4 accents unchanged: %.1f %.1f %.1f %.1f",
              four4[0], four4[1], four4[2], four4[4]);
        CHECK(PnordeMeter::weight(PnordeMeter::m78, 0.0) == 2 && PnordeMeter::weight(PnordeMeter::m78, 1.0) == 1
              && PnordeMeter::weight(PnordeMeter::m78, 2.0) == 1 && PnordeMeter::weight(PnordeMeter::m78, 2.5) == 0
              && PnordeMeter::weight(PnordeMeter::m78, 0.25) == -1, "7/8 weights");
        userBank().clear(9);
    }
    // ---- 5. hand offsets + editor model round trip ----------------------------------------
    {
        UserSlot u; u.used = true; u.family = guitar; u.grid = g4;
        std::snprintf(u.name, sizeof u.name, "LATE"); std::snprintf(u.score, sizeof u.score, "1:100:50:40 2:100:50");
        userBank().set(8, u);
        const auto ev = perform(setupFor(userFirst + 8, 1.0), 1.99);
        double first = -1, second = -1;
        for (const auto& e : ev) if (e.on && e.note < 128) { if (e.note == 48 && first < 0) first = e.at; if (e.note == 55 && second < 0) second = e.at; }
        CHECK(std::abs(first - 0.40) < 0.01 && std::abs(second - 1.0) < 0.01, "offset 40 = 0.4 slot late (%.4f, %.4f)", first, second);
        auto model = PnordeStrumEdit::fromPattern(pattern(userFirst + 8), four, 4);
        CHECK(model.notes.size() == 2 && model.notes[0].offset == 40 && model.notes[1].offset == 0, "model reads offsets");
        CHECK(PnordeStrumEdit::toScore(model).find(":40") != std::string::npos, "score keeps the offset: %s", PnordeStrumEdit::toScore(model).c_str());
        model.notes[1].offset = 99;
        CHECK(PnordeStrumEdit::toScore(model).find(":95") != std::string::npos, "offset clamped to 95");
        userBank().clear(8);
    }
    // ---- 6. THIS SONG patterns play themselves (v0.9.7 played the last preset) -----------
    {
        UserSlot u; u.used = true; u.family = guitar; u.grid = g4;
        std::snprintf(u.name, sizeof u.name, "MINE *"); std::snprintf(u.score, sizeof u.score, "2:100:90 . . .");
        songBank().set(1, u);
        std::set<int> notes;
        for (const auto& e : perform(setupFor(songFirst + 1, 1.0), 3.9)) if (e.on && e.note < 128) notes.insert(e.note);
        CHECK(notes.size() == 1 && *notes.begin() == 55, "THIS SONG pattern plays voice 2 only (%d notes)", int(notes.size()));
        songBank().clear(1);
    }
    // ---- 7. DRAG MIDI: controls + meter ---------------------------------------------------
    {
        PnordeBand::Options o; o.genre = PnordeBand::Gospel; o.performer = PnordeBand::keys; o.meter = PnordeMeter::m128; o.seed = 5u; o.bars = 4;
        const auto r = PnordeBand::generate(o);
        std::vector<PnordeMidiExport::Control> controls;
        const auto notes = PnordeMidiExport::renderChords(r, 90.0, PnordeFeel::automatic, &controls);
        CHECK(!notes.empty(), "12/8 notes");
        double lastStart = 0; for (const auto& n : notes) lastStart = std::max(lastStart, n.start);
        CHECK(lastStart < 4 * 6.0 && lastStart > 3 * 6.0, "4 bars of 12/8 = 24 beats (%.2f)", lastStart);
        int pedal = 0, pressure = 0;
        for (const auto& c : controls) { pedal += c.status == 0xB0 && c.data1 == 64; pressure += c.status == 0xD0; }
        CHECK(!r.pedal || pedal >= 2, "sustain pedal in the clip (%d)", pedal);
        CHECK(pressure >= 1, "pressure in the clip");
        const auto file = PnordeMidiExport::writeFile(notes, 90.0, "gospel", 0, controls, r.meter);
        bool sig = false;
        for (size_t i = 0; i + 4 < file.size(); ++i) if (file[i] == 0xFF && file[i + 1] == 0x58 && file[i + 2] == 0x04 && file[i + 3] == 12 && file[i + 4] == 3) sig = true;
        CHECK(sig, "12/8 time signature written");
        CHECK(!PnordeMidiExport::chordsFromFile(file).empty(), "the clip still reads back");
        std::vector<PnordeMidiExport::Control> bend { { 0.5, 0xE0, 0, 72 } };
        const auto bent = PnordeMidiExport::writeFile({ { 0, 1, 60, 100 } }, 120.0, "bend", 0, bend, 0);
        bool pb = false, rpn = false;
        for (size_t i = 0; i + 2 < bent.size(); ++i) { pb |= bent[i] == 0xE0 && bent[i + 2] == 72; rpn |= bent[i] == 0xB0 && bent[i + 1] == 6 && bent[i + 2] == 2; }
        CHECK(pb && rpn, "pitch bend and its range");
    }
    // ---- 8. dropped files: drums ignored, parts listed, one part read ---------------------
    {
        std::vector<std::uint8_t> trk;
        const auto put = [&](std::initializer_list<int> l) { for (int x : l) trk.push_back(static_cast<std::uint8_t>(x)); };
        put({ 0, 0xFF, 0x03, 5, 'K', 'e', 'y', 's', '1' });
        put({ 0, 0x90, 60, 90, 0, 0x90, 64, 90, 0, 0x90, 67, 90 });
        put({ 0, 0x99, 36, 100, 0, 0x99, 38, 100, 0, 0x99, 42, 100, 0, 0x99, 46, 100 });
        put({ 0x83, 0x60, 0x80, 60, 0, 0, 0x80, 64, 0, 0, 0x80, 67, 0, 0, 0x89, 36, 0, 0, 0x89, 38, 0, 0, 0x89, 42, 0, 0, 0x89, 46, 0 });
        put({ 0, 0xFF, 0x2F, 0 });
        std::vector<std::uint8_t> f { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0x01, 0xE0, 'M', 'T', 'r', 'k' };
        for (int s = 24; s >= 0; s -= 8) f.push_back(static_cast<std::uint8_t>(trk.size() >> s));
        f.insert(f.end(), trk.begin(), trk.end());
        const auto halves = PnordeMidiExport::chordsFromFile(f);
        CHECK(!halves.empty() && halves[0].size() == 3 && halves[0][0] == 0, "drums ignored: C E G (%d notes)", halves.empty() ? -1 : int(halves[0].size()));
        const auto list = PnordeMidiExport::parts(f);
        CHECK(list.size() == 2 && list[0].channel == 0 && list[1].channel == 9 && list[0].name == "Keys1", "two parts listed");
        const auto drums = PnordeMidiExport::chordsFromFile(f, 16, 9);
        CHECK(!drums.empty() && drums[0].size() >= 3, "a chosen part is read on its own");
    }
    // ---- 9. NEW PERFORMANCE (v0.14.0): in 4/4 always something new, and only strums that suit the genre
    {
        int clicks = 0, same = 0, starless = 0, wrong = 0, jumps = 0;
        for (int genre = 0; genre < PnordeFlow::genreCount; ++genre)
            for (int player = 1; player < PnordeFlow::playerCount; ++player)
            {
                PnordeFlow::Request ask; ask.genre = genre; ask.player = player; ask.genreName = PnordeBand::genreName(genre);
                const auto first = PnordeFlow::choose(genre, player, PnordeMeter::m44, 1, ask.genreName);
                ask.now = { first.main, first.variation, first.fill };
                for (int n = 0; n < 16; ++n)
                {
                    ask.before.push_back(ask.now); ask.seed = static_cast<std::uint32_t>(n + 1) * 77773u + static_cast<std::uint32_t>(genre * 131 + player);
                    const auto made = PnordeFlow::perform(ask);
                    ++clicks; same += made.pick[0] == ask.now[0] || !made.changed;
                    for (int which = 0; which < 3; ++which)
                    {
                        const int i = made.pick[static_cast<size_t>(which)];
                        wrong += !PnordeFlow::usable(i, player, PnordeMeter::m44); starless += PnordeFlow::stars(genre, player, i, ask.genreName) == 0;
                    }
                    jumps += PnordeFlow::density(made.pick[1]) > 2.5 * PnordeFlow::density(made.pick[0]);
                    ask.now = made.pick;
                }
            }
        CHECK(clicks > 7000 && same == 0 && wrong == 0, "every click brings another main strum: %d of %d did not, %d not playable", same, clicks, wrong);
        // Another kind of music only when the genre has nothing that moves like the main strum: about 1 in 600.
        CHECK(starless * 300 <= clicks * 3, "only strums that suit the genre: %d of %d do not", starless, clicks * 3);
        CHECK(jumps * 50 <= clicks, "no sudden double speed: %d of %d", jumps, clicks);
    }
    if (failures == 0) std::printf("PNORDE v0.9.8 FLOW tests passed\n");
    else std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
