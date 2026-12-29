// ============================================================================
// PnordeRhythmPicker.inl - choosing a strum (v0.13.0; tags, stars and filters: v0.14.0; for one chord or its group: v0.18.0;
//                          time signatures: v0.25.0)
// ============================================================================
// Included once by PluginEditor.cpp (it uses that file's theme and fonts).
//
// WHAT IT DOES
//   A page with the strums this player can use, each one as a card with a picture. The best ones
//   for your genre come first (3 stars). FOR says what the choice is for: this chord, or every
//   chord that plays the same strum now. The two rows below filter: genre, instrument, time signature,
//   what a strum is good for (STEADY = most bars, CHANGE = now and then, ENDING = the end of a phrase),
//   how busy it is, your favourites. SHOW ALL takes every filter away. A click chooses a strum and lets you hear it; the page stays open
//   until DONE. LENGTH at the bottom (v0.13.1) makes short strokes longer while you listen.
//
//   TIME (v0.25.0). It starts with MY BAR: what fits your song, as before. "7/8" shows what is written
//   in 7/8, "ODD TIMES" everything in 5, 7 or 9 (math rock). A strum that does not fit your song still
//   plays: it runs across the bars. The list says so, and one button puts the whole song in that time.
//
// WHO USES IT
//   PnordeComposerStrum.inl opens it and does what the buttons ask for.
//
// HOW IT WORKS
//   open() gets a Wish. collect() makes one Entry for every strum of the chosen instrument.
//   show() picks the entries that pass the filters. The strum of now is always in the list.
//   The pictures are made when a card is drawn for the first time.
//
// HOW TO CHANGE IT
//   * a new strum: PnordeStrum::library() and one line in PnordeStrumGuide.h (tags, stars).
//   * what "calm" and "busy" mean: moveOf().
//   * another filter: a button in the constructor + passes() + clearFilters().
//   * which time signature a strum belongs to: PnordeFlow::timesOf().
// ============================================================================
class PnordeRhythmPicker final : public juce::Component
{
public:
    enum Move { calm = 1, flowing = 2, busy = 4 };        // how much it moves
    enum Target { thisChord = 0, sameStrum, targetCount };      // sameStrum: every chord that played the same strum when the list opened
    enum Time { myBar = -1, anyTime = -2, oddTimes = -3 };      // v0.25.0 what the TIME box can show besides one time signature (a PnordeMeter::Index)

    // What the window wants to have chosen.
    struct Wish
    {
        juce::String title, hint, genre;                 // "THE STRUM OF Cmaj7", one sentence, "Pop"
        int genreIndex = 0, target = thisChord;
        juce::String chord;                              // the name of the chord on the button THIS CHORD
        int same = 1;                                    // how many chords play the same strum, this one included
        int player = 1, meter = 0, instrument = 0, setup = 0;
        std::array<int, 12> notes {};                    // the pictures use this chord
        int count = 0;
        int now = 0;                                     // the strum that plays now ...
        bool own = false;                                // ... because you chose it (else the style did)
        int noteLength = 0;                              // LENGTH, for the pictures
        juce::String free;                               // the button that lets PNORDE choose again
        std::function<int(int)> packed;                  // strum -> STRUM cell (its note value)
    };
    std::function<void(int)> onChoose;                   // a strum, or -1 = PNORDE chooses
    std::function<void(int)> onTarget;                   // choose for something else (a Target)
    std::function<void()> onForAll;                      // USE FOR ALL CHORDS
    std::function<void(int, juce::Rectangle<int>)> onHover;   // the mouse is on this strum (-1 = on none)
    std::function<void(int)> onHeart;                    // the heart of this strum was clicked
    std::function<bool(int)> isFavourite;
    std::function<void(int)> onMeter;                    // v0.25.0 PUT THE SONG IN 7/8 (a PnordeMeter::Index)
    std::function<void()> onDone;
    juce::Slider length;                                 // the window gives it its looks and its job

    // The buttons, and what they say.
    explicit PnordeRhythmPicker(const ThemeDefinition& theme) : palette(theme)
    {
        for (auto* b : { &done, &free, &forAll, &hearts, &mine, &showAll, &songIn })
        {
            addAndMakeVisible(b); b->setWantsKeyboardFocus(false);
            paintButton(*b, false);
        }
        done.setButtonText("DONE"); done.setTooltip("Back to the page (Esc).");
        done.setColour(juce::TextButton::buttonColourId, palette.teal.brighter(0.2f)); done.setColour(juce::TextButton::textColourOffId, palette.teal.contrasting(1.0f));
        done.onClick = [this] { if (onDone) onDone(); };
        free.onClick = [this] { wish.own = false; if (onChoose) onChoose(-1); show(); };
        forAll.setButtonText("USE FOR ALL CHORDS"); forAll.setTooltip("Every chord of the progression gets this strum. UNDO brings the old ones back.");
        forAll.onClick = [this] { if (onForAll) onForAll(); };
        static const char* targetTips[targetCount] { "Choose for this chord only. Click another chord in the strip above to go on with that one.",
                                                     "Choose for all chords that played the same strum as this one, in one go." };
        for (int i = 0; i < targetCount; ++i)
        {
            auto& b = targets[static_cast<size_t>(i)];
            addAndMakeVisible(b); b.setWantsKeyboardFocus(false); b.setTooltip(targetTips[i]);
            b.onClick = [this, i] { if (onTarget) onTarget(i); };
        }
        static const char* tagNames[3] { "STEADY", "CHANGE", "ENDING" };
        static const char* tagTips[3] { "Only strums that sound good bar after bar.", "Only strums that are good for a change now and then.", "Only strums that are good for the end of a phrase." };
        static const char* moveNames[3] { "CALM", "FLOWING", "BUSY" };
        static const char* moveTips[3] { "Few strokes: room for a voice or a melody.", "The usual amount of movement.", "Many strokes: drive, dance, excitement." };
        for (int i = 0; i < 3; ++i)
        {
            auto& a = tagButtons[static_cast<size_t>(i)]; auto& b = moveButtons[static_cast<size_t>(i)];
            for (auto* x : { &a, &b }) { addAndMakeVisible(x); x->setWantsKeyboardFocus(false); }
            a.setButtonText(tagNames[i]); a.setTooltip(tagTips[i]); a.onClick = [this, i] { wantTags ^= 1 << i; show(); };
            b.setButtonText(moveNames[i]); b.setTooltip(moveTips[i]); b.onClick = [this, i] { wantMoves ^= 1 << i; show(); };
        }
        hearts.setTooltip("Only your favourites. Click the heart on a card to add or remove one."); hearts.onClick = [this] { onlyHearts = !onlyHearts; show(); };
        mine.setButtonText("MINE"); mine.setTooltip("Only the strums you made in the STRUM EDITOR."); mine.onClick = [this] { onlyMine = !onlyMine; show(); };
        showAll.setButtonText("SHOW ALL"); showAll.setTooltip("Clear every filter: every strum for this instrument that fits the bar."); showAll.onClick = [this] { clearFilters(); };
        songIn.setColour(juce::TextButton::buttonColourId, palette.amber); songIn.setColour(juce::TextButton::textColourOffId, palette.amber.contrasting(1.0f));
        songIn.setTooltip("Your chords keep their share of the bar, and every strum that PNORDE chooses fits the new time. UNDO brings the old one back.");
        songIn.onClick = [this] { if (const int bar = otherBar(); bar >= 0 && onMeter) onMeter(bar); };
        for (auto* c : { &genreBox, &instrumentBox, &timeBox })
        {
            addAndMakeVisible(c); c->setWantsKeyboardFocus(false);
            c->setColour(juce::ComboBox::backgroundColourId, palette.paper); c->setColour(juce::ComboBox::textColourId, palette.ink);
            c->setColour(juce::ComboBox::outlineColourId, palette.teal); c->setColour(juce::ComboBox::arrowColourId, palette.ink);
        }
        genreBox.setTooltip("Which music the strums should suit. The stars on the cards follow it.");
        genreBox.onChange = [this] { genreShown = genreBox.getSelectedId() - 2; rate(); show(); };
        instrumentBox.onChange = [this] { playerShown = instrumentBox.getSelectedId(); collect(); show(); };
        timeBox.setTooltip("Time signature. MY BAR: everything that fits your song. ODD TIMES: 5/4, 7/8 and 9/8, for math rock and prog.");
        timeBox.onChange = [this] { timeShown = timeBox.getSelectedId() >= 10 ? timeBox.getSelectedId() - 10 : -juce::jmax(1, timeBox.getSelectedId()); collect(); show(); };
        addAndMakeVisible(length);
        cards.owner = this;
        view.setViewedComponent(&cards, false);
        view.setScrollBarsShown(true, false); view.setScrollBarThickness(10);
        addAndMakeVisible(view);
        setWantsKeyboardFocus(true);
    }

    // Shows the strums that fit the wish. Opened anew, the filters start with what is recommended.
    void open(Wish w)
    {
        const bool anew = !isVisible() || w.player != wish.player || w.genreIndex != wish.genreIndex;
        wish = std::move(w);
        if (anew)
        {
            genreShown = wish.genreIndex; playerShown = wish.player; wantTags = wantMoves = 0; onlyHearts = onlyMine = false; timeShown = myBar;
            genreBox.clear(juce::dontSendNotification); instrumentBox.clear(juce::dontSendNotification);
            genreBox.addItem("ANY GENRE", 1); genreBox.addSeparator();
            genreBox.addItem("For " + wish.genre, wish.genreIndex + 2); genreBox.addSeparator();
            juce::StringArray genres;
            for (int g = 0; g < PnordeBand::genreCount; ++g) genres.add(PnordeBand::genreName(g));
            auto sorted = genres; sorted.sort(true);
            for (const auto& name : sorted) if (const int g = genres.indexOf(name); g != wish.genreIndex) genreBox.addItem("For " + name, g + 2);
            for (int p = 1; p < PnordeBand::performerCount; ++p) instrumentBox.addItem(p == PnordeBand::keys ? juce::String("Keys") : juce::String(PnordeBand::performerName(p)), p);
        }
        genreBox.setSelectedId(genreShown + 2, juce::dontSendNotification); instrumentBox.setSelectedId(playerShown, juce::dontSendNotification); fillTimes();
        instrumentBox.setTooltip("Which instrument the strums are for. A chord may also borrow a strum from another instrument.");
        targets[thisChord].setButtonText("THIS CHORD: " + wish.chord);
        targets[sameStrum].setButtonText("EVERY CHORD WITH THIS STRUM  (" + juce::String(wish.same) + ")");
        targets[sameStrum].setEnabled(wish.same > 1);
        for (int i = 0; i < targetCount; ++i) paintButton(targets[static_cast<size_t>(i)], i == wish.target);
        free.setButtonText(wish.free);
        collect();
        show();
    }
    juce::Rectangle<int> timeArea() const { return timeBox.getBounds(); }      // where TIME is, for GUIDE
    // The choice was changed from outside (UNDO, another genre).
    void setNow(int pattern, bool own)
    {
        if (wish.now == pattern && wish.own == own) return;
        wish.now = pattern; wish.own = own;
        if (std::none_of(rows.begin(), rows.end(), [&](int i) { return all[static_cast<size_t>(i)].pattern == pattern; })) { collect(); show(); }      // v0.25.0: it is not in the list yet
        paintFree(); showAcross(); cards.repaint(); repaint();
    }
    void setNoteLength(int now) { if (wish.noteLength != now) { wish.noteLength = now; cards.repaint(); } }
    void setMeter(int now) { if (wish.meter == now) return; wish.meter = now; fillTimes(); collect(); show(); }      // v0.25.0: the song is in another time now
    void setPlaying(int pattern) { if (playing != pattern) { playing = pattern; cards.repaint(); } }     // -1 = silent
    void favouritesChanged() { if (onlyHearts) show(); else cards.repaint(); }
    const Wish& asked() const noexcept { return wish; }
    int shown() const noexcept { return static_cast<int>(rows.size()); }
    // SHOW ALL.
    void clearFilters()
    {
        wantTags = wantMoves = 0; onlyHearts = onlyMine = false; genreShown = -1; timeShown = myBar;
        genreBox.setSelectedId(1, juce::dontSendNotification); fillTimes();
        collect(); show();
    }
    // v0.25.0: is there a strum that does not fit the song, among those of the chosen time or as the one that plays now?
    // Then this is the bar it would like to have (a PnordeMeter::Index), else -1.
    int otherBar() const
    {
        if (timeShown >= 0) for (int i : rows) if (const int p = all[static_cast<size_t>(i)].pattern; inTime(p) && runsAcross(p)) return PnordeFlow::barOf(p);
        return runsAcross(wish.now) ? PnordeFlow::barOf(wish.now) : -1;
    }
    bool runsAcross(int pattern) const { return !PnordeStrum::isEditable(pattern) && !PnordeFlow::fitsMeter(pattern, wish.meter); }
    // For the tests: where the card of a strum is, in this component (empty = not shown).
    juce::Rectangle<int> cardOf(int pattern) const
    {
        for (int i = 0; i < shown(); ++i)
            if (all[static_cast<size_t>(rows[static_cast<size_t>(i)])].pattern == pattern) return cards.cardBounds(i).toNearestInt() - view.getViewPosition() + view.getPosition();
        return {};
    }

    void resized() override
    {
        const auto wide = [](const juce::Button& b, int more) { return juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(12.0f, true), b.getButtonText())) + more; };
        done.setBounds(getWidth() - 96, 8, 84, 26); free.setBounds(getWidth() - 300, 8, 196, 26);
        int x = 50;
        for (auto& b : targets) { const int w = juce::jmin(290, wide(b, 24)); b.setBounds(x, 40, w, 24); x += w + 5; }
        forAll.setBounds(getWidth() - 12 - 168, 40, 168, 24);
        genreBox.setBounds(12, 70, 172, 24); instrumentBox.setBounds(188, 70, 118, 24); timeBox.setBounds(310, 70, 132, 24);      // v0.25.0: two rows, so that TIME has room
        songIn.setBounds(getWidth() - 12 - 182, 70, 182, 24);
        x = 12;
        for (auto& b : tagButtons) { const int w = wide(b, 22); b.setBounds(x, 98, w, 24); x += w + 3; }
        x += 12;
        for (auto& b : moveButtons) { const int w = wide(b, 22); b.setBounds(x, 98, w, 24); x += w + 3; }
        x += 12;
        hearts.setBounds(x, 98, 34, 24); x += 37;
        mine.setBounds(x, 98, wide(mine, 22), 24);
        showAll.setBounds(getWidth() - 12 - 96, 98, 96, 24);
        view.setBounds(10, 130, getWidth() - 20, getHeight() - 168);
        length.setBounds(76, getHeight() - 33, 216, 26);
        cards.arrange();
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(palette.paper);
        g.setColour(palette.amber); g.drawRect(getLocalBounds(), 2); g.fillRect(2, 2, getWidth() - 4, 3);
        g.setColour(palette.ink); g.setFont(font(18, true));
        const int w = juce::jmin(260, juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(18, true), wish.title)) + 14);
        PnordeText::fitted(g, wish.title, 14, 9, w, 26, juce::Justification::centredLeft, 1, 0.6f);
        g.setColour(palette.ink.withAlpha(0.85f)); g.setFont(font(12));
        PnordeText::fitted(g, wish.hint, 14 + w, 9, getWidth() - 320 - w, 26, juce::Justification::centredLeft, 2, 0.8f);
        PnordeText::fitted(g, "How long short strokes sound. Too chopped? Move it to the right while a pattern plays.", 304, getHeight() - 33, getWidth() - 318 - 100, 26, juce::Justification::centredLeft, 1, 0.7f);
        PnordeText::fitted(g, juce::String(shown()) + " of " + juce::String(static_cast<int>(all.size())) + " strums", getWidth() - 112, getHeight() - 33, 98, 26, juce::Justification::centredRight, 1, 0.7f);
        g.setColour(PnordeStyle::readableOn(palette.paper, palette.teal)); g.setFont(font(12, true));
        PnordeText::draw(g, "LENGTH", 14, getHeight() - 33, 60, 26, juce::Justification::centredLeft);
        PnordeText::draw(g, "FOR", 14, 40, 34, 24, juce::Justification::centredLeft);
        if (songIn.isVisible())
        {   // v0.25.0: what happens with a strum that is not in the time of the song
            g.setColour(PnordeStyle::readableOn(palette.paper, palette.amber)); g.setFont(font(11, true));
            PnordeText::fitted(g, acrossWords(), 450, 70, songIn.getX() - 458, 24, juce::Justification::centredLeft, 2, 0.8f);
        }
        g.setColour(palette.ink);
        if (rows.empty()) { g.setFont(font(14)); PnordeText::draw(g, onlyHearts ? "No favourites here yet: click the heart on a card. SHOW ALL brings every strum back." : "Nothing fits all of these filters. SHOW ALL brings every strum back.", view.getBounds(), juce::Justification::centred); }
    }
    void paintOverChildren(juce::Graphics& g) override
    {
        g.setColour(hearts.findColour(juce::TextButton::textColourOffId));
        g.fillPath(heart(hearts.getBounds().toFloat().withSizeKeepingCentre(13.0f, 12.0f)));
    }
    bool keyPressed(const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { if (onDone) onDone(); return true; }
        const int by = k.getKeyCode() == juce::KeyPress::leftKey ? -1 : k.getKeyCode() == juce::KeyPress::rightKey ? 1
                     : k.getKeyCode() == juce::KeyPress::upKey ? -cards.columns : k.getKeyCode() == juce::KeyPress::downKey ? cards.columns : 0;
        if (by == 0 || rows.empty()) return false;
        int at = 0;
        for (int i = 0; i < shown(); ++i) if (all[static_cast<size_t>(rows[static_cast<size_t>(i)])].pattern == wish.now) at = i + by;
        choose(juce::jlimit(0, shown() - 1, at));
        reveal();
        return true;
    }
    // The heart and the star of the cards.
    static juce::Path heart(juce::Rectangle<float> r)
    {
        juce::Path p;
        p.startNewSubPath(0.5f, 1.0f); p.cubicTo(-0.25f, 0.45f, 0.10f, -0.20f, 0.5f, 0.22f); p.cubicTo(0.90f, -0.20f, 1.25f, 0.45f, 0.5f, 1.0f); p.closeSubPath();
        p.applyTransform(juce::AffineTransform::scale(r.getWidth(), r.getHeight()).translated(r.getX(), r.getY()));
        return p;
    }
    static juce::Path star(juce::Rectangle<float> r) { juce::Path p; p.addStar(r.getCentre(), 5, r.getWidth() * 0.22f, r.getWidth() * 0.52f); return p; }

private:
    struct Entry { int pattern = 0, stars = 0, tags = 0, move = calm; float density = 0.0f; juce::String words; PnordeDiagramView::Picture picture; };

    void paintButton(juce::TextButton& b, bool on)
    {
        b.setColour(juce::TextButton::buttonColourId, on ? palette.lavender : palette.middle);
        b.setColour(juce::TextButton::textColourOffId, on ? palette.lavender.contrasting(1.0f) : palette.ink);
    }
    static int moveOf(double strokesPerBeat) { return strokesPerBeat < 1.3 ? calm : strokesPerBeat < 2.6 ? flowing : busy; }
    // v0.25.0 TIME: is this strum written in the time that the box shows?
    bool inTime(int pattern) const
    {
        if (timeShown == myBar || timeShown == anyTime) return true;
        const int times = PnordeFlow::timesOf(pattern);
        if (timeShown == oddTimes) return (times & (1 << PnordeMeter::m54 | 1 << PnordeMeter::m78 | 1 << PnordeMeter::m98)) != 0;
        // A song in 12/8: two bars of 6/8 are one of yours. (The slow triplet strums called "12/8" are four beats long, they fit 4/4.)
        if (timeShown == PnordeMeter::m128 && wish.meter == PnordeMeter::m128) return PnordeFlow::fitsMeter(pattern, wish.meter) && (times & (1 << PnordeMeter::m68 | 1 << PnordeMeter::m128)) != 0;
        return (times >> timeShown & 1) != 0;
    }
    // The items of the TIME box: 1 MY BAR, 2 any, 3 the odd ones, 10 + a PnordeMeter::Index.
    void fillTimes()
    {
        timeBox.clear(juce::dontSendNotification);
        timeBox.addItem("MY BAR: " + juce::String(PnordeMeter::shortName(wish.meter)), 1); timeBox.addItem("ANY TIME", 2); timeBox.addItem("ODD TIMES: 5, 7, 9", 3); timeBox.addSeparator();
        for (int m : { PnordeMeter::m44, PnordeMeter::m34, PnordeMeter::m54, PnordeMeter::m68, PnordeMeter::m78, PnordeMeter::m98, PnordeMeter::m128 }) timeBox.addItem(PnordeMeter::shortName(m), 10 + m);
        timeBox.setSelectedId(timeShown >= 0 ? 10 + timeShown : -timeShown, juce::dontSendNotification);
    }
    // "Your song is in 4/4: ..."
    juce::String acrossWords() const
    {
        const bool many = timeShown >= 0 && std::any_of(rows.begin(), rows.end(), [this](int i) { const int p = all[static_cast<size_t>(i)].pattern; return inTime(p) && runsAcross(p); });
        return "Your song is in " + juce::String(PnordeMeter::shortName(wish.meter)) + (many ? ": these strums run across its bars." : ": this strum runs across its bars.");
    }
    // Does a strum pass every filter that is on?
    bool passes(const Entry& e) const
    {
        if (!inTime(e.pattern)) return false;
        if (onlyMine && !PnordeStrum::isUser(e.pattern)) return false;
        if (onlyHearts && !(isFavourite && isFavourite(e.pattern))) return false;
        if (wantMoves != 0 && (wantMoves & e.move) == 0) return false;
        if (PnordeStrum::isUser(e.pattern)) return genreShown < 0 || onlyMine || onlyHearts;      // yours have no stars and no tags
        return (genreShown < 0 || e.stars > 0) && (wantTags == 0 || (wantTags & e.tags) != 0);
    }
    // One entry for every strum of the chosen instrument that fits the bar.
    void collect()
    {
        all.clear();
        const auto put = [this](int pattern)
        {
            Entry e; e.pattern = pattern; e.tags = PnordeStrumGuide::tagsOf(pattern);
            e.density = static_cast<float>(PnordeFlow::density(pattern)); e.move = moveOf(e.density);
            // v0.25.0: a strum that is not in 4/4 says its time first ("7/8   math rock / midwest emo")
            e.words = PnordeStrum::pattern(pattern).style;
            if (const int bar = PnordeFlow::barOf(pattern); bar != PnordeMeter::m44 && !e.words.contains("/8") && !e.words.contains("/4")) e.words = juce::String(PnordeMeter::shortName(bar)) + " / " + e.words;
            all.push_back(std::move(e));
        };
        for (int k = 0; k < PnordeStrum::libraryCount(); ++k)
            if (const int i = PnordeStrum::libraryIndex(k); timeShown == myBar ? PnordeFlow::usable(i, playerShown, wish.meter) : PnordeFlow::playerUses(playerShown, PnordeStrum::pattern(i).family) && inTime(i)) put(i);
        for (int i = 0; i < PnordeStrum::userCount; ++i)
            if (PnordeStrum::userBank().get(i).used) put(PnordeStrum::userFirst + i);
        if (std::none_of(all.begin(), all.end(), [this](const Entry& e) { return e.pattern == wish.now; })) put(wish.now);   // borrowed, or one of this song
        rate();
    }
    // The stars for the genre that is shown (ANY GENRE = your own one), the best first.
    void rate()
    {
        const int genre = genreShown >= 0 ? genreShown : wish.genreIndex;
        for (auto& e : all) e.stars = PnordeFlow::stars(genre, playerShown, e.pattern, PnordeBand::genreName(genre));
        std::stable_sort(all.begin(), all.end(), [](const Entry& a, const Entry& b) { return a.stars > b.stars; });
    }
    void paintFree()
    {
        const bool on = !wish.own;
        free.setColour(juce::TextButton::buttonColourId, on ? palette.amber : palette.middle); free.setColour(juce::TextButton::textColourOffId, on ? palette.amber.contrasting(1.0f) : palette.ink);
    }
    // v0.25.0: the sentence about the bars and its button, only when there is something to say.
    void showAcross()
    {
        const int bar = otherBar();
        songIn.setVisible(bar >= 0);
        if (bar >= 0) songIn.setButtonText("PUT THE SONG IN " + juce::String(PnordeMeter::shortName(bar)));
        repaint(440, 66, getWidth() - 440, 32);
    }
    // Fills the page with the strums that pass the filters.
    void show()
    {
        rows.clear();
        for (size_t i = 0; i < all.size(); ++i) if (passes(all[i])) rows.push_back(static_cast<int>(i));
        // The strum of now is always there, at the top when the filters would hide it.
        if (!onlyHearts && !onlyMine && std::none_of(rows.begin(), rows.end(), [this](int i) { return all[static_cast<size_t>(i)].pattern == wish.now; }))
            for (size_t i = 0; i < all.size(); ++i) if (all[i].pattern == wish.now) { rows.insert(rows.begin(), static_cast<int>(i)); break; }
        for (int i = 0; i < 3; ++i) { paintButton(tagButtons[static_cast<size_t>(i)], (wantTags & (1 << i)) != 0); paintButton(moveButtons[static_cast<size_t>(i)], (wantMoves & (1 << i)) != 0); }
        paintButton(hearts, onlyHearts); paintButton(mine, onlyMine);
        paintButton(showAll, wantTags == 0 && wantMoves == 0 && !onlyHearts && !onlyMine && genreShown < 0 && timeShown == myBar);
        paintFree(); showAcross();
        resized();
        reveal(true);
        repaint(); cards.repaint();
    }
    void choose(int row)
    {
        if (!juce::isPositiveAndBelow(row, shown())) return;
        wish.now = all[static_cast<size_t>(rows[static_cast<size_t>(row)])].pattern; wish.own = true;
        paintFree(); showAcross(); cards.repaint();
        if (onChoose) onChoose(wish.now);
    }
    // Scrolls to the rhythm of now.
    void reveal(bool fromTop = false)
    {
        for (int i = 0; i < shown(); ++i)
            if (all[static_cast<size_t>(rows[static_cast<size_t>(i)])].pattern == wish.now)
            {
                const auto r = cards.cardBounds(i).toNearestInt();
                const int top = view.getViewPositionY(), high = view.getViewHeight();
                if (fromTop || r.getY() < top || r.getBottom() > top + high) view.setViewPosition(0, juce::jmax(0, r.getCentreY() - high / 2));
                return;
            }
        if (fromTop) view.setViewPosition(0, 0);
    }

    // The cards, three in a row, inside the scrolling part.
    struct Cards final : juce::Component, PnordeSpots
    {
        juce::Rectangle<float> spotUnder(juce::Point<float> p) const override { const int i = at(p); return i < 0 ? juce::Rectangle<float>() : cardBounds(i); }      // v0.24.0
        PnordeRhythmPicker* owner = nullptr;
        int hot = -1, columns = 3;
        static constexpr float high = 106.0f, gap = 6.0f;
        juce::Rectangle<float> cardBounds(int i) const
        {
            const float w = (static_cast<float>(getWidth()) - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
            return { (w + gap) * static_cast<float>(i % columns), (high + gap) * static_cast<float>(i / columns), w, high };
        }
        void arrange()
        {
            const int n = owner->shown(), lines = (n + columns - 1) / columns;
            setSize(juce::jmax(100, owner->view.getWidth() - 12), juce::jmax(10, juce::roundToInt((high + gap) * static_cast<float>(lines))));
        }
        int at(juce::Point<float> p) const { for (int i = 0; i < owner->shown(); ++i) if (cardBounds(i).contains(p)) return i; return -1; }
        void mouseMove(const juce::MouseEvent& e) override
        {
            const int i = at(e.position);
            if (i == hot) return;
            hot = i; repaint();
            setMouseCursor(i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            if (owner->onHover) owner->onHover(i >= 0 ? owner->all[static_cast<size_t>(owner->rows[static_cast<size_t>(i)])].pattern : -1,
                                               i >= 0 ? owner->getLocalArea(this, cardBounds(i).toNearestInt()) : juce::Rectangle<int>());
        }
        void mouseExit(const juce::MouseEvent&) override { if (hot >= 0) { hot = -1; repaint(); if (owner->onHover) owner->onHover(-1, {}); } }
        // The heart of a card, top right.
        juce::Rectangle<float> heartOf(int i) const { const auto r = cardBounds(i); return { r.getRight() - 22.0f, r.getY() + 5.0f, 14.0f, 13.0f }; }
        void mouseDown(const juce::MouseEvent& e) override
        {
            owner->grabKeyboardFocus(); if (owner->onHover) owner->onHover(-1, {});
            const int i = at(e.position);
            if (i >= 0 && heartOf(i).expanded(4.0f).contains(e.position)) { if (owner->onHeart) owner->onHeart(owner->all[static_cast<size_t>(owner->rows[static_cast<size_t>(i)])].pattern); return; }
            owner->choose(i);
        }
        void paint(juce::Graphics& g) override
        {
            auto& o = *owner;
            const auto& c = o.palette;
            static const char* tagWords[8] { "", "STEADY", "CHANGE", "STEADY, CHANGE", "ENDING", "STEADY, ENDING", "CHANGE, ENDING", "FITS ANYWHERE" };
            for (int i = 0; i < o.shown(); ++i)
            {
                const auto r = cardBounds(i);
                if (!g.clipRegionIntersects(r.toNearestInt())) continue;
                auto& e = o.all[static_cast<size_t>(o.rows[static_cast<size_t>(i)])];
                const auto& p = PnordeStrum::pattern(e.pattern);
                const bool now = e.pattern == o.wish.now, sounds = e.pattern == o.playing;
                const auto colour = PnordeStrum::isEditable(e.pattern) ? c.amber : e.move == calm ? c.teal : e.move == flowing ? c.lavender : c.coral;
                const auto body = c.paper.interpolatedWith(now ? c.amber : colour, now ? 0.34f : i == hot ? 0.24f : 0.10f);
                g.setColour(body); g.fillRect(r);
                g.setColour(now ? c.amber : colour.withAlpha(0.8f)); g.drawRect(r, now ? 2.4f : 1.0f);
                const auto head = r.reduced(8.0f, 0.0f).withHeight(22.0f).translated(0.0f, 2.0f).toNearestInt();
                g.setColour(PnordeStyle::readableOn(body, c.ink)); g.setFont(font(13.5f, true));
                PnordeText::fitted(g, p.name, head.withTrimmedRight(66), juce::Justification::centredLeft, 1, 0.6f);
                // stars = how well it suits the genre, heart = your favourite
                for (int s = 0; s < 3; ++s)
                {
                    const auto box = juce::Rectangle<float>(r.getRight() - 65.0f + static_cast<float>(s) * 13.0f, r.getY() + 6.0f, 11.0f, 11.0f);
                    if (e.stars > s) { g.setColour(PnordeStyle::readableOn(body, c.amber)); g.fillPath(star(box)); }
                    else { g.setColour(c.ink.withAlpha(0.18f)); g.fillPath(star(box)); }
                }
                const bool loved = o.isFavourite && o.isFavourite(e.pattern);
                const auto hearted = heart(heartOf(i).reduced(1.0f));
                if (loved) { g.setColour(c.coral); g.fillPath(hearted); g.setColour(c.ink.withAlpha(0.5f)); g.strokePath(hearted, juce::PathStrokeType(0.8f)); }
                else { g.setColour(c.ink.withAlpha(i == hot ? 0.8f : 0.35f)); g.strokePath(hearted, juce::PathStrokeType(1.1f)); }
                const auto second = r.reduced(8.0f, 0.0f).withHeight(13.0f).translated(0.0f, 22.0f).toNearestInt();
                g.setColour(PnordeStyle::readableOn(body, colour)); g.setFont(font(9.5f, true));
                PnordeText::fitted(g, sounds ? juce::String("PLAYING") : now ? juce::String("CHOSEN") : o.runsAcross(e.pattern) ? juce::String("ACROSS THE BARS") : juce::String(tagWords[e.tags & 7]), second.withTrimmedLeft(second.getWidth() - 92), juce::Justification::centredRight, 1, 0.7f);
                g.setColour(PnordeStyle::readableOn(body, c.ink).withAlpha(0.72f)); g.setFont(font(10));
                PnordeText::fitted(g, e.words, second.withTrimmedRight(96), juce::Justification::centredLeft, 1, 0.7f);
                e.picture.set(o.wish.notes.data(), o.wish.count, o.wish.instrument, o.wish.packed ? o.wish.packed(e.pattern) : PnordeStrum::pack(e.pattern, 0), o.wish.setup, o.wish.noteLength);
                const PnordeDiagramView::Look look { body, c.ink, c.teal, c.amber, c.coral };
                const auto picture = r.withTrimmedTop(37.0f).reduced(8.0f, 3.0f);
                if (!e.picture.strip.columns.empty()) PnordeDiagramView::thumbnail(g, picture, e.picture.strip, look);
                else { g.setColour(c.ink.withAlpha(0.8f)); g.setFont(font(12)); PnordeText::draw(g, "all notes together", picture.toNearestInt(), juce::Justification::centred); }
            }
        }
    };

    const ThemeDefinition palette;
    Wish wish;
    std::vector<Entry> all;
    std::vector<int> rows;                               // the entries that pass the filters
    int genreShown = 0, playerShown = 1, wantTags = 0, wantMoves = 0, playing = -1;       // genreShown -1 = ANY GENRE
    int timeShown = myBar;                               // v0.25.0: a Time, or a PnordeMeter::Index
    bool onlyHearts = false, onlyMine = false;
    std::array<juce::TextButton, targetCount> targets;
    std::array<juce::TextButton, 3> tagButtons, moveButtons;
    juce::TextButton done, free, forAll, hearts, mine, showAll, songIn;
    juce::ComboBox genreBox, instrumentBox, timeBox;
    juce::Viewport view;
    Cards cards;
};
