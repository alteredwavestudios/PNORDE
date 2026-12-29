// ============================================================================
// PnordeKeysPanel.inl - v0.25.0 the KEYS window: what does your MIDI keyboard do?
// ============================================================================
// Included once by PluginEditor.cpp. It opens with a click on KEYS in the bottom row.
//
// WHAT IT DOES
//   Three cards, one of them is chosen:
//     PLAY ALONG          you hear your keys, and PNORDE plays its own notes            (the button says KEYS: OFF)
//     PLAY THE NOTES      your keys decide the notes, PNORDE adds the movement          (KEYS: THRU, v0.9.1)
//     MOVE THE SEQUENCE   the key you press says in which key PNORDE plays              (KEYS: MOVE, v0.25.0)
//   Beside the cards stands what the chosen one means, with its own switches. MOVE has three questions with two answers
//   each, and a small keyboard. A dot marks the key that plays everything as you wrote it, and the key that counts now is lit.
//   Everything works at once, and one change is one UNDO step.
//
// WHO USES IT
//   PluginEditor.cpp: the KEYS button. PnordeKeysMove.h explains what MOVE does, processBlock() in PluginProcessor.cpp plays it.
//
// HOW IT WORKS
//   The window keeps nothing itself: it shows what the processor says and changes it there. A timer looks 15 times a second
//   whether something is different: your key, UNDO, another program.
//
// HOW TO CHANGE IT
//   A new question for MOVE: one more row in answers(), one more line in PnordeKeysMove::Settings, and room for it in resized().
//
// BE CAREFUL
//   The choices of MOVE stay saved while something else is chosen. So switch only `on`, never write new Settings.
// ============================================================================

// One of the three cards, with a small picture: grey = the notes of PNORDE, bright = what comes from your keys.
class PnordeKeysCard final : public juce::Button
{
public:
    enum Which { along, notes, moves, count };
    static const char* title(int which) noexcept { static constexpr const char* names[] { "PLAY ALONG", "PLAY THE NOTES", "MOVE THE SEQUENCE" }; return names[which]; }
    static const char* onButton(int which) noexcept { static constexpr const char* names[] { "KEYS: OFF", "KEYS: THRU", "KEYS: MOVE" }; return names[which]; }
    PnordeKeysCard(const ThemeDefinition& t, int w) : juce::Button({}), palette(t), which(w) { setButtonText(title(w)); setTitle(title(w)); }
    void setChosen(bool on) { if (chosen != on) { chosen = on; repaint(); } }
    bool isChosen() const noexcept { return chosen; }
    void paintButton(juce::Graphics& g, bool over, bool) override
    {
        const auto body = pnordeCardFrame(g, getLocalBounds().toFloat(), palette, chosen, over);
        const auto ink = PnordeStyle::readableOn(body, palette.ink);
        paintPicture(g, { 11.0f, 12.0f, 52.0f, static_cast<float>(getHeight()) - 24.0f }, which, ink.withAlpha(0.38f), chosen ? palette.amber : ink.withAlpha(0.85f));
        const int x = 74, w = getWidth() - x - 8;
        g.setColour(ink); g.setFont(font(13.0f, true)); PnordeText::fitted(g, title(which), x, getHeight() / 2 - 19, w, 20, juce::Justification::centredLeft, 1, 0.8f);
        g.setColour(ink.withAlpha(0.72f)); g.setFont(font(10.5f, true)); PnordeText::draw(g, onButton(which), x, getHeight() / 2 + 2, w, 16, juce::Justification::centredLeft, false);
    }
    // A few notes from left to right, high ones at the top.
    static void paintPicture(juce::Graphics& g, juce::Rectangle<float> r, int which, juce::Colour own, juce::Colour yours)
    {
        static constexpr int line[] { 1, 3, 2, 4, 1, 3, 0, 2 };
        constexpr int rows = 8, steps = 8;
        const float w = r.getWidth() / steps, h = r.getHeight() / rows, thick = juce::jmax(2.0f, h * 0.62f);
        const auto note = [&](float step, float length, int height, juce::Colour c)
        { g.setColour(c); g.fillRect(r.getX() + w * step, r.getBottom() - h * static_cast<float>(height + 1) + (h - thick) * 0.5f, w * length - 1.5f, thick); };
        if (which == along)                            // both together
        {
            for (int i = 0; i < steps; ++i) note(static_cast<float>(i), 1.0f, line[i], own);
            note(0.0f, 3.4f, 6, yours); note(4.0f, 4.0f, 7, yours);
        }
        else if (which == notes)                       // your chord, and a movement of PNORDE over it
        {
            for (int v : { 0, 2, 4 }) note(0.0f, 8.0f, v, yours);
            juce::Path wave;
            for (float x = 0.0f; x <= 1.0f; x += 0.02f)
            {
                const juce::Point<float> p(r.getX() + r.getWidth() * x, r.getY() + h * (1.2f - 0.95f * std::sin(x * 12.5f)));
                if (x <= 0.0f) wave.startNewSubPath(p); else wave.lineTo(p);
            }
            g.setColour(own); g.strokePath(wave, juce::PathStrokeType(juce::jmax(1.4f, thick * 0.45f)));
        }
        else                                           // the same line, higher
        {
            for (int i = 0; i < steps; ++i) { note(static_cast<float>(i), 1.0f, line[i], own); note(static_cast<float>(i), 1.0f, line[i] + 3, yours); }
        }
    }

private:
    const ThemeDefinition palette;
    const int which;
    bool chosen = false;
};

class PnordeKeysPanel final : public juce::Component, private juce::Timer
{
public:
    using Card = PnordeKeysCard;
    static constexpr int wide = 640, tall = 374;
    std::function<void()> onClose;
    // The four questions of MOVE. bit: where the answer stands in PnordeKeysMove::Settings::packed().
    struct Question { const char* asks; const char* answers[2]; const char* says[2]; int bit; };
    static const std::array<Question, 4>& questions() noexcept
    {
        static const std::array<Question, 4> all {{
            { "A NEW KEY", { "GOES ON", "STARTS AGAIN" }, { "Every lane carries on from where it is.", "Every key starts the lanes from the top, right on the beat." }, 1 },
            { "YOU LET GO", { "KEEPS PLAYING", "STOPS" }, { "Let go, and it keeps playing in that key.", "Let go, and it is silent." }, 2 },
            { "THE NOTES", { "SAME SHAPE", "STAY IN MY SCALE" }, { "It sounds the same, only higher or lower.", "The notes stay in your scale." }, 3 },
            { "THE CHORDS", { "MOVE TOO", "STAY" }, { "The chords move along.", "Only the melody moves: the chords and their bass line stay as you wrote them." }, 4 } }};      // v0.25.1
        return all;
    }
    explicit PnordeKeysPanel(PolyrhythmMIDIEditor& owner) : e(owner), accent(PnordeLaneVisual::accent(themes[owner.themeIndex], true))
    {
        const auto& t = themes[e.themeIndex];
        static constexpr const char* tips[] {
            "You hear your keys, and PNORDE plays its own notes.",
            "Your keys decide the notes. PNORDE adds the movement of its lanes, EXPRESS and the rolls of the RATCHET lane.",
            "The key you press decides which key PNORDE plays in. The lanes stay as they are." };
        for (int i = 0; i < Card::count; ++i)
        {
            auto& c = cards.emplace_back(std::make_unique<Card>(t, i)); c->setTooltip(tips[i]);
            c->onClick = [this, i] { choose(i); }; addAndMakeVisible(*c);
        }
        for (size_t q = 0; q < questions().size(); ++q) for (int a = 0; a < 2; ++a)
        {
            auto& b = answers[q][static_cast<size_t>(a)]; const auto& question = questions()[q];
            b.setButtonText(question.answers[a]); b.setTitle(juce::String(question.asks) + ": " + question.answers[a]); b.setTooltip(question.says[a]);
            b.setConnectedEdges(a == 0 ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft);
            b.setColour(juce::TextButton::buttonColourId, t.paper.contrasting(0.09f)); b.setColour(juce::TextButton::buttonOnColourId, accent);
            b.setColour(juce::TextButton::textColourOffId, t.ink); b.setColour(juce::TextButton::textColourOnId, t.ink);
            b.onClick = [this, q, a] { answer(static_cast<int>(q), a); }; addChildComponent(b);
        }
        strum.setButtonText("STRUM THE CHORDS I HOLD"); strum.setTooltip("The chords you hold are played with the patterns of the STRUM lane. Off: they sound plain, just as you play them.");
        strum.onClick = [this] { edit([this] { auto& p = e.processor; p.setKeysFollowStrum(!p.getKeysFollowStrum()); if (p.getKeysFollowStrum()) { p.setChordLaneShown(true); p.setStrumShown(true); } }); };      // the STRUM lane is where its pattern is chosen
        hear.setButtonText("HEAR MY KEYS WHILE I RECORD A CHORD"); hear.setTooltip("In the CHORD window you can play a chord on your keyboard. On: you hear it while you do.");
        hear.onClick = [this] { edit([this] { e.processor.setChordInputMonitor(!e.processor.getChordInputMonitor()); }); };
        for (auto* b : { &strum, &hear }) { b->setClickingTogglesState(false); b->setColour(juce::ToggleButton::textColourId, t.ink); b->setColour(juce::ToggleButton::tickColourId, accent); }
        addChildComponent(strum); addAndMakeVisible(hear);
        close.setButtonText("X"); close.setTitle("Close"); close.onClick = [this] { if (onClose) onClose(); };
        close.setColour(juce::TextButton::buttonColourId, t.paper.contrasting(0.09f)); close.setColour(juce::TextButton::textColourOffId, t.ink); addAndMakeVisible(close);
        setSize(wide, tall); refresh(); startTimerHz(15);
    }
    // What is chosen now?
    static int chosen(const PolyrhythmMIDIProcessor& p) noexcept { return p.getKeysThru() ? Card::notes : p.getKeysMove().on ? Card::moves : Card::along; }
    // STAY IN MY SCALE needs a scale of piano keys, and notes that leave PNORDE as piano keys.
    static bool scaleWorks(const PolyrhythmMIDIProcessor& p) { return !p.isMicrotonalScaleSelected() && p.getOutputMode() != PnordeTuningOutput::keymap; }

    void choose(int which)
    {
        if (which == chosen(e.processor)) return;
        edit([&] { auto s = e.processor.getKeysMove(); s.on = which == Card::moves; e.processor.setKeysMove(s); e.processor.setKeysThru(which == Card::notes); });
    }
    void answer(int question, int which)
    {
        const int bit = 1 << questions()[static_cast<size_t>(question)].bit, now = e.processor.getKeysMove().packed(), next = which != 0 ? now | bit : now & ~bit;
        if (next != now) edit([&] { e.processor.setKeysMove(PnordeKeysMove::Settings::from(next)); });
    }
    void refresh()
    {
        const auto& p = e.processor; seen = look(); const int now = chosen(p), bits = p.getKeysMove().packed();
        for (int i = 0; i < Card::count; ++i) cards[static_cast<size_t>(i)]->setChosen(i == now);
        for (size_t q = 0; q < questions().size(); ++q) for (int a = 0; a < 2; ++a)
        {
            auto& b = answers[q][static_cast<size_t>(a)]; const bool works = q != 2 || scaleWorks(p);
            b.setVisible(now == Card::moves); b.setEnabled(works || a == 0);
            b.setToggleState(works ? (bits >> questions()[q].bit & 1) == a : a == 0, juce::dontSendNotification);
        }
        strum.setVisible(now == Card::notes); strum.setToggleState(p.getKeysFollowStrum(), juce::dontSendNotification); hear.setToggleState(p.getChordInputMonitor(), juce::dontSendNotification);
        repaint();
    }
    // "F#: 6 keys higher than you wrote it". Where the sequence is now, or what to do.
    juce::String says() const
    {
        const auto& p = e.processor; const int key = p.getMovingKey(), home = p.getKey();
        if (p.isWaitingForKey() || key < 0)
            return juce::String(p.isWaitingForKey() ? "Silent until you press a key. " : "Press a key. ") + "The " + name(home) + " in the middle plays it as you wrote it.";
        const bool stay = p.getKeysMove().notes == PnordeKeysMove::inMyScale && scaleWorks(p);
        const auto map = PnordeKeysMove::Map::of(key, home, stay ? p.getBassTonality().scale : 0xfff, stay, 12);
        const int far_ = stay ? map.steps : map.by, distance = std::abs(far_), octave = key - home - PnordeKeysMove::middle;
        const juce::String way = far_ < 0 ? " lower" : " higher";
        if (far_ == 0) return name(key) + ": as you wrote it.";
        if (octave % 12 == 0) return name(key) + ": " + (std::abs(octave) == 12 ? juce::String("one octave") : juce::String(std::abs(octave) / 12) + " octaves") + way + " than you wrote it.";
        return name(key) + ": " + juce::String(distance) + (stay ? distance == 1 ? " step of your scale" : " steps of your scale" : distance == 1 ? " key" : " keys") + way + " than you wrote it.";
    }
    static juce::String name(int note) { static constexpr const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return names[((note % 12) + 12) % 12]; }

    void resized() override
    {
        close.setBounds(getWidth() - 44, 14, 30, 26);
        for (int i = 0; i < Card::count; ++i) cards[static_cast<size_t>(i)]->setBounds(18, 70 + i * 86, 214, 76);
        for (size_t q = 0; q < questions().size(); ++q) for (int a = 0; a < 2; ++a)
            answers[q][static_cast<size_t>(a)].setBounds(right + 96 + a * 138, 155 + static_cast<int>(q) * 33, 138, 27);
        strum.setBounds(right - 4, 246, room, 26); hear.setBounds(14, tall - 38, 330, 26);
    }
    void paint(juce::Graphics& g) override
    {
        const auto& t = themes[e.themeIndex]; const auto ink = PnordeStyle::readableOn(t.paper, t.ink);
        g.fillAll(t.paper); g.setColour(accent); g.drawRect(getLocalBounds(), 2); g.fillRect(16, 16, 5, 40);
        g.setColour(ink); g.setFont(font(17.0f, true)); PnordeText::draw(g, "KEYS", 32, 13, 300, 24, juce::Justification::centredLeft, true);
        g.setFont(font(12.5f)); PnordeText::draw(g, "What your MIDI keyboard does while PNORDE plays.", 32, 37, getWidth() - 90, 20, juce::Justification::centredLeft, true);
        const int now = chosen(e.processor);
        if (now == Card::moves)
        {
            paintKeyboard(g, { static_cast<float>(right), 70.0f, static_cast<float>(room), 52.0f });
            g.setColour(ink); g.setFont(font(12.0f, true)); PnordeText::fitted(g, says(), right, 126, room, 20, juce::Justification::centredLeft, 1, 0.8f);
            for (size_t q = 0; q < questions().size(); ++q) PnordeText::draw(g, questions()[q].asks, right, 155 + static_cast<int>(q) * 33, 92, 27, juce::Justification::centredLeft, false);
            juce::StringArray what; for (size_t q = 0; q < questions().size(); ++q) what.add(questions()[q].says[answers[q][1].getToggleState() ? 1 : 0]);
            g.setColour(ink.withAlpha(0.82f)); g.setFont(font(11.5f)); PnordeText::fitted(g, what.joinIntoString(" "), right, 286, room, 46, juce::Justification::topLeft, 3, 0.85f);
            return;
        }
        const juce::Rectangle<int> screen(right, 70, room, 88);
        g.setColour(t.paper.contrasting(0.09f)); g.fillRect(screen); g.setColour(ink.withAlpha(0.22f)); g.drawRect(screen, 1);
        Card::paintPicture(g, screen.toFloat().reduced(14.0f, 9.0f), now, ink.withAlpha(0.35f), accent);
        g.setColour(ink); g.setFont(font(12.5f));
        PnordeText::fitted(g, now == Card::along
            ? "You hear your keys, and PNORDE plays its own notes. Good for a melody on top of it."
            : "Your keys decide the notes, and PNORDE's own notes are silent. Everything else goes on: filters, slides, pressure, EXPRESS, and the RATCHET lane rolls what you hold.",
            right, 168, room, 66, juce::Justification::topLeft, 4, 0.9f);
    }

    std::vector<std::unique_ptr<Card>> cards;                              // public for the tests
    std::array<std::array<juce::TextButton, 2>, 4> answers;
    juce::ToggleButton strum, hear;
    juce::TextButton close;

private:
    static constexpr int right = 250, room = wide - right - 18;
    template <typename Change> void edit(Change&& change)
    {
        e.beginEdit(); change(); e.finishEdit();
        e.syncCCVisibility(); e.resized(); e.syncKeysButton(); e.repaint();       // the STRUM lane may be there now, with its KEYS chip
        refresh();
    }
    // Three octaves. A dot: this key plays it as you wrote it. Lit: the key that counts now. When you play further up or down, the picture follows.
    void paintKeyboard(juce::Graphics& g, juce::Rectangle<float> r)
    {
        const auto& p = e.processor; const int key = p.getMovingKey(), home = PnordeKeysMove::middle + p.getKey(); constexpr int octaves = 3, white[] { 0, 2, 4, 5, 7, 9, 11 };
        int first = 48; while (key >= 0 && key < first) first -= 12; while (key > first + 12 * octaves) first += 12;
        const float w = r.getWidth() / static_cast<float>(7 * octaves + 1); const auto lit = accent.interpolatedWith(juce::Colours::white, 0.15f);
        const auto one = [&](int note, juce::Rectangle<float> k, bool black)
        {
            const bool here = note == key && !p.isWaitingForKey();
            g.setColour(here ? lit : black ? juce::Colour(0xff14141c) : juce::Colour(0xffe9e9ee)); g.fillRect(k);
            g.setColour(juce::Colour(0xff14141c)); g.drawRect(k, 1.0f);
            if (here) { g.setColour(juce::Colours::white); g.drawRect(k.reduced(1.0f), 1.4f); }
            if (note != home) return;
            const auto dot = juce::Rectangle<float>(7.0f, 7.0f).withCentre({ k.getCentreX(), k.getBottom() - 8.0f });
            g.setColour(here ? juce::Colour(0xff14141c) : themes[e.themeIndex].coral); g.fillEllipse(dot);
        };
        const auto place = [&](int i) { return r.withX(r.getX() + w * static_cast<float>(i)).withWidth(w); };
        for (int i = 0; i <= 7 * octaves; ++i) if (const int n = first + 12 * (i / 7) + white[i % 7]; n <= 127) one(n, place(i), false);
        for (int i = 0; i < 7 * octaves; ++i)
            if (const int n = first + 12 * (i / 7) + white[i % 7] + 1; i % 7 != 2 && i % 7 != 6 && n <= 127) one(n, place(i).withX(place(i).getRight() - w * 0.31f).withWidth(w * 0.62f).withHeight(r.getHeight() * 0.62f), true);
    }
    using Look = std::array<int, 9>;
    Look look() const
    {
        const auto& p = e.processor;
        return { chosen(p), p.getKeysMove().packed(), p.getMovingKey(), p.isWaitingForKey(), p.getKeysFollowStrum(), p.getChordInputMonitor(), p.getKey(), p.getScale(), p.getOutputMode() };
    }
    void timerCallback() override { if (look() != seen) refresh(); }
    PolyrhythmMIDIEditor& e;
    const juce::Colour accent;
    Look seen {};
};

// ---- the button in the bottom row --------------------------------------------------------------------
// Its words: OFF, THRU, MOVE, and with MOVE the key that plays now.
juce::String PolyrhythmMIDIEditor::keysWords() const
{
    const int now = PnordeKeysPanel::chosen(processor), key = processor.getMovingKey();
    if (now != PnordeKeysCard::moves) return PnordeKeysCard::onButton(now);
    if (processor.isHostPlaying() && processor.isWaitingForKey()) return "PRESS A KEY";
    return key < 0 ? juce::String(PnordeKeysCard::onButton(now)) : "KEYS: " + PnordeKeysPanel::name(key);
}
void PolyrhythmMIDIEditor::syncKeysButton()
{
    const auto& t = themes[themeIndex];
    const auto words = keysWords();
    const bool on = processor.getKeysThru() || processor.getKeysMove().on;
    const auto shade = words == "PRESS A KEY" ? t.coral : PnordeLaneVisual::accent(t, true);
    colourFooterButton(keysButton, yourKeys, on, shade);
    keysButton.setButtonText(words);
    keysButton.repaint();
}
// The window stands right above its button.
void PolyrhythmMIDIEditor::showKeysPanel()
{
    auto content = std::make_unique<PnordeKeysPanel>(*this);
    auto* raw = content.get();
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    raw->onClose = [safe] { juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->dismissContainedPanel(); }); };
    const auto button = (keysButton.isVisible() ? keysButton : settingsButton).getBounds();      // narrow window: opened from the menu of the cog
    openContainedPanel(std::move(content), button.withY(button.getY() - PnordeKeysPanel::tall - 16 - button.getHeight()));
}
