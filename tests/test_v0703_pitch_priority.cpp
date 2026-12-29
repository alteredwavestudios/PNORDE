#include "PnordePitchPriority.h"
#include "PnordeFooterGeometry.h"
#include "PnordeProjectVersion.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <string>
#include <iostream>
using T=PnordePitchPriority::Trigger;
int main()
{
    static_assert(PnordeProjectVersion::appBuild==706);
    // Current projects: PITCH on beats CHORD unless CHORD priority selected.
    assert(PnordePitchPriority::choose(true,true,false,true)==T::pitch);
    assert(PnordePitchPriority::choose(true,true,true,false)==T::chord);
    // PITCH OFF: chord pass-through even in PITCH priority mode.
    assert(PnordePitchPriority::choose(false,true,false,false)==T::chord);
    assert(PnordePitchPriority::choose(false,true,true,true)==T::chord);
    // PITCH OFF with empty chord: repeat previous effective pitch.
    assert(PnordePitchPriority::choose(false,false,false,true)==T::repeat);
    assert(PnordePitchPriority::choose(false,false,true,true)==T::repeat);
    // At transport start, an OFF step with no chord has no previous note.
    assert(PnordePitchPriority::choose(false,false,false,false)==T::silence);
    assert(PnordePitchPriority::choose(false,false,true,false)==T::silence);
    // Existing projects with all PITCH flags ON never lose ordinary notes.
    assert(PnordePitchPriority::choose(true,false,false,false)==T::pitch);
    for(int w:{800,1024,1280,1920,2800})
        assert(PnordeFooterGeometry::compute(w,900).zoom.right()+5 ==
               PnordeFooterGeometry::compute(w,900).settings.x);
    std::cout << "PASS v0.7.3: PITCH OFF chord fallback, hold and footer geometry\n";
}
