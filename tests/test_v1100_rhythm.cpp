// v0.11.0 RHYTHM tests (JUCE-free): styles, claves, syncopation, phrases, lanes.
#include "PnordeRhythm.h"
#include "PnordeRelativePitch.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
using namespace PnordeRhythm;
static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { if (++failures < 40) { std::printf("FAIL %s:%d  %s  ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } } while (0)
static std::string show(const Result& r)
{
    std::string t;
    for (int i = 0; i < r.length; ++i) t += r.steps[size_t(i)].on ? 'x' : '.';
    return t;
}
static Options natural(int s)
{
    Options o;
    o.style = s; o.stepBeats = 1.0 / style(s).stepsPerBeat; o.length = 4 * style(s).stepsPerBeat;
    o.hits = naturalHits(s); o.syncopation = naturalSyncopation(s); o.variation = 0; o.fill = 0;
    return o;
}
static int find(const char* name)
{
    for (int i = 0; i < styleCount(); ++i) if (std::string(style(i).name) == name) return i;
    CHECK(false, "no style called %s", name);
    return 0;
}
static void table()
{
    std::set<std::string> names;
    CHECK(styleCount() == 48 && style(0).heading != nullptr, "%d styles", styleCount());
    for (int i = 0; i < styleCount(); ++i)
    {
        const auto& s = style(i);
        std::array<int, 32> a {}, b {};
        const int n = detail::digits(s.map, a), m = detail::digits(s.accents, b);
        CHECK(n == 4 * s.stepsPerBeat && n == m, "%s: map %d accents %d", s.name, n, m);
        CHECK(names.insert(s.name).second, "%s twice", s.name);
        CHECK(s.swing >= 50 && s.swing <= 66 && s.length >= 20 && s.length <= 100, "%s", s.name);
        CHECK(s.method >= 1 && s.method < methodCount && s.timelineIndex >= 0 && s.timelineIndex < timelineCount, "%s", s.name);
        CHECK(naturalHits(i) >= 10 && naturalHits(i) <= 80, "%s plays %d %%", s.name, naturalHits(i));
    }
    for (int i = 0; i < timelineCount; ++i)
    {
        int sum = 0; for (int g : timeline(i).gaps) sum += g;
        CHECK(sum == 16 || sum == 8 || sum == 12 || sum == 9 || sum == 7, "%s is %d steps", timeline(i).name, sum);
        CHECK(timeline(i).start >= 0 && timeline(i).start < 4, "%s", timeline(i).name);
    }
}
static void textbook()
{
    const auto is = [](const char* name, const char* want)
    { const auto got = show(generate(natural(find(name)))); CHECK(got == want, "%s: %s, wanted %s", name, got.c_str(), want); };
    is("FOUR ON THE FLOOR", "x...x...x...x...");
    is("OFF-BEAT",          "..x...x...x...x.");
    is("SON CLAVE",         "x..x..x...x.x...");     // 3 3 4 2 4
    is("RUMBA CLAVE",       "x..x...x..x.x...");     // 3 4 3 2 4
    is("BOSSA NOVA",        "x..x..x...x..x..");
    is("GAHU",              "x..x..x...x...x.");
    is("SOUKOUS",           "x..x..x...xx....");
    is("AMAPIANO",          "x..x...x..x..x..");     // steps 1 4 8 11 14
    is("BEMBE 12/8",        "x.x.xx.x.x.x");         // 2 2 1 2 2 2 1
    is("SHUFFLE",           "x.xx.xx.xx.x");
    auto o = natural(find("SON CLAVE")); o.timelineIndex = 1;
    const auto twoThree = show(generate(o));
    CHECK(twoThree == "..x.x...x..x..x.", "son clave 2-3: %s", twoThree.c_str());
    // Same rhythm whatever the lane's step length: 1/32 steps leave gaps, 1/8 steps merge.
    o = natural(find("FOUR ON THE FLOOR")); o.stepBeats = 0.125; o.length = 32; o.hits = 13;
    CHECK(show(generate(o)) == "x.......x.......x.......x.......", "1/32: %s", show(generate(o)).c_str());
    o.stepBeats = 0.5; o.length = 8; o.hits = 50;
    CHECK(show(generate(o)) == "x.x.x.x.", "1/8: %s", show(generate(o)).c_str());
}
static void measuring()
{
    const auto measure = [](const char* text)
    {
        detail::Gates g {}; std::array<int, maxSteps> w {}; int n = 0;
        for (; text[n]; ++n) { g[size_t(n)] = text[n] == 'x'; w[size_t(n)] = weightAt(0, n * 0.25); }
        return detail::syncopation(g, w, n, n * 0.25);
    };
    const float straight = measure("x...x...x...x..."), clave = measure("x..x..x...x.x..."), off = measure("..x...x...x...x."), late = measure("...x...x...x...x");
    CHECK(straight == 0.0f && measure("x.x.x.x.x.x.x.x.") == 0.0f && measure("................") == 0.0f, "on the beat is 0");
    CHECK(clave > 25.0f && clave < 55.0f, "a clave sits in the middle: %.0f", clave);
    CHECK(off > clave && late > off && late <= 100.0f, "clave %.0f < off-beats %.0f < pushed 16ths %.0f", clave, off, late);
    CHECK(weightAt(0, 0) == 0 && weightAt(0, 2) == -1 && weightAt(0, 1) == -2 && weightAt(0, 0.5) == -3 && weightAt(0, 0.25) == -4 && weightAt(0, 0.125) == -5, "4/4 weights");
}
static void choosing()
{
    // SYNCOPATION is followed; HITS is followed; the same seed repeats itself.
    for (int s = 0; s < styleCount(); ++s)
    {
        double low = 0, mid = 0, high = 0; int different = 0;
        std::set<std::string> rolls;
        for (unsigned seed = 1; seed <= 12; ++seed)
        {
            auto o = natural(s); o.seed = seed; o.hits = 45;
            o.syncopation = 5;  low += generate(o).syncopation;
            o.syncopation = 40; mid += generate(o).syncopation;
            o.syncopation = 80; high += generate(o).syncopation;
            o = natural(s); o.seed = seed;
            const auto a = generate(o), b = generate(o);
            CHECK(show(a) == show(b) && a.steps[3].level == b.steps[3].level, "%s seed %u repeats", style(s).name, seed);
            rolls.insert(show(a));
            if (show(a) != show(generate(natural(s)))) ++different;
        }
        CHECK(low < high - 120.0, "%s: syncopation 5 -> %.0f, 80 -> %.0f", style(s).name, low / 12, high / 12);
        CHECK(low <= mid + 1.0 && mid <= high + 1.0, "%s: %.0f %.0f %.0f", style(s).name, low / 12, mid / 12, high / 12);
        CHECK(different >= 9 && rolls.size() >= 3, "%s: %d of 12 rolls are new, %d kinds", style(s).name, different, int(rolls.size()));
    }
    for (int hits = 0; hits <= 100; hits += 5)
        for (int method = 1; method < methodCount; ++method)
        {
            Options o; o.method = method; o.hits = hits; o.variation = 0; o.fill = 0; o.length = 32;
            const int want = 2 * (hits == 0 ? 0 : std::max(1, int(std::lround(16 * hits / 100.0))));
            CHECK(generate(o).hits == want, "%s at %d %%: %d hits, wanted %d", methodName(method), hits, generate(o).hits, want);
        }
    // Every clave stroke survives a REROLL.
    for (unsigned seed = 1; seed < 400; ++seed)
    {
        auto o = natural(find("SON CLAVE")); o.seed = seed;
        const auto r = generate(o); int kept = 0;
        for (int at : { 0, 3, 6, 10, 12 }) kept += r.steps[size_t(at)].on ? 1 : 0;
        CHECK(kept == 5, "seed %u: %s", seed, show(r).c_str());
    }
}
static void phrases()
{
    for (int s = 0; s < styleCount(); ++s)
        for (unsigned seed : { 0u, 7u, 99u })
        {
            auto o = natural(s); o.length *= 4; o.seed = seed;
            const auto same = show(generate(o)); const size_t bar = same.size() / 4;
            CHECK(same.substr(0, bar) == same.substr(bar, bar) && same.substr(0, bar) == same.substr(3 * bar), "%s variation 0: %s", style(s).name, same.c_str());
            o.variation = 40;
            const auto form = show(generate(o));
            CHECK(form.substr(0, bar) == form.substr(2 * bar, bar), "%s: bars 1 and 3 match (A A' A B) %s", style(s).name, form.c_str());
            CHECK(form.substr(3 * bar) != form.substr(0, bar), "%s: bar 4 turns around %s", style(s).name, form.c_str());
        }
    for (int bars : { 2, 4 })
        for (unsigned seed = 0; seed < 30; ++seed)
        {   // the four kicks and the five clave strokes are in every bar, however much varies
            auto o = natural(find("FOUR ON THE FLOOR")); o.length = 16 * bars; o.variation = 100; o.seed = seed; o.twist = int(seed % 6);
            const auto kicks = generate(o);
            for (int i = 0; seed == 0 && i < o.length; i += 4) CHECK(kicks.steps[size_t(i)].on, "kick %d: %s", i, show(kicks).c_str());
            o = natural(find("SON CLAVE")); o.length = 16 * bars; o.variation = 100; o.seed = seed; o.twist = int(seed % 6);
            const auto clave = generate(o);
            for (int b = 0; b < bars; ++b) for (int at : { 0, 3, 6, 10, 12 }) CHECK(clave.steps[size_t(b * 16 + at)].on, "stroke %d: %s", b * 16 + at, show(clave).c_str());
        }
    // FILL raises the end; ROTATE only moves; VARY changes a little.
    Options o = natural(find("FUNK")); o.length = 32; o.seed = 4;
    const auto plain = generate(o); o.fill = 100; const auto filled = generate(o);
    float before = 0, after = 0;
    for (int i = 28; i < 32; ++i) { before += plain.steps[size_t(i)].level; after += filled.steps[size_t(i)].level; }
    CHECK(after > before + 0.5f && show(plain).substr(0, 24) == show(filled).substr(0, 24), "fill %.2f -> %.2f", before, after);
    o.fill = 0; o.rotate = 3;
    const auto turned = show(generate(o)), base = show(plain);
    CHECK(turned == base.substr(29) + base.substr(0, 29), "rotate: %s from %s", turned.c_str(), base.c_str());
    o.rotate = 0; int moved = 0;
    for (int twist = 1; twist <= 10; ++twist)
    {
        o.twist = twist; const auto now = show(generate(o)); int d = 0;
        for (size_t i = 0; i < now.size(); ++i) d += now[i] != base[i] ? 1 : 0;
        if (d > 0) ++moved;
        CHECK(d <= twist * 5, "vary %d changes %d steps", twist, d);
    }
    CHECK(moved >= 9, "VARY does something: %d of 10", moved);
}
static void everything()
{
    // Every meter, clock and lane length: values stay inside their lanes.
    Rng rng(5);
    const auto lane = [](int role, int length, int division, int timing)
    {
        Lane l; l.role = role; l.row = role; l.length = length; l.division = division; l.timing = timing; l.stepBeats = stepBeatsOf(division, timing);
        l.low = role == rolePitch ? -120 : role == roleVelocity || role == roleLength ? 1 : role == roleOctave ? -4 : 0;
        l.high = role == rolePitch ? 120 : role == roleOctave ? 4 : role == rolePan ? 127 : role == roleRepeat ? 16 : 100;
        l.hasSecond = role == rolePressure || role == rolePan || role == roleControl || role == roleVibrato;
        for (int i = 0; i < maxSteps; ++i) { l.values[size_t(i)] = l.low + (i * 7) % (l.high - l.low + 1); l.second[size_t(i)] = i % 101; l.chance[size_t(i)] = 100; l.gates[size_t(i)] = i % 3 == 0; }
        return l;
    };
    for (int round = 0; round < 6000; ++round)
    {
        Options o;
        o.style = rng.below(styleCount()); o.method = rng.below(methodCount); o.timelineIndex = rng.below(timelineCount + 1) - 1;
        o.hits = rng.below(101); o.syncopation = rng.below(101); o.accents = rng.below(101); o.variation = rng.below(101); o.fill = rng.below(101);
        o.ghosts = rng.below(102) - 1; o.repeats = rng.below(102) - 1; o.human = rng.below(101); o.alive = rng.below(101); o.rotate = rng.below(33) - 16;
        o.pitchShape = rng.below(shapeCount); o.pitchRange = rng.below(101); o.scale = rng.below(PnordeScales::count); o.motion = rng.below(motionCount);
        o.meter = rng.below(PnordeMeter::count); o.length = 1 + rng.below(maxSteps); o.seed = rng.next(); o.twist = rng.below(5);
        o.stepBeats = stepBeatsOf(rng.below(11), rng.below(3)); o.keepGates = rng.below(4) == 0;
        for (auto& g : o.gates) g = rng.below(3) == 0;
        const auto r = generate(o);
        int hits = 0;
        CHECK(r.length == o.length && r.barSteps >= 1 && r.barSteps <= r.length && r.syncopation >= 0 && r.syncopation <= 100, "round %d", round);
        for (int i = 0; i < maxSteps; ++i)
        {
            const auto& h = r.steps[size_t(i)];
            hits += h.on ? 1 : 0;
            CHECK(i < r.length || !h.on, "nothing after the end");
            CHECK(!h.on || (h.level > 0 && h.level <= 1 && h.length > 0 && h.length <= 1 && h.chance >= 10 && h.chance <= 100 && (h.repeat == 0 || (h.repeat >= 2 && h.repeat <= 8))), "round %d step %d", round, i);
            if (o.keepGates && i < r.length && o.twist == 0) CHECK(h.on == o.gates[size_t(i)], "SEQ kept");
        }
        CHECK(hits == r.hits, "round %d", round);
        const auto before = lane(rng.below(roleRepeat + 1), 1 + rng.below(maxSteps), rng.below(11), rng.below(3));
        const int amount = rng.below(3) == 0 ? 100 : rng.below(101);
        const auto after = shape(o, r, before, amount);
        for (int i = 0; i < maxSteps; ++i)
        {
            const auto at = size_t(i);
            CHECK(after.values[at] >= before.low && after.values[at] <= before.high && after.second[at] >= 0 && after.second[at] <= 100 && after.chance[at] >= 10 && after.chance[at] <= 100, "role %d step %d = %d", before.role, i, after.values[at]);
            if (before.role != roleGate && i >= before.length) CHECK(after.values[at] == before.values[at], "steps past the lane's end stay");
            if (before.role == rolePitch && amount == 100 && i < before.length)
                CHECK(std::abs(PnordeRelativePitch::scaleRelativeSemitones(after.values[at], o.scale) - after.values[at] / 10.0) < 0.06, "scale %d: %d is not a scale note", o.scale, after.values[at]);
        }
        const auto none = shape(o, r, before, 0);
        CHECK(none.values == before.values && none.gates == before.gates, "AMOUNT 0 changes nothing");
        auto locked = before; locked.selected = false;
        const auto still = shape(o, r, locked);
        CHECK(still.values == before.values && still.gates == before.gates && still.length == before.length, "an unselected lane is untouched");
    }
}
static void lanes()
{
    // Loud where the rhythm is strong, at the lane's own speed.
    Options o = natural(find("FUNK")); o.length = 16; o.accents = 100; o.human = 0;
    const auto r = generate(o);
    Lane v; v.role = roleVelocity; v.low = 1; v.length = 16; v.stepBeats = 0.25; v.values.fill(50);
    const auto same = shape(o, r, v);
    for (int i = 0; i < 16; ++i) if (r.steps[size_t(i)].on) CHECK(std::abs(same.values[size_t(i)] - 100.0f * r.steps[size_t(i)].level) <= 1.0f, "step %d", i);
    v.stepBeats = 0.5; v.length = 8;
    const auto half = shape(o, r, v);
    CHECK(half.values[0] == same.values[0] && half.values[3] == same.values[6], "a 1/8 lane reads the groove at its own time: %d %d", half.values[3], same.values[6]);
    CHECK(same.values[0] > same.values[4], "the ONE is louder than a filler");
    o.accents = 0;
    const auto flat = shape(o, generate(o), v);
    CHECK(*std::max_element(flat.values.begin(), flat.values.begin() + 8) - *std::min_element(flat.values.begin(), flat.values.begin() + 8) <= 1, "ACCENTS 0 = all the same");
    // Clocks: SEQ never moves, everything stays legal.
    const Clock seq { 1, 0, 16 };
    for (int idea = 0; idea < clockIdeaCount; ++idea)
        for (int row = 0; row < 21; ++row)
            for (unsigned seed = 1; seed < 30; ++seed)
            {
                const auto c = clockFor(idea, row, seq, 24, seed);
                CHECK(c.division >= 0 && c.division <= 10 && c.timing >= 0 && c.timing <= 2 && c.length >= 1 && c.length <= 128, "idea %d", idea);
                if (row == 0 || idea == clocksTogether) CHECK(c.division == 1 && c.timing == 0 && c.length == 16, "idea %d row %d", idea, row);
            }
}
static void helpers()
{
    // Pins win over everything; a longer lane repeats; VARY changes a little of what is there.
    Options o = natural(find("HOUSE")); o.length = 32; o.pins[5] = 1; o.pins[0] = 2;
    for (unsigned seed = 0; seed < 20; ++seed) { o.seed = seed; o.twist = int(seed % 4); const auto r = generate(o); CHECK(r.steps[5].on && !r.steps[0].on, "pins, seed %u", seed); }
    Lane l; l.length = 5; l.role = rolePitch; l.low = -120; l.high = 120;
    for (int i = 0; i < maxSteps; ++i) { l.values[size_t(i)] = i < 5 ? i * 10 : 99; l.gates[size_t(i)] = i % 2 == 0; }
    auto longer = l; setLength(longer, 17);
    CHECK(longer.length == 17 && longer.values[16] == 10 && longer.values[5] == 0 && longer.values[17] == 99, "repeats");
    for (int role = roleGate; role <= roleRepeat; ++role)
        for (unsigned seed = 1; seed < 60; ++seed)
        {
            Lane from; from.role = role; from.row = role; from.length = 16;
            from.low = role == rolePitch ? -120 : 0; from.high = role == rolePitch ? 120 : 100;
            for (int i = 0; i < maxSteps; ++i) { from.gates[size_t(i)] = i % 4 == 0 || i == 6; from.values[size_t(i)] = (i % 5) * 20; }
            const auto little = vary(from, 15, 0, seed), lot = vary(from, 90, 0, seed);
            const auto difference = [&](const Lane& x) { double d = 0; for (int i = 0; i < 16; ++i) d += role == roleGate ? (x.gates[size_t(i)] != from.gates[size_t(i)]) : std::abs(x.values[size_t(i)] - from.values[size_t(i)]) / 100.0; return d; };
            CHECK(difference(little) > 0 && difference(lot) > 0, "role %d seed %u varies", role, seed);
            CHECK(role != roleGate || (difference(little) <= 2 && little.gates[0]), "a little is a little: %.1f", difference(little));
            for (int i = 0; i < maxSteps; ++i) CHECK(lot.values[size_t(i)] >= from.low && lot.values[size_t(i)] <= from.high && (i < 16 || lot.values[size_t(i)] == from.values[size_t(i)]), "range");
            if (role == rolePitch) for (int i = 0; i < 16; ++i) CHECK(lot.values[size_t(i)] % 20 == 0 && lot.values[size_t(i)] <= 80, "a varied melody uses its own notes");
        }
    std::set<int> seen;
    for (unsigned seed = 1; seed < 400; ++seed)
    {
        const auto s = surprise(Options {}, seed); seen.insert(s.style);
        const auto r = generate(s);
        CHECK(r.hits >= 1 && r.hits < r.length && s.seed != 0, "surprise %u: %d hits", seed, r.hits);
    }
    CHECK(int(seen.size()) == styleCount(), "every style can come up: %d", int(seen.size()));
    CHECK(meterForNumerator(4) == PnordeMeter::m44 && meterForNumerator(7) == PnordeMeter::m78 && meterForNumerator(11) == PnordeMeter::m44, "meters");
}
static void arranging()
{
    const auto lane = [](int row, int role, int length, int division) { Lane l; l.row = row; l.role = role; l.length = length; l.division = division; l.stepBeats = stepBeatsOf(division, 0); l.low = role == rolePitch ? -120 : 0; l.high = 100; l.values.fill(50); l.gates[0] = l.gates[8] = true; return l; };
    const std::vector<Lane> song { lane(0, roleGate, 16, 1), lane(1, rolePitch, 12, 1), lane(2, roleVelocity, 16, 1), lane(3, roleLength, 16, 2) };
    Plan p; p.options = natural(find("FUNK")); p.options.seed = 9;
    auto a = arrange(p, song);
    CHECK(a.lanes.size() == 4 && a.lanes[0].length == 16 && a.lanes[1].length == 12 && a.lanes[3].division == 2, "every clock kept");
    p.bars = 4; a = arrange(p, song);
    CHECK(a.lanes[0].length == 64 && a.lanes[2].length == 64 && a.lanes[1].length == 12 && a.lanes[3].length == 16, "SMART: twins follow SEQ, others stay");
    p.clocks = lanesLikeSeq; a = arrange(p, song);
    for (const auto& l : a.lanes) CHECK(l.length == 64 && l.division == 1 && l.timing == 0, "all like SEQ");
    p.bars = 8; p.speed = speedThirtySeconds; a = arrange(p, song);
    CHECK(a.lanes[0].length == 128 && a.lanes[0].division == 0, "8 bars of 1/32 are cut to the 4 bars that fit: %d", a.lanes[0].length);
    // A triplet style brings triplets, the same time long.
    p = Plan {}; p.options = natural(find("SHUFFLE")); a = arrange(p, song);
    CHECK(a.lanes[0].division == 2 && a.lanes[0].timing == 1 && a.lanes[0].length == 12, "shuffle: %d steps", a.lanes[0].length);
    CHECK(show(a.rhythm) == "x.xx.xx.xx.x", "%s", show(a.rhythm).c_str());
    p.speed = speedKeep; a = arrange(p, song);
    CHECK(a.lanes[0].division == 1 && a.lanes[0].length == 16, "KEEP MY SPEED");
    // PNORDE's own default lane is 1/8: a 16th-note style gets 16ths, the same time long.
    auto coarse = song; for (auto& l : coarse) { l.division = 2; l.length = 16; l.stepBeats = 0.5; }
    p = Plan {}; p.options = natural(find("FUNK")); a = arrange(p, coarse);
    CHECK(a.lanes[0].division == 1 && a.lanes[0].length == 32 && a.lanes[2].length == 32 && show(a.rhythm).substr(0, 16) == show(generate(natural(find("FUNK")))), "1/8 -> 1/16: %s", show(a.rhythm).c_str());
    coarse[0].division = 0; coarse[0].stepBeats = 0.125; a = arrange(p, coarse);
    CHECK(a.lanes[0].division == 0, "a finer lane keeps its speed");
    // SEQ unticked: untouched, and the others follow it.
    auto mine = song; mine[0].selected = false; p = Plan {}; p.bars = 4; p.options.accents = 100; p.options.human = 0; a = arrange(p, mine);
    CHECK(a.lanes[0].gates == song[0].gates && a.lanes[0].length == 16 && a.rhythm.hits == 2, "your SEQ stays");
    CHECK(a.lanes[2].values[0] > a.lanes[2].values[8], "accents follow your SEQ: %d %d", a.lanes[2].values[0], a.lanes[2].values[8]);
    // Nothing ticked = nothing changes. AMOUNT 0 = your values.
    for (auto& l : mine) l.selected = false;
    a = arrange(p, mine);
    for (size_t i = 0; i < 4; ++i) CHECK(a.lanes[i].values == song[i].values && a.lanes[i].gates == song[i].gates && a.lanes[i].length == song[i].length && a.lanes[i].swing == song[i].swing, "lane %d", int(i));
    p = Plan {}; p.amount = 0; a = arrange(p, song);
    CHECK(a.lanes[0].gates == song[0].gates && a.lanes[2].values == song[2].values && a.rhythm.hits == 2, "amount 0: %d hits", a.rhythm.hits);
    for (int mode = lanesSmart; mode <= lanesWild; ++mode)
        for (unsigned seed = 1; seed < 40; ++seed)
        {
            p = Plan {}; p.clocks = mode; p.options = surprise(Options {}, seed); a = arrange(p, song);
            for (const auto& l : a.lanes) CHECK(l.length >= 1 && l.length <= maxSteps && l.division >= 0 && l.division <= 10 && std::abs(l.stepBeats - stepBeatsOf(l.division, l.timing)) < 1e-9, "mode %d", mode);
        }
}
int main()
{
    table(); arranging(); helpers(); textbook(); measuring(); choosing(); phrases(); everything(); lanes();
    {   // the slowest case: a 128-step bar, every method
        const auto from = std::chrono::steady_clock::now();
        int hits = 0;
        for (int i = 0; i < 70; ++i) { Options o; o.style = i % styleCount(); o.method = i % methodCount; o.length = 128; o.stepBeats = 1.0 / 24.0; o.seed = unsigned(i + 1); hits += generate(o).hits; }
        const double each = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / 70.0;
        std::printf("longest bar: %.2f ms\n", each);
        CHECK(each < 12.0 && hits > 0, "a slider must feel instant: %.2f ms", each);
    }
    const auto start = std::chrono::steady_clock::now();
    int sum = 0;
    for (int i = 0; i < 400; ++i) { Options o; o.style = i % styleCount(); o.length = 128; o.seed = unsigned(i + 1); sum += generate(o).hits; }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 400.0;
    CHECK(ms < 10.0 && sum > 0, "%.2f ms for 128 steps", ms);
    if (failures == 0) std::printf("PASS: v0.11.0 RHYTHM - %d styles, claves, syncopation, phrases, every lane, clock and meter (%.2f ms for 128 steps)\n", styleCount(), ms);
    else std::printf("%d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}
