// ============================================================================
// PnordeStarterSongs.inl - opening a starter song (v0.19.0)
// ============================================================================
// Part of PluginEditor.cpp (included at its end). The songs themselves: PnordeStarterSongs.h.
//
// WHAT IT DOES
//   addStarterSongs() puts them into the LOAD menu. openStarterSong() writes one into the program you see:
//   first the program becomes a fresh one, then COMPOSITION writes chords, strums and the bass line
//   (since v0.21.0 ordinary notes in SEQ + PITCH). All of it is one step for UNDO, so nothing is ever lost.
// WHO USES IT
//   showLoadPresetMenu().
// BE CAREFUL
//   Only the selected Quick Program changes. How PNORDE talks to your synth (OUT, bend range,
//   back to the first step on stop) belongs to your setup and stays as it is. KEYS: THRU is switched off:
//   with it PNORDE is silent and only passes on what you play yourself.
// ============================================================================
static void addStarterSongs(juce::PopupMenu& menu)
{
    menu.addSectionHeader("STARTER SONGS  (chords, strum and bass)");
    const auto& all = PnordeStarterSongs::songs();
    for (int i = 0; i < static_cast<int>(all.size()); ++i)
    {
        const auto& s = all[static_cast<size_t>(i)];
        menu.addItem(firstStarterId + i, juce::String(s.name) + "    " + s.about + ", " + juce::String(s.bpm) + " BPM");
    }
}

// Puts one of the songs into the lanes, as one UNDO step. Your own setup stays.
bool PolyrhythmMIDIEditor::openStarterSong(int index)
{
    const auto& all = PnordeStarterSongs::songs();
    if (!juce::isPositiveAndBelow(index, static_cast<int>(all.size()))) return false;
    const auto& song = all[static_cast<size_t>(index)];
    dismissContainedPanel();
    finishEdit();
    beginEdit();
    // a fresh program, but your own setup
    const int out = processor.getOutputMode(), bend = processor.getBendRangeIndex();
    const bool reset = processor.getResetOnStop();
    const int playback = processor.savedPlayback();            // v0.25.1
    processor.resetProgram(processor.getSelectedProgram());
    processor.setOutputMode(out); processor.setBendRangeIndex(bend);
    processor.setKeysThru(false); processor.setResetOnStop(reset); processor.setPlayback(playback);
    auto keys = processor.getKeysMove(); keys.on = false; processor.setKeysMove(keys);
    // chords and strums, by the COMPOSITION window itself (it is never shown)
    processor.setCompositionMemory(juce::String(PnordeStarterSongs::memoryOf(song)));
    auto writer = makeBandPanel();
    writer->onApply = [this](const PnordeBand::Result& result) { applyBand(result); };      // no Undo step of its own
    const bool written = writer->applyNow();
    writer.reset();
    finishEdit();
    processor.requestMidiPanic();
    syncFromProcessor();
    targetScrollY = maxScroll();                 // down to CHORD, STRUM and BASS: that is where the song is
    return written;
}
