// ============================================================================
// PnordeAskBox.h - v0.21.0 a short question inside a PNORDE window
// ============================================================================
// WHAT IT DOES
//   Darkens the window it lies in and asks one question with two or three buttons. Nothing behind it can be
//   clicked until it is answered. A click beside the box chooses the last button, which changes nothing.
//
// WHO USES IT
//   PnordeComposerPanel.inl and PnordeRhythmPanel.inl: "SEQ + PITCH hold notes of your own. Keep them?"
//   PnordeBassPanel.inl: "Move this bass line into SEQ + PITCH?"
//
// HOW IT WORKS
//   ask() makes the buttons and shows the box, a click hides it and then calls the function of that button.
//
// HOW TO CHANGE IT
//   The size of the box: box(). The colours come from the window (Look).
//
// BE CAREFUL
//   The last answer must always be the harmless one.
// ============================================================================
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PnordeFonts.h"
#include "PnordeStyle.h"
#include <functional>
#include <memory>
#include <vector>

class PnordeAskBox final : public juce::Component
{
public:
    struct Look { juce::Colour paper, ink, accent; };
    struct Answer { juce::String text; juce::Colour colour; std::function<void()> then; };
    void ask(juce::Component& window, const Look& wanted, const juce::String& question, const juce::String& explanation, std::vector<Answer> list)
    {
        look = wanted; title = question; words = explanation; answers = std::move(list); buttons.clear();
        for (size_t i = 0; i < answers.size(); ++i)
        {
            auto b = std::make_unique<juce::TextButton>(answers[i].text);
            b->setColour(juce::TextButton::buttonColourId, answers[i].colour); b->setColour(juce::TextButton::textColourOffId, PnordeStyle::readableOn(answers[i].colour, look.ink));
            b->setWantsKeyboardFocus(false);
            b->onClick = [this, i] { choose(i); };
            addAndMakeVisible(*b); buttons.push_back(std::move(b));
        }
        window.addAndMakeVisible(this); setBounds(window.getLocalBounds()); resized(); toFront(false); repaint();
    }
    bool open() const { return isVisible() && getParentComponent() != nullptr; }
    void choose(size_t i)
    {
        if (i >= answers.size()) return;
        const auto then = answers[i].then;               // the box may be asked again from inside
        setVisible(false);
        if (then) then();
    }
    juce::Rectangle<int> box() const { return getLocalBounds().withSizeKeepingCentre(juce::jmin(560, getWidth() - 30), 172); }
    void resized() override
    {
        auto row = box().reduced(18).removeFromBottom(32);
        // v0.23.0: a longer answer gets a wider button
        const auto weight = [](const juce::TextButton& b) { return juce::jmax(9, b.getButtonText().length() + 3); };
        int all = 0; for (auto& b : buttons) all += weight(*b);
        const int room = row.getWidth() - 8 * (static_cast<int>(buttons.size()) - 1);
        for (auto& b : buttons) { b->setBounds(row.removeFromLeft(room * weight(*b) / juce::jmax(1, all))); row.removeFromLeft(8); }
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colours::black.withAlpha(0.55f));
        const auto r = box().toFloat(); const auto shape = PnordeStyle::chamfer(r, 12.0f);
        g.setColour(look.paper); g.fillPath(shape); g.setColour(look.accent); g.strokePath(shape, juce::PathStrokeType(2.0f));
        auto text = box().reduced(18);
        g.setColour(look.ink); g.setFont(PnordeFonts::ui(18.0f, true));
        PnordeText::fitted(g, title, text.removeFromTop(26), juce::Justification::centredLeft, 1, 0.7f);
        g.setFont(PnordeFonts::ui(13.5f, false)); g.setColour(look.ink.withAlpha(0.9f));
        PnordeText::fitted(g, words, text.withTrimmedBottom(40).withTrimmedTop(4), juce::Justification::topLeft, 4, 0.85f);
    }
    void mouseDown(const juce::MouseEvent& e) override { if (!box().contains(e.getPosition()) && !answers.empty()) choose(answers.size() - 1); }
private:
    Look look; juce::String title, words; std::vector<Answer> answers; std::vector<std::unique_ptr<juce::TextButton>> buttons;
};
