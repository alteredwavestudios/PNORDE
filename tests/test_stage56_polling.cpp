// Small safety check: keep the v0.7.0 display metadata and 120-Hz timer
// constant as intended, without touching previous saved project schemas.
#include "PnordeProgramPolling.h"
#include "PnordeProjectVersion.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <cstring>
#include <iostream>

int main()
{
    static_assert(PnordeProgramPolling::rateHz == 120);
    static_assert(PnordeProjectVersion::schema == 3);
    static_assert(PnordeProjectVersion::appBuild == 706);
    static_assert(PnordeProjectVersion::build == 625);
    assert(std::strcmp(PnordeProjectVersion::displayVersion, "1.0.0") == 0);
    assert(std::strcmp(PnordeProjectVersion::release, "1.0.0-beta") == 0);
    std::cout << "PASS: v0.7.0 120-Hz poll constant, unchanged saved-state build/schema, version metadata\n";
}
