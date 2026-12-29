// ============================================================================
// PnordeComposerZoom.inl - v0.13.0 COMPOSITION: what gets a big picture
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT DOES
//   Decides, for the place under the mouse, which big card PnordeChordZoom.inl shows:
//     LEARN     the chord cards
//     CHORDS    the picture of THIS CHORD, and the tiles of MY KEY (after a longer moment)
//     VOICES    the grips, the keyboards and the shapes of THIS CHORD
//     STRUM     the picture of every chord card, and every card in the list of strums
//
// HOW TO CHANGE IT
//   another place with a big picture: give it a Spot kind, add it to zoomCard() and
//   zoomArea(). A place with a big picture has no tooltip (getTooltip() asks hasZoom()).
// ============================================================================
PnordeChordZoom zoom { palette };

// What a note does in a chord, in one word.
static juce::String jobOf(const Chord& c, int note)
{
    static const char* jobs[] { "root", "third", "fifth", "seventh", "colour note" };
    const juce::String step = PnordeTheory::degreeName(c, note);
    if (step == "2" || step == "4") return "instead of the third";
    if (step == "6") return "sixth";
    return jobs[PnordeTheory::partOf(c, note)];
}
// The big card of a chord, played as `v` on this instrument.
PnordeChordZoom::Card chordCard(const Chord& c, const Voicing& v, int instrument, const juce::String& words, const juce::String& hint) const
{
    PnordeChordZoom::Card card;
    card.name = nameOf(c); card.words = words; card.hint = hint; card.colour = roleColour(c);
    card.side = sideNameOf(c) + "    " + PnordeTheory::roleName(PnordeTheory::roleOf(c, keyNow, scaleNow()));
    card.picture.set(v.notes.data(), v.count, instrument, -1, setupOf(instrument));
    if (v.strings && v.board.valid && PnordeChordDiagram::isStringed(instrument)) card.picture.board = v.board;     // the shape that was chosen, not a similar one
    if (card.picture.stringed() && PnordeDiagramView::onlyNear(card.picture.board)) card.words << (card.words.isEmpty() ? "" : "     ") << "(the nearest shape: same note names)";      // v0.20.0
    card.key = card.name + "|" + juce::String(instrument);
    card.names = namesOf(c);
    for (int i = 0; i < v.count; ++i)
    {
        const int note = v.notes[static_cast<size_t>(i)];
        card.key << "," << note;
        card.notes.push_back({ spelled(c, note), PnordeTheory::degreeName(c, note), jobOf(c, note), noteColour(c, note) });
    }
    return card;
}
// The big card of a rhythm, on this chord (-1 = the selected one). packed = strum and note value.
PnordeChordZoom::Card rhythmCard(int packed, const juce::String& hint, int block = -1) const
{
    PnordeChordZoom::Card card;
    const int pattern = PnordeStrum::patternOf(packed), on = juce::isPositiveAndBelow(block, static_cast<int>(voices.size())) ? block : juce::jmax(0, selected);
    const auto& p = PnordeStrum::pattern(pattern);
    const auto& v = on == block ? voices[static_cast<size_t>(on)] : shownVoicing();
    const int instrument = PnordeVoiceLeading::instrumentOf(result.performer);
    card.rhythm = true; card.name = p.name; card.words = p.style; card.hint = hint; card.colour = palette.amber;
    card.side = v.count > 0 ? "on " + nameOf(chordAt(on)) : juce::String();
    const auto& notes = v.count > 0 || result.chords.empty() ? v.notes : result.chords[0].notes;
    card.picture.set(notes.data(), v.count > 0 || result.chords.empty() ? v.count : result.chords[0].count, instrument, packed, setupOf(instrument), result.noteLength);
    card.key = "rhythm " + juce::String(packed) + " " + juce::String(on) + " " + juce::String(result.noteLength);
    return card;
}
// Does this place have a big picture?
bool hasZoom(const Spot& s) const { return tileAt(s) != nullptr ? true : s.kind == Spot::card ? juce::isPositiveAndBelow(s.index, static_cast<int>(lessonVoices.size())) : s.kind == Spot::shape || s.kind == Spot::pick || (s.kind == Spot::songCard && s.voice == cardPicture && !cardsRest()); }
// The card for this place. false = this place has none.
bool zoomCard(const Spot& s, PnordeChordZoom::Card& card) const
{
    if (s.kind == Spot::card && juce::isPositiveAndBelow(s.index, static_cast<int>(lessonVoices.size())))
        card = chordCard(lessonChords[static_cast<size_t>(s.index)], lessonVoices[static_cast<size_t>(s.index)], learnInstrument(), feelOf(s.chord), "Click = hear it.     Drag it up into your progression to use it.");
    else if (s.kind == Spot::shape && juce::isPositiveAndBelow(s.index, static_cast<int>(voices.size())))
        card = chordCard(chordAt(s.index), voices[static_cast<size_t>(s.index)], PnordeVoiceLeading::instrumentOf(result.performer), feelOf(chordAt(s.index)), s.voice == yourCard ? "Click = hear it.     Right-click = change it." : "Click = hear it.");
    else if (s.kind == Spot::pick && juce::isPositiveAndBelow(s.index, static_cast<int>(shapeList.size())))
    {
        static const char* joins[3] { "joins its neighbours smoothly", "joins its neighbours well enough", "a jump for the voices" };
        const auto& shape = shapeList[static_cast<size_t>(s.index)];
        static const char* effort[4] { "easy to hold", "takes some practice", "hard to hold", "hard to hold" };
        const bool hands_ = shape.voicing.strings || result.performer == PnordeBand::piano || result.performer == PnordeBand::keys;
        card = chordCard(chordAt(selected), shape.voicing, PnordeVoiceLeading::instrumentOf(result.performer),
                         juce::String(PnordeShapeBook::nameOf(chordAt(selected), shape.voicing)) + ":  " + joins[juce::jlimit(0, 2, shape.rating)] + (hands_ ? juce::String(",  ") + effort[juce::jlimit(0, 3, shape.effort)] : juce::String()), "Click = use this shape.");
    }
    else if (const auto* tile = tileAt(s))
    {
        card = chordCard(tile->chord, tile->voice, tileInstrument, feelOf(tile->chord) + (fits(tile->chord) ? juce::String() : juce::String(".  One note from outside your key: it pulls home the strongest")),
                         "Click = add it to your song.     Or drag it where you want it.");
        card.wait = 600;                                 // you click here a lot: only a resting mouse opens it
    }
    else if (s.kind == Spot::songCard && hasZoom(s))
    {
        const juce::String hint = "Click = choose its strum.     Drag it onto another chord = copy the strum there.";
        card = cardView == shapesView || !strumsOn || strumOf(s.index) == 0 ? chordCard(chordAt(s.index), voices[static_cast<size_t>(s.index)], PnordeVoiceLeading::instrumentOf(result.performer), feelOf(chordAt(s.index)), hint)
                                                                            : rhythmCard(packedOf(s.index), hint, s.index);
        card.wait = 900;                                 // you click here a lot: only a resting mouse opens it
    }
    else return false;
    if (s.kind == Spot::shape && s.voice == yourCard) card.wait = 700;      // you click here a lot, too
    return true;
}
// Where it is.
juce::Rectangle<float> zoomArea(const Spot& s) const
{
    if (s.kind == Spot::card) return cardBounds(s.index);
    if (const auto* tile = tileAt(s)) return tileBounds(*tile);
    if (s.kind == Spot::pick) return shapeBounds(s.index);
    if (s.kind == Spot::shape) return page == voicesPage ? pictureBounds(juce::jmax(0, s.voice)) : page == learnPage ? changeCard(s.voice) : s.voice == yourCard ? yourBounds(s.index) : thisChordPicture();
    if (s.kind == Spot::songCard) return songCardBounds(s.index).getIntersection(cardsArea());
    return {};
}
// What a chord feels like, in a few words ("dark, at rest").
juce::String feelOf(const Chord& c) const
{ const int k = PnordeTheory::kindIndex(c); return k >= 0 ? juce::String(PnordeTheory::kinds()[static_cast<size_t>(k)].feel) : juce::String(PnordeTheory::recipe(c)); }
// The mouse moved to another place.
void aimZoom()
{
    PnordeChordZoom::Card card;
    if (drag.kind == Drag::none && zoomCard(hover, card)) zoom.want(std::move(card), *this, zoomArea(hover).toNearestInt());
    else zoom.leave();
}
