// ============================================================================
// PnordeComposerPracticeSong.inl - v0.25.3 COMPOSITION, page 5 LEARN: the topic PRACTICE
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   Your whole song to play along with, chord by chord, on the instrument you choose. Plain BLOCK chords, too.
//   left      NOW: the chord you play, big, with its fingers
//   right     NEXT: the chord that comes after it, and in how many beats
//   below     the beats of this chord. The last box is the next chord
//   START     counts you in, starts at half speed and gets faster, up to the speed you chose. STEADY SPEED: no slow start.
//   ONLY THIS CHANGE   the chosen chord and the one after it, round and round
//   JUST THE CHORDS    every chord is struck once and held, whatever strum it has. (Only there when your song has strums.)
//   CLICK              a tick on every beat
//   KEEP KEYS STILL    the picture has room for all your chords and does not jump
//   PLAY, at the bottom, plays the song as it is, and the picture goes along with it.
//
// HOW IT WORKS
//   readDrillSong() makes one picture for every chord (drillShapes) and the list of what is played (drillPieces: which chord,
//   from where to where). drillTape() cuts these pieces out of the tape that PLAY would use, and PnordePractice::make() turns
//   them into rounds, as in YOUR STRUM. followDrill() is told by playTimer where the music is and sets `drillBeat`, the
//   place in the song in quarter notes. Everything that is painted comes from that one number.
//   Start button, speed box, STEADY SPEED and KEEP KEYS STILL are those of YOUR STRUM (PnordeComposerPractice.inl).
//
// HOW TO CHANGE IT
//   where things are      nowBox(), nextBox(), beatLine()
//   what is played        drillResult() (which notes, which strum) and drillTape()
//
// BE CAREFUL
//   Nothing here changes the song. drillResult() works on a copy.
//   The settings are saved with the song, but they are not part of it: songNumber() and songWishes() leave out "drill...".
//   tests/test_v2530_practice.cpp compares the picture with the tape you hear.
// ============================================================================
juce::TextButton drillTab, drillStart, drillPairButton, drillPlainButton, drillClickButton;
bool drillTopic = false;                                 // is PRACTICE the open topic? (`lesson` is -1 then, so older versions open YOUR SONG)
bool drillPair = false;                                  // ONLY THIS CHANGE
bool drillPlain = false;                                 // JUST THE CHORDS
bool drillTicks = true;                                  // CLICK
double drillBeat = -1.0;                                 // where the music is, in quarter notes of the song; -1 = it stands still, or it still counts
struct DrillPiece { int block = -1; double from = 0.0, to = 0.0; };      // one chord: from where to where in the song
std::vector<DrillPiece> drillAll, drillPieces;           // every chord of the song; and those that are played
std::vector<PnordeDiagramView::Picture> drillShapes;     // the picture of every chord
std::string drillKey;                                    // what those pictures were made for
struct DrillRange { int low = 127, high = 0, firstFret = 99, lastFret = 0; } drillRange;      // what KEEP KEYS STILL needs room for

void makeDrill()
{
    button(learnPage, drillTab, "PRACTICE", "Play along with your whole song, chord by chord: slowly first, then faster.",
           [this] { stopLesson(); lesson = -1; drillTopic = true; strumTopic = lineTopic = false; refreshLearnPage(); resized(); keepLearn(); });
    button(learnPage, drillStart, "START", "Counts you in, starts at half speed and gets faster, up to the speed you chose.", [this] { playDrill(); });
    button(learnPage, drillPairButton, "ONLY THIS CHANGE", "Just this chord and the next one, round and round. Click a chord in the strip above to choose. Off = the whole song.",
           [this] { drillPair = !drillPair; drillChanged(); });
    button(learnPage, drillPlainButton, "JUST THE CHORDS", "Every chord is struck once and held, so you can work on the changes. Your song keeps its strums.",
           [this] { drillPlain = !drillPlain; drillChanged(); });
    button(learnPage, drillClickButton, "CLICK", "A tick on every beat.", [this] { drillTicks = !drillTicks; drillChanged(); });
    tint(drillStart, palette.amber);
}
void placeDrill()
{
    drillTab.setBounds(103, 206, 70, 24);
    int x = 28;                                          // side by side; what this song does not need leaves no gap
    for (const auto& [b, wide] : { std::pair<juce::TextButton*, int> { &drillClickButton, 64 }, { &drillPairButton, 130 }, { &drillPlainButton, 126 } })
    { b->setBounds(x, 550, wide, 26); if (b->isVisible()) x += wide + 4; }
    drillStart.setBounds(242, 584, 110, 26);             // where HEAR IT is on the other topics
}
// Is this topic open?
bool myDrill() const { return lesson < 0 && drillTopic; }
bool drilling() const { return sounding == aDrill; }
// Are there chords to practise?
bool drillReady() const { return result.valid && result.mode != PnordeBand::melodyOnly && !result.chords.empty() && !prog.empty() && static_cast<int>(voices.size()) == prog.size() && !overLaneNow(); }
int blockAfter(int block) const { return prog.empty() ? -1 : (block + 1) % prog.size(); }
double drillTotal() const { double t = 0.0; for (const auto& p : drillPieces) t += p.to - p.from; return t; }

// Reads the song: the picture of every chord, and from where to where it lasts. false = there is nothing to practise.
bool readDrillSong()
{
    drillAll.clear();
    if (!drillReady()) { drillShapes.clear(); drillKey.clear(); return false; }
    makeDrillShapes();
    double at = 0.0;
    for (int i = 0; i < prog.size(); ++i) { const double end = at + prog.blocks[static_cast<size_t>(i)].beats * quarters(); drillAll.push_back({ i, at, end }); at = end; }
    drillAll.back().to = juce::jmax(at, static_cast<double>(result.chords.size()) * PnordeMidiExport::slotBeatsOf(result));      // the last chord rings on to the end of its bar
    return true;
}
// Everything on this page that depends on the song.
void refreshDrill()
{
    const bool ready = readDrillSong();
    if (!ready) { drillPieces.clear(); if (drilling()) stopPlaying(); }
    else if (!drilling()) choosePieces();
    else if (onlyPair() && (drillPieces.empty() || drillPieces.front().block != drillFrom())) { stopPlaying(); playDrill(); }      // another chord was clicked
    drillPairButton.setVisible(ready && prog.size() > 2); drillPlainButton.setVisible(ready && strumsOn); drillClickButton.setVisible(ready);
    drillStart.setVisible(ready); strumSpeed.setVisible(ready); practiceEvenButton.setVisible(ready); practiceStillButton.setVisible(ready && prog.size() > 1);
    placeDrill(); showDrillButtons();
}
void showDrillButtons()
{
    tint(drillPairButton, drillPair ? palette.teal : palette.middle); tint(drillPlainButton, drillPlain ? palette.teal : palette.middle); tint(drillClickButton, drillTicks ? palette.teal : palette.middle);
}
bool onlyPair() const { return drillPair && prog.size() > 2; }      // with two chords the song is that change
int drillFrom() const { return prog.has(selected) ? selected : 0; }
void choosePieces()
{
    drillPieces.clear();
    if (drillAll.empty()) return;
    if (!onlyPair()) { drillPieces = drillAll; return; }
    const int from = drillFrom();
    drillPieces = { drillAll[static_cast<size_t>(from)], drillAll[static_cast<size_t>(blockAfter(from))] };
}
// A picture for every chord, on the instrument you chose. Worked out again only when something changed.
void makeDrillShapes()
{
    const int on = learnInstrument(), setup = setupOf(on);
    std::string key = std::to_string(on) + "," + std::to_string(setup);
    for (const auto& v : voices) { key += "|"; for (int i = 0; i < v.count; ++i) key += std::to_string(v.notes[static_cast<size_t>(i)]) + ","; }
    if (key == drillKey && drillShapes.size() == voices.size()) return;
    drillKey = key; drillShapes.clear(); drillRange = {};
    for (const auto& v : voices)
    {
        PnordeDiagramView::Picture p;
        p.set(v.notes.data(), v.count, on, -1, setup);
        if (p.stringed() && p.board.valid && !p.board.exact)
        {   // another instrument than the one that plays: hear the notes of the shape you see
            std::vector<int> notes;
            for (int k = 0; k < p.board.neck.strings; ++k) if (const int n = p.board.note(k); n >= 0) notes.push_back(n);
            std::sort(notes.begin(), notes.end()); notes.erase(std::unique(notes.begin(), notes.end()), notes.end());
            if (notes.size() > 1) p.set(notes.data(), static_cast<int>(notes.size()), on, -1, setup);
        }
        for (int i = 0; i < p.count; ++i) { drillRange.low = juce::jmin(drillRange.low, p.notes[static_cast<size_t>(i)]); drillRange.high = juce::jmax(drillRange.high, p.notes[static_cast<size_t>(i)]); }
        if (p.stringed() && p.board.valid) for (int f : p.board.fret) if (f > 0) { drillRange.firstFret = juce::jmin(drillRange.firstFret, f); drillRange.lastFret = juce::jmax(drillRange.lastFret, f); }
        drillShapes.push_back(std::move(p));
    }
    if (drillRange.firstFret <= 2) drillRange.firstFret = 1;      // near the end of the neck: from the nut on
}

// ---- hearing it ------------------------------------------------------------------------------------
static bool sameNotes(const PnordeDiagramView::Picture& p, const Voicing& v)
{
    if (p.count != v.count) return false;
    auto sorted = v.notes; std::sort(sorted.begin(), sorted.begin() + v.count);
    return std::equal(sorted.begin(), sorted.begin() + v.count, p.notes.begin());
}
// The chords as they are practised: a copy of the song without its melody, with the notes of the pictures.
PnordeBand::Result drillResult() const
{
    auto r = result;
    r.hasMelody = false; r.mode = PnordeBand::chordsOnly;      // chords alone: the VOLUME they have beside a melody does not count
    for (size_t s = 0; s < r.chords.size(); ++s)
    {
        auto& c = r.chords[s];
        const int block = blockOfSlot(static_cast<int>(s));
        if (juce::isPositiveAndBelow(block, static_cast<int>(drillShapes.size())))
            if (const auto& p = drillShapes[static_cast<size_t>(block)]; p.count > 0 && !sameNotes(p, voices[static_cast<size_t>(block)]))
            {   // the picture is for another instrument than the one that plays: hear what you see
                c.count = p.count; c.notes = {}; c.slideFrom = {};
                for (int i = 0; i < p.count; ++i) c.notes[static_cast<size_t>(i)] = p.notes[static_cast<size_t>(i)];
            }
        if (drillPlain) c.strumPacked = c.held ? 0 : PnordeBand::blockStrike;
    }
    if (drillPlain) { r.strums = r.pedal = r.slides = false; r.humanise = r.grooveDepth = r.feelPreset = 0; r.keepFeel = false; }      // the same as BLOCK chords in PnordeBand::generate()
    return r;
}
// What you practise, at this speed: a tape whose beats are already stretched.
PnordeHearLoop::Loop drillTape(double speed) const
{
    const auto song = PnordeMidiExport::hearLoop(drillResult(), tempoNow() * speed, hands(), true, false);
    PnordeHearLoop::Loop tape;
    if (song.empty()) return tape;
    tape.chords = song.chords;
    double at = 0.0;
    for (size_t i = 0; i < drillPieces.size(); ++i)
    {   // chords that follow each other in the song stay in one piece
        const double from = drillPieces[i].from; double to = drillPieces[i].to;
        while (i + 1 < drillPieces.size() && std::abs(drillPieces[i + 1].from - to) < 1.0e-6) to = drillPieces[++i].to;
        const auto piece = PnordePractice::cut(song, from, to);
        for (auto e : piece.events) { e.beat += at; tape.events.push_back(e); }
        at += piece.length;
    }
    tape.length = at; tape.barBeats = PnordeMeter::barBeats(result.meter);
    if (drillTicks)
    {
        double start = 0.0;
        for (const auto& p : drillPieces)
        {
            for (int k = 0; k * quarters() < p.to - p.from - 0.01; ++k)
            { const double beat = start + k * quarters(); tape.add(beat, true, tick, countOf(p, k) == 1 ? 104 : 66); tape.add(beat + 0.08 * speed, false, tick, 0); }
            start += p.to - p.from;
        }
    }
    for (auto& e : tape.events) e.beat /= speed;
    tape.length /= speed; tape.barBeats /= speed;
    tape.tidy();
    return tape;
}
// The number of beat k of this chord: as in the song. With ONLY THIS CHANGE every chord starts at 1.
int countOf(const DrillPiece& p, int k) const
{ const int bar = juce::jmax(1, barBeats()); return ((drillPieces.size() < drillAll.size() && sounding != theSong ? 0 : juce::roundToInt(p.from / quarters())) + k) % bar + 1; }
PnordePractice::Plan drillPlan() const
{
    const double bar = PnordeMeter::barBeats(result.meter);
    return PnordePractice::make([this](double speed) { return drillTape(speed); }, strumSpeedNow(), juce::jmax(1, static_cast<int>(std::ceil(drillTotal() / bar - 1.0e-6))), bar, juce::jmax(1, barBeats()), tick, firstRound());
}
void playDrill()
{
    const bool stop = drilling();
    if (sounding != nothing) stopPlaying();
    if (stop || !readDrillSong()) return;
    choosePieces();
    practice = drillPlan();
    if (practice.empty()) return;
    practiceAt = {}; practiceAt.counting = 1; practiceAt.speed = practice.rounds.front().speed;
    if (startTape(practice.tape, aDrill)) practising = true; else practiceAt = {};
    showPlayButtons();
}
// One of the buttons of this page was clicked. What plays begins again.
void drillChanged()
{
    if (drilling()) { stopPlaying(); playDrill(); } else choosePieces();
    showDrillButtons(); keepLearn();
}
// The song changed while it plays: go on at the same place, or begin again when it has another length now.
void renewDrill()
{
    if (!drilling() || machine == nullptr) return;
    if (!readDrillSong()) { stopPlaying(); return; }
    const double before = drillTotal();
    choosePieces();
    if (std::abs(before - drillTotal()) > 1.0e-6) { stopPlaying(); playDrill(); return; }
    practice = drillPlan();
    if (practice.empty()) stopPlaying(); else machine->replace(practice.tape);
}
// The piece at this beat of the practice, and how far into it we are.
const DrillPiece* pieceAt(double beat, double& into) const
{
    for (const auto& p : drillPieces) { if (beat < p.to - p.from - 1.0e-6) { into = beat; return &p; } beat -= p.to - p.from; }
    return nullptr;
}
// playTimer calls this while it plays, and while PLAY plays the song.
void followDrill(double beat)
{
    const int beatBefore = drillBox(), blockBefore = drillBlock(), roundBefore = practiceAt.round, countBefore = practiceAt.counting;
    if (drilling())
    {
        practiceAt = PnordePractice::where(practice, beat);
        double into = 0.0;
        const auto* p = practiceAt.counting > 0 ? nullptr : pieceAt(std::fmod(practiceAt.beat, juce::jmax(0.25, drillTotal())), into);
        drillBeat = p != nullptr ? p->from + into : practiceAt.counting > 0 ? -1.0 : drillPieces.empty() ? -1.0 : drillPieces.front().from;
        if (roundBefore != practiceAt.round || countBefore != practiceAt.counting) { repaint(28, 234, 866, 30); repaint(nowBox().toNearestInt()); }
    }
    else drillBeat = drillReady() ? beat : -1.0;
    if (blockBefore != drillBlock()) repaint(28, 234, 866, 312);
    else if (beatBefore != drillBox()) { repaint(beatLine().toNearestInt()); repaint(nowBox().toNearestInt()); repaint(nextBox().toNearestInt()); }
}

// ---- where the music is ----------------------------------------------------------------------------
// The chord you see as NOW: the one that sounds, or the chosen one.
int drillBlock() const
{
    if (drillBeat >= 0.0 && !drillAll.empty())
    {
        for (const auto& p : drillAll) if (drillBeat < p.to - 1.0e-6) return p.block;
        return drillAll.back().block;
    }
    if (drilling() && !drillPieces.empty()) return drillPieces.front().block;      // it still counts
    return drillFrom();
}
// The chord after it. With ONLY THIS CHANGE the two take turns.
int drillNext() const
{
    const int now = drillBlock();
    if (drilling() && drillPieces.size() == 2 && drillAll.size() > 2) return drillPieces[drillPieces.front().block == now ? 1 : 0].block;
    return blockAfter(now);
}
// How many beats the chord has, and which one it is now (-1 = none).
int drillBeats() const { const int b = drillBlock(); return juce::isPositiveAndBelow(b, static_cast<int>(drillAll.size())) ? juce::jmax(1, juce::roundToInt((drillAll[static_cast<size_t>(b)].to - drillAll[static_cast<size_t>(b)].from) / quarters())) : 1; }
int drillBox() const
{
    const int b = drillBlock();
    if (drillBeat < 0.0 || !juce::isPositiveAndBelow(b, static_cast<int>(drillAll.size()))) return -1;
    return juce::jlimit(0, drillBeats() - 1, static_cast<int>((drillBeat - drillAll[static_cast<size_t>(b)].from) / quarters() + 1.0e-4));
}

// ---- where everything is ---------------------------------------------------------------------------
static juce::Rectangle<float> nowBox() { return { 28.0f, 264.0f, 560.0f, 206.0f }; }
static juce::Rectangle<float> nextBox() { return { 596.0f, 264.0f, 298.0f, 206.0f }; }
static juce::Rectangle<float> beatLine() { return { 28.0f, 478.0f, 866.0f, 64.0f }; }
// So many beats are shown at once: whole bars, two of them if there is room.
int beatsPerPage() const { const int bar = juce::jmax(1, barBeats()); return bar <= 4 ? bar * 2 : bar; }
Spot myDrillSpot(juce::Point<float> p) const
{
    if (drillShapes.empty()) return {};
    if (nowBox().contains(p)) return { Spot::drillCard, drillBlock(), 0, {} };
    if (nextBox().contains(p)) return { Spot::drillCard, drillNext(), 1, {} };
    if (PnordeChordDiagram::isStringed(learnInstrument()))
        if (const int part = PnordeDiagramView::TuningBar::in(learnTuning(), learnInstrument()).at(p); part > 0) return { part == 1 ? Spot::tuningBox : Spot::capoBox, part, -1, {} };
    return {};
}
void myDrillDown(const Spot& s)
{
    if (s.kind == Spot::tuningBox || s.kind == Spot::capoBox) tuningMenu(learnTuning(), learnInstrument(), s.index);
    else if (s.kind == Spot::drillCard && sounding == nothing && juce::isPositiveAndBelow(s.index, static_cast<int>(drillShapes.size())) && onHear && hear.getToggleState())
        if (const auto& p = drillShapes[static_cast<size_t>(s.index)]; p.count > 0) onHear(p.notes.data(), p.count, 1.2);
}
juce::String myDrillTip(const Spot& s) const { return s.kind == Spot::drillCard && sounding == nothing ? juce::String("Click to hear this chord.") : juce::String(); }

// ---- drawing ---------------------------------------------------------------------------------------
void paintMyDrill(juce::Graphics& g)
{
    if (drillShapes.empty() || drillAll.empty())
    {
        const bool resting = !prog.empty() && (overLaneNow() || static_cast<int>(voices.size()) != prog.size()), silent = result.valid && result.mode == PnordeBand::melodyOnly;
        g.setColour(palette.ink); g.setFont(font(19.0f, true));
        PnordeText::draw(g, prog.empty() ? "Add chords first: page 1, or GENERATE there." : resting ? "The melody uses your CHORD lane now, so these chords are resting." : silent ? "MELODY only: the chords are silent." : "There are no chords to play yet.",
                         juce::Rectangle<float>(28.0f, 330.0f, 866.0f, 28.0f), juce::Justification::centred);
        return;
    }
    const int now = drillBlock(), next = drillNext(), left = drillBox() < 0 ? drillBeats() : drillBeats() - drillBox();
    if (g.clipRegionIntersects({ 28, 234, 866, 28 }))
    {
        const juce::String arrow = utf8("  \xe2\x86\x92  ");
        const bool pair = drillPieces.size() < drillAll.size() && drillPieces.size() == 2;
        g.setColour(palette.ink); g.setFont(font(19.0f, true));
        PnordeText::fitted(g, pair ? nameOf(chordAt(drillPieces[0].block)) + arrow + nameOf(chordAt(drillPieces[1].block)) : juce::String("Your whole song"), 28, 236, 420, 24, juce::Justification::centredLeft, 1, 0.6f);
        g.setFont(font(15.0f, true)); g.setColour(PnordeStyle::readableOn(palette.paper, drilling() ? palette.amber : palette.lavender));
        PnordeText::fitted(g, drilling() ? practiceWords() : "on " + juce::String(PnordeChordDiagram::instrumentName(learnInstrument())).toLowerCase(), 500, 236, 394, 24, juce::Justification::centredRight, 1, 0.6f);
    }
    if (g.clipRegionIntersects(nowBox().toNearestInt())) paintDrillChord(g, nowBox(), now, true, left);
    if (g.clipRegionIntersects(nextBox().toNearestInt())) paintDrillChord(g, nextBox(), next, false, left);
    if (g.clipRegionIntersects(beatLine().toNearestInt())) paintBeatLine(g, now, next);
    if (PnordeChordDiagram::isStringed(learnInstrument()) && g.clipRegionIntersects(learnTuning().toNearestInt()))
        PnordeDiagramView::paintTuningBar(g, PnordeDiagramView::TuningBar::in(learnTuning(), learnInstrument()), learnInstrument(), setupOf(learnInstrument()), diagramLook());
}
// NOW (big) or NEXT: the name, the picture, and for NOW the count.
void paintDrillChord(juce::Graphics& g, juce::Rectangle<float> r, int block, bool here, int left)
{
    if (!juce::isPositiveAndBelow(block, static_cast<int>(drillShapes.size()))) return;
    const auto& p = drillShapes[static_cast<size_t>(block)];
    const auto c = chordAt(block);
    const auto colour = roleColour(c);
    const bool moving = drillBeat >= 0.0, soon = !here && moving && left <= 1, hot = hover.kind == Spot::drillCard && hover.voice == (here ? 0 : 1) && sounding == nothing;
    const auto back = over(colour, here ? 0.22f : soon ? 0.30f : hot ? 0.20f : 0.10f), ink = PnordeStyle::readableOn(back, palette.ink);
    g.setColour(back); g.fillRect(r);
    g.setColour(colour); g.fillRect(r.withHeight(3.0f));
    if (soon || hot) { g.setColour(soon ? palette.amber : colour); g.drawRect(r, soon ? 3.0f : 1.2f); }
    auto body = r.reduced(10.0f, 6.0f).withTrimmedTop(2.0f);
    const auto letters = namesOf(c);
    const auto title = [&](juce::Rectangle<float> box, float size)
    {
        g.setColour(ink.withAlpha(0.8f)); g.setFont(font(11.0f, true));
        const juce::String when = here ? "NOW" : !moving ? "NEXT" : "NEXT, IN " + juce::String(left) + (left == 1 ? " BEAT" : " BEATS");
        PnordeText::draw(g, when, box.removeFromTop(15.0f), juce::Justification::centredLeft);
        g.setColour(ink); g.setFont(font(size, true));
        PnordeText::fitted(g, nameOf(c), box.toNearestInt(), juce::Justification::centredLeft, 1, 0.4f);
    };
    const auto count = [&](juce::Rectangle<float> box)
    {
        if (drilling() && practiceAt.counting > 0) { paintPracticeCount(g, box.withSizeKeepingCentre(juce::jmin(84.0f, box.getWidth()), juce::jmin(84.0f, box.getHeight()))); return; }
        const int at = drillBox(); if (at < 0) return;
        g.setColour(ink); g.setFont(font(juce::jmin(64.0f, box.getHeight()), true));
        PnordeText::draw(g, juce::String(countOf(drillAll[static_cast<size_t>(block)], at)), box, juce::Justification::centred);
    };
    if (p.stringed())
    {
        const auto shape = [&](juce::Rectangle<float> box)
        {
            const bool still = practiceStill && drillRange.lastFret > 0 && drillRange.firstFret <= drillRange.lastFret;
            const int first = still ? juce::jmin(drillRange.firstFret, p.board.base) : 0;
            if (p.board.valid) PnordeDiagramView::fretboard(g, box, p.board, diagramLook(), 1.0f, nullptr, &letters, first, still ? drillRange.lastFret - first + 1 : 5);
            else { g.setColour(ink); g.setFont(font(13.0f)); PnordeText::draw(g, "No shape for this chord on these strings.", box, juce::Justification::centred); }
        };
        if (here)
        {
            count(body.removeFromRight(120.0f));
            auto words = body.removeFromLeft(168.0f);
            title(words.removeFromTop(58.0f), 34.0f);
            if (p.board.valid) { g.setColour(ink.withAlpha(0.9f)); g.setFont(PnordeFonts::mono(16.0f, true)); PnordeText::fitted(g, PnordeSheetMusic::on() ? juce::String() : juce::String(PnordeChordDiagram::shapeText(p.board)), words.removeFromTop(26.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f); }
            shape(body);
        }
        else { title(body.removeFromLeft(110.0f).withHeight(50.0f), 24.0f); shape(body); }
        return;
    }
    auto head = body.removeFromTop(here ? 54.0f : 42.0f);
    if (here) count(head.removeFromRight(84.0f));
    title(head, here ? 32.0f : 22.0f);
    const auto keys = PnordeDiagramView::keysBox(body.withTrimmedTop(3.0f), here ? 136.0f : 96.0f);
    const bool still = practiceStill && drillRange.high >= drillRange.low;
    PnordeDiagramView::keyboard(g, keys, p.notes.data(), p.count, diagramLook(), true, 1.0f, nullptr, &letters, false, still ? drillRange.low : -1, still ? drillRange.high : -1);
}
// The beats of this chord, and then the next chord. The arrows are the strum of your song.
void paintBeatLine(juce::Graphics& g, int block, int next)
{
    if (!juce::isPositiveAndBelow(block, static_cast<int>(drillAll.size()))) return;
    const auto& p = drillAll[static_cast<size_t>(block)];
    const auto area = beatLine();
    const int beats = drillBeats(), page_ = beatsPerPage(), at = drillBox(), first = juce::jmax(0, at) / page_ * page_, shown = juce::jmin(page_, beats - first);
    const bool last = first + shown >= beats;
    const float nextWide = 150.0f, w = (area.getWidth() - nextWide) / static_cast<float>(shown);
    const auto colour = roleColour(chordAt(block));
    for (int i = 0; i < shown; ++i)
    {
        const int k = first + i, number = countOf(p, k);
        const auto cell = juce::Rectangle<float>(area.getX() + w * static_cast<float>(i), area.getY(), w - 3.0f, area.getHeight());
        const bool now = k == at;
        const auto back = over(now ? palette.amber : palette.middle, now ? 0.45f : number == 1 ? 0.36f : 0.20f);
        g.setColour(back); g.fillRect(cell);
        if (now) { g.setColour(palette.amber); g.fillRect(cell.withHeight(3.0f)); }
        g.setColour(PnordeStyle::readableOn(back, palette.ink)); g.setFont(font(now ? 24.0f : 20.0f, now || number == 1));
        PnordeText::draw(g, juce::String(number), cell.withTop(cell.getBottom() - 30.0f), juce::Justification::centred);
    }
    const auto lane = area.withWidth(w * static_cast<float>(shown) - 3.0f).withHeight(30.0f).withTrimmedTop(6.0f);
    const double from = p.from + first * quarters(), to = from + shown * quarters();
    const auto x = [&](double beat) { return lane.getX() + static_cast<float>((beat - from) / quarters()) * w; };
    if (!strumsOn || drillPlain)
    {   // struck once, then held
        g.setColour(colour.withAlpha(0.9f)); g.fillRect(lane.withSizeKeepingCentre(lane.getWidth(), 5.0f));
        if (first == 0) { g.setColour(palette.ink); g.fillEllipse(juce::Rectangle<float>(13.0f, 13.0f).withCentre({ lane.getX() + 9.0f, lane.getCentreY() })); }
    }
    else for (const auto& m : marks)
        if (m.beat >= from - 0.02 && m.beat < to - 0.02)
        {
            const float tall = lane.getHeight() * juce::jlimit(0.5f, 1.0f, static_cast<float>(m.velocity) / 112.0f), h = juce::jmin(12.0f, w * 0.2f);
            const auto box = juce::Rectangle<float>(x(m.beat) + 3.0f, lane.getBottom() - tall, h, tall);
            g.setColour(PnordeStyle::readableOn(over(palette.middle, 0.36f), palette.ink));
            if (m.direction != 0) PnordeDiagramView::arrow(g, box, m.direction > 0, 1.8f);
            else if (m.notes > 1) g.fillRect(box.withWidth(3.0f)); else g.fillEllipse(juce::Rectangle<float>(5.0f, 5.0f).withCentre({ box.getX() + 2.5f, box.getCentreY() }));
        }
    // what comes then
    const auto end = area.withLeft(area.getRight() - nextWide);
    const bool soon = at >= 0 && last && beats - at <= 1;
    const auto back = over(last ? roleColour(chordAt(next)) : colour, soon ? 0.55f : 0.20f);
    g.setColour(back); g.fillRect(end);
    if (soon) { g.setColour(palette.amber); g.drawRect(end, 3.0f); }
    g.setColour(PnordeStyle::readableOn(back, palette.ink)); g.setFont(font(11.0f, true));
    PnordeText::draw(g, last ? "THEN" : "IT GOES ON", end.withHeight(24.0f).withTrimmedTop(4.0f), juce::Justification::centred);
    g.setFont(font(21.0f, true));
    PnordeText::fitted(g, last ? nameOf(chordAt(next)) : nameOf(chordAt(block)), end.withTrimmedTop(24.0f).reduced(6.0f, 2.0f).toNearestInt(), juce::Justification::centred, 1, 0.5f);
}
