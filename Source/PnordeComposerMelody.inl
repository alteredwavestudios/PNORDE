// ============================================================================
// PnordeComposerMelody.inl - v0.15.0 COMPOSITION, page 4: MELODY (v0.21.0: or BASS LINE)
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   MAKE A    MELODY or BASS LINE. Both are one line of notes, and APPLY writes them into the same lanes: SEQ, PITCH,
//             OCTAVE, VELOCITY, GATE. A bass line is only thought up in another way, and it is much lower.
//   HEAR      CHORDS ONLY, BOTH (the CHORD lane plays the chords, SEQ and PITCH the line), or the line alone
//   picture   the line, and your chords as columns behind it. The colour of a note says what it is in its chord:
//             root, third, fifth ... Rest the mouse on one and it says what it does there, click it and you hear it.
//   MELODY    CHORD NOTES, TENSION, HOW MANY NOTES, COLOUR (what it likes to sit on), MOVES IN, SHAPE
//   BASS LINE HOW MANY NOTES, NOTE LENGTH, LEAD INTO CHORDS, IDEA (how it moves), LOWEST NOTE
//   ADVANCED  melody: above the chords, height, range, repeats, STAY IN THE SCALE. Bass: height, STAY IN THE SCALE
//   With CHORDS ONLY the page shows a line you could have: ADD THIS MELODY / BASS LINE takes it.
//
// HOW IT WORKS
//   `tune` (struct Tune, PnordeComposerPanel.inl) holds the wishes. readOptions() hands them to PnordeBand::generate(), which asks
//   PnordeMelody::make() or PnordeBassLines::write(). Melody and bass line each have a seed of their own: new chords keep the
//   wishes, NEW MELODY keeps the chords, and going to the bass line and back brings the same melody again. In a song from
//   before v0.15.0 `tune.on` is false and the melody it had stays, until you press NEW MELODY or move a control here.
//
// HOW TO CHANGE IT
//   how melodies are made           PnordeMelody.h
//   how bass lines are made         PnordeBassLines.h (ideas), PnordeBand.h writeBassLine() (into the lanes)
//   another control                 a value in Tune, a control here, tuneWishes() or bassWish(), and one line each
//                                   in tuneSettings() and tuneRestore() (that is how it is saved)
//   which six ideas have a button   ideaRow
//   the colours of the notes        degreeColour()
//
// BE CAREFUL
//   tuneSettings() writes a new setting only when it is not the usual one. So a song from before v0.21.0 is
//   saved letter by letter as it was, and still counts as "in your lanes".
// ============================================================================
// A button with a second, smaller line.
struct TwoLines final : juce::TextButton
{
    juce::String below;
    void paintButton(juce::Graphics& g, bool over, bool down) override
    {
        const auto body = findColour(juce::TextButton::buttonColourId), ink = findColour(juce::TextButton::textColourOffId);
        const auto shape = PnordeStyle::chamfer(getLocalBounds().toFloat().reduced(0.5f), 6.0f);
        g.setColour(body.interpolatedWith(ink, down ? 0.25f : over ? 0.12f : 0.0f)); g.fillPath(shape);
        g.setColour(ink.withAlpha(0.35f)); g.strokePath(shape, juce::PathStrokeType(1.0f));
        g.setColour(ink); g.setFont(PnordeFonts::ui(12.0f, true));
        PnordeText::fitted(g, getButtonText(), { 4, 2, getWidth() - 8, 17 }, juce::Justification::centred, 1, 0.7f);
        g.setColour(ink.withAlpha(0.8f)); g.setFont(PnordeFonts::ui(10.5f, false));
        PnordeText::fitted(g, below, { 4, 17, getWidth() - 8, 14 }, juce::Justification::centred, 1, 0.7f);
    }
};
juce::ComboBox mode;                                     // CHORDS ONLY / BOTH / MELODY ONLY. Never on screen: modeButtons show it
PnordeGeneratorToggle overLane { "OVER MY CHORD LANE" }; // MELODY ONLY: over the chords in the lane, not those of this window. Never shown: followButtons set it (v0.23.0)
std::array<juce::TextButton, 2> followButtons;           // FOLLOW: THIS WINDOW, MY CHORD LANE
PnordeBand::Result tunePreview;                          // CHORDS ONLY: the line you could have
std::vector<PnordeMelody::Note> tuneNotes;               // what the picture shows
struct TuneColumn { int start = 0, length = 16, block = -1, top = 0, root = 0; juce::String name; juce::Colour colour; Voicing voicing; };
std::vector<TuneColumn> tuneColumns;                     // the chords under it
std::array<juce::TextButton, 2> kindButtons;             // MELODY, BASS LINE
std::array<juce::TextButton, 3> modeButtons, movesButtons, lowButtons;
std::array<juce::TextButton, PnordeMelody::aboveCount> aboveButtons;
std::array<TwoLines, PnordeMelody::colourCount> colourButtons;
static constexpr int ideaRow[6] { PnordeBassLines::longNotes, PnordeBassLines::rootFive, PnordeBassLines::octaves, PnordeBassLines::walking, PnordeBassLines::threeThreeTwo, PnordeBassLines::likeTheStrum };
std::array<TwoLines, 6> ideaButtons;
juce::Slider tuneChordNotes, tuneTension, tuneBusy, tuneReach, tuneRepeats, lineBusy, lineLong, lineLead;
juce::ComboBox tuneShape, tuneHeight, lineHeight;
PnordeGeneratorToggle tuneStay { "STAY IN THE SCALE" }, fitGenre { "FIT TO GENRE" };      // fitGenre: v0.23.0, PnordeGenreFit.h
juce::TextButton addTune, moreIdeas, learnLine;
std::set<const juce::Component*> onlyMelody, onlyBass;   // which controls belong to one of the two
static constexpr int modeOrder[3] { PnordeBand::chordsOnly, PnordeBand::chordsAndMelody, PnordeBand::melodyOnly };
bool bassNow() const { return tune.kind == PnordeBand::bassLine; }
juce::String lineName() const { return bassNow() ? "BASS LINE" : "MELODY"; }

// Creates the controls of this page, once.
void makeMelodyPage()
{
    mode.addItem("CHORDS", PnordeBand::chordsOnly + 1); mode.addItem("MELODY", PnordeBand::melodyOnly + 1); mode.addItem("BOTH", PnordeBand::chordsAndMelody + 1);
    mode.setSelectedId(PnordeBand::chordsOnly + 1, juce::dontSendNotification);
    mode.onChange = [this] { changed(); };
    toggle(melodyPage, overLane, true, {});
    toggle(melodyPage, fitGenre, true, "Plays the line the way your GENRE does: short, long and ringing notes, soft ghost notes, and rolls if the genre has them. Rolls go into your RATCHET lane, if you added one.");
    fitGenre.onClick = [this] { edit([&] { tune.fit = fitGenre.getToggleState(); if (!bassNow()) tune.on = true; fitIdea(); }); };
    button(melodyPage, followButtons[0], "THIS WINDOW", {}, [this] { follow(false); });
    button(melodyPage, followButtons[1], "MY CHORD LANE", {}, [this] { follow(true); });
    tune.seed = newSeed();
    static const char* kindTips[2] { "A tune above your chords, for a voice, a lead, a guitar.", "A low line under your chords: roots, fifths, and the way from one chord to the next. It is written into the same lanes as a melody. Give this PNORDE a bass sound." };
    for (int i = 0; i < 2; ++i) button(melodyPage, kindButtons[static_cast<size_t>(i)], i == 0 ? "MELODY" : "BASS LINE", kindTips[i], [this, i] { setKind(i); });
    static const char* names[3] { "CHORDS ONLY", "BOTH", "MELODY ONLY" };
    static const char* tips[3] { "Only your chords. The picture below shows a line you could have.",
                                 "Both at once: the CHORD lane plays your chords on its own clock, SEQ and PITCH play the line. APPLY sets the CHORD lane to BOTH for you.",
                                 "Only this line is written. The chords decide its notes, but stay silent." };
    for (int i = 0; i < 3; ++i) button(melodyPage, modeButtons[static_cast<size_t>(i)], names[i], tips[i], [this, i] { setMode(modeOrder[i]); });
    const auto wish = [this](juce::Slider& s, int start, int from, juce::Colour colour, const char* tip, int Tune::* value, std::vector<std::pair<int, const char*>> say_)
    {
        add(melodyPage, s); dress(s, start, colour, tip); s.setRange(from, 100, 1); s.setValue(start, juce::dontSendNotification); words(s, std::move(say_));
        s.onDragStart = [this] { keepForUndo(); };
        s.onValueChange = [this, &s, value] { tune.*value = juce::roundToInt(s.getValue()); tune.on = true; changed(); };
    };
    wish(tuneChordNotes, tune.chordNotes, 60, palette.teal, "How many notes of the melody belong to the chord under them. 100 = all: calm and clear. Lower = more steps and clashes in between, and a freer line. Notes outside the chord still resolve.",
         &Tune::chordNotes, { { 60, "free" }, { 68, "singing" }, { 80, "close" }, { 92, "chord notes" }, { 100, "only them" } });
    wish(tuneTension, tune.tension, 0, palette.amber, "How often a note is held over into the next chord, clashes there on the strong beat, and steps down into it: preparation, suspension, resolution. 0 = never.",
         &Tune::tension, { { 0, "none" }, { 1, "a little" }, { 35, "some" }, { 65, "a lot" }, { 90, "every chord" } });
    wish(tuneBusy, tune.busy, 0, palette.lavender, "How many notes. Left: long ones, slow and wide. Right: a lot of small ones.",
         &Tune::busy, { { 0, "very few" }, { 20, "slow" }, { 40, "medium" }, { 65, "busy" }, { 85, "running" } });
    static const char* aboveTips[PnordeMelody::aboveCount] { "Wherever the line wants to go.", "On the strong beats the melody likes to be a third above the top note of the chord: close and warm, like a second singer.",
                                                             "On the strong beats the melody likes to be a sixth above the top note of the chord: open and sweet." };
    for (int i = 0; i < PnordeMelody::aboveCount; ++i)
        button(melodyPage, aboveButtons[static_cast<size_t>(i)], PnordeMelody::aboveName(i), aboveTips[i], [this, i] { edit([&] { tune.above = i; tune.on = true; }); });
    static const char* colourTips[PnordeMelody::colourCount] { "Thirds and sixths: the melody everybody can sing along with.", "Fourths and fifths: wide and clear, neither happy nor sad.", "The root of every chord, in every octave: sure of itself, easy to remember.",
        "Sevenths and ninths: soft, a little out of focus. The strong notes hang above the chord.", "Elevenths and thirteenths: weightless, as if it never lands.", "No favourites: any note that does not clash may stay." };
    for (int i = 0; i < PnordeMelody::colourCount; ++i)
    {
        auto& b = colourButtons[static_cast<size_t>(i)]; b.below = PnordeMelody::colourSays(i);
        button(melodyPage, b, PnordeMelody::colourName(i), colourTips[i], [this, i] { edit([&] { tune.colour = i; tune.on = true; }); });
    }
    static const char* movesTips[PnordeMelody::movesCount] { "Steps, and now and then a jump.", "From note to note in small steps: smooth, easy to sing.", "Fourths, sixths, octaves: bold and wide. After a jump it turns around." };
    for (int i = 0; i < PnordeMelody::movesCount; ++i) button(melodyPage, movesButtons[static_cast<size_t>(i)], PnordeMelody::movesName(i), movesTips[i], [this, i] { edit([&] { tune.moves = i; tune.on = true; }); });
    combo(melodyPage, tuneShape, "The curve of the whole melody: where it climbs and where it comes down.");
    for (int i = 0; i < PnordeMelody::shapeCount; ++i) tuneShape.addItem(PnordeMelody::shapeName(i), i + 1);
    tuneShape.setSelectedId(tune.shape + 1, juce::dontSendNotification);
    tuneShape.onChange = [this] { edit([&] { tune.shape = juce::jmax(0, tuneShape.getSelectedId() - 1); tune.on = true; }); };
    combo(melodyPage, tuneHeight, "Closer to the chords, or high above them.");
    tuneHeight.addItem("LOWER", 1); tuneHeight.addItem("JUST ABOVE", 2); tuneHeight.addItem("HIGHER", 3); tuneHeight.addItem("AN OCTAVE DOWN", 4); tuneHeight.setSelectedId(2, juce::dontSendNotification);
    tuneHeight.onChange = [this] { edit([&] { tune.height = tuneHeight.getSelectedId() == 4 ? -2 : tuneHeight.getSelectedId() - 2; tune.on = true; }); };
    toggle(melodyPage, tuneStay, false, "On: only notes of your SCALE. Off: the melody may also use a note that a chord brings along, such as the C# of A7 in C major. PNORDE's SCALE is then set to Chromatic, so that every note sounds as written.");
    tuneStay.onClick = [this] { edit([&] { tune.stay = tuneStay.getToggleState(); if (!bassNow()) tune.on = true; }); };
    wish(tuneReach, tune.reach, 0, palette.teal, "How far the melody goes up and down.", &Tune::reach, { { 0, "narrow" }, { 35, "medium" }, { 65, "wide" }, { 90, "very wide" } });
    wish(tuneRepeats, tune.repeats, 0, palette.amber, "How much later bars sound like the first one. Right: a short idea that comes again and again. Left: always something new.", &Tune::repeats, { { 0, "never" }, { 15, "a little" }, { 40, "some" }, { 70, "a lot" }, { 90, "always" } });
    // ---- the bass line
    const auto low = [this](juce::Slider& s, int start, juce::Colour colour, const char* tip, int Tune::* value, std::vector<std::pair<int, const char*>> say_)
    {
        add(melodyPage, s); dress(s, start, colour, tip); s.setValue(start, juce::dontSendNotification); words(s, std::move(say_));
        s.onDragStart = [this] { keepForUndo(); };
        s.onValueChange = [this, &s, value] { tune.*value = juce::roundToInt(s.getValue()); changed(); };
    };
    low(lineBusy, 50, palette.coral, "Left: only the notes that carry the chord. Right: more notes between them. 50 = the idea as it was written.", &Tune::bassBusy, { { 0, "very few" }, { 20, "fewer" }, { 45, "as meant" }, { 56, "more" }, { 80, "a lot" } });
    low(lineLong, 50, palette.amber, "How long the notes sound. 50 = the idea as it was written.", &Tune::bassLong, { { 0, "very short" }, { 20, "short" }, { 45, "as meant" }, { 56, "long" }, { 85, "joined" } });
    low(lineLead, 50, palette.lavender, "How often the last note before a new chord walks into it, from a step or a half step away. 50 = the idea as it was written.", &Tune::bassLead, { { 0, "never" }, { 15, "less" }, { 45, "as meant" }, { 56, "often" }, { 90, "always" } });
    static const char* ideaNames[6] { "ROOTS", "ROOT + FIFTH", "OCTAVES", "WALKING", "3 - 3 - 2", "LIKE THE STRUM" };
    static const char* ideaBelow[6] { "long and calm", "steady", "bouncy", "a note per beat", "off the beat", "locks to your chords" };
    for (int i = 0; i < 6; ++i)
    {
        auto& b = ideaButtons[static_cast<size_t>(i)]; b.below = ideaBelow[i];
        button(melodyPage, b, ideaNames[i], PnordeBassLines::idea(ideaRow[i]).say, [this, i] { setIdea(ideaRow[i]); });
    }
    static const char* lowNames[3] { "E  4 STRINGS", "B  5 STRINGS", "SYNTH" };
    static const char* lowTips[3] { "Down to the low E, like most bass guitars.", "Down to the low B, for a five-string bass.", "Down to C, for a synth. LEARN shows it on the keys." };
    for (int i = 0; i < 3; ++i) button(melodyPage, lowButtons[static_cast<size_t>(i)], lowNames[i], lowTips[i], [this, i] { edit([&] { tune.bassStrings = i; }); });
    button(melodyPage, moreIdeas, "MORE IDEAS", "All the ways a bass can move. The ones that suit your GENRE stand first.", [this] { showIdeas(); });
    combo(melodyPage, lineHeight, "AN OCTAVE UP: the same notes higher, so that small speakers can play them.");
    lineHeight.addItem("LOW", 1); lineHeight.addItem("AN OCTAVE UP", 2); lineHeight.setSelectedId(1, juce::dontSendNotification);
    lineHeight.onChange = [this] { edit([&] { tune.bassUp = lineHeight.getSelectedId() == 2; }); };
    button(melodyPage, learnLine, "LEARN TO PLAY IT", "Every note of this line on your instrument: which string, which fret, which finger. It moves while it plays, and you can slow it down.", [this] { openLineLesson(); });
    tint(learnLine, palette.amber);
    for (auto* c : std::initializer_list<juce::Component*> { &tuneChordNotes, &tuneTension, &tuneBusy, &tuneReach, &tuneRepeats, &tuneShape, &tuneHeight }) onlyMelody.insert(c);
    for (auto& b : aboveButtons) onlyMelody.insert(&b);
    for (auto& b : colourButtons) onlyMelody.insert(&b);
    for (auto& b : movesButtons) onlyMelody.insert(&b);
    for (auto* c : std::initializer_list<juce::Component*> { &lineBusy, &lineLong, &lineLead, &lineHeight, &moreIdeas }) onlyBass.insert(c);
    for (auto& b : ideaButtons) onlyBass.insert(&b);
    for (auto& b : lowButtons) onlyBass.insert(&b);
    button(melodyPage, addTune, "ADD THIS MELODY", "Your chords play, and this line plays with them. UNDO takes it away again.", [this] { setMode(PnordeBand::chordsAndMelody); if (sounding == nothing) playProgression(); });
    tint(addTune, palette.teal);
    onlyMore({ &tuneHeight, &tuneStay, &tuneReach, &tuneRepeats, &lineHeight, &aboveButtons[0], &aboveButtons[1], &aboveButtons[2] });
}
// Puts them where they belong. With ADVANCED open everything between the picture and the last row moves up.
void placeMelodyPage()
{
    kindButtons[0].setBounds(82, 206, 92, 26); kindButtons[1].setBounds(177, 206, 92, 26);
    modeButtons[0].setBounds(328, 206, 112, 26); modeButtons[1].setBounds(443, 206, 84, 26); modeButtons[2].setBounds(530, 206, 112, 26);
    followButtons[0].setBounds(396, (int) tuneArea().getBottom() + 3, 246, 22); followButtons[1].setBounds(648, (int) tuneArea().getBottom() + 3, 246, 22);
    if (page == melodyPage) reroll.setBounds(734, 206, 160, 26);
    addTune.setBounds(tuneArea().getSmallestIntegerContainer().withSizeKeepingCentre(230, 34).withY(static_cast<int>(tuneArea().getBottom()) - 42));      // low, where the picture has no melody
    const int up = tuneLift(), sliders = 494 - up, row = 540 - up;
    int x = 28;
    for (auto* list : { &tuneChordNotes, &tuneTension, &tuneBusy }) { list->setBounds(x, sliders, 280, 26); x += 293; }
    x = 28;
    for (auto* list : { &lineBusy, &lineLong, &lineLead }) { list->setBounds(x, sliders, 280, 26); x += 293; }
    for (int i = 0; i < 6; ++i) { const juce::Rectangle<int> r(28 + i * 145, row, 141, 34); colourButtons[static_cast<size_t>(i)].setBounds(r); ideaButtons[static_cast<size_t>(i)].setBounds(r); }
    for (int i = 0; i < PnordeMelody::aboveCount; ++i) aboveButtons[static_cast<size_t>(PnordeMelody::aboveCount - 1 - i)].setBounds(28 + i * 62, 550, 60, 26);      // SIXTHS first
    tuneHeight.setBounds(224, 550, 140, 26); lineHeight.setBounds(28, 550, 180, 26); tuneReach.setBounds(376, 550, 170, 26); tuneRepeats.setBounds(558, 550, 170, 26); tuneStay.setBounds(740, 551, 154, 24);
    // the last row
    movesButtons[PnordeMelody::inSteps].setBounds(92, 584, 62, 26); movesButtons[PnordeMelody::aMix].setBounds(156, 584, 62, 26); movesButtons[PnordeMelody::bigLeaps].setBounds(220, 584, 84, 26);
    tuneShape.setBounds(366, 584, 156, 26);
    lowButtons[0].setBounds(116, 584, 100, 26); lowButtons[1].setBounds(219, 584, 100, 26); lowButtons[2].setBounds(322, 584, 72, 26); moreIdeas.setBounds(404, 584, 200, 26);
    learnLine.setBounds(612, 584, 148, 26);
    fitGenre.setBounds(766, row - 20, 128, 19);
    if (page == melodyPage) moreButton.setBounds(766, 584, 128, 26);
}
// How far things move up while ADVANCED is open.
int tuneLift() const { return more(melodyPage) ? 46 : 0; }
// MELODY or BASS LINE. The notes in your lanes stay as they are until APPLY.
void setKind(int kind)
{
    if (tune.kind == kind) return;
    edit([&]
    {
        tune.kind = kind;
        if (kind == PnordeBand::bassLine && tune.bassIdea < 0) tune.bassIdea = PnordeBassLines::fitsFor(juce::jmax(0, genre.getSelectedId() - 1))[0];      // what suits the genre
    });
    setPage(page);
}
// v0.23.0 FIT TO GENRE: another genre brings the bass idea that suits it, unless the one you have suits it too.
void fitIdea()
{
    if (!tune.fit || !bassNow()) return;
    const auto best = PnordeBassLines::fitsFor(juce::jmax(0, genre.getSelectedId() - 1));
    if (std::find(best.begin(), best.end(), tune.bassIdea) == best.end()) { tune.bassIdea = best[0]; tune.bassSeed = 0; tune.bassTwist = 0; }
}
// Another way for the bass to move: first as it was written down, NEW BASS LINE finds more.
void setIdea(int idea) { edit([&] { tune.bassIdea = idea; tune.bassSeed = 0; tune.bassTwist = 0; }); }
void showIdeas()
{
    juce::PopupMenu menu;
    const auto fits = PnordeBassLines::fitsFor(juce::jmax(0, genre.getSelectedId() - 1));
    const auto put = [&](int i) { menu.addItem(1 + i, juce::String(PnordeBassLines::idea(i).name) + "    " + PnordeBassLines::idea(i).say, true, tune.bassIdea == i); };
    menu.addSectionHeader("SUITS " + genre.getText());
    for (int i : fits) put(i);
    menu.addSectionHeader("ALL OTHERS");
    for (int i = 0; i < PnordeBassLines::ideaCount; ++i) if (std::find(fits.begin(), fits.end(), i) == fits.end()) put(i);
    juce::Component::SafePointer<PnordeComposerPanel> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(moreIdeas), [safe](int id) { if (safe != nullptr && id > 0) safe->setIdea(id - 1); });
}
// CHORDS ONLY, CHORDS + MELODY, MELODY ONLY.
void setMode(int wanted)
{
    if (mode.getSelectedId() == wanted + 1) return;
    edit([&]
    {
        if (mode.getSelectedId() == PnordeBand::chordsOnly + 1 && !bassNow()) tune.on = true;              // a melody you start now is a new one
        mode.setSelectedId(wanted + 1, juce::dontSendNotification);
    });
}
// v0.23.0 FOLLOW. The CHORD lane keeps its chords, so then only the line is written.
void follow(bool lane)
{
    if (lane == overLaneNow()) return;
    edit([&]
    {
        overLane.setToggleState(lane, juce::dontSendNotification);
        if (!lane || mode.getSelectedId() == PnordeBand::melodyOnly + 1) return;
        if (mode.getSelectedId() == PnordeBand::chordsOnly + 1 && !bassNow()) tune.on = true;
        mode.setSelectedId(PnordeBand::melodyOnly + 1, juce::dontSendNotification);
    });
}
// "Am  F  C  G"
juce::String chordNames(bool lane) const
{
    juce::StringArray all;
    if (lane) { for (const auto& c : givenChords) if (c.count > 0) if (const auto n = laneNameOf(c.symbol); all.isEmpty() || all[all.size() - 1] != n) all.add(n); }
    else for (const auto& b : prog.blocks) all.add(nameOf(b.chord));
    if (all.size() > 8) { all.removeRange(7, all.size()); all.add("..."); }
    return all.joinIntoString("  ");
}
// NEW MELODY: other notes, the same chords and wishes.
void newMelody()
{
    const bool only = mode.getSelectedId() == PnordeBand::chordsOnly + 1;
    // Other dice can lead to the same tune. Then roll again, so the button always does something.
    const auto now = PnordeBand::melodyNotes(tuneResult());
    const auto same = [&now](const std::vector<PnordeMelody::Note>& other)
    { return now.size() == other.size() && std::equal(now.begin(), now.end(), other.begin(), [](const auto& a, const auto& b) { return a.start == b.start && a.length == b.length && a.pitch == b.pitch; }); };
    auto o = finalOptions;
    if (only) o.mode = PnordeBand::chordsAndMelody;
    o.tuneOn = true; o.fit = tune.fit; o.tune = tuneWishes(); o.lineKind = tune.kind; o.bass = bassWish();
    if (bassNow())
    {   // some ideas know only a few lines: then small changes make more
        for (int tries = 0; tries < 24; ++tries) { o.bass.seed = newSeed(); o.bass.twist = tries < 6 ? 0 : tries - 5; if (!same(PnordeBand::melodyNotes(PnordeBand::generate(o)))) break; }
        edit([&] { tune.bassSeed = o.bass.seed; tune.bassTwist = o.bass.twist; });
        if (only) say("Another idea. ADD THIS BASS LINE puts it under your chords.");
        return;
    }
    for (int tries = 0; tries < 8; ++tries) { o.tune.seed = newSeed(); if (!same(PnordeBand::melodyNotes(PnordeBand::generate(o)))) break; }
    edit([&] { tune.seed = o.tune.seed; tune.on = true; });
    if (only) say("Another idea. ADD THIS MELODY puts it on top of your chords.");
}
// The wishes for PnordeMelody::make().
PnordeMelody::Wishes tuneWishes() const
{
    PnordeMelody::Wishes w;
    w.chordNotes = tune.chordNotes; w.tension = tune.tension; w.busy = tune.busy; w.shape = tune.shape; w.above = tune.above; w.height = tune.height; w.borrow = !tune.stay; w.seed = tune.seed;
    w.colour = tune.colour; w.moves = tune.moves; w.reach = tune.reach; w.repeats = tune.repeats;
    return w;
}
// The same for PnordeBassLines::write().
PnordeBassLines::Wish bassWish() const
{
    static constexpr int lowest[3] { 28, 23, 24 };       // E, B, C
    PnordeBassLines::Wish w;
    w.idea = juce::jlimit(0, PnordeBassLines::ideaCount - 1, tune.bassIdea); w.seed = tune.bassSeed; w.twist = tune.bassTwist; w.busy = tune.bassBusy; w.length = tune.bassLong; w.lead = tune.bassLead;
    w.lowest = lowest[juce::jlimit(0, 2, tune.bassStrings)] + (tune.bassUp ? 12 : 0);
    return w;
}
// For the project. Songs without a new melody do not mention it at all.
void tuneSettings(juce::StringPairArray& m) const
{
    // v0.21.0: only what is not as usual, so that a song without it is saved as before
    const auto put = [&m](const char* key, int value, int usual) { if (value != usual) m.set(key, juce::String(value)); };
    put("tuneKind", tune.kind, 0); put("tuneColour", tune.colour, 0); put("tuneMoves", tune.moves, 0); put("tuneReach", tune.reach, 50); put("tuneRepeats", tune.repeats, 50);
    put("tuneBassIdea", tune.bassIdea, -1); put("tuneBassTwist", tune.bassTwist, 0); put("tuneBassBusy", tune.bassBusy, 50); put("tuneBassLong", tune.bassLong, 50); put("tuneBassLead", tune.bassLead, 50);
    put("tuneFit", tune.fit ? 1 : 0, tuneIsOffer() ? 1 : 0);      // v0.23.0: a song from before has no such line, and its melody stays as it is
    put("tuneBassStrings", tune.bassStrings, 0); put("tuneBassUp", tune.bassUp ? 1 : 0, 0);
    if (tune.bassSeed != 0) m.set("tuneBassSeed", juce::String(static_cast<juce::int64>(tune.bassSeed)));
    if (!tune.on && tune.stay) m.set("tuneStay", "1");
    if (!tune.on) return;
    const std::pair<const char*, int> list[] { { "tune", 1 }, { "tuneNotes", tune.chordNotes }, { "tuneTension", tune.tension }, { "tuneBusy", tune.busy }, { "tuneShape", tune.shape },
                                               { "tuneAbove", tune.above }, { "tuneHeight", tune.height }, { "tuneStay", tune.stay ? 1 : 0 } };
    for (const auto& [key, value] : list) m.set(key, juce::String(value));
    m.set("tuneSeed", juce::String(static_cast<juce::int64>(tune.seed)));
}
// The settings of the melody, back from what was saved.
void tuneRestore(const juce::StringPairArray& m)
{
    Tune t;
    const auto value = [&m](const char* key, int low, int high, int otherwise) { return m.containsKey(key) ? juce::jlimit(low, high, m[key].getIntValue()) : otherwise; };
    t.on = value("tune", 0, 1, 0) != 0;
    t.chordNotes = value("tuneNotes", 60, 100, t.chordNotes); t.tension = value("tuneTension", 0, 100, t.tension); t.busy = value("tuneBusy", 0, 100, t.busy);
    t.shape = value("tuneShape", 0, PnordeMelody::shapeCount - 1, t.shape); t.above = value("tuneAbove", 0, PnordeMelody::aboveCount - 1, t.above);
    t.height = value("tuneHeight", -2, 1, 0); t.stay = value("tuneStay", 0, 1, 0) != 0;
    if (m.containsKey("tuneSeed")) t.seed = static_cast<std::uint32_t>(m["tuneSeed"].getLargeIntValue()) | 1u;
    t.kind = value("tuneKind", 0, 1, 0); t.colour = value("tuneColour", 0, PnordeMelody::colourCount - 1, 0); t.moves = value("tuneMoves", 0, PnordeMelody::movesCount - 1, 0); t.reach = value("tuneReach", 0, 100, 50); t.repeats = value("tuneRepeats", 0, 100, 50);
    t.bassIdea = value("tuneBassIdea", 0, PnordeBassLines::ideaCount - 1, t.kind == PnordeBand::bassLine ? 0 : -1); t.bassTwist = value("tuneBassTwist", 0, 64, 0);
    t.bassBusy = value("tuneBassBusy", 0, 100, 50); t.bassLong = value("tuneBassLong", 0, 100, 50); t.bassLead = value("tuneBassLead", 0, 100, 50); t.bassStrings = value("tuneBassStrings", 0, 2, 0); t.bassUp = value("tuneBassUp", 0, 1, 0) != 0;
    if (m.containsKey("tuneBassSeed")) t.bassSeed = static_cast<std::uint32_t>(m["tuneBassSeed"].getLargeIntValue());
    t.fit = value("tuneFit", 0, 1, tuneIsOffer() ? 1 : 0) != 0;
    t.mode = mode.getSelectedId();
    showTune(t);
}
// The controls show these wishes (UNDO, opening a song).
void showTune(const Tune& t)
{
    tune = t;
    mode.setSelectedId(t.mode, juce::dontSendNotification);
    tuneChordNotes.setValue(t.chordNotes, juce::dontSendNotification); tuneTension.setValue(t.tension, juce::dontSendNotification); tuneBusy.setValue(t.busy, juce::dontSendNotification);
    tuneShape.setSelectedId(t.shape + 1, juce::dontSendNotification); tuneHeight.setSelectedId(t.height == -2 ? 4 : t.height + 2, juce::dontSendNotification); tuneStay.setToggleState(t.stay, juce::dontSendNotification); fitGenre.setToggleState(t.fit, juce::dontSendNotification);
    for (const auto& [slider, value] : std::initializer_list<std::pair<juce::Slider*, int>> { { &tuneReach, t.reach }, { &tuneRepeats, t.repeats }, { &lineBusy, t.bassBusy }, { &lineLong, t.bassLong }, { &lineLead, t.bassLead } }) slider->setValue(value, juce::dontSendNotification);
    lineHeight.setSelectedId(t.bassUp ? 2 : 1, juce::dontSendNotification);
}
Tune tuneNow() const { auto t = tune; t.mode = mode.getSelectedId(); return t; }
// Is the picture only an offer?
bool tuneIsOffer() const { return mode.getSelectedId() == PnordeBand::chordsOnly + 1; }
// What the page shows: your song, or (CHORDS ONLY) your song with the melody you could have.
const PnordeBand::Result& tuneResult() const { return tuneIsOffer() ? tunePreview : result; }
// Sixteenth notes in one beat of the strip.
int beatSteps() const { return juce::jmax(1, PnordeMeter::steps16(meterNow) / juce::jmax(1, barBeats())); }

// Called after every change.
void refreshMelodyPage()
{
    const bool here = page == melodyPage;
    if (here) showParts(melodyPage);
    const auto lit = [this](juce::TextButton& b, bool on, juce::Colour colour) { b.setColour(juce::TextButton::buttonColourId, on ? colour : palette.middle); b.setColour(juce::TextButton::textColourOffId, on ? colour.contrasting(1.0f) : palette.ink); };
    lit(kindButtons[0], !bassNow(), palette.amber); lit(kindButtons[1], bassNow(), palette.coral);
    for (int i = 0; i < PnordeMelody::colourCount; ++i) lit(colourButtons[static_cast<size_t>(i)], tune.colour == i, palette.pink);
    for (int i = 0; i < PnordeMelody::movesCount; ++i) lit(movesButtons[static_cast<size_t>(i)], tune.moves == i, palette.sage);
    bool inRow = false;
    for (int i = 0; i < 6; ++i) { const bool on = tune.bassIdea == ideaRow[i]; inRow = inRow || on; lit(ideaButtons[static_cast<size_t>(i)], on, palette.coral); }
    lit(moreIdeas, !inRow && tune.bassIdea >= 0, palette.coral); moreIdeas.setButtonText(inRow || tune.bassIdea < 0 ? juce::String("MORE IDEAS") : "MORE IDEAS:  " + juce::String(PnordeBassLines::idea(tune.bassIdea).name));
    for (int i = 0; i < 3; ++i) lit(lowButtons[static_cast<size_t>(i)], tune.bassStrings == i, palette.sage);
    modeButtons[2].setButtonText(bassNow() ? "BASS ONLY" : "MELODY ONLY");
    modeButtons[2].setTooltip(bassNow() ? "Only the bass line is written. When its chords are in your CHORD lane already, they play along. Other chords there rest."
                                        : "Only this line is written. The chords decide its notes, but stay silent."); addTune.setButtonText("ADD THIS " + lineName());
    tabs[melodyPage].setButtonText("4  " + lineName());
    if (here) { reroll.setButtonText("NEW " + lineName()); reroll.setTooltip("Another " + lineName().toLowerCase() + " on the same chords, with the same settings. UNDO brings the old one back."); }
    overLane.setVisible(false);
    for (int i = 0; i < 2; ++i)
    {   // v0.23.0 FOLLOW: which chords this line is made for, by name
        auto& b = followButtons[static_cast<size_t>(i)];
        const bool on = overLaneNow() == (i == 1), there = i == 0 ? !prog.empty() : !givenChords.empty();
        lit(b, on, palette.teal); b.setEnabled(there);
        b.setButtonText((i == 0 ? "THIS WINDOW:  " : "MY CHORD LANE:  ") + (there ? chordNames(i == 1) : juce::String(i == 0 ? "no chords yet" : "empty")));
        b.setTooltip(i == 0 ? "The line fits the chords you see above, in this window." : "The line fits the chords in your CHORD lane. They stay as they are and play along; APPLY writes only the line.");
    }
    for (int i = 0; i < 3; ++i)
    {
        const bool on = mode.getSelectedId() == modeOrder[i] + 1;
        modeButtons[static_cast<size_t>(i)].setColour(juce::TextButton::buttonColourId, on ? palette.teal : palette.middle);
        modeButtons[static_cast<size_t>(i)].setColour(juce::TextButton::textColourOffId, on ? palette.teal.contrasting(1.0f) : palette.ink);
    }
    for (int i = 0; i < PnordeMelody::aboveCount; ++i)
    {
        const bool on = tune.above == i;
        aboveButtons[static_cast<size_t>(i)].setColour(juce::TextButton::buttonColourId, on ? palette.lavender : palette.middle);
        aboveButtons[static_cast<size_t>(i)].setColour(juce::TextButton::textColourOffId, on ? palette.lavender.contrasting(1.0f) : palette.ink);
        aboveButtons[static_cast<size_t>(i)].setEnabled(tune.colour == PnordeMelody::sweet);      // the other colours know where they want to sit
    }
    addTune.setVisible(here && tuneIsOffer() && !prog.empty()); learnLine.setEnabled(!prog.empty() || overLaneNow());
    tuneNotes.clear(); tuneColumns.clear();
    if (!here) return;
    tunePreview = {};
    if (tuneIsOffer() && result.valid && !prog.empty())
    {
        auto o = finalOptions;
        o.mode = PnordeBand::chordsAndMelody; o.tuneOn = true; o.fit = tune.fit; o.tune = tuneWishes(); o.lineKind = tune.kind; o.bass = bassWish();
        tunePreview = PnordeBand::generate(o);
    }
    const auto& r = tuneResult();
    if (!r.valid) return;
    tuneNotes = PnordeBand::melodyNotes(r);
    if (overLaneNow())
    {
        for (size_t i = 0; i < r.chords.size() && static_cast<int>(i) * givenSteps < tuneLength(); ++i)
        {
            const auto& c = r.chords[i];
            if (c.count <= 0) continue;
            TuneColumn t; t.start = static_cast<int>(i) * givenSteps; t.length = givenSteps; t.name = laneNameOf(c.symbol); t.colour = palette.teal;
            t.root = c.root; t.voicing.notes = c.notes; t.voicing.count = c.count; t.top = *std::max_element(c.notes.begin(), c.notes.begin() + c.count);
            tuneColumns.push_back(t);
        }
        return;
    }
    for (int i = 0; i < prog.size() && i < static_cast<int>(voices.size()); ++i)
    {
        TuneColumn t; t.start = prog.startOf(i) * beatSteps(); t.length = prog.blocks[static_cast<size_t>(i)].beats * beatSteps(); t.block = i;
        t.voicing = voices[static_cast<size_t>(i)]; t.name = nameOf(chordAt(i)); t.colour = roleColour(chordAt(i)); t.root = chordAt(i).root; t.top = t.voicing.count > 0 ? t.voicing.top() : 60;
        tuneColumns.push_back(t);
    }
}

// ---- where things stand in the picture -----------------------------------------------------------------
juce::Rectangle<float> tuneArea() const { return { 28.0f, 238.0f, 866.0f, 216.0f - static_cast<float>(tuneLift()) }; }
// Sixteenths from the left edge to the right one.
int tuneLength() const { const auto& r = tuneResult(); return juce::jmax(16, r.valid ? juce::jmin(256, r.bars * r.barSteps) : 64); }
float tuneX(double sixteenth) const { const auto a = tuneArea(); return a.getX() + 30.0f + (a.getWidth() - 32.0f) * static_cast<float>(sixteenth / tuneLength()); }
// The lowest and the highest note of the picture (MIDI): the tops of the chords and the melody.
std::pair<int, int> tuneRange() const
{
    int low = 127, high = 0;
    if (!bassNow() || tuneNotes.empty()) for (const auto& c : tuneColumns) { low = juce::jmin(low, c.top - 4); high = juce::jmax(high, c.top); }
    for (const auto& n : tuneNotes) { low = juce::jmin(low, n.pitch / 10 - 1); high = juce::jmax(high, n.pitch / 10 + 1); }
    if (high < low) return { 60, 84 };
    while (high - low < 16) { ++high; if (high - low < 16) --low; }
    return { low, high + 1 };
}
float tuneRow() const { const auto [low, high] = tuneRange(); return (tuneArea().getHeight() - 24.0f) / static_cast<float>(high - low + 1); }
float tuneY(double midi) const { return tuneArea().getBottom() - 3.0f - tuneRow() * static_cast<float>(midi - tuneRange().first + 0.5); }
juce::Rectangle<float> tuneNoteBounds(int i) const
{
    const auto& n = tuneNotes[static_cast<size_t>(i)];
    const bool goesOn = i + 1 < static_cast<int>(tuneNotes.size()) && tuneNotes[static_cast<size_t>(i + 1)].held;
    const float x = tuneX(n.start), h = juce::jlimit(5.0f, 14.0f, tuneRow() * 0.95f);
    return { x, tuneY(n.pitch / 10.0) - h * 0.5f, juce::jmax(3.0f, tuneX(n.end()) - x - (goesOn ? 0.0f : 1.5f)), h };
}
// Which note PLAY is at (-1 = none).
int tuneNoteAt(double beat) const
{
    if (beat < 0.0 || tuneIsOffer()) return -1;
    const double at = beat * beatSteps();
    for (int i = 0; i < static_cast<int>(tuneNotes.size()); ++i) if (at >= tuneNotes[static_cast<size_t>(i)].start && at < tuneNotes[static_cast<size_t>(i)].end()) return i;
    return -1;
}
// The chord under a note.
const TuneColumn* columnUnder(int sixteenth) const { const TuneColumn* found = nullptr; for (const auto& c : tuneColumns) if (c.start <= sixteenth) found = &c; return found; }
// What is under the mouse?
Spot melodySpot(juce::Point<float> p) const
{
    if (tuneIsOffer() && addTune.getBounds().toFloat().contains(p)) return {};
    for (int i = 0; i < static_cast<int>(tuneNotes.size()); ++i) if (tuneNoteBounds(i).expanded(1.0f, 4.0f).contains(p)) return { Spot::tuneNote, i, -1, {} };
    if (tuneArea().contains(p) && p.x > tuneArea().getX() + 30.0f)
        for (size_t i = 0; i < tuneColumns.size(); ++i) if (p.x >= tuneX(tuneColumns[i].start) && p.x < tuneX(tuneColumns[i].start + tuneColumns[i].length)) return { Spot::tuneColumn, static_cast<int>(i), -1, {} };
    return {};
}
// "a sixth above the chord": how far a note is from the top note of its chord, in words.
static juce::String distanceWords(int semitones)
{
    static const char* names[12] { "an octave", "a half step", "a step", "a third", "a third", "a fourth", "a tritone", "a fifth", "a sixth", "a sixth", "a seventh", "a seventh" };
    if (semitones == 0) return "the same note as the top of the chord";
    return juce::String(names[std::abs(semitones) % 12]) + (std::abs(semitones) > 12 ? " and an octave" : "") + (semitones > 0 ? " above" : " below") + " the top of the chord";
}
juce::String tuneNoteName(int i) const
{
    const auto& n = tuneNotes[static_cast<size_t>(i)];
    const int midi = juce::roundToInt(n.pitch / 10.0), cents = (n.pitch - midi * 10) * 10;
    const auto* c = columnUnder(n.start);
    return (c != nullptr && c->block >= 0 ? noteOf(chordAt(c->block), midi) : noteName(midi, true)) + (cents == 0 ? juce::String() : (cents > 0 ? " +" : " ") + juce::String(cents) + " cents");
}
// The tooltip: what this note does, where it comes from and where it goes.
juce::String melodyTip(const Spot& s) const
{
    if (s.kind != Spot::tuneNote || !juce::isPositiveAndBelow(s.index, static_cast<int>(tuneNotes.size()))) return {};
    const auto& n = tuneNotes[static_cast<size_t>(s.index)];
    const auto* c = columnUnder(n.start);
    if (c == nullptr) return {};
    const int midi = juce::roundToInt(n.pitch / 10.0);
    juce::String text = tuneNoteName(s.index) + " over " + c->name + "  =  " + PnordeMelody::jobName(n.job);
    if (n.job == PnordeMelody::chordNote && c->block >= 0) text << " (" << PnordeTheory::degreeName(chordAt(c->block), midi) << ")";
    text << "\nIt " << PnordeMelody::jobSays(n.job) << ".";
    if (n.job == PnordeMelody::chordNote) text << "  " << distanceWords(midi - c->top).substring(0, 1).toUpperCase() << distanceWords(midi - c->top).substring(1) << ".";
    else if (s.index > 0 && s.index + 1 < static_cast<int>(tuneNotes.size())) text << "  " << tuneNoteName(s.index - 1) << "  ->  " << tuneNoteName(s.index) << "  ->  " << tuneNoteName(s.index + 1);
    return text + "\nClick to hear it on its chord.";
}
// A click: hear the note on its chord, or select the chord.
void melodyDown(const Spot& s)
{
    if (s.kind == Spot::tuneNote && juce::isPositiveAndBelow(s.index, static_cast<int>(tuneNotes.size())))
    {
        const auto& n = tuneNotes[static_cast<size_t>(s.index)];
        const auto* c = columnUnder(n.start);
        if (c == nullptr) return;
        auto v = c->voicing;
        if (v.count < static_cast<int>(v.notes.size())) v.notes[static_cast<size_t>(v.count++)] = juce::jlimit(0, 127, juce::roundToInt(n.pitch / 10.0));
        hearVoicing(v, 1.0);
    }
    else if (s.kind == Spot::tuneColumn && juce::isPositiveAndBelow(s.index, static_cast<int>(tuneColumns.size())) && tuneColumns[static_cast<size_t>(s.index)].block >= 0)
    { const int block = tuneColumns[static_cast<size_t>(s.index)].block; select(block); hearFrom(block); }
}

// ---- drawing it ------------------------------------------------------------------------------------------
// What a note is in its chord. The numbers are the order of the legend.
enum Degree { rootNote = 0, thirdNote, fifthNote, seventhNote, ninthNote, sixthNote, degreeKinds };
// What this note is in its chord: root, third, fifth ... It gives the note its colour.
static int degreeOf(const TuneColumn& c, int midi)
{
    int notes = 0;
    for (int v = 0; v < c.voicing.count; ++v) notes |= 1 << PnordeTheory::pc(c.voicing.notes[static_cast<size_t>(v)] - c.root);
    const auto has = [notes](int up) { return (notes >> up & 1) != 0; };
    switch (PnordeTheory::pc(midi - c.root))
    {
        case 0: return rootNote;
        case 3: return has(4) ? ninthNote : thirdNote;               // over a major chord it is a sharp 9
        case 4: return thirdNote;
        case 6: return has(7) || !has(6) ? ninthNote : fifthNote;    // sharp 11, or the fifth of a diminished chord
        case 7: return fifthNote;
        case 8: return has(8) && !has(7) ? fifthNote : sixthNote;
        case 9: return has(3) && has(6) && has(9) && !has(7) ? seventhNote : sixthNote;
        case 10: case 11: return seventhNote;
        default: return ninthNote;
    }
}
juce::Colour degreeColour(int degree) const
{
    const juce::Colour list[degreeKinds] { palette.coral, palette.amber, palette.teal, palette.lavender, palette.pink, palette.sage };
    return list[juce::jlimit(0, degreeKinds - 1, degree)];
}
// The number musicians write: 1, b3, 11. Empty where there is no chord.
static juce::String degreeText(const TuneColumn& c, int midi)
{
    static const char* names[12] { "1", "b9", "9", "b3", "3", "11", "b5", "5", "b6", "6", "b7", "7" };
    const int up = PnordeTheory::pc(midi - c.root), kind = degreeOf(c, midi);
    return up == 3 && kind == ninthNote ? "#9" : up == 6 && kind == ninthNote ? "#11" : up == 8 && kind == fifthNote ? "#5" : up == 9 && kind == seventhNote ? "bb7" : names[up];
}
// The whole page.
void paintMelodyPage(juce::Graphics& g)
{
    paintTune(g);
    paintTuneLegend(g);
    small(g, "MAKE A", 28, 206, 54, palette.ink); small(g, "HEAR", 288, 206, 40, palette.ink);
    const int up = tuneLift(), labels = 477 - up, row = 522 - up;
    if (bassNow())
    {
        small(g, "HOW MANY NOTES", 28, labels, 280, palette.coral, 18); small(g, "NOTE LENGTH", 321, labels, 280, palette.amber, 18); small(g, "LEAD INTO CHORDS", 614, labels, 280, palette.lavender, 18);
        small(g, "IDEA", 28, row, 60, palette.coral, 18); small(g, "LOWEST NOTE", 28, 584, 88, palette.ink);
        if (up > 0) small(g, "HEIGHT", 28, 533, 180, palette.teal, 17);
    }
    else
    {
        small(g, "CHORD NOTES", 28, labels, 280, palette.teal, 18); small(g, "TENSION", 321, labels, 280, palette.amber, 18); small(g, "HOW MANY NOTES", 614, labels, 280, palette.lavender, 18);
        small(g, "COLOUR", 28, row, 60, palette.pink, 18); small(g, "MOVES IN", 28, 584, 64, palette.ink); small(g, "SHAPE", 320, 584, 46, palette.ink);
        if (up > 0) { small(g, "ABOVE THE CHORDS", 28, 533, 190, palette.lavender, 17); small(g, "HEIGHT", 224, 533, 140, palette.teal, 17); small(g, "RANGE", 376, 533, 170, palette.teal, 17); small(g, "REPEATS ITSELF", 558, 533, 170, palette.amber, 17); }
    }
    g.setColour(palette.ink.withAlpha(0.75f)); g.setFont(font(12.0f));
    PnordeText::draw(g, bassNow() ? "how the bass moves" : "what the melody likes to sit on", 88, row, 300, 18, juce::Justification::centredLeft);
}
// The line under the title of the window, while this page is open: what matters most right now.
juce::String tuneRemark() const
{
    const auto& r = tuneResult();
    if (prog.empty() && !overLaneNow()) return "First you need chords: page 1, or GENERATE there.";
    if (!r.hasMelody) return "These chords leave no room for a " + lineName().toLowerCase() + " in this scale.";
    if (!tune.on && !bassNow() && !tuneIsOffer()) return "This melody was made by an earlier PNORDE and stays as it is. NEW MELODY, or any control here, writes a new one.";
    if (r.melody.scale != r.scale)
    {
        juce::StringArray borrowed;
        const auto& own = r.asked.scale;
        for (const auto& n : tuneNotes)
            if (std::none_of(own.begin(), own.end(), [&](int t) { return (r.key * 10 + t) % 120 == ((n.pitch % 120) + 120) % 120; }))
                if (const auto* c = columnUnder(n.start); c != nullptr) borrowed.addIfNotAlreadyThere(tuneNoteName(static_cast<int>(&n - tuneNotes.data())).retainCharacters("ABCDEFG#b" + utf8("\xe2\x99\xaf\xe2\x99\xad")) + " of " + c->name);
        if (borrowed.size() > 3) { borrowed.removeRange(3, borrowed.size()); borrowed.add("..."); }
        return "It uses " + borrowed.joinIntoString(", ") + ": not in your scale, so APPLY sets SCALE to Chromatic.  (ADVANCED: STAY IN THE SCALE)";
    }
    if (tuneIsOffer()) return "Only an idea so far: nothing is written until you add it. Every control here changes it.";
    return bassNow() ? "A low line for a bass sound. APPLY writes it into SEQ + PITCH, like a melody. Rest the mouse on a note to see what it does."
                     : "APPLY writes these notes into SEQ + PITCH. The colour says what a note is in its chord. Rest the mouse on one to see its job.";
}
// The colours of the notes.
void paintTuneLegend(juce::Graphics& g) const
{
    if (tuneNotes.empty()) return;
    static const char* names[degreeKinds] { "root", "third", "fifth", "seventh", "9 / 11", "6" };
    float x = 28.0f;
    const float y = tuneArea().getBottom() + 4.0f;
    const auto f = font(12.0f);
    for (int d = 0; d < degreeKinds; ++d)
    {
        const float w = widthOf(f, names[d]);
        g.setColour(degreeColour(d)); g.fillRect(x, y + 5.0f, 9.0f, 9.0f);
        g.setColour(palette.ink.withAlpha(0.9f)); g.setFont(f); PnordeText::draw(g, names[d], juce::Rectangle<float>(x + 14.0f, y, w + 4.0f, 18.0f), juce::Justification::centredLeft);
        x += w + 34.0f;
    }
    g.setColour(palette.teal); g.setFont(font(12.0f)); PnordeText::draw(g, "FOLLOW", juce::Rectangle<float>(342.0f, y, 52.0f, 20.0f), juce::Justification::centredLeft);      // v0.23.0
}
// The picture: columns of chords, the top line of the chords, the melody.
void paintTune(juce::Graphics& g) const
{
    const auto area = tuneArea();
    g.setColour(palette.middle.withAlpha(0.26f)); g.fillRect(area);
    if (tuneColumns.empty())
    {
        g.setColour(palette.ink.withAlpha(0.8f)); g.setFont(font(14, true));
        PnordeText::draw(g, "Your " + lineName().toLowerCase() + " goes here. Add chords on page 1 first.", area, juce::Justification::centred);
        return;
    }
    const auto [low, high] = tuneRange();
    const float h = tuneRow(), roof = area.getY() + 20.0f;
    const float dim = tuneIsOffer() ? 0.55f : 1.0f;
    const int scale = keyNotes();
    for (int n = low; n < high; ++n)
    {   // the notes of your key as faint stripes, home named
        const float y = tuneY(n);
        if (scale >> PnordeTheory::pc(n) & 1) { g.setColour(palette.ink.withAlpha(PnordeTheory::pc(n) == keyNow ? 0.12f : 0.04f)); g.fillRect(area.getX() + 30.0f, y - h * 0.5f, area.getWidth() - 32.0f, h); }
        if (PnordeTheory::pc(n) == keyNow || PnordeTheory::pc(n - keyNow) == 7) { g.setColour(palette.ink.withAlpha(0.75f)); g.setFont(font(10)); PnordeText::draw(g, noteName(n, true), juce::Rectangle<float>(area.getX() + 1.0f, y - 7.0f, 28.0f, 14.0f), juce::Justification::centred); }
    }
    const int barSteps = juce::jmax(1, tuneResult().barSteps), beat = beatSteps();
    for (int s = 0; s < tuneLength(); s += beat) if (s % barSteps != 0) { g.setColour(palette.ink.withAlpha(0.13f)); g.fillRect(tuneX(s) - 0.5f, roof, 1.0f, area.getBottom() - roof); }
    for (int s = 0; s <= tuneLength(); s += barSteps) { g.setColour(palette.ink.withAlpha(0.70f)); g.fillRect(juce::jmin(tuneX(s), area.getRight() - 1.0f) - 1.0f, roof, 2.0f, area.getBottom() - roof); }
    for (size_t i = 0; i < tuneColumns.size(); ++i)
    {
        const auto& c = tuneColumns[i];
        const float x = tuneX(c.start) + 1.0f, w = tuneX(c.start + c.length) - x - 1.0f;
        if (x >= area.getRight() - 2.0f) break;
        const bool here = c.block >= 0 && c.block == selected, lit = c.block >= 0 && c.block == playingBlock, hot = hover.kind == Spot::tuneColumn && hover.index == static_cast<int>(i);
        g.setColour(c.colour.withAlpha(lit ? 0.30f : here || hot ? 0.18f : 0.08f)); g.fillRect(x, roof, w, area.getBottom() - roof);
        g.setColour(c.colour); g.fillRect(x, roof - 2.0f, w, 2.0f);
        g.setColour(palette.ink); g.setFont(font(12.5f, true));
        PnordeText::fitted(g, c.name, juce::Rectangle<float>(x + 1.0f, area.getY() + 1.0f, w - 2.0f, 16.0f).toNearestInt(), juce::Justification::centred, 1, 0.5f);
        for (int v = 0; v < c.voicing.count; ++v)
        {   // the notes of the chord that fit in; the top one is the line the melody sits on
            const int note = c.voicing.notes[static_cast<size_t>(v)];
            if (note < low || note >= high) continue;
            const bool top = note == c.top;
            g.setColour(c.colour.withAlpha(top ? 0.75f : 0.35f)); g.fillRect(x + 1.0f, tuneY(note) - (top ? 1.5f : 1.0f), w - 2.0f, top ? 3.0f : 2.0f);
        }
    }
    const int n = static_cast<int>(tuneNotes.size());
    // preparation -> suspension -> resolution, as one bow
    for (int i = 1; i + 1 < n; ++i)
    {
        const auto& s = tuneNotes[static_cast<size_t>(i)];
        if (s.job != PnordeMelody::suspension && s.job != PnordeMelody::retardation) continue;
        const auto a = tuneNoteBounds(i - 1), b = tuneNoteBounds(i), c = tuneNoteBounds(i + 1);
        juce::Path bow; bow.startNewSubPath(a.getCentreX(), a.getY() - 2.0f);
        bow.quadraticTo(b.getX(), a.getY() - 13.0f, b.getCentreX(), b.getY() - 2.0f);
        g.setColour(palette.amber.withAlpha(0.85f * dim)); g.strokePath(bow, juce::PathStrokeType(1.6f));
        g.drawArrow({ b.getRight() - 1.0f, b.getCentreY(), c.getX() + juce::jmin(5.0f, c.getWidth() * 0.5f), c.getCentreY() }, 1.6f, 6.0f, 6.0f);
    }
    for (int i = 0; i < n; ++i)
    {
        const auto& t = tuneNotes[static_cast<size_t>(i)];
        const auto r = tuneNoteBounds(i);
        const bool hot = hover.kind == Spot::tuneNote && hover.index == i;
        const bool now = i == tuneNoteAt(playingBeat);
        const auto* chord = columnUnder(t.start);
        const int midi = juce::roundToInt(t.pitch / 10.0);
        const auto colour = chord != nullptr ? degreeColour(degreeOf(*chord, midi)) : palette.ink.withAlpha(0.6f);
        g.setColour(now ? colour.brighter(0.6f) : colour.withMultipliedAlpha(dim)); g.fillRoundedRectangle(r, 2.5f);
        if (hot || now) { g.setColour(palette.ink); g.drawRoundedRectangle(r.expanded(1.0f), 3.0f, 1.5f); }
        else { g.setColour(palette.paper.withAlpha(0.7f)); g.drawRoundedRectangle(r, 2.5f, 0.8f); }
        // Its name, and what it is in the chord, where there is room for it.
        if (r.getHeight() >= 8.0f && chord != nullptr)
        {
            const auto f = font(juce::jmin(11.0f, r.getHeight() + 0.5f), true);
            const auto name = tuneNoteName(i).retainCharacters("ABCDEFG" + utf8("\xe2\x99\xaf\xe2\x99\xad")), number = degreeText(*chord, midi);
            const float wide = widthOf(f, name), other = widthOf(f, number);
            g.setColour(PnordeStyle::readableOn(colour, palette.ink)); g.setFont(f);
            if (wide + 6.0f < r.getWidth()) PnordeText::draw(g, name, r.withTrimmedLeft(4.0f).expanded(0.0f, 2.0f), juce::Justification::centredLeft);
            if (wide + other + 16.0f < r.getWidth()) PnordeText::draw(g, number, r.withTrimmedRight(4.0f).expanded(0.0f, 2.0f), juce::Justification::centredRight);
        }
    }
}
