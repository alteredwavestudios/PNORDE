// ============================================================================
// PnordeComposerShapes.inl - v0.13.0 COMPOSITION, page 2: THIS CHORD, WHAT IS THIS?
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   THIS CHORD      every shape and inversion of the selected chord that this player can
//                   hold, as small pictures. The bar on the left of a picture says how well
//                   the shape joins the chords around it: teal = smooth, amber = fine,
//                   coral = a jump. The best fitting one stands first. Rest the mouse on one
//                   for the big picture, click it to use it.
//     LOWEST NOTE   only the shapes with this note at the bottom (= an inversion)
//     LOWER HIGHER  the next shape down or up
//     OTHERS FOLLOW the other chords are led smoothly around the one you shaped
//   WHAT IS THIS?   voice leading in a few words, with your own first chords to look at and to
//                   hear: each one on its own, and led from one to the next.
//
// HOW IT WORKS
//   PnordeVoiceLeading::shapes() makes the list, sorted. It is made again when the chord, its
//   neighbours or the player change (shapesKey). Choosing one = keepNotes() + new notes for
//   this block (Block::hand, so other ways leave it alone).
//
// HOW TO CHANGE IT
//   size of the pictures     shapeSize()
//   the order of the list    `price` in PnordeVoiceLeading::judge()
//   the names of the shapes  PnordeVoiceLeading::shapeName()
//   the explanation          paintExplanation()
// ============================================================================
juce::TextButton whatIsThis, gotIt, lowerShape, higherShape, othersFollow;
std::array<juce::TextButton, 8> lowestNote;              // ANY, then the notes of the chord
std::array<juce::TextButton, 2> exampleHear;
juce::ScrollBar shapesBar { true };
// Tells the list when its scroll bar is moved.
struct ShapesScrolled final : juce::ScrollBar::Listener
{ std::function<void(double)> moved; void scrollBarMoved(juce::ScrollBar*, double to) override { if (moved) moved(to); } } shapesScrolled;

std::vector<PnordeVoiceLeading::Shape> shapesAll, shapeList;       // every shape / the ones shown
std::string shapesKey;                                   // what the list was made for
int lowestWanted = -1;                                   // the note at the bottom (0..11), -1 = any
int shapeOctave = 4, shapeOctaves = 2;                   // the range all key pictures share
float shapesTop = 0.0f;                                  // how far the list is scrolled
bool explaining = false;
std::vector<Chord> exampleChords;
std::array<std::vector<Voicing>, 2> examples;            // each on its own / led
int exampleNow = -1;                                     // which of them sounds

// Creates the controls, once.
void makeShapes()
{
    button(voicesPage, whatIsThis, "WHAT IS THIS?", "Voice leading in a few words, shown and played with your own chords.", [this] { explain(!explaining); });
    button(voicesPage, lowerShape, "LOWER", "The next shape down: darker and fuller.", [this] { stepShape(-1); });
    button(voicesPage, higherShape, "HIGHER", "The next shape up: brighter and lighter.", [this] { stepShape(1); });
    button(voicesPage, othersFollow, "LET THE OTHERS FOLLOW", "Lead the other chords smoothly to this one and away from it. Chords you shaped yourself stay as they are.", [this] { followShape(); });
    for (int i = 0; i < static_cast<int>(lowestNote.size()); ++i)
        button(voicesPage, lowestNote[static_cast<size_t>(i)], "ANY", {}, [this, i]
        {
            const auto notes = shapeNotes();
            lowestWanted = i > 0 && i <= static_cast<int>(notes.size()) ? notes[static_cast<size_t>(i - 1)] : -1;
            shapesTop = 0.0f; refreshShapes(); repaint();
        });
    add(voicesPage, shapesBar);
    shapesBar.setAutoHide(false); shapesBar.addListener(&shapesScrolled);
    shapesScrolled.moved = [this](double to) { shapesTop = static_cast<float>(to); repaint(shapesArea().toNearestInt()); };
    for (int k = 0; k < 2; ++k)
        button(voicesPage, exampleHear[static_cast<size_t>(k)], "HEAR", k == 0 ? "Every chord built up from its own root." : "The same chords, every voice takes the shortest way.", [this, k] { hearExample(k); });
    button(voicesPage, gotIt, "GOT IT", "Back to your chords.", [this] { explain(false); });
    tint(gotIt, palette.teal);
}
// Puts them where they belong.
void placeShapes()
{
    if (more(voicesPage) || voicesSide == 1) whatIsThis.setBounds(160, 233, 90, 22); else whatIsThis.setBounds(28, 556, 222, 24);
    const int chips = static_cast<int>(shapeNotes().size()), w = chips > 0 ? juce::jmin(28, 112 / chips) : 28;
    lowestNote[0].setBounds(104, 259, 34, 21);
    for (int i = 1; i < static_cast<int>(lowestNote.size()); ++i) lowestNote[static_cast<size_t>(i)].setBounds(139 + (i - 1) * w, 259, w - 1, 21);
    lowerShape.setBounds(28, 283, 110, 23); higherShape.setBounds(140, 283, 110, 23);
    othersFollow.setBounds(28, 556, 222, 25);
    shapesBar.setBounds(240, static_cast<int>(shapesArea().getY()), 10, static_cast<int>(shapesArea().getHeight()));
    exampleHear[0].setBounds(506, 300, 62, 22); exampleHear[1].setBounds(824, 300, 62, 22);
    gotIt.setBounds(796, 578, 90, 26);
}
// The notes of the selected chord, from its root up.
std::vector<int> shapeNotes() const
{ auto list = prog.has(selected) ? PnordeTheory::listNotes(PnordeTheory::notesOf(chordAt(selected)), chordAt(selected).root) : std::vector<int> {}; if (list.size() > 7) list.resize(7); return list; }
// Where the list of shapes stands.
static juce::Rectangle<float> shapesArea() { return { 28.0f, 310.0f, 210.0f, 228.0f }; }
// Necks: three in a row. Keys: two, or one when the pictures span many octaves.
juce::Point<float> shapeSize() const { return stringed() ? juce::Point<float> { 70.0f, 76.0f } : shapeOctaves <= 3 ? juce::Point<float> { 105.0f, 45.6f } : juce::Point<float> { 210.0f, 45.6f }; }
// How many shapes fit side by side.
int shapesPerRow() const { return juce::jmax(1, static_cast<int>(shapesArea().getWidth() / shapeSize().x + 0.01f)); }
// How tall the whole list is, with the part that is scrolled away.
float shapesHeight() const { const int n = static_cast<int>(shapeList.size()), per = shapesPerRow(); return shapeSize().y * static_cast<float>((n + per - 1) / per); }
// Where one shape stands right now.
juce::Rectangle<float> shapeBounds(int i) const
{
    const auto size = shapeSize(); const auto a = shapesArea(); const int per = shapesPerRow();
    return { a.getX() + size.x * static_cast<float>(i % per), a.getY() + size.y * static_cast<float>(i / per) - shapesTop, size.x - 3.0f, size.y - 3.0f };
}
// The shape under the mouse, -1 = none.
int shapeAt(juce::Point<float> p) const
{
    if (!shapesArea().contains(p)) return -1;
    for (int i = 0; i < static_cast<int>(shapeList.size()); ++i) if (shapeBounds(i).contains(p)) return i;
    return -1;
}
// The mouse wheel over the list. Returns false when it is somewhere else.
bool scrollShapes(juce::Point<float> p, const juce::MouseWheelDetails& wheel)
{
    if (page != voicesPage || voicesSide != 1 || !shapesArea().expanded(14.0f, 0.0f).contains(p)) return false;
    zoom.leave();
    scrollShapesTo(shapesTop - wheel.deltaY * 260.0f);
    return true;
}
// Scrolls the list, but never past its ends.
void scrollShapesTo(float top)
{
    shapesTop = juce::jlimit(0.0f, juce::jmax(0.0f, shapesHeight() - shapesArea().getHeight()), top);
    shapesBar.setCurrentRange(shapesTop, shapesArea().getHeight(), juce::dontSendNotification);
    repaint(shapesArea().toNearestInt());
}

// ---- the list ------------------------------------------------------------------------------------
// WHOLE SONG or THIS CHORD.
void showSide(int side) { voicesSide = juce::jlimit(0, 1, side); setPage(voicesPage); }
// Called after every change: buttons, chips and the list follow the selected chord.
void refreshShapes()
{
    const bool here = page == voicesPage, one = here && voicesSide == 1;
    for (int i = 0; i < 2; ++i)
    {
        sideTabs[static_cast<size_t>(i)].setColour(juce::TextButton::buttonColourId, i == voicesSide ? palette.lavender : palette.middle);
        sideTabs[static_cast<size_t>(i)].setColour(juce::TextButton::textColourOffId, i == voicesSide ? palette.lavender.contrasting(1.0f) : palette.ink);
    }
    if (one) makeShapeList();
    if (here && explaining) makeExamples();
    const auto notes = shapeNotes();
    for (int i = 0; i < static_cast<int>(lowestNote.size()); ++i)
    {
        auto& b = lowestNote[static_cast<size_t>(i)];
        b.setVisible(one && i <= static_cast<int>(notes.size()) && !notes.empty());
        if (i > static_cast<int>(notes.size()) || notes.empty()) continue;
        const int note = i == 0 ? -1 : notes[static_cast<size_t>(i - 1)];
        const auto colour = i == 0 ? palette.teal : noteColour(chordAt(selected), note);
        b.setButtonText(i == 0 ? juce::String("ANY") : spelled(chordAt(selected), note));
        b.setTooltip(i == 0 ? juce::String("Every shape.") : "Only shapes with " + spelled(chordAt(selected), note) + " at the bottom: " + (note == chordAt(selected).root ? "root position, the most solid." : "an inversion. Same notes, other order, lighter feeling."));
        b.setColour(juce::TextButton::buttonColourId, note == lowestWanted ? colour : over(colour, 0.18f));
        b.setColour(juce::TextButton::textColourOffId, PnordeStyle::readableOn(note == lowestWanted ? colour : over(colour, 0.18f), palette.ink));
    }
    for (juce::Component* c : std::initializer_list<juce::Component*> { &lowerShape, &higherShape, &othersFollow, &shapesBar }) c->setVisible(one);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &exampleHear[0], &exampleHear[1], &gotIt }) c->setVisible(here && explaining);
    tint(whatIsThis, explaining ? palette.amber : palette.middle);
    whatIsThis.setColour(juce::TextButton::textColourOffId, explaining ? palette.amber.contrasting(1.0f) : palette.ink);
    if (!one) return;
    const bool any = juce::isPositiveAndBelow(selected, static_cast<int>(voices.size()));
    lowerShape.setEnabled(any && PnordeVoiceLeading::neighbourShape(shapeList, voices[static_cast<size_t>(selected)], -1) >= 0);
    higherShape.setEnabled(any && PnordeVoiceLeading::neighbourShape(shapeList, voices[static_cast<size_t>(selected)], 1) >= 0);
    othersFollow.setEnabled(any && prog.size() > 1);
    shapesBar.setRangeLimits(0.0, juce::jmax(shapesArea().getHeight(), shapesHeight()), juce::dontSendNotification);
    scrollShapesTo(shapesTop);
}
// Makes the list, when something it depends on has changed.
void makeShapeList()
{
    if (!prog.has(selected) || static_cast<int>(voices.size()) != prog.size()) { shapesAll.clear(); shapeList.clear(); shapesKey.clear(); return; }
    const int n = prog.size(), before = n > 1 ? (selected + n - 1) % n : -1, after = n > 1 ? (selected + 1) % n : -1;
    const auto who = player();
    const auto c = chordAt(selected);
    const auto& now = voices[static_cast<size_t>(selected)];
    std::string key = PnordeTheory::romanText(c, 0) + "|" + std::to_string(who.performer) + "," + std::to_string(who.genre) + "," + std::to_string(who.setup) + "," + std::to_string(who.voicing);
    for (int b : { before, after })
    { key += "|"; if (b >= 0) for (int k = 0; k < voices[static_cast<size_t>(b)].count; ++k) key += "," + std::to_string(voices[static_cast<size_t>(b)].notes[static_cast<size_t>(k)]); }
    const auto* a = before >= 0 ? &voices[static_cast<size_t>(before)] : nullptr;
    const auto* z = after >= 0 ? &voices[static_cast<size_t>(after)] : nullptr;
    if (key != shapesKey) { shapesKey = key; shapesAll = PnordeVoiceLeading::shapes(c, who, a, z);
        // v0.15.0: and the shapes of the book that are missing, each at its place in the order
        for (const auto& v : PnordeShapeBook::choices(c, who))
            if (std::none_of(shapesAll.begin(), shapesAll.end(), [&](const auto& s) { return s.voicing.same(v); }))
            {
                const auto made = PnordeVoiceLeading::judge(c, who, v, a, z);
                shapesAll.insert(std::upper_bound(shapesAll.begin(), shapesAll.end(), made, [](const auto& x, const auto& y) { return x.price < y.price; }), made);
            }
    }
    // What sounds now is always in the list, also when you made it yourself. It stays there while
    // you try others, so you can come back to it.
    if (now.count > 0 && std::none_of(shapesAll.begin(), shapesAll.end(), [&](const auto& s) { return s.voicing.same(now); }))
        shapesAll.insert(shapesAll.begin(), PnordeVoiceLeading::judge(c, who, now, a, z));
    if (lowestWanted >= 0 && !(PnordeTheory::notesOf(c) >> lowestWanted & 1)) lowestWanted = -1;
    shapeList.clear();
    int low = 127, high = 0;
    for (const auto& s : shapesAll)
    {
        low = juce::jmin(low, s.voicing.low()); high = juce::jmax(high, s.voicing.top());
        if (lowestWanted < 0 || PnordeTheory::pc(s.voicing.low()) == lowestWanted) shapeList.push_back(s);
    }
    shapeOctave = juce::jlimit(0, 9, low / 12); shapeOctaves = juce::jlimit(1, 8, high / 12 - shapeOctave + 1);
}
// Use this shape for the selected chord.
void takeShape(int i)
{
    if (!prog.has(selected) || !juce::isPositiveAndBelow(i, static_cast<int>(shapeList.size()))) return;
    const auto shape = shapeList[static_cast<size_t>(i)].voicing;          // a copy: edit() makes the list again
    explaining = false;
    edit([&] { keepNotes(); auto& b = prog.blocks[static_cast<size_t>(selected)]; b.notes = shape.notes; b.count = shape.count; b.hand = true; });
    hearBlock(selected);
}
// The one that sounds now, -1 = not shown.
int shapeNow() const
{
    if (juce::isPositiveAndBelow(selected, static_cast<int>(voices.size())))
        for (int i = 0; i < static_cast<int>(shapeList.size()); ++i) if (shapeList[static_cast<size_t>(i)].voicing.same(voices[static_cast<size_t>(selected)])) return i;
    return -1;
}
// LOWER, HIGHER.
void stepShape(int by)
{
    if (!juce::isPositiveAndBelow(selected, static_cast<int>(voices.size()))) return;
    takeShape(PnordeVoiceLeading::neighbourShape(shapeList, voices[static_cast<size_t>(selected)], by));
    showShapeNow();
}
// NEXT SHAPE: down the list, the next best fitting one.
void nextShape() { if (shapeList.empty()) return; takeShape((shapeNow() + 1) % static_cast<int>(shapeList.size())); showShapeNow(); }
// Scrolls until the chosen shape can be seen.
void showShapeNow()
{
    const int i = shapeNow();
    if (i < 0) return;
    const auto r = shapeBounds(i); const auto a = shapesArea();
    if (r.getY() < a.getY()) scrollShapesTo(shapesTop - (a.getY() - r.getY())); else if (r.getBottom() > a.getBottom()) scrollShapesTo(shapesTop + r.getBottom() - a.getBottom());
}
// OTHERS FOLLOW: this chord stays, every chord you did not shape yourself is led around it.
void followShape()
{
    if (!prog.has(selected) || static_cast<int>(voices.size()) != prog.size()) return;
    voiceLeading.setToggleState(true, juce::dontSendNotification);
    explaining = false;
    edit([&]
    {
        auto& here = prog.blocks[static_cast<size_t>(selected)];
        here.notes = voices[static_cast<size_t>(selected)].notes; here.count = voices[static_cast<size_t>(selected)].count; here.hand = true;
        for (auto& b : prog.blocks) if (!b.hand) b.count = 0;
        mine = false; way = PnordeVoiceLeading::tastes().front().name;           // SMOOTHEST
    });
    hearBlock(selected);
}

// ---- drawing the list --------------------------------------------------------------------------------
juce::Colour joinColour(int rating) const { return rating == 0 ? palette.teal : rating == 1 ? palette.amber : palette.coral; }
// Draws the shapes that can be seen.
void paintShapes(juce::Graphics& g)
{
    if (!prog.has(selected) || shapeList.empty())
    {
        g.setColour(palette.ink.withAlpha(0.8f)); g.setFont(font(12));
        PnordeText::fitted(g, prog.empty() ? "Add chords on page 1 first." : overLaneNow() ? "The melody uses your CHORD lane." : "Click a chord in the row above to see its shapes.", 28, 316, 206, 60, juce::Justification::topLeft, 4);
        if (!prog.has(selected)) return;
    }
    g.setColour(PnordeStyle::readableOn(palette.paper, roleColour(chordAt(selected)))); g.setFont(font(17, true));
    PnordeText::fitted(g, nameOf(chordAt(selected)), 28, 233, 76, 22, juce::Justification::centredLeft, 1, 0.5f);
    g.setColour(palette.ink.withAlpha(0.85f)); g.setFont(font(11));
    PnordeText::fitted(g, juce::String(static_cast<int>(shapeList.size())) + (shapeList.size() == 1 ? " shape" : " shapes"), 104, 233, 54, 22, juce::Justification::centredLeft, 1, 0.6f);
    small(g, "LOWEST NOTE", 28, 259, 76, palette.lavender, 21);
    const auto area = shapesArea();
    float x = 30.0f;                                     // what the bars on the left of the pictures mean
    static const char* joins[3] { "joins smoothly", "fine", "a jump" };
    g.setFont(font(10.5f));
    for (int i = 0; i < 3; ++i)
    {
        g.setColour(joinColour(i)); g.fillRect(x, area.getBottom() + 4.0f, 4.0f, 10.0f);
        g.setColour(palette.ink.withAlpha(0.88f)); PnordeText::draw(g, joins[i], juce::Rectangle<float>(x + 8.0f, area.getBottom() + 1.0f, 90.0f, 16.0f), juce::Justification::centredLeft);
        x += widthOf(font(10.5f), joins[i]) + 24.0f;
    }
    juce::Graphics::ScopedSaveState saved(g);
    if (!g.reduceClipRegion(area.toNearestInt())) return;
    const int now = shapeNow();
    const auto c = chordAt(selected);
    const auto colourOf = [&](int midi) { return noteColour(c, midi); };
    for (int i = 0; i < static_cast<int>(shapeList.size()); ++i)
    {
        const auto r = shapeBounds(i);
        if (!r.intersects(area)) continue;
        const auto& s = shapeList[static_cast<size_t>(i)];
        const bool on = i == now, hot = hover.kind == Spot::pick && hover.index == i;
        const auto body = over(palette.middle, on ? 0.75f : hot ? 0.60f : 0.30f);
        g.setColour(body); g.fillRect(r);
        g.setColour(joinColour(s.rating)); g.fillRect(r.withWidth(4.0f));
        auto inside = r.withTrimmedLeft(7.0f).reduced(2.0f, 2.0f);
        const bool grip = s.voicing.strings && s.voicing.board.valid;              // necks: the frets, low string first
        g.setColour(PnordeStyle::readableOn(body, palette.ink)); g.setFont(grip ? PnordeFonts::mono(10.5f, on) : font(10.5f, on));
        PnordeText::fitted(g, grip ? juce::String(PnordeChordDiagram::shapeText(s.voicing.board)) : juce::String(s.name), inside.removeFromBottom(14.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.65f);
        if (grip) PnordeDiagramView::tinyNeck(g, inside, s.voicing.board, diagramLook(), colourOf);
        else PnordeDiagramView::tinyKeys(g, inside, s.voicing.notes.data(), s.voicing.count, shapeOctave, shapeOctaves, colourOf);
        if (on || hot) { g.setColour(on ? palette.ink : palette.ink.withAlpha(0.5f)); g.drawRect(r, on ? 1.8f : 1.0f); }
    }
}

// ---- WHAT IS THIS? --------------------------------------------------------------------------------------
void explain(bool on)
{
    explaining = on;
    if (!on && sounding == aLesson) stopPlaying();
    refreshVoicesPage(); repaint();
}
// The first chords of your progression, twice. No chords yet: four everybody knows, in your key.
void makeExamples()
{
    exampleChords.clear();
    for (int i = 0; i < prog.size() && exampleChords.size() < 4; ++i)
        if (exampleChords.empty() || !(exampleChords.back() == chordAt(i))) exampleChords.push_back(chordAt(i));
    if (exampleChords.size() < 2)
    {
        const auto& k = PnordeTheory::kinds();       // 0 = major, 1 = minor
        exampleChords = { PnordeTheory::chordOf(k[0], keyNow), PnordeTheory::chordOf(k[1], keyNow + 9), PnordeTheory::chordOf(k[0], keyNow + 5), PnordeTheory::chordOf(k[0], keyNow + 7) };
    }
    for (int k = 0; k < 2; ++k) examples[static_cast<size_t>(k)] = PnordeVoiceLeading::example(exampleChords, k == 1);
}
// Plays one of the two examples of WHAT IS THIS?.
void hearExample(int which)
{
    const bool again = sounding == aLesson && exampleNow == which;
    if (sounding == aLesson) stopPlaying();
    if (again) return;
    playCards(examples[static_cast<size_t>(which)], 2.0);
    exampleNow = which; repaint();
}
// How a voice walks: it stays, a step, further, a jump. The same lines as in the big picture of the page.
std::pair<juce::Colour, float> walk(int by) const
{
    if (by == 0) return { palette.teal, 2.6f };
    if (by <= 2) return { palette.ink.withAlpha(0.70f), 1.5f };
    return by <= 4 ? std::pair { palette.ink.withAlpha(0.42f), 1.3f } : std::pair { palette.coral.withAlpha(0.80f), 1.6f };
}
// One of the two pictures: dots = notes, lines = where each voice goes.
void paintExample(juce::Graphics& g, int which, juce::Rectangle<float> box)
{
    const auto& row = examples[static_cast<size_t>(which)];
    if (row.empty()) return;
    int low = 127, high = 0;
    for (const auto& one : examples) for (const auto& v : one) { low = juce::jmin(low, v.low()); high = juce::jmax(high, v.top()); }
    g.setColour(palette.middle.withAlpha(0.30f)); g.fillRect(box);
    g.setColour(which == 0 ? palette.coral : palette.teal); g.fillRect(box.withHeight(3.0f));
    auto head = box.reduced(10.0f, 6.0f).removeFromTop(24.0f);
    g.setColour(palette.ink); g.setFont(font(14, true));
    PnordeText::fitted(g, which == 0 ? "EACH CHORD ON ITS OWN" : "VOICE LEADING", head.withTrimmedRight(70.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
    const auto field = box.withTrimmedTop(34.0f).withTrimmedBottom(42.0f).reduced(16.0f, 6.0f);
    const float w = field.getWidth() / static_cast<float>(row.size());
    // notes right next to each other stand side by side, so both can be read
    const auto aside = [&](size_t column, int note)
    { const auto& v = row[column]; int shifts = 0; for (int k = 1; k < v.count; ++k) { shifts = v.notes[static_cast<size_t>(k)] - v.notes[static_cast<size_t>(k - 1)] <= 3 ? 1 - shifts : 0; if (v.notes[static_cast<size_t>(k)] == note) return shifts; } return 0; };
    const auto at = [&](size_t column, int note) { return juce::Point<float>(field.getX() + w * (static_cast<float>(column) + 0.5f) + 9.0f * static_cast<float>(aside(column, note)), field.getBottom() - field.getHeight() * static_cast<float>(note - low) / static_cast<float>(juce::jmax(1, high - low))); };
    for (size_t c = 0; c + 1 < row.size(); ++c)
        for (const auto& [a, b] : PnordeVoiceLeading::pairs(row[c], row[c + 1]))
        {
            const int from = row[c].notes[static_cast<size_t>(a)], to = row[c + 1].notes[static_cast<size_t>(b)];
            const auto [colour, thick] = walk(std::abs(from - to));
            g.setColour(colour); g.drawLine({ at(c, from), at(c + 1, to) }, thick);
        }
    for (size_t c = 0; c < row.size(); ++c)
    {
        const bool lit = sounding == aLesson && exampleNow == which && playingCard == static_cast<int>(c);
        for (int k = 0; k < row[c].count; ++k)
        {
            const int note = row[c].notes[static_cast<size_t>(k)];
            const auto colour = noteColour(exampleChords[c], note);
            const auto dot = juce::Rectangle<float>(18.0f, 18.0f).withCentre(at(c, note));
            if (lit) { g.setColour(palette.ink.withAlpha(0.35f)); g.fillEllipse(dot.expanded(4.0f)); }
            g.setColour(colour); g.fillEllipse(dot);
            g.setColour(PnordeStyle::readableOn(colour, palette.ink)); g.setFont(font(10.5f, true));
            PnordeText::draw(g, spelled(exampleChords[c], note), dot.expanded(3.0f, 0.0f).toNearestInt(), juce::Justification::centred);
        }
        g.setColour(palette.ink.withAlpha(lit ? 1.0f : 0.88f)); g.setFont(font(12.5f, true));
        PnordeText::fitted(g, nameOf(exampleChords[c]), juce::Rectangle<float>(field.getX() + w * static_cast<float>(c), field.getBottom() + 8.0f, w, 17.0f).toNearestInt(), juce::Justification::centred, 1, 0.5f);
    }
    g.setColour(PnordeStyle::readableOn(palette.paper, which == 0 ? palette.coral : palette.teal)); g.setFont(font(12.5f, true));
    PnordeText::fitted(g, "the voices walk " + juce::String(PnordeVoiceLeading::journey(row, false)) + " half steps", box.reduced(10.0f, 4.0f).removeFromBottom(16.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
}
// The whole explanation. Short sentences, one idea each.
void paintExplanation(juce::Graphics& g)
{
    const juce::Rectangle<float> all(262.0f, 206.0f, 632.0f, 406.0f);
    g.setColour(palette.middle.withAlpha(0.18f)); g.fillRect(all);
    g.setColour(palette.amber); g.fillRect(all.withWidth(4.0f));
    g.setColour(palette.ink); g.setFont(font(19, true));
    PnordeText::draw(g, "A chord is a small choir", 278, 211, 600, 26, juce::Justification::centredLeft);
    g.setFont(font(14));
    PnordeText::fitted(g, "Every note is a singer. When the chord changes, each singer walks to a new note.", 278, 238, 604, 20, juce::Justification::centredLeft, 1, 0.7f);
    PnordeText::fitted(g, "Short walks sound smooth and connected. Long walks sound like a new start. Choosing the walks is voice leading.", 278, 258, 604, 20, juce::Justification::centredLeft, 1, 0.7f);
    paintExample(g, 0, { 278.0f, 290.0f, 298.0f, 196.0f });
    paintExample(g, 1, { 588.0f, 290.0f, 298.0f, 196.0f });
    static const std::pair<int, const char*> lines[] { { 0, "the note stays" }, { 1, "a small step" }, { 7, "a jump" } };
    float x = 278.0f;
    for (const auto& [by, words] : lines)
    {
        const auto [colour, thick] = walk(by);
        g.setColour(colour); g.drawLine(x, 500.0f, x + 26.0f, 500.0f, thick + 0.6f);
        g.setColour(palette.ink); g.setFont(font(12)); PnordeText::draw(g, words, juce::Rectangle<float>(x + 32.0f, 492.0f, 110.0f, 16.0f), juce::Justification::centredLeft);
        x += widthOf(font(12), words) + 58.0f;
    }
    static const std::pair<const char*, const char*> tips[] {
        { "WHOLE SONG", "pick a way for all chords. SMOOTHEST suits pads and ballads, BIG JUMPS brings drama." },
        { "THIS CHORD", "the same notes in another order (an inversion), or in another place on the instrument." },
        { "DOTS", "drag one up or down to change a note. You cannot break anything: UNDO is right above." } };
    float y = 516.0f;
    for (const auto& [what, words] : tips)
    {
        g.setColour(PnordeStyle::readableOn(palette.paper, palette.amber)); g.setFont(font(12.5f, true));
        PnordeText::draw(g, what, juce::Rectangle<float>(278.0f, y, 92.0f, 18.0f), juce::Justification::centredLeft);
        g.setColour(palette.ink); g.setFont(font(12.5f));
        PnordeText::fitted(g, words, juce::Rectangle<float>(372.0f, y, y > 550.0f ? 416.0f : 514.0f, 18.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        y += 20.0f;
    }
}
