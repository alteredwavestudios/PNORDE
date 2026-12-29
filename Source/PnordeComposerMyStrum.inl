// ============================================================================
// PnordeComposerMyStrum.inl - v0.16.0 COMPOSITION, page 5 LEARN: the topic YOUR STRUM
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   How to play the strums of your song, moving, on the instrument you choose:
//   left      the strums your chords use. A click opens one.
//   strings   the chord shape, and the strings as you look down on them (the thick one on top). A pick
//             goes down and up through them, or thumb and fingers pluck them. Filled = it touches the
//             strings, hollow = the hand only moves back. A string that sounds shakes.
//   keys      the keyboard with both hands: keys go down when they are struck, with the finger numbers.
//   below     the count (1 & 2 &) with every stroke. A click on a stroke shows and plays that one.
//   HEAR IT   round and round, at half, three quarter or full speed. PLAY goes through the whole song,
//             and the picture changes with the chords.
//   PRACTICE  counts you in, starts slowly and gets faster (v0.19.0, PnordeComposerPractice.inl).
//   Are STRUM PATTERNS off (BLOCK chords), there is a button to switch them on.
//
// HOW IT WORKS
//   showStrumOf() makes a StrumLesson from a chord and a strum: the shape, one Column per step of the
//   pattern (PnordeChordDiagram::strip), and `moments`: when each step comes, in quarter notes, swing and
//   LOCK included, for as many bars as the pattern needs to come round. A strum in another time signature than
//   your song is counted in its own bars (v0.25.0, PnordeFlow::barAlone()). followStrum() is told by playTimer
//   where the music is and sets `strumBeat`. The pictures are functions of that one number: pickAt(),
//   fingerAt(), shake(). Nothing is remembered from frame to frame, so the picture cannot drift away
//   from the sound.
//
// HOW TO CHANGE IT
//   how fast the pick crosses     strokeSeconds
//   which finger takes a string   fingersFor()
//   the speeds                    makeMyStrum() and strumSpeedNow()
//
// BE CAREFUL
//   The timing rules are those of PnordeMidiExport::performChords(). tests/test_v1600_block.cpp compares
//   every stroke of the picture with the tape you hear.
// ============================================================================
#include "PnordeComposerPractice.inl"
juce::TextButton strumTab, strumLessonOn;
juce::ComboBox strumSpeed;
bool strumTopic = false;                                 // is YOUR STRUM the open topic? (`lesson` is -1 then, so older versions open YOUR SONG)
int strumChosen = -1;                                    // the strum clicked in the list (a pattern number), -1 = the one of the selected chord
int strumStep = 0;                                       // the step that is lit
double strumBeat = -1.0;                                 // where the music is, in quarter notes; -1 = it stands still
static constexpr double strokeSeconds = 0.10;            // how long the pick needs to cross the strings

// One step of the count: when it comes, and which column of the pattern it plays (-1 = nothing).
struct StrumMoment { double at = 0.0; int column = -1; juce::String count; bool onBeat = false, barStart = false; };
struct StrumLesson
{
    std::string key;                                     // what it was made for
    int block = -1, packed = -1, bars = 1, meter = 0;    // meter: the bar it is counted in, nearly always the one of the song
    double grid = 0.5, total = 4.0, oneShot = 0.0;       // step, whole length; oneShot > 0: one stroke rings this long
    bool letRing = false, fingers = false;               // fingers: plucked with thumb and fingers, not with a pick
    PnordeDiagramView::Picture chord;
    PnordeChordDiagram::Strip strip;
    std::vector<StrumMoment> moments;
    std::vector<int> hits;                               // the moments where something is struck
    const PnordeChordDiagram::Column* column(int moment) const
    {
        const int c = juce::isPositiveAndBelow(moment, static_cast<int>(moments.size())) ? moments[static_cast<size_t>(moment)].column : -1;
        return juce::isPositiveAndBelow(c, static_cast<int>(strip.columns.size())) ? &strip.columns[static_cast<size_t>(c)] : nullptr;
    }
    // The moment that is on at this beat.
    int at(double beat) const
    {
        int now = 0;
        for (int i = 0; i < static_cast<int>(moments.size()) && moments[static_cast<size_t>(i)].at <= beat + 1.0e-4; ++i) now = i;
        return now;
    }
} shownStrum;

void makeMyStrum()
{
    button(learnPage, strumTab, "YOUR STRUM", "How to play the strums of your song on your instrument, stroke by stroke.",
           [this] { stopLesson(); lesson = -1; strumTopic = true; lineTopic = drillTopic = false; strumChosen = -1; strumStep = 0; refreshLearnPage(); resized(); keepLearn(); });
    button(learnPage, strumLessonOn, "SWITCH ON STRUM PATTERNS", "Play the chords with strums that suit your genre and your player. You can change every one of them on page 3.", [this] { switchStrums(true); });
    tint(strumLessonOn, palette.amber);
    add(learnPage, strumSpeed); combos.push_back(&strumSpeed);
    strumSpeed.setTooltip("How fast HEAR IT plays. Start slow, and go faster when it feels easy.");
    strumSpeed.addItem("HALF SPEED", 1); strumSpeed.addItem("75 % SPEED", 2); strumSpeed.addItem("FULL SPEED", 3);
    strumSpeed.setSelectedId(3, juce::dontSendNotification);
    strumSpeed.onChange = [this] { if (sounding == aDrill) { stopPlaying(); playDrill(); } if (sounding == aRhythm) { const bool again = practising; stopPlaying(); if (again) playPractice(); else playStrum(); } keepLearn(); };
    makePractice();
}
void placeMyStrum()
{
    strumTab.setBounds(175, 206, 81, 24);
    strumSpeed.setBounds(358, 584, 120, 26);
    strumLessonOn.setBounds(361, 400, 200, 32);
}
// Is this topic open?
bool myStrum() const { return lesson < 0 && strumTopic && !lineTopic && !drillTopic; }
double strumSpeedNow() const { const int id = strumSpeed.getSelectedId(); return id == 1 ? 0.5 : id == 2 ? 0.75 : 1.0; }
double strumTempo() const { return tempoNow() * (sounding == aRhythm ? practising ? practiceAt.speed : strumSpeedNow() : 1.0); }

// ---- the strums of the song ------------------------------------------------------------------------
// One line of the list: a strum, what it is for (0 main, 1 variation, 2 fill, 3 a chord's own), how many
// chords play it, and the first of them.
struct StrumRow { int packed = -1, role = 0, chords = 0, block = -1; };
static constexpr int mostStrumRows = 7;
std::vector<StrumRow> strumRows() const
{
    std::vector<StrumRow> rows;
    if (!strumsOn || !result.valid || result.mode == PnordeBand::melodyOnly) return rows;
    std::vector<int> last;                               // the chord counted last, per row
    for (size_t s = 0; s < result.chords.size(); ++s)
    {
        const auto& c = result.chords[s];
        const int block = blockOfSlot(static_cast<int>(s)), pattern = PnordeStrum::patternOf(c.strumPacked);
        if (block < 0) continue;
        size_t r = 0;
        while (r < rows.size() && PnordeStrum::patternOf(rows[r].packed) != pattern) ++r;
        if (r == rows.size()) { rows.push_back({ c.strumPacked, c.role, 0, block }); last.push_back(-1); }
        rows[r].role = juce::jmin(rows[r].role, c.role);
        if (last[r] != block) { ++rows[r].chords; last[r] = block; }
    }
    std::stable_sort(rows.begin(), rows.end(), [](const StrumRow& a, const StrumRow& b) { return a.role < b.role; });
    if (static_cast<int>(rows.size()) > mostStrumRows) rows.resize(static_cast<size_t>(mostStrumRows));
    return rows;
}
// The STRUM cell with which this chord plays the pattern; -1 = it does not. pattern -1 = its first strum.
int strumOfBlock(int block, int pattern) const
{
    for (size_t s = 0; s < result.chords.size(); ++s)
        if (blockOfSlot(static_cast<int>(s)) == block && (pattern < 0 || PnordeStrum::patternOf(result.chords[s].strumPacked) == pattern)) return result.chords[s].strumPacked;
    return -1;
}

// ---- one lesson ------------------------------------------------------------------------------------
// The count at this beat of the strum: "1", "&", "e", "a". In 6/8 the eighth notes are counted.
juce::String countAt(double beat, int meter, bool& onBeat) const
{
    const double inBar = std::fmod(beat + 1.0e-6, PnordeMeter::barBeats(meter)) / (PnordeMeter::barBeats(meter) / juce::jmax(1, PnordeBand::beatsPerBar(meter)));
    const int whole = static_cast<int>(inBar + 1.0e-3);
    const double rest = inBar - whole;
    onBeat = rest < 0.01;
    const auto is = [rest](double x) { return std::abs(rest - x) < 0.01; };
    return onBeat ? juce::String(whole + 1) : is(0.5) ? "&" : is(0.25) ? "e" : is(0.75) ? "a" : is(1.0 / 3.0) ? "trip" : is(2.0 / 3.0) ? "let" : juce::String();
}
// Opens this chord with this strum. False: it is open already.
bool showStrumOf(int block, int packed)
{
    auto& s = shownStrum;
    const auto& v = voices[static_cast<size_t>(block)];
    const int on = learnInstrument(), setup = setupOf(on), index = PnordeStrum::patternOf(packed);
    const auto& p = PnordeStrum::pattern(index);
    const bool lock = hands().lockToStep;
    std::string key;
    for (int x : { block, packed, on, setup, result.noteLength, result.swing, result.meter, result.perBar, result.stepsPerSlot, lock ? 1 : 0 }) key += std::to_string(x) + ",";
    for (int i = 0; i < v.count; ++i) key += std::to_string(v.notes[static_cast<size_t>(i)]) + " ";
    if (key == s.key && !PnordeStrum::isEditable(index)) return false;
    s = {}; s.key = key; s.block = block; s.packed = packed; s.letRing = p.letRing;
    s.chord.set(v.notes.data(), v.count, on, packed, setup, result.noteLength);
    if (s.chord.stringed() && s.chord.board.valid && !s.chord.board.exact)
    {   // another instrument than the one that plays: hear the notes of the shape you see
        std::vector<int> notes;
        for (int k = 0; k < s.chord.board.neck.strings; ++k) if (const int n = s.chord.board.note(k); n >= 0) notes.push_back(n);
        std::sort(notes.begin(), notes.end()); notes.erase(std::unique(notes.begin(), notes.end()), notes.end());
        if (notes.size() > 1) s.chord.set(notes.data(), static_cast<int>(notes.size()), on, packed, setup, result.noteLength);
    }
    s.strip = PnordeChordDiagram::strip(p, PnordeStrum::gridOf(packed), s.chord.notes.data(), s.chord.count, s.chord.stringed() ? &s.chord.board : nullptr, on, 256, result.noteLength);
    const int columns = static_cast<int>(s.strip.columns.size());
    if (columns == 0) return true;
    // when every step comes: the same rules as performChords()
    s.meter = PnordeFlow::barAlone(index, result.meter, lock);
    const double bar = PnordeMeter::barBeats(s.meter), step = PnordeMidiExport::slotBeatsOf(result) / juce::jmax(1, result.stepsPerSlot);
    const double shuffle = result.swing > 0 ? result.swing / 100.0 : static_cast<double>(p.swing);
    s.grid = PnordeStrum::gridBeats(PnordeStrum::gridOf(packed));
    const double round = p.oneShot || lock ? step : columns * s.grid * (columns % 2 == 1 && shuffle > 0.501 ? 2.0 : 1.0);
    const auto fits = [round](double beats) { const double rest = std::fmod(beats, round); return rest < 1.0e-4 || round - rest < 1.0e-4; };
    while (s.bars < 16 && !fits(s.bars * bar)) ++s.bars;
    s.total = s.bars * bar;
    const bool once = index == 0 && !PnordeStrum::hasOwnGrid(packed);     // BLOCK: struck once, then held for as long as the chord lasts
    const double part = once ? s.total : p.oneShot || lock ? step : s.total;
    const auto put = [&](double at, double counted, int column)
    {
        StrumMoment m;
        m.at = at; m.column = column; m.count = countAt(counted, s.meter, m.onBeat);
        m.barStart = std::fmod(counted + 1.0e-6, bar) < 1.0e-3;
        s.moments.push_back(m);
    };
    for (int n = 0; n * part < s.total - 1.0e-6; ++n)
    {
        if (p.oneShot)
        {   // one stroke, then only counting
            const int units = juce::jmax(1, juce::roundToInt(part / quarters()));
            for (int u = 0; u < units; ++u) put(n * part + u * part / units, n * part + u * part / units, u == 0 ? 0 : -1);
        }
        else for (int k = 0; k * s.grid < part - 1.0e-6; ++k) put(n * part + PnordeStrum::slotTime(0.0, s.grid, shuffle, k), n * part + k * s.grid, k % columns);
    }
    if (p.oneShot) { s.oneShot = part; s.grid = quarters(); }
    for (int i = 0; i < static_cast<int>(s.moments.size()); ++i) if (const auto* c = s.column(i); c != nullptr && c->stroke != PnordeChordDiagram::none) s.hits.push_back(i);
    // a pick, or thumb and fingers?
    s.fingers = on == PnordeChordDiagram::guitar || on == PnordeChordDiagram::ukulele || on == PnordeChordDiagram::banjo;
    for (const auto& c : s.strip.columns) if (c.stroke == PnordeChordDiagram::down || c.stroke == PnordeChordDiagram::up || (c.stroke == PnordeChordDiagram::together && fingersFor(c, on)[0] == -2)) s.fingers = false;
    return true;
}
// Everything on this page that depends on the song.
void refreshMyStrum()
{
    const bool ready = result.valid && result.mode != PnordeBand::melodyOnly && !result.chords.empty() && !prog.empty() && static_cast<int>(voices.size()) == prog.size();
    if (ready && strumsOn) findStillPicture();
    if ((sounding == theSong || wholePractice()) && ready && strumsOn && !shownStrum.moments.empty() && prog.has(shownStrum.block)) { lessonPlay.setEnabled(true); return; }      // the song leads
    if (!ready || !strumsOn) shownStrum = {};
    else
    {
        const int block = prog.has(selected) ? selected : 0;
        int packed = strumOfBlock(block, strumChosen);
        if (packed < 0) packed = strumOfBlock(block, -1);
        if (packed < 0) shownStrum = {};
        else if (showStrumOf(block, packed))
        {
            strumStep = 0;
            if (sounding == aRhythm && machine != nullptr) if (auto tape = strumTape(); !tape.empty()) { if (practising) machine->start(std::move(tape)); else machine->replace(std::move(tape)); }      // a practice begins again
        }
    }
    const bool some = !shownStrum.moments.empty();
    strumStep = juce::jlimit(0, juce::jmax(0, static_cast<int>(shownStrum.moments.size()) - 1), strumStep);
    strumLessonOn.setVisible(ready && !strumsOn); strumSpeed.setVisible(some);
    lessonPlay.setVisible(some); lessonPlay.setEnabled(some); practiceButton.setVisible(some); practiceSongButton.setVisible(some && prog.size() > 1); practiceEvenButton.setVisible(some); practiceStillButton.setVisible(some && prog.size() > 1);
}

// ---- hearing it ------------------------------------------------------------------------------------
// The strum on its chord, for as many bars as it needs. Slower = the same tape, stretched.
PnordeHearLoop::Loop strumTape()
{
    if (shownStrum.moments.empty()) return {};
    return practising ? practiceTape() : strumAtSpeed(juce::jlimit(1, 8, shownStrum.bars), strumSpeedNow());
}
PnordeHearLoop::Loop strumAtSpeed(int howManyBars, double speed) const
{
    const auto& s = shownStrum;
    auto loop = PnordeMidiExport::patternLoop(result, s.chord.notes.data(), s.chord.count, s.packed, howManyBars, tempoNow() * speed, hands());
    for (auto& e : loop.events) e.beat /= speed;
    loop.length /= speed; loop.barBeats /= speed;
    return loop;
}
void playStrum()
{
    if (sounding == aRhythm) { const bool other = practising; stopPlaying(); if (!other) return; }
    if (startTape(strumTape(), aRhythm)) showPlayButtons();
}
// A click on a step: see it, and hear what it strikes.
void showStrumStep(int i)
{
    if (sounding != nothing) stopPlaying();
    strumStep = i;
    const auto* c = shownStrum.column(i);
    std::array<int, 12> notes {}; int n = 0;
    if (c != nullptr && c->stroke != PnordeChordDiagram::stop)
    {
        if (shownStrum.chord.stringed()) { for (int k = 0; k < shownStrum.strip.neck.strings && n < 12; ++k) if (c->fret[static_cast<size_t>(k)] >= 0) notes[static_cast<size_t>(n++)] = shownStrum.strip.neck.open[static_cast<size_t>(k)] + c->fret[static_cast<size_t>(k)]; }
        else for (const auto* hand : { &c->left, &c->right }) for (int m : *hand) if (n < 12) notes[static_cast<size_t>(n++)] = m;
    }
    if (n > 0 && onHear && hear.getToggleState()) onHear(notes.data(), n, 0.9);
    repaint();
}
// playTimer calls this while something plays. `beat` is the place on the tape, in quarter notes.
void followStrum(double beat)      // theSong and WHOLE SONG: the picture changes with the chords
{
    const int before = strumStep;
    bool all = strumBeat < 0.0;
    if (sounding == theSong || wholePractice())
    {
        if (!strumsOn || result.chords.empty()) return;
        if (sounding != theSong)
        {   // v0.21.0: the whole song as a practice. The round begins again when its end is reached
            beat = practiceFollow(beat);
            if (beat < 0.0) { strumBeat = -1.0; beat = 0.0; if (showStrumOf(juce::jmax(0, blockOfSlot(0)), result.chords.front().strumPacked)) repaint(28, 234, 868, 344); repaint(strumStage().toNearestInt()); return; }
            beat = std::fmod(beat, static_cast<double>(result.chords.size()) * PnordeMidiExport::slotBeatsOf(result));
        }
        const int slot = juce::jlimit(0, static_cast<int>(result.chords.size()) - 1, static_cast<int>(beat / PnordeMidiExport::slotBeatsOf(result) + 1.0e-6)), block = blockOfSlot(slot);
        if (block < 0 || block >= static_cast<int>(voices.size())) return;
        all = showStrumOf(block, result.chords[static_cast<size_t>(slot)].strumPacked) || all;
        strumBeat = beat;
    }
    else if (sounding == aRhythm) strumBeat = practising ? practiceFollow(beat) : beat * strumSpeedNow();
    else return;
    if (shownStrum.moments.empty()) return;
    strumStep = strumBeat < 0.0 ? 0 : shownStrum.at(std::fmod(strumBeat, shownStrum.total));      // below 0: PRACTICE counts, and the hand waits at the first stroke
    if (strumBeat < 0.0 && before == 0) all = false;
    if (all || strumPage_(before) != strumPage_(strumStep)) { repaint(28, 234, 868, 344); return; }
    repaint((shownStrum.chord.stringed() ? stringStage() : strumStage()).toNearestInt());
    if (before != strumStep) for (int i : { before, strumStep }) repaint(strumCellBounds(i).expanded(2.0f).toNearestInt());
}

// ---- where everything is ---------------------------------------------------------------------------
static juce::Rectangle<float> strumRowBounds(int i) { return { 28.0f, 240.0f + 48.0f * static_cast<float>(i), 200.0f, 45.0f }; }
static juce::Rectangle<float> strumStage() { return { 242.0f, 264.0f, 652.0f, 206.0f }; }                 // the big picture
static juce::Rectangle<float> stringStage() { return strumStage().withTrimmedLeft(176.0f); }              // ... beside the chord shape
static juce::Rectangle<float> strumLine() { return { 242.0f, 478.0f, 652.0f, 96.0f }; }                   // the count
// How many steps are shown at once: whole bars, 32 at most.
int strumPerPage() const
{
    const auto& m = shownStrum.moments;
    int bar = 1;
    while (bar < static_cast<int>(m.size()) && !m[static_cast<size_t>(bar)].barStart) ++bar;
    return juce::jmax(1, juce::jmin(static_cast<int>(m.size()), bar * juce::jmax(1, 32 / bar)));
}
int strumPage_(int step) const { return step / strumPerPage(); }
juce::Rectangle<float> strumCellBounds(int i) const
{
    const int per = strumPerPage();
    const float w = strumLine().getWidth() / static_cast<float>(per);
    return strumLine().withWidth(w).translated(w * static_cast<float>(i % per), 0.0f);
}
Spot myStrumSpot(juce::Point<float> p) const
{
    const auto rows = strumRows();
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) if (strumRowBounds(i).contains(p)) return { Spot::lessonRow, i, 2, {} };
    if (shownStrum.moments.empty()) return {};
    if (strumLine().contains(p))
        for (int first = strumPage_(strumStep) * strumPerPage(), i = first; i < juce::jmin(first + strumPerPage(), static_cast<int>(shownStrum.moments.size())); ++i) if (strumCellBounds(i).contains(p)) return { Spot::strumMoment, i, -1, {} };
    if (PnordeChordDiagram::isStringed(learnInstrument()))
        if (const int part = PnordeDiagramView::TuningBar::in(learnTuning(), learnInstrument()).at(p); part > 0) return { part == 1 ? Spot::tuningBox : Spot::capoBox, part, -1, {} };
    return {};
}
// A click on a moment of the strum, the tuning or the capo.
void myStrumDown(const Spot& s)
{
    if (s.kind == Spot::strumMoment) showStrumStep(s.index);
    else if (s.kind == Spot::tuningBox || s.kind == Spot::capoBox) tuningMenu(learnTuning(), learnInstrument(), s.index);
    else if (s.kind == Spot::lessonRow)
    {
        const auto rows = strumRows();
        if (!juce::isPositiveAndBelow(s.index, static_cast<int>(rows.size()))) return;
        const auto& row = rows[static_cast<size_t>(s.index)];
        if (sounding == theSong) stopPlaying();          // the song would lead away from it at once
        strumChosen = PnordeStrum::patternOf(row.packed); strumStep = 0;
        if (strumOfBlock(prog.has(selected) ? selected : 0, strumChosen) < 0) select(row.block); else { refreshLearnPage(); repaint(); }
    }
}
// The words under the mouse.
juce::String myStrumTip(const Spot& s) const
{
    if (s.kind == Spot::strumMoment)
    {
        const auto* c = shownStrum.column(s.index);
        static const char* words[] { "Nothing here: the hand moves on.", "Down: from the thick string to the thin one.", "Up: from the thin string to the thick one.", "Together.", "Stop: lay the hand on the strings." };
        const bool strings = shownStrum.chord.stringed();
        const int stroke = c == nullptr ? 0 : static_cast<int>(c->stroke);
        const auto what = strings ? juce::String(words[stroke]) : juce::String(stroke == 0 ? "Nothing here: the hands wait." : stroke == 4 ? "Let go." : stroke == 1 ? "Rolled, the low note first." : stroke == 2 ? "Rolled, the high note first." : "Together.");
        return "Count: " + shownStrum.moments[static_cast<size_t>(s.index)].count + "\n" + what + "\nClick to see and hear it.";
    }
    if (s.kind == Spot::lessonRow) return "Open this strum.";
    return {};
}

// ---- the hand: where is it at this beat? -----------------------------------------------------------
// The strings of a stroke, from the thick side to the thin side. {-1, -1} = none.
static std::pair<int, int> stringsOf(const PnordeChordDiagram::Column& c)
{
    int low = -1, high = -1;
    for (int s = 0; s < 6; ++s) if (c.fret[static_cast<size_t>(s)] >= 0) { if (low < 0) low = s; high = s; }
    return { low, high };
}
// Which finger plucks which string: 0 thumb, 1 index, 2 middle, 3 ring; -1 = not plucked. [0] = -2 when
// one hand cannot do it, then it is a strum. The usual rule: the thumb has the thick strings, every
// finger has a thin one, and no finger takes two.
static std::array<int, 6> fingersFor(const PnordeChordDiagram::Column& c, int instrument)
{
    static constexpr int home[3][6] { { 0, 0, 0, 1, 2, 3 }, { 0, 0, 1, 2, -1, -1 }, { 0, 0, 0, 1, 2, -1 } };      // guitar, ukulele, banjo
    const int which = instrument == PnordeChordDiagram::ukulele ? 1 : instrument == PnordeChordDiagram::banjo ? 2 : 0;
    std::array<int, 6> f; f.fill(-1);
    int last = -1;
    for (int s = 0; s < 6; ++s)
    {
        if (c.fret[static_cast<size_t>(s)] < 0) continue;
        const int finger = juce::jmax(last + 1, home[which][s]);
        if (finger > (which == 2 ? 2 : 3)) { f[0] = -2; return f; }
        f[static_cast<size_t>(s)] = last = finger;
    }
    return f;
}
// How many fingers the picture shows: three on ukulele and banjo, or four when this strum needs the ring finger.
int handSize() const
{
    int most = shownStrum.chord.instrument == PnordeChordDiagram::guitar ? 4 : 3;
    for (const auto& c : shownStrum.strip.columns)
        if (c.stroke != PnordeChordDiagram::none && c.stroke != PnordeChordDiagram::stop) for (int f : fingersFor(c, shownStrum.chord.instrument)) most = juce::jmax(most, f + 1);
    return most;
}
// Down (1) or up (-1)? A single picked string follows the hand: down on the steps 1, 3, 5, up between them.
int directionOf(int moment) const
{
    const auto* c = shownStrum.column(moment);
    if (c == nullptr) return 1;
    if (c->stroke == PnordeChordDiagram::up) return -1;
    if (c->stroke == PnordeChordDiagram::down) return 1;
    const auto [low, high] = stringsOf(*c);
    return low != high || shownStrum.oneShot > 0.0 || moment % 2 == 0 ? 1 : -1;
}
// Strings of the picture, from top to bottom.
float stringY(int s) const
{
    const auto area = stringStage();
    const int n = juce::jmax(2, shownStrum.strip.neck.strings);
    const float gap = stringGap();
    return area.getCentreY() - 6.0f + gap * (static_cast<float>(s) - static_cast<float>(n - 1) * 0.5f);
}
float stringGap() const { return juce::jmin(38.0f, 124.0f / static_cast<float>(juce::jmax(2, shownStrum.strip.neck.strings) - 1)); }
// The stroke before this beat and the one after it, among those `wanted` accepts. False: there is none.
template <typename Wanted>
bool strokesAround(double beat, Wanted&& wanted, int& before, int& after, double& since, double& until) const
{
    const auto& s = shownStrum;
    before = after = -1; since = until = 1.0e9;
    for (int i : s.hits)
    {
        if (!wanted(i)) continue;
        double ago = std::fmod(beat - s.moments[static_cast<size_t>(i)].at + 1.0e-4, s.total);
        if (ago < 0.0) ago += s.total;
        if (ago < since) { since = ago; before = i; }
        if (s.total - ago < until) { until = s.total - ago; after = i; }
    }
    return before >= 0;
}
double strumBeatOf(double seconds) const { return seconds * strumTempo() / 60.0; }
static constexpr float pickReach = 19.0f;                                 // half the height of the pick, with its outline
struct HandPlace { float y = 0.0f, away = 0.0f; bool touching = false; int direction = 1; double since = 0.0; };
// The pick: it crosses the strings of a stroke, then goes to where the next stroke begins.
HandPlace pickAt(double beat) const
{
    HandPlace h;
    int i = 0, j = 0; double since = 0.0, until = 0.0;
    const auto plays = [this](int m) { return shownStrum.column(m)->stroke != PnordeChordDiagram::stop && stringsOf(*shownStrum.column(m)).first >= 0; };
    if (!strokesAround(beat, plays, i, j, since, until)) { h.y = stringY(0) - 20.0f; h.away = 1.0f; return h; }
    const auto stage = stringStage();                                    // it never leaves its picture
    const auto ends = [this, stage](int m, float& from, float& to)
    {
        const auto [low, high] = stringsOf(*shownStrum.column(m));
        const float out = stringGap() * 0.62f;
        from = juce::jmax(stage.getY() + pickReach, stringY(low) - out); to = juce::jmin(stage.getBottom() - pickReach, stringY(high) + out);
        if (directionOf(m) < 0) std::swap(from, to);
    };
    float from = 0.0f, to = 0.0f, nextFrom = 0.0f, nextTo = 0.0f;
    ends(i, from, to); ends(j, nextFrom, nextTo);
    const double cross = juce::jmin(strumBeatOf(strokeSeconds), (since + until) * 0.45);
    h.direction = directionOf(i); h.since = since;
    if (since < cross) { h.touching = true; h.y = from + (to - from) * static_cast<float>(since / cross); return h; }
    const double back = juce::jmin(since + until - cross, 1.0);          // after a long wait it goes back within the last beat
    const float u = static_cast<float>(juce::jlimit(0.0, 1.0, 1.0 - until / back)), ease = u * u * (3.0f - 2.0f * u);
    h.y = to + (nextFrom - to) * ease;
    h.away = std::sin(juce::MathConstants<float>::pi * juce::jlimit(0.0f, 1.0f, u));
    if (std::abs(nextFrom - to) < stringGap()) h.y += static_cast<float>(h.direction) * 9.0f * h.away;      // down then up: it swings out and comes back
    h.y = juce::jlimit(stage.getY() + pickReach, stage.getBottom() - pickReach, h.y);
    return h;
}
// One finger: on which string it is (between two strings while it moves), and how it plucks.
HandPlace fingerAt(int finger, double beat) const
{
    HandPlace h;
    const auto stringFor = [this, finger](int m)
    {
        const auto f = fingersFor(*shownStrum.column(m), shownStrum.chord.instrument);
        for (int s = 0; s < 6; ++s) if (f[static_cast<size_t>(s)] == finger) return s;
        return -1;
    };
    int i = 0, j = 0; double since = 0.0, until = 0.0;
    h.direction = finger == 0 ? 1 : -1;                                  // the thumb plucks down, the fingers pull up
    if (!strokesAround(beat, [&](int m) { return shownStrum.column(m)->stroke != PnordeChordDiagram::stop && stringFor(m) >= 0; }, i, j, since, until))
    {
        const int n = shownStrum.strip.neck.strings, rest = juce::jlimit(0, n - 1, finger == 0 ? 1 : n - 4 + finger);
        h.y = stringY(rest); h.away = 1.0f; return h;
    }
    const double move = juce::jmin((since + until) * 0.45, strumBeatOf(0.25));
    const float u = static_cast<float>(juce::jlimit(0.0, 1.0, 1.0 - until / juce::jmax(1.0e-6, move)));
    const float a = stringY(stringFor(i)), b = stringY(stringFor(j));
    const double seconds = since * 60.0 / strumTempo();
    h.since = since; h.touching = seconds < 0.16;
    h.y = a + (b - a) * u * u * (3.0f - 2.0f * u) + static_cast<float>(h.direction) * stringGap() * 0.42f * static_cast<float>(std::exp(-seconds * 9.0) * juce::jmin(1.0, seconds * 40.0));
    return h;
}
// How strongly a string shakes at this beat, 0..1.2. `scratch` = it was struck, but the other hand mutes it.
float shake(int string, double beat, bool& scratch) const
{
    scratch = false;
    int i = 0, j = 0; double since = 0.0, until = 0.0;
    const auto touches = [&](int m) { const auto& c = *shownStrum.column(m); return c.stroke == PnordeChordDiagram::stop || c.fret[static_cast<size_t>(string)] >= 0; };
    if (!strokesAround(beat, touches, i, j, since, until)) return 0.0f;
    const auto& c = *shownStrum.column(i);
    if (c.stroke == PnordeChordDiagram::stop) return 0.0f;
    const auto [low, high] = stringsOf(c);
    if (high > low && !shownStrum.fingers)
    {   // the pick reaches it a little later than the first string
        const double part = directionOf(i) > 0 ? static_cast<double>(string - low) / (high - low) : static_cast<double>(high - string) / (high - low);
        since -= juce::jmin(strumBeatOf(strokeSeconds), (since + until) * 0.45) * (0.15 + 0.7 * part);
        if (since < 0.0) return 0.0f;
    }
    const double seconds = since * 60.0 / strumTempo(), rings = shownStrum.oneShot > 0.0 ? shownStrum.oneShot : c.length * shownStrum.grid;
    double loud = juce::jlimit(0.35, 1.2, static_cast<double>(c.power)) * std::exp(-seconds * 1.5);
    if (c.muted) { scratch = seconds < 0.22; return static_cast<float>(loud * 0.35 * std::exp(-seconds * 14.0)); }
    if (!shownStrum.letRing && since > rings) loud *= std::exp(-(since - rings) * 60.0 / strumTempo() * 14.0);
    return static_cast<float>(loud);
}

// ---- the pictures ----------------------------------------------------------------------------------
juce::Colour strokeColour(int moment) const
{ const auto* c = shownStrum.column(moment); return c == nullptr || c->stroke == PnordeChordDiagram::none ? palette.middle : c->stroke == PnordeChordDiagram::stop ? palette.coral : directionOf(moment) > 0 ? palette.teal : palette.amber; }
// A pick, its tip in the direction it moves.
void paintPick(juce::Graphics& g, float x, float y, int direction, bool touching, juce::Colour colour, float strength) const
{
    juce::Path p;
    p.startNewSubPath(-12.0f, -11.0f); p.quadraticTo(0.0f, -17.0f, 12.0f, -11.0f); p.quadraticTo(14.0f, 2.0f, 0.0f, 16.0f); p.quadraticTo(-14.0f, 2.0f, -12.0f, -11.0f); p.closeSubPath();
    p.applyTransform(juce::AffineTransform::scale(1.0f, static_cast<float>(direction)).translated(x, y));
    g.setColour(touching ? colour.withAlpha(strength) : palette.paper.withAlpha(0.75f * strength)); g.fillPath(p);
    g.setColour((touching ? PnordeStyle::readableOn(colour, palette.ink) : colour).withAlpha(strength)); g.strokePath(p, juce::PathStrokeType(touching ? 1.4f : 2.0f));
}
// The strings, as you see them when you look down at your guitar, and the hand that moves over them.
void paintStrumStrings(juce::Graphics& g) const
{
    const auto& s = shownStrum;
    const auto& k = s.strip.neck;
    const auto area = stringStage();
    const bool moving = strumBeat >= 0.0;
    const double beat = moving ? std::fmod(strumBeat, s.total) : s.moments[static_cast<size_t>(strumStep)].at;
    const auto* c = s.column(strumStep);
    const float left = area.getX() + 40.0f, right = area.getRight() - 104.0f, gap = stringGap();
    // v0.19.0, left-handed: the guitar is seen in a mirror (the neck points to the right). The thick string stays
    // on top and the count stays where it is.
    const bool lefty = PnordeHandedness::left();
    const auto turned = [&](juce::Rectangle<float> r) { return lefty ? r.withX(left + right - r.getRight()) : r; };
    const float side_ = lefty ? -1.0f : 1.0f, middle = (left + right) * 0.5f + 34.0f * side_;
    const float namesAt = lefty ? right + 3.0f : area.getX() + 6.0f, notesAt = lefty ? area.getX() + 8.0f : right + 3.0f;
    const float first = stringY(0), last = stringY(k.strings - 1);
    g.setColour(over(palette.teal, 0.07f)); g.fillRect(area);
    // where the hand works: the neck on the left, the sound hole under the strings
    g.setColour(palette.ink.withAlpha(0.06f)); g.fillRect(turned({ left, first - 9.0f, 74.0f, last - first + 18.0f }));
    g.setColour(palette.ink.withAlpha(0.16f)); for (float x : { 22.0f, 50.0f, 74.0f }) g.fillRect(turned({ left + x, first - 9.0f, 1.2f, last - first + 18.0f }));
    const auto hole = juce::Rectangle<float>(152.0f, 152.0f).withCentre({ middle, (first + last) * 0.5f });
    g.setColour(palette.ink.withAlpha(0.07f)); g.fillEllipse(hole);
    g.setColour(palette.ink.withAlpha(0.18f)); g.drawEllipse(hole, 1.2f); g.drawEllipse(hole.expanded(5.0f), 0.8f);
    const auto spell = namesOf(chordAt(s.block));
    const auto colour = strokeColour(strumStep);
    for (int t = 0; t < k.strings; ++t)
    {
        const float y = stringY(t), thick = juce::jmap(static_cast<float>(juce::jlimit(28, 76, k.open[static_cast<size_t>(t)])), 28.0f, 76.0f, 3.2f, 1.1f);
        const int fretted = s.chord.board.fret[static_cast<size_t>(t)];
        bool scratch = false;
        const float loud = moving ? shake(t, beat, scratch) : 0.0f;
        const bool now = !moving && c != nullptr && c->stroke != PnordeChordDiagram::stop && c->fret[static_cast<size_t>(t)] >= 0;
        const auto line = now ? colour : palette.ink.interpolatedWith(palette.teal, juce::jlimit(0.0f, 1.0f, loud * 1.4f)).withAlpha(fretted < 0 && loud < 0.02f ? 0.28f : 0.80f);
        if (loud > 0.02f)
        {
            const float wide = juce::jmin(gap * 0.30f, 9.0f) * loud, phase = static_cast<float>(std::sin(strumBeat * 60.0 / strumTempo() * 110.0 + t));
            juce::Path body, wave;
            wave.startNewSubPath(left, y); body.startNewSubPath(left, y);
            for (int i = 1; i <= 20; ++i) { const float u = static_cast<float>(i) / 20.0f, bow = std::sin(juce::MathConstants<float>::pi * u); wave.lineTo(left + (right - left) * u, y + wide * phase * bow); body.lineTo(left + (right - left) * u, y - wide * bow); }
            for (int i = 19; i >= 0; --i) { const float u = static_cast<float>(i) / 20.0f; body.lineTo(left + (right - left) * u, y + wide * std::sin(juce::MathConstants<float>::pi * u)); }
            g.setColour(palette.teal.withAlpha(0.22f)); g.fillPath(body);
            g.setColour(line); g.strokePath(wave, juce::PathStrokeType(thick));
        }
        else { g.setColour(line); g.fillRect(left, y - thick * 0.5f, right - left, now ? thick + 1.4f : thick); }
        g.setFont(font(12.5f, true)); g.setColour(PnordeStyle::readableOn(palette.paper, palette.coral));
        PnordeText::draw(g, k.name[static_cast<size_t>(t)], juce::Rectangle<float>(namesAt, y - 9.0f, 28.0f, 18.0f), juce::Justification::centred);
        g.setColour(palette.ink.withAlpha(fretted < 0 ? 0.45f : 0.9f)); g.setFont(font(11.5f, loud > 0.1f || now));
        PnordeText::draw(g, fretted < 0 ? juce::String("x") : juce::String(spell.name(s.chord.board.note(t), false)), juce::Rectangle<float>(notesAt, y - 9.0f, 26.0f, 18.0f), juce::Justification::centred);
        if (scratch || (now && c->muted)) { g.setColour(palette.coral); g.setFont(font(15.0f, true)); PnordeText::draw(g, "x", juce::Rectangle<float>(middle - 8.0f, y - 10.0f, 16.0f, 20.0f), juce::Justification::centred); }
    }
    // the hand
    const bool stopped = c != nullptr && c->stroke == PnordeChordDiagram::stop;
    if (stopped) { g.setColour(palette.coral.withAlpha(0.55f)); g.fillRoundedRectangle(middle - 15.0f, first - 12.0f, 30.0f, last - first + 24.0f, 12.0f); }
    if (s.fingers)
    {
        static const char* called[4] { "thumb", "index", "middle", "ring" };
        const int many = handSize();
        const auto plucks = c != nullptr ? fingersFor(*c, s.chord.instrument) : std::array<int, 6> { -1, -1, -1, -1, -1, -1 };
        for (int f = 0; f < many; ++f)
        {
            const float x = middle + (-70.0f + 48.0f * static_cast<float>(f)) * side_;
            auto h = fingerAt(f, beat);
            if (!moving) h.touching = std::find(plucks.begin(), plucks.end(), f) != plucks.end();
            const auto tone = f == 0 ? palette.amber : palette.teal;
            const auto tip = juce::Rectangle<float>(22.0f, 22.0f).withCentre({ x, h.y });
            g.setColour(h.touching ? tone : palette.paper.withAlpha(0.8f)); g.fillEllipse(tip);
            g.setColour(tone.withAlpha(h.away > 0.5f ? 0.4f : 1.0f)); g.drawEllipse(tip, 2.0f);
            if (h.touching) PnordeDiagramView::arrow(g, tip.reduced(5.0f, 4.0f), h.direction > 0, 1.8f);
            g.setColour(palette.ink.withAlpha(h.touching ? 1.0f : 0.65f)); g.setFont(font(11.0f, h.touching));
            PnordeText::draw(g, called[f], juce::Rectangle<float>(x - 26.0f, area.getBottom() - 19.0f, 52.0f, 15.0f), juce::Justification::centred);
        }
    }
    else if (moving)
    {
        const auto h = pickAt(beat);
        const auto tone = h.direction > 0 ? palette.teal : palette.amber;
        if (h.touching) for (int i = 2; i > 0; --i) { const auto was = pickAt(beat - strumBeatOf(0.018 * i)); if (was.touching) paintPick(g, middle, was.y, h.direction, true, tone, 0.34f / static_cast<float>(i)); }
        paintPick(g, middle + 16.0f * h.away * side_, h.y, h.touching ? h.direction : (h.away > 0.0f ? -h.direction : h.direction), h.touching, tone, h.touching ? 1.0f : 0.7f);
    }
    else if (c != nullptr && c->stroke != PnordeChordDiagram::none && !stopped)
    {   // standing still: the whole way of this stroke as one arrow, the pick at its beginning
        const auto [low, high] = stringsOf(*c);
        if (low >= 0)
        {
            const float top = stringY(low) - gap * 0.62f, bottom = stringY(high) + gap * 0.62f;
            const int direction = directionOf(strumStep);
            g.setColour(colour.withAlpha(0.9f)); PnordeDiagramView::arrow(g, { middle - 12.0f, top, 24.0f, bottom - top }, direction > 0, 4.0f);
            paintPick(g, middle + 34.0f * side_, direction > 0 ? top + 6.0f : bottom - 6.0f, direction, true, colour, 1.0f);
        }
    }
    // the count, big, and the word for the stroke
    const auto side = juce::Rectangle<float>(area.getRight() - 74.0f, area.getY(), 70.0f, area.getHeight());
    if (practiceCounts()) { paintPracticeCount(g, side.withTrimmedTop(40.0f).withHeight(70.0f)); return; }
    const auto& m = s.moments[static_cast<size_t>(strumStep)];
    g.setColour(palette.ink.withAlpha(m.onBeat ? 1.0f : 0.7f)); g.setFont(font(m.count.length() > 2 ? 24.0f : 44.0f, true));
    PnordeText::draw(g, m.count, side.withTrimmedTop(38.0f).withHeight(54.0f), juce::Justification::centred);
    const juce::String word = c == nullptr || c->stroke == PnordeChordDiagram::none ? juce::String() : stopped ? "STOP" : s.fingers ? "PLUCK" : directionOf(strumStep) > 0 ? "DOWN" : "UP";
    g.setColour(PnordeStyle::readableOn(palette.paper, colour)); g.setFont(font(17.0f, true));
    PnordeText::draw(g, word, side.withTrimmedTop(104.0f).withHeight(24.0f), juce::Justification::centred);
}
// Both hands on the keys.
void paintStrumKeys(juce::Graphics& g) const
{
    static const bool black[12] { false, true, false, true, false, false, true, false, true, false, true, false };
    static const int white[12] { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    const auto& s = shownStrum;
    const bool moving = strumBeat >= 0.0;
    const double beat = moving ? std::fmod(strumBeat, s.total) : s.moments[static_cast<size_t>(strumStep)].at;
    std::array<std::vector<int>, 2> all;                 // every key a hand needs in this strum
    for (const auto& c : s.strip.columns) for (int h = 0; h < 2; ++h) for (int n : h == 0 ? c.left : c.right) if (std::find(all[static_cast<size_t>(h)].begin(), all[static_cast<size_t>(h)].end(), n) == all[static_cast<size_t>(h)].end()) all[static_cast<size_t>(h)].push_back(n);
    int low = 127, high = 0;
    for (auto& hand : all) { std::sort(hand.begin(), hand.end()); if (!hand.empty()) { low = juce::jmin(low, hand.front()); high = juce::jmax(high, hand.back()); } }
    if (high < low) return;
    // the first and the last key of the picture: whole octaves around this strum, three at least. Or (KEEP KEYS STILL) from
    // the C or F below the lowest note of all your chords to the E or B above the highest, two octaves at least
    int firstKey = low / 12 * 12, lastKey = high / 12 * 12 + 11;
    while (lastKey - firstKey < 35) { if (firstKey > 0 && (lastKey - firstKey) / 12 % 2 == 0) firstKey -= 12; else lastKey += 12; }
    if (practiceStill && stillPicture.high >= stillPicture.low)
    {
        const int least = juce::jmin(low, stillPicture.low), most = juce::jmax(high, stillPicture.high);
        firstKey = least / 12 * 12 + (least % 12 >= 5 ? 5 : 0); lastKey = most / 12 * 12 + (most % 12 <= 4 ? 4 : 11);
        while (lastKey - firstKey < 23) lastKey += lastKey % 12 == 4 ? 7 : 5;
    }
    const auto whiteOf = [](int n) { return n / 12 * 7 + white[n % 12]; };
    const auto area = strumStage();
    const auto keys = area.withTrimmedTop(46.0f).withTrimmedBottom(6.0f);
    const float w = keys.getWidth() / static_cast<float>(whiteOf(lastKey) - whiteOf(firstKey) + 1);
    const auto keyX = [&](int n) { return keys.getX() + w * static_cast<float>(whiteOf(n) - whiteOf(firstKey)) + (black[n % 12] ? w * 0.68f : 0.0f); };
    // the stroke of a hand (or of one key of it) that is on now, and how far the hand is up
    const auto pressed = [&](int h, int note, float& up)
    {
        const auto uses = [&](int m) { const auto& c = *s.column(m); const auto& hand = h == 0 ? c.left : c.right; return c.stroke != PnordeChordDiagram::stop && !hand.empty() && (note < 0 || std::find(hand.begin(), hand.end(), note) != hand.end()); };
        up = 1.0f;
        if (!moving) { const auto* c = s.column(strumStep); const bool on = c != nullptr && c->stroke != PnordeChordDiagram::none && uses(strumStep); up = on ? 0.0f : 1.0f; return on; }
        int i = 0, j = 0; double since = 0.0, until = 0.0;
        if (!strokesAround(beat, uses, i, j, since, until)) return false;
        const auto& c = *s.column(i);
        const double holds = juce::jmin(s.oneShot > 0.0 ? s.oneShot : c.length * s.grid, since + until - juce::jmin(0.12, (since + until) * 0.3));
        if (note >= 0 && c.stroke != PnordeChordDiagram::together)
        {   // rolled: one key after the other
            std::vector<int> order = c.left; order.insert(order.end(), c.right.begin(), c.right.end()); std::sort(order.begin(), order.end());
            const int place = static_cast<int>(std::find(order.begin(), order.end(), note) - order.begin());
            since -= strumBeatOf(0.022) * (c.stroke == PnordeChordDiagram::down ? place : static_cast<int>(order.size()) - 1 - place);
        }
        const bool on = since >= 0.0 && since < holds;
        up = on ? 0.0f : static_cast<float>(juce::jmin(juce::jlimit(0.0, 1.0, (since - holds) * 9.0), juce::jlimit(0.0, 1.0, until * 9.0)));
        return on;
    };
    g.setColour(over(palette.teal, 0.07f)); g.fillRect(area);
    std::map<int, int> finger, side;
    for (int h = 0; h < 2; ++h)
    {
        const auto& hand = all[static_cast<size_t>(h)];
        if (hand.empty()) continue;
        for (int n : hand) side[n] = h;
        const auto number = [&](const std::vector<int>& notes)
        {
            if (notes.empty() || notes.size() > 5) return false;
            const auto f = PnordeHands::handFingers(notes.data(), static_cast<int>(notes.size()), h == 0);
            for (size_t i = 0; i < notes.size(); ++i) if (f[i] == 0) return false;
            for (size_t i = 0; i < notes.size(); ++i) finger[notes[i]] = f[i];
            return true;
        };
        if (!number(hand)) for (const auto& c : s.strip.columns) number(h == 0 ? c.left : c.right);      // the hand has to move: the fingers of each stroke
        // the hand above the keys
        float up = 1.0f; const bool on = pressed(h, -1, up);
        const auto tone = h == 0 ? palette.amber : palette.teal;
        const float x = keyX(hand.front()), end = keyX(hand.back()) + (black[hand.back() % 12] ? w * 0.64f : w), y = keys.getY() - 7.0f - 11.0f * up;
        g.setColour(tone.withAlpha(on ? 1.0f : 0.55f)); g.fillRoundedRectangle(x, y, end - x, 5.0f, 2.5f);
        for (int n : hand) g.fillRect(keyX(n) + (black[n % 12] ? w * 0.32f : w * 0.5f) - 1.5f, y + 3.0f, 3.0f, 8.0f);
        g.setFont(font(11.0f, true)); g.setColour(palette.ink.withAlpha(on ? 1.0f : 0.7f));
        const auto words = juce::Rectangle<float>(0.0f, y - 16.0f, 92.0f, 14.0f).withX(juce::jlimit(area.getX() + 2.0f, area.getRight() - 94.0f, (x + end) * 0.5f - 46.0f));
        PnordeText::draw(g, h == 0 ? "LEFT HAND" : "RIGHT HAND", words, juce::Justification::centred);
    }
    const auto spell = namesOf(chordAt(s.block));
    for (int pass = 0; pass < 2; ++pass)
        for (int n = firstKey; n <= lastKey; ++n)
        {
            const bool dark = black[n % 12];
            if (dark != (pass == 1)) continue;
            const auto owner = side.find(n);
            float up = 1.0f;
            const bool on = owner != side.end() && pressed(owner->second, n, up);
            const juce::Rectangle<float> key(keyX(n), keys.getY(), dark ? w * 0.64f : w, dark ? keys.getHeight() * 0.62f : keys.getHeight());
            const auto shown = key.withTrimmedTop(on ? 4.0f : 0.0f).reduced(dark ? 0.0f : 0.6f, 0.0f);
            const auto tone = owner == side.end() ? juce::Colours::white : owner->second == 0 ? palette.amber : palette.teal;
            const auto body = dark ? juce::Colour(0xff15181f) : juce::Colour(0xfff1efe8);
            const auto fill = owner == side.end() ? body : on ? tone : body.interpolatedWith(tone, 0.22f);
            g.setColour(fill); g.fillRect(shown);
            g.setColour(juce::Colours::black.withAlpha(0.5f)); g.drawRect(key, 0.8f);
            if (owner == side.end())
            {
                if (n % 12 == 0 && w > 12.0f) { g.setColour(juce::Colours::black.withAlpha(0.45f)); g.setFont(font(10.0f)); PnordeText::draw(g, "C" + juce::String(n / 12 - 1), key.withTop(key.getBottom() - 15.0f), juce::Justification::centred); }
                continue;
            }
            if (on) { g.setColour(tone.withAlpha(0.5f)); g.drawRect(shown.expanded(1.5f), 2.0f); }
            const float r = juce::jmin(11.0f, w * 0.42f);
            const auto spot = juce::Rectangle<float>(r * 2.0f, r * 2.0f).withCentre({ key.getCentreX(), key.getBottom() - 30.0f - r + (on ? 2.0f : 0.0f) });
            if (const auto f = finger.find(n); f != finger.end())
            {
                g.setColour(juce::Colour(0xff10141d)); g.fillEllipse(spot);
                g.setColour(juce::Colours::white); g.setFont(font(r * 1.45f, true)); PnordeText::draw(g, juce::String(f->second), spot, juce::Justification::centred);
            }
            g.setColour(fill.contrasting(1.0f)); g.setFont(font(juce::jlimit(8.5f, 13.0f, w * 0.55f), true));
            PnordeText::draw(g, juce::String(spell.name(n, false)), key.withTop(key.getBottom() - 21.0f).expanded(3.0f, 0.0f), juce::Justification::centred);
        }
}
// The count, one box for every step.
void paintStrumLine(juce::Graphics& g) const
{
    const auto& s = shownStrum;
    const int per = strumPerPage(), start = strumPage_(strumStep) * per;
    for (int i = start; i < juce::jmin(start + per, static_cast<int>(s.moments.size())); ++i)
    {
        const auto& m = s.moments[static_cast<size_t>(i)];
        const auto cell = strumCellBounds(i);
        if (!g.clipRegionIntersects(cell.expanded(2.0f).toNearestInt())) continue;
        const auto* c = s.column(i);
        const bool now = i == strumStep, hot = hover.kind == Spot::strumMoment && hover.index == i;
        const auto box = over(now ? palette.amber : palette.middle, now ? 0.30f : hot ? 0.60f : m.onBeat ? 0.34f : 0.20f);
        g.setColour(box); g.fillRect(cell.reduced(0.8f, 0.0f));
        if (now) { g.setColour(palette.amber); g.fillRect(cell.reduced(0.8f, 0.0f).withHeight(3.0f)); }
        if (m.barStart) { g.setColour(palette.ink.withAlpha(0.8f)); g.fillRect(cell.getX(), cell.getY(), 1.6f, cell.getHeight()); }
        const auto body = cell.withTrimmedTop(6.0f).withTrimmedBottom(26.0f).reduced(2.0f, 0.0f);
        const auto tone = PnordeStyle::readableOn(box, strokeColour(i));
        if (c != nullptr && c->stroke != PnordeChordDiagram::none)
        {
            const float power = juce::jlimit(0.45f, 1.0f, c->power);
            if (!s.chord.stringed())
            {   // right hand above, left hand below; as wide as it is held
                if (c->stroke == PnordeChordDiagram::stop) { g.setColour(tone); g.setFont(font(13.0f, true)); PnordeText::draw(g, "x", body, juce::Justification::centred); }
                else for (int h = 0; h < 2; ++h)
                    if (const auto& hand = h == 0 ? c->right : c->left; !hand.empty())
                    {
                        const float tall = body.getHeight() * 0.5f - 3.0f, high = tall * power, long_ = juce::jlimit(5.0f, body.getWidth(), body.getWidth() * (s.oneShot > 0.0 ? 1.0f : c->length));
                        const juce::Rectangle<float> bar(body.getX(), body.getY() + static_cast<float>(h) * (tall + 5.0f) + (tall - high), long_, high);
                        g.setColour(h == 0 ? palette.teal : palette.amber); g.fillRect(bar);
                        if (bar.getWidth() > 14.0f && high > 11.0f) { g.setColour((h == 0 ? palette.teal : palette.amber).contrasting(1.0f)); g.setFont(font(10.5f, true)); PnordeText::draw(g, h == 0 ? "R" : "L", bar, juce::Justification::centred); }
                    }
            }
            else if (c->stroke == PnordeChordDiagram::stop) { g.setColour(tone); g.setFont(font(18.0f, true)); PnordeText::draw(g, "x", body, juce::Justification::centred); }
            else if (c->stroke == PnordeChordDiagram::together && (s.fingers || stringsOf(*c).first == stringsOf(*c).second))
            {   // the strings that are plucked, the thick one on top as in the picture above
                const int n = juce::jmax(2, s.strip.neck.strings);
                const auto f = s.fingers ? fingersFor(*c, s.chord.instrument) : std::array<int, 6> { 1, 1, 1, 1, 1, 1 };
                for (int k = 0; k < n; ++k)
                {
                    const float y = body.getY() + 4.0f + (body.getHeight() - 8.0f) * static_cast<float>(k) / static_cast<float>(n - 1);
                    g.setColour(palette.ink.withAlpha(0.16f)); g.fillRect(cell.getX(), y - 0.4f, cell.getWidth(), 0.8f);
                    if (c->fret[static_cast<size_t>(k)] < 0) continue;
                    const float r = juce::jlimit(2.4f, 5.0f, cell.getWidth() * 0.2f) * (0.6f + 0.4f * power);
                    g.setColour(!s.fingers ? tone : f[static_cast<size_t>(k)] == 0 ? palette.amber : palette.teal); g.fillEllipse(juce::Rectangle<float>(r * 2.0f, r * 2.0f).withCentre({ cell.getCentreX(), y }));
                }
            }
            else
            {   // how long the arrow is = how loud
                g.setColour(tone);
                PnordeDiagramView::arrow(g, body.withSizeKeepingCentre(juce::jmin(body.getWidth(), 22.0f), body.getHeight() * power), directionOf(i) > 0, juce::jlimit(1.6f, 4.0f, cell.getWidth() * 0.10f));
                if (c->muted) { g.setColour(palette.coral); g.setFont(font(13.0f, true)); PnordeText::draw(g, "x", body.withHeight(16.0f).translated(juce::jmin(9.0f, cell.getWidth() * 0.28f), body.getHeight() * 0.5f - 8.0f), juce::Justification::centred); }
            }
        }
        g.setColour(PnordeStyle::readableOn(box, palette.ink).withAlpha(m.onBeat || now ? 1.0f : 0.72f)); g.setFont(font(m.onBeat ? 15.0f : 13.0f, m.onBeat || now));
        if (m.count.length() < 3 || cell.getWidth() > 26.0f) PnordeText::draw(g, m.count, cell.withTop(cell.getBottom() - 23.0f).expanded(4.0f, 0.0f), juce::Justification::centred);
    }
}
// The page.
void paintMyStrum(juce::Graphics& g)
{
    const auto& s = shownStrum;
    if (s.moments.empty())
    {
        const bool resting = !prog.empty() && static_cast<int>(voices.size()) != prog.size();
        const bool silent = result.valid && result.mode == PnordeBand::melodyOnly;
        g.setColour(palette.ink); g.setFont(font(19.0f, true));
        PnordeText::draw(g, prog.empty() ? "Add chords first: page 1, or GENERATE there." : resting ? "The melody uses your CHORD lane now, so these chords are resting." : silent ? "MELODY only: the chords are silent." : "These are BLOCK chords: all notes together, held until the next chord.",
                         juce::Rectangle<float>(28.0f, 330.0f, 866.0f, 28.0f), juce::Justification::centred);
        if (!prog.empty() && !resting && !silent)
        {
            g.setFont(font(13.5f)); g.setColour(palette.ink.withAlpha(0.85f));
            PnordeText::draw(g, "Switch the strums on, and this page shows you how to play them on your instrument.", juce::Rectangle<float>(28.0f, 360.0f, 866.0f, 22.0f), juce::Justification::centred);
        }
        return;
    }
    if (g.clipRegionIntersects({ 28, 236, 202, 340 }))
    {
        static const char* titles[4] { "MOST BARS", "NOW AND THEN", "END OF A PHRASE", "YOUR CHOICE" };        // (ChordSlot::role)
        const juce::Colour tones[4] { palette.teal, palette.amber, palette.coral, palette.lavender };
        const auto rows = strumRows();
        for (int i = 0; i < static_cast<int>(rows.size()); ++i)
        {
            const auto& row = rows[static_cast<size_t>(i)];
            const auto r = strumRowBounds(i);
            const auto tone = tones[juce::jlimit(0, 3, row.role)];
            const bool on = PnordeStrum::patternOf(row.packed) == PnordeStrum::patternOf(s.packed), hot = hover.kind == Spot::lessonRow && hover.index == i;
            const auto body = over(tone, on ? 0.50f : hot ? 0.30f : 0.12f), ink = PnordeStyle::readableOn(body, palette.ink);
            g.setColour(body); g.fillRect(r); if (on) { g.setColour(tone); g.fillRect(r.withWidth(4.0f)); }
            const auto text = r.toNearestInt().withTrimmedLeft(10).withTrimmedRight(6);
            g.setColour(ink.withAlpha(0.85f)); g.setFont(font(10.5f, true));
            PnordeText::draw(g, titles[juce::jlimit(0, 3, row.role)], text.withHeight(16).translated(0, 4), juce::Justification::centredLeft);
            PnordeText::draw(g, juce::String(row.chords) + (row.chords == 1 ? " chord" : " chords"), text.withHeight(16).translated(0, 4), juce::Justification::centredRight);
            g.setColour(ink); g.setFont(font(13.0f, true));
            PnordeText::fitted(g, juce::String(PnordeStrum::pattern(PnordeStrum::patternOf(row.packed)).name), text.withTrimmedTop(20).withHeight(20), juce::Justification::centredLeft, 1, 0.6f);
        }
    }
    if (g.clipRegionIntersects({ 242, 234, 652, 28 }))
    {
        g.setColour(palette.ink); g.setFont(font(19.0f, true));
        PnordeText::fitted(g, juce::String(PnordeStrum::pattern(PnordeStrum::patternOf(s.packed)).name) + (s.meter == result.meter ? juce::String() : "   in " + juce::String(PnordeMeter::shortName(s.meter))),
                           242, 236, 400, 24, juce::Justification::centredLeft, 1, 0.6f);
        g.setFont(font(15.0f, true)); g.setColour(PnordeStyle::readableOn(palette.paper, practising ? palette.amber : palette.lavender));
        if (practising) PnordeText::fitted(g, practiceWords(), 620, 236, 274, 24, juce::Justification::centredRight, 1, 0.6f);
        else PnordeText::fitted(g, nameOf(chordAt(s.block)) + "   on " + juce::String(PnordeChordDiagram::instrumentName(s.chord.instrument)).toLowerCase(), 652, 236, 242, 24, juce::Justification::centredRight, 1, 0.6f);
    }
    if (s.chord.stringed())
    {
        const auto chart = strumStage().withWidth(168.0f);
        if (g.clipRegionIntersects(chart.toNearestInt()))
        {
            const auto letters = namesOf(chordAt(s.block));
            g.setColour(over(palette.teal, 0.07f)); g.fillRect(chart);
            PnordeDiagramView::fretboard(g, chart.reduced(4.0f, 6.0f), s.chord.board, diagramLook(), 1.0f, nullptr, &letters, neckStill() ? juce::jmin(stillPicture.firstFret, s.chord.board.base) : 0, neckStill() ? stillPicture.lastFret - juce::jmin(stillPicture.firstFret, s.chord.board.base) + 1 : 5);
        }
        if (g.clipRegionIntersects(stringStage().toNearestInt())) paintStrumStrings(g);
        if (g.clipRegionIntersects(learnTuning().toNearestInt())) PnordeDiagramView::paintTuningBar(g, PnordeDiagramView::TuningBar::in(learnTuning(), learnInstrument()), learnInstrument(), setupOf(learnInstrument()), diagramLook());
    }
    else if (g.clipRegionIntersects(strumStage().toNearestInt()))
    {
        paintStrumKeys(g);
        if (practiceCounts()) paintPracticeCount(g, strumStage().withSizeKeepingCentre(80.0f, 80.0f));
    }
    if (g.clipRegionIntersects(strumLine().toNearestInt())) paintStrumLine(g);
}
