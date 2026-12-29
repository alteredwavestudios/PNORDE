// ============================================================================
// PnordeAccessPanel.inl - v0.23.1 the window ACCESSIBILITY
// ============================================================================
// WHAT IT DOES
//   Five cards with a switch each, and beside them an example that changes at once: a staff, the colours of the lanes,
//   and small text. What each switch changes stands in PnordeAccess.h.
// WHO USES IT
//   PolyrhythmMIDIEditor::showAccessPanel() (gear > Accessibility).
// HOW IT WORKS
//   A click calls onWish(). The main window keeps the wish, changes itself, and calls refresh().
// HOW TO CHANGE IT
//   One more switch: see PnordeAccess.h, then add its words to `words` here.
// BE CAREFUL
//   The colours of the theme can change while this window is open, so `palette` is a reference, not a copy.
// ============================================================================
class PnordeAccessCard final : public juce::Button
{
public:
    PnordeAccessCard(const ThemeDefinition& t, const char* name, const char* about) : juce::Button({}), palette(t), words(about) { setButtonText(name); setClickingTogglesState(false); }
    void paintButton(juce::Graphics& g, bool over, bool) override
    {
        const bool on = getToggleState();
        const auto r = getLocalBounds().toFloat().reduced(1.5f);
        const auto body = palette.paper.interpolatedWith(on ? palette.teal : palette.middle, on ? 0.24f : over ? 0.60f : 0.34f);
        const auto shape = PnordeStyle::chamfer(r, 9.0f);
        g.setColour(body); g.fillPath(shape);
        g.setColour(on ? palette.teal : palette.ink.withAlpha(over ? 0.75f : 0.40f)); g.strokePath(shape, juce::PathStrokeType(on ? 2.2f : 1.2f));
        const auto ink = PnordeStyle::readableOn(body, palette.ink);
        const auto led = juce::Rectangle<float>(16.0f, r.getCentreY() - 9.0f, 18.0f, 18.0f);
        g.setColour(ink); g.drawRect(led, 1.6f);
        if (on) g.fillRect(led.reduced(4.0f));
        g.setFont(font(14.5f, true)); PnordeText::draw(g, getButtonText(), 48, 6, getWidth() - 100, 21, juce::Justification::centredLeft);
        PnordeText::draw(g, on ? "ON" : "OFF", getWidth() - 50, 6, 36, 21, juce::Justification::centredRight);
        g.setFont(font(12.0f)); PnordeText::fitted(g, words, 48, 27, getWidth() - 62, 32, juce::Justification::topLeft, 2);
    }
private:
    const ThemeDefinition& palette;
    juce::String words;
};

class PnordeAccessPanel final : public juce::Component
{
public:
    std::function<void()> onClose;
    std::function<void(const PnordeAccess::Wishes&)> onWish;
    // The switches for easier reading. The words are in this table.
    explicit PnordeAccessPanel(const ThemeDefinition& theme) : palette(theme)
    {
        static const std::pair<const char*, const char*> words[] {
            { "COLOUR BY LETTER", "Every line, space and note of the sheet music gets the colour of its letter. Keys and strings, too." },
            { "COLOUR-BLIND FRIENDLY", "Eight colours that are easy to tell apart, whichever colours your eyes mix up. Works in every theme." },
            { "STRONG CONTRAST", "Darker or lighter backgrounds, so letters and lines stand out." },
            { "BIGGER TEXT", "All text grows as far as it fits. For bigger buttons as well: gear > Interface size." },
            { "CALM", "Nothing flashes, pulses or glides. You still see which step plays." } };
        for (size_t i = 0; i < PnordeAccess::keys.size(); ++i)
        {
            auto& card = cards.emplace_back(std::make_unique<PnordeAccessCard>(palette, words[i].first, words[i].second));
            card->setTitle(juce::String(words[i].first) + ". " + words[i].second);
            card->onClick = [this, i]
            { auto w = PnordeAccess::now(); auto& it = w.*PnordeAccess::keys[i].wish; it = !it; if (onWish) onWish(w); refresh(); };
            addAndMakeVisible(*card);
        }
        for (auto* b : { &none, &close, &closeX }) addAndMakeVisible(b);
        none.setButtonText("ALL OFF"); none.setTooltip("PNORDE as it always was.");
        none.onClick = [this] { if (onWish) onWish({}); refresh(); };
        close.setButtonText("CLOSE"); closeX.setButtonText("X");
        close.onClick = closeX.onClick = [this] { if (onClose) onClose(); };
        setSize(820, 482);
        refresh();
    }
    void refresh()
    {
        for (size_t i = 0; i < cards.size(); ++i) cards[i]->setToggleState(PnordeAccess::now().*PnordeAccess::keys[i].wish, juce::dontSendNotification);
        none.setEnabled(PnordeAccess::now() != PnordeAccess::Wishes {});
        for (auto* b : { &none, &close }) { b->setColour(juce::TextButton::buttonColourId, palette.middle); b->setColour(juce::TextButton::textColourOffId, palette.ink); }
        closeX.setColour(juce::TextButton::buttonColourId, palette.coral.brighter(0.2f)); closeX.setColour(juce::TextButton::textColourOffId, palette.coral.contrasting(1.0f));
        repaint();
    }
    void resized() override
    {
        for (size_t i = 0; i < cards.size(); ++i) cards[i]->setBounds(28, 84 + static_cast<int>(i) * 70, 420, 63);
        closeX.setBounds(772, 19, 32, 30); none.setBounds(28, 440, 130, 27); close.setBounds(684, 440, 108, 27);
    }
    void paint(juce::Graphics& g) override
    {
        const auto frame = getLocalBounds().toFloat().reduced(2.0f);
        g.setColour(palette.paper); g.fillRoundedRectangle(frame, 14.0f);
        g.setColour(palette.teal); g.drawRoundedRectangle(frame, 14.0f, 2.0f);
        g.fillRoundedRectangle(19, 19, 5, 33, 2);
        g.setColour(palette.ink); g.setFont(font(21, true));
        PnordeText::draw(g, "ACCESSIBILITY", 35, 18, 400, 32, juce::Justification::centredLeft);
        g.setFont(font(12)); PnordeText::fitted(g, "Click what helps you. It stays on this computer, for every song, and never changes the music.", 35, 49, 720, 22, juce::Justification::centredLeft, 1);
        const auto box = juce::Rectangle<float>(466.0f, 84.0f, 326.0f, 343.0f);
        g.setColour(palette.paper.interpolatedWith(palette.middle, 0.20f)); g.fillRoundedRectangle(box, 6.0f);
        g.setColour(palette.ink.withAlpha(0.35f)); g.drawRoundedRectangle(box, 6.0f, 1.0f);
        const auto title = [&](const char* text, int y) { g.setColour(palette.ink); g.setFont(font(12, true)); PnordeText::draw(g, text, 482, y, 290, 18, juce::Justification::centredLeft); };
        title("SHEET MUSIC", 92);
        PnordeSheetMusic::example(g, { 482.0f, 112.0f, 296.0f, 132.0f }, palette.ink);
        title("YOUR LANES", 252);
        const auto colours = pnordeNormalLaneColours(palette);
        static const char* const lanes[] { "SEQ", "PITCH", "VEL", "GATE", "OCT", "SLIDE", "TOUCH", "MACRO" };
        for (int i = 0; i < 8; ++i)
        {
            const auto cell = juce::Rectangle<float>(482.0f + static_cast<float>(i % 4) * 74.5f, 274.0f + static_cast<float>(i / 4) * 34.0f, 70.0f, 29.0f);
            const auto colour = colours[static_cast<size_t>(i)];
            g.setColour(colour); g.fillRoundedRectangle(cell, 3.0f);
            g.setColour(PnordeStyle::readableOn(colour, palette.ink)); g.setFont(font(11, true)); PnordeText::draw(g, lanes[i], cell, juce::Justification::centred);
        }
        title("SMALL TEXT", 350);
        g.setColour(palette.ink.withAlpha(0.75f)); g.setFont(font(10.5f));
        PnordeText::fitted(g, "Small text like this appears in many PNORDE windows. Can you read it easily?", 482, 370, 296, 46, juce::Justification::topLeft, 3);
    }
private:
    const ThemeDefinition& palette;
    std::vector<std::unique_ptr<PnordeAccessCard>> cards;
    juce::TextButton none, close, closeX;
};
