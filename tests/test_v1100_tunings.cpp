// v0.11.0 string tunings and capo: the lists, the shapes, the tab, and piano fingers.
#include "../Source/PnordeChordDiagram.h"
#include "../Source/PnordeHands.h"
#include "../Source/PnordeChordExtensions.h"
#include <chrono>
#include <cstdio>
#include <cctype>
#include <set>
#include <string>
#include <utility>

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++failures; std::printf("FAIL line %d: %s  ", __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
using namespace PnordeChordDiagram;
namespace T = PnordeStringTunings;

static int find(int instrument, const char* name)
{
    const auto& all = T::tunings(instrument);
    for (size_t i = 0; i < all.size(); ++i) if (std::string(all[i].name) == name) return int(i);
    CHECK(false, "no tuning %s", name);
    return 0;
}
// A major / minor / 7 chord with its root in the bass, around the guitar's range.
static std::string shapeOf(int instrument, int setup, int root, std::vector<int> steps, Fretboard* out = nullptr)
{
    std::array<int, 12> notes {};
    int n = 0;
    const int base = root % 12 + (root % 12 >= 4 ? 36 : 48);
    for (int s : steps) notes[size_t(n++)] = base + s;
    retune(instrument, setup, notes, n);
    const auto b = fretboard(notes.data(), n, instrument, setup);
    if (out != nullptr) *out = b;
    return b.valid ? shapeText(b) : "none";
}
static void lists()
{
    for (int i = 0; i < instrumentCount; ++i)
    {
        std::set<std::string> names;
        for (const auto& t : T::tunings(i))
        {
            CHECK(names.insert(t.name).second, "%s twice", t.name);
            for (int s = 0; s < t.strings; ++s)
            {   // the letter must be the note
                std::string letter = t.string[size_t(s)];
                letter[0] = char(std::toupper(letter[0]));
                static const std::pair<const char*, int> notes[] { { "C", 0 }, { "C#", 1 }, { "Db", 1 }, { "D", 2 }, { "D#", 3 }, { "Eb", 3 }, { "E", 4 }, { "F", 5 }, { "F#", 6 }, { "Gb", 6 }, { "G", 7 }, { "G#", 8 }, { "Ab", 8 }, { "A", 9 }, { "A#", 10 }, { "Bb", 10 }, { "B", 11 } };
                bool ok = false;
                for (const auto& p : notes) if (letter == p.first) ok = t.open[size_t(s)] % 12 == p.second;
                CHECK(ok, "%s string %d is %s but sounds %d", t.name, s + 1, t.string[size_t(s)], t.open[size_t(s)]);
                if (s > 0 && t.drone < 0 && i != ukulele && std::string(t.name) != "NASHVILLE") CHECK(t.open[size_t(s)] > t.open[size_t(s) - 1], "%s goes low to high", t.name);
            }
        }
    }
    // Songs store these numbers: they may never move.
    CHECK(find(guitar, "DROP D") == 4 && find(guitar, "DADGAD") == 16 && find(ukulele, "BARITONE") == 4 && find(banjo, "DOUBLE C") == 1 && find(mandolin, "MANDOLA") == 4 && find(oud, "TURKISH") == 2, "saved places");
    for (int bad : { -1, 250, T::pack(200, 15), 1 << 30, -999 })
        for (int i = 0; i < instrumentCount; ++i)
        {
            const int c = T::clean(i, bad);
            CHECK(T::clean(i, c) == c && T::capoOf(c) <= T::highestCapo, "clean %d", bad);
        }
    CHECK(T::capoOf(T::clean(oud, T::pack(0, 3))) == 0, "no capo on an oud");
}
static void shapes()
{
    const std::vector<int> major { 0, 4, 7 }, minor { 0, 3, 7 };
    // An open tuning played open IS its chord.
    CHECK(shapeOf(guitar, T::pack(find(guitar, "OPEN D"), 0), 2, major) == "000000", "open D: %s", shapeOf(guitar, T::pack(find(guitar, "OPEN D"), 0), 2, major).c_str());
    CHECK(shapeOf(guitar, T::pack(find(guitar, "OPEN E"), 0), 4, major) == "000000", "open E");
    CHECK(shapeOf(guitar, T::pack(find(guitar, "OPEN C"), 0), 0, major) == "000000", "open C");
    CHECK(shapeOf(guitar, T::pack(find(guitar, "OPEN D MINOR"), 0), 2, minor) == "000000", "open D minor");
    CHECK(shapeOf(guitar, T::pack(find(guitar, "OPEN D"), 0), 4, major) == "222222", "slide it up two frets: %s", shapeOf(guitar, T::pack(find(guitar, "OPEN D"), 0), 4, major).c_str());
    CHECK(shapeOf(guitar, T::pack(find(guitar, "OPEN G"), 0), 7, major) == "x00000", "open G keeps the root low: %s", shapeOf(guitar, T::pack(find(guitar, "OPEN G"), 0), 7, major).c_str());
    CHECK(shapeOf(banjo, T::pack(find(banjo, "OPEN G"), 2), 9, major) == "00000", "banjo capo 2 = A: %s", shapeOf(banjo, T::pack(find(banjo, "OPEN G"), 2), 9, major).c_str());
    // Drop D: a power chord is one finger across the three low strings.
    const auto power = shapeOf(guitar, T::pack(find(guitar, "DROP D"), 0), 7, { 0, 7 });
    CHECK(power.substr(0, 3) == "555", "drop D power chord on G: %s", power.c_str());
    // Half a step down / a capo: the shapes everybody knows, a semitone lower / higher.
    CHECK(shapeOf(guitar, T::pack(1, 0), 3, major) == "022100", "Eb with the E shape: %s", shapeOf(guitar, T::pack(1, 0), 3, major).c_str());
    CHECK(shapeOf(guitar, T::pack(0, 3), 3, major) == "x32010", "capo 3, C shape = Eb: %s", shapeOf(guitar, T::pack(0, 3), 3, major).c_str());
    CHECK(shapeOf(guitar, T::pack(0, 2), 11, minor) == "x02210", "capo 2, Am shape = Bm: %s", shapeOf(guitar, T::pack(0, 2), 11, minor).c_str());
    CHECK(shapeOf(guitar, T::pack(0, 2), 4, major) == "xx0232" || shapeOf(guitar, T::pack(0, 2), 4, major) == "x00232", "capo 2, D shape = E: %s", shapeOf(guitar, T::pack(0, 2), 4, major).c_str());
    std::printf("  DADGAD  D %s  Dsus4 %s  G %s  A %s  Bm %s\n", shapeOf(guitar, 16, 2, major).c_str(), shapeOf(guitar, 16, 2, { 0, 5, 7 }).c_str(), shapeOf(guitar, 16, 7, major).c_str(), shapeOf(guitar, 16, 9, major).c_str(), shapeOf(guitar, 16, 11, minor).c_str());
    CHECK(shapeOf(guitar, 16, 2, { 0, 5, 7 }) == "000000", "DADGAD open is Dsus4: %s", shapeOf(guitar, 16, 2, { 0, 5, 7 }).c_str());
    // Mandolin and banjo in standard tuning: the shapes in the books.
    std::printf("  mandolin  G %s  C %s  D %s   banjo  G %s  C %s  D7 %s   oud  D5 %s\n", shapeOf(mandolin, 0, 7, major).c_str(), shapeOf(mandolin, 0, 0, major).c_str(), shapeOf(mandolin, 0, 2, major).c_str(),
                shapeOf(banjo, 0, 7, major).c_str(), shapeOf(banjo, 0, 0, major).c_str(), shapeOf(banjo, 0, 2, { 0, 4, 7, 10 }).c_str(), shapeOf(oud, 0, 2, { 0, 7 }).c_str());
    CHECK(shapeOf(mandolin, 0, 7, major) == "0023" && shapeOf(mandolin, 0, 0, major) == "0230" && shapeOf(mandolin, 0, 2, major) == "2002" && shapeOf(banjo, 0, 0, major) == "02012" && shapeOf(banjo, 0, 7, major) == "00000", "G, C and D from the books");
    // Standard guitar is untouched: retune() leaves the notes alone.
    std::array<int, 12> c { 48, 52, 55, 60, 64 }; int n = 5;
    CHECK(!retune(guitar, 0, c, n) && n == 5 && shapeText(fretboard(c.data(), n, guitar)) == "x32010", "standard");
    CHECK(!retune(piano, 5, c, n), "a piano has no strings to tune");
    // Everything, everywhere: every tuning, some capos, every quality and root.
    int total = 0; double worst = 0.0;
    for (int i = 0; i < instrumentCount; ++i)
        for (int t = 0; t < int(T::tunings(i).size()); ++t)
            for (int capo : { 0, 2, 5 })
            {
                const int setup = T::clean(i, T::pack(t, capo));
                if (capo > 0 && T::capoOf(setup) == 0) continue;
                for (int q = 0; q < PnordeChordBuilder::qualityCount(); q += capo == 0 ? 1 : 4)
                    for (int root = 0; root < 12; root += capo == 0 ? 1 : 5)
                    {
                        auto chord = PnordeChordExtensions::generate(q, root, 0, 0);
                        std::array<int, 12> notes = chord.notes; int count = chord.count;
                        const auto t0 = std::chrono::steady_clock::now();
                        const bool changed = retune(i, setup, notes, count);
                        const auto b = fretboard(notes.data(), count, i, setup);
                        worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                        ++total;
                        CHECK(b.valid, "%s %s q%d r%d", instrumentName(i), T::describe(i, setup).c_str(), q, root);
                        CHECK(changed == shapeIsVoicing(i, setup), "retuned");
                        if (!changed) continue;
                        CHECK(b.exact, "%s %s q%d r%d: the picture is what plays", instrumentName(i), T::describe(i, setup).c_str(), q, root);
                        std::set<int> names, sounding, played(notes.begin(), notes.begin() + count);
                        for (int k = 0; k < chord.count; ++k) names.insert(chord.notes[size_t(k)] % 12);
                        for (int s = 0; s < b.neck.strings; ++s) if (b.note(s) >= 0) { sounding.insert(b.note(s)); CHECK(names.count(b.note(s) % 12), "only the chord's own notes"); }
                        CHECK(sounding == played, "the picture and the sound are the same notes");
                        const auto& p = PnordeStrum::pattern(PnordeStrum::findPattern("FOLK", PnordeStrum::guitar));
                        const auto s = strip(p, p.grid, notes.data(), count, &b, i);
                        const auto tab = text("X", notes.data(), count, &b, s);
                        CHECK(tab.find(T::tuning(i, setup)->name) != std::string::npos, "the tab names the tuning");
                    }
            }
    std::printf("  %d shapes, slowest %.2f ms\n", total, worst);
    CHECK(worst < 40.0, "fast enough to draw");
}
static void fingers()
{
    const auto f = [](std::vector<int> n, bool left) { std::string s; const auto a = PnordeHands::handFingers(n.data(), int(n.size()), left); for (size_t i = 0; i < n.size(); ++i) s += std::to_string(a[i]); return s; };
    CHECK(f({ 60, 64, 67 }, false) == "135", "C root position");
    CHECK(f({ 64, 67, 72 }, false) == "125", "C first inversion: %s", f({ 64, 67, 72 }, false).c_str());
    CHECK(f({ 67, 72, 76 }, false) == "135", "C second inversion");
    CHECK(f({ 48, 52, 55 }, true) == "531", "left hand root position");
    CHECK(f({ 60, 64, 67, 71 }, false) == "1235", "Cmaj7");
    CHECK(f({ 60, 72 }, false) == "15" && f({ 36, 48 }, true) == "51", "octaves");
    CHECK(f({ 36 }, true) == "5" && f({ 60, 62, 64, 65, 67 }, false) == "12345", "one note, five notes");
    CHECK(f({ 40, 70 }, false) == "00", "too wide: no fingers");
    for (int a = 0; a <= 16; ++a) for (int b = a + 1; b <= 16; ++b) for (int c = b + 1; c <= 16; ++c)
        for (bool left : { false, true })
        {
            const auto s = f({ 40, 40 + a + 1 > 56 ? 56 : 40 + a + 1 }, left); CHECK(s[0] != s[1], "two fingers");
            if (c > 16) continue;
            const auto t = f({ 40 + a, 40 + b, 40 + c }, left);
            CHECK(left ? t[0] > t[1] && t[1] > t[2] : t[0] < t[1] && t[1] < t[2], "fingers never cross: %s", t.c_str());
        }
}
static void spelling()
{
    const auto s = [](std::vector<int> n) { const auto w = Spelling::of(n); std::string r; for (int x : n) r += (r.empty() ? "" : " ") + w.name(x, false); return r; };
    const std::pair<std::vector<int>, const char*> known[] {
        { { 64, 68, 71 }, "E G# B" }, { { 57, 61, 64 }, "A C# E" }, { { 59, 63, 66 }, "B D# F#" }, { { 62, 66, 69 }, "D F# A" }, { { 60, 63, 67 }, "C Eb G" }, { { 65, 68, 72 }, "F Ab C" },
        { { 68, 72, 75 }, "Ab C Eb" }, { { 63, 67, 70 }, "Eb G Bb" }, { { 70, 74, 77 }, "Bb D F" }, { { 61, 65, 68 }, "Db F Ab" }, { { 66, 70, 73 }, "F# A# C#" }, { { 63, 66, 70 }, "Eb Gb Bb" },
        { { 60, 63, 66, 70 }, "C Eb Gb Bb" }, { { 64, 68, 71, 75 }, "E G# B D#" }, { { 60, 63, 67, 71 }, "C Eb G B" }, { { 66, 69, 73 }, "F# A C#" }, { { 59, 62, 66 }, "B D F#" }, { { 70, 73, 77 }, "Bb Db F" },
        { { 57, 61, 64, 67 }, "A C# E G" }, { { 55, 58, 62 }, "G Bb D" }, { { 59, 63, 66, 69 }, "B D# F# A" }, { { 60, 64, 67, 70 }, "C E G Bb" } };
    for (const auto& k : known) CHECK(s(k.first) == k.second, "%s, should be %s", s(k.first).c_str(), k.second);
}
int main()
{
    lists(); shapes(); fingers(); spelling();
    std::array<int, 12> d { 38, 42, 45 }; int n = 3;
    const int setup = T::pack(find(guitar, "DROP C"), 2);
    retune(guitar, setup, d, n);
    const auto b = fretboard(d.data(), n, guitar, setup);
    const auto& p = PnordeStrum::pattern(PnordeStrum::findPattern("FOLK", PnordeStrum::guitar));
    std::printf("%s\n", text("D", d.data(), n, &b, strip(p, p.grid, d.data(), n, &b, guitar)).c_str());
    if (failures) { std::printf("v0.11.0 TUNING TESTS FAILED: %d\n", failures); return 1; }
    std::printf("v0.11.0 TUNING TESTS PASSED\n");
    return 0;
}
