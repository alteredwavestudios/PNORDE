// ============================================================================
// PnordeComposerYours.inl - v0.15.0 COMPOSITION, page 1: the YOUR CHORDS tab
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   A card for every chord of your song with EXACTLY the notes that PNORDE plays: the grip on the
//   neck or the keys, the notes from low to high, what a player calls the shape. This is the tab the
//   page opens with, so you can always learn and play what you have made.
//   (The LEARN page shows examples in your key. They are not your song.)
//
// HOW IT WORKS
//   The notes come from `voices`, the same list that APPLY, PLAY, DRAG CHORDS and the VOICES page
//   use. There is no second calculation that could disagree.
//   Up to eight cards at a time; the page follows the selected chord and PLAY.
//   A card is a Spot::shape with voice = yourCard, so the big picture and the click work as elsewhere.
//
// HOW TO CHANGE IT
//   how the cards are laid out      yourGrid(), yourBounds()
//   what stands on a card           paintExact() (YOUR SONG on the LEARN page uses it, too)
//   the names of the shapes         PnordeShapeBook.h
// ============================================================================
static constexpr int yourChords = PnordeTheory::pageCount + 1, yourMost = 8, yourCard = 10;      // chordTab / cards at a time / Spot::voice
int yourFirst = 0;                                       // the first card that is shown
juce::TextButton yourBack, yourNext;

void makeYours()
{
    button(chordsPage, yourBack, "<", "The chords before these.", [this] { yourFirst = juce::jmax(0, yourFirst - yourMost); refreshYours(); repaint(); });
    button(chordsPage, yourNext, ">", "The chords after these.", [this] { yourFirst += yourMost; refreshYours(); repaint(); });
}
void placeYours() { yourBack.setBounds(28, 587, 30, 22); yourNext.setBounds(528, 587, 30, 22); }
// Is this tab open?
bool yours() const { return chordTab == yourChords; }
// Buttons, and the right eight chords.
void refreshYours()
{
    yourFirst = juce::jlimit(0, juce::jmax(0, (prog.size() - 1) / yourMost * yourMost), yourFirst / yourMost * yourMost);
    const bool several = page == chordsPage && yours() && prog.size() > yourMost;
    yourBack.setVisible(several); yourNext.setVisible(several);
    yourBack.setEnabled(yourFirst > 0); yourNext.setEnabled(yourFirst + yourMost < prog.size());
}
// Turns the page until this chord can be seen.
void showYours(int block) { if (block >= 0 && block / yourMost * yourMost != yourFirst) { yourFirst = block / yourMost * yourMost; refreshYours(); } }
// Where all cards stand together.
juce::Rectangle<float> yourArea() const { return { 28.0f, 236.0f, 530.0f, prog.size() > yourMost ? 346.0f : 374.0f }; }
// How many columns and rows.
std::pair<int, int> yourGrid() const
{
    const int n = juce::jmin(yourMost, prog.size() - yourFirst), all = juce::jmin(yourMost, prog.size());
    const int size = prog.size() > yourMost ? yourMost : juce::jmax(n, all);
    return size <= 2 ? std::pair { juce::jmax(1, size), 1 } : size <= 4 ? std::pair { 2, 2 } : size <= 6 ? std::pair { 3, 2 } : std::pair { 4, 2 };
}
// The card of one chord (empty = not on this page).
juce::Rectangle<float> yourBounds(int block) const
{
    const int i = block - yourFirst;
    if (i < 0 || i >= yourMost || !prog.has(block)) return {};
    const auto [columns_, rows] = yourGrid();
    const auto a = yourArea();
    const float w = (a.getWidth() + 6.0f) / static_cast<float>(columns_), h = (a.getHeight() + 6.0f) / static_cast<float>(rows);
    return { a.getX() + w * static_cast<float>(i % columns_), a.getY() + h * static_cast<float>(i / columns_), w - 6.0f, h - 6.0f };
}
Spot yourSpot(juce::Point<float> p) const
{
    for (int b = yourFirst; b < juce::jmin(prog.size(), yourFirst + yourMost); ++b) if (yourBounds(b).contains(p) && b < static_cast<int>(voices.size())) return { Spot::shape, b, yourCard, chordAt(b) };
    return {};
}
// The notes that sound, from low to high: "E2  B2  G3".
juce::String soundingNotes(int block) const
{
    juce::StringArray list;
    const auto& v = voices[static_cast<size_t>(block)];
    for (int k = 0; k < v.count; ++k) list.add(noteOf(chordAt(block), v.notes[static_cast<size_t>(k)]));
    return list.joinIntoString("  ");
}
// What a player calls the shape, on strings with the frets: "x02210   open A shape".
juce::String shapeWords(int block) const
{
    const auto& v = voices[static_cast<size_t>(block)];
    if (v.count == 0) return {};
    const bool grip = v.strings && v.board.valid;
    if (v.strings && !grip) return "played as notes, no grip";
    if (grip && PnordeDiagramView::onlyNear(v.board)) return juce::String(PnordeChordDiagram::shapeText(v.board)) + "    nearest shape";      // v0.20.0: these notes do not fit one hand here
    return (grip && !PnordeSheetMusic::on() ? juce::String(PnordeChordDiagram::shapeText(v.board)) + "    " : juce::String()) + juce::String(PnordeShapeBook::nameOf(chordAt(block), v));
}
// One chord of the song, exactly as it sounds.
void paintExact(juce::Graphics& g, juce::Rectangle<float> r, int block, bool hot)
{
    if (r.isEmpty() || !juce::isPositiveAndBelow(block, static_cast<int>(voices.size()))) return;
    const auto c = chordAt(block);
    const auto& v = voices[static_cast<size_t>(block)];
    const auto colour = roleColour(c);
    const bool lit = playingBlock == block, here = selected == block;
    const auto back = over(colour, lit ? 0.50f : hot ? 0.28f : here ? 0.22f : 0.12f);
    g.setColour(back); g.fillRect(r);
    g.setColour(colour); g.fillRect(r.withHeight(3.0f));
    if (here || hot) { g.setColour(here ? palette.ink : colour); g.drawRect(r, here ? 1.6f : 1.2f); }
    const auto ink = PnordeStyle::readableOn(back, palette.ink);
    auto body = r.reduced(7.0f, 4.0f).withTrimmedTop(3.0f);
    const bool wide = r.getWidth() > 200.0f;
    auto head = body.removeFromTop(wide ? 27.0f : 22.0f).toNearestInt();
    const auto big = font(wide ? 21.0f : 17.0f, true);
    g.setColour(ink.withAlpha(0.65f)); g.setFont(PnordeFonts::mono(10.0f, false));
    PnordeText::draw(g, juce::String(block + 1), head.removeFromLeft(block > 8 ? 18 : 12), juce::Justification::centredLeft);
    g.setColour(ink); g.setFont(big);
    const int name = juce::jmin(static_cast<int>(widthOf(big, nameOf(c))) + 8, head.getWidth() * 3 / 4);
    PnordeText::fitted(g, nameOf(c), head.removeFromLeft(name), juce::Justification::centredLeft, 1, 0.5f);
    g.setFont(font(12.0f, true)); g.setColour(ink.withAlpha(0.85f));
    PnordeText::fitted(g, sideNameOf(c), head, juce::Justification::centredRight, 1, 0.5f);
    auto foot = body.removeFromBottom(wide ? 34.0f : 31.0f);
    g.setColour(ink); g.setFont(font(wide ? 13.0f : 11.5f, true));
    PnordeText::fitted(g, soundingNotes(block), foot.removeFromTop(16.0f).toNearestInt(), juce::Justification::centred, 1, 0.5f);
    g.setFont(font(wide ? 12.0f : 11.0f)); g.setColour(ink.withAlpha(0.88f));
    PnordeText::fitted(g, shapeWords(block), foot.toNearestInt(), juce::Justification::centred, 1, 0.55f);
    const auto letters = namesOf(c);
    if (v.strings && v.board.valid) PnordeDiagramView::fretboard(g, body.reduced(1.0f, 2.0f), v.board, diagramLook(), 1.0f, nullptr, &letters);
    else PnordeDiagramView::keyboard(g, PnordeDiagramView::keysBox(body.reduced(0.0f, 3.0f), juce::jmax(56.0f, body.getWidth() * 0.46f)), v.notes.data(), v.count, diagramLook(),
                                     result.performer == PnordeBand::piano || result.performer == PnordeBand::keys, 1.0f, nullptr, &letters);
}
// YOUR CHORDS: every chord of the song with the exact shape you play.
void paintYours(juce::Graphics& g)
{
    if (prog.empty())
    {
        g.setColour(palette.middle.withAlpha(0.22f)); g.fillRect(yourArea());
        g.setColour(palette.ink); g.setFont(font(17.0f, true));
        PnordeText::draw(g, "No chords yet.", yourArea().withTrimmedBottom(60.0f), juce::Justification::centred);
        g.setFont(font(13.0f)); g.setColour(palette.ink.withAlpha(0.85f));
        PnordeText::draw(g, "Press GENERATE, or pick your own from MY KEY.", yourArea().withTrimmedTop(20.0f), juce::Justification::centred);
        return;
    }
    if (static_cast<int>(voices.size()) != prog.size())
    { g.setColour(palette.ink.withAlpha(0.85f)); g.setFont(font(13.0f)); PnordeText::draw(g, "The melody uses your CHORD lane now (MELODY page), so these chords are resting.", yourArea(), juce::Justification::centred); return; }
    for (int b = yourFirst; b < juce::jmin(prog.size(), yourFirst + yourMost); ++b) paintExact(g, yourBounds(b), b, hover.kind == Spot::shape && hover.voice == yourCard && hover.index == b);
    if (prog.size() > yourMost)
    {
        g.setColour(palette.ink.withAlpha(0.9f)); g.setFont(font(12.0f, true));
        PnordeText::draw(g, "CHORDS " + juce::String(yourFirst + 1) + " - " + juce::String(juce::jmin(prog.size(), yourFirst + yourMost)) + " OF " + juce::String(prog.size()), 62, 587, 462, 22, juce::Justification::centred);
    }
}
