// ============================================================================
// PnordeRhythmShapes.inl - v0.22.0 the RHYTHM window: a shape for one lane
// ============================================================================
// Part of the class PnordeRhythmPanel (included inside its private section).
//
// WHAT IT SHOWS
//   Every ticked lane under WRITE TO has a little wave. A click on it opens a page in place of the
//   picture of the rhythm: eleven shapes to pick from, SPEED, DEPTH and START, and the lane's own
//   cells as they will be. LIKE THE STYLE (the usual one) = no shape, the style decides.
//   SEQ has none (its steps are on or off), PITCH has its own: MELODY in ADVANCED.
//
// HOW IT WORKS
//   The choice lives in lanes[i].lane.move and is saved as "shapes=row:kind.speed.depth.start" in
//   memory(), only when there is one. PnordeRhythm::writeShape() makes the values.
//
// HOW TO CHANGE IT
//   the shapes themselves: PnordeLaneShape.h. The page: shapePlace() and paintShapes().
// ============================================================================
int shapeLane = -1, shapePlaying = -1, hoverShape = -1;          // the lane on the page (-1 = no page), its playhead, the tile under the mouse
juce::ComboBox shapeSpeed;
juce::Slider shapeDepth, shapeStart;
juce::TextButton shapeBack { "BACK TO THE RHYTHM" };

bool shapesOpen() const noexcept { return tab == 0 && shapeLane >= 0 && shapeLane < static_cast<int>(lanes.size()); }
PnordeLaneShape::Wish& shapeNow() { return lanes[static_cast<size_t>(shapeLane)].lane.move; }
std::vector<juce::Component*> shapeControls() { return { &shapeSpeed, &shapeDepth, &shapeStart, &shapeBack }; }
bool anyShape() const { for (const auto& l : lanes) if (l.lane.move.on()) return true; return false; }

// Makes the controls, once.
void makeShapeControls()
{
    for (int i = 0; i < PnordeLaneShape::speedCount; ++i) shapeSpeed.addItem(PnordeLaneShape::speedName(i), i + 1);
    shapeSpeed.setTooltip("How long one round of the shape takes.");
    shapeSpeed.setColour(juce::ComboBox::backgroundColourId, palette.paper); shapeSpeed.setColour(juce::ComboBox::textColourId, palette.ink);
    shapeSpeed.setColour(juce::ComboBox::outlineColourId, palette.teal); shapeSpeed.setColour(juce::ComboBox::arrowColourId, palette.ink);
    setup(shapeDepth, 0, 100, 75, palette.coral, "How far the values go up and down.");
    setup(shapeStart, 0, 99, 0, palette.amber, "Where in the shape the lane begins. 50 = half a round later.");
    addAndMakeVisible(shapeSpeed); addAndMakeVisible(shapeBack);
    shapeBack.setColour(juce::TextButton::buttonColourId, palette.middle); shapeBack.setColour(juce::TextButton::textColourOffId, palette.ink);
    shapeBack.onClick = [this] { openShape(-1); };
    shapeSpeed.onChange = [this] { if (shapesOpen()) { shapeNow().speed = juce::jmax(0, shapeSpeed.getSelectedId() - 1); changed(); } };
    shapeDepth.onValueChange = [this] { if (shapesOpen()) { shapeNow().depth = value(shapeDepth); changed(); } };
    shapeStart.onValueChange = [this] { if (shapesOpen()) { shapeNow().start = value(shapeStart); changed(); } };
}
void placeShapeControls()
{
    shapeBack.setBounds(500, 126, 164, 26);
    shapeSpeed.setBounds(126, 544, 210, 26); shapeDepth.setBounds(442, 544, 222, 26); shapeStart.setBounds(442, 576, 222, 26);
}
// Opens the page for a lane, or closes it (-1).
void openShape(int lane)
{
    shapeLane = lane; shapePlaying = hoverShape = -1;
    showTab();
    repaint();
}
// Called whenever something may have changed: a lane that is not ticked any more closes its page.
void showShapeControls()
{
    if (shapeLane >= static_cast<int>(lanes.size()) || (shapeLane >= 0 && !lanes[static_cast<size_t>(shapeLane)].ticked)) { shapeLane = -1; showTab(); }
    const bool here = shapesOpen(), wave = here && shapeNow().on();
    shapeBack.setVisible(here);
    shapeSpeed.setVisible(wave); shapeDepth.setVisible(wave); shapeStart.setVisible(wave);
    if (!here) return;
    shapeSpeed.setSelectedId(shapeNow().speed + 1, juce::dontSendNotification);
    shapeDepth.setValue(shapeNow().depth, juce::dontSendNotification); shapeStart.setValue(shapeNow().start, juce::dontSendNotification);
}
// ---- where things are --------------------------------------------------------
juce::Rectangle<int> shapeTile(int k) const noexcept { return { 28 + (k % 4) * 161, 160 + (k / 4) * 66, 153, 58 }; }
juce::Rectangle<int> shapePicture() const noexcept { return { 28, 366, 636, 146 }; }
int shapeTileAt(juce::Point<int> at) const noexcept { for (int k = 0; k < PnordeLaneShape::kindCount; ++k) if (shapeTile(k).contains(at)) return k; return -1; }
// The little wave on a lane's button.
juce::Rectangle<int> waveOf(int i) const noexcept { return chip(i).removeFromRight(26); }
int waveAt(juce::Point<int> at) const
{
    for (int i = 0; i < static_cast<int>(lanes.size()); ++i)
        if (const auto& l = lanes[static_cast<size_t>(i)]; l.ticked && PnordeRhythm::canMove(l.lane.role) && waveOf(i).contains(at)) return i;
    return -1;
}
void shapeDown(juce::Point<int> at)
{
    const int k = shapeTileAt(at);
    if (k < 0 || k == shapeNow().kind) return;
    // From one wave to the next, what you set stays; the first one starts as it is known.
    auto w = PnordeLaneShape::usual(k);
    if (shapeNow().on()) { w.depth = shapeNow().depth; w.start = shapeNow().start; }
    shapeNow() = w;
    changed();
}
// ---- pictures ----------------------------------------------------------------
void paintWave(juce::Graphics& g, juce::Rectangle<float> box, const PnordeLaneShape::Wish& w, float thick) const
{
    juce::Path path;
    const int points = juce::jlimit(12, 160, juce::roundToInt(box.getWidth()));
    const double span = PnordeLaneShape::roundBeats(w.speed, 4.0) * (w.kind == PnordeLaneShape::random ? 8.0 : w.kind == PnordeLaneShape::kickSnare || w.kind == PnordeLaneShape::wobble || w.kind == PnordeLaneShape::stairs ? 1.0 : 2.0);
    for (int p = 0; p <= points; ++p)
    {
        const double at = span * juce::jmin(static_cast<double>(p), points - 0.01) / points, cell = w.kind == PnordeLaneShape::wobble ? 0.05 : 0.001;
        const float y = box.getBottom() - box.getHeight() * static_cast<float>(PnordeLaneShape::valueAt(w, at, at + cell, 4.0, PnordeSwing::straight, 0u));
        const float x = box.getX() + box.getWidth() * static_cast<float>(p) / static_cast<float>(points);
        if (p == 0) path.startNewSubPath(x, y); else path.lineTo(x, y);
    }
    g.strokePath(path, juce::PathStrokeType(thick));
}
// The shape of the chosen lane.
void paintShapes(juce::Graphics& g)
{
    const auto& l = lanes[static_cast<size_t>(shapeLane)];
    const auto& w = l.lane.move;
    g.setColour(PnordeStyle::readableOn(palette.paper, l.colour)); g.setFont(font(15, true));
    PnordeText::fitted(g, l.name + "  MOVES LIKE", 28, 126, 460, 26, juce::Justification::centredLeft, 1);
    for (int k = 0; k < PnordeLaneShape::kindCount; ++k)
    {
        const auto box = shapeTile(k).toFloat();
        const bool on = w.kind == k;
        g.setColour(on ? l.colour.withAlpha(0.32f) : palette.middle.withAlpha(hoverShape == k ? 0.42f : 0.22f)); g.fillRect(box);
        g.setColour(on ? l.colour : palette.ink.withAlpha(hoverShape == k ? 0.6f : 0.25f)); g.drawRect(box, on ? 1.8f : 1.0f);
        g.setColour(palette.ink.withAlpha(on ? 1.0f : 0.8f)); g.setFont(font(10.5f, on));
        PnordeText::draw(g, PnordeLaneShape::kindName(k), shapeTile(k).withTrimmedLeft(8).removeFromTop(19), juce::Justification::centredLeft);
        const auto space = box.withTrimmedTop(22.0f).reduced(8.0f, 5.0f);
        g.setColour(on ? PnordeStyle::readableOn(palette.paper, l.colour) : palette.ink.withAlpha(0.6f));
        if (k != PnordeLaneShape::likeStyle) paintWave(g, space, PnordeLaneShape::usual(k), on ? 2.2f : 1.5f);
        else { g.setFont(font(10.0f)); PnordeText::draw(g, "the usual", space.toNearestInt(), juce::Justification::centredLeft); }
    }
    // the lane's own cells, at the time they really play
    const auto frame = shapePicture().toFloat();
    g.setColour(palette.cream.withAlpha(0.55f)); g.fillRoundedRectangle(frame, 5.0f);
    g.setColour(palette.teal.withAlpha(0.45f)); g.drawRoundedRectangle(frame, 5.0f, 1.0f);
    const auto& out = output[static_cast<size_t>(shapeLane)];
    const auto area = frame.reduced(6.0f);
    const double all = out.length * out.stepBeats, bar = PnordeMeter::barBeats(options.meter);
    for (double at = 0.0; at < all - 0.01; at += 1.0)
    {
        if (area.getWidth() / static_cast<float>(all) < 5.0f && std::fmod(at + 0.001, bar) > 0.01) continue;
        g.setColour(palette.ink.withAlpha(std::fmod(at + 0.001, bar) < 0.01 ? 0.45f : 0.16f));
        g.fillRect(area.getX() + area.getWidth() * static_cast<float>(at / all), area.getY(), 1.0f, area.getHeight());
    }
    const bool centred = out.role == PnordeRhythm::rolePan || out.role == PnordeRhythm::roleOctave;
    const float top = out.role == PnordeRhythm::roleRepeat ? 8.0f : static_cast<float>(out.high), low = static_cast<float>(out.low);
    for (int i = 0; i < out.length; ++i)
    {
        const double from = PnordeSwing::boundaryAt(i, 0.0, out.stepBeats, out.swing), until = i + 1 == out.length ? all : PnordeSwing::boundaryAt(i + 1, 0.0, out.stepBeats, out.swing);
        const float x = area.getX() + area.getWidth() * static_cast<float>(from / all), wide = area.getWidth() * static_cast<float>((until - from) / all);
        const float v = juce::jlimit(0.0f, 1.0f, (static_cast<float>(out.values[static_cast<size_t>(i)]) - low) / juce::jmax(1.0f, top - low));
        const float y = area.getBottom() - area.getHeight() * v, zero = centred ? area.getCentreY() : area.getBottom();
        const auto cell = juce::Rectangle<float>(x + juce::jmin(1.0f, wide * 0.1f), juce::jmin(y, zero), juce::jmax(1.0f, wide - juce::jmin(2.0f, wide * 0.2f)), juce::jmax(2.0f, std::abs(zero - y)));
        g.setColour(l.colour.withAlpha(0.45f)); g.fillRect(cell);
        g.setColour(l.colour); g.fillRect(cell.getX(), y - (y > area.getBottom() - 2.0f ? 2.0f : 0.0f), cell.getWidth(), 2.0f);
        if (i == shapePlaying) { g.setColour(palette.ink.withAlpha(0.20f)); g.fillRect(x, area.getY(), wide, area.getHeight()); }
    }
    g.setFont(font(11)); g.setColour(palette.ink.withAlpha(0.82f));
    const bool tight = w.on() && !PnordeLaneShape::fits(w, out.stepBeats, bar);
    if (tight) g.setColour(palette.coral);
    PnordeText::draw(g, !w.on() ? juce::String("The style decides how this lane moves. Pick a shape if you want something else.")
        : tight ? juce::String("This lane's steps are too long to show that. Pick a slower SPEED, or make the lane faster.")
        : juce::String("These values are written into the lane. You can still change every step by hand."), 28, 516, 636, 20, juce::Justification::centredLeft);
    if (!w.on()) return;
    label(g, "SPEED", 28, 543, palette.teal); label(g, "DEPTH", 346, 543, palette.coral); label(g, "START", 346, 575, palette.amber);
}
juce::String shapeTip(juce::Point<int> at) const
{
    static const char* says[PnordeLaneShape::kindCount] { "The usual: the style decides.", "Smoothly up and down.", "Up and down in straight lines.", "Rises, then falls back at once.",
        "Starts high and falls.", "High, low, high, low.", "Climbs in four steps.", "A new random value every round. REROLL for others.", "Jumps up with every kick and snare, and fades. Follows the swing.",
        "Ducks on the beat and comes back, like a pumping mix.", "Waves whose speed keeps changing, like a growling bass. REROLL for others." };
    const int k = shapeTileAt(at);
    return k >= 0 ? says[k] : shapePicture().contains(at) ? "The lane's steps as they will be." : "";
}
// ---- saved -------------------------------------------------------------------
juce::String packShapes() const
{
    juce::StringArray words;
    for (const auto& l : lanes)
        if (const auto& w = l.lane.move; w.on()) words.add(juce::String(l.lane.row) + ":" + juce::String(w.kind) + "." + juce::String(w.speed) + "." + juce::String(w.depth) + "." + juce::String(w.start));
    return words.joinIntoString(";");
}
void unpackShapes(const juce::String& text)
{
    for (auto& l : lanes) l.lane.move = {};
    for (const auto& word : juce::StringArray::fromTokens(text, ";", ""))
    {
        const auto numbers = juce::StringArray::fromTokens(word.fromFirstOccurrenceOf(":", false, false), ".", "");
        if (numbers.size() != 4) continue;
        for (auto& l : lanes)
            if (l.lane.row == word.upToFirstOccurrenceOf(":", false, false).getIntValue() && PnordeRhythm::canMove(l.lane.role))
                l.lane.move = PnordeLaneShape::clean({ numbers[0].getIntValue(), numbers[1].getIntValue(), numbers[2].getIntValue(), numbers[3].getIntValue() });
    }
}
