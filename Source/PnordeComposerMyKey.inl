// ============================================================================
// PnordeComposerMyKey.inl - v0.13.0 COMPOSITION, page 1: the MY KEY tab
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   Only the chords that belong to your key, as big tiles in three columns:
//       HOME (at rest)   AWAY (on the move)   TENSION (wants home)
//   Every tile has the chord's name, its number in the key, how it sounds, and how you
//   would play it. Three buttons below make all of them richer (3, 4 or 5 notes), and TRY
//   writes the oldest recipe there is: home, away, tension, home.
//   The other tabs (BASIC, SEVENTHS, COLOURS) are the table with every chord there is.
//
// HOW IT WORKS
//   refreshMyKey() asks PnordeTheory::diatonic() for the chords and PnordeTheory::roleOf()
//   for the column. In a minor key the major chord on the fifth step comes along (marked
//   with a star: one note from outside): it is what nearly every minor song uses to go home.
//   A tile is a Spot::cell with a number from firstTile on, so clicking and dragging work
//   exactly like in the table.
//
// HOW TO CHANGE IT
//   which chord stands first in its column    rankOf()
//   which shape a tile shows                  tileVoice()
//   the recipe of TRY                         tryChords()
// ============================================================================
struct KeyTile { Chord chord; int role = 0, rank = 0, place = 0; Voicing voice; };
std::vector<KeyTile> keyTiles;
std::string keyTilesFor;                                 // what the tiles were made for
int notesPerChord = 3;                                   // 3, 4 or 5
int tileInstrument = 1;                                  // whose shapes the tiles show
std::array<juce::TextButton, 3> notesButtons;
juce::TextButton tryButton;
static constexpr int firstTile = 500;

// Creates the controls of this tab, once.
void makeMyKey()
{
    static const char* words[3] { "3  PLAIN", "4  SOFTER", "5  LUSH" };
    static const char* tips[3] { "Three notes: clear and strong.", "Four notes: softer, dreamier.", "Five notes: rich, for soul, jazz and film. Chords that have no fifth note in your key stay as they are." };
    for (int i = 0; i < 3; ++i)
        button(chordsPage, notesButtons[static_cast<size_t>(i)], words[i], tips[i], [this, i] { notesPerChord = 3 + i; refreshChordsPage(); if (onMemory && !restoring) onMemory(memory()); repaint(); });
    button(chordsPage, tryButton, "TRY", "Writes these four chords and plays them: home, away, tension, home. The oldest recipe there is, and it always works. UNDO brings your chords back.", [this] { tryRecipe(); });
    tint(tryButton, palette.teal);
}
// Puts them where they belong.
void placeMyKey()
{
    for (int i = 0; i < 3; ++i) notesButtons[static_cast<size_t>(i)].setBounds(28 + i * 80, 584, 78, 24);
    tryButton.setBounds(330, 584, 228, 24);
}
// Is the MY KEY tab open (and not the table)?
bool myKey() const { return chordTab == 0; }
// The order inside a column: the chords people use most come first.
static int rankOf(const Chord& c, int key)
{
    static constexpr int rank[12] { 0, 3, 2, 2, 2, 0, 3, 1, 1, 1, 2, 3 };
    const int step = PnordeTheory::pc(c.root - key);
    return step == 7 && !PnordeTheory::minorThird(c.quality) ? 0 : step == 7 ? 3 : rank[step];
}
// Who plays the tiles: your player, or the one you chose while there is nothing to play yet.
PnordeVoiceLeading::Player tilePlayer() const
{
    const int chosen = performer.getSelectedId() - 1, who = result.valid ? result.performer : chosen > 0 ? chosen : int(PnordeBand::piano);
    return { who, options.genre, setupOf(PnordeVoiceLeading::instrumentOf(who)), -1 };
}
// The easiest shape with the root at the bottom. Keys: the plain chord, built up from its root.
static Voicing tileVoice(const Chord& c, const PnordeVoiceLeading::Player& who)
{
    if (!PnordeChordDiagram::isStringed(PnordeVoiceLeading::instrumentOf(who.performer)))
    { const auto plain = PnordeVoiceLeading::example({ c }, false); return plain.empty() ? Voicing {} : plain.front(); }
    const auto all = PnordeVoiceLeading::shapes(c, who, nullptr, nullptr);
    const PnordeVoiceLeading::Shape* best = nullptr;
    const auto cost = [](const PnordeVoiceLeading::Shape& s) { return s.effort * 10.0 + (s.lowest == 0 ? 0.0 : 6.0) + s.price; };
    for (const auto& s : all) if (best == nullptr || cost(s) < cost(*best)) best = &s;
    return best != nullptr ? best->voicing : Voicing {};
}
// Works out the tiles. Called with every refresh of the page; does nothing when nothing changed.
void refreshMyKey()
{
    for (int i = 0; i < 3; ++i)
    {
        auto& b = notesButtons[static_cast<size_t>(i)];
        const bool on = notesPerChord == 3 + i;
        b.setColour(juce::TextButton::buttonColourId, on ? palette.lavender : palette.middle); b.setColour(juce::TextButton::textColourOffId, on ? palette.lavender.contrasting(1.0f) : palette.ink);
    }
    const bool shown = page == chordsPage && myKey();
    for (auto& b : notesButtons) b.setVisible(shown);
    tryButton.setVisible(shown);
    if (!shown) return;
    const int scale = scaleNow();
    const auto who = tilePlayer();
    const std::string made = std::to_string(keyNow) + "," + std::to_string(scale) + "," + std::to_string(notesPerChord) + "," + std::to_string(who.performer) + "," + std::to_string(who.genre) + "," + std::to_string(who.setup);
    if (made == keyTilesFor) return;
    keyTilesFor = made; keyTiles.clear();
    tileInstrument = PnordeVoiceLeading::instrumentOf(who.performer);
    auto chords = PnordeTheory::diatonic(keyNow, scale, notesPerChord > 3);
    // a minor key: the strong way home
    const int fifth = PnordeTheory::pc(keyNow + 7);
    const bool minorHome = !chords.empty() && PnordeTheory::minorThird(chords.front().quality);
    const auto tense = std::count_if(chords.begin(), chords.end(), [&](const Chord& c) { return PnordeTheory::roleOf(c, keyNow, scale) == PnordeTheory::tension; });
    if (minorHome && tense < 3 && std::none_of(chords.begin(), chords.end(), [&](const Chord& c) { return c.root == fifth && !PnordeTheory::minorThird(c.quality); }))
        chords.push_back({ fifth, notesPerChord > 3 ? static_cast<int>(PnordeChordBuilder::Quality::Dominant7) : static_cast<int>(PnordeChordBuilder::Quality::Major), 0, false, -1 });
    for (auto c : chords)
    {
        if (notesPerChord > 4) c = PnordeTheory::richer(c, keyNow, scale);
        keyTiles.push_back({ c, static_cast<int>(PnordeTheory::roleOf(c, keyNow, scale)), rankOf(c, keyNow), 0, tileVoice(c, who) });
    }
    std::stable_sort(keyTiles.begin(), keyTiles.end(), [](const KeyTile& a, const KeyTile& b) { return a.role != b.role ? a.role < b.role : a.rank < b.rank; });
    int place[3] {};
    for (auto& t : keyTiles) t.place = place[juce::jlimit(0, 2, t.role)]++;
    const auto recipe = tryChords();
    juce::StringArray letters;
    for (const auto& c : recipe) letters.add(nameOf(c));
    tryButton.setButtonText("TRY   " + letters.joinIntoString("  "));
    tryButton.setEnabled(!recipe.empty());
}
// home, away, tension, home - with the first chord of each column.
std::vector<Chord> tryChords() const
{
    const KeyTile* first[3] {};
    for (const auto& t : keyTiles) if (t.place == 0) first[juce::jlimit(0, 2, t.role)] = &t;
    if (first[0] == nullptr || first[1] == nullptr || first[2] == nullptr) return {};
    return { first[0]->chord, first[1]->chord, first[2]->chord, first[0]->chord };
}
// TRY was pressed: write the four chords and play them.
void tryRecipe()
{
    const auto chords = tryChords();
    if (chords.empty()) return;
    PnordeProgression::Progression p;
    for (const auto& c : chords) p.add(c, barBeats(), barBeats());
    source = "home, away, tension, home";
    replaceAll(std::move(p), scaleSelect.getSelectedId() > 1 ? -1 : scaleNow());      // the key stays as it is
    if (sounding != theSong) { if (sounding != nothing) stopPlaying(); playProgression(); }
}
// One tile. A column with more than three chords gets lower ones.
juce::Rectangle<float> tileBounds(const KeyTile& t) const
{
    int most = 3;
    for (const auto& other : keyTiles) most = juce::jmax(most, other.place + 1);
    const float w = 172.0f, h = 304.0f / static_cast<float>(most);
    return { 28.0f + 179.0f * static_cast<float>(t.role), 262.0f + h * static_cast<float>(t.place), w, h - 5.0f };
}
// What is under the mouse?
Spot tileSpot(juce::Point<float> p) const
{
    for (size_t i = 0; i < keyTiles.size(); ++i) if (tileBounds(keyTiles[i]).contains(p)) return { Spot::cell, firstTile + static_cast<int>(i), -1, keyTiles[i].chord };
    return {};
}
// The tile a Spot stands for, or nothing.
const KeyTile* tileAt(const Spot& s) const
{ return s.kind == Spot::cell && juce::isPositiveAndBelow(s.index - firstTile, static_cast<int>(keyTiles.size())) ? &keyTiles[static_cast<size_t>(s.index - firstTile)] : nullptr; }
// How a chord sounds, in one word: the first half of its feel ("dark, at rest" -> "dark").
juce::String moodOf(const Chord& c) const { return feelOf(c).upToFirstOccurrenceOf(",", false, false); }
// Is this one of the first three offers of WHERE NEXT?
bool goodNext(const Chord& c) const
{
    if (!prog.has(selected)) return false;
    for (size_t i = 0; i < nexts.size() && i < 3; ++i)
        if (nexts[i].chord.root == c.root && PnordeTheory::minorThird(nexts[i].chord.quality) == PnordeTheory::minorThird(c.quality)) return true;
    return false;
}
// The three columns.
void paintMyKey(juce::Graphics& g)
{
    static const char* says[3] { "at rest", "on the move", "wants home" };
    const juce::Colour colours[3] { palette.teal, palette.lavender, palette.coral };
    for (int i = 0; i < 3; ++i)
    {
        const juce::Rectangle<float> r(28.0f + 179.0f * static_cast<float>(i), 236.0f, 172.0f, 22.0f);
        const auto body = over(colours[i], 0.55f);
        g.setColour(body); g.fillRect(r);
        const auto ink = PnordeStyle::readableOn(body, palette.ink);
        g.setColour(ink); g.setFont(font(13.0f, true));
        const juce::String name = PnordeTheory::roleName(i);
        PnordeText::draw(g, name, r.withTrimmedLeft(9.0f), juce::Justification::centredLeft);
        g.setFont(font(12.0f));
        PnordeText::draw(g, says[i], r.withTrimmedLeft(18.0f + widthOf(font(13.0f, true), name)), juce::Justification::centredLeft);
        // the way through the columns
        juce::Path arrow;
        const float x = r.getRight() - 15.0f, y = r.getCentreY();
        if (i < 2) arrow.addTriangle(x, y - 5.0f, x, y + 5.0f, x + 8.0f, y); else arrow.addTriangle(x + 8.0f, y - 5.0f, x + 8.0f, y + 5.0f, x, y);
        g.setColour(ink.withAlpha(0.85f)); g.fillPath(arrow);
    }
    const auto now_ = chordAt(selected);
    for (size_t i = 0; i < keyTiles.size(); ++i)
    {
        const auto& t = keyTiles[i];
        const auto r = tileBounds(t);
        const auto colour = colours[juce::jlimit(0, 2, t.role)];
        const bool hot = hover.kind == Spot::cell && hover.index == firstTile + static_cast<int>(i), here = prog.has(selected) && now_.root == t.chord.root && PnordeTheory::minorThird(now_.quality) == PnordeTheory::minorThird(t.chord.quality);
        const auto body = over(colour, hot ? 0.42f : 0.20f), ink = PnordeStyle::readableOn(body, palette.ink);
        const auto shape = PnordeStyle::chamfer(r, 8.0f);
        g.setColour(body); g.fillPath(shape);
        g.setColour(here ? palette.ink : colour); g.strokePath(shape, juce::PathStrokeType(here ? 2.0f : hot ? 1.8f : 1.0f));
        const bool strings = t.voice.strings && t.voice.board.valid, low = r.getHeight() < 90.0f;
        const auto text = r.reduced(10.0f, low ? 4.0f : 7.0f);
        const float words = strings ? 82.0f : text.getWidth();
        g.setColour(ink); g.setFont(font(22.0f, true));
        PnordeText::fitted(g, nameOf(t.chord), text.withWidth(strings ? words : text.getWidth() * 0.56f).withHeight(28.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.5f);
        const juce::String number = sideNameOf(t.chord) + (fits(t.chord) ? "" : " *");
        g.setFont(font(12.0f, true));
        if (strings)
        {
            PnordeText::fitted(g, number, text.withTrimmedTop(29.0f).withSize(words, 15.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
            g.setFont(font(12.0f)); g.setColour(ink.withAlpha(0.86f));
            PnordeText::fitted(g, moodOf(t.chord), text.withTrimmedTop(44.0f).withSize(words, 15.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
        }
        else
        {
            const auto side = text.withTrimmedLeft(text.getWidth() * 0.56f);
            PnordeText::fitted(g, number, side.withHeight(14.0f).toNearestInt(), juce::Justification::centredRight, 1, 0.6f);
            g.setFont(font(12.0f)); g.setColour(ink.withAlpha(0.86f));
            PnordeText::fitted(g, moodOf(t.chord), side.withTrimmedTop(14.0f).withHeight(15.0f).toNearestInt(), juce::Justification::centredRight, 1, 0.6f);
        }
        if (t.voice.count > 0)
        {
            if (strings) PnordeDiagramView::fretboard(g, r.withTrimmedLeft(92.0f).reduced(4.0f, low ? 2.0f : 5.0f), t.voice.board, diagramLook());
            else PnordeDiagramView::keyboard(g, text.withTrimmedTop(low ? 30.0f : 34.0f), t.voice.notes.data(), t.voice.count, diagramLook(), false);
        }
        if (goodNext(t.chord) && !here)
        {   // a small flag: this one follows well
            const auto flag = strings ? juce::Rectangle<float>(text.getX() - 2.0f, r.getBottom() - 21.0f, 74.0f, 15.0f) : juce::Rectangle<float>(r.getCentreX() - 37.0f, r.getBottom() - 9.0f, 74.0f, 14.0f);
            const auto tag = PnordeStyle::chamfer(flag, 4.0f);
            g.setColour(palette.amber); g.fillPath(tag);
            g.setColour(PnordeStyle::readableOn(palette.amber, palette.ink)); g.setFont(font(10.0f, true));
            PnordeText::draw(g, "GOOD NEXT", flag, juce::Justification::centred);
        }
    }
    g.setColour(palette.ink.withAlpha(0.85f)); g.setFont(font(11.0f, true));
    PnordeText::draw(g, "NOTES IN EVERY CHORD", 28, 567, 240, 15, juce::Justification::centredLeft);
    if (std::any_of(keyTiles.begin(), keyTiles.end(), [this](const KeyTile& t) { return !fits(t.chord); }))
    { g.setFont(font(11.0f)); PnordeText::draw(g, "* one note from outside your key: the strong way home", 268, 567, 290, 15, juce::Justification::centredLeft); }
}
