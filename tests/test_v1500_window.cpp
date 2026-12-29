// v0.15.0 in the real window: STOP: RESET / STAY, the MELODY page, YOUR CHORDS, YOUR SONG, MORE TOOLS.
//   (no arguments)        every check, one after the other
//   --only a|b|c|d        one group; the test script runs the groups side by side
//                         a the playheads when the DAW stops, b YOUR CHORDS and GENERATE,
//                         c the MELODY page and both in the lanes, d YOUR SONG and MORE TOOLS
//   --pictures <folder>   draws the new pages
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <algorithm>
#include <map>
#include <set>
#include <vector>

using P = PolyrhythmMIDIProcessor;

static void put(P& p, int step, std::vector<int> notes)
{
    std::array<int, P::maxChordNotes> all {}; all.fill(-1);
    for (size_t i = 0; i < notes.size(); ++i) all[i] = notes[i];
    p.setChordNotes(step, all, int(notes.size()));
}
// Four chords, one beat each, on their own clock. Chord k begins with note 40 + k.
static void fourChords(P& p)
{
    p.setChordLaneShown(true); p.setChordPlayMode(1); p.setChordLaneLength(4); p.setChordLaneDivision(3);
    for (int k = 0; k < 4; ++k) put(p, k, { 40 + k, 60 + k, 70 + k });
    for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, false); p.setPitchCellEnabled(i, true); }
    p.setLaneDivision(0, 3); p.setLaneDivision(1, 3);
}
// A DAW: plays from where its own cursor is, stops, plays again.
struct Daw
{
    Rig& r; double at = 0.0; juce::AudioBuffer<float> audio { 2, 480 }; juce::MidiBuffer midi;
    std::vector<std::pair<double, juce::MidiMessage>> heard;
    explicit Daw(Rig& rig) : r(rig) { r.head.info.setBpm(120.0); r.head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); block(false); }
    void block(bool playing)
    {
        r.head.info.setIsPlaying(playing); r.head.info.setPpqPosition(at); midi.clear(); r.p.processBlock(audio, midi);
        for (const auto m : midi) heard.push_back({ at + m.samplePosition / 480.0 * 0.02, m.getMessage() });
        if (playing) at += 0.02;
    }
    // Which chords start: "0123"
    std::string run(double beats)
    {
        heard.clear(); std::string s;
        for (int k = juce::roundToInt(beats / 0.02); k > 0; --k) block(true);
        for (const auto& [t, m] : heard) if (m.isNoteOn() && m.getNoteNumber() < 44) s += char('0' + m.getNoteNumber() - 40);
        return s;
    }
    void stop() { for (int k = 0; k < 5; ++k) block(false); }
    int ringing() const { std::map<int, int> n; for (const auto& [t, m] : heard) { if (m.isNoteOn()) ++n[m.getNoteNumber()]; else if (m.isNoteOff()) n[m.getNoteNumber()] = 0; } int all = 0; for (auto [k, v] : n) all += v; return all; }
};
static juce::MemoryBlock saved(P& p) { juce::MemoryBlock b; p.getStateInformation(b); return b; }

// ---- a: the DAW stops ------------------------------------------------------------------------------------
static void theDawStops()
{
    {
        Rig r; fourChords(r.p); Daw daw(r);
        CHECK(r.p.getResetOnStop(), "a new PNORDE goes back to the start");
        CHECK(daw.run(2.5) == "012", "two and a half beats"); daw.stop();
        CHECK(daw.ringing() == 0, "nothing hangs"); 
        CHECK(r.p.getChordLaneCurrentStep() == 0 && r.p.getLaneCurrentStep(0) == 0 && r.p.getLaneCurrentStep(1) == 0, "every playhead is back at its first step, also while it is stopped");
        CHECK(daw.run(4.0) == "0123", "and the next play starts at the top, wherever the DAW's cursor is"); daw.stop();
        r.p.setChordLaneStart(2); r.p.setLaneStartStep(0, 5);
        daw.run(1.5); daw.stop();
        CHECK(r.p.getChordLaneCurrentStep() == 2 && r.p.getLaneCurrentStep(0) == 5, "START steps count: " << r.p.getChordLaneCurrentStep() << " " << r.p.getLaneCurrentStep(0));
        CHECK(daw.run(4.0) == "2301", "from the START step");
    }
    {   // STAY = PNORDE before v0.15
        Rig r; fourChords(r.p); r.p.setResetOnStop(false); Daw daw(r);
        CHECK(daw.run(2.0) == "01", "two beats"); daw.stop();
        const auto on = daw.run(4.0); CHECK(on == "2301", "goes on where it was: " << on); daw.stop();
        r.p.requestSequenceReset(); CHECK(daw.run(4.0) == "0123", "RESET works as always");
    }
    {   // PNORDE's own PAUSE is no stop
        Rig r; fourChords(r.p); Daw daw(r);
        daw.run(2.0); r.p.setPlayEnabled(false); for (int k = 0; k < 20; ++k) daw.block(true);
        r.p.setPlayEnabled(true); const auto on = daw.run(4.0); CHECK(on == "2301", "PAUSE keeps the place: " << on);
    }
    {   // A loop in the DAW is no stop either: the cursor jumps back, the lanes go on.
        Rig r; fourChords(r.p); Daw daw(r);
        daw.run(2.0); daw.at = 0.0; const auto on = daw.run(4.0); CHECK(on == "2301", "a loop: " << on);
    }
    {   // The PROGRAM lane: the part you are in starts again, no program is sent by the stop.
        Rig r; fourChords(r.p); r.p.setProgramLaneEnabled(true); r.p.setProgramLaneLength(4); r.p.setProgramLaneDivision(5);      // one bar each
        for (int k = 0; k < 4; ++k) r.p.setProgramLaneValue(k, 0);
        Daw daw(r); daw.run(5.5); const int cell = r.p.getProgramLaneCurrentStep(); daw.stop();
        CHECK(cell == 1 && r.p.getProgramLaneCurrentStep() == 1 && r.p.getProgramLaneProgress() == 0.0f, "the second part, from its beginning: " << cell << " " << r.p.getProgramLaneProgress());
        daw.run(3.9); CHECK(r.p.getProgramLaneCurrentStep() == 1, "one whole bar of it"); daw.run(0.2); CHECK(r.p.getProgramLaneCurrentStep() == 2, "then the third part, on the bar");
    }
    {   // Saved with the song, the same for all programs; an older song has no such line and gets RESET.
        Rig a; a.p.setResetOnStop(false); const auto song = saved(a.p);
        Rig b; b.p.setStateInformation(song.getData(), int(song.getSize())); CHECK(!b.p.getResetOnStop(), "STAY is saved");
        a.p.setResetOnStop(true); const auto other = saved(a.p); b.p.setStateInformation(other.getData(), int(other.getSize())); CHECK(b.p.getResetOnStop(), "RESET is saved");
    }
    {   // The button in the footer, one UNDO step, and the words on it.
        Rig r; pump(60); auto& e = *r.editor;
        CHECK(e.stopButton.isVisible() && e.stopButton.getButtonText() == "STOP: RESET", "in the footer: " << e.stopButton.getButtonText());
        CHECK(!e.stopButton.getBounds().intersects(e.keysButton.getBounds()) && e.getLocalBounds().contains(e.stopButton.getBounds()), "it has a place of its own");
        for (auto* c : e.getChildren()) if (c != &e.stopButton && c->isVisible() && c->getBounds().intersects(e.stopButton.getBounds())) CHECK(c->getBounds().contains(e.stopButton.getBounds()) , "covers " << c->getName() << " " << c->getBounds().toString());
        e.stopButton.onClick(); CHECK(!r.p.getResetOnStop() && e.stopButton.getButtonText() == "STOP: STAY", "one click: STAY");
        e.undoEdit(); pump(40); CHECK(r.p.getResetOnStop() && e.stopButton.getButtonText() == "STOP: RESET", "UNDO");
        const int narrow = 760; e.setSize(narrow, 700); pump(30);
        CHECK(!e.stopButton.isVisible() || e.getLocalBounds().contains(e.stopButton.getBounds()), "a narrow window");
    }
}

// A song like the one on the user's screenshot: Am9 A7 Dm9 G9 E9, made by the page itself.
static const char* const fiveChords = "v=1\nseed=5\ngenre=4\nperformer=2\nkey=10\nscale=4\nselected=0\nviews=15\nblocks=9,4,2,0,-1,4,,;9,2,0,0,-1,4,,;2,4,2,0,-1,4,,;7,2,2,0,-1,4,,;4,2,2,0,-1,4,,";
static const char* guitarSong = "v=1\nseed=5\ngenre=4\nperformer=2\nkey=10\nscale=4\nselected=0\ncomplexity=60\nblocks=9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,;2,1,0,0,-1,4,,;7,0,0,0,-1,4,,";
// Plays the engine for a while and remembers which notes start.
static std::set<int> heardNotes(Rig& r, double seconds)
{
    juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; std::set<int> notes;
    for (int i = 0; i < juce::roundToInt(seconds * 100.0); ++i) { midi.clear(); r.head.info.setIsPlaying(false); r.p.processBlock(audio, midi); for (const auto m : midi) if (m.getMessage().isNoteOn()) notes.insert(m.getMessage().getNoteNumber()); }
    return notes;
}
template <typename V> static std::set<int> setOf(const V& v) { std::set<int> s; for (int i = 0; i < v.count; ++i) s.insert(v.notes[size_t(i)]); return s; }
static const char* longSong = "v=1\nseed=5\ngenre=11\nperformer=10\nkey=1\nscale=3\nviews=15\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,;0,3,0,0,-1,4,,;9,4,0,0,-1,4,,;2,4,0,0,-1,4,,;7,2,0,0,-1,4,,;4,1,0,0,-1,4,,;9,1,0,0,-1,4,,;5,3,0,0,-1,4,,";
// Everything you can press or read lies inside the window, and nothing lies on something else.
static void tidy(PnordeComposerPanel& w, const juce::String& where)
{
    std::vector<juce::Component*> list;
    for (auto* c : w.getChildren()) if (c->isVisible() && c != &w.zoom && c != w.guide.get()) list.push_back(c);
    for (size_t i = 0; i < list.size(); ++i)
    {
        CHECK(w.getLocalBounds().contains(list[i]->getBounds()) && !list[i]->getBounds().isEmpty(), where << ": outside: " << list[i]->getBounds().toString() << " " << (dynamic_cast<juce::Button*>(list[i]) ? dynamic_cast<juce::Button*>(list[i])->getButtonText() : juce::String()));
        for (size_t k = 0; k < i; ++k)
            CHECK(!list[i]->getBounds().intersects(list[k]->getBounds()), where << ": " << list[i]->getBounds().toString() << " lies on " << list[k]->getBounds().toString() << "  "
                  << (dynamic_cast<juce::Button*>(list[i]) ? dynamic_cast<juce::Button*>(list[i])->getButtonText() : juce::String()) << " / " << (dynamic_cast<juce::Button*>(list[k]) ? dynamic_cast<juce::Button*>(list[k])->getButtonText() : juce::String()));
    }
}
static const char* const pages[] { "1  CHORDS", "2  VOICES", "3  STRUM", "4  MELODY", "5  LEARN" };

// ---- b: YOUR CHORDS shows what sounds, GENERATE has more to choose from ---------------------------------------
static void yourChords()
{
    for (const char* memory : { fiveChords, pianoPop, longSong, guitarSong })
    {
        Rig r; r.p.setCompositionMemory(memory); r.editor->showBandPanel(); pump(20);
        auto& w = *dynamic_cast<PnordeComposerPanel*>(r.panelWith("APPLY"));
        CHECK(w.page == PnordeComposerPanel::chordsPage && w.yours(), "the page opens with YOUR CHORDS, for old songs, too");
        CHECK(int(w.voices.size()) == w.prog.size() && w.prog.size() >= 4, "every chord has its notes");
        CHECK(w.source.isEmpty(), "it does not name a progression that is not there: " << w.source);
        std::set<int> seen; int turns = 0;
        for (;;)
        {
            for (int b = 0; b < w.prog.size(); ++b)
            {
                const auto box = w.yourBounds(b); if (box.isEmpty()) continue;
                seen.insert(b); CHECK(w.yourArea().contains(box), "card " << b << " inside");
                for (int k = 0; k < b; ++k) CHECK(!box.intersects(w.yourBounds(k)), "cards " << k << " and " << b);
                const auto spot = w.yourSpot(box.getCentre()); CHECK(spot.index == b && spot.chord == w.chordAt(b), "the card is that chord");
                CHECK(w.shapeWords(b).isNotEmpty() && w.soundingNotes(b).isNotEmpty(), "words on card " << b);
                r.click(box.getCentreX(), box.getCentreY(), false, "APPLY"); CHECK(w.selected == b, "a click chooses it");
                const auto heard = heardNotes(r, 0.3), want = setOf(w.voices[size_t(b)]); CHECK(heard == want, "a click plays what the card shows, chord " << b << ": " << heard.size() << " / " << want.size());
                heardNotes(r, 2.0);
            }
            if (!w.yourNext.isVisible() || !w.yourNext.isEnabled()) break;
            w.yourNext.onClick(); ++turns;
        }
        CHECK(int(seen.size()) == w.prog.size(), seen.size() << " of " << w.prog.size() << " cards"); CHECK(turns == (w.prog.size() - 1) / 8, turns << " pages");
        w.select(0); CHECK(!w.yourBounds(0).isEmpty(), "the page follows the chosen chord");
        // the CHORD lane gets the notes of the cards
        const auto shown = w.voices; const auto prog = w.prog;
        r.press("APPLY", "APPLY"); pump(20);
        std::set<std::set<int>> lane; for (int s = 0; s < r.p.getChordLaneLength(); ++s) { std::set<int> n; for (int v = 0; v < r.p.getChordNoteCount(s); ++v) n.insert(r.p.getChordNote(s, v)); if (!n.empty()) lane.insert(n); }
        for (const auto& v : shown) CHECK(lane.count(setOf(v)) != 0, "APPLY writes the notes of the cards");
        // looking at another tab changes nothing in the song
        const auto number = w.songNumber(); r.press("COLOURS", "APPLY"); CHECK(w.songNumber() == number && !w.yours(), "only looking");
        const auto now = r.p.getCompositionMemory(); Rig again; again.p.setCompositionMemory(now); again.editor->showBandPanel(); pump(20);
        CHECK(!dynamic_cast<PnordeComposerPanel*>(again.panelWith("APPLY"))->yours(), "PNORDE remembers the tab");
    }
    // GENERATE: every line of the book, and progressions like real songs
    Rig r; r.p.setCompositionMemory(fiveChords); r.editor->showBandPanel(); pump(20); auto& w = *dynamic_cast<PnordeComposerPanel*>(r.panelWith("APPLY"));
    const auto& book = PnordeSongBook::lines(); int made = 0;
    for (size_t i = 0; i < book.size(); i += 3)
    {
        const auto before = w.prog.encode();
        w.progression.setSelectedId(PnordeComposerPanel::firstBookId + int(i), juce::sendNotificationSync);
        const auto want = PnordeSongBook::chordsOf(book[i], w.keyNow); const int count = int(want.size());
        CHECK(w.prog.size() >= count && int(w.voices.size()) == w.prog.size(), book[i].name << ": " << w.prog.size() << " of " << count);
        for (int k = 0; k < juce::jmin(count, w.prog.size()); ++k) CHECK(w.chordAt(k).root == want[size_t(k)].root, book[i].name << ": chord " << k);
        CHECK(w.prog.beats() % w.barBeats() == 0, book[i].name << ": whole bars"); CHECK(w.source.contains(book[i].name), "it says where it is from: " << w.source);
        r.press("UNDO", "APPLY"); CHECK(w.prog.encode() == before, "UNDO after " << book[i].name); ++made;
    }
    CHECK(made > 40, "lines");
    w.progression.setSelectedId(PnordeComposerPanel::likeSongsId, juce::sendNotificationSync); std::set<std::string> different; std::string last;
    for (int i = 0; i < 12; ++i) { r.press("GENERATE", "APPLY"); const auto text = w.prog.encode(); CHECK(text != last, "never the same twice in a row"); last = text; different.insert(text); CHECK(w.prog.size() >= 2 && w.source == "like real songs", w.source); }
    // Pure chance: of twelve, 6 are different in 1 of 70 runs, fewer than 4 in 1 of 20000 (measured).
    CHECK(different.size() >= 4, "like real songs: " << different.size() << " of 12 are different");
}

// ---- c: the MELODY page, and both together in the lanes ------------------------------------------------------------
static std::string tuneText(const std::vector<PnordeMelody::Note>& notes) { std::string s; for (const auto& n : notes) s += std::to_string(n.start) + ":" + std::to_string(n.length) + ":" + std::to_string(n.pitch) + " "; return s; }
static void melodyPage()
{
    for (const char* memory : { fiveChords, pianoPop })
    {
        Rig r; r.p.setCompositionMemory(memory); r.editor->showBandPanel(); pump(20); auto& w = *dynamic_cast<PnordeComposerPanel*>(r.panelWith("APPLY"));
        r.press("CHORDS ONLY", "APPLY", true); r.press("4  MELODY", "APPLY"); pump(20);
        CHECK(w.tuneIsOffer() && !w.tuneNotes.empty() && !w.result.hasMelody && w.addTune.isVisible(), "CHORDS ONLY shows what you could have");
        const auto offered = tuneText(w.tuneNotes); const auto quiet = w.songNumber();
        r.press("NEW MELODY", "APPLY"); CHECK(tuneText(w.tuneNotes) != offered, "another idea"); CHECK(w.songNumber() == quiet, "an offer is not part of the song");
        r.press("UNDO", "APPLY"); CHECK(tuneText(w.tuneNotes) == offered, "UNDO brings the first idea back");
        const auto voices = w.voices; r.press("ADD THIS MELODY", "APPLY"); pump(20);
        CHECK(w.result.hasMelody && w.result.mode == PnordeBand::chordsAndMelody && !w.tuneIsOffer() && tuneText(w.tuneNotes) == offered, "ADD THIS MELODY takes the one in the picture");
        CHECK(std::equal(voices.begin(), voices.end(), w.voices.begin(), [](const auto& a, const auto& b) { return a.same(b); }), "the chords stay as they are");
        // both together in the lanes
        r.press("APPLY", "APPLY"); pump(20);
        int strokes = 0; for (int i = 0; i < r.p.getLaneLength(0); ++i) strokes += r.p.getStepEnabled(i); CHECK(r.p.getChordLaneShown() && strokes > 0, "CHORD lane and melody: " << strokes);
        {
            r.head.info.setBpm(120.0); r.head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
            juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; double ppq = 0.0; std::set<int> sounded;
            const int bars = w.result.bars;
            for (int i = 0; i < int(bars * 4 / 0.02) - 4; ++i)
            {
                r.head.info.setIsPlaying(true); r.head.info.setPpqPosition(ppq); midi.clear(); r.p.processBlock(audio, midi); ppq += 0.02;
                for (const auto m : midi) if (m.getMessage().isNoteOn()) sounded.insert(m.getMessage().getNoteNumber());
            }
            int missing = 0;
            for (const auto& n : w.tuneNotes) if (n.pitch % 10 == 0 && sounded.count(n.pitch / 10) == 0) ++missing;
            CHECK(missing == 0, missing << " melody notes do not sound");
            for (const auto& v : w.voices) for (int k = 0; k < v.count; ++k) CHECK(sounded.count(v.notes[size_t(k)]) != 0, "chord note " << v.notes[size_t(k)] << " does not sound");
        }
        // the wishes
        const auto share = [&] { return w.result.line.share(); };
        w.tuneTension.setValue(0, juce::sendNotificationSync); pump(20);
        w.tuneChordNotes.setValue(100, juce::sendNotificationSync); pump(20); CHECK(share() == 100, "100 % chord notes: " << share());
        w.tuneChordNotes.setValue(62, juce::sendNotificationSync); pump(20); CHECK(share() <= 78, "62 % asked: " << share());
        w.tuneTension.setValue(100, juce::sendNotificationSync); w.tuneChordNotes.setValue(75, juce::sendNotificationSync); pump(20);
        CHECK(w.result.line.count[PnordeMelody::suspension] >= 1, "TENSION brings suspensions: " << [&] { juce::String s; for (int j = 0; j < PnordeMelody::jobCount; ++j) s << w.result.line.count[size_t(j)] << " "; return s; }());
        w.tuneBusy.setValue(0, juce::sendNotificationSync); pump(20); const size_t few = w.tuneNotes.size(); w.tuneBusy.setValue(100, juce::sendNotificationSync); pump(20); CHECK(w.tuneNotes.size() > few * 2, few << " and " << w.tuneNotes.size() << " notes");
        for (const auto& n : w.tuneNotes) CHECK(n.job != PnordeMelody::unexplained, "every note has a job");
        for (int i = 0; i < int(w.tuneNotes.size()); ++i) CHECK(w.tuneArea().contains(w.tuneNoteBounds(i)), "note " << i << " inside the picture");
        // saved and opened again: the same melody
        const auto now = tuneText(w.tuneNotes); const auto text = r.p.getCompositionMemory();
        Rig again; again.p.setCompositionMemory(text); again.editor->showBandPanel(); pump(20); auto& q = *dynamic_cast<PnordeComposerPanel*>(again.panelWith("APPLY")); again.press("4  MELODY", "APPLY"); pump(20);
        CHECK(tuneText(q.tuneNotes) == now, "the same melody after opening the song"); CHECK(q.songNumber() == w.songNumber(), "and the same song");
        r.press("MELODY ONLY", "APPLY"); pump(20); CHECK(w.result.hasMelody && w.result.mode == PnordeBand::melodyOnly, "MELODY ONLY");
    }
    {   // a song from before v0.15.0 with a melody: it stays, until you change something here
        const juce::String old = juce::String(pianoPop) + "\nmode=" + juce::String(PnordeBand::chordsAndMelody + 1);
        Rig r; r.p.setCompositionMemory(old); r.editor->showBandPanel(); pump(20); auto& w = *dynamic_cast<PnordeComposerPanel*>(r.panelWith("APPLY"));
        CHECK(w.result.hasMelody && !w.tune.on && w.result.line.empty(), "an older melody"); const auto lane = PnordeBand::melodyNotes(w.result); const auto was = tuneText(lane); const auto number = w.songNumber();
        for (const char* p : pages) { r.press(p, "APPLY"); pump(5); }
        CHECK(tuneText(PnordeBand::melodyNotes(w.result)) == was && w.songNumber() == number && !r.p.getCompositionMemory().contains("tune"), "looking changes nothing");
        r.press("4  MELODY", "APPLY"); r.press("NEW MELODY", "APPLY"); pump(20); CHECK(w.tune.on && tuneText(w.tuneNotes) != was, "NEW MELODY writes a new one");
        r.press("UNDO", "APPLY"); pump(20); CHECK(!w.tune.on && tuneText(PnordeBand::melodyNotes(w.result)) == was, "UNDO brings the old one back");
    }
}

// Every part has words, lies inside, and its note is readable: inside too, and not over the part unless there is no other room.
static void checkGuide(PnordeGuide& g, const juce::String& where)
{
    CHECK(g.isVisible() && g.all().size() >= 5, where << ": only " << g.all().size() << " parts");
    const auto room = g.getLocalBounds();
    for (int i = 0; i < static_cast<int>(g.all().size()); ++i)
    {
        g.show(i);
        const auto& s = g.all()[size_t(i)];
        CHECK(g.now() == i && s.title.isNotEmpty() && s.text.length() > 30, where << " " << i + 1);
        CHECK(room.contains(s.area), where << ", " << s.title << ": the part is outside: " << s.area.toString());
        CHECK(room.contains(g.noteBounds()), where << ", " << s.title << ": the note is outside: " << g.noteBounds().toString());
        const auto shared = g.noteBounds().getIntersection(s.area);
        CHECK(shared.isEmpty(), where << ", " << s.title << ": the note hides its part, " << s.area.toString() << " / " << g.noteBounds().toString());
        CHECK(g.laid.getHeight() + 46 + 50 <= g.noteBounds().getHeight() + 1, where << ", " << s.title << ": the text does not fit");
        for (auto* b : { &g.next, &g.done }) CHECK(g.noteBounds().contains(b->getBounds()), where << ": a button outside the note");
        for (const char c : s.text.toStdString() + s.title.toStdString() + s.tryIt.toStdString()) CHECK(static_cast<unsigned char>(c) < 128, where << ", " << s.title << ": a sign nobody can read");
    }
    g.show(0);
}
// ---- d: YOUR SONG on the LEARN page, MORE TOOLS, nothing lies on something else -----------------------------------------
static void learnAndTools()
{
    for (const char* memory : { fiveChords, pianoPop, longSong, guitarSong })
    {
        Rig r; r.p.setCompositionMemory(memory); r.editor->showBandPanel(); pump(20); auto& w = *dynamic_cast<PnordeComposerPanel*>(r.panelWith("APPLY"));
        r.press("5  LEARN", "APPLY"); pump(20); CHECK(w.mySong(), "LEARN opens with YOUR SONG");
        for (int from = 0; from < w.prog.size(); ++from)
        {
            w.select(from); const int to = (from + 1) % w.prog.size(); const auto a = w.chordAt(from), b = w.chordAt(to); const auto& va = w.voices[size_t(from)]; const auto& vb = w.voices[size_t(to)];
            std::map<juce::String, juce::String> say; for (const auto& [title, text] : w.changeLines(from)) { CHECK(text.isNotEmpty() && say.count(title) == 0, "line " << title); say[title] = text; }
            CHECK(say.size() >= 4 && say.size() <= 6, say.size() << " lines");
            // the glue, from the names of the notes
            const int both = PnordeTheory::notesOf(a) & PnordeTheory::notesOf(b); int shared = 0; for (int n = 0; n < 12; ++n) shared += both >> n & 1;
            const auto glue = say["THE GLUE"]; const int commas = shared == 0 ? 0 : 1 + int(glue.retainCharacters(",").length()); CHECK(commas == shared, glue << " / " << shared);
            // the hands: counted again, note by note
            const auto hands = say["YOUR HANDS"]; const int bass = vb.low() - va.low();
            CHECK(hands.contains(bass == 0 ? juce::String("the lowest stays") : "the lowest goes " + juce::String(std::abs(bass)) + (std::abs(bass) == 1 ? " half step " : " half steps ") + (bass > 0 ? "up" : "down")), hands << " / " << bass);
            // a share only when there is one, and the number of the table
            int all = 0; const int i = PnordeTheory::pc(a.root - w.keyNow), j = PnordeTheory::pc(b.root - w.keyNow); for (int k = 0; k < 12; ++k) all += PnordeSongBook::counted[i][k];
            const auto songs = say.count("IN ROCK SONGS") ? say["IN ROCK SONGS"] : juce::String();
            if (i != j && songs.isNotEmpty()) CHECK(songs.contains(" " + juce::String(juce::roundToInt(100.0 * PnordeSongBook::counted[i][j] / all)) + " of 100"), songs << " / " << PnordeSongBook::counted[i][j] << " of " << all);
            // HEAR IT plays the two chords of the picture
            r.press("HEAR IT", "APPLY"); const auto heard = heardNotes(r, 3.4); auto want = setOf(va); for (int n : setOf(vb)) want.insert(n); CHECK(heard == want, "HEAR IT, change " << from << ": " << heard.size() << " / " << want.size()); if (w.sounding != PnordeComposerPanel::nothing) w.stopPlaying(); heardNotes(r, 0.2);
        }
        // a click on a line chooses the change
        const auto spot = w.changeBounds(1).getCentre(); w.select(0); r.click(spot.x, spot.y, false, "APPLY"); CHECK(w.selected == w.firstChange() + 1 || w.prog.size() > 12, "a click on a change");
        r.press("LOOPS", "APPLY"); CHECK(!w.mySong() && w.learnOn.isVisible(), "the examples"); tidy(w, "LEARN, LOOPS"); r.press("YOUR SONG", "APPLY"); CHECK(w.mySong() && !w.learnOn.isVisible(), "and back");
    }
    // the GUIDE of every page, with and without the finer tools
    for (const char* memory : { fiveChords, longSong })
        for (int tools : { 0, -1 })
        {
            Rig r; r.p.setCompositionMemory(memory); r.editor->showBandPanel(); pump(20); auto& w = *dynamic_cast<PnordeComposerPanel*>(r.panelWith("APPLY")); w.setMoreTools(tools);
            const juce::String end = tools ? ", every tool" : ", simple"; r.press("GUIDE", "APPLY");
            for (const char* page : pages) { r.press(page, "APPLY"); pump(5); if (!w.guideOpen()) r.press("GUIDE", "APPLY"); checkGuide(*w.guide, juce::String(page) + end); }
            w.guide->finish(); r.press("LOOPS", "APPLY"); r.press("GUIDE", "APPLY"); checkGuide(*w.guide, "LEARN, LOOPS" + end); w.guide->finish();
            r.press("2  VOICES", "APPLY"); r.press("THIS CHORD", "APPLY"); r.press("GUIDE", "APPLY"); checkGuide(*w.guide, "THIS CHORD" + end); w.guide->finish(); w.setMoreTools(0);
        }
    // one switch for every page; what it hides goes on working
    Rig r; r.p.setCompositionMemory(fiveChords); r.editor->showBandPanel(); pump(20); auto* w = dynamic_cast<PnordeComposerPanel*>(r.panelWith("APPLY"));
    for (const char* memory : { fiveChords, longSong })
    {
        w->restore(memory); w->setMoreTools(0);
        for (const char* page : pages)
        {
            r.press(page, "APPLY"); pump(10); tidy(*w, juce::String(page) + ", simple");
            if (juce::String(page) == "5  LEARN" || juce::String(page) == "3  STRUM") { CHECK(!w->moreButton.isVisible(), "nothing more on LEARN, and STRUM shows everything (v0.18.0)"); continue; }
            int few = 0, many = 0; for (auto* c : w->getChildren()) few += c->isVisible(); const auto number = w->songNumber();
            const bool four = juce::String(page) == "4  MELODY"; r.press(four ? "ADVANCED" : "MORE TOOLS", "APPLY"); pump(10); for (auto* c : w->getChildren()) many += c->isVisible();
            CHECK(many > few && w->songNumber() == number, page << ": " << few << " and " << many << " controls"); tidy(*w, juce::String(page) + ", every tool");
            r.press(four ? "LESS" : "FEWER TOOLS", "APPLY"); pump(10); int again = 0; for (auto* c : w->getChildren()) again += c->isVisible(); CHECK(again == few, "FEWER TOOLS");
        }
        for (const char* tab : { "MY KEY", "BASIC", "SEVENTHS", "COLOURS" }) { r.press("1  CHORDS", "APPLY"); r.press(tab, "APPLY"); tidy(*w, tab); w->setMoreTools(-1); tidy(*w, juce::String(tab) + ", every tool"); w->setMoreTools(0); }
        r.press("2  VOICES", "APPLY"); r.press("THIS CHORD", "APPLY"); tidy(*w, "VOICES, THIS CHORD"); r.press("WHOLE SONG", "APPLY");
    }
    r.press("2  VOICES", "APPLY"); r.press("MORE TOOLS", "APPLY"); const int shape = w->voicingSelect.getItemId(w->voicingSelect.getNumItems() - 1); w->voicingSelect.setSelectedId(shape, juce::sendNotificationSync); pump(10); const auto number = w->songNumber(); CHECK(shape >= 100 && w->voicingSelect.getSelectedId() == shape, "another SHAPE");
    r.press("FEWER TOOLS", "APPLY"); CHECK(w->moreButton.getButtonText() == "MORE TOOLS  *" && w->songNumber() == number, "a star: " << w->moreButton.getButtonText());
    r.press("MORE TOOLS  *", "APPLY"); r.editor->dismissContainedPanel(); pump(30); r.editor->showBandPanel(); pump(20); w = dynamic_cast<PnordeComposerPanel*>(r.panelWith("APPLY")); r.press("2  VOICES", "APPLY");
    CHECK(w->more(PnordeComposerPanel::voicesPage) && !w->more(PnordeComposerPanel::melodyPage) && w->voicingSelect.isVisible(), "PNORDE remembers which pages show every tool");
}

static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    for (int theme : { 0, 5, 11 })
    {
        const auto save = [&](Rig& r, const juce::String& name)
        {
            const auto image = r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f);
            const auto file = folder.getChildFile(name + "_" + juce::String(theme) + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out);
        };
        {   // a keyboard player and more than eight chords
            Rig k(theme); k.p.setCompositionMemory(longSong); k.editor->showBandPanel(); pump(40); auto& w = *dynamic_cast<PnordeComposerPanel*>(k.panelWith("APPLY")); w.setMoreTools(0);
            w.select(3); pump(20); save(k, "chords_piano"); k.press("4  MELODY", "APPLY"); k.press("BOTH", "APPLY"); pump(20); save(k, "melody_piano"); k.press("5  LEARN", "APPLY"); pump(20); save(k, "learn_piano");
            k.press("GUIDE", "APPLY"); w.guide->show(3); pump(20); save(k, "learn_guide");
        }
        Rig r(theme); r.p.setCompositionMemory(fiveChords); r.editor->showBandPanel(); pump(40); dynamic_cast<PnordeComposerPanel*>(r.panelWith("APPLY"))->setMoreTools(0);
        for (int tools = 0; tools < 2; ++tools)
        {
            const juce::String end = tools ? "_more" : "";
            for (const char* tab : { "1  CHORDS", "3  STRUM", "2  VOICES", "4  MELODY", "5  LEARN" })
            {
                r.press(tab, "APPLY"); pump(30);
                if (tools && juce::String(tab) != "5  LEARN") { r.press(juce::String(tab) == "4  MELODY" ? "ADVANCED" : "MORE TOOLS", "APPLY"); pump(20); }
                if (tools && juce::String(tab) == "5  LEARN") r.press("YOUR KEY", "APPLY");
                save(r, juce::String(tab).substring(3).toLowerCase() + end);
                if (juce::String(tab) == "4  MELODY") { r.press("BOTH", "APPLY"); pump(20); save(r, "melody_both" + end); r.press("CHORDS ONLY", "APPLY"); }
                if (juce::String(tab) == "1  CHORDS" && tools) { r.press("MY KEY", "APPLY"); save(r, "mykey_more"); r.press("YOUR CHORDS", "APPLY"); }
            }
        }
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    juce::String only;
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String(argv[i]) == "--pictures" && i + 1 < argc) { pictures(juce::File(juce::String::fromUTF8(argv[i + 1]))); return failures == 0 ? 0 : 1; }
        if (juce::String(argv[i]) == "--only" && i + 1 < argc) only = argv[++i];
    }
    const auto wanted = [&](const char* group) { return only.isEmpty() || only == group; };
    if (wanted("a")) theDawStops();
    if (wanted("b")) yourChords();
    if (wanted("c")) melodyPage();
    if (wanted("d")) learnAndTools();
    if (failures == 0) std::cout << "PASS: v0.15.0 window\n";
    else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
