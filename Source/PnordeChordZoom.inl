// ============================================================================
// PnordeChordZoom.inl - v0.13.0 the big picture next to the mouse
// ============================================================================
// Included once by PluginEditor.cpp (it uses that file's theme and fonts).
//
// WHAT IT DOES
//   Rest the mouse on a small chord or rhythm picture and a large one opens beside it:
//   every finger, every note with its job in the chord, and what the signs mean. Move
//   away and it is gone. It never takes a click, so nothing underneath is blocked.
//
// WHO USES IT
//   The COMPOSITION window (LEARN cards, THIS CHORD, VOICES, STRUM cards), see
//   PnordeComposerZoom.inl.
//
// HOW IT WORKS
//   want()  the mouse is on something: after a short moment the card opens
//   leave() the mouse is on nothing: the card closes
//   The card lives in the editor itself, above the window, so it may reach past its edge.
//
// HOW TO CHANGE IT
//   size of a card       wantedSize()
//   how long to wait     delay
//   the explanations     legend()
// ============================================================================
class PnordeChordZoom final : public juce::Component, private juce::Timer
{
public:
    static constexpr int delay = 170, again = 350;       // milliseconds
    struct Note { juce::String name, step, job; juce::Colour colour; };      // "C", "b3", "third"
    struct Card
    {
        juce::String key;                                // the same key = the same card
        juce::String name, side, words, hint;            // "Am7" / "vi7  AWAY" / one sentence / what a click does
        juce::Colour colour;
        PnordeDiagramView::Picture picture;              // the chord, or the rhythm when `rhythm` is on
        std::vector<Note> notes;                         // from the lowest to the highest
        PnordeChordDiagram::Spelling names;              // how the picture writes them
        bool rhythm = false;
        bool twoHands = true;                            // KEYS: show the hands and the fingers
        int wait = delay;                                // how long the mouse has to rest
    };

    explicit PnordeChordZoom(const ThemeDefinition& theme) : palette(theme) { setInterceptsMouseClicks(false, false); setVisible(false); }
    ~PnordeChordZoom() override { stopTimer(); }

    // The mouse is on `beside` (a place inside `from`).
    void want(Card c, juce::Component& from, juce::Rectangle<int> beside)
    {
        if (isVisible() && c.key == card.key) { stopTimer(); return; }
        next = std::move(c); target = beside; owner = &from;
        if (isVisible() || (next.wait == delay && juce::Time::getMillisecondCounter() - leftAt < static_cast<juce::uint32>(again))) open(); else startTimer(next.wait);
    }
    void leave() { stopTimer(); if (isVisible()) { leftAt = juce::Time::getMillisecondCounter(); setVisible(false); } }
    const Card& shown() const noexcept { return card; }

    void paint(juce::Graphics& g) override
    {
        const auto frame = getLocalBounds().toFloat().withTrimmedRight(6.0f).withTrimmedBottom(7.0f);
        g.setColour(juce::Colours::black.withAlpha(0.34f)); g.fillPath(PnordeStyle::chamfer(frame.translated(5.0f, 6.0f), 12.0f));
        const auto shape = PnordeStyle::chamfer(frame.reduced(1.0f), 12.0f);
        g.setColour(palette.paper); g.fillPath(shape);
        g.setColour(card.colour); g.strokePath(shape, juce::PathStrokeType(2.2f)); g.fillRect(frame.getX() + 14.0f, frame.getY() + 1.0f, 74.0f, 5.0f);
        auto body = frame.reduced(18.0f, 12.0f).withTrimmedTop(2.0f);
        auto head = body.removeFromTop(card.rhythm ? 30.0f : 38.0f).toNearestInt();
        const auto big = font(card.rhythm ? 21.0f : 30.0f, true);
        const int wide = juce::jmin(head.getWidth() * 2 / 3, juce::roundToInt(juce::GlyphArrangement::getStringWidth(big, card.name)) + 14);
        g.setColour(palette.ink); g.setFont(big);
        PnordeText::fitted(g, card.name, head.withWidth(wide), juce::Justification::centredLeft, 1, 0.5f);
        g.setColour(PnordeStyle::readableOn(palette.paper, card.colour)); g.setFont(font(15, true));
        PnordeText::fitted(g, card.side, head.withTrimmedLeft(wide), juce::Justification::centredRight, 1, 0.6f);
        if (card.words.isNotEmpty())
        {
            g.setColour(palette.ink.withAlpha(0.92f)); g.setFont(font(15));
            PnordeText::fitted(g, card.words, body.removeFromTop(22.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
        }
        g.setColour(palette.ink.withAlpha(0.80f)); g.setFont(font(12.5f));
        PnordeText::fitted(g, card.hint, body.removeFromBottom(18.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
        paintLegend(g, body.removeFromBottom(22.0f));
        body.removeFromTop(4.0f); body.removeFromBottom(4.0f);
        const PnordeDiagramView::Look look { palette.paper, palette.ink, palette.teal, palette.amber, palette.coral };
        const auto& p = card.picture;
        // the colour of a note = its job in the chord, the same as in the list of notes
        const auto colourOf = [this](int midi)
        {
            for (int i = 0; i < card.picture.count && i < static_cast<int>(card.notes.size()); ++i)
                if ((card.picture.notes[static_cast<size_t>(i)] - midi) % 12 == 0) return card.notes[static_cast<size_t>(i)].colour;
            return card.colour;
        };
        if (card.rhythm)
        {
            if (!p.strip.columns.empty()) PnordeDiagramView::pattern(g, body, p.strip, look, 1.5f);
            else { g.setColour(palette.ink); g.setFont(font(15)); PnordeText::draw(g, "all notes together, once per chord", body.toNearestInt(), juce::Justification::centred); }
        }
        else if (p.stringed())
        {
            paintNotes(g, body.removeFromRight(116.0f), false);
            if (p.board.valid) PnordeDiagramView::fretboard(g, body, p.board, look, juce::jlimit(1.0f, 2.0f, body.getHeight() / 185.0f), colourOf, &card.names);
            else { g.setColour(palette.ink); g.setFont(font(14)); PnordeText::draw(g, "no shape for one hand", body.toNearestInt(), juce::Justification::centred); }
        }
        else
        {
            paintNotes(g, body.removeFromBottom(46.0f), true);
            body.removeFromBottom(7.0f);
            PnordeDiagramView::keyboard(g, body, p.notes.data(), p.count, look, card.twoHands, 1.5f, colourOf, &card.names);
        }
    }

private:
    // Width and height of the card, without the shadow.
    juce::Point<int> wantedSize() const
    {
        if (card.rhythm) return { 700, card.picture.stringed() ? 320 : 270 };
        return card.picture.stringed() ? juce::Point<int> { 490, 490 } : juce::Point<int> { 680, 356 };
    }
    void timerCallback() override { stopTimer(); if (owner != nullptr && owner->isVisible()) open(); }
    // Beside the small picture: right, left, above, below, and else where it covers least.
    void open()
    {
        stopTimer();
        if (owner == nullptr) return;
        card = std::move(next);
        juce::Component* host = owner->findParentComponentOfClass<juce::AudioProcessorEditor>();      // above everything, also above the window's frame
        if (host == nullptr) host = owner->getParentComponent() != nullptr ? owner->getParentComponent() : owner.getComponent();
        if (getParentComponent() != host) host->addChildComponent(this);
        const auto near_ = host->getLocalArea(owner.getComponent(), target);
        const auto room = host->getLocalBounds().reduced(6);
        const int w = juce::jmin(wantedSize().x + 6, room.getWidth()), h = juce::jmin(wantedSize().y + 7, room.getHeight()), gap = 10;
        const int left = juce::jlimit(room.getX(), room.getRight() - w, near_.getCentreX() - w / 2), top = juce::jlimit(room.getY(), room.getBottom() - h, near_.getCentreY() - h / 2);
        juce::Rectangle<int> best(left, top, w, h);
        int least = 1 << 30;
        for (const auto& place : { juce::Point<int>(near_.getRight() + gap, top), juce::Point<int>(near_.getX() - gap - w, top), juce::Point<int>(left, near_.getY() - gap - h), juce::Point<int>(left, near_.getBottom() + gap) })
        {
            const juce::Rectangle<int> r(juce::jlimit(room.getX(), room.getRight() - w, place.x), juce::jlimit(room.getY(), room.getBottom() - h, place.y), w, h);
            const auto cut = r.getIntersection(near_);
            if (const int covered = cut.getWidth() * cut.getHeight(); covered < least) { least = covered; best = r; }
        }
        setBounds(best);
        setVisible(true); toFront(false); repaint();
    }
    // The notes and what each one does: a list beside a neck, a row under a keyboard.
    void paintNotes(juce::Graphics& g, juce::Rectangle<float> area, bool row) const
    {
        const int n = static_cast<int>(card.notes.size());
        if (n == 0) return;
        const float w = row ? juce::jmin(120.0f, area.getWidth() / static_cast<float>(n)) : area.getWidth(), h = row ? area.getHeight() : juce::jmin(44.0f, area.getHeight() / static_cast<float>(n));
        for (int i = 0; i < n; ++i)
        {   // on a neck the highest string is drawn last, so the list reads from the top down
            const auto& note = card.notes[static_cast<size_t>(row ? i : n - 1 - i)];
            const auto r = row ? juce::Rectangle<float>(area.getX() + w * static_cast<float>(i), area.getY(), w, h) : juce::Rectangle<float>(area.getX(), area.getY() + h * static_cast<float>(i), w, h);
            const auto dot = juce::Rectangle<float>(r.getX(), r.getCentreY() - 6.0f, 12.0f, 12.0f);
            g.setColour(note.colour); g.fillEllipse(dot);
            g.setColour(palette.ink); g.setFont(font(19, true));
            const auto text = r.withTrimmedLeft(18.0f);
            PnordeText::fitted(g, note.name, text.withHeight(h * 0.56f).toNearestInt(), juce::Justification::bottomLeft, 1, 0.6f);
            g.setColour(palette.ink.withAlpha(0.85f)); g.setFont(font(13));
            PnordeText::fitted(g, note.job, text.withTrimmedTop(h * 0.56f).toNearestInt(), juce::Justification::topLeft, 1, 0.6f);
        }
    }
    // What the signs in the picture mean.
    void paintLegend(juce::Graphics& g, juce::Rectangle<float> area) const
    {
        juce::String words;
        const bool strings = card.picture.stringed();
        if (PnordeSheetMusic::on())      // v0.20.0
            words = card.rhythm ? "filled = 1 beat     with a beam or a hook = shorter     open = 2 beats     x = muted     curve = keep it sounding"
                                : juce::String::fromUTF8("\xe2\x99\xaf = one key higher     \xe2\x99\xad = one key lower") + (PnordeSheetMusic::written(60, card.picture.instrument) != 60 ? "     8 = sounds an octave lower" : "");
        else if (card.rhythm && strings)
        {   // only the signs this rhythm really uses
            bool strums = false, picks = false, stops = false;
            for (const auto& c : card.picture.strip.columns) { strums |= c.stroke == PnordeChordDiagram::down || c.stroke == PnordeChordDiagram::up; picks |= c.stroke == PnordeChordDiagram::together; stops |= c.stroke == PnordeChordDiagram::stop; }
            words = strums ? "arrow down = from the low string to the high one     arrow up = back" : "one number = pick this string";
            words << "     number = the fret" << (strums && picks ? "     no arrow = pick" : "") << (stops ? "     X = mute the strings" : "");
        }
        else if (card.rhythm) words = "R = right hand     L = left hand     long bar = hold it";
        else if (strings) words = "1 index   2 middle   3 ring   4 little finger      O = open string      X = leave it out";
        else if (card.twoHands) words = "Fingers:   1 thumb     2 index     3 middle     4 ring     5 little finger";
        g.setColour(palette.ink.withAlpha(0.95f)); g.setFont(font(13.5f, true));
        PnordeText::fitted(g, words, area.toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
    }

    const ThemeDefinition palette;
    Card card, next;
    juce::Rectangle<int> target;
    juce::Component::SafePointer<juce::Component> owner;
    juce::uint32 leftAt = 0;
};
