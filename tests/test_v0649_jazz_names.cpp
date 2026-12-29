// v0.6.49: bass-root preference, altered extensions, rootless ambiguity.
#include "PnordeChordNaming.h"
#include "PnordeProjectVersion.h"
#include <array>
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <iostream>
#include <string>
#include <initializer_list>
using namespace PnordeChordNaming;
static Result analyse(std::initializer_list<int> pitches)
{
    std::array<int,12> notes{};
    int n=0;
    for (int midi:pitches) notes[static_cast<size_t>(n++)]=midi;
    return detect(notes.data(),n);
}
int main()
{
    static_assert(PnordeProjectVersion::appBuild==706);
    assert(analyse({48,61,64,67,70}).compact == "C7♭9");
    assert(analyse({36,61,64,67,70}).compact == "C7♭9");
    assert(analyse({48,61,64,70}).compact == "C7♭9"); // omitted fifth
    auto upper=analyse({61,64,67,70});
    assert(upper.compact=="D♭°7" || upper.compact=="C♯°7");
    assert(upper.alternative.find("7♭9")!=std::string::npos);
    assert(upper.full.find("rootless?")!=std::string::npos);
    assert(analyse({60,64,67,70,73,78}).compact == "C7♭9♯11");
    assert(analyse({60,64,67,70,73,80}).compact == "C7♭9♭13");
    assert(analyse({60,64,67,70}).compact == "C7");
    assert(analyse({52,60,67}).compact == "C/E"); // inversions remain valid
    assert(analyse({60,64,67}).compact == "C");
    assert(analyse({60,64,67,70}).alternative.empty());
    std::cout << "PASS v0.6.49 jazz/root detection\n";
}
