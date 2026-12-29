// ============================================================================
// PnordeRhythmPanel.inl - v0.11.0 the RHYTHM window (v0.12.0: + EUCLIDEAN, v0.21.0: + PITCH PLAYS A)
// ============================================================================
// WHAT IT DOES
// Included once by PluginEditor.cpp (it uses that file's theme, fonts, toggle).
// One window replaces the Euclidean generator, the Groove generator and the old
// random menu. SIMPLE shows a style, six sliders and a picture of the rhythm;
// ADVANCED adds every other control. The panel never touches the processor: it
// computes complete lanes from a snapshot and hands them to onWrite.
//
// THE THREE TABS
//   STYLES     one rhythm shapes every ticked lane (maths: PnordeRhythm.h).
//   EUCLIDEAN  every lane has its own ring of hits (maths: PnordeEuclidLanes.h).
//   BASS       only in songs from before v0.21.0 that have a bass in a lane of its own (PnordeBassPanel.inl). New bass
//              lines are ordinary notes in SEQ + PITCH: PITCH PLAYS A here, or page 4 of COMPOSITION.
// The little wave on a lane under WRITE TO (v0.22.0) gives that lane a shape of its own (PnordeRhythmShapes.inl).
// PITCH PLAYS A (v0.21.0) appears when PITCH is ticked: which notes the hits play (PnordeRhythmLine.h).
// The first two start from `basis`: the lanes as they were when the tab opened. Changing
// tab takes what you made along, so you can put a ring on top of a style.
//
// WHERE TO LOOK
//   a new control     member at the bottom + setup() in the constructor +
//                     setBounds in resized() + a name in boxes()/sliders()
//                     (that also saves it) + read it in update()
//   what is saved     memory() / restore(), one "name=value" line each
//   when it writes    changed() marks the rhythm dirty, the timer writes it
//                     30 times a second at most (LIVE on), DONE writes it at last
//
// WHO USES IT
//   GENERATE in the bottom row: showRhythmPanel() in PluginEditor.cpp.
// BE CAREFUL
//   It overwrites lanes while you listen (LIVE). So it keeps the lanes from before, and CANCEL and UNDO bring them back.
// ============================================================================
class PnordeRhythmPanel final : public juce::Component, public juce::TooltipClient, public PnordeSpots, private juce::Timer
{
public:
    struct LaneInfo { PnordeRhythm::Lane lane; juce::String name; juce::Colour colour; bool ticked = false; };
    std::function<void(const std::vector<PnordeRhythm::Lane>&)> onWrite;
    std::function<void(const juce::String&)> onMemory, onFavourites;
    std::function<void()> onClose;
    std::function<int()> playhead;                 // the SEQ step that sounds now, or -1
    std::function<int(int)> lanePlayhead;          // the same for any lane row (EUCLIDEAN)
    // BASS (PnordeBassPanel.inl)
    std::function<PnordeBassLines::Setting()> onBassNow;                 // the BASS lane as it is
    std::function<PnordeBassLines::Around()> onBassAround;               // the chords, the genre, the strum
    std::function<void(const PnordeBassLines::Setting&)> onBass;         // write it
    std::function<PnordeHearLoop::Loop(double)> onBassBand;              // so many beats of everything but the bass
    std::function<juce::File(PnordeHearLoop::Loop, double)> onBassClip;  // the .mid to drag
    std::function<double()> bassBeat;                                    // beats since the first bar, or below 0
    std::function<int(int)> bassOut;                                     // the key the synth gets for a note (KEYMAP)
    std::function<void(int)> onBassNote;                                 // let me hear this note
    std::function<void()> onWantChords;
    // PITCH PLAYS A (v0.21.0)
    std::function<int()> bassUp;                                         // octaves a bass line has to be written higher
    std::function<juce::String(int)> noteName;                           // of a pitch class, in your key
    std::function<void()> onLearnLine, onMoveBass;
    // DIGITAL HARDCORE (v0.24.1): wild rolls in the RATCHET lane (PnordeWildRolls.h)
    std::function<bool()> roomForRatchet;                                // is there a place for one more lane?
    std::function<std::optional<LaneInfo>()> onAddRatchet;               // adds an empty one. It belongs to the one UNDO step of this visit
    std::function<void()> onTakeBack;                                    // CANCEL after that: the song as it was when the window opened
    int songKey = 0;
    bool writesLine() const { return tab == 0 && lineWritten; }
    PnordeHearLoop::Player* machine = nullptr;                           // plays it without the DAW

    // laneList: the lanes as they are now.
    PnordeRhythmPanel(const ThemeDefinition& theme, std::vector<LaneInfo> laneList, int scale, int hostMeter)
        : palette(theme), lanes(std::move(laneList)), live("LIVE")
    {
        options.scale = scale; hostsMeter = hostMeter;
        for (const auto& l : lanes) { originals.push_back(l.lane); rings.push_back(PnordeEuclidLanes::ringFor(l.lane)); }
        if (!rings.empty()) rings.front().on = true;
        ringPlaying.assign(lanes.size(), -1);
        basis = originals;
        setSize(922, 664);
        setOpaque(false);
        setWantsKeyboardFocus(true);
        fillStyles();
        length.addItem("KEEP MY LENGTH", 1);
        for (int b : { 1, 2, 4, 8 }) length.addItem(juce::String(b) + (b == 1 ? " bar" : " bars"), 100 + b);
        for (int m = 0; m < PnordeRhythm::methodCount; ++m) method.addItem(PnordeRhythm::methodName(m), m + 1);
        clave.addItem("THE STYLE'S OWN", 1); clave.addSeparator();
        for (int i = 0; i < PnordeRhythm::timelineCount; ++i) clave.addItem(PnordeRhythm::timeline(i).name, i + 2);
        meter.addItem("SONG'S METER (" + juce::String(PnordeMeter::get(hostsMeter).name) + ")", 1); meter.addSeparator();
        for (int m = 0; m < PnordeMeter::count; ++m) meter.addItem(PnordeMeter::get(m).name, m + 2);
        const char* speeds[] { "AUTO (what the style needs)", "KEEP MY SPEED", "1/8 steps", "1/16 steps", "1/32 steps", "1/8 triplets", "1/16 triplets", "1/8 dotted" };
        for (int i = 0; i < 8; ++i) speed.addItem(speeds[i], i + 1);
        const char* clockNames[] { "SMART (lanes like SEQ follow it)", "ALL THE SAME AS SEQ", "KEEP EVERY LANE'S CLOCK", "DIFFERENT LENGTHS", "HALF + DOUBLE TIME", "TRIPLETS AGAINST 16THS", "ANYTHING GOES" };
        for (int i = 0; i < 7; ++i) clocks.addItem(clockNames[i], i + 1);
        for (int i = 0; i < PnordeRhythm::shapeCount; ++i) melody.addItem(PnordeRhythm::shapeName(i), i + 1);
        for (int i = 0; i < PnordeRhythm::motionCount; ++i) motion.addItem(PnordeRhythm::motionName(i), i + 1);
        styleBox.setTooltip("The kind of rhythm. A new style starts with its own textbook pattern, HITS, SYNCOPATION and SWING.");
        length.setTooltip("How long the SEQ pattern is. Longer patterns become a phrase: A, A', A, B.");
        method.setTooltip("How the steps are chosen. EVEN SPREAD = Euclidean. CELLS = groups of 2 and 3. LAYERS = two pulses at once. PUSH = just before the beat.");
        clave.setTooltip("The clave or bell used by CLAVE / BELL styles. Picking one switches METHOD to it.");
        meter.setTooltip("The bar the accents follow.");
        speed.setTooltip("The SEQ lane's step size.");
        clocks.setTooltip("What happens to the other lanes' lengths and speeds. Different clocks make patterns that take longer to repeat.");
        melody.setTooltip("The line the PITCH lane plays (tick PITCH). Always inside your SCALE.");
        motion.setTooltip("How MACRO, MOD and EXPRESSION lanes move (tick them).");
        for (auto* combo : { &styleBox, &length, &method, &clave, &meter, &speed, &clocks, &melody, &motion })
        {
            addAndMakeVisible(*combo);
            combo->setColour(juce::ComboBox::backgroundColourId, palette.paper);
            combo->setColour(juce::ComboBox::textColourId, palette.ink);
            combo->setColour(juce::ComboBox::outlineColourId, palette.teal);
            combo->setColour(juce::ComboBox::arrowColourId, palette.ink);
            if (combo != &styleBox) { combo->setSelectedId(1, juce::dontSendNotification); combo->onChange = [this] { changed(); }; }
        }
        styleBox.onChange = [this] { chooseStyle(styleBox.getSelectedId()); };
        clave.onChange = [this] { if (clave.getSelectedId() > 1) method.setSelectedId(PnordeRhythm::methodTimeline + 1, juce::dontSendNotification); changed(); };
        setup(hits, 0, 100, 45, palette.coral, "How many steps play.");
        setup(sync, 0, 100, 35, palette.teal, "How far the rhythm leans off the beat. The middle (the marked zone) is where most people want to move.");
        setup(accents, 0, 100, 60, palette.amber, "The difference between loud and soft notes. 0 = all the same.");
        setup(variation, 0, 100, 30, palette.lavender, "How much later bars change. 0 = every bar the same.");
        setup(fill, 0, 100, 30, palette.coral, "Build-up in the last beats of the pattern.");
        setup(swing, PnordeSwing::straight, PnordeSwing::maximum, PnordeSwing::straight, palette.teal, "Swing for the ticked lanes. 50 = straight, 66 = triplet swing.");
        setup(ghosts, 0, 100, 20, palette.lavender, "Very soft notes between the main ones.");
        setup(repeats, 0, 100, 0, palette.coral, "Rolls: some notes are struck several times (tick RATCHET to write them).");
        setup(human, 0, 100, 20, palette.amber, "Small differences in strength, like a person playing.");
        setup(alive, 0, 100, 0, palette.teal, "Weak notes get a chance below 100 %, so the loop keeps changing while it plays.");
        setup(noteLength, 1, 100, 60, palette.amber, "");
        noteLength.setVisible(false);                        // v0.23.1: `hold` took its place. It still carries the style's own length, and what an older song chose here
        setup(hold, -100, 100, 0, palette.amber, "Too choppy? To the right the notes get longer, to the left shorter. The middle is how the style plays them. The groove stays: runs keep a little air, and ghost notes stay small. Double-click = the middle.");
        hold.setDoubleClickReturnValue(true, 0.0);
        hold.textFromValueFunction = [](double v) { const int n = juce::roundToInt(v); return (n > 0 ? "+" : "") + juce::String(n); };
        hold.updateText();
        hold.onValueChange = [this]
        {   // it works through the GATE LENGTH lane, so that one has to be on
            if (value(hold) != 0) for (auto& l : lanes) if (l.lane.role == PnordeRhythm::roleLength) l.ticked = true;
            changed();
        };
        setup(rotate, -16, 16, 0, palette.teal, "Start the pattern earlier or later.");
        setup(range, 0, 100, 50, palette.lavender, "How far the PITCH line travels.");
        setup(amount, 0, 100, 100, palette.coral, "Blend with what you had: 0 = your own lanes, 100 = all new.");
        for (juce::TextButton* button : std::initializer_list<juce::TextButton*> { &reroll, &varyIt, &back, &forward, &cancel, &done, &closeX, &more, &reset, &save, &previous, &next })
        {
            addAndMakeVisible(*button);
            button->setColour(juce::TextButton::buttonColourId, palette.middle);
            button->setColour(juce::TextButton::textColourOffId, palette.ink);
        }
        const auto tint = [](juce::TextButton& b, juce::Colour c)
        { b.setColour(juce::TextButton::buttonColourId, c.brighter(0.2f)); b.setColour(juce::TextButton::textColourOffId, c.contrasting(1.0f)); };
        tint(reroll, palette.amber); tint(done, palette.teal); tint(closeX, palette.coral);
        reroll.setButtonText("REROLL"); varyIt.setButtonText("VARY"); back.setButtonText("UNDO"); forward.setButtonText("REDO");
        cancel.setButtonText("CANCEL"); done.setButtonText("DONE"); closeX.setButtonText("X");
        reset.setButtonText("RESET"); save.setButtonText("SAVE"); previous.setButtonText("<"); next.setButtonText(">");
        reroll.setTooltip("A new rhythm with the same settings.");
        varyIt.setTooltip("Change this rhythm a little. Press again to move further away.");
        back.setTooltip("Take back the last change in this window (" PNORDE_CTRL " + Z).");
        forward.setTooltip("Bring back what UNDO took away (" PNORDE_CTRL " + Y).");
        cancel.setTooltip("Close and put every lane back as it was.");
        done.setTooltip("Keep what the picture shows and close. One Undo brings the old lanes back.");
        reset.setTooltip("Back to this style's textbook rhythm.");
        save.setTooltip("Keep this rhythm in MY RHYTHMS (at the end of the STYLE list), for every project.");
        previous.setTooltip("Previous style"); next.setTooltip("Next style");
        makeFitControls();
        makeRingControls();
        makeLineControls();
        makeShapeControls();
        makeBassControls();
        reroll.onClick = [this] { if (tab == bassTab) { rollBass(); return; } if (tab == 1) { rollRings(false); return; } options.seed = static_cast<std::uint32_t>(juce::Random::getSystemRandom().nextInt()) | 1u; options.twist = 0; moves.clear(); changed(); };
        varyIt.onClick = [this] { if (tab == bassTab) varyBass(); else vary(); };
        back.onClick = [this] { goBack(); }; forward.onClick = [this] { goForward(); };
        setWantsKeyboardFocus(true);                                      // Ctrl + Z and Ctrl + Y belong to this window while it is open
        reset.onClick = [this] { hold.setValue(0, juce::dontSendNotification); wild = 0; chooseStyle(options.style + 1, false); };
        stylesTab.onClick = [this] { setTab(0); };
        ringsTab.onClick = [this] { setTab(1); };
        save.onClick = [this] { askName(); };
        previous.onClick = [this] { step(-1); };
        next.onClick = [this] { step(1); };
        more.onClick = [this] { setAdvanced(!advanced); remember(); };
        done.onClick = [this] { write(); finish(); };
        cancel.onClick = [this]
        {   // lanes AND settings as they were, so nothing is left for Undo
            stopTimer(); cancelled = true;
            stopBass();
            if (laneAdded && onTakeBack) onTakeBack();           // v0.24.1: the new lane goes, too
            else { if (onWrite) onWrite(originals); if (bassTouched && onBass) onBass(bassOpened); }
            if (onMemory) onMemory(openedWith);
            if (onClose) onClose();
        };
        closeX.onClick = [this] { finish(); };
        addAndMakeVisible(live);
        live.setThemeColours(palette.ink, palette.teal);
        live.setToggleState(true, juce::dontSendNotification);
        live.setTooltip("Hear every change at once. Off = nothing is written until DONE.");
        live.onClick = [this]
        {
            if (live.getToggleState()) write();
            else
            {   // back to how it was; DONE writes everything that waits
                if (onWrite) onWrite(originals);
                lanesPending = lanesTouched;
                if (bassTouched && onBass) { onBass(bassOpened); bassPending = true; }
            }
            remember();
        };
        showTab();
        styleBox.setSelectedId(options.style + 1, juce::dontSendNotification);
        styleValues();
        update();
        history = { memory(andLanes) }; undone.clear();
        startTimerHz(30);
    }
    ~PnordeRhythmPanel() override { stopTimer(); if (bassHearing && machine != nullptr) machine->stop(); }

    // ---- memory (opaque text, kept in the project) --------------------------------
    enum Keep { rhythmOnly = 0, andLanes, everything };     // a favourite / a step of UNDO / the project
    // All settings as text, for the song or for MY RHYTHMS. Never rename a line.
    juce::String memory(Keep keep = everything) const
    {
        juce::StringArray lines { "v=1" };
        const auto put = [&lines](const char* key, int value) { lines.add(juce::String(key) + "=" + juce::String(value)); };
        if (keep == everything) { put("advanced", advanced ? 1 : 0); put("live", live.getToggleState() ? 1 : 0); put("tab", tab); }
        if (keep != rhythmOnly)
        {   // v0.12.0: one short word per lane (an older PNORDE skips this line)
            juce::StringArray words;
            for (size_t i = 0; i < rings.size(); ++i) words.add(PnordeEuclidLanes::pack(lanes[i].lane.row, rings[i]));
            lines.add("rings=" + words.joinIntoString(";"));
            put("ring", ringLane);
        }
        if (keep == andLanes && bassKnown) lines.add("bass=" + packBass());      // a step of UNDO; the song keeps the bass by itself
        if (keep != rhythmOnly && anyShape()) lines.add("shapes=" + packShapes());      // v0.22.0
        put("style", options.style);
        for (const auto& c : boxes()) put(c.key, c.box->getSelectedId());
        for (const auto& s : sliders()) put(s.key, juce::roundToInt(s.slider->getValue()));
        if (fitOn) put("fitGenre", fitGenre + 1);                         // v0.23.0: no such line = off
        if (value(hold) != 0) put("hold", value(hold));                   // v0.23.1: these two only when they are used
        if (!moves.empty())
        {
            juce::String text; for (const auto& [a, b] : moves) text << (text.isEmpty() ? "" : ",") << a << "-" << b;
            lines.add("moves=" + juce::String(movesBar) + ":" + text);
        }
        if (mess != 0) lines.add("mess=" + juce::String(static_cast<juce::int64>(mess)));
        if (wild != 0 && keep != rhythmOnly) lines.add("wild=" + juce::String(static_cast<juce::int64>(wild)));      // v0.24.1: not in a favourite, it unlocks a lane
        if (line.kind != 0) put("line", line.kind);                       // v0.21.0: only what is not as usual
        if (line.colour >= 0) put("lineColour", line.colour);
        if (lineIdea.getSelectedId() != PnordeBassLines::rootFive + 1) put("lineIdea", line.idea);
        lines.add("seed=" + juce::String(static_cast<juce::int64>(options.seed)));
        put("twist", options.twist);
        juce::String pins, rows;
        for (auto p : options.pins) pins << juce::String(static_cast<int>(p));
        for (const auto& l : lanes) if (l.ticked) rows << (rows.isEmpty() ? "" : ",") << l.lane.row;
        lines.add("pins=" + pins.trimCharactersAtEnd("0"));
        if (keep != rhythmOnly) lines.add("rows=" + rows);
        return lines.joinIntoString("\n");
    }
    // Opens what memory() saved, also from older versions.
    void restore(const juce::String& text)
    {
        juce::StringPairArray m;
        for (const auto& line : juce::StringArray::fromLines(text.substring(0, 16384)))
            if (const int eq = line.indexOfChar('='); eq > 0 && eq < 24) m.set(line.substring(0, eq), line.substring(eq + 1));
        if (m["v"].getIntValue() != 1) return;
        options.style = juce::jlimit(0, PnordeRhythm::styleCount() - 1, m["style"].getIntValue());
        styleBox.setSelectedId(options.style + 1, juce::dontSendNotification);
        styleValues();
        for (const auto& c : boxes())
            if (m.containsKey(c.key) && c.box->indexOfItemId(m[c.key].getIntValue()) >= 0) c.box->setSelectedId(m[c.key].getIntValue(), juce::dontSendNotification);
        for (const auto& s : sliders())
            if (m.containsKey(s.key)) s.slider->setValue(juce::jlimit(s.slider->getMinimum(), s.slider->getMaximum(), m[s.key].getDoubleValue()), juce::dontSendNotification);
        options.seed = static_cast<std::uint32_t>(m["seed"].getLargeIntValue());
        options.twist = juce::jlimit(0, mostTwist, m["twist"].getIntValue());
        const auto saved = [&m](const char* key, int low, int high, int usual) { return m.containsKey(key) ? juce::jlimit(low, high, m[key].getIntValue()) : usual; };
        fitOn = m.containsKey("fitGenre"); if (fitOn) fitGenre = saved("fitGenre", 1, PnordeBand::genreCount, 1) - 1;
        hold.setValue(saved("hold", -100, 100, 0), juce::dontSendNotification);
        moves.clear(); movesBar = m["moves"].getIntValue();
        for (const auto& word : juce::StringArray::fromTokens(m["moves"].fromFirstOccurrenceOf(":", false, false), ",", ""))
        {
            const int a = word.getIntValue(), b = word.fromFirstOccurrenceOf("-", false, false).getIntValue();
            if (word.containsChar('-') && a >= 0 && b >= 0 && a < PnordeRhythm::maxSteps && b < PnordeRhythm::maxSteps && a != b && static_cast<int>(moves.size()) < PnordeRhythm::mostMoves) moves.push_back({ a, b });
        }
        mess = m.containsKey("mess") ? static_cast<std::uint32_t>(m["mess"].getLargeIntValue()) : 0u;
        wild = m.containsKey("wild") ? static_cast<std::uint32_t>(m["wild"].getLargeIntValue()) : 0u;
        showFit();
        line.kind = saved("line", 0, 1, 0); line.colour = saved("lineColour", 0, PnordeMelody::colourCount - 1, -1); line.idea = saved("lineIdea", 0, PnordeBassLines::ideaCount - 1, PnordeBassLines::rootFive);
        lineColour.setSelectedId(line.colour + 2, juce::dontSendNotification); lineIdea.setSelectedId(line.idea + 1, juce::dontSendNotification);
        options.pins = {};
        const auto pins = m["pins"];
        for (int i = 0; i < juce::jmin(PnordeRhythm::maxSteps, pins.length()); ++i)
            options.pins[static_cast<size_t>(i)] = static_cast<signed char>(pins[i] == '1' ? 1 : pins[i] == '2' ? 2 : 0);
        if (m.containsKey("advanced")) setAdvanced(m["advanced"].getIntValue() != 0);
        for (const auto& word : juce::StringArray::fromTokens(m["rings"], ";", ""))
        {
            int row = -1; PnordeEuclidLanes::Ring ring;
            if (!PnordeEuclidLanes::unpack(word.toStdString(), row, ring)) continue;
            for (size_t i = 0; i < lanes.size(); ++i) if (lanes[i].lane.row == row) rings[i] = PnordeEuclidLanes::clean(ring, lanes[i].lane);
        }
        if (m.containsKey("ring")) ringLane = juce::jlimit(0, juce::jmax(0, static_cast<int>(rings.size()) - 1), m["ring"].getIntValue());
        if (m.containsKey("tab")) { tab = juce::jlimit(0, int(bassTab), m["tab"].getIntValue()); if (tab == bassTab && !bassInUse()) tab = 0; if (tab == bassTab) openBass(); showTab(); }
        showRing();
        if (bassKnown && m.containsKey("bass")) unpackBass(m["bass"]);
        if (m.containsKey("live")) live.setToggleState(m["live"].getIntValue() != 0, juce::dontSendNotification);
        if (m.containsKey("rows"))
        {
            const auto rows = juce::StringArray::fromTokens(m["rows"], ",", "");
            for (auto& l : lanes) l.ticked = rows.contains(juce::String(l.lane.row));
            unpackShapes(m["shapes"]);                                     // not in a favourite: your lanes keep theirs
        }
        update();
    }
    void reopen(const juce::String& text)
    {
        openedWith = text; restore(text);
        if (const int at = ratchetLane(); wild != 0 && (at < 0 || !PnordeRatchet::unpack(lanes[static_cast<size_t>(at)].lane.setting).open)) { wild = 0; update(); }      // you locked it since then, or removed it
        history = { memory(andLanes) }; undone.clear();
    }
    // The window is closing by any route (X, click outside, another window).
    void settle()
    {
        stopTimer();
        if (bassHearing && machine != nullptr) machine->stop();
        bassHearing = false;
        if (cancelled) return;
        if (dirty && live.getToggleState()) write();
        dirty = false; remember();
    }
    void setFavourites(const juce::String& text)
    {
        favourites = juce::StringArray::fromTokens(text, "\x1e", "");
        favourites.removeEmptyStrings();
        fillStyles();
        styleBox.setSelectedId(options.style + 1, juce::dontSendNotification);
    }
    const PnordeRhythm::Result& shown() const noexcept { return result; }

    // ---- layout ---------------------------------------------------------------------
    // STYLES (0), EUCLIDEAN (1) or BASS (2). What you made in one of the first two is the start of the other.
    void setTab(int wanted)
    {
        if (wanted == tab) return;
        PnordePageTurn::turn(*this, { 4, 96, getWidth() - 8, getHeight() - 96 - 52 }, wanted > tab ? 1 : -1, [this, wanted] { changeTab(wanted); });      // v0.24.0
    }
    void changeTab(int wanted)
    {
        if (touched && tab != bassTab) basis = output;
        touched = false;
        if (tab == bassTab) stopBass();
        tab = juce::jlimit(0, int(bassTab), wanted);
        if (tab == bassTab) openBass();
        showTab(); showRing(); update();
        history = { memory(andLanes) }; undone.clear();
        remember();
    }
    // Shows the controls of this tab and hides all others.
    void showTab()
    {
        for (juce::Component* c : std::initializer_list<juce::Component*> { &styleBox, &length, &previous, &next, &reset, &save }) c->setVisible(tab == 0);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &more, &hits, &sync, &accents, &variation, &fill, &swing, &hold }) c->setVisible(tab == 0 && !shapesOpen());
        for (juce::Component* c : std::initializer_list<juce::Component*> { &fitToggle, &fitBox, &messUp }) c->setVisible(tab == 0);
        showShapeControls();
        setAdvanced(advanced);
        for (auto* c : ringControls()) c->setVisible(tab == 1);
        for (auto* c : bassControls()) c->setVisible(tab == bassTab);
        basslineTab.setVisible(tab == bassTab || bassInUse());
        showLineControls();
        if (tab == bassTab) refreshBass();                       // some of them only when they are needed
        for (auto* b : { &stylesTab, &ringsTab, &basslineTab })
        {
            const bool here = b == (tab == 0 ? &stylesTab : tab == 1 ? &ringsTab : &basslineTab);
            b->setColour(juce::TextButton::buttonColourId, here ? palette.teal : palette.middle);
            b->setColour(juce::TextButton::textColourOffId, here ? palette.teal.contrasting(1.0f) : palette.ink);
        }
    }
    void setAdvanced(bool on)
    {
        advanced = on;
        more.setButtonText(on ? "SIMPLE" : "ADVANCED");
        on = on && tab == 0 && !shapesOpen();
        for (juce::Component* c : std::initializer_list<juce::Component*> { &method, &clave, &meter, &speed, &clocks, &amount, &ghosts, &repeats,
                                  &human, &alive, &rotate, &melody, &range, &motion })
            c->setVisible(on);
        resized();
        repaint();
    }
    void resized() override
    {
        more.setBounds(746, 19, 116, 30);
        stylesTab.setBounds(150, 21, 92, 27); ringsTab.setBounds(246, 21, 112, 27);
        { const int x = basslineTab.isVisible() ? 442 : 372; fitToggle.setBounds(x, 21, 118, 27); fitBox.setBounds(x + 122, 21, 734 - x - 122, 27); }
        messUp.setBounds(690, 54, 214, 25);
        placeRingControls();
        placeBassControls();
        placeLineControls();
        placeShapeControls();
        closeX.setBounds(getWidth() - 48, 19, 32, 30);
        styleBox.setBounds(82, 86, 196, 28);
        previous.setBounds(282, 86, 24, 28); next.setBounds(309, 86, 24, 28);
        reset.setBounds(337, 86, 58, 28); save.setBounds(398, 86, 52, 28);
        length.setBounds(524, 86, 140, 28);
        picture = advanced ? juce::Rectangle<int>(28, 124, 636, 138) : juce::Rectangle<int>(28, 124, 636, 330);
        juce::Slider* first[] { &hits, &sync, &accents, &variation, &fill, &swing };
        for (int i = 0; i < 6; ++i)
            first[i]->setBounds(i % 2 == 0 ? 126 : 442, (advanced ? 284 : 484) + (i / 2) * (advanced ? 28 : 34), i % 2 == 0 ? 210 : 222, 26);
        juce::Component* rest[] { &method, &clave, &meter, &speed, &clocks, &amount, &ghosts, &repeats, &human, &alive, &noteLength, &rotate, &melody, &range, &motion };      // where the hidden noteLength would be, `hold` stands
        for (int i = 0; i < 15; ++i)
            rest[i]->setBounds(i % 2 == 0 ? 126 : 442, 380 + (i / 2) * 28, i % 2 == 0 ? 210 : 222, 25);
        if (advanced) hold.setBounds(noteLength.getBounds()); else hold.setBounds(126, 586, 538, 26);
        reroll.setBounds(28, 620, 122, 30); varyIt.setBounds(156, 620, 84, 30); back.setBounds(246, 620, 60, 30); forward.setBounds(309, 620, 60, 30);
        live.setBounds(374, 623, 62, 24);
        cancel.setBounds(438, 620, 100, 30); done.setBounds(544, 620, 120, 30);
    }
    void paint(juce::Graphics& g) override
    {
        const auto frame = getLocalBounds().toFloat().reduced(2.0f);
        g.setColour(palette.paper.withAlpha(0.97f));
        g.fillRoundedRectangle(frame, 14.0f);
        g.setColour(palette.teal);
        g.drawRoundedRectangle(frame, 14.0f, 2.0f);
        g.setColour(palette.amber); g.fillRoundedRectangle(19, 19, 5, 33, 2);
        g.setColour(palette.ink); g.setFont(font(21, true));
        PnordeText::draw(g, "RHYTHM", 35, 18, 112, 32, juce::Justification::centredLeft);
        g.setFont(font(12));
        if (tab == 1) { paintRings(g); return; }
        if (tab == bassTab) { paintBass(g); return; }
        PnordeText::draw(g, shapesOpen() ? "Pick how this lane moves. The other lanes keep following the style." : "Pick a style, move the sliders, REROLL. Drag a note to move it, click a step to keep it on or off.", 35, 51, 640, 23, juce::Justification::centredLeft);
        label(g, "STYLE", 28, 86, palette.teal);
        label(g, "LENGTH", 462, 86, palette.amber);
        if (shapesOpen()) { paintShapes(g); paintCircle(g); paintMeter(g); paintLanes(g); return; }
        const char* titles[] { "HITS", "SYNCOPATION", "ACCENTS", "VARIATION", "FILL", "SWING" };
        const juce::Colour colours[] { palette.coral, palette.teal, palette.amber, palette.lavender, palette.coral, palette.teal };
        for (int i = 0; i < 6; ++i) label(g, titles[i], i % 2 == 0 ? 28 : 346, (advanced ? 283 : 483) + (i / 2) * (advanced ? 28 : 34), colours[i]);
        if (!advanced) label(g, "NOTE LENGTH", 28, 585, palette.amber);
        if (advanced)
        {
            const char* rest[] { "METHOD", "CLAVE / BELL", "METER", "SPEED", "LANE CLOCKS", "AMOUNT", "GHOSTS", "ROLLS", "HUMAN", "CHANCE", "NOTE LENGTH", "START", "MELODY", "RANGE", "MOTION" };
            for (int i = 0; i < 15; ++i) label(g, rest[i], i % 2 == 0 ? 28 : 346, 379 + (i / 2) * 28, palette.ink.withAlpha(0.86f));
        }
        g.setColour(palette.ink.withAlpha(0.82f)); g.setFont(font(11));
        const int line = advanced ? 264 : 456;
        PnordeText::fitted(g, summary, 28, line, 428, 17, juce::Justification::centredLeft, 1);
        const std::pair<const char*, juce::Colour> legend[] { { "LOUD", palette.coral }, { "NORMAL", palette.teal }, { "GHOST", palette.lavender } };
        int x = 480;
        for (const auto& [text, colour] : legend)
        {
            g.setColour(colour); g.fillRect(x, line + 5, 8, 8);
            g.setColour(palette.ink.withAlpha(0.8f)); g.setFont(font(10.0f, true));
            PnordeText::draw(g, text, x + 12, line, 52, 17, juce::Justification::centredLeft);
            x += text[0] == 'N' ? 68 : 56;
        }
        paintPattern(g);
        paintCircle(g);
        paintMeter(g);
        paintLanes(g);
    }

    // ---- mouse ----------------------------------------------------------------------
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (tab == 1) { ringDown(e); return; }
        if (tab == bassTab) { bassDown(e); return; }
        if (const int i = waveAt(e.getPosition()); i >= 0) { openShape(shapeLane == i ? -1 : i); return; }
        if (shapesOpen() && e.x < 680) { shapeDown(e.getPosition()); return; }
        if (const int at = stepAt(e.position); at >= 0 && !options.keepGates)
        {
            if (e.mods.isPopupMenu()) { options.pins = {}; moves.clear(); changed(); return; }
            grabbed = carried = at; grabbedNote = result.steps[static_cast<size_t>(at)].on; movesBefore = moves;          // a click or a drag? mouseUp knows
            return;
        }
        if (allButton().contains(e.getPosition()) || noneButton().contains(e.getPosition()))
        {
            const bool on = allButton().contains(e.getPosition());
            for (auto& l : lanes) l.ticked = on;
            changed();
            return;
        }
        for (int i = 0; i < static_cast<int>(lanes.size()); ++i)
            if (chip(i).contains(e.getPosition()))
            {
                auto& l = lanes[static_cast<size_t>(i)]; l.ticked = !l.ticked;
                const bool rolls = l.ticked && l.lane.role == PnordeRhythm::roleRepeat;      // `l` may move: a lane can be added
                changed();
                if (rolls) { wildAsked = false; askForWild(); }                              // v0.24.1
                return;
            }
    }
    void mouseDrag(const juce::MouseEvent& e) override { if (tab == 1) ringDrag(e); else if (tab == bassTab) bassMove(e); else if (grabbed >= 0) carryNote(stepAt(e.position)); }
    void mouseUp(const juce::MouseEvent&) override
    {
        grab = noGrab; bassSaid = -1;
        const int at = grabbed; const bool clicked = !carriedAway;
        grabbed = carried = -1; carriedAway = false;
        if (at < 0) return;
        if (clicked)
        {   // keep this step on or off
            auto& pin = options.pins[static_cast<size_t>(sourceStep(at))];
            pin = static_cast<signed char>(pin != 0 ? 0 : result.steps[static_cast<size_t>(at)].on ? 2 : 1);
            changed();
        }
        repaint(picture.expanded(2));
    }
    // v0.23.1: a note follows the mouse from step to step, so it is always on the grid. On another note the two
    // change places. What it passes on the way stays where it was.
    void carryNote(int to)
    {
        if (to < 0 || to == carried) return;
        carriedAway = true;
        if (!grabbedNote) return;                             // an empty step has nothing to carry
        carried = to; hoverStep = to;
        moves = movesBefore;
        if (movesBar != result.barSteps) { moves.clear(); movesBar = result.barSteps; }      // they were made on another grid
        if (to != grabbed)
        {
            if (!moves.empty() && moves.back() == std::pair<int, int>(to, grabbed)) moves.pop_back();      // straight back again
            else if (static_cast<int>(moves.size()) < PnordeRhythm::mostMoves) moves.push_back({ grabbed, to });
        }
        changed();
    }
    int sourceStep(int step) const { return movesBar == result.barSteps ? PnordeRhythm::sourceOf(moves, result.length, step) : step; }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (tab == 1 && ringCircle.contains(e.getPosition()) && std::abs(wheel.deltaY) > 0.001f) ringHits.setValue(ringHits.getValue() + (wheel.deltaY > 0.0f ? 1.0 : -1.0));
        else if (tab != bassTab || !bassWheel(e.position, wheel.deltaY)) juce::Component::mouseWheelMove(e, wheel);
    }
    // v0.24.0: where the thing under the mouse is, for the brackets that follow it.
    juce::Rectangle<float> spotUnder(juce::Point<float> p) const override
    {
        const auto at = p.toInt();
        if (grabbed >= 0 || askBox.open()) return {};
        if (tab == bassTab)
        {
            if (const int card = bassCardAt(at); card >= 0) return bassCard(card).toFloat();
            if (const int note = bassNoteAt(p); note >= 0) return bassNoteBox(bassHeard[static_cast<size_t>(note)]);
            return {};
        }
        if (tab == 1) { const int row = ringRowAt(at); return row < 0 ? juce::Rectangle<float>() : boxAround(p, getLocalBounds().toFloat(), [&](juce::Point<float> q) { return ringRowAt(q.toInt()) == row; }); }
        for (int i = 0; i < static_cast<int>(lanes.size()); ++i) if (chip(i).contains(at)) return chip(i).toFloat();
        for (const auto& r : { allButton(), noneButton() }) if (r.contains(at)) return r.toFloat();
        if (shapesOpen()) { const int tile = shapeTileAt(at); return tile < 0 ? juce::Rectangle<float>() : shapeTile(tile).toFloat(); }
        if (const int step = stepAt(p); step >= 0) return boxAround(p, getLocalBounds().toFloat(), [&](juce::Point<float> q) { return stepAt(q) == step; });
        return {};
    }
    void mouseMove(const juce::MouseEvent& e) override
    {
        if (tab == bassTab) { bassHover(e); return; }
        if (tab == 1)
        {
            const bool overRing = ringCircle.contains(e.getPosition());
            setMouseCursor(overRing ? juce::MouseCursor::DraggingHandCursor : ringRowAt(e.getPosition()) >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            return;
        }
        int over = -1;
        for (int i = 0; i < static_cast<int>(lanes.size()); ++i) if (chip(i).contains(e.getPosition())) over = i;
        if (const int tile = shapesOpen() ? shapeTileAt(e.getPosition()) : -1; tile != hoverShape) { hoverShape = tile; repaint(28, 156, 636, 204); }
        const int stepNow = shapesOpen() ? -1 : stepAt(e.position);
        setMouseCursor(over >= 0 || stepNow >= 0 || hoverShape >= 0 || allButton().contains(e.getPosition()) || noneButton().contains(e.getPosition())
                       ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        if (over != hoverLane || stepNow != hoverStep) { hoverLane = over; hoverStep = stepNow; repaint(picture.expanded(2)); repaint(686, 350, 224, 264); }
    }
    void mouseExit(const juce::MouseEvent&) override { hoverLane = hoverStep = hoverShape = bassHoverCard = -1; repaint(); }
    juce::String getTooltip() override
    {
        const auto at = getMouseXYRelative();
        if (tab == bassTab) return bassTip(at);
        if (tab == 1)
        {
            if (ringCircle.contains(at)) return "Drag the ring to turn it. Mouse wheel: more or fewer hits.";
            if (ringRowAt(at) >= 0) return at.x < 56 ? "On = this lane follows its ring. Off = the lane is left alone." : "Click to shape this lane's ring.";
            return {};
        }
        if (waveAt(at) >= 0) return "How this lane moves: like the style (the usual), or like a wave, stairs, a drum beat ... Click to choose.";
        if (shapesOpen() && at.x < 680) return shapeTip(at);
        if (stepAt(at.toFloat()) >= 0) return "Drag a note to another step: its pitch, loudness and length go along. Click = keep this step on or off, whatever you REROLL. Click again = free it. Right-click = free every step and put moved notes back.";
        if (circle.contains(at)) return "The bar as a circle: every corner of the shape is a hit. Even shapes sound steady, lopsided ones groove.";
        if (at.x >= 690 && at.y >= 296 && at.y < 346) return "Measured syncopation. People most often want to move to rhythms in the marked middle zone.";
        for (int i = 0; i < static_cast<int>(lanes.size()); ++i)
            if (chip(i).contains(at)) return i == 0 ? "On = a new SEQ pattern. Off = keep YOUR pattern and shape the other lanes around it."
                                                    : "On = write this lane so it fits the rhythm. Off = leave it alone.";
        return {};
    }

private:
    struct NamedBox { const char* key; juce::ComboBox* box; };
    struct NamedSlider { const char* key; juce::Slider* slider; };
    std::vector<NamedBox> boxes() const
    {
        auto& me = const_cast<PnordeRhythmPanel&>(*this);
        return { { "length", &me.length }, { "method", &me.method }, { "clave", &me.clave }, { "meter", &me.meter }, { "speed", &me.speed },
                 { "clocks", &me.clocks }, { "melody", &me.melody }, { "motion", &me.motion } };
    }
    std::vector<NamedSlider> sliders() const
    {
        auto& me = const_cast<PnordeRhythmPanel&>(*this);
        return { { "hits", &me.hits }, { "sync", &me.sync }, { "accents", &me.accents }, { "variation", &me.variation }, { "fill", &me.fill },
                 { "swing", &me.swing }, { "ghosts", &me.ghosts }, { "repeats", &me.repeats }, { "human", &me.human }, { "alive", &me.alive },
                 { "noteLength", &me.noteLength }, { "rotate", &me.rotate }, { "range", &me.range }, { "amount", &me.amount } };
    }
    static int value(const juce::Slider& s) { return juce::roundToInt(s.getValue()); }
    void label(juce::Graphics& g, const juce::String& text, int x, int y, juce::Colour colour)
    {
        g.setColour(colour); g.setFont(font(12, true));
        PnordeText::draw(g, text, x, y, 98, 28, juce::Justification::centredLeft);
    }
    // One slider: its range, its look and its tip.
    void setup(juce::Slider& slider, int low, int high, int start, juce::Colour accent, const char* tip)
    {
        slider.setRange(low, high, 1);
        slider.setValue(start, juce::dontSendNotification);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 22);
        slider.setTooltip(tip);
        slider.setColour(juce::Slider::trackColourId, accent);
        slider.setColour(juce::Slider::thumbColourId, accent.brighter(0.3f));
        slider.setColour(juce::Slider::backgroundColourId, palette.middle);
        slider.setColour(juce::Slider::textBoxBackgroundColourId, palette.paper);
        slider.setColour(juce::Slider::textBoxTextColourId, palette.ink);
        slider.setColour(juce::Slider::textBoxOutlineColourId, accent);
        slider.onValueChange = [this] { changed(); };
        addAndMakeVisible(slider);
    }
    // The menu with all styles, and MY RHYTHMS at the end.
    void fillStyles()
    {
        styleBox.clear(juce::dontSendNotification);
        for (int i = 0; i < PnordeRhythm::styleCount(); ++i)
        {
            const auto& s = PnordeRhythm::style(i);
            if (s.heading != nullptr) styleBox.addSectionHeading(s.heading);
            styleBox.addItem(s.name, i + 1);
        }
        if (favourites.isEmpty()) return;
        styleBox.addSectionHeading("MY RHYTHMS");
        for (int i = 0; i < favourites.size(); ++i) styleBox.addItem(favourites[i].upToFirstOccurrenceOf("\n", false, false), 1000 + i);
        styleBox.addSeparator();
        styleBox.addItem("Forget the last one I saved", 999);
    }
    // The style's own numbers for the sliders a style decides.
    void styleValues()
    {
        const auto& s = PnordeRhythm::style(options.style);
        hits.setValue(PnordeRhythm::naturalHits(options.style), juce::dontSendNotification);
        sync.setValue(PnordeRhythm::naturalSyncopation(options.style), juce::dontSendNotification);
        swing.setValue(s.swing, juce::dontSendNotification);
        ghosts.setValue(s.ghosts, juce::dontSendNotification);
        repeats.setValue(s.repeats, juce::dontSendNotification);
        noteLength.setValue(s.length, juce::dontSendNotification);
        rotate.setValue(0, juce::dontSendNotification);
        method.setSelectedId(1, juce::dontSendNotification);
        clave.setSelectedId(1, juce::dontSendNotification);
        options.seed = 0; options.twist = 0; options.pins = {}; moves.clear();
        mess = 0;
        if (!hardcore()) wild = 0;                                   // v0.24.1
    }
    void chooseStyle(int id, bool ask = true)
    {
        wildAsked = false;                                           // v0.24.1
        if (id == 999)
        {
            favourites.remove(favourites.size() - 1);
            if (onFavourites) onFavourites(favourites.joinIntoString("\x1e"));
            fillStyles();
            styleBox.setSelectedId(options.style + 1, juce::dontSendNotification);
            return;
        }
        if (id >= 1000)
        {
            const auto text = favourites[id - 1000].fromFirstOccurrenceOf("\n", false, false);
            restore(text);
            changed();
            if (ask) askForWild();
            return;
        }
        options.style = juce::jlimit(0, PnordeRhythm::styleCount() - 1, id - 1);
        styleBox.setSelectedId(options.style + 1, juce::dontSendNotification);
        styleValues();
        if (fitOn && options.style != styleOf(fitGenre)) fitOn = false;      // v0.23.0: a style you picked yourself
        showFit();
        changed();
        if (ask) askForWild();
    }
    void step(int by) { const int n = PnordeRhythm::styleCount(); chooseStyle((options.style + by + n) % n + 1); }
    // SAVE: a name for your rhythm.
    void askName()
    {
        nameBox = std::make_unique<juce::TextEditor>();
        nameBox->setFont(font(13, true));
        nameBox->setText(juce::String(PnordeRhythm::style(options.style).name) + " " + juce::String(favourites.size() + 1), false);
        nameBox->setInputRestrictions(28);
        nameBox->setColour(juce::TextEditor::backgroundColourId, palette.cream);
        nameBox->setColour(juce::TextEditor::textColourId, palette.ink);
        nameBox->setColour(juce::TextEditor::focusedOutlineColourId, palette.amber);
        nameBox->setTooltip("Name this rhythm, then press Return. Escape cancels.");
        addAndMakeVisible(*nameBox);
        nameBox->setBounds(styleBox.getBounds());
        nameBox->selectAll();
        nameBox->grabKeyboardFocus();
        juce::Component::SafePointer<PnordeRhythmPanel> safe(this);
        const auto drop = [safe] { juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->nameBox.reset(); }); };
        nameBox->onReturnKey = [this, drop]
        {
            const auto name = nameBox->getText().trim().removeCharacters("\r\n\x1e");
            if (name.isNotEmpty() && favourites.size() < 64)
            {
                favourites.add(name + "\n" + memory(rhythmOnly));
                if (onFavourites) onFavourites(favourites.joinIntoString("\x1e"));
                fillStyles();
                styleBox.setSelectedId(options.style + 1, juce::dontSendNotification);
            }
            drop();
        };
        nameBox->onEscapeKey = drop;
        nameBox->onFocusLost = drop;
    }

    // ---- computing ------------------------------------------------------------------
    void update()
    {
        options.method = method.getSelectedId() - 1;
        options.timelineIndex = clave.getSelectedId() - 2;
        options.meter = meter.getSelectedId() <= 1 ? hostsMeter : meter.getSelectedId() - 2;
        options.hits = value(hits); options.syncopation = value(sync); options.accents = value(accents); options.variation = value(variation);
        options.fill = value(fill); options.ghosts = value(ghosts); options.repeats = value(repeats); options.human = value(human);
        options.alive = value(alive); options.noteLength = value(noteLength); options.hold = value(hold); options.rotate = value(rotate); options.pitchRange = value(range);
        options.pitchShape = melody.getSelectedId() - 1; options.motion = motion.getSelectedId() - 1;
        options.contrast = fitOn ? PnordeGenreFit::contrast(fitGenre) : 0;      // v0.23.0
        PnordeRhythm::Plan plan;
        plan.options = options; plan.speed = speed.getSelectedId(); plan.bars = juce::jmax(0, length.getSelectedId() - 100);
        plan.clocks = clocks.getSelectedId(); plan.swing = value(swing); plan.amount = value(amount);
        auto from = basis;
        if (tab == bassTab) { repaint(); return; }               // the lanes rest while you work on the bass
        if (tab == 1)
        {   // every ring works on its own lane
            for (size_t i = 0; i < from.size(); ++i) from[i] = PnordeEuclidLanes::apply(rings[i], from[i], options.scale);
            output = std::move(from);
            repaint();
            return;
        }
        for (size_t i = 0; i < from.size(); ++i) { from[i].selected = lanes[i].ticked; from[i].move = lanes[i].lane.move; }
        showShapeControls();
        auto arranged = PnordeRhythm::arrange(plan, from);
        options = arranged.options; result = arranged.rhythm; output = std::move(arranged.lanes);
        writeLine();
        if (mess != 0) PnordeMess::wreck(output, result, options, mess);        // v0.23.0
        if (wild != 0) goWild();                                                // v0.24.1
        if (movesBar == result.barSteps) PnordeRhythm::moveNotes(result, output, moves);      // v0.23.1
        lightMess();
        // Rolls only sound through a ticked RATCHET lane: never draw what won't play.
        bool rolls = false;
        for (const auto& l : lanes) rolls = rolls || (l.ticked && l.lane.role == PnordeRhythm::roleRepeat);
        if (!rolls) for (auto& hit : result.steps) hit.repeat = 0;
        summary = juce::String(result.hits) + " hits in " + juce::String(result.length) + " steps  /  "
                + (result.bars == 1 ? juce::String("1 bar") : juce::String(result.bars) + " bars") + " of " + PnordeMeter::get(options.meter).name
                + (wild != 0 && rolls ? juce::String(mess != 0 ? "  /  FCKED UP + WILD RATCHET. RESET tidies up" : "  /  WILD RATCHET. RESET tidies up")
                   : mess != 0 ? juce::String(rolls ? "  /  FCKED UP. RESET tidies up" : "  /  FCKED UP. Add and tick a RATCHET lane for the rolls")
                   : options.keepGates ? "  /  your own SEQ, other lanes shaped around it"
                   : !rolls && value(repeats) > 0 && PnordeRhythm::style(options.style).rolls != nullptr ? "  /  its ROLLS need a ticked RATCHET lane (+ ADD LANE)"
                   : options.seed == 0 && options.twist == 0 ? "  /  the textbook pattern - press REROLL for your own"
                   : !rolls && advanced && value(repeats) > 0 ? "  /  ROLLS need a ticked RATCHET lane (+ ADD LANE)"
                   : options.twist > 0 ? "  /  varied " + juce::String(options.twist) + (options.twist == 1 ? " time" : " times") : juce::String());
        repaint();
    }
    void changed() { update(); dirty = touched = lanesPending = lanesTouched = true; quiet = 0; }
    // What the ticked lanes hold now, as text: two rhythms are the same when these are.
    std::string heard() const
    {
        std::string s;
        for (size_t i = 0; i < output.size(); ++i)
        {
            if (tab == 1 ? i >= rings.size() || !rings[i].on : i >= lanes.size() || !lanes[i].ticked) continue;
            const auto& l = output[i];
            s += '|';
            for (int k = 0; k < l.length; ++k)
            {
                const auto at = static_cast<size_t>(k);
                s += std::to_string(l.gates[at] ? 1 : 0) + "," + std::to_string(l.values[at]) + "," + std::to_string(l.second[at]) + "," + std::to_string(l.chance[at]) + ";";
            }
        }
        return s;
    }
    // VARY (v0.17.0): every press gives a rhythm you have not heard since you started to vary this one. A
    // small change can undo the one before it: until v0.16.0 that happened about once in twelve presses.
    //   STYLES     a rhythm is its seed and the number of small changes (`twist`). Numbers that lead back are
    //              skipped, so what a saved number means stays the same.
    //   EUCLIDEAN  rolls a little again until it is new. When everything near was heard (few rings, short
    //              ones), it walks on, further and further away (v0.19.0; before, it could repeat one in rare cases).
    void vary()
    {
        const auto now = heard();
        if (been.empty() || been.back() != now) been = { now };       // something else changed: a new walk begins
        const auto isNew = [this] { return std::find(been.begin(), been.end(), heard()) == been.end(); };
        if (tab == 1)
        {
            const auto start = rings;
            for (int again = 0; again < 240; ++again) { if (again == 8 || again == 16) rings = start; rollRings(true); if (isNew()) break; }
        }
        else
        {
            const int start = options.twist;
            int found = -1;
            for (int t = start + 1; t <= mostTwist && found < 0; ++t) { options.twist = t; update(); if (isNew()) found = t; }
            for (int t = 0; t <= mostTwist && found < 0; ++t) { options.twist = t; update(); if (heard() != now) found = t; }     // all heard: at least another one
            options.twist = found >= 0 ? found : juce::jmin(mostTwist, start + 1);
        }
        changed();
        been.push_back(heard());
        if (been.size() > 200) been.erase(been.begin());
    }
    // Writes what waits. In the BASS tab the lanes are left alone, unless STYLES or EUCLIDEAN still has something for them.
    void write()
    {
        if ((tab != bassTab || lanesPending) && onWrite) onWrite(tab == bassTab ? basis : output);
        if (bassPending && onBass) onBass(bass);
        lanesPending = bassPending = dirty = false;
    }
    void remember() { if (onMemory) onMemory(memory()); }
    void finish() { settle(); if (onClose) onClose(); }
    // UNDO and REDO (v0.25.2; before, there was only BACK). `history` holds the steps, the newest is what is on screen
    // now, unless a change is still settling. `undone` holds what UNDO took away, until you change something else.
    void goBack()
    {
        const auto now = memory(andLanes);
        if (history.isEmpty()) return;
        if (history[history.size() - 1] != now) undone.clear();         // a new change, not settled yet: this is what goes
        while (history.size() > 1 && history[history.size() - 1] == now) history.remove(history.size() - 1);
        if (history[history.size() - 1] == now) return;                 // the beginning
        undone.add(now);
        show(history[history.size() - 1]);
    }
    void goForward()
    {
        if (undone.isEmpty()) return;
        if (const auto now = memory(andLanes); history.isEmpty() || history[history.size() - 1] != now) { undone.clear(); return; }
        const auto next_ = undone[undone.size() - 1];
        undone.remove(undone.size() - 1); history.add(next_);
        show(next_);
    }
    bool keyPressed(const juce::KeyPress& k) override
    {
        if (!k.getModifiers().isCommandDown()) return false;
        const int c = juce::CharacterFunctions::toUpperCase(static_cast<juce::juce_wchar>(k.getKeyCode()));
        if (c == 'Z') { if (k.getModifiers().isShiftDown()) goForward(); else goBack(); return true; }
        if (c == 'Y') { goForward(); return true; }
        return false;
    }
    void show(const juce::String& step)
    {
        restore(step);
        dirty = true; quiet = 100;            // written, but not a new step
        if (tab != bassTab) lanesPending = lanesTouched = true;
    }
    void timerCallback() override
    {
        if (dirty && live.getToggleState()) write();
        if (quiet < 12 && ++quiet == 12)
        {   // settled for 0.4 s: one step of UNDO, however long the slider was dragged
            const auto now = memory(andLanes);
            if (history.isEmpty() || history[history.size() - 1] != now) { history.add(now); undone.clear(); if (history.size() > 64) history.remove(0); remember(); }
        }
        back.setEnabled(history.size() > 1 || (history.size() == 1 && quiet < 12)); forward.setEnabled(!undone.isEmpty());
        if (tab == bassTab) { tickBass(); return; }
        if (tab == 1)
        {   // each lane runs at its own speed: redraw only the ones that moved
            for (size_t i = 0; i < lanes.size(); ++i)
            {
                const int at = lanePlayhead ? lanePlayhead(lanes[i].lane.row) : -1;
                if (at == ringPlaying[i]) continue;
                ringPlaying[i] = at;
                repaint(ringRow(static_cast<int>(i)));
                if (static_cast<int>(i) == ringLane) { repaint(ringCircle); repaint(ringStrip); }
            }
            return;
        }
        if (shapesOpen())
            if (const int at = lanePlayhead ? lanePlayhead(lanes[static_cast<size_t>(shapeLane)].lane.row) : -1; at != shapePlaying) { shapePlaying = at; repaint(shapePicture()); }
        const int now = playhead ? playhead() : -1;
        if (now == playing) return;
        const auto redraw = [this](int at) { if (at >= 0 && at < result.length) repaint(stepBounds(at).getSmallestIntegerContainer().expanded(2)); };
        redraw(playing); redraw(now);
        playing = now;
        repaint(circle.expanded(4));
    }

    // ---- v0.23.0 FIT TO GENRE, and FCK MY SH*T UP -----------------------------------------------------------------
    // FIT TO GENRE: the genre picks the STYLE (with its swing, ghosts, rolls and note lengths), makes strong notes longer
    // than weak ones, and gives the bass line the idea that suits it. Choosing another STYLE yourself switches it off.
    // Song memory from before v0.23.0 has no such line, so it opens with FIT TO GENRE off and sounds as it did.
    static int styleOf(int genre)
    {
        const juce::String wanted(PnordeGenreFit::feel(genre).style);
        for (int i = 0; i < PnordeRhythm::styleCount(); ++i) if (wanted == PnordeRhythm::style(i).name) return i;
        return 0;
    }
    // FIT THE GENRE and the button for a mess.
    void makeFitControls()
    {
        addAndMakeVisible(fitToggle); addAndMakeVisible(fitBox); addAndMakeVisible(messUp);
        fitToggle.setThemeColours(palette.ink, palette.teal);
        fitToggle.setTooltip("On = the rhythm of this genre: its hits, swing, note lengths, ghost notes and rolls. Off = the STYLE you pick yourself.");
        pnordeFillGenres(fitBox);
        fitBox.setTooltip("Which genre the rhythm fits. It starts with the genre of your COMPOSITION.");
        fitBox.setColour(juce::ComboBox::backgroundColourId, palette.paper); fitBox.setColour(juce::ComboBox::textColourId, palette.ink);
        fitBox.setColour(juce::ComboBox::outlineColourId, palette.teal); fitBox.setColour(juce::ComboBox::arrowColourId, palette.ink);
        fitToggle.onClick = [this] { if (fitToggle.getToggleState()) fitTo(fitGenre); else { fitOn = false; showFit(); changed(); } };
        fitBox.onChange = [this] { fitTo(juce::jmax(0, fitBox.getSelectedId() - 1)); };
        messUp.setButtonText("FCK MY SH*T UP");
        messUp.setTooltip("Digital hardcore: machine gun rolls, stuck loops, octave leaps and wild modulation. Only the ticked lanes change. Press again for another mess. UNDO or RESET tidies up here, UNDO brings back everything after DONE.");
        messUp.onClick = [this] { wreckIt(); };
        showFit(); lightMess();
    }
    void showFit()
    {
        fitToggle.setToggleState(fitOn, juce::dontSendNotification);
        fitBox.setSelectedId(fitGenre + 1, juce::dontSendNotification);
        fitBox.setAlpha(fitOn ? 1.0f : 0.55f);
    }
    void fitTo(int genre)
    {
        fitOn = true; fitGenre = juce::jlimit(0, PnordeBand::genreCount - 1, genre);
        line.idea = PnordeBassLines::fitsFor(fitGenre)[0]; lineIdea.setSelectedId(line.idea + 1, juce::dontSendNotification);
        chooseStyle(styleOf(fitGenre) + 1);
    }
    void lightMess()
    {
        const auto colour = palette.coral;
        messUp.setColour(juce::TextButton::buttonColourId, mess != 0 ? colour : palette.coral.interpolatedWith(palette.paper, 0.45f));
        messUp.setColour(juce::TextButton::textColourOffId, PnordeStyle::readableOn(mess != 0 ? colour : palette.coral.interpolatedWith(palette.paper, 0.45f), palette.ink));
    }
    void wreckIt()
    {
        const auto dice = [] { return static_cast<std::uint32_t>(juce::Random::getSystemRandom().nextInt()) | 1u; };      // UI thread, never audio
        fitOn = false; showFit();
        options.style = PnordeRhythm::styleCount() - 1;
        for (int i = 0; i < PnordeRhythm::styleCount(); ++i) if (juce::String(PnordeRhythm::style(i).name) == "DIGITAL HARDCORE") options.style = i;
        styleBox.setSelectedId(options.style + 1, juce::dontSendNotification);
        styleValues();
        PnordeRhythm::Rng rng(options.seed = dice());
        const int most = 58 + rng.below(34), off = 30 + rng.below(50), loud = 70 + rng.below(30), change = 55 + rng.below(45), wide = 70 + rng.below(30);
        for (const auto& [slider, value_] : std::initializer_list<std::pair<juce::Slider*, int>> { { &hits, most }, { &sync, off }, { &accents, loud }, { &variation, change }, { &fill, 100 }, { &repeats, 100 }, { &range, wide } })
            slider->setValue(value_, juce::dontSendNotification);
        mess = dice();
        changed();
        askForWild();                                                // v0.24.1
    }
    // ---- v0.24.1 WILD RATCHET (PnordeWildRolls.h) -----------------------------------------------------------------
    // DIGITAL HARDCORE asks once whether the RATCHET lane may go wild: a new lane, or yours unlocked. After a yes `wild` is
    // the number of these rolls, and update() writes them for as long as the lane is ticked and the style stays. After a no
    // it asks again when you choose the style again, or tick the RATCHET lane.
    bool hardcore() const { return juce::String(PnordeRhythm::style(options.style).name) == "DIGITAL HARDCORE"; }
    int ratchetLane() const { for (size_t i = 0; i < lanes.size(); ++i) if (lanes[i].lane.role == PnordeRhythm::roleRepeat) return static_cast<int>(i); return -1; }
    // For wild rolls the song needs an open RATCHET lane. PNORDE asks once, before it touches anything.
    void askForWild()
    {
        const int at = ratchetLane();
        if (tab != 0 || wildAsked || !hardcore() || askBox.open() || (wild != 0 && at >= 0 && lanes[static_cast<size_t>(at)].ticked)) return;
        if (at < 0 && !(onAddRatchet && roomForRatchet && roomForRatchet())) return;
        wildAsked = true;
        const auto what = juce::String("Machine gun rolls, up to 128 hits in one step. They change from step to step, and switch on and off by themselves.");
        juce::String question = "ADD A WILD RATCHET LANE?", yes = "ADD IT", more_ = " UNDO takes the lane away again.";
        if (at >= 0)
        {
            const auto& now = basis[static_cast<size_t>(at)];
            const bool locked = !PnordeRatchet::unpack(now.setting).open, holds = std::any_of(now.values.begin(), now.values.begin() + juce::jlimit(1, PnordeRhythm::maxSteps, now.length), [](int v) { return v > 1; });
            question = locked ? "UNLOCK YOUR RATCHET LANE AND LET IT GO WILD?" : "LET YOUR RATCHET LANE GO WILD?"; yes = locked ? "UNLOCK IT" : "GO WILD";
            more_ = holds ? " They take the place of the rolls in it now. UNDO brings those back." : juce::String();
        }
        askBox.ask(*this, { palette.paper, palette.ink, palette.coral }, question, what + more_, { { yes, palette.coral, [this] { startWild(); } }, { "NO THANKS", palette.middle, {} } });
    }
    void startWild()
    {
        int at = ratchetLane();
        if (at < 0) { if (auto made = onAddRatchet ? onAddRatchet() : std::nullopt) at = takeLane(std::move(*made)); else return; }
        lanes[static_cast<size_t>(at)].ticked = true;
        wild = static_cast<std::uint32_t>(juce::Random::getSystemRandom().nextInt()) | 1u;      // UI thread, never audio
        changed();
    }
    // A lane that came while the window is open. It has the clock SEQ had when this tab opened, so it follows SEQ. Returns its place.
    int takeLane(LaneInfo info)
    {
        const auto& seq = basis.front();
        info.lane.begin = seq.begin; info.lane.length = seq.length; info.lane.division = seq.division; info.lane.timing = seq.timing; info.lane.swing = seq.swing; info.lane.stepBeats = seq.stepBeats;
        int at = 0; while (at < static_cast<int>(lanes.size()) && lanes[static_cast<size_t>(at)].lane.row < info.lane.row) ++at;
        originals.insert(originals.begin() + at, info.lane); basis.insert(basis.begin() + at, info.lane); output.insert(output.begin() + at, info.lane);
        rings.insert(rings.begin() + at, PnordeEuclidLanes::ringFor(info.lane)); ringPlaying.insert(ringPlaying.begin() + at, -1);
        lanes.insert(lanes.begin() + at, std::move(info));
        for (int* chosen : { &ringLane, &shapeLane }) if (*chosen >= at) ++*chosen;
        hoverLane = -1; laneAdded = true;
        return at;
    }
    void goWild()
    {
        for (auto& l : output)
            if (l.selected && l.role == PnordeRhythm::roleRepeat)
            {
                PnordeWildRolls::fill(l, result, PnordeRhythm::mix(wild, PnordeRhythm::mix(options.seed + 37u * static_cast<std::uint32_t>(options.twist), mess)));
                PnordeWildRolls::show(result, l);
            }
    }
public:
    // A song that never used RHYTHM. genre: of its COMPOSITION, -1 = none. Writes nothing.
    void startWithGenre(int genre)
    {
        fitOn = true;
        if (genre >= 0)
        {
            fitGenre = juce::jlimit(0, PnordeBand::genreCount - 1, genre); options.style = styleOf(fitGenre);
            line.idea = PnordeBassLines::fitsFor(fitGenre)[0]; lineIdea.setSelectedId(line.idea + 1, juce::dontSendNotification);
        }
        styleBox.setSelectedId(options.style + 1, juce::dontSendNotification);
        styleValues();
        for (auto& l : lanes) if (l.lane.ratchet && std::all_of(l.lane.values.begin(), l.lane.values.end(), [](int v) { return v < 2; })) l.ticked = true;
        showFit(); update();
        history = { memory(andLanes) }; undone.clear();
    }
private:

#include "PnordeRhythmRings.inl"
#include "PnordeRhythmNotes.inl"
#include "PnordeRhythmShapes.inl"
#include "PnordeBassPanel.inl"

    // ---- pictures ---------------------------------------------------------------------
    int barsPerRow() const noexcept { return juce::jmax(1, (result.bars + 7) / 8); }
    int rowCount() const noexcept { return juce::jmax(1, (result.bars + barsPerRow() - 1) / barsPerRow()); }
    juce::Rectangle<float> grid() const noexcept { return picture.toFloat().withTrimmedLeft(26.0f).withTrimmedTop(17.0f); }
    juce::Rectangle<float> stepBounds(int step) const noexcept
    {
        const auto area = grid();
        const int columns = result.barSteps * barsPerRow(), row = step / columns, column = step % columns;
        const float w = area.getWidth() / static_cast<float>(columns), h = juce::jmin(150.0f, area.getHeight() / static_cast<float>(rowCount()));
        return { area.getX() + w * static_cast<float>(column), area.getY() + h * static_cast<float>(row), w, h - 3.0f };
    }
    int stepAt(juce::Point<float> at) const noexcept
    {
        if (!grid().contains(at)) return -1;
        for (int i = 0; i < result.length; ++i) if (stepBounds(i).contains(at)) return i;
        return -1;
    }
    // A, A', B: how each bar relates to the first one.
    juce::String barName(int bar) const
    {
        int different = 0, first = 0;
        for (int i = 0; i < result.barSteps; ++i)
        {
            const int at = bar * result.barSteps + i;
            const bool a = result.steps[static_cast<size_t>(i)].on;
            first += a ? 1 : 0;
            if (at < result.length) different += a != result.steps[static_cast<size_t>(at)].on ? 1 : 0;
        }
        return different == 0 ? "A" : different <= juce::jmax(2, first / 3) ? "A'" : "B";
    }
    // The rhythm as it will be written.
    void paintPattern(juce::Graphics& g)
    {
        using namespace PnordeRhythm;
        g.setColour(palette.cream.withAlpha(0.55f)); g.fillRoundedRectangle(picture.toFloat(), 5.0f);
        g.setColour(palette.teal.withAlpha(0.45f)); g.drawRoundedRectangle(picture.toFloat(), 5.0f, 1.0f);
        const auto& m = PnordeMeter::get(options.meter);
        const int columns = result.barSteps * barsPerRow();
        g.setFont(font(10.0f, true));
        for (int i = 0; i < columns && i < result.length; ++i)
        {   // beat numbers
            const double beat = (i % result.barSteps) * result.stepBeats / m.unitBeats;
            if (std::abs(beat - std::round(beat)) > 0.01 || stepBounds(i).getWidth() * static_cast<float>(m.unitBeats / result.stepBeats) < 12.0f) continue;
            g.setColour(palette.ink.withAlpha(beat < 0.01 ? 0.95f : 0.6f));
            PnordeText::draw(g, juce::String(juce::roundToInt(beat) + 1), juce::Rectangle<float>(stepBounds(i).getX() + 2.0f, static_cast<float>(picture.getY()) + 2.0f, 24.0f, 14.0f).toNearestInt(), juce::Justification::centredLeft);
        }
        for (int row = 0; row < rowCount(); ++row)
        {
            const int bar = row * barsPerRow();
            const auto box = stepBounds(bar * result.barSteps);
            g.setColour(palette.amber); g.setFont(font(13.0f, true));
            PnordeText::draw(g, barName(bar), juce::Rectangle<float>(static_cast<float>(picture.getX()) + 3.0f, box.getY(), 22.0f, box.getHeight()).toNearestInt(), juce::Justification::centred);
        }
        for (int i = 0; i < result.length; ++i)
        {
            const auto box = stepBounds(i);
            if (!g.getClipBounds().toFloat().intersects(box.expanded(2.0f))) continue;
            const auto cell = box.reduced(juce::jmin(1.5f, box.getWidth() * 0.08f), 0.0f);
            const auto& hit = result.steps[static_cast<size_t>(i)];
            const float metric = result.metric[static_cast<size_t>(i)];
            g.setColour(palette.middle.withAlpha(0.14f + 0.42f * metric)); g.fillRect(cell);
            g.setColour(palette.ink.withAlpha(0.02f + 0.07f * metric)); g.fillRect(cell);
            if (metric >= 0.6f) { g.setColour(palette.ink.withAlpha(metric >= 0.95f ? 0.55f : 0.25f)); g.fillRect(cell.getX(), cell.getY(), metric >= 0.95f ? 2.0f : 1.0f, cell.getHeight()); }
            if (hit.on)
            {
                const auto colour = hit.ghost ? palette.lavender : hit.accent ? palette.coral : palette.teal;
                const float height = juce::jmax(4.0f, (cell.getHeight() - 2.0f) * hit.level), wide = juce::jmax(3.0f, (cell.getWidth() - 2.0f) * hit.sounds);
                const auto bar = juce::Rectangle<float>(cell.getX() + 1.0f, cell.getBottom() - height, wide, height);
                const float strength = hit.chance < 100 ? 0.35f + 0.5f * static_cast<float>(hit.chance) / 100.0f : 0.95f;
                const int slices = hit.repeat > 1 ? hit.repeat : 1;
                for (int k = 0; k < slices; ++k)
                {
                    const float w = bar.getWidth() / static_cast<float>(slices);
                    const auto slice = juce::Rectangle<float>(bar.getX() + w * static_cast<float>(k), bar.getY(), slices > 1 ? w * 0.72f : w, bar.getHeight());
                    g.setColour(colour.withAlpha(strength * 0.55f)); g.fillRect(slice);
                    g.setColour(colour.withAlpha(strength)); g.fillRect(slice.withHeight(juce::jmin(3.0f, slice.getHeight())));
                }
                if (const auto name = nameAt(i); name.isNotEmpty() && cell.getWidth() >= 9.0f)
                {   // v0.21.0: which note it plays
                    const auto box_ = juce::Rectangle<float>(cell.getX() + 2.0f, cell.getBottom() - (hit.chance < 100 && cell.getWidth() >= 26.0f ? 28.0f : 17.0f), juce::jmax(16.0f, cell.getWidth() + 2.0f), 15.0f);
                    g.setFont(font(juce::jlimit(9.0f, 13.0f, cell.getWidth() * 0.62f), true));
                    g.setColour(palette.paper.withAlpha(0.75f)); PnordeText::draw(g, name, box_.translated(0.8f, 0.8f), juce::Justification::centredLeft, false);
                    g.setColour(palette.ink); PnordeText::draw(g, name, box_, juce::Justification::centredLeft, false);
                }
                if (hit.chance < 100 && cell.getWidth() >= 26.0f)
                {
                    g.setFont(font(9.0f, true)); g.setColour(palette.ink.withAlpha(0.85f));
                    PnordeText::draw(g, juce::String(hit.chance) + "%", cell.toNearestInt().removeFromBottom(13), juce::Justification::centred);
                }
            }
            if (const int pin = options.pins[static_cast<size_t>(sourceStep(i))]; pin != 0 && !options.keepGates)
            {
                g.setColour(palette.amber); g.drawRect(cell, 1.6f);
                const auto dot = juce::Rectangle<float>(6.0f, 6.0f).withCentre({ cell.getCentreX(), cell.getY() + 7.0f });
                if (pin == 1) g.fillRect(dot); else g.drawRect(dot, 1.4f);
            }
            if (i == playing) { g.setColour(palette.ink.withAlpha(0.22f)); g.fillRect(cell); g.setColour(palette.ink); g.drawRect(cell, 1.6f); }
            else if (i == carried && carriedAway && grabbedNote) { g.setColour(palette.amber); g.drawRect(cell, 2.0f); }
            else if (i == hoverStep) { g.setColour(palette.amber.withAlpha(0.8f)); g.drawRect(cell, 1.2f); }
        }
    }
    // One bar as a circle.
    void paintCircle(juce::Graphics& g)
    {
        const auto area = circle.toFloat();
        const auto centre = area.getCentre();
        const float radius = area.getWidth() * 0.5f - 13.0f;
        const int bar = playing >= 0 && playing < result.length ? playing / result.barSteps : 0, n = result.barSteps;
        const auto at = [&](int i, float r)
        {
            const float angle = juce::MathConstants<float>::twoPi * static_cast<float>(i) / static_cast<float>(n);
            return juce::Point<float>(centre.x + r * std::sin(angle), centre.y - r * std::cos(angle));
        };
        g.setColour(palette.cream.withAlpha(0.5f)); g.fillEllipse(area.reduced(2.0f));
        g.setColour(palette.teal.withAlpha(0.4f)); g.drawEllipse(area.reduced(13.0f), 1.0f);
        juce::Path shape; int corners = 0;
        for (int i = 0; i < n; ++i)
        {
            const int step = bar * n + i;
            if (step >= result.length || !result.steps[static_cast<size_t>(step)].on) continue;
            if (corners++ == 0) shape.startNewSubPath(at(i, radius)); else shape.lineTo(at(i, radius));
        }
        if (corners > 1)
        {
            shape.closeSubPath();
            g.setColour(palette.teal.withAlpha(0.13f)); g.fillPath(shape);
            g.setColour(palette.teal.withAlpha(0.9f)); g.strokePath(shape, juce::PathStrokeType(1.6f));
        }
        for (int i = 0; i < n; ++i)
        {
            const int step = bar * n + i;
            const auto point = at(i, radius);
            const bool inside = step < result.length;
            const auto& hit = result.steps[static_cast<size_t>(inside ? step : 0)];
            const float metric = result.metric[static_cast<size_t>(i)];
            const bool on = inside && hit.on;
            const float size = on ? 5.0f + 4.5f * hit.level : n > 40 ? 1.5f : 2.0f + 2.5f * metric;
            g.setColour(!on ? palette.ink.withAlpha(0.35f + 0.35f * metric) : hit.ghost ? palette.lavender : hit.accent ? palette.coral : palette.teal);
            g.fillEllipse(juce::Rectangle<float>(size * 2.0f, size * 2.0f).withCentre(point));
            if (inside && step == playing) { g.setColour(palette.ink); g.drawEllipse(juce::Rectangle<float>(size * 2.0f + 7.0f, size * 2.0f + 7.0f).withCentre(point), 1.8f); }
        }
        if (playing >= 0) { g.setColour(palette.ink.withAlpha(0.6f)); g.drawLine({ centre, at(playing % n, radius - 14.0f) }, 1.4f); }
        int inBar = 0;
        for (int i = bar * n; i < juce::jmin(result.length, (bar + 1) * n); ++i) inBar += result.steps[static_cast<size_t>(i)].on ? 1 : 0;
        const auto plate = juce::Rectangle<float>(64.0f, 38.0f).withCentre(centre);
        g.setColour(palette.paper.withAlpha(0.88f)); g.fillRoundedRectangle(plate, 4.0f);
        g.setColour(palette.ink); g.setFont(font(19.0f, true));
        PnordeText::draw(g, juce::String(inBar), plate.toNearestInt().removeFromTop(23), juce::Justification::centred);
        g.setFont(font(10.0f)); g.setColour(palette.ink.withAlpha(0.75f));
        PnordeText::draw(g, "of " + juce::String(n), plate.toNearestInt().removeFromBottom(16), juce::Justification::centred);
    }
    // SYNCOPATION: how much is played off the beat. The bright part is where most people like it.
    void paintMeter(juce::Graphics& g)
    {
        const juce::Rectangle<float> bar(692.0f, 316.0f, 210.0f, 10.0f);
        g.setFont(font(11.0f, true)); g.setColour(palette.teal);
        PnordeText::draw(g, "SYNCOPATION", 692, 297, 120, 16, juce::Justification::centredLeft);
        g.setColour(palette.ink);
        PnordeText::draw(g, juce::String(juce::roundToInt(result.syncopation)), 842, 297, 60, 16, juce::Justification::centredRight);
        g.setColour(palette.middle.withAlpha(0.6f)); g.fillRect(bar);
        g.setColour(palette.amber.withAlpha(0.55f)); g.fillRect(bar.getX() + bar.getWidth() * 0.25f, bar.getY(), bar.getWidth() * 0.30f, bar.getHeight());
        const float x = bar.getX() + bar.getWidth() * juce::jlimit(0.0f, 1.0f, result.syncopation / 100.0f);
        g.setColour(palette.ink); g.fillRect(x - 1.5f, bar.getY() - 4.0f, 3.0f, bar.getHeight() + 8.0f);
        g.setFont(font(9.5f)); g.setColour(palette.ink.withAlpha(0.75f));
        PnordeText::draw(g, "ON THE BEAT", 692, 330, 70, 13, juce::Justification::centredLeft);
        PnordeText::draw(g, "SWEET SPOT", 692 + 52, 330, 64, 13, juce::Justification::centredRight);
        PnordeText::draw(g, "OFF BEAT", 842, 330, 60, 13, juce::Justification::centredRight);
    }
    juce::Rectangle<int> chip(int i) const noexcept
    {
        const int rows = juce::jmax(1, (static_cast<int>(lanes.size()) + 1) / 2), h = juce::jmin(28, (pitchTicked() ? 150 : 228) / rows);
        return { 690 + (i % 2) * 109, 382 + (i / 2) * h, 105, h - 4 };
    }
    juce::Rectangle<int> allButton() const noexcept { return { 806, 356, 44, 19 }; }
    juce::Rectangle<int> noneButton() const noexcept { return { 854, 356, 50, 19 }; }
    // WRITE TO: the list of lanes with their ticks.
    void paintLanes(juce::Graphics& g)
    {
        g.setFont(font(12.0f, true)); g.setColour(palette.amber);
        PnordeText::draw(g, "WRITE TO", 690, 354, 110, 22, juce::Justification::centredLeft);
        g.setFont(font(10.0f, true));
        for (const auto& [box, text] : { std::pair { allButton(), "ALL" }, std::pair { noneButton(), "NONE" } })
        {
            g.setColour(palette.middle.withAlpha(0.7f)); g.fillRect(box);
            g.setColour(palette.ink); PnordeText::draw(g, text, box, juce::Justification::centred);
        }
        for (int i = 0; i < static_cast<int>(lanes.size()); ++i)
        {
            const auto& l = lanes[static_cast<size_t>(i)];
            const auto box = chip(i).toFloat();
            g.setColour(l.ticked ? l.colour.withAlpha(0.34f) : palette.middle.withAlpha(0.18f)); g.fillRect(box);
            g.setColour(l.ticked ? l.colour : palette.ink.withAlpha(hoverLane == i ? 0.6f : 0.28f)); g.drawRect(box, l.ticked || hoverLane == i ? 1.6f : 1.0f);
            const auto light = juce::Rectangle<float>(7.0f, 7.0f).withCentre({ box.getX() + 11.0f, box.getCentreY() });
            if (l.ticked) g.fillRect(light); else g.drawRect(light, 1.0f);
            g.setColour(palette.ink.withAlpha(l.ticked ? 1.0f : 0.62f)); g.setFont(font(10.5f, l.ticked));
            const bool wave = l.ticked && PnordeRhythm::canMove(l.lane.role);
            PnordeText::fitted(g, l.name, chip(i).withTrimmedLeft(20).withTrimmedRight(wave ? 27 : 3), juce::Justification::centredLeft, 1);
            if (!wave) continue;
            const auto spot = waveOf(i).toFloat();                   // v0.22.0: its shape, bright when it has one
            if (shapeLane == i) { g.setColour(l.colour.withAlpha(0.55f)); g.fillRect(spot.reduced(1.5f)); }
            g.setColour(l.lane.move.on() ? palette.ink : palette.ink.withAlpha(0.42f));
            paintWave(g, spot.reduced(4.0f, juce::jmax(3.0f, spot.getHeight() * 0.27f)), PnordeLaneShape::usual(l.lane.move.on() ? l.lane.move.kind : int(PnordeLaneShape::sine)), 1.4f);
        }
        paintLineLabels(g);
    }

    const ThemeDefinition& palette;
    std::vector<LaneInfo> lanes;
    static constexpr int mostTwist = 64;                 // PnordeRhythm::generate() takes no more
    std::vector<std::string> been;                       // the rhythms VARY went through
    std::vector<PnordeRhythm::Lane> originals, basis, output;   // as they were / where this tab started / the new ones
    PnordeRhythm::Options options;
    PnordeRhythm::Result result;
    juce::String summary;
    juce::StringArray history, undone, favourites;
    int hostsMeter = 0, playing = -1, hoverLane = -1, hoverStep = -1, quiet = 100;
    bool advanced = false, dirty = false, cancelled = false, touched = false;   // touched: this tab changed something
    bool lanesPending = false, lanesTouched = false;                          // STYLES or EUCLIDEAN has something that is not written yet / ever changed something
    int tab = 0;                                                              // 0 STYLES, 1 EUCLIDEAN, 2 BASS
    juce::String openedWith;
    juce::Rectangle<int> picture { 28, 124, 636, 330 };
    const juce::Rectangle<int> circle { 693, 84, 208, 208 };
    juce::ComboBox styleBox, length, method, clave, meter, speed, clocks, melody, motion;
    juce::Slider hits, sync, accents, variation, fill, swing, ghosts, repeats, human, alive, noteLength, rotate, range, amount;
    juce::Slider hold;                                                        // v0.23.1 NOTE LENGTH: 0 = like the style
    PnordeRhythm::Moves moves, movesBefore;                                   // v0.23.1: notes moved with the mouse, and how it was when this drag began
    int movesBar = 0, grabbed = -1, carried = -1;                             // the grid they were made on (steps in a bar) / the step the mouse took / where it is now
    bool grabbedNote = false;                                                 // there is a note on that step
    bool carriedAway = false;                                                 // the mouse left the step: no click any more
    PnordeUndoButton back { palette, false }, forward { palette, true };
    juce::TextButton reroll, varyIt, cancel, done, closeX, more, reset, save, previous, next, stylesTab { "STYLES" }, ringsTab { "EUCLIDEAN" };
    PnordeGeneratorToggle live;
    PnordeGeneratorToggle fitToggle { "FIT TO GENRE" };                       // v0.23.0
    juce::ComboBox fitBox;
    juce::TextButton messUp;
    bool fitOn = false;
    int fitGenre = PnordeBand::Funk;
    std::uint32_t mess = 0;                                                   // 0 = tidy, else the number of the mess (PnordeMess.h)
    std::uint32_t wild = 0;                                                   // v0.24.1: 0 = no wild rolls, else their number (PnordeWildRolls.h)
    bool wildAsked = false, laneAdded = false;                                // the question was answered / this visit added a lane
    PnordeAskBox askBox;
    std::unique_ptr<juce::TextEditor> nameBox;
};
