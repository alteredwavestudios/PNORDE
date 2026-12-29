// ============================================================================
// PnordeInterfaceSize.h - how big PNORDE is drawn on this screen (v0.19.0)
// ============================================================================
// WHAT IT DOES
//   Works out how much bigger or smaller everything is drawn (75 % to 150 %), and how large the window may
//   then be. This is another thing than the size of the window: dragging a corner gives more room, the
//   interface size makes the letters and buttons themselves bigger.
// WHO USES IT
//   PolyrhythmMIDIEditor::applyInterfaceSize() (PluginEditor.cpp), the gear menu and the Preferences.
// HOW IT WORKS
//   AUTO is 100 %, unless the screen is too small for the smallest PNORDE window. Then it takes the largest
//   size that fits. All numbers are pixels as Windows counts them, so a display that Windows itself
//   enlarges (125 %, 150 %) simply counts as a smaller screen.
// HOW TO CHANGE IT
//   More steps in the menu: `choices`. They stay between the borders in PnordeLimits::interfaceSize.
// BE CAREFUL
//   The size is a preference of this computer. It is never saved in a song: the same song opens on a
//   laptop and on a big screen. No JUCE here, so the test can try every screen.
// ============================================================================
#pragma once
#include "PnordeLayoutGeometry.h"
#include "PnordeLimits.h"
#include <algorithm>
#include <array>

namespace PnordeInterfaceSize
{
inline constexpr std::array<int, 8> choices { 75, 80, 90, 100, 110, 125, 140, 150 };       // percent
constexpr int frame = 32;                                  // the DAW puts a title bar above the window

struct Size { int w = 0, h = 0; };

// The part of a screen a plug-in window can use. {0, 0} = nobody knows the screen: then anything fits.
inline Size room(int screenW, int screenH) noexcept { return screenW <= 0 || screenH <= 0 ? Size { 100000, 100000 } : Size { screenW, std::max(1, screenH - frame) }; }
// Does the smallest PNORDE window fit at this size?
inline bool fits(int percent, Size room) noexcept
{ return PnordeLayout::minWidth * percent <= room.w * 100 && PnordeLayout::minHeight * percent <= room.h * 100; }
// AUTO.
inline int automatic(Size room) noexcept
{
    for (int i = static_cast<int>(choices.size()); --i >= 0;)
        if (choices[static_cast<size_t>(i)] <= 100 && fits(choices[static_cast<size_t>(i)], room)) return choices[static_cast<size_t>(i)];
    return choices.front();
}
// What the preference means on this screen. 0 = AUTO. A size that does not fit here (the preference was
// made on another screen) becomes the largest one that does, so no button is ever out of reach.
inline int percentFor(int preference, Size room) noexcept
{
    const int wanted = PnordeLimits::interfaceSize.keep(preference);
    if (wanted == 0) return automatic(room);
    int best = 0;
    for (int c : choices) if (c <= std::max(wanted, choices.front()) && fits(c, room)) best = c;
    return best == 0 ? choices.front() : best;
}
// The window, before it is drawn bigger or smaller: as wanted, but never more than the screen can show.
inline Size window(Size wanted, int percent, Size room) noexcept
{
    const auto most = [percent](int pixels) { return static_cast<int>(static_cast<long long>(pixels) * 100 / percent); };
    return { std::clamp(std::min(wanted.w, most(room.w)), PnordeLayout::minWidth, PnordeLayout::maxWidth),
             std::clamp(std::min(wanted.h, most(room.h)), PnordeLayout::minHeight, PnordeLayout::maxHeight) };
}
}
