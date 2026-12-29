// ============================================================================
// PnordeComposerCards.inl - v0.18.0 COMPOSITION, page 3: one card for every chord
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT DOES
//   The STRUM page shows your song as a row of cards, one for every chord, also when a strum
//   comes again. A card has
//     its chord      name, place in the key, bar and length
//     its strum      the field with the small triangle. Same strum = same colour
//     a picture      SHOW decides which one, for all cards:
//                      STROKES  what really sounds: arrow = a stroke down or up the strings (tall =
//                               loud), dot = one note, bar = several notes together (thick = loud).
//                               Dots and bars stand as high as they sound
//                      TAB      the numbers for your fingers (NOTES: a piano roll, for keys)
//                      SHAPES   the shape on your instrument (or its notes on a staff: SHEET MUSIC, at the top)
//                      SHEET    the strum as sheet music (v0.20.0, PnordeSheetMusic.h)
//     triangle       hear this chord with its strum
//     padlock        closed = it keeps its strum when NEW PERFORMANCE plays new ones
//     six arrows     (mouse on the card) SEMITONE, SCALE, OCTAVE for this chord
//   Click a card: the list of strums opens for this chord. Drag it onto another card: its strum
//   goes there. Drag it between two cards: the chord moves. Right-click: everything else.
//   More chords than fit? The mouse wheel, the bar below, the arrow keys. PLAY turns the pages.
//
// HOW IT WORKS
//   The row stands in for the strip of chords, which the other pages have at the same place:
//   cardsShown() says which of the two is on the screen. While the list of strums is open it is the strip.
//   layoutCards() works out where every card begins (`cardLefts`), cardsLeft is how far the row is
//   scrolled. refreshCards() collects which strums each chord plays (`cardStrums`): a chord of several
//   bars may have more than one. STROKES draws `marks`, the strokes of the tape that PLAY plays.
//
// HOW TO CHANGE IT
//   how wide a card is        cardLeast, cardMost, cardUnits()
//   what stands on a card     paintSongCard()
//   another picture           CardView, its button in makeCards(), a case in paintSongCard() and cardLine()
//   another thing to click    CardPart, songCardSpot(), cardTip(), cardDown()
// ============================================================================
enum CardView { strokesView = 0, tabView, shapesView, sheetView, cardViewCount };      // saved with your preferences: new ones go to the end
enum CardPart { cardWhole = 0, cardPicture, cardHear, cardLock, cardArrow = 10 };         // Spot::voice. cardArrow + 0..5: like PnordeChordStrip::Button
int cardView = strokesView;                              // it belongs to you, not to one song (onCardView)
std::array<juce::TextButton, cardViewCount> viewButtons;
juce::ScrollBar cardsBar { false };
// Tells the row when its scroll bar is moved.
struct CardsScrolled final : juce::ScrollBar::Listener
{ std::function<void(double)> moved; void scrollBarMoved(juce::ScrollBar*, double to) override { if (moved) moved(to); } } cardsScrolled;
float cardsLeft = 0.0f;                                  // how far the row is scrolled
std::vector<float> cardLefts;                            // where every card begins; the last number: where one more would
// One strum of a chord: when it plays (in quarter notes of the song) and in which bars.
struct CardStrum { int packed = 0; std::vector<std::pair<double, double>> runs; std::vector<int> bars; };
std::vector<std::vector<CardStrum>> cardStrums;
struct CardTab { PnordeDiagramView::Picture picture; PnordeChordDiagram::Strip strip; int first = 0, steps = 0, shown = -1; };      // steps: of the whole strum; it shows `shown` of them from `first` on
std::vector<std::array<CardTab, 3>> cardTabs;            // the tablature, made when a card is drawn
std::vector<int> songStrums;                             // every strum of the song once: its place is its colour

static constexpr float cardGap = 8.0f, cardLeast = 198.0f, cardMost = 282.0f;
static juce::Rectangle<float> cardsArea() { return { 28.0f, 146.0f, 866.0f, 250.0f }; }
// Are the cards on the screen (and not the strip)?
bool cardsShown() const { return page == strumPage && !picker.isVisible(); }

void makeCards()
{
    static const char* names[cardViewCount] { "STROKES", "TAB", "SHAPES", "SHEET" };
    for (int v = 0; v < cardViewCount; ++v) button(strumPage, viewButtons[static_cast<size_t>(v)], names[v], {}, [this, v] { showCardView(v); if (onCardView) onCardView(v); });
    viewButtons[strokesView].setTooltip("The strokes of every chord, as they really sound. Arrow = a stroke down or up the strings, tall = loud. Dot = one note, bar = several notes together: thick = loud, the higher, the higher they sound.");
    viewButtons[shapesView].setTooltip("The shape of every chord on your instrument.");
    viewButtons[sheetView].setTooltip("Every strum as sheet music: which notes, how long, and when to rest.");
    add(strumPage, cardsBar);
    cardsBar.setAutoHide(false); cardsBar.addListener(&cardsScrolled);
    cardsScrolled.moved = [this](double to) { scrollCardsTo(static_cast<float>(to)); };
}
void placeCards()
{
    int x = 280;
    for (auto& b : viewButtons) { b.setBounds(x, 112, 82, 26); x += 85; }
    cardsBar.setBounds(28, 401, 866, 13);
}
void showCardView(int v)
{
    cardView = juce::jlimit(0, cardViewCount - 1, v);
    for (int i = 0; i < cardViewCount; ++i)
    {
        auto& b = viewButtons[static_cast<size_t>(i)];
        const auto colour = i == cardView ? palette.lavender : palette.middle;
        b.setColour(juce::TextButton::buttonColourId, colour); b.setColour(juce::TextButton::textColourOffId, PnordeStyle::readableOn(colour, palette.ink));
    }
    showTopSwitches();      // SHEET MUSIC belongs to SHAPES only
    zoom.leave(); repaint();
}

// ---- where the cards are -------------------------------------------------------------------------------
// A chord of two or three bars gets a wider card.
float cardUnits(int i) const { const int bar = barBeats(); return 1.0f + 0.6f * static_cast<float>(juce::jlimit(1, 3, (prog.blocks[static_cast<size_t>(i)].beats + bar - 1) / bar) - 1); }
void layoutCards()
{
    const int n = prog.size();
    float units = 0.0f;
    for (int i = 0; i < n; ++i) units += cardUnits(i);
    const float one = n > 0 ? juce::jlimit(cardLeast, cardMost, std::floor((cardsArea().getWidth() - cardGap * static_cast<float>(n - 1)) / units)) : cardMost;
    cardLefts.assign(1, 0.0f);
    for (int i = 0; i < n; ++i) cardLefts.push_back(cardLefts.back() + std::floor(one * cardUnits(i)) + cardGap);
    cardsBar.setRangeLimits(0.0, juce::jmax(cardsArea().getWidth(), cardsWide()), juce::dontSendNotification);
    scrollCardsTo(cardsLeft);
}
// How wide the whole row is, with the part that is scrolled away.
float cardsWide() const { return cardLefts.size() > 1 ? cardLefts.back() - cardGap : 0.0f; }
bool cardsScroll() const { return cardsWide() > cardsArea().getWidth() + 0.5f; }
// Where the card of a chord is right now (perhaps outside the row).
juce::Rectangle<float> songCardBounds(int i) const
{
    if (!juce::isPositiveAndBelow(i, static_cast<int>(cardLefts.size()) - 1)) return {};
    const auto a = cardsArea(); const float from = cardLefts[static_cast<size_t>(i)];
    return { a.getX() + from - cardsLeft, a.getY(), cardLefts[static_cast<size_t>(i) + 1] - from - cardGap, a.getHeight() };
}
// Can the whole card be seen?
bool inSight(int i) const { const auto r = songCardBounds(i), a = cardsArea(); return !r.isEmpty() && r.getX() >= a.getX() - 1.0f && r.getRight() <= a.getRight() + 1.0f; }
// Scrolls the row, but never past its ends.
void scrollCardsTo(float left)
{
    const float before = cardsLeft;
    cardsLeft = std::round(juce::jlimit(0.0f, juce::jmax(0.0f, cardsWide() - cardsArea().getWidth()), left));
    cardsBar.setCurrentRange(cardsLeft, cardsArea().getWidth(), juce::dontSendNotification);
    if (juce::exactlyEqual(before, cardsLeft) || !cardsShown()) return;
    zoom.leave(); repaint(cardsArea().expanded(4.0f).toNearestInt());
}
// The mouse wheel over the row. Returns false when it is somewhere else.
bool scrollCards(juce::Point<float> p, const juce::MouseWheelDetails& wheel)
{
    if (!cardsShown() || !cardsScroll() || !cardsArea().expanded(0.0f, 6.0f).contains(p)) return false;
    const float by = std::abs(wheel.deltaX) > std::abs(wheel.deltaY) ? wheel.deltaX : wheel.deltaY;
    scrollCardsTo(cardsLeft - by * 420.0f);
    hover = spotAt(p); repaint(cardsArea().expanded(4.0f).toNearestInt());
    return true;
}
// Brings a card into sight.
void showSongCard(int i)
{
    if (!juce::isPositiveAndBelow(i, static_cast<int>(cardLefts.size()) - 1) || inSight(i)) return;
    const float from = cardLefts[static_cast<size_t>(i)], to = cardLefts[static_cast<size_t>(i) + 1] - cardGap;
    scrollCardsTo(from < cardsLeft ? from : to - cardsArea().getWidth());
}
// PLAY goes on to another chord: the row turns the page, unless you scrolled away to look at something else.
void followCards(int before, int now)
{
    if (now < 0 || inSight(now) || (prog.has(before) && !inSight(before) && !songCardBounds(before).intersects(cardsArea()))) return;
    scrollCardsTo(cardLefts[static_cast<size_t>(juce::jmin(now, static_cast<int>(cardLefts.size()) - 1))]);
}
// The parts of a card.
static juce::Rectangle<float> cardLockBox(juce::Rectangle<float> r) { return { r.getRight() - 27.0f, r.getY() + 7.0f, 20.0f, 20.0f }; }
static juce::Rectangle<float> cardHearBox(juce::Rectangle<float> r) { return { r.getRight() - 53.0f, r.getY() + 7.0f, 23.0f, 20.0f }; }
static juce::Rectangle<float> cardStrumBox(juce::Rectangle<float> r) { return { r.getX() + 6.0f, r.getY() + 31.0f, r.getWidth() - 12.0f, 23.0f }; }
static juce::Rectangle<float> cardPictureBox(juce::Rectangle<float> r) { return { r.getX() + 7.0f, r.getY() + 60.0f, r.getWidth() - 14.0f, r.getHeight() - 90.0f }; }
static juce::Rectangle<float> cardFoot(juce::Rectangle<float> r) { return { r.getX() + 6.0f, r.getBottom() - 26.0f, r.getWidth() - 12.0f, 21.0f }; }
// The arrows of a card: SEMITONE down and up, SCALE down and up, OCTAVE down and up.
static juce::Rectangle<float> cardArrowBox(juce::Rectangle<float> r, int b)
{
    const auto foot = cardFoot(r);
    const float w = foot.getWidth() / 3.0f, x = foot.getX() + w * static_cast<float>(b / 2);
    return { b % 2 == 0 ? x + 1.0f : x + w - 18.0f, foot.getY(), 17.0f, foot.getHeight() };
}
// What is under the mouse: the card, its strum or its notes.
Spot songCardSpot(juce::Point<float> p) const
{
    if (!cardsArea().contains(p)) return {};
    for (int i = 0; i < prog.size(); ++i)
    {
        const auto r = songCardBounds(i);
        if (!r.contains(p)) continue;
        if (cardsRest()) return { Spot::songCard, i, cardWhole, {} };
        if (cardHearBox(r).expanded(2.0f, 3.0f).contains(p)) return { Spot::songCard, i, cardHear, {} };
        if (cardLockBox(r).expanded(3.0f).contains(p)) return { Spot::songCard, i, cardLock, {} };
        for (int b = 0; b < 6; ++b) if (cardArrowBox(r, b).expanded(1.0f, 3.0f).contains(p)) return { Spot::songCard, i, cardArrow + b, {} };
        return { Spot::songCard, i, cardPictureBox(r).contains(p) ? cardPicture : cardWhole, {} };
    }
    return {};
}
// The chords are silent now: a melody alone, or a melody over your CHORD lane.
bool cardsRest() const { return overLaneNow() || !result.valid || result.mode == PnordeBand::melodyOnly || static_cast<int>(voices.size()) != prog.size(); }

// ---- the mouse -----------------------------------------------------------------------------------------
juce::String cardTip(const Spot& s) const
{
    if (cardsRest()) return "This chord is resting: the melody plays alone now (page 4).";
    if (s.voice == cardHear) return sounding == theSong ? "PLAY goes on from this chord." : strumsOn ? "Hear this chord with its strum. Click again to stop." : "Hear this chord.";
    if (s.voice == cardLock) return isLocked(s.index) ? "Locked: this chord keeps its strum. Click to unlock it and let PNORDE choose." : "Unlocked: PNORDE chooses the strum. Click to lock it, and the chord keeps its strum when you press NEW PERFORMANCE.";
    switch (s.voice - cardArrow)
    {
        case PnordeChordStrip::semitoneDown: return "This chord half a step lower. It stays the same kind of chord.";
        case PnordeChordStrip::semitoneUp: return "This chord half a step higher. It stays the same kind of chord.";
        case PnordeChordStrip::scaleDown: return "This chord one step down in your scale. Major may become minor, and the other way round.";
        case PnordeChordStrip::scaleUp: return "This chord one step up in your scale. Major may become minor, and the other way round.";
        case PnordeChordStrip::octaveDown: return "This chord an octave lower.";
        case PnordeChordStrip::octaveUp: return "This chord an octave higher.";
        default: break;
    }
    return nameOf(chordAt(s.index)) + (strumsOn ? "  plays  " + juce::String(PnordeStrum::pattern(strumOf(s.index)).name) : juce::String("  is a BLOCK chord"))
         + "\nClick to choose its strum. Drag it onto another chord to copy the strum there, or between two chords to move it. Right-click for more.";
}
void cardDown(const Spot& s)
{
    if (s.voice == cardHear) hearCardOf(s.index);
    else if (s.voice == cardLock) toggleLock(s.index);
    else if (s.voice >= cardArrow) moveChord(s.index, (s.voice - cardArrow) / 2, (s.voice - cardArrow) % 2 == 0 ? -1 : 1);
    else { select(s.index); drag.kind = Drag::card; drag.index = s.index; drag.chord = chordAt(s.index); }
}
// Where a dragged card would go: onto another one (its strum), or between two (the chord moves).
Drop cardDropAt(juce::Point<float> p) const
{
    if (!cardsArea().expanded(0.0f, 14.0f).contains(p)) return {};
    for (int i = 0; i < prog.size(); ++i)
    {
        const auto r = songCardBounds(i).expanded(cardGap * 0.5f, 0.0f);
        if (p.x < r.getX() || p.x >= r.getRight()) continue;
        const float part = (p.x - r.getX()) / r.getWidth();
        if (part > 0.2f && part < 0.8f) return i == drag.index || cardsRest() ? Drop {} : Drop { i, -1 };
        const int before = part < 0.5f ? i : i + 1;
        return before == drag.index || before == drag.index + 1 ? Drop {} : Drop { -1, before };
    }
    return prog.empty() || p.x < cardsArea().getX() || drag.index == prog.size() - 1 ? Drop {} : Drop { -1, prog.size() };
}
// The line between two cards.
juce::Rectangle<float> cardMark(int before) const
{
    const auto r = songCardBounds(before < prog.size() ? before : prog.size() - 1);
    return { (before < prog.size() ? r.getX() : r.getRight() + cardGap) - cardGap * 0.5f - 1.5f, r.getY(), 3.0f, r.getHeight() };
}
// A card that is dragged to the edge scrolls the row.
void scrollWhileDragging(juce::Point<float> p)
{
    const auto a = cardsArea();
    if (!cardsScroll() || p.y < a.getY() - 20.0f || p.y > a.getBottom() + 30.0f) return;
    if (p.x < a.getX() + 30.0f) scrollCardsTo(cardsLeft - 22.0f); else if (p.x > a.getRight() - 30.0f) scrollCardsTo(cardsLeft + 22.0f);
}

// ---- after every change ----------------------------------------------------------------------------------
void refreshCards()
{
    const int n = prog.size();
    cardStrums.assign(static_cast<size_t>(n), {}); cardTabs.resize(static_cast<size_t>(n)); songStrums.clear();
    const double slot = result.valid && !result.chords.empty() ? PnordeMidiExport::slotBeatsOf(result) : 1.0, bar = PnordeMeter::barBeats(meterNow);
    for (int s = 0; s < static_cast<int>(slotBlock.size()); ++s)
    {
        const int block = slotBlock[static_cast<size_t>(s)];
        if (!prog.has(block)) continue;
        const int packed = strumsOn ? packedOfSlot(s) : 0;
        const double from = slot * s;
        auto& list = cardStrums[static_cast<size_t>(block)];
        auto one = std::find_if(list.begin(), list.end(), [packed](const CardStrum& c) { return c.packed == packed; });
        if (one == list.end()) { list.push_back({ packed, {}, {} }); one = list.end() - 1; }
        if (!one->runs.empty() && std::abs(one->runs.back().second - from) < 1.0e-6) one->runs.back().second = from + slot; else one->runs.push_back({ from, from + slot });
        if (const int number = static_cast<int>(from / bar + 1.0e-6) + 1; one->bars.empty() || one->bars.back() != number) one->bars.push_back(number);
        if (const int pattern = PnordeStrum::patternOf(packed); std::find(songStrums.begin(), songStrums.end(), pattern) == songStrums.end()) songStrums.push_back(pattern);
    }
    viewButtons[tabView].setButtonText(stringed() ? "TAB" : "NOTES");
    viewButtons[tabView].setTooltip(stringed() ? "Tablature: which fret on which string, stroke by stroke." : "Which notes, stroke by stroke. Above: the right hand, below: the left one.");
    layoutCards();
}
// The same strum has the same colour on every card.
juce::Colour strumColour(int pattern) const
{
    const juce::Colour colours[] { palette.teal, palette.amber, palette.lavender, palette.coral };
    const auto at = std::find(songStrums.begin(), songStrums.end(), pattern);
    return colours[static_cast<size_t>(at - songStrums.begin()) % 4];
}

// ---- drawing -----------------------------------------------------------------------------------------------
void paintCards(juce::Graphics& g)
{
    const auto area = cardsArea();
    if (prog.empty())
    {
        g.setColour(palette.middle.withAlpha(0.22f)); g.fillRect(area);
        g.setColour(palette.ink); g.setFont(font(17.0f, true));
        PnordeText::draw(g, "No chords yet.  Page 1 has them:  GENERATE,  or pick your own.", area, juce::Justification::centred);
        return;
    }
    juce::Graphics::ScopedSaveState keep(g);
    g.reduceClipRegion(area.expanded(1.0f, 1.0f).toNearestInt());
    for (int i = 0; i < prog.size(); ++i)
        if (const auto r = songCardBounds(i); r.intersects(area) && g.clipRegionIntersects(r.expanded(2.0f).toNearestInt())) paintSongCard(g, r, i);
}
// One card: the name of the chord, how to hold it, and its strum.
void paintSongCard(juce::Graphics& g, juce::Rectangle<float> r, int i)
{
    const auto c = chordAt(i);
    const auto colour = roleColour(c);
    const bool rest = cardsRest(), lit = playingBlock == i, here = selected == i, hot = hover.kind == Spot::songCard && hover.index == i && !drag.moved;
    const bool moving = drag.kind == Drag::card && drag.moved && drag.index == i;
    const auto on = [&](int part) { return hot && hover.voice == part; };
    const auto back = over(colour, rest ? 0.06f : lit ? 0.40f : hot ? 0.20f : 0.11f);
    const auto ink = PnordeStyle::readableOn(back, palette.ink).withMultipliedAlpha(rest || moving ? 0.5f : 1.0f);
    g.setColour(back); g.fillRect(r);
    g.setColour(colour.withMultipliedAlpha(rest ? 0.45f : 1.0f)); g.fillRect(r.withHeight(3.0f));
    g.setColour(here ? palette.ink : colour.withAlpha(hot ? 1.0f : 0.55f)); g.drawRect(r, here ? 1.8f : 1.0f);
    // the chord
    auto head = r.toNearestInt().withTrimmedLeft(8).withHeight(24).translated(0, 5).withTrimmedRight(rest ? 6 : 56);
    const auto big = font(19.0f, true);
    g.setColour(ink); g.setFont(big);
    const int name = juce::jmin(juce::roundToInt(widthOf(big, nameOf(c))) + 8, head.getWidth() * 3 / 4);
    PnordeText::fitted(g, nameOf(c), head.removeFromLeft(name), juce::Justification::centredLeft, 1, 0.5f);
    g.setFont(font(11.5f, true)); g.setColour(ink.withMultipliedAlpha(0.8f));
    PnordeText::fitted(g, sideNameOf(c) + (fits(c) ? "" : " *"), head, juce::Justification::centredLeft, 1, 0.5f);
    if (rest)
    {
        g.setFont(font(12.0f)); PnordeText::fitted(g, "resting: the melody plays alone", r.toNearestInt().withTrimmedTop(80).withHeight(40).reduced(8, 0), juce::Justification::centred, 2, 0.8f);
        paintCardWords(g, r, i, ink);
        return;
    }
    const auto chip = [&](juce::Rectangle<float> box, bool bright)
    { const auto face = over(palette.amber, bright ? 0.75f : 0.16f); g.setColour(face); g.fillRect(box); g.setColour(palette.amber.withAlpha(bright ? 1.0f : 0.6f)); g.drawRect(box, 1.0f); g.setColour(PnordeStyle::readableOn(face, palette.ink)); };
    // hear it
    const bool sounds = sounding == aRhythm && heardCard == i;
    chip(cardHearBox(r), sounds || on(cardHear));
    const auto mark = cardHearBox(r).withSizeKeepingCentre(8.0f, 9.0f);
    if (sounds) g.fillRect(mark); else { juce::Path t; t.addTriangle(mark.getX(), mark.getY() - 0.5f, mark.getX(), mark.getBottom() + 0.5f, mark.getRight() + 1.0f, mark.getCentreY()); g.fillPath(t); }
    // the padlock
    const bool shut = isLocked(i);
    if (shut || on(cardLock)) chip(cardLockBox(r), shut); else g.setColour(ink.withMultipliedAlpha(0.7f));
    paintPadlock(g, cardLockBox(r).withSizeKeepingCentre(11.0f, 14.0f), shut);
    // its strum
    const int pattern = strumsOn ? strumOf(i) : 0;
    const auto field = cardStrumBox(r);
    const auto tone = strumsOn ? strumColour(pattern) : palette.middle;
    const auto face = over(tone, on(cardWhole) || on(cardPicture) ? 0.55f : 0.36f);
    g.setColour(face); g.fillRect(field); g.setColour(tone); g.fillRect(field.withWidth(4.0f));
    const auto words = PnordeStyle::readableOn(face, palette.ink);
    const auto& strums = cardStrums[static_cast<size_t>(i)];
    juce::String text = strumsOn ? juce::String(PnordeStrum::pattern(pattern).name) : juce::String("BLOCK");
    if (strums.size() > 1) text << "  +" << static_cast<int>(strums.size()) - 1;
    g.setColour(words); g.setFont(font(13.0f, true));
    PnordeText::fitted(g, text, field.toNearestInt().withTrimmedLeft(10).withTrimmedRight(18), juce::Justification::centredLeft, 1, 0.6f);
    juce::Path open; const float ox = field.getRight() - 12.0f, oy = field.getCentreY();
    open.addTriangle(ox - 4.5f, oy - 2.5f, ox + 4.5f, oy - 2.5f, ox, oy + 3.5f); g.fillPath(open);
    // the picture
    const auto picture = cardPictureBox(r);
    const PnordeDiagramView::Look look { back, ink, palette.teal, palette.amber, palette.coral };
    if (cardView == shapesView) paintShape(g, picture.withTrimmedBottom(16.0f), i, look);
    else if (cardView == tabView || cardView == sheetView) paintTab(g, picture, i, look);
    else paintStrokes(g, picture, i, look);
    if (cardView == shapesView)
    { g.setColour(ink.withMultipliedAlpha(0.85f)); g.setFont(font(11.0f)); PnordeText::fitted(g, shapeWords(i), picture.toNearestInt().removeFromBottom(15), juce::Justification::centred, 1, 0.55f); }
    // below: the arrows, or where the chord stands
    if (!hot && !(here && !drag.moved)) { paintCardWords(g, r, i, ink); return; }
    static const char* captions[3] { "SEMI", "SCALE", "OCT" };
    for (int b = 0; b < 6; ++b) PnordeArrows::paint(g, palette, cardArrowBox(r, b), b < 4 ? (b % 2 == 0 ? PnordeArrows::left : PnordeArrows::right) : b % 2 == 0 ? PnordeArrows::down : PnordeArrows::up, on(cardArrow + b));
    g.setColour(ink); g.setFont(font(9.5f, true));
    for (int k = 0; k < 3; ++k)
    {
        const auto a = cardArrowBox(r, k * 2), b = cardArrowBox(r, k * 2 + 1);
        PnordeText::fitted(g, captions[k], juce::Rectangle<float>(a.getRight(), a.getY(), b.getX() - a.getRight(), a.getHeight()).toNearestInt(), juce::Justification::centred, 1, 0.6f);
    }
}
// "bar 3    2 beats", and FIXED when the chord does not follow GLOBAL OCTAVE.
void paintCardWords(juce::Graphics& g, juce::Rectangle<float> r, int i, juce::Colour ink)
{
    const int bar = barBeats(), start = prog.startOf(i), beats = prog.blocks[static_cast<size_t>(i)].beats;
    const auto foot = cardFoot(r).toNearestInt();
    juce::String where = "bar " + juce::String(start / bar + 1);
    if (start % bar != 0) where << ", beat " << start % bar + 1;
    const juce::String length = beats % bar == 0 ? juce::String(beats / bar) + (beats == bar ? " bar" : " bars") : juce::String(beats) + (beats == 1 ? " beat" : " beats");
    g.setColour(ink.withMultipliedAlpha(0.75f)); g.setFont(font(11.0f));
    PnordeText::fitted(g, where, foot.reduced(3, 0), juce::Justification::centredLeft, 1, 0.7f);
    PnordeText::fitted(g, length, foot.reduced(3, 0), juce::Justification::centredRight, 1, 0.7f);
    if (followsOctave(i) || slotBlock.empty()) return;
    const auto badge = foot.withSizeKeepingCentre(38, 13);
    g.setColour(palette.amber); g.fillRect(badge); g.setColour(palette.amber.contrasting(1.0f)); g.setFont(font(9.0f, true));
    PnordeText::draw(g, "FIXED", badge, juce::Justification::centred);
}
// Closed and filled = this chord keeps its strum. In the colour that is set.
static void paintPadlock(juce::Graphics& g, juce::Rectangle<float> r, bool shut)
{
    const auto body = r.withTrimmedTop(r.getHeight() * 0.45f);
    juce::Path bow; bow.addArc(r.getX() + 2.2f + (shut ? 0.0f : 3.4f), r.getY() + 0.8f, r.getWidth() - 4.4f, 11.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
    g.strokePath(bow, juce::PathStrokeType(1.7f));
    if (shut) g.fillRect(body); else g.drawRect(body, 1.3f);
}
// A chord that is struck once and held: a long bar for every note, the lowest one at the bottom.
void paintHeld(juce::Graphics& g, juce::Rectangle<float> area, int block, const PnordeDiagramView::Look& look)
{
    const auto& v = voices[static_cast<size_t>(block)];
    if (v.count < 1) return;
    const float step = juce::jmin(24.0f, area.getHeight() / static_cast<float>(v.count)), top = area.getCentreY() - step * static_cast<float>(v.count) * 0.5f;
    for (int k = 0; k < v.count; ++k)
    {
        const juce::Rectangle<float> bar(area.getX(), top + step * static_cast<float>(v.count - 1 - k) + step * 0.17f, area.getWidth(), step * 0.66f);
        const auto colour = k == 0 ? look.left : look.right;
        g.setColour(colour); g.fillRect(bar);
        g.setColour(colour.contrasting(1.0f)); g.setFont(font(juce::jmin(12.0f, step * 0.60f), true));
        PnordeText::draw(g, noteOf(chordAt(block), v.notes[static_cast<size_t>(k)]), bar.withTrimmedLeft(5.0f), juce::Justification::centredLeft);
    }
}
// STROKES: every stroke of this chord where it falls, with the count below. The one that sounds now lights up.
void paintStrokes(juce::Graphics& g, juce::Rectangle<float> area, int block, const PnordeDiagramView::Look& look)
{
    const int from = prog.startOf(block), beats = prog.blocks[static_cast<size_t>(block)].beats, bar = barBeats(), all = prog.beats();
    const float unit = area.getWidth() / static_cast<float>(beats);
    const auto lane = area.withTrimmedBottom(15.0f);
    const auto clip = g.getClipBounds().toFloat();
    for (int k = 0; k < beats; ++k)
    {
        const float x = area.getX() + unit * static_cast<float>(k);
        const int count = (from + k) % bar;
        g.setColour(look.ink.withMultipliedAlpha(count == 0 ? 0.40f : 0.18f)); g.fillRect(x, lane.getY(), 1.0f, lane.getHeight());
        g.setColour(look.ink.withMultipliedAlpha(0.95f)); g.setFont(PnordeFonts::mono(11.0f, true));
        PnordeText::draw(g, juce::String(count + 1), juce::Rectangle<float>(x - 2.0f, lane.getBottom() + 1.0f, 16.0f, 14.0f), juce::Justification::centredLeft);
        if (unit < 34.0f || quarters() < 0.99) continue;
        g.setColour(look.ink.withMultipliedAlpha(0.10f)); g.fillRect(x + unit * 0.5f, lane.getY(), 1.0f, lane.getHeight());
        g.setColour(look.ink.withMultipliedAlpha(0.6f)); g.setFont(PnordeFonts::mono(10.0f, false));
        PnordeText::draw(g, "&", juce::Rectangle<float>(x + unit * 0.5f - 2.0f, lane.getBottom() + 1.0f, 16.0f, 14.0f), juce::Justification::centredLeft);
    }
    const auto& strums = cardStrums[static_cast<size_t>(block)];
    if (!strumsOn || (strums.size() == 1 && PnordeStrum::patternOf(strums.front().packed) == 0)) { paintHeld(g, lane.reduced(1.0f, 6.0f), block, look); return; }
    // the strokes of this chord. One that comes a hair early still belongs to it.
    constexpr double early = 0.06;
    struct Hit { double at; const PnordeHearLoop::Stroke* stroke; };
    std::vector<Hit> hits;
    for (const auto& m : marks)
    {
        double at = m.beat / quarters();
        if (at >= all - early && from == 0) at -= all;
        if (at >= from - early && at < from + beats - early) hits.push_back({ juce::jmax(0.0, at - from), &m });
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.at < b.at; });
    const float tallest = juce::jmin(118.0f, lane.getHeight() - 6.0f);
    // how high a single note stands: between the lowest and the highest note of the chord
    const auto& v = voices[static_cast<size_t>(block)];
    int low = v.low(), high = v.top();
    for (const auto& h : hits) { low = juce::jmin(low, h.stroke->low); high = juce::jmax(high, h.stroke->high); }
    const auto heightOf = [&](int note) { return lane.getBottom() - 10.0f - (lane.getHeight() - 20.0f) * static_cast<float>(note - low) / static_cast<float>(juce::jmax(1, high - low)); };
    for (size_t k = 0; k < hits.size(); ++k)
    {
        const auto& m = *hits[k].stroke;
        const float x = area.getX() + unit * static_cast<float>(hits[k].at) + 1.5f, next = k + 1 < hits.size() ? area.getX() + unit * static_cast<float>(hits[k + 1].at) : area.getRight();
        const float w = juce::jlimit(3.0f, 15.0f, next - x - 1.0f), h = tallest * juce::jlimit(0.42f, 1.0f, static_cast<float>(m.velocity) / 112.0f);
        const juce::Rectangle<float> at(juce::jmin(x, area.getRight() - w), lane.getCentreY() - h * 0.5f, w, h);
        if (!clip.intersects(at.withY(lane.getY()).withHeight(lane.getHeight()).expanded(3.0f, 2.0f))) continue;
        const float loud = juce::jlimit(0.0f, 1.0f, (static_cast<float>(m.velocity) - 30.0f) / 82.0f);
        const double line = playingBlock == block ? playingBeat - from : -1.0;
        const bool now_ = line >= 0.0 && line >= hits[k].at - 0.02 && line < hits[k].at + 0.22;
        g.setColour(now_ ? look.ink : look.right);
        if (m.direction != 0 && m.notes > 2 && v.strings) PnordeDiagramView::arrow(g, at, m.direction > 0, juce::jlimit(1.3f, 3.0f, w * 0.2f));
        else
        {
            const float d = juce::jmax(2.0f, juce::jmin(2.0f + 2.2f * loud, w * 0.5f)), y = heightOf(m.high) - d;
            g.fillRoundedRectangle(at.getX(), y, d * 2.0f, heightOf(m.low) + d - y, d);       // one note: a dot. A piano or two fingers: a bar
        }
    }
}
// Where the tablature of one strum stands on the card, and under which bar number.
static juce::Rectangle<float> tabBox(juce::Rectangle<float> area, int one, int of)
{ const float w = area.getWidth() / static_cast<float>(juce::jmax(1, of)); return juce::Rectangle<float>(area.getX() + w * static_cast<float>(one), area.getY(), w, area.getHeight()).withTrimmedRight(one + 1 < of ? 6.0f : 0.0f).withTrimmedTop(of > 1 ? 13.0f : 0.0f); }
// TAB: only as much of the strum as this chord plays.
void paintTab(juce::Graphics& g, juce::Rectangle<float> area, int block, const PnordeDiagramView::Look& look)
{
    const auto& list = cardStrums[static_cast<size_t>(block)];
    const auto& v = voices[static_cast<size_t>(block)];
    const int n = juce::jmin(3, static_cast<int>(list.size())), instrument = PnordeVoiceLeading::instrumentOf(result.performer);
    for (int k = 0; k < n; ++k)
    {
        const auto& one = list[static_cast<size_t>(k)];
        const auto box = tabBox(area, k, n);
        if (n > 1)
        {
            juce::StringArray numbers; for (int b : one.bars) numbers.add(juce::String(b));
            g.setColour(look.ink.withMultipliedAlpha(0.85f)); g.setFont(font(10.5f, true));
            PnordeText::fitted(g, "bar " + numbers.joinIntoString(", ") + "   " + PnordeStrum::pattern(PnordeStrum::patternOf(one.packed)).name, box.toNearestInt().withHeight(13).translated(0, -14), juce::Justification::centredLeft, 1, 0.6f);
        }
        auto& tab = cardTabs[static_cast<size_t>(block)][static_cast<size_t>(k)];
        auto& pic = tab.picture;
        bool fresh = pic.set(v.notes.data(), v.count, instrument, one.packed, setupOf(instrument), result.noteLength);
        if (v.strings && v.board.valid && pic.board.fret != v.board.fret)
        {   // the shape this chord has (SHAPES shows it), not a similar one
            pic.board = v.board; fresh = true;
            pic.strip = PnordeChordDiagram::strip(PnordeStrum::pattern(PnordeStrum::patternOf(one.packed)), PnordeStrum::gridOf(one.packed), pic.notes.data(), pic.count, &pic.board, instrument, 32, pic.noteLength, PnordeFlow::barOf(PnordeStrum::patternOf(one.packed)));
        }
        const int steps = static_cast<int>(pic.strip.columns.size());
        const auto [first, shown] = stepsPlayed(one, pic.strip);
        if (fresh || tab.first != first || tab.shown != shown || tab.steps != steps)
        {
            tab.strip = pic.strip; tab.first = first; tab.shown = shown; tab.steps = steps;
            for (int c = 0; c < shown; ++c) tab.strip.columns[static_cast<size_t>(c)] = pic.strip.columns[static_cast<size_t>((first + c) % steps)];
            tab.strip.columns.resize(static_cast<size_t>(shown));
        }
        const bool held = tab.strip.columns.empty() || PnordeStrum::patternOf(one.packed) == 0;
        if (held && cardView == sheetView)
        {   // all notes together: one chord
            const auto letters = namesOf(chordAt(block));
            PnordeSheetMusic::chord(g, box, v.notes.data(), v.count, instrument, look.ink, 1.0f, nullptr, &letters);
        }
        else if (held) paintHeld(g, box.reduced(0.0f, 6.0f), block, look);
        else PnordeDiagramView::pattern(g, box, tab.strip, look, 1.0f, cardView == sheetView ? PnordeDiagramView::asSheet : PnordeDiagramView::asTab);
    }
}
// Which steps of its strum a chord plays: the first one, and how many at a stretch. A rhythm runs on from bar 1,
// so a chord in the middle of a bar begins in the middle of its strum (PnordeMidiExport::performChords()).
std::pair<int, int> stepsPlayed(const CardStrum& one, const PnordeChordDiagram::Strip& strip) const
{
    const int steps = static_cast<int>(strip.columns.size());
    if (steps < 1 || one.runs.empty() || strip.once) return { 0, steps };
    auto longest = one.runs.front();
    for (const auto& run : one.runs) if (run.second - run.first > longest.second - longest.first + 1.0e-6) longest = run;
    return { hands().lockToStep ? 0 : juce::roundToInt(longest.first / strip.slotBeats) % steps, juce::jlimit(1, steps, static_cast<int>(std::ceil((longest.second - longest.first) / strip.slotBeats - 1.0e-6))) };
}
// SHAPES: the shape itself.
void paintShape(juce::Graphics& g, juce::Rectangle<float> area, int block, const PnordeDiagramView::Look& look)
{
    const auto& v = voices[static_cast<size_t>(block)];
    const auto letters = namesOf(chordAt(block));
    if (v.strings && v.board.valid) PnordeDiagramView::fretboard(g, area.reduced(1.0f, 2.0f), v.board, look, 1.0f, nullptr, &letters);
    else PnordeDiagramView::keyboard(g, PnordeDiagramView::keysBox(area.reduced(0.0f, 3.0f), juce::jmax(60.0f, area.getWidth() * 0.46f)), v.notes.data(), v.count, look,
                                     result.performer == PnordeBand::piano || result.performer == PnordeBand::keys, 1.0f, nullptr, &letters);
}
// The line of PLAY on the card of the chord that sounds (empty = not in sight).
juce::Rectangle<float> cardLine(double beat) const
{
    const int block = cardsRest() ? -1 : prog.blockAtBeat(static_cast<int>(beat));
    if (block < 0) return {};
    const auto r = songCardBounds(block), picture = cardPictureBox(r);
    const double inside = beat - prog.startOf(block), part = inside / prog.blocks[static_cast<size_t>(block)].beats;
    juce::Rectangle<float> line;
    if (cardView == shapesView) line = { r.getX(), r.getBottom() - 3.0f, r.getWidth() * static_cast<float>(part), 3.0f };
    else if ((cardView == tabView || cardView == sheetView) && strumsOn)
    {
        const auto& list = cardStrums[static_cast<size_t>(block)];
        const int n = juce::jmin(3, static_cast<int>(list.size()));
        for (int k = 0; k < n; ++k)
            for (const auto& run : list[static_cast<size_t>(k)].runs)
            {
                const double at = beat * quarters();
                if (at < run.first - 1.0e-6 || at >= run.second) continue;
                const auto& tab = cardTabs[static_cast<size_t>(block)][static_cast<size_t>(k)];
                const int columns = static_cast<int>(tab.strip.columns.size());
                const auto box = tabBox(picture, k, n);
                if (columns == 0 || PnordeStrum::patternOf(list[static_cast<size_t>(k)].packed) == 0) { line = { box.getX() + box.getWidth() * static_cast<float>((at - run.first) / (run.second - run.first)), box.getY(), 2.0f, box.getHeight() }; break; }
                const double cell = PnordeMidiExport::slotBeatsOf(result) / juce::jmax(1, result.stepsPerSlot);        // (a strum that starts again on every CHORD step)
                const double from = tab.strip.once || hands().lockToStep ? std::floor(at / cell + 1.0e-6) * cell : tab.first * tab.strip.slotBeats;
                const double step = std::fmod((at - from) / tab.strip.slotBeats + tab.steps, static_cast<double>(tab.steps));
                if (step >= columns) break;
                const float left = PnordeDiagramView::patternLeft(1.0f, cardView == sheetView ? PnordeDiagramView::asSheet : PnordeDiagramView::asTab);
                line = { box.getX() + left + juce::jmin(PnordeDiagramView::widestColumn, (box.getWidth() - left) / static_cast<float>(columns)) * static_cast<float>(step), box.getY(), 2.0f, box.getHeight() - 13.0f };
                break;
            }
    }
    else line = { picture.getX() + picture.getWidth() * static_cast<float>(part), picture.getY(), 2.0f, picture.getHeight() - 14.0f };
    return line.getIntersection(cardsArea());
}
