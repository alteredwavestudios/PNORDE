// ============================================================================
// PnordeComposerPanel.inl - v0.12.0 the COMPOSITION window (v0.15.0: MELODY, MORE TOOLS; v0.16.0: BLOCK first; v0.18.0: strum cards, WHOLE SONG)
// ============================================================================
// WHAT IT DOES
// Included once by PluginEditor.cpp (it uses that file's theme, fonts, toggle).
//
// WHAT THE USER SEES
//   top       KEY, SCALE, GENRE, PLAYER          always there
//             WHOLE SONG: six arrows move every chord at once PnordeComposerShift.inl
//   strip     the progression, one block a chord  always there: drag to move, drag
//             the round handle to copy with a rope, drag the right edge to stretch.
//             The small arrows in a block are its strum      PnordeComposerPlay.inl
//             CHANGE in a block: another root, kind or length for just this chord   PnordeComposerChange.inl
//   1 CHORDS  YOUR CHORDS: the exact shapes of your song      PnordeComposerYours.inl
//             MY KEY: the chords that always fit, as tiles    PnordeComposerMyKey.inl
//             the table: every chord there is, the ones outside the key greyed; what
//             could come next; GENERATE a progression         PnordeComposerChords.inl
//   2 VOICES  which notes: ready-made variations, or your own; ropes make a voice
//             slide into the next chord                       PnordeComposerVoices.inl
//   3 STRUM   BLOCK chords, or (switched on) strum patterns,
//             swing, groove, human feel                       PnordeComposerStrum.inl
//             one card for every chord with its strum; here the cards stand in for the
//             strip                                           PnordeComposerCards.inl
//   4 MELODY  a tune over the chords; every note has a job     PnordeComposerMelody.inl
//   5 LEARN   YOUR SONG: what your own chords do              PnordeComposerMySong.inl
//             YOUR STRUM: how to play it, moving              PnordeComposerMyStrum.inl
//             small lessons in your key on any instrument     PnordeComposerLearn.inl
//   MORE TOOLS   the finer controls of a page. onlyMore() says which ones wait behind it.
//   bottom    LIVE, HEAR, PLAY, STRUM (on or BLOCK), drag as MIDI, "is it in my lanes?", APPLY
//   GUIDE     explains the page, one part after the other     PnordeComposerGuide.inl
//
// HOW IT WORKS
//   `prog` (PnordeProgression.h) is the only truth about the chords. Everything a
//   control does ends in changed(), and changed() calls update():
//       controls -> readOptions() -> PnordeBand::generate() -> `result`
//   update() runs the generator once to learn how the genre itself would voice the
//   chords, lets PnordeVoiceLeading find the other ways, and runs it again with the
//   chosen voices and ropes. `result` is what the pages draw and what APPLY writes.
//   The window never touches the processor: it only calls the on... functions and the
//   tape machine `machine`, which PolyrhythmMIDIEditor::showBandPanel() fills in.
//
// WHERE TO LOOK
//   a new control     member at the bottom + constructor + `parts[page]` (so that it
//                     shows on its page) + resized() + readOptions() + memory()/restore()
//   a new page        Page, tabNames, a paint...() and parts[...] entry
//   an edit           edit([this] { prog. ... });   - that also makes it undoable
//   what is saved     memory() / restore(), one "name=value" line each. Old names keep
//                     working: projects from v0.9.7 on are restored here.
//
// WHO USES IT
//   PolyrhythmMIDIEditor::showBandPanel() in PluginEditor.cpp opens it.
// BE CAREFUL
//   The window can be closed at any moment. What it should remember has to be in memory().
// ============================================================================
class PnordeComposerPanel final : public juce::Component, public juce::TooltipClient, public PnordeSpots,
                                  public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    // ---- what the editor plugs in ----------------------------------------------------
    std::function<void(const PnordeBand::Result&)> onApply;      // write it into the lanes (one Undo step)
    std::function<void(const juce::String&)> onMemory;           // keep the settings with the project
    // v0.21.0: one number for the notes in SEQ + PITCH now (0 = nothing that could get lost), and: are they this line?
    std::function<juce::int64()> lineMarkNow;
    std::function<juce::int64()> rollMarkNow;      // v0.23.0: the RATCHET lane as one number (0 = none, or empty)
    std::function<bool()> rollsWritten;            // did the last APPLY write it?
    std::function<bool()> chordsRest;                           // v0.24.1: are there chords in the CHORD lane that are silent now?
    std::function<std::vector<PnordeBand::ChordSlot>(int&)> chordsInLane;     // v0.23.0: they change while this window is open
    std::function<bool(const PnordeBand::Result&)> lanesHold;
    std::function<PnordeLaneLine::Line()> laneNotes;             // what SEQ + PITCH play, once around
    std::function<PnordeHearLoop::Loop(double)> laneChords;      // what the CHORD lane plays, for so many beats
    std::function<int(int)> stringSetup;                         // tuning + capo of an instrument
    std::function<void(int, int)> onStringSetup;
    std::function<void()> onClose;
    std::function<void(const int*, int, double)> onHear;         // play these notes now, for this many seconds
    std::function<bool()> glidesFreely;                          // OUT = MPE: every rope can bend its own note
    double bpm = 120.0;                                          // for the .mid files
    // v0.13.0: PLAY. The tape machine of the processor, how your synth bends notes, and how fast.
    PnordeHearLoop::Player* machine = nullptr;
    std::function<PnordeMidiExport::Playing()> howToPlay;
    std::function<double()> tempo;
    // v0.13.0: GUIDE stays lit until it was used once.
    std::function<void()> onGuideSeen;
    void setGuideSeen(bool seen) { guideSeen = seen; tintGuide(); }
    // v0.14.0: the SMOOTH / SAME SHAPE switch of the arrows, remembered for the CHORD lane too.
    std::function<void(bool)> onSameShape;
    void setSameShape(bool same) { arrows.setSameShape(same); }
    // v0.14.0: the strums with a heart. They belong to you, not to one song.
    std::function<void(const juce::String&)> onFavourites;
    void setFavourites(const juce::String& list) { favourites.clear(); for (const auto& f : juce::StringArray::fromTokens(list, "|", "")) if (f.isNotEmpty()) favourites.insert(f); picker.favouritesChanged(); }

    // v0.18.0: what the cards on the STRUM page show (a CardView). It belongs to you, not to one song.
    std::function<void(int)> onCardView;
    void setCardView(int view) { showCardView(view); }
    // v0.18.0 WHOLE SONG: PNORDE goes along when its lanes hold `before`. false = they do not, nothing was written.
    std::function<bool(const PnordeBand::Result& before, const PnordeBand::Result& after)> onShift;

    // The pages. The numbers are saved in projects: a new page goes to the end, tabOrder says where it stands.
    enum Page { chordsPage = 0, strumPage, voicesPage, learnPage, melodyPage, pageCount };
    // v0.16.0: first the chords, then their notes, then (if you want) a strum.
    static constexpr int tabOrder[pageCount] { chordsPage, voicesPage, strumPage, melodyPage, learnPage };

    // v0.15.0 MORE TOOLS: every page opens with what you need most. The rest is one click away and stays
    // open once you opened it. One bit per page; it belongs to you, not to one song.
    std::function<void(int)> onMoreTools;
    void setMoreTools(int bits) { moreTools = bits; setPage(page); }

    // laneChords: what is in the CHORD lane now, so you can begin with your own chords.
    PnordeComposerPanel(const ThemeDefinition& theme, int key, std::vector<PnordeBand::ChordSlot> laneChords, int laneSlotSteps, int laneScale)
        : palette(theme), givenChords(std::move(laneChords)), givenSteps(laneSlotSteps), givenScale(laneScale)
    {
        options.key = key;
        options.seed = newSeed();
        setSize(922, 664);
        setOpaque(false);
        setWantsKeyboardFocus(true);
        makeTop(key); makeShift();
        makeChordsPage();
        makeStrumPage();
        makeVoicesPage();
        makeMelodyPage();
        makeLearnPage();
        makeFooter();
        addChildComponent(changer);
        addChildComponent(arrows);
        arrows.onMove = [this](int i, int kind, int by) { moveChord(i, kind, by); };
        arrows.onShape = [this](bool same) { if (onSameShape) onSameShape(same); };
        for (auto* combo : combos)
        {
            combo->setColour(juce::ComboBox::backgroundColourId, palette.paper);
            combo->setColour(juce::ComboBox::textColourId, palette.ink);
            combo->setColour(juce::ComboBox::outlineColourId, palette.teal);
            combo->setColour(juce::ComboBox::arrowColourId, palette.ink);
        }
        refillVoicings();
        refillProgressions();
        showCardView(cardView);
        tune.fit = true;             // v0.23.0: on in a new window. An older song brings its own (tuneRestore)
        setPage(chordsPage);
        generateChords(false);       // never an empty window the first time
        past.clear();
    }
    ~PnordeComposerPanel() override { stopTimer(); stopPlaying(); }

    void refreshTuning() { update(); }
    const PnordeBand::Result& preview() const noexcept { return result; }
    bool wasRestored() const noexcept { return restored; }
    // v0.21.0: MELODY or BASS LINE chosen from outside; and LEARN with the notes that are in the lanes now
    void chooseLine(int kind) { setKind(kind); }
    void learnLaneLine() { openLineLesson(true); }
    bool applyNow() { return write(false); }                          // the same as the button APPLY (starter songs, v0.19.0)

    // v0.24.0: the page is changed at once; what you see slides (PnordePageTurn)
    void setPage(int wanted)
    {
        const int next = juce::jlimit(0, pageCount - 1, wanted);
        const auto place = [](int p) { int at = 0; while (at < pageCount - 1 && tabOrder[at] != p) ++at; return at; };
        if (next == page) { showPage(next); return; }
        PnordePageTurn::turn(*this, { 4, 108, getWidth() - 8, 510 }, place(next) > place(page) ? 1 : -1, [this, next] { showPage(next); });
    }
    void showPage(int wanted)
    {
        if (wanted != page) { message = {}; explaining = false; closePicker(); closeCard(); }      // a hint belongs to the page it was given on, and so does the list of strums
        page = juce::jlimit(0, pageCount - 1, wanted);
        for (int i = 0; i < pageCount; ++i)
        {
            showParts(i);
            auto& b = tabs[static_cast<size_t>(i)];
            b.setColour(juce::TextButton::buttonColourId, i == page ? palette.amber : palette.middle);
            b.setColour(juce::TextButton::textColourOffId, i == page ? palette.amber.contrasting(1.0f) : palette.ink);
        }
        reroll.setButtonText(page == chordsPage ? juce::String("GENERATE") : page == strumPage ? "NEW PERFORMANCE" : page == melodyPage ? "NEW " + lineName() : voicesSide == 0 ? "NEXT WAY" : "NEXT SHAPE");
        reroll.setTooltip(page == chordsPage ? "Write a new progression with the settings above. UNDO brings the old one back."
                        : page == strumPage ? "The same chords with other strums that suit this genre. Locked chords keep theirs. The arrows bring an earlier take back."
                        : page == melodyPage ? "Another melody on the same chords, with the same settings. UNDO brings the old one back." : voicesSide == 0 ? "The next way in the list." : "The next shape in the list, best matches first.");
        hover = {}; zoom.leave();
        if (sounding != theSong) stopPlaying();              // PLAY goes on while you look around
        update();                    // the VOICES page needs its list
        resized();
        if (guideOpen()) guide->startAgain();
    }

    // ---- where everything is ----------------------------------------------------------
    void resized() override
    {
        for (int i = 0; i < pageCount; ++i) tabs[static_cast<size_t>(tabOrder[i])].setBounds(212 + i * 94, 19, 91, 30);
        showTopSwitches();                                                         // the MELODY page has MORE TOOLS in its last row, see placeMelodyPage()
        undo.setBounds(684, 19, 56, 30); redo.setBounds(744, 19, 56, 30); guideButton.setBounds(804, 19, 64, 30); closeX.setBounds(getWidth() - 48, 19, 32, 30);
        keySelect.setBounds(56, 80, 62, 26); scaleSelect.setBounds(168, 80, 168, 26);
        genre.setBounds(391, 80, 128, 26); performer.setBounds(577, 80, 114, 26);
        placeShift();
        live.setBounds(22, 624, 62, 24); hear.setBounds(84, 624, 68, 24); play.setBounds(156, 622, 84, 28); strumToggle.setBounds(246, 624, 100, 24);
        close.setBounds(690, 622, 84, 28); apply.setBounds(780, 622, 114, 28);
        placeChordsPage(); placeStrumPage(); placeVoicesPage(); placeMelodyPage(); placeLearnPage();
        if (guide != nullptr) guide->setBounds(getLocalBounds());
        if (askBox.open()) askBox.setBounds(getLocalBounds());
    }

    // Only the parts that need it are drawn: while PLAY runs that is a thin line, 30 times a second.
    void paint(juce::Graphics& g) override
    {
        const auto needed = [&g](int top, int bottom) { return g.clipRegionIntersects({ 0, top, 922, bottom - top }); };
        const auto frame = getLocalBounds().toFloat().reduced(2.0f);
        g.setColour(palette.paper.withAlpha(0.97f)); g.fillRoundedRectangle(frame, 14.0f);
        g.setColour(palette.teal); g.drawRoundedRectangle(frame, 14.0f, 2.0f);
        if (needed(0, 108)) paintTop(g);
        if (needed(108, 202) && !cardsShown()) paintStrip(g);
        if (needed(cardsShown() ? 108 : 200, 618))
        {
            if (page == chordsPage) paintChordsPage(g);
            else if (page == strumPage) paintStrumPage(g);
            else if (page == voicesPage) paintVoicesPage(g);
            else if (page == melodyPage) paintMelodyPage(g);
            else paintLearnPage(g);
        }
        if (needed(618, 664)) { paintMidiHandles(g); paintStatus(g); }
        paintLine(g);
    }
    // The title and the row that is on every page.
    void paintTop(juce::Graphics& g)
    {
        g.setColour(palette.amber); g.fillRoundedRectangle(19, 19, 5, 33, 2);
        g.setColour(palette.ink); g.setFont(font(21, true));
        PnordeText::draw(g, "COMPOSITION", 35, 18, 176, 32, juce::Justification::centredLeft);
        static const char* say[pageCount] {
            "Click a chord to add it, drag it where you want it, or press GENERATE.  Grey = outside your key (still allowed).",
            "Your chords are BLOCK chords now: all notes together. Click a card to choose a strum for it, or switch the strums on for all.",
            "Which notes the chords use and how they flow into each other. WHOLE SONG = ready-made ways, THIS CHORD = other shapes, or drag a dot.",
            "What your own song does, and ideas to try. Everything is shown in your key.",
            "" };                                          // MELODY: tuneRemark() says what matters now
        const char* words = page == strumPage && picker.isVisible() ? "Click a strum to choose it. Click another chord to go on with that one. DONE goes back to the cards."
                          : page == strumPage && strumsOn ? "One card for every chord. Click a card to choose its strum, or its padlock to keep it. NEW PERFORMANCE finds other strums."
                          : page == chordsPage && yours() ? "The exact notes and shapes PNORDE plays. Click a card to hear it, right-click to change it, GENERATE for new ones."
                          : page == chordsPage && myKey() ? "These chords always fit. A click adds one: start at HOME, go AWAY, build TENSION, come HOME again.  No idea yet? TRY or GENERATE." : say[page];
        g.setFont(font(12)); g.setColour(palette.ink.withAlpha(0.9f));
        if (overLaneNow() && page != melodyPage) words = "MELODY ONLY: the melody follows the chords in your CHORD lane. The chords below are resting.";
        PnordeText::fitted(g, message.isNotEmpty() ? message : page == melodyPage ? tuneRemark() : juce::String(words), 35, 53, (useThese.isVisible() ? useThese : numeralButton).getX() - 44, 20, juce::Justification::centredLeft, 1);
        small(g, "KEY", 28, 80, 28, palette.lavender); small(g, "SCALE", 126, 80, 42, palette.lavender);
        small(g, "GENRE", 346, 80, 45, palette.teal); small(g, "PLAYER", 528, 80, 49, palette.amber);
        paintShift(g);
    }
    void paintOverChildren(juce::Graphics& g) override
    {
        if (fileHover)
        {
            const auto area = (cardsShown() ? cardsArea() : stripArea()).expanded(4.0f);
            g.setColour(palette.amber.withAlpha(0.25f)); g.fillRect(area);
            g.setColour(palette.amber); g.drawRect(area, 2.0f);
        }
        if (!drag.moved) return;
        if (drag.kind == Drag::edge) { paintLengths(g); return; }
        const auto s = stripShape();
        const bool cards = drag.kind == Drag::card;
        if (drop.onto >= 0)
            for (const auto& r : cards ? std::vector<juce::Rectangle<float>> { songCardBounds(drop.onto).getIntersection(cardsArea()) } : pieces(s, drop.onto)) { g.setColour(palette.amber.withAlpha(0.30f)); g.fillRect(r); g.setColour(palette.amber); g.drawRect(r.expanded(1.0f), 2.4f); }
        if (drop.before >= 0)
        {
            const auto r = cards ? cardMark(drop.before) : markAt(s, drop.before);
            g.setColour(palette.amber); g.fillRect(r); g.fillEllipse(r.getCentreX() - 5.0f, r.getY() - 6.0f, 10.0f, 10.0f);
        }
        if (drag.kind == Drag::rope) paintRope(g, drag.from, drag.at, palette.amber, true, -16.0f);
        if (cards)
        {   // over a card its strum goes along, between two cards the chord itself
            const bool strum = drop.onto >= 0 || drop.before < 0;
            const juce::Rectangle<float> ghost(drag.at.x - 74.0f, drag.at.y - 40.0f, 148.0f, 26.0f);
            g.setColour(palette.amber.withAlpha(0.94f)); g.fillPath(PnordeStyle::chamfer(ghost, 7.0f));
            g.setColour(palette.amber.contrasting(1.0f)); g.setFont(font(12, true));
            PnordeText::fitted(g, strum ? juce::String(PnordeStrum::pattern(strumOf(drag.index)).name) : "move " + nameOf(drag.chord), ghost.toNearestInt().reduced(6, 0), juce::Justification::centred, 1, 0.7f);
        }
        if (drag.kind == Drag::block || drag.kind == Drag::cell || drag.kind == Drag::rope)
        {
            const juce::Rectangle<float> ghost(drag.at.x - 34.0f, drag.at.y - 14.0f, 68.0f, 26.0f);
            const auto shape = PnordeStyle::chamfer(ghost, 7.0f);
            g.setColour(palette.amber.withAlpha(0.94f)); g.fillPath(shape);
            g.setColour(palette.amber.contrasting(1.0f)); g.setFont(font(13, true));
            PnordeText::fitted(g, nameOf(drag.chord), ghost.toNearestInt().reduced(4, 0), juce::Justification::centred, 1);
        }
    }

    // ---- mouse -------------------------------------------------------------------------
    void mouseMove(const juce::MouseEvent& e) override
    {
        const auto was = hover;
        hover = spotAt(e.position);
        setMouseCursor(hover.kind == Spot::edge ? juce::MouseCursor::LeftRightResizeCursor
                     : hover.kind == Spot::handle || hover.kind == Spot::dot ? juce::MouseCursor::DraggingHandCursor
                     : hover.kind != Spot::none ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        if (!(was == hover))
        {
            const auto onCards = [](const Spot& s) { return s.kind == Spot::songCard || s.kind == Spot::none; };
            if (cardsShown() && onCards(was) && onCards(hover)) repaint(cardsArea().expanded(4.0f).toNearestInt()); else repaint();
            aimZoom();
        }
        offerArrows(e.position);
    }
    void mouseExit(const juce::MouseEvent&) override { arrows.leave(); zoom.leave(); if (hover.kind != Spot::none) { hover = {}; repaint(); } }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override { if (!scrollShapes(e.position, wheel) && !scrollCards(e.position, wheel)) juce::Component::mouseWheelMove(e, wheel); }
    void mouseDown(const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        arrows.leave(true);
        message.clear();
        letEdgeGo(); drag = {}; drop = {};
        drag.from = drag.at = e.position;
        const auto s = spotAt(e.position);
        if (changing() && (s.kind == Spot::none || s.kind == Spot::end)) closeCard();        // a click beside it
        if (e.mods.isPopupMenu()) { showMenuFor(s, e.position); return; }
        switch (s.kind)
        {
            case Spot::block: select(s.index); drag.kind = Drag::block; drag.index = s.index; drag.chord = chordAt(s.index); break;
            case Spot::handle: select(s.index); drag.kind = Drag::rope; drag.index = s.index; drag.chord = chordAt(s.index); break;
            case Spot::edge: select(s.index); drag.kind = Drag::edge; drag.index = s.index; break;
            case Spot::cross: edit([&] { prog.remove(s.index); }); break;
            case Spot::change: if (changing() && selected == s.index) closeCard(); else openCard(s.index); break;
            case Spot::end: select(-1); break;
            case Spot::cell: case Spot::next: drag.kind = Drag::cell; drag.chord = s.chord; zoom.leave(); break;
            case Spot::midi: if (handleReady(s.index)) { drag.kind = Drag::midi; drag.index = s.index; } break;
            default: pageMouseDown(s, e); break;
        }
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (drag.kind == Drag::none || (!drag.moved && e.getDistanceFromDragStart() < 5)) return;
        const bool first = !drag.moved;
        drag.moved = true;
        if (first) zoom.leave();
        drag.at = e.position;
        switch (drag.kind)
        {
            case Drag::midi:
            {
                const auto file = writeMidi(drag.index);
                drag = {};
                if (file.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles({ file.getFullPathName() }, false, this);
                return;
            }
            case Drag::edge:
            {
                pullEdge(e.position);
                if (first) repaint();
                return;
            }
            case Drag::block: drop = dropAt(e.position, false); break;
            case Drag::card: scrollWhileDragging(e.position); drop = cardDropAt(e.position); break;
            case Drag::rope: case Drag::cell: drop = dropAt(e.position, true); break;
            case Drag::dot: dragVoice(e); break;
            default: break;
        }
        repaint();
    }
    void mouseUp(const juce::MouseEvent& e) override
    {
        const auto d = drag; const auto to = drop;
        drag = {}; drop = {};
        if (d.kind == Drag::edge) { letEdgeGo(); refreshCard(); repaint(); return; }
        if (d.kind == Drag::dot) { dropVoice(d, e); repaint(); return; }
        if (!d.moved)
        {
            if (d.kind == Drag::cell) { if (d.index >= 1000) hearCard(d.index - 1000); else useChord(d.chord); return; }
            if (d.kind == Drag::card) { openPicker(d.index); return; }
            if (d.kind == Drag::block) { if (picker.isVisible()) openPicker(d.index); hearFrom(d.index); return; }     // the list of strums goes on with this chord
            if (d.kind == Drag::rope) { say("Drag the round handle onto another chord (or between two) to copy this one there."); return; }
            if (d.kind == Drag::midi) { const auto file = writeMidi(d.index); if (file.existsAsFile()) file.revealToUser(); }
            return;
        }
        if (to.onto < 0 && to.before < 0) { repaint(); return; }
        if (d.kind == Drag::card && to.onto >= 0) { copyStrum(d.index, to.onto); return; }
        if (d.kind == Drag::block || d.kind == Drag::card) edit([&] { if (const int at = prog.move(d.index, to.before); at >= 0) selected = at; });
        else if (d.kind == Drag::rope)
            edit([&] { const int at = to.onto >= 0 ? prog.copyOnto(d.index, to.onto) : prog.copyBefore(d.index, to.before, barBeats());
                       if (at >= 0) selected = at; else say("No room: a progression holds 16 bars."); });
        else if (d.kind == Drag::cell)
            edit([&] { if (to.onto >= 0) { prog.replace(to.onto, d.chord); selected = to.onto; } else addChord(d.chord, to.before); });
        hearBlock(selected);
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (const auto s = spotAt(e.position); s.kind == Spot::block) { openCard(s.index); return; }        // v0.25.2: also where there is no room for the button
        if (page == voicesPage) addNoteAt(e.position);
    }
    bool keyPressed(const juce::KeyPress& k) override
    {
        const bool command = k.getModifiers().isCommandDown();
        if (command && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z')) { k.getModifiers().isShiftDown() ? goForward() : goBack(); return true; }
        if (command && (k.getKeyCode() == 'Y' || k.getKeyCode() == 'y')) { goForward(); return true; }
        if (k == juce::KeyPress::escapeKey && changing()) { closeCard(); return true; }
        if (!prog.has(selected)) return false;
        if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { edit([this] { prog.remove(selected); }); return true; }
        const int by = k.getKeyCode() == juce::KeyPress::leftKey ? -1 : k.getKeyCode() == juce::KeyPress::rightKey ? 1 : 0;
        if (by != 0)
        {
            if (k.getModifiers().isAltDown()) edit([&] { selected = juce::jmax(0, prog.move(selected, by < 0 ? selected - 1 : selected + 2)); });
            else { select(juce::jlimit(0, prog.size() - 1, selected + by)); hearBlock(selected); }
            showSongCard(selected);
            return true;
        }
        if (k == juce::KeyPress::returnKey && cardsShown()) { openPicker(selected); return true; }
        if (command && (k.getKeyCode() == 'D' || k.getKeyCode() == 'd'))
        { edit([this] { if (const int at = prog.copyBefore(selected, selected + 1, barBeats()); at >= 0) selected = at; }); return true; }
        return false;
    }
    juce::String getTooltip() override
    {
        const auto s = spotAt(getMouseXYRelative().toFloat());
        if (hasZoom(s)) return {};                            // the big picture says it all
        switch (s.kind)
        {
            case Spot::block: return describe(chordAt(s.index)) + "\nCHANGE (or a double click) = another chord or length. Drag = move it. Drag the round handle = copy it. Drag its right edge = longer or shorter.";
            case Spot::change: return "Change just this chord: its root, its kind, how long it lasts.";
            case Spot::handle: return "Copy this chord: pull the rope onto another chord, or between two.";
            case Spot::edge: return moveAlong || s.index + 1 >= prog.size() ? "Drag to make this chord longer or shorter." + juce::String(s.index + 1 < prog.size() ? " The chords after it move along (CHANGE > THE OTHERS)." : "")
                                        : juce::String("Drag to make this chord longer or shorter. The next one makes room, the others stay where they are (CHANGE > THE OTHERS).");
            case Spot::cross: return "Take this chord out.";
            case Spot::cell: case Spot::next: return describe(s.chord);
            case Spot::midi: return "Drag this into your DAW as a MIDI clip. Click = save it as a file.";
            case Spot::songCard: return cardTip(s);
            default: return pageTooltip(s);
        }
    }

    // ---- .mid files from the desktop --------------------------------------------------------
    bool isInterestedInFileDrag(const juce::StringArray& files) override
    {
        for (const auto& path : files) if (path.endsWithIgnoreCase(".mid") || path.endsWithIgnoreCase(".midi")) return true;
        return false;
    }
    void fileDragEnter(const juce::StringArray&, int, int) override { fileHover = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override { fileHover = false; repaint(); }
    // A MIDI clip was dropped on the window: its chords become the progression.
    void filesDropped(const juce::StringArray& files, int, int) override
    {
        fileHover = false;
        for (const auto& path : files)
        {
            const juce::File file(path);
            if (!(path.endsWithIgnoreCase(".mid") || path.endsWithIgnoreCase(".midi")) || !file.existsAsFile() || file.getSize() > 4 * 1024 * 1024) continue;
            juce::MemoryBlock block;
            if (!file.loadFileAsData(block)) continue;
            const auto* bytes = static_cast<const std::uint8_t*>(block.getData());
            dropMidi(std::vector<std::uint8_t>(bytes, bytes + block.getSize()));
            break;
        }
        repaint();
    }
    // A file with several parts asks which one holds the chords (drums never count).
    void dropMidi(const std::vector<std::uint8_t>& data)
    {
        std::vector<PnordeMidiExport::Part> choices;
        for (const auto& part : PnordeMidiExport::parts(data)) if (part.channel != 9) choices.push_back(part);
        if (choices.size() <= 1) { useHalves(PnordeMidiExport::chordsFromFile(data, 32)); return; }
        juce::PopupMenu menu;
        menu.addSectionHeader("Which part holds the chords?");
        menu.addItem(1, "Every part together  (drums left out)");
        menu.addSeparator();
        for (size_t i = 0; i < choices.size() && i < 64; ++i)
            menu.addItem(100 + static_cast<int>(i), "Track " + juce::String(choices[i].track + 1) + "  ch " + juce::String(choices[i].channel + 1)
                         + (choices[i].name.empty() ? juce::String() : "  " + juce::String(choices[i].name)) + "   (" + juce::String(choices[i].notes) + " notes)");
        juce::Component::SafePointer<PnordeComposerPanel> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(), [safe, data, choices](int id)
        {
            if (safe == nullptr || id == 0) return;
            safe->useHalves(PnordeMidiExport::chordsFromFile(data, 32, id >= 100 ? choices[static_cast<size_t>(id - 100)].key : -1));
        });
    }
    juce::File writeMidi(int which) const
    {
        const bool melody = which == 1;
        std::vector<PnordeMidiExport::Control> controls;      // slides, pressure, pedal, CC1 / CC11
        const auto notes = melody ? PnordeMidiExport::renderMelody(result) : PnordeMidiExport::renderChords(result, bpm, hands().feel, &controls, hands().strumSpeed, hands().lockToStep);
        if (notes.empty()) return {};
        const juce::String stem = juce::String("PNORDE ") + PnordeBand::genreName(result.genre) + " " + keyName(result.key) + (!melody ? " chords" : result.lineKind == PnordeBand::bassLine ? " bass line" : " melody");
        const auto folder = PolyrhythmMIDIEditor::midiClipFolder();
        if (!folder.createDirectory()) return {};
        const auto file = folder.getChildFile(juce::File::createLegalFileName(stem) + ".mid");
        const auto bytes = PnordeMidiExport::writeFile(notes, bpm, stem.toStdString(), 0, controls, result.meter, result.bars * result.barSteps / 4.0);
        return file.replaceWithData(bytes.data(), bytes.size()) ? file : juce::File();
    }

    // ---- the window remembers ------------------------------------------------------------------
    // One "name=value" line per setting, kept in the project. Restoring shows the same
    // window and writes NOTHING (not even with LIVE on) until you change something.
    juce::String memory() const
    {
        auto m = settings();
        if (applied != 0) m.set("applied", juce::String(applied));
        if (markWritten != 0) m.set("lineMark", juce::String(markWritten));      // v0.21.0
        if (rollMark != 0) m.set("rollMark", juce::String(rollMark));            // v0.23.0
        juce::StringArray lines;
        for (const auto& k : m.getAllKeys()) lines.add(k + "=" + m[k]);
        return lines.joinIntoString("\n");
    }
    // Every setting with its name. memory() makes the text for the song from it. Never rename one.
    juce::StringPairArray settings() const
    {
        juce::StringPairArray m;
        const auto put = [&m](const char* key, int value) { m.set(key, juce::String(value)); };
        put("v", 1); put("page", page); put("selected", selected);
        put("genre", genre.getSelectedId()); put("mode", mode.getSelectedId()); put("performer", performer.getSelectedId());
        put("bars", bars.getSelectedId()); put("progression", progression.getSelectedId()); put("key", keySelect.getSelectedId());
        put("scale", scaleSelect.getSelectedId()); put("swing", swing.getSelectedId()); put("voicing", voicingSelect.getSelectedId());
        put("groove", grooveSelect.getSelectedId()); put("feel", feelSelect.getSelectedId()); put("meter", meterSelect.getSelectedId());
        put("complexity", juce::roundToInt(complexity.getValue())); put("extensions", juce::roundToInt(extensions.getValue()));
        put("human", juce::roundToInt(human.getValue())); put("depth", juce::roundToInt(grooveDepth.getValue())); put("balance", juce::roundToInt(balance.getValue()));
        put("length", juce::roundToInt(noteLength.getValue()));
        put("voiceLeading", voiceLeading.getToggleState() ? 1 : 0); put("bassNote", bassNote.getToggleState() ? 1 : 0);
        put("live", live.getToggleState() ? 1 : 0); put("sound", sound.getToggleState() ? 1 : 0); put("hear", hear.getToggleState() ? 1 : 0);
        put("humanTouched", humanTouched ? 1 : 0); put("depthTouched", grooveDepthTouched ? 1 : 0); put("balanceTouched", balanceTouched ? 1 : 0);
        put("ownScale", ownScale); put("newLength", newLength.getSelectedId()); put("overLane", overLane.getToggleState() ? 1 : 0);
        put("rhythm0", rhythms[0]); put("rhythm1", rhythms[1]); put("rhythm2", rhythms[2]);
        for (int i = 0; i < 3; ++i) if (taken[static_cast<size_t>(i)] >= 0) put(("taken" + juce::String(i)).toRawUTF8(), taken[static_cast<size_t>(i)]);
        if (!takes.empty()) { m.set("takes", takesAsText()); put("take", takeNow); }
        put("learnOn", learnOn.getSelectedId()); put("lesson", lesson); put("mine", mine ? 1 : 0); put("voicesSide", voicesSide);
        // v0.16.0 STRUM PATTERNS. Only "off" is written: a song without this line has its strums, so every
        // song from before v0.16.0 keeps them, and its number (songNumber) stays the same. "withRhythm" is
        // the older switch that only PLAY obeyed; it is still written so that an older PNORDE plays the same.
        if (!strumsOn) put("strums", 0);
        if (strumTopic) put("yourStrum", 1);                         // LEARN shows YOUR STRUM
        // v0.21.0 YOUR LINE: only what is not as usual
        const auto own = [&put](const char* key, int value, int usual) { if (value != usual) put(key, value); };
        own("yourLine", lineTopic ? 1 : 0, 0); own("lineOn", lineMelodyOn, 0); own("lineBassOn", lineBassOn, 0); own("lineTuning", lineBassTuning, -1); own("lineWay", lineWay, 0); own("linePart", linePart, 2);
        own("lineDown", lineDown ? 1 : 0, 0); own("lineChords", lineChords ? 1 : 0, 1); own("lineClick", lineClicks ? 1 : 0, 0); own("lineLanes", lineLanes ? 1 : 0, 0); own("practiceSong", practiceWhole ? 1 : 0, 0);
        own("practiceEven", practiceEven ? 1 : 0, 0); own("practiceStill", practiceStill ? 1 : 0, 1);
        own("moveAlong", moveAlong ? 1 : 0, 0);                      // v0.25.2 THE OTHERS (PnordeComposerChange.inl)
        own("yourPractice", drillTopic ? 1 : 0, 0); own("drillPair", drillPair ? 1 : 0, 0); own("drillPlain", drillPlain ? 1 : 0, 0); own("drillClick", drillTicks ? 1 : 0, 1);      // v0.25.3 PRACTICE
        if (strumSpeed.getSelectedId() != 3) put("strumSpeed", strumSpeed.getSelectedId());
        put("withRhythm", strumsOn ? 1 : 0);
        put("chordTab", chordTab); put("notesPerChord", notesPerChord); put("views", 15);
        m.set("seed", juce::String(static_cast<juce::int64>(options.seed)));
        juce::String freed;
        for (size_t i = 0; i < 64; ++i) freed << (freedFromOctave[i] ? "1" : "0");
        m.set("freed", freed);
        m.set("way", way);
        tuneSettings(m);
        if (mine && keptFor.isNotEmpty()) m.set("kept", keptFor);
        m.set("blocks", juce::String(prog.encode()));
        return m;
    }
    // One number for everything APPLY would write. Two songs with the same number are the same.
    juce::int64 songNumber() const
    {
        auto m = settings();
        for (const char* k : { "v", "page", "selected", "live", "hear", "withRhythm", "newLength", "bars", "progression", "extensions", "learnOn", "lesson", "yourStrum", "yourLine", "yourPractice", "drillPair", "drillPlain", "drillClick", "lineOn", "lineBassOn", "lineTuning", "lineWay", "linePart", "lineDown", "lineChords", "lineClick", "lineLanes", "practiceSong", "practiceEven", "practiceStill", "moveAlong", "strumSpeed", "voicesSide", "chordTab", "notesPerChord", "views", "takes", "take", "kept" }) m.remove(k);
        // v0.21.0: what you chose for the other kind of line makes no difference to the song
        for (const auto& k : juce::StringArray(m.getAllKeys()))
            if (k.startsWith("tune") && k != "tuneKind" && k != "tuneStay" && k != "tuneFit" && k.startsWith("tuneBass") != (tune.kind == PnordeBand::bassLine)) m.remove(juce::StringRef(k));
        if (tuneIsOffer()) for (const auto& k : juce::StringArray(m.getAllKeys())) if (k.startsWith("tune")) m.remove(juce::StringRef(k));      // no melody, no wishes
        juce::String all;
        for (const auto& k : m.getAllKeys()) all << k << "=" << m[k] << "\n";
        return all.hashCode64() | 1;
    }
    // Opens what memory() saved, also from older versions. What is missing stays as it is.
    void restore(const juce::String& text)
    {
        juce::StringPairArray m;
        for (const auto& line : juce::StringArray::fromLines(text.substring(0, 32768)))
            if (const int eq = line.indexOfChar('='); eq > 0 && eq < 24) m.set(line.substring(0, eq), line.substring(eq + 1));
        if (m["v"].getIntValue() != 1) return;
        restoring = true;
        const auto id = [&m](juce::ComboBox& box, const char* key)
        { const int value = m[key].getIntValue(); if (m.containsKey(key) && box.indexOfItemId(value) >= 0) box.setSelectedId(value, juce::dontSendNotification); };
        const auto flag = [&m](juce::Button& b, const char* key) { if (m.containsKey(key)) b.setToggleState(m[key].getIntValue() != 0, juce::dontSendNotification); };
        const auto whole = [&m](const char* key, int otherwise) { return m.containsKey(key) ? m[key].getIntValue() : otherwise; };
        showControls(m);
        for (const auto& [box, key] : std::initializer_list<std::pair<juce::ComboBox*, const char*>> { { &mode, "mode" }, { &keySelect, "key" }, { &meterSelect, "meter" }, { &newLength, "newLength" }, { &learnOn, "learnOn" } }) id(*box, key);
        tuneRestore(m);
        flag(live, "live"); flag(hear, "hear");
        strumsOn = whole("strums", 1) != 0;                          // no line = a song from before v0.16.0: it has strums
        applied = m["applied"].getLargeIntValue(); markWritten = m["lineMark"].getLargeIntValue(); rollMark = m["rollMark"].getLargeIntValue();
        voicesSide = juce::jlimit(0, 1, whole("voicesSide", 0));
        // Songs from before v0.15.0 (no "views") open on the exact shapes: YOUR CHORDS, and YOUR SONG on the LEARN page.
        const bool viewed = m.containsKey("views");
        chordTab = viewed ? juce::jlimit(0, yourChords, whole("chordTab", yourChords)) : yourChords; notesPerChord = juce::jlimit(3, 5, whole("notesPerChord", 3));
        for (int i = 0; i < 3; ++i)
        {
            const int p = whole(("rhythm" + juce::String(i)).toRawUTF8(), -1);
            rhythms[static_cast<size_t>(i)] = p >= 0 && PnordeStrum::validIndex(p) == p ? p : -1;
            const int t = whole(("taken" + juce::String(i)).toRawUTF8(), -1);
            taken[static_cast<size_t>(i)] = p < 0 && t >= 0 && PnordeStrum::isLibrary(t) ? t : -1;
        }
        takesFromText(m["takes"], whole("take", 0));
        if (m.containsKey("seed")) options.seed = static_cast<std::uint32_t>(m["seed"].getLargeIntValue()) | 1u;
        ownScale = whole("ownScale", -1); if (ownScale >= PnordeScales::count) ownScale = -1;
        keyNow = juce::jmax(0, keySelect.getSelectedId() - 1); meterNow = juce::jmax(0, meterSelect.getSelectedId() - 1);
        mine = whole("mine", 0) != 0; way = m["way"].substring(0, 40); keptFor = mine ? m["kept"].substring(0, 24) : juce::String();
        lesson = viewed ? juce::jlimit(-1, static_cast<int>(PnordeTheory::lessons().size()) - 1, whole("lesson", -1)) : -1;
        strumTopic = lesson < 0 && whole("yourStrum", 0) != 0; strumChosen = -1; strumStep = 0;
        const auto own = [&m](const char* key, int low, int high, int usual) { return m.containsKey(key) ? juce::jlimit(low, high, m[key].getIntValue()) : usual; };
        lineTopic = lesson < 0 && own("yourLine", 0, 1, 0) != 0; lineMelodyOn = own("lineOn", 0, 7, 0); lineBassOn = own("lineBassOn", 0, 7, 0); lineBassTuning = own("lineTuning", -1, static_cast<int>(PnordeFingering::bassTunings().size()) - 1, -1);
        lineWay = own("lineWay", 0, PnordeFingering::wayCount - 1, 0); linePart = own("linePart", 0, 2, 2); lineDown = own("lineDown", 0, 1, 0) != 0; lineChords = own("lineChords", 0, 1, 1) != 0;
        lineClicks = own("lineClick", 0, 1, 0) != 0; lineLanes = own("lineLanes", 0, 1, 0) != 0; practiceWhole = own("practiceSong", 0, 1, 0) != 0; lineChosen = 0;
        moveAlong = own("moveAlong", 0, 1, 0) != 0; practiceEven = own("practiceEven", 0, 1, 0) != 0; practiceStill = own("practiceStill", 0, 1, 1) != 0;
        drillTopic = lesson < 0 && own("yourPractice", 0, 1, 0) != 0; drillPair = own("drillPair", 0, 1, 0) != 0; drillPlain = own("drillPlain", 0, 1, 0) != 0; drillTicks = own("drillClick", 0, 1, 1) != 0;
        strumSpeed.setSelectedId(juce::jlimit(1, 3, whole("strumSpeed", 3)), juce::dontSendNotification);
        if (m.containsKey("blocks")) { prog = PnordeProgression::Progression::decode(m["blocks"].toStdString()); source.clear(); }     // v0.15.0: not the name of the chords this window started with
        else
        {   // a project from before v0.12.0: the same settings and seed give the same chords
            auto o = oldOptions(m);
            if (const auto r = PnordeBand::generate(o); r.valid && r.userError.empty()) { prog = PnordeProgression::Progression::fromResult(r); ownScale = r.scale; }
        }
        selected = juce::jlimit(-1, prog.size() - 1, whole("selected", prog.empty() ? -1 : 0));
        past.clear(); future.clear();
        setPage(whole("page", chordsPage));   // shows the same preview - nothing is applied
        restoring = false;
        restored = true;
        repaint();
    }

private:
    const ThemeDefinition palette;                       // stands first: some parts below are made with it
    using Chord = PnordeTheory::Chord;
    using Voicing = PnordeVoiceLeading::Voicing;

    // ---- small things used everywhere --------------------------------------------------------------
    static std::uint32_t newSeed() { return static_cast<std::uint32_t>(juce::Random::getSystemRandom().nextInt()) | 1u; }
    static const char* keyName(int k) { static const char* n[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return n[juce::jlimit(0, 11, k)]; }
    static juce::String utf8(const std::string& s) { return juce::String::fromUTF8(s.c_str()); }
    // v0.25.0 NUMERALS (PnordeNumerals.h): a chord has two names here, the big one and a small one beside it. Usually
    // that is "Dm7" and "ii7"; with NUMERALS on it is the other way round.
    juce::String nameOf(const Chord& c) const { return PnordeNumerals::on() ? romanOf(c) : lettersOf(c); }
    juce::String sideNameOf(const Chord& c) const { return PnordeNumerals::on() ? lettersOf(c) : romanOf(c); }
    // The same for a single note that means a chord: "pulls to F", "pulls to IV".
    juce::String placeText(int pitchClass) const { return PnordeNumerals::on() ? utf8(PnordeNumerals::degree(pitchClass, keyNow)) : rootText(pitchClass); }
    // And for a chord of the CHORD lane, which comes with its name.
    juce::String laneNameOf(const std::string& symbol) const { return utf8(PnordeNumerals::shown(writtenOut(utf8(symbol)).toStdString(), keyNow)); }
    void switchNumerals()
    {
        if (auto* window = findParentComponentOfClass<PnordeNumerals::Switch>()) window->setNumerals(!PnordeNumerals::on()); else PnordeNumerals::on() = !PnordeNumerals::on();
        arrows.leave(true); showPage(page);
        if (picker.isVisible()) openPicker(pickBlock, pickSame);         // the chord stands in its title
        say(PnordeNumerals::on() ? "Chords are numerals now: their place in your key. The small name beside them is the one in letters." : "Chords have their names in letters again.");
    }
    // Names in this window are written out ("Cmaj7", "Bm7b5", "Bdim") so nobody has to know the signs.
    // v0.21.0: with the root's name in your key (rootOf, PnordeComposerPlay.inl).
    juce::String lettersOf(const Chord& c) const
    {
        if (const int k = PnordeTheory::kindIndex(c); k >= 0 && juce::String(PnordeTheory::kinds()[static_cast<size_t>(k)].label) == "7alt")
            return utf8(rootOf(c)) + "7alt" + (c.bass >= 0 ? "/" + spelled(c, c.bass) : juce::String());
        auto plain = c; plain.bass = -1;
        size_t used = 0;
        const auto text = PnordeTheory::symbol(plain);
        PnordeSpelling::read(text, 0, used);
        return writtenOut(utf8(rootOf(c) + text.substr(used))) + (c.bass >= 0 && c.bass != c.root ? "/" + spelled(c, c.bass) : juce::String());
    }
    // Turns the short jazz signs (triangle, o with a stroke, ring) into words everybody can
    // read: maj7, m7b5, dim. Every page of this window writes its chord names through this.
    static juce::String writtenOut(const juce::String& symbol)
    {
        static const juce::String triangle = utf8("\xce\x94"), slashedO = utf8("\xc3\xb8"), ring = utf8("\xc2\xb0");
        return symbol.replace("m" + triangle, "m maj").replace(triangle, "maj").replace(slashedO + "7", "m7b5").replace(ring, "dim");
    }
    juce::String romanOf(const Chord& c) const { return utf8(PnordeNumerals::of(lettersOf(c).toStdString(), keyNow)); }
    bool fits(const Chord& c) const { return PnordeTheory::inKey(c, keyNow, scaleNow()); }
    juce::Colour roleColour(const Chord& c) const
    {
        const auto r = PnordeTheory::roleOf(c, keyNow, scaleNow());
        return r == PnordeTheory::home ? palette.teal : r == PnordeTheory::away ? palette.lavender : palette.coral;
    }
    juce::Colour partColour(int part) const     // root, third, fifth, seventh, colour
    { const juce::Colour c[] { palette.amber, palette.teal, palette.lavender, palette.coral, palette.ink.interpolatedWith(palette.middle, 0.35f) }; return c[juce::jlimit(0, 4, part)]; }
    // v0.23.1: the colour of a note: its job in the chord, or its letter (gear > Accessibility).
    juce::Colour noteColour(const Chord& c, int note) const
    { return PnordeAccess::now().letters ? PnordeAccess::nameColour(spelled(c, note), palette.paper.getPerceivedBrightness() < 0.5f) : partColour(PnordeTheory::partOf(c, note)); }
    juce::Colour over(juce::Colour tint, float amount) const { return palette.paper.interpolatedWith(tint, amount); }
    int barBeats() const { return PnordeBand::beatsPerBar(meterNow); }
    // The scale that decides what is grey: yours, else the one the progression came with, else the best fit.
    int scaleNow() const
    {
        if (const int id = scaleSelect.getSelectedId(); id > 1) return id - 2;
        if (ownScale >= 0) return ownScale;
        std::vector<PnordeBand::ChordToken> tokens;
        for (const auto& b : prog.blocks) tokens.push_back(PnordeTheory::toToken(b.chord, keyNow));
        return PnordeBand::user::guessScale(tokens);
    }
    Chord liveChord; int liveBlock = -1;                 // v0.23.1: while a note of this chord is dragged on page 2, its name now
    Chord chordAt(int i) const { return i >= 0 && i == liveBlock ? liveChord : prog.has(i) ? prog.blocks[static_cast<size_t>(i)].chord : Chord {}; }
    // One line about a chord: its name, its place in the key, its notes.
    juce::String describe(const Chord& c) const
    {
        juce::String s = nameOf(c) + "   " + sideNameOf(c) + "   ";
        juce::StringArray notes;
        for (int n : PnordeTheory::listNotes(PnordeTheory::notesOf(c), c.root)) notes.add(spelled(c, n));
        s << notes.joinIntoString(" ") << "   (" << juce::String(PnordeTheory::recipe(c)) << ")\n";
        const auto& list = PnordeTheory::kinds();
        if (const int k = PnordeTheory::kindIndex(c); k >= 0) s << list[static_cast<size_t>(k)].feel << ". ";
        if (!fits(c))
        {
            juce::StringArray outside;
            for (int n : PnordeTheory::listNotes(PnordeTheory::outsideNotes(c, keyNow, scaleNow()), c.root)) outside.add(spelled(c, n));
            s << "Outside your key: " << outside.joinIntoString(", ") << ".";
        }
        else s << "In your key: " << PnordeTheory::roleName(PnordeTheory::roleOf(c, keyNow, scaleNow())) << ".";
        return s;
    }
    static float widthOf(const juce::Font& f, const juce::String& text) { return juce::GlyphArrangement::getStringWidth(f, text); }
    void say(const juce::String& words) { message = words; repaint(); }
    void small(juce::Graphics& g, const juce::String& text, int x, int y, int w, juce::Colour colour, int h = 26) const
    {
        g.setColour(PnordeStyle::readableOn(palette.paper, colour)); g.setFont(font(12, true));
        PnordeText::draw(g, text, x, y, w, h, juce::Justification::centredLeft);
    }
    void add(int where, juce::Component& c) { addChildComponent(c); if (where >= 0) parts[static_cast<size_t>(where)].push_back(&c); else c.setVisible(true); }
    void button(int where, juce::TextButton& b, const juce::String& text, const juce::String& tip, std::function<void()> click)
    {
        add(where, b);
        b.setButtonText(text); b.setTooltip(tip); b.onClick = std::move(click);
        b.setColour(juce::TextButton::buttonColourId, palette.middle);
        b.setColour(juce::TextButton::textColourOffId, palette.ink);
        b.setWantsKeyboardFocus(false);
    }
    void tint(juce::TextButton& b, juce::Colour c)
    { b.setColour(juce::TextButton::buttonColourId, c.brighter(0.2f)); b.setColour(juce::TextButton::textColourOffId, c.contrasting(1.0f)); }
    void toggle(int where, PnordeGeneratorToggle& t, bool on, const juce::String& tip)
    {
        add(where, t);
        t.setThemeColours(palette.ink, palette.teal); t.setToggleState(on, juce::dontSendNotification); t.setTooltip(tip);
        t.onClick = [this] { changed(); };
    }
    void combo(int where, juce::ComboBox& box, const juce::String& tip) { add(where, box); combos.push_back(&box); box.setTooltip(tip); box.onChange = [this] { changed(); }; }
    void slider(int where, juce::Slider& s, int start, juce::Colour accent, const juce::String& tip)
    {
        add(where, s);
        dress(s, start, accent, tip);
        s.onValueChange = [this] { changed(); };
    }
    // The looks of a slider from 0 to 100.
    void dress(juce::Slider& s, int start, juce::Colour accent, const juce::String& tip)
    {
        s.setRange(0, 100, 1); s.setValue(start, juce::dontSendNotification);
        s.setSliderStyle(juce::Slider::LinearHorizontal); s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 40, 22); s.setTooltip(tip);
        s.setColour(juce::Slider::trackColourId, accent); s.setColour(juce::Slider::thumbColourId, accent.brighter(0.3f));
        s.setColour(juce::Slider::backgroundColourId, palette.middle); s.setColour(juce::Slider::textBoxBackgroundColourId, palette.paper);
        s.setColour(juce::Slider::textBoxTextColourId, palette.ink); s.setColour(juce::Slider::textBoxOutlineColourId, accent);
    }
    // Rope between two points: `sag` pixels of slack. Used for copying and for sliding voices.
    void paintRope(juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, juce::Colour colour, bool glow, float sag) const
    {
        juce::Path p; p.startNewSubPath(a);
        const float dx = b.x - a.x;
        p.cubicTo(a.x + dx * 0.32f, a.y + sag, b.x - dx * 0.32f, b.y + sag, b.x, b.y);
        if (glow) { g.setColour(colour.withAlpha(0.20f)); g.strokePath(p, juce::PathStrokeType(10.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
        g.setColour(colour); g.strokePath(p, juce::PathStrokeType(3.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path twist;                                    // the strands
        const float dash[] { 3.0f, 4.0f };
        juce::PathStrokeType(1.4f).createDashedStroke(twist, p, dash, 2);
        g.setColour(colour.contrasting(0.75f).withAlpha(0.55f)); g.fillPath(twist);
        for (const auto end : { a, b }) { g.setColour(colour.brighter(0.4f)); g.fillEllipse(end.x - 3.5f, end.y - 3.5f, 7.0f, 7.0f); }
    }

    // what is being dragged: a chord, the copy rope, an edge, a table cell, a .mid clip or a voice
    struct Drag
    {
        enum Kind { none, block, rope, edge, cell, midi, dot, card } kind = none;      // card = a chord of the STRUM page: its strum, or the chord itself
        int index = -1, voice = -1, note = 0;
        bool moved = false, tying = false;
        Chord chord;
        juce::Point<float> from, at;
    } drag;

    // ---- what is under the mouse ----------------------------------------------------------------------
    struct Spot
    {
        enum Kind { none, block, handle, edge, cross, end, cell, next, midi,        // everywhere / CHORDS
                    row, dot, rope, tuningBox, capoBox, pick,                       // VOICES (pick = a shape of THIS CHORD)
                    lessonRow, card, strumMoment, lineNote,                         // LEARN (strumMoment = one step of YOUR STRUM, lineNote = one note of YOUR LINE)
                    drillCard,                                                      // LEARN, PRACTICE: chord `index`, voice 0 = NOW, 1 = NEXT (v0.25.3)
                    shape,                                                          // a picture of block `index`, CHORDS and VOICES
                    tuneNote, tuneColumn,                                           // MELODY: a note, the chord under it
                    songCard,                                                       // STRUM: the card of chord `index`, voice = a CardPart
                    change } kind = none;                                           // v0.25.2: the CHANGE button of a block
        int index = -1, voice = -1;
        Chord chord;
        bool operator==(const Spot& o) const noexcept { return kind == o.kind && index == o.index && voice == o.voice && chord == o.chord; }
    } hover;
    // What is under the mouse on this page.
    Spot spotAt(juce::Point<float> p) const
    {
        for (int h = 0; h < 2; ++h) if (midiHandle(h).contains(p)) return { Spot::midi, h, -1, {} };
        if (cardsShown()) return songCardSpot(p);
        const auto s = stripShape();
        if (s.area.expanded(2.0f).contains(p))
        {
            for (int i = 0; i < prog.size(); ++i)
            {
                const auto rects = pieces(s, i);
                const auto& last = rects.back();
                for (const auto& r : rects)
                {
                    if (!r.contains(p)) continue;
                    if (&r == &last && changeBox(last).contains(p)) return { Spot::change, i, -1, {} };
                    if (&r == &last && copyHandle(last).expanded(4.0f).contains(p)) return { Spot::handle, i, -1, {} };
                    if (&r == &last && p.x > r.getRight() - juce::jmin(10.0f, r.getWidth() * 0.3f) && !(last.getWidth() > 60.0f && crossBox(last).contains(p))) return { Spot::edge, i, -1, {} };
                    if (&r == &last && last.getWidth() > 60.0f && crossBox(last).expanded(2.0f).contains(p)) return { Spot::cross, i, -1, {} };
                    return { Spot::block, i, -1, {} };
                }
            }
            return { Spot::end, -1, -1, {} };
        }
        return page == chordsPage ? chordsSpot(p) : page == strumPage ? Spot {} : page == voicesPage ? voicesSpot(p) : page == melodyPage ? melodySpot(p) : learnSpot(p);
    }

    // v0.24.0: where the thing under the mouse is, for the brackets that follow it.
    juce::Rectangle<float> spotUnder(juce::Point<float> p) const override
    {
        if (drag.kind != Drag::none || askBox.open() || guideOpen()) return {};
        const auto s = spotAt(p);
        if (s.kind == Spot::none || s.kind == Spot::end || s.kind == Spot::rope) return {};
        const auto part = [](const Spot& a) { return a.kind == Spot::handle || a.kind == Spot::edge || a.kind == Spot::cross || a.kind == Spot::change ? int(Spot::block) : int(a.kind); };
        if (part(s) == Spot::block) { for (const auto& r : pieces(stripShape(), s.index)) if (r.contains(p)) return r; return {}; }
        if (const auto r = zoomArea(s); s.kind != Spot::songCard && r.contains(p)) return r;
        if (s.kind == Spot::songCard) return songCardBounds(s.index).getIntersection(cardsArea());
        if (seen == s && seenBox.contains(p)) return seenBox;
        seen = s;
        return seenBox = boxAround(p, getLocalBounds().toFloat(), [&](juce::Point<float> q) { return spotAt(q) == s; });
    }
    mutable Spot seen; mutable juce::Rectangle<float> seenBox;

    // ---- the strip ----------------------------------------------------------------------------------------
    // 1 row up to 8 bars, 2 rows up to 16. A free bar at the end invites the next chord.
    struct Strip { juce::Rectangle<float> area; int bars = 0, rows = 1, perRow = 4, bar = 4; float beat = 1.0f, height = 1.0f; };
    static juce::Rectangle<float> stripArea() { return { 28.0f, 112.0f, 866.0f, 86.0f }; }
    Strip stripShape() const
    {
        if (held) return *held;                          // an edge is being dragged
        Strip s;
        s.area = stripArea(); s.bar = barBeats();
        s.bars = (prog.beats() + s.bar - 1) / s.bar;
        const int shown = juce::jmax(4, s.bars + (s.bars < 8 || (s.bars > 8 && s.bars < PnordeProgression::maxBars) ? 1 : 0));
        s.rows = shown > 8 ? 2 : 1; s.perRow = shown > 8 ? 8 : shown;
        s.beat = s.area.getWidth() / static_cast<float>(s.perRow * s.bar);
        s.height = s.area.getHeight() / static_cast<float>(s.rows);
        return s;
    }
    static juce::Rectangle<float> rowOf(const Strip& s, int row)
    { return juce::Rectangle<float>(s.area.getX(), s.area.getY() + s.height * static_cast<float>(row), s.area.getWidth(), s.height).withTrimmedTop(s.rows == 1 ? 13.0f : 1.0f).withTrimmedBottom(s.rows == 1 ? 0.0f : 2.0f); }
    std::vector<juce::Rectangle<float>> pieces(const Strip& s, int i) const      // a long chord may continue on the next row
    {
        std::vector<juce::Rectangle<float>> out;
        const int perRow = s.perRow * s.bar;
        int at = prog.startOf(i), left = prog.has(i) ? prog.blocks[static_cast<size_t>(i)].beats : 0;
        while (left > 0)
        {
            const int row = at / perRow, x = at % perRow, n = juce::jmin(left, perRow - x);
            const auto r = rowOf(s, row);
            out.push_back({ r.getX() + s.beat * static_cast<float>(x) + 1.0f, r.getY(), s.beat * static_cast<float>(n) - 2.0f, r.getHeight() });
            at += n; left -= n;
        }
        if (out.empty()) out.push_back({});
        return out;
    }
    float beatAt(const Strip& s, juce::Point<float> p, bool free = false) const
    {
        const int row = juce::jlimit(0, s.rows - 1, static_cast<int>((p.y - s.area.getY()) / s.height));
        const float x = (p.x - s.area.getX()) / s.beat;
        return static_cast<float>(row * s.perRow * s.bar) + (free ? juce::jmax(0.0f, x) : juce::jlimit(0.0f, static_cast<float>(s.perRow * s.bar) - 0.01f, x));
    }
    juce::Rectangle<float> markAt(const Strip& s, int before) const              // the line that shows where a chord will go
    {
        const auto r = before < prog.size() ? pieces(s, before).front() : prog.empty() ? rowOf(s, 0).withWidth(0.0f) : pieces(s, prog.size() - 1).back();
        const float x = before < prog.size() || prog.empty() ? r.getX() - 1.0f : r.getRight() + 1.0f;
        return { x - 1.5f, r.getY(), 3.0f, r.getHeight() };
    }
    struct Drop { int onto = -1, before = -1; } drop;
    Drop dropAt(juce::Point<float> p, bool mayLandOn) const
    {
        const auto s = stripShape();
        if (!s.area.expanded(8.0f, 16.0f).contains(p)) return {};
        const int i = prog.blockAtBeat(static_cast<int>(beatAt(s, p)));
        if (i < 0) return { -1, prog.size() };
        const float from = static_cast<float>(prog.startOf(i)), part = (beatAt(s, p) - from) / static_cast<float>(prog.blocks[static_cast<size_t>(i)].beats);
        if (mayLandOn && part > 0.22f && part < 0.78f && !(drag.kind == Drag::rope && i == drag.index)) return { i, -1 };
        return { -1, part < 0.5f ? i : i + 1 };
    }
    static juce::Rectangle<float> crossBox(juce::Rectangle<float> r) { return { r.getRight() - 21.0f, r.getY() + 3.0f, 13.0f, 13.0f }; }
    static juce::Rectangle<float> copyHandle(juce::Rectangle<float> r) { return { r.getRight() - 20.0f, r.getY() + (r.getHeight() > 50.0f ? 34.0f : 16.0f), 10.0f, 10.0f }; }
    // v0.21.0: "BAR 1  2  3  4" above the chords: where a bar begins, and where its beats are.
    void paintBarNames(juce::Graphics& g, const Strip& s, int bar, float x) const
    {
        const float alpha = bar < s.bars ? 1.0f : 0.45f, y = s.area.getY() - 2.0f;
        const auto big = font(11.0f, true);
        const auto name = (s.beat * static_cast<float>(s.bar) > 74.0f ? "BAR " : "") + juce::String(bar + 1);
        g.setColour(palette.ink.withAlpha(0.95f * alpha)); g.setFont(big);
        PnordeText::draw(g, name, juce::Rectangle<float>(x + 3.0f, y, 60.0f, 14.0f), juce::Justification::centredLeft);
        g.setColour(palette.ink.withAlpha(0.62f * alpha)); g.setFont(PnordeFonts::mono(9.5f, false));
        const float room = x + 3.0f + widthOf(big, name) + 5.0f;
        for (int k = 1; k < s.bar; ++k)
            if (const float at = x + s.beat * static_cast<float>(k); at > room && s.beat > 11.0f)
                PnordeText::draw(g, juce::String(k + 1), juce::Rectangle<float>(at - 1.0f, y, 20.0f, 14.0f), juce::Justification::centredLeft);
    }
    // The strong lines: here a new bar begins, also in the middle of a long chord.
    void paintBarLines(juce::Graphics& g, const Strip& s) const
    {
        for (int b = 0; b < s.rows * s.perRow; ++b)
        {
            const auto row = rowOf(s, b / s.perRow);
            const float x = row.getX() + s.beat * static_cast<float>(s.bar * (b % s.perRow));
            const bool on = b <= s.bars;
            const bool inside = b > 0 && b < s.bars && prog.startOf(prog.blockAtBeat(b * s.bar)) != b * s.bar;
            g.setColour(palette.ink.withAlpha(on ? (inside ? 0.40f : 0.85f) : 0.25f)); g.fillRect(x - 1.0f, row.getY() - (s.rows == 1 ? 11.0f : 0.0f), 2.0f, row.getHeight() + (s.rows == 1 ? 11.0f : 0.0f));
        }
    }
    // "1 BAR", "2 BEATS": how long a chord lasts.
    juce::String lengthName(int beats) const
    {
        const int bar = barBeats();
        if (beats % bar == 0) return juce::String(beats / bar) + (beats == bar ? " BAR" : " BARS");
        if (beats * 2 == bar) return "HALF A BAR";
        return juce::String(beats) + (beats == 1 ? " BEAT" : " BEATS");
    }
    // The strip with the progression: one block for every chord.
    void paintStrip(juce::Graphics& g)
    {
        const auto s = stripShape();
        const bool unused = overLaneNow();
        for (int b = 0; b < s.rows * s.perRow; ++b)
        {
            const auto row = rowOf(s, b / s.perRow);
            const float w = s.beat * static_cast<float>(s.bar), x = row.getX() + w * static_cast<float>(b % s.perRow);
            g.setColour(palette.middle.withAlpha(b < s.bars ? 0.34f : 0.16f));
            g.fillRect(x + 0.5f, row.getY(), w - 1.0f, row.getHeight());
            for (int k = 1; k < s.bar; ++k) { g.setColour(palette.ink.withAlpha(0.16f)); g.fillRect(x + s.beat * static_cast<float>(k), row.getBottom() - 8.0f, 1.0f, 8.0f); }
            if (s.rows == 1) paintBarNames(g, s, b, x);
            if (b == s.bars && b >= 1)
            {
                g.setColour(palette.ink.withAlpha(0.35f)); g.setFont(font(20, true));
                PnordeText::draw(g, "+", juce::Rectangle<float>(x, row.getY(), w, row.getHeight()), juce::Justification::centred);
            }
        }
        if (prog.empty())
        {
            g.setColour(palette.ink.withAlpha(0.75f)); g.setFont(font(14, true));
            PnordeText::draw(g, "Your progression goes here:  click a chord  /  drag one in  /  GENERATE  /  drop a .mid file", s.area.withTrimmedTop(12.0f), juce::Justification::centred);
        }
        for (int i = 0; i < prog.size(); ++i)
        {
            const auto rects = pieces(s, i);
            const auto c = chordAt(i);
            const auto colour = roleColour(c);
            const bool in = fits(c), here = i == selected, lit = playingBlock == i, moving = drag.kind == Drag::block && drag.moved && drag.index == i;
            for (const auto& r : rects)
            {
                const auto shape = PnordeStyle::chamfer(r, 6.0f, true, false, &r == &rects.back(), false);
                const auto body = over(colour, lit ? 0.85f : here ? 0.46f : 0.26f).withAlpha(moving || unused ? 0.35f : 1.0f);
                g.setColour(body); g.fillPath(shape);
                g.setColour(colour.withMultipliedAlpha(unused ? 0.45f : 1.0f)); g.fillRect(r.getX() + 6.0f, r.getY(), r.getWidth() - 6.0f, 2.5f);
                g.setColour(here ? palette.ink : colour.withAlpha(0.9f)); g.strokePath(shape, juce::PathStrokeType(here ? 1.8f : 1.0f));
            }
            const auto& r = rects.front();
            const auto ink = PnordeStyle::readableOn(over(colour, lit ? 0.85f : here ? 0.46f : 0.26f), palette.ink).withMultipliedAlpha(unused ? 0.5f : 1.0f);      // resting chords are pale
            // three lines: the name, its place in the key, the strum (paintMarks)
            const auto text = r.reduced(4.0f, 0.0f);
            g.setColour(ink); g.setFont(font(s.rows == 1 ? 17.0f : 12.5f, true));
            const bool over_ = hover.index == i && (hover.kind == Spot::block || hover.kind == Spot::handle || hover.kind == Spot::edge || hover.kind == Spot::cross || hover.kind == Spot::change);
            const bool tools = (over_ || here) && !drag.moved && !unused;
            const float forButton = tools && rects.size() == 1 && !changeBox(r).isEmpty() ? juce::jmin(r.getRight() - changeBox(r).getX(), r.getWidth() * 0.5f) : 0.0f;       // the name makes room for CHANGE
            PnordeText::fitted(g, nameOf(c), text.withTrimmedRight(forButton).withTrimmedTop(s.rows == 1 ? 4.0f : 2.0f).withHeight(s.rows == 1 ? 27.0f : 15.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.5f);
            g.setColour(ink.withAlpha(0.82f)); g.setFont(font(s.rows == 1 ? 11.0f : 9.0f, true));
            PnordeText::fitted(g, sideNameOf(c) + (in ? "" : " *"), text.withTrimmedTop(s.rows == 1 ? 31.0f : 17.0f).withHeight(s.rows == 1 ? 15.0f : 10.0f).withTrimmedRight(18.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
            {   // v0.21.0: how long it lasts, on the right, where there is room for it
                const auto f = font(10.0f, true);
                const auto words = lengthName(prog.blocks[static_cast<size_t>(i)].beats);
                const float used = widthOf(font(11.0f, true), sideNameOf(c) + " *") + 12.0f;
                if (s.rows == 1 && rects.back().getWidth() > used + widthOf(f, words) + 30.0f)
                { g.setColour(ink.withAlpha(0.70f)); g.setFont(f); PnordeText::draw(g, words, juce::Rectangle<float>(rects.back().getRight() - 30.0f - widthOf(f, words), r.getY() + 31.0f, widthOf(f, words) + 3.0f, 15.0f), juce::Justification::centredRight); }
            }
            const auto& last = rects.back();
            if ((over_ || here) && !drag.moved)
            {
                const auto knob = copyHandle(last);
                const bool hot = hover.kind == Spot::handle && hover.index == i;
                g.setColour(palette.paper.withAlpha(0.9f)); g.fillEllipse(knob.expanded(hot ? 4.0f : 2.5f));
                g.setColour(PnordeStyle::readableOn(palette.paper, palette.amber)); g.drawEllipse(knob.expanded(hot ? 2.0f : 0.5f), 1.8f);
                g.fillEllipse(knob.reduced(3.2f));
                g.setColour(ink.withAlpha(hover.kind == Spot::edge && hover.index == i ? 1.0f : 0.45f));
                g.fillRect(last.getRight() - 4.0f, last.getCentreY() - 9.0f, 1.5f, 18.0f);
                if (!unused) paintChange(g, last, (hover.kind == Spot::change && hover.index == i) || (here && changing()));
                if (last.getWidth() > 60.0f && over_)
                {
                    const auto x = crossBox(last).reduced(3.0f);
                    g.setColour(ink.withAlpha(hover.kind == Spot::cross ? 1.0f : 0.6f));
                    g.drawLine({ x.getTopLeft(), x.getBottomRight() }, 1.8f); g.drawLine({ x.getTopRight(), x.getBottomLeft() }, 1.8f);
                }
            }
        }
        paintBarLines(g, s);
        paintMarks(g, s);
        paintWhere(g, s);
        // v0.17.0: MELODY ONLY over the CHORD lane used to say so in the middle of the chords, on every page. Now
        // the chords are pale, the line below the title says why (paintTop), and USE THESE CHORDS ends it.
    }

    // ---- editing --------------------------------------------------------------------------------------------
    struct Take { PnordeFlow::Trio pick { -1, -1, -1 }; std::uint32_t seed = 1; };      // v0.14.0: one NEW PERFORMANCE: its strums and its timing
    // v0.15.0: the wishes for the melody. PnordeComposerMelody.inl shows and explains them.
    struct Tune
    {
        bool on = false;                                 // false = the melody maker of PNORDE before v0.15.0 (older songs)
        int chordNotes = 72, tension = 60, busy = 45, shape = PnordeMelody::arch, above = PnordeMelody::aboveSixths, height = 0;
        bool stay = false;                               // STAY IN THE SCALE
        bool fit = false;                                // v0.23.0 FIT TO GENRE (false = a line from before)
        std::uint32_t seed = 1;
        // v0.21.0: PnordeBand::LineKind, the colour and the jumps of a melody, and everything about the bass line
        int kind = PnordeBand::melodyLine, colour = PnordeMelody::sweet, moves = PnordeMelody::aMix, reach = 50, repeats = 50;
        int bassIdea = -1, bassTwist = 0, bassBusy = 50, bassLong = 50, bassLead = 50, bassStrings = 0;      // bassStrings: 0 = four, 1 = five, 2 = synth
        std::uint32_t bassSeed = 0;                      // 0 = the idea as it was written down
        bool bassUp = false;
        int mode = PnordeBand::chordsOnly + 1;           // only for UNDO: what the switch said
    };
    Tune tune;
    struct Moment { PnordeProgression::Progression prog; juce::String way; bool mine; int selected, ownScale; std::array<int, 3> rhythms; PnordeFlow::Trio taken; std::vector<Take> takes; int takeNow; std::uint32_t seed; juce::String keptFor; Tune tune; bool strums;
                    int key = 0, meter = 0; bool shifted = false; juce::StringPairArray controls; };        // v0.18.0: KEY and METER come back, too; shifted = the step from here was WHOLE SONG
    std::vector<Moment> past, future;
    Moment now() const { return { prog, way, mine, selected, ownScale, rhythms, taken, takes, takeNow, options.seed, keptFor, tuneNow(), strumsOn, keyNow, meterNow, false, controlsNow() }; }
    void take(const Moment& m) { prog = m.prog; way = m.way; mine = m.mine; selected = m.selected; ownScale = m.ownScale; rhythms = m.rhythms; taken = m.taken; takes = m.takes; takeNow = m.takeNow; options.seed = m.seed; keptFor = m.keptFor; strumsOn = m.strums; setKeyNow(m.key); meterNow = m.meter; meterSelect.setSelectedId(meterNow + 1, juce::dontSendNotification); showControls(m.controls); showTune(m.tune); travelling = true; changed(); travelling = false; }
    // v0.25.2: UNDO knows every setting of the song, not only the chords. `settled` is the song after the last change;
    // that is what a step goes back to. A change made with edit() says so before it happens (keepForUndo). Every other
    // one, a genre, a slider, a switch, is noticed in changed(): the song is not what it was, so it becomes a step.
    // Pulling a slider is one step, however long you pull (sameGesture).
    Moment settled; juce::String settledText;
    bool kept = false, travelling = false, noticed = false;
    juce::Time gesture; juce::uint32 lastStep = 0; juce::String lastPart;
    void keepForUndo()
    {
        auto m = settled; m.selected = selected; m.shifted = false;
        past.push_back(std::move(m)); if (past.size() > 80) past.erase(past.begin());
        future.clear(); kept = true; lastPart.clear();
        gesture = juce::Desktop::getInstance().getMainMouseSource().getLastMouseDownTime();
    }
    // Is this still the same pull at the same slider? With the wheel: the same setting again within 0.7 seconds.
    bool sameGesture(const juce::String& part)
    {
        const auto down = juce::Desktop::getInstance().getMainMouseSource().getLastMouseDownTime();
        const auto now_ = juce::Time::getMillisecondCounter();
        const bool same = juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown() ? down == gesture : part == lastPart && now_ - lastStep < 700;
        gesture = down; lastStep = now_; lastPart = part;
        return same;
    }
    // What the song is, as text: without how the window looks and what LEARN shows.
    juce::StringPairArray songWishes() const
    {
        auto m = settings();
        for (const char* k : { "page", "selected", "live", "hear", "newLength", "moveAlong", "bars", "progression", "extensions", "learnOn", "lesson", "chordTab", "notesPerChord", "views", "voicesSide", "strumSpeed", "withRhythm", "practiceSong", "practiceEven", "practiceStill" }) m.remove(juce::StringRef(k));
        for (const auto& k : juce::StringArray(m.getAllKeys())) if (k.startsWith("your") || k.startsWith("drill") || k.startsWith("line")) m.remove(juce::StringRef(k));
        return m;
    }
    static juce::String asText(const juce::StringPairArray& m) { juce::String all; for (const auto& k : m.getAllKeys()) all << k << "=" << m[k] << "\n"; return all; }
    // Called by changed(): did a control change the song without saying so?
    void noticeChange()
    {
        if (restoring || travelling || kept || held) { kept = false; return; }
        const auto wishes = songWishes(); const auto text = asText(wishes);
        if (text == settledText) return;
        juce::StringPairArray before;
        for (const auto& line : juce::StringArray::fromLines(settledText)) if (const int eq = line.indexOfChar('='); eq > 0) before.set(line.substring(0, eq), line.substring(eq + 1));
        juce::String part; for (const auto& k : wishes.getAllKeys()) if (wishes[k] != before[k]) { part = k; break; }
        if (sameGesture(part) && !past.empty()) { future.clear(); return; }
        keepForUndo(); kept = false; lastPart = part; noticed = true;
    }
    // The controls of the song, as they are saved, and back again. Chords, melody and strums are kept beside them (Moment).
    juce::StringPairArray controlsNow() const { return settings(); }
    // Puts every control where the saved settings say.
    void showControls(const juce::StringPairArray& m)
    {
        const auto id = [&m](juce::ComboBox& box, const char* key)
        { const int value = m[key].getIntValue(); if (m.containsKey(key) && box.indexOfItemId(value) >= 0) box.setSelectedId(value, juce::dontSendNotification); };
        const auto number = [&m](juce::Slider& s, const char* key)
        { if (m.containsKey(key)) s.setValue(juce::jlimit(s.getMinimum(), s.getMaximum(), m[key].getDoubleValue()), juce::dontSendNotification); };
        const auto flag = [&m](juce::Button& b, const char* key) { if (m.containsKey(key)) b.setToggleState(m[key].getIntValue() != 0, juce::dontSendNotification); };
        const auto whole = [&m](const char* key, int otherwise) { return m.containsKey(key) ? m[key].getIntValue() : otherwise; };
        id(genre, "genre"); refillProgressions();
        id(performer, "performer"); refillVoicings();
        for (const auto& [box, key] : std::initializer_list<std::pair<juce::ComboBox*, const char*>> { { &bars, "bars" }, { &scaleSelect, "scale" }, { &swing, "swing" }, { &voicingSelect, "voicing" },
                 { &grooveSelect, "groove" }, { &feelSelect, "feel" }, { &progression, "progression" } }) id(*box, key);
        number(complexity, "complexity"); number(extensions, "extensions"); number(human, "human"); number(grooveDepth, "depth"); number(balance, "balance"); number(noteLength, "length");
        flag(voiceLeading, "voiceLeading"); flag(bassNote, "bassNote"); flag(sound, "sound"); flag(overLane, "overLane");
        humanTouched = whole("humanTouched", 0) != 0; grooveDepthTouched = whole("depthTouched", 0) != 0; balanceTouched = whole("balanceTouched", 0) != 0;
        const auto freed = m["freed"];
        for (int i = 0; i < juce::jmin(64, freed.length()); ++i) freedFromOctave[static_cast<size_t>(i)] = freed[i] == '1';
    }
    void goBack() { travel(past, future); }
    void goForward() { travel(future, past); }
    void travel(std::vector<Moment>& from, std::vector<Moment>& to)
    {
        if (from.empty()) return;
        const auto m = from.back(); from.pop_back();
        to.push_back(now()); to.back().shifted = m.shifted;
        const auto was = result; const bool inThere = written == inLanes;
        take(m);
        if (m.shifted) carry(was, inThere);                  // PNORDE went along with WHOLE SONG, so it comes back, too
    }
    template <typename Change> void edit(Change&& change) { keepForUndo(); change(); changed(); }

    // ---- the arrows on a chord (v0.14.0, PnordeChordStrip.inl draws them) -----------------------------------
    void offerArrows(juce::Point<float> p)
    {
        const bool onChord = hover.kind == Spot::block || hover.kind == Spot::handle || hover.kind == Spot::edge || hover.kind == Spot::cross || hover.kind == Spot::change;
        if (!onChord || drag.kind != Drag::none || overLaneNow() || !prog.has(hover.index) || static_cast<int>(voices.size()) != prog.size() || guideOpen()) { arrows.leave(); return; }
        auto r = pieces(stripShape(), hover.index).front();
        for (const auto& one : pieces(stripShape(), hover.index)) if (one.contains(p)) r = one;       // a long chord may stand in two rows
        arrows.offer(hover.index, r.getSmallestIntegerContainer(), nameOf(chordAt(hover.index)), getLocalBounds().reduced(12, 52), sideNameOf(chordAt(hover.index)));
    }
    // An arrow was clicked: this chord moves, the others keep their notes.
    void moveChord(int i, int kind, int by)
    {
        if (!prog.has(i) || static_cast<int>(voices.size()) != prog.size()) return;
        const int n = prog.size();
        PnordeChordArrows::Around around;
        around.key = keyNow; around.scale = PnordeTheory::scaleNotes(keyNow, scaleNow()); around.who = player();
        around.sameShape = arrows.sameShape(); around.walk = &arrowWalk; around.place = i;
        if (n > 1) { around.before = &voices[static_cast<size_t>((i + n - 1) % n)]; around.after = &voices[static_cast<size_t>((i + 1) % n)]; }
        const auto c = chordAt(i);
        const auto made = PnordeChordArrows::move(&c, voices[static_cast<size_t>(i)], kind, by, around);
        if (!made.ok) { say(nameOf(c) + (by > 0 ? " cannot go any higher here." : " cannot go any lower here.")); return; }
        edit([&]
        {
            const bool byArrows = !mine || keptFor.isNotEmpty();
            const bool hand = prog.blocks[static_cast<size_t>(i)].hand || kind == PnordeChordArrows::octave || around.sameShape;       // NEXT WAY leaves these alone
            keepNotes();
            if (byArrows) keptFor = playerSign();
            prog.moveTo(i, made.chord, made.voicing.notes, made.voicing.count, hand);
            selected = i;
        });
        arrows.setLabel(nameOf(chordAt(i)), sideNameOf(chordAt(i)));
        hearBlock(i);
    }
    void select(int i)
    {
        selected = prog.has(i) ? i : -1; showInRoll(selected); showYours(selected);
        refreshChordsPage(); if (page == voicesPage) refreshVoicesPage(); if (page == learnPage) refreshLearnPage();
        refreshCard();
        if (onMemory && !restoring) onMemory(memory());
        repaint();
    }
    int newBeats() const { const int bar = barBeats(); return juce::jmax(1, newLength.getSelectedId() == 1 ? 1 : newLength.getSelectedId() == 2 ? bar / 2 : newLength.getSelectedId() == 4 ? bar * 2 : bar); }
    void addChord(const Chord& c, int before)
    {
        const int at = prog.insert(before, c, beatsAt(before), barBeats());
        if (at >= 0) selected = at; else say("No room: a progression holds 16 bars.");
    }
    // A click on a chord of the picker (or a suggestion).
    void useChord(const Chord& c)
    {
        edit([&] { if (changesNow()) prog.replace(selected, c); else addChord(c, prog.has(selected) ? selected + 1 : prog.size()); });
        hearBlock(selected);
    }
    void replaceAll(PnordeProgression::Progression p, int scale) { edit([&] { prog = std::move(p); mine = false; way.clear(); ownScale = scale; selected = prog.empty() ? -1 : 0; }); }
    // GENERATE. another = new dice; else the same chords again with your new settings.
    void generateChords(bool another)
    {
        if (another) options.seed = newSeed();
        readOptions();
        auto o = options;
        o.blocks.clear(); o.given.clear(); o.mode = PnordeBand::chordsOnly;
        const int id = progression.getSelectedId();
        if (id >= firstBookId) { generateFromBook(id - firstBookId); return; }
        if (id >= firstLoopId) { generateLoop(id - firstLoopId); return; }
        if (id == likeSongsId) { generateLikeSongs(); return; }
        if (id <= 1 && another && generateFromMood()) return;
        o.progression = id <= 1 ? -1 : id == 2 ? -2 : id - 3;
        o.scale = scaleSelect.getSelectedId() > 1 ? scaleSelect.getSelectedId() - 2 : -1;
        const auto r = PnordeBand::generate(o);
        if (!r.valid) return;
        source = utf8(r.progressionName) + (r.progressionNameB != r.progressionName ? "  +  " + utf8(r.progressionNameB) : juce::String());
        replaceAll(PnordeProgression::Progression::fromResult(r), r.scale);
    }
    // Half bars of note names (a .mid file) -> blocks. The first name of each is the bass.
    void useHalves(const std::vector<std::vector<int>>& halves)
    {
        PnordeProgression::Progression p;
        const int bar = barBeats(), half = juce::jmax(1, bar / 2);
        for (size_t h = 0; h < halves.size(); ++h)
        {
            const auto& half_ = halves[h];
            const int length = h % 2 == 0 ? half : juce::jmax(1, bar - half);
            int notes[12] {}, n = 0;
            if (!half_.empty()) notes[n++] = 36 + half_[0];
            for (size_t k = 1; k < half_.size() && n < 12; ++k) notes[n++] = 48 + half_[k];
            Chord c;
            if (n == 0 || !chordFromNotes(notes, n, c)) { if (!p.empty()) p.blocks.back().beats += length; continue; }
            if (!p.empty() && p.blocks.back().chord == c) p.blocks.back().beats += length; else p.add(c, length, bar);
        }
        if (p.empty()) { say("No chords found in that file."); return; }
        source = "from your MIDI file";
        replaceAll(std::move(p), -1);
    }
    static bool chordFromNotes(const int* notes, int n, Chord& out)
    {
        if (n <= 0) return false;
        out = { PnordeTheory::pc(*std::min_element(notes, notes + n)), 0, 0, false, -1 };
        if (n == 2 && PnordeTheory::pc(notes[1] - notes[0]) == 7) { out.power = true; return true; }
        const auto named = PnordeChordNaming::detect(notes, n);
        if (!named.recognised) return true;
        std::string why;
        const auto token = PnordeBand::user::parseName(PnordeBand::user::ascii(named.compact), 0, why);
        if (token.ok && why.empty()) out = PnordeTheory::fromToken(token, 0);
        return true;
    }
    // The CHORD lane as blocks, with exactly the notes it has.
    void takeLane()
    {
        if (givenChords.empty()) return;
        PnordeProgression::Progression p;
        bool strummed = false;
        const int bar = barBeats(), sixteenths = juce::jmax(1, PnordeMeter::steps16(meterNow) / bar), steps = juce::jmax(1, givenSteps);
        const int total = juce::jmin(PnordeProgression::maxBars * bar, (static_cast<int>(givenChords.size()) * steps + sixteenths - 1) / sixteenths);
        for (int b = 0, before = -1; b < total; ++b)
        {
            const int at = juce::jmin(static_cast<int>(givenChords.size()) - 1, b * sixteenths / steps);
            const auto& slot = givenChords[static_cast<size_t>(at)];
            if (slot.count <= 0) continue;
            if (!p.empty() && (at == before || (slot.count == givenChords[static_cast<size_t>(before)].count && slot.notes == givenChords[static_cast<size_t>(before)].notes))) { p.blocks.back().beats += 1; before = at; continue; }
            Chord c;
            if (slot.recipe != 0) c = { slot.root, slot.quality, slot.tensions, slot.power, slot.bass == slot.root ? -1 : slot.bass };
            else chordFromNotes(slot.notes.data(), slot.count, c);
            if (p.add(c, 1, bar) < 0) break;
            auto& made = p.blocks.back();
            made.notes = slot.notes; made.count = slot.count;
            std::sort(made.notes.begin(), made.notes.begin() + made.count);
            made.count = static_cast<int>(std::unique(made.notes.begin(), made.notes.begin() + made.count) - made.notes.begin());
            // v0.16.0: the strums you have in the STRUM lane come along, so APPLY does not replace them.
            // v0.25.0: one in another time signature stays, too: it runs across the bars, as it does in the lane.
            if (const int own = PnordeStrum::patternOf(slot.strumPacked); own > 0) { made.rhythm = PnordeBand::rhythmFor(own, result.performer, meterNow); strummed = true; }
            before = at;
        }
        if (p.empty()) return;
        if (strummed) for (auto& b : p.blocks) if (b.rhythm == 0) b.rhythm = PnordeBand::rhythmFor(0, result.performer);      // a chord without a strum stays BLOCK
        source = strummed ? "from your CHORD and STRUM lanes" : "from your CHORD lane";
        replaceAll(std::move(p), givenScale);
        mine = true;                                      // its own notes, until you pick another way
        strumsOn = strummed;
        kept = true;                                      // part of the same step
        changed();
    }
    void showMenuFor(const Spot& s, juce::Point<float> at)
    {
        zoom.leave();
        const bool strumCard = s.kind == Spot::songCard, card = strumCard || (s.kind == Spot::shape && s.voice == yourCard);       // YOUR CHORDS and the cards of STRUM: the same menu
        if (!card && s.kind != Spot::block && s.kind != Spot::handle && s.kind != Spot::edge && s.kind != Spot::cross && s.kind != Spot::change) { pageMenu(s, at); return; }
        select(s.index);
        const int i = s.index, bar = barBeats();
        const auto c = chordAt(i);
        juce::PopupMenu menu, kindsMenu, bassMenu;
        menu.addSectionHeader(nameOf(c) + "   " + sideNameOf(c));
        if (!card) { menu.addItem(8, "Change this chord ..."); menu.addSeparator(); }
        if (strumCard) { addStrumItems(menu, i, true); menu.addSeparator(); }
        const auto& kinds = PnordeTheory::kinds();
        for (size_t k = 0; k < kinds.size(); ++k)
        {
            if (k > 0 && kinds[k].page != kinds[k - 1].page) kindsMenu.addSeparator();
            kindsMenu.addItem(100 + static_cast<int>(k), nameOf(PnordeTheory::chordOf(kinds[k], c.root)) + "    " + kinds[k].feel, true, PnordeTheory::kindIndex(c) == static_cast<int>(k));
        }
        for (int n = 0; n < 12; ++n) bassMenu.addItem(200 + n, n == c.root ? juce::String("its own root (") + rootText(n) + ")" : rootText(n), true, n == (c.bass < 0 ? c.root : c.bass));
        menu.addSubMenu("Change to", kindsMenu); menu.addSubMenu("Bass note", bassMenu);
        menu.addItem(1, "Richer"); menu.addItem(2, "Plainer");
        menu.addSeparator();
        const int beats = prog.blocks[static_cast<size_t>(i)].beats;
        menu.addItem(10, "1 beat", true, beats == 1); if (bar >= 4) menu.addItem(11, "Half a bar", true, beats == bar / 2);
        menu.addItem(12, "1 bar", true, beats == bar); menu.addItem(13, "2 bars", true, beats == bar * 2);
        menu.addSeparator();
        if (!strumCard) { addStrumItems(menu, i); menu.addSeparator(); }
        menu.addItem(6, "Follows GLOBAL OCTAVE", !slotBlock.empty(), followsOctave(i));
        if (strumCard) menu.addItem(7, "Its arrows keep the SAME SHAPE", true, arrows.sameShape());
        menu.addSeparator();
        menu.addItem(3, "Split in two", beats > 1); menu.addItem(4, "Copy  (" PNORDE_CTRL " + D)"); menu.addItem(5, "Delete  (Del)");
        juce::Component::SafePointer<PnordeComposerPanel> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(), [safe, i, c, bar](int id)
        {
            if (safe == nullptr || id == 0 || !safe->prog.has(i)) return;
            auto& p = *safe;
            if (id >= strumItems) { p.strumItem(id, i); return; }
            if (id == 8) { p.openCard(i); return; }
            if (id >= 10 && id < 14) { p.lengthen(i, id == 10 ? 1 : id == 11 ? bar / 2 : id == 12 ? bar : bar * 2); p.hearBlock(p.selected); return; }
            if (id == 6) { p.followOctave(i, !p.followsOctave(i)); return; }
            if (id == 7) { const bool same = !p.arrows.sameShape(); p.arrows.setSameShape(same); if (p.onSameShape) p.onSameShape(same); return; }
            p.edit([&]
            {
                if (id == 1) p.prog.replace(i, PnordeTheory::richer(c, p.keyNow, p.scaleNow()));
                else if (id == 2) p.prog.replace(i, PnordeTheory::plainer(c));
                else if (id == 3) p.prog.split(i);
                else if (id == 4) { if (const int made = p.prog.copyBefore(i, i + 1, bar); made >= 0) p.selected = made; }
                else if (id == 5) p.prog.remove(i);
                else if (id >= 200) { auto x = c; x.bass = id - 200 == c.root ? -1 : id - 200; p.prog.replace(i, x); }
                else if (id >= 100) p.prog.replace(i, PnordeTheory::chordOf(PnordeTheory::kinds()[static_cast<size_t>(id - 100)], c.root));
            });
            p.hearBlock(p.selected);
        });
    }

#include "PnordeComposerPlay.inl"

    // ---- the engine -------------------------------------------------------------------------------------------------
    bool overLaneNow() const { return mode.getSelectedId() == PnordeBand::melodyOnly + 1 && overLane.getToggleState() && !givenChords.empty(); }
    PnordeVoiceLeading::Player player() const
    { return { result.performer, options.genre, setupOf(PnordeVoiceLeading::instrumentOf(result.performer)), options.voicing >= 0 ? options.voicing : -1 }; }
    // Who plays, as text: when it changes, notes that only the arrows kept are voiced anew.
    juce::String playerSign() const { const auto w = player(); return juce::String(w.performer) + "." + juce::String(w.genre) + "." + juce::String(w.setup) + "." + juce::String(w.voicing); }
    int setupOf(int instrument) const { return stringSetup ? stringSetup(instrument) : 0; }
    // Reads every control into `options`, which the generator gets.
    void readOptions()
    {
        static constexpr int swingValues[] { -1, 0, 54, 58, 62, 66, 70, 75 };
        options.genre = juce::jmax(0, genre.getSelectedId() - 1);
        options.mode = juce::jlimit(0, PnordeBand::modeCount - 1, mode.getSelectedId() - 1);
        options.performer = juce::jmax(0, performer.getSelectedId() - 1);
        options.bars = juce::jmax(2, bars.getSelectedId());
        options.meter = meterNow; options.key = keyNow; options.scale = scaleNow();
        const int v = voicingSelect.getSelectedId();
        options.voicing = v <= 1 ? -1 : v == 2 ? -2 : v - 100;
        options.groove = grooveSelect.getSelectedId() <= 1 ? -1 : grooveSelect.getSelectedId() - 10;
        options.grooveDepth = grooveDepthTouched ? juce::roundToInt(grooveDepth.getValue()) : -1;
        options.balance = balanceTouched ? juce::roundToInt(balance.getValue()) : -1;
        options.feel = feelSelect.getSelectedId() <= 1 ? -1 : feelSelect.getSelectedId() == 2 ? -2 : feelSelect.getSelectedId() - 10;
        options.swing = swingValues[juce::jlimit(0, 7, swing.getSelectedId() - 1)];
        options.humanise = juce::roundToInt(human.getValue());
        options.noteLength = juce::roundToInt(noteLength.getValue());
        options.complexity = juce::roundToInt(complexity.getValue());
        options.extensions = juce::roundToInt(extensions.getValue());
        options.voiceLeading = voiceLeading.getToggleState();
        options.bassNote = bassNote.getToggleState();
        const auto wanted = [this](size_t i) { return rhythms[i] >= 0 ? rhythms[i] : taken[i]; };       // yours, else this take's, else (-1) the style's
        options.mainPattern = wanted(0); options.variationPattern = wanted(1); options.fillPattern = wanted(2);
        options.given = overLaneNow() ? givenChords : std::vector<PnordeBand::ChordSlot> {};
        options.givenSlotSteps = givenSteps; options.givenScale = givenScale;
        options.tuneOn = tune.on || bassNow(); options.fit = tune.fit; options.tune = tuneWishes(); options.lineKind = tune.kind; options.bass = bassWish();
        options.strums = strumsOn;
    }
    // Projects saved before v0.12.0 kept settings and typed text instead of blocks.
    PnordeBand::Options oldOptions(const juce::StringPairArray& m)
    {
        readOptions();
        auto o = options;
        const int id = m["progression"].getIntValue();
        o.progression = id == 2000 ? -3 : id <= 1 ? -1 : id == 2 ? -2 : id - 3;
        o.userChords = m["chords"].toStdString();
        o.treatment = juce::jlimit(0, 2, m["treatment"].getIntValue() - 1);
        o.scale = scaleSelect.getSelectedId() > 1 ? scaleSelect.getSelectedId() - 2 : -1;
        o.mode = PnordeBand::chordsOnly; o.given.clear(); o.blocks.clear();
        return o;
    }
    void changed()
    {
        message.clear();
        const auto before = settledText;
        noticed = false; noticeChange();
        update();
        if (noticed && settledText == before && !past.empty()) { past.pop_back(); undo.setEnabled(!past.empty()); }      // the song did not take it: no step
        if (live.getToggleState() && !restoring) startTimer(220);     // one write per gesture
    }
    void timerCallback() override { stopTimer(); if (live.getToggleState()) write(); }
    // v0.24.1: nothing goes quiet without a word. Did this line make the chords in the CHORD lane silent?
    bool resting() const { return result.mode == PnordeBand::melodyOnly && chordsRest && chordsRest(); }
    juce::String writtenWords(const juce::String& usual) const { return resting() ? juce::String("Only this line plays now, your CHORD lane rests. To hear both, click BOTH on the CHORD lane.") : usual; }
    // Into the lanes. Returns false when there is nothing to write, or when it has to ask first.
    bool write(bool ask = true)
    {
        if (!onApply || !result.valid || askBox.open()) return false;
        const bool keep = ask && keptLine.isNotEmpty() && keptLine == lineWishes();
        if (ask && !keep && ownLine()) { askAboutLine(); return false; }
        if (keep) { auto chords = result; if (chords.mode == PnordeBand::melodyOnly) return false; chords.mode = PnordeBand::chordsAndMelody; chords.hasMelody = false; onApply(chords); }
        else
        {
            result.rollMark = rollMark; onApply(result); keptLine.clear();
            if (rollMarkNow)
            {
                if (rollsWritten && rollsWritten()) rollMark = rollMarkNow();
                else if (hasRolls(result) && rollMarkNow() != 0) say("Your RATCHET lane has rolls of its own: they stay.");
            }
            if (resting()) say(writtenWords({}));                       // v0.24.1: LIVE says it, too
        }
        applied = songNumber(); written = inLanes;
        if (!keep && lineMarkNow) markWritten = lineMarkNow();
        if (onMemory) onMemory(memory());
        repaint();
        return true;
    }

    // ---- v0.21.0, simpler in v0.23.0: REPLACE OR KEEP THE SEQUENCE ------------------------------------------------
    // APPLY writes SEQ, PITCH and OCTAVE. If notes are in there that this window did not write, it asks first.
    // KEEP SEQUENCE is only offered when there are chords to write. It counts until you wish for another line here (lineWishes), or until the window is closed.
    PnordeAskBox askBox;
    juce::int64 markWritten = 0;                         // lineMarkNow() after the last APPLY: these notes are ours
    juce::String keptLine;
    // v0.23.0: the RATCHET lane, 0 = there is none, or it is empty. Rolls you made yourself are never written over.
    juce::int64 rollMark = 0;
    static bool hasRolls(const PnordeBand::Result& r) { return std::any_of(r.rolls.begin(), r.rolls.end(), [](int n) { return n > 1; }); }
    juce::String lineWishes() const
    {
        juce::StringPairArray m; tuneSettings(m);
        juce::String all = tuneIsOffer() ? "no line" : juce::String(mode.getSelectedId());
        if (!tuneIsOffer()) for (const auto& k : m.getAllKeys()) all << k << m[k];
        return all;
    }
    bool ownLine() const
    {
        if (!lineMarkNow) return false;
        const auto now_ = lineMarkNow();
        return now_ != 0 && now_ != markWritten && !(lanesHold && lanesHold(result));
    }
    // Your line stays, but the chords are new. Does it still fit? Counted on the strong beats (the first one and the middle of
    // a bar): between them a line may walk through other notes.
    juce::String keptWords() const
    {
        int beats = 0, rub = 0;
        const double bar = PnordeMeter::barBeats(meterNow), strong = bar == 4.0 || bar == 6.0 ? bar * 0.5 : bar;
        if (laneNotes) for (const auto& n : laneNotes().notes)
        {
            if (std::fmod(n.start + 1.0e-3, strong) > 0.2 || result.chords.empty()) continue;
            const auto& c = result.chords[static_cast<size_t>(n.start / PnordeMidiExport::slotBeatsOf(result) + 1.0e-6) % result.chords.size()];
            bool fits = false; for (int note : c.notes) fits = fits || (note >= 0 && (note - n.note) % 12 == 0);
            ++beats; rub += fits ? 0 : 1;
        }
        if (beats == 0 || rub * 3 < beats) return "The chords are in your CHORD lane. SEQUENCE is as it was, and it fits them.";
        return "SEQUENCE is as it was, but " + juce::String(rub) + " of its " + juce::String(beats) + " notes on the strong beats are not in the new chords. Page 4 makes one that fits.";
    }
    // Your own notes are in SEQ and PITCH. Before they are replaced, PNORDE asks.
    void askAboutLine()
    {
        const auto go = [this](bool keep)
        {
            if (keep) keptLine = lineWishes(); else markWritten = lineMarkNow();
            if (write()) say(keep ? keptWords() : writtenWords("Written into the lanes. UNDO in the main window brings the old SEQUENCE back."));
        };
        const bool chordsToo = result.mode != PnordeBand::melodyOnly;
        std::vector<PnordeAskBox::Answer> answers;
        answers.push_back({ "REPLACE", palette.coral, [go] { go(false); } });
        if (chordsToo) answers.push_back({ "KEEP SEQUENCE (ONLY CHANGE CHORDS)", palette.teal, [go] { go(true); } });
        answers.push_back({ "CANCEL", palette.middle, [this] { live.setToggleState(false, juce::dontSendNotification); } });
        askBox.ask(*this, { palette.paper, palette.ink, palette.amber }, "This will replace your current SEQUENCE.",
                   chordsToo ? "The notes in SEQ, PITCH and OCTAVE. You can also keep them and only change the chords.\nUNDO in the main window brings everything back."
                             : "The notes in SEQ, PITCH and OCTAVE. Your chords stay.\nUNDO in the main window brings everything back.", std::move(answers));
    }
    void update()
    {
        // KEY and METER move the chords along.
        const int wantedKey = juce::jmax(0, keySelect.getSelectedId() - 1), wantedMeter = juce::jmax(0, meterSelect.getSelectedId() - 1);
        if (wantedKey != keyNow) { prog.transpose(wantedKey - keyNow); keyNow = wantedKey; }
        if (wantedMeter != meterNow) { const int before = barBeats(); meterNow = wantedMeter; prog.changeBar(before, barBeats()); }
        if (!prog.has(selected)) selected = prog.size() - 1;
        if (chordsInLane) { givenChords = chordsInLane(givenSteps); fromLane.setEnabled(!givenChords.empty()); }      // v0.23.0: what is there now
        readOptions();
        options.blocks.clear();
        ways.clear(); voices.clear(); chosenWay = 0;
        if (overLaneNow()) { result = PnordeBand::generate(options); result.overLane = true; }
        else if (prog.empty()) result = {};
        else compose();
        if (!grooveDepthTouched) grooveDepth.setValue(result.grooveDepth, juce::dontSendNotification);
        if (!balanceTouched) balance.setValue(result.balance, juce::dontSendNotification);
        performer.setTooltip(juce::String("Who plays. Each player only gets rhythms and voicings of that instrument.  This genre's band: ") + PnordeFlow::instrumentation(options.genre).ensemble);
        scaleSelect.changeItemText(1, juce::String("AUTO: ") + PnordeScales::names[scaleNow()]);
        stampOctaveFlags();
        apply.setEnabled(result.valid);
        undo.setEnabled(!past.empty()); redo.setEnabled(!future.empty());
        play.setEnabled(!prog.empty());
        for (auto& b : songArrows) b.setEnabled(canShift());
        refreshChordsPage(); refreshStrumPage(); refreshVoicesPage(); refreshMelodyPage(); refreshLearnPage(); refreshMoreButton();
        refreshCard();
        tapeChanged();
        written = applied == 0 ? notYet : applied == songNumber() ? inLanes : changedSince;
        settled = now(); settledText = asText(songWishes());         // the next step of UNDO comes back to this
        if (onMemory && !restoring) onMemory(memory());
        repaint();
    }
    void compose()
    {
        // 1. How the genre's own player would do it. Chords you shaped by hand stay.
        auto free = prog;
        for (auto& b : free.blocks) if (!b.hand) b.count = 0;
        options.blocks = free.forGenerator();
        result = PnordeBand::generate(options); finalOptions = options;
        const auto who = player();
        if (keptFor.isNotEmpty() && keptFor != playerSign())
        {   // the arrows kept these notes for another player
            keptFor.clear(); mine = false;
            for (auto& b : prog.blocks) if (!b.hand) b.count = 0;
        }
        const int instrument = PnordeVoiceLeading::instrumentOf(result.performer);
        for (int slot = 0, block = -1; slot < static_cast<int>(result.chords.size()); ++slot)
        {
            auto& c = result.chords[static_cast<size_t>(slot)];
            if (!c.held || slot == 0) ++block;
            // A string player fingers the chord in your tuning, and PNORDE plays those notes.
            if (!prog.has(block) || !free.blocks[static_cast<size_t>(block)].hand) PnordeChordDiagram::retune(instrument, who.setup, c.notes, c.count);
            if (block == static_cast<int>(voices.size())) voices.push_back(PnordeVoiceLeading::ownNotes(c.notes.data(), c.count, who));
        }
        if (static_cast<int>(voices.size()) != prog.size()) return;        // (cannot happen; then the plain result is used)
        // 2. The other ways through the chords.
        const bool ropes = std::any_of(prog.blocks.begin(), prog.blocks.end(), [](const auto& b) { return !b.joins.empty(); });
        const bool list = voiceLeading.getToggleState() && (page == voicesPage || (way.isNotEmpty() && !mine));
        if (list)
        {
            std::string key = free.encode() + "|" + std::to_string(who.performer) + "," + std::to_string(who.genre) + "," + std::to_string(who.setup) + "," + std::to_string(who.voicing);
            for (const auto& v : voices) for (int k = 0; k < v.count; ++k) key += "," + std::to_string(v.notes[static_cast<size_t>(k)]);
            if (key != waysKey) { waysKept = PnordeVoiceLeading::variations(free, who, voices); waysKey = key; }
            ways = waysKept;
        }
        if (mine)
        {
            const auto found = PnordeVoiceLeading::variations(prog, who);
            if (!found.empty()) ways.insert(ways.begin(), PnordeVoiceLeading::measure("YOUR OWN", "the notes you chose", found.front().chords, who));
        }
        else for (size_t i = 0; i < ways.size(); ++i) if (juce::String(ways[i].name) == way) chosenWay = static_cast<int>(i);
        if (!mine && chosenWay == 0 && !ropes) return;
        // 3. Again, with exactly these notes and the ropes.
        if (juce::isPositiveAndBelow(chosenWay, static_cast<int>(ways.size())) && (mine || chosenWay > 0)) voices = ways[static_cast<size_t>(chosenWay)].chords;
        auto o = options;
        for (int i = 0; i < prog.size(); ++i)
        {
            auto& b = o.blocks[static_cast<size_t>(i)];
            const auto& v = voices[static_cast<size_t>(i)];
            b.notes = v.notes; b.count = v.count;
            const int before = i > 0 ? i - 1 : prog.size() - 1;
            if (before != i) b.slideFrom = PnordeVoiceLeading::slides(voices[static_cast<size_t>(before)], v, prog.blocks[static_cast<size_t>(before)].joins);
        }
        result = PnordeBand::generate(o); finalOptions = o;
    }
    void stampOctaveFlags()
    {
        result.moveOctave.assign(result.chords.size(), 1);
        for (size_t i = 0; i < result.chords.size() && i < 128; ++i) result.moveOctave[i] = freedFromOctave[i] ? 0 : 1;
        result.setSound = sound.getToggleState();
    }

    // ---- top and bottom ------------------------------------------------------------------------------------------------
    void makeTop(int key)
    {
        static const char* titles[pageCount] { "1  CHORDS", "3  STRUM", "2  VOICES", "5  LEARN", "4  MELODY" };
        for (int i = 0; i < pageCount; ++i) button(-1, tabs[static_cast<size_t>(i)], titles[i], {}, [this, i] { setPage(i); if (onMemory) onMemory(memory()); });
       button(-1, useThese, "USE THESE CHORDS", "Your melody follows the chords in the CHORD lane now. This switches to CHORDS + MELODY: the chords of this window and the melody play together, and APPLY writes both.",
               [this] { setMode(PnordeBand::chordsAndMelody); say("Your chords and the melody play together now. APPLY writes both, UNDO goes back."); });
       button(-1, sheetButton, "SHEET MUSIC", "The pictures of the chords as sheet music, or as diagrams again. For every instrument, in every song.", [this] { PnordeDiagramView::switchSheet(*this); showTopSwitches(); });
       button(-1, numeralButton, "NUMERALS", "Chords as Roman numerals: ii7 instead of Dm7. A numeral says where a chord stands in your key, so a progression looks the same in every key. For every song, and for the CHORD lane too.", [this] { switchNumerals(); });
       button(-1, moreButton, "MORE TOOLS", {}, [this] { moreTools ^= 1 << page; if (onMoreTools) onMoreTools(moreTools); setPage(page); });
        button(-1, undo, "UNDO", "Take back the last change in this window: chords, melody, strums or any setting (" PNORDE_CTRL " + Z).", [this] { goBack(); });
        button(-1, redo, "REDO", "Bring back what UNDO took away (" PNORDE_CTRL " + Y).", [this] { goForward(); });
        button(-1, guideButton, "GUIDE", "A tour of this page, one part after the other. It changes nothing.", [this] { showGuide(); });
        button(-1, closeX, "X", "Close", [this] { finish(); }); tint(closeX, palette.coral);
        combo(-1, keySelect, "The KEY. Changing it moves all your chords along. APPLY sets PNORDE's KEY too.");
        keySelect.onChange = [this] { if (keySelect.getSelectedId() != keyNow + 1) keepForUndo(); changed(); };
        for (int k = 0; k < 12; ++k) keySelect.addItem(keyName(k), k + 1);
        keySelect.setSelectedId(juce::jlimit(0, 11, key) + 1, juce::dontSendNotification);
        keyNow = juce::jlimit(0, 11, key);
        combo(-1, scaleSelect, "The SCALE decides which chords light up and which are grey. AUTO = whatever fits your chords. Chromatic / Free = nothing is grey.");
        scaleSelect.getRootMenu()->addItem(1, "AUTO");
        scaleSelect.getRootMenu()->addSeparator();
        pnordeAddScaleMenu(*scaleSelect.getRootMenu(), -1, 2);
        scaleSelect.setSelectedId(1, juce::dontSendNotification);
        combo(-1, genre, "The style: which progressions, strums, voicings and feel are used.");
        fillGenres();
        genre.onChange = [this]
        {
            refillProgressions(); refillVoicings(); forgetTakes();
            if (!humanTouched) human.setValue(PnordeBand::style(juce::jmax(0, genre.getSelectedId() - 1)).humanise, juce::dontSendNotification);
            fitIdea();
            changed();
        };
        combo(-1, performer, "Who plays: every instrument has its own shapes, rhythms and limits.");
        for (int p : { int(PnordeBand::performerAuto), int(PnordeBand::guitar), int(PnordeBand::piano), int(PnordeBand::keys), int(PnordeBand::synth),
                       int(PnordeBand::strings), int(PnordeBand::ukulele), int(PnordeBand::banjo), int(PnordeBand::mandolin), int(PnordeBand::oud) })
            performer.addItem(PnordeBand::performerName(p), p + 1);
        jassert(performer.getNumItems() == PnordeBand::performerCount);
        performer.setSelectedId(1, juce::dontSendNotification);
        performer.onChange = [this] { refillVoicings(); rhythms = { -1, -1, -1 }; forgetTakes(); changed(); };     // another instrument: other rhythms
    }
    // The menu groups the genres by family. A new genre goes into a row here (its number
    // in PnordeBand::Genre never changes, so old projects keep their genre).
    void fillGenres()
    {
        pnordeFillGenres(genre);
        genre.setSelectedId(PnordeBand::Pop + 1, juce::dontSendNotification);
    }
    int genreNow() const { return juce::jmax(0, genre.getSelectedId() - 1); }
    // Makes the controls at the bottom, once.
    void makeFooter()
    {
        toggle(-1, live, false, "Write every change into the lanes at once, so you hear it in your song. Each one is an Undo step of its own.");
        toggle(-1, hear, true, "Play a chord when you click or change it.");
        button(-1, play, "PLAY", "Loops your progression exactly as APPLY writes it, even while your DAW is stopped. Nothing is written. Press again to stop.", [this] { playProgression(); });
        toggle(-1, strumToggle, false, "STRUM PATTERNS for this song. Off = BLOCK chords: all notes together, held until the next chord. PLAY, APPLY and DRAG CHORDS all obey it. The same switch as on page 3.");
        strumToggle.onClick = [this] { switchStrums(!strumsOn); };
        button(-1, close, "CLOSE", {}, [this] { finish(); });
        button(-1, apply, "APPLY", "Write chords, strum and feel into PNORDE's lanes. One Undo step. This window stays open.", [this] { stopTimer(); if (write()) say(writtenWords("Written into the lanes. Press play in your DAW.")); });
        tint(apply, palette.teal);
        button(-1, reroll, "GENERATE", {}, [this]
        {
            if (page == chordsPage) { generateChords(true); hearBlock(0); }
            else if (page == strumPage) newPerformance();
            else if (page == melodyPage) newMelody();
            else if (voicesSide == 0) nextWay();
            else nextShape();
        });
        tint(reroll, palette.amber);
    }
    // The small switches at the top. From the right: MORE TOOLS, SHEET MUSIC (v0.20.0: notes or diagrams), NUMERALS
    // (v0.25.0). Those that a page does not have leave no gap. Lit = on. The MELODY page has no pictures of chords and
    // MORE TOOLS in its last row; USE THESE CHORDS needs the place of SHEET MUSIC.
    void showTopSwitches()
    {
        const bool more = moreButton.isVisible() && page != melodyPage;
        const bool pictures = page == strumPage ? cardView == shapesView : page != melodyPage;      // STRUM has its own SHEET view beside TAB
        sheetButton.setVisible(pictures && !(more && useThese.isVisible()));
        int right = 894;
        const auto place = [&right](juce::Component& c, int w) { c.setBounds(right - w, 53, w, 21); right -= w + 4; };
        if (page != melodyPage) place(moreButton, 78);
        if (!more) right = 894;
        if (sheetButton.isVisible()) place(sheetButton, 78);
        place(numeralButton, 78);
        place(useThese, 144);
        tint(sheetButton, PnordeSheetMusic::on() ? palette.lavender : palette.middle);
        tint(numeralButton, PnordeNumerals::on() ? palette.lavender : palette.middle);
    }
    void finish() { stopTimer(); stopPlaying(); if (onClose) onClose(); }
    // Are these chords what your lanes play? Said next to APPLY, so nobody has to guess.
    void paintStatus(juce::Graphics& g) const
    {
        static const char* words[3][2] { { "NOT IN YOUR LANES", "yet: APPLY writes it" }, { "IN YOUR LANES", "your DAW plays it" }, { "CHANGED SINCE", "APPLY writes it again" } };
        const juce::Colour colour = written == inLanes ? palette.teal : written == changedSince ? palette.amber : palette.middle;
        g.setColour(PnordeStyle::readableOn(palette.paper, colour)); g.fillEllipse(576.0f, 626.0f, 7.0f, 7.0f);
        g.setColour(palette.ink); g.setFont(font(10, true));
        PnordeText::fitted(g, words[written][0], 587, 622, 100, 15, juce::Justification::centredLeft, 1, 0.7f);
        g.setColour(palette.ink.withAlpha(0.8f)); g.setFont(font(10));
        PnordeText::fitted(g, words[written][1], 587, 636, 100, 14, juce::Justification::centredLeft, 1, 0.7f);
    }
    juce::Rectangle<float> midiHandle(int which) const { return { 352.0f + static_cast<float>(which) * 110.0f, 622.0f, 106.0f, 28.0f }; }
    bool handleReady(int which) const { return result.valid && (which == 1 ? result.hasMelody : (result.mode != PnordeBand::melodyOnly && !result.chords.empty())); }
    // DRAG CHORDS and DRAG MELODY: hold them and drag a clip into the DAW.
    void paintMidiHandles(juce::Graphics& g)
    {
        const juce::String titles[2] { "DRAG CHORDS", bassNow() ? "DRAG BASS" : "DRAG MELODY" };
        for (int h = 0; h < 2; ++h)
        {
            const auto r = midiHandle(h);
            const bool ready = handleReady(h);
            const auto body = over(ready ? palette.amber : palette.middle, ready ? 0.80f : 0.35f);
            const auto ink = PnordeStyle::readableOn(body, palette.ink).withAlpha(ready ? 1.0f : 0.4f);
            const auto shape = PnordeStyle::chamfer(r, 7.0f);
            g.setColour(body); g.fillPath(shape); g.setColour(ink); g.strokePath(shape, juce::PathStrokeType(1.0f));
            for (int k = 0; k < 4; ++k) g.fillRect(r.getX() + 9.0f + static_cast<float>(k) * 3.5f, r.getY() + 9.0f + static_cast<float>((k * 5) % 9), 3.0f, 2.0f);
            g.setFont(font(10.5f, true));
            PnordeText::draw(g, titles[h], r.toNearestInt().withTrimmedLeft(27), juce::Justification::centredLeft);
        }
    }

#include "PnordeComposerChords.inl"
#include "PnordeComposerChange.inl"
#include "PnordeComposerMyKey.inl"
#include "PnordeComposerYours.inl"
#include "PnordeComposerStrum.inl"
#include "PnordeComposerCards.inl"
#include "PnordeComposerShift.inl"
#include "PnordeComposerVoices.inl"
#include "PnordeComposerShapes.inl"
#include "PnordeComposerMelody.inl"
#include "PnordeComposerMySong.inl"
#include "PnordeComposerMyStrum.inl"
#include "PnordeComposerLine.inl"
#include "PnordeComposerPracticeSong.inl"
#include "PnordeComposerLearn.inl"
#include "PnordeComposerZoom.inl"
#include "PnordeComposerGuide.inl"

    // The page-specific half of the mouse handling: every page answers for its own spots.
    void pageMouseDown(const Spot& s, const juce::MouseEvent& e)
    {
        if (page == chordsPage) { if (s.kind == Spot::shape && s.voice == yourCard) { select(s.index); hearFrom(s.index); } else if (s.kind == Spot::shape) hearBlock(s.index); }
        else if (page == strumPage) { if (s.kind == Spot::songCard) cardDown(s); }
        else if (page == voicesPage) voicesDown(s, e);
        else if (page == melodyPage) melodyDown(s);
        else learnDown(s);
    }
    void pageMenu(const Spot& s, juce::Point<float> at) { if (page == voicesPage) voicesMenu(s, at); }
    juce::String pageTooltip(const Spot& s) const { return page == voicesPage ? voicesTip(s) : page == melodyPage ? melodyTip(s) : page == learnPage ? learnTip(s) : juce::String(); }

    // ---- MORE TOOLS (v0.15.0) --------------------------------------------------------------------------------------------------
    // onlyMore() marks controls that wait behind the switch. `extras` holds them; inView() is asked wherever a page shows its controls.
    std::set<const juce::Component*> extras;
    int moreTools = 0;                                   // one bit per page: open
    juce::TextButton sheetButton, numeralButton;         // v0.20.0: diagrams or sheet music. v0.25.0: Dm7 or ii7
    juce::TextButton moreButton, useThese;               // useThese: only while the melody follows the CHORD lane (overLaneNow)
    void onlyMore(std::initializer_list<juce::Component*> list) { for (const auto* c : list) extras.insert(c); }
    bool more(int which) const { return (moreTools >> which & 1) != 0; }
    bool inView(const juce::Component* c, int which) const
    {
        if (which == strumPage) return cardsShown() && (strumsOn || inBlockView(c)) && (c != &cardsBar || cardsScroll());      // everything is in sight here, except while the list of strums is open
        if (which == melodyPage && (bassNow() ? onlyMelody : onlyBass).count(c) != 0) return false;
        return more(which) || extras.count(c) == 0;
    }
    // Shows the controls of one page, or hides them when another page is open.
    void showParts(int which)
    {
        for (auto* c : parts[static_cast<size_t>(which)]) c->setVisible(which == page && inView(c, which));
        reroll.setVisible(page != learnPage && (page != strumPage || (strumsOn && cardsShown())));
    }
    // What is set behind the switch, in words. So nothing works in secret.
    juce::String hiddenSettings(int which) const
    {
        juce::StringArray list;
        const auto note = [&list](bool set, const char* name) { if (set) list.add(name); };
        if (which == voicesPage)
        {
            note(voicingSelect.getSelectedId() > 1, "SHAPE"); note(!voiceLeading.getToggleState(), "VOICE LEADING is off");
            note(std::any_of(prog.blocks.begin(), prog.blocks.end(), [](const auto& b) { return !b.joins.empty(); }), "ROPES");
        }
        else if (which == melodyPage && !tuneIsOffer()) { note(bassNow() ? tune.bassUp : tune.height != 0, "HEIGHT"); note(tune.stay, "STAY IN THE SCALE"); if (!bassNow()) { note(tune.reach != 50, "RANGE"); note(tune.repeats != 50, "REPEATS ITSELF"); } }
        return list.joinIntoString(", ");
    }
    void refreshMoreButton()
    {
        useThese.setVisible(overLaneNow() && page != melodyPage && !prog.empty());
        const auto set = hiddenSettings(page);
        const bool open = more(page), lit = !open && set.isNotEmpty();
        moreButton.setVisible(page != learnPage && page != strumPage);
        showTopSwitches();
        if (page == melodyPage) moreButton.setButtonText(open ? "LESS" : lit ? "ADVANCED  *" : "ADVANCED");        // v0.21.0
        else moreButton.setButtonText(open ? "FEWER TOOLS" : lit ? "MORE TOOLS  *" : "MORE TOOLS");
        moreButton.setTooltip(open ? juce::String("Back to what you need most. What you set stays set.") : "The finer controls of this page." + (lit ? "\nIn use there: " + set + "." : juce::String()));
        const auto colour = open ? palette.lavender : lit ? palette.amber : palette.middle;
        moreButton.setColour(juce::TextButton::buttonColourId, colour); moreButton.setColour(juce::TextButton::textColourOffId, PnordeStyle::readableOn(colour, palette.ink));
    }

    // ---- state --------------------------------------------------------------------------------------------------------------
    PnordeProgression::Progression prog;                 // the chords
    int selected = 0, page = chordsPage;
    int keyNow = 0, meterNow = 0;                        // what `prog` is written in
    int ownScale = -1;                                   // AUTO: the scale the progression came with
    juce::String way;                                    // the chosen variation by name ("" = the genre's own)
    bool mine = false;                                   // the blocks hold your own notes
    // v0.14.0: the arrows on a chord keep the notes of all the others too, but only for this player
    // (playerSign). Another player or genre voices them anew. Empty = you chose the notes yourself.
    juce::String keptFor;
    PnordeChordStrip arrows { palette };
    PnordeChordArrows::Walk arrowWalk;
    std::vector<Voicing> voices;                         // what every block sounds like now
    std::vector<PnordeVoiceLeading::Variation> ways, waysKept;
    std::string waysKey;
    int chosenWay = 0;
    juce::String source, message;                        // where the chords came from / the line under the title
    std::vector<PnordeBand::ChordSlot> givenChords;      // the CHORD lane when the window opened
    int givenSteps = 16, givenScale = -1;
    PnordeBand::Options options, finalOptions;            // the wishes, and what `result` was really made with (exact notes, ropes)
    PnordeBand::Result result;
    std::array<bool, 128> freedFromOctave {};            // chords that ignore GLOBAL OCTAVE
    bool fileHover = false, restoring = false, restored = false;
    bool humanTouched = false, grooveDepthTouched = false, balanceTouched = false;
    juce::int64 applied = 0;                             // songNumber() of what APPLY wrote last, 0 = nothing yet
    enum Written { notYet, inLanes, changedSince };
    int written = notYet;

    std::array<std::vector<juce::Component*>, pageCount> parts;      // which controls belong to which page
    std::vector<juce::ComboBox*> combos;
    std::array<juce::TextButton, pageCount> tabs;
    PnordeUndoButton undo { palette, false }, redo { palette, true };
    juce::TextButton closeX, play, close, apply, reroll;
    juce::ComboBox keySelect, scaleSelect, genre, performer;
    PnordeGeneratorToggle live { "LIVE" }, hear { "HEAR" }, strumToggle { "STRUM" };
};
