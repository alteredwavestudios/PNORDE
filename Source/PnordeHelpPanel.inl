// ============================================================================
// PnordeHelpPanel.inl - the ? window: every gesture of the mouse and the keyboard (v0.11.0)
// ============================================================================
// WHAT IT DOES
// v0.11.0: the "?" window. Every mouse and keyboard gesture on one page, and (v0.13.0)
// SHOW ME AROUND, the guide through the main window (PolyrhythmMIDIEditor::showGuide()).
// Included by PluginEditor.cpp. It changes nothing in your song.
//
// WHO USES IT
//   The ? button. The words come from showHelpPanel() in PluginEditor.cpp.
// HOW TO CHANGE IT
//   A new line: showHelpPanel(). The page finds its own size.
// ============================================================================
class PnordeHelpPanel final : public juce::Component
{
public:
    struct Row { juce::String keys, what; };            // keys: chips separated by '+'
    struct Group { juce::String title; std::vector<Row> rows; };
    PnordeHelpPanel(juce::Colour paperColour, juce::Colour inkColour, juce::Colour accentColour, std::vector<Group> content, std::function<void()> showAround = {})
        : paper(paperColour), ink(inkColour), accent(accentColour), groups(std::move(content))
    {
        around.setButtonText("SHOW ME AROUND"); around.setTooltip("Explains the main window, one part after the other.");
        around.setColour(juce::TextButton::buttonColourId, accent); around.setColour(juce::TextButton::textColourOffId, PnordeStyle::readableOn(accent, ink));
        around.setWantsKeyboardFocus(false); around.onClick = std::move(showAround);
        around.setBounds(608, 14, 192, 32);
        addChildComponent(around); around.setVisible(around.onClick != nullptr);
        setOpaque(true);
        setBufferedToImage(true);
        int height[2] {};
        for (size_t i = 0; i < groups.size(); ++i) height[i % 2] += groupHeight(groups[i]);
        setSize(820, 58 + juce::jmax(height[0], height[1]));
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(paper);
        g.setColour(accent); g.fillRect(20, 18, 4, 24);
        g.setColour(ink); g.setFont(font(19.0f, true));
        PnordeText::draw(g, "MOUSE + KEYBOARD", 34, 14, 400, 32, juce::Justification::centredLeft);
        int y[2] { 58, 58 };
        for (size_t i = 0; i < groups.size(); ++i)
        {
            const int column = static_cast<int>(i % 2), x = 20 + column * 396;
            const auto& group = groups[i];
            g.setColour(PnordeStyle::readableOn(paper, accent)); g.setFont(font(12.5f, true));
            PnordeText::draw(g, group.title, x, y[column], 370, 20, juce::Justification::centredLeft);
            g.setColour(accent.withAlpha(0.45f)); g.fillRect(x, y[column] + 21, 380, 1);
            int line = y[column] + 28;
            for (const auto& row : group.rows)
            {
                int at = x;
                for (const auto& key : juce::StringArray::fromTokens(row.keys, "+", ""))
                {
                    if (at > x)
                    {
                        g.setColour(ink.withAlpha(0.75f)); g.setFont(font(12.0f));
                        PnordeText::draw(g, "+", at, line, 12, 20, juce::Justification::centred);
                        at += 12;
                    }
                    const int w = 14 + juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(11.0f, true), key.trim()));
                    const auto chip = PnordeStyle::chamfer(juce::Rectangle<float>(float(at), float(line), float(w), 20.0f).reduced(0.5f), 4.0f);
                    g.setColour(paper.interpolatedWith(accent, 0.20f)); g.fillPath(chip);
                    g.setColour(accent.withAlpha(0.8f)); g.strokePath(chip, juce::PathStrokeType(1.0f));
                    g.setColour(ink); g.setFont(font(11.0f, true));
                    PnordeText::draw(g, key.trim(), at, line, w, 20, juce::Justification::centred);
                    at += w;
                }
                g.setColour(ink); g.setFont(font(12.0f));
                PnordeText::fitted(g, row.what, x + 176, line, 206, 20, juce::Justification::centredLeft, 1);
                line += rowHeight;
            }
            y[column] += groupHeight(group);
        }
    }
private:
    static constexpr int rowHeight = 25;
    static int groupHeight(const Group& group) { return 28 + static_cast<int>(group.rows.size()) * rowHeight + 14; }
    juce::Colour paper, ink, accent;
    std::vector<Group> groups;
    juce::TextButton around;
};
