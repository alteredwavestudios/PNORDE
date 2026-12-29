// ============================================================================
// PnordeComposerLine.inl - v0.21.0 COMPOSITION, page 5 LEARN: the topic YOUR LINE
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   How to play your melody or your bass line, moving, on the instrument you choose:
//   top       the neck (or the keys). Bright = play it now, with the number of the finger. Ring = the next note; it closes
//             while the note comes nearer. Pale = the other notes of these two bars.
//   below     the same notes as TAB, or as notes when SHEET MUSIC is on (PnordeSheetMusic::on()), two bars at a time. A click on a note shows and plays it.
//   PRACTICE  THIS BAR, THIS CHANGE (over the next chord change) or WHOLE LINE: counts you in, starts at half speed and gets
//             faster round by round. A click on a speed counts you in at that speed, STEADY SPEED keeps it.
//   CHORDS TOO, CLICK, the tuning, another FINGERING, ONE OCTAVE DOWN (melodies), COPY TAB.
//   PLAY in the footer moves the picture, too, when the line belongs to the song it plays.
//
// WHERE THE LINE COMES FROM
//   Page 4 (result.line), or the notes that are in SEQ + PITCH now: when you made or changed them yourself, or with RHYTHM.
//   With the notes of the lanes come the chords of the CHORD lane (laneChords), not those of this window.
//
// HOW IT WORKS
//   refreshLine() makes `shownLine`: the notes in beats and, from PnordeFingering.h, where each one is played. lineTape()
//   writes the same notes on the tape. followLine() is told by playTimer where the music is and sets `lineBeat`; every
//   picture is a function of that one number, so picture and sound cannot drift apart.
//   A switch that is used while it plays changes the tape under the needle: renewLine().
//
// HOW TO CHANGE IT
//   what the lanes play     PnordeLaneLine.h
//   how the hand moves      PnordeFingering.h
//   the speeds              PnordePractice.h
//   where things stand      placeLine(), neckArea(), stripBox()
//
// BE CAREFUL
//   Everything saved here is written only when it is not as usual, and none of it changes the song (songNumber()).
// ============================================================================
juce::TextButton lineTab, lineFrom, lineBack, lineOnward, lineHear, linePractise, lineChordsToo, lineClickButton, lineTuningButton, lineWayButton, lineLow, lineCopy, lineMake, lineStayButton;
std::array<juce::TextButton, 3> lineParts;                // THIS BAR, THIS CHANGE, WHOLE LINE
std::array<juce::TextButton, PnordePractice::steps.size()> lineSpeeds;
juce::ComboBox lineOn;
bool lineTopic = false, lineDown = false, lineChords = true, lineClicks = false, lineLanes = false;
int lineSteady = 5;                                      // v0.25.2 STEADY SPEED (practiceEven): which of the speeds PRACTICE plays, 5 = 100 %
bool lineAsked = false;                                   // RHYTHM asked for the notes of the lanes, whatever they are
int lineMelodyOn = 0, lineBassOn = 0;                     // what is chosen in lineOn, for a melody and for a bass (0 = as usual)
int lineBassTuning = -1, lineWay = 0, linePart = 2;       // -1: like STRINGS on page 4
int lineChosen = 0;                                       // the note that is shown while nothing plays
double lineBeat = -1.0;                                   // where the music is, in beats of the line; -1 = nowhere
bool linePractising = false;
PnordePractice::Plan linePlan;
PnordePractice::Place linePlace;
double linePieceFrom = 0.0, linePieceTo = 4.0;            // what HEAR IT or PRACTICE goes round in

struct LineLesson
{
    std::string key;
    std::vector<PnordeFingering::Note> notes;
    std::vector<int> strength;
    std::vector<double> changes;                           // where a new chord begins
    PnordeFingering::Result way;
    PnordeFingering::Board board;
    double total = 4.0, bar = 4.0, count = 1.0;            // quarter notes: the whole line, one bar, one count (0.5 in 6/8)
    int meter = PnordeMeter::m44;                          // which time signature
    int instrument = 0;                                    // PnordeStringTunings::Instrument or PnordeFingering::bassGuitar
    int moved = 0;                                         // half steps, by OCTAVE DOWN (way.shift comes on top of it)
    bool low = false, lanes = false, laneChords = false;   // a bass line; from SEQ + PITCH; its chords from the CHORD lane
    PnordeHearLoop::Loop band;                             // those chords, once lineBand() has asked for them
    bool keys() const { return instrument == PnordeChordDiagram::piano; }
    int midi(int i) const { return way.midi[static_cast<size_t>(i)]; }
    int size() const { return static_cast<int>(notes.size()); }
    // The note that sounds at this beat, or -1; and the next one that comes.
    int at(double beat) const { for (int i = size(); --i >= 0;) if (notes[static_cast<size_t>(i)].start <= beat + 0.01) return beat < notes[static_cast<size_t>(i)].start + notes[static_cast<size_t>(i)].length ? i : -1; return -1; }
    int after(double beat) const { for (int i = 0; i < size(); ++i) if (notes[static_cast<size_t>(i)].start > beat + 0.01) return i; return size() > 0 ? 0 : -1; }
} shownLine;

// Makes the controls of this topic, once.
void makeLine()
{
    button(learnPage, lineTab, "YOUR LINE", "How to play your melody or your bass line: string, fret and finger for every note, moving while it plays.", [this] { openLineLesson(); });
    button(learnPage, lineFrom, "", "Show the line of page 4, or the notes that are in SEQ + PITCH now.", [this] { lineLanes = !lineLanes; lineChanged(true); });
    button(learnPage, lineBack, "<", "The bars before.", [this] { turnLine(-1); });
    button(learnPage, lineOnward, ">", "The next bars.", [this] { turnLine(1); });
    button(learnPage, lineHear, "HEAR IT", "Loops it at full speed.", [this] { if (sounding == aLine && !linePractising) stopPlaying(); else playLine(false); });
    button(learnPage, linePractise, "PRACTICE", "Counts you in, starts at half speed and gets faster, round by round.", [this] { if (sounding == aLine && linePractising) stopPlaying(); else playLine(true, practiceEven ? lineSteady : 0); });
    button(learnPage, lineChordsToo, "CHORDS TOO", "Hear the chords with it, or the line alone.", [this] { lineChords = !lineChords; lineChanged(false); });
    button(learnPage, lineClickButton, "CLICK", "A tick on every beat.", [this] { lineClicks = !lineClicks; lineChanged(false); });
    button(learnPage, lineTuningButton, "", "How your strings are tuned. The fingering adapts.", [this] { lineTuningMenu(); });
    button(learnPage, lineWayButton, "", "Another way to play the same notes.", [this] { lineWayMenu(); });
    button(learnPage, lineLow, "OCTAVE DOWN", "Play the melody one octave lower. Easier on most necks.", [this] { lineDown = !lineDown; lineChanged(true); });
    button(learnPage, lineCopy, "COPY TAB", "The whole line as TAB in plain letters. Paste it into a message or a document (a fixed-width font looks best).", [this] { copyTab(); });
    button(learnPage, lineMake, "MAKE A LINE", "Page 4 makes a melody or a bass line for your chords.", [this] { setPage(melodyPage); });
    button(learnPage, lineStayButton, "STEADY SPEED", "PRACTICE stays at one speed: the one that is lit. Off = it gets faster, round by round.",
           [this] { practiceEven = !practiceEven; const bool now_ = sounding == aLine && linePractising; if (practiceEven) lineSteady = now_ ? lineRound() : 5; if (now_) keepSpeed(); showLineButtons(); keepLearn(); });
    static const char* parts_[3] { "THIS BAR", "THIS CHANGE", "WHOLE LINE" };
    static const char* tips[3] { "Only the bar of the note you clicked.", "From half a bar before the next chord to half a bar after it: the hardest part.", "From the first note to the last." };
    for (int i = 0; i < 3; ++i) button(learnPage, lineParts[static_cast<size_t>(i)], parts_[i], tips[i], [this, i] { linePart = i; if (sounding == aLine) playLine(linePractising, lineRound()); showLineButtons(); keepLearn(); });
    for (size_t i = 0; i < lineSpeeds.size(); ++i)
        button(learnPage, lineSpeeds[i], juce::String(juce::roundToInt(PnordePractice::steps[i] * 100.0)) + " %", "Counts you in at this speed and goes on from there.", [this, i] { lineSteady = static_cast<int>(i); playLine(true, lineSteady); });
    add(learnPage, lineOn); combos.push_back(&lineOn);
    lineOn.setTooltip("Your instrument.");
    lineOn.addItem("BASS GUITAR", 1); lineOn.addItem("GUITAR", 2); lineOn.addItem("KEYS", 3); lineOn.addItem("UKULELE", 4); lineOn.addItem("BANJO", 5); lineOn.addItem("MANDOLIN", 6); lineOn.addItem("OUD", 7);
    lineOn.onChange = [this] { (shownLine.low ? lineBassOn : lineMelodyOn) = lineOn.getSelectedId(); lineChanged(true); };
    tint(lineHear, palette.amber); tint(lineMake, palette.amber); tint(lineCopy, palette.middle);
}
void placeLine()
{
    lineTab.setBounds(258, 206, 75, 24);
    lineFrom.setBounds(590, 236, 150, 22); lineOn.setBounds(744, 235, 150, 24);
    lineBack.setBounds(840, 433, 26, 20); lineOnward.setBounds(868, 433, 26, 20);
    for (int i = 0; i < 3; ++i) lineParts[static_cast<size_t>(i)].setBounds(i == 0 ? 112 : i == 1 ? 194 : 298, 546, i == 0 ? 78 : i == 1 ? 100 : 94, 24);
    for (size_t i = 0; i < lineSpeeds.size(); ++i) lineSpeeds[i].setBounds(412 + static_cast<int>(i) * 54, 546, 51, 24);
    lineStayButton.setBounds(742, 546, 152, 24);
    int x = 28;
    const auto next = [&x](juce::Component& c, int w) { c.setBounds(x, 578, w, 28); x += w + 6; };
    next(lineHear, 88); next(linePractise, 98); next(lineChordsToo, 108); next(lineClickButton, 64); next(lineTuningButton, 156); next(lineWayButton, 134); next(lineLow, 94); next(lineCopy, 82);
    lineMake.setBounds(361, 400, 200, 32);
}
bool myLine() const { return lesson < 0 && lineTopic && !drillTopic; }
static juce::Rectangle<float> neckArea() { return { 28.0f, 264.0f, 866.0f, 162.0f }; }
static juce::Rectangle<float> stripBox() { return { 28.0f, 430.0f, 866.0f, 110.0f }; }
static juce::Rectangle<float> stripNotes() { return stripBox().withTrimmedLeft(62.0f).withTrimmedRight(8.0f).withTrimmedTop(27.0f).withTrimmedBottom(27.0f); }
static constexpr double barsShown = 2.0;
float lineIn() const { return PnordeSheetMusic::on() || shownLine.keys() ? 16.0f : 9.0f; }      // so far behind its moment a note is drawn: a sharp needs room beside the bar line
juce::Colour lineColourNow() const { return shownLine.low ? palette.coral : palette.amber; }

// LEARN TO PLAY IT, on page 4 and in RHYTHM; and the tab YOUR LINE.
void openLineLesson(bool fromLanes = false)
{
    stopLesson(); lesson = -1; strumTopic = drillTopic = false; lineTopic = true; lineChosen = 0;
    if (fromLanes) lineLanes = lineAsked = true;
    else if (page == melodyPage) lineLanes = lineAsked = false;
    else if (tuneIsOffer() && lanesOffer()) lineLanes = true;                     // CHORDS ONLY: your own notes come before a line that is only offered
    if (page != learnPage) setPage(learnPage);
    if (sounding == theSong) playTimer.startTimerHz(60);                          // PLAY goes on, and the picture goes along
    refreshLearnPage(); resized(); keepLearn();
}
// Notes that this window did not write are in SEQ + PITCH.
bool lanesOffer() const { return laneNotes && (lineAsked || ownLine()); }

// ---- the lesson -------------------------------------------------------------------------------------
int lineInstrument(bool low) const
{
    const int chosen = low ? lineBassOn : lineMelodyOn;
    static constexpr int kinds[] { PnordeFingering::bassGuitar, PnordeChordDiagram::guitar, PnordeChordDiagram::piano, PnordeChordDiagram::ukulele, PnordeChordDiagram::banjo, PnordeChordDiagram::mandolin, PnordeChordDiagram::oud };
    if (chosen >= 1 && chosen <= 7) return kinds[chosen - 1];
    return low ? PnordeFingering::bassGuitar : PnordeVoiceLeading::instrumentOf(result.valid ? result.performer : PnordeBand::piano);
}
int lineTuningNow() const { return lineBassTuning >= 0 ? lineBassTuning : tune.bassStrings == 1 ? 1 : 0; }
// Where a new chord begins in a composition, in quarter notes.
static std::vector<double> changesOf(const PnordeBand::Result& r)
{ std::vector<double> at; const double slot = PnordeMidiExport::slotBeatsOf(r); for (size_t i = 1; i < r.chords.size(); ++i) if (!r.chords[i].held) at.push_back(static_cast<double>(i) * slot); return at; }
void refreshLine()
{
    LineLesson s;
    s.meter = meterNow; s.bar = PnordeMeter::barBeats(meterNow); s.count = quarters();
    // CHORDS ONLY: the line page 4 offers you, although it is not in your song yet
    const auto& song = tuneResult();
    const bool here = song.valid && song.hasMelody;
    if (lanesOffer() && (lineLanes || !here))
        if (auto l = laneNotes(); !l.notes.empty())
        {
            s.lanes = true; s.total = l.length; s.laneChords = l.chords && laneChords; s.changes = std::move(l.changes);
            s.meter = l.meter; s.bar = PnordeMeter::barBeats(l.meter); s.count = PnordeMeter::get(l.meter).unitBeats;
            for (const auto& n : l.notes) { s.notes.push_back({ n.start, n.length, n.note, n.written }); s.strength.push_back(n.velocity); }
        }
    if (!s.lanes && here)
    {
        for (const auto& n : PnordeMidiExport::renderMelody(song)) { s.notes.push_back({ n.start, n.length, n.note }); s.strength.push_back(n.velocity); }
        s.total = song.bars * song.barSteps / 4.0;
    }
    if (!s.laneChords) s.changes = changesOf(result);
    double middle = 0.0; for (const auto& n : s.notes) middle += n.midi;
    s.low = s.lanes ? !s.notes.empty() && middle / static_cast<double>(s.notes.size()) < 50.0 : song.lineKind == PnordeBand::bassLine;
    s.instrument = lineInstrument(s.low);
    const int setup = s.instrument == PnordeFingering::bassGuitar ? lineTuningNow() : setupOf(s.instrument);
    if (!s.keys()) s.board = PnordeFingering::board(s.instrument, setup);
    if (!s.low && lineDown)
    {   // one octave below where this instrument would play it
        s.moved = (s.keys() ? 0 : PnordeFingering::octavesToFit(s.notes, s.board)) - 12;
        for (auto& n : s.notes) n.midi += s.moved;
    }
    s.key = std::to_string(s.instrument) + "," + std::to_string(setup) + "," + std::to_string(lineWay) + "," + std::to_string(s.total) + "," + std::to_string(s.lanes) + "," + std::to_string(s.bar) + "," + std::to_string(s.count) + "," + std::to_string(keyNow) + ":";
    for (const auto& n : s.notes) s.key += std::to_string(n.midi) + "@" + std::to_string(n.start) + "+" + std::to_string(n.length) + " ";
    if (s.key == shownLine.key) s.way = std::move(shownLine.way);                                          // the same notes: the hand knows them already
    else s.way = s.keys() ? PnordeFingering::onKeys(s.notes, s.low) : PnordeFingering::onStrings(s.notes, s.board, lineWay, s.instrument == PnordeFingering::bassGuitar);
    shownLine = std::move(s);
    lineChosen = juce::jlimit(0, juce::jmax(0, shownLine.size() - 1), lineChosen);
    if (lineBeat >= 0.0 && sounding != aLine && !lineInSong()) lineBeat = -1.0;                                  // PLAY goes on, but not with this line
    showLineButtons();
}
// Which controls are needed now: a line on the keys has no strings to choose.
void showLineButtons()
{
    const bool here = page == learnPage && myLine(), some = here && shownLine.size() > 0, strings = some && !shownLine.keys(), bassGuitar = shownLine.instrument == PnordeFingering::bassGuitar;
    lightTab(lineTab, here);
    for (auto* c : std::initializer_list<juce::Component*> { &lineHear, &linePractise, &lineChordsToo, &lineClickButton, &lineOn, &lineStayButton }) c->setVisible(some);
    for (auto& b : lineParts) b.setVisible(some);
    for (auto& b : lineSpeeds) b.setVisible(some);
    lineTuningButton.setVisible(strings); lineWayButton.setVisible(strings); lineCopy.setVisible(strings);
    lineLow.setVisible(some && !shownLine.low); lineMake.setVisible(here && !some);
    lineFrom.setVisible(some && tuneResult().valid && tuneResult().hasMelody && lanesOffer());
    lineBack.setVisible(some && linePages() > 1); lineOnward.setVisible(some && linePages() > 1);
    if (!some) return;
    lineChordsToo.setEnabled(shownLine.laneChords || (result.valid && !result.chords.empty()));
    lineOn.setSelectedId([&] { for (int i = 1; i <= 7; ++i) if (instrumentFor(i) == shownLine.instrument) return i; return 1; }(), juce::dontSendNotification);
    lineFrom.setButtonText(shownLine.lanes ? "FROM: MY LANES" : "FROM: PAGE 4");
    lineTuningButton.setButtonText(bassGuitar ? PnordeFingering::bassTunings()[static_cast<size_t>(lineTuningNow())].name : [&] { const auto* t = PnordeStringTunings::tuning(shownLine.instrument, setupOf(shownLine.instrument)); return t != nullptr ? juce::String(t->name) + " TUNING" + (shownLine.board.capo > 0 ? ", CAPO " + juce::String(shownLine.board.capo) : juce::String()) : juce::String(); }());
    lineWayButton.setButtonText(PnordeFingering::wayName(lineWay));
    const bool plays = sounding == aLine;
    lineHear.setButtonText(plays && !linePractising ? "STOP" : "HEAR IT"); linePractise.setButtonText(plays && linePractising ? "STOP" : "PRACTICE");
    tint(linePractise, plays && linePractising ? palette.coral : palette.teal); tint(lineHear, plays && !linePractising ? palette.coral : palette.amber);
    tint(lineChordsToo, lineChords ? palette.teal : palette.middle); tint(lineClickButton, lineClicks ? palette.teal : palette.middle); tint(lineLow, lineDown ? palette.teal : palette.middle);
    tint(lineStayButton, practiceEven ? palette.teal : palette.middle);
    for (int i = 0; i < 3; ++i) tint(lineParts[static_cast<size_t>(i)], linePart == i ? palette.teal : palette.middle);
    for (size_t i = 0; i < lineSpeeds.size(); ++i) tint(lineSpeeds[i], (plays && linePractising ? lineRound() == static_cast<int>(i) : practiceEven && lineSteady == static_cast<int>(i)) ? palette.amber : palette.middle);
}
static int instrumentFor(int id)
{ static constexpr int kinds[] { PnordeFingering::bassGuitar, PnordeChordDiagram::guitar, PnordeChordDiagram::piano, PnordeChordDiagram::ukulele, PnordeChordDiagram::banjo, PnordeChordDiagram::mandolin, PnordeChordDiagram::oud }; return kinds[juce::jlimit(1, 7, id) - 1]; }
// A switch of this page was used. notes: other notes or another instrument.
void lineChanged(bool notes)
{
    if (notes) refreshLine();
    renewLine();
    showLineButtons(); keepLearn();
}
void lineTuningMenu()
{
    if (shownLine.instrument != PnordeFingering::bassGuitar) { tuningMenu(lineTuningButton.getBounds().toFloat(), shownLine.instrument, 1); return; }
    juce::PopupMenu menu;
    menu.addSectionHeader("YOUR BASS");
    const auto& all = PnordeFingering::bassTunings();
    for (size_t i = 0; i < all.size(); ++i) menu.addItem(static_cast<int>(i) + 1, all[i].name, true, static_cast<int>(i) == lineTuningNow());
    juce::Component::SafePointer<PnordeComposerPanel> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&lineTuningButton), [safe](int id) { if (safe != nullptr && id > 0) { safe->lineBassTuning = id - 1; safe->lineChanged(true); } });
}
void lineWayMenu()
{
    juce::PopupMenu menu;
    for (int i = 0; i < PnordeFingering::wayCount; ++i) menu.addItem(i + 1, juce::String(PnordeFingering::wayName(i)) + "   " + PnordeFingering::waySays(i), true, i == lineWay);
    juce::Component::SafePointer<PnordeComposerPanel> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&lineWayButton), [safe](int id) { if (safe != nullptr && id > 0) { safe->lineWay = id - 1; safe->lineChanged(true); } });
}
juce::String lineWords() const
{
    static const std::pair<int, const char*> words[] { { PnordeFingering::bassGuitar, "a bass guitar" }, { PnordeChordDiagram::guitar, "a guitar" }, { PnordeChordDiagram::piano, "keys" }, { PnordeChordDiagram::ukulele, "a ukulele" },
                                                       { PnordeChordDiagram::banjo, "a banjo" }, { PnordeChordDiagram::mandolin, "a mandolin" }, { PnordeChordDiagram::oud, "an oud" } };
    for (const auto& [kind, word] : words) if (kind == shownLine.instrument) return juce::String(shownLine.low ? "Your bass line, on " : "Your melody, on ") + word;
    return {};
}
juce::String lineTab_() const
{ return juce::String(PnordeFingering::tabText(shownLine.notes, shownLine.way.spots, shownLine.board, shownLine.bar, shownLine.total, (lineWords() + ", " + juce::String(juce::roundToInt(tempoNow())) + " BPM").toStdString(), shownLine.count)); }
void copyTab() { juce::SystemClipboard::copyTextToClipboard(lineTab_()); say("The TAB is copied. Paste it wherever you like."); }

// ---- hearing it ----------------------------------------------------------------------------------------
// The piece that goes round, in beats of the line.
void lineRange(double& from, double& to) const
{
    const auto& s = shownLine;
    from = 0.0; to = s.total;
    if (s.size() == 0) return;
    const double here = s.notes[static_cast<size_t>(juce::jlimit(0, s.size() - 1, lineChosen))].start;      // the note you clicked, or the one that sounded last
    if (linePart == 0) { from = std::floor(here / s.bar + 1.0e-6) * s.bar; to = juce::jmin(s.total, from + s.bar); }
    if (linePart == 1)
    {
        double change = -1.0;
        for (const double at : s.changes) if (at < s.total - 1.0e-6) { change = at; if (at > here + 1.0e-6) break; }      // the next one; after the last change: the last one
        if (change > 0.0) { from = juce::jmax(0.0, change - s.bar * 0.5); to = juce::jmin(s.total, change + s.bar * 0.5); }
    }
    // a piece without a single note would be silence: it begins earlier
    const auto strikes = [&] { return std::any_of(s.notes.begin(), s.notes.end(), [&](const auto& n) { return n.start >= from - 1.0e-6 && n.start < to - 0.01; }); };
    while (!strikes() && from > 1.0e-6) from = juce::jmax(0.0, from - s.bar);
    if (!strikes()) to = s.total;
}
// Does PLAY play the line you see? Then the picture goes along with it.
bool lineInSong() const { return sounding == theSong && page == learnPage && myLine() && shownLine.size() > 0 && !shownLine.lanes && result.hasMelody && result.mode != PnordeBand::chordsOnly; }
int lineRound() const { return linePlan.first + linePlace.round; }      // which of the speeds it is
// The chords under the line at this speed, from beat 0 on. Those of the CHORD lane are listened to once and kept.
PnordeHearLoop::Loop lineBand(double speed)
{
    if (!shownLine.laneChords) { if (!result.valid || result.chords.empty()) return {}; auto band = PnordeMidiExport::hearLoop(result, tempoNow() * speed, hands(), true, false); band.tidy(); return band; }
    if (shownLine.band.length <= 0.0) { shownLine.band = laneChords(shownLine.total); shownLine.band.length = shownLine.total; shownLine.band.tidy(); }
    return shownLine.band;
}
static constexpr int tick = 96;                                       // the note of CLICK and of the counting
// This piece at this speed, as a tape whose beats are already stretched.
PnordeHearLoop::Loop lineTape(double from, double to, double speed)
{
    const auto& s = shownLine;
    PnordeHearLoop::Loop tape;
    tape.length = (to - from) / speed; tape.barBeats = s.bar / speed;
    const int part = s.low ? PnordeHearLoop::bassPart : PnordeHearLoop::melodyPart;
    for (int i = 0; i < s.size(); ++i)
    {
        const auto& n = s.notes[static_cast<size_t>(i)];
        const double a = juce::jmax(n.start, from), b = juce::jmin(n.start + n.length, to);
        if (n.start < from - 1.0e-6 || b <= a + 0.01) continue;                                     // a note from before the piece is not struck here
        tape.add((a - from) / speed, true, s.midi(i), s.strength[static_cast<size_t>(i)], part); tape.add((b - from) / speed, false, s.midi(i), 0, part);
    }
    if (tape.events.empty()) return {};
    if (const auto band = lineChords ? lineBand(speed) : PnordeHearLoop::Loop {}; !band.events.empty())
    {
        const double round = juce::jmax(0.25, band.length);
        std::map<int, int> held; int chord = -1;
        tape.chords = band.chords;
        for (double at = 0.0; at < to - 1.0e-6; at += round)
            for (auto e : band.events)
            {
                const double beat = at + e.beat;
                if (beat < from - 1.0e-6) { if (e.code < 128) { if (e.on) held[e.code] = e.value; else held.erase(e.code); } else if (e.code == PnordeHearLoop::chordCode) chord = e.value; continue; }
                if (beat > to + 1.0e-6 || (e.on && beat > to - 0.01)) continue;
                e.beat = (beat - from) / speed; tape.events.push_back(e);
            }
        // chords that already sound when the piece begins
        if (chord >= 0) tape.add(0.0, true, PnordeHearLoop::chordCode, chord);
        for (const auto& [note, value] : held) { bool again = false; for (const auto& e : tape.events) again = again || (e.part == PnordeHearLoop::chordPart && e.code == note && e.on && e.beat < 0.05); if (!again) tape.add(0.0, true, note, value); }
        PnordePractice::closeAll(tape, tape.length);
    }
    if (lineClicks) for (int i = 0; i * s.count < to - from - 0.01; ++i)
    { const double beat = from + i * s.count, at = beat - from; const bool one = std::fmod(beat + 1.0e-6, s.bar) < 0.01; tape.add(at / speed, true, tick, one ? 104 : 66); tape.add(at / speed + 0.08, false, tick, 0); }
    return tape;
}
// The piece as a practice, from this speed on (0 = the slowest).
PnordePractice::Plan practicePlan(int first)
{
    const double from = linePieceFrom, to = linePieceTo;
    const int bars_ = juce::jmax(1, juce::roundToInt((to - from) / shownLine.bar));
    return PnordePractice::make([this, from, to](double speed) { return lineTape(from, to, speed); }, 1.0, bars_, shownLine.bar, juce::roundToInt(shownLine.bar / shownLine.count), tick, first);
}
// PLAY, or with practise: PRACTICE, beginning at round `first`.
void playLine(bool practise, int first = 0)
{
    double from = 0.0, to = 0.0;
    lineRange(from, to);
    if (sounding != nothing) stopPlaying();
    if (shownLine.size() == 0) return;
    linePieceFrom = from; linePieceTo = to; linePlace = {}; linePlan = {};
    if (practise)
    {
        linePlan = practicePlan(first);
        if (linePlan.empty()) return;
        linePlace.counting = 1; linePlace.speed = linePlan.rounds.front().speed;
        if (startTape(linePlan.tape, aLine)) { linePractising = true; if (practiceEven) keepSpeed(); }
    }
    else startTape(lineTape(from, to, 1.0), aLine);
    showLineButtons();
}
// Something changed while it plays: the same piece goes on, at the same place, with the new notes, chords or clicks.
void renewLine()
{
    if (sounding != aLine || machine == nullptr) return;
    if (shownLine.size() == 0) { stopPlaying(); return; }
    if (linePieceTo > shownLine.total + 1.0e-6) { playLine(linePractising, lineRound()); return; }      // the line is shorter now
    if (linePractising) { linePlan = practicePlan(linePlan.first); if (linePlan.empty()) stopPlaying(); else keepSpeed(); return; }
    auto tape = lineTape(linePieceFrom, linePieceTo, 1.0);
    if (tape.empty()) stopPlaying(); else machine->replace(std::move(tape));
}
// STEADY SPEED: this round comes again and again. Off: the rounds after it are there again.
void keepSpeed()
{
    if (machine == nullptr || linePlan.empty()) return;
    auto tape = linePlan.tape;
    if (practiceEven)
    {
        const auto& r = linePlan.rounds[static_cast<size_t>(juce::jlimit(0, static_cast<int>(linePlan.rounds.size()) - 1, linePlace.round))];
        const double end = r.start + r.length;
        tape.events.erase(std::remove_if(tape.events.begin(), tape.events.end(), [end](const auto& e) { return e.beat > end + 1.0e-6 || (e.on && e.beat > end - 1.0e-6 && e.code < 128); }), tape.events.end());
        tape.length = end; tape.loopStart = r.start;
    }
    machine->replace(std::move(tape));
}
// playTimer calls this while the line plays, and while PLAY plays the song it belongs to (lineInSong).
void followLine(double beat)
{
    const int pageBefore = linePage(), roundBefore = linePlace.round, countBefore = linePlace.counting;
    if (sounding == theSong) { linePieceFrom = 0.0; linePieceTo = shownLine.total; lineBeat = std::fmod(beat, juce::jmax(0.25, shownLine.total)); }
    else if (linePractising)
    {
        linePlace = PnordePractice::where(linePlan, beat);
        const double piece = juce::jmax(0.25, linePieceTo - linePieceFrom);
        lineBeat = linePlace.counting > 0 ? -1.0 : linePieceFrom + std::fmod(linePlace.beat, piece);
        if (roundBefore != linePlace.round || countBefore != linePlace.counting) { showLineButtons(); repaint(28, 234, 866, 30); }
    }
    else lineBeat = linePieceFrom + beat;
    if (const int now = shownLine.at(lineBeat); lineBeat >= 0.0 && now >= 0) lineChosen = now;
    if (pageBefore != linePage()) repaint(28, 234, 866, 306); else { repaint(neckArea().toNearestInt()); repaint(stripBox().toNearestInt()); }
}
// stopPlaying() calls this.
void lineStopped() { if (lineBeat < 0.0 && !linePractising) return; lineBeat = -1.0; linePractising = false; linePlace = {}; showLineButtons(); }
int linePages() const { return juce::jmax(1, static_cast<int>(std::ceil(shownLine.total / (shownLine.bar * barsShown) - 1.0e-6))); }
int linePage() const
{
    const double at = lineBeat >= 0.0 ? lineBeat : linePractising ? linePieceFrom : shownLine.size() > 0 ? shownLine.notes[static_cast<size_t>(juce::jlimit(0, shownLine.size() - 1, lineChosen))].start : 0.0;
    return juce::jlimit(0, linePages() - 1, static_cast<int>(at / (shownLine.bar * barsShown) + 1.0e-6));
}
void turnLine(int by)
{
    const int now = linePage();
    if (sounding == aLine || lineBeat >= 0.0) stopPlaying();
    const double from = juce::jlimit(0, linePages() - 1, now + by) * shownLine.bar * barsShown;
    for (int i = 0; i < shownLine.size(); ++i) if (shownLine.notes[static_cast<size_t>(i)].start >= from - 1.0e-6) { lineChosen = i; break; }
    repaint();
}

// ---- the mouse --------------------------------------------------------------------------------------------
float lineX(double beat) const
{ const auto r = stripNotes(); const double page_ = shownLine.bar * barsShown, from = linePage() * page_; return r.getX() + static_cast<float>((beat - from) / page_) * r.getWidth(); }
Spot myLineSpot(juce::Point<float> p) const
{
    if (!stripBox().contains(p)) return {};
    int best = -1; float nearest = 16.0f;
    const double page_ = shownLine.bar * barsShown, from = linePage() * page_;
    for (int i = 0; i < shownLine.size(); ++i)
        if (const double at = shownLine.notes[static_cast<size_t>(i)].start; at >= from - 1.0e-6 && at < from + page_ - 1.0e-6)
            if (const float d = std::abs(lineX(at) + lineIn() - p.x); d < nearest) { nearest = d; best = i; }
    return best < 0 ? Spot {} : Spot { Spot::lineNote, best, -1, {} };
}
void myLineDown(const Spot& s)
{
    if (s.kind != Spot::lineNote || !juce::isPositiveAndBelow(s.index, shownLine.size())) return;
    if (sounding != nothing) stopPlaying();
    lineChosen = s.index;
    const int note = shownLine.midi(s.index);
    if (onHear && hear.getToggleState()) onHear(&note, 1, 0.7);
    repaint();
}
juce::String myLineTip(const Spot& s) const
{
    if (s.kind != Spot::lineNote || !juce::isPositiveAndBelow(s.index, shownLine.size())) return {};
    const auto& p = shownLine.way.spots[static_cast<size_t>(s.index)];
    const juce::String name = rootText(PnordeTheory::pc(shownLine.midi(s.index)));
    static const char* fingers[] { "open string", "first finger", "middle finger", "ring finger", "little finger" };
    static const char* hand[] { "", "thumb", "first finger", "middle finger", "ring finger", "little finger" };
    if (shownLine.keys()) return name + ": " + hand[juce::jlimit(1, 5, p.finger)];
    if (p.string < 0) return name;
    return name + ": " + juce::String(shownLine.board.name[static_cast<size_t>(p.string)]) + " string, " + (p.fret == 0 ? juce::String("open") : "fret " + juce::String(p.fret) + ", " + fingers[juce::jlimit(1, 4, p.finger)]);
}

// ---- the pictures -------------------------------------------------------------------------------------------
void paintMyLine(juce::Graphics& g)
{
    const auto& s = shownLine;
    const auto colour = lineColourNow();
    g.setColour(palette.ink);
    if (s.size() == 0)
    {
        g.setFont(font(19, true)); PnordeText::draw(g, "No line yet", 28, 330, 866, 28, juce::Justification::centred);
        g.setFont(font(14)); PnordeText::draw(g, "Page 4 makes a melody or a bass line for your chords. Here you learn to play it.", 28, 362, 866, 22, juce::Justification::centred);
        return;
    }
    if (g.clipRegionIntersects({ 28, 234, 440, 30 }))
    {
        g.setFont(font(18, true));
        const auto title = lineWords();
        PnordeText::fitted(g, title, 28, 236, 300, 24, juce::Justification::centredLeft, 1, 0.6f);
        juce::String words;
        if (sounding == aLine && linePractising)
        {
            const auto speed = juce::String(juce::roundToInt(linePlace.speed * 100.0)) + " % = " + juce::String(juce::roundToInt(tempoNow() * linePlace.speed)) + " BPM";
            words = linePlace.counting > 0 ? "GET READY: " + juce::String(linePlace.counting) : "ROUND " + juce::String(lineRound() + 1) + " OF " + juce::String(static_cast<int>(PnordePractice::steps.size())) + ": " + speed;
        }
        else if (s.moved != 0 && s.way.shift > 0) words = "As low as it goes here";
        else if (const int up = s.moved + s.way.shift, octaves = std::abs(up) / 12; octaves > (s.moved != 0 ? 1 : 0)) words = juce::String(octaves) + (octaves > 1 ? " octaves " : " octave ") + (up > 0 ? "higher" : "lower") + ", to fit";
        g.setFont(font(12.5f, true)); g.setColour(PnordeStyle::readableOn(palette.paper, linePractising ? palette.amber : palette.teal));
        PnordeText::fitted(g, words, 300, 238, lineFrom.isVisible() ? 284 : 430, 22, juce::Justification::centredLeft, 1, 0.6f);
    }
    if (g.clipRegionIntersects(neckArea().toNearestInt())) { if (s.keys()) paintLineKeys(g, neckArea(), colour); else paintLineNeck(g, neckArea(), colour); }
    if (g.clipRegionIntersects(stripBox().toNearestInt())) paintLineStrip(g, colour);
    if (sounding == aLine && linePractising && linePlace.counting > 0)
    {
        const auto box = juce::Rectangle<float>(110.0f, 90.0f).withCentre(neckArea().getCentre());
        g.setColour(palette.paper.withAlpha(0.92f)); g.fillRect(box); g.setColour(palette.amber); g.drawRect(box, 2.0f);
        g.setColour(PnordeStyle::readableOn(palette.paper, palette.amber)); g.setFont(font(54.0f, true)); PnordeText::draw(g, juce::String(linePlace.counting), box, juce::Justification::centred);
    }
    g.setColour(PnordeStyle::readableOn(palette.paper, palette.teal)); g.setFont(font(13, true)); PnordeText::draw(g, "PRACTICE", 28, 546, 82, 24, juce::Justification::centredLeft);
}
// Now, next, and how near the next one is (0 = far, 1 = here).
struct LineMoment { int now = -1, next = -1; float near_ = 1.0f, glow = 1.0f; };
LineMoment lineMoment() const
{
    LineMoment m;
    const auto& s = shownLine;
    if (lineBeat < 0.0) { m.now = sounding == aLine ? -1 : lineChosen; m.next = sounding == aLine ? s.after(linePieceFrom - 0.02) : lineChosen + 1 < s.size() ? lineChosen + 1 : -1; return m; }
    m.now = s.at(lineBeat); m.next = s.after(lineBeat);
    if (m.next >= 0 && s.notes[static_cast<size_t>(m.next)].start >= linePieceTo - 0.01) m.next = s.after(linePieceFrom - 0.02);
    if (m.next >= 0) { double wait = s.notes[static_cast<size_t>(m.next)].start - lineBeat; if (wait < 0.0) wait += linePieceTo - linePieceFrom; m.near_ = juce::jlimit(0.0f, 1.0f, 1.0f - static_cast<float>(wait)); }
    if (m.now >= 0) m.glow = juce::jlimit(0.45f, 1.0f, 1.0f - 0.55f * static_cast<float>((lineBeat - s.notes[static_cast<size_t>(m.now)].start) / juce::jmax(0.2, s.notes[static_cast<size_t>(m.now)].length)));
    return m;
}
void paintBead(juce::Graphics& g, juce::Point<float> at, float r, juce::Colour colour, const juce::String& text, float glow) const
{
    for (int k = 3; k >= 1; --k) { g.setColour(colour.withAlpha(0.13f * glow)); g.fillEllipse(juce::Rectangle<float>(1.0f, 1.0f).withSizeKeepingCentre((r + 5.0f * static_cast<float>(k)) * 2.0f, (r + 5.0f * static_cast<float>(k)) * 2.0f).withCentre(at)); }
    const auto ball = juce::Rectangle<float>(r * 2.0f, r * 2.0f).withCentre(at);
    g.setColour(colour); g.fillEllipse(ball); g.setColour(palette.ink); g.drawEllipse(ball, 1.8f);
    g.setColour(PnordeStyle::readableOn(colour, palette.ink)); g.setFont(PnordeFonts::mono(juce::jmin(18.0f, r * 1.25f), true)); PnordeText::draw(g, text, ball.expanded(6.0f, 0.0f), juce::Justification::centred);
}
void paintRing(juce::Graphics& g, juce::Point<float> at, float r, juce::Colour colour, const juce::String& text, float near_) const
{
    const float wide = r + 9.0f * (1.0f - near_);                                 // it closes while the note comes nearer
    juce::Path ring, dashed; ring.addEllipse(juce::Rectangle<float>(wide * 2.0f, wide * 2.0f).withCentre(at));
    const float dashes[] { 5.0f, 3.5f }; juce::PathStrokeType(2.0f).createDashedStroke(dashed, ring, dashes, 2);
    g.setColour(palette.paper.withAlpha(0.75f)); g.fillEllipse(juce::Rectangle<float>(r * 2.0f, r * 2.0f).withCentre(at));
    g.setColour(PnordeStyle::readableOn(palette.paper, colour)); g.fillPath(dashed);
    g.setFont(PnordeFonts::mono(juce::jmin(16.0f, r * 1.15f), true)); PnordeText::draw(g, text, juce::Rectangle<float>(r * 2.0f + 12.0f, r * 2.0f).withCentre(at), juce::Justification::centred);
}
// The neck with every note of this part of the line, and the next ones brighter.
void paintLineNeck(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour)
{
    const auto& s = shownLine; const auto& b = s.board;
    const auto order = PnordeFingering::fromTop(b);
    const auto m = lineMoment();
    int first = 99, last = 0;
    for (const auto& p : s.way.spots) if (p.fret > 0) { first = juce::jmin(first, p.fret); last = juce::jmax(last, p.fret); }
    first = first > 90 || first <= 3 ? 1 : first - 1; last = juce::jmin(b.frets, juce::jmax(last, first + 4));
    const auto box = area.withTrimmedLeft(34.0f).withTrimmedBottom(18.0f).withTrimmedRight(4.0f).withTrimmedTop(4.0f);
    const auto wood = box.withTrimmedLeft(28.0f);
    const float w = wood.getWidth() / static_cast<float>(last - first + 1), gap = box.getHeight() / static_cast<float>(juce::jmax(1, b.strings));
    const auto turned = [area](juce::Rectangle<float> r) { return PnordeHandedness::left() ? r.withX(area.getX() + area.getRight() - r.getRight()) : r; };
    const auto xOf = [&](int fret) { const float x = fret == 0 ? box.getX() + 13.0f : wood.getX() + w * (static_cast<float>(fret - first) + 0.5f); return PnordeHandedness::left() ? area.getX() + area.getRight() - x : x; };
    const auto yOf = [&](int string) { for (size_t i = 0; i < order.size(); ++i) if (order[i] == string) return box.getY() + gap * (static_cast<float>(i) + 0.5f); return box.getY(); };
    g.setColour(over(palette.ink, 0.055f)); g.fillRect(turned(wood));
    static constexpr int dots[] { 3, 5, 7, 9, 12, 15, 17, 19, 21, 24 };
    for (int f = first; f <= last; ++f)
    {
        const float x = wood.getX() + w * static_cast<float>(f - first);
        const int real = f + b.capo;                                   // the numbers count from the capo, the dots are in the wood
        const bool marked = std::find(std::begin(dots), std::end(dots), real) != std::end(dots);
        g.setColour(palette.ink.withAlpha(f == 1 ? 0.92f : 0.34f)); g.fillRect(turned({ x - (f == 1 ? 4.0f : 0.8f), box.getY(), f == 1 ? 5.0f : 1.6f, box.getHeight() }));
        if (marked && b.strings > 1) { g.setColour(palette.ink.withAlpha(0.16f)); const float r = 5.0f, c = x + w * 0.5f, y = box.getCentreY(); if (real == 12 || real == 24) for (float d : { -gap, gap }) g.fillEllipse(turned({ c - r, y + d - r, r * 2.0f, r * 2.0f })); else g.fillEllipse(turned({ c - r, y - r, r * 2.0f, r * 2.0f })); }
        g.setColour(palette.ink.withAlpha(marked ? 0.95f : 0.60f)); g.setFont(PnordeFonts::mono(12.0f, marked)); PnordeText::draw(g, juce::String(f), turned({ x, box.getBottom() + 2.0f, w, 15.0f }), juce::Justification::centred);
    }
    g.setColour(palette.ink.withAlpha(0.34f)); g.fillRect(turned({ wood.getRight() - 1.6f, box.getY(), 1.6f, box.getHeight() }));
    const int struck = m.now >= 0 ? s.way.spots[static_cast<size_t>(m.now)].string : -1;
    for (size_t i = 0; i < order.size(); ++i)
    {
        const int string = order[i]; const float y = yOf(string), thick = 1.0f + 0.55f * static_cast<float>(i);
        const bool on = string == struck;
        if (on)
        {   // it shakes while it sounds
            g.setColour(colour.withAlpha(0.30f * m.glow)); g.fillRect(turned({ box.getX(), y - 5.0f, box.getWidth(), 10.0f }));
        }
        g.setColour(on ? PnordeStyle::readableOn(palette.paper, colour) : palette.ink.withAlpha(0.55f)); g.fillRect(turned({ box.getX() + 26.0f, y - thick * 0.5f, box.getWidth() - 26.0f, thick }));
        g.setFont(font(14, true)); g.setColour(on ? PnordeStyle::readableOn(palette.paper, colour) : palette.ink.withAlpha(0.85f)); PnordeText::draw(g, b.name[static_cast<size_t>(string)], turned({ area.getX(), y - 10.0f, 30.0f, 20.0f }), juce::Justification::centred);
    }
    const float r = juce::jlimit(8.0f, 17.0f, juce::jmin(gap * 0.52f, w * 0.40f));
    // the other notes of these bars
    const double page_ = s.bar * barsShown, from = linePage() * page_;
    for (int i = 0; i < s.size(); ++i)
    {
        const auto& p = s.way.spots[static_cast<size_t>(i)];
        if (p.string < 0 || s.notes[static_cast<size_t>(i)].start < from - 1.0e-6 || s.notes[static_cast<size_t>(i)].start >= from + page_) continue;
        const auto dot = juce::Rectangle<float>(r * 1.25f, r * 1.25f).withCentre({ xOf(p.fret), yOf(p.string) });
        g.setColour(over(palette.ink, 0.20f)); g.fillEllipse(dot); g.setColour(palette.ink.withAlpha(0.40f)); g.drawEllipse(dot, 1.0f);
    }
    const auto name = [&](int i) { return rootText(PnordeTheory::pc(s.midi(i))); };
    if (m.next >= 0 && m.next != m.now)
        if (const auto& p = s.way.spots[static_cast<size_t>(m.next)]; p.string >= 0)
        {
            const bool same = m.now >= 0 && s.way.spots[static_cast<size_t>(m.now)].string == p.string && s.way.spots[static_cast<size_t>(m.now)].fret == p.fret;
            const juce::Point<float> at(xOf(p.fret), yOf(p.string));
            if (!same)
            {
                paintRing(g, at, r * 0.92f, palette.teal, p.fret == 0 ? "0" : juce::String(p.finger), m.near_);
                g.setFont(font(12, true)); g.setColour(PnordeStyle::readableOn(palette.paper, palette.teal));
                const bool room = at.x + r + 80.0f < area.getRight();
                PnordeText::draw(g, "NEXT: " + name(m.next), juce::Rectangle<float>(room ? at.x + r + 8.0f : at.x - r - 78.0f, at.y - 17.0f, 70.0f, 15.0f), room ? juce::Justification::centredLeft : juce::Justification::centredRight);
            }
        }
    if (m.now >= 0)
        if (const auto& p = s.way.spots[static_cast<size_t>(m.now)]; p.string >= 0)
        {
            const juce::Point<float> at(xOf(p.fret), yOf(p.string));
            paintBead(g, at, r, colour, p.fret == 0 ? "0" : juce::String(p.finger), m.glow);
            g.setFont(font(17, true)); g.setColour(palette.ink);
            const bool room = at.x + r + 40.0f < area.getRight();
            PnordeText::draw(g, name(m.now), juce::Rectangle<float>(room ? at.x + r + 6.0f : at.x - r - 38.0f, at.y - 21.0f, 32.0f, 19.0f), room ? juce::Justification::centredLeft : juce::Justification::centredRight);
        }
}
// The same on piano keys.
void paintLineKeys(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour)
{
    const auto& s = shownLine; const auto m = lineMoment();
    int low = 127, high = 0; for (int n : s.way.midi) { low = juce::jmin(low, n); high = juce::jmax(high, n); }
    low = low / 12 * 12; high = juce::jmax(low + 23, high / 12 * 12 + 11);
    int whites = 0; for (int n = low; n <= high; ++n) whites += PnordeFingering::black(n) ? 0 : 1;
    const float w = juce::jmin(46.0f, area.getWidth() / static_cast<float>(whites)), tall = area.getHeight() - 8.0f, left = area.getCentreX() - w * static_cast<float>(whites) * 0.5f;
    const auto boundsOf = [&](int note)
    {
        int before = 0; for (int n = low; n < note; ++n) before += PnordeFingering::black(n) ? 0 : 1;
        const float x = left + w * static_cast<float>(before);
        return PnordeFingering::black(note) ? juce::Rectangle<float>(x - w * 0.31f, area.getY() + 2.0f, w * 0.62f, tall * 0.62f) : juce::Rectangle<float>(x + 0.5f, area.getY() + 2.0f, w - 1.0f, tall);
    };
    std::array<bool, 128> pale {};
    const double page_ = s.bar * barsShown, from = linePage() * page_;
    for (int i = 0; i < s.size(); ++i) if (s.notes[static_cast<size_t>(i)].start >= from - 1.0e-6 && s.notes[static_cast<size_t>(i)].start < from + page_) pale[static_cast<size_t>(juce::jlimit(0, 127, s.midi(i)))] = true;
    const int now = m.now >= 0 ? s.midi(m.now) : -1, next = m.next >= 0 && m.next != m.now ? s.midi(m.next) : -1;
    const auto ivory = juce::Colour(0xfff4f1ea), ebony = juce::Colour(0xff20242a);
    for (const bool blacks : { false, true }) for (int n = low; n <= high; ++n)
    {
        if (PnordeFingering::black(n) != blacks) continue;
        const auto r = boundsOf(n); auto body = blacks ? ebony : ivory;
        if (pale[static_cast<size_t>(n)]) body = body.interpolatedWith(colour, 0.30f);
        if (n == now) body = body.interpolatedWith(colour, 0.55f + 0.45f * m.glow);
        g.setColour(body); g.fillRect(r); g.setColour(juce::Colours::black.withAlpha(0.45f)); g.drawRect(r, 1.0f);
        if (!blacks && n % 12 == 0) { g.setColour(juce::Colours::black.withAlpha(0.55f)); g.setFont(font(10.5f, true)); PnordeText::draw(g, "C" + juce::String(n / 12 - 1), r.withTop(r.getBottom() - 15.0f), juce::Justification::centred); }
    }
    const float ball = juce::jlimit(8.0f, 14.0f, w * 0.34f);
    const auto middle = [&](int note) { const auto r = boundsOf(note); return juce::Point<float>(r.getCentreX(), r.getBottom() - ball - (PnordeFingering::black(note) ? 5.0f : 20.0f)); };
    if (next >= 0 && next != now) paintRing(g, middle(next), ball, palette.teal, juce::String(s.way.spots[static_cast<size_t>(m.next)].finger), m.near_);
    if (now >= 0) paintBead(g, middle(now), ball, colour, juce::String(s.way.spots[static_cast<size_t>(m.now)].finger), m.glow);
}
// TAB or sheet music, two bars.
void paintLineStrip(juce::Graphics& g, juce::Colour colour)
{
    const auto& s = shownLine;
    const auto box = stripBox(), area = stripNotes();
    const double page_ = s.bar * barsShown, from = linePage() * page_, to = from + page_, q = s.count;
    const auto m = lineMoment();
    g.setColour(over(palette.ink, 0.045f)); g.fillRect(box); g.setColour(palette.teal.withAlpha(0.45f)); g.drawRect(box, 1.0f);
    if (sounding == aLine && linePieceTo - linePieceFrom < s.total - 0.01)
    {   // the piece that goes round
        const float a = juce::jlimit(area.getX(), area.getRight(), lineX(linePieceFrom)), b = juce::jlimit(area.getX(), area.getRight(), lineX(linePieceTo));
        g.setColour(palette.teal.withAlpha(0.16f)); g.fillRect(a, box.getY() + 1.0f, b - a, box.getHeight() - 2.0f);
    }
    for (double beat = from; beat < to + 0.01; beat += q)
    {
        const bool line = std::fmod(beat + 1.0e-6, s.bar) < 0.01;
        if (beat > s.total + 0.01) break;
        const float x = lineX(beat);
        g.setColour(palette.ink.withAlpha(line ? 0.80f : 0.20f)); g.fillRect(x - (line ? 1.0f : 0.5f), area.getY() - 6.0f, line ? 2.0f : 1.0f, area.getHeight() + 8.0f);
        if (beat > to - 0.01 || beat > s.total - 0.01) break;
        const int bar_ = static_cast<int>(beat / s.bar + 1.0e-6), count = static_cast<int>((beat - bar_ * s.bar) / q + 0.01);
        g.setColour(palette.ink.withAlpha(line ? 1.0f : 0.62f)); g.setFont(font(12, true)); PnordeText::draw(g, line ? "BAR " + juce::String(bar_ + 1) : juce::String(count + 1), juce::Rectangle<float>(x + 3.0f, box.getY() + 3.0f, 60.0f, 15.0f), juce::Justification::centredLeft);
    }
    const bool sheet = PnordeSheetMusic::on() || s.keys();
    if (sheet) paintLineSheet(g, area, from, to, colour, m.now); else
    {
        const auto order = PnordeFingering::fromTop(s.board);
        const float gap = area.getHeight() / static_cast<float>(juce::jmax(1, static_cast<int>(order.size()) - 1)), r = juce::jlimit(6.0f, 9.5f, gap * 0.56f);
        const auto yOf = [&](int string) { for (size_t i = 0; i < order.size(); ++i) if (order[i] == string) return area.getY() + gap * static_cast<float>(i); return area.getY(); };
        for (int string : order)
        {
            const float y = yOf(string);
            g.setColour(palette.ink.withAlpha(0.38f)); g.fillRect(area.getX(), y - 0.5f, area.getWidth(), 1.0f);
            g.setColour(palette.ink.withAlpha(0.85f)); g.setFont(font(juce::jmin(13.0f, gap * 0.95f), true)); PnordeText::draw(g, s.board.name[static_cast<size_t>(string)], juce::Rectangle<float>(box.getX() + 22.0f, y - 8.0f, 30.0f, 16.0f), juce::Justification::centred);
        }
        for (int i = 0; i < s.size(); ++i)
        {
            const auto& n = s.notes[static_cast<size_t>(i)]; const auto& p = s.way.spots[static_cast<size_t>(i)];
            if (p.string < 0 || n.start < from - 1.0e-6 || n.start >= to - 1.0e-6) continue;
            const float x = lineX(n.start) + r + 1.0f, y = yOf(p.string), end = juce::jmin(area.getRight(), lineX(n.start + n.length));
            const bool now = i == m.now;
            g.setColour(colour.withAlpha(now ? 0.95f : 0.42f)); if (end > x + r) g.fillRect(x, y - 2.5f, end - x - 1.0f, 5.0f);
            const auto ball = juce::Rectangle<float>(r * 2.0f, r * 2.0f).withCentre({ x, y });
            const auto face = now ? colour : palette.paper;
            if (now) { g.setColour(colour.withAlpha(0.30f)); g.fillEllipse(ball.expanded(4.0f)); }
            g.setColour(face); g.fillEllipse(ball); g.setColour(now ? palette.ink : colour); g.drawEllipse(ball, 1.5f);
            g.setColour(PnordeStyle::readableOn(face, palette.ink)); g.setFont(PnordeFonts::mono(juce::jmin(13.0f, r * 1.45f), true)); PnordeText::draw(g, juce::String(p.fret), ball.expanded(5.0f, 2.0f), juce::Justification::centred);
        }
    }
    // the other hand
    const auto row = juce::Rectangle<float>(box.getX(), box.getBottom() - 16.0f, box.getWidth(), 14.0f);
    g.setColour(palette.ink.withAlpha(0.72f)); g.setFont(font(11, true));
    if (!s.keys()) PnordeText::draw(g, s.instrument == PnordeFingering::bassGuitar ? "pluck" : "pick", row.withWidth(54.0f), juce::Justification::centred);
    else PnordeText::draw(g, s.low ? "left hand" : "right hand", row.withWidth(60.0f), juce::Justification::centred);
    for (int i = 0; i < s.size(); ++i)
    {
        const auto& n = s.notes[static_cast<size_t>(i)]; const auto& p = s.way.spots[static_cast<size_t>(i)];
        if (n.start < from - 1.0e-6 || n.start >= to - 1.0e-6) continue;
        const float x = lineX(n.start) + lineIn(); g.setColour(palette.ink.withAlpha(i == m.now ? 1.0f : 0.62f));
        if (s.keys()) { g.setFont(PnordeFonts::mono(12.0f, true)); PnordeText::draw(g, juce::String(p.finger), juce::Rectangle<float>(x - 10.0f, row.getY(), 20.0f, 14.0f), juce::Justification::centred); }
        else if (p.strike == 'i' || p.strike == 'm') { g.setFont(font(12.5f, true)); PnordeText::draw(g, juce::String::charToString(static_cast<juce::juce_wchar>(p.strike)), juce::Rectangle<float>(x - 10.0f, row.getY(), 20.0f, 14.0f), juce::Justification::centred); }
        else { juce::Path t; const float y = row.getCentreY(); if (p.strike == 'v') t.addTriangle(x - 4.0f, y - 3.5f, x + 4.0f, y - 3.5f, x, y + 4.0f); else t.addTriangle(x - 4.0f, y + 3.5f, x + 4.0f, y + 3.5f, x, y - 4.0f); g.fillPath(t); }
    }
    if (lineBeat >= from - 0.01 && lineBeat < to) { const float x = lineX(lineBeat); g.setColour(palette.teal.withAlpha(0.28f)); g.fillRect(x - 3.0f, box.getY() + 18.0f, 7.0f, box.getHeight() - 20.0f); g.setColour(palette.teal); g.fillRect(x - 0.5f, box.getY() + 18.0f, 2.0f, box.getHeight() - 20.0f); }
}
// Notes on a staff. Bass guitar and guitar are written an octave higher than they sound, as in every book.
void paintLineSheet(juce::Graphics& g, juce::Rectangle<float> area, double from, double to, juce::Colour colour, int now) const
{
    namespace N = PnordeSheetMusic;
    const auto& s = shownLine;
    N::Spelling names; for (int n : { 1, 3, 6, 8, 10 }) { const auto name = keyNames().of(n); names.sharp[static_cast<size_t>(n)] = name.size() > 1 && std::string(name).find("\xe2\x99\xad") == std::string::npos && name[1] != 'b'; }
    const bool bassGuitar = s.instrument == PnordeFingering::bassGuitar;
    const auto place = [&](int midi) { return bassGuitar ? N::place(midi + 12, PnordeChordDiagram::piano, names) : N::place(midi, s.instrument, names); };
    std::vector<N::Event> events; std::vector<N::Placed> all;
    for (int i = 0; i < s.size(); ++i) all.push_back(place(s.midi(i)));
    const N::Staves staves = bassGuitar || (s.keys() && s.low) ? N::Staves { false, true } : N::stavesFor(all, s.instrument);
    const auto page_ = N::fit(area.expanded(0.0f, 5.0f), all, s.instrument, 1.6f, 0.6f, 7.0f, &staves);
    const float space = page_.space, clef = area.getX() - 24.0f;
    N::lines(g, page_, area.getX() - 40.0f, area.getRight(), clef, bassGuitar ? int(PnordeChordDiagram::piano) : s.instrument, palette.ink);
    // the finest note value the line needs: sixteenths, triplets or thirty-seconds
    const int inBeat = PnordeFingering::gridOf(s.notes), triplet = inBeat == 3 ? 8 : inBeat == 6 ? 4 : 0, unit = triplet > 0 ? triplet : inBeat == 4 ? 6 : 3;
    const auto beats = triplet > 0 ? N::Beats::quarters(juce::roundToInt(s.bar * N::beat)) : N::Beats::of(s.meter);
    const auto ticks = [&](double beat) { return juce::roundToInt(beat * 24.0 / unit) * unit; };
    const auto xOf = [&](int t) { return lineX(from + t / 24.0) + lineIn(); };
    const int end = juce::roundToInt((juce::jmin(to, s.total) - from) * 24.0);
    for (int i = 0; i < s.size(); ++i)
    {
        const auto& n = s.notes[static_cast<size_t>(i)];
        const int start = ticks(n.onPaper() - from); if (start < 0 || start >= end) continue;
        int room = end - start; if (i + 1 < s.size()) room = juce::jmin(room, juce::jmax(unit, ticks(s.notes[static_cast<size_t>(i) + 1].onPaper() - from) - start));
        int length = juce::jlimit(unit, juce::jmax(unit, room), juce::roundToInt(n.length * 24.0 / unit + 0.2) * unit);
        if (length > room - unit - 1) length = room;                                         // nearly up to the next note: it is written full
        if (i == now) { g.setColour(colour.withAlpha(0.40f)); const float x = xOf(start), y = page_.y(all[static_cast<size_t>(i)].step); g.fillEllipse(juce::Rectangle<float>(space * 3.2f, space * 3.2f).withCentre({ x, y })); }
        if (!events.empty() && events.back().start == start) continue;
        N::Event e; e.start = start; e.length = length; e.notes.push_back(all[static_cast<size_t>(i)]); events.push_back(std::move(e));
    }
    const bool two = staves.treble && staves.bass;
    if (!two) { const int middle = staves.bass ? N::bassBottom + 4 : N::trebleBottom + 4; double sum = 0.0; for (const auto& e : events) sum += e.notes.front().step; N::voice(g, page_, events, triplet, 0, end, events.empty() || sum / static_cast<double>(events.size()) < middle, staves.treble, xOf, palette.ink, 1.0f, beats); return; }
    for (const bool upper : { true, false }) { std::vector<N::Event> mine_; for (const auto& e : events) if ((e.notes.front().step >= N::middleC) == upper) mine_.push_back(e); if (!mine_.empty()) N::voice(g, page_, mine_, triplet, 0, end, upper, upper, xOf, palette.ink, 1.0f, beats); }
}
