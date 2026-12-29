// v0.8.2 HPPD performance settings, in plain English:
//   * QUALITY (AUTO/HIGH/BALANCED/LIGHT) and SHAPES (every 1st..4th frame)
//     are saved with the project and come back exactly;
//   * projects saved before v0.8.2 load as AUTO + every frame;
//   * nonsense values are clamped, and the random variations never touch them.
#include "PnordeHppdModel.h"
#include <iostream>
#include <string>
using namespace PnordeHppd;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)

int main()
{
    const Config fresh;
    CHECK(fresh.quality == 0 && fresh.shapeEvery == 1);
    for (int q = 0; q < 4; ++q)
        for (int every = 1; every <= 4; ++every)
        {
            Config c; c.quality = q; c.shapeEvery = every; c.melodyShapes = (q & 1) != 0;
            const auto back = Config::parse(c.serialise());
            CHECK(back.quality == q && back.shapeEvery == every && back.melodyShapes == c.melodyShapes);
            CHECK(back == c);
        }
    // Older saves: three flags (v0.8.1), two flags (v0.8.0) - defaults apply.
    CHECK(Config::parse("v3;f=1,1,1").quality == 0 && Config::parse("v3;f=1,1,1").shapeEvery == 1);
    CHECK(Config::parse("v3;f=1,1").shapeEvery == 1);
    // Clamping.
    CHECK(Config::parse("v3;f=1,1,0,9,0").quality == 3 && Config::parse("v3;f=1,1,0,9,0").shapeEvery == 1);
    CHECK(Config::parse("v3;f=1,1,0,-4,77").quality == 0 && Config::parse("v3;f=1,1,0,-4,77").shapeEvery == 4);
    // Variations keep the performance settings.
    Config keep; keep.quality = 3; keep.shapeEvery = 3;
    for (int i = 0; i < variationCount; ++i)
    {
        const auto v = makeVariation(i, keep);
        CHECK(v.quality == 3 && v.shapeEvery == 3);
    }
    if (failures) { std::cerr << failures << " HPPD v0.8.2 failures\n"; return 1; }
    std::cout << "PASS v0.8.2 HPPD: quality + shape-rate settings save, load, clamp and survive variations\n";
    return 0;
}
