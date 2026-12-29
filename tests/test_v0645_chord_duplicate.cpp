#include "PnordeChordMemory.h"
#include "PnordeChordTransform.h"
#include <array>
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <iostream>
int main()
{
    using namespace PnordeChordMemory;
    static_assert(doubledLength(1) == 2);
    static_assert(doubledLength(16) == 32);
    static_assert(doubledLength(64) == 128);
    static_assert(doubledLength(65) == -1);
    static_assert(doubledLength(0) == -1);
    static_assert(doubledLength(128) == -1);
    std::array<std::array<int, maxNotes>, steps> memory {};
    for (auto& chord : memory) chord.fill(empty);
    const int len = 16;
    memory[0][0] = 60;
    memory[0][1] = 64;
    memory[0][2] = 67;
    memory[9][0] = 70;
    // A duplicate copies notes without changing the musical interval vector.
    for (int i = 0; i < len; ++i) memory[i + len] = memory[i];
    assert(memory[16] == memory[0]);
    assert(memory[25] == memory[9]);
    assert(memory[0][0] == 60);  // Original unchanged.
    assert(memory[3][0] == empty); // An empty step stays empty.
    assert(validChord(memory[16], 3));
    assert(PnordeChordTransform::pitch(memory[16][0], 0, 0,
               false, 0, false, 0, 0, 1) == 60);
    std::cout << "PASS v0.6.45 chord duplication boundaries\n";
}
