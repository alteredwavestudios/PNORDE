#include "PnordeChordExtensions.h"
#include "PnordeFooterGeometry.h"
#include "PnordeProjectVersion.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <iostream>
#include <string>
using namespace PnordeChordExtensions;
using Q=PnordeChordBuilder::Quality;
static int q(Q x) {return int(x);}
int main() {
    static_assert(PnordeProjectVersion::appBuild==706);
    static_assert(PnordeProjectVersion::schema==3);
    static_assert(PnordeProjectVersion::build==625);
    assert(!valid(q(Q::Dominant7),bit(Flat9)|bit(Nine)));
    assert(!valid(q(Q::Dominant7),bit(Eleven)));
    assert(!valid(q(Q::Minor7),bit(Sharp9)));
    assert(!valid(q(Q::Dominant7),bit(Sharp5)|bit(Thirteen)));
    assert(toggle(q(Q::Dominant7),bit(Flat9),Nine)==bit(Nine));
    assert(toggle(q(Q::Dominant7),bit(Nine),Nine)==0);
    assert(toggle(q(Q::Dominant7),0,Eleven)==0);
    for(int quality=0;quality<PnordeChordBuilder::qualityCount();++quality)
    for(int root=0;root<12;++root)
    for(int inv=0;inv<PnordeChordBuilder::voicingCount(quality);++inv)
    for(Mask mask=0;mask<=allBits;++mask) {
        const auto built=generate(quality,root,inv,mask);
        assert(built.valid==valid(quality,mask));
        if(!built.valid)continue;
        assert(built.count<=12&&built.count>=3);
        for(int i=0;i<built.count;++i) {
            assert(built.notes[size_t(i)]>=0&&built.notes[size_t(i)]<=127);
            if(i>0) assert(built.notes[size_t(i)]>built.notes[size_t(i-1)]);
        }
    }
    const auto g13=generate(q(Q::Dominant7),7,0,bit(Nine)|bit(Thirteen));
    assert(g13.valid && g13.symbol=="G13" && g13.count==6);
    const auto c7b9=generate(q(Q::Dominant7),0,0,bit(Flat9));
    assert(c7b9.valid && c7b9.symbol=="C7♭9" && c7b9.notes[4]==61);
    const auto c7s11=generate(q(Q::Dominant7),0,0,bit(Sharp11));
    assert(c7s11.valid && c7s11.symbol=="C7♯11");
    const auto c69=generate(q(Q::Major6),0,0,bit(Nine));
    assert(c69.valid && c69.symbol=="C6/9");
    const auto cm11=generate(q(Q::Minor7),0,0,bit(Nine)|bit(Eleven));
    assert(cm11.valid && cm11.symbol=="Cm11");
    const auto old=PnordeChordBuilder::generate(q(Q::Major7),0,3);
    const auto same=generate(q(Q::Major7),0,3,0);
    assert(old.notes==same.notes && old.symbol==same.symbol);
    std::cout << "PASS v0.7.4: all chords, tensions, inversion and bounds\n";
}
