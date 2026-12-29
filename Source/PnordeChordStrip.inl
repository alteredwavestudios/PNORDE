// ============================================================================
// PnordeChordStrip.inl - v0.14.0 the little strip with the arrows of a chord
// ============================================================================
// Included once by PluginEditor.cpp (it uses that file's theme and fonts).
//
// WHAT IT DOES
//   Rest the mouse on a chord and a small strip opens above it:
//     SEMITONE  < >    SCALE  < >    OCTAVE  down up    SHAPE  SMOOTH / SAME SHAPE
//   It only draws and says which arrow was clicked. What the arrows do to a chord is in
//   PnordeChordArrows.h.
//
// WHO USES IT
//   The CHORD lane (PnordeLaneArrows.inl) and the chord blocks of COMPOSITION
//   (PnordeComposerPanel.inl).
//   v0.18.0: PnordeArrows draws one such arrow. The strum cards (PnordeComposerCards.inl) use it, too, and
//   PnordeArrowButton is an arrow that stands alone (WHOLE SONG, PnordeComposerShift.inl).
//
// HOW IT WORKS
//   offer()  the mouse is on this chord: the strip opens after a short rest
//   leave()  the mouse is on no chord: it closes, unless the mouse went onto the strip itself
//
// HOW TO CHANGE IT
//   how long to wait    openAfter, moveAfter, closeAfter (milliseconds)
//   another button      Button + boxOf() + paint() + getTooltip() + mouseUp()
// ============================================================================
struct PnordeArrows
{
    enum Way { left = 0, right, down, up };
    static void paint(juce::Graphics& g, const ThemeDefinition& palette, juce::Rectangle<float> r, int way, bool hot, float strength = 1.0f)
    {
        const auto face = palette.paper.interpolatedWith(palette.amber, hot ? 0.80f : 0.22f);
        g.setColour(face.withMultipliedAlpha(strength)); g.fillRect(r);
        g.setColour(palette.amber.withAlpha((hot ? 1.0f : 0.65f) * strength)); g.drawRect(r, 1.0f);
        g.setColour(PnordeStyle::readableOn(face, palette.ink).withMultipliedAlpha(strength));
        // left / right for the steps, down / up for the octave; smaller where there is little room
        const auto c = r.getCentre(); const float d = way == left || way == down ? -1.0f : 1.0f, k = juce::jmin(1.0f, r.getWidth() / 22.0f, r.getHeight() / 20.0f);
        juce::Path arrow;
        if (way == down || way == up) arrow.addTriangle(c.x, c.y - 5.0f * d * k, c.x - 6.0f * k, c.y + 4.0f * d * k, c.x + 6.0f * k, c.y + 4.0f * d * k);
        else arrow.addTriangle(c.x + 5.0f * d * k, c.y, c.x - 4.0f * d * k, c.y - 6.0f * k, c.x - 4.0f * d * k, c.y + 6.0f * k);
        g.fillPath(arrow);
    }
};
// One arrow as a button.
class PnordeArrowButton final : public juce::Button
{
public:
    PnordeArrowButton(const ThemeDefinition& theme, int way) : juce::Button(juce::String()), palette(theme), points(way) { setWantsKeyboardFocus(false); setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void paintButton(juce::Graphics& g, bool over, bool pressed) override { PnordeArrows::paint(g, palette, getLocalBounds().toFloat(), points, isEnabled() && (over || pressed), isEnabled() ? 1.0f : 0.35f); }
private:
    const ThemeDefinition palette;
    const int points;
};

// v0.25.2: UNDO and REDO of the COMPOSITION and the RHYTHM window: a curved arrow and the word. Bright while there is
// something to take back.
class PnordeUndoButton final : public juce::TextButton
{
public:
    PnordeUndoButton(const ThemeDefinition& theme, bool forward) : palette(theme), redo(forward) { setWantsKeyboardFocus(false); setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void paintButton(juce::Graphics& g, bool over, bool pressed) override
    {
        const auto r = getLocalBounds().toFloat().reduced(0.8f);
        const bool on = isEnabled();
        const auto face = palette.paper.interpolatedWith(on ? palette.amber : palette.middle, !on ? 0.30f : over || pressed ? 1.0f : 0.72f);
        const auto shape = PnordeStyle::chamfer(r, 6.0f), ink = PnordeStyle::chamfer(r, 6.0f);
        g.setColour(face); g.fillPath(shape);
        g.setColour(on ? palette.amber : palette.middle); g.strokePath(ink, juce::PathStrokeType(1.2f));
        g.setColour(PnordeStyle::readableOn(face, palette.ink).withAlpha(on ? 1.0f : 0.42f));
        // the arrow: a hook that comes back over the top. REDO is its mirror image, on the other side of the word
        juce::Path hook, head;
        hook.startNewSubPath(-4.0f, -2.0f); hook.lineTo(1.5f, -2.0f); hook.cubicTo(6.0f, -2.0f, 6.0f, 4.5f, 1.5f, 4.5f); hook.lineTo(-1.5f, 4.5f);
        head.addTriangle(-7.0f, -2.0f, -2.6f, -5.6f, -2.6f, 1.6f);
        const float side = redo ? -1.0f : 1.0f;
        const auto place = juce::AffineTransform::scale(side, 1.0f).translated(redo ? r.getRight() - 11.0f : r.getX() + 11.0f, r.getCentreY() - 0.6f);
        g.strokePath(hook, juce::PathStrokeType(1.8f), place); g.fillPath(head, place);
        g.setFont(font(10.5f, true));
        PnordeText::fitted(g, getButtonText(), (redo ? r.withTrimmedRight(19.0f).withTrimmedLeft(3.0f) : r.withTrimmedLeft(19.0f).withTrimmedRight(3.0f)).toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }
private:
    const ThemeDefinition palette;
    const bool redo;
};

class PnordeChordStrip final : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    static constexpr int wide = 388, high = 47, openAfter = 300, moveAfter = 170, closeAfter = 420;
    enum Button { none = -1, semitoneDown = 0, semitoneUp, scaleDown, scaleUp, octaveDown, octaveUp, shape, buttonCount };

    std::function<void(int place, int kind, int by)> onMove;     // kind: PnordeChordArrows::Kind, by: 1 up, -1 down
    std::function<void(bool same)> onShape;                      // the SMOOTH / SAME SHAPE switch was clicked

    explicit PnordeChordStrip(const ThemeDefinition& theme) : palette(theme) { setVisible(false); }
    ~PnordeChordStrip() override { stopTimer(); }

    // The mouse is on chord `place`; `anchor` = where it is in the window around the strip.
    // `room` = where the strip may be.
    // `second` = the same chord written the other way, small below it: Dm7 and ii7 (v0.25.0).
    void offer(int place, juce::Rectangle<int> anchor, const juce::String& text, juce::Rectangle<int> room, const juce::String& second = {})
    {
        if (isVisible() && place == shownPlace && anchor == shownAnchor) { wanted = -1; stopTimer(); setLabel(text, second); return; }
        if (wanted == place && anchor == wantedAnchor) return;                       // already waiting for it
        wanted = place; wantedAnchor = anchor; wantedLabel = text; wantedSide = second; wantedRoom = room;
        startTimer(isVisible() ? moveAfter : openAfter);
    }
    // The mouse is on no chord. now: close at once (a click, a scroll, another window).
    void leave(bool now = false)
    {
        wanted = -1;
        if (!isVisible() || now) { stopTimer(); inside = false; setVisible(false); return; }
        if (!inside && !isTimerRunning()) startTimer(closeAfter);
    }
    int place() const noexcept { return isVisible() ? shownPlace : -1; }
    void setLabel(const juce::String& text, const juce::String& second = {}) { if (text != label || second != side) { label = text; side = second; repaint(); } }
    void setSameShape(bool on) { if (same != on) { same = on; repaint(); } }
    bool sameShape() const noexcept { return same; }
    // Where a button is, inside the strip.
    static juce::Rectangle<int> boxOf(int button)
    {
        if (button == shape) return { 296, 19, 84, 22 };
        return { 78 + (button / 2) * 73 + (button % 2) * 31, 19, 30, 22 };
    }
    // For the tests: open it now.
    void openNow() { if (wanted >= 0) open(); }

    void paint(juce::Graphics& g) override
    {
        const auto frame = getLocalBounds().toFloat().reduced(1.0f);
        const auto outline = PnordeStyle::chamfer(frame, 8.0f);
        g.setColour(palette.paper); g.fillPath(outline);
        g.setColour(palette.amber); g.strokePath(outline, juce::PathStrokeType(1.6f));
        g.setColour(palette.ink); g.setFont(font(16, true));
        PnordeText::fitted(g, label, 9, 5, 64, side.isEmpty() ? 37 : 22, juce::Justification::centredLeft, side.isEmpty() ? 2 : 1, 0.5f);
        if (side.isNotEmpty()) { g.setColour(palette.ink.withAlpha(0.82f)); g.setFont(font(11, true)); PnordeText::fitted(g, side, 9, 26, 64, 15, juce::Justification::centredLeft, 1, 0.5f); }
        static const char* captions[] { "SEMITONE", "SCALE", "OCTAVE", "SHAPE" };
        g.setColour(PnordeStyle::readableOn(palette.paper, palette.teal)); g.setFont(font(10, true));
        for (int i = 0; i < 4; ++i)
        {
            const auto box = boxOf(i * 2);
            PnordeText::draw(g, captions[i], box.getX() - 4, 5, (i == 3 ? 84 : 61) + 8, 13, juce::Justification::centred);
        }
        for (int b = 0; b < buttonCount; ++b)
        {
            const auto r = boxOf(b).toFloat();
            const bool hot = b == hover;
            if (b != shape) { PnordeArrows::paint(g, palette, r, b < octaveDown ? b % 2 : 2 + b % 2, hot); continue; }
            const auto face = palette.paper.interpolatedWith(same ? palette.lavender : palette.amber, same ? 0.85f : hot ? 0.80f : 0.22f);
            g.setColour(face); g.fillRect(r);
            g.setColour(palette.amber.withAlpha(hot ? 1.0f : 0.65f)); g.drawRect(r, 1.0f);
            g.setColour(PnordeStyle::readableOn(face, palette.ink)); g.setFont(font(10.5f, true));
            PnordeText::draw(g, same ? "SAME SHAPE" : "SMOOTH", r, juce::Justification::centred);
        }
    }
    juce::String getTooltip() override
    {
        switch (hover)
        {
            case semitoneDown: return "Half a step lower. It stays the same kind of chord.";
            case semitoneUp: return "Half a step higher. It stays the same kind of chord.";
            case scaleDown: return "One step down in your scale: every note moves, so major may become minor.";
            case scaleUp: return "One step up in your scale: every note moves, so major may become minor.";
            case octaveDown: return "The same notes, an octave lower.";
            case octaveUp: return "The same notes, an octave higher.";
            case shape: return same ? "SAME SHAPE: the whole grip slides. Click for SMOOTH." : "SMOOTH: a shape this player would use, close to the chords around it. Click for SAME SHAPE: the whole grip slides.";
            default: return {};
        }
    }
    void mouseEnter(const juce::MouseEvent&) override { inside = true; wanted = -1; stopTimer(); }
    void mouseMove(const juce::MouseEvent& e) override { inside = true; aim(e.getPosition()); }
    void mouseExit(const juce::MouseEvent&) override { inside = false; aim({ -1, -1 }); leave(); }
    void mouseDown(const juce::MouseEvent& e) override { aim(e.getPosition()); pressed = e.mods.isPopupMenu() ? int(none) : hover; }
    void mouseUp(const juce::MouseEvent& e) override
    {
        aim(e.getPosition());
        const int b = pressed == hover ? pressed : int(none);
        pressed = none;
        if (b == shape) { same = !same; repaint(); if (onShape) onShape(same); }
        else if (b >= 0 && onMove) onMove(shownPlace, b / 2, b % 2 == 0 ? -1 : 1);
    }

private:
    void aim(juce::Point<int> p)
    {
        int now = none;
        for (int b = 0; b < buttonCount; ++b) if (boxOf(b).contains(p)) now = b;
        if (now != hover) { hover = now; repaint(); }
        setMouseCursor(hover >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }
    void timerCallback() override { stopTimer(); if (wanted >= 0) open(); else if (!inside) setVisible(false); }
    // Above the chord, touching it, so the mouse finds the way; below when there is no room.
    void open()
    {
        stopTimer();
        shownPlace = wanted; shownAnchor = wantedAnchor; label = wantedLabel; side = wantedSide; wanted = -1; hover = pressed = none; inside = false;
        const int x = juce::jlimit(wantedRoom.getX(), juce::jmax(wantedRoom.getX(), wantedRoom.getRight() - wide), shownAnchor.getCentreX() - wide / 2);
        const int above = shownAnchor.getY() - high + 1;
        setBounds(x, above >= wantedRoom.getY() ? above : shownAnchor.getBottom() - 1, wide, high);
        setVisible(true); toFront(false); repaint();
    }

    const ThemeDefinition palette;
    juce::String label, wantedLabel, side, wantedSide;
    juce::Rectangle<int> shownAnchor, wantedAnchor, wantedRoom;
    int shownPlace = -1, wanted = -1, hover = none, pressed = none;
    bool inside = false, same = false;
};
