// Audit harness: does the builder's symbol agree with what the grid shows (detect)?
#include "PnordeChordBuilderState.h"
#include "PnordeChordNaming.h"
#include <cstdio>
#include <map>
#include <string>
using namespace PnordeChordExtensions;
int main() {
    int total = 0, unnamed = 0, differ = 0;
    std::map<std::string, std::string> examples;   // builder -> detect (root C only)
    int vTotal = 0, vUnnamed = 0, vRootChanged = 0, vInvalid = 0;
    std::map<int, int> perKindUnnamed, perKindCount, perKindInvalid;
    for (int q = 0; q < PnordeChordBuilder::qualityCount(); ++q)
        for (Mask m = 0; m <= allBits; ++m) {
            if (!valid(q, m)) continue;
            for (int root = 0; root < 12; ++root) {
                auto c = generate(q, root, 0, m);
                if (!c.valid) continue;
                ++total;
                auto d = PnordeChordNaming::detect(c.notes.data(), c.count);
                if (!d.recognised) ++unnamed;
                if (d.compact != c.symbol) {
                    ++differ;
                    if (root == 0 && examples.size() < 400) examples[c.symbol] = d.compact;
                }
                for (int k = 4; k < PnordeAdvancedVoicings::Count; ++k) {
                    if (!PnordeAdvancedVoicings::permitted(k, q, c)) continue;
                    auto v = PnordeAdvancedVoicings::arrange(c, root, q, k);
                    ++perKindCount[k];
                    if (!v.valid) { ++vInvalid; ++perKindInvalid[k]; continue; }
                    ++vTotal;
                    auto dv = PnordeChordNaming::detect(v.notes.data(), v.count);
                    if (!dv.recognised) { ++vUnnamed; ++perKindUnnamed[k]; }
                    else if (dv.compact.rfind(PnordeChordNaming::pcName(root, false), 0) != 0 &&
                             dv.compact.rfind(PnordeChordNaming::pcName(root, true), 0) != 0) ++vRootChanged;
                }
            }
        }
    std::printf("Builder chords (inversion 0): %d\n  grid shows 'N' fallback: %d\n  grid name != builder name: %d\n",
                total, unnamed, differ);
    std::printf("Advanced voicings evaluated: %d valid, %d invalid\n  unnamed on grid: %d\n  grid root != chosen root: %d\n",
                vTotal, vInvalid, vUnnamed, vRootChanged);
    for (auto& [k, n] : perKindCount)
        std::printf("  %-26s permitted=%5d invalid=%5d unnamed=%5d\n", PnordeAdvancedVoicings::name(k), n,
                    perKindInvalid[k], perKindUnnamed[k]);
    std::printf("\nRoot-C mismatches (builder -> grid):\n");
    for (auto& [b, d] : examples) std::printf("  %-22s -> %s\n", b.c_str(), d.c_str());
    // Specific symbol checks
    auto c69 = generate(int(PnordeChordBuilder::Quality::Major6), 0, 0, bit(Thirteen));
    std::printf("\nMajor6 + 13 only -> '%s'\n", c69.symbol.c_str());
    auto m69 = generate(int(PnordeChordBuilder::Quality::Major), 0, 0, bit(Nine) | bit(Thirteen));
    std::printf("Major + 9 + 13 -> '%s'\n", m69.symbol.c_str());
    auto inv = generate(int(PnordeChordBuilder::Quality::Major6), 0, 1, bit(Nine));
    auto b = PnordeAdvancedVoicings::addBass(inv, 0, 2, 2);
    std::printf("C6/9 1st inv '%s' + bass D -> '%s'\n", inv.symbol.c_str(), b.symbol.c_str());
    auto ci = generate(0, 0, 1, 0);
    auto cb = PnordeAdvancedVoicings::addBass(ci, 0, 0, 2);
    std::printf("C/E + bass C -> '%s'\n", cb.symbol.c_str());
    auto g13 = generate(int(PnordeChordBuilder::Quality::Dominant7), 7, 0, bit(Nine) | bit(Thirteen));
    auto d2 = PnordeAdvancedVoicings::arrange(g13, 7, 2, PnordeAdvancedVoicings::Drop2);
    std::printf("G13 close: "); for (int i = 0; i < g13.count; ++i) std::printf("%d ", g13.notes[i]);
    std::printf("\nG13 Drop2: "); for (int i = 0; i < d2.count; ++i) std::printf("%d ", d2.notes[i]);
    auto ra = PnordeAdvancedVoicings::arrange(g13, 7, 2, PnordeAdvancedVoicings::RootlessA);
    std::printf("\nG13 RootlessA: "); for (int i = 0; i < ra.count; ++i) std::printf("%d ", ra.notes[i]);
    std::printf(" span=%d\n", ra.notes[ra.count - 1] - ra.notes[0]);
    auto gc = PnordeAdvancedVoicings::arrange(generate(0, 4, 0, 0), 4, 0, PnordeAdvancedVoicings::GuitarComp);
    std::printf("E major guitar comp: "); for (int i = 0; i < gc.count; ++i) std::printf("%d ", gc.notes[i]);
    std::printf("\n");
}
