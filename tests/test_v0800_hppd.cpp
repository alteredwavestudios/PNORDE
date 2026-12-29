// v0.8.0 HPPD v3 model: polytope faces, LFOs, shape tour, cinematic camera,
// NOTE FEEL, the 20 variations + CYCLE, the v3 save format, mosque patterns.
#include "PnordeHppdModel.h"
#include <cmath>
#include <iostream>
#include <set>
#include <string>
#include <array>
using namespace PnordeHppd;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)

static bool adjacent(const Polytope& p, int a, int b)
{
    for (auto e : p.edges) if ((e.first == a && e.second == b) || (e.first == b && e.second == a)) return true;
    return false;
}

int main()
{
    // Faces: tesseract 24 squares, 24-cell 96 triangles, every side an edge.
    const auto t = tesseract();
    CHECK(t.faces.size() == 24);
    for (const auto& f : t.faces)
        for (int k = 0; k < 4; ++k) CHECK(adjacent(t, f[static_cast<size_t>(k)], f[static_cast<size_t>((k + 1) % 4)]));
    const auto c = cell24();
    CHECK(c.faces.size() == 96);
    for (const auto& f : c.faces)
    {
        CHECK(f[3] == -1);
        CHECK(adjacent(c, f[0], f[1]) && adjacent(c, f[1], f[2]) && adjacent(c, f[0], f[2]));
    }

    // LFOs: every wave stays in 0..1; shapes are what they say.
    for (int w = 0; w < waveCount; ++w)
        for (double x = -3.0; x < 9.0; x += 0.013)
        { const float v = lfoValue(w, x); CHECK(v >= 0.0f && v <= 1.0f); }
    CHECK(std::abs(lfoValue(sine, 0.0) - 0.5f) < 1.0e-5f && std::abs(lfoValue(sine, 0.25) - 1.0f) < 1.0e-5f);
    CHECK(std::abs(lfoValue(triangle, 0.25) - 0.5f) < 1.0e-5f && std::abs(lfoValue(triangle, 0.5) - 1.0f) < 1.0e-5f);
    CHECK(std::abs(lfoValue(saw, 2.3) - 0.3f) < 1.0e-4f && std::abs(lfoValue(ramp, 2.3) - 0.7f) < 1.0e-4f);
    CHECK(lfoValue(square, 0.2) == 1.0f && lfoValue(square, 0.7) == 0.0f);
    CHECK(lfoValue(sampleHold, 3.1) == lfoValue(sampleHold, 3.9));               // held for a cycle
    CHECK(std::abs(lfoValue(noise, 4.0 - 1.0e-6) - lfoValue(noise, 4.0)) < 1.0e-3f); // continuous
    CHECK(lfoSyncBeats(0.3f) == 4.0 && std::string(lfoSyncName(0.3f)) == "1 BAR");
    CHECK(lfoSyncBeats(0.0f) == 32.0 && lfoSyncBeats(1.0f) == 0.125);
    CHECK(std::abs(lfoFreeHz(0.0f) - 0.02f) < 1.0e-5f && std::abs(lfoFreeHz(1.0f) - 10.0f) < 1.0e-3f);

    // Shape tour: MORPH 0 holds; MORPH 1 visits every shape, continuously.
    for (int home = 0; home < modeCount; ++home)
    {
        const auto m = morphAt(123.4, home, 0.0f, 0.5f);
        CHECK(m.a == home && m.b == home && m.t == 0.0f);
    }
    CHECK(tourLength(0.0f) == 1 && tourLength(1.0f) == modeCount);
    std::set<int> seen;
    const double slot = morphBeats(1.0f);
    for (int k = 0; k < modeCount; ++k)
    {
        const auto m = morphAt(slot * k + 0.1, 5, 1.0f, 1.0f);
        seen.insert(m.a);
        CHECK(m.t == 0.0f);                                    // holding
        const auto end = morphAt(slot * (k + 1) - 1.0e-6, 5, 1.0f, 1.0f);
        const auto start = morphAt(slot * (k + 1) + 1.0e-6, 5, 1.0f, 1.0f);
        CHECK(end.t > 0.999f && end.b == start.a);             // no jump at the boundary
    }
    CHECK(static_cast<int>(seen.size()) == modeCount);
    {
        float prev = -1.0f;
        for (double b = 0.0; b < slot; b += slot / 64.0)
        { const float tt = morphAt(b, 0, 1.0f, 1.0f).t; CHECK(tt >= prev - 1.0e-6f); prev = tt; }
    }
    CHECK(morphAt(0.1, 2, 1.0f, 1.0f, 1).a == 3);              // a melodic leap advances the tour

    // Camera: deterministic, bounded and continuous across shot boundaries.
    for (int i = 0; i < 64; ++i)
    {
        const auto s = shot(i);
        CHECK(std::abs(s.yaw) <= 1.0f && std::abs(s.pitch) <= 1.0f && std::abs(s.roll) <= 1.0f);
        CHECK(std::abs(s.dolly) <= 1.0f && std::abs(s.crane) <= 1.0f && s.focus >= 0.0f && s.focus <= 1.0f);
        const double edge = cameraBeats(0.4f) * (i + 1);
        const auto a = cameraAt(edge - 1.0e-6, 0.4f), b = cameraAt(edge + 1.0e-6, 0.4f);
        CHECK(std::abs(a.yaw - b.yaw) < 1.0e-3f && std::abs(a.dolly - b.dolly) < 1.0e-3f && std::abs(a.focus - b.focus) < 1.0e-3f);
    }
    CHECK(shot(7).yaw == shot(7).yaw && shot(7).yaw != shot(8).yaw);
    CHECK(std::string(cameraRateName(0.4f)) == "2 BARS");

    // NOTE FEEL: pitch classes wrap, leaps are bounded, the tritone is the most tense.
    CHECK(pitchClass(-1.0) == 11 && pitchClass(12.4) == 0 && pitchClass(7.0) == 7 && pitchClass(-13.0) == 11);
    CHECK(leapSize(0.0, 12.0) == 1.0f && leapSize(3.0, 3.0) == 0.0f && leapSize(0.0, 24.0) == 1.0f);
    for (int d = 0; d < 12; ++d)
    {
        const auto& f = noteFeelFor(d);
        CHECK(f.hue >= 0.0f && f.hue < 1.0f && f.tension >= 0.0f && f.tension <= 1.0f);
        CHECK(noteFeelFor(6).tension >= f.tension);
    }
    CHECK(noteFeelFor(0).tension == 0.0f);

    // Variations: 20 distinct, valid, deterministic; keep the user's flags.
    Config keep; keep.themeColours = false; keep.laneLights = false; keep.cycleBars = 4;
    std::set<std::string> names, patches;
    for (int i = 0; i < variationCount; ++i)
    {
        names.insert(variationName(i));
        const auto v = makeVariation(i, keep);
        CHECK(v == makeVariation(i, keep));
        CHECK(v.variation == i && !v.themeColours && !v.laneLights && v.cycleBars == 4);
        CHECK(variationShape(i) >= 0 && variationShape(i) < modeCount);
        CHECK(v.base[bloom] <= 0.45f);
        for (float b : v.base) CHECK(b >= 0.0f && b <= 1.0f);
        int used = 0;
        for (const auto& m : v.mods)
            if (m.source >= 0)
            {
                ++used;
                CHECK(m.source < sourceCount && m.target >= 0 && m.target < paramCount);
                CHECK(std::abs(m.depth) <= 1.0f);
            }
        CHECK(used >= 4);
        for (const auto& l : v.lfos) CHECK(l.wave >= 0 && l.wave < waveCount && l.rate >= 0.0f && l.rate <= 1.0f);
        CHECK(Config::parse(v.serialise()) == v);
        patches.insert(v.serialise());
    }
    CHECK(names.size() == 20 && patches.size() == 20);
    CHECK(variationAt(0.0, 0) == -1);
    CHECK(variationAt(0.0, 1) == 0 && variationAt(4.0, 1) == 1 && variationAt(79.9, 1) == 19 && variationAt(80.0, 1) == 0);
    CHECK(variationAt(-0.5, 1) == 19 && variationAt(16.0, 2) == 2);

    // Save format v3: LFOs and CYCLE round-trip; v2 saves load with new defaults.
    Config a;
    a.lfos[2] = { noise, false, 0.77f, 0.25f };
    a.cycleBars = 8; a.variation = 13;
    a.base[camera] = 0.9f; a.base[noteFeel] = 0.1f;
    a.mods[6] = { sourceNote, glide, camPunch, -0.4f };
    a.xy[1].target = xyCamera;
    const auto b = Config::parse(a.serialise());
    CHECK(a == b && b.serialise().rfind("v3;", 0) == 0);
    const auto old = Config::parse("v2;p=0.1,0.2,0.3,0.4,0.5,0.6,0.7,0.8,0.9,0.1,0.2,0.3,0.4,0.5,0.6,0.7,0.8;f=0,1");
    CHECK(old.base[speed] == 0.1f && old.base[saturation] == 0.8f && !old.themeColours);
    CHECK(old.base[camera] == info(camera).def && old.lfos == Config().lfos && old.cycleBars == 0);
    CHECK(Config::parse("v3;c=3:99").cycleBars == 0 && Config::parse("v3;c=3:99").variation == variationCount - 1);
    CHECK(Config::parse("v3;l=99:7:5:-2").lfos[0].wave == waveCount - 1);

    // modulatedFrom uses the gliding base, not the stored one.
    std::array<float, paramCount> glideBase = a.base;
    glideBase[camera] = 0.2f;
    Signals s;
    Config none; for (auto& m : none.mods) m = {};
    CHECK(std::abs(modulatedFrom(none, glideBase, s, camera) - 0.2f) < 1.0e-6f);

    // Mosque halls: patterns stay inside their tile; the arch is symmetric.
    for (const auto* pat : { &girihPattern(), &muqarnasPattern(), &floorPattern() })
    {
        CHECK(!pat->empty());
        for (const auto& sg : *pat)
            CHECK(sg.u0 >= 0.0f && sg.u0 <= 1.0f && sg.v0 >= 0.0f && sg.v0 <= 1.0f
               && sg.u1 >= 0.0f && sg.u1 <= 1.0f && sg.v1 >= 0.0f && sg.v1 <= 1.0f);
    }
    const auto& arch = archProfile();
    for (int j = 1; j <= 9; ++j)
    {
        CHECK(std::abs(arch[static_cast<size_t>(j)].first + arch[static_cast<size_t>(10 - j)].first) < 1.0e-5f);
        CHECK(std::abs(arch[static_cast<size_t>(j)].second - arch[static_cast<size_t>(10 - j)].second) < 1.0e-5f);
    }
    CHECK(archSurface(0) == wallSurface && archSurface(9) == wallSurface && archSurface(10) == floorSurface
       && archSurface(11) == floorSurface && archSurface(5) == vaultSurface && archSurface(-1) == floorSurface);

    if (failures) { std::cerr << failures << " HPPD v3 failures\n"; return 1; }
    std::cout << "PASS v0.8.0 HPPD: faces, LFOs, shape tour, camera, note feel, 20 variations, v3 save, mosque patterns\n";
    return 0;
}
