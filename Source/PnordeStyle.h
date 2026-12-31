// ============================================================================
// PnordeStyle.h - the shapes that make PNORDE look like PNORDE (v0.7.7)
// ============================================================================
// WHAT IT DOES
// PnordeStyle.h — v0.7.7 "cybernetic HUD" design tokens and drawing helpers
// GUI / message thread ONLY. Nothing here touches MIDI, saved state or clocks.
// One place for the shapes that give PNORDE its HUD look: chamfered panels,
// corner brackets, hairlines, scanline / dot-matrix textures and the playhead
// "laser". Colours always come from the active theme; this file only decides
// geometry and alpha so every palette keeps its own identity.
//
// Textures are tiny tiles built once per colour and reused with a tiled image
// fill, so they cost almost nothing per frame (no per-pixel loops in paint).
//
// WHO USES IT
//   Everything that draws: PluginEditor.cpp and all windows.
// HOW TO CHANGE IT
//   Round or cut corners, thickness of lines, strength of the patterns: the numbers in each function. It changes everywhere at once.
// BE CAREFUL
//   Window only. A colour never belongs in here: it comes from the theme.
// ============================================================================
#pragma once
#include <JuceHeader.h>
#include "PnordeAccess.h"
#include "PnordePictures.h"
#include "PnordeFonts.h"
#include <cmath>

// The name of the key for shortcuts, for tips: "UNDO (" PNORDE_CTRL " + Z)". On a Mac it is Cmd.
// PNORDE_CABLE is a virtual MIDI cable: it carries the notes into a DAW that takes none from PNORDE directly (docs/MIDI_SETUP.md, part 3).
#if JUCE_MAC
 #define PNORDE_CTRL "Cmd"
 #define PNORDE_CABLE "the IAC Driver (switch it on in Audio MIDI Setup)"
#elif JUCE_LINUX
 #define PNORDE_CTRL "Ctrl"
 #define PNORDE_CABLE "Midi Through"
#else
 #define PNORDE_CTRL "Ctrl"
 #define PNORDE_CABLE "loopMIDI, for example"
#endif

namespace PnordeStyle
{
// ---- Tokens ---------------------------------------------------------------
constexpr float cellRadius   = 3.0f;  // step cells: tighter than v0.7.6's 5px
constexpr float stripRadius  = 2.0f;  // beat-group strips behind cells
constexpr float panelCut     = 9.0f;  // lane panel chamfer
constexpr float controlCut   = 5.0f;  // buttons / combo boxes chamfer
constexpr float hairline     = 1.0f;

// Numeric readouts: embedded JetBrains Mono (fixed-width digits, no jitter
// while values animate). See PnordeFonts.h.
inline juce::Font numeric(float size, bool bold = true)
{
    return PnordeFonts::mono(size, bold);
}

// ---- Contrast (v0.7.8) ----------------------------------------------------
// WCAG relative luminance / contrast ratio. Used so text on every button,
// cell and caption stays readable on both light and dark themes, whatever
// colour a theme or a state supplies.
inline float luminance(juce::Colour c) noexcept
{
    auto lin = [](float v) { return v <= 0.03928f ? v / 12.92f
                                                  : std::pow((v + 0.055f) / 1.055f, 2.4f); };
    return 0.2126f * lin(c.getFloatRed()) + 0.7152f * lin(c.getFloatGreen())
         + 0.0722f * lin(c.getFloatBlue());
}
inline float contrast(juce::Colour a, juce::Colour b) noexcept
{
    const float la = luminance(a), lb = luminance(b);
    return (juce::jmax(la, lb) + 0.05f) / (juce::jmin(la, lb) + 0.05f);
}
// The surface most controls sit on (the theme's paper). Set by applyTheme();
// used to resolve translucent backgrounds. Message thread only.
inline juce::Colour& surface() noexcept
{
    static juce::Colour paper { 0xfff4efe6 };
    return paper;
}
// Opaque colour of a (possibly translucent) background over the surface.
inline juce::Colour solidOn(juce::Colour background) noexcept
{
    return surface().overlaidWith(background);
}
// Keep the preferred hue where it is readable; otherwise push it toward
// black or white (whichever the background favours) until the ratio holds.
inline juce::Colour readableOn(juce::Colour background, juce::Colour preferred,
                               float minRatio = 4.5f) noexcept
{
    if (PnordeAccess::now().contrast) minRatio = juce::jmax(minRatio, 7.0f);      // v0.23.1
    const auto bg = solidOn(background);
    const auto fg = bg.overlaidWith(preferred.withAlpha(1.0f));
    if (contrast(bg, fg) >= minRatio) return preferred.withAlpha(1.0f);
    const auto pole = contrast(bg, juce::Colours::black) >= contrast(bg, juce::Colours::white)
                    ? juce::Colours::black : juce::Colours::white;
    // v0.11.0: once the preferred colour fails, go for clearly dark or clearly
    // light text, not for the greyest one that just passes.
    const float goal = juce::jmax(minRatio, juce::jmin(9.0f, contrast(bg, pole) * 0.85f));
    for (float t = 0.15f; t < 1.0f; t += 0.15f)
    {
        const auto c = fg.interpolatedWith(pole, t);
        if (contrast(bg, c) >= goal) return c;
    }
    return pole;
}

// ---- Shapes ---------------------------------------------------------------
// A rectangle with 45-degree cut corners. Defaults cut the top-left and the
// bottom-right, the classic "HUD panel" silhouette.
inline juce::Path chamfer(juce::Rectangle<float> r, float cut,
                          bool topLeft = true, bool topRight = false,
                          bool bottomRight = true, bool bottomLeft = false)
{
    juce::Path p;
    if (r.isEmpty()) return p;
    const float c = juce::jlimit(0.0f, juce::jmin(r.getWidth(), r.getHeight()) * 0.5f, cut);
    const float x0 = r.getX(), y0 = r.getY(), x1 = r.getRight(), y1 = r.getBottom();
    p.startNewSubPath(x0 + (topLeft ? c : 0.0f), y0);
    p.lineTo(x1 - (topRight ? c : 0.0f), y0);
    if (topRight) p.lineTo(x1, y0 + c);
    p.lineTo(x1, y1 - (bottomRight ? c : 0.0f));
    if (bottomRight) p.lineTo(x1 - c, y1);
    p.lineTo(x0 + (bottomLeft ? c : 0.0f), y1);
    if (bottomLeft) p.lineTo(x0, y1 - c);
    p.lineTo(x0, y0 + (topLeft ? c : 0.0f));
    p.closeSubPath();
    return p;
}

// Four L-shaped corner brackets ("target lock"). `length` is each arm.
inline void brackets(juce::Graphics& g, juce::Rectangle<float> r,
                     juce::Colour colour, float length, float thickness = 1.2f)
{
    if (r.isEmpty() || colour.getAlpha() == 0) return;
    const float l = juce::jmin(length, r.getWidth() * 0.45f, r.getHeight() * 0.45f);
    const float t = thickness;
    g.setColour(colour);
    const float x0 = r.getX(), y0 = r.getY(), x1 = r.getRight(), y1 = r.getBottom();
    // top-left
    g.fillRect(x0, y0, l, t);           g.fillRect(x0, y0, t, l);
    // top-right
    g.fillRect(x1 - l, y0, l, t);       g.fillRect(x1 - t, y0, t, l);
    // bottom-left
    g.fillRect(x0, y1 - t, l, t);       g.fillRect(x0, y1 - l, t, l);
    // bottom-right
    g.fillRect(x1 - l, y1 - t, l, t);   g.fillRect(x1 - t, y1 - l, t, l);
}

// Ruler-style tick marks along a horizontal line: a quiet "instrument" detail.
inline void ticks(juce::Graphics& g, float x0, float x1, float y,
                  juce::Colour colour, float spacing = 8.0f, int majorEvery = 4)
{
    if (x1 <= x0 || spacing < 2.0f) return;
    int i = 0;
    for (float x = x0; x <= x1; x += spacing, ++i)
    {
        const bool major = majorEvery > 0 && (i % majorEvery) == 0;
        g.setColour(colour.withMultipliedAlpha(major ? 1.0f : 0.55f));
        g.fillRect(x, y, 1.0f, major ? 4.0f : 2.0f);
    }
}

// Glass panel: soft vertical gradient, 1px top highlight, hairline edge.
inline void glassPanel(juce::Graphics& g, juce::Rectangle<float> r,
                       juce::Colour base, juce::Colour edge, float cut,
                       float baseAlpha = 0.86f)
{
    if (r.isEmpty()) return;
    const auto shape = chamfer(r, cut);
    juce::ColourGradient fill(base.brighter(0.10f).withAlpha(baseAlpha), r.getX(), r.getY(),
                              base.darker(0.12f).withAlpha(baseAlpha), r.getX(), r.getBottom(), false);
    g.setGradientFill(fill);
    g.fillPath(shape);
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.fillRect(r.getX() + cut, r.getY() + 1.0f, r.getWidth() - cut * 2.0f, 1.0f);
    g.setColour(edge);
    g.strokePath(shape, juce::PathStrokeType(hairline));
}

// ---- Cached textures --------------------------------------------------------
// Horizontal scanlines: a 1 x spacing tile, one opaque row.
inline juce::Image scanlineTile(juce::Colour colour, int spacing = 3)
{
    spacing = juce::jlimit(2, 16, spacing);
    juce::Image tile(juce::Image::ARGB, 4, spacing, true);
    juce::Graphics tg(tile);
    tg.setColour(colour);
    tg.fillRect(0, 0, 4, 1);
    return tile;
}

// Dot-matrix / circuit grid: one dot per cell plus a faint crosshair every
// fourth tile is added by drawing the tile at 4x size.
inline juce::Image dotGridTile(juce::Colour colour, int pitch = 14)
{
    pitch = juce::jlimit(6, 64, pitch);
    const int size = pitch * 4;
    juce::Image tile(juce::Image::ARGB, size, size, true);
    juce::Graphics tg(tile);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
        {
            tg.setColour(colour.withMultipliedAlpha(x == 0 && y == 0 ? 1.0f : 0.55f));
            tg.fillRect(x * pitch, y * pitch, 1, 1);
        }
    // A small "+" at the major intersection.
    tg.setColour(colour);
    tg.fillRect(0, 0, 3, 1);
    tg.fillRect(0, 0, 1, 3);
    return tile;
}

inline void fillTiled(juce::Graphics& g, const juce::Image& tile,
                      juce::Rectangle<int> area, float opacity)
{
    if (!tile.isValid() || area.isEmpty() || opacity <= 0.001f) return;
    juce::Graphics::ScopedSaveState s(g);
    g.setTiledImageFill(tile, 0, 0, juce::jlimit(0.0f, 1.0f, opacity));
    g.fillRect(area);
}

// ---- Playhead "laser" --------------------------------------------------------
// A crisp vertical line at the leading edge plus a short fading tail behind it.
inline void laser(juce::Graphics& g, juce::Rectangle<float> cell, float phase,
                  juce::Colour colour, float intensity)
{
    if (cell.isEmpty()) return;
    const float p = juce::jlimit(0.0f, 1.0f, intensity);
    if (p < 0.02f) return;
    const float x = cell.getX() + 1.0f + (cell.getWidth() - 2.0f) * juce::jlimit(0.0f, 1.0f, phase);
    const float tail = juce::jmin(18.0f, x - cell.getX());
    if (tail > 1.0f)
    {
        const PnordePictures::Shared pictures;       // v0.24.0: a remembered picture instead of a new gradient every time
        pictures->drawTail(g, { x - tail, cell.getY() + 1.0f, tail, cell.getHeight() - 2.0f }, colour, 0.34f * p);
    }
    g.setColour(colour.interpolatedWith(juce::Colours::white, 0.55f).withAlpha(0.92f * p));
    g.fillRect(x - 0.75f, cell.getY() - 1.5f, 1.5f, cell.getHeight() + 3.0f);
}
} // namespace PnordeStyle
