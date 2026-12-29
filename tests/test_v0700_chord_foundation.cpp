#include "PnordeChordTransform.h"
#include "PnordeChordNaming.h"
#include "PnordeProjectVersion.h"
#include <cstdlib>
#include <iostream>
#include <array>

#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "FAIL line " << __LINE__ << ": " << #condition << "\n"; \
    return EXIT_FAILURE; } } while (false)

int main()
{
    using PnordeChordTransform::pitch;
    static_assert(PnordeProjectVersion::appBuild == 706);
    static_assert(PnordeProjectVersion::schema == 3);
    static_assert(PnordeProjectVersion::build == 625);
    // Chromatic plus follow=ON must NOT cause global-key transposition.
    for (int recordedKey=0;recordedKey<12;++recordedKey)
        for (int currentKey=0;currentKey<12;++currentKey)
            for (int note=0;note<128;++note)
                CHECK(pitch(note,0,0,false,0,true,
                             recordedKey,currentKey,0)==note);
    // User-directed transpose/octave and lane-follow still work.
    CHECK(pitch(60,2,1,false,0,true,0,7,0)==74);
    CHECK(pitch(60,0,0,true,1,true,0,7,0)==72);
    // Other scales still follow the key non-destructively.
    CHECK(pitch(60,0,0,false,0,true,0,2,1)==62);
    CHECK(pitch(61,0,0,false,0,true,0,0,1)==60);
    // Live naming follows the same transformation as actual playback.
    std::array<int,12> chord{}; chord.fill(-1);
    chord[0]=60; chord[1]=64; chord[2]=67;
    const auto sounding = PnordeChordNaming::sounding(chord,3,
                      0,0,false,0,true,0,7,0);
    CHECK(sounding.count==3);
    CHECK(sounding.notes[0]==60 && sounding.notes[1]==64 && sounding.notes[2]==67);
    std::cout << "PASS v0.7.0 chromatic chord foundation\n";
}
