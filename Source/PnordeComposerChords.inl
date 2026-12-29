// ============================================================================
// PnordeComposerChords.inl - v0.12.0 COMPOSITION, page 1: CHORDS
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   left    YOUR CHORDS: the exact shapes of your song (PnordeComposerYours.inl), or
//           MY KEY: only the chords that fit (PnordeComposerMyKey.inl), or
//           a table: 12 roots across, the kinds of chords down (PnordeTheory::kinds()).
//           Colour = what the chord does in your key (home / away / tension), grey =
//           it has notes from outside the key. Grey chords can still be used.
//   right   GENERATE, THIS CHORD (the selected block) and WHERE NEXT? (PnordeTheory::whereNext()).
//           MORE TOOLS adds: longer, shorter, split, copy, REHARMONISE, x 2, FROM LANE, CLEAR.
//
// HOW TO CHANGE IT
//   * another kind of chord in the table: a line in PnordeTheory::kinds().
//   * other suggestions or reasons: PnordeTheory::whereNext().
//   * more progressions to generate from: PnordeSongBook.h (by mood), PnordeBand::profile() / extras().
// ============================================================================
juce::TextButton kindTabs[PnordeTheory::pageCount + 2], swapButton, shorter, longer, splitButton, copyButton, deleteButton, fromLane, repeatButton, clearButton, endingButton,
                 colourUp, colourDown, reharmonise;
juce::ComboBox newLength, bassSelect, progression, bars;
juce::Slider extensions;
int chordTab = PnordeTheory::pageCount + 1;             // 0 = MY KEY, 1.. = the pages of the table, the last = YOUR CHORDS (yourChords)
bool swapMode = false;
std::vector<PnordeTheory::Next> nexts;                  // WHERE NEXT?
PnordeDiagramView::Picture chordPicture;

static constexpr int tableX = 90, tableY = 254, cellW = 39, rightX = 580, rightW = 314;

// Creates the controls of this page, once.
void makeChordsPage()
{
    static const char* tabTips[] { "Only the chords that belong to your key. They always fit together.", "Every three-note chord there is, and friends.",
                                   "Every four-note chord: softer, jazzier, more pull.", "Five and more notes: lush, soulful, spicy.",
                                   "The chords you have, with exactly the notes and shapes PNORDE plays. Learn them, play along." };
    for (int i = 0; i <= yourChords; ++i)
        button(chordsPage, kindTabs[i], i == yourChords ? "YOUR CHORDS" : i == 0 ? "MY KEY" : PnordeTheory::pageName(i - 1), tabTips[i], [this, i] { chordTab = i; hover = {}; zoom.leave(); refreshChordsPage(); if (onMemory && !restoring) onMemory(memory()); repaint(); });
    makeMyKey(); makeYours();
    button(chordsPage, swapButton, "CLICK ADDS", "What a click in the table does: ADD the chord after the selected one, or CHANGE the selected one.", [this] { swapMode = !swapMode; refreshChordsPage(); });
    combo(chordsPage, newLength, "How long a new chord lasts. Stretch it later by dragging its right edge.");
    newLength.addItem("1 beat", 1); newLength.addItem("half a bar", 2); newLength.addItem("1 bar", 3); newLength.addItem("2 bars", 4);
    newLength.setSelectedId(3, juce::dontSendNotification);
    newLength.onChange = [this] { refreshMoreButton(); if (onMemory && !restoring) onMemory(memory()); };
    const auto here = [this](std::function<void(int)> f) { return [this, f] { if (prog.has(selected)) edit([&] { f(selected); }); }; };
    button(chordsPage, shorter, "SHORTER", "One beat shorter.", [this] { if (prog.has(selected)) lengthen(selected, prog.blocks[static_cast<size_t>(selected)].beats - 1); });
    button(chordsPage, longer, "LONGER", "One beat longer.", [this] { if (prog.has(selected)) lengthen(selected, prog.blocks[static_cast<size_t>(selected)].beats + 1); });
    button(chordsPage, splitButton, "SPLIT", "Two chords of half the length. Then change one of them.", here([this](int i) { prog.split(i); }));
    button(chordsPage, copyButton, "COPY", "The same chord again, right after this one (" PNORDE_CTRL " + D).", here([this](int i) { if (const int at = prog.copyBefore(i, i + 1, barBeats()); at >= 0) selected = at; }));
    button(chordsPage, deleteButton, "DELETE", "Take this chord out (Del).", here([this](int i) { prog.remove(i); }));
    combo(chordsPage, bassSelect, "The lowest note. Another chord note there = an inversion (C/E): it turns bass leaps into steps.");
    bassSelect.onChange = [this]
    {
        const int id = bassSelect.getSelectedId();
        if (!prog.has(selected) || id < 1) return;
        auto c = chordAt(selected);
        c.bass = id - 1 == c.root ? -1 : id - 1;
        edit([&] { prog.replace(selected, c); });
        hearBlock(selected);
    };
    combo(chordsPage, progression, "Where GENERATE takes the chords from: anything that fits the genre, freshly made harmony, or one progression you know.");
    progression.onChange = [this] { generateChords(progression.getSelectedId() <= 2); hearBlock(0); };
    combo(chordsPage, bars, "How many bars GENERATE writes.");
    for (int b : { 2, 4, 8 }) bars.addItem(juce::String(b) + " bars", b);
    bars.setSelectedId(4, juce::dontSendNotification);
    bars.onChange = [this] { generateChords(false); };
    slider(chordsPage, extensions, 40, palette.lavender, "COLOUR for GENERATE: 0 = plain chords, 20 and up = 7ths and 9ths, 50 and up = 11ths and 13ths, 80 and up = altered tension.");
    extensions.onValueChange = [this] { if (onMemory && !restoring) onMemory(memory()); };
    extensions.onDragEnd = [this] { generateChords(false); };
    const auto everywhere = [this](std::function<void(int)> f) { return [this, f] { if (!prog.empty()) edit([&] { for (int i = 0; i < prog.size(); ++i) f(i); }); }; };
    button(chordsPage, colourUp, "RICHER", "Makes every chord one step richer, with notes of your key: triad, 7th, 9th, 13th.", everywhere([this](int i) { prog.replace(i, PnordeTheory::richer(chordAt(i), keyNow, scaleNow())); }));
    button(chordsPage, colourDown, "PLAINER", "Makes every chord one step simpler.", everywhere([this](int i) { prog.replace(i, PnordeTheory::plainer(chordAt(i))); }));
    button(chordsPage, reharmonise, "REHARMONISE", "The same progression with other chords: stand-ins that share most of the notes, and small chords that lead into the next one. For another idea, press UNDO, then this again.",
           [this] { if (!prog.empty()) edit([this] { prog.reharmonise(keyNow, barBeats(), juce::roundToInt(complexity.getValue()), newSeed()); }); });
    button(chordsPage, repeatButton, "x 2", "Repeats the whole progression (up to 16 bars). Then change the second half.", [this]
    { if (auto twice = prog; twice.repeat(barBeats())) edit([&] { prog = twice; }); else say("No room: a progression holds 16 bars."); });
    button(chordsPage, clearButton, "CLEAR", "Takes all chords out. UNDO brings them back.", [this] { edit([this] { prog.clear(); ownScale = -1; mine = false; source.clear(); selected = -1; }); });
    button(chordsPage, endingButton, "ENDING ...", "End your progression with a cadence. It replaces the last chords.", [this] { endingMenu(); });
    button(chordsPage, fromLane, "FROM LANE", "Loads the chords of your CHORD lane, with exactly the notes they have.", [this] { takeLane(); });
    fromLane.setEnabled(!givenChords.empty());
    onlyMore({ &shorter, &longer, &splitButton, &copyButton, &reharmonise, &repeatButton, &fromLane, &clearButton });
}
// Puts them where they belong.
void placeChordsPage()
{
    static constexpr int tabX[] { 134, 198, 252, 326, 28 }, tabW[] { 61, 51, 71, 67, 103 };
    for (int i = 0; i <= yourChords; ++i) kindTabs[i].setBounds(tabX[i], 206, tabW[i], 24);
    swapButton.setBounds(398, 206, 78, 24); newLength.setBounds(479, 206, 80, 24);
    placeMyKey(); placeYours();
    if (page == chordsPage) reroll.setBounds(rightX, 224, 226, 32);
    bars.setBounds(rightX + 230, 224, 84, 32);
    progression.setBounds(rightX, 260, 314, 26); extensions.setBounds(rightX + 62, 289, 252, 24);
    colourUp.setBounds(rightX, 317, 100, 24); colourDown.setBounds(rightX + 103, 317, 100, 24); endingButton.setBounds(rightX + 206, 317, 108, 24);
    bassSelect.setBounds(rightX + 218, thisChordY + 4, 92, 22); deleteButton.setBounds(rightX + 152, thisChordY + 4, 62, 22);
    shorter.setBounds(rightX, 480, 60, 24); longer.setBounds(rightX + 63, 480, 60, 24); splitButton.setBounds(rightX + 126, 480, 92, 24); copyButton.setBounds(rightX + 221, 480, 93, 24);
    reharmonise.setBounds(rightX, 588, 112, 24); repeatButton.setBounds(rightX + 115, 588, 40, 24); fromLane.setBounds(rightX + 158, 588, 90, 24); clearButton.setBounds(rightX + 251, 588, 63, 24);
}
// The rows of the current tab (BASIC, SEVENTHS, COLOURS).
std::vector<int> kindRows() const
{
    std::vector<int> rows;
    const auto& all = PnordeTheory::kinds();
    for (size_t i = 0; i < all.size(); ++i) if (all[i].page == chordTab - 1) rows.push_back(static_cast<int>(i));
    return rows;
}
// How tall a row of the table is: more kinds of chords, lower rows.
float cellH() const { return juce::jmin(34.0f, 358.0f / static_cast<float>(juce::jmax(1, static_cast<int>(kindRows().size())))); }
// One chord of the table.
juce::Rectangle<float> cellBounds(int row, int column) const
{ return { float(tableX + column * cellW), float(tableY) + cellH() * static_cast<float>(row), cellW - 2.0f, cellH() - 2.0f }; }
// The picture of THIS CHORD. Rest the mouse on it: it gets big.
static constexpr int thisChordY = 348, nextY = 480;      // the box THIS CHORD, the title WHERE NEXT?
static juce::Rectangle<float> thisChordPicture() { return { float(rightX + 158), float(thisChordY + 29), 150.0f, 95.0f }; }
// One of the WHERE NEXT? offers.
juce::Rectangle<float> nextBounds(int i) const
{
    const bool tools = more(chordsPage);                 // MORE TOOLS needs room: two rows, not three
    return { float(rightX + (i % 2) * 158), tools ? 525.0f + static_cast<float>(i / 2) * 30.0f : float(nextY + 20) + static_cast<float>(i / 2) * 36.0f, 156.0f, tools ? 28.0f : 34.0f };
}
// What is under the mouse?
Spot chordsSpot(juce::Point<float> p) const
{
    if (yours()) { if (const auto card = yourSpot(p); card.kind != Spot::none) return card; }
    if (myKey()) { if (const auto tile = tileSpot(p); tile.kind != Spot::none) return tile; }
    const auto rows = kindRows();
    const int column = static_cast<int>(std::floor((p.x - tableX) / cellW)), row = static_cast<int>(std::floor((p.y - tableY) / cellH()));
    if (column >= 0 && column < 12 && row >= 0 && row < static_cast<int>(rows.size()))
        return { Spot::cell, row * 12 + column, -1, PnordeTheory::chordOf(PnordeTheory::kinds()[static_cast<size_t>(rows[static_cast<size_t>(row)])], PnordeTheory::pc(keyNow + column)) };
    for (int i = 0; i < static_cast<int>(nexts.size()); ++i) if (nextBounds(i).contains(p)) return { Spot::next, i, -1, nexts[static_cast<size_t>(i)].chord };
    if (prog.has(selected) && thisChordPicture().contains(p)) return { Spot::shape, selected, -1, chordAt(selected) };
    return {};
}
// Called after every change: buttons, suggestions and the picture follow the selection.
void refreshChordsPage()
{
    for (int i = 0; i <= yourChords; ++i)
    {
        kindTabs[i].setColour(juce::TextButton::buttonColourId, i == chordTab ? palette.lavender : palette.middle);
        kindTabs[i].setColour(juce::TextButton::textColourOffId, i == chordTab ? palette.lavender.contrasting(1.0f) : palette.ink);
    }
    refreshMyKey(); refreshYours();
    const bool any = prog.has(selected);
    const bool changes = changesNow();
    swapButton.setButtonText(changes ? "CLICK CHANGES" : "CLICK ADDS");
    swapButton.setColour(juce::TextButton::buttonColourId, changes ? palette.coral.brighter(0.2f) : palette.middle);
    swapButton.setColour(juce::TextButton::textColourOffId, changes ? palette.coral.contrasting(1.0f) : palette.ink);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &shorter, &longer, &splitButton, &copyButton, &deleteButton, &bassSelect }) c->setEnabled(any);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &colourUp, &colourDown, &reharmonise, &repeatButton, &clearButton }) c->setEnabled(!prog.empty());
    bassSelect.clear(juce::dontSendNotification);
    nexts.clear();
    const int mostNexts = more(chordsPage) ? 4 : 6;
    if (any)
    {
        const auto c = chordAt(selected);
        for (int n : PnordeTheory::listNotes(PnordeTheory::notesOf(c), c.root)) bassSelect.addItem(juce::String("bass ") + spelled(c, n), n + 1);
        bassSelect.addSeparator();
        for (int n = 0; n < 12; ++n) if (!(PnordeTheory::notesOf(c) >> n & 1)) bassSelect.addItem(juce::String("bass ") + rootText(n), n + 1);
        bassSelect.setSelectedId((c.bass < 0 ? c.root : c.bass) + 1, juce::dontSendNotification);
        nexts = PnordeTheory::whereNext(c, keyNow, scaleNow(), mostNexts);
        if (juce::isPositiveAndBelow(selected, static_cast<int>(voices.size())))
        {
            const auto& v = voices[static_cast<size_t>(selected)];
            chordPicture.set(v.notes.data(), v.count, PnordeVoiceLeading::instrumentOf(result.performer), -1, setupOf(PnordeVoiceLeading::instrumentOf(result.performer)));
        }
    }
    else
        for (const auto& c : PnordeTheory::diatonic(keyNow, scaleNow()))
            if (static_cast<int>(nexts.size()) < mostNexts && c.quality != static_cast<int>(PnordeChordBuilder::Quality::Diminished))
                nexts.push_back({ c, PnordeTheory::roleOf(c, keyNow, scaleNow()) == PnordeTheory::home ? "a good start: at rest" : PnordeTheory::roleOf(c, keyNow, scaleNow()) == PnordeTheory::away ? "starts on the way" : "starts with a question", 50 });
}
// The GENERATE menu: the genre's own progressions, then the loops everybody uses.
void refillProgressions()
{
    const int keep = progression.getSelectedId(), g = genreNow();
    progression.clear(juce::dontSendNotification);
    progression.addItem("ANYTHING THAT FITS", 1);
    progression.addItem("FRESHLY MADE HARMONY", 2);
    progression.addItem("LIKE REAL SONGS    (what 99 rock songs do next)", likeSongsId);
    // v0.15.0: the song book, one shelf for every mood
    const auto& book = PnordeSongBook::lines();
    for (int m = 0; m < PnordeSongBook::moodCount; ++m)
    {
        juce::PopupMenu shelf;
        for (size_t i = 0; i < book.size(); ++i) if (book[i].mood == m) shelf.addItem(firstBookId + static_cast<int>(i), juce::String(book[i].name) + "    " + juce::String(book[i].romans));
        if (m == 0) progression.addSectionHeading("BY MOOD");
        progression.getRootMenu()->addSubMenu(PnordeSongBook::moodName(m), shelf);
    }
    progression.addSectionHeading(juce::String(PnordeBand::genreName(g)).toUpperCase());
    for (int i = 0; i < PnordeBand::progressionCount(g); ++i)
        if (const auto* p = PnordeBand::progressionAt(g, i))
            progression.addItem(juce::String(p->name) + "    " + juce::String::fromUTF8(p->chords), i + 3);
    progression.addSectionHeading("LOOPS EVERYBODY USES");
    const auto& all = PnordeTheory::lessons();
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].topic == PnordeTheory::loops)
            progression.addItem(juce::String(all[i].name) + "    " + juce::String(all[i].romans), firstLoopId + static_cast<int>(i));
    progression.setSelectedId(keep == 2 || keep >= likeSongsId ? keep : 1, juce::dontSendNotification);
}
static constexpr int likeSongsId = 2500, firstLoopId = 3000, firstBookId = 4000;      // GENERATE menu: real songs, a loop of PnordeTheory::lessons(), a line of PnordeSongBook
// v0.15.0: chords -> the strip. More chords than bars: half a bar each. Fewer: round again until it is full.
// COLOUR makes them richer, as it does for every other progression.
void fillWith(std::vector<Chord> chords, int scale, const juce::String& name)
{
    if (chords.empty()) return;
    const int bar = barBeats(), room = options.bars * bar, count = static_cast<int>(chords.size());
    const int each = count > options.bars && bar % 2 == 0 ? bar / 2 : bar;
    const int beats = juce::jmin(PnordeProgression::maxBars * bar, juce::jmax(room, count * each));
    const int steps = options.extensions < 20 ? 0 : options.extensions < 50 ? 1 : options.extensions < 80 ? 2 : 3;
    for (auto& c : chords)
        for (int s = PnordeTheory::seventh(c.quality) ? 1 : 0; s < steps && !c.power; ++s) c = PnordeTheory::richer(c, keyNow, scale);
    PnordeProgression::Progression p;
    for (int i = 0; p.beats() < beats; ++i) if (p.add(chords[static_cast<size_t>(i % count)], each, bar) < 0) break;
    if (p.empty()) return;
    source = name;
    replaceAll(std::move(p), scaleSelect.getSelectedId() > 1 ? -1 : scale);
}
// A line of the song book.
void generateFromBook(int which)
{
    const auto& book = PnordeSongBook::lines();
    if (!juce::isPositiveAndBelow(which, static_cast<int>(book.size()))) return;
    const auto& l = book[static_cast<size_t>(which)];
    fillWith(PnordeSongBook::chordsOf(l, keyNow), l.scale, juce::String(PnordeSongBook::moodName(l.mood)) + ": " + l.name);
}
// New chords that go on as real songs do.
void generateLikeSongs()
{
    const int scale = scaleSelect.getSelectedId() > 1 ? scaleSelect.getSelectedId() - 2 : options.seed & 4 ? 1 : 2;
    auto chords = PnordeSongBook::likeSongs(juce::jmax(2, options.bars), keyNow, scale, options.seed);
    // Four bars leave few ways home. Never the same roots twice in a row, so that GENERATE always does something.
    const auto asNow = [&]
    {
        if (prog.size() < static_cast<int>(chords.size())) return false;
        for (int i = 0; i < static_cast<int>(chords.size()); ++i) if (chordAt(i).root != chords[static_cast<size_t>(i)].root) return false;
        return true;
    };
    for (std::uint32_t again = 1; again < 12 && asNow(); ++again) chords = PnordeSongBook::likeSongs(juce::jmax(2, options.bars), keyNow, scale, options.seed + again * 7919u);
    if (chords.empty()) chords = PnordeSongBook::likeSongs(juce::jmax(2, options.bars), keyNow, 1, options.seed);      // a scale without a chord on its first note
    fillWith(std::move(chords), scale, "like real songs");
}
// ANYTHING THAT FITS: every third time a line of the book in a mood that suits the genre.
bool generateFromMood()
{
    juce::Random dice(static_cast<juce::int64>(options.seed));
    if (dice.nextInt(3) != 0 || scaleSelect.getSelectedId() > 1) return false;
    const auto moods = PnordeSongBook::moodsFor(genreNow());
    std::vector<int> fits_;
    const auto& book = PnordeSongBook::lines();
    for (size_t i = 0; i < book.size(); ++i) if (std::find(moods.begin(), moods.end(), book[i].mood) != moods.end()) fits_.push_back(static_cast<int>(i));
    if (fits_.empty()) return false;
    generateFromBook(fits_[static_cast<size_t>(dice.nextInt(static_cast<int>(fits_.size())))]);
    return true;
}
// One of those loops, repeated until the chosen number of bars is full.
void generateLoop(int which)
{
    const auto& l = PnordeTheory::lessons()[static_cast<size_t>(which)];
    const auto chords = PnordeTheory::lessonChords(l, keyNow, scaleNow());
    PnordeProgression::Progression p;
    const int beats = juce::jmax(barBeats(), options.bars * barBeats());
    for (size_t i = 0; !chords.empty() && p.beats() < beats; ++i) if (p.add(chords[i % chords.size()], barBeats(), barBeats()) < 0) break;
    if (p.empty()) return;
    source = l.name;
    replaceAll(std::move(p), scaleSelect.getSelectedId() > 1 ? -1 : l.mode);
}
// ENDING ...: every cadence of the LEARN page, spelled in your key.
void endingMenu()
{
    juce::PopupMenu menu;
    const auto& all = PnordeTheory::lessons();
    for (const int family : { 1, 2 })
    {
        menu.addSectionHeader(family == 1 ? "MAJOR" : "MINOR");
        for (size_t i = 0; i < all.size(); ++i)
        {
            if (all[i].topic != PnordeTheory::endings || all[i].mode != family) continue;
            juce::String chords;
            for (const auto& c : PnordeTheory::lessonChords(all[i], keyNow, scaleNow())) chords << "  " << nameOf(c);
            menu.addItem(static_cast<int>(i) + 1, juce::String(all[i].name) + "   -" + chords);
        }
    }
    juce::Component::SafePointer<PnordeComposerPanel> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&endingButton), [safe](int id) { if (safe != nullptr && id > 0) safe->endLike(id - 1); });
}
// Puts one cadence at the end and plays it.
void endLike(int which)
{
    const auto chords = PnordeTheory::lessonChords(PnordeTheory::lessons()[static_cast<size_t>(which)], keyNow, scaleNow());
    edit([&] { if (prog.endWith(chords, newBeats(), barBeats())) selected = prog.size() - 1; });
    hearBlock(selected);
}
// MY KEY or the table, card of the chosen chord, WHERE NEXT?.
void paintChordsPage(juce::Graphics& g)
{
    if (yours()) paintYours(g); else if (myKey()) paintMyKey(g); else paintTable(g);
    paintChoices(g);
}
// Every chord there is.
void paintTable(juce::Graphics& g)
{
    using namespace PnordeTheory;
    const auto rows = kindRows();
    const auto& all = kinds();
    const int scale = scaleNow(), inScale = scaleNotes(keyNow, scale);
    const float h = cellH();
    // the roots, with their step in the scale
    for (int c = 0; c < 12; ++c)
    {
        const int note = pc(keyNow + c);
        const bool in = everyNote(scale) || (inScale >> note & 1) != 0;
        const juce::Rectangle<float> r(float(tableX + c * cellW), 233.0f, cellW - 2.0f, 19.0f);
        if (c == 0) { g.setColour(palette.amber); g.fillRect(r.withTop(r.getBottom() - 2.5f)); }
        g.setColour(palette.ink.withAlpha(in ? 1.0f : 0.40f)); g.setFont(font(in ? 13.0f : 12.0f, in));
        PnordeText::fitted(g, placeText(note), r.toNearestInt(), juce::Justification::centred, 1);
    }
    int used[64] {}, usedCount = 0;
    for (const auto& b : prog.blocks) if (usedCount < 64) used[usedCount++] = b.chord.root * 100 + kindIndex(b.chord);
    const auto now_ = chordAt(selected);
    for (size_t r = 0; r < rows.size(); ++r)
    {
        const auto& k = all[static_cast<size_t>(rows[r])];
        g.setColour(palette.ink.withAlpha(0.92f)); g.setFont(font(12, true));
        PnordeText::fitted(g, k.label, juce::Rectangle<int>(28, int(float(tableY) + h * float(r)), 58, int(h) - 2), juce::Justification::centredLeft, 1);
        for (int c = 0; c < 12; ++c)
        {
            const auto chord = chordOf(k, pc(keyNow + c));
            const auto box = cellBounds(static_cast<int>(r), c);
            const bool in = inKey(chord, keyNow, scale), hot = hover.kind == Spot::cell && hover.index == static_cast<int>(r) * 12 + c;
            const auto colour = in ? roleColour(chord) : palette.middle;
            const auto body = over(colour, (in ? 0.30f : 0.20f) + (hot ? 0.28f : 0.0f));
            g.setColour(body); g.fillRect(box);
            if (in) { g.setColour(colour); g.fillRect(box.withWidth(2.5f)); }
            if (prog.has(selected) && chord.root == now_.root && kindIndex(now_) == rows[r]) { g.setColour(palette.ink); g.drawRect(box, 1.8f); }
            g.setColour(PnordeStyle::readableOn(body, palette.ink).withAlpha(in || hot ? 1.0f : 0.46f)); g.setFont(font(12, in));
            PnordeText::fitted(g, nameOf(chord), box.reduced(4.0f, 0.0f).toNearestInt().withTrimmedLeft(1), juce::Justification::centred, 1, 0.5f);
            for (int u = 0; u < usedCount; ++u)
                if (used[u] == chord.root * 100 + rows[r]) { g.setColour(palette.amber); g.fillEllipse(box.getRight() - 7.0f, box.getY() + 2.0f, 5.0f, 5.0f); break; }
        }
    }
    // what the colours mean
    const std::pair<const char*, juce::Colour> legend[] { { "HOME: at rest", palette.teal }, { "AWAY: on the move", palette.lavender }, { "TENSION: wants home", palette.coral }, { "GREY: outside the key", palette.middle }, { "in use", palette.amber } };
    float x = 90.0f;
    const float ly = juce::jmin(612.0f, float(tableY) + h * float(rows.size())) + 0.0f;
    if (ly < 604.0f)
        for (const auto& [text, colour] : legend)
        {
            g.setColour(colour); g.fillRect(x, ly + 5.0f, 8.0f, 8.0f);
            g.setColour(palette.ink.withAlpha(0.85f)); g.setFont(font(10));
            const float w = widthOf(font(10), text) + 22.0f;
            PnordeText::draw(g, text, juce::Rectangle<float>(x + 12.0f, ly, w, 18.0f), juce::Justification::centredLeft);
            x += w + 4.0f;
        }
}
// The right half: THIS CHORD, WHERE NEXT?, GENERATE.
void paintChoices(juce::Graphics& g)
{
    g.setColour(palette.teal.withAlpha(0.35f)); g.drawVerticalLine(569, 206.0f, 612.0f);
    paintThisChord(g);
    small(g, prog.has(selected) ? "WHERE NEXT?" : "START WITH", rightX, more(chordsPage) ? 506 : nextY, 200, palette.teal, 18);
    for (int i = 0; i < static_cast<int>(nexts.size()); ++i)
    {
        const auto& n = nexts[static_cast<size_t>(i)];
        const auto r = nextBounds(i);
        const bool hot = hover.kind == Spot::next && hover.index == i;
        const auto colour = roleColour(n.chord), body = over(colour, hot ? 0.46f : 0.22f);
        g.setColour(body); g.fillRect(r);
        g.setColour(colour); g.fillRect(r.withWidth(3.0f)); g.drawRect(r, hot ? 1.6f : 0.8f);
        g.setColour(PnordeStyle::readableOn(body, palette.ink)); g.setFont(font(13, true));
        PnordeText::fitted(g, nameOf(n.chord), r.toNearestInt().withTrimmedLeft(8).withWidth(52), juce::Justification::centredLeft, 1, 0.6f);
        g.setFont(font(10.5f));
        PnordeText::fitted(g, n.why, r.toNearestInt().withTrimmedLeft(62).withTrimmedRight(2), juce::Justification::centredLeft, 2, 0.75f);
    }
    small(g, "NEW CHORDS", rightX, 204, 90, palette.amber, 18);
    g.setColour(palette.ink.withAlpha(0.8f)); g.setFont(font(11));
    PnordeText::fitted(g, source, rightX + 90, 204, rightW - 90, 18, juce::Justification::centredRight, 1, 0.7f);
    small(g, "COLOUR", rightX, 288, 60, palette.lavender);
}
// The selected chord: name, job in the key, notes, recipe and its picture.
void paintThisChord(juce::Graphics& g)
{
    const juce::Rectangle<float> box(float(rightX), float(thisChordY), float(rightW), 126.0f);
    g.setColour(palette.middle.withAlpha(0.28f)); g.fillRect(box);
    if (!prog.has(selected))
    {
        g.setColour(palette.ink.withAlpha(0.8f)); g.setFont(font(13));
        PnordeText::fitted(g, "Pick your first chord. Coloured chords belong to your key, grey ones bring notes from outside.", box.reduced(16.0f).toNearestInt(), juce::Justification::centred, 4);
        return;
    }
    const auto c = chordAt(selected);
    const auto colour = roleColour(c);
    g.setColour(colour); g.fillRect(box.withWidth(4.0f));
    const int x = rightX + 12, w = 140;
    g.setColour(palette.ink); g.setFont(font(25, true));
    PnordeText::fitted(g, nameOf(c), x, thisChordY + 2, w, 32, juce::Justification::centredLeft, 1, 0.5f);
    g.setFont(font(13, true)); g.setColour(PnordeStyle::readableOn(palette.paper, colour));
    juce::String job = sideNameOf(c) + "   " + PnordeTheory::roleName(PnordeTheory::roleOf(c, keyNow, scaleNow()));
    PnordeText::fitted(g, job, x, thisChordY + 34, w, 18, juce::Justification::centredLeft, 1, 0.6f);
    juce::StringArray notes;
    for (int n : PnordeTheory::listNotes(PnordeTheory::notesOf(c), c.root)) notes.add(spelled(c, n));
    g.setColour(palette.ink); g.setFont(font(13, true));
    PnordeText::fitted(g, notes.joinIntoString("  "), x, thisChordY + 53, w, 18, juce::Justification::centredLeft, 1, 0.6f);
    g.setColour(palette.ink.withAlpha(0.8f)); g.setFont(font(11.5f));
    PnordeText::fitted(g, juce::String(PnordeTheory::recipe(c)).replace(" ", "  "), x, thisChordY + 71, w, 16, juce::Justification::centredLeft, 1, 0.6f);
    const int pull = PnordeTheory::pullsTo(c), beats = prog.blocks[static_cast<size_t>(selected)].beats;
    juce::String line = juce::String(beats) + (beats == 1 ? " beat" : " beats");
    if (chordPicture.stringed() && PnordeDiagramView::onlyNear(chordPicture.board)) line << "   nearest shape";      // v0.20.0
    else if (pull >= 0) line << "   pulls to " << placeText(pull);
    else if (!fits(c)) line << "   outside the key";
    PnordeText::fitted(g, line, x, thisChordY + 88, w, 16, juce::Justification::centredLeft, 1, 0.6f);
    if (const int k = PnordeTheory::kindIndex(c); k >= 0) PnordeText::fitted(g, PnordeTheory::kinds()[static_cast<size_t>(k)].feel, x, thisChordY + 105, w, 16, juce::Justification::centredLeft, 1, 0.6f);
    const auto pic = thisChordPicture();
    if (hover.kind == Spot::shape) { g.setColour(palette.amber); g.drawRect(pic, 1.2f); }
    if (chordPicture.count > 0)
    {
        const auto letters = namesOf(c);
        if (chordPicture.stringed()) PnordeDiagramView::fretboard(g, pic, chordPicture.board, diagramLook(), 1.0f, nullptr, &letters);
        else PnordeDiagramView::keyboard(g, PnordeDiagramView::keysBox(pic, 64.0f), chordPicture.notes.data(), chordPicture.count, diagramLook(), true, 1.0f, nullptr, &letters);
    }
}
// The theme's colours for chord pictures.
PnordeDiagramView::Look diagramLook() const { return { palette.paper, palette.ink, palette.teal, palette.amber, palette.coral }; }
