// v0.7.9 HPPD v2 model: geometry, modulation maths, tempo-locked wriggle and
// the saved text format. JUCE-free.
#include "PnordeHppdModel.h"
#include <cmath>
#include <iostream>
#include <utility>
#include <vector>
using namespace PnordeHppd;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)

int main()
{
    // Polytopes: tesseract 16 / 32, 24-cell 24 / 96, every vertex degree as expected.
    const auto t = tesseract();
    CHECK(t.vertices.size() == 16 && t.edges.size() == 32);
    const auto c = cell24();
    CHECK(c.vertices.size() == 24 && c.edges.size() == 96);
    std::vector<int> degree(24, 0);
    for (auto e : c.edges) { ++degree[static_cast<size_t>(e.first)]; ++degree[static_cast<size_t>(e.second)]; }
    for (int d : degree) CHECK(d == 8);

    // 4D rotations preserve length; projection is finite for every vertex.
    for (const auto& v : c.vertices)
    {
        auto r = rotate(rotate(rotate(v, 0, 3, 1.1f), 1, 3, -0.7f), 2, 3, 2.3f);
        CHECK(std::abs(length(r) - length(v)) < 1.0e-4f);
        for (float depth : { 0.0f, 0.5f, 1.0f })
        { const auto p = project(r, depth); CHECK(std::isfinite(p.x) && std::isfinite(p.y) && p.scale > 0.0f); }
    }

    // Clifford knot sits on the unit 3-sphere; windings are coprime.
    for (float u = 0.0f; u < tau; u += 0.1f) CHECK(std::abs(length(cliffordKnot(3, 4, u)) - 1.0f) < 1.0e-4f);
    for (int a = 1; a <= 32; ++a)
        for (int b = 1; b <= 32; ++b)
        {
            const auto w = knotWinding(a, b);
            CHECK(gcd(w.first, w.second) == 1 && w.first >= 2 && w.second >= 2 && w.first != w.second);
        }
    CHECK(knotWinding(12, 16) == std::make_pair(3, 4));

    // Lane values normalise into 0..1 with each lane's real range.
    CHECK(normaliseLaneValue(1, -1, -120) == 0.0f && normaliseLaneValue(1, -1, 120) == 1.0f);
    CHECK(std::abs(normaliseLaneValue(4, -1, 0) - 0.5f) < 1.0e-6f);
    CHECK(normaliseLaneValue(9, 4, 127) == 1.0f && normaliseLaneValue(9, 6, 16) == 1.0f);
    CHECK(normaliseLaneValue(2, -1, 500) == 1.0f && normaliseLaneValue(2, -1, -5) == 0.0f);

    // Modulation: base + depth * signal, clamped; hue wraps.
    Config cfg;
    for (auto& m : cfg.mods) m = {};
    cfg.base[feedback] = 0.5f;
    cfg.mods[0] = { 3, hit, feedback, 0.4f };
    cfg.mods[1] = { 4, value, feedback, -1.0f };
    Signals s;
    s.hit[3] = 1.0f; s.value[4] = 0.0f;
    CHECK(std::abs(modulated(cfg, s, feedback) - 0.9f) < 1.0e-5f);
    s.value[4] = 1.0f;
    CHECK(modulated(cfg, s, feedback) == 0.0f);                    // clamped
    cfg.base[hueNodes] = 0.9f;
    cfg.mods[2] = { 5, value, hueNodes, 0.3f };
    s.value[5] = 1.0f;
    CHECK(std::abs(modulated(cfg, s, hueNodes) - 0.2f) < 1.0e-5f); // wrapped
    CHECK(modulationAmount(cfg, s, speed) == 0.0f);

    // XY: centred signal -> origin; depth scales.
    XYSlot xy; xy.xSource = 1; xy.xAspect = value; xy.ySource = 2; xy.yAspect = phase; xy.depth = 0.5f;
    s.value[1] = 1.0f; s.phase[2] = 0.5f;
    const auto pos = xyRaw(xy, s);
    CHECK(std::abs(pos.first - 0.5f) < 1.0e-6f && std::abs(pos.second) < 1.0e-6f);

    // Tempo: bursts peak exactly on boundaries; rates map to musical lengths.
    CHECK(wriggleBeats(0.0f) == 8.0 && wriggleBeats(1.0f) == 0.25 && wriggleBeats(0.6f) == 1.0);
    CHECK(std::abs(wriggleBurst(4.0, 0.6f) - 1.0f) < 1.0e-6f);
    CHECK(wriggleBurst(4.5, 0.6f) < 0.1f);
    CHECK(symmetryFolds(0.0f) == 1 && symmetryFolds(1.0f) == 12);

    // Save format round-trips and tolerates junk / old saves.
    Config a;
    a.base[prism] = 0.123f; a.themeColours = false; a.laneLights = false;
    a.mods[7] = { sourceRandom, phase, saturation, -0.75f };
    a.xy[1] = { 9, glide, 21, hit, xyLens, 0.8f, 0.1f };
    const auto b = Config::parse(a.serialise());
    CHECK(a == b);
    CHECK(Config::parse("") == Config());
    CHECK(Config::parse("garbage") == Config());
    const auto partial = Config::parse("v2;p=0.9,abc;m=99:9:999:7");
    CHECK(partial.base[speed] == 0.9f && partial.base[feedback] == Config().base[feedback]);
    CHECK(partial.mods[0].source == sourceCount - 1 && partial.mods[0].target == paramCount - 1
          && partial.mods[0].depth == 1.0f && partial.mods[0].aspect == aspectCount - 1);

    if (failures) { std::cerr << failures << " HPPD failures\n"; return 1; }
    std::cout << "PASS v0.7.9 HPPD: 4D polytopes, knot windings, lane modulation, XY, tempo bursts, save format\n";
    return 0;
}
