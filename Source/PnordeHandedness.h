// ============================================================================
// PnordeHandedness.h - pictures for left-handed players (v0.19.0)
// ============================================================================
// WHAT IT DOES
//   One switch: are the pictures of guitars, ukuleles, banjos ... shown the way a left-handed player sees
//   them? Then the thick string of a chord chart is on the right, and the neck of the moving guitar
//   points the other way. The music, the finger numbers and the tab stay the same.
// WHO USES IT
//   PnordeDiagramView.h (chord charts), PnordeComposerMyStrum.inl (the moving guitar) and
//   PnordeComposerLearn.inl (the scale on the neck) ask left(). The gear menu, the tuning menus and the
//   Preferences change it.
// HOW IT WORKS
//   All windows of this program share the switch, because it belongs to you and not to a song. The main
//   window reads it from the preferences ("leftHanded") when it opens.
// BE CAREFUL
//   Message thread only. A new picture of a neck should ask left() too.
// ============================================================================
#pragma once

struct PnordeHandedness
{
    static bool& left() noexcept { static bool on = false; return on; }
    // The main window: changes the switch, remembers it and draws everything again.
    virtual void setLeftHanded(bool on) = 0;
    virtual ~PnordeHandedness() = default;
};
