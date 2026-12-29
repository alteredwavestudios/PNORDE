// ============================================================================
// PnordeSecrets.h - v0.24.0 extras that stay hidden until you find them
// ============================================================================
// WHAT IT DOES
//   Remembers which hidden extras this computer has switched on. A new PNORDE looks simple; whoever looks around
//   in SETTINGS finds more. The first extra is HPPD MODE.
//
// WHO USES IT
//   PluginEditor.cpp: hppdShown(), switchHppdMode(), the windows SETTINGS and PREFERENCES
//   PnordeFooterGeometry.h: the footer has a place for HPPD only when it is shown
//
// HOW IT WORKS
//   One switch for every PNORDE in this program. Its value is kept in PNORDE.settings ("hppdMode"), never in a song.
//   revision() counts the changes, so the other open windows notice them.
//
// HOW TO CHANGE IT
//   A new extra: one more switch like hppd(), read in readSecrets() of PluginEditor.cpp.
//
// BE CAREFUL
//   A song that already uses an extra must keep it and show its button, also on a computer where it is hidden.
// ============================================================================
#pragma once

namespace PnordeSecrets
{
    inline bool& hppd() noexcept { static bool on = false; return on; }
    inline int& revision() noexcept { static int changes = 0; return changes; }
    inline void setHppd(bool on) noexcept { if (on != hppd()) { hppd() = on; ++revision(); } }
}
