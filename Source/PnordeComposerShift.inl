// ============================================================================
// PnordeComposerShift.inl - v0.18.0 COMPOSITION: WHOLE SONG, every chord at once
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT DOES
//   Six arrows at the top right, on every page:
//     SEMITONE  the whole song a half step down or up. KEY goes along
//     SCALE     every chord one step down or up in the scale. KEY and SCALE stay
//     OCTAVE    the whole song an octave down or up
//   Every note moves by the same step, so the song keeps its shapes, strums, lengths and
//   ropes. Where the instrument ends (the last frets) a chord takes the nearest shape it has.
//   Are these chords in PNORDE's lanes already? Then PNORDE goes along at once, KEY too.
//   One arrow = one UNDO.
//
// HOW IT WORKS
//   shiftSong()  asks PnordeChordArrows::move() for every chord, as the arrows on one chord do,
//                always with SAME SHAPE, and puts all answers into `prog` in one edit().
//   the way back An arrow and then its opposite must give exactly the song from before. Notes
//                that found another shape would not find back by themselves, so `shifts` remembers
//                every step, and the opposite arrow takes it back as long as nothing else changed.
//   carry()      gives PNORDE the song before and after. PolyrhythmMIDIEditor::shiftBand() changes the
//                lanes only when they still hold the song from before: what you changed
//                there by hand is never written over. UNDO and REDO go the same way.
//
// BE CAREFUL
//   A song over your CHORD lane (MELODY ONLY) has no chords of its own: canShift() is false.
// ============================================================================
PnordeArrowButton songArrows[6] { { palette, PnordeArrows::left }, { palette, PnordeArrows::right }, { palette, PnordeArrows::left },
                                  { palette, PnordeArrows::right }, { palette, PnordeArrows::down }, { palette, PnordeArrows::up } };
struct Shifted { int kind = 0, by = 0, keyAfter = 0; std::string after; juce::String who; Moment before; };
std::vector<Shifted> shifts;                             // the steps that can still be taken back by their opposite
std::vector<PnordeChordArrows::Walk> songWalks;          // one walk through the scale for every chord

void makeShift()
{
    static const char* tips[6] { "The whole song half a step lower. KEY follows.", "The whole song half a step higher. KEY follows.",
                                 "Every chord one step down in your scale. The key stays, the mood changes.", "Every chord one step up in your scale. The key stays, the mood changes.",
                                 "The whole song an octave lower.", "The whole song an octave higher." };
    for (int b = 0; b < 6; ++b)
    {
        addAndMakeVisible(songArrows[b]);
        songArrows[b].setTooltip(juce::String(tips[b]) + " If it is in your lanes, PNORDE follows at once.");
        songArrows[b].onClick = [this, b] { shiftSong(b / 2, b % 2 == 0 ? -1 : 1); };
    }
}
static constexpr int shiftLeft = 744;                    // where the arrows begin
void placeShift() { for (int b = 0; b < 6; ++b) songArrows[b].setBounds(shiftLeft + (b / 2) * 51 + (b % 2) * 24, 88, 23, 18); }
void paintShift(juce::Graphics& g)
{
    static const char* captions[3] { "SEMITONE", "SCALE", "OCTAVE" };
    const auto colour = PnordeStyle::readableOn(palette.paper, palette.coral);
    g.setColour(colour); g.setFont(font(11.0f, true));
    PnordeText::fitted(g, "WHOLE", 700, 79, 42, 14, juce::Justification::centredLeft, 1, 0.7f);
    PnordeText::fitted(g, "SONG", 700, 92, 42, 14, juce::Justification::centredLeft, 1, 0.7f);
    g.setFont(font(9.0f, true));
    for (int k = 0; k < 3; ++k) PnordeText::fitted(g, captions[k], shiftLeft + k * 51 - 2, 76, 51, 12, juce::Justification::centred, 1, 0.7f);
}
bool canShift() const { return !prog.empty() && !overLaneNow() && static_cast<int>(voices.size()) == prog.size(); }

// kind: half step, step of the scale or octave. The opposite arrow brings back exactly what was there.
void shiftSong(int kind, int by)
{
    if (!canShift() || by == 0) return;
    by = by > 0 ? 1 : -1;
    const auto was = result;
    const bool inThere = written == inLanes;
    static const char* names[3][2] { { "half a step lower", "half a step higher" }, { "one step down in the scale", "one step up in the scale" }, { "an octave lower", "an octave higher" } };
    if (!shifts.empty() && shifts.back().kind == kind && shifts.back().by == -by && shifts.back().keyAfter == keyNow && shifts.back().who == playerSign() && shifts.back().after == prog.encode())
    {   // back to where it came from
        const auto before = shifts.back().before;
        shifts.pop_back();
        editShift([&] { prog = before.prog; mine = before.mine; keptFor = before.keptFor; way = before.way; ownScale = before.ownScale; setKeyNow(before.key); });
    }
    else
    {
        const int n = prog.size(), scale = PnordeTheory::scaleNotes(keyNow, scaleNow());
        auto walks = songWalks;
        if (static_cast<int>(walks.size()) != n) walks.assign(static_cast<size_t>(n), {});
        std::vector<Chord> chords; std::vector<Voicing> notes;
        chords.reserve(static_cast<size_t>(n)); notes.reserve(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i)
        {
            PnordeChordArrows::Around around;
            around.key = keyNow; around.scale = scale; around.who = player(); around.sameShape = true;
            around.walk = &walks[static_cast<size_t>(i)]; around.place = i;
            if (i > 0) around.before = &notes.back();
            const auto c = chordAt(i);
            const auto made = PnordeChordArrows::move(&c, voices[static_cast<size_t>(i)], kind, by, around);
            if (!made.ok) { select(i); say(nameOf(c) + (by > 0 ? " cannot go any higher here" : " cannot go any lower here") + ", so the whole song stays where it is."); return; }
            chords.push_back(made.chord); notes.push_back(made.voicing);
        }
        Shifted step; step.kind = kind; step.by = by; step.before = now(); step.who = playerSign();
        const bool byArrows = !mine || keptFor.isNotEmpty();
        const int scaleBefore = scaleNow();
        editShift([&]
        {
            keepNotes();
            if (byArrows) keptFor = playerSign();
            std::vector<std::array<int, 12>> pitches; std::vector<int> counts;
            for (const auto& v : notes) { pitches.push_back(v.notes); counts.push_back(v.count); }
            prog.moveAll(chords, pitches, counts);
            if (kind == PnordeChordArrows::semitone) setKeyNow(PnordeTheory::pc(keyNow + by));
            if (scaleSelect.getSelectedId() <= 1) ownScale = scaleBefore;       // AUTO must not find another scale now
        });
        songWalks = walks;
        step.keyAfter = keyNow; step.after = prog.encode();
        shifts.push_back(std::move(step));
        if (shifts.size() > 48) shifts.erase(shifts.begin());
    }
    const bool along = carry(was, inThere);
    say("The whole song is " + juce::String(names[juce::jlimit(0, 2, kind)][by > 0 ? 1 : 0]) + (kind == PnordeChordArrows::semitone ? ".   KEY: " + juce::String(keyName(keyNow)) : juce::String())
        + (along ? ".   PNORDE went along." : inThere ? ".   You changed PNORDE's lanes by hand, so they stay as they are until you press APPLY." : ".   APPLY writes it into PNORDE."));
    hearBlock(prog.has(selected) ? selected : 0);
}
// An edit whose UNDO takes PNORDE along, too.
template <typename Change> void editShift(Change&& change) { keepForUndo(); past.back().shifted = true; change(); changed(); }
// KEY changes, and the chords are in the new key already.
void setKeyNow(int key) { keyNow = juce::jlimit(0, 11, key); keySelect.setSelectedId(keyNow + 1, juce::dontSendNotification); }
// PNORDE goes along when its lanes hold the song from before. True: it does (LIVE writes everything anyway).
bool carry(const PnordeBand::Result& was, bool inThere)
{
    if (live.getToggleState()) return true;
    if (!onShift || !was.valid || !result.valid || !onShift(was, result)) return false;
    if (lineMarkNow && markWritten != 0) markWritten = lineMarkNow();      // v0.21.0: they are still the notes of this window
    if (!inThere) return true;                           // the notes went along; the rest still waits for APPLY
    applied = songNumber(); written = inLanes;
    if (onMemory) onMemory(memory());
    repaint();
    return true;
}
