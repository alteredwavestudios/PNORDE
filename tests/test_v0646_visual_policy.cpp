#include "PnordeVisualPolicy.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <cmath>
#include <iostream>
int main()
{
    using namespace PnordeVisualPolicy;
    // Explicit darkness controls contrast even on a nominally LIGHT theme.
    assert(emission(0.9f, 0.0f) == 0.0f);
    assert(emission(0.9f, 0.8f) == 1.0f);
    assert(emission(0.15f, 0.0f) == 1.0f);
    assert(highContrastLightText(0.9f, 0.8f));
    assert(highContrastLightText(0.15f, 0.0f));
    assert(!highContrastLightText(0.9f, 0.0f));
    assert(std::abs(darkness(80.0f, true) - 0.8f) < 0.001f);
    assert(darkness(80.0f, false) == 0.0f);
    assert(darkness(-10.0f, true) == 0.0f);
    assert(darkness(200.0f, true) == 1.0f);
    assert(relightOpacity(0.0f) == 0.0f);
    assert(relightOpacity(0.8f) > relightOpacity(0.3f));
    assert(relightOpacity(0.8f) < 0.85f);
    std::cout << "PASS v0.6.46 visual darkness, label contrast, relight\n";
}
