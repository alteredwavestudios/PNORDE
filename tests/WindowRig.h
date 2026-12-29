// WindowRig.h - test helper (v0.12.0): the REAL editor in a test, with a message
// loop, a fake transport, and ways to press buttons and click places in a window.
// Each test program must set PolyrhythmMIDIEditor::settingsFileForTests before it
// opens an editor: a test may never touch the settings of the installed PNORDE.
#pragma once
#include <JuceHeader.h>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <sstream>
#include <vector>
#define _ALLOW_KEYWORD_MACROS
#define private public      // test only: Undo history and lane mapping
#include "../Source/PluginEditor.h"
#undef private
#include "MessagePump.h"

static int failures = 0;
#define CHECK(c, text) do { if (!(c)) { ++failures; std::cout << "FAIL line " << __LINE__ << ": " << #c << "  " << text << "\n"; } } while (0)

namespace
{
class FakePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return info; }
    PositionInfo info;
};
struct Rig
{
    FakePlayHead head;
    PolyrhythmMIDIProcessor p;
    std::unique_ptr<PolyrhythmMIDIEditor> editor;
    explicit Rig(int theme = 0)
    {
        p.setPlayHead(&head);
        p.prepareToPlay(48000.0, 480);
        p.setThemeIndex(theme);
        editor.reset(dynamic_cast<PolyrhythmMIDIEditor*>(p.createEditor()));
        editor->setSize(1500, 900);
    }
    // Everything the generator may touch, in stored order.
    std::string lane(int row) const
    {
        std::string s = std::to_string(p.getLaneLength(row)) + "/" + std::to_string(p.getLaneDivision(row)) + "/" + std::to_string(p.getLaneTiming(row)) + "/" + std::to_string(p.getLaneSwing(row)) + ":";
        for (int i = 0; i < 128; ++i)
        {
            s += row == 0 ? (p.getStepEnabled(i) ? "x" : ".") : std::to_string(p.getLaneValue(row, i)) + ",";
            if (p.getCellProbability(row, i) != 100) s += "%" + std::to_string(p.getCellProbability(row, i));
            if (row == 6) s += "g" + std::to_string(p.getAftertouchGlide(i));
            if (row >= 7) s += "g" + std::to_string(p.getOptionalGlide(row, i)) + "c" + std::to_string(p.getCCTransitionMs(row - 7, i)) + "v" + std::to_string(p.getVibratoDepth(i));
        }
        return s;
    }
    std::string all() const { std::string s; for (int r = 0; r < 21; ++r) s += lane(r) + "\n"; return s; }
    juce::Component* panel() const { return panelWith("VARY"); }
    juce::Component* panelWith(const char* button) const
    {
        juce::Component* found = nullptr;
        std::function<void(juce::Component&)> look = [&](juce::Component& c)
        {
            if (auto* b = dynamic_cast<juce::TextButton*>(&c); b != nullptr && b->getButtonText() == button) found = b->getParentComponent();
            for (auto* child : c.getChildren()) look(*child);
        };
        look(*editor);
        return found;
    }
    // Click the button with this text. Pages that are not open have buttons, too: those only on purpose.
    void press(const juce::String& text, const char* window = "VARY", bool evenHidden = false) const
    {
        if (auto* w = panelWith(window))
            for (auto* child : w->getChildren())
                if (auto* b = dynamic_cast<juce::Button*>(child); b != nullptr && (evenHidden || b->isVisible()) && b->getButtonText() == text)
                {
                    if (b->getClickingTogglesState() || dynamic_cast<juce::ToggleButton*>(b) != nullptr) b->setToggleState(!b->getToggleState(), juce::dontSendNotification);
                    b->onClick();
                    return;
                }
        CHECK(false, "no button " << text);
    }
    void click(float x, float y, bool right = false, const char* window = "VARY") const
    {
        auto* w = panelWith(window);
        if (w == nullptr) { CHECK(false, "no window"); return; }
        const auto now = juce::Time::getCurrentTime();
        const juce::Point<float> at(x, y);
        const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at,
                                 juce::ModifierKeys(right ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier), 1.0f,
                                 juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                                 juce::MouseInputSource::defaultTiltY, w, w, now, at, now, 1, false);
        w->mouseDown(e); w->mouseUp(e);
    }
    // Press at a, move to b, let go (a drag, a rope).
    void drag(juce::Point<float> a, juce::Point<float> b, const char* window, bool alt = false) const
    {
        auto* w = panelWith(window);
        if (w == nullptr) { CHECK(false, "no window"); return; }
        const auto now = juce::Time::getCurrentTime();
        const auto at = [&](juce::Point<float> where, bool moved)
        {
            return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), where,
                                    juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | (alt ? juce::ModifierKeys::altModifier : 0)), 1.0f,
                                    juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                                    juce::MouseInputSource::defaultTiltY, w, w, now, a, now, 1, moved);
        };
        w->mouseDown(at(a, false));
        for (int i = 1; i <= 4; ++i) w->mouseDrag(at(a + (b - a) * (i / 4.0f), true));
        w->mouseUp(at(b, true));
    }
    template <typename Kind> Kind* withTip(const juce::String& start) const
    {
        if (auto* w = panel())
            for (auto* child : w->getChildren())
                if (auto* k = dynamic_cast<Kind*>(child); k != nullptr && k->getTooltip().startsWith(start)) return k;
        CHECK(false, "no control: " << start);
        return nullptr;
    }
    int steps(int row) const { int n = 0; for (int i = 0; i < p.getLaneLength(row); ++i) n += p.getStepEnabled(i) ? 1 : 0; return n; }
    // Every message of `beats`, played from the top, then stopped. first = beat position.
    std::vector<std::pair<double, juce::MidiMessage>> listen(double beats)
    {
        std::vector<std::pair<double, juce::MidiMessage>> heard;
        juce::AudioBuffer<float> audio(2, 480);
        juce::MidiBuffer midi;
        head.info.setBpm(120.0); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
        head.info.setIsPlaying(false); p.processBlock(audio, midi);
        const double perBlock = 480.0 / 48000.0 * 2.0;
        for (int block = 0; block * perBlock < beats - 1.0e-6; ++block)
        {
            head.info.setIsPlaying(true); head.info.setPpqPosition(block * perBlock);
            midi.clear();
            p.processBlock(audio, midi);
            for (const auto m : midi) heard.push_back({ (block + m.samplePosition / 480.0) * perBlock, m.getMessage() });
        }
        head.info.setIsPlaying(false); midi.clear(); p.processBlock(audio, midi);
        for (const auto m : midi) heard.push_back({ beats, m.getMessage() });
        return heard;
    }
    // Notes that start during `beats`, played from the top.
    int play(double beats)
    {
        juce::AudioBuffer<float> audio(2, 480);
        juce::MidiBuffer midi;
        int notes = 0;
        head.info.setBpm(120.0); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
        head.info.setIsPlaying(false); p.processBlock(audio, midi);
        const double perBlock = 480.0 / 48000.0 * 2.0;
        for (int block = 0; block * perBlock < beats - 1.0e-6; ++block)
        {
            head.info.setIsPlaying(true); head.info.setPpqPosition(block * perBlock);
            midi.clear();
            p.processBlock(audio, midi);
            for (const auto m : midi) if (m.getMessage().isNoteOn()) ++notes;
        }
        head.info.setIsPlaying(false); midi.clear(); p.processBlock(audio, midi);
        return notes;
    }
};
}

