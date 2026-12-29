// ============================================================================
// PnordeCellWindow.inl - v0.25.0 the window of ONE cell: its chance, how often it plays, early or late
// ============================================================================
// Included once by PluginEditor.cpp. It opens with a right-click on a cell.
//
// WHAT IT DOES
//   Three questions about this one cell:
//     CHANCE        0 to 100 %: the dice are thrown every time the lane comes past
//     PLAYS EVERY   time, 2nd, 3rd ... 8th time around. A box for every round shows in which of them it plays
//     TIMING        only in SEQ: a little early or a little late
//     THIS IS FOR   only in CHORD and STRUM (v0.25.2), when a chord lasts several cells: the whole chord, or this cell alone
//   Everything works at once (there is no APPLY), and one change is one UNDO step. BACK TO NORMAL takes all of it back,
//   and WHOLE LANE TO NORMAL does it for every cell of the lane (it is only there when others have something, too).
//   When there are rounds in which no step of SEQ plays any more, the window says so.
//   The second half of this file draws the small signs in the cells: the gold %, the boxes of the rounds, the arrow. While
//   it plays, cells that sit out this round are pale, and when all of SEQ rests, a plate says when it plays again.
//
// WHO USES IT
//   PluginEditor.cpp: mouseDown (right-click), paintNames (paintCellSigns), getTooltip (cellHint)
//
// HOW IT WORKS
//   The window keeps nothing itself: it shows what the processor says and changes it there. So UNDO, another program and
//   a second PNORDE window are always right. The numbers are explained in PnordeRounds.h and PnordeNudge.h.
//
// HOW TO CHANGE IT
//   A new question: one more row in the constructor and in resized(), and room for it in tall().
//
// BE CAREFUL
//   `step` is the STORED cell, not the place on the screen (a lane can be rotated). Row `lanes` is the PROGRAM lane,
//   `lanes + 1` is CHORD and `lanes + 2` is STRUM.
// ============================================================================
class PnordeCellWindow final : public juce::Component, private juce::Timer
{
public:
    static constexpr int wide = 468;
    std::function<void()> onClose;
    // laneRow, storedStep: the cell that was clicked.
    PnordeCellWindow(PolyrhythmMIDIEditor& owner, int laneRow, int storedStep) : e(owner), row(laneRow), step(storedStep)
    {
        const auto& t = themes[e.themeIndex];
        accent = e.cellColour(row);
        chance.setRange(0, 100, 1); chance.setDoubleClickReturnValue(true, 100.0); chance.setTitle("Chance");
        chance.setTooltip("How likely it is that this cell plays, each time the lane comes past. Double-click = always.");
        chance.textFromValueFunction = [](double v) { return v >= 100.0 ? juce::String("ALWAYS") : v <= 0.0 ? juce::String("NEVER") : juce::String(juce::roundToInt(v)) + " %"; };
        chance.valueFromTextFunction = [](const juce::String& s) { return s.containsIgnoreCase("alw") ? 100.0 : s.containsIgnoreCase("nev") ? 0.0 : s.retainCharacters("0123456789.").getDoubleValue(); };
        timing.setRange(-PnordeNudge::most, PnordeNudge::most, 1); timing.setDoubleClickReturnValue(true, 0.0); timing.setTitle("Timing");
        timing.getProperties().set("fromCentre", true);
        timing.setTooltip("Plays this step a little before or after the beat. It never overtakes the step beside it. Double-click = on the beat.");
        timing.textFromValueFunction = [this](double v) { const auto w = e.nudgeWords(juce::roundToInt(v)); return w.isEmpty() ? juce::String("ON THE BEAT") : w.toUpperCase().replace(" MS", " ms"); };
        timing.valueFromTextFunction = [this](const juce::String& s)
        {
            double v = s.replaceCharacter(',', '.').retainCharacters("0123456789.-").getDoubleValue();
            if (!s.contains("%")) v /= juce::jmax(0.001, e.nudgeMs(1));
            return s.containsIgnoreCase("ear") ? -std::abs(v) : v;
        };
        live(chance, [this](int v) { everyCell([&](int cell) { e.processor.setCellProbability(row, cell, v); }); });
        live(timing, [this](int v) { e.processor.setStepNudge(step, v); });
        static constexpr const char* names[] { "TIME", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th" };
        for (int i = 0; i < PnordeRounds::most; ++i)
        {
            auto& b = every[static_cast<size_t>(i)]; b.setButtonText(names[i]); b.setTitle(juce::String("Plays every ") + names[i] + (i > 0 ? " time" : ""));
            b.setTooltip(i == 0 ? "It plays every time around." : juce::String("The lane goes round ") + juce::String(i + 1) + " times, and this cell plays in one of them. Choose which one below.");
            b.setConnectedEdges((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < PnordeRounds::most - 1 ? juce::Button::ConnectedOnRight : 0));
            b.onClick = [this, i] { choose(i + 1); };
            auto& r = round[static_cast<size_t>(i)]; r.setButtonText(juce::String(i + 1)); r.setTitle("Round " + juce::String(i + 1)); r.setTooltip("Bright = it plays in this round. Light as many as you like."); r.onClick = [this, i] { flip(i); };
        }
        normal.setButtonText("BACK TO NORMAL"); normal.setTooltip("Always, every time, and on the beat.");
        normal.onClick = [this] { edit([this] { everyCell([&](int cell) { e.processor.setCellProbability(row, cell, 100); e.processor.setCellRounds(row, cell, PnordeRounds::everyTime); }); if (row == 0) e.processor.setStepNudge(step, 0); }); many = 1; refresh(); };
        if (row > PolyrhythmMIDIEditor::lanes)
        {   // v0.25.2: a chord over several cells. All alike at the moment: then the whole chord is meant.
            const auto run = runNow(); together = run.second > run.first;
            for (int c = run.first; c <= run.second; ++c) together = together && e.processor.getCellProbability(row, c) == e.processor.getCellProbability(row, step) && e.processor.getCellRounds(row, c) == e.processor.getCellRounds(row, step);
            const juce::String what = row == PolyrhythmMIDIEditor::lanes + 1 ? "CHORD" : "STRUM";
            allCells.setButtonText("THE WHOLE " + what + "  (" + juce::String(run.second - run.first + 1) + " CELLS)"); allCells.setTooltip("Your changes apply to every cell this " + what.toLowerCase() + " lasts. The dice are rolled once for all of them.");
            oneCell.setButtonText("ONLY THIS CELL"); oneCell.setTooltip("Your changes apply to this cell only.");
            allCells.onClick = [this] { together = true; refresh(); }; oneCell.onClick = [this] { together = false; refresh(); };
            allCells.setConnectedEdges(juce::Button::ConnectedOnRight); oneCell.setConnectedEdges(juce::Button::ConnectedOnLeft);
            paintButton(allCells, accent); paintButton(oneCell, accent);
            if (run.second > run.first) { addAndMakeVisible(allCells); addAndMakeVisible(oneCell); }
        }
        whole.setButtonText("WHOLE LANE TO NORMAL"); whole.setTooltip("Every cell of this lane: always, every time, and on the beat. UNDO brings it back.");
        whole.onClick = [this] { e.wholeLaneToNormal(row); many = 1; refresh(); };
        close.setButtonText("X"); close.setTitle("Close"); close.onClick = [this] { if (onClose) onClose(); };
        for (auto* s : { &chance, &timing })
        {
            s->setSliderStyle(juce::Slider::LinearHorizontal); s->setTextBoxStyle(juce::Slider::TextBoxRight, false, 112, 24);
            s->setColour(juce::Slider::trackColourId, accent); s->setColour(juce::Slider::thumbColourId, t.paper); s->setColour(juce::Slider::backgroundColourId, t.ink.withAlpha(0.30f));
            s->setColour(juce::Slider::textBoxTextColourId, t.ink); s->setColour(juce::Slider::textBoxBackgroundColourId, t.paper.contrasting(0.06f)); s->setColour(juce::Slider::textBoxOutlineColourId, t.ink.withAlpha(0.22f));
            s->setColour(juce::Slider::textBoxHighlightColourId, accent.withAlpha(0.40f));
        }
        for (auto& b : every) paintButton(b, accent); for (auto& b : round) paintButton(b, accent);
        for (auto* b : { &normal, &whole, &close }) paintButton(*b, t.coral);
        for (auto* c : std::initializer_list<juce::Component*> { &chance, &normal, &close }) addAndMakeVisible(c);
        for (auto& b : every) addAndMakeVisible(b); for (auto& b : round) addChildComponent(b);
        addChildComponent(whole);
        if (row == 0) addAndMakeVisible(timing);
        setSize(wide, tall());
        refresh(); startTimerHz(12);
    }
    int laneRow() const noexcept { return row; }
    int storedStep() const noexcept { return step; }
    int tall() const noexcept { return row == 0 ? 284 : allCells.getParentComponent() != nullptr ? 272 : 234; }

    // What the processor says now.
    void refresh()
    {
        const int c = e.processor.getCellProbability(row, step), r = e.processor.getCellRounds(row, step), n = row == 0 ? e.processor.getStepNudge(step) : 0;
        shown = { c, r, n };
        if (r != PnordeRounds::everyTime) many = PnordeRounds::cycle(r);         // "in every round" keeps its boxes as long as the window is open
        chance.setValue(c, juce::dontSendNotification); chance.updateText(); timing.setValue(n, juce::dontSendNotification); timing.updateText();
        for (int i = 0; i < PnordeRounds::most; ++i)
        {
            every[static_cast<size_t>(i)].setToggleState(i + 1 == many, juce::dontSendNotification);
            auto& b = round[static_cast<size_t>(i)]; b.setVisible(many > 1 && i < many);
            b.setToggleState(r == PnordeRounds::everyTime || ((PnordeRounds::rounds(r) >> i) & 1) != 0, juce::dontSendNotification);
        }
        const bool wishes = c != 100 || r != PnordeRounds::everyTime || n != 0;
        normal.setEnabled(wishes); 
        int mine = 0; everyCell([&](int cell) { mine += e.processor.getCellProbability(row, cell) != 100 || e.processor.getCellRounds(row, cell) != PnordeRounds::everyTime || (row == 0 && n != 0) ? 1 : 0; });
        whole.setVisible(e.processor.cellsWithWishes(row) > mine);
        allCells.setToggleState(together, juce::dontSendNotification); oneCell.setToggleState(!together, juce::dontSendNotification);
        careful = row == 0 ? juce::String(e.processor.seqTogether().silence()) : juce::String();
        repaint();
    }
    // "Plays every 4th": at first in the last round of the four.
    void choose(int rounds)
    {
        if (rounds == many) return;
        many = rounds; edit([&] { everyCell([&](int cell) { e.processor.setCellRounds(row, cell, PnordeRounds::make(rounds, 1 << (rounds - 1))); }); });
        refresh();
    }
    // One box on or off. The last bright one stays: a cell that never plays is CHANCE 0 or a cell that is off.
    void flip(int which)
    {
        const int r = e.processor.getCellRounds(row, step), all = (1 << many) - 1, now = (r == PnordeRounds::everyTime ? all : PnordeRounds::rounds(r)) ^ (1 << which);
        if (now == 0) { refresh(); return; }
        edit([&] { everyCell([&](int cell) { e.processor.setCellRounds(row, cell, PnordeRounds::make(many, now)); }); });
        refresh();
    }

    void resized() override
    {
        close.setBounds(getWidth() - 44, 14, 30, 26);
        chance.setBounds(110, 72, getWidth() - 128, 26);
        auto line = juce::Rectangle<int>(110, 107, getWidth() - 128, 26);
        for (int i = 0; i < PnordeRounds::most; ++i) every[static_cast<size_t>(i)].setBounds(line.removeFromLeft(line.getWidth() / (PnordeRounds::most - i)));
        for (int i = 0; i < PnordeRounds::most; ++i) round[static_cast<size_t>(i)].setBounds(110 + i * 37, 140, 33, 22);
        timing.setBounds(110, 174, getWidth() - 128, 26);
        allCells.setBounds(110, 174, 196, 26); oneCell.setBounds(306, 174, getWidth() - 324, 26);
        normal.setBounds(getWidth() - 160, getHeight() - 40, 142, 26);
        whole.setBounds(18, getHeight() - 40, 178, 26);
    }
    void paint(juce::Graphics& g) override
    {
        const auto& t = themes[e.themeIndex]; const auto ink = PnordeStyle::readableOn(t.paper, t.ink);
        g.fillAll(t.paper); g.setColour(accent); g.drawRect(getLocalBounds(), 2); g.fillRect(16, 16, 5, 40);
        g.setColour(ink); g.setFont(font(17.0f, true));
        PnordeText::draw(g, e.cellName(row) + "   STEP " + juce::String(e.shownStepOf(row, step) + 1), 32, 13, getWidth() - 90, 24, juce::Justification::centredLeft, true);
        const auto words = e.cellWords(row, step);
        g.setFont(font(12.5f)); PnordeText::draw(g, words.isEmpty() ? juce::String(row == 0 ? "Plays every time, on the beat." : "Plays every time.") : words.substring(0, 1).toUpperCase() + words.substring(1) + ".", 32, 37, getWidth() - 60, 20, juce::Justification::centredLeft, true);
        const auto name = [&](const char* text, int y) { g.setFont(font(12.0f, true)); g.setColour(ink); PnordeText::draw(g, text, 18, y, 92, 26, juce::Justification::centredLeft, false); };
        name("CHANCE", 72); name("PLAYS EVERY", 107);
        g.setFont(font(11.5f)); g.setColour(ink.withAlpha(0.82f));
        if (many < 2) PnordeText::draw(g, "Choose 2nd, 3rd ... and it sits out the other rounds.", 110, 140, getWidth() - 128, 22, juce::Justification::centredLeft, true);
        else
        {
            PnordeText::draw(g, "IN ROUND", 18, 140, 92, 22, juce::Justification::centredLeft, false);
            if (roundLit >= 0 && roundLit < many) { g.setColour(accent.interpolatedWith(ink, 0.25f)); g.fillRect(round[static_cast<size_t>(roundLit)].getBounds().withY(164).withHeight(3)); }
        }
        if (allCells.isVisible()) name("THIS IS FOR", 174);
        if (row == 0)
        {
            name("TIMING", 174); g.setFont(font(10.5f, true)); g.setColour(ink.withAlpha(0.75f));
            const auto bar = timing.getBounds().withTrimmedRight(116).reduced(4, 0);
            PnordeText::draw(g, "EARLY", bar.withY(199).withHeight(14), juce::Justification::centredLeft, false); PnordeText::draw(g, "LATE", bar.withY(199).withHeight(14), juce::Justification::centredRight, false);
            g.setColour(ink.withAlpha(0.45f)); g.fillRect(bar.getCentreX(), 178, 1, 18);
        }
        // What it means when the cell sits out. Careful: with all of them together SEQ may be silent in some rounds.
        const auto hint = juce::Rectangle<int>(18, getHeight() - 64, getWidth() - 36, 20);
        if (careful.isNotEmpty())
        {
            g.setColour(t.coral); g.fillRect(hint.withWidth(4).reduced(0, 3));
            g.setColour(ink); g.setFont(font(12.0f, true)); PnordeText::fitted(g, "No step plays in " + careful + ". SEQ is silent then.", hint.withTrimmedLeft(11), juce::Justification::centredLeft, 1, 0.8f);
            return;
        }
        g.setFont(font(11.5f)); g.setColour(ink.withAlpha(0.82f)); PnordeText::fitted(g, sitsOut(), hint, juce::Justification::centredLeft, 1, 0.85f);
    }

    std::array<juce::TextButton, PnordeRounds::most> every, round;         // public for the tests
    juce::Slider chance, timing;
    juce::TextButton normal, whole, close, allCells, oneCell;
    bool together = false;                                                 // CHORD and STRUM: the changes are for the whole chord
    int many = 1;
    juce::String careful;                                                  // the rounds in which SEQ is silent, in words. Empty: there are none

private:
    // CHORD and STRUM: the first and the last cell of the chord this cell belongs to. In every other lane it is this cell alone.
    std::pair<int, int> runNow() const { return row == PolyrhythmMIDIEditor::lanes + 1 ? e.processor.chordRun(step) : row == PolyrhythmMIDIEditor::lanes + 2 ? e.processor.strumRun(step) : std::make_pair(step, step); }
    template <typename Do> void everyCell(Do&& change) const
    {
        const auto run = together ? runNow() : std::make_pair(step, step);
        for (int c = run.first; c <= run.second; ++c) change(c);
    }
    // One slider: it works while you drag, and one drag is one UNDO step.
    void live(juce::Slider& s, std::function<void(int)> set)
    {
        s.onDragStart = [this] { dragging = true; e.beginEdit(); };
        s.onDragEnd = [this] { dragging = false; e.finishEdit(); refresh(); };
        s.onValueChange = [this, set, &s] { const int v = juce::roundToInt(s.getValue()); if (dragging) { set(v); after(); } else edit([&] { set(v); }); refresh(); };
    }
    template <typename Change> void edit(Change&& change) { e.beginEdit(); change(); e.finishEdit(); after(); }
    void after() { if (row < PolyrhythmMIDIEditor::lanes) e.repaintEditedLane(row); else e.repaint(); }
    void paintButton(juce::TextButton& b, juce::Colour strong) const
    {
        const auto& t = themes[e.themeIndex];
        b.setColour(juce::TextButton::buttonColourId, t.paper.contrasting(0.09f)); b.setColour(juce::TextButton::buttonOnColourId, strong);
        b.setColour(juce::TextButton::textColourOffId, t.ink); b.setColour(juce::TextButton::textColourOnId, t.ink);
    }
    juce::String sitsOut() const
    {
        if (row == 0) return "When it sits out, this step is silent.";
        if (row == PolyrhythmMIDIEditor::lanes + 1) return "When it sits out, it is as if there were no chord here.";
        if (row == PolyrhythmMIDIEditor::lanes + 2) return "When it sits out, the chord is simply held.";
        if (row >= PolyrhythmMIDIEditor::lanes) return "When it sits out, the program stays as it is.";
        if (e.isRatchet(row)) return "When it sits out, the note plays without a roll.";
        if (e.isMutate(row)) return "When it sits out, nothing changes.";
        return "When it sits out, the cell before it goes on.";
    }
    // The round that plays now, and changes from outside (UNDO, another program).
    void timerCallback() override
    {
        const int now = e.processor.getRoundNow(row), lit = now < 0 || many < 2 ? -1 : PnordeRounds::place(now, many);
        if (lit != roundLit) { roundLit = lit; repaint(110, 160, getWidth() - 128, 10); }
        const std::array<int, 3> is { e.processor.getCellProbability(row, step), e.processor.getCellRounds(row, step), row == 0 ? e.processor.getStepNudge(step) : 0 };
        if (is != shown && !dragging) { if (is[1] == PnordeRounds::everyTime && shown[1] != is[1]) many = 1; refresh(); }
        else if (row == 0 && !dragging && careful != juce::String(e.processor.seqTogether().silence())) refresh();      // another step has been switched on or off
    }
    PolyrhythmMIDIEditor& e;
    int row, step, roundLit = -1;
    bool dragging = false;
    juce::Colour accent;
    std::array<int, 3> shown {};
};

std::pair<int, int> PolyrhythmMIDIEditor::cellOpen() const
{ const auto* w = dynamic_cast<const PnordeCellWindow*>(cellWindow.getComponent()); return w != nullptr ? std::make_pair(w->laneRow(), w->storedStep()) : std::make_pair(-1, -1); }

// ---- the cell under the mouse, and its words --------------------------------------------------------
// Every lane that has a chance, also PROGRAM. row -1: there is none.
PolyrhythmMIDIEditor::CellHit PolyrhythmMIDIEditor::cellUnder(juce::Point<float> p) const
{
    if (p.y < getHeight() * 0.110f || p.y >= getHeight() * 0.918f) return {};
    if (processor.getProgramLaneEnabled())
        for (int i = 0; i < visibleSteps; ++i)
            if (const int display = programLanePage * visibleSteps + i; display < processor.getProgramLaneLength() && programLaneCell(i).contains(p))
                return { lanes, storedProgramStepAt(display), programLaneCell(i) };
    if (processor.getChordLaneShown())                    // v0.25.2: CHORD and STRUM. A cell with nothing in it has no wishes
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int step = chordPage * visibleSteps + i;
            if (step < processor.getChordLaneLength() && chordCell(i).contains(p)) return processor.getChordNoteCount(step) > 0 ? CellHit { lanes + 1, step, chordCell(i) } : CellHit {};
            if (strumStripVisible() && step < processor.getStrumLength() && strumCell(i).contains(p)) return processor.getStrumStep(step) != 0 ? CellHit { lanes + 2, step, strumCell(i) } : CellHit {};
        }
    for (int row = 0; row < lanes; ++row)
    {
        if (!rowVisible(row)) continue;
        for (int i = 0; i < visibleSteps; ++i)
            if (const int display = lane[static_cast<size_t>(row)].page * visibleSteps + i; display < lane[static_cast<size_t>(row)].length && cell(row, i).contains(p))
                return { row, storedStepAt(row, display), cell(row, i) };
    }
    return {};
}
juce::Colour PolyrhythmMIDIEditor::cellColour(int row) const
{ const auto& t = themes[themeIndex]; return row == lanes + 1 ? PnordeLaneVisual::accent(t, true) : row == lanes + 2 ? PnordeLaneVisual::strum(t, processor.getStrumLinked()) : row >= lanes ? PnordeLaneVisual::accent(t, false) : pnordeNormalLaneColours(t)[static_cast<size_t>(row)]; }
juce::String PolyrhythmMIDIEditor::cellName(int row) const { return row == lanes + 1 ? juce::String("CHORD") : row == lanes + 2 ? juce::String("STRUM") : row >= lanes ? juce::String("PROGRAM") : row == 0 ? juce::String("SEQ") : laneDisplayName(row); }
// Where a stored cell stands on the screen, counted from 0. Also for PROGRAM.
int PolyrhythmMIDIEditor::shownStepOf(int row, int stored) const
{
    if (row < lanes) return visibleStepOf(row, stored);
    if (row > lanes) return stored;                        // CHORD and STRUM are never rotated
    for (int i = 0; i < processor.getProgramLaneLength(); ++i) if (storedProgramStepAt(i) == stored) return i;
    return stored;
}
// A nudge in milliseconds, at the speed SEQ has now.
double PolyrhythmMIDIEditor::nudgeMs(int percent) const
{
    const double bpm = processor.getManualTempoEnabled() ? processor.getManualTempoBpm() : processor.getHostBpm();
    return percent / 100.0 * processor.getLaneStepBeats(0) * 60000.0 / juce::jlimit(20.0, 999.0, bpm);
}
juce::String PolyrhythmMIDIEditor::nudgeWords(int percent) const
{
    if (percent == 0) return {};
    const double ms = std::abs(nudgeMs(percent));
    return (ms < 9.95 ? juce::String(ms, 1) : juce::String(juce::roundToInt(ms))) + (percent < 0 ? " ms early" : " ms late");
}
// "60 % chance, every 4th time, 12 ms late". Nothing for a normal cell.
juce::String PolyrhythmMIDIEditor::cellWords(int row, int step) const
{
    juce::StringArray parts;
    if (const int c = processor.getCellProbability(row, step); c < 100) parts.add(c <= 0 ? juce::String("never plays") : juce::String(c) + " % chance");
    if (const int r = processor.getCellRounds(row, step); r != PnordeRounds::everyTime) parts.add(PnordeRounds::words(r));
    if (row == 0) if (const auto w = nudgeWords(processor.getStepNudge(step)); w.isNotEmpty()) parts.add(w);
    return parts.joinIntoString(", ");
}
// The end of the tooltip of a cell.
juce::String PolyrhythmMIDIEditor::cellHint(int row, int step) const
{
    const auto now = cellWords(row, step);
    if (row < lanes && isMutate(row)) return " Right-click to set its chance and how often it works." + (now.isNotEmpty() ? " Now: " + now + "." : juce::String());
    return juce::String(" Right-click: its chance, how often it plays") + (row == 0 ? ", early or late." : ".") + (now.isNotEmpty() ? " Now: " + now + "." : juce::String());
}

// ---- the window opens ------------------------------------------------------------------------------
// Below its cell, or above it when there is no room.
void PolyrhythmMIDIEditor::showCellWindow(int row, int step, juce::Rectangle<int> anchor)
{
    auto content = std::make_unique<PnordeCellWindow>(*this, row, step);
    auto* raw = content.get();
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    raw->onClose = [safe] { juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->dismissContainedPanel(); }); };
    if (anchor.getBottom() + raw->getHeight() + 20 > getHeight() && anchor.getY() - raw->getHeight() - 20 > 0) anchor = anchor.withY(anchor.getY() - raw->getHeight() - 16 - anchor.getHeight());
    openContainedPanel(std::move(content), anchor);
    cellWindow = raw;
    // A right-click on another cell goes on with that one.
    popupOverlay->beside = [safe](const juce::MouseEvent& m)
    {
        if (safe == nullptr || !m.mods.isPopupMenu()) return false;
        const auto next = safe->cellUnder(m.getEventRelativeTo(safe.getComponent()).position);
        if (next.row < 0) return false;
        juce::MessageManager::callAsync([safe, next] { if (safe != nullptr) safe->showCellWindow(next.row, next.step, next.area.toNearestInt()); });
        return true;
    };
    repaint();
}

// ---- a whole lane back to normal ---------------------------------------------------------------------
// The way out when too many cells have too many wishes: one click, one UNDO step. Number 52 is free in all lane menus.
void PolyrhythmMIDIEditor::wholeLaneToNormal(int row)
{
    beginEdit(); processor.clearWishes(row); finishEdit();
    if (row < lanes) repaintEditedLane(row); else repaint();
}
void PolyrhythmMIDIEditor::addNormalItem(juce::PopupMenu& menu, int row) const
{
    if (processor.cellsWithWishes(row) > 0) menu.addItem(52, juce::String("Every cell back to normal  (chance, every Nth time") + (row == 0 ? ", early / late)" : ")"));
}
bool PolyrhythmMIDIEditor::normalItemChosen(int id, int row)
{
    if (id != 52) return false;
    wholeLaneToNormal(row);
    return true;
}

// ---- SEQ rests ----------------------------------------------------------------------------------------
// Every step of SEQ sits out this round: that is right, but it sounds as if something was broken. So a plate in the lane
// says when it plays again. Not while the notes come from your keyboard, or while SEQ is muted: then it is silent anyway.
// -1: PNORDE waits for a key (KEYS: MOVE, YOU LET GO: STOPS). The plate says so, too.
int PolyrhythmMIDIEditor::restRounds() const
{
    const int now = processor.getRoundNow(0);
    if (now >= 0 && processor.isWaitingForKey()) return -1;
    return now < 0 || processor.isLaneMuted(0) || processor.getKeysThru() ? 0 : processor.seqTogether().wait(now);
}
juce::Rectangle<float> PolyrhythmMIDIEditor::restPlate() const
{
    // above the cells, over the numbers of the steps in the middle: so you still see the boxes of the rounds in every cell
    const auto& l = lane[0];
    const auto first = cell(0, 0), last = cell(0, juce::jlimit(0, visibleSteps - 1, l.length - l.page * visibleSteps - 1));
    const float h = static_cast<float>(getHeight()), wide = juce::jmin(h * 0.40f, cell(0, visibleSteps - 1).getRight() - first.getX());
    return { juce::jmax(first.getX(), (first.getX() + last.getRight() - wide) * 0.5f), first.getY() - h * 0.0290f, wide, h * 0.0255f };
}
void PolyrhythmMIDIEditor::paintRests(juce::Graphics& g)
{
    const int rest = restRounds();
    if (rest == 0 || !rowVisible(0) || !pnordeTouches(g, restPlate())) return;
    juce::Graphics::ScopedSaveState guard(g);
    g.reduceClipRegion(0, juce::roundToInt(getHeight() * 0.110f), getWidth(), juce::roundToInt(getHeight() * 0.808f));
    const auto box = restPlate(); const auto shade = cellColour(0);
    g.setColour(juce::Colour(0xf00b0b14)); g.fillRect(box);
    g.setColour(shade); g.drawRect(box, 1.0f); g.fillRect(box.withWidth(4.0f));
    g.setColour(juce::Colours::white); g.setFont(font(box.getHeight() * 0.58f, true));
    PnordeText::fitted(g, rest < 0 ? juce::String("PRESS A KEY ON YOUR KEYBOARD") : "SEQ RESTS, PLAYS AGAIN IN " + (rest == 1 ? juce::String("THE NEXT ROUND") : juce::String(rest) + " ROUNDS"), box.reduced(10.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.75f);
}

// ---- the signs in the cells -------------------------------------------------------------------------
// A cell without any wish stays completely clean.
//   pale            it plays, and this cell sits out this round (not in a muted lane, that has a veil of its own)
//   gold %          its chance is not 100 %
//   small boxes     one for every round, bright = it plays then, the round that plays now has a line below it. At the top left,
//                   in the RATCHET lane at the bottom left: its corner at the top belongs to the cog
//   arrow           this step of SEQ comes early (to the left) or late (to the right), as far as the arrow is long
void PolyrhythmMIDIEditor::paintCellSigns(juce::Graphics& g)
{
    juce::Graphics::ScopedSaveState guard(g);
    g.reduceClipRegion(0, juce::roundToInt(getHeight() * 0.110f), getWidth(), juce::roundToInt(getHeight() * 0.808f));
    const auto gold = juce::Colour(0xffdca64f), light = juce::Colour(0xffffe3a6);
    const auto opened = cellOpen();
    const auto veil = themes[themeIndex].paper.interpolatedWith(juce::Colours::black, cellsDimmed()).withAlpha(0.55f);
    const auto signs = [&](int row, int step, juce::Rectangle<float> b)
    {
        const int chance = processor.getCellProbability(row, step), rounds = processor.getCellRounds(row, step), nudge = row == 0 ? processor.getStepNudge(step) : 0;
        const float small = b.getWidth() < 34.0f || row == lanes + 2 ? 10.0f : 13.0f;                // many columns: narrow cells, small signs
        if (const int round = processor.getRoundNow(row); round >= 0 && !PnordeRounds::plays(rounds, round) && !processor.isLaneMuted(row))
        { g.setColour(veil); g.fillRect(b.expanded(2.0f)); }
        if (opened == std::make_pair(row, step)) PnordeStyle::brackets(g, b.expanded(3.0f), juce::Colours::white, 8.0f, 2.0f);
        if (chance != 100)
        {
            const juce::Rectangle<float> badge(b.getRight() - small - 2.0f, b.getY() + 2.0f, small, small);
            g.setColour(gold); g.fillRoundedRectangle(badge, 2.7f);
            g.setColour(juce::Colours::black); g.setFont(font(small - 3.0f, true)); PnordeText::draw(g, "%", badge.toNearestInt(), juce::Justification::centred);
        }
        if (rounds != PnordeRounds::everyTime)
        {
            const int many = PnordeRounds::cycle(rounds), which = PnordeRounds::rounds(rounds), now = processor.getRoundNow(row);
            const bool below = row < lanes && isRatchet(row);
            const float room = b.getWidth() - 7.0f - (chance != 100 && !below ? small + 1.5f : 0.0f), pitch = juce::jlimit(1.2f, 5.5f, room / static_cast<float>(many)), size = pitch < 2.2f ? pitch * 0.65f : pitch - 1.4f;
            const juce::Rectangle<float> plate(b.getX() + 2.0f, below ? b.getBottom() - 12.0f : b.getY() + 2.0f, pitch * static_cast<float>(many) + 2.6f, 10.0f);
            g.setColour(juce::Colour(0xff0b0b14).withAlpha(0.72f)); g.fillRect(plate);
            for (int i = 0; i < many; ++i)
            {
                const float x = plate.getX() + 2.0f + pitch * static_cast<float>(i); const bool plays = ((which >> i) & 1) != 0, here = now >= 0 && PnordeRounds::place(now, many) == i;
                g.setColour(plays ? light : juce::Colours::white.withAlpha(0.30f)); g.fillRect(x, plate.getY() + 2.0f, size, 4.0f);
                if (here) { g.setColour(juce::Colours::white); g.fillRect(x, plate.getY() + 7.2f, size, 1.6f); }
            }
        }
        if (nudge != 0)
        {
            const float mid = b.getCentreX(), reach = b.getWidth() * 0.5f - 4.0f, y = b.getBottom() - 6.5f, way = nudge < 0 ? -1.0f : 1.0f, tip = mid + way * juce::jmax(6.0f, reach * static_cast<float>(std::abs(nudge)) / static_cast<float>(PnordeNudge::most));
            g.setColour(juce::Colour(0xff0b0b14).withAlpha(0.72f)); g.fillRect(juce::Rectangle<float>(juce::jmin(mid, tip) - 2.5f, y - 4.5f, std::abs(tip - mid) + 5.0f, 9.0f));
            g.setColour(juce::Colours::white.withAlpha(0.75f)); g.fillRect(mid - 0.6f, y - 3.5f, 1.2f, 7.0f);
            juce::Path arrow; arrow.addTriangle(tip, y, tip - way * 4.5f, y - 3.6f, tip - way * 4.5f, y + 3.6f);
            g.setColour(light); g.fillRect(juce::jmin(mid, tip - way * 4.0f), y - 0.9f, std::abs(tip - way * 4.0f - mid), 1.8f); g.fillPath(arrow);
        }
    };
    for (int row = 0; row < lanes; ++row)
    {
        if (!rowVisible(row) || rowOutsideClip(g, row)) continue;
        const auto& l = lane[static_cast<size_t>(row)];
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int display = l.page * visibleSteps + i;
            if (display >= l.length) break;
            if (const auto b = cell(row, i); pnordeTouches(g, b.expanded(5.0f))) signs(row, storedStepAt(row, display), b);
        }
    }
    if (processor.getProgramLaneEnabled())
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int display = programLanePage * visibleSteps + i;
            if (display >= processor.getProgramLaneLength()) break;
            if (const auto b = programLaneCell(i); pnordeTouches(g, b.expanded(5.0f))) signs(lanes, storedProgramStepAt(display), b);
        }
    if (processor.getChordLaneShown())                     // v0.25.2: CHORD and STRUM
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int step = chordPage * visibleSteps + i;
            if (const auto b = chordCell(i); step < processor.getChordLaneLength() && processor.getChordNoteCount(step) > 0 && pnordeTouches(g, b.expanded(5.0f))) signs(lanes + 1, step, b);
            if (!strumStripVisible() || step >= processor.getStrumLength() || processor.getStrumStep(step) == 0) continue;
            if (const auto b = strumCell(i); pnordeTouches(g, b.expanded(5.0f))) signs(lanes + 2, step, b);
        }
}
// Another round began: the boxes in the cells are drawn again, and whole cells that turn pale or bright.
void PolyrhythmMIDIEditor::watchRounds()
{
    if (const int rest = restRounds(); rest != std::exchange(restSeen, rest) && rowVisible(0)) repaintLayers(restPlate().expanded(2.0f).getSmallestIntegerContainer(), PnordeLayers::one(PnordeLayers::top));
    for (int row = 0; row <= lanes + 2; ++row)
    {
        const int now = processor.getRoundNow(row);
        auto& seen = roundSeen[static_cast<size_t>(row)];
        if (now == seen) continue;
        const int before = std::exchange(seen, now);
        if (row == lanes + 2 ? !strumStripVisible() : !rowVisible(row)) continue;
        const int page = row < lanes ? lane[static_cast<size_t>(row)].page : row > lanes ? chordPage : programLanePage, length = row == lanes + 2 ? processor.getStrumLength() : processor.lengthOf(row);
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int display = page * visibleSteps + i;
            if (display >= length) break;
            const int rounds = processor.getCellRounds(row, row < lanes ? storedStepAt(row, display) : row > lanes ? display : storedProgramStepAt(display));
            if (rounds == PnordeRounds::everyTime) continue;
            const auto b = row < lanes ? cell(row, i) : row == lanes + 1 ? chordCell(i) : row == lanes + 2 ? strumCell(i) : programLaneCell(i);
            const bool turns = (before < 0 || PnordeRounds::plays(rounds, before)) != (now < 0 || PnordeRounds::plays(rounds, now));
            if (turns) repaintLayers(b.expanded(7.0f).getSmallestIntegerContainer(), PnordeLayers::one(PnordeLayers::top) | PnordeLayers::one(PnordeLayers::light));      // with the glow of a step that plays
            else repaintLayers((row < lanes && isRatchet(row) ? b.withTop(b.getBottom() - 14.0f) : b.withHeight(14.0f)).getSmallestIntegerContainer(), PnordeLayers::one(PnordeLayers::top));
        }
    }
    if (const int row = cellOpen().first; row >= 0 && (row == lanes + 2 ? !strumStripVisible() : !rowVisible(row))) dismissContainedPanel();        // its lane is gone (UNDO)
}
