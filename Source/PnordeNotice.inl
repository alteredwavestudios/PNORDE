// ============================================================================
// PnordeNotice.inl - v0.13.1: a message you must not miss
// ============================================================================
// Included once by PluginEditor.cpp (it uses that file's theme and fonts).
//
// WHAT IT DOES
//   A card in the middle of the window; everything behind it steps back and takes no clicks. It
//   says in plain words what happened, what is safe, and what you can do now.
//   A message with `mustChoose` stays until one of its buttons is used. The others go away with
//   OK, Esc, or a click beside the card.
//
// WHO USES IT
//   PolyrhythmMIDIEditor::showSongWarning()   a song PNORDE could not read (PnordeSongRescue.h)
//   PolyrhythmMIDIEditor::say()               small messages: a preset, a Quick Program, a file
//
// HOW TO CHANGE IT
//   the words          in PluginEditor.cpp under MESSAGES, nothing to do here
//   size of the card   cardWidth; the height follows the words
//
// BE CAREFUL
//   The main window draws its lane names over everything inside it. So the card is drawn last of
//   all: paintLast() at the very end of the window's drawing.
//   A button may close its own message or put another one in its place. That is why a click does
//   its work a moment later, when the button is finished with it.
// ============================================================================
struct PnordeMessage
{
    struct Way { juce::String name, text; };
    struct Choice { juce::String name; std::function<void()> click; bool strong = false; };
    juce::String title, text;                            // the headline, and what happened
    juce::String safeName, safe;                         // what is safe (in a box of its own), may be empty
    std::vector<Way> ways;                               // what you can do now, numbered
    std::vector<Choice> choices;                         // the buttons, from left to right
    bool mustChoose = false;                             // true = stays until one of them is used. false = there is an OK, too
    bool good = false;                                   // good news: a tick instead of the warning triangle
};

class PnordeNotice final : public juce::Component
{
public:
    static constexpr int cardWidth = 620, edge = 28;

    // A small message inside the window. It goes away by itself, unless it is important.
    PnordeNotice(const ThemeDefinition& theme, PnordeMessage words) : palette(theme), message(std::move(words))
    {
        const juce::Component::SafePointer<PnordeNotice> safe(this);
        if (!message.mustChoose) message.choices.push_back({ "OK", [safe] { if (safe != nullptr) safe->finish(); }, true });
        for (const auto& choice : message.choices)
        {
            auto* b = buttons.add(new juce::TextButton(choice.name));
            addAndMakeVisible(b);
            b->setWantsKeyboardFocus(false);
            b->onClick = [click = choice.click] { juce::MessageManager::callAsync([click] { if (click) click(); }); };
        }
        setWantsKeyboardFocus(true);
        setTitle(message.title);                         // for screen readers
        setDescription(message.text + " " + message.safe);
        setTheme(theme);
    }
    std::function<void()> onClose;

    bool mustChoose() const noexcept { return message.mustChoose; }
    const PnordeMessage& words() const noexcept { return message; }
    void finish() { setVisible(false); if (onClose) onClose(); }
    void setTheme(const ThemeDefinition& theme)
    {
        palette = theme;
        for (int i = 0; i < buttons.size(); ++i)
        {
            const auto colour = message.choices[static_cast<size_t>(i)].strong ? palette.amber : palette.middle;
            buttons[i]->setColour(juce::TextButton::buttonColourId, colour);
            buttons[i]->setColour(juce::TextButton::textColourOffId, PnordeStyle::readableOn(colour, palette.ink));
        }
        layOut();
        repaint();
    }

    // For tests: where the card is, and whether every word and button has room on it.
    juce::Rectangle<int> cardBounds() const noexcept { return card; }
    bool everythingFits() const
    {
        const auto inside = card.reduced(edge - 8, 10);
        for (const auto& p : pieces)
        {
            if (!inside.toFloat().contains(p.at) || p.words.getHeight() > p.at.getHeight() + 0.5f) return false;
            for (const auto& line : p.words) if (line.getLineBoundsX().getEnd() > p.at.getWidth() + 1.0f) return false;
        }
        for (auto* b : buttons) if (!inside.contains(b->getBounds())) return false;
        return getLocalBounds().contains(card);
    }

    void resized() override { layOut(); }
    void paintLast(juce::Graphics& g) { if (g.isClipEmpty()) return; drawing = true; paintEntireComponent(g, false); drawing = false; }

    void paint(juce::Graphics& g) override
    {
        if (!drawing) return;
        const auto signal = message.mustChoose ? palette.coral : message.good ? palette.teal : palette.amber;
        g.setColour(palette.paper.withAlpha(0.80f)); g.fillRect(getLocalBounds());
        const auto r = card.toFloat();
        g.setColour(juce::Colours::black.withAlpha(0.34f)); g.fillPath(PnordeStyle::chamfer(r.translated(5.0f, 8.0f), 14.0f));
        const auto shape = PnordeStyle::chamfer(r, 14.0f);
        g.setColour(palette.paper); g.fillPath(shape);
        g.setColour(signal); g.strokePath(shape, juce::PathStrokeType(2.4f));
        if (message.good)
        {   // good news: a tick in a cut-off square
            const auto box = PnordeStyle::chamfer(signAt.withSizeKeepingCentre(signAt.getHeight(), signAt.getHeight()), 7.0f);
            g.setColour(palette.teal); g.fillPath(box);
            juce::Path tick;
            tick.startNewSubPath(signAt.getCentreX() - 7.5f, signAt.getCentreY() + 0.5f); tick.lineTo(signAt.getCentreX() - 2.0f, signAt.getCentreY() + 6.0f); tick.lineTo(signAt.getCentreX() + 8.0f, signAt.getCentreY() - 6.5f);
            g.setColour(PnordeStyle::readableOn(palette.teal, palette.ink)); g.strokePath(tick, juce::PathStrokeType(3.2f, juce::PathStrokeType::mitered));
        }
        else
        {   // the sign: a triangle with an exclamation mark
            juce::Path sign;
            sign.addTriangle(signAt.getCentreX(), signAt.getY(), signAt.getRight(), signAt.getBottom(), signAt.getX(), signAt.getBottom());
            g.setColour(signal); g.fillPath(sign); g.strokePath(sign, juce::PathStrokeType(3.0f, juce::PathStrokeType::mitered));
            g.setColour(PnordeStyle::readableOn(signal, palette.ink));
            g.fillRect(signAt.getCentreX() - 1.6f, signAt.getY() + 10.0f, 3.2f, 10.0f);
            g.fillRect(signAt.getCentreX() - 1.6f, signAt.getY() + 22.5f, 3.2f, 3.4f);
        }
        if (!safeBox.isEmpty())
        {
            const auto box = PnordeStyle::chamfer(safeBox, 8.0f);
            g.setColour(palette.paper.interpolatedWith(palette.teal, 0.18f)); g.fillPath(box);
            g.setColour(palette.teal); g.strokePath(box, juce::PathStrokeType(1.4f));
            juce::Path tick;
            const float x = safeBox.getX() + 15.0f, y = safeBox.getY() + 21.0f;
            tick.startNewSubPath(x, y); tick.lineTo(x + 6.0f, y + 6.5f); tick.lineTo(x + 17.0f, y - 7.0f);
            g.setColour(PnordeStyle::readableOn(palette.paper.interpolatedWith(palette.teal, 0.18f), palette.teal)); g.strokePath(tick, juce::PathStrokeType(3.2f));
        }
        for (size_t i = 0; i < numbers.size(); ++i)
        {
            g.setColour(palette.amber); g.fillPath(PnordeStyle::chamfer(numbers[i], 4.0f));
            g.setColour(PnordeStyle::readableOn(palette.amber, palette.ink)); g.setFont(font(13.0f, true));
            PnordeText::draw(g, juce::String(static_cast<int>(i) + 1), numbers[i], juce::Justification::centred);
        }
        for (const auto& p : pieces) p.words.draw(g, p.at);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (!message.mustChoose && !card.contains(e.getPosition())) finish();
    }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}   // nothing scrolls behind the card
    bool keyPressed(const juce::KeyPress& k) override
    {
        if (message.mustChoose || (k != juce::KeyPress::escapeKey && k != juce::KeyPress::returnKey)) return false;   // the space bar stays with your DAW
        finish();
        return true;
    }

private:
    struct Piece { juce::TextLayout words; juce::Rectangle<float> at; };

    // Some words with an optional bold line above them, broken into lines.
    juce::TextLayout broken(const juce::String& name, float nameSize, const juce::String& text, float textSize, float width) const
    {
        juce::AttributedString all;
        all.setLineSpacing(2.5f);
        if (name.isNotEmpty()) all.append(name + (text.isNotEmpty() ? "\n" : ""), font(nameSize, true), palette.ink);
        if (text.isNotEmpty()) all.append(text, font(textSize), palette.ink);
        juce::TextLayout layout;
        layout.createLayout(all, width);
        return layout;
    }
    // From top to bottom: every piece gets the height its words need, then the card goes to the middle.
    void layOut()
    {
        pieces.clear(); numbers.clear(); safeBox = {};
        const float left = static_cast<float>(edge), width = static_cast<float>(cardWidth - 2 * edge);
        float y = 26.0f;
        const auto put = [this, &y](juce::TextLayout words, float x, float w)
        {
            const float h = std::ceil(words.getHeight());
            pieces.push_back({ std::move(words), { x, y, w, h } });
            y += h;
        };
        signAt = { left + 2.0f, y - 2.0f, 34.0f, 30.0f };
        put(broken(message.title, 21.0f, {}, 0.0f, width - 50.0f), left + 50.0f, width - 50.0f);
        y = juce::jmax(y, signAt.getBottom()) + 14.0f;
        put(broken({}, 0.0f, message.text, 15.0f, width), left, width);
        if (message.safe.isNotEmpty())
        {
            y += 16.0f;
            const float top = y;
            y += 11.0f;
            put(broken(message.safeName, 14.0f, message.safe, 14.5f, width - 62.0f), left + 46.0f, width - 62.0f);
            y += 11.0f;
            safeBox = { left, top, width, y - top };
        }
        for (const auto& way : message.ways)
        {
            y += 15.0f;
            numbers.push_back({ left, y, 26.0f, 22.0f });
            put(broken(way.name, 14.0f, way.text, 14.5f, width - 46.0f), left + 46.0f, width - 46.0f);
        }
        y += 20.0f;
        const int buttonTop = juce::roundToInt(y);
        const int height = buttonTop + 34 + 22;
        card = getLocalBounds().withSizeKeepingCentre(juce::jmin(cardWidth, getWidth()), height);
        const auto by = card.getPosition().toFloat();
        for (auto& p : pieces) p.at += by;
        for (auto& n : numbers) n += by;
        if (!safeBox.isEmpty()) safeBox += by;
        signAt += by;
        int right = card.getRight() - edge;
        for (int i = buttons.size(); --i >= 0;)
        {
            const int w = juce::jmax(104, 40 + juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(14.0f, true), buttons[i]->getButtonText())));
            buttons[i]->setBounds(right - w, card.getY() + buttonTop, w, 34);
            right -= w + 10;
        }
    }

    ThemeDefinition palette;
    PnordeMessage message;
    juce::OwnedArray<juce::TextButton> buttons;
    std::vector<Piece> pieces;
    std::vector<juce::Rectangle<float>> numbers;
    juce::Rectangle<float> safeBox, signAt;
    juce::Rectangle<int> card;
    bool drawing = false;
};
