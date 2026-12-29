// ============================================================================
// PnordeComposerVoices.inl - v0.12.0 COMPOSITION, page 2: VOICES
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   left    two sides:
//           WHOLE SONG  ready-made ways through all chords (PnordeVoiceLeading::variations()):
//                       how smooth, how hard to play. A click takes one.
//           THIS CHORD  every shape and inversion of the selected chord, as small pictures
//                       coloured by how well they join their neighbours. A click takes one,
//                       OTHERS FOLLOW leads the rest around it.     PnordeComposerShapes.inl
//   middle  the voices: every chord a column of dots, high = high. Lines show how each
//           voice moves on: thick = it stays, thin = a step, red = a jump. The colour of a
//           dot is its job: root, third, fifth ...
//   below   tab for string players, two keyboards for everybody else.
//   WHAT IS THIS?  explains voice leading with your own chords.     PnordeComposerShapes.inl
//
// WHAT YOU CAN DO WITH A DOT
//   drag up / down      another note (the chord then has YOUR OWN notes). When it is no longer the same chord,
//                       its name and number change, too, already while you drag (v0.23.1, renotes())
//   drag to a neighbour a ROPE: this voice slides into that one (pitch bend)
//   right-click         octave up / down, remove, cut the rope
//   double-click        (empty place) one more note
//
// HOW IT WORKS
//   `voices` = what sounds now, one Voicing per block. The first change by hand copies
//   them all into the blocks (keepNotes(), `mine`), so nothing else moves. Taking a way
//   from the list lets go of them again, except chords you shaped yourself (Block::hand).
// ============================================================================
PnordeGeneratorToggle voiceLeading { "VOICE LEADING" };
juce::ComboBox voicingSelect;
juce::TextButton naturalSlides, clearRopes, freeNotes, rollLeft, rollRight;
std::array<juce::TextButton, 2> sideTabs;                // WHOLE SONG, THIS CHORD
int voicesSide = 0;
int rollFirst = 0;                                       // the first chord shown
static constexpr int rollMost = 8;                       // chords at once
static constexpr const char* genreWay = "THE GENRE'S OWN";

// Creates the controls of this page, once.
void makeVoicesPage()
{
    for (int i = 0; i < 2; ++i)
        button(voicesPage, sideTabs[static_cast<size_t>(i)], i == 0 ? "WHOLE SONG" : "THIS CHORD", i == 0 ? "Ready-made ways through all your chords." : "Other shapes and inversions of the selected chord.",
               [this, i] { showSide(i); });
    makeShapes();
    toggle(voicesPage, voiceLeading, true, "Choose all chords together, so every voice travels as little as possible. Off = each chord on its own, in its basic shape.");
    combo(voicesPage, voicingSelect, {});
    button(voicesPage, naturalSlides, "SLIDE STEPS", "Tie a rope wherever a voice moves by one to four semitones: from the selected chord to the next one.", [this]
    {
        const int i = selected, n = prog.next(i);
        if (n < 0 || !juce::isPositiveAndBelow(n, static_cast<int>(voices.size()))) return;
        edit([&] { keepNotes(); for (const auto& [a, b] : PnordeVoiceLeading::naturalJoins(voices[static_cast<size_t>(i)], voices[static_cast<size_t>(n)])) prog.join(i, a, b); });
        tellAboutBending();
    });
    button(voicesPage, clearRopes, "CUT ROPES", "Take off every rope.", [this] { edit([this] { for (auto& b : prog.blocks) b.joins.clear(); }); });
    button(voicesPage, freeNotes, "LET PNORDE", "Forget the notes and shapes you chose yourself and let PNORDE voice every chord again.", [this]
    { edit([this] { mine = false; for (auto& b : prog.blocks) { b.count = 0; b.hand = false; } }); });
    onlyMore({ &voiceLeading, &voicingSelect, &naturalSlides, &clearRopes });
    button(voicesPage, rollLeft, "<", "Earlier chords", [this] { rollFirst = juce::jmax(0, rollFirst - 4); repaint(); });
    button(voicesPage, rollRight, ">", "Later chords", [this] { rollFirst = juce::jlimit(0, juce::jmax(0, prog.size() - rollMost), rollFirst + 4); repaint(); });
}
// Puts them where they belong.
void placeVoicesPage()
{
    for (int i = 0; i < 2; ++i) sideTabs[static_cast<size_t>(i)].setBounds(28 + i * 112, 206, 110, 24);
    voiceLeading.setBounds(24, 233, 134, 22); voicingSelect.setBounds(28, 257, 222, 24);
    placeShapes();
    naturalSlides.setBounds(28, 556, 110, 25); clearRopes.setBounds(141, 556, 109, 25); freeNotes.setBounds(28, 585, 110, 25);
    if (page == voicesPage) reroll.setBounds(141, 585, 109, 25);
    const auto r = rollArea().toNearestInt();
    rollLeft.setBounds(r.getRight() - 58, 206, 27, 21); rollRight.setBounds(r.getRight() - 28, 206, 27, 21);
}
// Strings get tab lines, keys get two keyboards.
bool stringed() const { return PnordeChordDiagram::isStringed(PnordeVoiceLeading::instrumentOf(result.performer)); }
// Where the picture with the dots stands. Guitars leave room for their grips on the right.
juce::Rectangle<float> rollArea() const { return stringed() ? juce::Rectangle<float>(262.0f, 230.0f, 462.0f, 250.0f) : juce::Rectangle<float>(262.0f, 230.0f, 632.0f, 268.0f); }
// Where the string tuning is shown.
juce::Rectangle<float> tuningArea() const { return { 734.0f, 206.0f, 160.0f, 20.0f }; }
// Where the list of ways begins.
float waysTop() const { return more(voicesPage) ? 284.0f : 238.0f; }
// One line of the list of ways. The chosen one is taller: it says what it does.
juce::Rectangle<float> wayBounds(int i) const
{
    const float line = more(voicesPage) ? 20.0f : 23.0f, extra = 15.0f;       // without MORE TOOLS the list has the whole column
    return { 28.0f, waysTop() + line * static_cast<float>(i) + (i > chosenWay ? extra : 0.0f), 222.0f, line - 1.5f + (i == chosenWay ? extra : 0.0f) };
}
// How many chords the picture shows.
int rollCount() const { return juce::jmin(rollMost, prog.size() - rollFirst); }
// The chord shown in a column. After the last one comes the first again.
int columns() const { return rollCount() + (prog.size() > 1 ? 1 : 0); }                       // + where the last one leads
// Which chord a column shows. The last column shows the first chord again: the song goes round.
int blockOf(int column) const { return prog.empty() ? -1 : (rollFirst + column) % prog.size(); }
// Scrolls until this chord can be seen.
void showInRoll(int i) { if (i < 0) return; if (i < rollFirst || i >= rollFirst + rollMost) rollFirst = i - 2; rollFirst = juce::jlimit(0, juce::jmax(0, prog.size() - rollMost), rollFirst); }
// The lowest and the highest note of the picture.
struct Range { int low = 48, high = 72; };
// The lowest and highest note that must fit.
Range range() const
{
    Range r { 127, 0 };
    for (const auto& v : voices) if (v.count > 0) { r.low = juce::jmin(r.low, v.low()); r.high = juce::jmax(r.high, v.top()); }
    if (r.high < r.low) return {};
    r.low -= 2; r.high += 2;
    while (r.high - r.low < 24) { ++r.high; if (r.high - r.low < 24) --r.low; }
    return r;
}
// The middle of a column.
float columnX(int column) const { const auto a = rollArea(); const float w = (a.getWidth() - 26.0f) / static_cast<float>(juce::jmax(2, columns())); return a.getX() + 26.0f + w * (static_cast<float>(column) + 0.5f); }
// How wide a column is.
float columnW() const { return (rollArea().getWidth() - 26.0f) / static_cast<float>(juce::jmax(2, columns())); }
// How tall one half step is.
float semitoneH() const { const auto r = range(); return (rollArea().getHeight() - 26.0f) / static_cast<float>(r.high - r.low + 1); }
// How high a note stands.
float noteY(int note) const { return rollArea().getBottom() - 4.0f - semitoneH() * (static_cast<float>(note - range().low) + 0.5f); }
// Where a voice is drawn.
juce::Point<float> dotAt(int column, int voice) const
{
    const int b = blockOf(column);
    if (!juce::isPositiveAndBelow(b, static_cast<int>(voices.size()))) return {};
    int note = voices[static_cast<size_t>(b)].notes[static_cast<size_t>(voice)];
    if (drag.kind == Drag::dot && drag.moved && !drag.tying && blockOf(drag.index) == b && drag.voice == voice) note = drag.note;
    return { columnX(column), noteY(note) };
}
// The voice under the mouse.
Spot dotNear(juce::Point<float> p, float reach = 11.0f) const
{
    Spot best; float nearest = reach;
    for (int c = 0; c < columns(); ++c)
    {
        const int b = blockOf(c);
        if (!juce::isPositiveAndBelow(b, static_cast<int>(voices.size()))) continue;
        for (int v = 0; v < voices[static_cast<size_t>(b)].count; ++v)
            if (const float d = dotAt(c, v).getDistanceFrom(p); d < nearest) { nearest = d; best = { Spot::dot, c, v, chordAt(b) }; }
    }
    return best;
}
// How far a rope hangs down.
static float ropeSag(juce::Point<float> a, juce::Point<float> b) { return 6.0f + std::abs(b.x - a.x) * 0.06f; }
// What is under the mouse?
Spot voicesSpot(juce::Point<float> p) const
{
    if (voicesSide == 0) { for (int i = 0; i < static_cast<int>(ways.size()) && i < 12; ++i) if (wayBounds(i).contains(p)) return { Spot::row, i, -1, {} }; }
    else if (const int i = shapeAt(p); i >= 0) return { Spot::pick, i, -1, chordAt(selected) };
    if (explaining) return {};
    for (int k = 0; k < 2 && !voices.empty(); ++k) if (const int b = pictured(k); b >= 0 && pictureBounds(k).contains(p)) return { Spot::shape, b, k, chordAt(b) };
    if (stringed())
        if (const int part = PnordeDiagramView::TuningBar::in(tuningArea(), PnordeVoiceLeading::instrumentOf(result.performer)).at(p); part > 0) return { part == 1 ? Spot::tuningBox : Spot::capoBox, part, -1, {} };
    if (!rollArea().contains(p)) return {};
    if (const auto dot = dotNear(p); dot.kind != Spot::none) return dot;
    for (int c = 0; c + 1 < columns(); ++c)
        for (const auto& [a, b] : prog.blocks[static_cast<size_t>(blockOf(c))].joins)
        {
            if (!ropeFits(blockOf(c), a, b)) continue;
            const auto from = dotAt(c, a), to = dotAt(c + 1, b);
            const float sag = ropeSag(from, to), dx = to.x - from.x;
            for (int k = 1; k < 16; ++k)
            {
                const float t = static_cast<float>(k) / 16.0f, u = 1.0f - t;
                const juce::Point<float> at(u * u * u * from.x + 3 * u * u * t * (from.x + dx * 0.32f) + 3 * u * t * t * (to.x - dx * 0.32f) + t * t * t * to.x,
                                            u * u * u * from.y + 3 * u * u * t * (from.y + sag) + 3 * u * t * t * (to.y + sag) + t * t * t * to.y);
                if (at.getDistanceFrom(p) < 7.0f) return { Spot::rope, blockOf(c), a, {} };
            }
        }
    return {};
}
// May these two voices be tied together?
bool ropeFits(int block, int a, int b) const
{
    const int n = prog.next(block);
    return n >= 0 && n < static_cast<int>(voices.size()) && a < voices[static_cast<size_t>(block)].count && b < voices[static_cast<size_t>(n)].count;
}
// The tooltip for it.
juce::String voicesTip(const Spot& s) const
{
    if (s.kind == Spot::row) return juce::String(ways[static_cast<size_t>(s.index)].name) + ": " + ways[static_cast<size_t>(s.index)].say;
    if (s.kind == Spot::rope) return "Click to cut this rope.";
    if (s.kind == Spot::tuningBox) return "How the strings are tuned. Every shape adapts.";
    if (s.kind == Spot::capoBox) return "Put a capo on a fret.";
    if (s.kind != Spot::dot) return {};
    const auto& v = voices[static_cast<size_t>(blockOf(s.index))];
    const int note = v.notes[static_cast<size_t>(s.voice)];
    static const char* jobs[] { "the root: it names the chord", "the third: bright or dark", "the fifth: makes it solid", "the seventh / sixth: makes it move", "a colour note" };
    return noteOf(s.chord, note) + "  =  " + PnordeTheory::degreeName(s.chord, note) + " of " + nameOf(s.chord) + ", " + jobs[PnordeTheory::partOf(s.chord, note)]
         + "\nDrag up or down: another note. Drag to a dot of the next chord: tie a rope, and it slides there. Right-click for more.";
}
// A note of a chord with its octave.
juce::String noteOf(const Chord& c, int note) const { return spelled(c, note) + juce::String(note / 12 - 1); }      // "G#4"
// A note without a chord around it.
juce::String noteName(int note, bool octave) const { return rootText(PnordeTheory::pc(note)) + (octave ? juce::String(note / 12 - 1) : juce::String()); }

// v0.23.1: changes notes of one chord by hand and reads what it is called then (PnordeChordArrows::reread()).
template <typename Change> void renotes(int block, Change&& change)
{
    const auto was = prog.blocks[static_cast<size_t>(block)].chord; const auto before = voices[static_cast<size_t>(block)];
    bool exact = true;
    edit([&]
    {
        keepNotes(); change();
        auto& b = prog.blocks[static_cast<size_t>(block)];
        b.chord = PnordeChordArrows::reread(was, before.notes.data(), before.count, b.notes.data(), b.count, &exact);
    });
    const auto now = chordAt(block);
    if (now != was) say(nameOf(was) + " is " + nameOf(now) + " now.   " + sideNameOf(now) + (fits(now) ? "" : "  (outside your key)") + (exact ? "" : "   There is no exact name for these notes, this is the nearest."));
    else if (!exact) say("There is no exact name for these notes. The nearest is still " + nameOf(now) + ".");
}

// ---- changing it ---------------------------------------------------------------------------------
void keepNotes()
{
    for (int i = 0; i < prog.size() && i < static_cast<int>(voices.size()); ++i)
    { auto& b = prog.blocks[static_cast<size_t>(i)]; b.notes = voices[static_cast<size_t>(i)].notes; b.count = voices[static_cast<size_t>(i)].count; }
    mine = true; keptFor.clear();
}
// Use one of the ready-made ways.
void takeWay(int i)
{
    if (!juce::isPositiveAndBelow(i, static_cast<int>(ways.size()))) return;
    explaining = false;
    if (mine && i == 0) { refreshVoicesPage(); repaint(); return; }          // YOUR OWN is already on
    const juce::String name = ways[static_cast<size_t>(i)].name;
    edit([&] { way = name == genreWay ? juce::String() : name; mine = false; for (auto& b : prog.blocks) if (!b.hand) b.count = 0; });
    hearBlock(selected);
}
// NEXT WAY.
void nextWay() { if (!ways.empty()) takeWay((chosenWay + 1) % static_cast<int>(ways.size()) == 0 && mine ? 1 : (chosenWay + 1) % static_cast<int>(ways.size())); }
// Without MPE only parallel moves glide, other ropes play the notes on the way. Says so.
void tellAboutBending()
{
    const bool any = std::any_of(prog.blocks.begin(), prog.blocks.end(), [](const auto& b) { return !b.joins.empty(); });
    if (any && glidesFreely && !glidesFreely()) say("Ropes glide when every voice of a chord moves by the same amount. For single voices set OUT = MPE (footer); without it PNORDE plays the notes on the way.");
}
// A click: pick up a dot, start a rope, open a menu.
void voicesDown(const Spot& s, const juce::MouseEvent& e)
{
    if (s.kind == Spot::row) takeWay(s.index);
    else if (s.kind == Spot::pick) takeShape(s.index);
    else if (s.kind == Spot::shape) hearBlock(s.index);
    else if (s.kind == Spot::rope) edit([&] { prog.unjoin(s.index, s.voice); });
    else if (s.kind == Spot::tuningBox || s.kind == Spot::capoBox) tuningMenu(tuningArea(), PnordeVoiceLeading::instrumentOf(result.performer), s.index);
    else if (s.kind == Spot::dot)
    {
        drag.kind = Drag::dot; drag.index = s.index; drag.voice = s.voice; drag.from = e.position;
        drag.note = voices[static_cast<size_t>(blockOf(s.index))].notes[static_cast<size_t>(s.voice)];
        selected = blockOf(s.index);
    }
    else if (!explaining && rollArea().contains(e.position) && !prog.empty())
    {
        const int c = juce::jlimit(0, columns() - 1, static_cast<int>((e.position.x - rollArea().getX() - 26.0f) / columnW()));
        selected = blockOf(c); refreshChordsPage(); hearBlock(selected);
    }
}
// Tuning and capo.
void tuningMenu(juce::Rectangle<float> area, int instrument, int part)
{
    PnordeDiagramView::showTuningMenu(*this, PnordeDiagramView::TuningBar::in(area, instrument), part, instrument, setupOf(instrument),
                                      [this, instrument](int setup) { if (onStringSetup) onStringSetup(instrument, setup); changed(); });
}
// The dot follows the mouse, up and down.
void dragVoice(const juce::MouseEvent& e)
{
    const float dx = std::abs(e.position.x - drag.from.x);
    drag.tying = dx > juce::jmax(16.0f, columnW() * 0.28f);
    if (drag.tying) { liveBlock = -1; return; }
    const auto& v = voices[static_cast<size_t>(blockOf(drag.index))];
    const int start = v.notes[static_cast<size_t>(drag.voice)];
    // Voices never cross: a note stays between its neighbours.
    const int low = drag.voice > 0 ? v.notes[static_cast<size_t>(drag.voice - 1)] + 1 : 21, high = drag.voice + 1 < v.count ? v.notes[static_cast<size_t>(drag.voice + 1)] - 1 : 108;
    const int wanted = juce::jlimit(low, juce::jmax(low, high), start - juce::roundToInt((e.position.y - drag.from.y) / juce::jmax(3.0f, semitoneH())));
    const int block = blockOf(drag.index);
    if (wanted == drag.note && liveBlock == block) return;
    const bool moved = wanted != drag.note;
    drag.note = wanted;
    auto heard = v; heard.notes[static_cast<size_t>(drag.voice)] = wanted;
    liveChord = PnordeChordArrows::reread(prog.blocks[static_cast<size_t>(block)].chord, v.notes.data(), v.count, heard.notes.data(), heard.count); liveBlock = block;
    if (!moved) return;
    hearVoicing(heard, 0.5);
}
// The rope or the dot was let go.
void dropVoice(const Drag& d, const juce::MouseEvent& e)
{
    const int block = blockOf(d.index);
    liveBlock = -1;
    if (!d.moved) { refreshChordsPage(); hearBlock(block); return; }
    if (!d.tying)
    {
        if (d.note == voices[static_cast<size_t>(block)].notes[static_cast<size_t>(d.voice)]) return;
        renotes(block, [&] { auto& b = prog.blocks[static_cast<size_t>(block)]; b.notes[static_cast<size_t>(d.voice)] = d.note; b.hand = true; });
        hearBlock(block);
        return;
    }
    const auto to = dotNear(e.position, 16.0f);
    if (to.kind != Spot::dot || std::abs(to.index - d.index) != 1) { say("A rope goes to a dot of the chord right before or after."); return; }
    const bool forward = to.index > d.index;
    const int from = forward ? block : blockOf(to.index), a = forward ? d.voice : to.voice, b = forward ? to.voice : d.voice;
    const int semis = voices[static_cast<size_t>(prog.next(from))].notes[static_cast<size_t>(b)] - voices[static_cast<size_t>(from)].notes[static_cast<size_t>(a)];
    if (std::abs(semis) > PnordeVoiceLeading::farthestSlide) { say("That is more than an octave: too far for one slide."); return; }
    edit([&] { keepNotes(); prog.join(from, a, b); });
    tellAboutBending();
}
// Double-click: a new note for this chord.
void addNoteAt(juce::Point<float> p)
{
    if (explaining || !rollArea().contains(p) || prog.empty() || dotNear(p).kind != Spot::none) return;
    const int c = juce::jlimit(0, columns() - 1, static_cast<int>((p.x - rollArea().getX() - 26.0f) / columnW()));
    const int note = range().low + static_cast<int>(std::floor((rollArea().getBottom() - 4.0f - p.y) / semitoneH()));
    const int block = blockOf(c);
    renotes(block, [&] { prog.addNote(block, note); selected = block; });
    hearBlock(block);
}
// Right-click: octave up or down, remove the note, cut the rope.
void voicesMenu(const Spot& s, juce::Point<float> at)
{
    if (s.kind != Spot::dot) { addNoteAt(at); return; }
    const int block = blockOf(s.index), voice = s.voice, note = voices[static_cast<size_t>(block)].notes[static_cast<size_t>(voice)];
    const int before = prog.size() > 1 ? (block > 0 ? block - 1 : prog.size() - 1) : -1;
    const auto& out = prog.blocks[static_cast<size_t>(block)].joins;
    const bool roped = std::any_of(out.begin(), out.end(), [&](const auto& j) { return j.first == voice; })
        || (before >= 0 && std::any_of(prog.blocks[static_cast<size_t>(before)].joins.begin(), prog.blocks[static_cast<size_t>(before)].joins.end(), [&](const auto& j) { return j.second == voice; }));
    juce::PopupMenu menu;
    menu.addSectionHeader(noteOf(s.chord, note) + "  =  " + PnordeTheory::degreeName(s.chord, note) + " of " + nameOf(s.chord));
    menu.addItem(1, "Octave up", note + 12 <= 108); menu.addItem(2, "Octave down", note - 12 >= 21);
    menu.addItem(3, "Remove this note", voices[static_cast<size_t>(block)].count > 2);
    menu.addItem(4, "Cut its rope", roped);
    juce::Component::SafePointer<PnordeComposerPanel> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(), [safe, block, voice, note, before](int id)
    {
        if (safe == nullptr || id == 0 || !safe->prog.has(block)) return;
        auto& p = *safe;
        p.renotes(block, [&]
        {
            if (id == 4)
            {
                p.prog.unjoin(block, voice);
                if (before >= 0) { auto& j = p.prog.blocks[static_cast<size_t>(before)].joins; j.erase(std::remove_if(j.begin(), j.end(), [&](const auto& x) { return x.second == voice; }), j.end()); }
            }
            else if (id == 3) p.prog.removeNote(block, voice);
            else if (p.prog.addNote(block, id == 1 ? note + 12 : note - 12)) p.prog.removeNote(block, id == 1 ? voice : voice + 1);
        });
        p.hearBlock(block);
    });
}
// The SHAPE menu: voicings this player can do.
void refillVoicings()
{
    const int keep = voicingSelect.getSelectedId(), g = genreNow(), chosen = juce::jmax(0, performer.getSelectedId() - 1);
    const int who = chosen >= PnordeBand::guitar && chosen < PnordeBand::performerCount ? chosen : PnordeBand::profile(g).defaultPerformer;
    const int pick = PnordeBand::planFor(g, who).voicing;
    // four strings are four strings: the same shapes serve banjo, mandolin and oud
    const auto shapeName = [who](int kind) { return juce::String(PnordeAdvancedVoicings::name(kind)).replace("Ukulele (4 strings)", who == PnordeBand::ukulele ? "Ukulele (4 strings)" : "4 strings"); };
    voicingSelect.clear(juce::dontSendNotification);
    voicingSelect.addItem(juce::String("SHAPE: style's own (") + shapeName(pick) + ")", 1);
    voicingSelect.addItem("SHAPE: another with every NEW PERFORMANCE", 2);
    voicingSelect.addSeparator();
    bool kept = keep <= 2;
    for (int kind : PnordeBand::voicingChoices(who, pick))
    {
        voicingSelect.addItem(kind == 0 ? juce::String("SHAPE: close together") : "SHAPE: " + shapeName(kind), 100 + kind);
        kept |= keep == 100 + kind;
    }
    voicingSelect.setSelectedId(kept && keep > 0 ? keep : 1, juce::dontSendNotification);
    voicingSelect.setTooltip("Which shape of chord the style starts from. Only shapes that suit this instrument are listed.");
}
// Shows the current values.
void refreshVoicesPage()
{
    rollFirst = juce::jlimit(0, juce::jmax(0, prog.size() - rollMost), rollFirst);
    const bool any = !prog.empty() && !voices.empty();
    naturalSlides.setEnabled(any && prog.size() > 1);
    clearRopes.setEnabled(std::any_of(prog.blocks.begin(), prog.blocks.end(), [](const auto& b) { return !b.joins.empty(); }));
    freeNotes.setEnabled(mine || std::any_of(prog.blocks.begin(), prog.blocks.end(), [](const auto& b) { return b.hand; }));
    rollLeft.setVisible(page == voicesPage && prog.size() > rollMost); rollRight.setVisible(page == voicesPage && prog.size() > rollMost);
    rollLeft.setEnabled(rollFirst > 0); rollRight.setEnabled(rollFirst + rollMost < prog.size());
    for (juce::Component* c : std::initializer_list<juce::Component*> { &voiceLeading, &voicingSelect, &naturalSlides, &clearRopes }) c->setVisible(page == voicesPage && voicesSide == 0 && inView(c, voicesPage));
    refreshShapes();
    if (page == voicesPage) placeVoicesPage();           // another player: the neck needs room
}

// ---- drawing it --------------------------------------------------------------------------------------
void paintVoicesPage(juce::Graphics& g)
{
    if (voicesSide == 0) paintWays(g); else paintShapes(g);
    if (explaining) { paintExplanation(g); return; }
    if (voices.empty()) return;
    paintRoll(g);
    if (stringed()) { paintTab(g, { 262.0f, 486.0f, 462.0f, 126.0f }); paintGrips(g); }
    else paintKeyboards(g);
}
// WHOLE SONG: the ways through all chords.
void paintWays(juce::Graphics& g)
{
    static const char* effort[3] { "EASY", "MEDIUM", "HARD" };
    const juce::Colour effortColour[3] { palette.teal, palette.amber, palette.coral };
    if (ways.empty())
    {
        g.setColour(palette.ink.withAlpha(0.8f)); g.setFont(font(12));
        PnordeText::fitted(g, prog.empty() ? "Add chords on page 1 first." : overLaneNow() ? "The melody uses your CHORD lane." : "VOICE LEADING is off (MORE TOOLS): each chord stands on its own. Switch it on to see other ways through the chords.",
                           28, static_cast<int>(waysTop()) + 8, 222, 80, juce::Justification::topLeft, 5);
    }
    for (int i = 0; i < static_cast<int>(ways.size()) && i < 12; ++i)
    {
        const auto& w = ways[static_cast<size_t>(i)];
        const auto r = wayBounds(i);
        const bool on = i == chosenWay, hot = hover.kind == Spot::row && hover.index == i;
        const auto body = over(palette.teal, on ? 0.50f : hot ? 0.28f : 0.10f);
        g.setColour(body); g.fillRect(r);
        g.setColour(palette.teal.withAlpha(0.45f)); g.fillRect(r.getX(), r.getBottom() - 3.0f, r.getWidth() * static_cast<float>(w.smooth) / 100.0f, 3.0f);
        if (on) { g.setColour(palette.ink); g.drawRect(r, 1.6f); }
        const auto line = r.toNearestInt().withHeight(18);
        g.setColour(PnordeStyle::readableOn(body, palette.ink)); g.setFont(font(11.5f, true));
        PnordeText::fitted(g, w.name, line.withTrimmedLeft(6).withTrimmedRight(74), juce::Justification::centredLeft, 1, 0.6f);
        if (on)
        {
            g.setFont(font(10.5f));
            PnordeText::fitted(g, w.say, line.translated(0, 15).withTrimmedLeft(6).withTrimmedRight(4), juce::Justification::centredLeft, 1, 0.7f);
        }
        g.setFont(font(11));
        PnordeText::draw(g, juce::String(w.smooth) + "%", line.withTrimmedRight(22).withLeft(line.getRight() - 62), juce::Justification::centredRight);
        const auto badge = line.withLeft(line.getRight() - 18).toFloat().withSizeKeepingCentre(9.0f, 9.0f);
        g.setColour(effortColour[juce::jlimit(0, 2, w.hardest)]); g.fillEllipse(badge);
    }
    if (!ways.empty())
    {   // the legend sits under the last row
        const float y = wayBounds(juce::jmin(12, static_cast<int>(ways.size()))).getY();
        if (y < (more(voicesPage) ? 542.0f : 566.0f))
        {
            float x = 30.0f;
            g.setFont(font(10));
            for (int i = 0; i < 3; ++i)
            {
                g.setColour(effortColour[i]); g.fillEllipse(x, y + 4.0f, 7.0f, 7.0f);
                g.setColour(palette.ink.withAlpha(0.85f)); PnordeText::draw(g, effort[i], juce::Rectangle<float>(x + 10.0f, y, 50.0f, 15.0f), juce::Justification::centredLeft);
                x += 56.0f;
            }
            PnordeText::draw(g, "% smooth", juce::Rectangle<float>(190.0f, y, 60.0f, 15.0f), juce::Justification::centredRight);
        }
    }
}
// The two pictures: the selected chord and the one after it. Rest the mouse on one: it gets big.
int pictured(int k) const { const int here = juce::jlimit(0, juce::jmax(0, prog.size() - 1), selected), b = k == 0 ? here : prog.next(here); return b >= 0 && b < static_cast<int>(voices.size()) ? b : -1; }
// Where the two hand pictures stand: this chord (0) and the next one (1).
juce::Rectangle<float> pictureBounds(int k) const
{ return stringed() ? juce::Rectangle<float>(734.0f, 230.0f + 192.0f * static_cast<float>(k), 160.0f, 190.0f) : juce::Rectangle<float>(262.0f + 320.0f * static_cast<float>(k), 504.0f, 312.0f, 108.0f); }
// The dots and the ropes.
void paintRoll(juce::Graphics& g)
{
    const auto area = rollArea();
    const int here = juce::jlimit(0, prog.size() - 1, selected), next = prog.next(here);
    // what happens between the selected chord and the next one
    g.setColour(palette.ink); g.setFont(font(12, true));
    juce::String line;
    if (next >= 0 && next < static_cast<int>(voices.size()))
    {
        const auto e = PnordeVoiceLeading::edge(voices[static_cast<size_t>(here)], voices[static_cast<size_t>(next)]);
        static const char* rating[3] { "SMOOTH", "FINE", "A JUMP" };
        const auto step = [](int n) { return n == 0 ? juce::String("stays") : juce::String(std::abs(n)) + (n > 0 ? " up" : " down"); };
        line = nameOf(chordAt(here)) + "  to  " + nameOf(chordAt(next)) + ":   " + rating[PnordeVoiceLeading::rate(e, voices[static_cast<size_t>(here)].strings)] + "    " + juce::String(e.held) + (e.held == 1 ? " note stays" : " notes stay")
             + "    bass " + step(e.bass) + "    top " + step(e.top);
    }
    PnordeText::fitted(g, line, int(area.getX()), 206, int(area.getWidth()) - (rollLeft.isVisible() ? 62 : 0), 20, juce::Justification::centredLeft, 1, 0.6f);
    g.setColour(palette.middle.withAlpha(0.26f)); g.fillRect(area);
    const auto reach = range();
    const int scale = keyNotes();
    for (int n = reach.low; n <= reach.high; ++n)
    {   // the notes of your key as faint stripes, every C named
        const float y = noteY(n), h = semitoneH();
        if (scale >> PnordeTheory::pc(n) & 1) { g.setColour(palette.ink.withAlpha(PnordeTheory::pc(n) == keyNow ? 0.13f : 0.045f)); g.fillRect(area.getX() + 26.0f, y - h * 0.5f, area.getWidth() - 26.0f, h); }
        if (PnordeTheory::pc(n) == keyNow) { g.setColour(palette.ink.withAlpha(0.75f)); g.setFont(font(10)); PnordeText::draw(g, noteName(n, true), juce::Rectangle<float>(area.getX() + 1.0f, y - 7.0f, 26.0f, 14.0f), juce::Justification::centred); }
    }
    const float w = columnW();
    for (int c = 0; c < columns(); ++c)
    {
        const int b = blockOf(c);
        const float x = columnX(c);
        const bool back = c == rollCount(), lit = b == playingBlock && !back;
        if ((b == here && !back) || lit) { g.setColour((lit ? palette.amber : palette.teal).withAlpha(0.20f)); g.fillRect(x - w * 0.5f, area.getY(), w, area.getHeight()); }
        g.setColour(palette.ink.withAlpha(back ? 0.6f : 1.0f)); g.setFont(font(12.5f, true));
        PnordeText::fitted(g, nameOf(chordAt(b)), juce::Rectangle<float>(x - w * 0.5f + 1.0f, area.getY() + 2.0f, w - 2.0f, 16.0f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
    }
    // how the voices move on: thin lines; ropes on top
    for (int c = 0; c + 1 < columns(); ++c)
    {
        const int b = blockOf(c), n = blockOf(c + 1);
        const auto& from = voices[static_cast<size_t>(b)]; const auto& to = voices[static_cast<size_t>(n)];
        for (const auto& [v, u] : PnordeVoiceLeading::pairs(from, to))
        {
            const int by = std::abs(from.notes[static_cast<size_t>(v)] - to.notes[static_cast<size_t>(u)]);
            const auto [colour, thick] = walk(by);
            g.setColour(colour); g.drawLine({ dotAt(c, v), dotAt(c + 1, u) }, thick);
        }
    }
    for (int c = 0; c + 1 < columns(); ++c)
        for (const auto& [a, b] : prog.blocks[static_cast<size_t>(blockOf(c))].joins)
        {
            if (!ropeFits(blockOf(c), a, b)) continue;
            const auto from = dotAt(c, a), to = dotAt(c + 1, b);
            const bool hot = hover.kind == Spot::rope && hover.index == blockOf(c) && hover.voice == a;
            paintRope(g, from, to, hot ? palette.coral : palette.amber, true, ropeSag(from, to));
        }
    if (drag.kind == Drag::dot && drag.tying) { const auto from = dotAt(drag.index, drag.voice); paintRope(g, from, drag.at, palette.amber, true, ropeSag(from, drag.at)); }
    const auto target = drag.kind == Drag::dot && drag.tying ? dotNear(drag.at, 16.0f) : Spot {};
    const float r = juce::jlimit(7.0f, 10.5f, juce::jmin(w * 0.24f, semitoneH() * 1.25f));
    for (int c = 0; c < columns(); ++c)
    {
        const int b = blockOf(c);
        const auto& v = voices[static_cast<size_t>(b)];
        for (int k = 0; k < v.count; ++k)
        {
            const auto at = dotAt(c, k);
            const bool dragged = drag.kind == Drag::dot && drag.moved && !drag.tying && blockOf(drag.index) == b && drag.voice == k;
            const int note = dragged ? drag.note : v.notes[static_cast<size_t>(k)];
            const auto colour = noteColour(chordAt(b), note);
            const bool hot = (hover.kind == Spot::dot && hover.index == c && hover.voice == k) || dragged || (target.kind == Spot::dot && target.index == c && target.voice == k);
            const auto dot = juce::Rectangle<float>(r * 2.0f, r * 2.0f).withCentre(at);
            if (hot) { g.setColour(palette.ink.withAlpha(0.35f)); g.fillEllipse(dot.expanded(4.0f)); }
            g.setColour(c == rollCount() ? over(colour, 0.6f) : colour); g.fillEllipse(dot);
            g.setColour(PnordeStyle::readableOn(colour, palette.ink)); g.setFont(font(juce::jmin(10.5f, r * 1.12f), true));
            PnordeText::draw(g, spelled(chordAt(b), note), dot.expanded(3.0f, 0.0f).toNearestInt(), juce::Justification::centred);
        }
    }
    static const char* jobs[5] { "root", "3rd", "5th", "7th / 6th", "colour" };
    float x = area.getX() + 30.0f;
    g.setFont(font(10));
    if (PnordeAccess::now().letters)                     // v0.23.1: the colours tell the letter
        for (int i = 0; i < 7; ++i, x += 27.0f)
        {
            g.setColour(PnordeAccess::letterColour(i, palette.paper.getPerceivedBrightness() < 0.5f)); g.fillEllipse(x, area.getBottom() - 11.0f, 7.0f, 7.0f);
            g.setColour(palette.ink.withAlpha(0.8f)); PnordeText::draw(g, juce::String::charToString(static_cast<juce::juce_wchar>("CDEFGAB"[i])), juce::Rectangle<float>(x + 10.0f, area.getBottom() - 15.0f, 14.0f, 14.0f), juce::Justification::centredLeft);
        }
    else for (int i = 0; i < 5; ++i)
    {
        g.setColour(partColour(i)); g.fillEllipse(x, area.getBottom() - 11.0f, 7.0f, 7.0f);
        g.setColour(palette.ink.withAlpha(0.8f)); PnordeText::draw(g, jobs[i], juce::Rectangle<float>(x + 10.0f, area.getBottom() - 15.0f, 60.0f, 14.0f), juce::Justification::centredLeft);
        x += widthOf(font(10), jobs[i]) + 22.0f;
    }
    // and what the lines mean, on the right
    static const std::pair<int, const char*> lines[] { { 7, "jump" }, { 1, "step" }, { 0, "stays" } };
    x = area.getRight() - 6.0f;
    for (const auto& [by, words] : lines)
    {
        const float wide = widthOf(font(10), words);
        x -= wide;
        g.setColour(palette.ink.withAlpha(0.8f)); PnordeText::draw(g, words, juce::Rectangle<float>(x, area.getBottom() - 15.0f, wide + 4.0f, 14.0f), juce::Justification::centredLeft);
        const auto [colour, thick] = walk(by);
        g.setColour(colour); g.drawLine(x - 20.0f, area.getBottom() - 7.5f, x - 4.0f, area.getBottom() - 7.5f, thick);
        x -= 30.0f;
    }
}
// The notes of the key, for the lines in the background.
int keyNotes() const { return PnordeTheory::scaleNotes(keyNow, scaleNow()); }
// String players: one line per string, the fret under every chord, "/" and "\" for ropes.
void paintTab(juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour(palette.middle.withAlpha(0.26f)); g.fillRect(area);
    const auto neck = PnordeChordDiagram::neck(PnordeVoiceLeading::instrumentOf(result.performer), setupOf(PnordeVoiceLeading::instrumentOf(result.performer)));
    const int strings = neck.strings;
    if (strings < 2) return;
    const float gap = juce::jmin(20.0f, (area.getHeight() - 24.0f) / static_cast<float>(strings - 1));
    const float base = area.getCentreY() + gap * static_cast<float>(strings - 1) * 0.5f;
    const auto stringY = [&](int s) { return base - gap * static_cast<float>(s); };
    for (int s = 0; s < strings; ++s)
    {
        g.setColour(palette.ink.withAlpha(0.35f)); g.fillRect(area.getX() + 26.0f, stringY(s) - 0.4f, area.getWidth() - 30.0f, 0.9f);
        g.setColour(PnordeStyle::readableOn(palette.paper, palette.coral)); g.setFont(font(12, true));
        PnordeText::draw(g, neck.name[static_cast<size_t>(s)], juce::Rectangle<float>(area.getX() + 2.0f, stringY(s) - 8.0f, 22.0f, 16.0f), juce::Justification::centred);
    }
    const auto stringOf = [&](const Voicing& v, int voice) { if (v.strings && v.board.valid) for (int s = 0; s < strings; ++s) if (v.board.note(s) == v.notes[static_cast<size_t>(voice)]) return s; return -1; };
    for (int c = 0; c + 1 < columns(); ++c)
        for (const auto& [a, b] : prog.blocks[static_cast<size_t>(blockOf(c))].joins)
        {
            if (!ropeFits(blockOf(c), a, b)) continue;
            const int s = stringOf(voices[static_cast<size_t>(blockOf(c))], a), t = stringOf(voices[static_cast<size_t>(blockOf(c + 1))], b);
            if (s < 0 || t < 0) continue;
            g.setColour(palette.amber); g.drawLine(columnX(c) + 11.0f, stringY(s), columnX(c + 1) - 11.0f, stringY(t), 2.4f);
        }
    for (int c = 0; c < columns(); ++c)
    {
        const auto& v = voices[static_cast<size_t>(blockOf(c))];
        const float x = columnX(c);
        if (blockOf(c) == selected && c < rollCount()) { g.setColour(palette.teal.withAlpha(0.18f)); g.fillRect(x - columnW() * 0.5f, area.getY(), columnW(), area.getHeight()); }
        for (int s = 0; s < strings; ++s)
        {
            const int f = v.strings && v.board.valid ? v.board.fret[static_cast<size_t>(s)] : -1;
            const juce::Rectangle<float> at(x - 9.0f, stringY(s) - 8.0f, 18.0f, 16.0f);
            if (f >= 0) { g.setColour(palette.paper); g.fillRect(at.reduced(f > 9 ? 0.0f : 3.0f, 1.0f)); }
            g.setColour(palette.ink.withAlpha(c == rollCount() ? 0.55f : f < 0 ? 0.35f : 1.0f)); g.setFont(PnordeFonts::mono(f < 0 ? 10.0f : 13.0f, f >= 0));
            PnordeText::draw(g, f < 0 ? juce::String("x") : juce::String(f), at.expanded(3.0f, 2.0f).toNearestInt(), juce::Justification::centred);
        }
    }
}
// String players: how the hand holds the selected chord and the next one.
void paintGrips(juce::Graphics& g)
{
    const int instrument = PnordeVoiceLeading::instrumentOf(result.performer);
    PnordeDiagramView::paintTuningBar(g, PnordeDiagramView::TuningBar::in(tuningArea(), instrument), instrument, setupOf(instrument), diagramLook());
    for (int k = 0; k < 2; ++k)
    {
        const int b = pictured(k);
        if (b < 0) continue;
        const auto box = pictureBounds(k);
        g.setColour(palette.middle.withAlpha(k == 0 ? 0.34f : 0.18f)); g.fillRect(box);
        if (hover.kind == Spot::shape && hover.voice == k) { g.setColour(palette.amber); g.drawRect(box, 1.4f); }
        g.setColour(palette.ink.withAlpha(k == 0 ? 1.0f : 0.8f)); g.setFont(font(15, true));
        PnordeText::fitted(g, (k == 0 ? juce::String() : juce::String("then  ")) + nameOf(chordAt(b)), box.toNearestInt().withHeight(22), juce::Justification::centred, 1, 0.6f);
        const auto& v = voices[static_cast<size_t>(b)];
        const auto letters = namesOf(chordAt(b));
        if (v.strings && v.board.valid)
        {
            const bool nearest = PnordeDiagramView::onlyNear(v.board);                                // v0.20.0: say it when it is not exactly what sounds
            PnordeDiagramView::fretboard(g, box.withTrimmedTop(22.0f).withTrimmedBottom(nearest ? 13.0f : 0.0f).reduced(6.0f, 1.0f), v.board, diagramLook(), 1.0f, nullptr, &letters);
            if (nearest) { g.setColour(palette.ink.withAlpha(0.8f)); g.setFont(font(10.5f)); PnordeText::fitted(g, "nearest shape", box.toNearestInt().removeFromBottom(14), juce::Justification::centred, 1, 0.6f); }
        }
        else { g.setFont(font(11)); PnordeText::fitted(g, "no shape in this tuning: played as notes", box.reduced(12.0f).toNearestInt(), juce::Justification::centred, 3); }
    }
}
// This chord and the next one on a keyboard.
void paintKeyboards(juce::Graphics& g)
{
    for (int k = 0; k < 2; ++k)
    {
        const int b = pictured(k);
        if (b < 0) continue;
        const auto box = pictureBounds(k);
        g.setColour(palette.ink.withAlpha(k == 0 ? 1.0f : 0.8f)); g.setFont(font(13, true));
        PnordeText::fitted(g, (k == 0 ? juce::String() : juce::String("then  ")) + nameOf(chordAt(b)), box.toNearestInt().withHeight(18), juce::Justification::centredLeft, 1, 0.6f);
        const auto& v = voices[static_cast<size_t>(b)];
        const auto letters = namesOf(chordAt(b));
        PnordeDiagramView::keyboard(g, box.withTrimmedTop(19.0f), v.notes.data(), v.count, diagramLook(), result.performer == PnordeBand::piano || result.performer == PnordeBand::keys, 1.0f, nullptr, &letters);
    }
}
