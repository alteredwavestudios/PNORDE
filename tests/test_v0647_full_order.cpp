#include "PnordeFullLaneOrder.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <iostream>
int main()
{
    auto rows=PnordeFullLaneOrder::defaults<23>();
    assert(PnordeFullLaneOrder::valid(rows));
    assert(!PnordeFullLaneOrder::moveBefore(rows,0,3));
    assert(!PnordeFullLaneOrder::moveBefore(rows,2,0));
    assert(PnordeFullLaneOrder::moveBefore(rows,22,1));
    assert(rows[0]==0 && rows[1]==22 && rows[2]==1);
    assert(PnordeFullLaneOrder::moveAfter(rows,7,0));
    assert(rows[1]==7 && rows[0]==0);
    assert(PnordeFullLaneOrder::moveAfter(rows,21,22));
    assert(PnordeFullLaneOrder::valid(rows));
    assert(!PnordeFullLaneOrder::moveAfter(rows,1,1));
    auto corrupted=rows;corrupted[4]=corrupted[3];
    assert(!PnordeFullLaneOrder::valid(corrupted));
    assert(!PnordeFullLaneOrder::moveBefore(corrupted,10,11));
    // Try every possible source/target pairing, including both ends.
    // UI changes must never duplicate/lose a musical lane or move SEQ.
    for (int source=1; source<23; ++source)
        for (int target=0; target<23; ++target)
        {
            auto test=PnordeFullLaneOrder::defaults<23>();
            const bool result=PnordeFullLaneOrder::moveAfter(test, source, target);
            if (source==target) assert(!result);
            else assert(result);
            assert(PnordeFullLaneOrder::valid(test));
            assert(test[0]==0);
            auto before=PnordeFullLaneOrder::defaults<23>();
            const bool beforeResult=PnordeFullLaneOrder::moveBefore(before,source,target);
            if(target==0 || source==target) assert(!beforeResult);
            else assert(beforeResult);
            assert(PnordeFullLaneOrder::valid(before));
            assert(before[0]==0);
        }
    std::cout << "PASS v0.6.47 visual order (pinned SEQ, add-between, all lane IDs)\n";
}
