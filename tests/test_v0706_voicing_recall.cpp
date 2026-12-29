#include "PnordeChordBuilderState.h"
#include "PnordeProjectVersion.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <array>
#include <algorithm>
#include <iostream>
using namespace PnordeAdvancedVoicings;
using namespace PnordeChordExtensions;
// Verify that the generated notes can be assigned to separate real strings
// within a four-fret hand position; don't just trust the generator's claim.
bool plausibleStrings(const Chord& chord, bool ukulele){
    const std::array<int,6> tuning=ukulele ? std::array<int,6>{{67,60,64,69,-1,-1}}
                                            : std::array<int,6>{{40,45,50,55,59,64}};
    const int strings=ukulele?4:6;
    const auto assign=[&](auto&& self,int noteIndex,unsigned used,int low,int high)->bool{
        if(noteIndex==chord.count) return true;
        for(int string=0;string<strings;++string){
            if((used & (1u<<unsigned(string)))!=0)continue;
            const int fret=chord.notes[size_t(noteIndex)]-tuning[size_t(string)];
            if(fret<0||fret>(ukulele?12:17))continue;          // the guitar shapes of v0.9.1 go up to fret 17 (PnordeGuitarShapes.h)
            const int newLow=fret==0?low:std::min(low,fret);
            const int newHigh=fret==0?high:std::max(high,fret);
            if(newHigh-newLow>4)continue;
            if(self(self,noteIndex+1,used|(1u<<unsigned(string)),newLow,newHigh))return true;
        }
        return false;
    };
    return assign(assign,0,0,13,0);
}
int main(){
    static_assert(PnordeProjectVersion::appBuild==706);
    using PnordeChordBuilderState::Recipe;
    using PnordeChordBuilderState::encode;
    using PnordeChordBuilderState::decode;
    Recipe out{};
    assert(!decode(0,out)); // old/recorded chord: no builder recipe
    assert(PnordeChordBuilderState::validPacked(0));
    for(int q=0;q<PnordeChordBuilder::qualityCount();++q)
    for(int root=0;root<12;++root)
    for(int kind=0;kind<int(PnordeAdvancedVoicings::Count);++kind){
        Recipe r{q,root,kind,-1,0};
        const int packed=encode(r);
        assert(packed!=0 && PnordeChordBuilderState::validPacked(packed));
        Recipe restore{};
        assert(decode(packed,restore));
        assert(restore.quality==q && restore.root==root && restore.voicing==kind);
    }
    Recipe complex{int(PnordeChordBuilder::Quality::Dominant7),7,GuitarComp,4,
                  bit(Sharp11)|bit(Thirteen)};
    const int encoded=encode(complex);
    assert(encoded && decode(encoded,out));
    assert(out.bass==4 && out.extensions==complex.extensions);
    assert(!PnordeChordBuilderState::validPacked(-1));
    assert(!PnordeChordBuilderState::validPacked((1<<27)-1));
    // Every new voicing must produce valid ascending MIDI notes or correctly
    // signal that this particular chord/extension combination doesn't fit.
    int validGuitar=0,validUke=0,validQuartal=0;
    for(int q=0;q<PnordeChordBuilder::qualityCount();++q)
    for(int root=0;root<12;++root)
    for(const Mask mask : {Mask(0),bit(Nine),bit(Nine)|bit(Eleven),
                           bit(Nine)|bit(Thirteen),bit(Flat9),bit(Sharp11)}){
        if(!valid(q,mask))continue;
        const auto chord=generate(q,root,0,mask);
        assert(chord.valid);
        for(int mode=int(GuideTones);mode<int(PnordeAdvancedVoicings::Count);++mode){
            if(!permitted(mode,q,chord))continue;
            auto arranged=arrange(chord,root,q,mode);
            if(!arranged.valid)continue;
            assert(check(arranged));
            if(mode==GuitarComp || mode==GuitarShell){
                assert(arranged.count<=6 && plausibleStrings(arranged,false));
                ++validGuitar;
            }
            if(mode==Ukulele){assert(arranged.count<=4 && plausibleStrings(arranged,true));++validUke;}
            if(mode==Quartal)++validQuartal;
            if(mode==Drop2And4)assert(arranged.count==chord.count);
            if(mode==OrganBlock)assert(arranged.count==chord.count+1);
        }
    }
    assert(validGuitar>0 && validUke>0 && validQuartal>0);
    const auto dmin11=generate(int(PnordeChordBuilder::Quality::Minor7),2,0,
        bit(Nine)|bit(Eleven));
    const auto quartal=arrange(dmin11,2,int(PnordeChordBuilder::Quality::Minor7),Quartal);
    assert(quartal.valid && quartal.count>=3);
    const auto soWhat=arrange(dmin11,2,int(PnordeChordBuilder::Quality::Minor7),SoWhat);
    assert(soWhat.valid && soWhat.count==5);
    assert(soWhat.notes[0]==52 && soWhat.notes[4]==71); // E3 to B4, modal shape
    std::cout<<"PASS v0.7.6 builder recipe recall, jazz, string and organ voicings\n";
}
