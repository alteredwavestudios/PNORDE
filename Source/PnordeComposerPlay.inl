// ============================================================================
// PnordeComposerPlay.inl - v0.13.0 COMPOSITION: hearing it
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT DOES
//   PLAY          plays the progression round and round exactly as APPLY writes it, bass and
//                 slides too, also while the DAW stands still. STRUM off = BLOCK chords.
//   HEAR          a chord you click sounds once
//   the marks     every stroke of the rhythm as a small arrow, line or dot on the chord
//                 blocks, so you SEE the strum without playing anything
//   the line      shows where PLAY is; a click on a chord makes it go on from there
//                 v0.18.0: on the STRUM page the marks and the line are on the cards
//                 (paintStrokes() and cardLine() in PnordeComposerCards.inl)
//
// HOW IT WORKS
//   `machine` is the tape machine of the processor (PnordeHearLoop.h). This file makes the
//   tapes: songTape() for the progression, the LEARN page and the rhythm picker bring
//   their own. `sounding` says whose tape is in it. While something plays, playTimer looks
//   30 times a second where the machine is and moves the line.
//   Every change of the chords ends in update(), and update() calls tapeChanged(): the
//   music changes while it plays, it does not start again.
//
// HOW TO CHANGE IT
//   what PLAY plays       songTape()
//   how the strum looks   paintMarks()
// ============================================================================
enum Sounding { nothing, theSong, aLesson, aRhythm, aLine, aDrill };      // aLine: LEARN, YOUR LINE (v0.21.0). aDrill: LEARN, PRACTICE (v0.25.3)
Sounding sounding = nothing;
std::vector<PnordeHearLoop::Stroke> marks;               // the strum of the whole progression, in quarter notes
std::vector<double> cardStarts;                          // LEARN: when each chord of the lesson starts
int playingBlock = -1, playingCard = -1;
double playingBeat = -1.0;                               // where the line is, in beats of the strip; -1 = nowhere
juce::uint32 startedAt = 0;
bool saidNoSound = false;
juce::TimedCallback playTimer { [this] { followPlaying(); } };

// Quarter notes in one beat of the strip (in 6/8 a beat of the strip is an eighth note).
double quarters() const { return PnordeMeter::barBeats(meterNow) / static_cast<double>(juce::jmax(1, barBeats())); }
// The speed of the song in beats per minute.
double tempoNow() const { return juce::jlimit(20.0, 400.0, tempo ? tempo() : bpm); }
// How your synth can bend and press notes (OUT decides).
PnordeMidiExport::Playing hands() const { return howToPlay ? howToPlay() : PnordeMidiExport::Playing {}; }
// The name of a note. The table holds UTF-8 (sharp and flat signs), so it needs decoding.
// v0.21.0: the name it has in YOUR key: G sharp in B major, A flat in E flat major (PnordeSpelling.h).
const PnordeSpelling::Names& keyNames() const
{
    const int steps = PnordeTheory::scaleNotes(0, scaleNow());
    if (steps != namedSteps || keyNow != namedKey) { namedSteps = steps; namedKey = keyNow; namedAs = { keyNow, steps }; }
    return namedAs;
}
mutable PnordeSpelling::Names namedAs;
mutable int namedSteps = -1, namedKey = -1;
juce::String rootText(int pitchClass) const { return utf8(keyNames().of(pitchClass)); }
// The root of a chord. A diminished one leads up to the next chord, so it takes the sharp name.
std::string rootOf(const Chord& c) const
{
    const auto degree = PnordeTheory::notesOf(c);
    const auto has = [&](int up) { return (degree >> PnordeTheory::pc(c.root + up) & 1) != 0; };
    return keyNames().root(c.root, has(3) && has(6) && !has(7) && !c.power);
}
// The same inside a chord: the third of E is G sharp, not A flat.
juce::String spelled(const Chord& c, int note) const { return utf8(PnordeTheory::spell(c, note, rootOf(c).c_str())); }
// The same for the letters inside a picture.
PnordeChordDiagram::Spelling namesOf(const Chord& c) const
{ PnordeChordDiagram::Spelling s; const auto root = rootOf(c); for (int n : { 1, 3, 6, 8, 10 }) { const auto name = PnordeTheory::spell(c, n, root.c_str()); s.sharp[static_cast<size_t>(n)] = name.size() > 1 && name[3] == '\xaf'; } return s; }

// The progression as PNORDE will play it after APPLY.
PnordeHearLoop::Loop songTape() const
{
    if (!result.valid) return {};
    return PnordeMidiExport::hearLoop(result, tempoNow(), hands(), result.mode != PnordeBand::melodyOnly, result.mode != PnordeBand::chordsOnly);
}
// One rhythm on a chord (-1 = the selected one), for the list of strums and the cards. packed = pattern and note value.
PnordeHearLoop::Loop rhythmTape(int packed, int block = -1) const
{
    const auto& v = juce::isPositiveAndBelow(block, static_cast<int>(voices.size())) ? voices[static_cast<size_t>(block)] : shownVoicing();
    return PnordeMidiExport::patternLoop(result, v.notes.data(), v.count, packed, 2, tempoNow(), hands());
}
// The chord that pictures and rhythms are shown with: the selected one, else the first.
const Voicing& shownVoicing() const
{
    static const Voicing none {};
    if (voices.empty()) return none;
    return voices[static_cast<size_t>(juce::isPositiveAndBelow(selected, static_cast<int>(voices.size())) ? selected : 0)];
}

// ---- one chord, once -------------------------------------------------------------------------
void hearVoicing(const Voicing& v, double seconds = 1.2)
{ if (onHear && hear.getToggleState() && v.count > 0 && sounding == nothing) onHear(v.notes.data(), v.count, seconds); }
// Plays one chord of the strip, once.
void hearBlock(int i) { if (juce::isPositiveAndBelow(i, static_cast<int>(voices.size()))) hearVoicing(voices[static_cast<size_t>(i)]); }
// A click on a chord: hear it, or let PLAY go on from there.
void hearFrom(int i)
{
    if (sounding != theSong) { hearBlock(i); return; }
    if (machine != nullptr && prog.has(i)) machine->start(songTape(), prog.startOf(i) * quarters());
}

// ---- the tape machine ------------------------------------------------------------------------
bool startTape(PnordeHearLoop::Loop tape, Sounding what, double from = 0.0)
{
    if (machine == nullptr || tape.empty()) return false;
    if (onHear) onHear(nullptr, 0, 0.0);                 // a single chord may still be ringing
    sounding = what; playingBlock = playingCard = -1; playingBeat = -1.0;
    startedAt = juce::Time::getMillisecondCounter(); saidNoSound = false;
    machine->start(std::move(tape), from);
    playTimer.startTimerHz(page == learnPage && (myStrum() || myLine()) ? 60 : 30);      // a pick moves faster than a line
    showPlayButtons(); repaint();
    return true;
}
// Stops whatever sounds and puts the buttons back.
void stopPlaying()
{
    playTimer.stopTimer();
    if (sounding != nothing && machine != nullptr) machine->stop();
    sounding = nothing; playingBlock = playingCard = -1; playingBeat = -1.0;
    heardPattern = heardCard = -1; picker.setPlaying(-1);
    const bool practised = practising; practising = false; practiceAt = {};      // v0.19.0
    if (strumBeat >= 0.0 || practised) { strumBeat = -1.0; strumStep = 0; if (page == learnPage && myStrum()) refreshMyStrum(); }
    drillBeat = -1.0;                                    // v0.25.3
    lineStopped();
    if (saidNoSound) message.clear();
    showPlayButtons(); repaint();
}
// PLAY and HEAR IT say STOP while they play.
void showPlayButtons()
{
    play.setButtonText(sounding == theSong ? "STOP" : "PLAY");
    lessonPlay.setButtonText(sounding == aLesson || (sounding == aRhythm && page == learnPage && !practising) ? "STOP" : "HEAR IT");
    practiceButton.setButtonText(practising ? "STOP" : "PRACTICE"); drillStart.setButtonText(sounding == aDrill ? "STOP" : "START");
    tint(play, sounding == theSong ? palette.coral : palette.teal);
}
// The PLAY button: start the song, or stop it.
void playProgression() { if (sounding == theSong) { stopPlaying(); return; } if (sounding != nothing) stopPlaying(); startTape(songTape(), theSong); }
// The chords of a lesson, one after the other, once.
void playCards(const std::vector<Voicing>& cards, double beatsEach)
{
    std::vector<PnordeMidiExport::Held> list;
    cardStarts.clear();
    for (const auto& v : cards) { cardStarts.push_back(static_cast<double>(list.size()) * beatsEach); list.push_back({ v.notes, v.count, beatsEach }); }
    startTape(PnordeMidiExport::plainLoop(list, 4.0, false), aLesson);
}
// update() calls this: the marks are drawn again, and what is playing changes in place.
void tapeChanged()
{
    marks.clear();
    if (result.valid && result.mode != PnordeBand::melodyOnly && !overLaneNow())
        marks = PnordeHearLoop::strokes(PnordeMidiExport::hearLoop(result, tempoNow(), hands(), true, false));
    if (sounding == aLine) { renewLine(); return; }                                            // v0.21.0: CHORDS TOO are other chords now
    if (sounding == aDrill) { renewDrill(); return; }                                          // v0.25.3
    if (machine == nullptr || (sounding != theSong && sounding != aRhythm)) return;
    if (sounding == aRhythm && prog.has(heardCard)) heardPattern = strumOf(heardCard);          // the card has another strum now
    auto tape = sounding == theSong ? songTape() : page == learnPage ? strumTape() : prog.has(heardCard) ? rhythmTape(packedOf(heardCard), heardCard) : rhythmTape(PnordeBand::packedFor(result, 3, heardPattern));   // v0.13.1: a single rhythm, too
    if (tape.empty()) stopPlaying(); else machine->replace(std::move(tape));
}
// Thirty times a second while something plays.
void followPlaying()
{
    if (machine == nullptr || !machine->playing()) { stopPlaying(); return; }      // a lesson ends by itself
    const double beat = machine->beat();
    if (beat < 0.0)
    {
        if (!saidNoSound && juce::Time::getMillisecondCounter() - startedAt > 1200)
        { saidNoSound = true; say("Waiting for your DAW: its audio engine is switched off, so nothing can sound yet."); }
        return;
    }
    if (saidNoSound) { saidNoSound = false; message.clear(); repaint(); }
    const auto before = playingBeat;
    const int blockBefore = playingBlock, cardBefore = playingCard;
    if (page == learnPage && myDrill()) followDrill(beat);                                     // v0.25.3
    if (sounding == theSong || sounding == aDrill)
    {
        playingBeat = sounding == aDrill ? drillBeat < 0.0 ? -1.0 : drillBeat / quarters() : beat / quarters();
        playingBlock = overLaneNow() || playingBeat < 0.0 ? -1 : prog.blockAtBeat(static_cast<int>(playingBeat));
        if (playingBlock != blockBefore) { if (cardsShown()) { followCards(blockBefore, playingBlock); repaint(cardsArea().expanded(4.0f).toNearestInt()); } else repaint(stripArea().expanded(4.0f).toNearestInt()); if (page == melodyPage) repaint(tuneArea().expanded(8.0f, 2.0f).toNearestInt()); if (page == voicesPage) repaint(256, 200, 642, 414); if (page == chordsPage && yours()) { showYours(playingBlock); repaint(yourArea().toNearestInt().expanded(2, 40)); } if (page == learnPage && mySong()) repaint(); }
        else for (const double b : { before, playingBeat }) if (b >= 0.0) for (const auto& r : lineAt(b)) repaint(r.expanded(18.0f, 2.0f).withLeft(r.getX() - 18.0f - litBehind(b)).toNearestInt());      // 18: the stroke that just lit up, too
    }
    if (sounding == theSong && page == melodyPage)
        if (const int was = tuneNoteAt(before), is = tuneNoteAt(playingBeat); was != is)
            for (int i : { was, is }) if (i >= 0) repaint(tuneNoteBounds(i).expanded(4.0f).toNearestInt());
    if (page == learnPage && myStrum()) followStrum(beat);
    if (sounding == aLine || lineInSong()) followLine(beat);
    if (sounding == aLesson)
    {
        for (size_t i = 0; i < cardStarts.size(); ++i) if (beat >= cardStarts[i] - 0.01) playingCard = static_cast<int>(i);
        if (playingCard != cardBefore) repaint();
    }
}
// How far behind the line a stroke is still lit (0.22 of a beat). On a wide card that is more than the 18 pixels above.
float litBehind(double beat) const
{
    const int block = cardsShown() && cardView == strokesView ? prog.blockAtBeat(static_cast<int>(beat)) : -1;
    return block < 0 ? 0.0f : 0.22f * cardPictureBox(songCardBounds(block)).getWidth() / static_cast<float>(prog.blocks[static_cast<size_t>(block)].beats);
}
// The line of PLAY at this beat: on the strip (STRUM page: on the card), and on the MELODY page also below.
std::vector<juce::Rectangle<float>> lineAt(double beat) const
{
    std::vector<juce::Rectangle<float>> out;
    if (beat < 0.0) return out;
    if (page == melodyPage) { const auto a = tuneArea(); if (const float x = tuneX(beat * beatSteps()); x < a.getRight()) out.push_back({ x - 1.0f, a.getY() + 20.0f, 2.0f, a.getHeight() - 20.0f }); }
    if (overLaneNow() || prog.empty()) return out;
    if (cardsShown()) { if (const auto r = cardLine(beat); !r.isEmpty()) out.push_back(r); return out; }
    const auto s = stripShape();
    const double perRow = s.perRow * s.bar;
    const auto row = rowOf(s, juce::jlimit(0, s.rows - 1, static_cast<int>(beat / perRow)));
    out.push_back({ row.getX() + s.beat * static_cast<float>(std::fmod(beat, perRow)) - 1.0f, row.getY(), 2.0f, row.getHeight() });
    return out;
}
// The thin line that runs through the strip while PLAY is on.
void paintLine(juce::Graphics& g) const
{
    for (const auto& r : lineAt(playingBeat))
    {
        g.setColour(palette.amber.withAlpha(0.28f)); g.fillRect(r.expanded(3.0f, 0.0f));
        g.setColour(palette.amber); g.fillRect(r);
    }
}

// ---- the strum, for the eye --------------------------------------------------------------------
// Arrow down = from the low string to the high one, arrow up = back, line = all notes together,
// dot = one note. Tall = loud. The stroke that sounds now lights up.
void paintMarks(juce::Graphics& g, const Strip& s) const
{
    if (marks.empty() || prog.empty()) return;
    const double q = quarters(), perRow = s.perRow * s.bar, end = prog.beats();
    const float tall = s.rows == 1 ? 21.0f : 10.0f;
    const auto clip = g.getClipBounds().toFloat();
    int block = 0, colourOf = -1; double until = prog.blocks.front().beats;
    juce::Colour body;                                   // worked out once per chord
    for (size_t i = 0; i < marks.size(); ++i)
    {
        const auto& m = marks[i];
        const double beat = m.beat / q;
        if (beat >= end - 0.001) break;                  // the last bar may be longer than the last chord
        while (beat >= until - 0.001 && block + 1 < prog.size()) until += prog.blocks[static_cast<size_t>(++block)].beats;
        const int line = juce::jlimit(0, s.rows - 1, static_cast<int>(beat / perRow));
        const auto row = rowOf(s, line);
        const float room = i + 1 < marks.size() ? static_cast<float>((marks[i + 1].beat - m.beat) / q) * s.beat : 12.0f;
        const float w = juce::jlimit(2.4f, 9.0f, room - 1.0f), edge = row.getX() + s.beat * static_cast<float>(juce::jmin(perRow, until - line * perRow));
        const float wide = m.direction != 0 ? w : m.notes > 1 ? juce::jmin(2.6f, w) : juce::jmin(3.8f, w);
        const float x = juce::jmin(row.getX() + s.beat * static_cast<float>(std::fmod(beat, perRow)) + 3.0f, edge - wide - 1.5f);      // v0.16.0: a late last note stays on its own chord
        const float h = tall * juce::jlimit(0.42f, 1.0f, static_cast<float>(m.velocity) / 112.0f);
        const juce::Rectangle<float> at(x, row.getBottom() - 2.0f - h, w, h);
        if (!clip.intersects(at.expanded(2.0f))) continue;
        const bool now = playingBeat >= 0.0 && playingBeat >= beat - 0.02 && playingBeat < beat + 0.22;
        if (block != colourOf) { colourOf = block; body = over(roleColour(chordAt(block)), playingBlock == block ? 0.85f : block == selected ? 0.46f : 0.26f); }
        g.setColour(now ? PnordeStyle::readableOn(body, palette.amber) : PnordeStyle::readableOn(body, palette.ink).withAlpha(0.80f));
        if (m.direction != 0) PnordeDiagramView::arrow(g, at, m.direction > 0, juce::jlimit(0.9f, 1.8f, w * 0.22f));
        else if (m.notes > 1) g.fillRect(at.getX(), at.getY(), juce::jmin(2.6f, w), h);
        else { const float r = juce::jmin(1.9f, w * 0.5f); g.fillEllipse(at.getX(), at.getCentreY() - r, r * 2.0f, r * 2.0f); }
    }
}
