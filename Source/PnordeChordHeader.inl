// ============================================================================
// PnordeChordHeader.inl - the names in the CHORD lane, MATCH KEY and RESTORE   (v0.25.1)
// ============================================================================
// WHAT IT DOES
//   - The name of a chord, always made from what you hear: with its transposing, KEY and SCALE (when it goes along), and,
//     in the cells of the lane, also the key you press with KEYS: MOVE THE SEQUENCE.
//   - MATCH KEY: the switch in the header of the lane. All chords go along with KEY and SCALE.
//   - RESTORE: there while a key you have let go goes on counting (KEEPS PLAYING). Back to what is written.
// WHO USES IT
//   PluginEditor.cpp includes it. The maths: PnordeChordFollow.h (KEY and SCALE), PnordeKeysMove.h (your keys).
// HOW IT WORKS
//   nameOfChord() is asked for every cell that is drawn, so the answers are kept until something they depend on changes.
//   A chord that was built says itself what it is (its recipe). When all its notes move by the same distance, the name only
//   gets another root. Otherwise its notes are moved one by one, and PNORDE looks which chord that is.
// BE CAREFUL
//   plainChordLabel() does not know the moved key: the bass line and the arrows need the chord as it is written.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

// ---- the key you press ----------------------------------------------------------------------------
// How far it moves the chords now. Nothing pressed (or LET GO: STOPS, and it is up again), or THE CHORDS: STAY = not at all.
PnordeKeysMove::Map PolyrhythmMIDIEditor::shownMove() const
{
    const auto how = processor.getKeysMove();
    const int key = processor.getMovingKey();
    if (!how.on || key < 0 || processor.isWaitingForKey() || how.chords == PnordeKeysMove::stayAsWritten) return {};
    // the same rule as in playPiece() (PluginProcessor.cpp)
    const bool keymap = processor.getOutputMode() == PnordeTuningOutput::keymap;
    const bool stay = how.notes == PnordeKeysMove::inMyScale && !processor.isMicrotonalScaleSelected() && !keymap;
    return PnordeKeysMove::Map::of(key, processor.getKey(), stay ? processor.getBassTonality().scale : 0xfff, stay, 12);
}
// The key everything is in now: SAME SHAPE takes the whole key along, STAY IN MY SCALE does not.
int PolyrhythmMIDIEditor::shownKey() const { return PnordeSpelling::pc(processor.getKey() + shownMove().by); }

// ---- names ------------------------------------------------------------------------------------------
std::string PolyrhythmMIDIEditor::nameOfChord(int step, const PnordeKeysMove::Map& move) const
{
    bool micro = false;
    const auto heard = [&](int note)
    {
        const double exact = processor.chordExact(step, note);
        if (exact < 0.0) return -1;
        const int nearest = static_cast<int>(std::lround(exact));
        micro = micro || std::abs(exact - nearest) > 0.001;
        return move(nearest);
    };
    // 1. A chord that was built, as long as its notes still belong to it. (Without this a rootless Dm7b5 is called Fm.)
    PnordeChordBuilderState::Recipe recipe;
    if (PnordeChordBuilderState::decode(processor.getChordBuilderRecipe(step), recipe))
    {
        const int count = juce::jlimit(0, 12, processor.getChordNoteCount(step));
        const auto full = PnordeChordExtensions::generate(recipe.quality, recipe.root, 0, recipe.extensions);
        int allowed = recipe.bass >= 0 ? 1 << recipe.bass : 0, present = 0;
        for (int i = 0; full.valid && i < full.count; ++i) allowed |= 1 << (full.notes[static_cast<size_t>(i)] % 12);
        for (int i = 0; i < count; ++i) present |= 1 << PnordeSpelling::pc(processor.getChordNote(step, i));
        if (full.valid && count >= 2 && (present & ~allowed) == 0)
        {
            std::array<int, 12> notes {};
            int n = 0;
            bool together = true;                            // do all of them move by the same distance?
            for (int i = 0; i < juce::jmin(12, full.count); ++i)
            {
                const int written = full.notes[static_cast<size_t>(i)], now = heard(written);
                together = together && now >= 0 && PnordeSpelling::pc(now - written) == PnordeSpelling::pc(heard(full.notes[0]) - full.notes[0]);
                if (now >= 0) notes[static_cast<size_t>(n++)] = now;
            }
            const int bass = recipe.bass >= 0 && recipe.bass != recipe.root ? heard(48 + recipe.bass) : -1;
            if (together && !micro && n > 0)
            {
                std::string text = PnordeChordExtensions::generate(recipe.quality, PnordeSpelling::pc(notes[0]), 0, recipe.extensions).symbol;
                if (bass >= 0) text += std::string("/") + PnordeChordBuilder::rootName(PnordeSpelling::pc(bass));
                return text;
            }
            if (!micro && n > 1)
                if (const auto named = PnordeChordNaming::detect(notes.data(), n); named.recognised)
                    return named.compact + (bass >= 0 && PnordeSpelling::pc(bass) != PnordeSpelling::pc(notes[0]) && named.compact.find('/') == std::string::npos
                                            ? std::string("/") + PnordeChordBuilder::rootName(PnordeSpelling::pc(bass)) : std::string());
        }
    }
    // 2. From the notes.
    auto sounding = pnordeChordSoundingNotes(processor, step);
    for (int i = 0; i < sounding.count; ++i) sounding.notes[static_cast<size_t>(i)] = move(sounding.notes[static_cast<size_t>(i)]);
    return PnordeChordNaming::detect(sounding.notes.data(), sounding.count, sounding.micro).compact;
}
// One number for everything a name depends on.
std::uint64_t PolyrhythmMIDIEditor::chordNamePrint(int step, const PnordeKeysMove::Map& move) const
{
    std::uint64_t print = 1469598103934665603ull;
    const auto add = [&print](int v) { print = (print ^ static_cast<std::uint32_t>(v)) * 1099511628211ull; };
    const int count = juce::jlimit(0, 12, processor.getChordNoteCount(step));
    add(count); add(processor.getChordBuilderRecipe(step)); add(processor.getKey()); add(processor.getScale()); add(processor.getChordFollowScale(step) ? 1 : 0);
    add(processor.getChordSemitones(step)); add(processor.getChordOctaves(step));
    add(processor.getChordFollowOctave(step) ? 1 + processor.getLaneValue(4, juce::jlimit(0, 127, processor.getLaneCurrentStep(4))) : 0);
    add(move.by); add(move.steps); add(move.key); add(move.scale);
    for (int i = 0; i < count; ++i) { const int note = processor.getChordNote(step, i); add(note); add(juce::roundToInt(100.0 * processor.chordExact(step, note))); }
    for (int up = 0; up < 12; ++up) add(juce::roundToInt(100.0 * processor.chordExact(step, 48 + up)));      // notes that are only in the recipe
    return print | 1;
}
// As it is written (and as KEY and SCALE make it). It is kept until the chord changes.
const std::string& PolyrhythmMIDIEditor::plainChordLabel(int step)
{
    const auto at = static_cast<size_t>(juce::jlimit(0, 127, step));
    if (const auto print = chordNamePrint(static_cast<int>(at), {}); plainPrint[at] != print) { plainPrint[at] = print; plainText[at] = nameOfChord(static_cast<int>(at), {}); }
    return plainText[at];
}
// In the cells: with the key you press.
const std::string& PolyrhythmMIDIEditor::shownChordLabel(int step)
{
    const auto move = shownMove();
    if (move.by == 0 && move.steps == 0) return chordLabelForStep(step);
    const auto at = static_cast<size_t>(juce::jlimit(0, 127, step));
    auto names = laneNames();                                // first: it finds out whether the key is minor
    const auto print = (chordNamePrint(static_cast<int>(at), move) ^ laneNamesPrint) * 2 + (PnordeNumerals::on() ? 1 : 0);
    if (movedPrint[at] != print)
    {
        movedPrint[at] = print;
        if (move.by != 0) names = { shownKey(), laneScaleSteps };
        movedText[at] = PnordeSpelling::respell(nameOfChord(static_cast<int>(at), move), names);
        if (PnordeNumerals::on()) movedText[at] = PnordeNumerals::of(movedText[at], shownKey());
    }
    return movedText[at];
}
// The key the numerals count from, as short as musicians write it: "C" or "Am".
juce::String PolyrhythmMIDIEditor::laneKeyWords()
{
    const auto& here = laneNames();
    const int key = shownKey();
    const auto name = key == processor.getKey() ? here.of(key) : PnordeSpelling::Names { key, laneScaleSteps }.of(key);
    return juce::String::fromUTF8(name.c_str()) + (laneIsMinor ? "m" : "");
}

// ---- the header: length, MATCH KEY, RESTORE ----------------------------------------------------------
// A key you have let go goes on counting. (While it is down it is no use to forget it.)
bool PolyrhythmMIDIEditor::restoreShown() const
{
    const auto move = shownMove();
    return processor.getChordLaneShown() && processor.getKeysMove().letGo == PnordeKeysMove::keepsPlaying && (move.by != 0 || move.steps != 0);
}
juce::Rectangle<float> PolyrhythmMIDIEditor::chordMatchBox() const noexcept
{
    // Small, at the right end of the row, and lower than the length: they are not what you look for first. The M begins at 187.
    const auto length = chordLengthBox();
    return length.withSizeKeepingCentre(34.0f, juce::jmax(13.0f, length.getHeight() * 0.64f)).withX(workLeft() + 150.0f);
}
juce::Rectangle<float> PolyrhythmMIDIEditor::chordRestoreBox() const noexcept
{ return chordMatchBox().withX(workLeft() + 106.0f).withWidth(41.0f); }

// The switches at the head of the CHORD lane.
void PolyrhythmMIDIEditor::paintChordSwitches(juce::Graphics& g, juce::Colour accent)
{
    const auto& theme = themes[themeIndex];
    const float darkness = PnordeLaneVisual::darkness(processor);
    const auto button = [&](juce::Rectangle<float> box, const juce::String& words, bool on, juce::Colour colour)
    {
        const bool over = box.contains(mousePoint);
        const auto face = on ? colour.withAlpha(0.95f) : theme.paper.interpolatedWith(colour, over ? 0.34f : 0.12f);
        const auto shape = PnordeStyle::chamfer(box.reduced(0.75f), 3.0f);
        g.setColour(face); g.fillPath(shape);
        g.setColour(on ? colour.brighter(0.4f) : colour.withAlpha(over ? 0.95f : 0.60f)); g.strokePath(shape, juce::PathStrokeType(1.1f));
        g.setColour(on ? PnordeStyle::readableOn(face, juce::Colours::white) : PnordeLaneVisual::title(colour, theme.paper, darkness).withAlpha(over ? 1.0f : 0.88f));
        g.setFont(font(juce::jlimit(8.0f, 9.0f, getHeight() * 0.0100f), on));
        PnordeText::fitted(g, words, box.reduced(1.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.75f);
    };
    const bool restore = restoreShown();
    button(chordMatchBox(), "MATCH", processor.getChordMatch(), accent);
    if (restore) button(chordRestoreBox(), "RESTORE", true, theme.coral);
}
juce::String PolyrhythmMIDIEditor::chordSwitchHelp(juce::Point<float> p) const
{
    if (restoreShown() && chordRestoreBox().contains(p)) return "PNORDE keeps playing in the key you pressed (KEYS: KEEPS PLAYING). Click to go back to the key it was written in.";
    if (!chordMatchBox().contains(p)) return {};
    return processor.getChordMatch()
        ? "MATCH KEY is on: all chords follow the global KEY and SCALE. What you wrote is kept. Click to let every chord use its own setting again."
        : "MATCH KEY: all chords follow the global KEY and SCALE. What you wrote is kept, and switching this off brings it back. To leave one chord as it is, open it and untick \"Follow global KEY + SCALE\".";
}
bool PolyrhythmMIDIEditor::clickChordSwitch(juce::Point<float> p)
{
    if (restoreShown() && chordRestoreBox().contains(p)) { processor.forgetMovingKey(); repaint(); return true; }
    if (!chordMatchBox().contains(p)) return false;
    switchChordMatch();
    return true;
}
void PolyrhythmMIDIEditor::switchChordMatch()
{
    beginEdit();
    processor.setChordMatch(!processor.getChordMatch());
    finishEdit();
    repaint();
}
// The timer: your keys have changed what the cells say.
void PolyrhythmMIDIEditor::watchShownMove()
{
    const auto move = shownMove();
    const int now = ((move.by + 200) * 1024 + move.steps + 500) * 2 + (processor.getChordMatch() ? 1 : 0);
    if (std::exchange(shownMoveSeen, now) == now || !processor.getChordLaneShown()) return;
    const float h = static_cast<float>(getHeight());
    repaint(juce::Rectangle<float>(0.0f, chordLaneTop() - h * 0.012f, static_cast<float>(getWidth()), h * 0.104f).getSmallestIntegerContainer());
}
