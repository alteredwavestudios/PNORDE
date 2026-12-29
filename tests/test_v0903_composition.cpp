// PNORDE v0.9.3 COMPOSITION tests (pure C++17, no JUCE):
// scale catalogue (jazz + maqam / makam), harmony grammar, modal re-spelling,
// whole-progression voice leading, rich performance data, maqam melodies,
// 8th-note swing, and the humanised / sliding strum performer.
#include "PnordeBand.h"
#include "PnordeMicroOutput.h"
#include "PnordeRelativePitch.h"
#include <cmath>
#include <cstdio>
#include <set>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <string>

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

using namespace PnordeBand;

struct Ev { double at; bool on; int note; int value; };

static std::vector<Ev> perform(PnordeStrum::Performer::Setup s, double until)
{
    PnordeStrum::Performer p;
    std::vector<Ev> out;
    auto emit = [&](double at, bool on, int note, int value) { out.push_back({ at, on, note, value }); };
    p.begin(s);
    p.fire(s.start, emit);
    for (int guard = 0; guard < 10000; ++guard)
    {
        const double t = p.nextTime();
        if (t > until) break;
        p.fire(t, emit);
    }
    p.stop(until, emit);
    return out;
}

int main()
{
    // --- scale catalogue ---------------------------------------------------
    {
        namespace T = PnordeTunings;
        CHECK(PnordeScales::count == 95, "scale numbers never move, got %d", PnordeScales::count);
        CHECK(T::catalogueFirst == 47 && T::catalogue2First == 86, "catalogue starts at 47 / 86");
        int live = 0, free = 0;
        for (int index = 34; index < PnordeScales::count; ++index)
        {
            if (T::isReserved(index))
            {   // v0.10.0: a removed scale's number means FREE everywhere.
                ++free;
                CHECK(std::string(PnordeScales::names[index]) == "Free (0.1)" && T::effective(index) == 13 && !T::isTuned(index), "%d is reserved", index);
                CHECK(PnordeMicroOutput::isMicrotonalScale(index), "%d plays like FREE", index);
                CHECK(PnordeRelativePitch::displaySemitones(37, index) == 3.7, "%d does not snap", index);
                continue;
            }
            ++live;
            const auto& t = T::tuning(index);
            CHECK(t.size >= 5 && t.size <= 10 && t.size <= t.divisions && t.steps[0] == 0, "%s size", t.name);
            for (int d = 1; d < t.size; ++d)
                CHECK(t.steps[static_cast<size_t>(d)] > t.steps[static_cast<size_t>(d - 1)] && t.steps[static_cast<size_t>(d)] < t.divisions,
                      "%s steps ascend inside the octave", t.name);
            CHECK(std::string(PnordeScales::names[index]) == t.name && std::string(t.name).find("EDO") == std::string::npos, "name table matches %s", t.name);
            CHECK(PnordeMicroOutput::isMicrotonalScale(index) == (t.divisions != 12), "%s micro output flag", t.name);
        }
        CHECK(live == 22 && free == 39, "12 jazz + 10 cultural scales live, 39 reserved (%d / %d)", live, free);
        const auto findScale = [](const char* name) {
            for (int i = 0; i < PnordeScales::count; ++i) if (std::string(PnordeScales::names[i]) == name) return i;
            return -1; };
        const int rast53 = findScale("Makam Rast (Turkish)");
        CHECK(rast53 == 83 && T::stepOf(rast53, 1) == 9 && T::stepOf(rast53, 2) == 17 && T::stepOf(rast53, 4) == 31,
              "Rast in Holdrian commas 9-8-5-9");
        const int bayati = findScale("Maqam Bayati");
        CHECK(bayati == 73 && std::abs(T::degreeSemitones(bayati, 1) - 1.5) < 1e-9, "Bayati's neutral second = 3 quarter tones");
        CHECK(std::abs(T::degreeSemitones(bayati, 7) - 12.0) < 1e-9 && std::abs(T::degreeSemitones(bayati, -1) + 2.0) < 1e-9, "degreeSemitones wraps octaves");
        const int bebop = findScale("Bebop Major");
        CHECK(bebop > 0 && !T::isMicrotonal(bebop) && T::sizeOf(bebop) == 8, "bebop major is 8-note 12-TET");
        // Display: snaps to the nearest degree of the catalogue scale.
        CHECK(std::abs(PnordeRelativePitch::displaySemitones(40, rast53) - 12.0 * 17 / 53) < 1e-9, "display snaps to Rast degree 3");
    }
    // --- harmony grammar ------------------------------------------------------
    {
        for (int f = 0; f < 12; ++f)
            for (int slots : {4, 8, 16})
                for (std::uint32_t seed = 1; seed < 60; ++seed)
                {
                    detail::Rng rng(seed * 7919u + static_cast<std::uint32_t>(f));
                    const auto g = grammar::generate(f, slots, 60, rng);
                    const auto tokens = parseProgression(g.chords.c_str());
                    CHECK(static_cast<int>(tokens.size()) == slots, "family %d: %d chords", f, slots);
                    bool ok = true;
                    for (const auto& t : tokens) ok &= t.ok && !t.hold;
                    CHECK(ok, "family %d seed %u parses: %s", f, seed, g.chords.c_str());
                    int functions = 1;
                    for (char c : g.functions) functions += c == ' ';
                    CHECK(functions == slots, "one function per chord");
                    CHECK(g.functions.rfind("T", 0) == 0, "starts on the tonic");
                    if (g.name.find("authentic") != std::string::npos)
                        CHECK(g.functions.size() >= 4 && g.functions.substr(g.functions.size() - 4) == " D T", "authentic: D T at the end (%s)", g.functions.c_str());
                    if (g.name.find("half") != std::string::npos)
                        CHECK(g.functions.back() == 'D', "half cadence ends on D");
                }
        // Grammar through the composer: every genre, many seeds.
        for (int genre = 0; genre < genreCount; ++genre)
            for (std::uint32_t seed = 1; seed < 25; ++seed)
            {
                Options o; o.genre = genre; o.progression = -2; o.bars = (seed % 3 == 0) ? 2 : (seed % 3 == 1 ? 4 : 8); o.seed = seed;
                o.extensions = static_cast<int>(seed * 4 % 100);
                const auto r = generate(o);
                CHECK(r.valid && r.grammar && static_cast<int>(r.chords.size()) == r.bars * r.perBar, "%s grammar song", genreName(genre));
                for (const auto& c : r.chords)
                {
                    CHECK(c.count >= 2, "%s chord has notes", genreName(genre));
                    for (int v = 0; v < c.count; ++v) CHECK(c.notes[size_t(v)] >= 24 && c.notes[size_t(v)] <= 100, "range");
                }
            }
    }
    // --- modal re-spelling -----------------------------------------------------
    {
        Options o; o.genre = Jazz; o.progression = 0; o.extensions = 0; o.scale = 3; o.bars = 4;   // ii-V-I in C Dorian
        auto r = generate(o);
        CHECK(r.remapped && r.chords[0].root == 2 && r.chords[1].root == 7 && r.chords[2].root == 0, "Dorian ii-v-i roots");
        CHECK(r.chords[1].quality == int(Q::Minor7) && r.chords[2].quality == int(Q::Minor7), "Dorian v7 and i7 are minor 7ths");
        o.genre = Pop; o.scale = 22;                                                                 // I V vi IV in Lydian
        r = generate(o);
        CHECK(r.chords[3].root == 6 && r.chords[3].quality == int(Q::Diminished), "Lydian IV step = F# diminished");
        // Every 12-TET 7-note scale: chord tones and tensions sit in the scale.
        // Church modes and the melodic / harmonic minor and major families
        // must be exact; exotic scales may keep a few written (borrowed) chords.
        const std::set<int> exact { 1, 2, 3, 4, 5, 9, 11, 12, 22, 23, 24, 25, 26, 51, 52, 53, 54 };
        for (int scale = 1; scale < PnordeScales::count; ++scale)
        {
            if (!heptatonic(scale)) continue;
            int notes = 0, outside = 0;
            for (int genre : {Pop, Jazz, RnB, Classical})
            {
                Options q; q.genre = genre; q.scale = scale; q.extensions = 70; q.seed = 3; q.bassNote = false;
                const auto res = generate(q);
                if (!res.remapped) continue;
                const int mask = scaleMask(scale);
                for (const auto& c : res.chords)
                    for (int v = 0; v < c.count; ++v)
                    {
                        const bool in = (mask >> (((c.notes[size_t(v)] - q.key) % 12 + 12) % 12)) & 1;
                        ++notes; outside += !in;
                        if (exact.count(scale))
                            CHECK(in, "%s in %s: %s note %d out of scale", genreName(genre), PnordeScales::names[scale], c.symbol.c_str(), c.notes[size_t(v)]);
                    }
            }
            CHECK(outside * 5 <= notes, "%s: mostly in scale (%d of %d outside)", PnordeScales::names[scale], outside, notes);
        }
    }
    // --- whole-progression voice leading ----------------------------------------
    {
        double smooth = 0, plain = 0; int pairs = 0;
        int parallelHits = 0, transitions = 0;
        for (std::uint32_t seed = 1; seed < 40; ++seed)
        {
            Options o; o.genre = Classical; o.performer = keys; o.bars = 8; o.seed = seed; o.extensions = 10;
            const auto a = generate(o);
            o.voiceLeading = false;
            const auto b = generate(o);
            for (size_t i = 1; i < a.chords.size(); ++i)
            {
                smooth += detail::movement(a.chords[i].notes, a.chords[i].count, a.chords[i - 1].notes, a.chords[i - 1].count);
                plain += detail::movement(b.chords[i].notes, b.chords[i].count, b.chords[i - 1].notes, b.chords[i - 1].count);
                ++pairs;
                parallelHits += detail::parallels(a.chords[i - 1].notes, a.chords[i - 1].count, a.chords[i].notes, a.chords[i].count) > 0;
                ++transitions;
            }
        }
        CHECK(smooth < plain * 0.8, "optimised voice leading moves less (%.2f vs %.2f)", smooth / pairs, plain / pairs);
        CHECK(parallelHits * 10 <= transitions, "classical: parallel 5ths/8ves rare (%d of %d)", parallelHits, transitions);
    }
    // --- priority default + rich performance data -------------------------------
    {
        Options o;
        CHECK(o.mode == chordsOnly, "CHORDS is the default (one at a time)");
        for (int genre = 0; genre < genreCount; ++genre)
        {
            o.genre = genre; o.bars = 8; o.seed = 9;
            const auto r = generate(o);
            CHECK(!r.hasMelody, "%s chords mode writes no melody", genreName(genre));
            CHECK(r.slotVelocity.size() == r.chords.size() && r.slotPressure.size() == r.chords.size(), "%s per-chord data", genreName(genre));
            for (int v : r.slotVelocity) CHECK(v >= 20 && v <= 100, "velocity range");
            CHECK(r.humanise == style(genre).humanise && r.swing == style(genre).swing, "%s genre feel", genreName(genre));
            CHECK(r.slides == (r.performer == guitar), "slides for guitar");
            if (style(genre).buildUp)
            {
                CHECK(static_cast<int>(r.dynamics.size()) == r.bars * 4 && r.expression.size() == r.dynamics.size(), "%s crescendo lanes", genreName(genre));
                for (size_t i = 1; i < r.dynamics.size(); ++i) CHECK(r.dynamics[i] >= r.dynamics[i - 1], "dynamics only grow");
                CHECK(r.slotVelocity.back() > r.slotVelocity.front() + 15, "%s velocity builds", genreName(genre));
                CHECK(r.chords.back().role == 2 && r.chords.front().role == 0, "%s: held -> tremolo", genreName(genre));
            }
            else CHECK(r.dynamics.empty(), "no CC1 for %s", genreName(genre));
        }
        Options k; k.genre = Classical; k.performer = keys;
        CHECK(generate(k).pedal, "classical piano uses the sustain pedal");
        k.genre = Metal; k.performer = guitar;
        CHECK(!generate(k).pedal, "metal guitar: no pedal");
        Options s; s.genre = Rock; s.swing = 62;
        CHECK(generate(s).swing == 62, "swing override");
        s.swing = 0;
        CHECK(generate(s).swing == 0, "straight override");
    }
    // --- swing: triplet genres write swung 8ths --------------------------------
    {
        Options o; o.genre = Jazz; o.mode = melodyOnly; o.bars = 4; o.seed = 4;
        auto r = generate(o);
        CHECK(r.swing == 66 && r.melodyDivision == 2 && r.melody.length == 32, "jazz melody on a swung 1/8 grid");
        o.genre = Pop;
        r = generate(o);
        CHECK(r.melodyDivision == 1 && r.melody.length == 64, "pop melody on 1/16");
    }
    // --- maqam / makam melodies ----------------------------------------------------------
    {
        for (int scale = PnordeTunings::firstReserved; scale < PnordeScales::count; ++scale)
        {
            if (!microtonal(scale)) continue;
            int offGrid = 0;
            for (std::uint32_t seed = 1; seed < 6; ++seed)
            {
                Options o; o.genre = static_cast<int>(seed * 5 % genreCount); o.mode = melodyOnly; o.scale = scale; o.bars = 4; o.seed = seed;
                const auto r = generate(o);
                CHECK(r.microMelody && r.hasMelody && r.scale == scale, "%s: microtonal melody", PnordeScales::names[scale]);
                const auto tones = scaleTones(scale);
                int onsets = 0;
                const int stride = r.melodyDivision;
                (void) stride;
                for (int i = 0; i < r.melody.length; ++i)
                {
                    if (!r.melody.gates[size_t(i)]) continue;
                    ++onsets;
                    const double semis = r.melody.pitch[size_t(i)] / 10.0 + 12.0 * r.melody.octave[size_t(i)] - 12.0;
                    double best = 99.0;
                    for (int oct = -3; oct <= 3; ++oct)
                        for (double t : tones) best = std::min(best, std::abs(semis - (t + 12.0 * oct)));
                    CHECK(best < 0.051, "%s: note %.2f is a scale degree", PnordeScales::names[scale], semis);
                    // The stored PITCH must snap back to exactly that degree at output.
                    const double out = PnordeTunings::isTuned(scale)
                        ? PnordeTunings::quantiseSemitones(r.melody.pitch[size_t(i)], r.melody.octave[size_t(i)], 0, scale)
                              + 12.0 * r.melody.octave[size_t(i)] - 12.0
                        : semis;
                    double exact = 99.0;
                    for (int oct = -3; oct <= 3; ++oct)
                        for (double t : tones) exact = std::min(exact, std::abs(out - (t + 12.0 * oct)));
                    CHECK(exact < 1e-6, "%s: output exact (%.4f)", PnordeScales::names[scale], out);
                    if (std::abs(semis - std::round(semis)) > 0.06) ++offGrid;
                }
                CHECK(onsets >= 6, "%s: a real phrase (%d notes)", PnordeScales::names[scale], onsets);
            }
            // A scale with notes between the piano keys must be HEARD to have them.
            bool hasMicroTone = false;
            for (double t : scaleTones(scale)) hasMicroTone |= std::abs(t - std::round(t)) > 0.06;
            if (hasMicroTone) CHECK(offGrid > 0, "%s: uses notes between the piano keys", PnordeScales::names[scale]);
        }
        CHECK(tenneyHeight(7.0196) < tenneyHeight(6.0) && tenneyHeight(3.8631) < tenneyHeight(1.0), "consonance ranks 3/2 and 5/4 high");
    }
    // --- humanised performer -----------------------------------------------------
    {
        const int chord[6] { 40, 47, 52, 56, 59, 64 };   // E major, 6 strings
        PnordeStrum::Performer::Setup s;
        s.notes = chord; s.count = 6; s.velocity = 100;
        s.patternIndex = PnordeStrum::findPattern("8THS");
        s.grid = 0.5; s.swing = 0.5; s.origin = 0.0; s.stepEnd = 4.0;
        s.strumBeatsPerMs = 120.0 / 60000.0; s.strumSpeed = 1.0f; s.start = 0.0; s.end = 4.0; s.gate = 0.9f;
        const auto exact = perform(s, 4.0);
        s.humanise = 70; s.seed = 77;
        const auto human = perform(s, 4.0);
        const auto again = perform(s, 4.0);
        CHECK(human.size() == again.size(), "same seed, same performance");
        bool identical = human.size() == again.size();
        for (size_t i = 0; identical && i < human.size(); ++i) identical = human[i].at == again[i].at && human[i].note == again[i].note && human[i].value == again[i].value;
        CHECK(identical, "humanise is deterministic");
        std::set<int> velocities;
        int onsExact = 0, onsHuman = 0;
        for (const auto& e : exact) if (e.on && e.note < 128) ++onsExact;
        for (const auto& e : human) if (e.on && e.note < 128) { ++onsHuman; velocities.insert(e.value); }
        CHECK(velocities.size() > 6, "every note its own velocity (%d values)", static_cast<int>(velocities.size()));
        CHECK(onsHuman <= onsExact && onsHuman > onsExact / 2, "same strokes, some low strings missed (%d / %d)", onsHuman, onsExact);
        // Never ahead of the beat: each slot's first note lands at or after the grid.
        for (int slot = 0; slot < 8; ++slot)
        {
            double first = 1e9;
            for (const auto& e : human) if (e.on && e.note < 128 && e.at >= slot * 0.5 - 1e-9 && e.at < slot * 0.5 + 0.25) first = std::min(first, e.at);
            if (first < 1e8) CHECK(first >= slot * 0.5 - 1e-9 && first <= slot * 0.5 + 0.06, "slot %d laid back, not early", slot);
        }
        // Guitar slide: the same shape two frets up glides into place.
        PnordeStrum::Performer p;
        std::vector<Ev> out;
        auto emit = [&](double at, bool on, int note, int value) { out.push_back({ at, on, note, value }); };
        const int barre1[4] { 41, 48, 53, 57 }, barre2[4] { 43, 50, 55, 59 };
        PnordeStrum::Performer::Setup a = s;
        a.notes = barre1; a.count = 4; a.humanise = 0; a.slideRange = 2; a.patternIndex = 0; a.end = 1.0; a.stepEnd = 1.0;
        int slides = 0;
        for (std::uint32_t seed = 1; seed <= 20; ++seed)
        {
            out.clear();
            a.notes = barre1; a.start = 0.0; a.seed = seed;
            p.forgetLastChord();
            p.begin(a); p.fire(0.0, emit);
            p.stop(1.0, emit);
            a.notes = barre2; a.start = 1.0; a.end = 2.0; a.stepEnd = 2.0;
            p.begin(a);
            for (int guard = 0; guard < 100 && p.nextTime() <= 2.0; ++guard) p.fire(p.nextTime(), emit);
            p.stop(2.0, emit);
            bool startsBent = false, endsCentred = false;
            for (const auto& e : out)
                if (e.note == PnordeStrum::Performer::pitchBendCode)
                {
                    if (e.value == 0) startsBent = true;   // -2 semitones of a +/-2 range
                    endsCentred = e.value == 8192;
                }
            if (startsBent) { ++slides; CHECK(endsCentred, "slide returns to centre"); }
            a.end = 1.0; a.stepEnd = 1.0;
        }
        CHECK(slides >= 8 && slides < 20, "slides happen often, not always (%d/20)", slides);
        // Poly pressure: one swell per sustained note when enabled.
        PnordeStrum::Performer::Setup pp = s;
        pp.patternIndex = 0; pp.polyPressure = true; pp.humanise = 40; pp.end = 2.0; pp.stepEnd = 2.0;
        int pressure = 0;
        for (const auto& e : perform(pp, 2.0))
            if (e.note >= PnordeStrum::Performer::polyPressureCode && e.note < PnordeStrum::Performer::polyPressureCode + 128) ++pressure;
        CHECK(pressure >= 1, "poly aftertouch swells (%d)", pressure);
    }
    std::printf(failures == 0 ? "PNORDE v0.9.3 COMPOSITION tests: ALL PASS\n" : "PNORDE v0.9.3 COMPOSITION tests: FAILURES\n");
    return failures == 0 ? 0 : 1;
}
