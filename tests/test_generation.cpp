// Ensures composition helpers store relative intervals, not twice-transposed notes.
#include "../Source/PnordeCompositionEngine.h"
#include "../Source/PnordeRelativePitch.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <cmath>
#include <iostream>
int main() {
    int pitch=0, octave=0;
    PnordeCompositionEngine::encodePitch(4.0, 2, pitch, octave);
    assert(pitch == 40 && octave == 0);
    assert(std::abs(PnordeRelativePitch::outputSemitones(pitch,2,1) - 6.0)<1e-8);
    std::cout << "Generated phrases store relative, not double-transposed, pitches.\n";
}
