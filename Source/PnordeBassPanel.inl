// ============================================================================
// PnordeBassPanel.inl - v0.17.0 the BASS tab of the RHYTHM window
// ============================================================================
// Included INSIDE the private part of PnordeRhythmPanel (one class, three files, so each stays readable).
//
// WHAT IT DOES
//   You pick an idea (WALKING, OCTAVES ...), the tab writes a bass line under your chords, you see it as a
//   piano roll, hear it, and drag it into the DAW. Notes can be drawn and moved by hand.
//
// WHO USES IT
//   PolyrhythmMIDIEditor::showRhythmPanel() opens it. It never touches the processor: it gets the song from
//   onBassAround(), and hands a finished PnordeBassLines::Setting to onBass().
//
// HOW IT WORKS
//   bass          what the BASS lane holds (or will hold, when LIVE is off)
//   bassWish      which idea, which seed, how busy ...: PnordeBassLines::write() turns it into `bass`
//   bassOwn       true after you moved a note by hand: then the ideas leave the line alone until you pick one
//   bassHeard     the notes as they will really sound (PnordeBass::listen), for the picture and for DRAG
//   Every change goes through bassChanged(); the timer of the window writes it when LIVE is on.
//
// HOW TO CHANGE IT
//   a new idea         PnordeBassLines.h; its card appears by itself (more than 21: change bassCard())
//   a new control      member at the bottom, makeBassControls(), placeBassControls(), paintBass() for its name
//
// BE CAREFUL
//   * Nothing is written before you choose something. Opening the tab must never change a song.
//   * All times here are in beats at CLOCK x1. bassAround.clock turns them into real beats (HEAR, DRAG).
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================
    static constexpr int bassTab = 2;
    struct BassNote { double start = 0.0, end = 0.0; int note = 0, strength = 100; };

    std::vector<juce::Component*> bassControls()
    { return { &bassBusy, &bassLong, &bassSwingDial, &bassLow, &bassChannelBox, &bassPartBox, &bassOnOff, &bassRemove, &bassHear, &bassDrag, &bassMakeChords, &bassLeft, &bassRight, &bassInto }; }
    // v0.21.0: does this song have a bass in a lane of its own? Only then the tab is there.
    bool bassInUse() const { return bassKnown ? bassOpened.anyNote() || bass.anyNote() : onBassNow && onBassNow().anyNote(); }
    juce::TextButton bassInto;
    // Makes the controls of the tab, once.
    void makeBassControls()
    {
        const auto dial = [this](juce::Slider& s, int low, int high, int start, juce::Colour c, const char* tip, void (PnordeRhythmPanel::*then)())
        { setup(s, low, high, start, c, tip); s.onValueChange = [this, then] { (this->*then)(); }; };
        dial(bassBusy, 0, 100, 50, palette.coral, "How many notes. The middle is the idea as it was written.", &PnordeRhythmPanel::readBassWish);
        dial(bassLong, 0, 100, 50, palette.amber, "How long the notes are: from very short to all joined up.", &PnordeRhythmPanel::readBassWish);
        dial(bassSwingDial, PnordeSwing::straight, PnordeSwing::maximum, PnordeSwing::straight, palette.teal, "50 = straight, 66 = triplet swing.", &PnordeRhythmPanel::readBassWish);
        dial(bassLow, 24, 52, 28, palette.lavender, "The lowest note your bass sound may play. E1 is the lowest string of a bass guitar.", &PnordeRhythmPanel::readBassWish);
        bassLow.textFromValueFunction = [](double v) { return juce::String(PnordeChordDiagram::noteName(juce::roundToInt(v))); };
        bassLow.setTextBoxIsEditable(false);
        bassLow.updateText();
        bassChannelBox.addItem("SAME AS PNORDE", 1);
        for (int ch = 1; ch <= 16; ++ch) bassChannelBox.addItem("CHANNEL " + juce::String(ch), ch + 1);
        bassPartBox.addItem("EVERYTHING", 1); bassPartBox.addItem("ONLY THE BASS", 2); bassPartBox.addItem("ALL BUT THE BASS", 3);
        bassChannelBox.setTooltip("The MIDI channel of the bass. In a synth that listens to channels it can have a sound of its own.");
        bassPartBox.setTooltip("What this PNORDE plays. For a bass sound of its own: put a copy of PNORDE on a second track and set it to ONLY THE BASS, and this one to ALL BUT THE BASS.");
        for (auto* combo : { &bassChannelBox, &bassPartBox })
        {
            addAndMakeVisible(*combo);
            combo->setColour(juce::ComboBox::backgroundColourId, palette.paper);
            combo->setColour(juce::ComboBox::textColourId, palette.ink);
            combo->setColour(juce::ComboBox::outlineColourId, palette.teal);
            combo->setColour(juce::ComboBox::arrowColourId, palette.ink);
        }
        bassChannelBox.onChange = [this] { bass.channel = juce::jlimit(0, 16, bassChannelBox.getSelectedId() - 1); bassChanged(); };
        bassPartBox.onChange = [this] { bass.part = juce::jlimit(0, 2, bassPartBox.getSelectedId() - 1); bassChanged(); };
        for (auto* b : { &bassRemove, &bassHear, &bassMakeChords, &bassLeft, &bassRight, &basslineTab })
        {
            addAndMakeVisible(*b);
            b->setColour(juce::TextButton::buttonColourId, palette.middle);
            b->setColour(juce::TextButton::textColourOffId, palette.ink);
        }
        addAndMakeVisible(bassOnOff);
        bassOnOff.setThemeColours(palette.ink, palette.teal);
        bassOnOff.setTooltip("Off = the bass is silent, its notes are kept.");
        bassOnOff.onClick = [this] { bass.on = bassOnOff.getToggleState(); if (bass.on) bass.chordLane = true; bassChanged(); };
        bassRemove.setTooltip("Take the bass out of this Quick Program. BACK or Undo brings it back.");
        bassRemove.onClick = [this] { bass.cells = {}; bass.on = false; bassWish = {}; bassIdea = -1; bassOwn = false; bassChanged(); };
        bassHear.setTooltip("Loops the bass with your chords, without starting the DAW.");
        bassHear.onClick = [this] { if (bassHearing) stopBass(); else hearBass(); };
        bassMakeChords.setTooltip("Opens COMPOSITION, where chords are made by genre.");
        bassMakeChords.onClick = [this] { if (onWantChords) onWantChords(); };
        addAndMakeVisible(bassInto);
        bassInto.setButtonText("MOVE IT INTO SEQ + PITCH"); bassInto.setColour(juce::TextButton::buttonColourId, palette.amber.brighter(0.2f)); bassInto.setColour(juce::TextButton::textColourOffId, palette.amber.contrasting(1.0f));
        bassInto.setTooltip("New in v0.21.0: a bass line is an ordinary line in SEQ + PITCH. You can see and change every note, and LEARN shows how to play it. It asks first, and UNDO brings this lane back.");
        bassInto.onClick = [this] { if (onMoveBass) { settle(); onMoveBass(); } };
        bassLeft.onClick = [this] { bassPage = juce::jmax(0, bassPage - 1); repaint(); };
        bassRight.onClick = [this] { bassPage = juce::jmin(bassPages() - 1, bassPage + 1); repaint(); };
        basslineTab.setTooltip("A bass line under your chords: pick an idea, it follows whatever chords you play.");
        basslineTab.onClick = [this] { setTab(bassTab); };
        addAndMakeVisible(bassDrag);
        bassDrag.text = "DRAG BASS";
        bassDrag.fill = palette.amber;
        bassDrag.ink = palette.amber.contrasting(1.0f);
        bassDrag.setTooltip("Drag the bass line into your DAW as a MIDI clip: once through all your chords.");
        bassDrag.render = [this] { return onBassClip ? onBassClip(bassTape(false), bassTotal() * bassAround.clock) : juce::File(); };
        bassDrag.onMenu = [this]
        {
            juce::PopupMenu menu;
            menu.addSectionHeader("DRAG IT onto a track of your DAW");
            menu.addItem(1, "Or save it as a .mid  (Documents/PNORDE/MIDI)", bass.anyNote());
            juce::Component::SafePointer<PnordeRhythmPanel> safe(this);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&bassDrag), [safe](int id)
            { if (safe != nullptr && id == 1) { const auto file = safe->bassDrag.render(); if (file.existsAsFile()) file.revealToUser(); } });
        };
    }

    // ---- the state ----------------------------------------------------------------------
    // The tab opens: how is the song now, and what does the lane hold? Nothing is written.
    void openBass()
    {
        if (!bassKnown && onBassNow) { bass = bassOpened = onBassNow(); bassKnown = true; readBassMemory(juce::String(bass.memory)); }
        if (onBassAround) bassAround = onBassAround();
        for (int i = 0; i < PnordeBassLines::ideaCount; ++i)
        {   // the small pictures: the first two bars of every idea, as it is meant
            PnordeBassLines::Wish wish; wish.idea = i;
            const auto line = PnordeBassLines::write(bassAround.song, wish);
            bassMini[static_cast<size_t>(i)] = notesOf(line.lane, 2.0 * PnordeMeter::barBeats(bassAround.song.meter));
        }
        bassPage = 0;
        showBass();
        refreshBass();
    }
    // `bass` and `bassWish` -> the controls.
    void showBass()
    {
        const auto q = juce::dontSendNotification;
        bassBusy.setValue(bassWish.busy, q); bassLong.setValue(bassWish.length, q);
        bassSwingDial.setValue(bass.swing, q); bassLow.setValue(bass.lowest, q);
        bassChannelBox.setSelectedId(bass.channel + 1, q); bassPartBox.setSelectedId(bass.part + 1, q);
        bassOnOff.setToggleState(bass.on, q);
    }
    // The sliders -> the line. A line of your own keeps its notes, only their length, swing and lowest note change.
    void readBassWish()
    {
        const bool longer = bassWish.length != value(bassLong);
        bassWish.busy = value(bassBusy); bassWish.length = value(bassLong);
        bass.swing = value(bassSwingDial); bass.lowest = bassWish.lowest = value(bassLow);
        if (bassOwn)
        {
            if (longer)
                for (auto& packed : bass.cells)
                    if (PnordeBass::isNote(packed)) { auto c = PnordeBass::unpack(packed); c.length = PnordeBassLines::soundingPart(PnordeBassLines::idea(bassIdea).length, bassWish.length); packed = PnordeBass::pack(c); }
        }
        else if (bassIdea >= 0) writeBassLine();
        bassChanged();
    }
    // The wish -> cells.
    void writeBassLine()
    {
        bassWish.idea = juce::jlimit(0, PnordeBassLines::ideaCount - 1, bassIdea);
        const auto line = PnordeBassLines::write(bassAround.song, bassWish);
        bass.cells = line.lane.cells; bass.length = line.lane.length; bass.division = line.division; bass.timing = line.timing;
        bassOwn = false;
    }
    void chooseIdea(int which)
    {
        bassIdea = juce::jlimit(0, PnordeBassLines::ideaCount - 1, which);
        bassWish.seed = 0; bassWish.twist = 0; bassWish.busy = 50; bassWish.length = 50; bassWish.lowest = bass.lowest;
        bass.swing = PnordeBassLines::idea(bassIdea).swing;
        writeBassLine();
        bass.on = bass.chordLane = true;
        bassPage = 0;
        showBass(); bassChanged();
    }
    // REROLL: the same idea, another line.
    void rollBass()
    {
        if (bassIdea < 0) { chooseIdea(bassAround.fits()[0]); return; }
        bassWish.seed = static_cast<std::uint32_t>(juce::Random::getSystemRandom().nextInt()) | 1u; bassWish.twist = 0; bassWish.lowest = bass.lowest;
        writeBassLine();
        bass.on = bass.chordLane = true;
        bassOnOff.setToggleState(true, juce::dontSendNotification);
        bassChanged();
    }
    // VARY: one small change, and never one you have heard already.
    void varyBass()
    {
        if (!bass.anyNote()) { rollBass(); return; }
        if (bassBeen.empty() || bassBeen.back() != bass.cells) bassBeen = { bass.cells };
        const auto isNew = [this] { return std::find(bassBeen.begin(), bassBeen.end(), bass.cells) == bassBeen.end(); };
        if (bassOwn || bassIdea < 0 || bassWish.twist >= 64)
        {
            const auto from = bass.cells;
            for (int again = 0; again < 60 && !isNew(); ++again)
            {
                auto lane = bass.lane();
                lane.cells = from;
                PnordeBassLines::nudge(lane, bassAround.song, static_cast<std::uint32_t>(juce::Random::getSystemRandom().nextInt()));
                bass.cells = lane.cells;
            }
            bassOwn = true;
        }
        else while (bassWish.twist < 64 && !isNew()) { ++bassWish.twist; writeBassLine(); }
        bassBeen.push_back(bass.cells);
        if (bassBeen.size() > 200) bassBeen.erase(bassBeen.begin());
        bassChanged();
    }
    void bassChanged()
    {
        bass.memory = bass.anyNote() || bassIdea >= 0 ? bassMemory().toStdString() : std::string();      // nothing left: nothing is saved
        refreshBass();
        dirty = bassPending = bassTouched = true; quiet = 0;
        if (bassHearing && machine != nullptr) { if (bass.anyNote()) machine->replace(bassLoop()); else stopBass(); }
    }
    // The picture again.
    void refreshBass()
    {
        bassHeard = bass.anyNote() ? notesOf(bass.lane(), bassTotal()) : std::vector<BassNote> {};
        bassPage = juce::jlimit(0, bassPages() - 1, bassPage);
        const bool here = tab == bassTab, some = bass.anyNote();
        bassBusy.setEnabled(!bassOwn && bassIdea >= 0);
        for (auto* c : std::initializer_list<juce::Component*> { &bassOnOff, &bassRemove, &bassHear, &bassDrag, &bassLong, &bassSwingDial }) c->setEnabled(some);
        bassDrag.setAlpha(some ? 1.0f : 0.45f);          // this handle paints itself and does not know "switched off"
        bassMakeChords.setVisible(here && bassAround.song.chords.empty());
        bassLeft.setVisible(here && bassPages() > 1); bassRight.setVisible(here && bassPages() > 1);
        bassOnOff.setToggleState(bass.on, juce::dontSendNotification);
        bassHear.setButtonText(bassHearing ? "STOP" : "HEAR IT");
        repaint();
    }
    juce::String bassMemory() const
    {
        return "v=1\nidea=" + juce::String(bassIdea) + "\nseed=" + juce::String(static_cast<juce::int64>(bassWish.seed)) + "\ntwist=" + juce::String(bassWish.twist)
             + "\nbusy=" + juce::String(bassWish.busy) + "\nlong=" + juce::String(bassWish.length) + "\nown=" + juce::String(bassOwn ? 1 : 0);
    }
    // The settings, back from the text that was saved.
    void readBassMemory(const juce::String& text)
    {
        juce::StringPairArray m;
        for (const auto& line : juce::StringArray::fromLines(text.substring(0, 4096)))
            if (const int eq = line.indexOfChar('='); eq > 0 && eq < 24) m.set(line.substring(0, eq), line.substring(eq + 1));
        bassWish = {}; bassIdea = -1; bassOwn = bass.anyNote();
        bassWish.lowest = bass.lowest;
        if (m["v"].getIntValue() != 1) return;
        bassIdea = juce::jlimit(-1, PnordeBassLines::ideaCount - 1, m["idea"].getIntValue());
        bassWish.seed = static_cast<std::uint32_t>(m["seed"].getLargeIntValue());
        bassWish.twist = juce::jlimit(0, 64, m["twist"].getIntValue());
        bassWish.busy = juce::jlimit(0, 100, m["busy"].getIntValue()); bassWish.length = juce::jlimit(0, 100, m["long"].getIntValue());
        bassOwn = m["own"].getIntValue() != 0 || bassIdea < 0;
    }
    // For BACK: the lane in one line of text.
    juce::String packBass() const
    {
        juce::StringArray n;
        for (int v : { bass.on ? 1 : 0, bass.length, bass.division, bass.timing, bass.swing, bass.channel, bass.lowest, bass.part }) n.add(juce::String(v));
        for (int c : bass.cells) n.add(juce::String(c));
        return n.joinIntoString(",") + "|" + bassMemory().replaceCharacter('\n', ';');
    }
    // The whole lane and its settings from one text: this is how UNDO brings it back.
    void unpackBass(const juce::String& text)
    {
        const auto n = juce::StringArray::fromTokens(text.upToFirstOccurrenceOf("|", false, false), ",", "");
        if (n.size() != 8 + PnordeBass::maxCells) return;
        bass.on = n[0].getIntValue() != 0;
        bass.length = PnordeLimits::laneLength.keep(n[1].getIntValue()); bass.division = PnordeLimits::division.keep(n[2].getIntValue());
        bass.timing = PnordeLimits::timing.keep(n[3].getIntValue()); bass.swing = PnordeLimits::swing.keep(n[4].getIntValue());
        bass.channel = PnordeLimits::channelOrSame.keep(n[5].getIntValue()); bass.lowest = PnordeLimits::bassLowest.keep(n[6].getIntValue());
        bass.part = PnordeLimits::bassPart.keep(n[7].getIntValue());
        for (int i = 0; i < PnordeBass::maxCells; ++i) bass.cells[static_cast<size_t>(i)] = PnordeLimits::bassCell.keep(n[8 + i].getIntValue());
        readBassMemory(text.fromFirstOccurrenceOf("|", false, false).replaceCharacter(';', '\n'));
        bass.memory = bassMemory().toStdString();
        showBass(); refreshBass();
        bassPending = bassTouched = true;
        if (bassHearing && machine != nullptr) { if (bass.anyNote()) machine->replace(bassLoop()); else stopBass(); }
    }

    // ---- time and sound -------------------------------------------------------------------
    double bassBar() const noexcept { return PnordeMeter::barBeats(bassAround.song.meter); }
    // Once through the chords, or through the line when that is longer.
    double bassTotal() const noexcept
    {
        const double round = bassAround.song.beats(), line = bass.anyNote() ? bass.length * bass.step() : 0.0;
        double all = juce::jmax(round, line);
        if (round > 0.0 && line > round) all = std::ceil(line / round - 1.0e-6) * round;
        return juce::jlimit(bassBar(), 512.0, all > 0.0 ? all : 2.0 * bassBar());
    }
    double bassPageBeats() const noexcept { return juce::jmin(bassTotal(), 8.0 * bassBar()); }
    int bassPages() const noexcept { return juce::jmax(1, static_cast<int>(std::ceil(bassTotal() / bassPageBeats() - 1.0e-6))); }
    // What a lane plays from the start on, exactly as the processor would.
    std::vector<BassNote> notesOf(const PnordeBass::Lane& lane, double beats) const
    {
        std::vector<BassNote> out;
        const auto& song = bassAround.song;
        PnordeBass::listen(lane, song.tonality, 0.0, beats, [&](double at) { return song.at(at); }, [&](double at) { return song.after(at); },
                           [&](double start, double end, int note, int strength) { out.push_back({ start, end, note, strength }); });
        return out;
    }
    // The bass on the tape of the preview, in real beats; `with` = together with everything else PNORDE plays.
    PnordeHearLoop::Loop bassTape(bool with) const
    {
        PnordeHearLoop::Loop tape;
        if (with) tape = bassBand;
        tape.length = bassTotal() * bassAround.clock; tape.barBeats = bassBar() * bassAround.clock;
        for (const auto& n : bassHeard)
        {
            const int note = bassOut ? bassOut(n.note) : n.note;
            if (note < 0) continue;
            tape.add(n.start * bassAround.clock, true, note, n.strength, PnordeHearLoop::bassPart);
            tape.add(n.end * bassAround.clock, false, note, 0, PnordeHearLoop::bassPart);
        }
        return tape;
    }
    PnordeHearLoop::Loop bassLoop()
    {   // the chords are played ahead once, and again only when the round has become longer
        const double beats = bassTotal() * bassAround.clock;
        if (std::abs(bassBand.length - beats) > 1.0e-6) { bassBand = onBassBand ? onBassBand(beats) : PnordeHearLoop::Loop {}; bassBand.length = beats; }
        return bassTape(true);
    }
    void hearBass()
    {
        if (machine == nullptr || !bass.anyNote()) return;
        bassHearing = true; bassSilent = false; bassSince = juce::Time::getMillisecondCounter();
        machine->start(bassLoop(), 0.0);
        refreshBass();
    }
    void stopBass()
    {
        if (bassHearing && machine != nullptr) machine->stop();
        bassHearing = bassSilent = false;
        refreshBass();
    }
    // The timer of the window calls this 30 times a second.
    void tickBass()
    {
        if (bassHearing && machine != nullptr && !machine->playing()) { bassHearing = false; refreshBass(); }      // PANIC stopped it
        double at = -1.0;
        if (bassHearing && machine != nullptr)
        {
            at = machine->beat();
            const bool silent = at < 0.0 && juce::Time::getMillisecondCounter() - bassSince > 1200;
            if (silent != bassSilent) { bassSilent = silent; repaint(0, 290, getWidth(), 24); }
        }
        else if (bassBeat && bass.on) at = bassBeat();
        if (at >= 0.0) at = std::fmod(at / bassAround.clock, bassTotal());
        const float x = at < 0.0 ? -1.0f : bassX(at);
        if (std::abs(x - bassLine) < 0.5f) return;
        const auto grid = bassGrid();
        for (const float edge : { bassLine, x }) if (edge >= grid.getX()) repaint(juce::Rectangle<float>(edge - 2.0f, grid.getY(), 5.0f, grid.getHeight()).getSmallestIntegerContainer());
        bassLine = x;
    }

    // ---- layout -----------------------------------------------------------------------------
    juce::Rectangle<float> bassGrid() const noexcept { return bassRoll.toFloat().withTrimmedLeft(32.0f).withTrimmedTop(20.0f).reduced(1.0f); }
    int bassTop() const noexcept
    { int high = bass.lowest + 24; for (const auto& n : bassHeard) high = juce::jmax(high, n.note); return high + 1; }
    float bassX(double beat) const noexcept                       // left of the grid = not on this page
    {
        const auto g = bassGrid();
        const double local = beat - bassPage * bassPageBeats();
        return local < -1.0e-6 || local > bassPageBeats() + 1.0e-6 ? -1.0f : g.getX() + static_cast<float>(local / bassPageBeats()) * g.getWidth();
    }
    float bassRow() const noexcept { return bassGrid().getHeight() / static_cast<float>(bassTop() - bass.lowest + 1); }
    float bassY(int note) const noexcept { return bassGrid().getBottom() - bassRow() * static_cast<float>(note - bass.lowest + 1); }
    double beatAtX(float x) const noexcept { const auto g = bassGrid(); return bassPage * bassPageBeats() + juce::jlimit(0.0, 0.9999, static_cast<double>((x - g.getX()) / g.getWidth())) * bassPageBeats(); }
    int noteAtY(float y) const noexcept { return bass.lowest + juce::jlimit(0, bassTop() - bass.lowest, static_cast<int>((bassGrid().getBottom() - y) / bassRow())); }
    juce::Rectangle<float> bassNoteBox(const BassNote& n) const noexcept
    {
        const auto g = bassGrid();
        const double page = bassPageBeats(), from = bassPage * page;
        if (n.end <= from + 1.0e-6 || n.start >= from + page - 1.0e-6) return {};
        const float x0 = g.getX() + static_cast<float>((juce::jmax(n.start, from) - from) / page) * g.getWidth(), x1 = g.getX() + static_cast<float>((juce::jmin(n.end, from + page) - from) / page) * g.getWidth();
        return { x0, bassY(n.note), juce::jmax(3.0f, x1 - x0 - 0.8f), juce::jmax(3.0f, bassRow() - 0.6f) };
    }
    int bassNoteAt(juce::Point<float> p) const noexcept
    {
        int found = -1; float nearest = 1000.0f;
        for (size_t i = 0; i < bassHeard.size(); ++i)
        {
            const auto box = bassNoteBox(bassHeard[i]);
            if (box.isEmpty() || !box.expanded(1.5f, 3.0f).contains(p)) continue;
            if (const float away = std::abs(box.getCentreY() - p.y); away < nearest) { nearest = away; found = static_cast<int>(i); }
        }
        return found;
    }
    static juce::Rectangle<int> bassCard(int i) noexcept { return { 28 + (i % 7) * 124, 318 + (i / 7) * 54, 120, 50 }; }
    int bassCardAt(juce::Point<int> p) const noexcept { for (int i = 0; i < PnordeBassLines::ideaCount; ++i) if (bassCard(i).contains(p)) return i; return -1; }
    void placeBassControls()
    {
        basslineTab.setBounds(362, 21, 72, 27); bassInto.setBounds(696, 52, 208, 24);
        bassBusy.setBounds(126, 486, 210, 26); bassLong.setBounds(126, 516, 210, 26);
        bassSwingDial.setBounds(442, 486, 222, 26); bassLow.setBounds(442, 516, 222, 26);
        bassChannelBox.setBounds(766, 486, 128, 26); bassPartBox.setBounds(766, 516, 128, 26);
        bassOnOff.setBounds(686, 550, 96, 26); bassRemove.setBounds(786, 550, 108, 26);
        bassHear.setBounds(690, 620, 92, 30); bassDrag.setBounds(788, 620, 106, 30);
        bassMakeChords.setBounds(bassRoll.getCentreX() - 84, bassRoll.getBottom() - 40, 168, 28);
        bassLeft.setBounds(bassRoll.getRight() - 58, bassRoll.getBottom() + 3, 26, 20); bassRight.setBounds(bassRoll.getRight() - 28, bassRoll.getBottom() + 3, 26, 20);
    }

    // ---- drawing notes by hand ----------------------------------------------------------------
    // cell = where it begins, count = how many cells. What was there makes room.
    void putBassNote(int cell, int count, int packed)
    {
        const int n = juce::jlimit(1, PnordeBass::maxCells, bass.length);
        count = juce::jlimit(1, n, count);
        for (int k = 0; k < count; ++k) bass.cells[static_cast<size_t>((cell + k) % n)] = k == 0 ? packed : int(PnordeBass::hold);
        for (int k = count; k < n && PnordeBass::isHold(bass.cells[static_cast<size_t>((cell + k) % n)]); ++k) bass.cells[static_cast<size_t>((cell + k) % n)] = 0;
    }
    int bassNoteCells(int cell) const noexcept
    {
        const int n = juce::jlimit(1, PnordeBass::maxCells, bass.length);
        int count = 1;
        while (count < n && PnordeBass::isHold(bass.cells[static_cast<size_t>((cell + count) % n)])) ++count;
        return count;
    }
    void takeBassNote(int cell)
    {
        const int n = juce::jlimit(1, PnordeBass::maxCells, bass.length), count = bassNoteCells(cell);
        for (int k = 0; k < count; ++k) bass.cells[static_cast<size_t>((cell + k) % n)] = 0;
    }
    std::int64_t bassTickAt(double beat) const noexcept { const auto l = bass.lane(); return PnordeSwing::tickAt(beat + 1.0e-7, 0.0, l.step, l.swing); }
    void hearOne(int note) { if (onBassNote && note != bassSaid && !bassHearing && bassLine < 0.0f) onBassNote(bassOut ? bassOut(note) : note); bassSaid = note; }
    void bassEdited() { bassOwn = true; if (bassIdea >= 0 && !bass.anyNote()) bassIdea = -1; if (bass.anyNote()) bass.on = bass.chordLane = true; bassChanged(); }

    // The mouse goes down: a card, an empty place (draws a note) or a note (moves or stretches it).
    void bassDown(const juce::MouseEvent& e)
    {
        grab = noGrab;
        if (const int card = bassCardAt(e.getPosition()); card >= 0) { chooseIdea(card); return; }
        if (!bassGrid().contains(e.position)) return;
        const int n = juce::jmax(1, bass.length), under = bassNoteAt(e.position);
        if (under >= 0)
        {
            const auto& note = bassHeard[static_cast<size_t>(under)];
            const auto lane = bass.lane();
            std::int64_t head = 0;
            if (!PnordeBass::headOf(lane, bassTickAt(note.start), head)) return;
            grabTick = head; grabCell = static_cast<int>((head % n + n) % n);
            if (e.mods.isPopupMenu() || e.getNumberOfClicks() > 1) { takeBassNote(grabCell); bassEdited(); return; }
            const auto box = bassNoteBox(note);
            grab = box.getWidth() > 11.0f && e.position.x > box.getRight() - 6.0f ? stretchesIt : movesIt;
            grabNote = note.note; grabCount = bassNoteCells(grabCell); grabPacked = bass.cells[static_cast<size_t>(grabCell)];
            grabFrom = static_cast<int>(bassTickAt(beatAtX(e.position.x)) - head);
            grabCells = bass.cells;
            bassSaid = -1; hearOne(note.note);
            return;
        }
        if (e.mods.isPopupMenu()) return;
        // A new note. Drag on to make it longer, or to move it up and down.
        if (!bass.anyNote()) { bass.cells = {}; bass.length = juce::jlimit(1, PnordeBass::maxCells, static_cast<int>(std::lround(juce::jmin(bassTotal(), 8.0 * bassBar()) / bass.step()))); }
        grabTick = bassTickAt(beatAtX(e.position.x));
        const int cells = juce::jmax(1, bass.length);
        grabCell = static_cast<int>((grabTick % cells + cells) % cells);
        grabCells = bass.cells; grabCount = 1; grabFrom = 0; grab = freshNote; bassSaid = -1;
        drawBassNote(e.position);
    }
    void drawBassNote(juce::Point<float> p)
    {
        const auto lane = bass.lane();
        const auto chord = bassAround.song.at(PnordeBass::beatOf(lane, grabTick, 0.0) + 1.0e-6);
        const auto safeChord = chord.root < 0 ? PnordeBass::harmonyOf(bassAround.song.tonality.key, 0, bassAround.song.tonality.scale) : chord;
        const auto cell = PnordeBass::cellFor(noteAtY(p.y), safeChord, bassAround.song.tonality, bass.lowest);
        grabCount = static_cast<int>(juce::jlimit<std::int64_t>(1, juce::jmax(1, bass.length), bassTickAt(beatAtX(p.x)) - grabTick + 1));
        bass.cells = grabCells;
        putBassNote(grabCell, grabCount, PnordeBass::pack(cell));
        bassEdited();
        hearOne(PnordeBass::noteFor(cell, safeChord, safeChord, bassAround.song.tonality, bass.lowest));
    }
    // Dragging: a new note, or the one you hold.
    void bassMove(const juce::MouseEvent& e)
    {
        if (grab == noGrab) return;
        if (grab == freshNote) { drawBassNote(e.position); return; }
        const int n = juce::jmax(1, bass.length);
        const auto at = bassTickAt(beatAtX(e.position.x));
        bass.cells = grabCells;
        if (grab == stretchesIt)
        {
            const int count = static_cast<int>(juce::jlimit<std::int64_t>(1, n, at - grabTick + 1));
            if (count < grabCount) takeBassNote(grabCell);
            putBassNote(grabCell, count, grabPacked);
            bassEdited();
            return;
        }
        const auto tick = at - grabFrom;
        const int cell = static_cast<int>((tick % n + n) % n), wanted = noteAtY(e.position.y);
        if (cell == grabCell && wanted == grabNote) { if (bass.cells != bassPlaced) bassEdited(); bassPlaced = bass.cells; return; }
        int packed = grabPacked;
        const auto lane = bass.lane();
        const auto chord = bassAround.song.at(PnordeBass::beatOf(lane, tick, 0.0) + 1.0e-6);
        const auto safeChord = chord.root < 0 ? PnordeBass::harmonyOf(bassAround.song.tonality.key, 0, bassAround.song.tonality.scale) : chord;
        if (wanted != grabNote)
        {   // up or down: the nearest note of the chord there. Only sideways: it keeps its part.
            auto c = PnordeBass::cellFor(wanted, safeChord, bassAround.song.tonality, bass.lowest);
            const auto old = PnordeBass::unpack(grabPacked);
            c.strength = old.strength; c.length = old.length;
            packed = PnordeBass::pack(c);
            hearOne(PnordeBass::noteFor(c, safeChord, safeChord, bassAround.song.tonality, bass.lowest));
        }
        takeBassNote(grabCell);
        putBassNote(cell, grabCount, packed);
        bassPlaced = bass.cells;
        bassEdited();
    }
    // The wheel over a note: louder or softer.
    bool bassWheel(juce::Point<float> p, float by)
    {
        const int under = bassNoteAt(p);
        if (under < 0 || std::abs(by) < 0.001f) return false;
        std::int64_t head = 0;
        const int n = juce::jmax(1, bass.length);
        if (!PnordeBass::headOf(bass.lane(), bassTickAt(bassHeard[static_cast<size_t>(under)].start), head)) return false;
        auto& packed = bass.cells[static_cast<size_t>((head % n + n) % n)];
        auto c = PnordeBass::unpack(packed);
        c.strength = juce::jlimit(10, 127, c.strength + (by > 0.0f ? 5 : -5));
        packed = PnordeBass::pack(c);
        bassEdited();
        return true;
    }
    void bassHover(const juce::MouseEvent& e)
    {
        const int card = bassCardAt(e.getPosition()), under = card >= 0 ? -1 : bassNoteAt(e.position);
        const auto box = under >= 0 ? bassNoteBox(bassHeard[static_cast<size_t>(under)]) : juce::Rectangle<float>();
        setMouseCursor(card >= 0 ? juce::MouseCursor::PointingHandCursor
                     : under >= 0 ? (box.getWidth() > 11.0f && e.position.x > box.getRight() - 6.0f ? juce::MouseCursor::RightEdgeResizeCursor : juce::MouseCursor::DraggingHandCursor)
                     : bassGrid().contains(e.position) ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
        if (card == bassHoverCard) return;
        for (const int i : { card, bassHoverCard }) if (i >= 0) repaint(bassCard(i).expanded(2));
        bassHoverCard = card;
        repaint(0, 290, getWidth(), 26);
    }
    juce::String bassTip(juce::Point<int> p) const
    {
        if (const int card = bassCardAt(p); card >= 0) return PnordeBassLines::idea(card).say;
        if (!bassGrid().contains(p.toFloat())) return {};
        return bassNoteAt(p.toFloat()) >= 0 ? "Drag: move it. Its right end: longer or shorter. Mouse wheel: louder or softer. Right-click: remove it."
                                            : "Click: a new note, on the nearest note of the chord. Drag on to make it longer.";
    }

    // ---- pictures --------------------------------------------------------------------------------
    static juce::String fromUtf8(const std::string& s) { return juce::String::fromUTF8(s.c_str(), static_cast<int>(s.size())); }
    // What the tab says about itself: what it found in your song, or what the mouse points at.
    juce::String bassSays() const
    {
        if (bassSilent) return "Waiting for your DAW: its audio engine is switched off, so nothing can sound yet.";
        if (bassHoverCard >= 0) return juce::String(PnordeBassLines::idea(bassHoverCard).name) + ":  " + PnordeBassLines::idea(bassHoverCard).say;
        if (bass.anyNote())
        {
            if (!bass.on) return "The bass is switched off.";
            if (bassIdea < 0) return "Your own line. It follows your chords, whatever they are.";
            return juce::String(PnordeBassLines::idea(bassIdea).name) + (bassOwn ? ":  with your own changes. REROLL starts it afresh." : ":  " + juce::String(PnordeBassLines::idea(bassIdea).say));
        }
        const auto f = bassAround.fits();
        const auto name = [](int i) { return juce::String(PnordeBassLines::idea(i).name); };
        const auto three = name(f[0]) + ", " + name(f[1]) + " or " + name(f[2]);
        const auto chords = bassAround.song.chords.size();
        if (chords == 0) return "No chords yet: the bass stays on the key note until there are some.";
        return "Found " + juce::String(static_cast<int>(chords)) + (chords == 1 ? " chord" : " chords")
             + (bassAround.genre >= 0 ? ", " + juce::String(PnordeBand::genreName(bassAround.genre)).toUpperCase() : bassAround.strummed ? juce::String(" with a strum") : juce::String()) + ".  Try " + three + ".";
    }
    // The whole tab.
    void paintBass(juce::Graphics& g)
    {
        PnordeText::draw(g, "This song has its bass in a lane of its own. It keeps playing as before.", 35, 51, 640, 23, juce::Justification::centredLeft);
        const auto area = bassRoll.toFloat(), grid = bassGrid();
        g.setColour(palette.cream.withAlpha(0.55f)); g.fillRoundedRectangle(area, 5.0f);
        g.setColour(palette.teal.withAlpha(0.45f)); g.drawRoundedRectangle(area, 5.0f, 1.0f);
        const auto& song = bassAround.song;
        const double page = bassPageBeats(), from = bassPage * page, bar = bassBar();
        const float row = bassRow();
        {
            juce::Graphics::ScopedSaveState keep(g);
            g.reduceClipRegion(bassRoll);
            // under every chord: its notes as bright rows, the root brightest
            const double round = song.beats();
            const int rounds = round > 0.0 ? static_cast<int>(std::ceil(bassTotal() / round)) : 0;
            float lastName = -100.0f;
            for (int k = 0; k < juce::jmax(1, rounds); ++k)
                for (size_t i = 0; i < juce::jmax<size_t>(1, song.chords.size()); ++i)
                {
                    const bool real = !song.chords.empty();
                    const double start = real ? k * round + song.chords[i].start : 0.0, end = real ? start + song.chords[i].beats : bassTotal();
                    if (end <= from || start >= from + page) continue;
                    const float x0 = grid.getX() + static_cast<float>((juce::jmax(start, from) - from) / page) * grid.getWidth(), x1 = grid.getX() + static_cast<float>((juce::jmin(end, from + page) - from) / page) * grid.getWidth();
                    const auto h = real && song.chords[i].harmony.root >= 0 ? song.chords[i].harmony : PnordeBass::harmonyOf(song.tonality.key, 0, song.tonality.scale);
                    for (int n = bass.lowest; n <= bassTop(); ++n)
                    {
                        const int up = PnordeBass::pc(n - h.root);
                        const float strength = up == 0 ? 0.26f : up == h.fifth ? 0.15f : up == h.third || up == h.seventh ? 0.10f : 0.0f;
                        if (strength <= 0.0f) continue;
                        g.setColour(palette.teal.withAlpha(strength)); g.fillRect(x0, bassY(n), x1 - x0, row - 0.4f);
                    }
                    if (start >= from - 1.0e-6)
                    {
                        g.setColour(palette.ink.withAlpha(0.42f)); g.fillRect(x0, area.getY() + 2.0f, 1.2f, area.getHeight() - 4.0f);
                    }
                    if (real && i < bassAround.names.size() && x0 - lastName > 24.0f)
                    {
                        g.setColour(palette.ink); g.setFont(font(12.0f, true));
                        PnordeText::fitted(g, fromUtf8(bassAround.names[i]), juce::roundToInt(x0) + 4, bassRoll.getY() + 2, juce::jmax(22, juce::roundToInt(x1 - x0) - 6), 17, juce::Justification::centredLeft, 1);
                        lastName = x0;
                    }
                }
            // bars and beats
            for (double b = 0.0; b < bassTotal() + 1.0e-6; b += 1.0)
            {
                if (b < from - 1.0e-6 || b > from + page + 1.0e-6) continue;
                const bool barLine = std::abs(b / bar - std::round(b / bar)) < 1.0e-6;
                g.setColour(palette.ink.withAlpha(barLine ? 0.34f : 0.11f));
                g.fillRect(grid.getX() + static_cast<float>((b - from) / page) * grid.getWidth(), grid.getY(), barLine ? 1.2f : 0.8f, grid.getHeight());
            }
            // the names of the roots at the left
            g.setFont(font(10.0f));
            for (int n = bass.lowest; n <= bassTop(); ++n)
            {
                if (PnordeBass::pc(n) != 0 && n != bass.lowest) continue;
                g.setColour(palette.ink.withAlpha(0.7f));
                PnordeText::draw(g, juce::String(PnordeChordDiagram::noteName(n)), juce::Rectangle<float>(area.getX() + 4.0f, bassY(n) + row * 0.5f - 7.0f, 27.0f, 14.0f).toNearestInt(), juce::Justification::centredRight);
            }
            // the notes
            for (const auto& n : bassHeard)
            {
                const auto box = bassNoteBox(n);
                if (box.isEmpty()) continue;
                const float strength = juce::jlimit(0.35f, 1.0f, static_cast<float>(n.strength) / 105.0f);
                g.setColour(palette.coral.withAlpha(bass.on ? strength : 0.3f)); g.fillRoundedRectangle(box, juce::jmin(2.0f, box.getHeight() * 0.3f));
                g.setColour(palette.ink.withAlpha(0.75f)); g.fillRect(box.withWidth(1.6f));
            }
            if (bassLine >= grid.getX()) { g.setColour(palette.ink); g.fillRect(bassLine - 0.8f, grid.getY(), 1.8f, grid.getHeight()); }
            if (bassHeard.empty())
            {
                g.setColour(palette.ink.withAlpha(0.85f)); g.setFont(font(15.0f, true));
                PnordeText::fitted(g, song.chords.empty() ? "NO CHORDS YET" : "PICK AN IDEA BELOW, OR DRAW NOTES HERE", bassRoll.withTrimmedLeft(32).withTrimmedTop(20), juce::Justification::centred, 1);
            }
        }
        g.setColour(palette.ink); g.setFont(font(12.0f, true));
        PnordeText::fitted(g, bassSays(), 28, 293, bassPages() > 1 ? 720 : 866, 22, juce::Justification::centredLeft, 1);
        if (bassPages() > 1)
        {
            g.setColour(palette.ink.withAlpha(0.7f)); g.setFont(font(10.0f, true));
            PnordeText::draw(g, juce::String(bassPage + 1) + " / " + juce::String(bassPages()), bassRoll.getRight() - 112, 293, 50, 22, juce::Justification::centredRight);
        }
        paintBassCards(g);
        label(g, "BUSY", 28, 485, palette.coral); label(g, "NOTE LENGTH", 28, 515, palette.amber);
        label(g, "SWING", 346, 485, palette.teal); label(g, "LOWEST NOTE", 346, 515, palette.lavender);
        label(g, "CHANNEL", 686, 485, palette.teal); label(g, "PLAYS", 686, 515, palette.amber);
        g.setColour(palette.ink.withAlpha(0.72f)); g.setFont(font(11.0f));
        PnordeText::fitted(g, "In the picture:  click = new note     drag = move     right end = longer     right-click = remove     wheel = louder / softer", 28, 551, 640, 24, juce::Justification::centredLeft, 1);
        if (bass.part == 1) PnordeText::fitted(g, "This PNORDE plays only the bass now: its chords and lanes are silent.", 28, 576, 640, 22, juce::Justification::centredLeft, 1);
        else if (bass.part == 2) PnordeText::fitted(g, "This PNORDE leaves the bass to another PNORDE.", 28, 576, 640, 22, juce::Justification::centredLeft, 1);
    }
    // One card for each idea, with a small picture of its rhythm.
    void paintBassCards(juce::Graphics& g)
    {
        const auto best = bassAround.fits();
        const double beats = 2.0 * bassBar();
        for (int i = 0; i < PnordeBassLines::ideaCount; ++i)
        {
            const auto card = bassCard(i);
            if (!g.getClipBounds().intersects(card.expanded(2))) continue;
            const bool chosen = i == bassIdea, over = i == bassHoverCard, fits = std::find(best.begin(), best.end(), i) != best.end();
            const auto face = chosen ? palette.amber.withAlpha(0.30f) : palette.middle.withAlpha(over ? 0.55f : 0.30f);
            g.setColour(face); g.fillRoundedRectangle(card.toFloat(), 4.0f);
            g.setColour(chosen ? palette.amber : fits ? palette.teal : palette.ink.withAlpha(over ? 0.6f : 0.22f));
            g.drawRoundedRectangle(card.toFloat().reduced(0.5f), 4.0f, chosen ? 2.0f : fits ? 1.6f : 1.0f);
            g.setColour(palette.ink); g.setFont(font(11.0f, true));
            PnordeText::fitted(g, PnordeBassLines::idea(i).name, card.getX() + 7, card.getY() + 3, fits ? 78 : 106, 15, juce::Justification::centredLeft, 1);
            if (fits)
            {
                const auto tag = juce::Rectangle<float>(static_cast<float>(card.getRight()) - 34.0f, static_cast<float>(card.getY()) + 5.0f, 28.0f, 12.0f);
                g.setColour(palette.teal); g.fillRoundedRectangle(tag, 2.0f);
                g.setColour(palette.teal.contrasting(1.0f)); g.setFont(font(9.0f, true));
                PnordeText::draw(g, "FITS", tag.toNearestInt(), juce::Justification::centred);
            }
            const auto& notes = bassMini[static_cast<size_t>(i)];
            const auto box = card.toFloat().withTrimmedTop(20.0f).reduced(7.0f, 4.0f);
            int low = 200, high = 0;
            for (const auto& n : notes) { low = juce::jmin(low, n.note); high = juce::jmax(high, n.note); }
            const float span = static_cast<float>(juce::jmax(7, high - low));
            for (const auto& n : notes)
            {
                const float x = box.getX() + static_cast<float>(n.start / beats) * box.getWidth(), w = juce::jmax(1.6f, static_cast<float>((n.end - n.start) / beats) * box.getWidth() - 0.7f);
                const float y = box.getBottom() - 3.0f - (box.getHeight() - 3.0f) * static_cast<float>(n.note - low) / span;
                g.setColour((chosen ? palette.coral : palette.ink).withAlpha(n.strength < 60 ? 0.4f : 0.85f));
                g.fillRect(x, y, w, 3.0f);
            }
        }
    }

    PnordeBassLines::Setting bass, bassOpened;
    PnordeBassLines::Around bassAround;
    PnordeBassLines::Wish bassWish;
    int bassIdea = -1, bassPage = 0, bassHoverCard = -1, bassSaid = -1;
    bool bassKnown = false, bassOwn = false, bassPending = false, bassTouched = false, bassHearing = false, bassSilent = false;
    juce::uint32 bassSince = 0;
    float bassLine = -1.0f;                                     // where the playhead is drawn
    std::vector<BassNote> bassHeard;
    std::array<std::vector<BassNote>, PnordeBassLines::ideaCount> bassMini;
    std::vector<std::array<int, PnordeBass::maxCells>> bassBeen;
    PnordeHearLoop::Loop bassBand;                              // everything but the bass, played ahead
    enum Grab { noGrab = 0, movesIt, stretchesIt, freshNote } grab = noGrab;
    std::int64_t grabTick = 0;
    int grabCell = 0, grabCount = 1, grabFrom = 0, grabNote = 0, grabPacked = 0;
    std::array<int, PnordeBass::maxCells> grabCells {}, bassPlaced {};
    const juce::Rectangle<int> bassRoll { 28, 82, 866, 208 };
    juce::Slider bassBusy, bassLong, bassSwingDial, bassLow;
    juce::ComboBox bassChannelBox, bassPartBox;
    PnordeGeneratorToggle bassOnOff { "BASS ON" };
    juce::TextButton bassRemove { "REMOVE" }, bassHear { "HEAR IT" }, bassMakeChords { "MAKE CHORDS" }, bassLeft { "<" }, bassRight { ">" }, basslineTab { "BASS" };
    PnordeSequenceDragHandle bassDrag;
