// RhythmList.h - test helper (v0.22.0): what the RHYTHM window writes for many styles, dice and settings, one line each.
// Two versions of PNORDE must give the same list (`--rhythms file` of two test programs), or a saved rhythm would
// turn into another one the next time its window is opened. Uses only what every version since v0.11.0 has.
#pragma once
#include <fstream>
#include <cstdint>
static void rhythmList(const char* file)
{
    std::ofstream out(file);
    Rig r; for (int kind : { 1, 2 }) r.p.addOptionalLane(kind);
    const auto fresh = r.p.getRhythmMemory();
    for (int style = 0; style < 42; ++style) for (int n = 0; n < 8; ++n)
    {
        r.p.setRhythmMemory("v=1\nadvanced=1\nlive=0\nstyle=" + juce::String(style) + "\nmelody=" + juce::String(n % 2 == 0 ? 9 : 1) + "\nmotion=" + juce::String(1 + n % 7) + "\nlength=" + juce::String(n % 3 == 0 ? 102 : 1)
                            + "\nsync=" + juce::String(15 + n * 9) + "\nrepeats=40\nalive=" + juce::String(n % 4 == 1 ? 50 : 0) + "\nseed=" + juce::String(style * 977 + n * 131 + 1) + "\ntwist=" + juce::String(n % 4) + "\nrows=0,1,2,3,4,5,6,7,8");
        r.editor->showRhythmPanel(); r.press("DONE", "REROLL"); pump(2); r.editor->dismissContainedPanel();
        std::uint64_t h = 1469598103934665603ull; for (char c : r.all()) h = (h ^ std::uint64_t(std::uint8_t(c))) * 1099511628211ull;
        out << style << " " << n << " " << std::hex << h << std::dec << "\n";
    }
    juce::ignoreUnused(fresh);
}
