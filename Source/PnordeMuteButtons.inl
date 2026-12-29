// ============================================================================
// PnordeMuteButtons.inl - v0.25.0 the "M" of every lane: silence it, bring it back
// ============================================================================
// Included once at the end of PluginEditor.cpp. Functions of PolyrhythmMIDIEditor.
//
// WHAT IT DOES
//   A small box with an M stands under the menu arrow of every lane. One click silences the lane, another click brings it
//   back. Nothing in the lane is changed. The cells of a muted lane lie under a veil, so you see at once which lanes are
//   silent; its light still runs, so you can bring it back in time.
//
// WHO USES IT
//   The page itself: paintNames() draws veils and boxes, mouseDown() and getTooltip() ask muteAt(). The three lane menus
//   have the same switch in words, and "Un-mute every lane".
//
// HOW IT WORKS
//   The switch belongs to the processor (isLaneMuted, setLaneMuted): one parameter of the DAW for every lane, so it can be
//   automated, learned by a MIDI controller, and is saved with the song. What a muted lane sounds like is written there.
//   Rows count as in the whole window: 0..20 are the normal lanes, then PROGRAM, then CHORD.
//
// HOW TO CHANGE IT
//   Where the box stands: muteButton(). What the tooltip says: muteHint(). How strong the veil is: paintMuteVeils().
//
// BE CAREFUL
//   STRUM and BASS have no M: they belong to CHORD. A generator that writes into a lane must also un-mute it (look for
//   setLaneMuted in PluginEditor.cpp), or its result cannot be heard.
// ============================================================================

// Where the box is. In the CHORD lane it has to share the place with the VOLUME slider while chords and melody play together.
juce::Rectangle<float> PolyrhythmMIDIEditor::muteButton(int row) const noexcept
{
    const float h = static_cast<float>(getHeight()), top = visualLaneTop(row);
    const bool narrow = row == lanes + 1 && processor.getChordPlayMode() == 1;
    const float from = top + h * (narrow ? 0.0470f : 0.049f), to = top + h * (narrow ? 0.0688f : 0.083f), side = juce::jmin(19.0f, to - from);
    return { workLeft() + 187.0f + (19.0f - side) * 0.5f, (from + to - side) * 0.5f, side, side };
}
// Which box is under the mouse, -1 = none.
int PolyrhythmMIDIEditor::muteAt(juce::Point<float> p) const
{
    if (p.y < getHeight() * 0.110f || p.y >= getHeight() * 0.918f) return -1;
    for (int row = 0; row <= lanes + 1; ++row) if (rowVisible(row) && muteButton(row).contains(p)) return row;
    return -1;
}
// One click. It can be taken back with UNDO.
void PolyrhythmMIDIEditor::switchMute(int row)
{
    beginEdit(); processor.setLaneMuted(row, !processor.isLaneMuted(row)); finishEdit();
    repaint();
}
void PolyrhythmMIDIEditor::unmuteAll()
{
    beginEdit(); for (int row = 0; row < PolyrhythmMIDIProcessor::muteRows; ++row) processor.setLaneMuted(row, false); finishEdit();
    repaint();
}
// The same in the lane menus: numbers 50 and 51 are free in all three.
void PolyrhythmMIDIEditor::addMuteItems(juce::PopupMenu& menu, int row) const
{
    menu.addItem(50, "Mute this lane", true, processor.isLaneMuted(row));
    if (processor.anyLaneMuted()) menu.addItem(51, "Un-mute every lane");
}
bool PolyrhythmMIDIEditor::muteItemChosen(int id, int row)
{
    if (id != 50 && id != 51) return false;
    if (id == 50) switchMute(row); else unmuteAll();
    return true;
}
// What happens when this lane is silent, in plain words.
juce::String PolyrhythmMIDIEditor::muteHint(int row) const
{
    if (processor.isLaneMuted(row)) return "This lane is muted. Click to bring it back, exactly as it was.";
    juce::String what;
    if (row == lanes) what = "PNORDE stays on this Quick Program";
    else if (row == lanes + 1) what = processor.getChordPlayMode() == 1 ? "no chords, only the melody plays" : "no chords, the PITCH lane plays";
    else if (row == 0) what = processor.getChordLaneShown() && processor.getChordPlayMode() == 1 ? "no melody, only the chords play" : "no notes at all";
    else if (row == 1) what = processor.getChordLaneShown() ? "no melody, only the chords play" : "the rhythm goes on with one note, your KEY";
    else if (row == 2) what = "every note is equally loud";
    else if (row == 3) what = "every note is half a step long";
    else if (row == 4) what = "no octave jumps";
    else if (row == 5) what = "no slides";
    else if (row == 6) what = "no pressure";
    else switch (static_cast<PnordeLane::Type>(processor.getOptionalLaneType(row)))
    {
        case PnordeLane::Type::noteRepeat: what = "no rolls"; break;
        case PnordeLane::Type::midiChannel: what = "every note uses the normal MIDI channel"; break;
        case PnordeLane::Type::ccMacro: what = "its knob stays where it is, and is yours to turn"; break;
        case PnordeLane::Type::mutate: what = "nothing changes, every lane plays what you wrote"; break;
        default: what = "it lets go of its control, which goes back to rest"; break;
    }
    return "MUTE: " + what + ". Everything in the lane is kept.";
}

// The veil over the cells of a muted lane. It has the colour of the page, also when DARKNESS has dimmed it.
void PolyrhythmMIDIEditor::paintMuteVeils(juce::Graphics& g)
{
    if (!processor.anyLaneMuted()) return;
    const float h = static_cast<float>(getHeight());
    juce::Graphics::ScopedSaveState guard(g);
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), getWidth(), juce::roundToInt(h * 0.808f));
    const auto veil = themes[themeIndex].paper.interpolatedWith(juce::Colours::black, cellsDimmed());
    for (int row = 0; row <= lanes + 1; ++row)
    {
        if (!rowVisible(row) || !processor.isLaneMuted(row)) continue;
        const float top = visualLaneTop(row);
        const juce::Rectangle<float> cells(gridStartX() - 4.0f, top + h * 0.0135f, stepStride() * static_cast<float>(visibleSteps) + 11.0f, h * 0.0745f + 2.0f);      // with the end marker
        if (!pnordeTouches(g, cells)) continue;
        g.setColour(veil.withAlpha(0.66f)); g.fillRect(cells);
    }
}
// The boxes. Muted: filled with the warning colour of the theme.
void PolyrhythmMIDIEditor::paintMuteButtons(juce::Graphics& g)
{
    const float h = static_cast<float>(getHeight());
    const auto& theme = themes[themeIndex];
    const auto colours = pnordeNormalLaneColours(theme);
    chordPalette.use(PnordeLaneVisual::accent(theme, true));
    juce::Graphics::ScopedSaveState guard(g);
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), getWidth(), juce::roundToInt(h * 0.808f));
    for (int row = 0; row <= lanes + 1; ++row)
    {
        if (!rowVisible(row)) continue;
        const auto box = muteButton(row);
        if (!pnordeTouches(g, box.expanded(4.0f))) continue;
        const bool muted = processor.isLaneMuted(row), over = box.contains(mousePoint);
        const auto accent = row == lanes + 1 && PnordeChordColour::on() ? chordPalette.at(1.0f) : row >= lanes ? PnordeLaneVisual::accent(theme, row == lanes + 1) : colours[static_cast<size_t>(row)];
        const auto face = muted ? theme.coral.brighter(over ? 0.25f : 0.0f) : theme.paper.interpolatedWith(accent, over ? 0.90f : 0.20f);
        if (muted) { g.setColour(theme.coral.withAlpha(0.30f)); g.fillRect(box.expanded(2.5f)); }
        g.setColour(face); g.fillRect(box);
        g.setColour(muted ? theme.coral.brighter(0.5f) : accent.withAlpha(over ? 1.0f : 0.70f)); g.drawRect(box, 1.0f);
        g.setColour(muted || over ? PnordeStyle::readableOn(face, juce::Colours::white) : theme.ink.withAlpha(0.85f));
        g.setFont(font(juce::jmin(12.0f, box.getHeight() * 0.68f), true));
        PnordeText::draw(g, "M", box.toNearestInt(), juce::Justification::centred, false);
    }
}
// Something else switched one: your DAW, a MIDI controller, a Quick Program. Then the page is drawn again.
void PolyrhythmMIDIEditor::watchMutes()
{
    std::uint32_t now = 0;
    for (int row = 0; row < PolyrhythmMIDIProcessor::muteRows; ++row) if (processor.isLaneMuted(row)) now |= 1u << row;
    if (now != std::exchange(mutesSeen, now)) repaint();
}
