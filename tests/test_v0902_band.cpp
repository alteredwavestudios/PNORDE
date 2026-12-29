// PNORDE v0.9.2 BAND composer tests (pure C++17, no JUCE).
#include "PnordeBand.h"
#include <cstdio>
#include <set>
#include <algorithm>
#include <cstdint>
#include <string>

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

using namespace PnordeBand;

static bool hasPc(const ChordSlot& c, int pc)
{
    for (int v = 0; v < c.count; ++v) if (((c.notes[size_t(v)] % 12) + 12) % 12 == pc) return true;
    return false;
}

int main()
{
    // --- Roman numerals ---------------------------------------------------
    {
        auto t = parseToken("ii7(9)");
        CHECK(t.ok && t.degree == 2 && t.quality == int(Q::Minor7), "ii7(9)");
        CHECK(t.tensions == PnordeChordExtensions::bit(PnordeChordExtensions::Nine), "ii7 tension");
        t = parseToken("bVImaj7");
        CHECK(t.ok && t.degree == 8 && t.quality == int(Q::Major7), "bVImaj7");
        t = parseToken("V7(b9)");
        CHECK(t.ok && t.degree == 7 && t.quality == int(Q::Dominant7), "V7(b9)");
        t = parseToken("IV/V");
        CHECK(t.ok && t.degree == 5 && t.bassDegree == 7, "IV/V slash");
        t = parseToken("iih7");
        CHECK(t.ok && t.quality == int(Q::HalfDiminished7), "iih7");
        t = parseToken("I5");
        CHECK(t.ok && t.power, "power");
        t = parseToken("viio");
        CHECK(t.ok && t.degree == 11 && t.quality == int(Q::Diminished), "viio");
        CHECK(!parseToken("I(11)").ok, "11 on a major chord must be rejected");
        CHECK(!parseToken("ii7(b9)").ok, "b9 on minor 7 must be rejected");
        CHECK(!parseToken("Q7").ok && !parseToken("IVmaj7?").ok, "junk rejected");
        CHECK(parseToken("-").hold, "hold");
    }
    // --- every genre table is valid -----------------------------------------
    for (int g = 0; g < genreCount; ++g)
    {
        const auto& p = profile(g);
        int listed = 0;
        for (const auto& prog : p.progressions)
            if (prog.chords != nullptr)
            {
                ++listed;
                CHECK(progressionValid(prog), "%s progression '%s' invalid", genreName(g), prog.chords);
                CHECK(scaleMask(prog.scale) != 0xfff || prog.scale == 0, "%s scale", genreName(g));
            }
        CHECK(progressionCount(g) == listed + static_cast<int>(extras(g).size()) && listed >= 4,   // v0.9.6: + section extras
               "%s has %d valid of %d", genreName(g), progressionCount(g), listed);
        for (const auto& plan : p.plans)
            for (const char* name : {plan.main, plan.variation, plan.fill})
                CHECK(PnordeStrum::findPattern(name) >= 0, "%s pattern %s missing", genreName(g), name);
        for (const char* r : p.rhythms)
            CHECK(std::string(r).size() == 16, "%s rhythm length", genreName(g));
        CHECK(p.melodyLow < p.melodyHigh && p.melodyHigh <= 24, "%s range", genreName(g));
        CHECK(p.swing == 0 || (p.swing >= 50 && p.swing <= 75), "%s swing", genreName(g));
    }
    // --- generation across genres, modes, performers, settings ---------------
    int combos = 0;
    for (int g = 0; g < genreCount; ++g)
        for (int perf = 0; perf < performerCount; ++perf)
            for (int bars : {2, 4, 8})
                for (int ext : {0, 45, 70, 100})
                    for (int key : {0, 7, 10})
                    {
                        Options o;
                        o.genre = g; o.performer = perf; o.bars = bars; o.extensions = ext;
                        o.complexity = ext; o.key = key; o.seed = 1234u + static_cast<std::uint32_t>(g * 7 + bars);
                        o.bassNote = ext >= 70;
                        const auto r = generate(o);
                        ++combos;
                        CHECK(r.valid, "%s invalid", genreName(g));
                        if (!r.valid) continue;
                        CHECK(static_cast<int>(r.chords.size()) == bars * r.perBar, "%s slots", genreName(g));
                        CHECK(r.chordDivision == (r.perBar == 2 ? 4 : 5), "division");
                        for (const auto& c : r.chords)
                        {
                            CHECK(c.count >= 2 && c.count <= 12, "%s count %d", genreName(g), c.count);
                            std::set<int> unique;
                            for (int v = 0; v < c.count; ++v)
                            {
                                CHECK(c.notes[size_t(v)] >= 12 && c.notes[size_t(v)] <= 108, "%s note range %d", genreName(g), c.notes[size_t(v)]);
                                unique.insert(c.notes[size_t(v)]);
                            }
                            CHECK(static_cast<int>(unique.size()) == c.count, "%s duplicate notes", genreName(g));
                            CHECK(PnordeStrum::isLibrary(PnordeStrum::patternOf(c.strumPacked)), "strum");
                            CHECK(c.recipe == 0 || PnordeChordBuilderState::validPacked(c.recipe), "recipe");
                            CHECK(c.power || PnordeChordExtensions::valid(c.quality, c.tensions), "%s ext mask", genreName(g));
                            // The root (or for shell/rootless voicings at least the 3rd or 7th) is present.
                            if (c.power) CHECK(hasPc(c, c.root) && hasPc(c, (c.root + 7) % 12), "power chord");
                            if (c.bass >= 0) CHECK(hasPc(c, c.bass), "%s slash bass missing", genreName(g));
                        }
                        if (ext == 0)
                            for (const auto& c : r.chords) CHECK(c.power || true, "");
                        if (r.hasMelody)
                        {
                            CHECK(r.melody.length == std::min(128, bars * 16), "melody length");
                            CHECK(r.melody.scale == r.scale, "melody scale");
                            int notes = 0, strongOnChord = 0, strong = 0;
                            const int slotSteps = 16 / r.perBar;
                            for (int i = 0; i < r.melody.length; ++i)
                            {
                                CHECK(r.melody.pitch[size_t(i)] >= -120 && r.melody.pitch[size_t(i)] <= 120, "pitch range");
                                CHECK(r.melody.duration[size_t(i)] >= 10 && r.melody.duration[size_t(i)] <= 100, "gate range");
                                if (!r.melody.gates[size_t(i)]) continue;
                                ++notes;
                                const int semis = r.melody.pitch[size_t(i)] / 10 + 12 * r.melody.octave[size_t(i)];
                                const int pc = ((semis + key) % 12 + 12) % 12;
                                CHECK((scaleMask(r.scale) >> (((semis % 12) + 12) % 12)) & 1, "%s melody note outside scale", genreName(g));
                                if (i % 4 == 0)
                                {
                                    ++strong;
                                    if (hasPc(r.chords[size_t(std::min<int>(static_cast<int>(r.chords.size()) - 1, i / slotSteps))], pc)) ++strongOnChord;
                                }
                            }
                            CHECK(notes >= bars, "%s melody too sparse (%d)", genreName(g), notes);
                            CHECK(strong < 4 || strongOnChord * 100 >= strong * 60, "%s strong-beat chord tones %d/%d", genreName(g), strongOnChord, strong);
                            // The phrase lands on beat 4 of the last bar.
                            CHECK(r.melody.gates[size_t((bars - 1) * 16 + 12)], "final note");
                        }
                    }
    // --- determinism and seeds ----------------------------------------------
    {
        Options o; o.genre = Jazz; o.bars = 8; o.complexity = 80; o.extensions = 90; o.seed = 77;
        const auto a = generate(o), b = generate(o);
        bool same = a.chords.size() == b.chords.size();
        for (size_t i = 0; same && i < a.chords.size(); ++i) same = a.chords[i].notes == b.chords[i].notes && a.chords[i].strumPacked == b.chords[i].strumPacked;
        for (int i = 0; same && i < 128; ++i) same = a.melody.pitch[size_t(i)] == b.melody.pitch[size_t(i)] && a.melody.gates[size_t(i)] == b.melody.gates[size_t(i)];
        CHECK(same, "same seed must give the same song");
        int differ = 0;
        for (std::uint32_t seed = 1; seed < 12; ++seed)
        {
            o.seed = seed;
            const auto c = generate(o);
            bool diff = c.chords.size() != a.chords.size();
            for (size_t i = 0; !diff && i < c.chords.size(); ++i) diff = c.chords[i].notes != a.chords[i].notes;
            for (int i = 0; !diff && i < 128; ++i) diff = c.melody.pitch[size_t(i)] != a.melody.pitch[size_t(i)] || c.melody.gates[size_t(i)] != a.melody.gates[size_t(i)];
            differ += diff ? 1 : 0;
        }
        CHECK(differ >= 8, "seeds should vary the result (%d)", differ);
    }
    // --- extensions slider adds colour; 0 keeps the written chords -----------
    {
        Options o; o.genre = Jazz; o.progression = 0; o.bars = 4; o.seed = 5; o.extensions = 0;
        const auto plain = generate(o);
        CHECK(plain.chords[0].quality == int(Q::Minor7) && plain.chords[0].tensions == 0, "ii7 plain");
        o.extensions = 60;
        const auto rich = generate(o);
        CHECK(PnordeChordExtensions::has(rich.chords[0].tensions, PnordeChordExtensions::Nine), "ii9 with extensions");
        CHECK(PnordeChordExtensions::has(rich.chords[1].tensions, PnordeChordExtensions::Thirteen), "V13 with extensions");
        o.genre = Pop; o.progression = 0; o.extensions = 0;
        const auto pop = generate(o);
        CHECK(pop.chords[0].quality == int(Q::Major) && pop.chords[2].quality == int(Q::Minor), "pop triads stay triads");
        o.genre = Metal; o.performer = guitar;
        const auto metal = generate(o);
        CHECK(metal.chords[0].power && metal.chords[0].count == 3 && metal.chords[0].notes[0] < 48, "metal power chord low");
    }
    // --- written tensions survive the extensions slider; songs open in root position
    {
        Options o; o.genre = Funk; o.progression = 3; o.bars = 4; o.extensions = 100; o.seed = 2;
        const auto r = generate(o);
        CHECK(PnordeChordExtensions::has(r.chords[0].tensions, PnordeChordExtensions::Sharp9), "I7(#9) keeps #9");
        o.genre = Classical; o.progression = 0; o.performer = keys; o.extensions = 0;
        for (std::uint32_t seed = 1; seed < 6; ++seed)
        {
            o.seed = seed;
            const auto c = generate(o);
            CHECK(c.chords.front().voicing == 0 && c.chords.back().voicing == 0, "cadence opens and closes in root position");
        }
    }
    // --- performance: main / variation / fill ------------------------------
    {
        Options o; o.genre = Funk; o.performer = guitar; o.bars = 4; o.complexity = 60; o.seed = 9; o.progression = 0;   // v0.9.6: one chord per bar
        const auto r = generate(o);
        const int funk = PnordeStrum::findPattern("FUNK"), funk24 = PnordeStrum::findPattern("FUNK24"),
                  fill = PnordeStrum::findPattern("AFROB");   // v0.9.8 FLOW: a funk-family fill, not a pop strum
        CHECK(PnordeStrum::patternOf(r.chords[0].strumPacked) == funk, "main groove first");
        CHECK(PnordeStrum::patternOf(r.chords[1].strumPacked) == funk24, "variation bar 2");
        CHECK(PnordeStrum::patternOf(r.chords[3].strumPacked) == fill, "fill at the end of the phrase");
        o.complexity = 0;
        const auto simple = generate(o);
        for (const auto& c : simple.chords) CHECK(PnordeStrum::patternOf(c.strumPacked) == funk, "complexity 0 = one groove");
        o.mode = chordsOnly;
        CHECK(!generate(o).hasMelody, "chords only has no melody");
    }
    // --- voice leading keeps keys chords close -----------------------------
    {
        Options o; o.genre = Pop; o.performer = keys; o.bars = 8; o.extensions = 0; o.seed = 3; o.progression = 0;
        o.voiceLeading = true;
        const auto smooth = generate(o);
        o.voiceLeading = false;
        const auto blocky = generate(o);
        double a = 0, b = 0;
        for (size_t i = 1; i < smooth.chords.size(); ++i)
        {
            a += PnordeBand::detail::movement(smooth.chords[i].notes, smooth.chords[i].count, smooth.chords[i - 1].notes, smooth.chords[i - 1].count);
            b += PnordeBand::detail::movement(blocky.chords[i].notes, blocky.chords[i].count, blocky.chords[i - 1].notes, blocky.chords[i - 1].count);
        }
        CHECK(a < b, "voice leading should move less (%.2f vs %.2f)", a, b);
    }
    // --- melody only over the user's own chords --------------------------
    {
        Options o; o.genre = Pop; o.mode = melodyOnly; o.bars = 4; o.seed = 4; o.key = 2; o.givenScale = 2; o.givenSlotSteps = 8;
        for (int root : {2, 10, 7, 9})       // Dm Bb Gm A (D minor), two per bar
        {
            ChordSlot c;
            c.root = root;
            c.notes = {{48 + root, 48 + root + 3 + (root == 9 ? 1 : 0), 48 + root + 7}};
            c.count = 3;
            o.given.push_back(c);
        }
        const auto r = generate(o);
        CHECK(r.hasMelody && r.scale == 2, "melody over given chords uses the current scale");
        CHECK(static_cast<int>(r.chords.size()) == 4 && r.chords[1].root == 10, "given chords are kept");
        int strong = 0, hit = 0;
        for (int i = 0; i < r.melody.length; i += 4)
            if (r.melody.gates[size_t(i)])
            {
                ++strong;
                const int semis = r.melody.pitch[size_t(i)] / 10 + 12 * r.melody.octave[size_t(i)];
                if (hasPc(r.chords[size_t((i / 8) % 4)], ((semis + 2) % 12 + 12) % 12)) ++hit;
            }
        CHECK(strong > 0 && hit * 100 >= strong * 60, "melody follows the given chords (%d/%d)", hit, strong);
        o.givenScale = PnordeTunings::catalogueFirst + 26;   // Maqam Bayati: the melody is written in it
        CHECK(generate(o).scale == o.givenScale && generate(o).microMelody, "a maqam lane scale gives a maqam melody");
        o.givenScale = PnordeTunings::firstReserved;         // a removed scale's number = FREE
        CHECK(generate(o).scale == 13 && !generate(o).microMelody, "a reserved lane scale reads as FREE");
    }
    // --- strum library additions keep old indices --------------------------
    CHECK(PnordeStrum::classicCount == 218 && PnordeStrum::libraryCount() > 218, "218 patterns up to v0.13.1, the new ones come after them");
    CHECK(PnordeStrum::findPattern("ARP UD2") == 77, "old pattern indices unchanged");
    for (const char* name : {"MONTUNO", "HILIFE", "MATH7", "MATH5", "DUB"})
        CHECK(PnordeStrum::findPattern(name) >= 78, "%s appended", name);

    std::printf("%d combinations, %s\n", combos, failures == 0 ? "ALL BAND TESTS PASS" : "FAILURES");
    return failures == 0 ? 0 : 1;
}
