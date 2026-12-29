#include "PnordeChordMemory.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <iostream>
#include <array>
int main()
{
    using namespace PnordeChordMemory;
    static_assert(steps == 128 && maxNotes == 12);
    static_assert(validMidiNote(0) && validMidiNote(127));
    static_assert(!validMidiNote(-1) && !validMidiNote(128));
    std::array<int,maxNotes> notes{};
    notes.fill(-1);
    assert(validChord(notes,0));
    notes[0]=48;notes[1]=52;notes[2]=58;notes[3]=63;notes[4]=68;
    assert(validChord(notes,5)); // altered dominant; no scale filtering
    notes[4]=63;assert(!validChord(notes,5)); // reject duplicate pitches
    notes[4]=128;assert(!validChord(notes,5)); // reject invalid MIDI note
    notes[4]=68;assert(!validChord(notes,13));
    std::cout << "PASS: v0.6.42 chord memory bounds and note validation\n";
}
