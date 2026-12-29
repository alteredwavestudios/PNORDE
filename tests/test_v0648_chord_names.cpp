// JUCE-free tests for compact jazz names and non-destructive transform labels.
#include "PnordeChordNaming.h"
#include <array>
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <iostream>
#include <string>
#include <initializer_list>
using namespace PnordeChordNaming;
static std::string name(std::initializer_list<int> notes)
{
    const int a[12] = {};
    std::array<int,12> n{};
    int count=0; for (int x: notes) n[static_cast<size_t>(count++)] = x;
    (void)a;
    return detect(n.data(),count).compact;
}
int main()
{
    assert(name({60,64,67}) == "C");
    assert(name({60,63,67}) == "Cm");
    assert(name({60,63,66}) == "C°");
    assert(name({60,64,68}) == "C+");
    assert(name({60,64,67,71}) == "CΔ7");
    assert(name({60,63,67,70}) == "Cm7");
    assert(name({60,64,67,70}) == "C7");
    assert(name({60,63,66,70}) == "Cø7");
    assert(name({60,63,66,69}) == "C°7");
    assert(name({60,64,67,69}) == "C6");
    assert(name({60,64,67,74}) == "Cadd9");
    assert(name({60,64,67,69,74}) == "C6/9");
    assert(name({60,65,67}) == "Csus4");
    assert(name({60,65,67,70}) == "C7sus4");
    assert(name({60,64,67,70,74}) == "C9");
    assert(name({60,64,67,70,74,77}) == "C11");
    assert(name({60,64,67,70,74,81}) == "C13");
    assert(name({60,64,67,70,73}) == "C7♭9");
    assert(name({60,64,67,70,78}) == "C7♯11");
    assert(name({52,60,67}) == "C/E");
    assert(name({60,61,62,63,64}) == "5N");
    assert(name({60,64,67}) != "3N");
    assert(detect(nullptr,0).compact == "OFF");
    assert(detect(nullptr,0,true).compact == "MIC");
    std::array<int,12> notes{};
    notes[0]=60; notes[1]=64; notes[2]=67; notes[3]=71;
    auto changed = sounding(notes,4,0,0,false,0,true,0,0,3); // C dorian
    assert(detect(changed.notes.data(),changed.count).compact == "Cm7");
    auto up = sounding(notes,4,3,0,false,0,false,0,0,1);
    assert(detect(up.notes.data(),up.count).compact == "D♯Δ7" ||
           detect(up.notes.data(),up.count).compact == "E♭Δ7");
    auto key = sounding(notes,4,0,0,false,0,true,0,2,1);
    assert(detect(key.notes.data(),key.count).compact == "DΔ7");
    std::array<int,12> microSource{60,61,62,63,64};
    const auto fractional = sounding(microSource,5,0,0,false,0,true,0,0,32);      // a scale with notes between the keys (the EDO scales left in v0.10.0)
    assert(fractional.micro);
    assert(detect(fractional.notes.data(),fractional.count,fractional.micro).compact == "MIC");
    const auto standard = sounding(notes,4,0,0,false,0,true,0,0,1);
    assert(!standard.micro);
    // Non destructive: input notes remain unchanged after all transformations.
    assert(notes[0]==60 && notes[1]==64 && notes[2]==67 && notes[3]==71);
    std::cout << "PASS v0.6.48 chord naming and transformed notes\n";
}
