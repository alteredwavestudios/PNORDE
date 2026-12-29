// ============================================================================
// PnordeMutateLane.inl - v0.25.0 the MUTATE lane in the window: other lanes change by themselves, and come back
// ============================================================================
// Included once at the end of PluginEditor.cpp. Functions of PolyrhythmMIDIEditor.
//
// WHAT IT DOES
//   The cells of the lane: "20%" = when this step begins, so many of the steps in the chosen lanes get a new idea.
//   A round arrow = back to what you wrote. A dash = nothing changes. Above the cells:
//     CHANGES: SEQ + PITCH   which lanes change (a list with ticks)
//     LOCK                   it stays exactly as it sounds now, also in the saved song
//     REROLL                 other dice: it changes in another way
//     RESTORE                back to what you wrote, right now
//   In the lanes themselves, every step that plays something else now has a bright frame in the colour of the MUTATE lane, and
//   a small strip that says what it plays. What you wrote stands above the strip, unchanged.
//
// WHO USES IT
//   PluginEditor.cpp: the constructor, resized(), syncCCVisibility() and applyTheme() for the four controls; mouseDown(),
//   mouseUp() and updateDragValue() for the cells; paintNames() for the notes; showLaneDirectionMenu() and getTooltip()
//
// HOW IT WORKS
//   The window decides nothing. It asks the processor what is heard (heardGate, heardValue, heardCell) and tells it what you
//   want (setMutateTargets, setMutateLocked, setMutateSeed, restoreMutation, keepMutation). How a lane changes is written in
//   PnordeMutate.h. The timer asks watchMutation() whether something has changed, and only then the notes are drawn again.
//
// HOW TO CHANGE IT
//   The words and amounts of the list for one cell: mutateAmounts. The frame and the strip: `frame` and `strip` in
//   paintMutations(). A frame reaches `mutateGlow` points out of its cell; watchMutation() draws that much again.
//
// BE CAREFUL
//   A `target` is a lane (its row), or PnordeMutate::chordTarget / strumTarget. `stored` is the cell in the memory of the lane,
//   not its place on the screen. Only askToKeepMutation() writes into your lanes, and it asks first.
// ============================================================================

static constexpr float mutateGlow = 5.5f;

// ---- the four controls above the cells --------------------------------------------------------------
void PolyrhythmMIDIEditor::makeMutateControls()
{
    mutateWhich.setTitle("Which lanes MUTATE changes"); mutateWhich.onOpen = [this] { showMutateLanes(); };
    mutateLockButton.onClick = [this] { mutateDo([this] { processor.setMutateLocked(!processor.isMutateLocked()); }); };
    mutateReroll.setButtonText("REROLL"); mutateReroll.onClick = [this] { rerollMutation(); };
    mutateBack.setButtonText("RESTORE"); mutateBack.onClick = [this] { mutateDo([this] { processor.restoreMutation(); }); };
    for (auto* c : std::initializer_list<juce::Component*> { &mutateWhich, &mutateLockButton, &mutateReroll, &mutateBack }) scrollContent.addChildComponent(c);
}
void PolyrhythmMIDIEditor::placeMutateControls(int x, int y, int h)
{
    mutateWhich.setBounds(x, y, 218, h); mutateLockButton.setBounds(x + 224, y, 78, h); mutateReroll.setBounds(x + 308, y, 78, h); mutateBack.setBounds(x + 392, y, 86, h);
}
// One change is one UNDO step.
void PolyrhythmMIDIEditor::mutateDo(const std::function<void()>& change) { beginEdit(); change(); finishEdit(); watchMutation(); }
void PolyrhythmMIDIEditor::rerollMutation()
{
    mutateDo([this]
    {
        processor.setMutateSeed(1 + juce::Random::getSystemRandom().nextInt(PnordeLimits::mutateSeed.highest));
        if (!processor.isHostPlaying()) processor.restoreMutation();      // the new version is worked out as soon as it plays
    });
}
// What they say, and whether they can be used right now.
void PolyrhythmMIDIEditor::syncMutateControls()
{
    const int row = processor.getMutateRow();
    const bool there = row >= 0 && rowVisible(row);
    for (auto* c : std::initializer_list<juce::Component*> { &mutateWhich, &mutateLockButton, &mutateReroll, &mutateBack }) c->setVisible(there);
    if (!there) return;
    juce::StringArray chosen;
    for (int target = 0; target < PnordeMutate::targetCount; ++target)
        if (((processor.getMutateTargets() >> target) & 1) && processor.mutateKind(target) != PnordeMutate::none) chosen.add(mutateName(target));
    const auto names = chosen.joinIntoString(" + ");
    mutateWhich.setText("CHANGES: " + (chosen.isEmpty() ? juce::String("CHOOSE LANES") : names.length() <= 17 ? names : juce::String(chosen.size()) + " LANES"), juce::dontSendNotification);
    const bool locked = processor.isMutateLocked(), hints = processor.getTooltipsEnabled();
    mutateLockButton.setButtonText(locked ? "LOCKED" : "LOCK"); mutateLockButton.setToggleState(locked, juce::dontSendNotification);
    mutateReroll.setEnabled(!locked && !chosen.isEmpty()); mutateBack.setEnabled(processor.isMutated());
    mutateWhich.setTooltip(hints ? "Which lanes change: " + (chosen.isEmpty() ? juce::String("none yet") : names) + ". What you wrote in them is never overwritten." : juce::String());
    mutateLockButton.setTooltip(hints ? (locked ? "It stays as it sounds now. Click to let it change again." : "Like what you hear? LOCK keeps it exactly like this, in the saved song and in clips you drag out, too. What you wrote is still kept.") : "");
    mutateReroll.setTooltip(hints ? "Roll the dice again: the same lanes change in another way." : "");
    mutateBack.setTooltip(hints ? "Back to what you wrote, right now." : "");
}
void PolyrhythmMIDIEditor::colourMutateControls(juce::Colour ground)
{
    const auto& t = themes[themeIndex];
    mutateWhich.setColour(juce::ComboBox::backgroundColourId, ground); mutateWhich.setColour(juce::ComboBox::textColourId, t.ink);
    mutateWhich.setColour(juce::ComboBox::arrowColourId, t.ink); mutateWhich.setColour(juce::ComboBox::outlineColourId, t.ink.withAlpha(t.paper.getPerceivedBrightness() < 0.5f ? 0.60f : 0.33f));
    for (auto* b : { &mutateLockButton, &mutateReroll, &mutateBack })
    {
        b->setColour(juce::TextButton::buttonColourId, ground); b->setColour(juce::TextButton::textColourOffId, t.ink);
        b->setColour(juce::TextButton::buttonOnColourId, t.amber); b->setColour(juce::TextButton::textColourOnId, PnordeStyle::readableOn(t.amber, juce::Colours::black));
    }
    mutateWhich.lookAndFeelChanged();                      // its text takes the new colour
}

// ---- which lanes change -----------------------------------------------------------------------------
juce::String PolyrhythmMIDIEditor::mutateName(int target) const
{
    return target == PnordeMutate::chordTarget ? juce::String("CHORD") : target == PnordeMutate::strumTarget ? juce::String("STRUM") : target == 0 ? juce::String("SEQ") : laneDisplayName(target).toUpperCase();
}
// In the order in which they stand in the window.
std::vector<int> PolyrhythmMIDIEditor::mutateChoices() const
{
    std::vector<int> list;
    const auto offer = [&](int target) { if (processor.mutateKind(target) != PnordeMutate::none) list.push_back(target); };
    for (int i = 0; i < PolyrhythmMIDIProcessor::visualLaneCount; ++i)
    {
        const int row = processor.getVisualLaneAt(i);
        if (row == lanes + 1) { offer(PnordeMutate::chordTarget); offer(PnordeMutate::strumTarget); }
        else if (row >= 0 && row < lanes) offer(row);
    }
    return list;
}
// Which lanes may change?
void PolyrhythmMIDIEditor::showMutateLanes()
{
    juce::PopupMenu menu;
    const int now = processor.getMutateTargets();
    menu.addSectionHeader("THESE LANES CHANGE");
    for (int target : mutateChoices()) menu.addItem(1 + target, mutateName(target), true, ((now >> target) & 1) != 0);
    menu.addSeparator();
    menu.addItem(100, "All of them");
    menu.addItem(101, "Only SEQ + PITCH");
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    openMenu(menu, juce::PopupMenu::Options().withTargetComponent(&mutateWhich), [safe](int id)
    {
        if (safe == nullptr || id == 0) return;
        safe->chooseMutateLanes(id);
        if (id < 100) safe->showMutateLanes();             // the list stays open: tick as many as you like, then click beside it
    });
}
void PolyrhythmMIDIEditor::chooseMutateLanes(int id)
{
    int bits = processor.getMutateTargets();
    if (id == 100) { bits = 0; for (int target : mutateChoices()) bits |= 1 << target; }
    else if (id == 101) bits = PnordeMutate::usualTargets;
    else bits ^= 1 << (id - 1);
    mutateDo([this, bits] { processor.setMutateTargets(bits); });
}

// ---- one cell of the lane ---------------------------------------------------------------------------
struct PnordeMutateAmount { int amount; const char* words; };
static constexpr PnordeMutateAmount mutateAmounts[] {
    { PnordeMutate::restore, "BACK TO WHAT I WROTE" }, { PnordeMutate::nothing, "Nothing changes" },
    { 10, "A little changes   10 %" }, { 25, "Some of it changes   25 %" }, { 50, "Half of it changes   50 %" }, { 80, "A lot changes   80 %" }, { 100, "Everything changes   100 %" } };
// Right-click on a cell of the MUTATE lane.
void PolyrhythmMIDIEditor::showMutateCellMenu(int stored)
{
    const int row = processor.getMutateRow();
    if (row < 0) return;
    juce::PopupMenu menu;
    const int now = processor.getLaneValue(row, stored), shown = visibleStepOf(row, stored) - lane[static_cast<size_t>(row)].page * visibleSteps;
    menu.addSectionHeader("WHEN STEP " + juce::String(visibleStepOf(row, stored) + 1) + " BEGINS");
    for (int i = 0; i < static_cast<int>(std::size(mutateAmounts)); ++i)
    {
        menu.addItem(i + 1, mutateAmounts[i].words, true, now == mutateAmounts[i].amount);
        if (i == 1) menu.addSeparator();
    }
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    openMenu(menu, juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(localAreaToGlobal(cell(row, juce::jlimit(0, visibleSteps - 1, shown)).toNearestInt())),
        [safe, stored](int id) { if (safe != nullptr && id > 0) safe->chooseMutateCell(stored, id); });
}
void PolyrhythmMIDIEditor::chooseMutateCell(int stored, int id)
{
    const int row = processor.getMutateRow();
    if (row < 0 || id < 1 || id > static_cast<int>(std::size(mutateAmounts))) return;
    mutateDo([&] { setMutateCell(row, stored, mutateAmounts[id - 1].amount); });
    repaintEditedLane(row);
}
void PolyrhythmMIDIEditor::setMutateCell(int row, int stored, int value)
{
    auto& l = lane[static_cast<size_t>(row)];
    const auto at = static_cast<size_t>(stored);
    processor.setLaneValue(row, stored, value);
    l.values[at] = value; l.visualFill[at] = cellFill(row, value); l.interactionFlash[at] = 1.0f;
}
// Dragging goes from 0 to 100 %. A cell that brings everything back begins at 0; where the drag began it is what it was.
int PolyrhythmMIDIEditor::draggedMutate(int from, int by) noexcept
{ return by == 0 ? from : juce::jlimit(0, PnordeMutate::most, (from > PnordeMutate::most ? 0 : from) + by); }
// What this cell does, in words.
juce::String PolyrhythmMIDIEditor::mutateCellHint(int stored) const
{
    const int value = processor.getLaneValue(processor.getMutateRow(), stored);
    return (value > PnordeMutate::most ? juce::String("When this step begins, everything is back to what you wrote.")
        : value == 0 ? juce::String("When this step begins, nothing changes.")
        : "When this step begins, " + juce::String(value) + " % of the steps in the chosen lanes get a new idea.") + " Click to choose, drag for any amount.";
}
// The round arrow: back to what you wrote.
void PolyrhythmMIDIEditor::paintBackArrow(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour)
{
    const float r = juce::jmin(area.getWidth(), area.getHeight()) * 0.27f, thick = juce::jmax(1.4f, r * 0.26f), pi = juce::MathConstants<float>::pi;
    const auto c = area.getCentre();
    juce::Path arc; arc.addCentredArc(c.x, c.y, r, r, 0.0f, -0.22f * pi, 1.42f * pi, true);
    g.setColour(colour); g.strokePath(arc, juce::PathStrokeType(thick));
    const float a = -0.22f * pi, x = c.x + r * std::sin(a), y = c.y - r * std::cos(a), s = r * 0.62f;      // the head, where the arc begins
    juce::Path head; head.addTriangle(-s, 0.0f, s * 0.55f, -s, s * 0.55f, s);
    g.fillPath(head, juce::AffineTransform::rotation(a).translated(x, y));
}

// ---- the lane's menu --------------------------------------------------------------------------------
void PolyrhythmMIDIEditor::addMutateItems(juce::PopupMenu& menu) const
{
    const bool locked = processor.isMutateLocked(), changed = processor.isMutated();
    menu.addItem(760, "Which lanes it changes...");
    menu.addItem(761, "Lock what I hear now", true, locked);
    menu.addItem(762, "Reroll: change in another way", !locked);
    menu.addItem(763, "Restore what I wrote, right now", changed);
    menu.addItem(764, "Write what I hear into the lanes...", changed);
    menu.addSeparator();
}
bool PolyrhythmMIDIEditor::mutateItemChosen(int id)
{
    if (id < 760 || id > 764) return false;
    if (id == 760) showMutateLanes(); else if (id == 761) mutateLockButton.onClick(); else if (id == 762) rerollMutation(); else if (id == 763) mutateBack.onClick(); else askToKeepMutation();
    return true;
}
// The only thing here that writes into your lanes. So it asks, and offers LOCK, which keeps both.
void PolyrhythmMIDIEditor::askToKeepMutation()
{
    if (!processor.isMutated() || askBox.open()) return;
    const auto& t = themes[themeIndex];
    askBox.ask(*this, { t.paper, t.ink, t.coral }, "REPLACE WHAT YOU WROTE?",
        "Your lanes take over what you hear now. What was in them before is replaced; UNDO brings it back. LOCK keeps both: you hear this version, and what you wrote stays in the lanes.",
        { { "LOCK", t.amber, [this] { mutateDo([this] { processor.setMutateLocked(true); }); } }, { "REPLACE", t.coral, [this] { keepMutationNow(); } }, { "CANCEL", t.paper.contrasting(0.12f), {} } });
}
void PolyrhythmMIDIEditor::keepMutationNow()
{
    mutateDo([this] { if (processor.keepMutation()) processor.setMutateLocked(false); });
    syncFromProcessor(true); repaint();
}

// ---- the notes in the lanes it has changed ----------------------------------------------------------
// What a step plays now, as short as the lanes write it.
juce::String PolyrhythmMIDIEditor::heardText(int target, int stored)
{
    if (target == PnordeMutate::chordTarget) return juce::String::fromUTF8(chordLabelForStep(processor.heardCell(target, stored)).c_str());
    if (target == PnordeMutate::strumTarget) return PnordeStrum::pattern(PnordeStrum::patternOf(processor.getStrumStep(processor.heardCell(target, stored)))).shortName;
    if (target == 0) return processor.heardGate(stored) ? "ON" : "OFF";
    const int v = processor.heardValue(target, stored);
    switch (processor.mutateKind(target))
    {
        case PnordeMutate::pitches: return juce::String(processor.getDisplayedPitchOffsetSemitones(v), 1);
        case PnordeMutate::octaves: return juce::String(v);
        case PnordeMutate::places: return v == 64 ? juce::String("C") : v < 64 ? "L" + juce::String(64 - v) : "R" + juce::String(v - 64);
        case PnordeMutate::switches: return v >= 50 ? "ON" : "OFF";
        case PnordeMutate::numbers: return v > 0 ? juce::String(v) : juce::String("D");
        case PnordeMutate::rolls: return v >= 2 ? juce::String::fromUTF8("\xc3\x97") + juce::String(v) : juce::String("-");
        case PnordeMutate::none: case PnordeMutate::gates: case PnordeMutate::amounts: case PnordeMutate::others: break;
    }
    return juce::String(v) + "%";
}
// The end of a tooltip: " MUTATE plays 64% here now." Nothing for a step that is as you wrote it.
juce::String PolyrhythmMIDIEditor::mutateWords(int target, int stored)
{
    return processor.getMutation(target, stored) == PnordeMutate::asWritten || processor.isLaneMuted(processor.getMutateRow()) ? juce::String() : " MUTATE plays " + heardText(target, stored) + " here now.";
}
// Does this step carry a strip with what it plays now?
bool PolyrhythmMIDIEditor::stripShown(int target, int stored) const
{
    const int from = processor.getMutateRow();
    if (from < 0 || target == 0 || processor.getMutation(target, stored) == PnordeMutate::asWritten || processor.mutateKind(target) == PnordeMutate::none) return false;
    return !processor.isLaneMuted(from) && !processor.isLaneMuted(target >= PnordeMutate::chordTarget ? lanes + 1 : target);
}
float PolyrhythmMIDIEditor::stripHeight(juce::Rectangle<float> box) noexcept { return juce::jlimit(8.5f, 16.0f, box.getHeight() * 0.36f); }
// The part of a step in which what you wrote is written: all of it, or what the strip leaves free.
juce::Rectangle<float> PolyrhythmMIDIEditor::roomForWords(int target, int stored, juce::Rectangle<float> box) const
{ return stripShown(target, stored) ? box.withTrimmedBottom(stripHeight(box) + 1.0f) : box; }
// A frame around every cell that has another value than the one you wrote.
void PolyrhythmMIDIEditor::paintMutations(juce::Graphics& g)
{
    const int from = processor.getMutateRow();
    if (from < 0 || !processor.isMutated() || processor.isLaneMuted(from)) return;
    const float h = static_cast<float>(getHeight());
    juce::Graphics::ScopedSaveState guard(g);
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), getWidth(), juce::roundToInt(h * 0.808f));
    const auto hue = cellColour(from), ground = themes[themeIndex].paper.interpolatedWith(juce::Colours::black, cellsDimmed());
    const auto onHue = PnordeStyle::readableOn(hue, juce::Colours::black, 4.5f), onGround = PnordeStyle::readableOn(ground, hue, 3.6f);
    // Every step that plays something else than you wrote has the same frame, in all lanes: a bright line with a soft light
    // around it (GLOW), and a dark line inside it, so it also stands out in a lane that has nearly the same colour.
    // The light ends before the next cell begins: with many columns they stand close together, and a step that has not changed
    // must look exactly as it always does.
    const float between = stepStride() - cell(from, 0).getWidth(), light = glowOn() ? juce::jlimit(0.0f, 1.0f, (between - 1.0f) / 5.3f) : 0.0f;
    const auto frame = [&](juce::Rectangle<float> b)
    {
        constexpr float radius = PnordeStyle::cellRadius;
        if (light > 0.0f) for (const float reach : { 4.0f, 2.4f }) { const float out = reach * light; g.setColour(hue.withAlpha(reach > 3.0f ? 0.16f : 0.34f)); g.drawRoundedRectangle(b.expanded(out), radius + out, 2.6f * light); }
        g.setColour(ground); g.drawRoundedRectangle(b.reduced(1.3f), radius, 1.4f);
        g.setColour(onGround); g.drawRoundedRectangle(b.expanded(0.5f), radius, 2.0f);
    };
    // SEQ: the whole step. Filled = it plays now, only the frame = it is silent now.
    const auto gate = [&](juce::Rectangle<float> b, bool on)
    {
        const auto inner = b.reduced(1.0f);
        g.setColour(on ? hue.withAlpha(0.84f) : ground.withAlpha(0.88f)); g.fillRoundedRectangle(inner, PnordeStyle::cellRadius);
        frame(b);
        const auto word = inner.withSizeKeepingCentre(inner.getWidth() - 4.0f, h * 0.0175f);
        g.setColour(on ? hue : ground); g.fillRect(word);
        pnordeCellNumber(g, on ? "ON" : "OFF", word.toNearestInt(), on ? onHue : onGround, h * 0.0135f, true);
    };
    // The others: a strip at the foot of the step with what it plays now. What you wrote stands above it.
    const auto strip = [&](juce::Rectangle<float> b, const juce::String& text, bool chord)
    {
        const auto r = b.reduced(1.0f).removeFromBottom(stripHeight(b));
        frame(b);
        g.setColour(ground); g.fillRect(r.withY(r.getY() - 1.0f)); g.setColour(hue); g.fillRect(r);
        if (!chord) { pnordeCellNumber(g, text, r.toNearestInt(), onHue, r.getHeight() * 0.84f, true); return; }
        g.setColour(onHue); g.setFont(pnordeChordSymbolFont(r.getHeight() * 0.88f)); PnordeText::fitted(g, text, r.reduced(1.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.55f);
    };
    for (int row = 0; row < lanes; ++row)
    {
        if (!rowVisible(row) || rowOutsideClip(g, row) || processor.isLaneMuted(row) || processor.mutateKind(row) == PnordeMutate::none) continue;
        const auto& l = lane[static_cast<size_t>(row)];
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int display = l.page * visibleSteps + i;
            if (display >= l.length) break;
            const int stored = storedStepAt(row, display);
            if (processor.getMutation(row, stored) == PnordeMutate::asWritten) continue;
            const auto b = cell(row, i);
            if (!pnordeTouches(g, b.expanded(mutateGlow))) continue;
            if (row == 0) gate(b, processor.heardGate(stored)); else strip(b, heardText(row, stored), false);
        }
    }
    if (!processor.getChordLaneShown() || processor.isLaneMuted(lanes + 1)) return;
    for (int target : { PnordeMutate::chordTarget, PnordeMutate::strumTarget })
    {
        const bool strum = target == PnordeMutate::strumTarget;
        if (processor.mutateKind(target) == PnordeMutate::none) continue;
        const int length = strum ? processor.getStrumLength() : processor.getChordLaneLength();
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int step = chordPage * visibleSteps + i;
            if (step >= length) break;
            if (processor.getMutation(target, step) == PnordeMutate::asWritten) continue;
            const auto b = strum ? strumCell(i) : chordCell(i);
            if (pnordeTouches(g, b.expanded(mutateGlow))) strip(b, heardText(target, step), !strum);
        }
    }
}
// Asked by the timer: another version plays, or somebody else turned something (your DAW, UNDO, another program)?
void PolyrhythmMIDIEditor::watchMutation()
{
    const int row = processor.getMutateRow();
    const std::array<int, 6> is { row, processor.getMutateTargets(), processor.isMutateLocked() ? 1 : 0, processor.isMutated() ? 1 : 0, static_cast<int>(processor.getMutateVersion()), processor.getChordLaneShown() ? 1 : 0 };
    if (is == mutateSeen) return;
    const int touched = is[1] | mutateSeen[1];
    const bool draw = row != mutateSeen[0] || is[3] != mutateSeen[3] || (is[3] != 0 && is != mutateSeen);
    mutateSeen = is;
    syncMutateControls();
    if (!draw) return;
    const float h = static_cast<float>(getHeight()), x = gridStartX() - mutateGlow - 2.0f, wide = stepStride() * static_cast<float>(visibleSteps) + 2.0f * mutateGlow + 6.0f;
    const juce::Rectangle<float> work(0.0f, h * 0.110f, static_cast<float>(getWidth()), h * 0.808f);
    // The frames are in the layer on top. The numbers move, too (roomForWords): they are in the layer of the cells, in dark mode in the one of the lights.
    const int words = PnordeLayers::one(PnordeLayers::top) | PnordeLayers::one(cellsDimmed() > 0.005f ? PnordeLayers::light : PnordeLayers::front);
    const auto again = [&](float top, float tall)
    { if (const auto area = juce::Rectangle<float>(x, top, wide, tall).getIntersection(work); !area.isEmpty()) repaintLayers(area.getSmallestIntegerContainer(), words); };
    for (int target = 0; target < lanes; ++target) if (((touched >> target) & 1) && rowVisible(target)) again(cell(target, 0).getY() - mutateGlow, cell(target, 0).getHeight() + 2.0f * mutateGlow);
    if (processor.getChordLaneShown() && ((touched >> PnordeMutate::chordTarget) & 3) != 0) again(chordCell(0).getY() - mutateGlow, h * 0.052f + 2.0f * mutateGlow);
    if (strumStripVisible() && ((touched >> PnordeMutate::chordTarget) & 3) != 0) again(strumTop() - mutateGlow, strumExtra() + 2.0f * mutateGlow);
}
