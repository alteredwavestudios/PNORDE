// ============================================================================
// PnordeChordBuilderState.h - how a chord was built, packed into one number (v0.7.6)
// ============================================================================
// WHAT IT DOES
//   A step of the CHORD lane plays its notes, and nothing else. This number only remembers the choices behind them (root, kind,
//   voicing, extensions, bass), so the chord window can open with them. 0 = the chord was recorded, or is from an old song.
// WHO USES IT
//   PluginProcessor.h saves it with every step. The chord window and PnordeBand.h read and write it.
// HOW IT WORKS
//   encode() puts every choice at its own place in the number, decode() takes it apart and checks it.
// BE CAREFUL
//   Songs store this number: never move a field. The notes of the step always win over this number.
//   A number that makes no sense is refused by decode(), so a damaged song cannot do harm.
// ============================================================================
#pragma once
#include "PnordeAdvancedVoicings.h"
#include "PnordeChordExtensions.h"
#include <cstdint>

namespace PnordeChordBuilderState {
struct Recipe {
    int quality=0, root=0, voicing=0, bass=-1;
    PnordeChordExtensions::Mask extensions=0;
};
constexpr int marker=1<<26;
constexpr int highest=1<<27;
inline bool fieldsValid(const Recipe& r) noexcept {
    return PnordeChordBuilder::validQuality(r.quality) && r.root>=0 && r.root<12 &&
           r.voicing>=0 && r.voicing<int(PnordeAdvancedVoicings::Count) &&
           r.bass>=-1 && r.bass<12 &&
           PnordeChordExtensions::valid(r.quality,r.extensions);
}
inline int encode(const Recipe& r) noexcept {
    return fieldsValid(r) ? marker | r.quality | (r.root<<4) |
        (r.voicing<<8) | (int(r.extensions)<<13) | ((r.bass+1)<<22) : 0;
}
inline bool decode(int data, Recipe& out) noexcept {
    if(data<marker || data>=highest)return false;
    Recipe r;
    r.quality=data&15;r.root=(data>>4)&15;r.voicing=(data>>8)&31;
    r.extensions=PnordeChordExtensions::Mask((data>>13)&511);
    r.bass=((data>>22)&15)-1;
    if(!fieldsValid(r))return false;
    out=r;return true;
}
inline bool validPacked(int data) noexcept {
    if(data==0)return true;
    Recipe r;return decode(data,r);
}
}
