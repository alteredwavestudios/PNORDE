#include "PnordeChordClock.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <cmath>
#include <iostream>
int main()
{
    using namespace PnordeChordClock;
    // Same rhythm triggers different CHORD cells at a separate division.
    assert(stepAt(0.0, 0.0, 0.5, 4, 0) == 0);
    assert(stepAt(0.49, 0.0, 0.5, 4, 0) == 0);
    assert(stepAt(0.5, 0.0, 0.5, 4, 0) == 1);
    assert(stepAt(2.0, 0.0, 0.5, 4, 0) == 0);
    assert(stepAt(0.0, 0.0, 0.5, 4, 2) == 2);
    assert(stepAt(1.0, 0.0, 0.5, 4, 2) == 0);
    assert(stepAt(123.0, 0.0, 0.5, 1, 0) == 0);
    // A 7-step progression cycles independently of a 16-step gate rhythm.
    assert(stepAt(3.5, 0.0, 0.5, 7, 0) == 0);
    assert(stepAt(4.0, 0.0, 0.5, 7, 0) == 1);
    assert(std::abs(progressAt(0.25, 0.0, 0.5) - 0.5f) < 0.00001f);
    assert(progressAt(0.5, 0.0, 0.5) == 0.0f);
    assert(stepAt(0.0, 0.0, 0.0, 4, 0) == 0);
    assert(progressAt(0.0, 0.0, 0.0) == 0.0f);
    std::cout << "PASS v0.6.43 independent CHORD clock\n";
}
