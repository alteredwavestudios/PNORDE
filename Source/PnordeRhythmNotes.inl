// ============================================================================
// PnordeRhythmNotes.inl - v0.21.0 the RHYTHM window: PITCH PLAYS A MELODY | BASS LINE
// ============================================================================
// Part of the class PnordeRhythmPanel (included inside its private section).
//
// WHAT IT SHOWS
//   Tick PITCH under WRITE TO, and this appears below the lanes:
//     MELODY     COLOUR: LIKE THE STYLE (the line RHYTHM has always written, see MELODY in ADVANCED) or a colour of
//                the melody maker: SWEET, OPEN, STRONG, DREAMY, FLOATING, FREE
//     BASS LINE  IDEA: how the bass moves
//     LEARN TO PLAY IT   COMPOSITION > LEARN > YOUR LINE, with the notes that are in the lanes now
//   The names of the notes stand on the hits.
//
// HOW IT WORKS
//   update() makes the rhythm, then calls writeLine(): PnordeRhythmLine::write() fills PITCH and OCTAVE for the
//   chords of the CHORD lane. `lineAround` holds those chords; it is asked for once, while the window is open.
//
// HOW TO CHANGE IT
//   which note a hit gets: PnordeRhythmLine.h. What is saved: "line", "lineColour", "lineIdea" in memory().
// ============================================================================
PnordeRhythmLine::Wish line;
juce::TextButton lineMelody { "MELODY" }, lineBass { "BASS LINE" }, lineLearn { "LEARN TO PLAY IT" };
juce::ComboBox lineColour, lineIdea;
PnordeBassLines::Song lineAround;
bool lineAsked = false, lineWritten = false;

// Is PITCH ticked under WRITE TO?
bool pitchTicked() const { for (const auto& l : lanes) if (l.lane.row == 1) return l.ticked; return false; }
// Makes the controls, once.
void makeLineControls()
{
    for (auto* b : { &lineMelody, &lineBass, &lineLearn })
    { addChildComponent(*b); b->setColour(juce::TextButton::buttonColourId, palette.middle); b->setColour(juce::TextButton::textColourOffId, palette.ink); }
    lineMelody.setTooltip("The hits play a tune over the chords of your CHORD lane. No chords? Then over the home chord of your KEY.");
    lineBass.setTooltip("The hits play a low bass line under the chords of your CHORD lane. Give this PNORDE a bass sound.");
    lineLearn.setTooltip("Every note on your instrument: which string, which fret, which finger. It moves while it plays, and you can slow it down.");
    lineMelody.onClick = [this] { line.kind = PnordeBand::melodyLine; changed(); };
    lineBass.onClick = [this] { line.kind = PnordeBand::bassLine; changed(); };
    lineLearn.onClick = [this] { if (onLearnLine) { write(); settle(); onLearnLine(); } };
    lineColour.addItem("LIKE THE STYLE", 1); lineColour.addSeparator();
    for (int i = 0; i < PnordeMelody::colourCount; ++i) lineColour.addItem(juce::String(PnordeMelody::colourName(i)) + "   " + PnordeMelody::colourSays(i), i + 2);
    for (int i = 0; i < PnordeBassLines::ideaCount; ++i) lineIdea.addItem(PnordeBassLines::idea(i).name, i + 1);
    lineColour.setTooltip("What the melody likes to sit on. LIKE THE STYLE = the line of the style (MELODY and RANGE in ADVANCED shape it).");
    lineIdea.setTooltip("How the bass moves. Your rhythm stays: every hit takes the note this idea plays at that moment.");
    for (auto* combo : { &lineColour, &lineIdea })
    {
        addChildComponent(*combo);
        combo->setColour(juce::ComboBox::backgroundColourId, palette.paper); combo->setColour(juce::ComboBox::textColourId, palette.ink);
        combo->setColour(juce::ComboBox::outlineColourId, palette.teal); combo->setColour(juce::ComboBox::arrowColourId, palette.ink);
    }
    lineColour.setSelectedId(1, juce::dontSendNotification); lineIdea.setSelectedId(line.idea + 1, juce::dontSendNotification);
    lineColour.onChange = [this] { line.colour = lineColour.getSelectedId() - 2; changed(); };
    lineIdea.onChange = [this] { line.idea = juce::jmax(0, lineIdea.getSelectedId() - 1); changed(); };
}
void placeLineControls()
{
    lineMelody.setBounds(690, 556, 105, 25); lineBass.setBounds(799, 556, 105, 25);
    lineColour.setBounds(748, 585, 156, 25); lineIdea.setBounds(748, 585, 156, 25);
    lineLearn.setBounds(690, 616, 214, 30);
}
// They are there while PITCH is ticked.
void showLineControls()
{
    const bool here = tab == 0 && pitchTicked(), low = line.kind == PnordeBand::bassLine;
    lineMelody.setVisible(here); lineBass.setVisible(here); lineLearn.setVisible(here); lineColour.setVisible(here && !low); lineIdea.setVisible(here && low);
    for (auto* b : { &lineMelody, &lineBass })
    {
        const bool on = b == (low ? &lineBass : &lineMelody); const auto colour = low ? palette.coral : palette.amber;
        b->setColour(juce::TextButton::buttonColourId, on ? colour : palette.middle); b->setColour(juce::TextButton::textColourOffId, on ? colour.contrasting(1.0f) : palette.ink);
    }
}
void paintLineLabels(juce::Graphics& g)
{
    if (!pitchTicked()) return;
    const bool low = line.kind == PnordeBand::bassLine;
    const auto colour = low ? palette.coral : palette.amber;
    g.setFont(font(12.0f, true)); g.setColour(PnordeStyle::readableOn(palette.paper, colour));
    PnordeText::draw(g, "PITCH PLAYS A", 690, 537, 160, 18, juce::Justification::centredLeft);
    g.setColour(palette.ink.withAlpha(0.86f)); PnordeText::draw(g, low ? "IDEA" : "COLOUR", 690, 585, 58, 25, juce::Justification::centredLeft);
}
// Called by update() when the rhythm is ready.
void writeLine()
{
    showLineControls();
    lineWritten = false;
    if (!pitchTicked() || !line.active()) return;
    if (!lineAsked && onBassAround) { lineAround = onBassAround().song; lineAsked = true; }
    auto wish = line;
    wish.range = options.pitchRange; wish.seed = options.seed == 0 && options.twist == 0 ? 1u : options.seed * 2654435761u + static_cast<std::uint32_t>(options.twist) * 977u + 3u;
    lineWritten = PnordeRhythmLine::write(output, wish, lineAround, options.scale, bassUp ? bassUp() : 0);
}
// The name of the note a step plays, "" when PITCH is not ticked.
juce::String nameAt(int step) const
{
    if (!noteName || !pitchTicked()) return {};
    for (const auto& l : output)
        if (l.row == 1 && l.length > 0) return noteName(((lineKey() + juce::roundToInt(l.values[static_cast<size_t>(step % l.length)] / 10.0)) % 12 + 12) % 12);
    return {};
}
int lineKey() const { return songKey; }
