// ============================================================================
// PnordeLights.h - the glow
// ============================================================================
// WHAT IT DOES
//   Draws the light of a playing step, a pressed cell, a halo. The strength comes from the
//   musical clock, so lights flash in time.
// WHO USES IT
//   PluginEditor.cpp while painting lanes.
// HOW TO CHANGE IT
//   pulse() sets how fast a light fades; draw() and cellHalo() set how it looks.
// BE CAREFUL
//   one light costs little, 500 cost a lot: only draw lights that are actually lit.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once
#include "PnordeFonts.h"
#include <JuceHeader.h>
#include "PnordeStyle.h"
#include "PnordePictures.h"
#include <cmath>

// Message-thread-only, allocation-free drawing helpers. No timer or transport
// state is owned here: all pulse phases come from the processor's musical clock.
// Keeping one renderer for accents, outlines and indicators avoids duplicate
// glow paths and makes their intensity consistent across colour themes.
struct PnordeLights final
{
    static float pulse(double elapsedMs, double stepMs) noexcept
    {
        // Analogue LED: immediate attack, fast exponential release. Slower lanes
        // get slightly longer pulses, but even a very slow division will not
        // leave a light glaring for multiple seconds.
        const double window = juce::jlimit(70.0, 330.0, stepMs * 0.24);
        return static_cast<float>(std::exp(-4.6 * juce::jmax(0.0, elapsedMs) / window));
    }

    static float shimmer(double phase, int row, double cycles = 1.0) noexcept
    {
        // Decorative secondary glow, staggered by lane. It never changes
        // the actual MIDI clock or the main beat-boundary attack.
        const double stagger = std::fmod(0.173 * row + 0.17, 1.0);
        return 0.5f + 0.5f * static_cast<float>(std::sin(
            juce::MathConstants<double>::twoPi * (phase * cycles + stagger)));
    }

    static void draw(juce::Graphics& g, juce::Rectangle<float> shape,
                     juce::Colour colour, float pulseStrength, float darkness,
                     float glowScale = 1.0f, float corner = 4.0f)
    {
        if (shape.isEmpty()) return;
        const float p = juce::jlimit(0.0f, 1.0f, pulseStrength);
        const float dark = juce::jlimit(0.0f, 0.75f, darkness);
        // The darker the UI, the greater the apparent luminous intensity;
        // the glow remains theme-coloured, but the LED core flashes to white.
        const float bloom = p * (0.58f + dark * 0.50f) * glowScale;
        if (bloom > 0.006f)
        {
            g.setColour(colour.withAlpha(juce::jlimit(0.0f, 0.28f,
                bloom * (0.10f + dark * 0.16f))));
            g.fillRoundedRectangle(shape.expanded(6.0f * glowScale), corner + 6.0f);
            g.setColour(colour.withAlpha(juce::jlimit(0.0f, 0.50f,
                bloom * (0.21f + dark * 0.20f))));
            g.fillRoundedRectangle(shape.expanded(2.5f * glowScale), corner + 2.5f);
        }
        g.setColour(colour.interpolatedWith(juce::Colours::white,
            juce::jlimit(0.0f, 1.0f, p * (0.86f + dark * 0.18f))));
        g.fillRoundedRectangle(shape, corner);
    }

    // Single radial gradient gives a wide, smooth falloff for the current
    // musical step or recent edit. Only draw for active pulses, not every cell.
    static PnordePictures::Glow haloOf(juce::Rectangle<float> rect,
                                       juce::Colour colour, float pulseStrength,
                                       float darkness, float strength)
    {
        if (rect.isEmpty()) return {};
        const float p = juce::jlimit(0.0f, 1.0f, pulseStrength);
        const float gain = juce::jlimit(0.0f, 1.0f, strength);
        if (p < 0.025f || gain < 0.01f) return {};
        // v0.24.0: a remembered picture instead of a new gradient every time (PnordePictures.h). Its whiteness has 12 steps.
        const auto lit = colour.withMultipliedSaturation(1.30f)
                               .interpolatedWith(juce::Colours::white, std::round(p * 12.0f) / 12.0f * 0.30f);
        const float radius = juce::jmax(10.0f, rect.getWidth() * (0.95f + 0.46f * gain));
        const float middle = juce::jlimit(0.0f, 0.80f, 0.48f + darkness * 0.32f);
        return { rect.getCentre(), radius, lit, p * gain * middle, 0.20f / middle, 0.33f };
    }
    static void cellHalo(juce::Graphics& g, juce::Rectangle<float> rect,
                         juce::Colour colour, float pulseStrength,
                         float darkness, float strength)
    {
        const auto glow = haloOf(rect, colour, pulseStrength, darkness, strength);
        if (glow.strength <= 0.0f) return;
        const PnordePictures::Shared pictures;
        pictures->drawLight(g, glow);
    }

    // Low-cost emissive cell pass. Invoked AFTER the global dimmer, so both
    // filled parameter bars and unfilled circuit traces remain luminous.
    // Only the active beat uses the expensive halo renderer above.
    static void cellBackdrop(juce::Graphics& g, juce::Rectangle<float> rect,
                             juce::Colour colour, float darkness,
                             float travellingGlow, bool enabled)
    {
        if (rect.isEmpty()) return;
        const float dark = juce::jlimit(0.0f, 0.75f, darkness);
        const float motion = juce::jlimit(0.0f, 1.0f, travellingGlow);
        // A clearly visible constant backlight, strengthened as each lane
        // playhead passes. Avoid whole-window bloom and extra framebuffers.
        const float alpha = juce::jlimit(0.0f, 0.66f,
            0.16f + dark * 0.07f + motion * (0.31f + dark * 0.10f));
        g.setColour(colour.withAlpha(alpha));
        g.fillRoundedRectangle(rect.reduced(0.8f), PnordeStyle::cellRadius);
        if (motion > 0.025f || enabled)
        {
            const float edge = juce::jlimit(0.0f, 0.86f,
                0.17f + (enabled ? 0.12f : 0.0f) +
                motion * (0.41f + dark * 0.12f));
            g.setColour(colour.interpolatedWith(juce::Colours::white,
                motion * 0.30f).withAlpha(edge));
            g.drawRoundedRectangle(rect.reduced(0.8f), PnordeStyle::cellRadius, 1.0f);
        }
    }

    // The colour of a value bar above the dimmer. The hits of a RATCHET cell use it, too (v0.24.1).
    static juce::Colour fillLight(juce::Colour colour, float darkness, float travellingGlow, float beatPulse) noexcept
    {
        const float dark = juce::jlimit(0.0f, 0.75f, darkness);
        const float motion = juce::jlimit(0.0f, 1.0f, travellingGlow);
        const float pulse = juce::jlimit(0.0f, 1.0f, beatPulse);
        const float alpha = juce::jlimit(0.0f, 1.0f,
            0.28f + dark * 0.72f + motion * 0.22f + pulse * 0.12f);
        // Dark mode: lift the luminosity of ACTIVE cells, but preserve vivid
        // theme hue instead of washing the bar out towards white.
        auto lit = colour.withMultipliedSaturation(1.0f + dark * 0.35f)
                         .brighter(dark * (0.28f + motion * 0.14f));
        // v0.24.1: a deep blue or purple is dull above the dimmer. In dark mode every bar gets at least this much light.
        const float light = (0.299f * lit.getFloatRed() + 0.587f * lit.getFloatGreen() + 0.114f * lit.getFloatBlue()), least = 0.54f * dark / 0.75f;
        if (light < least) lit = lit.interpolatedWith(juce::Colours::white, (least - light) / (1.0f - light));
        lit = lit.interpolatedWith(juce::Colours::white,
            juce::jlimit(0.0f, 0.70f, pulse * 0.42f + motion * 0.06f));
        return lit.withAlpha(alpha);
    }
    static void cellFill(juce::Graphics& g, juce::Rectangle<float> bar,
                         juce::Colour colour, float darkness,
                         float travellingGlow, float beatPulse)
    {
        if (bar.isEmpty() || bar.getWidth() < 0.1f || bar.getHeight() < 0.1f) return;
        g.setColour(fillLight(colour, darkness, travellingGlow, beatPulse));
        g.fillRoundedRectangle(bar, juce::jmin(3.0f, bar.getHeight() * 0.5f));
    }

    // Lightweight, allocation-free halo for labels. Heavy bloom is reserved
    // for the main title and the LДNTERNS signature; cell labels use only
    // two draw passes so the UI can animate at full speed.
    static void text(juce::Graphics& g, const juce::String& value,
                     juce::Rectangle<int> bounds, juce::Font font,
                     juce::Colour colour, float intensity, float darkness,
                     juce::Justification alignment = juce::Justification::centredLeft,
                     int spread = 1)
    {
        if (value.isEmpty() || bounds.isEmpty()) return;
        const float p = juce::jlimit(0.0f, 1.0f, intensity);
        const float d = juce::jlimit(0.0f, 0.75f, darkness);
        g.setFont(font);
        // Outer halo is cheap and subtle for ordinary labels. The signature
        // deliberately gets wider, more saturated falloff with 3 shells.
        if (spread > 0 && p > 0.025f)
        {
            const int shells = juce::jlimit(1, 3, spread);
            for (int shell = shells; shell >= 1; --shell)
            {
                const int radius = spread >= 3 ? shell * 2 : shell;
                const float alpha = (0.032f + d * 0.055f) * p / shell;
                g.setColour(colour.withAlpha(alpha));
                PnordeText::draw(g, value, bounds.translated(-radius, 0), alignment);
                PnordeText::draw(g, value, bounds.translated(radius, 0), alignment);
                PnordeText::draw(g, value, bounds.translated(0, -radius), alignment);
                PnordeText::draw(g, value, bounds.translated(0, radius), alignment);
            }
        }
        // Emissive core goes on top of DARKNESS. Theme colour is retained,
        // with a slight whitening when the clock pulse reaches full intensity.
        const auto core = colour.interpolatedWith(juce::Colours::white,
            juce::jlimit(0.0f, 0.73f, 0.18f + p * (0.26f + d * 0.42f)));
        g.setColour(core.withAlpha(juce::jlimit(0.0f, 1.0f,
            0.68f + p * 0.25f + d * 0.08f)));
        PnordeText::draw(g, value, bounds, alignment);
    }

    // Saturated, extra-wide one-off sign glow: intended for the footer credit.
    // Drawn above the dimmer; no blur textures or heap allocation each frame.
    static void signature(juce::Graphics& g, const juce::String& name,
                          juce::Rectangle<int> bounds, juce::Font type,
                          juce::Colour glowColour, float pulse, float darkness)
    {
        if (bounds.isEmpty()) return;
        const float p = juce::jlimit(0.0f, 1.0f, pulse);
        const float d = juce::jlimit(0.0f, 0.75f, darkness);
        g.setFont(type);
        for (int radius : { 10, 6, 3 })
        {
            const float falloff = radius == 10 ? 0.035f : radius == 6 ? 0.060f : 0.095f;
            g.setColour(glowColour.withAlpha(
                juce::jlimit(0.0f, 0.22f, falloff * (0.53f + p + d * 0.60f))));
            for (int dx : { -1, 0, 1 })
                for (int dy : { -1, 0, 1 })
                    if (dx != 0 || dy != 0)
                        PnordeText::draw(g, name, bounds.translated(dx * radius, dy * radius),
                                   juce::Justification::centredRight);
        }
        // Coloured centre preserves strong saturation at maximum darkness.
        g.setColour(glowColour.interpolatedWith(juce::Colours::white,
            0.15f + p * 0.29f).withAlpha(0.94f));
        PnordeText::draw(g, name, bounds, juce::Justification::centredRight);
    }

    static float offsetPulse(float phase, float phaseOffset, double stepMs) noexcept
    {
        if (!std::isfinite(phase) || !std::isfinite(stepMs) || stepMs <= 0.0)
            return 0.0f;
        const float shifted = phase + phaseOffset;
        const float wrapped = shifted - std::floor(shifted);
        return pulse(wrapped * stepMs, stepMs);
    }

    static float softPulse(float phase, float offset) noexcept
    {
        const float x = phase + offset;
        return 0.5f + 0.5f * std::sin(
            juce::MathConstants<float>::twoPi * x);
    }

    // A line of light around a cell.
    static void outline(juce::Graphics& g, juce::Rectangle<float> rect,
                        juce::Colour colour, float intensity, float darkness,
                        float radius = PnordeStyle::cellRadius + 1.0f)
    {
        const float p = juce::jlimit(0.0f, 1.0f, intensity);
        if (p < 0.01f || rect.isEmpty()) return;
        if (p > 0.14f)
        {
            g.setColour(colour.withAlpha(juce::jlimit(0.0f, 0.45f,
                p * (0.11f + darkness * 0.20f))));
            g.drawRoundedRectangle(rect.expanded(2.5f), radius + 2.0f, 3.0f);
        }
        g.setColour(colour.interpolatedWith(juce::Colours::white,
            juce::jlimit(0.0f, 1.0f, p * (0.68f + darkness * 0.24f)))
            .withAlpha(juce::jlimit(0.0f, 1.0f, 0.38f + p * 0.62f)));
        g.drawRoundedRectangle(rect, radius, 1.3f + p * 1.5f);
    }
};
