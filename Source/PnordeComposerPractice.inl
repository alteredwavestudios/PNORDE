// ============================================================================
// PnordeComposerPractice.inl - v0.19.0 COMPOSITION, page 5 LEARN, YOUR STRUM: the PRACTICE button
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   PRACTICE counts one bar while the hand waits at the first stroke. Then the strum starts at half speed,
//   and every four bars it gets a little faster, until it is as fast as the speed you chose. There it stays
//   until you press STOP. WHOLE SONG (v0.21.0): not one strum but all your chords, one after the other. Above the picture it says which round this is and how fast.
//   STEADY SPEED (v0.25.2): no slow start. After the count it plays at the speed you chose, round and round. The same
//   switch in YOUR LINE keeps it at the speed whose button is lit.
//   KEEP KEYS STILL / KEEP NECK STILL (v0.25.2): the picture shows one piece of the keyboard, or of the neck, that has
//   room for every chord of your song. So it does not jump when the chord changes.
// HOW IT WORKS
//   The tab PRACTICE (v0.25.3) has STEADY SPEED and KEEP KEYS STILL, too, and the same words: PnordeComposerPracticeSong.inl.
//   PnordePractice.h makes the tape and knows where the strum is at every moment. followStrum()
//   (PnordeComposerMyStrum.inl) asks practiceFollow() for that, and the picture is drawn as always.
// HOW TO CHANGE IT
//   Speeds and length of a round: PnordePractice.h. Words: practiceWords().
// BE CAREFUL
//   It keeps its own time while your DAW plays: slower music cannot follow the bars of the song.
// ============================================================================
juce::TextButton practiceButton;
juce::TextButton practiceSongButton;
bool practiceWhole = false;                              // WHOLE SONG (v0.21.0)
bool wholePractice() const { return practising && practiceWhole && sounding == aRhythm; }
juce::TextButton practiceEvenButton, practiceStillButton;
bool practiceEven = false;                               // STEADY SPEED (v0.25.2)
bool practiceStill = true;                               // KEEP KEYS STILL (v0.25.2)
void showPracticeSong()
{
    tint(practiceSongButton, practiceWhole ? palette.teal : palette.middle); tint(practiceEvenButton, practiceEven ? palette.teal : palette.middle); tint(practiceStillButton, practiceStill ? palette.teal : palette.middle);
    practiceStillButton.setButtonText(PnordeChordDiagram::isStringed(learnInstrument()) ? "KEEP NECK STILL" : "KEEP KEYS STILL");
}
// What the picture has to have room for: the lowest and highest key (or fret) of all the chords of the song, each with
// its own strum. Worked out again only when something changed.
struct StillPicture { std::string key; int low = 127, high = 0, firstFret = 99, lastFret = 0; } stillPicture;
void findStillPicture()
{
    const int on = learnInstrument(), setup = setupOf(on);
    StillPicture s;
    std::set<std::pair<int, int>> all;                   // chord and strum
    for (size_t i = 0; i < result.chords.size(); ++i) if (const int block = blockOfSlot(static_cast<int>(i)); juce::isPositiveAndBelow(block, static_cast<int>(voices.size()))) all.insert({ block, result.chords[i].strumPacked });
    s.key = std::to_string(on) + "," + std::to_string(setup) + "," + std::to_string(result.noteLength);
    for (const auto& [block, packed] : all) { s.key += "|" + std::to_string(packed); const auto& v = voices[static_cast<size_t>(block)]; for (int i = 0; i < v.count; ++i) s.key += "," + std::to_string(v.notes[static_cast<size_t>(i)]); }
    if (s.key == stillPicture.key) return;
    for (const auto& [block, packed] : all)
    {
        const auto& v = voices[static_cast<size_t>(block)];
        PnordeDiagramView::Picture p;
        p.set(v.notes.data(), v.count, on, packed, setup, result.noteLength);
        if (p.stringed())
        {
            if (p.board.valid) for (int f : p.board.fret) if (f > 0) { s.firstFret = juce::jmin(s.firstFret, f); s.lastFret = juce::jmax(s.lastFret, f); }
            continue;
        }
        const auto strip = PnordeChordDiagram::strip(PnordeStrum::pattern(PnordeStrum::patternOf(packed)), PnordeStrum::gridOf(packed), p.notes.data(), p.count, nullptr, on, 256, result.noteLength);
        for (const auto& c : strip.columns) for (const auto* hand : { &c.left, &c.right }) for (int n : *hand) { s.low = juce::jmin(s.low, n); s.high = juce::jmax(s.high, n); }
    }
    if (s.firstFret <= 2) s.firstFret = 1;               // near the end of the neck: from the nut on
    stillPicture = std::move(s);
}
bool neckStill() const { return practiceStill && stillPicture.lastFret > 0 && stillPicture.firstFret <= stillPicture.lastFret; }
bool practising = false;                                 // is the strum you hear a practice?
PnordePractice::Plan practice;                           // its tape and its rounds
PnordePractice::Place practiceAt;                        // where it is

// Makes the controls for practising, once.
void makePractice()
{
    button(learnPage, practiceButton, "PRACTICE", "Counts you in, starts at half speed and gets faster every four bars, up to the speed you chose.", [this] { playPractice(); });
    practiceButton.setBounds(484, 584, 92, 26);
    button(learnPage, practiceSongButton, "WHOLE SONG", "PRACTICE goes through all your chords, not only this strum. The picture changes with them.", [this] { practiceWhole = !practiceWhole; if (practising) { stopPlaying(); playPractice(); } showPracticeSong(); keepLearn(); });
    practiceSongButton.setBounds(580, 584, 98, 26);
    button(learnPage, practiceEvenButton, "STEADY SPEED", "No slow start: It plays at the speed you chose from the first bar on. Off = it starts at half speed and gets faster.",
           [this] { practiceEven = !practiceEven; if (sounding == aDrill) { stopPlaying(); playDrill(); } else if (practising) { stopPlaying(); playPractice(); } showPracticeSong(); keepLearn(); });
    practiceEvenButton.setBounds(28, 584, 94, 26);                       // under the list: on the right is the tuning of guitar, banjo ...
    button(learnPage, practiceStillButton, "KEEP KEYS STILL", "The picture stays in one place, with room for every chord of your song. Off = it moves to each chord, a little bigger.",
           [this] { practiceStill = !practiceStill; showPracticeSong(); keepLearn(); });
    practiceStillButton.setBounds(126, 584, 108, 26);
    tint(practiceButton, palette.teal);
}
// With which of the speeds a practice begins: the slowest, or (STEADY SPEED) the last one, which is the speed you chose.
int firstRound() const { return practiceEven ? static_cast<int>(PnordePractice::steps.size()) - 1 : 0; }
// The strum of the lesson as one long practice.
PnordeHearLoop::Loop practiceTape()
{
    const auto& s = shownStrum;
    practice = {};
    if (s.moments.empty() || s.chord.count <= 0) return {};
    if (practiceWhole)
    {
        const auto song = [this](double speed)
        {
            auto loop = PnordeMidiExport::hearLoop(result, tempoNow() * speed, hands(), true, false);
            for (auto& e : loop.events) e.beat /= speed;
            loop.length /= speed; loop.barBeats /= speed;
            return loop;
        };
        practice = PnordePractice::make(song, strumSpeedNow(), juce::jmax(1, result.bars), PnordeMeter::barBeats(result.meter), barBeats(), s.chord.notes[static_cast<size_t>(s.chord.count - 1)], firstRound());
        return practice.tape;
    }
    const int once = juce::jlimit(1, 8, s.bars);
    practice = PnordePractice::make([this, once](double speed) { return strumAtSpeed(once, speed); }, strumSpeedNow(), once,
                                    PnordeMeter::barBeats(s.meter), PnordeBand::beatsPerBar(s.meter), s.chord.notes[static_cast<size_t>(s.chord.count - 1)], firstRound());
    return practice.tape;
}
void playPractice()
{
    const bool stop = practising && sounding == aRhythm;
    if (sounding != nothing) stopPlaying();
    if (stop) return;
    practising = true; practiceAt = {}; practiceAt.counting = 1;
    if (!startTape(strumTape(), aRhythm)) { practising = false; practiceAt = {}; }
    showPlayButtons();
}
// Where the strum is now, in beats of the song; -1 while it still counts.
double practiceFollow(double beat)
{
    const auto before = practiceAt;
    practiceAt = PnordePractice::where(practice, beat);
    if (before.round != practiceAt.round || before.counting != practiceAt.counting || before.speed != practiceAt.speed) repaint(242, 234, 652, 28);
    return practiceAt.counting > 0 ? -1.0 : practiceAt.beat;
}
bool practiceCounts() const { return practising && sounding == aRhythm && practiceAt.counting > 0; }
// The number while it counts, big, in the middle of the picture.
void paintPracticeCount(juce::Graphics& g, juce::Rectangle<float> box) const
{
    g.setColour(palette.paper.withAlpha(0.90f)); g.fillRect(box);
    g.setColour(palette.amber); g.drawRect(box, 2.0f);
    g.setColour(PnordeStyle::readableOn(palette.paper, palette.amber)); g.setFont(font(56.0f, true));
    PnordeText::draw(g, juce::String(practiceAt.counting), box, juce::Justification::centred);
}
juce::String practiceWords() const
{
    const juce::String speed = juce::String(juce::roundToInt(practiceAt.speed * 100.0)) + " %";
    if (practiceAt.counting > 0) return "GET READY   " + speed;
    const int rounds = static_cast<int>(practice.rounds.size());
    if (rounds == 1) return "STEADY   " + speed + "   (STOP when you like)";
    return practiceAt.round + 1 < rounds ? "ROUND " + juce::String(practiceAt.round + 1) + " OF " + juce::String(rounds) + "   " + speed : "LAST ROUND   " + speed + "   (STOP when you like)";
}
