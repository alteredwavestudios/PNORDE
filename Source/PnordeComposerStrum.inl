// ============================================================================
// PnordeComposerStrum.inl - v0.12.0 COMPOSITION, page 3: STRUM (v0.18.0: one card for every chord)
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT SHOWS
//   the switch    STRUM PATTERNS (v0.16.0). Off, as in every new song: BLOCK chords, all notes
//                 together, held until the next chord. On: every chord plays a strum. Songs from
//                 before v0.16.0 have it on. The STRUM switch next to PLAY is the same one.
//   the cards     one for every chord, with the strum it plays (PnordeComposerCards.inl, v0.18.0).
//                 A click opens the list of strums for that chord (PnordeRhythmPicker.inl), the
//                 padlock keeps its strum.
//   three panels  TIMING, THE PLAYER, THE SOUND: every control of this page, always in sight.
//                 LENGTH (v0.13.1): how long short strokes sound. The same slider is in the list
//                 of strums, because that is where you hear them one after the other.
//   NEW PERFORMANCE  other strums that suit the genre (PnordeFlow::perform). < and > go back to
//                 the takes before. Chords with a closed padlock stay as they are.
//
// HOW IT WORKS
//   `strumsOn` is the switch. switchStrums() turns it; PnordeBand::generate() then writes BLOCK
//   cells instead of strums (Options::strums). What you chose is kept and comes back with the switch.
//   Which strum a chord plays is decided in PnordeBand::generate(): the one you chose for it
//   (Block::rhythm), else one of three that PNORDE picks for the whole song: one for most bars, one
//   for a change now and then, one for the end of a phrase (ChordSlot::role 0, 1, 2; 3 = its own).
//   What NEW PERFORMANCE picked for these three is kept in `taken`, every performance in `takes`.
//   `rhythms` holds the three when YOU chose them. Before v0.18.0 the page had a card for each
//   of them (MAIN, VARIATION, FILL); songs from then still play them, and the chords that use them
//   have a closed padlock (isLocked, freeStrums).
//
// HOW TO CHANGE IT
//   * a new rhythm: a line at the end of PnordeStrum::library(). It shows up here alone.
//   * which rhythm a genre picks: PnordeFlow::instrumentation().
//   * the words behind a number ("45  natural"): words() in makeStrumPage().
//   * a new control: see "WHERE TO LOOK" in PnordeComposerPanel.inl, and panelRow() for its place.
// ============================================================================
bool strumsOn = false;                                   // v0.16.0 STRUM PATTERNS; false = BLOCK chords
juce::TextButton strumSwitch;
juce::ComboBox meterSelect, swing, feelSelect, grooveSelect;
juce::Slider complexity, human, grooveDepth, balance, noteLength;
PnordeGeneratorToggle bassNote { "ADD LOW ROOT" }, sound { "SET THE SOUND TOO" };
std::array<int, 3> rhythms { -1, -1, -1 };              // most bars, a change, the end of a phrase: your own choice (songs before v0.18.0), -1 = PNORDE's
// v0.14.0 NEW PERFORMANCE: the strums of this take (-1 = the style's own) and all takes so far.
static constexpr int mostTakes = 16;
PnordeFlow::Trio taken { -1, -1, -1 };
std::vector<Take> takes;
int takeNow = 0;
juce::TextButton takeBack, takeNext;
std::set<juce::String> favourites;                       // the strums with a heart, by strumKey()
std::array<int, 4> rhythmUses {};                        // how many chords play each of the three, and one of their own
std::vector<int> slotBlock;                              // which chord of the song a slot of the result belongs to
PnordeRhythmPicker picker { palette };                   // the page with all strums
int pickBlock = -1;                                      // ... is open for this chord
bool pickSame = false;                                   // ... and for every chord that played the same strum
std::vector<int> pickIds;                                // who that is (Block::id)
int heardPattern = -1, heardCard = -1;                   // the strum that is being played alone; from this card, -1 = from the list

// Creates the controls of this page, once.
void makeStrumPage()
{
    button(strumPage, strumSwitch, "STRUM PATTERNS: OFF", {}, [this] { switchStrums(!strumsOn); });
    combo(strumPage, meterSelect, "How many beats a bar has. Your chords keep their share of it, and every player picks rhythms that fit.");
    for (int m = 0; m < PnordeMeter::count; ++m) meterSelect.addItem(PnordeMeter::get(m).name, m + 1);
    meterSelect.setSelectedId(1, juce::dontSendNotification);
    meterSelect.onChange = [this] { if (meterSelect.getSelectedId() != meterNow + 1) keepForUndo(); changed(); };
    combo(strumPage, swing, "50 = straight, 66 = triplet swing. STYLE'S OWN: jazz and blues swing, hip hop is lazy, rock and Latin are straight.");
    const char* swingNames[] { "STYLE'S OWN", "straight", "54 % light", "58 % lazy", "62 %", "66 % triplet", "70 % hard", "75 % dotted" };
    for (int i = 0; i < 8; ++i) swing.addItem(swingNames[i], i + 1);
    swing.setSelectedId(1, juce::dontSendNotification);
    combo(strumPage, grooveSelect, "GROOVE: which 16ths are late or loud. The graph shows it.");
    grooveSelect.addItem("STYLE'S OWN", 1); grooveSelect.addSeparator();
    for (int i = 0; i < PnordeGroove::templateCount; ++i) grooveSelect.addItem(PnordeGroove::get(i).name, 10 + i);
    grooveSelect.setSelectedId(1, juce::dontSendNotification);
    combo(strumPage, feelSelect, "HUMAN FEEL: the hands of a player - timing, accents, rolled chords, how a stroke lands. KEEP MINE leaves the STRUM lane's FEEL alone.");
    feelSelect.addItem("STYLE'S OWN", 1); feelSelect.addItem("KEEP MINE", 2); feelSelect.addSeparator();
    for (int i = 1; i < PnordeFeel::presetCount; ++i) feelSelect.addItem(PnordeFeel::preset(i).name, 10 + i);
    feelSelect.setSelectedId(1, juce::dontSendNotification);
    slider(strumPage, complexity, 50, palette.coral, "0 = one rhythm throughout. Higher = variations, fills, a busier melody.");
    slider(strumPage, human, PnordeBand::style(PnordeBand::Pop).humanise, palette.amber, "0 = exact like a machine. Higher = small differences in time and strength, like a person.");
    slider(strumPage, grooveDepth, 50, palette.teal, "How much of the GROOVE is used. 0 = on the grid.");
    slider(strumPage, balance, 40, palette.lavender, "Lets the top note sing and tucks the middle ones under it.");
    words(complexity, { { 0, "none" }, { 1, "a little" }, { 30, "some" }, { 60, "a lot" }, { 85, "wild" } });
    words(human, { { 0, "machine" }, { 1, "tight" }, { 25, "natural" }, { 50, "loose" }, { 75, "sloppy" } });
    words(grooveDepth, { { 0, "off" }, { 1, "light" }, { 35, "clear" }, { 70, "strong" } });
    words(balance, { { 0, "even" }, { 1, "soft" }, { 35, "clear" }, { 70, "sings" } });
    slider(strumPage, noteLength, PnordeStrum::lengthNatural, palette.teal, lengthTip);
    words(noteLength, lengthWords());
    human.onDragStart = [this] { humanTouched = true; };
    grooveDepth.onDragStart = [this] { grooveDepthTouched = true; };
    balance.onDragStart = [this] { balanceTouched = true; };
    toggle(strumPage, bassNote, false, "Adds the root an octave below every chord. Good without a bass player.");
    toggle(strumPage, sound, true, "APPLY also sets EXPRESS for this style (strings swell, pads breathe) and, for microtonal scales, OUT = MPE.");
    makeCards();
    addChildComponent(picker);
    dress(picker.length, PnordeStrum::lengthNatural, palette.teal, lengthTip);
    words(picker.length, lengthWords());
    picker.length.onValueChange = [this] { noteLength.setValue(picker.length.getValue()); };      // one value, two sliders
    picker.onChoose = [this](int pattern) { pickRhythm(pattern); };
    picker.onDone = [this] { closePicker(); };
    picker.onTarget = [this](int target) { openPicker(prog.has(pickBlock) ? pickBlock : juce::jmax(0, selected), target == PnordeRhythmPicker::sameStrum); };
    picker.onForAll = [this] { strumForAll(pickBlock); };
    picker.onMeter = [this](int meter)
    {   // v0.25.0 PUT THE SONG IN 7/8: the same as METER on this page
        meterSelect.setSelectedId(meter + 1, juce::sendNotificationSync);
        say("Your song is in " + juce::String(PnordeMeter::shortName(meter)) + " now. Your chords keep their share of the bar.   METER on this page changes it, too.");
    };
    picker.isFavourite = [this](int pattern) { return favourites.count(strumKey(pattern)) != 0; };
    picker.onHeart = [this](int pattern)
    {
        const auto key = strumKey(pattern);
        if (favourites.erase(key) == 0) favourites.insert(key);
        juce::StringArray list; for (const auto& f : favourites) list.add(f);
        if (onFavourites) onFavourites(list.joinIntoString("|"));
        picker.favouritesChanged();
    };
    button(strumPage, takeBack, "<", "The performance before this one.", [this] { goToTake(takeNow - 1); });
    button(strumPage, takeNext, ">", "The next performance.", [this] { goToTake(takeNow + 1); });
    picker.onHover = [this](int pattern, juce::Rectangle<int> at)
    { if (pattern < 0) zoom.leave(); else zoom.want(rhythmCard(PnordeBand::packedFor(result, 3, pattern), "Click = choose it and hear it."), *this, at + picker.getPosition()); };
}
// v0.13.1 LENGTH: what it does and what its numbers mean (see NOTE LENGTH in PnordeStrum.h).
static constexpr const char* lengthTip = "How long short strokes sound. 0 = as written, often very short. 50 = natural. 100 = every stroke sounds until the next one. Strums you drew yourself stay as you drew them.";
static std::vector<std::pair<int, const char*>> lengthWords() { return { { 0, "short" }, { 1, "longer" }, { 40, "natural" }, { 65, "long" }, { 90, "joined" } }; }
// A slider that also says what its number means: "45  natural".
static void words(juce::Slider& s, std::vector<std::pair<int, const char*>> list)
{
    s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 88, 22);
    s.textFromValueFunction = [list](double value)
    {
        const char* word = "";
        for (const auto& [from, name] : list) if (value >= from) word = name;
        return juce::String(juce::roundToInt(value)) + "  " + word;
    };
    s.valueFromTextFunction = [](const juce::String& typed) { return typed.getDoubleValue(); };
    s.updateText();
}
// ---- STRUM PATTERNS on or off (v0.16.0) ------------------------------------------------------------
// What this page shows while the chords are BLOCK: the cards with their scroll bar, METER, the swing (a melody uses it, too), the switch.
bool inBlockView(const juce::Component* c) const
{ return c == &meterSelect || c == &swing || c == &strumSwitch || c == &cardsBar || std::any_of(viewButtons.begin(), viewButtons.end(), [c](const auto& b) { return c == &b; }); }
void switchStrums(bool on)
{
    if (on == strumsOn) { strumToggle.setToggleState(strumsOn, juce::dontSendNotification); return; }
    if (!on) closePicker();
    if (sounding == aRhythm) stopPlaying();
    edit([&] { strumsOn = on; });
    resized();
    if (guideOpen()) guide->startAgain();
    if (!on) say("BLOCK chords now: all notes together, held until the next chord. Your strums are kept for when you switch them on again.");
    else if (result.valid && !result.chords.empty()) say("Strums on:  " + songStrumNames() + (page == strumPage ? ".   Click a card to change its strum." : ".   Page 3 has them all."));
}
// Both switches show the truth, and the page shows the right controls (also after UNDO).
void refreshStrumSwitch()
{
    strumToggle.setToggleState(strumsOn, juce::dontSendNotification);
    strumToggle.setEnabled(!overLaneNow());
    strumSwitch.setButtonText(strumsOn ? "STRUM PATTERNS: ON" : "SWITCH ON STRUM PATTERNS");
    strumSwitch.setTooltip(strumsOn ? "Back to BLOCK chords: all notes together, held until the next chord. What you chose here is kept."
                                    : "Play the chords with strums that suit your genre and your player. You can change every one of them.");
    tint(strumSwitch, strumsOn ? palette.teal : palette.amber);
    showParts(strumPage); placeStrumPage();
}

// ---- where everything is ---------------------------------------------------------------------------
// One of the three panels: 0 TIMING, 1 THE PLAYER, 2 THE SOUND.
static juce::Rectangle<int> panelBounds(int i) { return { 28 + i * 292, 422, 282, 190 }; }
// A row of a panel: the name of the control on the left, the control behind it.
static juce::Rectangle<int> panelRow(int i, int line) { return { panelBounds(i).getX() + 8, 443 + line * 28, 266, 25 }; }
static constexpr int panelNames = 66;                    // how wide the names are
// The panel around the switch while the strums are off.
static juce::Rectangle<float> blockPanel() { return panelBounds(1).getUnion(panelBounds(2)).toFloat(); }
void placeStrumPage()
{
    const auto put = [](juce::Component& c, int i, int line) { c.setBounds(panelRow(i, line).withTrimmedLeft(panelNames)); };
    put(meterSelect, 0, 0); put(swing, 0, 1); put(grooveSelect, 0, 2); put(grooveDepth, 0, 3);
    put(human, 1, 0); put(complexity, 1, 1); put(feelSelect, 1, 2);
    put(noteLength, 2, 0); put(balance, 2, 1);
    bassNote.setBounds(panelRow(2, 2)); sound.setBounds(panelRow(2, 3));
    if (strumsOn) strumSwitch.setBounds(28, 112, 186, 26); else strumSwitch.setBounds(blockPanel().toNearestInt().withTrimmedLeft(330).withHeight(46).translated(-20, 118));
    if (page == strumPage) reroll.setBounds(734, 112, 160, 26);
    takeBack.setBounds(628, 112, 22, 26); takeNext.setBounds(706, 112, 22, 26);
    picker.setBounds(24, 202, 874, 412);
    placeCards();
}

// ---- which strum a chord plays ---------------------------------------------------------------------
// The chord a slot of the result belongs to (-1 = none, a melody over your CHORD lane).
int blockOfSlot(int slot) const { return juce::isPositiveAndBelow(slot, static_cast<int>(slotBlock.size())) ? slotBlock[static_cast<size_t>(slot)] : -1; }
// What PNORDE uses for most bars (0), for a change (1), at the end of a phrase (2).
int rhythmPattern(int i) const { return i == 0 ? result.mainPattern : i == 1 ? result.variationPattern : result.fillPattern; }
// The STRUM cell of a slot. While the strums are off: the one it would have.
int packedOfSlot(int slot) const
{
    const auto& c = result.chords[static_cast<size_t>(slot)];
    if (strumsOn) return c.strumPacked;
    const int block = blockOfSlot(slot), role = juce::jlimit(0, 3, c.role), own = prog.has(block) ? PnordeBand::ownPattern(prog.blocks[static_cast<size_t>(block)].rhythm) : -1;
    return PnordeBand::packedFor(result, role, role == 3 && own >= 0 ? own : rhythmPattern(juce::jmin(role, 2)));
}
// The same for a chord: its first slot decides.
int packedOf(int block) const
{
    for (size_t s = 0; s < slotBlock.size() && s < result.chords.size(); ++s) if (slotBlock[s] == block) return packedOfSlot(static_cast<int>(s));
    return PnordeBand::packedFor(result, 0, result.mainPattern);
}
int strumOf(int block) const { return PnordeStrum::patternOf(packedOf(block)); }
// All chords that play the same strum as this one, itself included.
std::vector<int> sameStrum(int block) const
{ std::vector<int> list; for (int i = 0; i < prog.size(); ++i) if (i == block || strumOf(i) == strumOf(block)) list.push_back(i); return list; }
// Does this chord keep its strum when NEW PERFORMANCE plays new ones? It has one of its own, or (a song
// from before v0.18.0) you chose the one it shares with others.
bool isLocked(int block) const
{
    if (!prog.has(block)) return false;
    if (PnordeBand::ownPattern(prog.blocks[static_cast<size_t>(block)].rhythm) >= 0) return true;
    bool any = false;
    for (size_t s = 0; s < slotBlock.size() && s < result.chords.size(); ++s)
        if (slotBlock[s] == block) { const int role = result.chords[s].role; if (role > 2 || rhythms[static_cast<size_t>(juce::jmax(0, role))] < 0) return false; any = true; }
    return any;
}
// PNORDE decides for these chords again. Part of an edit().
void freeStrums(const std::vector<int>& list)
{
    const auto freed = [&list](int i) { return std::find(list.begin(), list.end(), i) != list.end(); };
    if (std::any_of(rhythms.begin(), rhythms.end(), [](int r) { return r >= 0; }))
    {   // a song from before v0.18.0: the chords that shared your choice with these keep it, as a strum of their own
        for (int i = 0; i < prog.size(); ++i) if (!freed(i) && isLocked(i)) prog.blocks[static_cast<size_t>(i)].rhythm = PnordeBand::rhythmFor(strumOf(i), result.performer, meterNow);
        for (size_t r = 0; r < 3; ++r) if (rhythms[r] >= 0) rhythms[r] = taken[r] = -1;
    }
    for (int i : list) if (prog.has(i)) prog.blocks[static_cast<size_t>(i)].rhythm = 0;
}
std::vector<int> allBlocks() const { std::vector<int> list; for (int i = 0; i < prog.size(); ++i) list.push_back(i); return list; }
// LOCK = the chord keeps the strum it plays now, as one of its own. UNLOCK = PNORDE decides again.
void toggleLock(int block)
{
    if (!prog.has(block)) return;
    const bool was = isLocked(block); const int pattern = strumOf(block);
    edit([&] { if (was) freeStrums({ block }); else prog.blocks[static_cast<size_t>(block)].rhythm = PnordeBand::rhythmFor(pattern, result.performer, meterNow); });
    say(was ? nameOf(chordAt(block)) + ": PNORDE chooses its strum again." : nameOf(chordAt(block)) + " keeps its strum:  " + PnordeStrum::pattern(pattern).name);
}
// Every chord gets the strum of this one (block -1: PNORDE decides for every chord again).
void strumForAll(int block)
{
    const int pattern = block < 0 ? -1 : strumOf(block);
    edit([&] { if (block < 0) freeStrums(allBlocks()); else for (auto& b : prog.blocks) b.rhythm = PnordeBand::rhythmFor(pattern, result.performer, meterNow); });
    say(block < 0 ? juce::String("PNORDE chooses the strums of all chords again.") : "Every chord plays:  " + juce::String(PnordeStrum::pattern(pattern).name));
}
// One card was dropped onto another: the strum goes along, the chord stays.
void copyStrum(int from, int onto)
{
    if (!prog.has(from) || !prog.has(onto) || from == onto) return;
    const int pattern = strumOf(from);
    edit([&] { prog.blocks[static_cast<size_t>(onto)].rhythm = PnordeBand::rhythmFor(pattern, result.performer, meterNow); });
    select(onto);
    say(nameOf(chordAt(onto)) + " now plays the strum of " + nameOf(chordAt(from)) + ":  " + PnordeStrum::pattern(pattern).name);
}
// The strums of the song by name, each one once.
juce::String songStrumNames() const
{
    juce::StringArray names;
    for (size_t s = 0; s < result.chords.size(); ++s) names.addIfNotAlreadyThere(PnordeStrum::pattern(PnordeStrum::patternOf(packedOfSlot(static_cast<int>(s)))).name);
    if (names.size() > 5) { const int more_ = names.size() - 4; names.removeRange(4, names.size()); names.add("and " + juce::String(more_) + " more"); }
    return names.joinIntoString("  /  ");
}
// The name a favourite is kept under, the same in every version: "guitar family number.short name".
static juce::String strumKey(int pattern)
{ return PnordeStrum::isEditable(pattern) ? "own." + juce::String(pattern) : juce::String(PnordeStrum::pattern(pattern).family) + "." + PnordeStrum::pattern(pattern).shortName; }

// ---- NEW PERFORMANCE (v0.14.0) ---------------------------------------------------------------------
// Other strums that suit this genre, the best ones more often. Yours and the locked ones stay.
void newPerformance()
{
    if (!result.valid || result.mode == PnordeBand::melodyOnly || result.chords.empty()) { options.seed = newSeed(); changed(); return; }
    PnordeFlow::Request ask;
    ask.genre = result.genre; ask.player = result.performer; ask.meter = result.meter; ask.genreName = PnordeBand::genreName(result.genre);
    ask.seed = newSeed(); ask.yours = rhythms;
    ask.now = { result.mainPattern, result.variationPattern, result.fillPattern };
    for (size_t i = 0; i < 3; ++i) { ask.uses[i] = rhythmUses[i]; if (rhythms[i] >= 0) ask.yours[i] = ask.now[i]; }        // (what plays: in another meter yours may be waiting)
    for (const auto& t : takes) ask.before.push_back(t.pick);
    const auto made = PnordeFlow::perform(ask);
    const auto strums = [this] { std::vector<int> list; for (int i = 0; i < static_cast<int>(result.chords.size()); ++i) list.push_back(PnordeStrum::patternOf(packedOfSlot(i))); return list; };
    const auto before = strums();
    edit([&]
    {
        if (takes.empty()) takes.push_back({ taken, options.seed });
        if (made.changed) taken = made.pick;
        options.seed = ask.seed;
        takes.push_back({ taken, options.seed });
        if (static_cast<int>(takes.size()) > mostTakes) takes.erase(takes.begin());
        takeNow = static_cast<int>(takes.size()) - 1;
    });
    const auto now_ = strums();
    int changedOnes = 0;
    for (int i = 0; i < prog.size(); ++i) for (size_t s = 0; s < now_.size() && s < before.size(); ++s) if (blockOfSlot(static_cast<int>(s)) == i && now_[s] != before[s]) { ++changedOnes; break; }
    bool free = false; for (int i = 0; i < prog.size(); ++i) free = free || !isLocked(i);
    if (changedOnes > 0) say("New take, " + juce::String(changedOnes) + (changedOnes == 1 ? " chord" : " chords") + " with another strum:   " + songStrumNames());
    else if (now_ != before) say("New take:   " + songStrumNames());
    else if (!free) say("Every chord is locked, so only small details of the timing changed. Click a padlock to let PNORDE choose, or right-click a card to unlock them all.");
    else say("This player has only this strum for " + juce::String(PnordeMeter::get(result.meter).name) + ", so only small timing changes are new.");
}
// < and >: another take.
void goToTake(int n)
{
    if (!juce::isPositiveAndBelow(n, static_cast<int>(takes.size())) || n == takeNow) return;
    edit([&] { takeNow = n; taken = takes[static_cast<size_t>(n)].pick; options.seed = takes[static_cast<size_t>(n)].seed; });
    say("Take " + juce::String(n + 1) + ":   " + songStrumNames());
}
// Another genre or player: the takes of the old one do not suit it.
void forgetTakes() { taken = { -1, -1, -1 }; takes.clear(); takeNow = 0; }
// The takes as text for the project: main:variation:fill:seed, one after the other.
juce::String takesAsText() const
{
    juce::StringArray list;
    for (const auto& t : takes) list.add(juce::String(t.pick[0]) + ":" + juce::String(t.pick[1]) + ":" + juce::String(t.pick[2]) + ":" + juce::String(static_cast<juce::int64>(t.seed)));
    return list.joinIntoString(";");
}
// The performances you made before, back from the text that was saved.
void takesFromText(const juce::String& text, int now)
{
    takes.clear();
    for (const auto& one : juce::StringArray::fromTokens(text.substring(0, 2000), ";", ""))
    {
        const auto f = juce::StringArray::fromTokens(one, ":", "");
        if (f.size() != 4 || static_cast<int>(takes.size()) >= mostTakes) continue;
        Take t;
        for (int i = 0; i < 3; ++i) { const int p = f[i].getIntValue(); t.pick[static_cast<size_t>(i)] = p >= 0 && PnordeStrum::isLibrary(p) ? p : -1; }
        t.seed = static_cast<std::uint32_t>(f[3].getLargeIntValue()) | 1u;
        takes.push_back(t);
    }
    takeNow = juce::jlimit(0, juce::jmax(0, static_cast<int>(takes.size()) - 1), now);
}

// ---- the list of strums ----------------------------------------------------------------------------
// Plays one strum of the list on the selected chord, round and round. The same one again = stop.
void hearRhythm(int pattern) { hearStrum(pattern, PnordeBand::packedFor(result, 3, pattern), -1); }
// The small triangle of a card: this chord with its strum. While PLAY runs it goes on from here.
void hearCardOf(int block)
{
    if (!juce::isPositiveAndBelow(block, static_cast<int>(voices.size()))) return;
    select(block);
    if (sounding == theSong) { hearFrom(block); return; }
    if (strumsOn) { hearStrum(strumOf(block), packedOf(block), block); return; }
    const auto& v = voices[static_cast<size_t>(block)];
    if (onHear && v.count > 0) onHear(v.notes.data(), v.count, 1.6);          // you asked for it, so HEAR does not matter
}
void hearStrum(int pattern, int packed, int card)
{
    const bool again = sounding == aRhythm && heardPattern == pattern && heardCard == card;
    if (sounding != nothing) stopPlaying();
    if (again || !startTape(rhythmTape(packed), aRhythm)) return;
    heardPattern = pattern; heardCard = card; picker.setPlaying(pattern);
}
// Opens the list for one chord; same: and for every chord that plays the same strum. Is it open already,
// it goes on with the new wish.
void openPicker(int block, bool same = false)
{
    if (!result.valid || result.mode == PnordeBand::melodyOnly || result.chords.empty() || overLaneNow() || !prog.has(block)) return;
    if (picker.isVisible() && sounding == aRhythm) stopPlaying();
    pickBlock = block; pickSame = same; zoom.leave(); arrows.leave(true);
    if (block != selected) select(block);
    pickIds.clear(); for (int i : sameStrum(block)) pickIds.push_back(prog.blocks[static_cast<size_t>(i)].id);
    PnordeRhythmPicker::Wish w;
    w.title = "THE STRUM OF " + nameOf(chordAt(block));
    w.hint = !strumsOn ? "BLOCK chords play now. A click on a strum switches the strums on." : "A click chooses it and lets you hear it. The chords above are one click away.";
    w.free = "LET PNORDE CHOOSE";
    w.genre = PnordeBand::genreName(genreNow()); w.genreIndex = genreNow(); w.target = same ? PnordeRhythmPicker::sameStrum : PnordeRhythmPicker::thisChord;
    w.chord = nameOf(chordAt(block)); w.same = static_cast<int>(pickIds.size());
    w.player = result.performer; w.meter = meterNow;
    w.instrument = PnordeVoiceLeading::instrumentOf(result.performer); w.setup = setupOf(w.instrument);
    const auto& v = shownVoicing();
    w.notes = v.notes; w.count = v.count;
    if (w.count == 0) { w.notes = result.chords[0].notes; w.count = result.chords[0].count; }
    w.packed = [this](int pattern) { return PnordeBand::packedFor(result, 3, pattern); };
    w.now = strumOf(block); w.own = isLocked(block); w.noteLength = result.noteLength;
    const bool wasOpen = picker.isVisible();
    picker.open(std::move(w));
    picker.setVisible(true); picker.toFront(true);
    if (!wasOpen) { hover = {}; showParts(strumPage); repaint(); }
    if (isShowing()) picker.grabKeyboardFocus();
}
// Back from the list to the page.
void closePicker()
{
    if (!picker.isVisible()) return;
    picker.setVisible(false); zoom.leave(); arrows.leave(true); hover = {};
    if (sounding == aRhythm) stopPlaying();
    showParts(strumPage); showSongCard(selected);
    if (isShowing()) grabKeyboardFocus();
    repaint();
}
// The chords the open list is about.
std::vector<int> pickedBlocks() const
{
    std::vector<int> list;
    if (pickSame) for (int i = 0; i < prog.size(); ++i) if (i == pickBlock || std::find(pickIds.begin(), pickIds.end(), prog.blocks[static_cast<size_t>(i)].id) != pickIds.end()) list.push_back(i);
    if (list.empty() && prog.has(pickBlock)) list.push_back(pickBlock);
    return list;
}
// A card of the list was clicked (-1 = PNORDE chooses). It sounds at once: alone, or in PLAY.
void pickRhythm(int pattern)
{
    const auto list = pickedBlocks();
    if (list.empty()) return;
    const bool switchedOn = !strumsOn && pattern >= 0;
    const bool same = !switchedOn && std::all_of(list.begin(), list.end(), [&](int i) { return pattern < 0 ? !isLocked(i) : isLocked(i) && strumOf(i) == pattern; });
    if (!same) edit([&]
    {
        if (pattern < 0) { freeStrums(list); return; }
        strumsOn = true;
        for (int i : list) prog.blocks[static_cast<size_t>(i)].rhythm = PnordeBand::rhythmFor(pattern, result.performer, meterNow);
    });
    if (switchedOn) say("Strums on.   " + nameOf(chordAt(pickBlock)) + " plays " + PnordeStrum::pattern(pattern).name + ", the other chords what suits your genre.");
    if (sounding == theSong) return;
    if (pattern < 0) { if (sounding == aRhythm) stopPlaying(); }
    else if (hear.getToggleState()) hearRhythm(pattern);
}

// ---- the menu of a chord ---------------------------------------------------------------------------
// "Strum" in the menu of a chord. The numbers of the items start at strumItems.
static constexpr int strumItems = 500;
// Adds "Strum ..." to the right-click menu of a chord. flat = as items of the menu itself.
void addStrumItems(juce::PopupMenu& menu, int block, bool flat = false) const
{
    if (!prog.has(block) || !result.valid || result.mode == PnordeBand::melodyOnly || overLaneNow()) return;
    if (!strumsOn)
    {
        menu.addItem(strumItems + 4, "Choose a strum ..."); menu.addItem(strumItems + 8, "Switch STRUM PATTERNS on  (BLOCK now: all notes together)");
        return;
    }
    juce::PopupMenu sub;
    auto& to = flat ? menu : sub;
    const bool shut = isLocked(block);
    to.addItem(strumItems + 4, "Strum:   " + juce::String(PnordeStrum::pattern(strumOf(block)).name) + " ...");
    to.addItem(strumItems, "PNORDE decides", true, !shut);
    to.addItem(strumItems + 5, shut ? "Unlock it  (PNORDE decides)" : "Lock it  (keep this strum when you press NEW PERFORMANCE)");
    to.addSeparator();
    to.addItem(strumItems + 6, "Use this strum for every chord");
    bool any = false; for (int i = 0; i < prog.size(); ++i) any = any || isLocked(i) || prog.blocks[static_cast<size_t>(i)].rhythm != 0;
    to.addItem(strumItems + 7, "PNORDE decides for every chord", any);
    if (!flat) menu.addSubMenu("Strum", sub);
}
// One of those menu items was chosen.
void strumItem(int id, int block)
{
    if (!prog.has(block)) return;
    if (id == strumItems + 8) switchStrums(true);
    else if (id == strumItems + 4) openPicker(block);
    else if (id == strumItems + 5) toggleLock(block);
    else if (id == strumItems + 6) strumForAll(block);
    else if (id == strumItems + 7) strumForAll(-1);
    else if (id == strumItems) edit([&] { freeStrums({ block }); });
}
// GLOBAL OCTAVE: does this chord go along? (All of its slots.)
bool followsOctave(int block) const
{ for (size_t s = 0; s < slotBlock.size() && s < 128; ++s) if (slotBlock[s] == block && freedFromOctave[s]) return false; return true; }
void followOctave(int block, bool follow)
{ for (size_t s = 0; s < slotBlock.size() && s < 128; ++s) if (slotBlock[s] == block) freedFromOctave[s] = !follow; changed(); }

// ---- after every change ----------------------------------------------------------------------------
void refreshStrumPage()
{
    slotBlock.assign(result.chords.size(), -1); rhythmUses = {};
    for (int slot = 0, block = -1; slot < static_cast<int>(result.chords.size()); ++slot)
    {
        const auto& slotNow = result.chords[static_cast<size_t>(slot)];
        if (!slotNow.held || slot == 0) ++block;
        if (!overLaneNow() && prog.has(block)) slotBlock[static_cast<size_t>(slot)] = block;
        ++rhythmUses[static_cast<size_t>(juce::jlimit(0, 3, slotNow.role))];
    }
    refreshCards();
    refreshStrumSwitch();
    picker.length.setValue(noteLength.getValue(), juce::dontSendNotification);
    takeBack.setEnabled(takeNow > 0); takeNext.setEnabled(takeNow + 1 < static_cast<int>(takes.size()));
    if (picker.isVisible())
    {
        picker.setNoteLength(result.noteLength);
        if (!result.valid || result.mode == PnordeBand::melodyOnly || result.chords.empty() || !prog.has(pickBlock)) closePicker();
        else { picker.setNow(strumOf(pickBlock), isLocked(pickBlock)); picker.setMeter(meterNow); }
    }
}

// ---- drawing ---------------------------------------------------------------------------------------
void paintStrumPage(juce::Graphics& g)
{
    if (picker.isVisible()) return;                      // the list covers the page, the strip stands above it
    if (g.clipRegionIntersects({ 28, 110, 866, 30 }))
    {
        if (strumsOn)
        {
            g.setColour(palette.ink.withAlpha(takes.empty() ? 0.45f : 0.9f)); g.setFont(font(10.0f, true));
            PnordeText::fitted(g, takes.empty() ? juce::String("TAKE 1") : "TAKE " + juce::String(takeNow + 1) + "/" + juce::String(static_cast<int>(takes.size())), 651, 112, 54, 26, juce::Justification::centred, 1, 0.6f);
        }
        else
        {
            g.setColour(palette.ink); g.setFont(font(15.0f, true));
            PnordeText::draw(g, "BLOCK CHORDS", 28, 112, 186, 26, juce::Justification::centredLeft);
        }
        small(g, "SHOW", 230, 112, 46, palette.lavender);
    }
    if (g.clipRegionIntersects(cardsArea().expanded(3.0f).toNearestInt())) paintCards(g);
    if (!g.clipRegionIntersects(panelBounds(0).getUnion(panelBounds(2)))) return;
    static const char* titles[3] { "TIMING", "THE PLAYER", "THE SOUND" };
    const juce::Colour colours[3] { palette.teal, palette.amber, palette.lavender };
    for (int i = 0; i < (strumsOn ? 3 : 1); ++i)
    {
        const auto r = panelBounds(i);
        g.setColour(over(colours[i], 0.07f)); g.fillRect(r); g.setColour(colours[i]); g.fillRect(r.withHeight(2));
        small(g, titles[i], r.getX() + 8, r.getY() + 3, 200, colours[i], 17);
    }
    const auto name = [&](int i, int line, const char* text) { const auto r = panelRow(i, line); g.setColour(palette.ink.withAlpha(0.92f)); g.setFont(font(11.5f, true)); PnordeText::fitted(g, text, r.withWidth(panelNames - 6), juce::Justification::centredLeft, 1, 0.7f); };
    name(0, 0, "METER"); name(0, 1, "SWING");
    if (!strumsOn) { paintBlockPanel(g); return; }
    name(0, 2, "GROOVE"); name(0, 3, "DEPTH"); name(1, 0, "HUMAN"); name(1, 1, "VARIETY"); name(1, 2, "HANDS"); name(2, 0, "LENGTH"); name(2, 1, "BALANCE");
    if (!result.valid) return;
    paintGroove(g, juce::Rectangle<int>(36, 557, 266, 50).toFloat());
    g.setColour(palette.ink.withAlpha(0.85f)); g.setFont(font(11.0f));
    PnordeText::fitted(g, juce::String(PnordeBand::profile(result.genre).description) + "  " + juce::String(PnordeBand::performerName(result.performer)).toUpperCase() + ": " + result.handRule,
                       panelRow(1, 3).withBottom(608), juce::Justification::topLeft, 5, 0.75f);
    juce::String line = juce::String("Swing ") + (result.swing > 0 ? juce::String(result.swing) + " %" : juce::String("off")) + ", human " + juce::String(result.humanise)
                      + (result.slides ? ", guitar slides" : "") + (result.pedal ? ", sustain pedal" : "") + (result.dynamics.empty() ? "" : ", builds up (CC1, CC11)") + ".";
    if (PnordeBand::microtonal(result.scale)) line << (sound.getToggleState() ? " OUT becomes MPE, so every note is tuned." : " Needs OUT = MPE or KEYMAP to sound tuned.");
    PnordeText::fitted(g, line, panelRow(2, 4).withBottom(608), juce::Justification::topLeft, 3, 0.75f);
}
// STRUM PATTERNS off: what BLOCK is, and the switch.
void paintBlockPanel(juce::Graphics& g)
{
    const auto panel = blockPanel();
    g.setColour(over(palette.teal, 0.12f)); g.fillRect(panel); g.setColour(palette.teal); g.fillRect(panel.withWidth(4.0f));
    // three chords as they sound: blocks that touch
    for (int i = 0; i < 3; ++i)
        for (int v = 0; v < 4; ++v)
        {
            const juce::Rectangle<float> note(panel.getX() + 26.0f + 82.0f * static_cast<float>(i), panel.getY() + 116.0f - 22.0f * static_cast<float>(v) - 5.0f * static_cast<float>((i * 2 + v) % 3), 78.0f, 11.0f);
            g.setColour(v == 0 ? palette.amber : palette.teal); g.fillRect(note);
        }
    const auto text = panel.withTrimmedLeft(310.0f).withTrimmedRight(16.0f);
    g.setColour(palette.ink); g.setFont(font(19, true));
    PnordeText::draw(g, "BLOCK CHORDS", text.withTrimmedTop(22.0f).withHeight(26.0f), juce::Justification::centredLeft);
    g.setFont(font(13.0f)); g.setColour(palette.ink.withAlpha(0.9f));
    PnordeText::draw(g, "All notes together, held until the next chord.", text.withTrimmedTop(54.0f).withHeight(18.0f), juce::Justification::centredLeft);
    PnordeText::draw(g, "Good for finding chords, pads and slow songs.", text.withTrimmedTop(74.0f).withHeight(18.0f), juce::Justification::centredLeft);
    PnordeText::fitted(g, "Want a guitar or a piano that moves?  Switch the strums on, or click a card and choose one.", panel.toNearestInt().withTrimmedLeft(26).withTrimmedTop(162).withTrimmedRight(16).withHeight(20), juce::Justification::centredLeft, 1, 0.7f);
}
// The groove template: bar = how loud each 16th is, dot = how late.
void paintGroove(juce::Graphics& g, juce::Rectangle<float> graph)
{
    const auto& groove = PnordeGroove::get(result.groove);
    graph.removeFromBottom(14.0f);
    g.setColour(palette.middle.withAlpha(0.30f)); g.fillRect(graph);
    const float w = graph.getWidth() / 16.0f, depth = static_cast<float>(result.grooveDepth) / 100.0f, tall = graph.getHeight() - 14.0f;
    for (int i = 0; i < 16; ++i)
    {
        const float x = graph.getX() + static_cast<float>(i) * w;
        const float loud = 1.0f + (static_cast<float>(groove.velocity[static_cast<size_t>(i)]) / 100.0f - 1.0f) * depth;
        const float h = juce::jlimit(4.0f, tall, tall * loud / 1.2f), late = static_cast<float>(groove.timing[static_cast<size_t>(i)]) / 100.0f * depth;
        g.setColour((i % 4 == 0 ? palette.coral : palette.teal).withAlpha(0.8f)); g.fillRect(x + 2.0f, graph.getBottom() - 3.0f - h, w - 4.0f, h);
        g.setColour(palette.ink.withAlpha(0.25f)); g.fillRect(x + 1.0f, graph.getY() + 2.0f, 1.0f, 8.0f);
        g.setColour(palette.ink); g.fillEllipse(x + 1.5f + late * w - 3.0f, graph.getY() + 3.0f, 6.0f, 6.0f);
    }
    g.setColour(palette.ink.withAlpha(0.85f)); g.setFont(font(11));
    PnordeText::fitted(g, juce::String(groove.name) + ":  bar = how loud, dot = how late", graph.toNearestInt().withY(juce::roundToInt(graph.getBottom())).withHeight(14), juce::Justification::centredLeft, 1, 0.7f);
}
