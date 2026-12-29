// Keyboard shortcut eligibility must be editor-wide and remain suppressed in
// text entry and when the host, rather than PNORDE, owns keyboard focus.
// Does not need JUCE, audio devices or a DAW to execute.
#include "PnordeShortcutScopes.h"
#undef NDEBUG                // assert() has to work in a finished build, too
#include <cassert>
#include <iostream>

int main()
{
    using namespace PnordeShortcutScopes;
    for (int action = -2; action < 12; ++action)
    {
        assert(!permits(Scope::outsideEditor, action, true));
        assert(!permits(Scope::textEntryOrPopup, action, true));
        assert(!permits(Scope::outsideEditor, action, false));
        assert(!permits(Scope::textEntryOrPopup, action, false));
        const bool validSteps = action == 0 || action == 1;
        const bool validProgram = action >= 2 && action < 6;
        assert(permits(Scope::editor, action, true) == (validSteps || validProgram));
        assert(permits(Scope::editor, action, false) == validSteps);
    }
    std::cout << "PASS v0.6.40 editor-wide shortcut focus policy\n";
}
