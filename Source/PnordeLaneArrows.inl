// ============================================================================
// PnordeLaneArrows.inl - v0.14.0 the arrows on the chords of the CHORD lane
// ============================================================================
// Included once at the end of PluginEditor.cpp. Functions of PolyrhythmMIDIEditor.
//
// WHAT IT DOES
//   Rest the mouse on a chord of the CHORD lane: the strip with the arrows opens above it
//   (PnordeChordStrip.inl). A click moves this one chord (PnordeChordArrows.h), lets you hear it,
//   and is one step for UNDO. The chords around it are never changed.
//
// HOW IT WORKS
//   laneChordAt()   what a cell plays and which chord that is (how it was built, else its notes)
//   lanePlayer()    who plays it: the strum below it, else the kind of voicing, else the
//                   player of COMPOSITION
//   moveLaneChord() reads, moves, writes
//
// BE CAREFUL
//   Writing puts transpose and octave of the cell back to 0: they are part of the new notes.
//   FOLLOW KEY + SCALE stays on, unless it would pull the new notes somewhere else.
// ============================================================================

// Offers the strip for the chord under the mouse. Called whenever the mouse moves.
void PolyrhythmMIDIEditor::offerChordArrows(juce::Point<float> point)
{
    const float top = getHeight() * 0.110f, bottom = getHeight() * 0.918f;
    if (popupOverlay == nullptr && processor.getChordLaneShown() && copySourceRow < 0 && point.y >= top && point.y < bottom)
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int step = chordPage * visibleSteps + i;
            if (step >= processor.getChordLaneLength() || step >= PolyrhythmMIDIProcessor::maxSteps) break;
            if (!chordCell(i).contains(point)) continue;
            if (processor.getChordNoteCount(step) < 2) break;
            if (chordStrip == nullptr || chordStripTheme != themeIndex) makeChordStrip();
            chordStrip->setSameShape(presetPreferences != nullptr && presetPreferences->getBoolValue("arrowsSameShape", false));
            chordStrip->offer(step, chordCell(i).getSmallestIntegerContainer(), juce::String::fromUTF8(chordLabelForStep(step).c_str()),
                              getLocalBounds().withTop(juce::roundToInt(top)).withBottom(juce::roundToInt(bottom)).reduced(4, 0), chordOtherLabel(step));
            return;
        }
    if (chordStrip != nullptr) chordStrip->leave();
}
// Makes the strip (again): the colours of the theme are copied into it.
void PolyrhythmMIDIEditor::makeChordStrip()
{
    chordStrip = std::make_unique<PnordeChordStrip>(themes[themeIndex]);
    chordStripTheme = themeIndex;
    chordStrip->onShape = [this](bool same) { saveUserPreference("arrowsSameShape", same); };
    chordStrip->onMove = [this](int step, int kind, int by) { moveLaneChord(step, kind, by); };
    addChildComponent(*chordStrip);
}
// What the cell plays (without OCTAVE lane and dial), and the chord it is. false = an empty cell;
// known = false: PNORDE has no name for these notes.
bool PolyrhythmMIDIEditor::laneChordAt(int step, PnordeVoiceLeading::Voicing& v, PnordeTheory::Chord& chord, bool& known) const
{
    v = {}; known = false;
    for (int i = 0; i < juce::jlimit(0, 12, processor.getChordNoteCount(step)); ++i)
    {
        const int note = juce::roundToInt(processor.chordExact(step, processor.getChordNote(step, i)));
        if (note >= 0) v.notes[static_cast<size_t>(v.count++)] = note;
    }
    std::sort(v.notes.begin(), v.notes.begin() + v.count);
    v.count = static_cast<int>(std::unique(v.notes.begin(), v.notes.begin() + v.count) - v.notes.begin());
    if (v.count == 0) return false;
    // A chord that was built says what it is, as long as its notes still belong to it.
    int set = 0;
    for (int i = 0; i < v.count; ++i) set |= 1 << PnordeTheory::pc(v.notes[static_cast<size_t>(i)]);
    PnordeChordBuilderState::Recipe r;
    if (PnordeChordBuilderState::decode(processor.getChordBuilderRecipe(step), r))
    {
        const int moved = juce::roundToInt(processor.chordExact(step, 48 + r.root)) - (48 + r.root);      // v0.25.1: how far its root is from where it was written
        chord = PnordeTheory::moved({ r.root, r.quality, r.extensions, false, r.bass == r.root ? -1 : r.bass }, moved);
        if (set == ((1 << chord.root) | (1 << PnordeTheory::pc(chord.root + 7)))) chord = { chord.root, 0, 0, true, chord.bass };
        known = v.count > 1 && (set & ~PnordeTheory::notesOf(chord)) == 0;
    }
    if (!known) known = PnordeChordArrows::readChord(v.notes.data(), v.count, chord);
    return true;
}
// Who plays the chord of this cell.
PnordeVoiceLeading::Player PolyrhythmMIDIEditor::lanePlayer(int step) const
{
    PnordeVoiceLeading::Player who;
    int composed = 0;                                        // the PLAYER of COMPOSITION, 0 = it was never used
    for (const auto& line : juce::StringArray::fromLines(processor.getCompositionMemory()))
    {
        if (line.startsWith("genre=")) who.genre = juce::jlimit(0, PnordeBand::genreCount - 1, line.fromFirstOccurrenceOf("=", false, false).getIntValue() - 1);
        if (line.startsWith("performer=")) composed = 1 + juce::jlimit(0, PnordeBand::performerCount - 1, line.fromFirstOccurrenceOf("=", false, false).getIntValue() - 1);
    }
    PnordeChordBuilderState::Recipe r;
    const bool built = PnordeChordBuilderState::decode(processor.getChordBuilderRecipe(step), r);
    const int family = processor.getStrumLinked() && processor.getStrumShown() ? PnordeStrum::pattern(PnordeStrum::patternOf(processor.getStrumStep(step))).family : int(PnordeStrum::block);
    switch (family)
    {
        case PnordeStrum::guitar: who.performer = PnordeBand::guitar; break;
        case PnordeStrum::ukulele: who.performer = PnordeBand::ukulele; break;
        case PnordeStrum::banjo: who.performer = PnordeBand::banjo; break;
        case PnordeStrum::mandolin: who.performer = PnordeBand::mandolin; break;
        case PnordeStrum::oud: who.performer = PnordeBand::oud; break;
        case PnordeStrum::bowed: case PnordeStrum::harp: who.performer = PnordeBand::strings; break;
        case PnordeStrum::piano: who.performer = PnordeBand::piano; break;
        case PnordeStrum::keys: who.performer = PnordeBand::keys; break;
        default:
            if (built && PnordeChordDiagram::forVoicing(r.voicing) == PnordeChordDiagram::guitar) who.performer = PnordeBand::guitar;
            else if (built && PnordeChordDiagram::forVoicing(r.voicing) == PnordeChordDiagram::ukulele)
                who.performer = composed - 1 == PnordeBand::banjo || composed - 1 == PnordeBand::mandolin ? composed - 1 : int(PnordeBand::ukulele);      // v0.20.0: they share this voicing
            else if (built && PnordeAdvancedVoicings::isPiano(r.voicing)) who.performer = PnordeBand::piano;
            else if (composed > 0) who.performer = composed > 1 ? composed - 1 : PnordeBand::profile(who.genre).defaultPerformer;
            else who.performer = PnordeBand::keys;
    }
    // The kind of voicing you chose stays, when this player has it.
    if (built && r.voicing >= PnordeAdvancedVoicings::baseInversions)
    {
        const auto kinds = PnordeBand::voicingChoices(who.performer, 0);
        if (std::find(kinds.begin(), kinds.end(), r.voicing) != kinds.end()) who.voicing = r.voicing;
    }
    who.setup = processor.getStringSetup(PnordeVoiceLeading::instrumentOf(who.performer));
    return who;
}
// v0.20.0: the instrument whose picture belongs to a CHORD step (PnordeChordDiagram::Instrument), -1 = nothing tells.
// The chord window and the strum editor ask it. Before, they guessed, and a ukulele chord with a BLOCK chord or an
// arpeggio below it was shown on a piano.
int PolyrhythmMIDIEditor::laneInstrument(int step) const
{
    if (!juce::isPositiveAndBelow(step, PolyrhythmMIDIProcessor::maxSteps) || processor.getChordNoteCount(step) == 0) return -1;
    PnordeChordBuilderState::Recipe r;
    const bool built = PnordeChordBuilderState::decode(processor.getChordBuilderRecipe(step), r);
    const int family = processor.getStrumLinked() && processor.getStrumShown() ? PnordeStrum::pattern(PnordeStrum::patternOf(processor.getStrumStep(step))).family : int(PnordeStrum::block);
    const bool told = (family != PnordeStrum::block && family != PnordeStrum::arp)
                   || (built && (PnordeAdvancedVoicings::isPiano(r.voicing) || PnordeChordDiagram::forVoicing(r.voicing) != PnordeChordDiagram::piano))
                   || processor.getCompositionMemory().contains("performer=");
    return told ? PnordeVoiceLeading::instrumentOf(lanePlayer(step).performer) : -1;
}
// An arrow was clicked. kind: PnordeChordArrows::Kind. by: 1 = up, -1 = down.
void PolyrhythmMIDIEditor::moveLaneChord(int step, int kind, int by)
{
    PnordeVoiceLeading::Voicing now, near_[2];
    PnordeTheory::Chord chord, other;
    bool known = false, otherKnown = false;
    const int length = processor.getChordLaneLength();
    if (!juce::isPositiveAndBelow(step, length) || !laneChordAt(step, now, chord, known)) return;
    PnordeChordArrows::Around around;
    around.key = processor.getKey();
    around.who = lanePlayer(step);
    around.sameShape = chordStrip != nullptr && chordStrip->sameShape();
    around.walk = &chordWalk; around.place = step;
    // The next chord on each side; the lane goes round and round.
    for (int side = 0; side < 2; ++side)
        for (int k = 1; k < length; ++k)
        {
            const int s = (step + (side == 0 ? length - k : k)) % length;
            if (!laneChordAt(s, near_[side], other, otherKnown)) continue;
            near_[side] = PnordeVoiceLeading::ownNotes(near_[side].notes.data(), near_[side].count, around.who);
            (side == 0 ? around.before : around.after) = &near_[side];
            break;
        }
    // CHROMATIC and FREE have every note, so a step would be a semitone: the scale your chords make.
    int scale = processor.getScale();
    if (PnordeTheory::everyNote(scale))
    {
        std::vector<PnordeBand::ChordToken> tokens;
        for (int s = 0; s < length; ++s)
            if (PnordeVoiceLeading::Voicing v; laneChordAt(s, v, other, otherKnown) && otherKnown) tokens.push_back(PnordeTheory::toToken(other, around.key));
        scale = PnordeBand::user::guessScale(tokens);
    }
    around.scale = PnordeTheory::scaleNotes(around.key, scale);
    now = PnordeVoiceLeading::ownNotes(now.notes.data(), now.count, around.who);
    const auto made = PnordeChordArrows::move(known ? &chord : nullptr, now, kind, by, around);
    if (!made.ok) { if (chordStrip != nullptr) chordStrip->setLabel(by > 0 ? "highest place" : "lowest place"); return; }

    beginEdit();
    std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> pitches {};
    pitches.fill(-1);
    for (int i = 0; i < made.voicing.count; ++i) pitches[static_cast<size_t>(i)] = made.voicing.notes[static_cast<size_t>(i)];
    PnordeChordBuilderState::Recipe recipe;
    const bool built = PnordeChordBuilderState::decode(processor.getChordBuilderRecipe(step), recipe);
    processor.markChordRecordedInCurrentKey(step);
    processor.setChordNotes(step, pitches, made.voicing.count);            // forgets the old recipe and the ropes
    processor.setChordSemitones(step, 0);
    processor.setChordOctaves(step, 0);
    if (made.named && !made.chord.power)
    {
        recipe.quality = made.chord.quality; recipe.root = made.chord.root; recipe.extensions = made.chord.tensions; recipe.bass = made.chord.bass;
        const int instrument = PnordeVoiceLeading::instrumentOf(around.who.performer);
        if (!built) recipe.voicing = instrument == PnordeChordDiagram::guitar ? int(PnordeAdvancedVoicings::GuitarComp) : instrument != PnordeChordDiagram::piano && instrument != PnordeChordDiagram::oud ? int(PnordeAdvancedVoicings::Ukulele) : 0;
        processor.setChordBuilderRecipe(step, PnordeChordBuilderState::encode(recipe));
    }
    // A rope into the next chord started at the old notes.
    if (length > 1) processor.setChordSlides((step + 1) % length, 0);
    // FOLLOW KEY + SCALE would pull a chord from outside the scale back in: then it plays what you see.
    if (processor.getChordFollowScale(step))
        for (int i = 0; i < made.voicing.count; ++i)
        {
            if (juce::roundToInt(processor.chordExact(step, pitches[static_cast<size_t>(i)])) == pitches[static_cast<size_t>(i)]) continue;
            processor.setChordFollowScale(step, false);
            break;
        }
    finishEdit();
    if (chordStrip != nullptr) chordStrip->setLabel(juce::String::fromUTF8(chordLabelForStep(step).c_str()), chordOtherLabel(step));
    // Hear it, with the global OCTAVE.
    std::array<int, 12> sound {};
    int count = 0;
    for (int i = 0; i < made.voicing.count; ++i)
    {
        double cents = 0.0;
        if (const int note = processor.chordVoicePitch(step, i, false, 0, processor.getChordFollowScale(step), cents); note >= 0) sound[static_cast<size_t>(count++)] = note;
    }
    processor.hearNotes(sound.data(), count, 84, 1.0);
    repaint();
}
