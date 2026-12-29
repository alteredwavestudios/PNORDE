#include "PnordeAdvancedVoicings.h"
#include "PnordeChordExtensions.h"
#include "PnordeFooterGeometry.h"
#include "PnordeChordColumns.h"
#include "PnordeProjectVersion.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <iostream>
#include <string>
using namespace PnordeAdvancedVoicings;
using namespace PnordeChordExtensions;
int main() {
    static_assert(PnordeProjectVersion::appBuild==706);
    static_assert(PnordeProjectVersion::schema==3);
    auto dom=int(PnordeChordBuilder::Quality::Dominant7);
    const auto g13=generate(dom,7,0,bit(Nine)|bit(Thirteen));
    assert(g13.valid && g13.count==6); // SIX voices, never truncate to four!
    auto rootless=arrange(g13,7,dom,RootlessA);
    assert(rootless.valid&&rootless.count==4); // v0.10.0: 3-13-b7-9 (no root, no plain 5th)
    assert(rootless.notes[0]%12==11&&rootless.notes[1]%12==4&&rootless.notes[2]%12==5&&rootless.notes[3]%12==9);
    for(int i=0;i<rootless.count;++i)assert(rootless.notes[size_t(i)]%12!=7);
    auto rootlessB=arrange(g13,7,dom,RootlessB);
    assert(rootlessB.valid&&rootlessB.count==4);
    assert(rootlessB.notes[0]%12==5&&rootlessB.notes[1]%12==9&&rootlessB.notes[2]%12==11&&rootlessB.notes[3]%12==4);
    auto doubled=arrange(g13,7,dom,OctaveDoubling);
    assert(doubled.valid&&doubled.count==7);
    const auto drop2=arrange(g13,7,dom,Drop2);
    assert(drop2.valid&&drop2.count==6);
    const auto spread=arrange(g13,7,dom,Wide);
    assert(spread.valid&&spread.count==6);
    const auto bass=addBass(g13,7,0,2);
    assert(bass.valid&&bass.count==7&&bass.notes[0]%12==0);
    assert(bass.symbol=="G13/C");
    // Stress every valid extension + supported advanced voicing: no duplicated
    // notes, no MIDI out of range, and voice counts can exceed four.
    for(int q=0;q<PnordeChordBuilder::qualityCount();++q)
    for(int root=0;root<12;++root)
    for(Mask mask=0;mask<=allBits;++mask) {
        if(!valid(q,mask))continue;
        const auto chord=generate(q,root,0,mask);
        assert(chord.valid);
        for(int mode=0;mode < static_cast<int>(PnordeAdvancedVoicings::Count);++mode) {
            if(!permitted(mode,q,chord))continue;
            const auto out=arrange(chord,root,q,mode);
            if(out.valid)assert(check(out));
        }
    }
    // The main-footer actions and zoom remain contiguous and the MIDI OUT
    // label gets a nonnegative x position at minimum and large window sizes.
    for(int w=800;w<=2200;w+=50) {
        const auto f=PnordeFooterGeometry::compute(w,900);
        assert(f.midi.x>=44 && f.refresh.right()<=f.save.x);
        assert(f.zoom.x>=f.output.right() && f.settings.x==f.zoom.right()+5);
        assert(f.settings.right()<=w);
        assert(f.credit.x>=0);
        if(f.stacked) assert(f.reset.y>f.pause.y);
    }
    using namespace PnordeChordColumns;
    assert(valid(defaults));
    assert(defaults.size()==5);
    std::cout << "PASS v0.7.5: full-sized advanced voicings, optional bass, footer, 5 columns\n";
}
