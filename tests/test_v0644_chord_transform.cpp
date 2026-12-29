#include "PnordeChordTransform.h"
#include "PnordeChordMemory.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <iostream>
#include <array>
int main()
{
    using PnordeChordTransform::pitch;
    // Saved jazz voicings remain literal by default, no matter the key/scale.
    assert(pitch(61,0,0,false,2,false,0,6,1)==61);
    // Semitone and octave controls are additive, but never destructive.
    assert(pitch(61,+2,+1,false,0,false,0,0,1)==75);
    assert(pitch(61,-2,-1,false,0,false,0,0,1)==47);
    // OCTAVE lane only influences the chord when the checkbox is selected.
    assert(pitch(61,0,0,true,+1,false,0,0,1)==73);
    assert(pitch(61,0,0,true,-2,false,0,0,1)==37);
    // Key-follow transposes the recorded voicing then snaps each new pitch
    // to CURRENT scale. In major C#, chromatic C-> C# is made diatonic.
    assert(pitch(60,0,0,false,0,true,0,2,1)==62);
    // Non-diatonic C# becomes C in C major, retains original storage.
    assert(pitch(61,0,0,false,0,true,0,0,1)==60);
    // Chromatic now preserves recorded pitches even when global key changes.
    assert(pitch(61,0,0,false,0,true,0,2,0)==61);
    assert(pitch(61,0,0,false,0,true,0,2,13)==63);
    // Do not clamp out-of-range notes to 0/127 (which can duplicate voices).
    assert(pitch(123,12,0,false,0,false,0,0,1)==-1);
    assert(pitch(3,-12,0,false,0,false,0,0,1)==-1);
    // Distinct chords can be stored while their live output snaps to one pitch.
    std::array<int,PnordeChordMemory::maxNotes> notes{};
    notes.fill(-1);notes[0]=60;notes[1]=61;
    assert(PnordeChordMemory::validChord(notes,2));
    assert(pitch(notes[0],0,0,false,0,true,0,0,1)==
           pitch(notes[1],0,0,false,0,true,0,0,1));
    std::cout<<"PASS v0.6.44 chord transforms and old default behavior\n";
}
