// ============================================================================
// PnordeGuide.inl - v0.13.0 GUIDE: a window that explains itself
// ============================================================================
// Included once by PluginEditor.cpp (it uses that file's theme and fonts).
//
// WHAT IT DOES
//   Lies over a window like a sheet of glass. One part of the window stays bright and a
//   note next to it says what it is for and what to try. NEXT goes on to the next part, in
//   the order you would work in. Or click any numbered part: its note comes up at once.
//   A click beside everything, DONE or Esc puts the guide away. It changes nothing.
//
// WHO USES IT
//   The COMPOSITION window: GUIDE at the top right    (texts: PnordeComposerGuide.inl)
//   The main window: "?", then SHOW ME AROUND         (texts: PolyrhythmMIDIEditor::showGuide())
//
// HOW IT WORKS
//   `where` hands over the list of parts. It is asked again after every change of size, so
//   the notes always stand at the right place. A note looks for room by itself: below its
//   part, above it, beside it, and inside it when the part fills the whole window.
//   A part that is not in sight yet (v0.25.0: a lane further down) has a `bring`: it scrolls the window when its note
//   comes up. Then all the places are asked for again. Until then it has no frame and no number to click, only NEXT leads there.
//
// HOW TO CHANGE IT
//   another part or another text    in the two lists named above, nothing to do here
//   size of a note                  noteWidth; its height follows the text
//
// BE CAREFUL
//   The guide hides itself instead of being deleted: it may be in the middle of its own click.
//   The main window draws its lane names over everything inside it. There the guide has to be
//   drawn even later: drawLast() once, then paintLast() at the very end of the window's drawing.
// ============================================================================
class PnordeGuide final : public juce::Component
{
public:
    struct Stop
    {
        juce::Rectangle<int> area;                       // the part of the window
        juce::String title, text;                        // what it is, what it is for
        juce::String tryIt;                              // one thing to do right now, may be empty
        std::function<bool()> bring;                     // v0.25.0 brings the part into sight; true = the window has moved. May be empty
    };
    static constexpr int noteWidth = 332;

    // `usable`: a place that still takes clicks while the guide is open (the page tabs), may be empty.
    PnordeGuide(const ThemeDefinition& theme, std::function<std::vector<Stop>()> list, juce::Rectangle<int> usable = {})
        : palette(theme), where(std::move(list)), open(usable)
    {
        const auto prepare = [this](juce::TextButton& b, const juce::String& text, juce::Colour colour, std::function<void()> click)
        {
            addAndMakeVisible(b);
            b.setButtonText(text); b.onClick = std::move(click); b.setWantsKeyboardFocus(false);
            b.setColour(juce::TextButton::buttonColourId, colour); b.setColour(juce::TextButton::textColourOffId, PnordeStyle::readableOn(colour, palette.ink));
        };
        prepare(back, "BACK", palette.middle, [this] { show(current - 1); });
        prepare(next, "NEXT", palette.amber, [this] { if (current + 1 < static_cast<int>(stops.size())) show(current + 1); else finish(); });
        prepare(done, "X", palette.coral, [this] { finish(); });
        setWantsKeyboardFocus(true);
        stops = where();
    }
    std::function<void()> onClose;

    // Which note is up, and all of them (for tests).
    int now() const noexcept { return current; }
    const std::vector<Stop>& all() const noexcept { return stops; }
    juce::Rectangle<int> noteBounds() const noexcept { return note; }

    // Another page: other parts, from the first one on.
    void startAgain() { stops = where(); show(0); }
    // Brings up one note.
    void show(int which)
    {
        if (stops.empty()) { finish(); return; }
        current = juce::jlimit(0, static_cast<int>(stops.size()) - 1, which);
        if (const auto bring = stops[static_cast<size_t>(current)].bring; bring && bring())
        {   // the window has moved, so every part is somewhere else now
            auto moved = where();
            if (moved.size() == stops.size()) stops = std::move(moved);
        }
        layOut();
        // v0.24.0: the frame glides to the next part
        const auto goal = stops[static_cast<size_t>(current)].area.toFloat();
        const auto from = frame;
        auto* motion = PnordeMoves::of(*this);
        if (motion == nullptr || !motion->on || from.isEmpty() || !isShowing()) frame = goal;
        else if (from != goal)
        {
            const int mine = ++glide;
            motion->run(*this, 260, [this, from, goal, mine](float t)
            {
                if (mine != glide) return;
                const float e = PnordeCurve::glide().at(t);
                const auto on = [e](float a, float b) { return a + (b - a) * e; };
                frame = t >= 1.0f ? goal : juce::Rectangle<float>(on(from.getX(), goal.getX()), on(from.getY(), goal.getY()), on(from.getWidth(), goal.getWidth()), on(from.getHeight(), goal.getHeight()));
                repaint();
            });
        }
        repaint();
    }
    void finish() { setVisible(false); if (onClose) onClose(); }

    void resized() override { stops = where(); show(current); }
    bool hitTest(int x, int y) override { return note.contains(x, y) || !open.contains(x, y); }

    void drawLast() { last = true; }
    void paintLast(juce::Graphics& g) { if (g.isClipEmpty()) return; drawing = true; paintEntireComponent(g, false); drawing = false; }

    void paint(juce::Graphics& g) override
    {
        if (stops.empty() || (last && !drawing)) return;
        const auto& here = stops[static_cast<size_t>(current)];
        {   // everything but the part we talk about steps back
            const juce::Graphics::ScopedSaveState keep(g);
            g.excludeClipRegion(frame.toNearestInt()); if (!open.isEmpty()) g.excludeClipRegion(open);
            g.setColour(palette.paper.withAlpha(0.66f)); g.fillRect(getLocalBounds());
        }
        for (int i = 0; i < static_cast<int>(stops.size()); ++i)
        {
            if (i == current || stops[static_cast<size_t>(i)].area.isEmpty()) continue;
            const auto r = stops[static_cast<size_t>(i)].area.toFloat();
            const bool lit = i == hot;
            g.setColour(palette.teal.withAlpha(lit ? 1.0f : 0.45f)); g.drawRect(r, lit ? 2.0f : 1.0f);
            badge(g, r.getTopLeft(), i, lit ? palette.teal : over(palette.teal, 0.55f), 11.0f);
        }
        const auto r = frame.expanded(2.0f);
        g.setColour(palette.amber.withAlpha(0.30f)); g.drawRect(r.expanded(3.0f), 4.0f);
        g.setColour(palette.amber); g.drawRect(r, 2.4f);
        paintNote(g, here);
        badge(g, r.getTopLeft(), current, palette.amber, 13.0f);
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        const int i = note.contains(e.getPosition()) ? -1 : stopAt(e.getPosition());
        setMouseCursor(i >= 0 && i != current ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        if (i != hot) { hot = i; repaint(); }
    }
    void mouseExit(const juce::MouseEvent&) override { if (hot >= 0) { hot = -1; repaint(); } }
    void mouseDown(const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (note.contains(e.getPosition())) return;
        if (const int i = stopAt(e.getPosition()); i >= 0) show(i); else finish();
    }
    bool keyPressed(const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { finish(); return true; }
        if (k == juce::KeyPress::rightKey || k == juce::KeyPress::returnKey) { next.onClick(); return true; }
        if (k == juce::KeyPress::leftKey) { show(current - 1); return true; }
        return false;                                    // the space bar stays with your DAW
    }

private:
    juce::Colour over(juce::Colour tint, float amount) const { return palette.paper.interpolatedWith(tint, amount); }
    // The smallest part under this point: a button inside a bigger part wins.
    int stopAt(juce::Point<int> p) const
    {
        int best = -1, size = 0;
        for (int i = 0; i < static_cast<int>(stops.size()); ++i)
        {
            const auto& a = stops[static_cast<size_t>(i)].area;
            if (a.contains(p) && (best < 0 || a.getWidth() * a.getHeight() < size)) { best = i; size = a.getWidth() * a.getHeight(); }
        }
        return best;
    }
    // The text of a note, broken into lines. Done once per note: `laid` is what gets drawn.
    juce::TextLayout words(const Stop& s) const
    {
        juce::AttributedString text;
        text.append(s.text, font(14.0f), palette.ink);
        if (s.tryIt.isNotEmpty())
        {
            text.append("\nTRY   ", font(12.5f, true), PnordeStyle::readableOn(palette.paper, palette.amber));
            text.append(s.tryIt, font(14.0f, true), palette.ink);
        }
        text.setLineSpacing(2.5f);
        juce::TextLayout layout;
        layout.createLayout(text, static_cast<float>(noteWidth) - 32.0f);
        return layout;
    }
    // Finds room for the note and puts the buttons into it.
    void layOut()
    {
        const auto& s = stops[static_cast<size_t>(current)];
        const auto room = getLocalBounds().reduced(8);
        laid = words(s);
        const int w = juce::jmin(noteWidth, room.getWidth()), h = juce::jmin(room.getHeight(), 46 + juce::roundToInt(laid.getHeight()) + 50), gap = 16;
        const auto& a = s.area;
        const int x = juce::jlimit(room.getX(), room.getRight() - w, a.getCentreX() - w / 2), y = juce::jlimit(room.getY(), room.getBottom() - h, a.getCentreY() - h / 2);
        // Not over the page tabs if there is another place.
        const juce::Rectangle<int> tries[] { { x, a.getBottom() + gap, w, h }, { x, a.getY() - gap - h, w, h }, { a.getRight() + gap, y, w, h }, { a.getX() - gap - w, y, w, h } };
        note = { x, y, w, h };
        bool found = false;
        for (const bool strict : { true, false })
            for (const auto& t : tries) if (!found && room.contains(t) && !(strict && t.intersects(open))) { note = t; found = true; }
        auto bottom = note.reduced(14, 10).removeFromBottom(28);
        next.setButtonText(current + 1 < static_cast<int>(stops.size()) ? "NEXT" : "DONE");
        next.setBounds(bottom.removeFromRight(92)); bottom.removeFromRight(8);
        back.setBounds(bottom.removeFromRight(72)); back.setVisible(current > 0);
        done.setBounds(note.getRight() - 38, note.getY() + 10, 26, 24);
    }
    void paintNote(juce::Graphics& g, const Stop& s) const
    {
        const auto r = note.toFloat();
        if (!note.intersects(s.area))
        {   // the thread from the note to its part
            const bool side = note.getX() >= s.area.getRight() || note.getRight() <= s.area.getX();
            const float ay = juce::jlimit(r.getY() + 16.0f, r.getBottom() - 16.0f, static_cast<float>(s.area.getCentreY())), ax = juce::jlimit(r.getX() + 16.0f, r.getRight() - 16.0f, static_cast<float>(s.area.getCentreX()));
            const juce::Line<float> thread = side ? juce::Line<float>(note.getX() >= s.area.getRight() ? r.getX() : r.getRight(), ay, static_cast<float>(note.getX() >= s.area.getRight() ? s.area.getRight() : s.area.getX()), ay)
                                                  : juce::Line<float>(ax, note.getY() >= s.area.getBottom() ? r.getY() : r.getBottom(), ax, static_cast<float>(note.getY() >= s.area.getBottom() ? s.area.getBottom() : s.area.getY()));
            g.setColour(palette.amber); g.drawLine(thread, 3.0f);
        }
        g.setColour(juce::Colours::black.withAlpha(0.32f)); g.fillPath(PnordeStyle::chamfer(r.translated(4.0f, 6.0f), 11.0f));
        const auto shape = PnordeStyle::chamfer(r, 11.0f);
        g.setColour(palette.paper); g.fillPath(shape);
        g.setColour(palette.amber); g.strokePath(shape, juce::PathStrokeType(2.0f));
        auto head = note.reduced(16, 10).removeFromTop(26);
        head.removeFromRight(30);
        g.setColour(palette.ink); g.setFont(font(17.0f, true));
        PnordeText::fitted(g, s.title, head, juce::Justification::centredLeft, 1, 0.7f);
        laid.draw(g, note.reduced(16, 0).withTrimmedTop(42).withTrimmedBottom(44).toFloat());
        g.setColour(palette.ink.withAlpha(0.75f)); g.setFont(font(12.0f));
        PnordeText::draw(g, juce::String(current + 1) + " of " + juce::String(static_cast<int>(stops.size())), note.getX() + 16, note.getBottom() - 38, 90, 28, juce::Justification::centredLeft);
    }
    // The number of a part.
    void badge(juce::Graphics& g, juce::Point<float> at, int number, juce::Colour colour, float size) const
    {
        // It hangs over the corner, so that it hides nothing of what is written inside.
        const auto r = juce::Rectangle<float>(size * 1.9f, size * 1.6f).withCentre(at.translated(-size * 0.40f, -size * 0.28f)).constrainedWithin(getLocalBounds().toFloat());
        const auto shape = PnordeStyle::chamfer(r, 4.0f);
        g.setColour(colour); g.fillPath(shape);
        g.setColour(PnordeStyle::readableOn(colour, palette.ink)); g.setFont(font(size, true));
        PnordeText::draw(g, juce::String(number + 1), r, juce::Justification::centred);
    }

    const ThemeDefinition palette;
    std::function<std::vector<Stop>()> where;
    juce::Rectangle<int> open, note;
    std::vector<Stop> stops;
    juce::TextLayout laid;
    int current = 0, hot = -1, glide = 0;
    juce::Rectangle<float> frame;                        // around the part we talk about; it glides
    bool last = false, drawing = false;
    juce::TextButton back, next, done;
};
