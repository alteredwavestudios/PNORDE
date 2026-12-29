// PNORDE v0.9.7 FEEL tests (pure C++17, no JUCE):
// HUMAN FEEL (AUTO = old behaviour; timing / velocity / roll / stroke shape /
// upstroke catch / lay back each do what they say), GROOVE accents at HUMAN 0,
// THIS SONG pattern slots, COMPOSITION feel per genre + DRAG MIDI with feel.
#include "PnordeBand.h"
#include "PnordeMidiExport.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <vector>
#include <algorithm>
#include <string>

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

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
static const int six[6] { 40, 47, 52, 55, 59, 64 };   // E major, 6 strings
static int userPattern(int slot, const char* score, float strumMs)
{
    PnordeStrum::UserSlot u;
    u.used = true; u.family = PnordeStrum::guitar; u.grid = PnordeStrum::g4; u.strumMs = strumMs;
    std::snprintf(u.name, sizeof u.name, "TEST %d", slot);
    std::snprintf(u.score, sizeof u.score, "%s", score);
    PnordeStrum::userBank().set(slot, u);
    return PnordeStrum::userFirst + slot;
}
static PnordeStrum::Performer::Setup setupFor(int pattern, int humanise)
{
    PnordeStrum::Performer::Setup s;
    s.notes = six; s.count = 6; s.velocity = 90; s.patternIndex = pattern;
    s.grid = 1.0; s.swing = 0.5; s.origin = 0.0; s.stepEnd = 16.0;
    s.strumBeatsPerMs = 120.0 / 60000.0; s.strumSpeed = 1.0f; s.start = 0.0; s.end = 16.0; s.gate = 0.9f;
    s.humanise = humanise; s.seed = 4242u; s.driftSeed = 0x50d0u;
    return s;
}
// Note-ons grouped by the beat (stroke) they belong to.
static std::map<int, std::vector<Ev>> strokes(const std::vector<Ev>& events)
{
    std::map<int, std::vector<Ev>> by;
    for (const auto& e : events) if (e.on && e.note < 128 && e.value > 0) by[static_cast<int>(std::floor(e.at + 0.05))].push_back(e);
    return by;
}
static bool same(const std::vector<Ev>& a, const std::vector<Ev>& b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::abs(a[i].at - b[i].at) > 1e-12 || a[i].on != b[i].on || a[i].note != b[i].note || a[i].value != b[i].value) return false;
    return true;
}

int main()
{
    const int down = userPattern(10, "s+1:100:100+2:100:100+3:100:100+4:100:100+5:100:100+6:100:100", 10.0f);
    const int up = userPattern(11, "z+1:100:100+2:100:100+3:100:100+4:100:100+5:100:100+6:100:100", 10.0f);
    const int block = userPattern(12, "1:100:90+2:100:90+3:100:90+4:100:90+5:100:90+6:100:90", 0.0f);
    const double msBeats = 120.0 / 60000.0;

    // ---- 1. AUTO = HUMAN: timing / velocity set to the same amount change nothing ----
    for (int h : { 0, 35, 80 })
        for (int pattern : { down, up, block })
        {
            auto autoSetup = setupFor(pattern, h);
            auto explicitSetup = autoSetup;
            explicitSetup.feel = { h, h, -1, -1, -1, -1 };
            CHECK(same(perform(autoSetup, 16.0), perform(explicitSetup, 16.0)), "AUTO == explicit HUMAN %d (pattern %d)", h, pattern);
        }
    // ---- 2. TIMING 0 under HUMAN 80: strokes start on the grid ------------------------
    {
        auto s = setupFor(down, 80);
        s.feel = { 0, -1, -1, -1, -1, -1 };
        double worst = 0.0;
        for (const auto& [beat, hits] : strokes(perform(s, 16.0)))
        {
            double first = 1e9;
            for (const auto& e : hits) first = std::min(first, e.at);
            worst = std::max(worst, std::abs(first - beat));
        }
        CHECK(worst < 1e-9, "TIMING 0: first string on the beat (off by %.6f)", worst);
        auto loose = setupFor(down, 0);
        loose.feel = { 100, -1, -1, -1, -1, -1 };
        int late = 0, early = 0;
        for (const auto& [beat, hits] : strokes(perform(loose, 16.0)))
        {
            double first = 1e9;
            for (const auto& e : hits) first = std::min(first, e.at);
            late += first > beat + 1e-6 ? 1 : 0;
            early += first < beat - 1e-9 ? 1 : 0;
        }
        CHECK(late >= 12 && early == 0, "TIMING 100 at HUMAN 0: late strokes %d, early %d", late, early);
    }
    // ---- 3. VELOCITY 0 under HUMAN 80: block chords have no accent noise ------------
    {
        auto s = setupFor(block, 80);
        s.feel = { -1, 0, -1, -1, -1, -1 };
        std::set<int> v;
        for (const auto& e : perform(s, 16.0)) if (e.on && e.note < 128 && e.value > 0) v.insert(e.value);
        CHECK(v.size() == 1, "VELOCITY 0: one velocity (%d values)", int(v.size()));
        auto t = setupFor(block, 0);
        t.feel = { -1, 100, -1, -1, -1, -1 };
        std::set<int> w;
        for (const auto& e : perform(t, 16.0)) if (e.on && e.note < 128 && e.value > 0) w.insert(e.value);
        CHECK(w.size() >= 6, "VELOCITY 100 at HUMAN 0: varied (%d values)", int(w.size()));
    }
    // ---- 4. STROKE SHAPE: first strings hardest -----------------------------------------
    {
        auto s = setupFor(down, 0);
        s.feel = { -1, -1, -1, 100, -1, -1 };
        int shaped = 0, total = 0;
        for (const auto& [beat, hits] : strokes(perform(s, 16.0)))
        {
            ++total;
            if (hits.size() >= 6 && hits.front().value >= hits.back().value * 1.25) ++shaped;
        }
        CHECK(total >= 15 && shaped == total, "SHAPE 100: %d of %d strokes front-loaded", shaped, total);
        auto flat = setupFor(down, 0);
        flat.feel = { -1, -1, -1, 0, -1, -1 };
        for (const auto& [beat, hits] : strokes(perform(flat, 16.0)))
            CHECK(hits.front().value == hits.back().value, "SHAPE 0: even stroke");
    }
    // ---- 5. UPSTROKE CATCH -------------------------------------------------------------
    {
        auto s = setupFor(up, 0);
        s.feel = { -1, -1, -1, -1, 100, -1 };
        int most = 0, least = 99;
        bool topKept = true;
        for (const auto& [beat, hits] : strokes(perform(s, 16.0)))
        {
            most = std::max(most, int(hits.size())); least = std::min(least, int(hits.size()));
            bool top = false;
            for (const auto& e : hits) top |= e.note == 64;
            topKept &= top;
        }
        CHECK(most <= 4 && least >= 3 && topKept, "CATCH 100: upstrokes hit %d..%d strings, top string kept", least, most);
        auto all = setupFor(up, 0);
        all.feel = { -1, -1, -1, -1, 0, -1 };
        for (const auto& [beat, hits] : strokes(perform(all, 16.0))) CHECK(hits.size() == 6, "CATCH 0: all 6 strings");
        auto downs = setupFor(down, 0);
        downs.feel = { -1, -1, -1, -1, 100, -1 };
        for (const auto& [beat, hits] : strokes(perform(downs, 16.0))) CHECK(hits.size() == 6, "CATCH leaves downstrokes alone");
    }
    // ---- 6. LAY BACK: a steady shift, never early ----------------------------------------
    {
        auto s = setupFor(block, 0);
        s.feel = { -1, -1, -1, -1, -1, 20 };
        for (const auto& [beat, hits] : strokes(perform(s, 16.0)))
            for (const auto& e : hits) CHECK(std::abs(e.at - (beat + 20 * msBeats)) < 1e-9, "LAY BACK 20 ms exact (%.5f)", e.at - beat);
    }
    // ---- 7. ROLL: every stroke its own speed --------------------------------------------
    {
        auto s = setupFor(down, 0);
        s.feel = { -1, -1, 100, -1, -1, -1 };
        std::set<long> spans;
        for (const auto& [beat, hits] : strokes(perform(s, 16.0)))
        {
            double a = 1e9, b = -1e9;
            for (const auto& e : hits) { a = std::min(a, e.at); b = std::max(b, e.at); }
            spans.insert(std::lround((b - a) / msBeats * 10.0));
        }
        CHECK(spans.size() >= 8, "ROLL 100: %d distinct stroke lengths", int(spans.size()));
        auto still = setupFor(down, 0);
        std::set<long> fixed;
        for (const auto& [beat, hits] : strokes(perform(still, 16.0)))
        {
            double a = 1e9, b = -1e9;
            for (const auto& e : hits) { a = std::min(a, e.at); b = std::max(b, e.at); }
            fixed.insert(std::lround((b - a) / msBeats * 10.0));
        }
        CHECK(fixed.size() == 1 && *fixed.begin() == 500, "machine strum: 5 x 10 ms (%ld)", fixed.empty() ? -1 : *fixed.begin());
    }
    // ---- 8. GROOVE accents also at HUMAN 0 (v0.9.7 fix) -----------------------------------
    {
        auto s = setupFor(block, 0);
        s.groove = PnordeGroove::backbeat; s.grooveDepth = 100;
        std::map<int, int> byBeat;
        for (const auto& [beat, hits] : strokes(perform(s, 8.0))) byBeat[beat % 4] = hits.front().value;
        CHECK(byBeat[1] > byBeat[0] || byBeat[1] != byBeat[2], "BACKBEAT accents heard at HUMAN 0 (%d %d %d %d)", byBeat[0], byBeat[1], byBeat[2], byBeat[3]);
    }
    // ---- 9. presets ------------------------------------------------------------------------
    {
        for (int i = 0; i < PnordeFeel::presetCount; ++i)
        {
            CHECK(PnordeFeel::findPreset(PnordeFeel::preset(i).values) == i, "preset %d found", i);
            CHECK(PnordeFeel::clampValues(PnordeFeel::preset(i).values) == PnordeFeel::preset(i).values, "preset %d in range", i);
        }
        for (int g = 0; g < PnordeBand::genreCount; ++g)
            for (int p = 1; p <= 4; ++p)
            {
                const int pick = PnordeFeel::presetFor(g, p);
                CHECK(pick >= 1 && pick < PnordeFeel::presetCount, "genre %d player %d feel %d", g, p, pick);
            }
        CHECK(PnordeFeel::presetFor(PnordeBand::Flamenco, PnordeBand::guitar) == 3, "flamenco guitar = FLAMENCO FIRE");
        const auto c = PnordeFeel::clampValues({ -7, 500, 0, 100, 101, 99 });
        CHECK(c[0] == -1 && c[1] == 100 && c[4] == 100 && c[5] == 30, "clamped");
    }
    // ---- 10. THIS SONG slots -----------------------------------------------------------------
    {
        using namespace PnordeStrum;
        auto& owners = songOwners();
        const std::uintptr_t a = 0x1000, b = 0x2000;
        std::vector<int> mine;
        for (int i = 0; i < 5; ++i) mine.push_back(owners.claim(a));
        const int theirs = owners.claim(b);
        std::set<int> distinct(mine.begin(), mine.end());
        distinct.insert(theirs);
        CHECK(distinct.size() == 6 && owners.freeCount() == songCount - 6, "claims are distinct");
        CHECK(owners.owns(mine[0], a) && !owners.owns(mine[0], b) && owners.owns(theirs, b), "ownership");
        owners.release(theirs, a);
        CHECK(owners.owns(theirs, b), "only the owner releases");
        for (int k : mine) owners.release(k, a);
        owners.release(theirs, b);
        CHECK(owners.freeCount() == songCount, "all released");
        int got = 0;
        while (owners.claim(a) >= 0) ++got;
        CHECK(got == songCount && owners.claim(b) == -1, "12 slots, then full");
        for (int i = 0; i < songCount; ++i) owners.release(i, a);
        UserSlot u;
        u.used = true; std::snprintf(u.name, sizeof u.name, "SONG COPY"); std::snprintf(u.score, sizeof u.score, "s+1:90:100 .");
        songBank().set(3, u);
        const int index = songFirst + 3;
        CHECK(isSong(index) && !isUser(index) && isEditable(index) && std::string(pattern(index).name) == "SONG COPY", "song pattern view");
        const int packed = pack(index, g8);
        CHECK(validPacked(packed) && patternOf(packed) == index && gridOf(packed) == g8, "song steps pack");
        CHECK(!validPacked(((libraryIndex(libraryCount() - 1) + 1) & 255) | (((libraryIndex(libraryCount() - 1) + 1) >> 8) << 12)) && validPacked(255) && validPacked(128) && validPacked(pack(userFirst + 2, -1)), "packing limits (v0.9.8: 128.. are presets, v0.14.0: 255 is one, too)");
        CHECK(std::string(pattern(songFirst + 4).shortName) == "SONG 5", "empty song slot named");
        songBank().clear(3);
    }
    // ---- 11. COMPOSITION feel + DRAG MIDI ---------------------------------------------------
    {
        PnordeBand::Options o;
        o.genre = PnordeBand::Flamenco; o.performer = PnordeBand::guitar; o.bars = 4; o.seed = 99u;
        const auto r = PnordeBand::generate(o);
        CHECK(r.valid && r.feelPreset == 3 && !r.keepFeel, "flamenco gets FLAMENCO FIRE (%d)", r.feelPreset);
        o.feel = -2;
        CHECK(PnordeBand::generate(o).keepFeel, "KEEP MINE");
        o.feel = 9;
        CHECK(PnordeBand::generate(o).feelPreset == 9, "chosen preset");
        auto flat = r; flat.humanise = 0; flat.keepFeel = true;
        auto felt = r; felt.humanise = 0;
        const auto a = PnordeMidiExport::renderChords(flat, 120.0), b = PnordeMidiExport::renderChords(felt, 120.0);
        std::set<int> va, vb;
        for (const auto& n : a) va.insert(n.velocity);
        for (const auto& n : b) vb.insert(n.velocity);
        CHECK(vb.size() > va.size(), "the clip carries the FEEL (%d vs %d velocities)", int(vb.size()), int(va.size()));
    }
    for (int slot : { 10, 11, 12 }) PnordeStrum::userBank().clear(slot);
    if (failures == 0) std::printf("PNORDE v0.9.7 FEEL tests passed\n");
    return failures == 0 ? 0 : 1;
}
