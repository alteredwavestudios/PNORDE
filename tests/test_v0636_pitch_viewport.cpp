// PNORDE v0.6.36 offline regression test (C++17, no JUCE required).
#include "../Source/PnordeUIViewport.h"
#include "../Source/PnordeCompositionApply.h"
#include <array>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE; } } while (false)
int main()
{
    using namespace PnordeUIViewport;
    CHECK(clampedColumns(1) == 4);
    CHECK(clampedColumns(4) == 4);
    CHECK(clampedColumns(16) == 16);
    CHECK(clampedColumns(23) == 20);
    CHECK(clampedColumns(32) == 32);
    CHECK(clampedColumns(128) == 32);
    CHECK(changedColumns(4, -1) == 4);
    CHECK(changedColumns(4, +1) == 8);
    CHECK(changedColumns(16, +1) == 20);
    CHECK(changedColumns(32, +1) == 32);
    CHECK(pageForFirstStep(48, 128, 16) == 3);
    CHECK(pageForFirstStep(48, 128, 4) == 12);
    CHECK(pageForFirstStep(48, 128, 32) == 1);
    CHECK(pageForFirstStep(120, 64, 32) == 1);
    CHECK(pageForFirstStep(0, 0, 8) == 0);
    CHECK(clampedPage(31, 128, 4) == 31);
    CHECK(clampedPage(31, 128, 8) == 15);
    CHECK(clampedPage(31, 128, 16) == 7);
    CHECK(clampedPage(31, 128, 32) == 3);

    PnordeCompositionEngine::Phrase phrase;
    phrase.length = 4;
    phrase.pitch[0] = 0;
    phrase.pitch[1] = 20;
    phrase.pitch[2] = -30;
    phrase.pitch[3] = 70;
    // Simulated processor storage: PITCH ONLY must never alter any other row.
    std::array<std::array<int,128>,7> lanes{};
    for (auto& lane:lanes) lane.fill(77);
    PnordeCompositionApply::pitchOnly(phrase, 32,
        [&](int step, int value) {lanes[1][static_cast<std::size_t>(step)] = value;});
    for(int row=0;row<7;++row)
        for(int step=0;step<128;++step)
        {
            if(row != 1 || step >= 32) CHECK(lanes[static_cast<std::size_t>(row)][static_cast<std::size_t>(step)] == 77);
            else CHECK(lanes[1][static_cast<std::size_t>(step)] == phrase.pitch[static_cast<std::size_t>(step % 4)]);
        }
    // Invalid data from a corrupt preset cannot write out of bounds.
    int changes=0;
    PnordeCompositionApply::pitchOnly(phrase, 999,
        [&](int step, int) {if (step < 0 || step >= 128) std::abort(); ++changes;});
    CHECK(changes==128);
    phrase.length=0;
    PnordeCompositionApply::pitchOnly(phrase, 32, [&](int,int){++changes;});
    CHECK(changes==128);
    std::cout << "PASS: v0.6.36 viewport 4..32; non-destructive PITCH-only motif mapping\n";
    return EXIT_SUCCESS;
}
