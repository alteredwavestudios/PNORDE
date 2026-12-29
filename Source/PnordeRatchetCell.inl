// ============================================================================
// PnordeRatchetCell.inl - v0.23.0 the window of ONE cell of the RATCHET lane
// ============================================================================
// Included once by PluginEditor.cpp. It opens with a click on the tiny cog in the top left corner of a ratchet cell.
//
// WHAT IT DOES
//   Everything the lane menu decides for all rolls can be decided here for this one cell: how it is split, how loud and
//   how fast its hits are, and more: which notes they play, how long they are, which part of the step rolls, and which
//   hits stay silent. UNLOCK lets this cell alone have up to 128 hits. It stays open until you click beside it.
//
// WHO USES IT
//   PluginEditor.cpp        a click on the cog of a ratchet cell opens it (mouseUp)
//
// HOW IT WORKS
//   The wishes of a cell are a PnordeRatchet::Own (PnordeRatchet.h), kept by the processor. This window only shows them
//   and changes them: edit() does one change as one UNDO step. The buttons are rectangles in the list `chips`, made new
//   after every change by layout().
//
// HOW TO CHANGE IT
//   A new row of choices: one more call of row() in layout(), and room for it in `tall`.
//
// BE CAREFUL
//   `step` is the STORED cell, not the place on the screen (a lane can be rotated).
// ============================================================================
class PnordeRatchetCellPanel final : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr int wide = 560, tall = 402;
    PnordeRatchetCellPanel(PolyrhythmMIDIEditor& owner, int laneRow, int storedStep) : e(owner), row(laneRow), step(storedStep)
    { setWantsKeyboardFocus(false); setBounds(e.getLocalBounds()); layout(); }

    int laneRow() const noexcept { return row; }
    int storedStep() const noexcept { return step; }
    PnordeRatchet::Own own() const { return e.processor.getRatchetCell(step); }
    int hits() const { return juce::jmin(e.processor.getLaneValue(row, step), e.processor.ratchetMost(step)); }
    void parentSizeChanged() override { if (auto* p = getParentComponent()) { setBounds(p->getLocalBounds()); layout(); } }

    // The window stands above its cell, or below when there is no room.
    juce::Rectangle<int> box() const
    {
        const int shown = e.visibleStepOf(row, step) - e.lane[static_cast<size_t>(row)].page * e.visibleSteps;
        const auto c = e.cell(row, juce::jlimit(0, e.visibleSteps - 1, shown)).toNearestInt();
        const int w = juce::jmin(wide, getWidth() - 16), above = c.getY() - 24 - tall, below = c.getBottom() + 10;
        const int y = above >= 8 ? above : below + tall <= getHeight() - 8 ? below : juce::jmax(8, (getHeight() - tall) / 2);
        return { juce::jlimit(8, juce::jmax(8, getWidth() - w - 8), c.getCentreX() - w / 2), y, w, tall };
    }

    // One change = one UNDO step.
    template <typename Change> void edit(Change&& change)
    {
        e.beginEdit(); change(); e.finishEdit();
        after();
    }
    void wish(const std::function<void(PnordeRatchet::Own&)>& change) { edit([&] { auto o = own(); change(o); e.processor.setRatchetCell(step, o); }); }
    void setHits(int v) { edit([&] { e.processor.setLaneValue(row, step, v < 2 ? 0 : v); }); }
    // A surprise, always with a roll. UNDO brings the old one back.
    void glitch()
    {
        namespace Q = PnordeRatchet;
        edit([&]
        {
            auto o = Q::Own {}; o.open = own().open;
            static constexpr int few[] { 3, 4, 5, 6, 6, 7, 8, 8, 9, 12, 16 }, many[] { 12, 16, 20, 24, 32, 32, 48, 64, 96, 128 };
            const bool open = e.processor.ratchetMost(step) > Q::usualMost;
            const int which = dice.nextInt(open ? 10 : 11);
            const int count = open ? many[which] : few[which];
            o.pitch = dice.nextInt(Q::pitchCount); o.loud = 1 + dice.nextInt(Q::loudMix); o.speed = 1 + dice.nextInt(Q::speedMix); o.hits = 1;
            if (dice.nextInt(3) == 0) o.part = dice.nextInt(Q::partCount);
            if (dice.nextInt(2) == 0) o.gate = 10 + 5 * dice.nextInt(12);
            if (dice.nextInt(3) == 0) { o.mutes = dice.nextInt(0x10000) & dice.nextInt(0x10000); o.mutes &= ~1; }
            e.processor.setRatchetCell(step, o); e.processor.setLaneValue(row, step, count);
        });
    }
    void copyToAll()
    {
        edit([&]
        {
            const auto o = own();
            for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) if (e.processor.getLaneValue(row, i) >= 2) e.processor.setRatchetCell(i, o);
        });
    }
    int otherRolls() const { int n = 0; for (int i = 0; i < e.processor.getLaneLength(row); ++i) { const int s = e.storedStepAt(row, i); n += s != step && e.processor.getLaneValue(row, s) >= 2 ? 1 : 0; } return n; }

    void paint(juce::Graphics& g) override
    {
        const auto& t = themes[e.themeIndex];
        const auto accent = colour(), face = t.paper;
        const auto b = box().toFloat(); const auto shape = PnordeStyle::chamfer(b, 12.0f);
        g.setColour(juce::Colours::black.withAlpha(0.35f)); g.fillPath(PnordeStyle::chamfer(b.translated(0.0f, 4.0f).expanded(3.0f), 13.0f));
        g.setColour(face); g.fillPath(shape); g.setColour(accent); g.strokePath(shape, juce::PathStrokeType(2.0f));
        const auto parts = e.ratchetSplit(row, step);
        g.setColour(t.ink); g.setFont(PnordeFonts::ui(17.0f, true));
        PnordeText::draw(g, "STEP " + juce::String(e.visibleStepOf(row, step) + 1), title, juce::Justification::centredLeft, false);
        g.setFont(PnordeFonts::ui(14.0f, false)); g.setColour(t.ink.withAlpha(0.85f));
        PnordeText::draw(g, e.ratchetWords(row, step), title.withTrimmedLeft(86).withTrimmedRight(150), juce::Justification::centredLeft, true);
        // the picture: every hit where it plays, as high as it is loud. Hollow = silent.
        g.setColour(face.contrasting(0.06f)); g.fillRect(picture);
        g.setColour(t.ink.withAlpha(0.20f)); for (int i = 1; i < 4; ++i) g.fillRect(static_cast<float>(picture.getX()) + static_cast<float>(picture.getWidth()) * static_cast<float>(i) * 0.25f, static_cast<float>(picture.getY()), 1.0f, static_cast<float>(picture.getHeight()));
        for (int i = 0; i < parts.count; ++i)
        {
            const auto bar = barOf(parts, i); const bool silent = PnordeRatchet::silent(own(), i, parts.count), over = i == hoverHit;
            const auto shade = parts.count < 2 ? accent.withAlpha(0.35f) : i < parts.lead ? accent.withAlpha(0.55f) : accent;
            if (silent) { g.setColour(shade.withAlpha(over ? 0.95f : 0.55f)); g.drawRect(bar, 1.0f); }
            else { g.setColour(over ? shade.brighter(0.35f) : shade); g.fillRect(bar); }
        }
        if (parts.count < 2) { g.setColour(t.ink.withAlpha(0.8f)); g.setFont(PnordeFonts::ui(14.0f, true)); PnordeText::draw(g, "NO ROLL.  Choose a number of hits below, or GLITCH ME ONE.", picture, juce::Justification::centred, true); }
        // how many hits
        g.setColour(face.contrasting(0.14f)); g.fillRoundedRectangle(slider.toFloat().withSizeKeepingCentre(static_cast<float>(slider.getWidth()), 5.0f), 2.5f);
        const float at = placeOf(hits()); g.setColour(accent); g.fillRoundedRectangle(slider.toFloat().withSizeKeepingCentre(static_cast<float>(slider.getWidth()), 5.0f).withWidth(at * static_cast<float>(slider.getWidth())), 2.5f);
        g.fillEllipse(juce::Rectangle<float>(14.0f, 14.0f).withCentre({ static_cast<float>(slider.getX()) + at * static_cast<float>(slider.getWidth()), static_cast<float>(slider.getCentreY()) }));
        for (const auto& w : words) { g.setColour(t.ink.withAlpha(0.85f)); g.setFont(PnordeFonts::ui(12.5f, true)); PnordeText::draw(g, w.text, w.area, juce::Justification::centredLeft, false); }
        for (size_t i = 0; i < chips.size(); ++i)
        {
            const auto& c = chips[i]; const bool over = static_cast<int>(i) == hoverChip && c.enabled;
            const auto shade = c.strong ? t.coral : accent, fill = c.on ? shade : face.interpolatedWith(shade, over ? 0.32f : c.strong ? 0.18f : 0.09f);
            const auto s = PnordeStyle::chamfer(c.area.toFloat().reduced(0.5f), 5.0f);
            g.setColour(fill.withMultipliedAlpha(c.enabled ? 1.0f : 0.4f)); g.fillPath(s);
            g.setColour(shade.withAlpha(c.enabled ? (c.on || over ? 1.0f : 0.55f) : 0.2f)); g.strokePath(s, juce::PathStrokeType(1.0f));
            g.setColour(PnordeStyle::readableOn(fill, t.ink).withMultipliedAlpha(c.enabled ? 1.0f : 0.45f)); g.setFont(PnordeFonts::ui(12.0f, c.on || c.strong));
            PnordeText::fitted(g, c.text, c.area.reduced(3, 0), juce::Justification::centred, 1, 0.7f);
        }
    }

    void mouseDown(const juce::MouseEvent& m) override
    {
        if (!box().contains(m.getPosition())) { e.leaveRatchetCell(m.position); return; }     // this window is gone after that
        for (size_t i = 0; i < chips.size(); ++i)
            if (chips[i].area.contains(m.getPosition())) { if (chips[i].enabled) { const auto act = chips[i].act; act(); } return; }
        if (slider.expanded(8, 9).contains(m.getPosition())) { sliding = true; e.beginEdit(); mouseDrag(m); return; }
        if (const int i = hitAt(m.position); i >= 0) wish([&](PnordeRatchet::Own& o) { o.mutes ^= 1 << PnordeRatchet::switchOf(i, e.ratchetSplit(row, step).count); });
    }
    void mouseDrag(const juce::MouseEvent& m) override
    {
        if (!sliding) return;
        const int v = valueAt((m.position.x - static_cast<float>(slider.getX())) / static_cast<float>(slider.getWidth()));
        if (v != hits()) { e.processor.setLaneValue(row, step, v < 2 ? 0 : v); after(); }
    }
    void mouseUp(const juce::MouseEvent&) override { if (std::exchange(sliding, false)) { e.finishEdit(); after(); } }
    void mouseMove(const juce::MouseEvent& m) override
    {
        int chip = -1; for (size_t i = 0; i < chips.size(); ++i) if (chips[i].area.contains(m.getPosition())) chip = static_cast<int>(i);
        const int bar = chip < 0 ? hitAt(m.position) : -1;
        if (chip == hoverChip && bar == hoverHit) return;
        hoverChip = chip; hoverHit = bar;
        setMouseCursor(chip >= 0 || bar >= 0 || slider.expanded(8, 9).contains(m.getPosition()) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        setTooltip(!e.processor.getTooltipsEnabled() ? juce::String() : chip >= 0 ? chips[static_cast<size_t>(chip)].tip : bar >= 0 ? juce::String("Click a hit to silence it, or to bring it back.") : juce::String());
        repaint(box());
    }
    void mouseExit(const juce::MouseEvent&) override { hoverChip = hoverHit = -1; repaint(); }

    struct Chip { juce::Rectangle<int> area; juce::String text, tip; bool on = false, enabled = true, strong = false; std::function<void()> act; };
    std::vector<Chip> chips;                      // public for the tests
    juce::Rectangle<float> barOf(const PnordeRatchet::Split& parts, int i) const
    {
        const auto r = picture.toFloat().reduced(0.0f, 4.0f); const auto k = static_cast<size_t>(i);
        const float x = r.getX() + r.getWidth() * static_cast<float>(parts.at[k]), gap = r.getWidth() * static_cast<float>(parts.at[k + 1] - parts.at[k]), high = r.getHeight() * juce::jlimit(0.12f, 1.0f, parts.level[k]);
        return { x, r.getBottom() - high, juce::jmax(1.0f, gap - juce::jlimit(0.4f, 3.0f, gap * 0.15f)), high };
    }
    juce::Rectangle<int> slider, picture;
    float placeOf(int v) const { return v < 2 ? 0.0f : juce::jlimit(0.0f, 1.0f, std::log2(static_cast<float>(v)) / std::log2(static_cast<float>(e.processor.ratchetMost(step)))); }
    int valueAt(float x) const { const int v = juce::roundToInt(std::pow(2.0f, juce::jlimit(0.0f, 1.0f, x) * std::log2(static_cast<float>(e.processor.ratchetMost(step))))); return v < 2 ? 0 : v; }

private:
    struct Word { juce::Rectangle<int> area; juce::String text; };
    juce::Colour colour() const { return pnordeNormalLaneColours(themes[e.themeIndex])[static_cast<size_t>(row)]; }
    void after() { layout(); e.syncFromProcessor(true); e.repaint(); repaint(); }
    int hitAt(juce::Point<float> p) const
    {
        const auto parts = e.ratchetSplit(row, step);
        if (parts.count < 2 || !picture.toFloat().contains(p)) return -1;
        const double x = (p.x - static_cast<float>(picture.getX())) / static_cast<double>(picture.getWidth());
        for (int i = 0; i < parts.count; ++i) if (x < parts.at[static_cast<size_t>(i + 1)]) return i;
        return -1;
    }
    // Where every button goes, and which are needed for this cell.
    void layout()
    {
        namespace Q = PnordeRatchet;
        chips.clear(); words.clear(); hoverChip = hoverHit = -1;
        const auto now = own(); const int most = e.processor.ratchetMost(step), count = hits(); const bool laneOpen = e.processor.getRatchet().open;
        auto r = box().reduced(16, 12);
        title = r.removeFromTop(26);
        auto top = title; chips.push_back({ top.removeFromRight(28), "X", "Close. A click beside this window does the same.", false, true, false, [this] { e.leaveRatchetCell({ -1.0f, -1.0f }); } });
        top.removeFromRight(8);
        chips.push_back({ top.removeFromRight(108), laneOpen ? "LANE UNLOCKED" : most > Q::usualMost ? "UNLOCKED: 128" : "UNLOCK", laneOpen ? "The whole lane is unlocked (lane menu)." : "Up to 128 hits in this cell instead of 16. So fast that it becomes a tone.", most > Q::usualMost, true, true,
                          [this, laneOpen] { if (!laneOpen) wish([](Q::Own& o) { o.open = !o.open; }); } });
        r.removeFromTop(8); picture = r.removeFromTop(78); r.removeFromTop(8);
        // how many
        auto line = r.removeFromTop(24); words.push_back({ line.removeFromLeft(78), "HITS" });
        slider = line.removeFromLeft(150).reduced(8, 0); line.removeFromLeft(8);
        static constexpr int few[] { 0, 2, 3, 4, 6, 8, 12, 16 }, many[] { 0, 8, 16, 24, 32, 48, 64, 128 };
        for (int i = 0; i < 8; ++i)
        {
            const int v = most > Q::usualMost ? many[i] : few[i]; const int w = line.getWidth() / (8 - i);
            chips.push_back({ line.removeFromLeft(w).withTrimmedRight(i < 7 ? 4 : 0), v == 0 ? juce::String("OFF") : juce::String(v), v == 0 ? juce::String("No roll.") : juce::String(v) + " hits.", v == 0 ? count < 2 : count == v, true, false, [this, v] { setHits(v); } });
        }
        r.removeFromTop(6);
        const auto choices = [&](const char* name, std::initializer_list<const char*> names, int chosen, const juce::String& tip, std::function<void(Q::Own&, int)> set)
        {
            auto l = r.removeFromTop(24); r.removeFromTop(6); words.push_back({ l.removeFromLeft(78), name });
            const int n = static_cast<int>(names.size()); int i = 0;
            for (const char* text : names)
            {
                chips.push_back({ l.removeFromLeft(l.getWidth() / (n - i)).withTrimmedRight(i < n - 1 ? 4 : 0), text, tip, chosen == i, true, false, [this, set, i] { wish([&](Q::Own& o) { set(o, i); }); } });
                ++i;
            }
        };
        choices("SPLIT", { "LIKE LANE", "ANY", "STRAIGHT", "TRIPLET", "DOTTED" }, now.hits, "Which note values the hits may have. ANY takes the number as it is.", [](Q::Own& o, int i) { o.hits = i; });
        choices("LOUDNESS", { "LIKE LANE", "EVEN", "BUILD UP", "FADE OUT", "FIRST LOUD" }, now.loud, "How loud the hits are, from the first to the last.", [](Q::Own& o, int i) { o.loud = i; });
        choices("SPEED", { "LIKE LANE", "STEADY", "FASTER", "SLOWER" }, now.speed, "Even, or faster and faster, or slower and slower.", [](Q::Own& o, int i) { o.speed = i; });
        choices("PITCH", { "SAME", "CLIMB", "FALL", "OCTAVES", "SCRAMBLE", "DIVE", "RISE" }, now.pitch, "Which notes the hits play. CLIMB, FALL and SCRAMBLE stay in your scale. DIVE and RISE slide by half steps.", [](Q::Own& o, int i) { o.pitch = i; });
        static constexpr int gates[] { 0, 10, 25, 50, 75, 100 }; int gate = -1; for (int i = 0; i < 6; ++i) if (gates[i] == now.gate) gate = i;
        choices("LENGTH", { "LIKE GATE", "10%", "25%", "50%", "75%", "100%" }, gate, "How long every hit sounds. Short = clicks, 100% = no gaps.", [](Q::Own& o, int i) { o.gate = gates[i]; });
        choices("PLAYS IN", { "WHOLE STEP", "FIRST HALF", "LAST HALF", "LAST QUARTER" }, now.part == Q::wholeCell ? 0 : now.part == Q::firstHalf ? 1 : now.part == Q::lastHalf ? 2 : 3, "Which part of the step rolls. For the rest of it, the note is simply held.",
                [](Q::Own& o, int i) { static constexpr int parts[] { Q::wholeCell, Q::firstHalf, Q::lastHalf, Q::lastQuarter }; o.part = parts[i]; });
        r.removeFromTop(6);
        auto last = r.removeFromTop(30); const int third = (last.getWidth() - 16) / 3;
        chips.push_back({ last.removeFromLeft(third), "GLITCH ME ONE", "A surprise for this cell. Click again for another one.", false, true, true, [this] { glitch(); } }); last.removeFromLeft(8);
        chips.push_back({ last.removeFromLeft(third), "COPY TO ALL ROLLS", "Every other roll of this lane gets these choices. How many hits it has stays.", false, otherRolls() > 0, false, [this] { copyToAll(); } }); last.removeFromLeft(8);
        chips.push_back({ last, "LIKE THE LANE AGAIN", "Forget all choices of this cell. How many hits it has stays.", false, !now.plain(), false, [this] { wish([](Q::Own& o) { o = {}; }); } });
    }
    PolyrhythmMIDIEditor& e;
    int row, step, hoverChip = -1, hoverHit = -1;
    bool sliding = false;
    juce::Rectangle<int> title;
    std::vector<Word> words;
    juce::Random dice;
};

// ---- the cog that opens it -------------------------------------------------------------------------
// v0.25.0: a tiny one in the top left corner. Only that corner opens the window, all the rest of the cell is there for the
// number of hits. It comes when the mouse is over the cell, glows and spins. It stays, without spinning, on every cell that has
// settings of its own, and while the window is open on all the others, too: one click goes from cell to cell.
// It covers the small multiplication sign in front of the number, never the number itself: do not make it bigger without a look.
// (v0.24.1: bigger and in the middle, so a click there opened the window by accident. Until v0.24.0: above the cell.)
juce::Rectangle<float> PolyrhythmMIDIEditor::ratchetCog(juce::Rectangle<float> cellArea) const
{
    const float size = juce::jlimit(6.5f, 8.5f, juce::jmin(cellArea.getWidth() * 0.28f, cellArea.getHeight() * 0.24f));
    return { cellArea.getX() + 1.5f, cellArea.getY() + 1.5f, size, size };
}
// Where a click meets it: a little more than you see, but never the middle of the cell.
juce::Rectangle<float> PolyrhythmMIDIEditor::ratchetCorner(juce::Rectangle<float> cellArea) const
{
    const float side = ratchetCog(cellArea).getWidth() + 6.0f;
    return cellArea.withSize(juce::jmin(side, cellArea.getWidth() * 0.46f), juce::jmin(side, cellArea.getHeight() * 0.46f));
}
// What is drawn again when the cog of this cell turns. Empty: the cell is on another page.
juce::Rectangle<int> PolyrhythmMIDIEditor::cogArea(std::pair<int, int> c) const
{
    if (c.first < 0) return {};
    const int i = c.second - lane[static_cast<size_t>(c.first)].page * visibleSteps;
    return i < 0 || i >= visibleSteps ? juce::Rectangle<int>() : juce::Rectangle<float>(38.0f, 38.0f).withCentre(ratchetCog(cell(c.first, i)).getCentre()).getSmallestIntegerContainer();
}
// The mouse is over another ratchet cell now ({ -1, -1 } = over none).
void PolyrhythmMIDIEditor::hoverCog(std::pair<int, int> now, bool onCog)
{
    cogTouched = onCog;
    if (now == cogHover) return;
    for (const auto& c : { now, cogHover, cogLeaves }) if (const auto area = cogArea(c); !area.isEmpty()) repaintLayers(area, PnordeLayers::one(PnordeLayers::top));
    const double ms = PnordeMotion::clock();
    cogLeaves = motion.on ? cogHover : std::pair<int, int>(-1, -1); cogLeft = ms;
    cogHover = now; cogSince = cogBeat = ms; cogShown = motion.on ? 0.0f : 1.0f;
}
// Once for each picture of the screen: it turns, appears and fades.
void PolyrhythmMIDIEditor::moveCog(double now)
{
    if (cogHover.first < 0 && cogLeaves.first < 0) return;
    const float gone = static_cast<float>(juce::jlimit(0.0, 60.0, now - cogBeat));
    cogBeat = now;
    cogTurn = std::fmod(cogTurn + gone * (cogTouched ? 0.0075f : 0.0028f), juce::MathConstants<float>::twoPi);      // about half a turn a second, more than one when touched
    cogShown = PnordeCurve::arrive().at(static_cast<float>((now - cogSince) / 170.0));
    for (const auto& c : { cogHover, cogLeaves }) if (const auto area = cogArea(c); !area.isEmpty()) repaintLayers(area, PnordeLayers::one(PnordeLayers::top));
    if (now - cogLeft >= cogFades) cogLeaves = { -1, -1 };
}
// The ratchet cell at this place: { row, step on the screen }. onlyCog: the mouse must be in the corner with the cog.
std::pair<int, int> PolyrhythmMIDIEditor::ratchetCellAt(juce::Point<float> p, bool onlyCog) const
{
    if (p.y < getHeight() * 0.110f || p.y >= getHeight() * 0.918f) return { -1, -1 };
    for (int row = 7; row < lanes; ++row)
    {
        if (!rowVisible(row) || !isRatchet(row)) continue;
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int display = lane[static_cast<size_t>(row)].page * visibleSteps + i;
            if (display < processor.getLaneBegin(row) || display >= processor.getLaneLength(row)) continue;
            const auto b = cell(row, i);
            if (onlyCog ? ratchetCorner(b).contains(p) : b.contains(p)) return { row, display };
        }
    }
    return { -1, -1 };
}
void PolyrhythmMIDIEditor::openRatchetCell(int row, int display)
{
    ratchetCell = std::make_unique<PnordeRatchetCellPanel>(*this, row, storedStepAt(row, display));
    ratchetCellRow = row; addAndMakeVisible(*ratchetCell); ratchetCell->toFront(false);
    cogHover = cogLeaves = { -1, -1 }; cogTouched = false;
    repaint();
}
juce::Rectangle<int> PolyrhythmMIDIEditor::ratchetCellBox() const { return ratchetCell != nullptr ? ratchetCell->box() : juce::Rectangle<int>(); }
// A click beside the window. On the cog of another cell: that one opens.
void PolyrhythmMIDIEditor::leaveRatchetCell(juce::Point<float> p)
{
    const auto next = ratchetCellAt(p, true);
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    juce::MessageManager::callAsync([safe, next]      // the window is in the middle of its own click
    {
        if (safe == nullptr) return;
        safe->ratchetCell.reset(); safe->repaint();
        if (next.first >= 0) safe->openRatchetCell(next.first, next.second);
    });
}
// The cog under the mouse, and the cogs that stay: on cells that have settings of their own, and on all of them while the window is open.
void PolyrhythmMIDIEditor::paintRatchetCogs(juce::Graphics& g)
{
    const auto& theme = themes[themeIndex];
    for (int row = 7; row < lanes; ++row)
    {
        if (!rowVisible(row) || !isRatchet(row)) continue;
        juce::Graphics::ScopedSaveState guard(g);
        g.reduceClipRegion(0, juce::roundToInt(getHeight() * 0.110f), getWidth(), juce::roundToInt(getHeight() * 0.808f));
        const auto accent = pnordeNormalLaneColours(theme)[static_cast<size_t>(row)], bright = accent.interpolatedWith(juce::Colours::white, 0.62f);
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int display = lane[static_cast<size_t>(row)].page * visibleSteps + i;
            if (display >= processor.getLaneLength(row)) break;
            const int stored = storedStepAt(row, display); const auto b = cell(row, i);
            if (!pnordeTouches(g, b.expanded(12.0f))) continue;
            if (ratchetCell != nullptr && ratchetCell->storedStep() == stored) PnordeStyle::brackets(g, b.expanded(3.0f), bright, 8.0f, 2.0f);
            const float rest = !processor.getRatchetCell(stored).plain() ? 0.92f : ratchetCell != nullptr && display >= processor.getLaneBegin(row) ? 0.45f : 0.0f;
            const auto here = std::make_pair(row, display);
            float shown = here == cogHover ? (motion.on ? cogShown : 1.0f) : here == cogLeaves ? 1.0f - PnordeCurve::leave().at(static_cast<float>((PnordeMotion::clock() - cogLeft) / cogFades)) : 0.0f;
            if (lane[static_cast<size_t>(row)].valueDrag && cogPressed != here) shown = 0.0f;       // you are dragging: the number matters now
            const float there = juce::jmax(rest, shown), turn = shown < 0.02f ? 0.0f : cogTurn;
            if (there < 0.02f) continue;
            const auto box = ratchetCog(b); const auto c = box.getCentre(); const float outer = box.getWidth() * 0.5f * (0.55f + 0.45f * there);
            if (shown >= 0.02f) PnordeLights::cellHalo(g, box, accent, shown, 0.75f, 1.0f);
            g.setColour(juce::Colour(0xff0b0b14).withAlpha(0.72f * there)); g.fillEllipse(juce::Rectangle<float>(outer * 2.2f, outer * 2.2f).withCentre(c));
            juce::Path wheel; wheel.setUsingNonZeroWinding(false);
            for (int k = 0; k < 24; ++k)
            {   // six teeth
                const float a = turn + juce::MathConstants<float>::twoPi * static_cast<float>(k) / 24.0f, rad = k % 4 == 1 || k % 4 == 2 ? outer : outer * 0.70f;
                if (k == 0) wheel.startNewSubPath(c.x + rad * std::cos(a), c.y + rad * std::sin(a)); else wheel.lineTo(c.x + rad * std::cos(a), c.y + rad * std::sin(a));
            }
            wheel.closeSubPath(); wheel.addEllipse(juce::Rectangle<float>(outer * 0.70f, outer * 0.70f).withCentre(c));
            g.setColour((cogTouched && here == cogHover ? juce::Colours::white : bright).withAlpha(there)); g.fillPath(wheel);
        }
    }
}
