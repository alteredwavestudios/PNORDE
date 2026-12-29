// v0.16.0 BLOCK FIRST: new songs play held BLOCK chords until STRUM PATTERNS are switched on; every older
// song keeps its strums; LEARN shows how to play a strum.
//   (no arguments)        every check, one after the other
//   --only a|b|c|d        one group, to run them side by side
//                         a BLOCK chords: PLAY, DRAG and the song after APPLY are the same,
//                         b older songs and saving, FROM LANE, UNDO, c the switch and the pages, d YOUR STRUM
//   --part n of           group a and d: only every n-th genre / pattern
//   --pictures <folder>   draws the new pages
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <algorithm>
#include <map>
#include <set>
#include <vector>

using P = PolyrhythmMIDIProcessor;
using W = PnordeComposerPanel;

// ---- what comes out ---------------------------------------------------------------------------------------
struct Heard { double on = 0.0, off = 0.0; int note = 0, velocity = 0; };
struct Collector
{
    std::vector<Heard> notes; std::map<int, Heard> open;
    void add(double at, bool on, int note, int velocity)
    {
        if (const auto it = open.find(note); it != open.end()) { it->second.off = at; notes.push_back(it->second); open.erase(it); }
        if (on && velocity > 0) open[note] = { at, 0.0, note, velocity };
    }
    std::vector<Heard> done(double end)
    {
        for (auto& [n, h] : open) { h.off = end; notes.push_back(h); } open.clear();
        std::sort(notes.begin(), notes.end(), [](const Heard& a, const Heard& b) { return a.note != b.note ? a.note < b.note : a.on < b.on; }); return notes;
    }
};
static std::vector<Heard> fromTape(const PnordeHearLoop::Loop& tape) { Collector c; for (const auto& e : tape.events) if (e.code < 128) c.add(e.beat, e.on, e.code, e.value); return c.done(tape.length); }
// The lanes, played by the DAW from bar 1.
static std::vector<Heard> fromSong(Rig& r, double beats, double bpm = 120.0)
{
    juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; const double each = 0.01 * bpm / 60.0;
    r.head.info.setBpm(bpm); r.head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); r.p.requestSequenceReset();
    for (int b = 0; b < 4; ++b) { midi.clear(); r.head.info.setIsPlaying(false); r.head.info.setPpqPosition(0.0); r.p.processBlock(audio, midi); }
    Collector all;
    for (int b = 0; b < juce::roundToInt(beats / each); ++b)
    {
        midi.clear(); r.head.info.setIsPlaying(true); r.head.info.setPpqPosition(b * each); r.p.processBlock(audio, midi);
        for (const auto m : midi) if (const auto e = m.getMessage(); e.isNoteOnOrOff()) all.add(b * each + m.samplePosition / 480.0 * each, e.isNoteOn(), e.getNoteNumber(), e.isNoteOn() ? e.getVelocity() : 0);
    }
    midi.clear(); r.head.info.setIsPlaying(false); r.p.processBlock(audio, midi);
    return all.done(beats);
}
static void same(const std::vector<Heard>& a, const std::vector<Heard>& b, const std::string& name, double allowed, double allowedOff)
{
    CHECK(a.size() == b.size(), name << ": " << a.size() << " notes and " << b.size()); if (a.size() != b.size()) return;
    for (size_t i = 0; i < a.size(); ++i)
        CHECK(a[i].note == b[i].note && std::abs(a[i].on - b[i].on) < allowed && std::abs(a[i].off - b[i].off) < allowedOff,
              name << ": note " << a[i].note << " " << a[i].on << ".." << a[i].off << " and note " << b[i].note << " " << b[i].on << ".." << b[i].off);
}
static juce::MemoryBlock saved(P& p) { juce::MemoryBlock b; p.getStateInformation(b); return b; }
static juce::String key(const juce::String& memory, const juce::String& name)
{ for (const auto& line : juce::StringArray::fromLines(memory)) if (line.startsWith(name + "=")) return line.substring(name.length() + 1); return "-"; }
static std::string cells(const P& p, int n) { std::string s; for (int i = 0; i < n; ++i) s += std::to_string(p.getStrumStep(i)) + " "; return s; }

// Long chords, short chords, the same chord twice in a row.
static const char* const blockLists[] {
    "0,0,0,0,-1,8,,;5,0,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,2,,;9,1,0,0,-1,2,,;0,0,0,0,-1,12,,",
    "9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,",
    "0,0,0,0,-1,1,,;5,0,0,0,-1,1,,;5,0,0,0,-1,1,,;7,0,0,0,-1,5,,;2,1,0,0,-1,3,," };

// ---- a: BLOCK chords are struck once and held ---------------------------------------------------------------
static void blocksHold(int part, int parts)
{
    int songs = 0; size_t notes = 0;
    for (int genre = part; genre < PnordeBand::genreCount; genre += parts)
        for (int turn = 0; turn < 4; ++turn)
        {
            const int meter = turn == 2 ? 1 : turn == 3 ? 1 + genre % (PnordeMeter::count - 1) : 0, mode = turn % 2 ? int(PnordeBand::chordsAndMelody) : int(PnordeBand::chordsOnly);
            Composer c("v=1\nseed=" + juce::String(genre * 31 + 5) + "\ngenre=" + juce::String(genre + 1) + "\nperformer=1\nmode=" + juce::String(mode + 1) + "\nkey=1\nscale=2\nhuman=60\nstrums=0\nmeter=" + juce::String(meter + 1)
                       + "\nblocks=" + blockLists[turn == 3 ? 2 : (genre + turn) % 3]);
            auto& w = c.panel(); const auto& r = w.preview(); const auto name = std::string(PnordeBand::genreName(genre)) + " in " + PnordeMeter::get(meter).name + (mode == PnordeBand::chordsOnly ? "" : ", with a melody");
            CHECK(r.valid && !w.strumsOn && !r.strums && r.meter == meter, name << ": BLOCK"); if (!r.valid) continue;
            CHECK(!r.pedal && r.humanise == 0 && r.grooveDepth == 0, name << ": exactly together");
            // the truth, worked out from the blocks alone: every chord starts once, with all its notes, and rings until the next
            const double unit = w.quarters(); std::vector<Heard> want;
            for (int i = 0; i < w.prog.size(); ++i)
                for (int v = 0; v < w.voices[size_t(i)].count; ++v) want.push_back({ w.prog.startOf(i) * unit, (w.prog.startOf(i) + w.prog.blocks[size_t(i)].beats) * unit, w.voices[size_t(i)].notes[size_t(v)], 0 });
            const double end = PnordeMidiExport::slotBeatsOf(r) * double(r.chords.size());
            if (const double last = w.prog.beats() * unit; end > last + 1.0e-6) for (auto& h : want) if (h.off > last - 1.0e-6) h.off = end;      // the last chord fills its bar
            std::sort(want.begin(), want.end(), [](const Heard& a, const Heard& b) { return a.note != b.note ? a.note < b.note : a.on < b.on; });
            const auto chordTape = PnordeMidiExport::hearLoop(r, 120.0, w.hands(), true, false); const auto played = fromTape(chordTape);
            if (!w.prog.empty() && w.prog.beats() * unit <= end + 1.0e-6) same(want, played, name + ": PLAY", 0.002, 0.45);
            CHECK(PnordeMidiExport::renderChords(r).size() == played.size(), name << ": DRAG CHORDS");
            // after APPLY, on both clocks of the engine
            c.press("APPLY"); pump(10);
            if (mode == PnordeBand::chordsAndMelody) for (int s = 0; s < 128; ++s) c.r.p.setStepEnabled(s, false);
            const auto song = fromSong(c.r, end); same(played, song, name + ": the song", 0.012, 0.45); ++songs; notes += song.size();
            CHECK(c.r.p.strumInUse(), name << ": the STRUM lane holds the chords");
            int strikes = 0; const int steps = int(r.chords.size()) * r.stepsPerSlot; for (int s = 0; s < std::min(steps, 128); ++s) { const int cell = c.r.p.getStrumStep(s); CHECK(cell == 0 || cell == PnordeBand::blockStrike, name << ": step " << s << " = " << cell); strikes += cell != 0; }
            if (steps <= 128) CHECK(strikes == w.prog.size() || w.prog.size() > int(r.chords.size()), name << ": " << strikes << " strikes for " << w.prog.size() << " chords");
        }
    if (part == 0)
    {   // why the first step of a BLOCK chord says STRIKE: a lane without one counts as empty, and then SEQ strikes a long chord again on every step (as in every version before)
        Composer c("v=1\nseed=5\ngenre=11\nperformer=10\nkey=1\nscale=2\nstrums=0\nblocks=0,0,0,0,-1,8,,;5,0,0,0,-1,8,,"); c.press("APPLY"); pump(10); const auto held = fromSong(c.r, 16.0).size();
        for (int s = 0; s < 128; ++s) c.r.p.setStrumStep(s, 0);
        const auto again = fromSong(c.r, 16.0).size(); CHECK(again == 2 * held, "a plain lane: " << again << " notes, BLOCK: " << held);
    }
    std::cout << songs << " songs, " << notes << " BLOCK notes: PLAY, DRAG and the song are the same\n";
}

// ---- b: nothing of an older song is lost ------------------------------------------------------------------------
static const char* const oldSongs[] {
    "v=1\nseed=5\ngenre=4\nperformer=2\nkey=10\nscale=4\nselected=0\nviews=15\nwithRhythm=1\nblocks=9,4,2,0,-1,4,,;9,2,0,0,-1,4,,;2,4,2,0,-1,4,,;7,2,2,0,-1,4,,;4,2,2,0,-1,4,,",
    "v=1\nseed=77\ngenre=8\nperformer=2\nkey=5\nscale=2\nwithRhythm=0\nrhythm0=20\ntaken1=31\nmine=0\nblocks=4,0,0,0,-1,8,,;9,0,0,0,-1,4,,;11,2,0,0,-1,4,,",
    "v=1\ngenre=11\nperformer=10\nkey=1\nscale=3\npage=1\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,",
    "v=1\nseed=9\ngenre=2\nmode=2\nkey=3\nscale=2\nprogression=5\nbars=3" };      // from before v0.12.0: no blocks at all
static void olderSongs()
{
    for (const char* memory : oldSongs)
    {
        Rig r; r.p.setCompositionMemory(memory); const auto before = r.all(); r.editor->showBandPanel(); pump(30);
        auto& w = *dynamic_cast<W*>(r.panelWith("APPLY"));
        CHECK(w.strumsOn && w.strumToggle.getToggleState() && w.preview().valid && w.preview().strums, "an older song has its strums");
        CHECK(r.all() == before && r.p.getCompositionMemory() == memory, "opening writes nothing");
        // exactly what the generator made before v0.16.0: it does not know the new wish
        auto o = w.options; CHECK(o.strums, "asked with strums"); int moving = 0;
        for (const auto& c : w.preview().chords) moving += PnordeStrum::patternOf(c.strumPacked) != 0; CHECK(moving > 0, "strums that move: " << moving);
        const auto text = w.memory(); CHECK(key(text, "strums") == "-" && key(text, "withRhythm") == "1", "saved as before: " << key(text, "strums") << " " << key(text, "withRhythm"));
        const auto number = w.songNumber(); const auto cellsBefore = [&] { std::string s; for (const auto& c : w.preview().chords) s += std::to_string(c.strumPacked) + "/" + std::to_string(c.role) + " "; return s; };
        const auto strums = cellsBefore(); const auto shape = w.preview();
        // off and on again: the same song, to the last number
        w.setPage(W::strumPage); w.switchStrums(false); CHECK(!w.strumsOn && cellsBefore() != strums && w.songNumber() != number && key(w.memory(), "strums") == "0" && key(w.memory(), "withRhythm") == "0", "BLOCK");
        CHECK(w.preview().mainPattern == shape.mainPattern && w.preview().variationPattern == shape.variationPattern && w.preview().fillPattern == shape.fillPattern, "what would suit stays the same");
        for (size_t i = 0; i < shape.chords.size(); ++i) CHECK(w.preview().chords[i].notes == shape.chords[i].notes && w.preview().slotVelocity == shape.slotVelocity, "the notes stay");
        w.switchStrums(true); CHECK(cellsBefore() == strums && w.songNumber() == number, "and back");
        w.goBack(); CHECK(!w.strumsOn && !w.strumToggle.getToggleState(), "UNDO: off"); w.goBack(); CHECK(w.strumsOn && w.strumToggle.getToggleState() && cellsBefore() == strums && w.songNumber() == number, "UNDO: on");
        w.goForward(); CHECK(!w.strumsOn, "REDO: off"); w.goBack();
        // in the lanes, saved, opened again
        r.press("APPLY", "APPLY"); pump(20); const auto lanes = cells(r.p, 128); CHECK(w.written == W::inLanes, "in the lanes");
        Rig other; const auto state = saved(r.p); other.p.setStateInformation(state.getData(), int(state.getSize())); CHECK(cells(other.p, 128) == lanes, "saved");
        other.editor->showBandPanel(); pump(30); auto& again = *dynamic_cast<W*>(other.panelWith("APPLY")); CHECK(again.strumsOn && again.songNumber() == number && again.written == W::inLanes && cells(other.p, 128) == lanes, "opened again");
        // BLOCK, in the lanes, saved, opened again; UNDO in the main window brings the strums back
        w.switchStrums(false); r.press("APPLY", "APPLY"); pump(20); const auto plain = cells(r.p, 128); CHECK(plain != lanes, "BLOCK in the lanes");
        Rig third; const auto second = saved(r.p); third.p.setStateInformation(second.getData(), int(second.getSize())); third.editor->showBandPanel(); pump(30);
        auto& blocks = *dynamic_cast<W*>(third.panelWith("APPLY")); CHECK(!blocks.strumsOn && blocks.written == W::inLanes && cells(third.p, 128) == plain, "BLOCK is saved with the song");
        r.editor->dismissContainedPanel(); r.editor->undoEdit(); pump(30); CHECK(cells(r.p, 128) == lanes, "UNDO in the main window");
    }
    {   // a new instance: BLOCK, and nothing is written by looking around
        Rig r; const auto before = r.all(); const auto empty = cells(r.p, 128); r.editor->showBandPanel(); pump(30); auto& w = *dynamic_cast<W*>(r.panelWith("APPLY"));
        CHECK(!w.strumsOn && w.preview().valid && !w.preview().strums, "a new song starts with BLOCK chords");
        for (int page = 0; page < W::pageCount; ++page) { w.setPage(page); pump(5); CHECK(!w.strumsOn, "visiting page " << page << " switches nothing on"); }
        CHECK(r.all() == before && cells(r.p, 128) == empty, "looking writes nothing");
        w.setPage(W::chordsPage); r.press("GENERATE", "APPLY"); pump(10); CHECK(!w.strumsOn, "GENERATE keeps BLOCK"); w.switchStrums(true); r.press("GENERATE", "APPLY"); pump(10); CHECK(w.strumsOn, "GENERATE keeps the strums");
    }
    {   // strums set by hand in the STRUM lane: opening COMPOSITION does not touch them, FROM LANE brings them along
        Rig r; const int hand[4] { 20, 31, 0, 45 };
        r.p.setChordLaneShown(true); r.p.setChordLaneLength(4); r.p.setChordLaneDivision(5); r.p.setStrumShown(true); r.p.setStrumLinked(true);
        for (int s = 0; s < 4; ++s) { std::array<int, P::maxChordNotes> n {}; n.fill(-1); for (int i = 0; i < 4; ++i) n[size_t(i)] = 48 + s * 2 + (i * 7) / 2; r.p.setChordNotes(s, n, 4); r.p.setStrumStep(s, PnordeStrum::pack(hand[s], 0)); }
        const auto before = r.all(); const auto lanes = cells(r.p, 128); r.editor->showBandPanel(); pump(30); auto& w = *dynamic_cast<W*>(r.panelWith("APPLY")); CHECK(r.all() == before && cells(r.p, 128) == lanes, "opening leaves them");
        w.takeLane(); pump(10); CHECK(w.prog.size() == 4 && w.strumsOn, "FROM LANE: " << w.prog.size() << " chords, strums " << w.strumsOn);
        for (int i = 0; i < w.prog.size() && i < 4; ++i) CHECK(PnordeBand::ownPattern(w.prog.blocks[size_t(i)].rhythm) == hand[i] && PnordeStrum::patternOf(w.preview().chords[size_t(i)].strumPacked) == hand[i],
                                                              "chord " << i + 1 << " keeps strum " << hand[i] << ": " << w.prog.blocks[size_t(i)].rhythm << " " << PnordeStrum::patternOf(w.preview().chords[size_t(i)].strumPacked));
        CHECK(cells(r.p, 128) == lanes, "nothing is written before APPLY");
        r.p.setStrumShown(false); r.editor->dismissContainedPanel(); r.editor->showBandPanel(); pump(30); auto& plain = *dynamic_cast<W*>(r.panelWith("APPLY")); plain.takeLane(); CHECK(plain.prog.size() == 4 && !plain.strumsOn, "without a STRUM lane: BLOCK");
    }
}

// ---- c: the switch, the pages --------------------------------------------------------------------------------------
static void tidy(W& w, const juce::String& where)
{
    std::vector<juce::Component*> list;
    for (auto* c : w.getChildren()) if (c->isVisible() && c != &w.zoom && c != w.guide.get()) list.push_back(c);
    const auto name = [](juce::Component* c) { auto* b = dynamic_cast<juce::Button*>(c); return b != nullptr ? b->getButtonText() : c->getBounds().toString(); };
    for (size_t i = 0; i < list.size(); ++i)
    {
        CHECK(w.getLocalBounds().contains(list[i]->getBounds()) && !list[i]->getBounds().isEmpty(), where << ": outside: " << name(list[i]));
        for (size_t k = 0; k < i; ++k) CHECK(!list[i]->getBounds().intersects(list[k]->getBounds()), where << ": " << name(list[i]) << " lies on " << name(list[k]));
    }
}
static void checkGuide(PnordeGuide& g, const juce::String& where)
{
    CHECK(g.isVisible() && g.all().size() >= 3, where << ": only " << g.all().size() << " parts"); const auto room = g.getLocalBounds();
    for (int i = 0; i < int(g.all().size()); ++i)
    {
        g.show(i); const auto& s = g.all()[size_t(i)]; const auto shared = g.noteBounds().getIntersection(s.area);
        CHECK(s.title.isNotEmpty() && s.text.length() > 30 && room.contains(s.area) && room.contains(g.noteBounds()) && shared.isEmpty(), where << ", " << s.title << ": " << s.area.toString() << " / " << g.noteBounds().toString());
        CHECK(g.laid.getHeight() + 46 + 50 <= g.noteBounds().getHeight() + 1, where << ", " << s.title << ": the text does not fit");
        for (const char ch : s.text.toStdString() + s.title.toStdString() + s.tryIt.toStdString()) CHECK(static_cast<unsigned char>(ch) < 128, where << ", " << s.title << ": a sign nobody can read");
    }
    g.show(0);
}
static void theSwitch()
{
    Rig r; r.editor->showBandPanel(); pump(30); auto& w = *dynamic_cast<W*>(r.panelWith("APPLY")); w.setMoreTools(0);
    {   // from left to right: CHORDS, VOICES, STRUM, MELODY, LEARN, and the numbers say so
        static const char* order[] { "1  CHORDS", "2  VOICES", "3  STRUM", "4  MELODY", "5  LEARN" }; int x = 0;
        for (int i = 0; i < W::pageCount; ++i) { auto& b = w.tabs[size_t(W::tabOrder[i])]; CHECK(b.getButtonText() == order[i] && b.getX() > x, "tab " << i + 1 << ": " << b.getButtonText()); x = b.getX(); r.press(order[i], "APPLY"); CHECK(w.page == W::tabOrder[i], order[i]); }
        CHECK(W::chordsPage == 0 && W::strumPage == 1 && W::voicesPage == 2 && W::learnPage == 3 && W::melodyPage == 4, "the numbers in saved songs");
    }
    // off: the switch, METER and SWING, and the cards of the chords (v0.18.0; before that three offers)
    r.press("3  STRUM", "APPLY"); pump(10); CHECK(!w.strumsOn && w.strumSwitch.isVisible() && w.meterSelect.isVisible() && w.swing.isVisible(), "the page while BLOCK is on");
    for (juce::Component* c : { static_cast<juce::Component*>(&w.human), static_cast<juce::Component*>(&w.noteLength), static_cast<juce::Component*>(&w.reroll), static_cast<juce::Component*>(&w.takeBack), static_cast<juce::Component*>(&w.moreButton), static_cast<juce::Component*>(&w.grooveSelect) }) CHECK(!c->isVisible(), "hidden while BLOCK is on: " << c->getName());
    tidy(w, "STRUM, off"); r.press("GUIDE", "APPLY"); checkGuide(*w.guide, "STRUM, off"); w.guide->finish();
    const auto number = w.songNumber();
    // the triangle of a card plays the chord, a click opens the list, and neither changes anything
    const auto card = w.songCardBounds(1); int heard = 0; const auto keep = w.onHear; w.onHear = [&](const int*, int count, double) { heard = count; };
    auto at = W::cardHearBox(card).getCentre(); r.click(at.x, at.y, false, "APPLY"); CHECK(heard == w.voices[1].count && w.sounding == W::nothing && !w.strumsOn && w.songNumber() == number, "listening to a BLOCK chord"); w.onHear = keep;
    at = W::cardStrumBox(card).getCentre(); r.click(at.x, at.y, false, "APPLY"); CHECK(w.picker.isVisible() && w.pickBlock == 1 && !w.strumsOn && w.songNumber() == number, "the list of strums, while they are off"); tidy(w, "STRUM, off, list");
    // a click on the card, the button, the switch beside PLAY: all the same
    { const int wanted = w.picker.all[1].pattern; w.picker.onChoose(wanted); CHECK(w.strumOf(1) == wanted && w.isLocked(1) && !w.isLocked(0), "a strum of the list"); w.stopPlaying(); w.closePicker(); } CHECK(w.strumsOn && w.strumToggle.getToggleState() && w.strumSwitch.getButtonText().contains("ON") && w.human.isVisible() && w.reroll.isVisible() && w.grooveSelect.isVisible() && w.feelSelect.isVisible() && w.balance.isVisible() && !w.moreButton.isVisible(), "choosing one switches them on, and the page shows every control");
    tidy(w, "STRUM, on"); r.press("GUIDE", "APPLY"); checkGuide(*w.guide, "STRUM, on"); w.strumSwitch.onClick(); CHECK(!w.strumsOn && w.guideOpen(), "the guide goes along"); checkGuide(*w.guide, "STRUM, off again"); w.guide->finish();
    w.strumToggle.onClick(); CHECK(w.strumsOn && w.strumToggle.getToggleState(), "beside PLAY"); tidy(w, "STRUM, on, beside PLAY");
    w.openPicker(0); CHECK(w.picker.isVisible(), "the list of strums"); w.strumToggle.onClick(); CHECK(!w.strumsOn && !w.picker.isVisible() && w.sounding == W::nothing, "switching off closes it"); tidy(w, "STRUM, off, list closed");
    // PLAY goes on while the switch is used, and plays what APPLY would write
    for (int page = 0; page < W::pageCount; ++page)
    {
        w.setPage(page); pump(5); w.playProgression(); CHECK(w.sounding == W::theSong, "PLAY"); const bool was = w.strumsOn; w.strumToggle.onClick(); CHECK(w.strumsOn != was && w.sounding == W::theSong, "it goes on"); tidy(w, "page " + juce::String(page));
        CHECK(fromTape(w.songTape()).size() == fromTape(PnordeMidiExport::hearLoop(w.preview(), w.tempoNow(), w.hands())).size(), "the same as the result"); w.stopPlaying();
    }
    // the menu of a chord
    if (w.strumsOn) w.switchStrums(false);
    juce::PopupMenu menu; w.addStrumItems(menu, 0, true); int items = 0; for (juce::PopupMenu::MenuItemIterator it(menu); it.next();) ++items; CHECK(items == 2, "two lines while they are off: " << items);
    w.strumItem(W::strumItems + 8, 0); CHECK(w.strumsOn, "and it switches them on");
    // LIVE writes the switch into the lanes at once
    w.live.setToggleState(true, juce::sendNotificationSync); if (w.live.onClick) w.live.onClick(); w.switchStrums(true); w.changed(); pump(400); const auto moving = cells(r.p, 32); w.switchStrums(false); pump(400); CHECK(cells(r.p, 32) != moving, "LIVE"); w.switchStrums(true); pump(400); CHECK(cells(r.p, 32) == moving, "LIVE and back");
}

// ---- d: YOUR STRUM: the picture is what you hear ------------------------------------------------------------------------
static void yourStrum(int part, int parts)
{
    using namespace PnordeChordDiagram;
    Composer c("v=1\nseed=5\ngenre=4\nperformer=2\nkey=1\nscale=2\nhuman=0\nhumanTouched=1\ngrooveDepth=0\ndepthTouched=1\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,");
    auto& w = c.panel(); w.setMoreTools(0); w.setPage(W::learnPage); c.press("YOUR STRUM"); pump(20); CHECK(w.myStrum() && !w.mySong() && !w.shownStrum.moments.empty() && w.lesson == -1, "the topic is open");
    CHECK(w.lessonPlay.isVisible() && w.strumSpeed.isVisible() && w.learnOn.isVisible() && !w.lessonAdd.isVisible() && !w.strumLessonOn.isVisible(), "its controls"); tidy(w, "YOUR STRUM");
    int lessons = 0, strokes = 0, fingers = 0, longest = 0, shaken = 0;
    for (int meter : { 0, 1, 2, 3, 4 })
    {
        if (meter >= PnordeMeter::count) continue;
        w.meterSelect.setSelectedId(meter + 1, juce::sendNotificationSync); pump(5); if (w.preview().meter != meter) { CHECK(false, "meter " << meter); continue; }
        for (int k = part; k < PnordeStrum::libraryCount(); k += parts)
        {
            const int pattern = PnordeStrum::libraryIndex(k); const auto& p = PnordeStrum::pattern(pattern);
            const int on = (k / parts + meter) % instrumentCount; w.learnOn.setSelectedId(on + 1, juce::dontSendNotification);
            w.result.swing = k % 3 == 1 ? 62 : 0; w.result.humanise = 0; w.result.grooveDepth = 0; w.result.feelPreset = 0; w.result.keepFeel = false;
            w.showStrumOf(k % w.prog.size(), PnordeStrum::pack(pattern, 0)); const auto& s = w.shownStrum; const auto name = std::string(p.name) + " in " + PnordeMeter::get(meter).name + " on " + instrumentName(on);
            CHECK(!s.moments.empty() && !s.hits.empty() && s.moments[0].at == 0.0 && s.moments[0].count == "1" && s.moments[0].barStart, name << ": the count starts at 1"); if (s.moments.empty()) continue; ++lessons; longest = std::max(longest, int(s.moments.size())); fingers += s.fingers;
            for (size_t i = 1; i < s.moments.size(); ++i) CHECK(s.moments[i].at > s.moments[i - 1].at && s.moments[i].at < s.total, name << ": in order");
            // the tape, stroke by stroke
            const auto tape = w.strumTape(); CHECK(std::abs(tape.length - std::min(s.total, 8 * PnordeMeter::barBeats(s.meter))) < 1.0e-6, name << ": length " << tape.length << " / " << s.total);
            std::vector<int> struck(s.moments.size(), 0); std::map<int, std::vector<std::pair<double, int>>> order;
            for (const auto& e : tape.events) if (e.on && e.code < 128 && e.value > 0) { const int m = s.at(e.beat + 0.004); ++struck[size_t(m)]; order[m].push_back({ e.beat, e.code }); }
            for (size_t i = 0; i < s.moments.size(); ++i)
            {
                if (s.moments[i].at >= tape.length - 1.0e-6) break;
                const auto* column = s.column(int(i)); const bool drawn = column != nullptr && column->stroke != none && column->stroke != stop;
                CHECK(drawn == (struck[i] > 0), name << ": step " << i << " (" << s.moments[i].count << ") drawn " << drawn << ", heard " << struck[i]); strokes += drawn;
                if (!drawn || struck[i] < 3 || (column->stroke != down && column->stroke != up)) continue;
                const auto& o = order[int(i)]; if (o.back().first - o.front().first < 0.004) continue;
                CHECK((o.back().second > o.front().second) == (w.directionOf(int(i)) > 0), name << ": step " << i << " goes the other way");
            }
            // the hand is where the stroke is, never outside the picture, and a string that is struck shakes
            const auto stage = W::stringStage();
            if (s.fingers) for (int hit : s.hits) for (int t = 0; t < 6; ++t) if (s.column(hit)->stroke != stop && s.column(hit)->fret[size_t(t)] >= 0) { const int f = W::fingersFor(*s.column(hit), on)[size_t(t)]; CHECK(f >= 0 && f < w.handSize(), name << ": string " << t << " of step " << hit << " has no finger"); }
            for (int q = 0; q < 160; ++q)
            {
                const double beat = s.total * q / 160.0;
                if (!s.chord.stringed()) break;
                if (s.fingers) { for (int f = 0; f < 4; ++f) { const auto h = w.fingerAt(f, beat); CHECK(h.y >= stage.getY() + 13.0f && h.y <= stage.getBottom() - 13.0f, name << ": finger " << f); } continue; }
                const auto h = w.pickAt(beat); CHECK(h.y >= stage.getY() + W::pickReach && h.y <= stage.getBottom() - W::pickReach && std::isfinite(h.y), name << ": the pick is at " << h.y);
            }
            if (s.chord.stringed())
                for (int hit : s.hits)
                {
                    const auto* column = s.column(hit); if (column->stroke == stop || column->muted) continue; const auto [low, high] = W::stringsOf(*column); if (low < 0) continue; bool scratch = false;
                    const double at = s.moments[size_t(hit)].at, gap = (hit + 1 < int(s.moments.size()) ? s.moments[size_t(hit) + 1].at : s.total) - at, after = at + std::min(gap * 0.6, 0.02 + (s.fingers ? 0.0 : w.strumBeatOf(W::strokeSeconds))); ++shaken;
                    CHECK(w.shake(w.directionOf(hit) > 0 ? low : high, after, scratch) > 0.05f, name << ": string of step " << hit);
                    if (!s.fingers) { const auto start = w.pickAt(s.moments[size_t(hit)].at + 1.0e-3); CHECK(start.touching && start.direction == w.directionOf(hit), name << ": the pick strikes at step " << hit); }
                }
        }
    }
    CHECK(fingers > 0 && shaken > lessons, "some are plucked with fingers"); std::cout << lessons << " lessons, " << strokes << " strokes: drawn = heard (longest " << longest << " steps, " << fingers << " with fingers)\n";
    if (part > 0) return;
    // the page in use
    Composer d("v=1\nseed=5\ngenre=4\nperformer=2\nkey=10\nscale=4\nselected=0\ncomplexity=80\nblocks=9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,");
    auto& v = d.panel(); v.setMoreTools(0); d.press("5  LEARN"); CHECK(v.mySong(), "LEARN opens with YOUR SONG"); d.press("YOUR STRUM"); pump(10);
    d.press("GUIDE"); checkGuide(*v.guide, "YOUR STRUM"); v.guide->finish();
    const auto rows = v.strumRows(); CHECK(rows.size() >= 2 && rows[0].role == 0, "the strums of the song: " << rows.size());
    for (int i = 0; i < int(rows.size()); ++i) { const auto spot = W::strumRowBounds(i).getCentre(); d.click(spot); CHECK(PnordeStrum::patternOf(v.shownStrum.packed) == PnordeStrum::patternOf(rows[size_t(i)].packed) && v.strumOfBlock(v.selected, PnordeStrum::patternOf(rows[size_t(i)].packed)) >= 0, "row " << i + 1 << " opens its strum on a chord that plays it"); }
    v.select(2); CHECK(v.shownStrum.block == 2, "a click on a chord shows that chord");
    for (const char* tab : { "LOOPS", "YOUR SONG", "YOUR STRUM" }) { d.press(tab); tidy(v, tab); } CHECK(v.myStrum(), "back");
    d.click(v.strumCellBounds(v.shownStrum.hits.back()).getCentre()); CHECK(v.strumStep == v.shownStrum.hits.back() && v.sounding == W::nothing, "a click on a stroke");
    // HEAR IT at every speed: what is lit is what sounds
    juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; auto& p = d.r.p; auto& info = d.r.head.info; info.setIsPlaying(false); info.setBpm(120.0); info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
    const auto block = [&] { midi.clear(); p.processBlock(audio, midi); };
    for (int speed : { 1, 2, 3 })
    {
        v.strumSpeed.setSelectedId(speed, juce::sendNotificationSync); block(); block(); d.press("HEAR IT"); CHECK(v.sounding == W::aRhythm && v.lessonPlay.getButtonText() == "STOP", "HEAR IT, speed " << speed);
        const double factor = speed == 1 ? 0.5 : speed == 2 ? 0.75 : 1.0; double beat = 0.0; int wrong = 0, seen = 0;
        for (int b = 0; b < 300; ++b) { block(); beat += 0.02 * factor; v.followPlaying(); if (v.strumBeat >= 0.0) { ++seen; wrong += std::abs(std::fmod(beat, v.shownStrum.total) - std::fmod(v.strumBeat, v.shownStrum.total)) > 0.03 && std::fmod(beat, v.shownStrum.total) > 0.05 && std::fmod(beat, v.shownStrum.total) < v.shownStrum.total - 0.05; wrong += v.strumStep != v.shownStrum.at(std::fmod(v.strumBeat, v.shownStrum.total)); } }
        CHECK(seen > 280 && wrong == 0, "speed " << speed << ": " << seen << " pictures, " << wrong << " wrong"); d.press("STOP"); CHECK(v.sounding == W::nothing && v.strumBeat < 0.0, "STOP"); block();
    }
    CHECK(d.value("yourStrum") == "1" && d.value("lesson") == "-1", "remembered, and an older PNORDE opens YOUR SONG"); v.strumSpeed.setSelectedId(1, juce::sendNotificationSync); { Composer again(p.getCompositionMemory()); CHECK(again.panel().myStrum() && again.panel().strumSpeed.getSelectedId() == 1, "with its speed"); }
    // PLAY: the lesson goes through the song
    v.select(0); v.playProgression(); std::set<int> chordsSeen; double beat = 0.0; int wrong = 0;
    for (int b = 0; b < 1600; ++b)
    {
        block(); beat += 0.02; v.followPlaying(); if (v.strumBeat < 0.0) continue; const int slot = std::min(int(v.preview().chords.size()) - 1, int(v.strumBeat / PnordeMidiExport::slotBeatsOf(v.preview()) + 1.0e-6));
        chordsSeen.insert(v.shownStrum.block); wrong += v.shownStrum.block != v.slotBlock[size_t(slot)] || v.shownStrum.packed != v.preview().chords[size_t(slot)].strumPacked;
    }
    CHECK(chordsSeen.size() == 8 && wrong == 0, "PLAY shows " << chordsSeen.size() << " chords, " << wrong << " wrong"); v.stopPlaying(); CHECK(v.shownStrum.block == 0, "after STOP the selected chord is back");
    // the song while the lesson plays: another chord, another instrument, strums off, another page
    d.press("HEAR IT"); v.select(3); CHECK(v.sounding == W::aRhythm && v.shownStrum.block == 3, "another chord while it plays"); v.learnOn.setSelectedId(PnordeChordDiagram::piano + 1, juce::sendNotificationSync); CHECK(!v.shownStrum.chord.stringed(), "on the piano"); tidy(v, "YOUR STRUM, piano");
    d.press("GUIDE"); checkGuide(*v.guide, "YOUR STRUM, piano"); v.guide->finish();
    d.press("HEAR IT"); v.switchStrums(false); CHECK(v.shownStrum.moments.empty() && v.sounding == W::nothing && v.strumLessonOn.isVisible() && !v.lessonPlay.isVisible(), "BLOCK: nothing to learn, and a button"); tidy(v, "YOUR STRUM, off");
    d.press("GUIDE"); checkGuide(*v.guide, "YOUR STRUM, off"); v.guide->finish(); v.strumLessonOn.onClick(); CHECK(v.strumsOn && !v.shownStrum.moments.empty(), "switched on"); d.press("HEAR IT"); v.setPage(W::chordsPage); CHECK(v.sounding == W::nothing, "leaving stops it");
    v.setPage(W::learnPage); while (v.prog.size() > 0) { v.edit([&] { v.prog.clear(); }); } pump(10); CHECK(v.shownStrum.moments.empty() && !v.strumLessonOn.isVisible(), "no chords: a hint"); v.playProgression(); tidy(v, "YOUR STRUM, empty");
}

static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    static const char* guitar = "v=1\nseed=5\ngenre=4\nperformer=2\nkey=10\nscale=4\nselected=0\ncomplexity=80\nblocks=9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,";
    static const char* piano = "v=1\nseed=5\ngenre=11\nperformer=10\nkey=1\nscale=3\nselected=0\ncomplexity=70\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,";
    for (int theme : { 0, 5, 11 })
    {
        const auto save = [&](Composer& c, const juce::String& name)
        {
            const auto image = c.r.editor->createComponentSnapshot(c.r.editor->getLocalBounds(), true, 1.0f);
            const auto file = folder.getChildFile(name + "_" + juce::String(theme) + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out);
        };
        {   // a new song
            Composer c({}, theme); auto& w = c.panel(); w.setMoreTools(0); w.setPage(W::strumPage); pump(20); save(c, "strum_off"); c.press("5  LEARN"); c.press("YOUR STRUM"); pump(10); save(c, "learn_off");
            w.setPage(W::strumPage); w.switchStrums(true); pump(20); save(c, "strum_on"); c.press("GUIDE"); w.switchStrums(false); w.guide->show(1); pump(10); save(c, "strum_guide");
        }
        for (bool keys : { false, true })
        {
            Composer c(keys ? piano : guitar, theme); auto& w = c.panel(); w.setMoreTools(0); c.press("5  LEARN"); c.press("YOUR STRUM"); pump(10); const juce::String end = keys ? "_piano" : "_guitar"; save(c, "still" + end);
            const auto moment = [&](double beat, const juce::String& name) { w.strumBeat = beat; w.sounding = W::aRhythm; w.strumStep = w.shownStrum.at(std::fmod(beat, w.shownStrum.total)); save(c, name); w.sounding = W::nothing; w.strumBeat = -1.0; };
            moment(0.10, "play1" + end); moment(1.55, "play2" + end); moment(2.80, "play3" + end);
            if (!keys && theme == 0)
                for (const auto& [name, on] : { std::pair { "FINGER", 0 }, { "FINGER", 2 }, { "FINGER", 3 }, { "STRUM", 4 }, { "STRUM", 5 } })
                {   // plucked with fingers on three instruments, a pick on two
                    w.learnOn.setSelectedId(on == 0 ? PnordeChordDiagram::guitar + 1 : on == 2 ? PnordeChordDiagram::ukulele + 1 : on == 3 ? PnordeChordDiagram::banjo + 1 : on == 4 ? PnordeChordDiagram::mandolin + 1 : PnordeChordDiagram::oud + 1, juce::sendNotificationSync);
                    for (int k = 0; k < PnordeStrum::libraryCount(); ++k)
                    {
                        w.showStrumOf(0, PnordeStrum::pack(PnordeStrum::libraryIndex(k), 0)); if (juce::String(name) == "FINGER" ? !(w.shownStrum.fingers && w.shownStrum.hits.size() > 5) : w.shownStrum.hits.size() < 7) continue;
                        moment(0.30, juce::String(name).toLowerCase() + "_" + PnordeChordDiagram::instrumentName(w.shownStrum.chord.instrument)); break;
                    }
                }
        }
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    juce::String only; int part = 1, parts = 1;
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String(argv[i]) == "--pictures" && i + 1 < argc) { pictures(juce::File(juce::String::fromUTF8(argv[i + 1]))); return failures == 0 ? 0 : 1; }
        if (juce::String(argv[i]) == "--only" && i + 1 < argc) only = argv[++i];
        else if (juce::String(argv[i]) == "--part" && i + 2 < argc) { part = juce::jmax(1, std::atoi(argv[i + 1])); parts = juce::jmax(1, std::atoi(argv[i + 2])); i += 2; }
    }
    const auto wanted = [&](const char* group) { return only.isEmpty() || only == group; };
    if (wanted("a")) blocksHold(part - 1, parts);
    if (wanted("b")) olderSongs();
    if (wanted("c")) theSwitch();
    if (wanted("d")) yourStrum(part - 1, parts);
    if (failures == 0) std::cout << "PASS: v0.16.0 block first\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
