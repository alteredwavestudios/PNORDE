#include "PnordeLaneHover.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <cmath>
#include <iostream>
int main()
{
    using namespace PnordeLaneHover;
    static_assert(ease(0.0f) == 0.0f);
    static_assert(ease(1.0f) == 1.0f);
    static_assert(ease(0.5f) == 0.5f);
    assert(ease(0.1f) < 0.1f); // Slow start, a cubic Bezier.
    assert(ease(0.9f) > 0.9f); // Slow stop.
    float progress = 0.0f;
    for (int i = 0; i < 12; ++i) progress = advance(progress, true, 1.0f / 60.0f);
    assert(std::abs(progress - 1.0f) < 0.0001f);
    for (int i = 0; i < 12; ++i) progress = advance(progress, false, 1.0f / 60.0f);
    assert(std::abs(progress) < 0.0001f);
    assert(advance(0.0f, false, 1.0f) == 0.0f);
    assert(advance(1.0f, true, 1.0f) == 1.0f);
    assert(advance(0.4f, true, 0.0f) == 0.4f);
    std::cout << "PASS: v0.6.41 lane hover easing and fade timing\n";
}
