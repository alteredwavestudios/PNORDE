// ============================================================================
// PnordeComposerLearn.inl - v0.12.0 COMPOSITION, page 5: LEARN
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   YOUR SONG (PnordeComposerMySong.inl): what your own chords do. It opens first.
//   PRACTICE (PnordeComposerPracticeSong.inl): play along with all your chords, slowly first (v0.25.3).
//   YOUR STRUM (PnordeComposerMyStrum.inl): how to play the strums of your song, moving (v0.16.0).
//   YOUR LINE (PnordeComposerLine.inl): how to play your melody or bass line, on a neck or keys (v0.21.0).
//   The other topics are EXAMPLES: a topic, a short list of ideas, and one idea at a time: a name, one sentence, and its
//   chords as pictures - in the user's own key, on any instrument, in the user's own
//   tuning. HEAR IT plays it, ADD puts it at the end of the progression.
//
// HOW TO CHANGE IT
//   * a new idea: one line in PnordeTheory::lessons() (Roman numerals; the test checks it).
//   * a new topic: PnordeTheory::Topic + topicName(); the tabs make themselves.
//   * a new instrument: PnordeChordDiagram::Instrument + learnPlayer() below.
// ============================================================================
std::array<juce::TextButton, PnordeTheory::topicCount> topicTabs;
juce::ComboBox learnOn;
juce::TextButton lessonPlay, lessonAdd, lessonUse;
int lesson = -1;                                         // index in PnordeTheory::lessons(), -1 = YOUR SONG or YOUR STRUM
std::vector<Chord> lessonChords;
std::vector<Voicing> lessonVoices;
std::string lessonKey;                                   // what the two above were made for

// Creates the controls of this page, once.
void makeLearnPage()
{
    makeMySong(); makeMyStrum(); makeLine(); makeDrill();
    for (int i = 0; i < PnordeTheory::topicCount; ++i)
        button(learnPage, topicTabs[static_cast<size_t>(i)], PnordeTheory::topicName(i), {}, [this, i] { stopLesson(); lesson = firstLesson(i); refreshLearnPage(); resized(); keepLearn(); });
    add(learnPage, learnOn); combos.push_back(&learnOn);
    learnOn.setTooltip("Show the shapes for this instrument, in your tuning.");
    learnOn.addItem("LIKE MY PLAYER", 100); learnOn.addSeparator();
    for (int i = 0; i < PnordeChordDiagram::instrumentCount; ++i) learnOn.addItem(PnordeChordDiagram::instrumentName(i), i + 1);
    learnOn.setSelectedId(100, juce::dontSendNotification);
    learnOn.onChange = [this] { stopLesson(); refreshLearnPage(); keepLearn(); };
    button(learnPage, lessonPlay, "HEAR IT", "Play these chords. Press again to stop.", [this] { playLesson(); });
    button(learnPage, lessonAdd, "ADD TO MY CHORDS", "Put these chords at the end of your progression.", [this] { putLesson(false); });
    button(learnPage, lessonUse, "START WITH THESE", "Your progression becomes these chords. UNDO brings the old one back.", [this] { putLesson(true); });
    tint(lessonPlay, palette.amber);
}
// Puts them where they belong.
void placeLearnPage()
{
    for (int i = 0; i < PnordeTheory::topicCount; ++i) topicTabs[static_cast<size_t>(i)].setBounds(337 + i * 62, 206, 60, 24);
    songTab.setBounds(28, 206, 73, 24); placeDrill(); placeMyStrum(); placeLine();
    learnOn.setBounds(774, 206, 120, 24);
    lessonPlay.setBounds(242, 584, 110, 26); lessonAdd.setBounds(358, 584, 150, 26); lessonUse.setBounds(514, 584, 150, 26);
}
// The idea that is open.
const PnordeTheory::Lesson& lessonNow() const { return PnordeTheory::lessons()[static_cast<size_t>(juce::jlimit(0, static_cast<int>(PnordeTheory::lessons().size()) - 1, lesson))]; }
// The first idea of a topic: a click on a topic opens it.
static int firstLesson(int topic) { const auto& all = PnordeTheory::lessons(); for (size_t i = 0; i < all.size(); ++i) if (all[i].topic == topic) return static_cast<int>(i); return 0; }
// Remember which lesson is open.
void keepLearn() { if (onMemory && !restoring) onMemory(memory()); repaint(); }
// The instrument the pictures are for.
int learnInstrument() const
{ const int id = learnOn.getSelectedId(); return id >= 1 && id <= PnordeChordDiagram::instrumentCount ? id - 1 : PnordeVoiceLeading::instrumentOf(result.valid ? result.performer : PnordeBand::piano); }
// The same as a player, for the voice leading.
PnordeVoiceLeading::Player learnPlayer() const
{
    const int on = learnInstrument();
    const int performers[] { PnordeBand::guitar, PnordeBand::piano, PnordeBand::ukulele, PnordeBand::banjo, PnordeBand::mandolin, PnordeBand::oud };
    return { performers[juce::jlimit(0, 5, on)], PnordeBand::Pop, setupOf(on), -1 };
}
// The tabs of your own song: the open one is teal.
void lightTab(juce::TextButton& tab, bool on)
{
    tab.setColour(juce::TextButton::buttonColourId, on ? palette.teal : palette.middle);
    tab.setColour(juce::TextButton::textColourOffId, on ? palette.teal.contrasting(1.0f) : palette.ink);
}
// Works out the chords of the lesson in the current key.
void refreshLearnPage()
{
    for (int i = 0; i < PnordeTheory::topicCount; ++i)
    {
        const bool on = lesson >= 0 && lessonNow().topic == i;
        topicTabs[static_cast<size_t>(i)].setColour(juce::TextButton::buttonColourId, on ? palette.lavender : palette.middle);
        topicTabs[static_cast<size_t>(i)].setColour(juce::TextButton::textColourOffId, on ? palette.lavender.contrasting(1.0f) : palette.ink);
    }
    lightTab(songTab, mySong()); lightTab(drillTab, myDrill()); lightTab(strumTab, myStrum()); lightTab(lineTab, myLine());
    if (page != learnPage) return;
    if (myLine()) refreshLine(); else showLineButtons();
    lessonAdd.setVisible(lesson >= 0); lessonUse.setVisible(lesson >= 0); learnOn.setVisible(!mySong() && !myLine());
    strumLessonOn.setVisible(false); strumSpeed.setVisible(false); practiceButton.setVisible(false); practiceSongButton.setVisible(false); practiceEvenButton.setVisible(false); practiceStillButton.setVisible(false); showPracticeSong(); lessonPlay.setVisible(!myLine() && !myDrill());
    for (auto* b : { &drillStart, &drillPairButton, &drillPlainButton, &drillClickButton }) b->setVisible(false);
    if (myLine()) return;
    if (myDrill()) { refreshDrill(); return; }
    if (myStrum()) { refreshMyStrum(); return; }
    if (mySong()) { lessonPlay.setEnabled(prog.size() > 1 && static_cast<int>(voices.size()) == prog.size()); return; }
    const auto who = learnPlayer();
    const std::string key = std::to_string(lesson) + "," + std::to_string(keyNow) + "," + std::to_string(scaleNow()) + "," + std::to_string(who.performer) + "," + std::to_string(who.setup);
    if (key != lessonKey)
    {
        lessonKey = key;
        lessonChords = PnordeTheory::lessonChords(lessonNow(), keyNow, scaleNow());
        lessonVoices.clear();
        if (lessonNow().topic == PnordeTheory::yourKey)
            for (const auto& c : lessonChords) lessonVoices.push_back(tileVoice(c, who));        // v0.15.0: the chords of a key as everybody learns them, root at the bottom
        else
        {
            PnordeProgression::Progression p;
            for (const auto& c : lessonChords) p.add(c, 4, 4);
            const auto ways_ = PnordeVoiceLeading::variations(p, who);
            if (!ways_.empty()) lessonVoices = ways_.front().chords;                             // the smoothest way
        }
    }
    lessonPlay.setEnabled(!lessonVoices.empty() || lessonChords.empty());
    lessonAdd.setEnabled(!lessonChords.empty()); lessonUse.setEnabled(!lessonChords.empty());
}
// ADD TO MY CHORDS, or START WITH THESE (instead = true).
void putLesson(bool instead)
{
    if (lessonChords.empty()) return;
    edit([&]
    {
        if (instead) { prog.clear(); mine = false; way.clear(); ownScale = -1; source = juce::String("LEARN: ") + lessonNow().name; }
        const int at = prog.size();
        for (const auto& c : lessonChords) if (prog.add(c, newBeats(), barBeats()) < 0) { say("No room for all of them: a progression holds 16 bars."); break; }
        selected = juce::jmin(at, prog.size() - 1);
    });
}
// HEAR IT: the chords of the lesson, or its scale up and down.
void playLesson()
{
    if (sounding == aLesson) { stopPlaying(); return; }
    if (mySong()) { playChange(); return; }
    if (myStrum()) { playStrum(); return; }
    if (!lessonChords.empty()) { playCards(lessonVoices, 2.0); return; }
    std::vector<Voicing> scale;
    for (int n : scaleRun()) { Voicing v; v.notes[0] = n; v.count = 1; scale.push_back(v); }
    playCards(scale, 0.5);
    cardStarts.clear();                                      // no cards to light up
}
// Stops HEAR IT.
void stopLesson() { if (sounding == aLesson || sounding == aRhythm || sounding == aLine || sounding == aDrill) stopPlaying(); }
// The scale up and down, for the YOUR KEY topic.
std::vector<int> scaleRun() const
{
    std::vector<int> up;
    for (int n = 48 + keyNow; n <= 60 + keyNow; ++n) if (keyNotes() >> PnordeTheory::pc(n) & 1) up.push_back(n);
    for (int i = static_cast<int>(up.size()) - 2; i >= 0; --i) up.push_back(up[static_cast<size_t>(i)]);
    return up;
}
// The lessons of the open topic.
std::vector<int> lessonRows() const
{
    std::vector<int> rows;
    const auto& all = PnordeTheory::lessons();
    for (size_t i = 0; i < all.size(); ++i) if (all[i].topic == lessonNow().topic) rows.push_back(static_cast<int>(i));
    return rows;
}
// One line of the list.
juce::Rectangle<float> lessonBounds(int row) const
{ const float h = juce::jmin(30.0f, 372.0f / static_cast<float>(juce::jmax(1, static_cast<int>(lessonRows().size())))); return { 28.0f, 240.0f + h * static_cast<float>(row), 200.0f, h - 3.0f }; }
// One chord card.
juce::Rectangle<float> cardBounds(int i) const
{
    const int n = juce::jmax(1, static_cast<int>(lessonChords.size())), rows = n > 6 ? 2 : 1, perRow = (n + rows - 1) / rows;
    const float w = juce::jmin(190.0f, 652.0f / static_cast<float>(perRow)), h = 274.0f / static_cast<float>(rows);
    return { 242.0f + w * static_cast<float>(i % perRow), 302.0f + h * static_cast<float>(i / perRow), w - 6.0f, h - 6.0f };
}
// What is under the mouse?
Spot learnSpot(juce::Point<float> p) const
{
    if (mySong()) return mySongSpot(p);
    if (myLine()) return myLineSpot(p);
    if (myStrum()) return myStrumSpot(p);
    if (myDrill()) return myDrillSpot(p);
    const auto rows = lessonRows();
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) if (lessonBounds(i).contains(p)) return { Spot::lessonRow, rows[static_cast<size_t>(i)], -1, {} };
    for (int i = 0; i < static_cast<int>(lessonChords.size()); ++i) if (cardBounds(i).contains(p)) return { Spot::card, i, -1, lessonChords[static_cast<size_t>(i)] };
    if (PnordeChordDiagram::isStringed(learnInstrument()))
        if (const int part = PnordeDiagramView::TuningBar::in(learnTuning(), learnInstrument()).at(p); part > 0) return { part == 1 ? Spot::tuningBox : Spot::capoBox, part, -1, {} };
    return {};
}
// Where the string tuning is shown.
static juce::Rectangle<float> learnTuning() { return { 684.0f, 586.0f, 210.0f, 22.0f }; }
// The tooltip for it.
juce::String learnTip(const Spot& s) const
{
    if (myLine()) return myLineTip(s);
    if (s.kind == Spot::drillCard) return myDrillTip(s);
    if (myStrum()) if (const auto t = myStrumTip(s); t.isNotEmpty()) return t;
    if (s.kind == Spot::card) return describe(s.chord) + "\nClick to hear it, or drag it into your progression.";
    if (s.kind == Spot::tuningBox) return "How the strings are tuned. Every shape adapts.";
    if (s.kind == Spot::capoBox) return "Put a capo on a fret.";
    return {};
}
// A click: choose a lesson, or hear one chord.
void learnDown(const Spot& s)
{
    if (mySong())
    {
        if (s.kind == Spot::lessonRow) { stopLesson(); select(s.index); }
        else if (s.kind == Spot::shape) hearBlock(s.index);
    }
    else if (myStrum()) myStrumDown(s);
    else if (myDrill()) myDrillDown(s);
    else if (myLine()) myLineDown(s);
    else if (s.kind == Spot::lessonRow) { stopLesson(); lesson = s.index; refreshLearnPage(); keepLearn(); }
    else if (s.kind == Spot::tuningBox || s.kind == Spot::capoBox) tuningMenu(learnTuning(), learnInstrument(), s.index);
    else if (s.kind == Spot::card) { drag.kind = Drag::cell; drag.index = 1000 + s.index; drag.chord = s.chord; }
}
// Plays one chord card.
void hearCard(int i) { if (juce::isPositiveAndBelow(i, static_cast<int>(lessonVoices.size()))) { playingCard = i; hearVoicing(lessonVoices[static_cast<size_t>(i)]); repaint(); } }

// List, title and cards.
void paintLearnPage(juce::Graphics& g)
{
    if (mySong()) { paintMySong(g); return; }
    if (myStrum()) { paintMyStrum(g); return; }
    if (myLine()) { paintMyLine(g); return; }
    if (myDrill()) { paintMyDrill(g); return; }
    const auto& all = PnordeTheory::lessons();
    const auto rows = lessonRows();
    for (int i = 0; i < static_cast<int>(rows.size()); ++i)
    {
        const auto& l = all[static_cast<size_t>(rows[static_cast<size_t>(i)])];
        const auto r = lessonBounds(i);
        const bool on = rows[static_cast<size_t>(i)] == lesson, hot = hover.kind == Spot::lessonRow && hover.index == rows[static_cast<size_t>(i)];
        const auto body = over(palette.lavender, on ? 0.55f : hot ? 0.30f : 0.10f);
        g.setColour(body); g.fillRect(r);
        if (on) { g.setColour(palette.lavender); g.fillRect(r.withWidth(4.0f)); }
        g.setColour(PnordeStyle::readableOn(body, palette.ink)); g.setFont(font(12, true));
        PnordeText::fitted(g, l.name, r.toNearestInt().withTrimmedLeft(10).withTrimmedRight(4), juce::Justification::centredLeft, 1, 0.6f);
    }
    const auto& l = lessonNow();
    g.setColour(palette.ink); g.setFont(font(19, true));
    PnordeText::fitted(g, l.name, 242, 236, 652, 24, juce::Justification::centredLeft, 1, 0.6f);
    g.setFont(font(12.5f, true)); g.setColour(PnordeStyle::readableOn(palette.paper, palette.lavender));
    const char* family[] { "", "   -   a major idea", "   -   a minor idea" };
    PnordeText::fitted(g, juce::String(l.topic == PnordeTheory::yourKey ? "" : "EXAMPLE, not your song:   ") + l.term + family[juce::jlimit(0, 2, l.mode)] + ", in " + keyName(keyNow), 242, 260, 652, 17, juce::Justification::centredLeft, 1, 0.6f);
    g.setColour(palette.ink); g.setFont(font(14));
    PnordeText::fitted(g, l.idea, 242, 277, 652, 21, juce::Justification::centredLeft, 1, 0.6f);
    if (lessonChords.empty()) paintScale(g, { 242.0f, 306.0f, 652.0f, 262.0f });
    for (int i = 0; i < static_cast<int>(lessonChords.size()); ++i) paintCard(g, i);
    if (PnordeChordDiagram::isStringed(learnInstrument()))
        PnordeDiagramView::paintTuningBar(g, PnordeDiagramView::TuningBar::in(learnTuning(), learnInstrument()), learnInstrument(), setupOf(learnInstrument()), diagramLook());
}
// One chord: name, role, picture, shared notes.
void paintCard(juce::Graphics& g, int i)
{
    const auto& c = lessonChords[static_cast<size_t>(i)];
    const auto r = cardBounds(i);
    const auto colour = roleColour(c);
    const bool lit = playingCard == i, hot = hover.kind == Spot::card && hover.index == i, tall = r.getHeight() > 200.0f;
    g.setColour(over(colour, lit ? 0.50f : hot ? 0.30f : 0.14f)); g.fillRect(r);
    g.setColour(colour); g.fillRect(r.withHeight(3.0f)); if (lit || hot) g.drawRect(r, 1.6f);
    auto body = r.reduced(6.0f, 4.0f).withTrimmedTop(3.0f);
    auto head = body.removeFromTop(tall ? 25.0f : 19.0f).toNearestInt();
    g.setColour(palette.ink); g.setFont(font(tall ? 19.0f : 14.0f, true));
    const int name = juce::jmin(int(widthOf(font(tall ? 19.0f : 14.0f, true), nameOf(c))) + 8, head.getWidth() * 2 / 3);
    PnordeText::fitted(g, nameOf(c), head.withWidth(name), juce::Justification::centredLeft, 1, 0.5f);
    g.setFont(font(tall ? 13.0f : 11.0f, true)); g.setColour(PnordeStyle::readableOn(palette.paper, colour));
    PnordeText::fitted(g, sideNameOf(c), head.withTrimmedLeft(name), juce::Justification::centredRight, 1, 0.5f);
    g.setColour(palette.ink.withAlpha(0.88f)); g.setFont(font(tall ? 12.0f : 10.5f));
    // v0.15.0: which shape this is. Without it an inversion looks like a wrong chord.
    const auto shape = tall && i < static_cast<int>(lessonVoices.size()) && lessonVoices[static_cast<size_t>(i)].count > 0 ? "   " + juce::String(PnordeShapeBook::nameOf(c, lessonVoices[static_cast<size_t>(i)])) : juce::String();
    PnordeText::fitted(g, juce::String(PnordeTheory::recipe(c)).replace(" ", "  ") + shape, body.removeFromBottom(tall ? 18.0f : 14.0f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
    if (tall)
    {   // how many notes the next chord keeps
        const int next = i + 1 < static_cast<int>(lessonChords.size()) ? i + 1 : 0, kept = PnordeTheory::sharedNotes(c, lessonChords[static_cast<size_t>(next)]);
        juce::String line = PnordeTheory::roleName(PnordeTheory::roleOf(c, keyNow, scaleNow()));
        if (next > 0) line << "   " << juce::String(kept) << (kept == 1 ? " note stays" : " notes stay");
        PnordeText::fitted(g, line, body.removeFromBottom(17.0f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
    }
    if (i >= static_cast<int>(lessonVoices.size())) return;
    const auto& v = lessonVoices[static_cast<size_t>(i)];
    const auto letters = namesOf(c);
    if (v.strings && v.board.valid) PnordeDiagramView::fretboard(g, body.withSizeKeepingCentre(body.getWidth(), PnordeSheetMusic::on() ? body.getHeight() : juce::jmin(body.getHeight(), 190.0f)), v.board, diagramLook(), 1.0f, nullptr, &letters);
    else PnordeDiagramView::keyboard(g, PnordeDiagramView::keysBox(body.reduced(0.0f, 2.0f), juce::jmax(58.0f, body.getWidth() * 0.55f)), v.notes.data(), v.count, diagramLook(), true, 1.0f, nullptr, &letters);
}
// The scale: twelve frets of the neck, or two octaves of keys, home marked.
void paintScale(juce::Graphics& g, juce::Rectangle<float> area)
{
    const int notes = keyNotes(), on = learnInstrument();
    juce::StringArray words, steps;
    const auto list = PnordeTheory::listNotes(notes, keyNow);
    for (size_t i = 0; i < list.size(); ++i)
    {
        words.add(rootText(list[i]));
        const int by = PnordeTheory::pc(list[(i + 1) % list.size()] - list[i]);
        steps.add(juce::String(by == 0 ? 12 : by));
    }
    g.setColour(palette.ink); g.setFont(font(15, true));
    PnordeText::fitted(g, juce::String(PnordeScales::names[scaleNow()]) + ":   " + words.joinIntoString("   "), area.removeFromTop(24.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.5f);
    g.setFont(font(12)); g.setColour(palette.ink.withAlpha(0.85f));
    PnordeText::fitted(g, "steps between them, in half steps (frets, keys):   " + steps.joinIntoString("  "), area.removeFromTop(20.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.5f);
    area.removeFromTop(6.0f);
    if (!PnordeChordDiagram::isStringed(on))
    {
        std::array<int, 24> keys {}; int n = 0;
        for (int m = 48; m < 84 && n < 24; ++m) if (notes >> PnordeTheory::pc(m) & 1) keys[static_cast<size_t>(n++)] = m;
        PnordeDiagramView::keyboard(g, area.withSizeKeepingCentre(area.getWidth(), 140.0f), keys.data(), n, diagramLook(), false, 1.0f, nullptr, nullptr, true);
        return;
    }
    const auto neck = PnordeChordDiagram::neck(on, setupOf(on));
    const int strings = neck.strings, frets = 12;
    const float left = area.getX() + 30.0f, w = (area.getWidth() - 34.0f) / static_cast<float>(frets + 1), gap = juce::jmin(34.0f, (area.getHeight() - 24.0f) / static_cast<float>(strings));
    const float bottom = area.getY() + gap * static_cast<float>(strings) - gap * 0.5f;
    // v0.19.0, left-handed: the same neck, seen in a mirror
    const auto turned = [area](juce::Rectangle<float> r) { return PnordeHandedness::left() ? r.withX(area.getX() + area.getRight() - r.getRight()) : r; };
    for (int f = 0; f <= frets; ++f)
    {
        const float x = left + w * static_cast<float>(f);
        g.setColour(palette.ink.withAlpha(f == 0 ? 0.9f : 0.30f)); g.fillRect(turned({ x + w - (f == 0 ? 2.0f : 0.5f), area.getY(), f == 0 ? 4.0f : 1.0f, gap * static_cast<float>(strings) }));
        g.setColour(palette.ink.withAlpha(f == 0 || f == 3 || f == 5 || f == 7 || f == 9 || f == 12 ? 0.9f : 0.45f)); g.setFont(PnordeFonts::mono(11.0f, f > 0));
        PnordeText::draw(g, f == 0 ? juce::String("open") : juce::String(f), turned({ x - 4.0f, area.getY() + gap * static_cast<float>(strings) + 3.0f, w + 8.0f, 14.0f }), juce::Justification::centred);
    }
    for (int s = 0; s < strings; ++s)
    {
        const float y = bottom - gap * static_cast<float>(s);
        g.setColour(palette.ink.withAlpha(0.40f)); g.fillRect(turned({ left, y - 0.5f, w * static_cast<float>(frets + 1), 1.2f }));
        g.setColour(PnordeStyle::readableOn(palette.paper, palette.coral)); g.setFont(font(13, true));
        PnordeText::draw(g, neck.name[static_cast<size_t>(s)], turned({ area.getX(), y - 9.0f, 26.0f, 18.0f }), juce::Justification::centred);
        for (int f = 0; f <= frets; ++f)
        {
            const int note = neck.open[static_cast<size_t>(s)] + f, pc = PnordeTheory::pc(note);
            if (!(notes >> pc & 1)) continue;
            const auto colour = pc == keyNow ? palette.amber : palette.teal;
            const float r = juce::jmin(13.0f, gap * 0.44f);
            const auto dot = turned(juce::Rectangle<float>(r * 2.0f, r * 2.0f).withCentre({ left + w * (static_cast<float>(f) + 0.5f), y }));
            g.setColour(colour); g.fillEllipse(dot);
            g.setColour(PnordeStyle::readableOn(colour, palette.ink)); g.setFont(font(juce::jmin(12.0f, r), true));
            PnordeText::draw(g, noteName(note, false), dot.expanded(3.0f, 0.0f).toNearestInt(), juce::Justification::centred);
        }
    }
}
