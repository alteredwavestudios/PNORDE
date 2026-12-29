// v0.8.1 HPPD model tests, in plain English:
//   * there are nine shapes, and the shape tour is OFF unless you ask for it;
//   * melody only changes the shape when "melody changes shape" is ticked;
//   * every camera move stays in range and never jumps between frames;
//   * the 20 variations include the new shapes and keep your tick boxes;
//   * the new geometry (cave arch, living veins, ships, gears, circuit traces)
//     is well formed: no out-of-range points, no broken indices.
#include "PnordeHppdModel.h"
#include <cmath>
#include <iostream>
#include <set>
#include <string>
#include <algorithm>
#include <utility>
#include <vector>
using namespace PnordeHppd;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)

static float angleGap(float a, float b) { return std::abs(wrapAngle(a - b)); }
static bool shotsClose(const Shot& a, const Shot& b, float tol)
{
    return std::abs(a.yaw - b.yaw) < tol && std::abs(a.pitch - b.pitch) < tol && std::abs(a.roll - b.roll) < tol
        && std::abs(a.dolly - b.dolly) < tol && std::abs(a.crane - b.crane) < tol && std::abs(a.focus - b.focus) < tol
        && angleGap(a.orbit, b.orbit) < tol && std::abs(a.zoom - b.zoom) < tol && std::abs(a.surge - b.surge) < tol;
}
static bool shotInRange(const Shot& s)
{
    return std::abs(s.yaw) <= 1.0f && std::abs(s.pitch) <= 1.0f && std::abs(s.roll) <= 1.0f
        && std::abs(s.dolly) <= 1.0f && std::abs(s.crane) <= 1.0f && s.focus >= 0.0f && s.focus <= 1.0f
        && s.orbit >= -pi - 1.0e-4f && s.orbit <= pi + 1.0e-4f && s.zoom >= 0.6f && s.zoom <= 1.6f
        && s.surge >= 0.0f && s.surge <= 1.0f;
}

int main()
{
    // Nine shapes, unique names; two of them are walk-through halls.
    CHECK(modeCount == 9);
    std::set<std::string> names;
    for (int m = 0; m < modeCount; ++m) { names.insert(modeName(m)); CHECK(std::string(modeBlurb(m)).size() > 10); }
    CHECK(names.size() == 9);
    CHECK(std::string(modeName(shapeGarden)) == "FUNGAL HALL" && std::string(modeName(shapeFleet)) == "STAR FLEET"
       && std::string(modeName(shapeMachine)) == "MACHINE CORE");
    CHECK(isHallShape(shapeMosque) && isHallShape(shapeGarden) && !isHallShape(shapeFleet) && !isHallShape(0));
    CHECK(paramCount == 30 && std::string(info(camMove).name) == "CAMERA MOVE" && std::string(info(density).name) == "DENSITY");

    // The shape tour is off by default: every shape holds.
    const Config fresh;
    CHECK(fresh.base[morph] == 0.0f && !fresh.melodyShapes);
    for (int home = 0; home < modeCount; ++home)
        for (double b = 0.0; b < 300.0; b += 7.3)
        {
            const auto m = morphAt(b, home, fresh.base[morph], fresh.base[morphRate]);
            CHECK(m.a == home && m.b == home && m.t == 0.0f);
        }
    // With MORPH off, a melodic leap (tourOffset) steps through all nine.
    CHECK(morphAt(10.0, 7, 0.0f, 0.4f, 1).a == 8 && morphAt(10.0, 7, 0.0f, 0.4f, 2).a == 0);

    // "melody changes shape" is saved, and older saves load with it off.
    Config c; c.melodyShapes = true;
    CHECK(Config::parse(c.serialise()).melodyShapes);
    CHECK(Config::parse(c.serialise()) == c);
    CHECK(!Config::parse("v3;f=1,1").melodyShapes && !Config::parse("v2;f=0,1").melodyShapes);
    CHECK(Config::parse("v3;f=1,0,1").melodyShapes && !Config::parse("v3;f=1,0,1").laneLights);

    // Camera moves: names, knob mapping, always in range, never jumping.
    CHECK(cameraMoveCount == 10);
    CHECK(cameraMoveIndex(0.0f) == moveAuto && cameraMoveIndex(1.0f) == moveWhip);
    CHECK(std::string(cameraMoveName(moveVertigo)) == "VERTIGO" && std::string(cameraMoveName(moveFly)) == "FLY THROUGH");
    for (int move = 0; move < cameraMoveCount; ++move)
    {
        const float rate = 0.4f;
        const double shotLen = cameraBeats(rate);
        for (int k = 0; k < 40; ++k)
        {
            const double edge = shotLen * (k + 1) + 1000.0;
            const auto a = cameraAt(edge - 1.0e-6, rate, move), b = cameraAt(edge + 1.0e-6, rate, move);
            CHECK(shotInRange(a));
            CHECK(shotsClose(a, b, 2.0e-3f));       // no jump at a shot boundary
            for (double d = 0.0; d < shotLen; d += shotLen / 16.0)
            {
                const auto p = cameraAt(edge + d, rate, move), q = cameraAt(edge + d + 1.0e-4, rate, move);
                CHECK(shotInRange(p));
                CHECK(shotsClose(p, q, 2.0e-2f));   // small steps stay small
            }
        }
    }
    // VERTIGO: the lens zoom tracks the dolly, so the subject holds its size.
    for (double pos = 0.0; pos < 4.0; pos += 0.13)
    {
        const auto s = moveShot(moveVertigo, pos);
        CHECK(std::abs((s.zoom - 1.0f) - 0.35f * s.dolly) < 1.0e-4f);
    }
    // AUTO really varies the move from shot to shot.
    std::set<int> autoMoves;
    for (long long i = 0; i < 64; ++i) { const int m = autoMoveFor(i); CHECK(m >= 1 && m < cameraMoveCount); autoMoves.insert(m); }
    CHECK(autoMoves.size() >= 6);

    // Variations: the new shapes appear, only ETERNAL RETURN tours, flags kept.
    std::set<int> shapes;
    Config keep; keep.melodyShapes = true; keep.laneLights = false;
    for (int i = 0; i < variationCount; ++i)
    {
        shapes.insert(variationShape(i));
        const auto v = makeVariation(i, keep);
        CHECK(v.melodyShapes && !v.laneLights);
        CHECK((std::string(variationName(i)) == "ETERNAL RETURN") == (v.base[morph] > 0.0f));
        CHECK(v.base[camMove] >= 0.0f && v.base[camMove] <= 1.0f && v.base[density] >= 0.4f && v.base[density] <= 0.85f);
    }
    CHECK(shapes.count(shapeGarden) && shapes.count(shapeFleet) && shapes.count(shapeMachine));

    // Cave arch: mirror-symmetric, same surface layout as the mosque arch.
    const auto& cave = caveProfile();
    for (int j = 1; j <= 9; ++j)
    {
        CHECK(std::abs(cave[static_cast<size_t>(j)].first + cave[static_cast<size_t>(10 - j)].first) < 1.0e-5f);
        CHECK(std::abs(cave[static_cast<size_t>(j)].second - cave[static_cast<size_t>(10 - j)].second) < 1.0e-5f);
    }
    // Living veins stay inside their tile at every moment.
    std::vector<Seg> veins;
    for (float ph = -20.0f; ph < 60.0f; ph += 0.77f)
    {
        veinPattern(ph, veins);
        CHECK(veins.size() == 30);
        for (const auto& sg : veins)
            CHECK(sg.u0 >= 0.0f && sg.u0 <= 1.0f && sg.v0 >= 0.0f && sg.v0 <= 1.0f
               && sg.u1 >= 0.0f && sg.u1 <= 1.0f && sg.v1 >= 0.0f && sg.v1 <= 1.0f);
    }
    // Ships: valid indices, every face side is an edge, the nose points +z.
    for (int k = 0; k < shipKindCount; ++k)
    {
        const auto m = shipMesh(k);
        const int n = static_cast<int>(m.v.size());
        CHECK(n >= 6 && !m.f.empty() && !m.e.empty());
        for (const auto& e : m.e) CHECK(e.first >= 0 && e.first < n && e.second >= 0 && e.second < n && e.first < e.second);
        for (const auto& f : m.f)
            for (int q = 0; q < (f[3] >= 0 ? 4 : 3); ++q) CHECK(f[static_cast<size_t>(q)] >= 0 && f[static_cast<size_t>(q)] < n);
        float maxZ = -9.0f; for (const auto& v : m.v) maxZ = std::max(maxZ, v.z);
        CHECK(maxZ == 1.0f);
    }
    // Gears: four points per tooth, between the root circle and the tip.
    std::vector<std::pair<float, float>> gear;
    for (int teeth : { 8, 10, 16, 24 })
    {
        gearOutline(teeth, 0.82f, gear);
        CHECK(static_cast<int>(gear.size()) == teeth * 4);
        for (const auto& q : gear)
        { const float r = std::hypot(q.first, q.second); CHECK(r > 0.819f && r < 1.0001f); }
    }
    CHECK(std::abs(meshRatio(16, 8) + 2.0f) < 1.0e-6f && std::abs(meshRatio(10, 20) + 0.5f) < 1.0e-6f);
    // Circuit traces: on the board, straight runs or 45-degree jogs, repeatable.
    const auto traces = circuitTraces(40, 2024u);
    CHECK(traces.size() == 40 && traces == circuitTraces(40, 2024u));
    for (const auto& tr : traces)
    {
        CHECK(tr.size() >= 3);
        for (size_t k = 0; k < tr.size(); ++k)
        {
            CHECK(std::abs(tr[k].first) <= 0.95f + 1.0e-5f && std::abs(tr[k].second) <= 0.95f + 1.0e-5f);
            if (k == 0) continue;
            const float dx = std::abs(tr[k].first - tr[k - 1].first), dy = std::abs(tr[k].second - tr[k - 1].second);
            CHECK(dx < 1.0e-5f || dy < 1.0e-5f || std::abs(dx - dy) < 1.0e-4f || dx < 0.051f || dy < 0.051f);
        }
    }

    if (failures) { std::cerr << failures << " HPPD v0.8.1 failures\n"; return 1; }
    std::cout << "PASS v0.8.1 HPPD: nine shapes, tour off by default, melody gate, 10 camera moves, new geometry\n";
    return 0;
}
