// ============================================================================
// PnordeRhythmRings.inl - v0.12.0 the EUCLIDEAN tab, seen from the screen
// ============================================================================
// WHAT IT DOES
// Included INSIDE the private part of PnordeRhythmPanel (one class, two files,
// so each stays readable). The maths is in PnordeEuclidLanes.h.
//
//   left   one row per lane: a light (ring on / off), its name, "5 / 16" and the
//          lane as it will be. Click a row to shape that lane.
//   right  the chosen lane: its ring (drag = turn, wheel = hits), the sliders,
//          and a close-up of the whole lane.
//
// `rings[i]` belongs to `lanes[i]`; `ringLane` is the chosen one. The controls
// always show the chosen ring: showRing() copies ring -> controls, readRing()
// copies controls -> ring.
//
// WHO USES IT
//   PnordeRhythmPanel.inl includes it, for its tab EUCLIDEAN.
// ============================================================================
    using Ring = PnordeEuclidLanes::Ring;
    Ring& ring() { return rings[static_cast<size_t>(ringLane)]; }
    const PnordeRhythm::Lane& ringTarget() const { return lanes[static_cast<size_t>(ringLane)].lane; }

    std::vector<juce::Component*> ringControls()
    { return { &ringSteps, &ringHits, &ringTurn, &ringHigh, &ringLow, &ringMix, &ringStart, &ringSpan, &ringFamous, &ringMode, &ringLine, &ringFlip, &ringLength, &ringToAll }; }
    // Makes the controls of the tab, once.
    void makeRingControls()
    {
        const auto all = [this](juce::Slider& s, int low, int high, int start, juce::Colour c, const char* tip)
        { setup(s, low, high, start, c, tip); s.onValueChange = [this] { readRing(); }; };
        all(ringSteps, 1, 128, 16, palette.teal, "How long the ring is. A lane with a ring of another length drifts against the others and meets them again.");
        all(ringHits, 0, 16, 5, palette.coral, "How many hits are spread around the ring, as evenly as possible.");
        all(ringTurn, 0, 15, 0, palette.amber, "Turn the ring: the same rhythm, starting somewhere else.");
        all(ringHigh, 0, 100, 95, palette.coral, "The value of a hit.");
        all(ringLow, 0, 100, 40, palette.lavender, "The value between the hits.");
        all(ringMix, 0, 100, 50, palette.teal, "0 = the values you had, 100 = the ring's.");
        all(ringStart, -7, 7, 0, palette.lavender, "The scale step the melody starts on. 0 = the key note.");
        all(ringSpan, 1, 8, 5, palette.amber, "How many scale steps the melody uses.");
        ringFamous.addItem("RHYTHMS OF THE WORLD", 1); ringFamous.addSeparator();
        for (size_t i = 0; i < PnordeEuclidLanes::famous().size(); ++i) ringFamous.addItem(PnordeEuclidLanes::famous()[i].name, static_cast<int>(i) + 2);
        for (int i = 0; i < PnordeEuclidLanes::modeCount; ++i) ringMode.addItem(PnordeEuclidLanes::modeName(i), i + 1);
        for (int i = 0; i < PnordeEuclidLanes::lineCount; ++i) ringLine.addItem(PnordeEuclidLanes::lineName(i), i + 1);
        ringFamous.setTooltip("Traditional rhythms that are an even spread. Picking one sets STEPS, HITS and TURN.");
        ringMode.setTooltip("REPLACE: the ring decides every step. ONLY THE HITS: gaps keep what you had. MIX: halfway between the two.");
        ringLine.setTooltip("The melody moves on with every hit and waits in the gaps. Always inside your SCALE.");
        for (auto* combo : { &ringFamous, &ringMode, &ringLine })
        {
            addAndMakeVisible(*combo);
            combo->setColour(juce::ComboBox::backgroundColourId, palette.paper);
            combo->setColour(juce::ComboBox::textColourId, palette.ink);
            combo->setColour(juce::ComboBox::outlineColourId, palette.teal);
            combo->setColour(juce::ComboBox::arrowColourId, palette.ink);
            combo->setSelectedId(1, juce::dontSendNotification);
        }
        ringMode.onChange = ringLine.onChange = [this] { readRing(); };
        ringFamous.onChange = [this]
        {
            const int pick = ringFamous.getSelectedId() - 2;
            if (pick < 0) return;
            PnordeEuclidLanes::fromPicture(PnordeEuclidLanes::famous()[static_cast<size_t>(pick)].picture, ring());
            ring().on = true;
            showRing(); changed();
        };
        for (auto* toggle : { &ringFlip, &ringLength })
        {
            addAndMakeVisible(*toggle);
            toggle->setThemeColours(palette.ink, palette.teal);
            toggle->onClick = [this] { readRing(); };
        }
        ringFlip.setTooltip("Swap hits and gaps.");
        ringLength.setTooltip("On = the lane becomes as long as the ring, so it loops at its own length. Off = the ring repeats inside the lane (a longer ring still stretches it).");
        addAndMakeVisible(ringToAll);
        ringToAll.setColour(juce::TextButton::buttonColourId, palette.middle);
        ringToAll.setColour(juce::TextButton::textColourOffId, palette.ink);
        ringToAll.setTooltip("Give every lane with a light the same steps, hits and turn.");
        ringToAll.onClick = [this]
        {
            const auto from = ring();
            for (auto& r : rings) if (r.on) { r.steps = from.steps; r.hits = from.hits; r.rotate = from.rotate; r.flip = from.flip; r.laneLength = from.laneLength; }
            changed();
        };
        for (auto* b : { &stylesTab, &ringsTab }) { addAndMakeVisible(*b); b->setColour(juce::TextButton::textColourOffId, palette.ink); }
        stylesTab.setTooltip("One rhythm for all lanes: pick a style and shape it.");
        ringsTab.setTooltip("A ring for every lane: hits spread evenly over any number of steps.");
        showRing();
    }
    // The chosen ring -> the controls (nothing is written by this).
    void showRing()
    {
        if (rings.empty()) return;
        const auto r = PnordeEuclidLanes::clean(ring(), ringTarget());
        const auto quiet_ = juce::dontSendNotification;
        const auto& lane = ringTarget();
        ringSteps.setValue(r.steps, quiet_);
        ringHits.setRange(0, juce::jmax(1, r.steps), 1); ringHits.setValue(r.hits, quiet_);
        ringTurn.setRange(0, juce::jmax(1, r.steps - 1), 1); ringTurn.setValue(r.rotate, quiet_);
        ringHigh.setRange(lane.low, lane.high, 1); ringHigh.setValue(r.high, quiet_);
        ringLow.setRange(lane.low, lane.high, 1); ringLow.setValue(r.low, quiet_);
        ringMix.setValue(r.mix, quiet_); ringStart.setValue(r.start, quiet_); ringSpan.setValue(r.span, quiet_);
        ringMode.setSelectedId(r.mode + 1, quiet_); ringLine.setSelectedId(r.line + 1, quiet_);
        ringFlip.setToggleState(r.flip, quiet_); ringLength.setToggleState(r.laneLength, quiet_);
        ringFamous.setSelectedId(1, quiet_);
        for (size_t i = 0; i < PnordeEuclidLanes::famous().size(); ++i)
            if (PnordeEuclidLanes::picture(r) == PnordeEuclidLanes::famous()[i].picture) ringFamous.setSelectedId(static_cast<int>(i) + 2, quiet_);
        placeRingControls();
        repaint();
    }
    // The controls -> the chosen ring. Touching a control also switches the ring on.
    void readRing()
    {
        auto& r = ring();
        r.steps = value(ringSteps); r.hits = juce::jmin(value(ringHits), r.steps); r.rotate = juce::jmin(value(ringTurn), r.steps - 1);
        r.high = value(ringHigh); r.low = value(ringLow); r.mix = value(ringMix); r.start = value(ringStart); r.span = value(ringSpan);
        r.mode = ringMode.getSelectedId() - 1; r.line = ringLine.getSelectedId() - 1;
        r.flip = ringFlip.getToggleState(); r.laneLength = ringLength.getToggleState();
        r.on = true;
        showRing();
        changed();
    }
    // REROLL: new rings for every lane with a light. VARY: a small nudge.
    void rollRings(bool gently)
    {
        auto& random = juce::Random::getSystemRandom();       // UI thread, never audio
        static constexpr int lengths[] { 8, 16, 16, 12, 16, 7, 9, 5, 11, 13, 10, 6, 15, 24, 32 };
        for (size_t i = 0; i < rings.size(); ++i)
        {
            auto& r = rings[i];
            if (!r.on) continue;
            if (gently)
            {
                const int what = random.nextInt(3);
                if (what == 0) r.hits += random.nextBool() ? 1 : -1; else r.rotate += random.nextBool() ? 1 : r.steps - 1;
            }
            else
            {
                r.steps = i == 0 ? (random.nextInt(3) == 0 ? 8 : 16) : lengths[random.nextInt(15)];
                r.hits = juce::jmax(2, r.steps / 5 + random.nextInt(juce::jmax(1, r.steps / 2)));
                r.rotate = random.nextInt(r.steps);
                r.line = random.nextInt(PnordeEuclidLanes::lineCount); r.span = 3 + random.nextInt(5);
            }
            r = PnordeEuclidLanes::clean(r, lanes[i].lane);
            if (r.hits == 0) r.hits = 1;
        }
        showRing(); changed();
    }

    // ---- layout ---------------------------------------------------------------------
    juce::Rectangle<int> ringRow(int i) const noexcept
    {
        const int n = juce::jmax(1, static_cast<int>(lanes.size())), h = juce::jmin(44, 520 / n);
        return { 28, 86 + i * h, 404, h - 4 };
    }
    int ringRowAt(juce::Point<int> at) const noexcept
    {
        for (int i = 0; i < static_cast<int>(lanes.size()); ++i) if (ringRow(i).contains(at)) return i;
        return -1;
    }
    // Where the controls are.
    void placeRingControls()
    {
        ringFamous.setBounds(690, 122, 212, 27);
        ringMode.setBounds(690, 178, 212, 27);
        ringFlip.setBounds(690, 214, 212, 24); ringLength.setBounds(690, 240, 212, 24);
        ringToAll.setBounds(690, 270, 212, 27);
        ringSteps.setBounds(526, 316, 376, 26); ringHits.setBounds(526, 346, 376, 26); ringTurn.setBounds(526, 376, 376, 26);
        const bool here = tab == 1 && !rings.empty();
        const bool pitch = here && ringTarget().role == PnordeRhythm::rolePitch, gate = here && ringTarget().role == PnordeRhythm::roleGate;
        const bool mixing = here && rings[static_cast<size_t>(ringLane)].mode == PnordeEuclidLanes::mixIn && !gate;
        ringLine.setBounds(526, 412, 146, 26); ringStart.setBounds(526, 442, 146, 26); ringSpan.setBounds(756, 442, 146, 26);
        ringHigh.setBounds(526, 412, 376, 26); ringLow.setBounds(526, 442, 376, 26);
        ringMix.setBounds(pitch ? 756 : 526, pitch ? 412 : 472, pitch ? 146 : 376, 26);
        for (auto* c : std::initializer_list<juce::Component*> { &ringLine, &ringStart, &ringSpan }) c->setVisible(pitch);
        ringHigh.setVisible(here && !pitch && !gate);
        ringLow.setVisible(here && !pitch && !gate && rings[static_cast<size_t>(ringLane)].mode != PnordeEuclidLanes::hitsOnly);
        ringMix.setVisible(mixing);
    }

    // ---- mouse ------------------------------------------------------------------------
    void ringDown(const juce::MouseEvent& e)
    {
        if (const int row = ringRowAt(e.getPosition()); row >= 0)
        {
            const bool light = e.x < ringRow(row).getX() + 28;
            if (row != ringLane) { ringLane = row; showRing(); }
            if (light) { ring().on = !ring().on; changed(); }
            return;
        }
        if (ringCircle.contains(e.getPosition())) { dragTurn = ring().rotate; dragAngle = angleAt(e.position); }
        else dragAngle = -100.0f;
    }
    void ringDrag(const juce::MouseEvent& e)
    {
        if (dragAngle < -50.0f) return;
        const int n = juce::jmax(1, ring().steps);
        const int by = juce::roundToInt((angleAt(e.position) - dragAngle) / juce::MathConstants<float>::twoPi * static_cast<float>(n));
        ringTurn.setValue((((dragTurn + by) % n) + n) % n);
    }
    float angleAt(juce::Point<float> p) const noexcept
    { const auto c = ringCircle.toFloat().getCentre(); return std::atan2(p.x - c.x, c.y - p.y); }

    // ---- pictures -----------------------------------------------------------------------
    // One lane as it will be: hits bright, gaps dim, as high as their value.
    void paintRingStrip(juce::Graphics& g, juce::Rectangle<float> area, int i, bool close)
    {
        if (static_cast<size_t>(i) >= output.size()) return;
        const auto& lane = output[static_cast<size_t>(i)];
        const auto& r = rings[static_cast<size_t>(i)];
        const auto colour = lanes[static_cast<size_t>(i)].colour;
        const int n = juce::jlimit(1, PnordeRhythm::maxSteps, lane.length), now = ringPlaying[static_cast<size_t>(i)];
        const float w = area.getWidth() / static_cast<float>(n), gap = w > 5.0f ? 1.5f : w > 2.5f ? 0.6f : 0.0f;
        const float height = static_cast<float>(juce::jmax(1, lane.high - lane.low));
        for (int k = 0; k < n; ++k)
        {
            const auto at = static_cast<size_t>(k);
            const juce::Rectangle<float> cell(area.getX() + w * static_cast<float>(k), area.getY(), juce::jmax(0.7f, w - gap), area.getHeight());
            const bool hit = r.on ? PnordeEuclidLanes::hitAt(PnordeEuclidLanes::clean(r, lane), k) : lane.role == PnordeRhythm::roleGate && lane.gates[at];
            g.setColour(palette.ink.withAlpha(k % juce::jmax(1, r.steps) == 0 ? 0.20f : 0.09f)); g.fillRect(cell);
            const float level = lane.role == PnordeRhythm::roleGate ? (lane.gates[at] ? 1.0f : 0.0f) : static_cast<float>(lane.values[at] - lane.low) / height;
            const auto shown = hit ? colour : colour.withMultipliedAlpha(0.42f);
            if (lane.role == PnordeRhythm::rolePitch)
                { g.setColour(shown); g.fillRect(cell.withHeight(juce::jmax(2.5f, area.getHeight() * 0.14f)).withY(area.getY() + (area.getHeight() * 0.86f) * (1.0f - level))); }
            else if (level > 0.001f) { g.setColour(shown); g.fillRect(cell.withTop(area.getBottom() - juce::jmax(2.0f, area.getHeight() * level))); }
            if (k == now) { g.setColour(palette.ink); g.drawRect(cell.expanded(0.5f), close ? 1.6f : 1.0f); }
        }
    }
    // The whole tab.
    void paintRings(juce::Graphics& g)
    {
        PnordeText::draw(g, "Every lane has its own ring: hits spread evenly over its steps. Click a lane, then turn and stretch its ring.", 35, 51, 700, 23, juce::Justification::centredLeft);
        for (int i = 0; i < static_cast<int>(lanes.size()); ++i)
        {
            const auto box = ringRow(i);
            const auto& l = lanes[static_cast<size_t>(i)];
            const auto& r = rings[static_cast<size_t>(i)];
            const bool chosen = i == ringLane;
            g.setColour(chosen ? l.colour.withAlpha(0.22f) : palette.middle.withAlpha(0.18f)); g.fillRect(box);
            if (chosen) { g.setColour(l.colour); g.drawRect(box, 2); }
            const auto light = juce::Rectangle<float>(11.0f, 11.0f).withCentre({ static_cast<float>(box.getX()) + 15.0f, static_cast<float>(box.getCentreY()) });
            g.setColour(r.on ? l.colour : palette.ink.withAlpha(0.45f));
            if (r.on) g.fillRect(light); else g.drawRect(light, 1.4f);
            g.setColour(palette.ink.withAlpha(r.on || chosen ? 1.0f : 0.62f)); g.setFont(font(11.0f, r.on || chosen));
            PnordeText::fitted(g, l.name, box.getX() + 30, box.getY(), 92, box.getHeight(), juce::Justification::centredLeft, 1);
            g.setFont(font(11.0f, true)); g.setColour(palette.ink.withAlpha(r.on ? 1.0f : 0.4f));
            PnordeText::draw(g, r.on ? juce::String(r.flip ? r.steps - r.hits : r.hits) + " / " + juce::String(r.steps) : juce::String("-"), box.getX() + 124, box.getY(), 52, box.getHeight(), juce::Justification::centred);
            paintRingStrip(g, box.toFloat().withTrimmedLeft(180.0f).reduced(4.0f, juce::jmin(7.0f, static_cast<float>(box.getHeight()) * 0.18f)), i, false);
        }
        if (rings.empty()) return;
        const auto& r = rings[static_cast<size_t>(ringLane)];
        const auto& chosen = lanes[static_cast<size_t>(ringLane)];
        // the ring
        const auto area = ringCircle.toFloat();
        const auto centre = area.getCentre();
        const int n = juce::jmax(1, r.steps), now = ringPlaying[static_cast<size_t>(ringLane)];
        const float radius = area.getWidth() * 0.5f - 12.0f;
        const auto at = [&](int i, float d)
        { const float a = juce::MathConstants<float>::twoPi * static_cast<float>(i) / static_cast<float>(n); return juce::Point<float>(centre.x + d * std::sin(a), centre.y - d * std::cos(a)); };
        g.setColour(palette.cream.withAlpha(0.5f)); g.fillEllipse(area.reduced(2.0f));
        g.setColour(palette.teal.withAlpha(0.4f)); g.drawEllipse(area.reduced(12.0f), 1.0f);
        juce::Path shape; int corners = 0;
        for (int i = 0; i < n; ++i) if (PnordeEuclidLanes::hitAt(r, i)) { if (corners++ == 0) shape.startNewSubPath(at(i, radius)); else shape.lineTo(at(i, radius)); }
        const auto hue = r.on ? chosen.colour : palette.ink.withAlpha(0.4f);
        if (corners > 1)
        {
            shape.closeSubPath();
            g.setColour(hue.withMultipliedAlpha(0.16f)); g.fillPath(shape);
            g.setColour(hue); g.strokePath(shape, juce::PathStrokeType(1.8f));
        }
        for (int i = 0; i < n; ++i)
        {
            const bool hit = PnordeEuclidLanes::hitAt(r, i), sounding = now >= 0 && now % n == i;
            const float size = hit ? (n > 48 ? 3.5f : 7.0f) : n > 48 ? 1.2f : 2.6f;
            g.setColour(hit ? hue : palette.ink.withAlpha(0.45f));
            g.fillEllipse(juce::Rectangle<float>(size * 2.0f, size * 2.0f).withCentre(at(i, radius)));
            if (i == 0) { g.setColour(palette.ink); g.drawEllipse(juce::Rectangle<float>(size * 2.0f + 6.0f, size * 2.0f + 6.0f).withCentre(at(i, radius)), 1.4f); }
            if (sounding) { g.setColour(palette.ink); g.drawLine({ centre, at(i, radius - 12.0f) }, 1.6f); }
        }
        const auto plate = juce::Rectangle<float>(86.0f, 44.0f).withCentre(centre);
        g.setColour(palette.paper.withAlpha(0.88f)); g.fillRoundedRectangle(plate, 4.0f);
        g.setColour(palette.ink); g.setFont(font(20.0f, true));
        PnordeText::draw(g, juce::String(corners) + " / " + juce::String(n), plate.toNearestInt().removeFromTop(27), juce::Justification::centred);
        g.setFont(font(10.0f)); g.setColour(palette.ink.withAlpha(0.8f));
        PnordeText::fitted(g, r.on ? juce::String("hits / steps") : juce::String("ring is off"), plate.toNearestInt().removeFromBottom(17), juce::Justification::centred, 1);
        // names of things
        g.setFont(font(14.0f, true)); g.setColour(PnordeStyle::readableOn(palette.paper, chosen.colour));
        PnordeText::fitted(g, chosen.name + " LANE", 690, 84, 212, 20, juce::Justification::centredLeft, 1);
        g.setFont(font(11.0f, true)); g.setColour(palette.teal);
        PnordeText::draw(g, "START FROM", 690, 105, 212, 16, juce::Justification::centredLeft);
        PnordeText::draw(g, "HOW IT IS WRITTEN", 690, 161, 212, 16, juce::Justification::centredLeft);
        label(g, "STEPS", 446, 315, palette.teal); label(g, "HITS", 446, 345, palette.coral); label(g, "TURN", 446, 375, palette.amber);
        if (chosen.lane.role == PnordeRhythm::rolePitch)
        {
            label(g, "MELODY", 446, 411, palette.lavender); label(g, "START NOTE", 446, 441, palette.lavender); label(g, "RANGE", 690, 441, palette.amber);
            if (ringMix.isVisible()) label(g, "MIX", 690, 411, palette.teal);
        }
        else if (chosen.lane.role != PnordeRhythm::roleGate)
        {
            label(g, "HIT", 446, 411, palette.coral);
            if (ringLow.isVisible()) label(g, "GAP", 446, 441, palette.lavender);
            if (ringMix.isVisible()) label(g, "MIX", 446, 471, palette.teal);
        }
        g.setColour(palette.cream.withAlpha(0.55f)); g.fillRoundedRectangle(ringStrip.toFloat(), 5.0f);
        g.setColour(palette.teal.withAlpha(0.45f)); g.drawRoundedRectangle(ringStrip.toFloat(), 5.0f, 1.0f);
        paintRingStrip(g, ringStrip.toFloat().reduced(6.0f), ringLane, true);
    }

    std::vector<Ring> rings;
    std::vector<int> ringPlaying;
    int ringLane = 0, dragTurn = 0;
    float dragAngle = -100.0f;
    const juce::Rectangle<int> ringCircle { 446, 84, 224, 224 }, ringStrip { 446, 508, 456, 100 };
    juce::Slider ringSteps, ringHits, ringTurn, ringHigh, ringLow, ringMix, ringStart, ringSpan;
    juce::ComboBox ringFamous, ringMode, ringLine;
    PnordeGeneratorToggle ringFlip { "SWAP HITS AND GAPS" }, ringLength { "LANE AS LONG AS THE RING" };
    juce::TextButton ringToAll { "SAME RING FOR ALL LIT LANES" };
