// ============================================================================
// PnordeComposerGuide.inl - v0.13.0 COMPOSITION: what the GUIDE button says
// ============================================================================
// Part of the class PnordeComposerPanel (included inside its private section).
//
// WHAT IT DOES
//   Gives PnordeGuide (PnordeGuide.inl) the parts of the page that is open: where each one
//   is, what it is for, and one thing to try. The order is the order you would work in.
//   The page tabs stay usable while the guide is open: another page, another guide.
//
// HOW TO CHANGE IT
//   a text        change it here. Two or three short sentences, no jargon.
//   another part  one more put(area, title, text, try). Areas are in the window's own
//                 coordinates; use the functions that place the controls where there is one.
//
// BE CAREFUL
//   A control that moves or changes its meaning needs its text changed here, too. Group f of
//   tests/test_v1300_window.cpp checks that every part lies inside the window and every text fits.
// ============================================================================
juce::TextButton guideButton;
std::unique_ptr<PnordeGuide> guide;
bool guideSeen = true;                                   // false = GUIDE is lit until it was used once

// The page tabs: they keep working while the guide is open.
static juce::Rectangle<int> tabRow() { return { 210, 17, 474, 34 }; }
// Is the guide on the screen now?
bool guideOpen() const { return guide != nullptr && guide->isVisible(); }
// GUIDE was pressed.
void showGuide()
{
    zoom.leave();
    if (explaining) explain(false);
    if (picker.isVisible() && page != strumPage) closePicker();
    guide = std::make_unique<PnordeGuide>(palette, [this] { return guideStops(); }, tabRow());
    guide->onClose = [this] { if (isShowing()) grabKeyboardFocus(); repaint(); };
    addAndMakeVisible(*guide);
    guide->setBounds(getLocalBounds());                  // this also brings up the first note
    guide->toFront(false);
    if (isShowing()) guide->grabKeyboardFocus();
    if (!guideSeen) { guideSeen = true; tintGuide(); if (onGuideSeen) onGuideSeen(); }
}
// Lit until somebody has used it.
void tintGuide()
{
    const auto colour = guideSeen ? palette.middle : palette.amber;
    guideButton.setColour(juce::TextButton::buttonColourId, colour);
    guideButton.setColour(juce::TextButton::textColourOffId, PnordeStyle::readableOn(colour, palette.ink));
}
// The parts of the page that is open.
std::vector<PnordeGuide::Stop> guideStops() const
{
    std::vector<PnordeGuide::Stop> list;
    const auto put = [&list](juce::Rectangle<int> area, const char* title, const juce::String& text, const char* tryIt = "") { list.push_back({ area, title, text, tryIt }); };
    const juce::Rectangle<int> strip = stripArea().toNearestInt().expanded(3, 2);
    const auto moreTools_ = [&] { put(moreButton.getBounds().expanded(3, 2), "MORE TOOLS", "The page shows what you need most. This opens the finer controls, and closes them again. A star on it means: something in there is set."); };
    const auto wholeSong = [&] { put({ 697, 75, 201, 34 }, "THE WHOLE SONG AT ONCE",
        "These arrows move every chord together. SEMITONE: half a step, and KEY follows. SCALE: one step in your scale, so the mood changes. OCTAVE: lower or higher. If your chords are already in PNORDE's lanes, the lanes follow at once. The arrows are on every page.",
        "SCALE to the right while PLAY runs, then to the left again."); };
    if (page == chordsPage)
    {
        put({ 24, 76, 316, 34 }, "KEY and SCALE",
            "The key is the home of your song. The scale says which notes belong to it. Not sure? Leave them as they are: C Major uses only the white piano keys.",
            "another KEY. All your chords move along.");
        put({ 342, 76, 353, 34 }, "GENRE and PLAYER",
            "The style, and the instrument that plays. They decide which rhythms and shapes you get, and what GENERATE writes.");
        wholeSong();
        put({ 577, 203, 320, 141 }, "NEW CHORDS",
            "GENERATE writes a whole progression in your genre. The menu below it says where from: anything that fits, a mood, or what real songs do. COLOUR says how rich the chords are, RICHER and PLAINER change the ones you have.",
            "GENERATE a few times. UNDO brings back the one you liked.");
        if (yours())
            put({ 24, 203, 538, 409 }, "YOUR CHORDS, EXACTLY",
                "A card for every chord of your song: the notes PNORDE really plays, from low to high, the shape on your instrument and what players call it. The other tabs hold chords to choose from: MY KEY has those that always fit.",
                "PLAY, and follow the cards with your own hands.");
        else if (myKey())
            put({ 24, 203, 538, 409 }, "THE CHORDS OF YOUR KEY",
                "These always fit together. HOME is at rest, AWAY moves on, TENSION wants to go home again. A click adds a chord, or drag it to its place. BASIC, SEVENTHS and COLOURS show every other chord there is.",
                "one click in each column, from left to right.");
        else
            put({ 24, 203, 538, 409 }, "EVERY CHORD THERE IS",
                "Across: the note a chord stands on. Down: the kind of chord. Coloured chords belong to your key, grey ones bring a note from outside. You may use them all. MY KEY, the first tab, shows only what always fits.",
                "a grey chord between two coloured ones.");
        put(strip, "YOUR SONG",
            "One block for every chord, from left to right. CHANGE picks another chord for that block alone. Drag a block to move it, its right edge to make it longer, its round handle to copy it. Rest the mouse on a block: arrows move this chord a half step, a step in your scale or an octave.",
            "CHANGE on a block, then another chord. UNDO takes it back.");
        put({ 577, 345, 320, 132 }, "THIS CHORD",
            "The block you clicked last: its notes, its shape on your instrument, how long it lasts and which note is at the bottom. Rest the mouse on the picture and it gets big.");
        put({ 577, 478, 320, 134 }, "WHERE NEXT?",
            "Chords that follow well, the best one first, and why. A click adds one.");
        put(numeralButton.getBounds().expanded(3, 2), "LETTERS OR NUMERALS",
            "Dm7 is the name of a chord, ii7 is its place in your key. Numerals look the same in every key, so you see at once what a progression does. The other name stays beside it, small. PNORDE remembers what you like, and the CHORD lane follows.");
        moreTools_();
    }
    else if (page == strumPage && picker.isVisible())
    {
        const auto in = [this](juce::Rectangle<int> r) { return r.translated(picker.getX(), picker.getY()); };
        put(in({ 6, 36, picker.getWidth() - 12, 32 }), "FOR WHAT?",
            "THIS CHORD: only the chord in the title. Click another chord in the strip above to go on with that one. EVERY CHORD WITH THIS STRUM: all chords that play the same one now, in one go. USE FOR ALL CHORDS gives this strum to the whole song.");
        put(in({ 6, 67, picker.getWidth() - 12, 58 }), "FIND THE RIGHT ONE",
            "You first see what suits your genre, the best matches on top (three stars). Filter by genre, by instrument, by what a strum is good for (STEADY, a CHANGE now and then, an ENDING) or by how much it moves. The heart shows your favourites. SHOW ALL clears every filter.",
            "click the heart on a card you like.");
        put(in(picker.timeArea()).expanded(3, 2), "MATH ROCK? A WALTZ?",
            "TIME filters by time signature. MY BAR: everything that fits your song. 7/8: strums written in 7/8. ODD TIMES: everything in 5, 7 or 9. In a 4/4 song such a strum runs across the bars, so it lands somewhere else in every bar. Or put the whole song in its time with one click.",
            "ODD TIMES, then a few cards.");
        put(in({ 6, 127, picker.getWidth() - 12, picker.getHeight() - 163 }), "THE PATTERNS",
            "Every picture is one pattern. Arrows: a stroke down or up the strings, a longer one is louder. On keys: the right hand above, the left hand below. A click chooses a pattern and plays it, rest the mouse on it and it gets big.",
            "PLAY first, then click through the patterns: they change while it plays.");
        put(in({ 6, picker.getHeight() - 36, picker.getWidth() - 12, 32 }), "TOO CHOPPED?",
            "LENGTH makes short strokes longer, for every pattern at once. Move it while a pattern plays, until it sounds right on your synth.");
        put(in({ picker.getWidth() - 304, 4, 204, 34 }), "NO PREFERENCE?", "Hands the choice back to PNORDE: it picks what suits your genre and your player.");
        put(in({ picker.getWidth() - 100, 4, 94, 34 }), "DONE", "Back to the cards. Your choice is already in the song.");
    }
    else if (page == strumPage && !strumsOn)
    {
        put(cardsArea().toNearestInt().expanded(3, 2), "ONE CARD FOR EVERY CHORD",
            "Your chords are BLOCK chords now: all notes together, held until the next chord. That is a good way to find chords. A click on a card opens the strums you could choose for it.");
        put(blockPanel().toNearestInt().expanded(3, 2), "WANT IT TO MOVE?",
            "Switch the strums on, and every chord gets one that suits your genre and your player. Switch them off again whenever you like, your choices are kept.",
            "SWITCH ON STRUM PATTERNS, then PLAY.");
        put(panelBounds(0).expanded(3, 2), "METER and SWING",
            "How many beats a bar has: most songs are in 4/4, a waltz is in 3/4. SWING is for the melody now, and for your strums as soon as you switch them on.");
        put(viewButtons[0].getBounds().getUnion(viewButtons[sheetView].getBounds()).expanded(4, 2), "FOUR WAYS TO LOOK", "STROKES shows when something sounds, TAB which notes, SHAPES how to hold the chord, SHEET the same as sheet music.");
    }
    else if (page == strumPage)
    {
        put(cardsArea().toNearestInt().expanded(3, 2), "ONE CARD FOR EVERY CHORD",
            "Your song from left to right, and which strum every chord plays. The same colour is the same strum. Click a card to choose another one, the small triangle plays it. Rest the mouse on a card: its arrows move this chord a half step, a step in your scale or an octave. Drag a card onto another one to copy its strum, or between two to move the chord.",
            "click a card, then a few pictures.");
        if (prog.size() > 0 && inSight(0))
            put(cardLockBox(songCardBounds(0)).toNearestInt().expanded(5, 5), "THE PADLOCK", "Locked: this chord keeps its strum. Unlocked: NEW PERFORMANCE may give it another one. A strum you choose yourself is locked at once.");
        put(viewButtons[0].getBounds().getUnion(viewButtons[sheetView].getBounds()).expanded(4, 2), "FOUR WAYS TO LOOK",
            juce::String("STROKES: when it sounds. Arrows are strokes down or up, dots are single notes. ") + (stringed() ? "TAB: which fret on which string." : "NOTES: which keys, above the right hand, below the left one.") + " SHAPES: how to hold the chord. SHEET: sheet music.",
            "all four.");
        put(juce::Rectangle<int>(624, 109, 274, 32), "NEW PERFORMANCE", "The same chords with other strums that suit your genre, like asking a guitarist for another take. Locked chords keep theirs. The arrows bring an earlier take back.",
            "click it a few times while it plays.");
        put(panelBounds(0).expanded(3, 2), "TIMING",
            "METER: how many beats a bar has. SWING makes it roll. GROOVE makes it lean back or push, DEPTH says how much. In the picture, taller means louder, and the dots show which notes come late. STYLE'S OWN is always a good start.");
        put(panelBounds(1).expanded(3, 2), "THE PLAYER",
            "HUMAN goes from exact, like a machine, to loose, like a person. VARIETY says how often something changes. HANDS are the little habits of a real player.");
        put(panelBounds(2).expanded(3, 2), "THE SOUND",
            "LENGTH says how long a short stroke sounds: left is tight, right is joined up. Too chopped? Move it to the right. BALANCE lets the top note sing.",
            "PLAY, then move LENGTH slowly from left to right.");
        put(strumSwitch.getBounds().expanded(3, 2), "STRUMS ON OR OFF", "On: your chords play strums. Off: BLOCK chords, all notes together, held until the next chord. What you chose here is kept for the next time.");
        wholeSong();
    }
    else if (page == voicesPage)
    {
        const auto roll = rollArea().toNearestInt().withTop(204).expanded(3, 2);
        put({ 25, 203, 228, 30 }, "TWO WAYS TO WORK",
            "WHOLE SONG has ready-made ways through all your chords. THIS CHORD shows every shape of the chord you selected. Both change only which notes are played, never the chords themselves.");
        if (voicesSide == 0)
        {
            const int last = juce::jmax(4, juce::jmin(12, static_cast<int>(ways.size())));
            if (more(voicesPage)) put({ 25, 233, 228, 50 }, "VOICE LEADING", "On: all chords are chosen together, so every voice moves only a short way to its next note. That is why good players sound smooth. The list below sets which kind of voicing to start from.",
                "WHAT IS THIS? It plays you the difference with your own chords.");
            const int top = juce::roundToInt(waysTop()) - 2;
            put(juce::Rectangle<int>(25, top, 228, juce::roundToInt(wayBounds(last - 1).getBottom()) - top + 2), "READY-MADE WAYS",
                "The same chords with other notes. The line under a name shows how smooth it is, the dot how hard it is to play: teal easy, red hard.",
                "PLAY, then click through the list.");
        }
        else
        {
            put(whatIsThis.getBounds().expanded(3, 1), "WHAT IS THIS?", "Voice leading in ten seconds, shown and played with your own chords. Have a look here first.");
            put({ 25, 257, 228, 25 }, "LOWEST NOTE", "Another note at the bottom is called an inversion. It is the same chord in another light, and it often makes the bass move in small steps.");
            put({ 25, 282, 228, 26 }, "LOWER and HIGHER", "The next shape down: darker, fuller. The next one up: brighter, lighter. This is what players do when they climb up the neck or the keys.");
            put(shapesArea().toNearestInt().withWidth(224).expanded(3, 2).withBottom(556), "EVERY SHAPE",
                "All the ways to play this chord. The colour on the left shows how well it joins its neighbours: teal is smooth, amber is fine, red is a jump. A click plays it and puts it in your song.",
                "rest the mouse on one to see the fingers.");
            put({ 25, 554, 228, 28 }, "LET THE OTHERS FOLLOW", "Found a shape you love? This fits all the other chords to it, so the whole song flows again.");
        }
        put(roll, "THE VOICES",
            "Every dot is a note, every column a chord. A thick teal line: the note stays. A thin line: one step. A red line: a jump. Few red lines sound smooth, a jump now and then gets attention.",
            "drag a dot up or down. Pull it onto the next chord: the note slides there.");
        if (stringed()) put({ 731, 203, 166, 408 }, "UNDER YOUR FINGERS", "The grips of this chord and the next one, and how the strings are tuned. Rest the mouse on a grip and it gets big.");
        else put({ 259, 502, 638, 110 }, "UNDER YOUR FINGERS", "This chord and the next one on the keys, with the fingers. Rest the mouse on it and it gets big.");
        if (voicesSide == 0 && more(voicesPage)) put({ 25, 553, 228, 60 }, "ROPES", "A rope makes a note glide into the next chord. SLIDE STEPS ties one wherever a voice moves by a small step, CUT ROPES takes them off. LET PNORDE forgets the notes you chose yourself.");
    }
    else if (page == melodyPage)
    {
        const bool low = bassNow(); const int up = tuneLift();
        put({ 25, 203, 247, 32 }, "MELODY OR BASS LINE", "A tune above your chords, or a low line under them. Both go into the same lanes, SEQ and PITCH. For both at once, put PNORDE on two tracks.",
            "switch between them. Your lanes stay as they are until you press APPLY.");
        put({ 325, 203, 320, 32 }, "CHORDS ONLY, BOTH, MELODY ONLY",
            "BOTH: your chords play in the CHORD lane, the line in SEQ and PITCH. With CHORDS ONLY you see a line you could have, and one click takes it.",
            "BOTH, then PLAY.");
        put({ 731, 203, 166, 32 }, low ? "NEW BASS LINE" : "NEW MELODY", "Another one on the same chords, with the same settings. Your chords stay as they are.", "a few times. UNDO brings the one you liked back.");
        if (low) put(tuneArea().toNearestInt().expanded(3, 2), "THE BASS LINE UNDER YOUR CHORDS",
            "Every block is a note. Coral is the root of the chord: it says where you are. The others fill the gaps, or lead into the next chord.", "rest the mouse on a note, then click it.");
        else put(tuneArea().toNearestInt().expanded(3, 2), "THE MELODY OVER YOUR CHORDS",
            "The thick lines are the top notes of your chords, the blocks above them are the melody. The colour says what a note is in its chord: coral the root, amber the third, teal the fifth, lavender the seventh, pink and green the dreamy ones. A curved arrow: the note hangs over from the chord before, clashes for a moment, and steps down.",
            "rest the mouse on a note, then click it.");
        if (followButtons[0].isVisible()) put(followButtons[0].getBounds().getUnion(followButtons[1].getBounds()).expanded(3, 2).withTrimmedLeft(-55), "WHICH CHORDS IT FOLLOWS", "THIS WINDOW: the chords in the row above. MY CHORD LANE: the chords that are in your lane now. They stay as they are and play along, and APPLY writes only the line.");
        put(fitGenre.getBounds().expanded(3, 2), "FIT TO GENRE", "Plays the line the way your GENRE does: short, long and ringing notes, soft ghost notes, and rolls for a RATCHET lane if you added one.");
        if (low)
        {
            put({ 25, 490 - up, 872, 34 }, "HOW IT MOVES", "HOW MANY notes, HOW LONG they sound, and how often the last one LEADS INTO the next chord. The middle is the idea as it was written.");
            put({ 25, 537 - up, 872, 40 }, "SIX IDEAS", "ROOTS is calm, ROOT + FIFTH steady, OCTAVES bouncy. WALKING has a note on every beat. LIKE THE STRUM plays with your chords. MORE IDEAS has all of them.", "click through them while PLAY runs.");
            put({ 25, 581, 372, 32 }, "HOW LOW", "E for a bass guitar with four strings, B for one with five, SYNTH for keys.");
        }
        else
        {
            put({ 25, 490 - up, 872, 34 }, "HOW IT SINGS",
                "CHORD NOTES: to the right it is calm and clear, to the left freer. TENSION: how often a note hangs over, clashes, and resolves. HOW MANY NOTES: from long ones to a running line.",
                "TENSION all the way up, then PLAY.");
            put({ 25, 537 - up, 872, 40 }, "THE COLOUR", "Which notes of the chord it likes on the strong beats. SWEET is easy to sing, OPEN wide, STRONG sure of itself. DREAMY and FLOATING hang above the chord. FREE has no favourites.", "SWEET, then DREAMY, with PLAY running.");
            put({ 25, 581, 500, 32 }, "HOW IT MOVES", "In small STEPS, in BIG LEAPS, or A MIX. SHAPE is the curve of the whole tune.");
        }
        if (more(melodyPage)) put({ 25, 547, 872, 32 }, "THE FINER CONTROLS", low ? "An octave up, so that small speakers can play it." : "SIXTHS or THIRDS above the chord, how high it lies, how far it goes up and down, and how often it repeats itself.");
        put({ 609, 581, 154, 32 }, "LEARN TO PLAY IT", "Shows this line on your instrument: string, fret and finger, moving while it plays.");
        moreTools_();
    }
    else if (myStrum())
    {
        put({ 25, 203, 747, 30 }, "YOUR STRUM", "How to play the strums of your own song. YOUR SONG shows its chords, and the other topics are examples in your key.");
        if (shownStrum.moments.empty())
        {
            if (strumLessonOn.isVisible()) put(strumLessonOn.getBounds().expanded(3, 2), "STRUMS ON", "Your chords are BLOCK chords now: all notes together, held until the next chord. Switch the strums on, and here you see how to play them.");
        }
        else
        {
            put({ 25, 236, 206, juce::jlimit(48, 340, 6 + 48 * static_cast<int>(strumRows().size())) }, "THE STRUMS OF YOUR SONG", "Every strum your chords play. Click one to learn it. Click a chord in the strip above, and you see it on that chord.");
            put(strumStage().toNearestInt().expanded(3, 2), "WATCH THE HAND", shownStrum.chord.stringed()
                ? (shownStrum.fingers ? "The strings as you look down on them, the thick one on top. Thumb and fingers wait on their strings. A filled one plucks now."
                                      : "The strings as you look down on them, the thick one on top. A filled pick strikes the strings. A hollow one only moves back: the hand never stops, and that keeps you in time.")
                : "The keys go down when you play them. The numbers are your fingers: 1 is the thumb, 5 the little finger. Amber is the left hand, teal the right hand.", "HEAR IT.");
            put(strumLine().toNearestInt().expanded(3, 2), "COUNT ALONG", "Say it aloud while you play. The numbers are the beats, the & is halfway between them. A long arrow is loud, a short one soft. Click a box to see and hear only that stroke.");
            put({ 25, 581, 657, 32 }, "SLOW FIRST", "PRACTICE counts you in, starts at half speed and gets faster every round. STEADY SPEED skips the slow start. WHOLE SONG practises all your chords, not only this strum. KEEP KEYS STILL (or KEEP NECK STILL) holds the picture in one place, with room for every chord. HEAR IT repeats at one speed.");
            put(learnOn.getBounds().expanded(3, 3), "ON WHICH INSTRUMENT?", "The same strum on guitar, piano, ukulele, banjo, mandolin or oud.");
        }
    }
    else if (myLine())
    {
        put({ 25, 203, 747, 30 }, "YOUR LINE", "How to play your melody or your bass line, note by note. It moves in time with the music.");
        if (shownLine.size() == 0) { if (lineMake.isVisible()) put(lineMake.getBounds().expanded(3, 2), "NO LINE YET", "This takes you to page 4, where you can make one. Or draw notes in SEQ and PITCH: they show up here, too."); }
        else
        {
            put(lineOn.getBounds().expanded(3, 2), "ON WHICH INSTRUMENT?", "Bass guitar, guitar, ukulele, keys and more. The fingers change with it.");
            put({ 25, 262, 872, 166 }, "WHERE YOUR FINGERS GO", shownLine.keys() ? "The bright key is the note you play now, the dashed ring is the next one. The number is your finger: 1 is the thumb, 5 the little finger."
                                                                                   : "The bright dot is the note you play now, the dashed ring is the next one. The number is your finger: 1 is the first finger, 4 the little one. A dot beside the neck is an open string.", "HEAR IT, and watch.");
            put({ 25, 428, 872, 114 }, "TWO BARS AT A TIME", shownLine.keys() || PnordeSheetMusic::on() ? "The same line as notes. The arrows turn the page. SHEET MUSIC, at the top, changes between notes and TAB." : "The same line as TAB: every line is a string, the number is the fret. The arrows turn the page. SHEET MUSIC, at the top, shows it as notes.", "click a note.");
            put({ 25, 543, 872, 30 }, "SLOW FIRST", "Choose a piece: this bar, the step from one chord to the next, or everything. PRACTICE counts you in at half speed and gets faster every round. Click a speed to begin there. STEADY SPEED stays at it until it feels easy.");
            put({ 25, 575, 872, 34 }, "HOW YOU LIKE IT", "With your chords or without, with a CLICK or without. PLAY, below, plays your whole song, and the picture follows. " + juce::String(shownLine.keys() ? "OCTAVE DOWN puts a high melody where it is easier to reach." : "Your tuning, and how your hand moves. COPY TAB puts it on the clipboard as text."));
        }
    }
    else if (myDrill())
    {
        put({ 25, 203, 747, 30 }, "PRACTICE", "Play along with your own song, chord by chord. It works with BLOCK chords and with strums.");
        if (!drillShapes.empty())
        {
            put(nowBox().toNearestInt().expanded(3, 2), "PLAY THIS NOW", PnordeChordDiagram::isStringed(learnInstrument()) ? "The chord of this moment. The numbers in the dots are your fingers: 1 is the first finger, 4 the little one."
                                                                                                                         : "The chord of this moment. The numbers are your fingers: 1 is the thumb, 5 the little finger.", "START.");
            put(nextBox().toNearestInt().expanded(3, 2), "GET READY FOR THIS", "The chord that comes next, and in how many beats. Its frame lights up on the last beat before the change.");
            put(beatLine().toNearestInt().expanded(3, 2), "COUNT ALONG", "The beats of this chord. The last box is the next chord.");
            put({ 25, 547, 334, 32 }, "MAKE IT EASIER", "ONLY THIS CHANGE repeats one chord and the next one. JUST THE CHORDS leaves out the strum. CLICK ticks on every beat. You only see the buttons that do something for this song.", "click a chord in the strip above.");
            put({ 25, 581, 457, 32 }, "SLOW FIRST", "START counts you in, starts at half speed and gets faster every round. STEADY SPEED skips the slow start. KEEP KEYS STILL (or KEEP NECK STILL) holds the picture in one place.");
            put(learnOn.getBounds().expanded(3, 3), "ON WHICH INSTRUMENT?", "The same chords on guitar, piano, ukulele, banjo, mandolin or oud.");
        }
    }
    else if (mySong())
    {
        put({ 25, 203, 747, 30 }, "YOUR SONG AND EXAMPLES", "YOUR SONG shows the chords you have. PRACTICE lets you play along with them, YOUR STRUM and YOUR LINE show how to play. The other topics are examples in your key, from the notes of your scale to endings and loops. You do not have to read them in order.");
        put({ 25, 236, 206, 376 }, "ONE CHANGE AT A TIME", "Every line is one step of your song, from one chord to the next. The dot says how smooth it is for the hands: teal smooth, amber fine, red a jump.", "click through them from top to bottom.");
        put({ 238, 233, 660, 216 }, "THE TWO CHORDS", "Exactly the notes and shapes that PNORDE plays. Click one to hear it, HEAR IT plays both.");
        put({ 238, 450, 660, 130 }, "WHY IT WORKS", "What the two chords do in your key, how the root moves, which notes stay, and which ones resolve. The numbers in brackets are a note's place in its chord: 1 is the root, 3 the third, b7 the flat seventh.");
    }
    else
    {
        put({ 25, 203, 747, 30 }, "YOUR SONG AND EXAMPLES", "YOUR SONG shows the chords you have. These topics are examples in your key, from the notes of your scale to endings, loops, borrowed chords and tension. You do not have to read them in order.");
        put({ 25, 236, 206, 376 }, "THE IDEAS", "One idea on every line. Click it and its chords appear on the right, in your own key.");
        put({ 238, 233, 660, 346 }, "SEE IT, HEAR IT", "How it looks on the instrument. A click plays one chord. Rest the mouse on it and it gets big. Drag it up and it is in your song.");
        put({ 238, 581, 430, 32 }, "KEEP IT", "HEAR IT plays the whole idea. ADD TO MY CHORDS adds it after yours. START WITH THESE begins a new song with it, and UNDO brings the old one back.");
        put(learnOn.getBounds().expanded(3, 3), "ON WHICH INSTRUMENT?", "See and hear every idea on guitar, piano, ukulele, banjo, mandolin or oud.");
    }
    put({ 152, 619, 198, 34 }, "PLAY",
        "Hear it now, even while your DAW is stopped. STRUM on: your chords play strum patterns. STRUM off: BLOCK chords, held until the next one. APPLY and DRAG CHORDS do the same. HEAR, on the left, lets a chord sound when you click it.",
        page == strumPage ? "" : "PLAY, then click a block: it goes on from there.");
    put({ 350, 619, 548, 34 }, "INTO YOUR SONG",
        "Your lanes stay as they are until you press APPLY: it writes chords and strum into them, and one UNDO takes it back. LIVE, on the left, writes every change at once. Or drag DRAG CHORDS onto a track of your DAW and you have a MIDI clip.");
    return list;
}
