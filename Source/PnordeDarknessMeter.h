// ============================================================================
// PnordeDarknessMeter.h - the DARKNESS control in the bottom row (v0.7.8)
// ============================================================================
// WHAT IT DOES
//   A moon, a bar with 12 lights and a number. Click or drag: how dark. Wheel: a little. Double-click: off.
// WHO USES IT
//   The bottom row, in PluginEditor.cpp.
// HOW TO CHANGE IT
//   How many lights, and how wide: the numbers at the top of the class.
// BE CAREFUL
//   It only shows and reports (onChange). The value itself lives in PluginProcessor.
// ============================================================================
#pragma once
#include <JuceHeader.h>
#include "PnordeFonts.h"
#include "PnordeStyle.h"
#include <functional>

class PnordeDarknessMeter final : public juce::Component, public juce::TooltipClient
{
public:
    std::function<void(int)> onChange;

    void setRange(int maximumPercent) noexcept { maximum = juce::jmax(1, maximumPercent); }
    void setValue(int percent)
    {
        percent = juce::jlimit(0, maximum, percent);
        if (percent != value) { value = percent; repaint(); }
    }
    int getValue() const noexcept { return value; }
    void setPalette(juce::Colour paperColour, juce::Colour inkColour, juce::Colour accentColour)
    { paper = paperColour; ink = inkColour; accent = accentColour; repaint(); }
    void setTooltipsEnabled(bool on) noexcept { tooltips = on; }

    juce::String getTooltip() override
    {
        if (!tooltips) return {};
        return isEnabled()
            ? "Dark mode: drag or scroll to dim the sequencer (" + juce::String(value)
              + "%). Double-click for 0%. Also Ctrl/Cmd + mouse wheel anywhere."
            : "Dark mode needs Experimental lights (Settings > Experimental).";
    }

    void paint(juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        const bool dark = paper.getPerceivedBrightness() < 0.5f;
        const float alpha = isEnabled() ? 1.0f : 0.40f;
        g.setColour(dark ? paper.brighter(0.10f) : paper.darker(0.05f));
        g.fillPath(PnordeStyle::chamfer(r, PnordeStyle::controlCut));
        g.setColour(accent.withAlpha((hover ? 0.85f : 0.45f) * alpha));
        g.strokePath(PnordeStyle::chamfer(r, PnordeStyle::controlCut), juce::PathStrokeType(1.0f));

        // Moon glyph: a disc with an offset bite, drawn as a path (no font glyph).
        const float d = juce::jmin(r.getHeight() - 10.0f, 13.0f);
        const auto moon = juce::Rectangle<float>(r.getX() + 9.0f, r.getCentreY() - d * 0.5f, d, d);
        const auto face = (dark ? paper.brighter(0.10f) : paper.darker(0.05f));
        g.setColour(ink.withAlpha(0.85f * alpha));
        g.fillEllipse(moon);
        g.setColour(face);
        g.fillEllipse(moon.translated(d * 0.38f, -d * 0.22f));

        // LED segments.
        const auto bar = segmentArea();
        const float segW = (bar.getWidth() - (segments - 1) * 2.0f) / segments;
        const int lit = juce::roundToInt(segments * value / float(maximum));
        for (int i = 0; i < segments; ++i)
        {
            const auto seg = juce::Rectangle<float>(bar.getX() + i * (segW + 2.0f), bar.getY(),
                                                    segW, bar.getHeight());
            // Segments darken left->right: the meter reads as "more dark".
            const auto on = accent.interpolatedWith(ink.withAlpha(1.0f).darker(0.6f),
                                                    0.55f * i / float(segments - 1));
            g.setColour(i < lit ? on.withAlpha(alpha)
                                : ink.withAlpha((dark ? 0.16f : 0.12f) * alpha));
            g.fillRect(seg);
        }
        g.setColour(ink.withAlpha(0.9f * alpha));
        g.setFont(PnordeFonts::mono(juce::jmin(12.0f, r.getHeight() * 0.48f), true));
        PnordeText::draw(g, juce::String(value) + "%", r.withLeft(bar.getRight() + 4.0f).withTrimmedRight(6.0f),
                   juce::Justification::centredRight, false);
    }

    void mouseEnter(const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseDown(const juce::MouseEvent& e) override { setFromX(e.position.x); }
    void mouseDrag(const juce::MouseEvent& e) override { setFromX(e.position.x); }
    void mouseDoubleClick(const juce::MouseEvent&) override { commit(0); }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        const float delta = wheel.deltaY != 0.0f ? wheel.deltaY : -wheel.deltaX;
        if (delta != 0.0f) commit(value + (delta > 0.0f ? 3 : -3));
    }

private:
    juce::Rectangle<float> segmentArea() const
    {
        const auto r = getLocalBounds().toFloat();
        return {r.getX() + 30.0f, r.getCentreY() - 5.0f, juce::jmax(20.0f, r.getWidth() - 30.0f - 44.0f), 10.0f};
    }
    void setFromX(float x)
    {
        const auto bar = segmentArea();
        const float t = juce::jlimit(0.0f, 1.0f, (x - bar.getX()) / bar.getWidth());
        commit(juce::roundToInt(t * maximum));
    }
    void commit(int percent)
    {
        if (!isEnabled()) return;
        percent = juce::jlimit(0, maximum, percent);
        if (percent == value) return;
        value = percent;
        repaint();
        if (onChange) onChange(value);
    }

    static constexpr int segments = 12;
    int value = 0, maximum = 75;
    bool hover = false, tooltips = true;
    juce::Colour paper { 0xff10141c }, ink { 0xffe8eef6 }, accent { 0xff00e5ff };
};
