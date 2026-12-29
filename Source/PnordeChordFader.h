// ============================================================================
// PnordeChordFader.h - the VOLUME slider in the header of the CHORD lane (v0.20.0)
// ============================================================================
// WHAT IT DOES
//   A small fader: how loud the chords are beside the melody. The main window shows it at the bottom of
//   the CHORD header while the chords play together with the melody (BOTH). What it does to the notes is
//   in PnordeChordVolume.h.
//     drag or click   sets it           Shift + drag    very fine
//     double-click    back to 100 %     right-click     the menu of the CHORD lane
//   It holds on to 100 % for a moment, so that you find it again.
//
// WHO USES IT
//   PluginEditor.cpp: refreshChordFader() shows, places and fills it, onStart / onEnd make one Undo step.
//
// BE CAREFUL
//   drawIllumination() paints it a second time over the darkness of the LIGHTS mode, like the dials.
// ============================================================================
#pragma once
#include <JuceHeader.h>
#include "PnordeChordVolume.h"
#include "PnordeFonts.h"
#include "PnordeStyle.h"
#include <functional>

class PnordeChordFader final : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void()> onStart, onEnd, onContextMenu;
    std::function<void(int)> onChange;

    PnordeChordFader() { setRepaintsOnMouseActivity(true); setMouseCursor(juce::MouseCursor::LeftRightResizeCursor); setTitle("Volume of the chords"); }
    void setPalette(juce::Colour newPaper, juce::Colour newInk, juce::Colour newAccent) { paper = newPaper; ink = newInk; accent = newAccent; repaint(); }
    int getValue() const noexcept { return value; }
    void setValue(int v) { v = juce::jlimit(0, PnordeChordVolume::highest, v); if (v != value) { value = v; repaint(); } }

    void paint(juce::Graphics& g) override { draw(g, getLocalBounds().toFloat(), isMouseOverOrDragging()); }
    void drawIllumination(juce::Graphics& g, float x, float y) const { draw(g, getLocalBounds().toFloat().withPosition(x, y), isMouseOverOrDragging()); }

    // Where the line of the fader is, inside `r`.
    static juce::Rectangle<float> track(juce::Rectangle<float> r) noexcept { return r.withTrimmedLeft(21.0f).withTrimmedRight(37.0f); }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onContextMenu) onContextMenu(); return; }
        dragging = true; from = e.position.x; exact = static_cast<double>(value);
        if (onStart) onStart();
        const auto line = track(getLocalBounds().toFloat());
        const float knob = line.getX() + line.getWidth() * static_cast<float>(value) / static_cast<float>(PnordeChordVolume::highest);
        if (std::abs(e.position.x - knob) > 7.0f && !e.mods.isShiftDown()) { exact = at(e.position.x); change(exact); }      // beside the knob: it jumps there
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!dragging) return;
        const float width = juce::jmax(1.0f, track(getLocalBounds().toFloat()).getWidth());
        exact = juce::jlimit(0.0, static_cast<double>(PnordeChordVolume::highest), exact + (e.position.x - from) / width * PnordeChordVolume::highest * (e.mods.isShiftDown() ? 0.2 : 1.0));
        from = e.position.x;
        change(exact, !e.mods.isShiftDown());
    }
    void mouseUp(const juce::MouseEvent&) override { if (dragging) { dragging = false; if (onEnd) onEnd(); } }
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) return;
        if (onStart) onStart();
        change(PnordeChordVolume::asBefore); exact = PnordeChordVolume::asBefore;
        if (onEnd) onEnd();
    }

private:
    double at(float x) const { const auto line = track(getLocalBounds().toFloat()); return juce::jlimit(0.0, 1.0, static_cast<double>((x - line.getX()) / juce::jmax(1.0f, line.getWidth()))) * PnordeChordVolume::highest; }
    void change(double to, bool holds = true)
    {
        int v = juce::jlimit(0, PnordeChordVolume::highest, juce::roundToInt(to));
        if (holds && std::abs(v - PnordeChordVolume::asBefore) <= 2) v = PnordeChordVolume::asBefore;
        if (v == value) return;
        value = v; repaint();
        if (onChange) onChange(v);
    }
    // The fader itself: also used for the picture while it moves.
    void draw(juce::Graphics& g, juce::Rectangle<float> r, bool lit) const
    {
        const auto back = paper.interpolatedWith(accent, lit ? 0.24f : 0.12f);
        g.setColour(back); g.fillRect(r.reduced(0.75f));
        g.setColour(accent.withAlpha(lit ? 0.95f : 0.55f)); g.drawRect(r.reduced(0.75f), 1.0f);
        const auto words = PnordeStyle::readableOn(back, ink);
        const float mid = r.getCentreY(), unit = juce::jmin(1.0f, r.getHeight() / 18.0f);
        // a loudspeaker: this is about loudness
        juce::Path horn; const float x = r.getX() + 6.0f;

        horn.startNewSubPath(x, mid - 2.0f * unit); horn.lineTo(x + 3.0f, mid - 2.0f * unit); horn.lineTo(x + 6.5f, mid - 5.0f * unit); horn.lineTo(x + 6.5f, mid + 5.0f * unit); horn.lineTo(x + 3.0f, mid + 2.0f * unit); horn.lineTo(x, mid + 2.0f * unit); horn.closeSubPath();
        g.setColour(words.withAlpha(value > 0 ? 0.95f : 0.45f)); g.fillPath(horn);
        if (value > 0) { juce::Path wave; wave.addCentredArc(x + 6.5f, mid, 3.6f * unit, 3.6f * unit, 0.0f, juce::MathConstants<float>::pi * 0.22f, juce::MathConstants<float>::pi * 0.78f, true); g.strokePath(wave, juce::PathStrokeType(1.2f)); }
        const auto line = track(r);
        const auto xOf = [&line](int v) { return line.getX() + line.getWidth() * static_cast<float>(v) / static_cast<float>(PnordeChordVolume::highest); };
        g.setColour(words.withAlpha(0.24f)); g.fillRect(line.getX(), mid - 1.0f, line.getWidth(), 2.0f);
        g.setColour(words.withAlpha(0.62f)); g.fillRect(xOf(PnordeChordVolume::asBefore) - 0.5f, mid - 5.0f * unit, 1.0f, 10.0f * unit);       // 100 % = as written
        g.setColour(accent); g.fillRect(line.getX(), mid - 1.5f, xOf(value) - line.getX(), 3.0f);
        juce::Path knob; const float k = xOf(value), half = juce::jmin(6.0f, r.getHeight() * 0.36f);
        knob.startNewSubPath(k, mid - half); knob.lineTo(k + half * 0.72f, mid); knob.lineTo(k, mid + half); knob.lineTo(k - half * 0.72f, mid); knob.closeSubPath();
        g.setColour(accent); g.fillPath(knob); g.setColour(words.withAlpha(lit ? 1.0f : 0.8f)); g.strokePath(knob, juce::PathStrokeType(1.2f));
        g.setColour(words); g.setFont(PnordeFonts::mono(juce::jmin(11.0f, r.getHeight() * 0.62f), true));
        PnordeText::draw(g, value == 0 ? juce::String("OFF") : juce::String(value) + "%", juce::Rectangle<float>(r.getRight() - 35.0f, r.getY(), 31.0f, r.getHeight()), juce::Justification::centredRight);
    }
    juce::Colour paper { 0xfffff9f0 }, ink { 0xff20283a }, accent { 0xff18a3a8 };
    int value = PnordeChordVolume::asBefore;
    double exact = 100.0;
    float from = 0.0f;
    bool dragging = false;
};
