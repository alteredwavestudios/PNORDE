// ============================================================================
// PnordeMovement.inl - v0.24.0 how the main window moves (part of PluginEditor.cpp)
// ============================================================================
// WHAT IT DOES
//   Moves everything on, once for each picture the screen shows: windows that open and close, corner brackets that
//   follow the mouse, buttons that light up, the lanes. And decides when the main page is kept in layers.
//
// WHO USES IT
//   PolyrhythmMIDIEditor. The movements themselves are in PnordeMotion.h, the layers in PnordeLayers.h.
//
// HOW IT WORKS
//   JUCE calls beatOfScreen() each time the screen shows a new picture (74 times a second on a 74 Hz screen).
//     moveOn()         all glides and fades: every time, but only what moves is drawn
//     animationTick()  lanes, lights, HPPD: every 1st, 2nd or 3rd time. pace: fewer when PNORDE needs much of the time
//                      in which Ableton draws its own window, or when the pictures come late; more when there is room.
//   The old timer goes on. It takes over when the screen does not call (window hidden, no window at all, tests).
//
// HOW TO CHANGE IT
//   How often the lanes are drawn: lanePace(). What gets the brackets: thingUnderMouse().
//
// BE CAREFUL
//   A window that opens is there at once and can be clicked; only its picture glides. While it does, its own drawing
//   is switched off with setAlpha(0). windowArrived() must always follow, or the window stays invisible: moveOn() sees to
//   that, also when the screen stops calling.
// ============================================================================

// Can anybody see this window? (A test that turns the clock by hand pretends so.)
bool PolyrhythmMIDIEditor::onScreen() const
{
    if (PnordeMotion::testClock() >= 0.0) return true;
    const auto* peer = getPeer();
    return isShowing() && peer != nullptr && !peer->isMinimised();
}
// May things move now? Not with CALM, not without a window on the screen.
bool PolyrhythmMIDIEditor::movementAllowed() const { return animationsOn() && PnordeGraphics::level() < PnordeGraphics::low && onScreen() && !noMovementForTests; }

void PolyrhythmMIDIEditor::beatOfScreen()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (const double gap = now - lastScreenBeat; gap > 3.0 && gap < 60.0) screenMs += (gap - screenMs) * 0.04;
    if (!onScreen()) return;                               // the timer does the little that is left
    lastScreenBeat = now;
    moveOn();
    if (++beatsWaited < beatsPerTick) return;
    beatsWaited = 0;
    animationTick();
}

// The old timer: only when the screen does not call.
void PolyrhythmMIDIEditor::timerCallback()
{
    if (beatDrives()) return;
    moveOn();
    animationTick();
}
bool PolyrhythmMIDIEditor::beatDrives() const { return juce::Time::getMillisecondCounterHiRes() - lastScreenBeat < 250.0; }

// How many times a second the lanes should be drawn. lively: something plays or is touched.
int PolyrhythmMIDIEditor::lanePace(int usual, bool lively) const
{
    static constexpr int paces[] { 30, 45, 75 };
    static constexpr int most[PnordeGraphics::modeCount] { 2, 2, 1, 0, 0 };                  // GRAPHICS QUALITY: HIGH, NORMAL, LOW
    if (PnordeGraphics::retro()) { static constexpr int old[] { 12, 17, 25 }; return lively ? old[juce::jlimit(0, 2, pace.at)] : 12; }      // 25: the pictures of an old television
    return !beatDrives() || !animationsOn() ? usual : lively ? juce::jmax(usual, paces[juce::jlimit(0, most[PnordeGraphics::level()], pace.at)]) : usual;
}

// Everything that glides or fades, one picture further.
void PolyrhythmMIDIEditor::moveOn()
{
    const double now = PnordeMotion::clock();
    const bool may = movementAllowed();
    if (motion.on && !may) { motion.finish(); if (layers != nullptr) layers->removeAllGhosts(); cursor.hide(); windowArrived(); }
    motion.on = may;
    motion.beat();
    if (!may) { cogLeaves = { -1, -1 }; windowWaits = false; windowArrived(); useLayers(layersHelp(now)); return; }

    if (windowWaits) openWindowSoftly();
    // the brackets
    if (!juce::Component::isMouseButtonDownAnywhere()) cursor.aim(thingUnderMouse(), now);
    const auto before = cursor.area();
    if (cursor.beat(now))
    {
        const auto show = [this, before] { if (!before.isEmpty()) repaint(before); if (!cursor.area().isEmpty()) repaint(cursor.area()); };
        if (layers != nullptr) layers->quietly(show); else show();
    }
    moveCog(now);                                          // v0.24.1: the cog of the ratchet cell under the mouse spins
    // windows that open or close
    if (layers != nullptr && layers->moveGhosts(now)) { if (!layers->opening()) windowArrived(); }
    useLayers(layersHelp(now));
}

// Layers help while music plays (lights and HPPD move over lanes that stay), and while a window glides. They stay a
// moment longer: often the next one follows. Where the processor paints (Mac, Linux) they always help, because the quick
// painters work in them only. And so nothing has to be made ready when the music starts, or when the window opens.
bool PolyrhythmMIDIEditor::layersHelp(double now)
{
    if (PnordeGraphics::retro() || PnordeGraphics::crt() || PnordeGraphics::byProcessor())      // TOASTER gets its big points and its colours there, CRT SCREEN its glass
    {
        if (layers != nullptr && !onScreen()) layers->releaseResources();      // nobody sees the window now, so it gives the memory back
        return true;
    }
    const bool plays = processor.isHostPlaying() && onScreen() && !noMovementForTests;
    if (plays || windowWaits || (layers != nullptr && layers->anyGhost())) layersUntil = now + 1500.0;
    return now < layersUntil;
}
// Smooth movement on or off. Off = the window paints itself in the plain way.
void PolyrhythmMIDIEditor::useLayers(bool wanted)
{
    if (wanted == (layers != nullptr)) return;
    if (!wanted) { setCachedComponentImage(nullptr); layers = nullptr; return; }
    auto made = std::make_unique<PnordeLayers>(*this,
        [this](juce::Graphics& g, int which) { paintLayer(g, which); },
        [this](juce::Graphics& g, int which)
        {
            if (which == PnordeLayers::back) paintHppdBehind(g);
            else if (which == PnordeLayers::front && layers->glowsApart()) paintGlows(g);      // for the CRT screen
            else if (which == PnordeLayers::light) paintHppdOver(g);
            else if (which == PnordeLayers::top) cursor.paint(g, themes[themeIndex].teal);
        });
    made->onStart = [this](float scale) { uiCost.paintStarted(); motion.sharpness = scale; };
    made->onEnd = [this] { uiCost.paintFinished(); };
    made->sheet = [this] { return sheetBetween(); };
    made->onGone = [this] { layers = nullptr; };
    layers = made.get();
    setCachedComponentImage(made.release());             // from now on it belongs to JUCE
}
void PolyrhythmMIDIEditor::paintLayer(juce::Graphics& g, int which)
{
    const juce::ScopedValueSetter<int> only(paintPart, which);
    if (which == PnordeLayers::back) paintGround(g);
    else if (which == PnordeLayers::front)
    {
        paintEntireComponent(g, true);
        if (layers != nullptr && layers->glowsApart()) { keepWindowsClear(g); paintDimmer(g); }      // the glows lie between it and the lit cells
    }
    else if (which == PnordeLayers::light) { keepWindowsClear(g); paintLights(g); }
    else paintOverChildren(g);
}

// A window was opened: take its picture and let that glide in.
void PolyrhythmMIDIEditor::openWindowSoftly()
{
    windowWaits = false;
    if (popupOverlay == nullptr) return;
    useLayers(true);
    layersUntil = PnordeMotion::clock() + 1500.0;
    PnordeLayers::Ghost ghost;
    const auto area = popupOverlay->getPanelBounds().expanded(42).getIntersection(getLocalBounds());
    ghost.picture = PnordePageTurn::pictureOf(*popupOverlay, area, motion.sharpness, true);
    ghost.place = area.toFloat(); ghost.kind = PnordeLayers::Ghost::opens;
    ghost.frame = popupOverlay->getPanelBounds().toFloat(); ghost.accent = themes[themeIndex].teal;
    ghost.since = PnordeMotion::clock(); ghost.ms = PnordeMotion::windowOpens;
    layers->add(std::move(ghost));
}
// A window is about to be closed: its picture glides out.
void PolyrhythmMIDIEditor::closeWindowSoftly()
{
    windowWaits = motion.hold = false;
    if (layers != nullptr) layers->removeOpening();
    if (popupOverlay == nullptr || !motion.on || !movementAllowed()) return;
    useLayers(true);
    layersUntil = PnordeMotion::clock() + 1500.0;
    PnordeLayers::Ghost ghost;
    const auto area = popupOverlay->getPanelBounds().expanded(42).getIntersection(getLocalBounds());
    ghost.picture = PnordePageTurn::pictureOf(*popupOverlay, area, motion.sharpness, true);
    ghost.place = area.toFloat(); ghost.kind = PnordeLayers::Ghost::closes;
    ghost.since = PnordeMotion::clock(); ghost.ms = PnordeMotion::windowCloses;
    layers->add(std::move(ghost));
}
// The picture has landed: the window draws itself again.
void PolyrhythmMIDIEditor::windowArrived()
{
    motion.hold = false;
    if (popupOverlay == nullptr || popupOverlay->getAlpha() >= 1.0f) return;
    const auto area = popupOverlay->getPanelBounds().expanded(42);
    if (layers != nullptr) { layers->quietly([this] { popupOverlay->setAlpha(1.0f); }); repaint(area); }
    else popupOverlay->setAlpha(1.0f);
}
bool PolyrhythmMIDIEditor::windowGliding() const { return popupOverlay != nullptr && popupOverlay->getAlpha() < 1.0f; }

// One lane shows another page: its steps come from the side they were on. true = draw the lane again.
bool PolyrhythmMIDIEditor::slidePage(size_t which, int page, float keep)
{
    auto& s = slides[which];
    if (s.shown != page)
    {
        if (motion.on && s.shown >= 0) s.x = (page > s.shown ? 1.0f : -1.0f) * juce::jmin(46.0f, stepStride() * 0.85f);
        s.shown = page;
        return true;
    }
    if (s.x == 0.0f) return false;
    s.x = !motion.on || std::abs(s.x * keep) < 0.4f ? 0.0f : s.x * keep;
    return true;
}

// Another theme. The old colours fade into the new ones.
void PolyrhythmMIDIEditor::changeColours(int wanted)
{
    const int chosen = juce::jlimit(0, themeCount - 1, wanted);
    juce::Image old;
    if (motion.on && movementAllowed() && chosen != themeIndex) old = PnordePageTurn::pictureOf(*this, getLocalBounds(), motion.sharpness, false);
    themeIndex = chosen;
    themeSelect.setSelectedId(themeIndex + 1, juce::dontSendNotification);
    applyTheme();
    if (!old.isValid()) return;
    useLayers(true);
    PnordeLayers::Ghost ghost;
    ghost.picture = old; ghost.place = getLocalBounds().toFloat(); ghost.kind = PnordeLayers::Ghost::fades;
    ghost.since = PnordeMotion::clock(); ghost.ms = PnordeMotion::colours;
    layers->add(std::move(ghost));
}

// What the mouse is over: a button, a list, a dial, a card of a window, a cell of a lane. Nothing: no brackets.
std::optional<juce::Rectangle<float>> PolyrhythmMIDIEditor::thingUnderMouse()
{
    const bool test = PnordeMotion::testClock() >= 0.0;
    if (!test && !isMouseOver(true)) return {};
    const auto at = test ? testMouse : getMouseXYRelative();
    auto* under = getComponentAt(at);
    if (under == nullptr) return {};
    for (auto* c = under; c != nullptr && c != this; c = c->getParentComponent())
    {
        if (dynamic_cast<juce::Button*>(c) != nullptr || dynamic_cast<juce::ComboBox*>(c) != nullptr
            || dynamic_cast<PnordeChoiceDial*>(c) != nullptr || dynamic_cast<PnordeLaneDial*>(c) != nullptr)
            return c->isEnabled() ? std::optional<juce::Rectangle<float>>(getLocalArea(c, c->getLocalBounds()).toFloat()) : std::nullopt;
        if (auto* spots = dynamic_cast<PnordeSpots*>(c))
        {
            const auto r = spots->spotUnder(c->getLocalPoint(this, at).toFloat());
            return r.isEmpty() ? std::nullopt : std::optional<juce::Rectangle<float>>(getLocalArea(c, r.getSmallestIntegerContainer()).toFloat());
        }
        if (c == popupOverlay.get()) return {};
    }
    if (popupOverlay != nullptr || (guide != nullptr && guide->isVisible()) || noticeOpen()) return {};
    const auto p = at.toFloat();
    const float h = static_cast<float>(getHeight());
    if (p.y < h * 0.110f || p.y > h * 0.918f) return {};
    const auto cellIn = [&](auto&& boxOf) -> std::optional<juce::Rectangle<float>>
    {
        for (int i = 0; i < visibleSteps; ++i) if (const auto box = boxOf(i); box.contains(p)) return box;
        return {};
    };
    for (int row = 0; row < lanes; ++row)
        if (rowVisible(row) && p.y >= rowTop(row) && p.y < rowTop(row) + h * 0.100f)
            return cellIn([&](int i) { return lane[static_cast<size_t>(row)].page * visibleSteps + i < processor.getLaneLength(row) ? cell(row, i) : juce::Rectangle<float>(); });
    if (processor.getProgramLaneEnabled() && p.y >= programLaneTop() && p.y < programLaneTop() + h * 0.100f)
        return cellIn([&](int i) { return programLanePage * visibleSteps + i < processor.getProgramLaneLength() ? programLaneCell(i) : juce::Rectangle<float>(); });
    if (processor.getChordLaneShown())
    {
        if (auto box = cellIn([&](int i) { return chordPage * visibleSteps + i < processor.getChordLaneLength() ? chordCell(i) : juce::Rectangle<float>(); })) return box;
        if (processor.getStrumShown()) return cellIn([&](int i) { return strumCell(i); });
    }
    return {};
}
