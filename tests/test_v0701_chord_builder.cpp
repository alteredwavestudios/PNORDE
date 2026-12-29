#include "PnordeChordBuilder.h"
#include "PnordeChordNaming.h"
#include "PnordeProjectVersion.h"
#include <iostream>
#include <string>

#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "FAIL line " << __LINE__ << ": " << #condition << "\n"; \
    return 1; } } while (false)

int main()
{
    using namespace PnordeChordBuilder;
    static_assert(PnordeProjectVersion::appBuild == 706);
    static_assert(PnordeProjectVersion::schema == 3); // older Ableton sets load
    static_assert(PnordeProjectVersion::build == 625); // existing saved-state marker
    CHECK(qualityCount() == 15);
    CHECK(!generate(-1,0,0).valid);
    CHECK(!generate(qualityCount(),0,0).valid);
    CHECK(!generate(0,-1,0).valid);
    CHECK(!generate(0,12,0).valid);
    CHECK(!generate(0,0,3).valid);
    for (int q=0;q<qualityCount();++q)
    for (int root=0;root<12;++root)
    for (int inv=0;inv<voicingCount(q);++inv)
    {
        const auto c = generate(q,root,inv);
        CHECK(c.valid);
        CHECK(c.count == voicingCount(q));
        CHECK(c.count >= 3 && c.count <= 4);
        for (int v=0;v<c.count;++v)
        {
            CHECK(c.notes[v] >= 0 && c.notes[v] <= 127);
            if (v>0) CHECK(c.notes[v]>c.notes[v-1]);
        }
        for (int v=c.count;v<maxVoices;++v) CHECK(c.notes[v]==-1);
        CHECK(!c.symbol.empty());
        if (inv==0) CHECK(c.symbol.find('/')==std::string::npos);
    }
    const auto major = generate(static_cast<int>(Quality::Major),0,0);
    CHECK(major.count==3 && major.notes[0]==48 && major.notes[1]==52 && major.notes[2]==55);
    CHECK(major.symbol=="C");
    const auto first = generate(static_cast<int>(Quality::Major),0,1);
    CHECK(first.symbol=="C/E" && first.notes[0]==52 && first.notes[1]==55 && first.notes[2]==60);
    const auto second = generate(static_cast<int>(Quality::Major),0,2);
    CHECK(second.symbol=="C/G" && second.notes[0]==55 && second.notes[1]==60 && second.notes[2]==64);
    const auto major7inv = generate(static_cast<int>(Quality::Major7),0,3);
    CHECK(major7inv.symbol=="CΔ7/B");
    CHECK(major7inv.notes[0]==59 && major7inv.notes[1]==60 && major7inv.notes[2]==64 && major7inv.notes[3]==67);
    const auto dbm7 = generate(static_cast<int>(Quality::Minor7),1,0);
    CHECK(dbm7.symbol=="D♭m7" && dbm7.notes[0]==49);
    const auto dim7 = generate(static_cast<int>(Quality::Diminished7),0,0);
    CHECK(dim7.symbol=="C°7" && dim7.notes[3]==57);
    const auto sus = generate(static_cast<int>(Quality::Dominant7Sus4),7,0);
    CHECK(sus.symbol=="G7sus4" && sus.notes[0]==55);
    const auto named = PnordeChordNaming::detect(major.notes.data(),major.count);
    CHECK(named.recognised && named.compact=="C");
    // Generating a preview does not mutate the source notes supplied to the naming engine.
    CHECK(major.notes[0]==48 && major.notes[1]==52 && major.notes[2]==55);
    std::cout << "PASS v0.7.1 simple chord generator (all quality/root/inversion combinations)\n";
    return 0;
}
