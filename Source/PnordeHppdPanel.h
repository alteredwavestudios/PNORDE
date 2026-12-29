// ============================================================================
// PnordeHppdPanel.h — HPPD controls (v0.8.1)
// ============================================================================
// WHAT IT DOES
// In plain English: this is the pop-up window you open from the HPPD button
// in the footer. It only *edits settings*; the drawing itself happens in
// PnordeVibes.h and the rules/numbers live in PnordeHppdModel.h.
//
//   PnordeHppdButton : the footer button. The small light shows on/off;
//                      clicking the body opens this panel.
//   PnordeHppdPanel  : the movable pop-up. Top to bottom:
//       * nine shape buttons (two rows) - pick what you see;
//       * intensity / bleed / frame rate sliders;
//       * LOOK and MOTION tabs, plus the variation strip (dice, back/next,
//         and CYCLE, which steps through the 20 variations with the music);
//       LOOK   - 30 knobs in four rows (shape + motion, camera + music,
//                feedback + light, lines + colour) and three tick boxes:
//                theme colours, lane lights, and "melody changes shape"
//                (off by default, so each shape stays put until you choose);
//       MOTION - four LFOs (wave buttons, synced or free rate), eight patch
//                slots that wire a lane/LFO/clock to any knob, two XY pads.
// Everything here runs on the message (UI) thread, never the audio thread.
//
// WHO USES IT
//   PluginEditor.cpp, and only when HPPD is unlocked on this computer (PnordeSecrets.h).
// HOW TO CHANGE IT
//   A new knob: its number and range in PnordeHppdModel.h, its place on the page here, what it does in PnordeVibes.h.
// BE CAREFUL
//   The settings are saved as one text in the song (PnordeHppdModel.h): never reorder them.
// ============================================================================
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PnordeFonts.h"
#include "PnordeHppdModel.h"
#include "PnordeStyle.h"
#include "PnordeVibes.h"
#include <array>
#include <functional>

struct PnordeHppdTheme
{
    juce::Colour paper, ink, accent, accent2, warm;
    std::array<juce::Colour, PnordeHppd::laneSources> lanes {};
    std::array<juce::String, PnordeHppd::laneSources> laneNames {};
    juce::Colour sourceColour(int source) const
    {
        if (source >= 0 && source < PnordeHppd::laneSources) return lanes[static_cast<size_t>(source)];
        if (source == PnordeHppd::sourceBeat) return accent;
        if (source == PnordeHppd::sourceBar) return accent2;
        if (source == PnordeHppd::sourceRandom) return warm;
        if (source >= PnordeHppd::sourceLfo && source < PnordeHppd::sourceNote)
            return accent.interpolatedWith(accent2, static_cast<float>(source - PnordeHppd::sourceLfo) / 3.0f);
        if (source == PnordeHppd::sourceNote) return warm.interpolatedWith(accent2, 0.4f);
        return ink.withAlpha(0.5f);
    }
    juce::String sourceName(int source) const
    {
        if (source < 0) return "-";
        if (source < PnordeHppd::laneSources) return laneNames[static_cast<size_t>(source)];
        if (source == PnordeHppd::sourceBeat) return "BEAT";
        if (source == PnordeHppd::sourceBar) return "BAR";
        if (source == PnordeHppd::sourceRandom) return "RANDOM";
        if (source >= PnordeHppd::sourceLfo && source < PnordeHppd::sourceNote)
            return "LFO " + juce::String(source - PnordeHppd::sourceLfo + 1);
        return "NOTE FEEL";
    }
};

// ---------------------------------------------------------------------------
// Footer button
// ---------------------------------------------------------------------------
class PnordeHppdButton final : public juce::Button
{
public:
    std::function<void()> onToggle, onOpen;
    // A real juce::Button, so keyboard, screen readers and accessibility
    // "press" all open the panel; a mouse click on the light toggles HPPD.
    PnordeHppdButton() : juce::Button("HPPD") { setTooltip("HPPD visuals. Click the light to switch on/off; click the name for shapes, effects, camera and lane patching."); }
    void setState(bool on, const juce::String& modeText, float pulseLevel)
    {
        if (on == enabled && modeText == mode && std::abs(pulseLevel - pulse) < 0.02f) return;
        enabled = on; mode = modeText; pulse = pulseLevel; repaint();
    }
    void setPalette(juce::Colour face, juce::Colour ink, juce::Colour accent, juce::Colour accent2)
    { faceColour = face; inkColour = ink; accentColour = accent; accent2Colour = accent2; repaint(); }
    // v0.24.0: found for the first time, it comes on like a neon sign: dark, a few tries, then it burns. 1 = it burns.
    void setNeon(float t) { neon = t; repaint(); }
    static float neonLight(float t) noexcept
    {
        struct Try { float from, to, light; };
        for (const auto& s : { Try { 0.08f, 0.12f, 0.8f }, Try { 0.20f, 0.23f, 0.5f }, Try { 0.27f, 0.36f, 1.0f }, Try { 0.42f, 0.44f, 0.6f } }) if (t >= s.from && t < s.to) return s.light;
        return t < 0.52f ? 0.10f : juce::jmin(1.0f, 0.70f + (t - 0.52f) * 0.9f);
    }
    void paintButton(juce::Graphics& g, bool hover, bool) override
    {
        const auto b = getLocalBounds().toFloat().reduced(0.5f);
        const float light = neon >= 1.0f ? 1.0f : neonLight(neon);
        if (neon < 1.0f)
        {
            g.setColour(faceColour.darker(0.5f)); g.fillPath(PnordeStyle::chamfer(b, juce::jmin(PnordeStyle::controlCut, b.getHeight() * 0.3f)));
            g.beginTransparencyLayer(light);
        }
        struct Done { juce::Graphics& g; bool open; ~Done() { if (open) g.endTransparencyLayer(); } } done { g, neon < 1.0f };
        const auto shape = PnordeStyle::chamfer(b, juce::jmin(PnordeStyle::controlCut, b.getHeight() * 0.3f));
        g.setColour(enabled ? faceColour.interpolatedWith(accentColour, 0.16f + 0.10f * pulse) : faceColour);
        g.fillPath(shape);
        g.setColour((enabled ? accentColour : inkColour.withAlpha(0.45f)).withMultipliedAlpha(hover ? 1.0f : 0.8f));
        g.strokePath(shape, juce::PathStrokeType(hover ? 1.4f : 1.0f));
        const float d = juce::jmin(10.0f, b.getHeight() * 0.38f);
        const auto led = juce::Rectangle<float>(b.getX() + 9.0f, b.getCentreY() - d * 0.5f, d, d);
        if (enabled)
        {
            g.setColour(accentColour.withAlpha(0.25f + 0.35f * pulse));
            g.fillEllipse(led.expanded(3.0f + 2.0f * pulse));
            juce::ColourGradient grad(accentColour, led.getX(), led.getY(), accent2Colour, led.getRight(), led.getBottom(), false);
            g.setGradientFill(grad);
            g.fillEllipse(led);
        }
        else
        {
            g.setColour(inkColour.withAlpha(0.35f));
            g.drawEllipse(led, 1.2f);
        }
        const auto ink = PnordeStyle::readableOn(faceColour, inkColour);
        auto label = b.withTrimmedLeft(led.getRight() - b.getX() + 7.0f).withTrimmedRight(16.0f);
        g.setColour(ink);
        g.setFont(PnordeFonts::ui(juce::jlimit(10.0f, 13.0f, b.getHeight() * 0.44f), true));
        PnordeText::fitted(g, enabled ? "HPPD  " + mode : "HPPD  OFF", label.toNearestInt(),
                         juce::Justification::centredLeft, 1, 0.8f);
        juce::Path caret;
        const float cx = b.getRight() - 10.0f, cy = b.getCentreY();
        caret.addTriangle(cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
        g.setColour(ink.withAlpha(0.7f));
        g.fillPath(caret);
    }
    void mouseDown(const juce::MouseEvent& e) override { pressedOnLight = e.x < 26; juce::Button::mouseDown(e); }
    void clicked() override
    {
        const bool light = pressedOnLight;
        pressedOnLight = false;
        if (light) { if (onToggle) onToggle(); }
        else if (onOpen) onOpen();
    }
private:
    bool pressedOnLight = false;
    bool enabled = false;
    float pulse = 0.0f, neon = 1.0f;
    juce::String mode;
    juce::Colour faceColour { 0xfff6efe6 }, inkColour { 0xff222222 },
                 accentColour { 0xff65d5ce }, accent2Colour { 0xffff6b86 };
};

// ---------------------------------------------------------------------------
// Small square icon button (starter patch, dice, previous, next)
// ---------------------------------------------------------------------------
class PnordeHppdIconButton final : public juce::Button
{
public:
    enum class Icon { reset, dice, previous, next };
    PnordeHppdIconButton(Icon i, const juce::String& name) : juce::Button(name), icon(i) {}
    juce::Colour paper { 0xfff6efe6 }, ink { 0xff222222 }, accent { 0xff65d5ce };
    void paintButton(juce::Graphics& g, bool hover, bool down) override
    {
        const auto b = getLocalBounds().toFloat().reduced(0.5f);
        const auto shape = PnordeStyle::chamfer(b, juce::jmin(5.0f, b.getHeight() * 0.25f));
        g.setColour(down ? accent : hover ? paper.interpolatedWith(accent, 0.25f) : paper);
        g.fillPath(shape);
        g.setColour(ink.withAlpha(hover ? 0.75f : 0.4f));
        g.strokePath(shape, juce::PathStrokeType(1.0f));
        const auto glyphInk = PnordeStyle::readableOn(down ? accent : paper, ink);
        g.setColour(glyphInk);
        const auto r = b.reduced(b.getHeight() * 0.26f);
        juce::Path p;
        if (icon == Icon::reset)
        {
            p.addCentredArc(r.getCentreX(), r.getCentreY(), r.getWidth() * 0.5f, r.getHeight() * 0.5f,
                            0.0f, juce::MathConstants<float>::pi * 0.35f, juce::MathConstants<float>::pi * 1.95f, true);
            g.strokePath(p, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            juce::Path head;
            const float hx = r.getCentreX(), hy = r.getY();
            head.addTriangle(hx - 1.0f, hy - 3.2f, hx + 3.6f, hy, hx - 1.0f, hy + 3.2f);
            g.fillPath(head);
        }
        else if (icon == Icon::dice)
        {
            g.drawRoundedRectangle(r, 2.5f, 1.4f);
            const float d = r.getWidth() * 0.18f;
            for (auto pt : { juce::Point<float>(0.27f, 0.27f), juce::Point<float>(0.73f, 0.27f), juce::Point<float>(0.5f, 0.5f),
                             juce::Point<float>(0.27f, 0.73f), juce::Point<float>(0.73f, 0.73f) })
                g.fillEllipse(r.getX() + r.getWidth() * pt.x - d * 0.5f, r.getY() + r.getHeight() * pt.y - d * 0.5f, d, d);
        }
        else
        {
            const float s = icon == Icon::next ? 1.0f : -1.0f;
            const float cx = r.getCentreX(), cy = r.getCentreY(), k = r.getHeight() * 0.38f;
            p.addTriangle(cx - s * k * 0.7f, cy - k, cx + s * k * 0.8f, cy, cx - s * k * 0.7f, cy + k);
            g.fillPath(p);
        }
    }
private:
    Icon icon;
};

// ---------------------------------------------------------------------------
// LFO wave button: a small square with the waveform drawn inside.
// ---------------------------------------------------------------------------
class PnordeHppdWaveButton final : public juce::Button
{
public:
    int wave = 0;
    bool selected = false;
    juce::Colour paper { 0xfff6efe6 }, ink { 0xff222222 }, accent { 0xff65d5ce };
    PnordeHppdWaveButton() : juce::Button("wave") {}
    void paintButton(juce::Graphics& g, bool hover, bool) override
    {
        const auto b = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(selected ? accent : hover ? paper.interpolatedWith(accent, 0.2f) : paper);
        g.fillRect(b);
        g.setColour(ink.withAlpha(selected ? 0.8f : 0.35f));
        g.drawRect(b, 1.0f);
        const auto r = b.reduced(3.0f, 4.0f);
        const double cycles = wave == PnordeHppd::sampleHold ? 4.0 : wave == PnordeHppd::noise ? 3.0 : 1.0;
        juce::Path p;
        constexpr int n = 28;
        for (int i = 0; i <= n; ++i)
        {
            const float x = static_cast<float>(i) / n;
            const float v = PnordeHppd::lfoValue(wave, x * cycles - (wave == PnordeHppd::square ? 0.0001 : 0.0));
            const juce::Point<float> pt(r.getX() + x * r.getWidth(), r.getBottom() - v * r.getHeight());
            if (i == 0) p.startNewSubPath(pt); else p.lineTo(pt);
        }
        g.setColour(PnordeStyle::readableOn(selected ? accent : paper, ink));
        g.strokePath(p, juce::PathStrokeType(1.3f));
    }
};

// ---------------------------------------------------------------------------
// Knob: drag vertically, wheel, double-click to reset. Shows the live ring.
// ---------------------------------------------------------------------------
class PnordeHppdKnob final : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void(float)> onChange;
    std::function<juce::String(float)> format;
    juce::String name;
    float value = 0.5f, defaultValue = 0.5f, live = -1.0f;
    bool hue = false;
    juce::Colour ink { 0xff222222 }, accent { 0xff65d5ce }, liveColour { 0xffff6b86 };

    void setValue(float v) { v = juce::jlimit(0.0f, 1.0f, v); if (v != value) { value = v; repaint(); } }
    void setLive(float v, juce::Colour c)
    {
        if (std::abs(v - live) < 0.004f && c == liveColour) return;
        live = v; liveColour = c; repaint();
    }
    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const auto label = b.removeFromBottom(14.0f);
        const float size = juce::jmin(b.getWidth(), b.getHeight()) - 4.0f;
        const auto dial = juce::Rectangle<float>(size, size).withCentre(b.getCentre());
        const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
        const float cx = dial.getCentreX(), cy = dial.getCentreY(), r = size * 0.5f - 3.0f;
        auto arc = [&](float from, float to, float radius)
        { juce::Path p; p.addCentredArc(cx, cy, radius, radius, 0.0f, from, to, true); return p; };
        if (hue)
        {
            for (int i = 0; i < 24; ++i)
            {
                const float f0 = static_cast<float>(i) / 24.0f, f1 = static_cast<float>(i + 1) / 24.0f;
                g.setColour(juce::Colour::fromHSV(f0, 0.8f, 1.0f, 0.9f));
                g.strokePath(arc(a0 + (a1 - a0) * f0, a0 + (a1 - a0) * f1, r), juce::PathStrokeType(3.0f));
            }
        }
        else
        {
            g.setColour(ink.withAlpha(0.16f));
            g.strokePath(arc(a0, a1, r), juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(accent);
            g.strokePath(arc(a0, a0 + (a1 - a0) * value, r),
                         juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        if (live >= 0.0f && std::abs(live - value) > 0.004f)
        {
            g.setColour(liveColour);
            const float lo = juce::jmin(value, live), hi = juce::jmax(value, live);
            g.strokePath(arc(a0 + (a1 - a0) * lo, a0 + (a1 - a0) * hi, r - 5.0f),
                         juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        const float ang = a0 + (a1 - a0) * value;
        g.setColour(hue ? juce::Colour::fromHSV(value, 0.85f, 1.0f, 1.0f) : ink);
        g.drawLine(cx + std::sin(ang) * (r * 0.35f), cy - std::cos(ang) * (r * 0.35f),
                   cx + std::sin(ang) * (r - 1.0f), cy - std::cos(ang) * (r - 1.0f), 2.0f);
        g.setColour(ink);
        g.setFont(PnordeFonts::mono(9.5f, true));
        PnordeText::fitted(g, format ? format(value) : juce::String(juce::roundToInt(value * 100.0f)),
                         dial.reduced(r * 0.32f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        g.setColour(ink.withAlpha(0.82f));
        g.setFont(PnordeFonts::ui(9.5f, true));
        PnordeText::fitted(g, name, label.toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }
    void mouseDown(const juce::MouseEvent&) override { dragStart = value; }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        const float k = e.mods.isShiftDown() ? 0.0012f : 0.006f;
        apply(dragStart - static_cast<float>(e.getDistanceFromDragStartY()) * k
                        + static_cast<float>(e.getDistanceFromDragStartX()) * k * 0.5f);
    }
    void mouseDoubleClick(const juce::MouseEvent&) override { apply(defaultValue); }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    { apply(value + w.deltaY * 0.08f); }
private:
    void apply(float v)
    {
        v = hue ? v - std::floor(v) : juce::jlimit(0.0f, 1.0f, v);
        if (v == value) return;
        value = v; repaint();
        if (onChange) onChange(v);
    }
    float dragStart = 0.0f;
};

// ---------------------------------------------------------------------------
// XY scope: plots the patched position with a fading trail.
// ---------------------------------------------------------------------------
class PnordeHppdScope final : public juce::Component
{
public:
    std::array<juce::Point<float>, 48> trail {};
    int head = 0;
    juce::Point<float> position;
    juce::Colour ink { 0xff222222 }, xColour { 0xff65d5ce }, yColour { 0xffff6b86 };
    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(ink.withAlpha(0.06f));
        g.fillRect(b);
        g.setColour(ink.withAlpha(0.22f));
        g.drawRect(b, 1.0f);
        g.drawHorizontalLine(juce::roundToInt(b.getCentreY()), b.getX(), b.getRight());
        g.drawVerticalLine(juce::roundToInt(b.getCentreX()), b.getY(), b.getBottom());
        auto map = [&](juce::Point<float> p)
        { return juce::Point<float>(b.getCentreX() + p.x * b.getWidth() * 0.48f,
                                    b.getCentreY() + p.y * b.getHeight() * 0.48f); };
        for (int i = 1; i < 48; ++i)
        {
            const int a = (head + i - 1) % 48, c = (head + i) % 48;
            const float f = static_cast<float>(i) / 48.0f;
            g.setColour(xColour.interpolatedWith(yColour, f).withAlpha(f * 0.9f));
            g.drawLine(juce::Line<float>(map(trail[static_cast<size_t>(a)]), map(trail[static_cast<size_t>(c)])), 1.0f + f * 1.6f);
        }
        const auto p = map(position);
        g.setColour(yColour.withAlpha(0.3f));
        g.fillEllipse(p.x - 6.0f, p.y - 6.0f, 12.0f, 12.0f);
        g.setColour(yColour);
        g.fillEllipse(p.x - 3.0f, p.y - 3.0f, 6.0f, 6.0f);
    }
};

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------
class PnordeHppdPanel final : public juce::Component, private juce::Timer
{
public:
    std::function<void(const PnordeHppd::Config&, bool glide)> onConfigChanged;
    std::function<void()> onStateChanged;   // enable / shape / intensity / bleed / fps

    static constexpr int panelWidth = 720, panelHeight = 664;

    // initial: the settings in the song. The panel changes a copy and gives it back.
    PnordeHppdPanel(PolyrhythmMIDIProcessor& p, const PnordeVibesRenderer& r,
                    PnordeHppd::Config initial, PnordeHppdTheme t)
        : processor(p), renderer(r), config(std::move(initial)), theme(std::move(t))
    {
        setSize(panelWidth, panelHeight);
        setOpaque(true);
        power.setClickingTogglesState(true);
        power.setToggleState(processor.getPsychedelicEnabled(), juce::dontSendNotification);
        power.onClick = [this]
        {
            processor.setPsychedelicEnabled(power.getToggleState());
            if (processor.getPsychedelicEnabled() && processor.getPsychedelicIntensity() == 0)
            { processor.setPsychedelicIntensity(20); intensity.setValue(20, juce::dontSendNotification); }
            power.setButtonText(power.getToggleState() ? "ON" : "OFF");
            stateChanged();
        };
        power.setButtonText(power.getToggleState() ? "ON" : "OFF");
        power.setTooltip("Switch HPPD visuals on or off. Photosensitivity caution: flashes are capped, but bright motion remains.");
        addAndMakeVisible(power);

        for (auto* b : { &starter, &dice, &previous, &next })
        { b->paper = theme.paper; b->ink = theme.ink; b->accent = theme.accent; addAndMakeVisible(*b); }
        starter.setTooltip("Starter patch: restore the default effects, LFOs and the musical lane patch.");
        starter.onClick = [this] { config = PnordeHppd::Config(); loadControls(); configChanged(true); };
        dice.setTooltip("Random variation: jump to one of 20 curated patches (shape, effects, camera, LFOs and lane patch).");
        dice.onClick = [this]
        {
            int i = juce::Random::getSystemRandom().nextInt(PnordeHppd::variationCount - 1);
            if (i >= config.variation && config.variation >= 0) ++i;
            applyVariation(i);
        };
        previous.setTooltip("Previous variation.");
        previous.onClick = [this] { applyVariation(config.variation < 0 ? PnordeHppd::variationCount - 1 : (config.variation + PnordeHppd::variationCount - 1) % PnordeHppd::variationCount); };
        next.setTooltip("Next variation.");
        next.onClick = [this] { applyVariation(config.variation < 0 ? 0 : (config.variation + 1) % PnordeHppd::variationCount); };
        const char* cycleNames[] { "CYCLE OFF", "EVERY BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS" };
        for (int i = 0; i < PnordeHppd::cycleChoiceCount; ++i) cycle.addItem(cycleNames[i], i + 1);
        cycle.setTooltip("Cycle through the 20 variations with the song: a new variation every N bars while the transport plays.");
        cycle.onChange = [this]
        {
            config.cycleBars = PnordeHppd::cycleBarsChoice(cycle.getSelectedId() - 1);
            configChanged(false);
        };
        addAndMakeVisible(cycle);

        // Performance (v0.8.2). HPPD draws on the host's UI thread, so these
        // keep it light. AUTO lowers the quality by itself if PNORDE starts
        // using too much of that thread, and raises it again when it's calm.
        quality.addItem("QUALITY: AUTO", 1);
        quality.addItem("QUALITY: HIGH", 2);
        quality.addItem("QUALITY: BALANCED", 3);
        quality.addItem("QUALITY: LIGHT", 4);
        quality.setTooltip("How much work HPPD may do. AUTO (recommended) steps down to BALANCED or LIGHT "
                           "if PNORDE is slowing your DAW, and back up when there's room. "
                           "BALANCED and LIGHT draw at a lower resolution and update the shapes less often.");
        quality.onChange = [this] { config.quality = quality.getSelectedId() - 1; configChanged(false); };
        addAndMakeVisible(quality);
        shapeRate.addItem("SHAPES: EVERY FRAME", 1);
        shapeRate.addItem("SHAPES: EVERY 2ND", 2);
        shapeRate.addItem("SHAPES: EVERY 3RD", 3);
        shapeRate.addItem("SHAPES: EVERY 4TH", 4);
        shapeRate.setTooltip("How often the shapes themselves are rebuilt. Slower = much lighter. "
                             "Feedback, bloom, prism and sparks still move on every frame.");
        shapeRate.onChange = [this] { config.shapeEvery = shapeRate.getSelectedId(); configChanged(false); };
        addAndMakeVisible(shapeRate);

        for (int m = 0; m < PnordeHppd::modeCount; ++m)
        {
            auto& chip = modeChips[static_cast<size_t>(m)];
            chip.setButtonText(PnordeHppd::modeName(m));
            chip.setClickingTogglesState(false);
            chip.setTooltip(juce::String(PnordeHppd::modeBlurb(m)) + ". (With MORPH above 0, the shape tour starts here.)");
            chip.onClick = [this, m]
            {
                processor.setVibesMode(m);
                if (!processor.getPsychedelicEnabled())
                { processor.setPsychedelicEnabled(true); power.setToggleState(true, juce::dontSendNotification); power.setButtonText("ON"); }
                refreshChips(); stateChanged();
            };
            addAndMakeVisible(chip);
        }
        auto setupSlider = [this](juce::Slider& s, double lo, double hi, const juce::String& suffix, const juce::String& tip)
        {
            s.setSliderStyle(juce::Slider::LinearHorizontal);
            s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 20);
            s.setRange(lo, hi, 1.0);
            s.setTextValueSuffix(suffix);
            s.setTooltip(tip);
            s.setColour(juce::Slider::textBoxTextColourId, theme.ink);
            s.setColour(juce::Slider::textBoxOutlineColourId, theme.ink.withAlpha(0.2f));
            s.setColour(juce::Slider::thumbColourId, theme.accent);
            addAndMakeVisible(s);
        };
        setupSlider(intensity, 0, 40, "%", "HPPD intensity behind the sequencer (0-40).");
        setupSlider(bleed, 0, 50, "%", "How much HPPD light bleeds over the controls (0 = background only).");
        setupSlider(fps, 1, 60, " fps", "HPPD frames per second. 12-24 is smooth and light; MIDI timing is independent.");
        intensity.setValue(processor.getPsychedelicIntensity(), juce::dontSendNotification);
        bleed.setValue(processor.getVibesBleed(), juce::dontSendNotification);
        fps.setValue(processor.getHppdFps(), juce::dontSendNotification);
        intensity.onValueChange = [this] { processor.setPsychedelicIntensity(juce::roundToInt(intensity.getValue())); stateChanged(); };
        bleed.onValueChange = [this] { processor.setVibesBleed(juce::roundToInt(bleed.getValue())); stateChanged(); };
        fps.onValueChange = [this] { processor.setHppdFps(juce::roundToInt(fps.getValue())); };

        const char* tabNames[] { "LOOK", "MOTION" };
        for (int i = 0; i < 2; ++i)
        {
            auto& tab = tabs[static_cast<size_t>(i)];
            tab.setButtonText(tabNames[i]);
            tab.onClick = [this, i] { showPage(i); };
            addAndMakeVisible(tab);
        }

        // LOOK: knobs
        for (int pIndex = 0; pIndex < PnordeHppd::paramCount; ++pIndex)
        {
            auto& k = knobs[static_cast<size_t>(pIndex)];
            const auto& info = PnordeHppd::info(pIndex);
            k.name = info.name;
            k.hue = PnordeHppd::isHue(pIndex);
            k.defaultValue = info.def;
            k.value = config.base[static_cast<size_t>(pIndex)];
            k.ink = theme.ink; k.accent = theme.accent;
            k.setTooltip(juce::String(info.tip) + "  Drag, wheel, Shift = fine, double-click = reset.");
            if (pIndex == PnordeHppd::wriggleRate)
                k.format = [](float v) { return juce::String(PnordeHppd::wriggleRateName(v)); };
            else if (pIndex == PnordeHppd::morphRate)
                k.format = [](float v) { return juce::String(PnordeHppd::morphRateName(v)); };
            else if (pIndex == PnordeHppd::cameraRate)
                k.format = [](float v) { return juce::String(PnordeHppd::cameraRateName(v)); };
            else if (pIndex == PnordeHppd::morph)
                k.format = [](float v) { const int n = PnordeHppd::tourLength(v); return n <= 1 ? juce::String("OFF") : juce::String(n) + " SHP"; };
            else if (pIndex == PnordeHppd::camMove)
                k.format = [](float v) { return juce::String(PnordeHppd::cameraMoveName(PnordeHppd::cameraMoveIndex(v))); };
            else if (pIndex == PnordeHppd::symmetry)
                k.format = [](float v) { return juce::String(PnordeHppd::symmetryFolds(v)) + "x"; };
            else if (k.hue)
                k.format = [](float v) { return juce::String(juce::roundToInt(v * 360.0f)) + juce::String::fromUTF8("\xc2\xb0"); };
            k.onChange = [this, pIndex](float v) { config.base[static_cast<size_t>(pIndex)] = v; edited(); };
            addChildComponent(k);
        }
        themeColours.setButtonText("Follow theme colours (hue knobs shift them)");
        themeColours.onClick = [this] { config.themeColours = themeColours.getToggleState(); edited(); };
        laneLights.setButtonText("Lane lights: each lane glows in its own colour");
        laneLights.onClick = [this] { config.laneLights = laneLights.getToggleState(); edited(); };
        melodyShapes.setButtonText("Melody changes shape: big leaps (a 5th or more) jump to the next shape");
        melodyShapes.setTooltip("Off by default: each shape stays until you pick another, so you can take it in. "
                                "Tick to let big melodic leaps move on to the next shape.");
        melodyShapes.onClick = [this] { config.melodyShapes = melodyShapes.getToggleState(); edited(); };
        addChildComponent(themeColours);
        addChildComponent(laneLights);
        addChildComponent(melodyShapes);

        // MOTION: LFOs
        for (int i = 0; i < PnordeHppd::lfoCount; ++i)
        {
            auto& u = lfoUi[static_cast<size_t>(i)];
            for (int w = 0; w < PnordeHppd::waveCount; ++w)
            {
                auto& b = u.waves[static_cast<size_t>(w)];
                b.wave = w; b.paper = theme.paper; b.ink = theme.ink; b.accent = theme.sourceColour(PnordeHppd::sourceLfo + i);
                b.setTooltip(juce::String("LFO ") + juce::String(i + 1) + ": " + PnordeHppd::waveName(w));
                b.onClick = [this, i, w] { config.lfos[static_cast<size_t>(i)].wave = w; refreshLfos(); edited(); };
                addChildComponent(b);
            }
            u.sync.setTooltip("SYNC = locked to the song (bars and notes). FREE = runs in Hz, even when stopped.");
            u.sync.onClick = [this, i]
            {
                auto& l = config.lfos[static_cast<size_t>(i)];
                l.sync = !l.sync;
                refreshLfos(); edited();
            };
            addChildComponent(u.sync);
            // A plain slider with its value read out on the right (a bar-style
            // slider let the thumb cover the text).
            u.rate.setSliderStyle(juce::Slider::LinearHorizontal);
            u.rate.setRange(0.0, 1.0, 0.001);
            u.rate.setTextBoxStyle(juce::Slider::TextBoxRight, true, 50, 20);
            u.rate.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            u.rate.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            u.rate.setColour(juce::Slider::trackColourId, theme.sourceColour(PnordeHppd::sourceLfo + i).withAlpha(0.55f));
            u.rate.setColour(juce::Slider::textBoxTextColourId, theme.ink);
            u.rate.textFromValueFunction = [this, i](double v)
            {
                const auto& l = config.lfos[static_cast<size_t>(i)];
                return l.sync ? juce::String(PnordeHppd::lfoSyncName(static_cast<float>(v)))
                              : juce::String(PnordeHppd::lfoFreeHz(static_cast<float>(v)), 2) + " Hz";
            };
            u.rate.setTooltip("LFO rate: note lengths when synced, Hz when free.");
            u.rate.onValueChange = [this, i]
            { config.lfos[static_cast<size_t>(i)].rate = static_cast<float>(lfoUi[static_cast<size_t>(i)].rate.getValue()); edited(); };
            addChildComponent(u.rate);
        }

        // MOTION: patch rows
        for (int i = 0; i < PnordeHppd::modSlots; ++i)
        {
            auto& row = rows[static_cast<size_t>(i)];
            fillSources(row.source);
            for (int a = 0; a < PnordeHppd::aspectCount; ++a) row.aspect.addItem(PnordeHppd::aspectName(a), a + 1);
            for (int pIndex = 0; pIndex < PnordeHppd::paramCount; ++pIndex)
                row.target.addItem(PnordeHppd::info(pIndex).name, pIndex + 1);
            row.depth.setSliderStyle(juce::Slider::LinearBar);
            row.depth.setRange(-1.0, 1.0, 0.01);
            row.depth.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            row.depth.setColour(juce::Slider::trackColourId, theme.accent.withAlpha(0.7f));
            row.depth.setDoubleClickReturnValue(true, 0.0);
            row.depth.setTooltip("Depth: how far this source pushes the target (- inverts). Double-click = 0.");
            row.source.setTooltip("Source: a lane, CHORD, the BEAT / BAR / RANDOM clocks, an LFO, or NOTE FEEL (the melody's tension).");
            row.aspect.setTooltip("VALUE = the step's value, HIT = flash when it fires, PHASE = ramp through each step, GLIDE = per-step glide (smoothed for LFOs).");
            row.target.setTooltip("Effect parameter to modulate.");
            const auto sync = [this, i]
            {
                auto& r = rows[static_cast<size_t>(i)];
                auto& m = config.mods[static_cast<size_t>(i)];
                m.source = r.source.getSelectedId() - 2;
                m.aspect = r.aspect.getSelectedId() - 1;
                m.target = r.target.getSelectedId() - 1;
                m.depth = static_cast<float>(r.depth.getValue());
                edited();
            };
            row.source.onChange = sync; row.aspect.onChange = sync; row.target.onChange = sync;
            row.depth.onValueChange = sync;
            for (auto* c : { &row.source, &row.aspect, &row.target }) addChildComponent(*c);
            addChildComponent(row.depth);
        }
        // MOTION: XY pads
        for (int i = 0; i < PnordeHppd::xySlots; ++i)
        {
            auto& s = xy[static_cast<size_t>(i)];
            fillSources(s.xSource); fillSources(s.ySource);
            for (int a = 0; a < PnordeHppd::aspectCount; ++a)
            { s.xAspect.addItem(PnordeHppd::aspectName(a), a + 1); s.yAspect.addItem(PnordeHppd::aspectName(a), a + 1); }
            for (int tIndex = 0; tIndex < PnordeHppd::xyTargetCount; ++tIndex)
                s.target.addItem(PnordeHppd::xyTargetName(tIndex), tIndex + 1);
            for (auto* sl : { &s.depth, &s.smooth })
            {
                sl->setSliderStyle(juce::Slider::LinearBar);
                sl->setRange(0.0, 1.0, 0.01);
                sl->setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
                sl->setColour(juce::Slider::trackColourId, theme.accent2.withAlpha(0.7f));
            }
            s.depth.setTooltip("XY depth: how far the point travels.");
            s.smooth.setTooltip("Smoothing: higher = slower, rounder orbits and lovelier repetitions.");
            s.target.setTooltip("What the XY point moves: the centre, feedback drift, prism angle, 4D tilt, or where the camera aims.");
            s.xSource.setTooltip("X source (for example a lane's GLIDE).");
            s.ySource.setTooltip("Y source (for example another lane's VALUE, or an LFO).");
            s.scope.ink = theme.ink;
            const auto sync = [this, i]
            {
                auto& u = xy[static_cast<size_t>(i)];
                auto& c = config.xy[static_cast<size_t>(i)];
                c.xSource = u.xSource.getSelectedId() - 2; c.xAspect = u.xAspect.getSelectedId() - 1;
                c.ySource = u.ySource.getSelectedId() - 2; c.yAspect = u.yAspect.getSelectedId() - 1;
                c.target = u.target.getSelectedId() - 1;
                c.depth = static_cast<float>(u.depth.getValue());
                c.smooth = static_cast<float>(u.smooth.getValue());
                edited();
            };
            for (auto* c : { &s.xSource, &s.xAspect, &s.ySource, &s.yAspect, &s.target })
            { c->onChange = sync; addChildComponent(*c); }
            s.depth.onValueChange = sync; s.smooth.onValueChange = sync;
            addChildComponent(s.depth); addChildComponent(s.smooth); addChildComponent(s.scope);
        }
        loadControls();
        refreshChips();
        showPage(0);
        startTimerHz(30);
    }

    // The editor calls this when CYCLE moves to a new variation.
    void setConfigFromOutside(const PnordeHppd::Config& c)
    {
        config = c;
        loadControls();
        refreshChips();
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(theme.paper);
        g.setColour(theme.accent);
        g.fillRect(0, 0, getWidth(), 4);
        g.setColour(theme.ink);
        g.setFont(PnordeFonts::ui(20.0f, true));
        PnordeText::draw(g, "HPPD  /  VISUALS", 18, 14, 300, 28, juce::Justification::centredLeft);
        paintStatus(g);
        g.setFont(PnordeFonts::ui(10.0f, true));
        g.setColour(theme.ink.withAlpha(0.75f));
        PnordeText::draw(g, "INTENSITY", 18, sliderY - 14, 80, 14, juce::Justification::centredLeft);
        PnordeText::draw(g, "BLEED", 18 + third(), sliderY - 14, 80, 14, juce::Justification::centredLeft);
        PnordeText::draw(g, "RATE", 18 + 2 * third(), sliderY - 14, 80, 14, juce::Justification::centredLeft);
        g.setColour(theme.ink.withAlpha(0.18f));
        g.drawHorizontalLine(stripY - 10, 18.0f, static_cast<float>(getWidth() - 18));
        // variation name between the arrows
        {
            const auto area = variationNameArea();
            g.setColour(theme.ink.withAlpha(0.07f));
            g.fillRect(area);
            g.setColour(theme.ink);
            g.setFont(PnordeFonts::ui(10.5f, true));
            const auto text = config.variation >= 0
                ? juce::String(config.variation + 1).paddedLeft('0', 2) + "  " + PnordeHppd::variationName(config.variation)
                : juce::String("CUSTOM PATCH");
            PnordeText::fitted(g, text, area.reduced(4, 0), juce::Justification::centred, 1, 0.75f);
        }
        if (page == 0)
        {
            static const char* captions[] { "SHAPE + MOTION", "CAMERA + MUSIC", "FEEDBACK + LIGHT", "LINES + COLOUR" };
            g.setFont(PnordeFonts::ui(9.0f, true));
            g.setColour(theme.accent.darker(0.25f));
            for (int r = 0; r < 4; ++r)
                PnordeText::draw(g, captions[r], 18, lookRowY(r), 200, 11, juce::Justification::centredLeft);
        }
        else
        {
            paintLfoHeaders(g);
            g.setColour(theme.ink.withAlpha(0.8f));
            g.setFont(PnordeFonts::ui(9.5f, true));
            const int y = patchTop - 16;
            PnordeText::draw(g, "LANE PATCH: SOURCE", 18, y, 150, 14, juce::Justification::centredLeft);
            PnordeText::draw(g, "AS", 152, y, 60, 14, juce::Justification::centredLeft);
            PnordeText::draw(g, "TARGET", 220, y, 110, 14, juce::Justification::centredLeft);
            PnordeText::draw(g, "DEPTH", 344, y, 60, 14, juce::Justification::centredLeft);
            PnordeText::draw(g, "LIVE", 418, y, 40, 14, juce::Justification::centredLeft);
            paintMeters(g);
            for (int i = 0; i < PnordeHppd::xySlots; ++i)
            {
                const int py = xyTop(i);
                g.setColour(theme.ink.withAlpha(0.8f));
                g.setFont(PnordeFonts::ui(9.5f, true));
                PnordeText::draw(g, "XY " + juce::String(i + 1), xyX, py, 40, 18, juce::Justification::centredLeft);
                g.setFont(PnordeFonts::ui(8.5f, true));
                PnordeText::draw(g, "X", xyX + 100, py + 22, 10, 20, juce::Justification::centredLeft);
                PnordeText::draw(g, "Y", xyX + 100, py + 66, 10, 20, juce::Justification::centredLeft);
                PnordeText::draw(g, "DEPTH", xyX, py + 120, 40, 12, juce::Justification::centredLeft);
                PnordeText::draw(g, "SMOOTH", xyX + 118, py + 120, 44, 12, juce::Justification::centredLeft);
            }
            g.setColour(theme.ink.withAlpha(0.55f));
            g.setFont(PnordeFonts::ui(10.0f));
            PnordeText::fitted(g, "Patch any lane, LFO, clock or NOTE FEEL into any knob. HIT flashes when it fires; VALUE follows the step; "
                             "PHASE ramps; GLIDE reads glide. XY pads let two sources steer one point: smoothing turns steps into orbits.",
                             18, getHeight() - 52, getWidth() - 36, 30, juce::Justification::topLeft, 2);
        }
    }

    void resized() override
    {
        const int W = getWidth();
        power.setBounds(W - 18 - 64, 16, 64, 26);
        starter.setBounds(W - 18 - 64 - 6 - 26, 16, 26, 26);
        shapeRate.setBounds(starter.getX() - 8 - 150, 17, 150, 24);
        quality.setBounds(shapeRate.getX() - 6 - 140, 17, 140, 24);
        // Nine shape chips in two rows: five on top, four below.
        const int chipW = (W - 36 - 4 * 6) / 5;
        for (int m = 0; m < PnordeHppd::modeCount; ++m)
        {
            const int row = m < 5 ? 0 : 1, col = m < 5 ? m : m - 5;
            const int x = 18 + col * (chipW + 6) + (row == 1 ? (chipW + 6) / 2 : 0);
            modeChips[static_cast<size_t>(m)].setBounds(x, chipY + row * 28, chipW, 24);
        }
        intensity.setBounds(16, sliderY, third() - 14, 22);
        bleed.setBounds(16 + third(), sliderY, third() - 14, 22);
        fps.setBounds(16 + 2 * third(), sliderY, third() - 14, 22);
        for (int i = 0; i < 2; ++i) tabs[static_cast<size_t>(i)].setBounds(18 + i * 102, stripY, 96, 24);
        cycle.setBounds(W - 18 - 104, stripY, 104, 24);
        next.setBounds(cycle.getX() - 6 - 24, stripY, 24, 24);
        previous.setBounds(variationNameArea().getX() - 4 - 24, stripY, 24, 24);
        dice.setBounds(previous.getX() - 6 - 26, stripY - 1, 26, 26);
        layoutPage();
    }

private:
    // Vertical layout, top to bottom (pixels).
    static constexpr int chipY = 50;      // two rows of shape chips
    static constexpr int statusY = 108;   // "what this shape is / NOW / NOTE"
    static constexpr int sliderY = 142;   // intensity, bleed, frame rate
    static constexpr int stripY = 182;    // tabs + variation strip
    static constexpr int pageTop = 216;   // first row of the LOOK / MOTION page
    static constexpr int patchTop = 312;
    static constexpr int xyX = 470;
    int third() const noexcept { return (getWidth() - 36) / 3; }
    int lookRowY(int r) const noexcept { return pageTop + r * 90; }
    int rowY(int i) const noexcept { return patchTop + i * 30; }
    int xyTop(int i) const noexcept { return 294 + i * 140; }
    int lfoX(int i) const noexcept { return 18 + i * ((getWidth() - 36) / PnordeHppd::lfoCount); }
    juce::Rectangle<int> variationNameArea() const noexcept
    { return { getWidth() - 18 - 104 - 6 - 24 - 4 - 150, stripY, 150, 24 }; }

    struct Row { juce::ComboBox source, aspect, target; juce::Slider depth; };
    struct XYUi { juce::ComboBox xSource, xAspect, ySource, yAspect, target; juce::Slider depth, smooth; PnordeHppdScope scope; };
    struct LfoUi { std::array<PnordeHppdWaveButton, PnordeHppd::waveCount> waves; juce::TextButton sync; juce::Slider rate; };

    void paintStatus(juce::Graphics& g)
    {
        g.setColour(theme.paper);
        g.fillRect(statusArea());
        g.setFont(PnordeFonts::ui(10.5f));
        g.setColour(theme.ink.withAlpha(0.72f));
        const int home = processor.getVibesMode();
        juce::String text = PnordeHppd::modeBlurb(home);
        if (renderer.getMode() > 0)
            text << "     NOW: " << PnordeHppd::modeName(renderer.getDisplayedShape())
                 << "     NOTE: " << renderer.getNoteFeelName();
        PnordeText::fitted(g, text, statusArea(), juce::Justification::centredLeft, 1, 0.8f);
    }
    juce::Rectangle<int> statusArea() const noexcept { return { 18, statusY, getWidth() - 36, 16 }; }

    // The names of the LFOs, each in its colour.
    void paintLfoHeaders(juce::Graphics& g)
    {
        for (int i = 0; i < PnordeHppd::lfoCount; ++i)
        {
            const int x = lfoX(i);
            const auto colour = theme.sourceColour(PnordeHppd::sourceLfo + i);
            g.setColour(theme.ink.withAlpha(0.85f));
            g.setFont(PnordeFonts::ui(9.5f, true));
            PnordeText::draw(g, "LFO " + juce::String(i + 1), x, pageTop, 44, 14, juce::Justification::centredLeft);
            const auto meter = juce::Rectangle<float>(static_cast<float>(x + 46), static_cast<float>(pageTop + 4), 98.0f, 7.0f);
            g.setColour(theme.ink.withAlpha(0.10f));
            g.fillRect(meter);
            g.setColour(colour);
            const float v = renderer.getSignals().value[static_cast<size_t>(PnordeHppd::sourceLfo + i)];
            g.fillRect(meter.withWidth(meter.getWidth() * juce::jlimit(0.0f, 1.0f, v)));
        }
    }
    // How strong each source is right now, moving with the music.
    void paintMeters(juce::Graphics& g)
    {
        for (int i = 0; i < PnordeHppd::modSlots; ++i)
        {
            const auto& m = config.mods[static_cast<size_t>(i)];
            const auto meter = juce::Rectangle<float>(418.0f, static_cast<float>(rowY(i) + 5), 36.0f, 14.0f);
            g.setColour(theme.ink.withAlpha(0.10f));
            g.fillRect(meter);
            if (m.source >= 0)
            {
                const float v = renderer.getSignals().get(m.source, m.aspect);
                g.setColour(theme.sourceColour(m.source));
                g.fillRect(meter.withWidth(meter.getWidth() * juce::jlimit(0.0f, 1.0f, v)));
                g.fillRect(10.0f, meter.getY(), 4.0f, meter.getHeight());
            }
        }
    }

    void fillSources(juce::ComboBox& box)
    {
        box.addItem("-  (empty)", 1);
        for (int s = 0; s < PnordeHppd::sourceCount; ++s)
        {
            if (s == PnordeHppd::sourceBeat || s == PnordeHppd::sourceLfo) box.addSeparator();
            box.addItem(theme.sourceName(s), s + 2);
        }
    }

    // Puts every control where the settings say.
    void loadControls()
    {
        for (int pIndex = 0; pIndex < PnordeHppd::paramCount; ++pIndex)
            knobs[static_cast<size_t>(pIndex)].setValue(config.base[static_cast<size_t>(pIndex)]);
        themeColours.setToggleState(config.themeColours, juce::dontSendNotification);
        laneLights.setToggleState(config.laneLights, juce::dontSendNotification);
        melodyShapes.setToggleState(config.melodyShapes, juce::dontSendNotification);
        quality.setSelectedId(config.quality + 1, juce::dontSendNotification);
        shapeRate.setSelectedId(config.shapeEvery, juce::dontSendNotification);
        for (int i = 0; i < PnordeHppd::cycleChoiceCount; ++i)
            if (PnordeHppd::cycleBarsChoice(i) == config.cycleBars) cycle.setSelectedId(i + 1, juce::dontSendNotification);
        for (int i = 0; i < PnordeHppd::modSlots; ++i)
        {
            auto& r = rows[static_cast<size_t>(i)];
            const auto& m = config.mods[static_cast<size_t>(i)];
            r.source.setSelectedId(m.source + 2, juce::dontSendNotification);
            r.aspect.setSelectedId(m.aspect + 1, juce::dontSendNotification);
            r.target.setSelectedId(m.target + 1, juce::dontSendNotification);
            r.depth.setValue(m.depth, juce::dontSendNotification);
        }
        for (int i = 0; i < PnordeHppd::xySlots; ++i)
        {
            auto& u = xy[static_cast<size_t>(i)];
            const auto& c = config.xy[static_cast<size_t>(i)];
            u.xSource.setSelectedId(c.xSource + 2, juce::dontSendNotification);
            u.xAspect.setSelectedId(c.xAspect + 1, juce::dontSendNotification);
            u.ySource.setSelectedId(c.ySource + 2, juce::dontSendNotification);
            u.yAspect.setSelectedId(c.yAspect + 1, juce::dontSendNotification);
            u.target.setSelectedId(c.target + 1, juce::dontSendNotification);
            u.depth.setValue(c.depth, juce::dontSendNotification);
            u.smooth.setValue(c.smooth, juce::dontSendNotification);
        }
        for (int i = 0; i < PnordeHppd::lfoCount; ++i)
            lfoUi[static_cast<size_t>(i)].rate.setValue(config.lfos[static_cast<size_t>(i)].rate, juce::dontSendNotification);
        refreshLfos();
    }

    // The same for the LFOs.
    void refreshLfos()
    {
        for (int i = 0; i < PnordeHppd::lfoCount; ++i)
        {
            auto& u = lfoUi[static_cast<size_t>(i)];
            const auto& l = config.lfos[static_cast<size_t>(i)];
            for (int w = 0; w < PnordeHppd::waveCount; ++w)
            {
                auto& b = u.waves[static_cast<size_t>(w)];
                if (b.selected != (w == l.wave)) { b.selected = w == l.wave; b.repaint(); }
            }
            u.sync.setButtonText(l.sync ? "SYNC" : "FREE");
            const auto c = l.sync ? theme.sourceColour(PnordeHppd::sourceLfo + i) : theme.paper;
            u.sync.setColour(juce::TextButton::buttonColourId, c);
            u.sync.setColour(juce::TextButton::textColourOffId, PnordeStyle::readableOn(c, theme.ink));
            u.rate.updateText();
        }
    }

    // One of the two pages.
    void showPage(int nextPage)
    {
        page = juce::jlimit(0, 1, nextPage);
        for (int i = 0; i < 2; ++i)
        {
            auto& t = tabs[static_cast<size_t>(i)];
            const bool on = i == page;
            t.setColour(juce::TextButton::buttonColourId, on ? theme.accent : theme.paper);
            t.setColour(juce::TextButton::textColourOffId, on ? PnordeStyle::readableOn(theme.accent, theme.ink) : theme.ink);
        }
        const bool look = page == 0;
        for (auto& k : knobs) k.setVisible(look);
        themeColours.setVisible(look);
        laneLights.setVisible(look);
        melodyShapes.setVisible(look);
        for (auto& u : lfoUi)
        {
            for (auto& b : u.waves) b.setVisible(!look);
            u.sync.setVisible(!look);
            u.rate.setVisible(!look);
        }
        for (auto& r : rows)
            for (juce::Component* c : { static_cast<juce::Component*>(&r.source), static_cast<juce::Component*>(&r.aspect),
                                        static_cast<juce::Component*>(&r.target), static_cast<juce::Component*>(&r.depth) })
                c->setVisible(!look);
        for (auto& u : xy)
            for (juce::Component* c : { static_cast<juce::Component*>(&u.xSource), static_cast<juce::Component*>(&u.xAspect),
                                        static_cast<juce::Component*>(&u.ySource), static_cast<juce::Component*>(&u.yAspect),
                                        static_cast<juce::Component*>(&u.target), static_cast<juce::Component*>(&u.depth),
                                        static_cast<juce::Component*>(&u.smooth), static_cast<juce::Component*>(&u.scope) })
                c->setVisible(!look);
        layoutPage();
        repaint();
    }

    void layoutPage()
    {
        // LOOK: 30 knobs in four rows (8, 8, 7, 7), grouped by what they shape.
        static constexpr int none = -1;
        static constexpr int order[4][8] {
            { PnordeHppd::morph, PnordeHppd::morphRate, PnordeHppd::twist, PnordeHppd::speed,
              PnordeHppd::density, PnordeHppd::symmetry, PnordeHppd::wriggle, PnordeHppd::wriggleRate },
            { PnordeHppd::camera, PnordeHppd::camMove, PnordeHppd::cameraRate, PnordeHppd::focus,
              PnordeHppd::camPunch, PnordeHppd::depth4d, PnordeHppd::noteFeel, PnordeHppd::lightRadius },
            { PnordeHppd::feedback, PnordeHppd::feedbackZoom, PnordeHppd::feedbackSpin, PnordeHppd::prism,
              PnordeHppd::sparks, PnordeHppd::bloom, PnordeHppd::solids, none },
            { PnordeHppd::lineWeight, PnordeHppd::weightResponse, PnordeHppd::hueNodes, PnordeHppd::hueLinks,
              PnordeHppd::hueFeedback, PnordeHppd::hueSparks, PnordeHppd::saturation, none } };
        const int gridW = getWidth() - 36;
        for (int r = 0; r < 4; ++r)
        {
            const int perRow = order[r][7] == none ? 7 : 8;
            const int knobW = gridW / perRow;
            for (int c = 0; c < perRow; ++c)
                knobs[static_cast<size_t>(order[r][c])].setBounds(18 + c * knobW, lookRowY(r) + 10, knobW, 80);
        }
        themeColours.setBounds(18, lookRowY(4) + 2, gridW / 2 - 6, 22);
        laneLights.setBounds(18 + gridW / 2, lookRowY(4) + 2, gridW / 2, 22);
        melodyShapes.setBounds(18, lookRowY(4) + 26, gridW, 22);

        // MOTION: LFO strip, patch rows (left), XY pads (right).
        for (int i = 0; i < PnordeHppd::lfoCount; ++i)
        {
            auto& u = lfoUi[static_cast<size_t>(i)];
            const int x = lfoX(i);
            for (int w = 0; w < PnordeHppd::waveCount; ++w)
                u.waves[static_cast<size_t>(w)].setBounds(x + w * 21, pageTop + 18, 18, 18);
            u.sync.setBounds(x, pageTop + 42, 44, 20);
            u.rate.setBounds(x + 48, pageTop + 42, juce::jmin(120, lfoX(1) - lfoX(0) - 54), 20);
        }
        for (int i = 0; i < PnordeHppd::modSlots; ++i)
        {
            auto& r = rows[static_cast<size_t>(i)];
            const int y = rowY(i);
            r.source.setBounds(18, y, 130, 24);
            r.aspect.setBounds(152, y, 64, 24);
            r.target.setBounds(220, y, 120, 24);
            r.depth.setBounds(344, y + 3, 70, 18);
        }
        for (int i = 0; i < PnordeHppd::xySlots; ++i)
        {
            auto& u = xy[static_cast<size_t>(i)];
            const int y = xyTop(i);
            const int right = getWidth() - 18;
            u.target.setBounds(xyX + 44, y, right - xyX - 44, 20);
            u.scope.setBounds(xyX, y + 24, 94, 94);
            u.xSource.setBounds(xyX + 112, y + 24, right - xyX - 112, 20);
            u.xAspect.setBounds(xyX + 112, y + 46, right - xyX - 112, 18);
            u.ySource.setBounds(xyX + 112, y + 68, right - xyX - 112, 20);
            u.yAspect.setBounds(xyX + 112, y + 90, right - xyX - 112, 18);
            u.depth.setBounds(xyX + 40, y + 120, 72, 12);
            u.smooth.setBounds(xyX + 164, y + 120, right - xyX - 164, 12);
        }
    }

    void refreshChips()
    {
        const int mode = processor.getVibesMode();
        for (int m = 0; m < PnordeHppd::modeCount; ++m)
        {
            auto& chip = modeChips[static_cast<size_t>(m)];
            const bool on = m == mode;
            chip.setColour(juce::TextButton::buttonColourId, on ? theme.accent2 : theme.paper);
            chip.setColour(juce::TextButton::textColourOffId, on ? PnordeStyle::readableOn(theme.accent2, theme.ink) : theme.ink);
        }
        repaint();
    }

    void applyVariation(int index)
    {
        config = PnordeHppd::makeVariation(index, config);
        processor.setVibesMode(PnordeHppd::variationShape(index));
        loadControls();
        refreshChips();
        configChanged(true);
        stateChanged();
    }

    // Any hand edit makes the patch "custom" (CYCLE still moves on at the next boundary).
    void edited() { config.variation = -1; configChanged(false); }
    void configChanged(bool glide)
    {
        if (onConfigChanged) onConfigChanged(config, glide);
        repaint(variationNameArea());
    }
    void stateChanged() { if (onStateChanged) onStateChanged(); repaint(); }

    void timerCallback() override
    {
        const auto& s = renderer.getSignals();
        if (page == 0)
            for (int pIndex = 0; pIndex < PnordeHppd::paramCount; ++pIndex)
            {
                auto& k = knobs[static_cast<size_t>(pIndex)];
                int best = -1; float bestA = 0.0f;
                for (const auto& m : config.mods)
                    if (m.source >= 0 && m.target == pIndex)
                    {
                        const float a = std::abs(m.depth * s.get(m.source, m.aspect));
                        if (a >= bestA) { bestA = a; best = m.source; }
                    }
                k.setLive(best >= 0 ? PnordeHppd::modulated(config, s, pIndex) : -1.0f, theme.sourceColour(best));
            }
        else
        {
            repaint(juce::Rectangle<int>(0, pageTop, getWidth(), 14));
            repaint(juce::Rectangle<int>(0, patchTop, xyX - 8, 30 * PnordeHppd::modSlots));
            for (int i = 0; i < PnordeHppd::xySlots; ++i)
            {
                auto& u = xy[static_cast<size_t>(i)];
                u.scope.trail = renderer.xyTrail(i);
                u.scope.head = renderer.xyTrailHead();
                u.scope.position = renderer.xyPosition(i);
                const auto& c = config.xy[static_cast<size_t>(i)];
                u.scope.xColour = theme.sourceColour(c.xSource);
                u.scope.yColour = theme.sourceColour(c.ySource);
                u.scope.repaint();
            }
        }
        if (++statusTick % 6 == 0) repaint(statusArea());
        if (power.getToggleState() != processor.getPsychedelicEnabled())
        {
            power.setToggleState(processor.getPsychedelicEnabled(), juce::dontSendNotification);
            power.setButtonText(power.getToggleState() ? "ON" : "OFF");
        }
    }

    PolyrhythmMIDIProcessor& processor;
    const PnordeVibesRenderer& renderer;
    PnordeHppd::Config config;
    PnordeHppdTheme theme;
    int page = 0, statusTick = 0;
    juce::TextButton power;
    PnordeHppdIconButton starter { PnordeHppdIconButton::Icon::reset, "Starter patch" },
                         dice { PnordeHppdIconButton::Icon::dice, "Random variation" },
                         previous { PnordeHppdIconButton::Icon::previous, "Previous variation" },
                         next { PnordeHppdIconButton::Icon::next, "Next variation" };
    juce::ComboBox cycle;
    juce::ComboBox quality, shapeRate;   // v0.8.2 performance controls
    std::array<juce::TextButton, PnordeHppd::modeCount> modeChips;
    std::array<juce::TextButton, 2> tabs;
    juce::Slider intensity, bleed, fps;
    std::array<PnordeHppdKnob, PnordeHppd::paramCount> knobs;
    juce::ToggleButton themeColours, laneLights, melodyShapes;
    std::array<LfoUi, PnordeHppd::lfoCount> lfoUi;
    std::array<Row, PnordeHppd::modSlots> rows;
    std::array<XYUi, PnordeHppd::xySlots> xy;
};
