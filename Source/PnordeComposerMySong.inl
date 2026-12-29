// ============================================================================
// PnordeComposerMySong.inl - v0.15.0 COMPOSITION, page 5 LEARN: the topic YOUR SONG
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   left     every change of your song, from one chord to the next (the last one leads round to the first)
//   right    the two chords of the chosen change, with exactly the notes PNORDE plays, and why it works:
//            what the two chords do in your key, how the root moves, which notes stay, which notes step
//            to their solution, how the hand moves, and how often rock songs do the same.
//   The other topics of the page are examples in your key. They say so in their second line.
//
// HOW IT WORKS
//   `lesson` = -1 means this topic (with `strumTopic` it is YOUR STRUM, PnordeComposerMyStrum.inl). The chosen change is the selected chord of the strip, so the list, the
//   strip and PLAY always point at the same place. changeLines() works the sentences out from the notes:
//     stays, steps   PnordeVoiceLeading::pairs(): which voice becomes which
//     3rd, 7th ...   PnordeTheory::degreeName(): its place in the first chord and in the second one
//     in songs       PnordeSongBook::share()
//
// HOW TO CHANGE IT
//   another sentence: one more put() in changeLines(). There is room for six.
// ============================================================================
juce::TextButton songTab;
static constexpr int mostChanges = 12;

void makeMySong()
{
    button(learnPage, songTab, "YOUR SONG", "Your own chords, one change after the other: exactly the notes you hear, and why they work.", [this] { stopLesson(); lesson = -1; strumTopic = lineTopic = drillTopic = false; refreshLearnPage(); resized(); keepLearn(); });
}
// Is this topic open?
bool mySong() const { return lesson < 0 && !strumTopic && !lineTopic && !drillTopic; }
// Which chord leads where. -1 = there is only one chord.
int changeTo(int from) const { return prog.size() > 1 && prog.has(from) ? (from + 1) % prog.size() : -1; }
int changeNow() const { return prog.has(selected) ? selected : 0; }
// The first change that is listed (long songs: the list follows the selected chord).
int firstChange() const { return juce::jlimit(0, juce::jmax(0, prog.size() - mostChanges), changeNow() - mostChanges / 2); }
juce::Rectangle<float> changeBounds(int row) const { return { 28.0f, 240.0f + 31.0f * static_cast<float>(row), 200.0f, 28.0f }; }
// The two big cards.
static juce::Rectangle<float> changeCard(int which) { return { which == 0 ? 242.0f : 574.0f, 264.0f, 320.0f, 182.0f }; }
Spot mySongSpot(juce::Point<float> p) const
{
    if (prog.size() > 1) for (int r = 0; r < juce::jmin(mostChanges, prog.size()); ++r) if (changeBounds(r).contains(p)) return { Spot::lessonRow, firstChange() + r, 1, {} };
    const int from = changeNow(), to = changeTo(from);
    if (static_cast<int>(voices.size()) != prog.size()) return {};
    if (prog.has(from) && changeCard(0).contains(p)) return { Spot::shape, from, 0, chordAt(from) };
    if (to >= 0 && changeCard(1).contains(p)) return { Spot::shape, to, 1, chordAt(to) };
    return {};
}
// HEAR IT: the two chords, one after the other.
void playChange()
{
    const int from = changeNow(), to = changeTo(from);
    if (static_cast<int>(voices.size()) != prog.size() || !prog.has(from)) return;
    std::vector<Voicing> two { voices[static_cast<size_t>(from)] };
    if (to >= 0) two.push_back(voices[static_cast<size_t>(to)]);
    playCards(two, 2.0);
}
// Why this change works, in short sentences: a title and what there is to say.
std::vector<std::pair<juce::String, juce::String>> changeLines(int from) const
{
    std::vector<std::pair<juce::String, juce::String>> list;
    const auto put = [&list](const juce::String& title, const juce::String& text) { if (text.isNotEmpty()) list.push_back({ title, text }); };
    const int to = changeTo(from);
    if (to < 0 || static_cast<int>(voices.size()) != prog.size()) return list;
    const auto a = chordAt(from), b = chordAt(to);
    const auto& va = voices[static_cast<size_t>(from)]; const auto& vb = voices[static_cast<size_t>(to)];
    // 1. their jobs
    static const char* walk[3][3] { { "you stay at home", "you set off", "straight to the tension" }, { "you are back home, softly", "still on the way", "it builds up" },
                                    { "the tension lets go: you are home", "a surprise: the ear expected home", "the tension goes on" } };
    const auto ra = PnordeTheory::roleOf(a, keyNow, scaleNow()), rb = PnordeTheory::roleOf(b, keyNow, scaleNow());
    juce::String job = juce::String(PnordeTheory::roleName(ra)) + " to " + PnordeTheory::roleName(rb) + ": " + walk[juce::jlimit(0, 2, static_cast<int>(ra))][juce::jlimit(0, 2, static_cast<int>(rb))] + ".";
    if (const int pull = PnordeTheory::pullsTo(a); pull >= 0) job << (pull == b.root ? "  " + nameOf(a) + " pulls to " + placeText(pull) + ", and there it goes." : "  " + nameOf(a) + " pulls to " + placeText(pull) + ", but goes somewhere else.");
    put("THE MOVE", job);
    // 2. the root
    static const char* root[12] { "The root stays; only the colour changes.", "The root climbs a half step: a push upwards.", "The root climbs a whole step.", "The root climbs a minor third.", "The root climbs a major third.",
                                  "The root falls a fifth (or climbs a fourth): the strongest step there is.", "The root jumps a tritone: as far away as it can go.", "The root falls a fourth (or climbs a fifth): it opens up.",
                                  "The root falls a major third: gentle.", "The root falls a minor third: gentle.", "The root falls a whole step.", "The root falls a half step: it slides in." };
    put("THE ROOT", root[PnordeTheory::pc(b.root - a.root)]);
    // 3. what both have
    const int both = PnordeTheory::notesOf(a) & PnordeTheory::notesOf(b);
    juce::StringArray shared;
    for (int n : PnordeTheory::listNotes(both, a.root)) shared.add(spelled(a, n));
    put("THE GLUE", shared.isEmpty() ? juce::String("No note belongs to both chords: a clean break, everything moves.") : shared.joinIntoString(", ") + (shared.size() == 1 ? " belongs to both chords." : " belong to both chords."));
    // 4. the notes that step to their solution, half steps first
    juce::StringArray steps;
    for (int size : { 1, 2 })
        for (const auto& [v, u] : PnordeVoiceLeading::pairs(va, vb))
        {
            const int x = va.notes[static_cast<size_t>(v)], y = vb.notes[static_cast<size_t>(u)];
            if (std::abs(y - x) != size || steps.size() >= 3) continue;
            steps.addIfNotAlreadyThere(spelled(a, x) + " (" + PnordeTheory::degreeName(a, x) + ") " + (y > x ? "up" : "down") + " to " + spelled(b, y) + " (" + PnordeTheory::degreeName(b, y) + ")");
        }
    put(PnordeTheory::pullsTo(a) == b.root ? "IT RESOLVES" : "THE STEPS", steps.joinIntoString(",   "));
    // 5. the hand
    const auto e = PnordeVoiceLeading::edge(va, vb);
    static const char* rating[3] { "Smooth.", "Fine.", "A jump." };
    const auto moved = [](int n) { return n == 0 ? juce::String("stays") : juce::String(std::abs(n)) + (std::abs(n) == 1 ? " half step " : " half steps ") + (n > 0 ? "up" : "down"); };
    put("YOUR HANDS", juce::String(rating[juce::jlimit(0, 2, PnordeVoiceLeading::rate(e, va.strings))]) + "  " + (e.held == 0 ? juce::String("Every note moves") : juce::String(e.held) + (e.held == 1 ? " note stays" : " notes stay")) + ", the lowest " + (e.bass == 0 ? juce::String("stays") : "goes " + moved(e.bass))
                          + ", the highest " + (e.top == 0 ? juce::String("stays") : "goes " + moved(e.top)) + ".");
    // 6. what others do
    const int share = PnordeSongBook::share(a.root - keyNow, b.root - keyNow);
    if (share >= 0) put("IN ROCK SONGS", "After a chord on this step comes a chord on that one in " + juce::String(share) + " of 100 cases" + (share >= 30 ? ": a classic." : share >= 8 ? ": often heard." : share >= 2 ? ": not every day." : ": rare, so it surprises."));
    return list;
}
// The whole topic YOUR SONG.
void paintMySong(juce::Graphics& g)
{
    g.setColour(palette.ink); g.setFont(font(19, true));
    if (prog.size() < 2 || static_cast<int>(voices.size()) != prog.size())
    {
        PnordeText::draw(g, prog.size() < 2 ? "Your song needs two chords first: page 1, or GENERATE there." : "The melody uses your CHORD lane now, so these chords are resting.", juce::Rectangle<float>(28.0f, 300.0f, 866.0f, 60.0f), juce::Justification::centred);
        return;
    }
    const int from = changeNow(), to = changeTo(from);
    const juce::String arrow = utf8("\xe2\x86\x92");
    for (int r = 0; r < juce::jmin(mostChanges, prog.size()); ++r)
    {
        const int i = firstChange() + r, next = changeTo(i);
        const auto box = changeBounds(r);
        const bool on = i == from, hot = hover.kind == Spot::lessonRow && hover.index == i;
        const auto body = over(palette.lavender, on ? 0.55f : hot ? 0.30f : 0.10f), ink = PnordeStyle::readableOn(body, palette.ink);
        g.setColour(body); g.fillRect(box);
        if (on) { g.setColour(palette.lavender); g.fillRect(box.withWidth(4.0f)); }
        const int rate = PnordeVoiceLeading::rate(PnordeVoiceLeading::edge(voices[static_cast<size_t>(i)], voices[static_cast<size_t>(next)]), voices[static_cast<size_t>(i)].strings);
        g.setColour(rate == 0 ? palette.teal : rate == 1 ? palette.amber : palette.coral); g.fillEllipse(box.getRight() - 16.0f, box.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setColour(ink); g.setFont(font(12.5f, true));
        PnordeText::fitted(g, nameOf(chordAt(i)) + "  " + arrow + "  " + nameOf(chordAt(next)), box.toNearestInt().withTrimmedLeft(10).withTrimmedRight(22), juce::Justification::centredLeft, 1, 0.6f);
    }
    g.setColour(palette.ink); g.setFont(font(19, true));
    PnordeText::fitted(g, nameOf(chordAt(from)) + "  " + arrow + "  " + nameOf(chordAt(to)), 242, 236, 420, 25, juce::Justification::centredLeft, 1, 0.6f);
    g.setFont(font(12.0f)); g.setColour(palette.ink.withAlpha(0.85f));
    PnordeText::fitted(g, to == 0 ? "the last chord leads round to the first" : "change " + juce::String(from + 1) + " of " + juce::String(prog.size()), 670, 236, 224, 25, juce::Justification::centredRight, 1, 0.7f);
    for (int k = 0; k < 2; ++k) paintExact(g, changeCard(k), k == 0 ? from : to, hover.kind == Spot::shape && hover.voice == k);
    float y = 452.0f;
    for (const auto& [title, text] : changeLines(from))
    {
        g.setFont(font(11.5f, true)); g.setColour(PnordeStyle::readableOn(palette.paper, palette.lavender));
        PnordeText::draw(g, title, juce::Rectangle<float>(242.0f, y, 104.0f, 20.0f), juce::Justification::centredLeft);
        g.setFont(font(12.5f)); g.setColour(palette.ink);
        PnordeText::fitted(g, text, juce::Rectangle<float>(346.0f, y, 548.0f, 20.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        y += 21.5f;
    }
}
