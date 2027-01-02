// ============================================================================
// PnordeFooter.inl - the bottom row: KEYS, playing, and its icons and colours   (v0.25.1)
// ============================================================================
// WHAT IT DOES
//   The groups of the bottom row, each in a colour of the theme:
//     KEYS + EXPRESS             your keyboard. KEYS is the biggest button and has a small piano.
//     PLAY, RESTART, WITH DAW, HOLD A KEY, STOP      when PNORDE plays.
//     GENERATE                   the generators.
//     SAVE LOAD DIR, OUT         files, and how the notes leave: quiet, in the plain colour.
// WHO USES IT
//   PluginEditor.cpp includes it. Places: PnordeFooterGeometry.h. When PNORDE plays: PnordeTransport.h.
//   What KEYS opens: PnordeKeysPanel.inl.
// HOW IT WORKS
//   A button gets an icon with pnordeIcon(button, icon). Its text stays (screen readers read it); drawButtonText() in
//   PluginEditor.cpp asks pnordePaintIcon() first.
// HOW TO CHANGE IT
//   The colour of a group: footerGroup(). A new icon: one more name and one more case.
// BE CAREFUL
//   The timer calls syncPlayButtons() all the time: it only does something when something has changed.
// ============================================================================
namespace
{
enum PnordeIcon { noIcon = 0, playIcon, pauseIcon, restartIcon, pianoIcon };
void pnordeIcon(juce::Button& button, PnordeIcon icon)
{
    if (static_cast<int>(button.getProperties()["icon"]) == icon) return;
    button.getProperties().set("icon", static_cast<int>(icon)); button.repaint();
}
// Draws the icon. Returns the room that is left for the text (nothing: the icon says it all).
juce::Rectangle<int> pnordePaintIcon(juce::Graphics& g, const juce::Button& button, juce::Colour colour, juce::Colour behind, bool down)
{
    const auto all = button.getLocalBounds();
    const int icon = button.getProperties()["icon"];
    if (icon == noIcon) return all;
    auto box = all.toFloat().translated(0.0f, down ? 1.0f : 0.0f);
    const float size = juce::jmin(box.getHeight() * 0.50f, box.getWidth() * 0.6f, 17.0f);
    g.setColour(colour);
    juce::Path p;
    if (icon != pianoIcon)
    {
        const auto b = box.withSizeKeepingCentre(size, size);
        if (icon == playIcon) p.addTriangle(b.getX() + size * 0.10f, b.getY(), b.getX() + size * 0.10f, b.getBottom(), b.getRight(), b.getCentreY());
        else if (icon == pauseIcon) { p.addRectangle(b.getX() + size * 0.10f, b.getY(), size * 0.27f, size); p.addRectangle(b.getX() + size * 0.63f, b.getY(), size * 0.27f, size); }
        else { p.addRectangle(b.getX(), b.getY(), size * 0.18f, size); p.addTriangle(b.getRight(), b.getY(), b.getRight(), b.getBottom(), b.getX() + size * 0.24f, b.getCentreY()); }
        g.fillPath(p);
        return {};
    }
    // four white keys and their three black ones
    const float high = juce::jlimit(11.0f, 26.0f, box.getHeight() * 0.56f), wide = high * 1.35f, key = wide / 4.0f;
    const auto b = juce::Rectangle<float>(box.getX() + juce::jmax(6.0f, box.getWidth() * 0.075f), box.getCentreY() - high * 0.5f, wide, high);
    g.fillRoundedRectangle(b, 1.5f);
    g.setColour(behind);
    for (int i = 1; i < 4; ++i) g.fillRect(b.getX() + key * static_cast<float>(i) - 0.5f, b.getY() + 1.0f, 1.0f, high - 1.0f);
    for (int i = 1; i < 4; ++i) g.fillRect(b.getX() + key * static_cast<float>(i) - key * 0.30f, b.getY(), key * 0.60f, high * 0.58f);
    return all.withTrimmedLeft(juce::roundToInt(b.getRight()) + 4).withTrimmedRight(3);
}
}

// The quiet colour of a group: the paper of the theme with a little of its colour.
juce::Colour PolyrhythmMIDIEditor::footerGroup(FooterGroup group) const
{
    const auto& t = themes[themeIndex];
    const auto colour = group == yourKeys ? t.teal : group == playing ? t.sage : t.coral;
    return t.paper.interpolatedWith(colour, group == yourKeys ? 0.38f : 0.30f);
}
void PolyrhythmMIDIEditor::colourFooterButton(juce::TextButton& button, FooterGroup group, bool lit, juce::Colour light)
{
    const auto face = lit ? light : footerGroup(group);
    const auto words = PnordeStyle::readableOn(face, lit ? juce::Colours::white : themes[themeIndex].ink);
    if (button.findColour(juce::TextButton::buttonColourId) == face && button.findColour(juce::TextButton::textColourOffId) == words) return;
    button.setColour(juce::TextButton::buttonColourId, face);
    button.setColour(juce::TextButton::textColourOffId, words);
    button.repaint();
}
void PolyrhythmMIDIEditor::makeFooter()
{
    playButton.onClick = [this] { processor.pressPlay(); syncPlayButtons(); repaint(); };
    resetButton.onClick = [this] { processor.requestSequenceReset(); processor.requestMidiPanic(); };
    // v1.0.0: as a program of its own there is no DAW. SETUP (sound card, MIDI keyboard) stands in its place (PnordeStandalone.h).
    if (processor.runsAlone()) { withDawButton.setButtonText("SETUP"); withDawButton.onClick = [] { if (PnordeStandalone::openSetup) PnordeStandalone::openSetup(); }; }
    else withDawButton.onClick = [this] { switchPlayback(PnordeTransport::alsoAlone); };
    holdKeyButton.onClick = [this] { switchPlayback(PnordeTransport::whileKeyIsDown); };
    for (auto* b : { &playButton, &resetButton, &withDawButton, &holdKeyButton }) addAndMakeVisible(*b);
    pnordeIcon(resetButton, restartIcon);
    pnordeIcon(keysButton, pianoIcon);
    syncPlayButtons();
}
void PolyrhythmMIDIEditor::placeFooter(const PnordeFooterGeometry::Layout& footer)
{
    const auto put = [](juce::Component& c, const PnordeFooterGeometry::Rect& r) { c.setBounds(r.x, r.y, r.w, r.h); };
    put(playButton, footer.pause); put(resetButton, footer.reset); put(randomiseButton, footer.generate);
    put(savePresetButton, footer.save); put(loadPresetButton, footer.load); put(outputSelect, footer.output);
    // These have no place in a narrow window. The menu of the cog has them.
    for (const auto& [button, place] : { std::pair { &withDawButton, footer.withDaw }, { &holdKeyButton, footer.holdKey }, { &stopButton, footer.stop }, { &presetFolderButton, footer.folder }, { &helpButton, footer.help } })
    { put(*button, place); button->setVisible(place.w > 0); }
    put(expressButton, footer.express);
    placeKeys();
}
// Without EXPRESS (no chords) KEYS has both rows.
void PolyrhythmMIDIEditor::placeKeys()
{
    const auto f = PnordeFooterGeometry::compute(getWidth(), getHeight(), hppdPlaced, cablePlaced);
    const bool both = expressWanted();
    expressButton.setVisible(both);
    keysButton.setBounds(f.keys.x, f.keys.y, f.keys.w, both ? f.keys.h : f.express.bottom() - f.keys.y);
}

// ---- when PNORDE plays -------------------------------------------------------------------------------
// WITH DAW and HOLD A KEY. One UNDO step.
void PolyrhythmMIDIEditor::switchPlayback(int which)
{
    beginEdit();
    processor.setPlayback(processor.savedPlayback() ^ which);
    finishEdit();
    syncPlayButtons();
}
// PLAY and its menu: which are shown and what they say, in a DAW and in the program without one.
void PolyrhythmMIDIEditor::syncPlayButtons()
{
    const auto& t = themes[themeIndex];
    const bool pressed = processor.isPlayPressed(), program = processor.runsAlone(), alone = processor.playsAlsoAlone(), hold = processor.playsWhileKeyIsDown(), waits = processor.isWaitingForHeldKey();
    pnordeIcon(playButton, pressed ? pauseIcon : playIcon);
    if (const juce::String now = pressed ? "PAUSE" : "PLAY"; playButton.getButtonText() != now) playButton.setButtonText(now);
    colourFooterButton(playButton, playing, processor.isHostPlaying(), t.sage);
    colourFooterButton(resetButton, playing, false, t.sage);
    colourFooterButton(withDawButton, playing, !alone && !program, t.sage);
    colourFooterButton(holdKeyButton, playing, hold, waits ? t.coral : t.sage);
    if (!hintsWanted) return;                                // tooltips are switched off
    const auto say = [](juce::TextButton& b, const juce::String& words) { if (b.getTooltip() != words) b.setTooltip(words); };
    say(playButton, juce::String(pressed ? "PAUSE: PNORDE is quiet and keeps its place." : "PLAY.") + (program ? " The tempo is the BPM box at the top." : alone ? " It works with your DAW and without it." : " PNORDE plays while your DAW plays. (WITH DAW off: also without it.)") + " MIDI mappable.");
    say(withDawButton, program ? "Your sound card and your MIDI keyboard." : alone ? "Off: the play button starts PNORDE even while your DAW is stopped. When the DAW plays, PNORDE plays with it. Click to play only with the DAW."
                             : "On: PNORDE only plays while your DAW plays. Click to let the play button start PNORDE without the DAW, too.");
    say(holdKeyButton, hold ? "On: PNORDE only plays while you hold a key on your MIDI keyboard. Click to play without holding a key."
                            : "Click to play only while you hold a key on your MIDI keyboard. Let go, and PNORDE waits.");
}
// The little line at the top right.
juce::String PolyrhythmMIDIEditor::playWords() const
{
    if (processor.isWaitingForHeldKey()) return "HOLD A KEY";
    return processor.isHostPlaying() ? "PLAYING" : "STOPPED";
}
