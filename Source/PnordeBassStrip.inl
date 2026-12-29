// ============================================================================
// PnordeBassStrip.inl - v0.17.0 the BASS lane in the main window (since v0.21.0 only in older songs)
// ============================================================================
// WHAT IT DOES
//   New bass lines are ordinary notes in SEQ + PITCH (COMPOSITION page 4, or PITCH PLAYS A in RHYTHM). A song that
//   already has a BASS lane keeps it and sounds the same; moveBass() turns it into SEQ + PITCH when you ask for it.
//   * once there is a bass line: a strip with the whole line as a little piano roll, under CHORD and STRUM
//   * the bridge between the BASS lane of the processor and that tab (bassNow, writeBass, bassAroundNow ...)
//
// WHO USES IT
//   PluginEditor.cpp includes it at the end. Its painting, mouse and layout code asks the functions here.
//
// HOW IT WORKS
//   bassNotes holds the picture. refreshBassStrip() makes it again when something it depends on has changed:
//   the timer compares one number (bassPrint) four times a second.
//
// BE CAREFUL
//   underRow(row) is the height of the strips that hang below a lane. Every place that needs to know how tall a lane
//   is must use it, or the lanes below are drawn on top of each other.
//   v0.25.2: STRUM and BASS can be dragged by their coloured rail and hang below any lane (at first CHORD). See stripLane().
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

// ---- where it is ---------------------------------------------------------------------------------
// Is there a bass line to show? It lives under the CHORD lane, so not without one.
bool PolyrhythmMIDIEditor::bassStripVisible() const noexcept { return processor.getChordLaneShown() && bassNotesWritten; }
float PolyrhythmMIDIEditor::bassExtra() const noexcept { return bassStripVisible() ? getHeight() * 0.050f : 0.0f; }
// The lane a strip hangs below. When that lane is hidden, it is the next visible one above it.
int PolyrhythmMIDIEditor::stripLane(int strip) const noexcept
{
    const int wanted = processor.getStripPlace(strip);
    if (rowVisible(wanted)) return wanted;
    int above = 0;
    for (int i = 0; i < PolyrhythmMIDIProcessor::visualLaneCount && processor.getVisualLaneAt(i) != wanted; ++i)
        if (const int row = processor.getVisualLaneAt(i); rowVisible(row)) above = row;
    return above;
}
float PolyrhythmMIDIEditor::underRow(int row) const noexcept
{
    const float strum = strumExtra(), low = bassExtra();
    return (strum > 0.0f && stripLane(0) == row ? strum : 0.0f) + (low > 0.0f && stripLane(1) == row ? low : 0.0f);
}
float PolyrhythmMIDIEditor::bassTop() const noexcept
{
    const int row = stripLane(1);
    return visualLaneTop(row) + getHeight() * 0.093f + (!processor.getBassFirst() && stripLane(0) == row ? strumExtra() : 0.0f);
}

// ---- moving a strip --------------------------------------------------------------------------------
// The gap between two lanes that is nearest to the mouse.
PolyrhythmMIDIEditor::StripSlot PolyrhythmMIDIEditor::stripSlotAt(float y) const
{
    const float h = static_cast<float>(getHeight());
    const int other = dragFromRow == strumStrip ? 1 : 0;
    const bool otherThere = other == 1 ? bassStripVisible() : strumStripVisible();
    StripSlot best;
    const auto offer = [&](StripSlot s) { if (best.row < 0 || std::abs(s.y - y) < std::abs(best.y - y)) best = s; };
    for (int row = 0; row < PolyrhythmMIDIProcessor::visualLaneCount; ++row)
    {
        if (!rowVisible(row)) continue;
        const float top = visualLaneTop(row) + h * 0.092f;
        if (otherThere && stripLane(other) == row) { offer({ row, true, top }); offer({ row, false, top + underRow(row) }); }
        else offer({ row, false, top });
    }
    return best;
}
void PolyrhythmMIDIEditor::dropStrip()
{
    if (dragSlot.row < 0) return;
    const bool strum = dragFromRow == strumStrip;
    const int other = stripLane(strum ? 1 : 0);
    const bool together = other == dragSlot.row, first = together ? dragSlot.above != strum : false;
    beginEdit();
    if (strum) processor.setStripPlaces(dragSlot.row, processor.getStripPlace(1), first);
    else processor.setStripPlaces(processor.getStripPlace(0), dragSlot.row, first);
    finishEdit();
    resized();
}
// Six dots beside the rail while the mouse is over the name of a lane: here you can take hold of it. The lane that you
// are moving has a frame.
void PolyrhythmMIDIEditor::paintGrips(juce::Graphics& g)
{
    const auto& t = themes[themeIndex];
    const float h = static_cast<float>(getHeight());
    juce::Graphics::ScopedSaveState guard(g);
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), getWidth(), juce::roundToInt(h * 0.808f));
    for (int row = 1; row <= bassStrip; ++row)
    {
        const auto box = reorderHandle(row);
        if (box.isEmpty()) continue;
        if (laneDragActive && row == dragFromRow)
        {
            const auto body = reorderBody(row);
            g.setColour(t.cyan.withAlpha(0.10f)); g.fillRect(body); g.setColour(t.cyan.withAlpha(0.85f)); g.drawRect(body, 1.5f);
        }
        else if (laneDragActive || !box.withRight(gridStartX() - 6.0f).contains(mousePoint)) continue;
        g.setColour(PnordeStyle::readableOn(t.paper.interpolatedWith(juce::Colours::black, cellsDimmed()), t.ink).withAlpha(box.contains(mousePoint) ? 0.95f : 0.55f));
        for (int i = 0; i < 6; ++i) g.fillEllipse(workLeft() + 18.0f + 3.2f * static_cast<float>(i % 2), box.getCentreY() - 6.0f + 4.4f * static_cast<float>(i / 2), 2.0f, 2.0f);
    }
}
// A whole lane or strip, for the frame around it.
juce::Rectangle<float> PolyrhythmMIDIEditor::reorderBody(int row) const
{ const auto r = reorderHandle(row); return { workLeft() + 15.0f, r.getY(), workWidth() - 20.0f, r.getHeight() }; }
// The title of the strip. It opens the BASS tab of RHYTHM.
juce::Rectangle<float> PolyrhythmMIDIEditor::bassChip() const noexcept
{
    const float h = static_cast<float>(getHeight());
    return { workLeft() + 39.0f, bassTop() + h * 0.004f, 70.0f, h * 0.018f };
}
juce::Rectangle<float> PolyrhythmMIDIEditor::bassSwitch() const noexcept
{ return { workLeft() + 112.0f, bassTop() + getHeight() * 0.004f, 40.0f, getHeight() * 0.018f }; }
juce::Rectangle<float> PolyrhythmMIDIEditor::bassPicture() const noexcept
{
    const float left = gridStartX() - 3.0f;
    return { left, bassTop() + getHeight() * 0.003f, pageStartX() - 8.0f - left, getHeight() * 0.038f };
}

// ---- the picture ----------------------------------------------------------------------------------
// One number that changes when anything the picture depends on changes.
std::uint64_t PolyrhythmMIDIEditor::bassPrintNow() const noexcept
{
    std::uint64_t print = 1469598103934665603ull;
    const auto add = [&print](int v) { print = (print ^ static_cast<std::uint32_t>(v)) * 1099511628211ull; };
    for (int i = 0; i < processor.getBassLength(); ++i) add(processor.getBassCell(i));
    for (int v : { processor.getBassLength(), processor.getBassDivision(), processor.getBassTiming(), processor.getBassSwing(), processor.getBassLowest(), processor.getBassOn() ? 1 : 0, processor.getBassPart(),
                   processor.getKey(), processor.getScale(), processor.getChordLaneLength(), processor.getChordLaneDivision(), processor.getChordLaneTiming(), processor.getChordLaneStart(),
                   processor.getChordDirection(), processor.getChordReverse(), processor.getGlobalReverse() ? 1 : 0, processor.getGlobalClockIndex() }) add(v);
    for (int step = 0; step < processor.getChordLaneLength(); ++step)
    {
        const int count = processor.getChordNoteCount(step);
        add(count); add(processor.getChordBuilderRecipe(step)); add(processor.getChordSemitones(step)); add(processor.getChordFollowScale(step) ? 1 : 0);
        for (int v = 0; v < count; ++v) { add(processor.getChordNote(step, v)); add(juce::roundToInt(100.0 * processor.chordExact(step, processor.getChordNote(step, v)))); }      // v0.25.1: also what it sounds like
    }
    return print;
}
// The timer asks four times a second. Returns true when the lanes have to move (a strip came or went).
bool PolyrhythmMIDIEditor::refreshBassStrip()
{
    const auto now = bassPrintNow();
    if (now == bassPrint) return false;
    bassPrint = now;
    const auto s = bassNow();
    const bool before = bassNotesWritten;
    bassNotesWritten = s.anyNote();
    bassNotes.clear();
    if (bassNotesWritten)
    {
        const auto song = bassSongNow(nullptr);
        const double round = song.beats(), line = s.length * s.step(), beats = juce::jlimit(1.0, 128.0, round > 0.0 ? std::ceil(juce::jmax(1.0, line / round) - 1.0e-6) * round : line);
        PnordeBass::listen(s.lane(), song.tonality, 0.0, beats, [&](double at) { return song.at(at); }, [&](double at) { return song.after(at); },
                           [&](double start, double end, int note, int strength) { bassNotes.push_back({ start, end, note, strength }); });
        bassRound = beats;
    }
    if (processor.getChordLaneShown()) repaint(0, juce::roundToInt(bassTop() - getHeight() * 0.013f), getWidth(), juce::roundToInt(getHeight() * 0.03f + bassExtra()));
    return before != bassNotesWritten;
}
void PolyrhythmMIDIEditor::tickBassStrip()
{
    if (++bassTicks % 8 == 0 && refreshBassStrip()) { syncCCVisibility(); resized(); repaint(); }
    if (!bassStripVisible()) return;
    const double at = processor.isHostPlaying() && processor.bassPlays() ? processor.getBassBeat() : -1.0;
    const auto r = bassPicture();
    const float x = at < 0.0 || bassRound <= 0.0 ? -1.0f : r.getX() + r.getWidth() * static_cast<float>(std::fmod(at / bassClock(), bassRound) / bassRound);
    if (std::abs(x - bassPlayhead) < 0.8f) return;
    for (const float edge : { bassPlayhead, x })
        if (edge >= 0.0f)
            repaint(juce::Rectangle<float>(edge - 2.0f, r.getY(), 5.0f, r.getHeight()).getIntersection({ 0.0f, getHeight() * 0.110f, static_cast<float>(getWidth()), getHeight() * 0.808f }).getSmallestIntegerContainer());
    bassPlayhead = x;
}
void PolyrhythmMIDIEditor::paintBassStrip(juce::Graphics& g)
{
    if (!bassStripVisible()) return;
    const float h = static_cast<float>(getHeight()), top = bassTop();
    if (top > h * 0.918f || top + bassExtra() < h * 0.110f) return;
    const auto& theme = themes[themeIndex];
    const auto body = juce::Rectangle<float>(workLeft() + 15.0f, top, workWidth() - 20.0f, h * 0.044f);
    PnordeLaneVisual::laneBackdrop(g, body, theme.paper, theme.coral, chordHoverFade);
    g.setColour(theme.coral);
    g.fillRoundedRectangle(workLeft() + 25.0f, top - h * 0.008f, 4.0f, h * 0.048f, 2.0f);
    const auto r = bassPicture();
    g.setColour(theme.ink.withAlpha(0.06f)); g.fillRoundedRectangle(r, PnordeStyle::stripRadius);
}
// The notes, the playhead and the words are drawn over the darkness, like the words of every lane.
void PolyrhythmMIDIEditor::paintBassStripForeground(juce::Graphics& g)
{
    const float h = static_cast<float>(getHeight());
    const auto& theme = themes[themeIndex];
    juce::Graphics::ScopedSaveState guard(g);
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), getWidth(), juce::roundToInt(h * 0.808f));
    if (!bassStripVisible()) return;                                        // v0.21.0: no "+ BASS" any more
    const bool on = processor.getBassOn();
    const auto chip = bassChip();
    if (chip.getBottom() > h * 0.110f && chip.getY() < h * 0.918f && pnordeTouches(g, chip.expanded(3.0f)))
    {
        juce::Path tab;
        tab.addRoundedRectangle(chip, 5.0f);
        g.setColour(theme.coral.withAlpha(0.92f)); g.fillPath(tab);
        g.setColour(theme.coral.brighter(0.3f)); g.strokePath(tab, juce::PathStrokeType(1.0f));
        g.setColour(PnordeStyle::readableOn(theme.coral, juce::Colours::white));
        g.setFont(font(h * 0.0118f, true));
        PnordeText::draw(g, "BASS", chip.toNearestInt(), juce::Justification::centred);
    }
    const float top = bassTop();
    if (top > h * 0.918f || top + bassExtra() < h * 0.110f) return;
    const float darkness = PnordeLaneVisual::darkness(processor);
    const auto words = PnordeLaneVisual::title(theme.coral, theme.paper, darkness);
    {
        const auto sw = bassSwitch();
        g.setColour(on ? theme.coral.withAlpha(0.85f) : theme.paper.withAlpha(0.9f)); g.fillRoundedRectangle(sw, 5.0f);
        g.setColour(theme.coral.brighter(0.25f)); g.drawRoundedRectangle(sw, 5.0f, 1.0f);
        g.setColour(PnordeStyle::readableOn(on ? theme.coral : theme.paper, juce::Colours::white));
        g.setFont(font(h * 0.0118f, true));
        PnordeText::draw(g, on ? "ON" : "OFF", sw.toNearestInt(), juce::Justification::centred);
    }
    g.setColour(words.withAlpha(0.8f)); g.setFont(font(h * 0.0115f));
    PnordeText::fitted(g, bassTitle(), juce::Rectangle<float>(workLeft() + 41.0f, top + h * 0.024f, 200.0f, h * 0.018f).toNearestInt(), juce::Justification::centredLeft, 1);
    const auto r = bassPicture();
    if (!pnordeTouches(g, r)) return;
    int low = 127, high = 0;
    for (const auto& n : bassNotes) { low = juce::jmin(low, n.note); high = juce::jmax(high, n.note); }
    const float row = (r.getHeight() - 4.0f) / static_cast<float>(juce::jmax(12, high - low + 1));
    for (const auto& n : bassNotes)
    {
        const auto box = juce::Rectangle<float>(r.getX() + r.getWidth() * static_cast<float>(n.start / bassRound), r.getBottom() - 2.0f - row * static_cast<float>(n.note - low + 1),
                                                juce::jmax(1.6f, r.getWidth() * static_cast<float>((n.end - n.start) / bassRound) - 1.0f), juce::jmax(2.4f, row - 0.4f));
        if (!pnordeTouches(g, box)) continue;
        g.setColour(words.withAlpha(!on ? 0.28f : n.strength < 60 ? 0.5f : 0.95f)); g.fillRect(box);
    }
    if (bassPlayhead >= 0.0f) { g.setColour(theme.ink.withAlpha(0.9f)); g.fillRect(bassPlayhead - 0.7f, r.getY(), 1.6f, r.getHeight()); }
}
// The words beside the picture.
juce::String PolyrhythmMIDIEditor::bassTitle() const
{
    if (!processor.getBassOn()) return "silent";
    if (processor.getBassPart() == PolyrhythmMIDIProcessor::allButTheBass) return "left to another PNORDE";
    int idea = -1; bool own = false;
    for (const auto& line : juce::StringArray::fromLines(processor.getBassMemory()))
    {
        if (line.startsWith("idea=")) idea = line.substring(5).getIntValue();
        if (line.startsWith("own=")) own = line.substring(4).getIntValue() != 0;
    }
    const auto name = juce::isPositiveAndBelow(idea, int(PnordeBassLines::ideaCount)) ? juce::String(PnordeBassLines::idea(idea).name) + (own ? "  +" : "") : juce::String("your own line");
    return processor.getBassPart() == PolyrhythmMIDIProcessor::onlyTheBass ? name + "  -  ONLY THE BASS" : name;
}

// ---- mouse --------------------------------------------------------------------------------------------
juce::String PolyrhythmMIDIEditor::bassTooltipAt(juce::Point<float> p) const
{
    if (!bassStripVisible()) return {};
    if (bassChip().contains(p)) return "Open the BASS tab: other ideas, the piano roll, HEAR IT and DRAG BASS. MOVE IT INTO SEQ + PITCH is there, too.";
    if (p.y < bassTop() || p.y >= bassTop() + getHeight() * 0.044f) return {};
    if (bassSwitch().contains(p)) return processor.getBassOn() ? "The bass plays. Click: silence it." : "The bass is silent. Click: let it play.";
    return "The bass line, once through your chords. Click to change it. Right-click for more.";
}
// A click on the strip of the BASS lane. true = it was for the strip.
bool PolyrhythmMIDIEditor::bassMouseDown(const juce::MouseEvent& e, juce::Point<float> p)
{
    const float h = static_cast<float>(getHeight());
    if (p.y < h * 0.110f || p.y >= h * 0.918f) return false;
    if (!bassStripVisible()) return false;
    const bool onStrip = p.y >= bassTop() && p.y < bassTop() + h * 0.044f;
    if (!onStrip && !bassChip().contains(p)) return false;
    if (e.mods.isPopupMenu()) { showBassMenu(); return true; }
    if (bassSwitch().contains(p))
    {
        beginEdit(); processor.setBassOn(!processor.getBassOn()); finishEdit();
        refreshBassStrip(); repaint();
        return true;
    }
    showRhythmPanel(2);
    return true;
}
// The menu of the BASS lane.
void PolyrhythmMIDIEditor::showBassMenu()
{
    juce::PopupMenu menu, channel, part;
    menu.addSectionHeader("BASS");
    menu.addItem(1, "Change it...");
    menu.addItem(5, "Move it into SEQ + PITCH...");
    menu.addItem(2, "The bass plays", true, processor.getBassOn());
    channel.addItem(100, "Same as PNORDE", true, processor.getBassChannel() == 0);
    for (int ch = 1; ch <= 16; ++ch) channel.addItem(100 + ch, "Channel " + juce::String(ch), true, processor.getBassChannel() == ch);
    menu.addSubMenu("MIDI channel for the bass", channel);
    part.addItem(200, "Everything", true, processor.getBassPart() == 0);
    part.addItem(201, "Only the bass", true, processor.getBassPart() == 1);
    part.addItem(202, "All but the bass", true, processor.getBassPart() == 2);
    menu.addSubMenu("What this PNORDE plays", part);
    menu.addSeparator();
    menu.addItem(3, "Save it as a .mid  (Documents/PNORDE/MIDI)");
    menu.addItem(4, "Remove the bass");
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(localAreaToGlobal(bassChip().getSmallestIntegerContainer())), [safe](int id)
    {
        if (safe == nullptr || id == 0) return;
        auto& proc = safe->processor;
        if (id == 1) { safe->showRhythmPanel(2); return; }
        if (id == 5) { safe->askToMoveBass(); return; }
        if (id == 3)
        {
            const auto song = safe->bassSongNow(nullptr);
            const double clock = safe->bassClock();
            PnordeHearLoop::Loop tape;
            for (const auto& n : safe->bassNotes)
                if (const int note = safe->bassKey(n.note); note >= 0)
                { tape.add(n.start * clock, true, note, n.strength, PnordeHearLoop::bassPart); tape.add(n.end * clock, false, note, 0, PnordeHearLoop::bassPart); }
            const auto file = safe->writeBassClip(std::move(tape), safe->bassRound * clock);
            if (file.existsAsFile()) file.revealToUser();
            return;
        }
        safe->beginEdit();
        if (id == 2) proc.setBassOn(!proc.getBassOn());
        else if (id == 4)
        {
            for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) proc.setBassCell(i, 0);
            proc.setBassOn(false); proc.setBassMemory({});
        }
        else if (id >= 100 && id <= 116) proc.setBassChannel(id - 100);
        else if (id >= 200 && id <= 202) proc.setBassPart(id - 200);
        safe->finishEdit();
        safe->refreshBassStrip();
        safe->syncCCVisibility(); safe->resized(); safe->repaint();
    });
}

// ---- v0.21.0 out of the lane, into SEQ + PITCH -------------------------------------------------------------
// Asks first. "NOT NOW" and a click beside the box change nothing.
void PolyrhythmMIDIEditor::askToMoveBass()
{
    dismissContainedPanel();
    refreshBassStrip();
    if (!bassNow().anyNote()) return;
    const auto& t = themes[themeIndex];
    if (!moveBass(false)) { say("THIS BASS STAYS WHERE IT IS", "It is longer or finer than the 128 steps of SEQ + PITCH, so it cannot be moved without losing notes. It keeps playing as before."); return; }
    juce::String words = "The bass becomes ordinary notes: you can change every one of them, and LEARN shows how to play it. Its own lane goes away. UNDO brings everything back.";
    if (lineMark() != 0) words << "\nSEQ + PITCH hold other notes now: they would be REPLACED.";
    if (processor.getBassChannel() != 0) words << "\nThe bass then plays on the same MIDI channel as the rest of PNORDE.";
    if (processor.getChordLaneShown() && processor.getChordPlayMode() == 0 && !processor.strumInUse()) words << "\nThe chords no longer start with SEQ, but with every step of CHORD.";
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    askBox.ask(*this, { t.paper, t.ink, t.coral }, "MOVE THE BASS INTO SEQ + PITCH?", words,
               { { "MOVE IT", t.teal, [safe] { if (safe != nullptr) safe->moveBass(true); } }, { "NOT NOW", t.middle, {} } });
}
// Writes the BASS lane into SEQ, PITCH, OCTAVE, VELOCITY, GATE and SLIDE, once through the chords, and empties it.
// really = false: only says whether that is possible.
bool PolyrhythmMIDIEditor::moveBass(bool really)
{
    const auto s = bassNow();
    const auto song = bassSongNow(nullptr);
    const double round = song.beats(), length = s.length * s.step(), all = round > 0.0 ? std::ceil(juce::jmax(1.0, length / round) - 1.0e-6) * round : length;
    auto lane = s.lane(); lane.swing = PnordeSwing::straight;           // SEQ swings by itself, by the same amount
    std::vector<PnordeBand::BassNote> notes;
    PnordeBass::listen(lane, song.tonality, 0.0, all, [&](double at) { return song.at(at); }, [&](double at) { return song.after(at); },
                       [&](double start, double end, int note, int strength) { notes.push_back({ start, end, note, strength }); });
    double step = s.step(); int division = s.division;
    const auto onGrid = [&notes](double grid) { return std::all_of(notes.begin(), notes.end(), [grid](const auto& n) { return std::abs(n.start / grid - std::round(n.start / grid)) < 0.01; }); };
    while (all / step > 128.01 && division < 10 && s.swing == PnordeSwing::straight && onGrid(step * 2.0)) { step *= 2.0; ++division; }
    const int count = juce::roundToInt(all / step);
    if (notes.empty() || count < 1 || count > 128 || std::abs(count * step - all) > 0.01 || !onGrid(step)) return false;
    if (!really) return true;
    const int key = processor.getKey(), mask = song.tonality.scale;
    // Leading notes may lie outside the SCALE. PITCH plays them only when SCALE is Chromatic; where other chords listen to
    // the SCALE they go to the nearest note of it instead.
    bool outside = false, followed = PnordeTunings::isMicrotonal(processor.getScale());
    for (const auto& n : notes) outside = outside || !(mask >> PnordeBass::pc(n.note) & 1);
    for (int i = 0; i < processor.getChordLaneLength(); ++i) followed = followed || (processor.getChordNoteCount(i) > 0 && processor.getChordFollowScale(i));
    if (outside && followed) for (auto& n : notes) n.note = PnordeBand::detail::insideScale(n.note, mask);
    PnordeBand::Result r;
    r.valid = r.hasMelody = true; r.lineKind = PnordeBand::bassLine; r.key = key;
    r.melody.scale = outside && !followed ? 0 : processor.getScale();
    PnordeBand::detail::fillBassLanes(r.melody, notes, step, count, key, nullptr);
    beginEdit();
    for (int row = 0; row < 7; ++row) { processor.setLaneTiming(row, s.timing); processor.setLaneRotation(row, 0); }
    processor.setLaneDivision(0, division);
    processor.setLaneSwing(0, s.swing);
    for (int i = 0; i < count; ++i) processor.setPitchCellEnabled(i, true);
    if (processor.getChordLaneShown()) processor.setChordPlayMode(1);          // the chords on their own clock, the line on SEQ
    applyMusicalPhrase(laneLine(r), false, true, false);
    for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) processor.setBassCell(i, 0);
    processor.setBassOn(false); processor.setBassMemory({});
    finishEdit();
    refreshBassStrip();
    syncCCVisibility(); resized(); repaint();
    return true;
}

// ---- the bridge to the BASS tab (PnordeBassPanel.inl) ----------------------------------------------------
PnordeBassLines::Setting PolyrhythmMIDIEditor::bassNow() const
{
    PnordeBassLines::Setting s;
    for (int i = 0; i < PnordeBass::maxCells; ++i) s.cells[static_cast<size_t>(i)] = processor.getBassCell(i);
    s.length = processor.getBassLength(); s.division = processor.getBassDivision(); s.timing = processor.getBassTiming(); s.swing = processor.getBassSwing();
    s.channel = processor.getBassChannel(); s.lowest = processor.getBassLowest(); s.part = processor.getBassPart();
    s.on = processor.getBassOn(); s.chordLane = processor.getChordLaneShown();
    s.memory = processor.getBassMemory().toStdString();
    return s;
}
void PolyrhythmMIDIEditor::writeBass(const PnordeBassLines::Setting& s)
{
    const bool shown = processor.getChordLaneShown();
    for (int i = 0; i < PnordeBass::maxCells; ++i) processor.setBassCell(i, s.cells[static_cast<size_t>(i)]);
    processor.setBassLength(s.length); processor.setBassDivision(s.division); processor.setBassTiming(s.timing); processor.setBassSwing(s.swing);
    processor.setBassChannel(s.channel); processor.setBassLowest(s.lowest); processor.setBassPart(s.part);
    processor.setBassOn(s.on); processor.setChordLaneShown(s.chordLane);
    processor.setBassMemory(juce::String(s.memory));
    if (refreshBassStrip() || shown != s.chordLane) { syncCCVisibility(); resized(); repaint(); }
}
// How much slower or faster everything runs because of the CLOCK of the whole instrument.
double PolyrhythmMIDIEditor::bassClock() const noexcept
{
    static constexpr double factors[] { 4.0, 2.0, 1.0, 0.5, 0.25 };
    return factors[juce::jlimit(0, 4, processor.getGlobalClockIndex())];
}
// Which key the synth gets for a note: another one when OUT is KEYMAP and the scale is not made of half steps.
int PolyrhythmMIDIEditor::bassKey(int note) const noexcept
{ return processor.getOutputMode() == PnordeTuningOutput::keymap ? PnordeTuningOutput::keymapNote(note, processor.getKey(), processor.getKeymapDivisions()) : note; }
// The chords in the order in which they sound, once around. names: what is written on them.
PnordeBassLines::Song PolyrhythmMIDIEditor::bassSongNow(std::vector<std::string>* names)
{
    PnordeBassLines::Song song;
    song.tonality = processor.getBassTonality();
    song.meter = processor.getStrumMeter() != 0 ? processor.getStrumMeter() : PnordeRhythm::meterForNumerator(processor.getHostNumerator());
    const int length = processor.getChordLaneLength() - processor.getLaneBegin(PolyrhythmMIDIProcessor::chordRow), ticks = processor.getChordDirection() == PnordePlayback::pingPong && length > 1 ? 2 * length - 2 : length;
    const double cell = processor.getChordStepBeats() / bassClock();
    int last = -1;
    for (int back = 1; back <= ticks && last < 0; ++back)           // what still sounds when the round begins again
        if (const int step = processor.getChordStepForTick(ticks - back); processor.getChordNoteCount(step) > 0) last = step;
    if (last < 0) return song;
    for (int tick = 0; tick < ticks; ++tick)
    {
        if (const int step = processor.getChordStepForTick(tick); processor.getChordNoteCount(step) > 0) last = step;
        const auto harmony = processor.getChordHarmony(last);
        const auto name = names != nullptr ? chordLabelForStep(last) : std::string();
        if (!song.chords.empty() && song.chords.back().harmony == harmony && (names == nullptr || names->back() == name)) { song.chords.back().beats += cell; continue; }
        song.chords.push_back({ tick * cell, cell, harmony });
        if (names != nullptr) names->push_back(name);
    }
    return song;
}
// What a bass line has to know about the song: time, chords and key.
PnordeBassLines::Around PolyrhythmMIDIEditor::bassAroundNow()
{
    PnordeBassLines::Around a;
    a.clock = bassClock();
    a.song = bassSongNow(&a.names);
    for (const auto& line : juce::StringArray::fromLines(processor.getCompositionMemory()))
        if (line.startsWith("genre=") && line.substring(6).getIntValue() > 0) a.genre = juce::jlimit(0, PnordeBand::genreCount - 1, line.substring(6).getIntValue() - 1);
    a.strummed = processor.getChordLaneShown() && processor.strumInUse();
    // LIKE THE STRUM: where does your strum strike, and how hard? PNORDE plays it ahead and listens. No strum: SEQ.
    const double bar = PnordeMeter::barBeats(a.song.meter), beats = juce::jlimit(bar, 8.0 * bar, a.song.beats() > 0.0 ? a.song.beats() : bar);
    a.song.hits.assign(static_cast<size_t>(juce::jlimit(1, 512, juce::roundToInt(beats * 4.0))), 0);
    const auto tape = bassBand(beats * a.clock, a.strummed ? PolyrhythmMIDIProcessor::onlyTheChords : PolyrhythmMIDIProcessor::allButTheBass);
    for (const auto& e : tape.events)
        if (e.on && e.code < 128)
            if (const auto at = static_cast<size_t>(juce::jmax(0, juce::roundToInt(e.beat / a.clock * 4.0 - 0.1))); at < a.song.hits.size()) a.song.hits[at] = juce::jmax(a.song.hits[at], e.value);
    return a;
}
// So many beats of what PNORDE plays without the bass.
PnordeHearLoop::Loop PolyrhythmMIDIEditor::bassBand(double beats, int part)
{
    PnordeHearLoop::Loop tape;
    tape.length = beats;
    const int numerator = juce::jlimit(1, 32, processor.getHostNumerator()), denominator = juce::jmax(1, processor.getHostDenominator());
    const int counts = juce::jmax(1, static_cast<int>(std::ceil(beats * denominator / 4.0 - 1.0e-6)));
    const auto clip = processor.renderSequence(juce::jmin(counts / numerator, int(PnordeSequenceRender::maxBars)), counts % numerator, 48000.0, 256, part);
    for (const auto& e : clip.events)
    {
        if (e.size < 3 || e.beat >= beats - 1.0e-6) continue;
        const int kind = e.data[0] & 0xf0;
        if (kind == 0x90 && e.data[2] > 0) tape.add(e.beat, true, e.data[1], e.data[2]);
        else if (kind == 0x80 || kind == 0x90) tape.add(e.beat, false, e.data[1], 0);
        else if (kind == 0xb0 && e.data[1] == 64) tape.add(e.beat, true, PnordeHearLoop::pedalCode, e.data[2]);
    }
    return tape;
}
// The bass as a MIDI file, ready to be dragged.
juce::File PolyrhythmMIDIEditor::writeBassClip(PnordeHearLoop::Loop tape, double beats)
{
    tape.tidy();
    const int channel = (processor.getBassChannel() == 0 ? processor.getDefaultMidiChannel() : processor.getBassChannel()) - 1;
    std::vector<PnordeSequenceRender::Event> events;
    for (const auto& e : tape.events)
    {
        PnordeSequenceRender::Event out;
        out.beat = e.beat; out.size = 3;
        out.data[0] = static_cast<std::uint8_t>((e.on ? 0x90 : 0x80) | (channel & 15)); out.data[1] = static_cast<std::uint8_t>(e.code & 127); out.data[2] = static_cast<std::uint8_t>(juce::jlimit(0, 127, e.value));
        events.push_back(out);
    }
    if (events.empty()) return {};
    const double bpm = processor.getManualTempoEnabled() ? processor.getManualTempoBpm() : processor.getHostBpm();
    const juce::String stem = "PNORDE bass " + juce::String(juce::roundToInt(bpm)) + "bpm";
    const auto bytes = PnordeSequenceRender::writeFile(events, bpm, beats, processor.getHostNumerator(), processor.getHostDenominator(), stem.toStdString());
    const auto folder = midiClipFolder();
    const auto file = folder.getChildFile(juce::File::createLegalFileName(stem) + ".mid");
    if (folder.createDirectory().wasOk() && file.replaceWithData(bytes.data(), bytes.size())) return file;
    say("NO CLIP WAS MADE", "PNORDE could not write it. The disk may be full, or this folder may be protected:\n" + pnordeWhere(folder));
    return {};
}
