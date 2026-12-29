// ============================================================================
// PnordeLaneMarkers.inl - v0.23.0 the BEGINNING marker of a lane, and CROP
// ============================================================================
// Included once at the end of PluginEditor.cpp. Functions of PolyrhythmMIDIEditor.
//
// WHAT IT DOES
//   Every lane has a marker at its end. This is the one at its beginning: drag it to the right, and the steps before it
//   are skipped. They stay in the lane, darkened, and come back when you drag it to the left again. The place where the
//   lane starts goes along. A right-click on a step number asks what this step should be: the beginning, the end ...
//   CROP throws away what is outside the two markers, after a question. UNDO brings it back.
//
// HOW IT WORKS
//   Rows count as in the whole window: 0..20 are the normal lanes, then PROGRAM, then CHORD. The marker itself lives in
//   the processor (getLaneBegin, setLaneBegin, cropLane).
//
// BE CAREFUL
//   The marker is a place on the SCREEN, not a stored cell: a rotated lane turns only behind the marker.
// ============================================================================

// One cell of any row.
juce::Rectangle<float> PolyrhythmMIDIEditor::anyCell(int row, int local) const
{ return row == lanes + 1 ? chordCell(local) : row == lanes ? programLaneCell(local) : cell(row, local); }
int PolyrhythmMIDIEditor::pageOf(int row) const noexcept
{ return row == lanes + 1 ? chordPage : row == lanes ? programLanePage : lane[static_cast<size_t>(row)].page; }

// Where the marker is, or a negative number when it is on another page.
float PolyrhythmMIDIEditor::beginMarkerX(int row) const
{
    const int local = processor.getLaneBegin(row) - pageOf(row) * visibleSteps;
    return local < 0 || local >= visibleSteps ? -1.0f : anyCell(row, local).getX() - 4.0f;
}
// Which row's marker is under the mouse, -1 = none.
int PolyrhythmMIDIEditor::beginMarkerAt(juce::Point<float> p) const
{
    const float h = static_cast<float>(getHeight());
    if (p.y < h * 0.110f || p.y >= h * 0.918f) return -1;
    const float reach = juce::jmin(9.0f, stepStride() * 0.24f);
    for (int row = 0; row <= lanes + 1; ++row)
    {
        if (!rowVisible(row)) continue;
        const float top = visualLaneTop(row);
        if (p.y < top + h * 0.013f || p.y > top + h * 0.090f) continue;
        const float x = beginMarkerX(row);
        if (x >= 0.0f && std::abs(p.x - x) <= (p.y < top + h * 0.040f ? reach : 3.5f)) return row;
        return -1;
    }
    return -1;
}
// The mouse went down on it.
bool PolyrhythmMIDIEditor::beginMarkerDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown() || e.mods.isPopupMenu()) return false;
    const int row = beginMarkerAt(e.getEventRelativeTo(this).position);
    if (row < 0) return false;
    beginEdit();                                          // mouseUp() closes it: one drag = one UNDO
    beginDragRow = row; repaint();
    return true;
}
void PolyrhythmMIDIEditor::beginMarkerDrag(const juce::MouseEvent& e)
{
    const int row = beginDragRow, last = processor.lengthOf(row) - 1;
    const float x = e.getEventRelativeTo(this).position.x;
    const int local = juce::jlimit(0, visibleSteps - 1, juce::roundToInt((x + 4.0f - gridStartX()) / stepStride()));
    const int step = juce::jlimit(0, last, pageOf(row) * visibleSteps + local);
    if (step == processor.getLaneBegin(row)) return;
    processor.setLaneBegin(row, step);
    repaint();
}

// The skipped steps are darkened, then the markers. Drawn over the finished lanes, so it also covers their lights.
void PolyrhythmMIDIEditor::paintBeginMarkers(juce::Graphics& g)
{
    const float h = static_cast<float>(getHeight());
    const auto& theme = themes[themeIndex];
    const auto colours = pnordeNormalLaneColours(theme);
    const float darkness = PnordeLaneVisual::darkness(processor);
    const auto shade = theme.paper.interpolatedWith(juce::Colours::black, juce::jlimit(0.0f, 0.9f, darkness)).withAlpha(0.74f);
    juce::Graphics::ScopedSaveState guard(g);
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), getWidth(), juce::roundToInt(h * 0.808f));
    for (int row = 0; row <= lanes + 1; ++row)
    {
        if (!rowVisible(row)) continue;
        const float top = visualLaneTop(row);
        if (top > h * 0.918f || top + h * 0.105f < h * 0.110f) continue;
        const int begin = processor.getLaneBegin(row), first = pageOf(row) * visibleSteps, skipped = juce::jlimit(0, visibleSteps, begin - first);
        const float x = beginMarkerX(row);
        if (skipped > 0)
        {
            const float left = gridStartX() - 6.0f, right = x >= 0.0f ? x : anyCell(row, skipped - 1).getRight() + 3.0f;
            const bool strumToo = row == lanes + 1 && strumStripVisible() && processor.getStrumLinked();
            const juce::Rectangle<float> area(left, top + h * 0.020f, right - left, h * 0.071f);
            if (pnordeTouches(g, area)) { g.setColour(shade); g.fillRect(area); }
            if (strumToo) { g.setColour(shade); g.fillRect(left, strumTop() - h * 0.002f, right - left, strumExtra()); }      // v0.25.2: wherever STRUM is
        }
        if (x < 0.0f || !pnordeTouches(g, { x - 14.0f, top, 28.0f, h * 0.1f })) continue;
        const bool held = beginDragRow == row, over = held || (beginDragRow < 0 && beginMarkerAt(mousePoint) == row);
        const auto accent = row == lanes + 1 ? PnordeLaneVisual::accent(theme, true) : row == lanes ? PnordeLaneVisual::accent(theme, false) : colours[static_cast<size_t>(row)];
        // At step 1 it only shows that it is there. Moved, it is as bright as the marker at the end.
        const float strength = begin > 0 || over ? 0.96f : 0.50f;
        const auto light = PnordeLaneVisual::title(accent, theme.paper, darkness).withAlpha(strength);
        g.setColour(light);
        g.fillRoundedRectangle(x - (over ? 2.0f : 1.5f), top + h * 0.039f, over ? 4.0f : 3.0f, h * 0.051f, 1.5f);
        const float size = juce::jmin(7.0f, stepStride() * 0.2f) * (over ? 1.25f : 1.0f), y = top + h * 0.027f;
        juce::Path flag;                                  // points into the lane: "from here"
        flag.addTriangle(x - 1.5f, y - size, x - 1.5f, y + size, x - 1.5f + size * 1.5f, y);
        g.fillPath(flag);
        if (!held) continue;
        const auto text = begin == 0 ? juce::String("Begins with step 1") : "Begins with step " + juce::String(begin + 1) + "  (" + juce::String(begin) + " skipped)";
        g.setFont(font(12.0f, true));
        const float w = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), text) + 22.0f;
        const auto box = juce::Rectangle<float>(juce::jlimit(8.0f, getWidth() - w - 8.0f, x - 12.0f), juce::jmax(h * 0.113f, top - 20.0f), w, 23.0f);
        g.setColour(theme.paper.contrasting(0.14f)); g.fillRoundedRectangle(box, 4.0f);
        g.setColour(accent.brighter(0.3f)); g.drawRoundedRectangle(box, 4.0f, 1.4f);
        g.setColour(theme.ink); PnordeText::draw(g, text, box.toNearestInt(), juce::Justification::centred, false);
    }
}

// A click on a step number before the marker brings the marker there. Else it is the length, as always.
bool PolyrhythmMIDIEditor::numberBringsBegin(int row, int step)
{
    if (step >= processor.getLaneBegin(row)) return false;
    beginEdit(); processor.setLaneBegin(row, step); finishEdit(); repaint();
    return true;
}
// Which step number (or skipped step) is at this place? {-1, 0} = none.
std::pair<int, int> PolyrhythmMIDIEditor::stepNumberAt(juce::Point<float> p) const
{
    const float h = static_cast<float>(getHeight());
    if (p.y < h * 0.110f || p.y >= h * 0.918f) return { -1, 0 };
    for (int row = 0; row <= lanes + 1; ++row)
    {
        if (!rowVisible(row)) continue;
        const float top = visualLaneTop(row);
        if (p.y < top + h * 0.022f || p.y > top + h * 0.090f) continue;
        for (int i = 0; i < visibleSteps; ++i)
        {
            const auto b = anyCell(row, i); const int step = pageOf(row) * visibleSteps + i;
            if (step >= PolyrhythmMIDIProcessor::maxSteps || p.x < b.getX() || p.x > b.getRight()) continue;
            const bool outside = step < processor.getLaneBegin(row) || step >= processor.lengthOf(row);
            return p.y < b.getY() || outside ? std::pair<int, int> { row, step } : std::pair<int, int> { -1, 0 };
        }
        return { -1, 0 };
    }
    return { -1, 0 };
}
juce::String PolyrhythmMIDIEditor::cropWords(int row) const
{ return "Crop to this part  (steps " + juce::String(processor.getLaneBegin(row) + 1) + " to " + juce::String(processor.lengthOf(row)) + ")..."; }
// What the right mouse button offers on a step number.
void PolyrhythmMIDIEditor::showStepMenu(int row, int step)
{
    const int begin = processor.getLaneBegin(row), length = processor.lengthOf(row);
    juce::PopupMenu menu;
    menu.addSectionHeader("STEP " + juce::String(step + 1));
    menu.addItem(1, "The lane begins here  (steps before it are skipped)", step < length, step == begin && begin > 0);
    menu.addItem(2, "The lane ends here", step >= begin, step == length - 1);
    menu.addItem(3, "Start with this step after RESET", step >= begin && step < length, step == processor.startOf(row));
    if (begin > 0) menu.addItem(4, "Skip nothing  (begin with step 1)");
    menu.addSeparator();
    menu.addItem(5, cropWords(row));
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    const auto at = anyCell(row, step - pageOf(row) * visibleSteps).toNearestInt();
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(localAreaToGlobal(at)), [safe, row, step](int what)
    { if (safe != nullptr && what > 0) safe->stepMenuAction(row, step, what); });
}
void PolyrhythmMIDIEditor::stepMenuAction(int row, int step, int what)
{
    if (!rowVisible(row)) return;
    if (what == 5) { askToCrop(row); return; }
    beginEdit();
    if (what == 1) processor.setLaneBegin(row, step);
    else if (what == 4) processor.setLaneBegin(row, 0);
    else if (what == 2) { if (row == lanes + 1) processor.setChordLaneLength(step + 1); else if (row == lanes) processor.setProgramLaneLength(step + 1); else setLength(row, step + 1, false); }
    else if (what == 3) { if (row == lanes + 1) processor.setChordLaneStart(step); else if (row == lanes) processor.setProgramLaneStart(step); else processor.setLaneStartStep(row, step); }
    finishEdit(); repaint();
}
// CROP. It throws steps away, so it asks first.
void PolyrhythmMIDIEditor::askToCrop(int row)
{
    if (!rowVisible(row) || askBox.open()) return;
    const auto& t = themes[themeIndex];
    const int begin = processor.getLaneBegin(row), end = processor.lengthOf(row);
    const auto name = row == lanes + 1 ? juce::String("CHORD") : row == lanes ? juce::String("PROGRAM") : laneDisplayName(row).toUpperCase();
    askBox.ask(*this, { t.paper, t.ink, t.coral }, "CROP " + name + "?",
        "Only steps " + juce::String(begin + 1) + " to " + juce::String(end) + " stay. Everything outside them is deleted"
        + (row == lanes + 1 && processor.getStrumLinked() ? juce::String(", chords and strums") : juce::String()) + ". It sounds the same as now. UNDO brings it all back.",
        { { "CROP", t.coral, [this, row] { cropNow(row); } }, { "CANCEL", t.paper.contrasting(0.12f), {} } });
}
void PolyrhythmMIDIEditor::cropNow(int row)
{
    beginEdit();
    processor.cropLane(row);
    finishEdit();
    if (row == lanes + 1) chordPage = 0; else if (row == lanes) programLanePage = 0; else lane[static_cast<size_t>(row)].page = 0;
    syncFromProcessor(true);
    repaint();
}
