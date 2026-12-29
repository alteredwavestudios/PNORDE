// ============================================================================
// PnordeExpressPanel.inl - v0.13.0: the windows EXPRESS and OUTPUT
// ============================================================================
// WHAT IT DOES
//   EXPRESS   makes held chords move. 1 pick a movement (a card), 2 make it yours (how much,
//             how fast, together or one by one), 3 choose what moves in your synth.
//             The big picture shows what happens to two chords, HEAR IT plays them.
//   OUTPUT    how the notes reach your synth: STANDARD, POLY AT, MPE or KEYMAP.
//
// WHO USES IT
//   PluginEditor.cpp includes this file. showExpressPanel() and showOutputPanel() open the
//   windows; the COMPOSITION window calls pnordeApplyExpressPreset() when it writes a song.
//
// HOW TO READ THE PICTURES
//   One note = one ribbon, from left to right = time. The harder the note is pressed at a
//   moment, the thicker the ribbon is there. The cards use the same language, only smaller.
//
// HOW TO CHANGE IT
//   a new card        add a line at the END of pnordeMovements() and its place in 'order'
//   a new movement    see "HOW TO CHANGE IT" in PnordeTuningOutput.h
//   where things are  resized() and the numbers in the paint functions; both count in pixels
//                     from the top left corner of the window
//
// BE CAREFUL
//   The first seven lines of pnordeMovements() are used by number (genres choose their
//   movement with PnordeBand::expressPreset). Never change their order.
//   Every control writes a host parameter at once: there is nothing to apply, the DAW can
//   record it, and the timer below notices when the DAW moves it.
// ============================================================================

// ---- the movements on the cards -------------------------------------------------------------
struct PnordeMovement { const char* name; const char* says; PnordeTuningOutput::Express e; };
// All movements. The first seven are used by number by the genres: add new ones at the end.
static const std::vector<PnordeMovement>& pnordeMovements()
{
    namespace o = PnordeTuningOutput;
    static const std::vector<PnordeMovement> list {
        //                                                 depth spread motion    rate detune timbre
        { "OFF",           "stands still",               {  0, 50, o::still,     2,  0,  0 } },
        { "STRING SWELL",  "grows slowly",               { 60, 55, o::swell,     2,  4, 25 } },
        { "AMBIENT BLOOM", "breathes in and out",        { 70, 85, o::breathe,   1,  8, 40 } },
        { "SHIMMER KEYS",  "trembles lightly",           { 40, 70, o::shimmer,   2,  3, 30 } },
        { "DRIFTING PAD",  "wanders freely",             { 65, 90, o::drift,     1, 12, 50 } },
        { "TRANCE GATE",   "chops in time",              { 85, 45, o::pulse,     5,  0, 60 } },
        { "WOBBLE STACK",  "fast waves",                 { 80, 75, o::breathe,   4, 18, 90 } },
        { "FADE AWAY",     "strong, then softer",        { 80, 40, o::fade,      2,  0, 30 } },
        { "PUMP",          "ducks on every beat",        { 80,  0, o::pump,      4,  0, 30 } },
        { "RIPPLE",        "a wave, low to high",        { 80,100, o::ripple,    3,  0, 50 } },
        { "HEARTBEAT",     "ba-dum, ba-dum",             { 75, 30, o::heartbeat, 3,  0, 20 } },
        { "RANDOM STEPS",  "jumps to new levels",        { 75, 80, o::steps,     5,  0, 60 } },
        { "BRIGHT TOP",    "high notes stand out",       { 60,100, o::still,     2,  0, 60 } } };
    return list;
}
// Writes one of them into the host parameters. The controller of step 3 stays: it depends on your synth.
static void pnordeApplyExpressPreset(PolyrhythmMIDIProcessor& processor, int i)
{
    using P = PolyrhythmMIDIProcessor;
    const auto& list = pnordeMovements();
    const auto& e = list[static_cast<size_t>(juce::jlimit(0, static_cast<int>(list.size()) - 1, i))].e;
    processor.setExpressValue(P::exDepth, e.depth);   processor.setExpressValue(P::exSpread, e.spread);
    processor.setExpressValue(P::exMotion, e.motion); processor.setExpressValue(P::exRate, e.rate);
    processor.setExpressValue(P::exDetune, e.detune); processor.setExpressValue(P::exTimbre, e.timbre);
    processor.setExpressValue(P::exRestart, e.restart ? 1 : 0);
}

// ---- drawing helpers ---------------------------------------------------------------------------
// One ribbon. thick(t) is 0..1 and lift(t) moves the middle up (pixels), t runs from 0 (left) to 1 (right).
template <typename Thick, typename Lift>
// A line that gets thicker and thinner: thick(0..1) = how strong, lift(0..1) = how far up it is bent.
static juce::Path pnordeRibbon(juce::Rectangle<float> area, Thick&& thick, Lift&& lift)
{
    const int n = juce::jlimit(8, 900, juce::roundToInt(area.getWidth() / 1.5f));
    std::vector<juce::Point<float>> under;
    under.reserve(static_cast<size_t>(n) + 1);
    juce::Path path;
    for (int i = 0; i <= n; ++i)
    {
        const double t = static_cast<double>(i) / n;
        const float x = area.getX() + area.getWidth() * static_cast<float>(t);
        const float half = juce::jmax(0.7f, area.getHeight() * 0.5f * static_cast<float>(thick(t))), y = area.getCentreY() - lift(t);
        if (i == 0) path.startNewSubPath(x, y - half); else path.lineTo(x, y - half);
        under.push_back({ x, y + half });
    }
    for (auto p = under.rbegin(); p != under.rend(); ++p) path.lineTo(*p);
    path.closeSubPath();
    return path;
}
// The colour of a note of the chord, from the lowest (0) up.
static juce::Colour pnordeVoiceColour(const ThemeDefinition& t, int voice)
{ const juce::Colour colours[] { t.teal, t.amber, t.coral, t.lavender }; return colours[static_cast<size_t>(voice % 4)]; }
// The frame of a card: a cut corner, brighter under the mouse, amber when chosen.
static juce::Colour pnordeCardFrame(juce::Graphics& g, juce::Rectangle<float> r, const ThemeDefinition& t, bool chosen, bool over)
{
    const auto body = t.paper.interpolatedWith(chosen ? t.amber : t.middle, chosen ? 0.24f : over ? 0.62f : 0.42f);
    const auto shape = PnordeStyle::chamfer(r.reduced(1.0f), 7.0f);
    g.setColour(body); g.fillPath(shape);
    g.setColour(chosen ? t.amber : over ? t.teal : t.ink.withAlpha(0.22f));
    g.strokePath(shape, juce::PathStrokeType(chosen ? 2.0f : 1.0f));
    return body;
}

// ---- a movement as a card --------------------------------------------------------------------------
class PnordeMoveCard final : public juce::Button
{
public:
    PnordeMoveCard(const ThemeDefinition& t, int which) : juce::Button({}), palette(t), preset(which)
    {
        const auto& m = pnordeMovements()[static_cast<size_t>(which)];
        setButtonText(m.name);
        setTooltip(PnordeTuningOutput::motionAbout(m.e.motion));
    }
    void setChosen(bool on) { if (chosen != on) { chosen = on; repaint(); } }
    bool isChosen() const noexcept { return chosen; }
    void paintButton(juce::Graphics& g, bool over, bool) override
    {
        const auto& m = pnordeMovements()[static_cast<size_t>(preset)];
        const auto body = pnordeCardFrame(g, getLocalBounds().toFloat(), palette, chosen, over);
        // three notes of a chord during two bars (slow movements) or one bar (fast ones)
        auto e = m.e; e.depth = 100;
        const double beats = PnordeTuningOutput::rateBeats(e.rate) >= 4.0 ? 8.0 : 4.0;
        const juce::Rectangle<float> pic(8.0f, 5.0f, static_cast<float>(getWidth()) - 16.0f, static_cast<float>(getHeight()) - 36.0f);
        for (int v = 0; v < 3; ++v)
        {
            const auto row = pic.withHeight(pic.getHeight() / 3.0f).translated(0.0f, pic.getHeight() / 3.0f * static_cast<float>(2 - v)).reduced(0.0f, 0.6f);
            g.setColour(pnordeVoiceColour(palette, v).withAlpha(chosen || over ? 1.0f : 0.85f));
            g.fillPath(pnordeRibbon(row, [&](double t) { return PnordeTuningOutput::shape(e, v, 3, t * beats, 0.0, 41u + static_cast<std::uint32_t>(v) * 97u); }, [](double) { return 0.0f; }));
        }
        const int w = getWidth() - 12, h = getHeight();
        g.setColour(PnordeStyle::readableOn(body, palette.ink)); g.setFont(font(11.0f, true));
        PnordeText::fitted(g, m.name, 6, h - 30, w, 14, juce::Justification::centred, 1);
        g.setFont(font(10.5f));
        PnordeText::fitted(g, m.says, 6, h - 17, w, 14, juce::Justification::centred, 1);
    }
private:
    const ThemeDefinition palette;
    const int preset;
    bool chosen = false;
};

// ---- something that moves in your synth, as a small meter ----------------------------------------------
class PnordeMeterChip final : public juce::Button
{
public:
    PnordeMeterChip(const ThemeDefinition& t, const juce::String& name, const juce::String& tip) : juce::Button({}), palette(t) { setButtonText(name); setTooltip(tip); }
    void setState(bool switchedOn, float value)
    {
        value = juce::jlimit(0.0f, 1.0f, value);
        if (on == switchedOn && std::abs(level - value) < 0.004f) return;
        on = switchedOn; level = value; repaint();
    }
    bool isOn() const noexcept { return on; }
    void paintButton(juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat();
        const auto body = pnordeCardFrame(g, r, palette, on, over && isEnabled());
        if (on && level > 0.0f)
        {
            g.saveState(); g.reduceClipRegion(PnordeStyle::chamfer(r.reduced(2.0f), 6.0f));
            g.setColour(palette.amber.withAlpha(0.55f)); g.fillRect(r.withWidth(r.getWidth() * level));
            g.restoreState();
        }
        g.setColour(PnordeStyle::readableOn(body, palette.ink).withAlpha(isEnabled() ? 1.0f : 0.45f)); g.setFont(font(11.0f, true));
        PnordeText::fitted(g, getButtonText(), 4, 0, getWidth() - 8, getHeight(), juce::Justification::centred, 1);
    }
private:
    const ThemeDefinition palette;
    bool on = false;
    float level = 0.0f;
};

// ============================================================================
// WINDOW: EXPRESS
// ============================================================================
class PnordeExpressPanel final : public juce::Component, private juce::Timer
{
public:
    // A chord for the picture and for HEAR IT.
    struct Shown { std::array<int, 12> notes {}; int count = 0; juce::String name; };
    std::function<void()> onClose, onChanged, onOutput;

    // two: the two chords that the picture shows.
    PnordeExpressPanel(const ThemeDefinition& theme, PolyrhythmMIDIProcessor& p, const std::array<Shown, 2>& two)
        : palette(theme), processor(p), chords(two)
    {
        setOpaque(false);
        title(onOff, "ON", "EXPRESS on or off. Off = chords stand still. Switch while HEAR IT plays to hear the difference.");
        onOff.setThemeColours(palette.ink, palette.amber);
        onOff.onClick = [this] { switchOnOff(onOff.getToggleState()); };
        button(hearIt, "HEAR IT", "Loops these two chords, even while your DAW is stopped. Turn the controls while you listen.", [this] { hear(); });
        button(closeX, "X", "Close", [this] { if (onClose) onClose(); });
        button(close, "CLOSE", "Close. What you chose is already in use.", [this] { if (onClose) onClose(); });
        closeX.setColour(juce::TextButton::buttonColourId, palette.coral.brighter(0.2f));
        closeX.setColour(juce::TextButton::textColourOffId, palette.coral.contrasting(1.0f));
        for (int i : order)
        {
            auto& card = cards.emplace_back(std::make_unique<PnordeMoveCard>(palette, i));
            card->onClick = [this, i] { pnordeApplyExpressPreset(processor, i); changed(); };
            addAndMakeVisible(*card);
        }
        slider(depth, 0, 100, PolyrhythmMIDIProcessor::exDepth, "DEPTH: how much the chord moves. 0 = not at all (then only your AFTERTOUCH lane counts).");
        slider(spread, 0, 100, PolyrhythmMIDIProcessor::exSpread, "SPREAD: 0 = all notes of the chord move together, 100 = every note goes its own way.");
        slider(detune, 0, 50, PolyrhythmMIDIProcessor::exDetune, "DETUNE: every note a little off, in cents, like several players at once. Only with OUT: MPE.");
        slider(timbre, 0, 100, PolyrhythmMIDIProcessor::exTimbre, "TIMBRE: the high notes brighter than the low ones, and moving (CC 74 for every note). Only with OUT: MPE.");
        for (int i = 0; i < PnordeTuningOutput::rateCount; ++i)
            button(speeds[static_cast<size_t>(i)], PnordeTuningOutput::rateName(i), "SPEED: one round of the movement lasts this long.",
                   [this, i] { processor.setExpressValue(PolyrhythmMIDIProcessor::exRate, i); changed(); });
        static const char* const startNames[] { "RUNS THROUGH", "WITH EVERY CHORD" };
        static const char* const startTips[] { "The movement follows the song, wherever a chord begins.", "Every new chord starts the movement from its beginning." };
        for (int i = 0; i < 2; ++i)
            button(starts[static_cast<size_t>(i)], startNames[i], startTips[i], [this, i] { processor.setExpressValue(PolyrhythmMIDIProcessor::exRestart, i); changed(); });
        touch = std::make_unique<PnordeMeterChip>(palette, "AFTERTOUCH", "Pressure on the keys. EXPRESS always moves this one. In many sounds it opens the filter or adds vibrato.");
        addAndMakeVisible(*touch);
        for (int i = 0; i < PnordeTuningOutput::alsoCount; ++i)
        {
            const auto& a = PnordeTuningOutput::also(i);
            auto& chip = chips.emplace_back(std::make_unique<PnordeMeterChip>(palette, a.name, juce::String("Moves this too: ") + a.about));
            chip->onClick = [this, i]
            {
                const int cc = PnordeTuningOutput::also(i).cc, now = processor.getExpressValue(PolyrhythmMIDIProcessor::exController);
                processor.setExpressValue(PolyrhythmMIDIProcessor::exController, now == cc ? 0 : cc); changed();
            };
            addAndMakeVisible(*chip);
        }
        button(output, "OUT", "How PNORDE talks to your synth. With POLY AT or MPE every note of the chord can move by itself.", [this] { if (onOutput) onOutput(); });
        setSize(880, 640);               // last: it calls resized(), which needs all the parts above
        refresh();
        startTimerHz(30);
    }
    ~PnordeExpressPanel() override { stopTimer(); if (hearing) processor.preview().stop(); }

    // ---- where everything is ----
    void resized() override
    {
        onOff.setBounds(598, 21, 64, 26); hearIt.setBounds(670, 19, 150, 30); closeX.setBounds(832, 19, 32, 30);
        for (size_t i = 0; i < cards.size(); ++i)
            cards[i]->setBounds(28 + static_cast<int>(i % 6) * 138, 304 + static_cast<int>(i / 6) * 66, 134, 61);
        depth.setBounds(178, 461, 170, 24); spread.setBounds(178, 489, 170, 24);
        for (int i = 0; i < PnordeTuningOutput::rateCount; ++i) speeds[static_cast<size_t>(i)].setBounds(104 + i * 47, 518, 45, 24);
        for (int i = 0; i < 2; ++i) starts[static_cast<size_t>(i)].setBounds(532 + i * 162, 461, 158, 24);
        detune.setBounds(594, 489, 170, 24); timbre.setBounds(594, 518, 170, 24);
        touch->setBounds(28, 570, 104, 26);
        for (size_t i = 0; i < chips.size(); ++i) chips[i]->setBounds(150 + static_cast<int>(i) * 110, 570, 104, 26);
        output.setBounds(612, 569, 240, 28);
        close.setBounds(744, 603, 108, 27);
    }
    void paint(juce::Graphics& g) override
    {
        const auto needed = [&g](int top, int bottom) { return g.clipRegionIntersects({ 0, top, 880, bottom - top }); };
        const auto frame = getLocalBounds().toFloat().reduced(2.0f);
        g.setColour(palette.paper.withAlpha(0.97f)); g.fillRoundedRectangle(frame, 14.0f);
        g.setColour(palette.teal); g.drawRoundedRectangle(frame, 14.0f, 2.0f);
        if (needed(0, 74))
        {
            g.setColour(palette.lavender); g.fillRoundedRectangle(19, 19, 5, 33, 2);
            g.setColour(palette.ink); g.setFont(font(21, true));
            PnordeText::draw(g, "EXPRESS", 35, 18, 300, 32, juce::Justification::centredLeft);
            g.setFont(font(12)); g.setColour(palette.ink.withAlpha(0.9f));
            PnordeText::fitted(g, "Chords that move. A held chord can grow, breathe, pump or shimmer instead of standing still.", 35, 49, 560, 20, juce::Justification::centredLeft, 1);
        }
        if (needed(74, 262)) paintPicture(g);
        if (needed(258, 640)) paintWords(g);
    }
    // Everything on screen follows the host parameters.
    void refresh()
    {
        const auto e = processor.getExpress();
        const int mode = processor.getOutputMode();
        const bool mpe = mode == PnordeTuningOutput::mpe, on = e.active();
        drawn = e; drawnMode = mode;
        onOff.setToggleState(on, juce::dontSendNotification);
        if (on) { kept = e; hasKept = true; }
        depth.setValue(e.depth, juce::dontSendNotification); spread.setValue(e.spread, juce::dontSendNotification);
        detune.setValue(e.detune, juce::dontSendNotification); timbre.setValue(e.timbre, juce::dontSendNotification);
        detune.setEnabled(mpe); timbre.setEnabled(mpe);
        spread.setEnabled(PnordeTuningOutput::perNotePressure(mode));
        for (auto* s : { &depth, &spread, &detune, &timbre }) s->setAlpha(s->isEnabled() ? 1.0f : 0.4f);
        const int now = cardNow();
        for (size_t i = 0; i < cards.size(); ++i) cards[i]->setChosen(on && order[i] == now);
        for (int i = 0; i < PnordeTuningOutput::rateCount; ++i) lit(speeds[static_cast<size_t>(i)], e.rate == i);
        for (int i = 0; i < 2; ++i) lit(starts[static_cast<size_t>(i)], (e.restart ? 1 : 0) == i);
        for (int i = 0; i < PnordeTuningOutput::alsoCount; ++i)
        {
            const int cc = PnordeTuningOutput::also(i).cc;
            chips[static_cast<size_t>(i)]->setEnabled(!processor.laneMoves(cc) && !(mpe && cc == 74));
        }
        output.setButtonText("OUT: " + juce::String(PnordeTuningOutput::modeName(mode)) + "  -  CHANGE ...");
        hearIt.setButtonText(hearing ? "STOP" : "HEAR IT");
        hearIt.setColour(juce::TextButton::buttonColourId, hearing ? palette.coral : palette.teal);
        hearIt.setColour(juce::TextButton::textColourOffId, PnordeStyle::readableOn(hearing ? palette.coral : palette.teal, juce::Colours::white));
        if (hearing && std::abs(chordBeats() - tapeBeats) > 0.01) { tapeBeats = chordBeats(); processor.preview().replace(tape()); }
        makeRibbons(); showLevels();
        repaint();
    }

private:
    // The cards in the order they are shown (numbers of pnordeMovements): long movements first, then the fast ones.
    static constexpr std::array<int, 12> order { 1, 7, 2, 4, 12, 3, 8, 5, 6, 9, 10, 11 };

    // ---- small helpers for the controls ----
    void title(juce::Button& b, const char* text, const char* tip) { b.setButtonText(text); b.setTooltip(tip); addAndMakeVisible(b); }
    void button(juce::TextButton& b, const char* text, const char* tip, std::function<void()> fn)
    {
        title(b, text, tip);
        b.setColour(juce::TextButton::buttonColourId, palette.middle); b.setColour(juce::TextButton::textColourOffId, palette.ink);
        b.onClick = std::move(fn);
    }
    void lit(juce::TextButton& b, bool on)
    {
        b.setColour(juce::TextButton::buttonColourId, on ? palette.amber : palette.middle);
        b.setColour(juce::TextButton::textColourOffId, on ? PnordeStyle::readableOn(palette.amber, juce::Colours::black) : palette.ink);
    }
    void slider(juce::Slider& s, int lo, int hi, int field, const char* tip)
    {
        s.setRange(lo, hi, 1); s.setSliderStyle(juce::Slider::LinearHorizontal); s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 38, 20);
        s.setTooltip(tip);
        s.setColour(juce::Slider::trackColourId, palette.amber); s.setColour(juce::Slider::thumbColourId, palette.amber.brighter(0.3f));
        s.setColour(juce::Slider::backgroundColourId, palette.middle); s.setColour(juce::Slider::textBoxBackgroundColourId, palette.paper);
        s.setColour(juce::Slider::textBoxTextColourId, palette.ink); s.setColour(juce::Slider::textBoxOutlineColourId, palette.amber.withAlpha(0.5f));
        s.onValueChange = [this, &s, field] { processor.setExpressValue(field, juce::roundToInt(s.getValue())); changed(); };
        addAndMakeVisible(s);
    }
    void changed() { refresh(); if (onChanged) onChanged(); }
    // OFF keeps in mind what you had, ON brings it back.
    void switchOnOff(bool on)
    {
        using P = PolyrhythmMIDIProcessor;
        if (on)
        {
            auto e = hasKept ? kept : pnordeMovements()[static_cast<size_t>(cardNow())].e;
            if (e.depth == 0 && e.detune == 0 && e.timbre == 0) e = pnordeMovements()[1].e;
            if (!hasKept && processor.getExpressValue(P::exMotion) == PnordeTuningOutput::still) { pnordeApplyExpressPreset(processor, 1); changed(); return; }   // the very first time
            processor.setExpressValue(P::exDepth, e.depth); processor.setExpressValue(P::exDetune, e.detune); processor.setExpressValue(P::exTimbre, e.timbre);
        }
        else for (int field : { P::exDepth, P::exDetune, P::exTimbre }) processor.setExpressValue(field, 0);
        changed();
    }
    // The card that comes closest to what is set now.
    int cardNow() const
    {
        const auto e = processor.getExpress();
        int best = 1, least = 1000;
        for (int i : order)
        {
            const auto& c = pnordeMovements()[static_cast<size_t>(i)].e;
            const int away = (c.motion == e.motion ? 0 : 100) + std::abs(c.rate - e.rate);
            if (away < least) { least = away; best = i; }
        }
        return best;
    }

    // ---- HEAR IT -------------------------------------------------------------------------------
    // How long each of the two chords lasts: one round of the movement, but one bar at least and two at most.
    double chordBeats() const { return juce::jlimit(4.0, 8.0, PnordeTuningOutput::rateBeats(processor.getExpressValue(PolyrhythmMIDIProcessor::exRate))); }
    PnordeHearLoop::Loop tape() const
    {
        std::vector<PnordeMidiExport::Held> list;
        for (const auto& c : chords) list.push_back({ c.notes, c.count, chordBeats() });
        return PnordeMidiExport::plainLoop(list, 4.0, true, 92);
    }
    void hear()
    {
        hearing = !hearing;
        silent = false; startedAt = juce::Time::getMillisecondCounter(); tapeBeats = chordBeats();
        if (hearing) processor.preview().start(tape(), 0.0);
        else processor.preview().stop();
        refresh();
    }

    // ---- the picture ------------------------------------------------------------------------------
    juce::Rectangle<float> half(int i) const { return { 28.0f + static_cast<float>(i) * 416.0f, 78.0f, 408.0f, 178.0f }; }
    juce::Rectangle<float> field(int i) const { return half(i).withTrimmedTop(20.0f).withTrimmedBottom(17.0f).withTrimmedLeft(36.0f).withTrimmedRight(8.0f); }
    juce::Rectangle<float> row(int i, int voice) const
    {
        const auto f = field(i);
        const float h = f.getHeight() / static_cast<float>(juce::jmax(1, chords[static_cast<size_t>(i)].count));
        return { f.getX(), f.getBottom() - h * static_cast<float>(voice + 1), f.getWidth(), h };
    }
    // What the synth gets for one note at this moment. STANDARD: one pressure for the whole chord.
    PnordeTuningOutput::VoiceExpression voiceAt(int i, int voice, double beatInChord) const
    {
        const auto& c = chords[static_cast<size_t>(i)];
        const double on = chordBeats() * i, beat = on + beatInChord;
        const auto one = [&](int v) { return PnordeTuningOutput::evaluate(drawn, v, c.count, beat, on, laneLevel, 0x5eedu + static_cast<std::uint32_t>(c.notes[static_cast<size_t>(v)]) * 31u); };
        auto x = one(voice);
        if (PnordeTuningOutput::perNotePressure(drawnMode) || c.count == 0) return x;
        int sum = 0;
        for (int v = 0; v < c.count; ++v) sum += one(v).pressure;
        x.pressure = sum / c.count; x.detuneCents = 0.0;
        return x;
    }
    // The shapes of the picture: one ribbon for each note, thick where the pressure is high.
    void makeRibbons()
    {
        int sum = 0; const int length = juce::jmax(1, processor.getLaneLength(6));
        for (int s = 0; s < length; ++s) sum += processor.getLaneValue(6, s);
        laneLevel = juce::jlimit(0, 127, juce::roundToInt(1.27 * sum / length));
        const bool mpe = drawnMode == PnordeTuningOutput::mpe;
        for (int i = 0; i < 2; ++i)
        {
            auto& mine = ribbons[static_cast<size_t>(i)]; auto& bright = cores[static_cast<size_t>(i)];
            mine.clear(); bright.clear();
            const int count = chords[static_cast<size_t>(i)].count;
            for (int v = 0; v < count; ++v)
            {
                const auto area = row(i, v).reduced(0.0f, row(i, v).getHeight() > 16.0f ? 2.5f : 1.0f);
                const auto lift = [&](double t) { return mpe ? static_cast<float>(voiceAt(i, v, t * chordBeats()).detuneCents) * 0.14f : 0.0f; };
                mine.push_back(pnordeRibbon(area, [&](double t) { return voiceAt(i, v, t * chordBeats()).pressure / 127.0; }, lift));
                if (mpe && drawn.timbre > 0)
                    bright.push_back(pnordeRibbon(area, [&](double t) { const auto x = voiceAt(i, v, t * chordBeats()); return x.pressure / 127.0 * juce::jlimit(0.0, 0.7, (x.timbre - 40) / 124.0); }, lift));
            }
        }
    }
    // Two chords after each other, with everything the movement does to them.
    void paintPicture(juce::Graphics& g)
    {
        const bool on = drawn.active();
        for (int i = 0; i < 2; ++i)
        {
            const auto box = half(i), f = field(i);
            if (!g.clipRegionIntersects(box.toNearestInt())) continue;
            const auto& c = chords[static_cast<size_t>(i)];
            g.setColour(palette.middle.withAlpha(0.28f)); g.fillPath(PnordeStyle::chamfer(box, 8.0f));
            g.setColour(palette.ink); g.setFont(font(12.5f, true));
            PnordeText::fitted(g, c.name, juce::roundToInt(box.getX()) + 10, juce::roundToInt(box.getY()) + 2, 180, 17, juce::Justification::centredLeft, 1);
            const int beats = juce::roundToInt(chordBeats());
            for (int b = 0; b <= beats; ++b)
            {
                const float x = f.getX() + f.getWidth() * static_cast<float>(b) / static_cast<float>(beats);
                g.setColour(palette.ink.withAlpha(b % 4 == 0 ? 0.32f : 0.13f)); g.fillRect(x, f.getY(), 1.0f, f.getHeight());
                if (b == beats) continue;
                g.setColour(palette.ink.withAlpha(0.75f)); g.setFont(PnordeFonts::mono(10.5f, b % 4 == 0));
                PnordeText::draw(g, juce::String(b % 4 + 1), juce::Rectangle<float>(x + 1.0f, f.getBottom() + 1.0f, 18.0f, 14.0f), juce::Justification::centredLeft);
            }
            const auto spelling = PnordeChordDiagram::Spelling::of(std::vector<int>(c.notes.begin(), c.notes.begin() + c.count));
            for (int v = 0; v < c.count && v < static_cast<int>(ribbons[static_cast<size_t>(i)].size()); ++v)
            {
                const auto colour = on ? pnordeVoiceColour(palette, v) : palette.ink.withAlpha(0.35f);
                const auto r = row(i, v);
                g.setColour(PnordeStyle::readableOn(palette.paper.interpolatedWith(palette.middle, 0.28f), on ? colour : palette.ink, 3.0f)); g.setFont(font(juce::jmin(12.5f, r.getHeight() * 0.9f), true));
                PnordeText::draw(g, PnordeDiagramView::noteText(c.notes[static_cast<size_t>(v)], false, spelling), juce::Rectangle<float>(box.getX() + 6.0f, r.getY(), 28.0f, r.getHeight()), juce::Justification::centred);
                g.setColour(colour); g.fillPath(ribbons[static_cast<size_t>(i)][static_cast<size_t>(v)]);
                if (v < static_cast<int>(cores[static_cast<size_t>(i)].size())) { g.setColour(juce::Colours::white.withAlpha(0.62f)); g.fillPath(cores[static_cast<size_t>(i)][static_cast<size_t>(v)]); }
            }
        }
        if (playingBeat < 0.0) return;
        const int i = juce::jlimit(0, 1, static_cast<int>(playingBeat / chordBeats()));
        const float x = lineX();
        g.setColour(palette.ink.withAlpha(0.85f)); g.fillRect(x - 0.75f, field(i).getY() - 2.0f, 1.5f, field(i).getHeight() + 4.0f);
        for (int v = 0; v < chords[static_cast<size_t>(i)].count; ++v)
        {   // a light on every note, as big as the note is loud
            const float size = 3.0f + voiceAt(i, v, playingBeat - i * chordBeats()).pressure / 127.0f * juce::jmin(9.0f, row(i, v).getHeight() * 0.4f);
            g.setColour(juce::Colours::white); g.fillEllipse(juce::Rectangle<float>(size, size).withCentre({ x, row(i, v).getCentreY() }));
        }
    }
    float lineX() const
    {
        const int i = juce::jlimit(0, 1, static_cast<int>(playingBeat / chordBeats()));
        return field(i).getX() + field(i).getWidth() * static_cast<float>((playingBeat - i * chordBeats()) / chordBeats());
    }

    // ---- the words ---------------------------------------------------------------------------------
    void paintWords(juce::Graphics& g)
    {
        const int mode = drawnMode;
        const bool each = PnordeTuningOutput::perNotePressure(mode), mpe = mode == PnordeTuningOutput::mpe;
        const auto words = [&](const juce::String& text, int x, int y, int w, juce::Colour c, float size = 11.0f, bool bold = false, juce::Justification how = juce::Justification::centredLeft)
        { g.setColour(c); g.setFont(font(size, bold)); PnordeText::fitted(g, text, x, y, w, 24, how, 1); };
        const auto soft = palette.ink.withAlpha(0.8f);
        // what you see
        juce::String about = silent ? "Waiting for your DAW: its audio engine is switched off, so nothing can sound yet."
                           : !drawn.active() ? "EXPRESS is off, the chords stand still. Pick a movement to wake them up."
                           : juce::String(PnordeTuningOutput::motionAbout(drawn.motion));
        if (!silent && drawn.active() && !each && drawn.motion != PnordeTuningOutput::still) about << "  (OUT: STANDARD - all notes move as one.)";
        g.setColour(palette.ink); g.setFont(font(12.0f));
        PnordeText::fitted(g, about, 28, 259, 824, 20, juce::Justification::centredLeft, 1);
        const auto step = [&](const char* number, const char* text, int y, juce::Colour c)
        {
            g.setColour(c); g.setFont(font(13.0f, true)); PnordeText::draw(g, number, 28, y, 16, 20, juce::Justification::centredLeft);
            g.setColour(palette.ink); PnordeText::draw(g, text, 44, y, 400, 20, juce::Justification::centredLeft);
        };
        const auto strong = [&](juce::Colour c) { return PnordeStyle::readableOn(palette.paper, c, 3.0f); };
        step("1", "PICK A MOVEMENT", 282, strong(palette.amber));
        step("2", "MAKE IT YOURS", 438, strong(palette.coral));
        step("3", "WHAT MOVES IN YOUR SYNTH?", 547, strong(palette.teal));
        // the left side of step 2
        words("DEPTH", 28, 461, 70, palette.ink, 11.0f, true);
        words("a little", 98, 461, 76, soft, 11.0f, false, juce::Justification::centredRight); words("a lot", 354, 461, 80, soft);
        words("SPREAD", 28, 489, 70, palette.ink.withAlpha(each ? 1.0f : 0.5f), 11.0f, true);
        words("all together", 98, 489, 76, soft.withMultipliedAlpha(each ? 1.0f : 0.5f), 11.0f, false, juce::Justification::centredRight);
        words("one by one", 354, 489, 80, soft.withMultipliedAlpha(each ? 1.0f : 0.5f));
        words("SPEED", 28, 518, 70, palette.ink, 11.0f, true);
        // the right side
        words("STARTS", 456, 461, 74, palette.ink, 11.0f, true);
        const auto only = [&](const char* name, const char* low, const char* high, int y)
        {
            words(name, 456, y, 70, palette.ink.withAlpha(mpe ? 1.0f : 0.5f), 11.0f, true);
            words(low, 520, y, 70, soft.withMultipliedAlpha(mpe ? 1.0f : 0.5f), 11.0f, false, juce::Justification::centredRight);
            words(mpe ? high : "needs MPE", 770, y, 84, mpe ? soft : strong(palette.lavender), 11.0f, !mpe);
        };
        only("DETUNE", "in tune", "wide", 489); only("TIMBRE", "even", "bright top", 518);
        // step 3
        words("+", 134, 570, 14, palette.ink, 13.0f, true, juce::Justification::centred);
        const int cc = drawn.cc;
        juce::String hint = "Hear no difference? Not every sound listens to aftertouch. Then switch on MOD WHEEL or VOLUME as well: far more sounds follow those.";
        if (!each && cc == 0 && processor.getExpress().active() && drawn.spread > 0 && drawn.motion == PnordeTuningOutput::still)
            hint = "In OUT: STANDARD all notes share one pressure, so BRIGHT TOP needs POLY AT or MPE to be heard.";
        for (int i = 0; i < PnordeTuningOutput::alsoCount; ++i) if (cc == PnordeTuningOutput::also(i).cc) hint = PnordeTuningOutput::also(i).about;
        if (cc > 0 && processor.laneMoves(cc)) hint = "A lane of your own already moves CC " + juce::String(cc) + ", so EXPRESS leaves it alone.";
        else if (cc == 74 && mpe) hint = "In MPE every note has its own brightness: use TIMBRE above.";
        g.setColour(soft); g.setFont(font(11.0f));
        PnordeText::fitted(g, hint, 28, 600, 700, 32, juce::Justification::centredLeft, 2);
    }

    // ---- what moves while you look ---------------------------------------------------------------------
    // Thirty times a second: has the DAW moved a parameter? Where is the music?
    void timerCallback() override
    {
        const auto e = processor.getExpress();
        if (e.depth != drawn.depth || e.spread != drawn.spread || e.motion != drawn.motion || e.rate != drawn.rate || e.detune != drawn.detune || e.timbre != drawn.timbre
            || e.restart != drawn.restart || e.cc != drawn.cc || processor.getOutputMode() != drawnMode) refresh();
        if (hearing && !processor.preview().playing()) { hearing = false; refresh(); }          // PANIC stopped it
        double beat = -1.0;
        const double whole = chordBeats() * 2.0;
        if (hearing) beat = processor.preview().beat();
        else if (processor.isHostPlaying()) beat = std::fmod(juce::jmax(0.0, processor.getHostPpq()), whole);
        const bool wait = hearing && beat < 0.0 && juce::Time::getMillisecondCounter() - startedAt > 1200;
        if (wait != silent) { silent = wait; repaint(0, 258, 880, 24); }
        if (beat >= whole) beat = std::fmod(beat, whole);
        if (std::abs(beat - playingBeat) < 1.0e-6) return;
        const auto line = [this] { if (playingBeat >= 0.0) repaint(juce::roundToInt(lineX()) - 8, 78, 17, 180); };
        line(); playingBeat = beat; line();
        showLevels();
    }
    // The bars inside the buttons of step 3.
    void showLevels()
    {
        double pressure = 0.0, controller = 0.0;
        if (playingBeat >= 0.0)
        {
            const int i = juce::jlimit(0, 1, static_cast<int>(playingBeat / chordBeats()));
            const auto& c = chords[static_cast<size_t>(i)];
            const double on = i * chordBeats();
            double sum = 0.0;
            for (int v = 0; v < c.count; ++v)
            {
                pressure += voiceAt(i, v, playingBeat - on).pressure / 127.0 / juce::jmax(1, c.count);
                sum += PnordeTuningOutput::shape(drawn, v, c.count, playingBeat, on, 0x5eedu + static_cast<std::uint32_t>(c.notes[static_cast<size_t>(v)]) * 31u) / juce::jmax(1, c.count);
            }
            controller = PnordeTuningOutput::controllerValue(drawn, sum) / 127.0;
        }
        touch->setState(drawn.active(), static_cast<float>(pressure));
        for (int i = 0; i < PnordeTuningOutput::alsoCount; ++i)
        {
            const int cc = PnordeTuningOutput::also(i).cc;
            chips[static_cast<size_t>(i)]->setState(drawn.cc == cc && chips[static_cast<size_t>(i)]->isEnabled(), drawn.depth > 0 ? static_cast<float>(controller) : 0.0f);
        }
    }

    const ThemeDefinition palette;
    PolyrhythmMIDIProcessor& processor;
    std::array<Shown, 2> chords;
    PnordeGeneratorToggle onOff { "ON" };
    juce::TextButton hearIt, close, closeX, output;
    std::vector<std::unique_ptr<PnordeMoveCard>> cards;
    juce::Slider depth, spread, detune, timbre;
    std::array<juce::TextButton, PnordeTuningOutput::rateCount> speeds;
    std::array<juce::TextButton, 2> starts;
    std::unique_ptr<PnordeMeterChip> touch;
    std::vector<std::unique_ptr<PnordeMeterChip>> chips;
    PnordeTuningOutput::Express drawn, kept;             // what the window shows, and what ON brings back
    int drawnMode = 0, laneLevel = 0;                    // laneLevel: the mean of your AFTERTOUCH lane, 0..127
    bool hasKept = false, hearing = false, silent = false;
    double playingBeat = -1.0, tapeBeats = 4.0;          // where the music is in the two chords; -1 = it stands still
    juce::uint32 startedAt = 0;
    std::array<std::vector<juce::Path>, 2> ribbons, cores;
};

// ============================================================================
// WINDOW: OUTPUT
// ============================================================================
// ---- one way out, as a card ---------------------------------------------------------------------------
class PnordeOutputCard final : public juce::Button
{
public:
    PnordeOutputCard(const ThemeDefinition& t, int which) : juce::Button({}), palette(t), mode(which) { setButtonText(PnordeTuningOutput::modeName(which)); }
    void setChosen(bool on) { if (chosen != on) { chosen = on; repaint(); } }
    void paintButton(juce::Graphics& g, bool over, bool) override
    {
        static const char* const gives[] {
            "Works with every synth. The notes of a chord move together.",
            "Every note of a chord moves by itself.",
            "Every note moves, bends and changes its colour by itself. Chords can use the notes between the piano keys.",
            "Every key is one step of your scale, also between the piano keys. No pitch bend needed." };
        static const char* const needs[] {
            "NEEDS: nothing", "NEEDS: a synth with\npolyphonic aftertouch", "NEEDS: an MPE synth,\nwith MPE switched on", "NEEDS: a synth that loads\ntuning files (.scl, .kbm)" };
        const auto body = pnordeCardFrame(g, getLocalBounds().toFloat(), palette, chosen, over);
        const auto ink = PnordeStyle::readableOn(body, palette.ink);
        const int w = getWidth() - 20;
        paintPicture(g, { 12.0f, 11.0f, static_cast<float>(getWidth()) - 24.0f, 66.0f }, ink);
        g.setColour(ink); g.setFont(font(15.0f, true));
        PnordeText::draw(g, getButtonText(), 10, 84, w, 20, juce::Justification::centred);
        g.setFont(font(12.0f)); PnordeText::fitted(g, gives[mode], 10, 107, w, 76, juce::Justification::centredTop, 5, 1.0f);
        g.setColour(PnordeStyle::readableOn(body, palette.lavender, 4.5f)); g.setFont(font(10.5f, true));
        PnordeText::fitted(g, needs[mode], 8, getHeight() - 40, w + 4, 32, juce::Justification::centred, 2);
    }
private:
    // Three notes as ribbons: all the same (STANDARD), each its own (POLY AT), each its own and bent (MPE), or a keyboard with more keys (KEYMAP).
    void paintPicture(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour ink)
    {
        if (mode == PnordeTuningOutput::keymap)
        {
            const float w = r.getWidth() / 14.0f;
            for (int i = 0; i < 14; ++i)
            {
                g.setColour(i % 2 == 0 ? juce::Colours::white.withAlpha(0.92f) : palette.coral);
                g.fillRect(juce::Rectangle<float>(r.getX() + w * static_cast<float>(i), r.getY() + 4.0f, w - 1.5f, r.getHeight() - (i % 2 == 0 ? 8.0f : 24.0f)));
            }
            g.setColour(ink.withAlpha(0.5f)); g.drawRect(r.reduced(0.0f, 3.0f), 1.0f);
            return;
        }
        PnordeTuningOutput::Express e; e.motion = PnordeTuningOutput::ripple; e.rate = 3; e.spread = mode == PnordeTuningOutput::standard ? 0 : 100;
        for (int v = 0; v < 3; ++v)
        {
            const auto row = r.withHeight(r.getHeight() / 3.0f).translated(0.0f, r.getHeight() / 3.0f * static_cast<float>(2 - v)).reduced(0.0f, 2.0f);
            g.setColour(pnordeVoiceColour(palette, v));
            g.fillPath(pnordeRibbon(row, [&](double t) { return 0.14 + 0.8 * PnordeTuningOutput::shape(e, v, 3, t * 4.0, 0.0, 5u); },
                                    [&](double t) { return mode == PnordeTuningOutput::mpe ? 4.0f * static_cast<float>(std::sin(t * 9.0 + v * 2.1)) : 0.0f; }));
        }
    }
    const ThemeDefinition palette;
    const int mode;
    bool chosen = false;
};

// The OUTPUT window: four pictures, one for each way notes can leave PNORDE.
class PnordeOutputPanel final : public juce::Component
{
public:
    std::function<void()> onClose, onChanged;
    // OUTPUT: how the notes leave PNORDE.
    PnordeOutputPanel(const ThemeDefinition& theme, PolyrhythmMIDIProcessor& p) : palette(theme), processor(p)
    {
        setOpaque(false);
        for (int m = 0; m < PnordeTuningOutput::modeCount; ++m)
        {
            auto& card = cards.emplace_back(std::make_unique<PnordeOutputCard>(palette, m));
            card->setTooltip(PnordeTuningOutput::modeAbout(m));
            card->onClick = [this, m] { processor.setOutputMode(m); refresh(); if (onChanged) onChanged(); };
            addAndMakeVisible(*card);
        }
        members.setRange(1, 15, 1); members.setSliderStyle(juce::Slider::LinearHorizontal); members.setTextBoxStyle(juce::Slider::TextBoxRight, false, 38, 20);
        members.setTooltip("How many MIDI channels the notes may spread over (from channel 2 on). 15 is what most synths expect. Channel 2 is for the melody.");
        members.setColour(juce::Slider::trackColourId, palette.amber); members.setColour(juce::Slider::thumbColourId, palette.amber.brighter(0.3f));
        members.setColour(juce::Slider::backgroundColourId, palette.middle); members.setColour(juce::Slider::textBoxBackgroundColourId, palette.paper);
        members.setColour(juce::Slider::textBoxTextColourId, palette.ink); members.setColour(juce::Slider::textBoxOutlineColourId, palette.amber.withAlpha(0.5f));
        members.onValueChange = [this] { processor.setMpeMembers(juce::roundToInt(members.getValue())); if (onChanged) onChanged(); };
        addAndMakeVisible(members);
        button(exportFiles, "EXPORT .SCL + .KBM", "Writes the tuning of the SCALE and KEY you have now to Documents/PNORDE/Tunings. Load both files in your synth.");
        exportFiles.onClick = [this]
        {
            const auto file = processor.exportTuningFiles();
            exported = file.existsAsFile() ? "Saved: " + file.getFileName() + " and the .kbm next to it." : juce::String("The files could not be written.");
            if (file.existsAsFile()) file.getParentDirectory().revealToUser();
            repaint();
        };
        button(close, "CLOSE", "Close. Your choice is already in use."); close.onClick = [this] { if (onClose) onClose(); };
        button(closeX, "X", "Close"); closeX.onClick = [this] { if (onClose) onClose(); };
        closeX.setColour(juce::TextButton::buttonColourId, palette.coral.brighter(0.2f));
        closeX.setColour(juce::TextButton::textColourOffId, palette.coral.contrasting(1.0f));
        setSize(780, 420);
        refresh();
    }
    void resized() override
    {
        for (size_t i = 0; i < cards.size(); ++i) cards[i]->setBounds(28 + static_cast<int>(i) * 183, 80, 175, 224);
        members.setBounds(132, 318, 230, 26); exportFiles.setBounds(28, 318, 190, 26);
        closeX.setBounds(732, 19, 32, 30); close.setBounds(644, 382, 108, 27);
    }
    void paint(juce::Graphics& g) override
    {
        const auto frame = getLocalBounds().toFloat().reduced(2.0f);
        g.setColour(palette.paper.withAlpha(0.97f)); g.fillRoundedRectangle(frame, 14.0f);
        g.setColour(palette.teal); g.drawRoundedRectangle(frame, 14.0f, 2.0f);
        g.setColour(palette.teal); g.fillRoundedRectangle(19, 19, 5, 33, 2);
        g.setColour(palette.ink); g.setFont(font(21, true));
        PnordeText::draw(g, "OUTPUT", 35, 18, 300, 32, juce::Justification::centredLeft);
        g.setFont(font(12)); g.setColour(palette.ink.withAlpha(0.9f));
        PnordeText::fitted(g, "How the notes of PNORDE reach your synth. Not sure? Stay with STANDARD, it works everywhere.", 35, 49, 680, 20, juce::Justification::centredLeft, 1);
        // what the chosen one needs from you
        const int mode = processor.getOutputMode();
        static constexpr int ranges[] { 2, 12, 24, 48 };
        juce::String text; int x = 28, w = 724;
        if (mode == PnordeTuningOutput::mpe)
        {
            g.setColour(palette.ink); g.setFont(font(11, true)); PnordeText::draw(g, "CHANNELS", 28, 318, 100, 26, juce::Justification::centredLeft);
            text = "In your synth: switch MPE on and set its note bend range to\n" + juce::String(ranges[juce::jlimit(0, 3, processor.getBendRangeIndex())]) + " semitones, the same as the BEND dial of PNORDE.";
            x = 384; w = 368;
        }
        else if (mode == PnordeTuningOutput::keymap)
        {
            static const char* const keyNames[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const int steps = processor.getKeymapDivisions();
            text = exported.isNotEmpty() ? exported + "  " : juce::String();
            text << juce::String(steps) << " steps per octave. Key 60 plays " << keyNames[juce::jlimit(0, 11, processor.getKey())] << ", every key is one step.";
            if (steps == 12) text << "\nThis scale only uses piano keys, so KEYMAP is the same as STANDARD.";
            x = 232; w = 520;
        }
        else text = mode == PnordeTuningOutput::standard
            ? "One channel has one pitch bend, and it bends every note. So a melody can use the notes between the piano keys, but a chord cannot.\nFor chords in maqam and makam scales choose MPE or KEYMAP."
            : "Every note gets a pressure of its own, from EXPRESS or from the player of the STRUM lane.\nNotes between the piano keys work for the melody only.";
        g.setColour(palette.ink.withAlpha(0.88f)); g.setFont(font(11.5f));
        PnordeText::fitted(g, text, x, 312, w, 40, juce::Justification::centredLeft, 2);
        g.setColour(palette.ink.withAlpha(0.7f)); g.setFont(font(11));
        PnordeText::fitted(g, "What moves inside your chords is set in EXPRESS.", 28, 384, 600, 22, juce::Justification::centredLeft, 1);
    }
    void refresh()
    {
        const int mode = processor.getOutputMode();
        for (size_t i = 0; i < cards.size(); ++i) cards[i]->setChosen(static_cast<int>(i) == mode);
        members.setVisible(mode == PnordeTuningOutput::mpe); exportFiles.setVisible(mode == PnordeTuningOutput::keymap);
        members.setValue(processor.getMpeMembers(), juce::dontSendNotification);
        repaint();
    }
private:
    void button(juce::TextButton& b, const char* text, const char* tip)
    {
        b.setButtonText(text); b.setTooltip(tip);
        b.setColour(juce::TextButton::buttonColourId, palette.middle); b.setColour(juce::TextButton::textColourOffId, palette.ink);
        addAndMakeVisible(b);
    }
    const ThemeDefinition palette;
    PolyrhythmMIDIProcessor& processor;
    std::vector<std::unique_ptr<PnordeOutputCard>> cards;
    juce::Slider members;
    juce::TextButton exportFiles, close, closeX;
    juce::String exported;
};
