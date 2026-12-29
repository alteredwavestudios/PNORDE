// ============================================================================
// PnordeComposerChange.inl - v0.25.2 COMPOSITION: CHANGE one chord, and how long chords last
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT DOES
//   Every chord of the strip has a small CHANGE button (a pencil where there is little room). It opens a
//   card under the strip where only that one chord changes:
//     IN YOUR KEY   the chords that always fit
//     ROOT          the same kind of chord on another note
//     BASIC ...     another kind of chord on the same note
//     LASTS         how long it is
//     THE OTHERS    what happens to the chords after it when it gets longer or shorter
//     SPLIT IN TWO, COPY, DELETE
//   You hear every change at once, and each one is one UNDO. The card always shows the chosen chord:
//   click another chord in the strip and go on with that one.
//
// HOW THE LENGTHS WORK
//   THE OTHERS STAY PUT   (usual) the border to the next chord moves: that one gives or takes the time, and
//                         every chord after it stays where it is (Progression::moveBorder).
//   THE OTHERS MOVE UP    everything after it slides along, the song gets longer or shorter.
//   The same choice counts for dragging the edge of a chord, and for SHORTER / LONGER.
//   When the next chord has nothing left to give, the others slide along and the line at the top says so.
//
// HOW TO CHANGE IT
//   another button    a Tile in build() + a case in act() + its words in getTooltip()
//   the size          wide, rowHigh
// ============================================================================
bool moveAlong = false;                                  // THE OTHERS: false = stay put, true = move along. Saved only when true

// Another length for one chord. The words say what happened when it was not what you asked for.
juce::String setLength(int i, int wanted)
{
    if (!prog.has(i)) return {};
    wanted = juce::jmax(1, wanted);
    if (wanted == prog.blocks[static_cast<size_t>(i)].beats) return {};
    if (moveAlong || !prog.has(i + 1)) { prog.setBeats(i, wanted, barBeats()); return {}; }
    if (prog.moveBorder(i, wanted)) return {};
    prog.setBeats(i, wanted, barBeats());
    return nameOf(chordAt(i + 1)) + " is too short to give up that much time, so the chords after it moved along.";
}
// The same as one edit, for the buttons.
void lengthen(int i, int wanted)
{
    if (!prog.has(i) || juce::jmax(1, wanted) == prog.blocks[static_cast<size_t>(i)].beats) return;
    juce::String words;
    edit([&] { words = setLength(i, wanted); });
    if (words.isNotEmpty()) say(words);
}
// How long a new chord gets when it goes in front of block `before`: what you chose (NEW CHORD), but in the middle of
// a bar only so much that it ends on a bar line. So one odd length never pushes the whole song off the beat.
int beatsAt(int before) const
{
    const int bar = barBeats(), into = prog.startOf(juce::jlimit(0, prog.size(), before)) % bar, wish = newBeats();
    return into == 0 ? wish : wish >= bar ? wish - into : juce::jmin(wish, bar - into);
}
// The same chord on another root or of another kind. A bass note of its own stays only while it still belongs to it.
static Chord withBass(Chord made, const Chord& old)
{
    made.bass = -1;                                      // first, or it would count as one of its notes
    if (old.bass >= 0 && old.bass != made.root && (PnordeTheory::notesOf(made) >> old.bass & 1) != 0) made.bass = old.bass;
    return made;
}

// Where the CHANGE button of a chord is. Empty = the chord is too narrow (a double click opens the card, too).
static juce::Rectangle<float> changeBox(juce::Rectangle<float> r)
{
    if (r.getWidth() > 150.0f) return { r.getRight() - 84.0f, r.getY() + 3.0f, 58.0f, 15.0f };
    if (r.getWidth() > 60.0f) return { r.getRight() - 40.0f, r.getY() + 3.0f, 15.0f, 15.0f };
    if (r.getWidth() > 24.0f) return { r.getRight() - 18.0f, r.getY() + 3.0f, 15.0f, 15.0f };       // no room for the x here: DELETE is in the card
    return {};
}
// The button CHANGE in the chosen block.
void paintChange(juce::Graphics& g, juce::Rectangle<float> last, bool hot) const
{
    const auto box = changeBox(last);
    if (box.isEmpty()) return;
    const auto face = hot ? palette.amber : palette.paper.interpolatedWith(palette.amber, 0.18f), ink = PnordeStyle::readableOn(face, palette.ink);
    const auto shape = PnordeStyle::chamfer(box, 4.0f);
    g.setColour(face); g.fillPath(shape); g.setColour(palette.amber); g.strokePath(shape, juce::PathStrokeType(1.0f));
    g.setColour(ink);
    if (box.getWidth() > 30.0f) { g.setFont(font(10.0f, true)); PnordeText::draw(g, "CHANGE", box, juce::Justification::centred); return; }
    const auto c = box.getCentre();                      // a pencil
    juce::Path pencil;
    pencil.addRectangle(-1.7f, -5.0f, 3.4f, 7.0f); pencil.addTriangle(-1.7f, 2.8f, 1.7f, 2.8f, 0.0f, 5.6f);
    g.fillPath(pencil, juce::AffineTransform::rotation(juce::MathConstants<float>::pi * 0.25f).translated(c.x + 0.4f, c.y - 0.4f));
}
// The mouse is on a chord you could take: the strip shows where it will go, or which chord it takes the place of.
bool changesNow() const { return (swapMode || changing()) && prog.has(selected); }
// A small flag on the strip with the name of the chord under the mouse, at the place where it would go.
void paintWhere(juce::Graphics& g, const Strip& s) const
{
    if ((hover.kind != Spot::cell && hover.kind != Spot::next) || drag.kind != Drag::none || overLaneNow()) return;
    const auto name = nameOf(hover.chord);
    const auto f = font(12, true);
    const auto flag = [&](float x, float y)
    {
        const float w = widthOf(f, name) + 14.0f;
        const juce::Rectangle<float> r(juce::jlimit(s.area.getX(), s.area.getRight() - w, x), y, w, 17.0f);
        g.setColour(palette.amber); g.fillPath(PnordeStyle::chamfer(r, 5.0f));
        g.setColour(palette.amber.contrasting(1.0f)); g.setFont(f); PnordeText::draw(g, name, r, juce::Justification::centred);
    };
    if (changesNow())
    {
        const auto rects = pieces(s, selected);
        for (const auto& r : rects) { g.setColour(palette.amber); g.drawRect(r.expanded(1.0f), 2.4f); }
        flag(rects.front().getX() + 4.0f, rects.front().getBottom() - 21.0f);
        return;
    }
    if (prog.empty()) return;
    const auto r = markAt(s, prog.has(selected) ? selected + 1 : prog.size());
    g.setColour(palette.amber); g.fillRect(r);
    flag(r.getCentreX() - widthOf(f, name) * 0.5f - 7.0f, r.getBottom() - 21.0f);
}
// While an edge is dragged: both lengths, beside the border.
void paintLengths(juce::Graphics& g) const
{
    const int i = drag.index;
    if (!prog.has(i)) return;
    const auto r = pieces(stripShape(), i).back();
    const auto f = font(11, true);
    const auto flag = [&](int block, bool left)
    {
        const auto words = nameOf(chordAt(block)) + "  " + lengthName(prog.blocks[static_cast<size_t>(block)].beats);
        const float w = widthOf(f, words) + 14.0f;
        const juce::Rectangle<float> box(left ? juce::jmax(12.0f, r.getRight() - w - 3.0f) : juce::jmin(910.0f - w, r.getRight() + 3.0f), r.getBottom() - 20.0f, w, 18.0f);
        const auto face = left ? palette.amber : palette.middle;
        g.setColour(face); g.fillPath(PnordeStyle::chamfer(box, 5.0f));
        g.setColour(PnordeStyle::readableOn(face, palette.ink)); g.setFont(f); PnordeText::draw(g, words, box, juce::Justification::centred);
    };
    g.setColour(palette.amber); g.fillRect(r.getRight() - 1.0f, r.getY(), 3.0f, r.getHeight());
    flag(i, true);
    if (!moveAlong && prog.has(i + 1)) flag(i + 1, false);
}
// The edge of chord drag.index was pulled to here. Always worked out from how it was at the start, so pulling back
// brings everything back. The picture keeps its scale meanwhile (`held`), so that the edge stays under the mouse.
void pullEdge(juce::Point<float> at)
{
    if (!held) { keepForUndo(); edgeFrom = prog; held = stripShape(); }
    const auto s = *held;
    const int i = drag.index;
    if (!edgeFrom.has(i)) return;
    auto p = edgeFrom;
    const int had = p.blocks[static_cast<size_t>(i)].beats, room = s.rows * s.perRow * s.bar - p.beats();
    const int wanted = juce::jmax(1, juce::roundToInt(beatAt(s, at, true)) - p.startOf(i));
    if (!moveAlong && p.has(i + 1)) p.moveBorder(i, juce::jmin(wanted, had + p.blocks[static_cast<size_t>(i + 1)].beats - 1));
    else p.setBeats(i, juce::jmin(wanted, had + juce::jmax(0, room)), barBeats());
    const auto same = [&] { for (int k = 0; k < p.size(); ++k) if (p.blocks[static_cast<size_t>(k)].beats != prog.blocks[static_cast<size_t>(k)].beats) return false; return true; };
    if (p.size() == prog.size() && !same()) { prog = std::move(p); changed(); }
}
void letEdgeGo()
{
    if (!held) return;
    held.reset();
    if (!past.empty() && past.back().prog.encode() == prog.encode()) past.pop_back();        // back where it was: nothing to undo
    kept = false;
    undo.setEnabled(!past.empty());
}
std::optional<Strip> held;                               // the scale of the strip while an edge is dragged
PnordeProgression::Progression edgeFrom;                 // the chords when that began

// ---- the card ---------------------------------------------------------------------------------------------------
class ChangeCard final : public juce::Component, public juce::TooltipClient
{
public:
    explicit ChangeCard(PnordeComposerPanel& owner) : p(owner) { setWantsKeyboardFocus(false); }
    enum What { none = 0, inKey, root, kind, length, less, longer, stay, along, split, copy, remove, close };
    struct Tile { juce::Rectangle<float> r; int what = none, value = 0; juce::String text; Chord chord; };
    static constexpr int wide = 574, rowHigh = 27, labelWide = 88;
    std::vector<Tile> tiles;

    // Everything the card shows, from the chosen chord. Called whenever something changed.
    void build()
    {
        tiles.clear(); labels.clear();
        if (!p.prog.has(p.selected)) return;
        const auto c = p.chordAt(p.selected);
        const float left = labelWide + 10.0f, room = wide - left - 12.0f;
        float y = 36.0f;
        const auto row = [&](const juce::String& name, std::vector<Tile> list, float most = 200.0f)
        {
            labels.push_back({ name, y });
            const float w = juce::jmin(most, (room + 3.0f) / static_cast<float>(juce::jmax<size_t>(1, list.size())));
            for (size_t i = 0; i < list.size(); ++i) { list[i].r = { left + w * static_cast<float>(i), y, w - 3.0f, rowHigh - 4.0f }; tiles.push_back(list[i]); }
            y += rowHigh;
        };
        std::vector<Tile> list;
        int n = 0;
        for (auto k : PnordeTheory::diatonic(p.keyNow, p.scaleNow(), PnordeTheory::seventh(c.quality))) if (n++ < 9) list.push_back({ {}, inKey, 0, p.nameOf(k), k });
        if (!list.empty()) row("IN YOUR KEY", list);
        list.clear();
        for (int k = 0; k < 12; ++k) { auto to = c; to.root = PnordeTheory::pc(p.keyNow + k); list.push_back({ {}, root, to.root, p.placeText(to.root), withBass(to, c) }); }
        row("ROOT", list);
        const auto& all = PnordeTheory::kinds();
        for (int page = 0; page < PnordeTheory::pageCount; ++page)
        {
            list.clear();
            for (size_t k = 0; k < all.size(); ++k) if (all[k].page == page) list.push_back({ {}, kind, static_cast<int>(k), all[k].label, withBass(PnordeTheory::chordOf(all[k], c.root), c) });
            row(PnordeTheory::pageName(page), list);
        }
        const int bar = p.barBeats(); const int beats = p.prog.blocks[static_cast<size_t>(p.selected)].beats;
        y += 5.0f;
        list = { { {}, less, beats - 1, "-", {} } };
        std::set<int> lengths { 1, juce::jmax(1, bar / 2), bar, bar * 2 };
        for (int b : lengths) list.push_back({ {}, length, b, p.lengthName(b), {} });
        list.push_back({ {}, longer, beats + 1, "+", {} });
        row("LASTS", list);
        row("THE OTHERS", { { {}, stay, 0, "STAY PUT", {} }, { {}, along, 1, "MOVE ALONG", {} } });
        y += 5.0f;
        row({}, { { {}, split, 0, "SPLIT IN TWO", {} }, { {}, copy, 0, "COPY", {} }, { {}, remove, 0, "DELETE", {} }, { {}, close, 0, "DONE", {} } });
        tiles.push_back({ { wide - 30.0f, 7.0f, 21.0f, 21.0f }, close, 1, "x", {} });
        setSize(wide, static_cast<int>(y) + 8);
        hot = -1; repaint();
    }
    // Is this tile what the chord is now?
    bool chosen(const Tile& t) const
    {
        const auto c = p.chordAt(p.selected);
        switch (t.what)
        {
            case inKey: return t.chord == c;
            case root: return t.value == c.root;
            case kind: return t.value == PnordeTheory::kindIndex(c);
            case length: return p.prog.has(p.selected) && p.prog.blocks[static_cast<size_t>(p.selected)].beats == t.value;
            case stay: return !p.moveAlong;
            case along: return p.moveAlong;
            default: return false;
        }
    }
    bool ready(const Tile& t) const
    {
        const int beats = p.prog.has(p.selected) ? p.prog.blocks[static_cast<size_t>(p.selected)].beats : 0;
        return t.what == less || t.what == split ? beats > 1 : true;
    }
    static bool isChord(int what) { return what == inKey || what == root || what == kind; }
    void paint(juce::Graphics& g) override
    {
        const auto& palette = p.palette;
        const auto frame = getLocalBounds().toFloat().reduced(1.0f), outline = getLocalBounds().toFloat().reduced(1.0f);
        const auto shape = PnordeStyle::chamfer(outline, 10.0f);
        g.setColour(palette.paper); g.fillPath(shape);
        g.setColour(palette.amber); g.strokePath(shape, juce::PathStrokeType(2.0f));
        if (!p.prog.has(p.selected)) return;
        const auto c = p.chordAt(p.selected);
        const auto job = p.roleColour(c);
        g.setColour(job); g.fillRect(frame.getX() + 10.0f, 9.0f, 4.0f, 18.0f);
        g.setColour(palette.ink); g.setFont(font(18, true));
        const auto name = p.nameOf(c);
        PnordeText::draw(g, name, juce::Rectangle<float>(22.0f, 4.0f, 220.0f, 27.0f), juce::Justification::centredLeft);
        const float x = 22.0f + juce::jmin(210.0f, widthOf(font(18, true), name)) + 12.0f;
        const int start = p.prog.startOf(p.selected), bar = p.barBeats();
        juce::String words = p.sideNameOf(c) + "     BAR " + juce::String(start / bar + 1);
        if (start % bar != 0) words << ", BEAT " << start % bar + 1;
        words << "     " << p.lengthName(p.prog.blocks[static_cast<size_t>(p.selected)].beats);
        g.setColour(palette.ink.withAlpha(0.85f)); g.setFont(font(12, true));
        PnordeText::fitted(g, words, juce::Rectangle<float>(x, 5.0f, wide - x - 40.0f, 26.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        g.setFont(font(11, true));
        for (const auto& [text, y] : labels) { g.setColour(PnordeStyle::readableOn(palette.paper, palette.teal)); PnordeText::draw(g, text, juce::Rectangle<float>(12.0f, y, labelWide - 6.0f, rowHigh - 4.0f), juce::Justification::centredLeft); }
        for (size_t i = 0; i < tiles.size(); ++i)
        {
            const auto& t = tiles[i];
            const bool on = chosen(t), over_ = static_cast<int>(i) == hot, can = ready(t), chords = isChord(t.what), in = !chords || p.fits(t.chord);
            const auto tint = chords ? (in ? p.roleColour(t.chord) : palette.middle) : t.what == remove || (t.what == close && t.value == 1) ? palette.coral : t.what == close ? palette.teal : palette.middle;
            const auto face = on ? palette.amber : palette.paper.interpolatedWith(tint, (chords ? (in ? 0.28f : 0.18f) : 0.5f) + (over_ && can ? 0.28f : 0.0f));
            g.setColour(face.withMultipliedAlpha(can ? 1.0f : 0.4f)); g.fillRect(t.r);
            if (chords && in && !on) { g.setColour(tint); g.fillRect(t.r.withWidth(2.0f)); }
            if (over_ && can) { g.setColour(palette.ink); g.drawRect(t.r, 1.4f); }
            g.setColour(PnordeStyle::readableOn(face, palette.ink).withMultipliedAlpha(!can ? 0.4f : chords && !in && !on && !over_ ? 0.62f : 1.0f));
            g.setFont(font(chords ? 12.0f : 11.0f, in));
            PnordeText::fitted(g, t.text, t.r.toNearestInt().reduced(2, 0), juce::Justification::centred, 1, 0.6f);
        }
    }
    int tileAt(juce::Point<float> at) const { for (size_t i = 0; i < tiles.size(); ++i) if (tiles[i].r.contains(at)) return static_cast<int>(i); return -1; }
    void mouseMove(const juce::MouseEvent& e) override { p.arrows.leave(); if (const int now = tileAt(e.position); now != hot) { hot = now; setMouseCursor(hot >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint(); } }
    void mouseExit(const juce::MouseEvent&) override { if (hot >= 0) { hot = -1; repaint(); } }
    void mouseDown(const juce::MouseEvent& e) override { if (const int i = tileAt(e.position); i >= 0 && ready(tiles[static_cast<size_t>(i)])) act(tiles[static_cast<size_t>(i)]); }      // a copy: build() makes new tiles
    // A tile was clicked.
    void act(Tile t)
    {
        const int i = p.selected, bar = p.barBeats();
        if (!p.prog.has(i)) return;
        if (isChord(t.what)) { if (!(t.chord == p.chordAt(i))) p.edit([&] { p.prog.replace(i, t.chord); }); p.hearBlock(i); return; }
        switch (t.what)
        {
            case less: case longer: case length: p.lengthen(i, t.value); break;
            case stay: case along: p.moveAlong = t.what == along; if (p.onMemory && !p.restoring) p.onMemory(p.memory()); build(); break;
            case split: p.edit([&] { p.prog.split(i); }); break;
            case copy: p.edit([&] { if (const int at = p.prog.copyBefore(i, i + 1, bar); at >= 0) p.selected = at; }); break;
            case remove: p.edit([&] { p.prog.remove(i); }); break;
            case close: p.closeCard(); break;
            default: break;
        }
    }
    juce::String getTooltip() override
    {
        const int i = tileAt(getMouseXYRelative().toFloat());
        if (i < 0) return {};
        const auto& t = tiles[static_cast<size_t>(i)];
        switch (t.what)
        {
            case inKey: case root: case kind: return p.describe(t.chord);
            case less: return "One beat shorter.";
            case longer: return "One beat longer.";
            case length: return "This chord lasts " + t.text.toLowerCase() + ".";
            case stay: return "When you make this chord longer or shorter, the next one makes room for it. All the others stay where they are.";
            case along: return "When you make this chord longer or shorter, all the chords after it move along, and the progression gets longer or shorter.";
            case split: return "Two chords of half the length. Then change one of them.";
            case copy: return "The same chord again, right after this one (" PNORDE_CTRL " + D).";
            case remove: return "Take this chord out (Del).";
            case close: return "Close this card (Esc).";
            default: return {};
        }
    }
private:
    PnordeComposerPanel& p;
    std::vector<std::pair<juce::String, float>> labels;
    int hot = -1;
};
ChangeCard changer { *this };
bool changing() const { return changer.isVisible(); }
// Opens the card for one chord. It stays where it is as long as it still stands under that chord.
void openCard(int i)
{
    if (!prog.has(i)) return;
    if (selected != i) select(i);
    arrows.leave(true); zoom.leave();
    changer.build();
    const auto r = pieces(stripShape(), i).front();
    const bool under = changing() && r.getCentreX() > static_cast<float>(changer.getX()) && r.getCentreX() < static_cast<float>(changer.getRight());
    if (!under) changer.setTopLeftPosition(juce::jlimit(24, getWidth() - 24 - ChangeCard::wide, juce::roundToInt(r.getX()) - 8), 202);
    changer.setVisible(true); changer.toFront(false);
    refreshChordsPage(); repaint();
}
void closeCard() { if (changing()) { changer.setVisible(false); refreshChordsPage(); repaint(); } }
// Something changed: the card shows it, or closes when there is no chord left (or no strip to see it in).
void refreshCard()
{
    if (!changing()) return;
    if (!prog.has(selected) || cardsShown() || overLaneNow()) { closeCard(); return; }
    openCard(selected);
}
