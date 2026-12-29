// ============================================================================
// PnordeFonts.h - every font of the window, and drawing text fast (v0.7.7)
// ============================================================================
// WHAT IT DOES
// PNORDE v0.7.7 typography. Every UI font in the editor comes from here so the
// look is identical in every host and on every PC (no system-font lottery).
//   ui()        Chakra Petch  - labels, lane headers, buttons, menus, tooltips
//   mono()      JetBrains Mono - numeric readouts (fixed-width digits do not
//                               jitter while values animate)
//   audiowide() the PNORDE logo face (unchanged)
// Glyphs the embedded faces lack (flat/sharp signs, Cyrillic) fall back to
// Bahnschrift / Segoe UI Symbol via JUCE's per-run font fallback.
//
// WHO USES IT
//   Every window. PnordeFonts.cpp contains the functions.
// HOW TO CHANGE IT
//   Another font: scripts/embed_fonts.py, then load it in PnordeFonts.cpp.
// BE CAREFUL
//   Never keep a font in a static variable outside of here: it would live longer than the window, and closing the DAW could hang.
// ============================================================================
#pragma once
#include <JuceHeader.h>

namespace PnordeFonts
{
enum class Weight { medium, semiBold, bold };

juce::Font ui(float size, Weight weight = Weight::semiBold);
juce::Typeface::Ptr uiTypeface(Weight weight);
juce::Font mono(float size, bool bold = true);
juce::Typeface::Ptr audiowide();

// Legacy bool form used throughout the editor: bold -> SemiBold, plain -> Medium.
inline juce::Font ui(float size, bool bold)
{
    return ui(size, bold ? Weight::semiBold : Weight::medium);
}

// v0.8.1 - why this exists (the "Ableton won't close" fix):
// The fonts used to live in 'static' variables, which are only destroyed
// when Windows unloads the plug-in file - after JUCE's text system has
// already shut down, and while Windows holds a global lock. Destroying a
// font at that moment can hang or crash the host on exit.
// Now every editor window holds a Lifetime. The fonts are loaded when the
// first window opens and released as soon as the last window closes, while
// JUCE is still fully running.
class Lifetime
{
public:
    Lifetime();
    ~Lifetime();
    Lifetime(const Lifetime&) = delete;
    Lifetime& operator=(const Lifetime&) = delete;
};
}

// v0.11.0 - why PNORDE draws text through here instead of g.drawText():
// working out where every letter goes is the slowest part of drawing text.
// JUCE remembers the last 128 results, but the lane grid alone draws more
// pieces of text than that per frame, so it never found one and started again
// each time. This remembers thousands; the look is exactly the same. It is
// emptied together with the fonts when the last window closes.
namespace PnordeText
{
void draw(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
          juce::Justification justification, bool ellipsesIfTooBig = true);
inline void draw(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
                 juce::Justification justification, bool ellipsesIfTooBig = true)
{ draw(g, text, area.toFloat(), justification, ellipsesIfTooBig); }
inline void draw(juce::Graphics& g, const juce::String& text, int x, int y, int w, int h,
                 juce::Justification justification, bool ellipsesIfTooBig = true)
{ draw(g, text, juce::Rectangle<int>(x, y, w, h), justification, ellipsesIfTooBig); }

void fitted(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
            juce::Justification justification, int maximumLines, float minimumHorizontalScale = 0.0f);
inline void fitted(juce::Graphics& g, const juce::String& text, int x, int y, int w, int h,
                   juce::Justification justification, int maximumLines, float minimumHorizontalScale = 0.0f)
{ fitted(g, text, juce::Rectangle<int>(x, y, w, h), justification, maximumLines, minimumHorizontalScale); }

int rememberedLayouts();   // for tests
}
