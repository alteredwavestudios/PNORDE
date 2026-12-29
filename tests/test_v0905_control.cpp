// PNORDE v0.9.5 CONTROL tests (pure C++17, no JUCE):
// YOUR CHORDS parsing (names, Roman numerals, PNORDE's own symbols, bars),
// EXACT / COLOUR / REHARMONISE, the VOICING choice, GROOVE templates,
// correlated DRIFT, VOICE BALANCE and phrased melody velocities.
#include "PnordeBand.h"
#include "PnordeGroove.h"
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
static PnordeStrum::Performer::Setup blockSetup(const int* chord, int count)
{
    PnordeStrum::Performer::Setup s;
    s.notes = chord; s.count = count; s.velocity = 90;
    s.patternIndex = PnordeStrum::findPattern("PULSE");
    s.grid = 0.5; s.swing = 0.5; s.origin = 0.0; s.stepEnd = 4.0;
    s.strumBeatsPerMs = 120.0 / 60000.0; s.strumSpeed = 1.0f; s.start = 0.0; s.end = 4.0; s.gate = 0.9f;
    return s;
}
// First note-on at or after a grid time (within a 16th).
static double firstOn(const std::vector<Ev>& events, double grid)
{
    double first = 1.0e9;
    for (const auto& e : events)
        if (e.on && e.note < 128 && e.at >= grid - 1.0e-9 && e.at < grid + 0.24) first = std::min(first, e.at);
    return first;
}
static int velocityAt(const std::vector<Ev>& events, double grid, int note)
{
    for (const auto& e : events)
        if (e.on && e.note == note && e.at >= grid - 1.0e-9 && e.at < grid + 0.24) return e.value;
    return -1;
}

int main()
{
    using Q = PnordeChordBuilder::Quality;
    using E = PnordeChordExtensions::Tension;
    const auto bit = [](E e) { return Mask(1) << unsigned(e); };
    // --- YOUR CHORDS: parsing ------------------------------------------------------
    {
        auto p = user::parse("C Am F G7", 0);
        CHECK(p.ok && p.bars == 4 && p.perBar == 1 && p.tokens.size() == 4, "C Am F G7: 4 bars");
        if (p.ok)
        {
            CHECK(p.tokens[0].degree == 0 && p.tokens[0].quality == int(Q::Major), "C");
            CHECK(p.tokens[1].degree == 9 && p.tokens[1].quality == int(Q::Minor), "Am");
            CHECK(p.tokens[2].degree == 5 && p.tokens[3].degree == 7 && p.tokens[3].quality == int(Q::Dominant7), "F G7");
        }
        p = user::parse("Dm7 G7 | Cmaj7", 0);
        CHECK(p.ok && p.perBar == 2 && p.bars == 2 && p.tokens.size() == 4 && p.tokens[3].hold, "two per bar + hold");
        if (p.ok) CHECK(p.tokens[2].quality == int(Q::Major7) && p.tokens[0].quality == int(Q::Minor7), "maj7 / m7");
        p = user::parse("ii7 V7 Imaj7 -", 0);
        CHECK(p.ok && p.tokens.size() == 4 && p.tokens[1].degree == 7 && p.tokens[3].hold, "Roman numerals + hold");
        p = user::parse("D G A", 7);                   // key G: D = V, G = I, A = II
        CHECK(p.ok && p.tokens[0].degree == 7 && p.tokens[1].degree == 0 && p.tokens[2].degree == 2, "relative to the key");
        p = user::parse("C/E Bb F#m7b5 B7b9 G7alt", 0);
        CHECK(p.ok, "a dense line parses (%s)", p.error.c_str());
        if (p.ok)
        {
            CHECK(p.tokens[0].bassDegree == 4, "C/E bass");
            CHECK(p.tokens[1].degree == 10, "Bb");
            CHECK(p.tokens[2].degree == 6 && p.tokens[2].quality == int(Q::HalfDiminished7), "F#m7b5");
            CHECK(p.tokens[3].quality == int(Q::Dominant7) && (p.tokens[3].tensions & bit(E::Flat9)), "B7b9");
            CHECK(p.tokens[4].quality == int(Q::Dominant7) && (p.tokens[4].tensions & bit(E::Flat13)), "G7alt");
        }
        p = user::parse("Ab6/9 Esus4 | C11 D5", 0);
        CHECK(p.ok && p.perBar == 2, "6/9 is not a bar line (%s)", p.error.c_str());
        if (p.ok)
        {
            CHECK(p.tokens[0].quality == int(Q::Major6) && (p.tokens[0].tensions & bit(E::Nine)), "Ab6/9");
            CHECK(p.tokens[1].quality == int(Q::Sus4), "Esus4");
            CHECK(p.tokens[2].quality == int(Q::Dominant7Sus4) && (p.tokens[2].tensions & bit(E::Nine)), "C11 = 9sus4");
            CHECK(p.tokens[3].power, "D5");
        }
        // PNORDE's own symbols (what FROM LANE writes).
        p = user::parse(user::ascii("C\xE2\x99\xAFm7 F\xE2\x99\xAF" "7\xE2\x99\xAD" "9 B\xCE\x94" "7 G\xC2\xB0" "7 D\xC3\xB8" "7"), 0);
        CHECK(p.ok && p.tokens.size() == 5, "unicode symbols (%s)", p.error.c_str());
        if (p.ok)
        {
            CHECK(p.tokens[0].degree == 1 && p.tokens[0].quality == int(Q::Minor7), "C#m7");
            CHECK(p.tokens[1].tensions & bit(E::Flat9), "F#7b9");
            CHECK(p.tokens[2].quality == int(Q::Major7) && p.tokens[3].quality == int(Q::Diminished7)
                  && p.tokens[4].quality == int(Q::HalfDiminished7), "maj7 / dim7 / half-dim");
        }
        // FROM LANE names (from builder recipes) read back as the same chord.
        int roundTrips = 0;
        for (int q = 0; q < int(Q::Count); ++q)
            for (Mask m : { Mask(0), bit(E::Nine), bit(E::Nine) | bit(E::Thirteen), bit(E::Flat9) | bit(E::Flat13),
                            bit(E::Sharp9) | bit(E::Sharp11), bit(E::Nine) | bit(E::Eleven), bit(E::Sharp5) })
            {
                if (!PnordeChordExtensions::valid(q, m)) continue;
                for (int root : { 0, 3, 6, 10 })
                    for (int bass : { -1, (root + 4) % 12 })
                    {
                        const auto name = user::nameOf(root, q, m, bass);
                        std::string why;
                        const auto t = user::parseName(name, 0, why);
                        CHECK(t.ok && why.empty() && t.quality == q && t.tensions == m && t.degree == root
                              && t.bassDegree == bass, "round trip %s", name.c_str());
                        ++roundTrips;
                    }
            }
        CHECK(roundTrips > 200, "round trips tried (%d)", roundTrips);
        // A whole FROM LANE line: commas inside brackets are not chord separators.
        p = user::parse("Dm7(9,11) G7(9,13) | Am7(9,11) Eb7(9,13)", 0);
        CHECK(p.ok && p.bars == 2 && p.perBar == 2 && p.tokens.size() == 4, "FROM LANE line reads back (%s)", p.error.c_str());
        p = user::parse("C, Am, F, G", 0);
        CHECK(p.ok && p.bars == 4, "commas between chords still separate them");
        CHECK(!user::parse("H7", 0).ok, "H7 is not a chord");
        CHECK(!user::parse("C | D | E | F | G | A | B | C | D", 0).ok, "9 bars refused");
        CHECK(!user::parse("C D E | F", 0).ok, "3 chords in a bar refused");
        CHECK(!user::parse("- C", 0).ok, "can't start with a hold");
        CHECK(!user::parse("   ", 0).ok, "empty");
        CHECK(user::guessScale(user::parse("C F G C", 0).tokens) == 1, "C F G -> major");
        const int minorGuess = user::guessScale(user::parse("Am Dm E7 Am", 9).tokens);
        CHECK(minorGuess == 9 || minorGuess == 2, "Am Dm E7 -> minor family (%d)", minorGuess);
    }
    // --- YOUR CHORDS: EXACT keeps every chord as typed ------------------------------------
    {
        Options o; o.genre = Jazz; o.performer = keys; o.progression = -3; o.userChords = "C Am F G7";
        o.treatment = 0; o.extensions = 100; o.seed = 5;
        const auto r = generate(o);
        CHECK(r.valid && r.user && r.userError.empty(), "exact valid");
        CHECK(r.bars == 4 && r.chords.size() == 4, "4 bars, 4 chords");
        const int qualities[4] { int(Q::Major), int(Q::Minor), int(Q::Major), int(Q::Dominant7) };
        const int roots[4] { 0, 9, 5, 7 };
        for (int s = 0; s < 4 && s < static_cast<int>(r.chords.size()); ++s)
            CHECK(r.chords[size_t(s)].quality == qualities[s] && r.chords[size_t(s)].root == roots[s]
                  && r.chords[size_t(s)].tensions == 0, "slot %d exactly as typed", s);
        // COLOUR on the same chords adds this genre's colour.
        o.treatment = 1;
        const auto c = generate(o);
        int coloured = 0;
        for (size_t s = 0; s < c.chords.size(); ++s)
            coloured += c.chords[s].quality != r.chords[s].quality || c.chords[s].tensions != 0;
        CHECK(c.valid && coloured >= 2, "COLOUR adds 7ths / tensions (%d)", coloured);
        // Short progressions loop to the chosen length; bars typed are reported.
        o.userChords = "Dm7 | G7 | Cmaj7"; o.bars = 2;
        const auto three = generate(o);
        CHECK(three.valid && three.userBars == 3 && three.bars == 4, "3 bars typed -> 4 bars");
        o.userChords = "Cmaj7 X9";
        const auto bad = generate(o);
        CHECK(!bad.valid && !bad.userError.empty(), "a typo is reported, nothing is written");
        // The key moves the chords; Roman numerals follow it.
        o.userChords = "I vi IV V"; o.key = 2; o.treatment = 0; o.bars = 4;
        const auto inD = generate(o);
        CHECK(inD.valid && inD.chords[0].root == 2 && inD.chords[1].root == 11, "I vi in D = D Bm");
    }
    // --- REHARMONISE: substitutes + approach chords, a new one each REROLL ---------------------
    {
        Options o; o.genre = Jazz; o.performer = keys; o.progression = -3; o.userChords = "C Am Dm G7";
        o.treatment = 2; o.complexity = 100;
        std::set<std::string> versions;
        int approaches = 0, substitutes = 0;
        for (std::uint32_t seed = 1; seed <= 12; ++seed)
        {
            o.seed = seed;
            const auto r = generate(o);
            CHECK(r.valid && r.perBar == 2 && r.chords.size() == 8, "reharmonised: two chords per bar");
            CHECK(r.reharm.size() == r.chords.size(), "a mark per slot");
            std::string line;
            for (size_t s = 0; s < r.chords.size(); ++s)
            {
                line += r.chords[s].symbol + " ";
                if (r.reharm[s] == 2) { ++approaches; CHECK(s % 2 == 1, "approach chords sit on the half bar"); }
                if (r.reharm[s] == 1) ++substitutes;
            }
            CHECK(r.chords[0].root == 0, "the first chord is never replaced");
            versions.insert(line);
        }
        CHECK(approaches > 12, "approach chords appear (%d)", approaches);
        CHECK(substitutes > 0, "substitutes appear (%d)", substitutes);
        CHECK(versions.size() >= 6, "every REROLL is another reharmonisation (%d)", static_cast<int>(versions.size()));
        // Approach chords lead somewhere: V7 of the next chord, its tritone sub,
        // a passing dim7 or a backdoor bVII7.
        o.seed = 3;
        const auto r = generate(o);
        for (size_t s = 1; s < r.chords.size(); s += 2)
        {
            if (r.reharm[s] != 2) continue;
            const int next = r.chords[(s + 1) % r.chords.size()].root;
            const int interval = ((r.chords[s].root - next) % 12 + 12) % 12;
            CHECK(interval == 7 || interval == 1 || interval == 11 || (next == 0 && r.chords[s].root == 10),
                  "approach %d -> %d leads into the next chord", r.chords[s].root, next);
        }
    }
    // --- VOICING: chosen, or a new suitable one each REROLL ---------------------------------
    {
        Options o; o.genre = Pop; o.performer = keys; o.progression = -3; o.userChords = "C Am F G";
        o.treatment = 1; o.extensions = 60;
        o.voicing = PnordeAdvancedVoicings::RootlessA;
        const auto r = generate(o);
        CHECK(r.valid && r.voicingKind == PnordeAdvancedVoicings::RootlessA, "chosen voicing used");
        for (const auto& c : r.chords) CHECK(c.voicing == PnordeAdvancedVoicings::RootlessA, "every chord rootless A");
        o.voicing = -2;
        std::set<int> kinds;
        const auto allowed = voicingChoices(keys, profile(Pop).plans[size_t(keys - 1)].voicing);
        for (std::uint32_t seed = 1; seed <= 30; ++seed)
        {
            o.seed = seed;
            const auto v = generate(o);
            kinds.insert(v.voicingKind);
            CHECK(std::find(allowed.begin(), allowed.end(), v.voicingKind) != allowed.end(), "a keys voicing");
        }
        CHECK(kinds.size() >= 4, "REROLL varies the voicing (%d kinds)", static_cast<int>(kinds.size()));
        const auto guitarList = voicingChoices(guitar, PnordeAdvancedVoicings::GuitarComp);
        for (int k : guitarList)
            CHECK(k == 0 || k == PnordeAdvancedVoicings::GuitarComp || k == PnordeAdvancedVoicings::GuitarShell
                  || k == PnordeAdvancedVoicings::Ukulele, "guitar only gets fretted shapes");
        // Close voicings stay close: smooth voice leading through YOUR CHORDS.
        o.voicing = 0; o.treatment = 0; o.userChords = "C Am | F G | C Am | F G";
        const auto close = generate(o);
        double total = 0.0;
        for (size_t s = 1; s < close.chords.size(); ++s)
        {
            const auto& a = close.chords[s - 1];
            const auto& b = close.chords[s];
            double sum = 0.0;
            for (int i = 0; i < b.count; ++i)
            {
                int best = 127;
                for (int j = 0; j < a.count; ++j) best = std::min(best, std::abs(b.notes[size_t(i)] - a.notes[size_t(j)]));
                sum += best;
            }
            total += sum / std::max(1, b.count);
        }
        const double moved = total / std::max<size_t>(1, close.chords.size() - 1);
        CHECK(close.valid && moved < 3.0, "close voicings move little (%.2f)", moved);
    }
    // --- GROOVE templates ----------------------------------------------------------------
    {
        using namespace PnordeGroove;
        const double perMs = 120.0 / 60000.0;
        for (int t = 0; t < templateCount; ++t)
        {
            const auto& g = get(t);
            CHECK(g.name && g.shortName && g.about, "template %d named", t);
            for (int i = 0; i < 16; ++i)
            {
                CHECK(g.timing[size_t(i)] >= 0 && g.timing[size_t(i)] <= 50, "template %d timing %d in range", t, i);
                CHECK(g.velocity[size_t(i)] >= 60 && g.velocity[size_t(i)] <= 125, "template %d velocity %d in range", t, i);
            }
            for (double x = 0.0; x < 4.0; x += 0.0625)
            {
                const double d = offsetBeats(t, x, 100, perMs);
                CHECK(d >= 0.0 && d <= maxOffsetMs * perMs + 1.0e-12, "never early, at most 45 ms");
                CHECK(offsetBeats(t, x, 0, perMs) == 0.0 && velocityScale(t, x, 0) == 1.0, "depth 0 = grid");
            }
        }
        CHECK(std::abs(offsetBeats(laidBack, 1.0, 100, perMs) - 0.14 * 0.25) < 1e-9, "LAID BACK backbeat +14%% of a 16th");
        CHECK(std::abs(offsetBeats(laidBack, 1.0, 50, perMs) - 0.07 * 0.25) < 1e-9, "depth scales");
        // Interpolated between 16ths (triplets): halfway = the mean.
        CHECK(std::abs(timingPercent(swing16, 0.125) - 8.0) < 1e-9, "interpolation");
        // 45 ms cap at a slow tempo.
        const double slow = 40.0 / 60000.0;
        CHECK(std::abs(offsetBeats(afro, 0.5, 100, slow) - maxOffsetMs * slow) < 1e-9, "45 ms cap at 40 BPM");
        // DRIFT: smooth, bounded, deterministic, not constant, mean near 0.
        double sum = 0.0, maxJump = 0.0, lo = 1.0, hi = -1.0;
        double last = drift(0.0, 7u);
        for (int i = 1; i <= 20000; ++i)
        {
            const double x = i * 0.01;
            const double v = drift(x, 7u);
            CHECK(v >= -1.0 && v <= 1.0, "drift bounded");
            maxJump = std::max(maxJump, std::abs(v - last));
            sum += v; lo = std::min(lo, v); hi = std::max(hi, v);
            last = v;
        }
        CHECK(maxJump < 0.03, "drift is smooth (%.4f per 1/100 beat)", maxJump);
        CHECK(hi - lo > 0.6, "drift wanders (%.2f)", hi - lo);
        CHECK(std::abs(sum / 20000.0) < 0.25, "drift centred (%.3f)", sum / 20000.0);
        CHECK(drift(13.37, 7u) == drift(13.37, 7u) && drift(13.37, 7u) != drift(13.37, 8u), "seeded and repeatable");
        // Correlated: neighbours a 16th apart are far more alike than a random pair.
        double near = 0.0, far = 0.0;
        for (int i = 0; i < 400; ++i)
        {
            near += std::abs(drift(i * 1.7, 3u) - drift(i * 1.7 + 0.25, 3u));
            far += std::abs(drift(i * 1.7, 3u) - drift(i * 1.7 + 37.0, 3u));
        }
        CHECK(near * 2.0 < far, "drift is correlated (near %.2f, far %.2f)", near, far);
        // VOICE BALANCE
        CHECK(voiceBalance(3, 4, 100) > 1.1 && voiceBalance(1, 4, 100) < 0.95 && voiceBalance(0, 4, 100) > 1.0, "top / inner / bass");
        CHECK(voiceBalance(3, 4, 0) == 1.0 && voiceBalance(1, 2, 100) == 1.0, "off / two notes: flat");
        // Phrased melody velocities.
        CHECK(melodyVelocity(60, 0, 0.0, 0.5, 0.0) > melodyVelocity(60, 1, 0.0, 0.5, 0.0), "downbeat louder");
        CHECK(melodyVelocity(60, 2, 8.0, 0.5, 0.0) > melodyVelocity(60, 2, -8.0, 0.5, 0.0), "higher = louder");
        CHECK(melodyVelocity(60, 2, 0.0, 0.5, 0.0) > melodyVelocity(60, 2, 0.0, 0.0, 0.0), "the phrase grows to its middle");
        CHECK(melodyVelocity(200, 0, 50.0, 0.5, 1.0) == 100 && melodyVelocity(-50, 1, -50.0, 0.0, -1.0) == 25, "clamped");
    }
    // --- the performer plays the groove ------------------------------------------------------
    {
        const int chord[4] { 48, 55, 60, 64 };
        auto s = blockSetup(chord, 4);
        const auto grid = perform(s, 4.0);
        s.groove = PnordeGroove::laidBack; s.grooveDepth = 100; s.driftSeed = 1;
        const auto laid = perform(s, 4.0);
        CHECK(std::abs(firstOn(grid, 1.0) - 1.0) < 1e-9, "grid: on the beat");
        CHECK(std::abs(firstOn(laid, 1.0) - (1.0 + 0.14 * 0.25)) < 1e-6, "LAID BACK: beat 2 lands 14%% of a 16th late (%.4f)", firstOn(laid, 1.0));
        CHECK(std::abs(firstOn(laid, 0.5) - (0.5 + 0.16 * 0.25)) < 1e-6, "LAID BACK: the off-8th 16%% late");
        CHECK(std::abs(firstOn(laid, 0.0) - (0.0 + 0.06 * 0.25)) < 1e-6, "LAID BACK: the one 6%% late");
        s.groove = PnordeGroove::backbeat; s.driftSeed = 0;
        const auto back = perform(s, 4.0);
        CHECK(velocityAt(back, 1.0, 64) > velocityAt(back, 1.5, 64), "BACKBEAT: beat 2 louder than its off-beat (%d / %d)",
              velocityAt(back, 1.0, 64), velocityAt(back, 1.5, 64));
        // VOICE BALANCE inside one chord.
        auto b = blockSetup(chord, 4);
        const auto flat = perform(b, 1.0);
        b.balance = 100;
        const auto sung = perform(b, 1.0);
        CHECK(velocityAt(sung, 0.5, 64) > velocityAt(flat, 0.5, 64) && velocityAt(sung, 0.5, 55) < velocityAt(flat, 0.5, 55),
              "top note up, inner voice down (%d>%d, %d<%d)", velocityAt(sung, 0.5, 64), velocityAt(flat, 0.5, 64),
              velocityAt(sung, 0.5, 55), velocityAt(flat, 0.5, 55));
        // Nothing new switched on = the old performance, event for event.
        auto old = blockSetup(chord, 4);
        old.humanise = 50; old.seed = 9;
        const auto a1 = perform(old, 4.0);
        old.driftSeed = 0x50d0u;
        const auto a2 = perform(old, 4.0);
        CHECK(a1.size() == a2.size(), "humanise still deterministic");
        for (const auto& e : a2)
            if (e.on && e.note < 128)
            {
                const double beat = std::round(e.at * 2.0) / 2.0;
                CHECK(e.at >= beat - 1e-9 && e.at - beat < 0.03, "HUMAN never early, a few ms late (%.4f)", e.at - beat);
            }
    }
    // --- the composer chooses a groove per genre ----------------------------------------------
    {
        Options o; o.genre = Bossa;
        auto r = generate(o);
        CHECK(r.groove == PnordeGroove::samba && r.grooveDepth == 60, "bossa: samba lilt");
        o.genre = Techno;
        r = generate(o);
        CHECK(r.groove == PnordeGroove::off, "techno: on the grid");
        o.groove = PnordeGroove::drunk;
        r = generate(o);
        CHECK(r.groove == PnordeGroove::drunk && r.grooveDepth == 60, "a chosen groove on a grid genre gets a usable depth");
        o.grooveDepth = 30; o.balance = 0;
        r = generate(o);
        CHECK(r.grooveDepth == 30 && r.balance == 0, "explicit depth / balance");
        Options k; k.genre = Pop; k.performer = keys;
        CHECK(generate(k).balance == defaultBalance(keys) && defaultBalance(keys) > defaultBalance(synth), "keys voice the top line");
        // Melody velocities stay in range and phrase.
        Options m; m.genre = Pop; m.mode = melodyOnly; m.bars = 4; m.seed = 11;
        r = generate(m);
        int low = 127, high = 0;
        for (int i = 0; i < r.melody.length; ++i)
            if (r.melody.gates[size_t(i)])
            { low = std::min(low, r.melody.velocity[size_t(i)]); high = std::max(high, r.melody.velocity[size_t(i)]); }
        CHECK(r.hasMelody && low >= 25 && high <= 100 && high - low >= 15, "melody dynamics %d..%d", low, high);
    }
    if (failures == 0) std::printf("PNORDE v0.9.5 CONTROL tests passed\n");
    return failures == 0 ? 0 : 1;
}
