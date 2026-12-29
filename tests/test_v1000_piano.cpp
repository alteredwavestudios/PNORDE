// v0.10.0 PIANO tests (JUCE-free): the two-hand model, piano voicings, the
// piano player in every genre, two-hand strum words and voice motion.
#include "PnordeBand.h"
#include "PnordeChordDiagram.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { if (++failures < 40) { std::printf("FAIL %s:%d  %s  ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } } while (0)
static std::string show(const int* n, int c)
{
    static const char* names[12] = { "C","Db","D","Eb","E","F","F#","G","Ab","A","Bb","B" };
    std::string s; const int left = PnordeHands::splitHands(n, c);
    for (int i = 0; i < c; ++i) s += (i == left && i > 0 ? "| " : "") + std::string(names[n[i] % 12]) + std::to_string(n[i] / 12 - 1) + " ";
    return s;
}
static void hands()
{
    using namespace PnordeHands;
    const int close[3] { 60, 64, 67 };
    CHECK(splitHands(close, 3) == 0, "a close triad is one hand");
    const int two[6] { 36, 48, 60, 64, 67, 71 };
    CHECK(splitHands(two, 6) == 2, "bass octave left, chord right: %d", splitHands(two, 6));
    CHECK(playable(two, 6), "two hands reach it");
    const int wide[4] { 36, 60, 84, 96 };
    CHECK(!playable(wide, 4), "nobody reaches C2 C4 C6 C7");
    const int tenth[6] { 36, 43, 52, 60, 64, 67 };
    CHECK(splitHands(tenth, 6) == 3, "root-5th-10th is the left hand");
    // Roughness: the same 3rd is rougher low down; an octave is the smoothest interval.
    CHECK(pairRoughness(36, 40) > 2.0 * pairRoughness(60, 64), "low 3rds are muddy %.3f %.3f", pairRoughness(36, 40), pairRoughness(60, 64));
    CHECK(pairRoughness(60, 61) > pairRoughness(60, 67) && pairRoughness(60, 67) > pairRoughness(60, 72), "m2 > P5 > P8");
    // Motion: symmetric, zero for the same chord, counts voices the old one-way measure missed.
    const int a[3] { 60, 64, 67 }, b[3] { 60, 65, 69 }, c[4] { 60, 64, 67, 84 };
    CHECK(std::abs(motion(a, 3, b, 3) - 1.0) < 1e-9 && std::abs(motion(b, 3, a, 3) - 1.0) < 1e-9, "C -> F/C moves 0+1+2");
    CHECK(motion(a, 3, a, 3) == 0.0 && motion(a, 3, c, 4) == motion(c, 4, a, 3) && motion(a, 3, c, 4) > 3.0, "a new top voice is counted");
}
static void voicings()
{
    using namespace PnordeAdvancedVoicings;
    int made = 0;
    double worst = 0.0;
    for (int q = 0; q < PnordeChordBuilder::qualityCount(); ++q)
        for (int root = 0; root < 12; ++root)
            for (int mask = 0; mask <= PnordeChordExtensions::allBits; ++mask)
            {
                const auto m = static_cast<PnordeChordExtensions::Mask>(mask);
                if (!PnordeChordExtensions::valid(q, m)) continue;
                const auto full = PnordeChordExtensions::generate(q, root, 0, m);
                for (int kind = PianoTwoHands; kind <= PianoOctaves; ++kind)
                {
                    if (!permitted(kind, q, full)) continue;
                    const auto v = arrange(full, root, q, kind);
                    CHECK(v.valid, "kind %d quality %d root %d mask %d has a position", kind, q, root, mask);
                    if (!v.valid) continue;
                    ++made;
                    CHECK(PnordeHands::playable(v.notes.data(), v.count), "%s playable: %s", name(kind), show(v.notes.data(), v.count).c_str());
                    std::array<bool, 12> has {}, source {};
                    for (int i = 0; i < full.count; ++i) source[size_t(full.notes[size_t(i)] % 12)] = true;
                    for (int i = 0; i < v.count; ++i) has[size_t(v.notes[size_t(i)] % 12)] = true;
                    const bool made5 = kind == PianoFifths || kind == PianoOpen;   // may add the plain 5th
                    for (int p = 0; p < 12; ++p) CHECK(!has[size_t(p)] || source[size_t(p)] || (made5 && p == (root + 7) % 12), "no invented notes");
                    const auto& r = PnordeChordBuilder::recipes[q];
                    if (kind != PianoFifths)
                        CHECK(has[size_t((root + r.intervals[1]) % 12)], "%s keeps the 3rd: %s", name(kind), show(v.notes.data(), v.count).c_str());
                    if (r.voices == 4 && kind != PianoFifths)
                        CHECK(has[size_t((root + r.intervals[3]) % 12)], "%s keeps the 7th: %s", name(kind), show(v.notes.data(), v.count).c_str());
                    if (kind != PianoLocked) CHECK(v.notes[0] % 12 == root, "root in the bass");
                    worst = std::max(worst, PnordeHands::roughness(v.notes.data(), v.count));
                }
            }
    std::printf("piano voicings: %d, roughest %.2f\n", made, worst);
    // A slash bass goes into the left hand.
    const auto c = PnordeChordExtensions::generate(0, 0, 0, 0);
    const auto e = withBass(arrange(c, 0, 0, PianoTwoHands), c, 0, 0, PianoTwoHands, 4, 2);
    CHECK(e.valid && e.notes[0] % 12 == 4 && e.symbol == "C/E" && e.count <= 6, "C/E: %s %s", e.symbol.c_str(), show(e.notes.data(), e.count).c_str());
}
static void words()
{
    using namespace PnordeStrum;
    const int two[6] { 36, 48, 60, 64, 67, 71 };
    const auto count = [&](const char* w) { return hitAt(w, 0, 6, two).voiceCount; };
    CHECK(count("L") == 2 && count("K") == 4 && count("j") == 1 && count("L+K") == 6, "left 2, right 4");
    CHECK(hitAt("J", 0, 6, two).voices[0] == 1 && hitAt("j", 0, 6, two).voices[0] == 0, "left hand fingers");
    const int triad[3] { 60, 64, 67 };
    CHECK(hitAt("j", 0, 3, triad).voices[0] == voiceOctaveBelow && hitAt("K", 0, 3, triad).voiceCount == 3, "one-hand chord: bass octave below");
    int pianos = 0;
    for (int k = 0; k < libraryCount(); ++k)
    {
        const auto& p = library()[size_t(k)];
        CHECK(p.name != nullptr && p.score != nullptr, "position %d filled", k);
        if (p.name == nullptr) break;
        CHECK(std::strlen(p.shortName) <= 7, "%s fits a cell", p.shortName);
        pianos += p.family == piano;
        for (int s = 0; s < scoreLength(p.score, 6); ++s) (void) hitAt(p.score, s, 6, two);
    }
    CHECK(pianos == 65, "65 piano patterns (45 before v0.14.0, 60 before v0.25.0), got %d", pianos);
}
static void player()
{
    using namespace PnordeBand;
    int chords = 0, bad = 0;
    double motionNew = 0.0;
    for (int g = 0; g < genreCount; ++g)
    {
        const auto names = PnordeFlow::instrumentation(g).picks[size_t(piano) - 1];
        for (int n = 0; n < 3; ++n) CHECK(PnordeFlow::findFor(piano, PnordeFlow::pickName(names, n)) >= 0, "%s: piano pattern %d of %s", genreName(g), n, names);
        for (std::uint32_t seed = 1; seed <= 12; ++seed)
            for (int ext : { 0, 45, 90 })
            {
                Options o; o.genre = g; o.performer = piano; o.seed = seed; o.extensions = ext; o.bars = 4; o.key = int(seed) % 12;
                const auto r = generate(o);
                CHECK(r.valid && r.performer == piano, "%s", genreName(g));
                for (size_t i = 0; i < r.chords.size(); ++i)
                {
                    const auto& c = r.chords[i];
                    ++chords;
                    if (!PnordeHands::playable(c.notes.data(), c.count)) { ++bad; if (bad < 6) std::printf("stretch %s %s: %s\n", genreName(g), c.symbol.c_str(), show(c.notes.data(), c.count).c_str()); }
                    CHECK(c.power || PnordeStrum::available(PnordeStrum::patternOf(c.strumPacked), { c.count, c.notes[0], c.notes[size_t(c.count - 1)], c.voicing }), "pattern suits the chord");
                    if (i > 0)
                    {
                        const auto& p = r.chords[i - 1];
                        const int a = PnordeHands::splitHands(p.notes.data(), p.count), b = PnordeHands::splitHands(c.notes.data(), c.count);
                        motionNew += PnordeHands::motion(p.notes.data() + a, p.count - a, c.notes.data() + b, c.count - b);
                    }
                }
#pragma warning(suppress : 4996)
                if (std::getenv("PNORDE_SHOW") && seed == 1 && ext == 45)
                {
                    std::printf("%-18s %-24s", genreName(g), PnordeStrum::pattern(r.mainPattern).name);
                    for (size_t i = 0; i < r.chords.size() && i < 4; ++i) std::printf(" %s: %s;", r.chords[i].symbol.c_str(), show(r.chords[i].notes.data(), r.chords[i].count).c_str());
                    std::printf("\n");
                }
            }
    }
    std::printf("piano player: %d chords, right hand moves %.2f semitones a voice\n", chords, motionNew / chords);
    CHECK(bad == 0, "%d chords two hands cannot reach", bad);
    CHECK(motionNew / chords < 3.0, "smooth right hand");
    // Rootless A and B alternate over a ii-V-I (roots by 4ths), unless you picked one.
    Options o; o.genre = Jazz; o.performer = keys; o.progression = 0; o.extensions = 60; o.seed = 3;
    const auto r = generate(o);
    bool a = false, b = false;
    for (const auto& c : r.chords) { a |= c.voicing == PnordeAdvancedVoicings::RootlessA; b |= c.voicing == PnordeAdvancedVoicings::RootlessB; }
    CHECK(a && b, "ii-V-I uses both forms");
}
static void diagrams()
{
    using namespace PnordeChordDiagram;
    const auto shape = [](std::vector<int> n, int instrument) { return fretboard(n.data(), int(n.size()), instrument); };
    // Shapes everybody knows.
    CHECK(shapeText(shape({ 48, 52, 55, 60, 64 }, guitar)) == "x32010", "open C: %s", shapeText(shape({ 48, 52, 55, 60, 64 }, guitar)).c_str());
    CHECK(shapeText(shape({ 40, 47, 52, 56, 59, 64 }, guitar)) == "022100", "open E: %s", shapeText(shape({ 40, 47, 52, 56, 59, 64 }, guitar)).c_str());
    const auto f = shape({ 41, 48, 53, 57, 60, 65 }, guitar);
    CHECK(shapeText(f) == "133211" && f.barreFret == 1 && f.barreFrom == 0 && f.barreTo == 5, "F barre: %s", shapeText(f).c_str());
    CHECK(f.finger[0] == 1 && f.finger[3] == 2 && f.finger[1] == 3 && f.finger[2] == 4 && f.finger[5] == 1, "F fingering %d%d%d%d%d%d", f.finger[0], f.finger[1], f.finger[2], f.finger[3], f.finger[4], f.finger[5]);
    const auto uke = shape({ 60, 64, 67, 72 }, ukulele);
    CHECK(shapeText(uke) == "0003", "ukulele C: %s", shapeText(uke).c_str());
    // PNORDE's own ukulele voicings are the shapes in every chord book.
    struct Known { int root, quality; const char* shape; };
    for (const Known& k : { Known { 0, 0, "0003" }, Known { 5, 0, "2010" }, Known { 7, 0, "0232" }, Known { 9, 1, "2000" }, Known { 2, 1, "2210" }, Known { 0, 2, "0001" }, Known { 7, 2, "0212" } })
    {
        auto c = PnordeAdvancedVoicings::arrange(PnordeChordExtensions::generate(k.quality, k.root, 0, 0), k.root, k.quality, PnordeAdvancedVoicings::Ukulele);
        std::sort(c.notes.begin(), c.notes.begin() + c.count);
        const auto s = shapeText(fretboard(c.notes.data(), c.count, ukulele));
        CHECK(s == k.shape, "ukulele %d/%d: %s, the book says %s", k.root, k.quality, s.c_str(), k.shape);
    }
    // Close piano triads have no guitar shape of their own: same names, playable.
    const auto near = shape({ 36, 48, 60, 64, 67, 71, 74 }, guitar);
    CHECK(near.valid && !near.exact, "big piano chord on a guitar");
    int exact = 0, total = 0;
    for (int instrument = 0; instrument < instrumentCount; ++instrument)
    {
        if (!isStringed(instrument)) continue;
        for (int q = 0; q < PnordeChordBuilder::qualityCount(); ++q)
            for (int root = 0; root < 12; ++root)
                for (int kind : { 0, int(PnordeAdvancedVoicings::GuitarComp), int(PnordeAdvancedVoicings::Ukulele), int(PnordeAdvancedVoicings::PianoTwoHands) })
                {
                    auto c = PnordeChordExtensions::generate(q, root, 0, 0);
                    if (kind != 0) { if (!PnordeAdvancedVoicings::permitted(kind, q, c)) continue; c = PnordeAdvancedVoicings::arrange(c, root, q, kind); }
                    if (!c.valid) continue;
                    std::sort(c.notes.begin(), c.notes.begin() + c.count);
                    const auto b = fretboard(c.notes.data(), c.count, instrument);
                    CHECK(b.valid, "%s q%d r%d kind %d has a shape", instrumentName(instrument), q, root, kind);
                    if (!b.valid) continue;
                    ++total; exact += b.exact;
                    if ((instrument == guitar && kind == PnordeAdvancedVoicings::GuitarComp) || (instrument == ukulele && kind == PnordeAdvancedVoicings::Ukulele))
                        CHECK(b.exact, "%s shape is drawn exactly: %s q%d r%d", instrumentName(instrument), show(c.notes.data(), c.count).c_str(), q, root);
                    bool names[12] {};
                    for (int i = 0; i < c.count; ++i) names[c.notes[size_t(i)] % 12] = true;
                    int low = 99, high = 0, fingersUsed = 0;
                    for (int s = 0; s < neck(instrument).strings; ++s)
                    {
                        const int fr = b.fret[size_t(s)];
                        if (fr < 0) continue;
                        CHECK(names[b.note(s) % 12], "only chord notes");
                        if (fr > 0) { low = std::min(low, fr); high = std::max(high, fr); CHECK(b.finger[size_t(s)] >= 1 && b.finger[size_t(s)] <= 4, "a finger on every fretted string"); }
                        fingersUsed = std::max(fingersUsed, b.finger[size_t(s)]);
                    }
                    CHECK(high == 0 || high - low <= 4, "one hand");
                    CHECK(high == 0 || (b.base <= low && high < b.base + 5), "inside the drawn frets %d %d %d", b.base, low, high);
                }
    }
    // Every pattern draws, on its own instrument.
    int columns = 0;
    const int chordNotes[5] { 48, 52, 55, 60, 64 };
    for (int k = 0; k < PnordeStrum::libraryCount(); ++k)
    {
        const auto& p = PnordeStrum::library()[size_t(k)];
        const int instrument = forFamily(p.family);
        const auto b = fretboard(chordNotes, 5, instrument);
        const auto s = strip(p, p.grid, chordNotes, 5, isStringed(instrument) ? &b : nullptr, instrument);
        CHECK(!s.columns.empty() && s.columns.size() <= 32, "%s has columns", p.name);
        bool plays = false;
        for (const auto& c : s.columns)
        {
            ++columns;
            const bool frets = std::any_of(c.fret.begin(), c.fret.end(), [](int v) { return v >= 0; });
            plays |= frets || !c.left.empty() || !c.right.empty();
            if (c.stroke == down || c.stroke == up || c.stroke == together) CHECK(frets || !c.left.empty() || !c.right.empty(), "%s: a stroke has notes", p.name);
        }
        CHECK(plays, "%s plays something", p.name);
        CHECK(!text("t", chordNotes, 5, isStringed(instrument) ? &b : nullptr, s).empty(), "text");
    }
    const auto& strum = PnordeStrum::pattern(PnordeStrum::findPattern("CAMP"));
    const auto c = shape({ 48, 52, 55, 60, 64 }, guitar);
    if (PnordeStrum::findPattern("CAMP") > 0) std::printf("%s\n", text("C  campfire", chordNotes, 5, &c, strip(strum, strum.grid, chordNotes, 5, &c, guitar)).c_str());
    std::printf("diagrams: %d shapes (%d exact), %d pattern columns\n", total, exact, columns);
}
int main()
{
    diagrams(); hands(); voicings(); words(); player();
    if (failures) { std::printf("v0.10.0 PIANO TESTS FAILED: %d\n", failures); return 1; }
    std::printf("v0.10.0 PIANO TESTS PASSED\n");
    return 0;
}
