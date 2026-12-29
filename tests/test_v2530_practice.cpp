// v0.25.3 PRACTICE: LEARN, the tab PRACTICE (the whole song or one change, with BLOCK chords, too), and the power button of PITCH.
//   --only a ... (see main), --pictures <folder>
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <map>
#include <set>
using Editor = PolyrhythmMIDIEditor;
using W = PnordeComposerPanel;

namespace
{
using Loop = PnordeHearLoop::Loop;
struct Song { const char* name; const char* text; };
// guitar, piano, piano with a last chord that ends inside a bar, ukulele in 6/8, two chords only, one chord only
const Song songs[] {
    { "guitar", "v=1\nseed=5\ngenre=11\nperformer=2\nkey=1\nscale=3\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,2,,;5,3,2,0,-1,2,,;7,2,0,0,-1,8,,;10,0,0,0,-1,4,,;3,3,0,0,-1,4,," },
    { "piano", "v=1\nseed=5\ngenre=11\nperformer=10\nkey=4\nscale=3\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,," },
    { "short", "v=1\nseed=9\ngenre=8\nperformer=10\nkey=1\nscale=2\nblocks=0,0,0,0,-1,3,,;9,1,0,0,-1,2,,;5,0,0,0,-1,1,,;7,0,0,0,-1,1,," },
    { "6/8", "v=1\nseed=7\ngenre=11\nperformer=7\nkey=1\nscale=3\nmeter=3\nblocks=0,0,0,0,-1,6,,;9,1,0,0,-1,3,,;5,0,0,0,-1,3,," },
    { "two", "v=1\nseed=5\ngenre=11\nperformer=2\nkey=1\nscale=3\nblocks=0,0,0,0,-1,4,,;7,0,0,0,-1,4,," },
    { "one", "v=1\nseed=5\ngenre=11\nperformer=10\nkey=1\nscale=3\nblocks=0,0,0,0,-1,4,," } };

// The drill tab of this song, strums on or off.
struct Drill
{
    Composer c; W& w;
    Drill(const juce::String& song, bool strums) : c(song), w(c.panel())
    { w.setMoreTools(0); w.setPage(W::learnPage); pump(20); w.switchStrums(strums); c.press("YOUR SONG"); w.drillTab.onClick(); pump(5); }
};
// Nothing lies on anything else, and nothing is outside the window.
void tidy(W& w, const juce::String& where)
{
    std::vector<juce::Component*> seen; for (auto* c : w.getChildren()) if (c->isVisible() && c != &w.askBox) seen.push_back(c);
    const auto name = [](juce::Component* c) { auto* b = dynamic_cast<juce::Button*>(c); return b != nullptr ? b->getButtonText() : c->getName(); };
    for (size_t i = 0; i < seen.size(); ++i)
    {
        CHECK(w.getLocalBounds().contains(seen[i]->getBounds()), where << ": " << name(seen[i]) << " is outside the window");
        for (size_t k = i + 1; k < seen.size(); ++k) CHECK(!seen[i]->getBounds().intersects(seen[k]->getBounds()), where << ": " << name(seen[i]) << " lies on " << name(seen[k]));
    }
    for (const auto box : { W::nowBox(), W::nextBox(), W::beatLine() }) for (auto* c : seen) CHECK(!c->getBounds().toFloat().intersects(box), where << ": " << name(c) << " covers a picture");
}
}

// a: a piece out of a tape
static void theCut()
{
    Loop t; t.length = 8.0; t.barBeats = 4.0; t.chords.resize(2);
    t.add(0.0, true, PnordeHearLoop::chordCode, 0); t.add(0.0, true, 60, 90); t.add(4.0, false, 60, 0);
    t.add(1.0, true, 64, 80); t.add(6.0, false, 64, 0);                      // rings on into the second half
    t.add(3.5, true, PnordeHearLoop::bendCode, 9000); t.add(5.0, true, PnordeHearLoop::bendCode, 8192);
    t.add(4.0, true, PnordeHearLoop::chordCode, 1); t.add(4.0, true, 65, 90); t.add(8.0, false, 65, 0);
    const auto all = PnordePractice::cut(t, 0.0, 8.0), second = PnordePractice::cut(t, 4.0, 8.0), first = PnordePractice::cut(t, 0.0, 4.0);
    const auto sounds = [](const Loop& l, double at) { std::set<int> on; auto o = l; o.tidy(); for (const auto& e : o.events) if (e.beat <= at + 1.0e-6 && e.code < 128) { if (e.on) on.insert(e.code); else on.erase(e.code); } return on; };
    const auto bend = [](const Loop& l, double at) { int v = 8192; auto o = l; o.tidy(); for (const auto& e : o.events) if (e.beat <= at + 1.0e-6 && e.code == PnordeHearLoop::bendCode) v = e.value; return v; };
    for (double at = 0.1; at < 8.0; at += 0.2) { CHECK(sounds(all, at) == sounds(t, at), "all of it at " << at); if (at > 4.0) { CHECK(sounds(second, at - 4.0) == sounds(t, at), "the second half at " << at); CHECK(bend(second, at - 4.0) == bend(t, at), "its bend at " << at); } if (at < 3.9) CHECK(sounds(first, at) == sounds(t, at), "the first half at " << at); }
    for (const auto* l : { &all, &first, &second }) { CHECK(sounds(*l, l->length).empty() && bend(*l, l->length) == 8192, "nothing rings at its end"); for (const auto& e : l->events) CHECK(e.beat >= 0.0 && e.beat <= l->length + 1.0e-9, "inside"); }
    CHECK(std::abs(second.length - 4.0) < 1.0e-9 && second.chords.size() == 2, "its length and its chords"); CHECK(PnordePractice::cut(t, 4.0, 4.0).empty(), "nothing");
}

// b: the picture shows what you hear, on every instrument, with and without strums, all of it or one change
static void thePicture()
{
    int notes = 0, plans = 0;
    for (const auto& song : songs) for (bool strums : { false, true })
    {
        Drill d(song.text, strums); auto& w = d.w; const int chords = w.prog.size(); const auto number = w.songNumber(); const auto wishes = W::asText(w.songWishes()); const auto undo = w.past.size();
        CHECK(w.strumsOn == strums && w.myDrill() && !w.mySong() && !w.myStrum() && !w.myLine() && w.drillStart.isVisible() && !w.lessonPlay.isVisible() && !w.practiceButton.isVisible(), song.name << ": the tab is open");
        CHECK(w.drillPlainButton.isVisible() == strums && w.drillPairButton.isVisible() == (chords > 2) && w.drillClickButton.isVisible(), song.name << ": only the buttons that do something");
        for (int on = 0; on < PnordeChordDiagram::instrumentCount; ++on) for (bool pair : { false, true }) for (bool plain : { false, true })
        {
            if ((pair && chords < 3) || (plain && !strums) || ((plain || pair) && on % 2 == 1)) continue;
            w.learnOn.setSelectedId(on + 1, juce::sendNotificationSync); w.drillPair = pair; w.drillPlain = plain; w.practiceEven = on == 2; w.select(chords - 1); w.refreshLearnPage();
            const juce::String where = juce::String(song.name) + (strums ? ", strums" : ", block") + ", instrument " + juce::String(on) + (pair ? ", pair" : "") + (plain ? ", plain" : "") + ": "; tidy(w, where);
            w.playDrill(); CHECK(w.drilling() && w.practising && w.drillStart.getButtonText() == "STOP" && w.practiceAt.counting == 1, where << "START"); if (!w.drilling()) continue;
            const auto& plan = w.practice; const auto& tape = w.machine->loop; ++plans;
            CHECK(plan.rounds.size() == (w.practiceEven ? 1u : 6u) && std::abs(plan.rounds.back().speed - 1.0) < 1.0e-9 && tape.ownTime, where << plan.rounds.size() << " rounds");
            CHECK(w.drillPieces.size() == size_t(pair ? 2 : chords), where << "what is played"); if (pair) CHECK(w.drillPieces[0].block == chords - 1 && w.drillPieces[1].block == 0, where << "the last chord and the first one");
            double total = w.drillTotal(); if (!pair) CHECK(std::abs(total - double(w.result.chords.size()) * PnordeMidiExport::slotBeatsOf(w.result)) < 1.0e-9, where << "as long as the song: " << total);
            std::map<int, bool> sounds; std::set<std::pair<int, int>> struck; int clicks = 0, wrong = 0; auto ordered = plan.tape; ordered.tidy();
            for (const auto& e : ordered.events)
            {
                if (e.code >= 128) continue;
                if (e.code == W::tick) { clicks += e.on && e.beat >= plan.count - 1.0e-6; continue; }
                CHECK(!e.on || e.beat >= plan.count - 1.0e-6, where << "a chord while it counts"); sounds[e.code] = e.on; if (!e.on) continue;
                ++notes; w.followDrill(e.beat + 1.0e-4); const int block = w.drillBlock(); const auto& p = w.drillShapes[size_t(block)]; struck.insert({ w.practiceAt.round, block });
                // struck once: exactly these notes. A strum may add octaves of its own (a piano's left hand, the high string of a banjo)
                const bool octaves = strums && !plain; if (std::none_of(p.notes.begin(), p.notes.begin() + p.count, [&](int n) { return octaves ? n % 12 == e.code % 12 : n == e.code; })) ++wrong;
            }
            CHECK(wrong == 0, where << wrong << " notes are not in the picture"); CHECK(struck.size() == plan.rounds.size() * w.drillPieces.size(), where << "every chord in every round: " << struck.size()); for (const auto& [note, on_] : sounds) CHECK(!on_, where << "note " << note << " hangs");
            double beats = 0.0; for (const auto& r : plan.rounds) beats += r.length * r.speed / w.quarters(); CHECK(std::abs(beats - clicks) < 0.5, where << clicks << " clicks for " << beats << " beats");
            // the beats: one after the other, and the chord that is announced comes
            int block = -1, box = -1, said = -1;
            for (double b = plan.count + 0.01; b < tape.length + 2.0; b += 0.05)
            {
                const double at = b < tape.length ? b : tape.loopStart + (b - tape.length); w.followDrill(at); const int now = w.drillBlock(), i = w.drillBox();
                CHECK(i >= 0 && i < w.drillBeats(), where << "beat " << i << " of " << w.drillBeats()); if (block >= 0 && now != block) CHECK(now == said && i == 0, where << "NEXT was " << said << ", then came " << now); else if (box >= 0 && i != box && i != 0) CHECK(i == box + 1, where << "beat " << box << " then " << i);
                block = now; box = i; said = w.drillNext(); if (w.practiceAt.counting != 0) { CHECK(false, where << "counts again"); break; }
            }
            w.followDrill(0.01); CHECK(w.drillBox() < 0 && w.drillBeat < 0.0 && w.practiceWords().startsWith("GET READY"), where << "it counts first"); w.followDrill(tape.length - 0.01); CHECK(w.practiceWords().contains("STOP when"), w.practiceWords());
            // KEEP KEYS STILL has room for everything
            for (const auto& p : w.drillShapes) if (p.stringed()) { if (p.board.valid) for (int f : p.board.fret) CHECK(f <= 0 || (f >= w.drillRange.firstFret && f <= w.drillRange.lastFret), where << "fret " << f); } else for (int i = 0; i < p.count; ++i) CHECK(p.notes[size_t(i)] >= w.drillRange.low && p.notes[size_t(i)] <= w.drillRange.high, where << "key");
            w.playDrill(); CHECK(!w.drilling() && !w.practising && w.drillBeat < 0.0 && w.sounding == W::nothing && w.drillStart.getButtonText() == "START" && w.playingBeat < 0.0, where << "STOP");
        }
        w.drillPair = w.drillPlain = w.practiceEven = false; w.learnOn.setSelectedId(100, juce::sendNotificationSync); w.select(0); CHECK(w.songNumber() == number && W::asText(w.songWishes()) == wishes && w.past.size() == undo, song.name << ": practising changes nothing in the song");
    }
    std::cout << "   " << plans << " practices, " << notes << " notes compared\n"; CHECK(plans > 60 && notes > 20000, "enough");
}

// c: with the real machine: it starts, it is followed, it lets go of every note
static void theMachine()
{
    for (bool dawPlays : { false, true }) for (bool strums : { false, true })
    {
        Drill d(songs[0].text, strums); auto& w = d.w; auto& p = d.c.r.p; auto& info = d.c.r.head.info; juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; info.setBpm(140.0); info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
        for (int i = 0; i < 128; ++i) p.setStepEnabled(i, false);
        double ppq = 0.4; std::set<int> on; int notes = 0, wrong = 0; std::set<int> blocks, rounds; const auto run = [&](int n) { for (int k = 0; k < n; ++k) { info.setIsPlaying(dawPlays); info.setPpqPosition(ppq); if (dawPlays) ppq += 480.0 / 48000.0 * 140.0 / 60.0; midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) { const auto msg = m.getMessage(); if (msg.isNoteOn()) { ++notes; on.insert(msg.getNoteNumber()); } else if (msg.isNoteOff()) on.erase(msg.getNoteNumber()); } } };
        const juce::String where = juce::String(dawPlays ? "DAW plays" : "DAW stands") + (strums ? ", strums: " : ", block: "); run(2); d.c.press("START"); CHECK(w.drilling() && w.playTimer.isTimerRunning(), where << "START");
        for (int k = 0; k < 9000 && w.practiceAt.round < 5; ++k) { run(1); w.followPlaying(); if (w.practiceAt.counting == 0) { blocks.insert(w.drillBlock()); rounds.insert(w.practiceAt.round); wrong += w.playingBlock != w.drillBlock() || std::abs(w.playingBeat * w.quarters() - w.drillBeat) > 1.0e-6; } }
        CHECK(blocks.size() == 6 && rounds.size() == 6 && notes > 100, where << blocks.size() << " chords, " << rounds.size() << " rounds, " << notes << " notes"); CHECK(wrong == 0, where << "the strip shows another place " << wrong << " times");
        // the song changes while you practise
        d.c.press("YOUR SONG"); CHECK(!w.drilling() && w.mySong(), where << "another topic stops it"); run(3); if (!dawPlays) CHECK(on.empty(), where << on.size() << " notes hang"); d.c.press("PRACTICE"); d.c.press("START"); run(300); w.followPlaying();
        const auto still = [&](const juce::String& what) { run(3); w.followPlaying(); CHECK(w.drilling() && w.drillShapes.size() == size_t(w.prog.size()) && !w.drillPieces.empty(), where << what); for (const auto& x : w.drillPieces) CHECK(w.prog.has(x.block), where << what << ": a chord that is gone"); tidy(w, where + what); };
        d.c.press("ONLY THIS CHANGE"); still("one change"); CHECK(w.drillPieces.size() == 2 && w.drillPieces[0].block == 0, where << "of the first chord"); w.select(2); still("another chord"); CHECK(w.drillPieces[0].block == 2 && w.practiceAt.counting > 0, where << "it begins again there"); d.c.press("ONLY THIS CHANGE"); still("all of it"); CHECK(w.drillPieces.size() == 6, "six chords");
        d.c.press("CLICK"); still("no click"); d.c.press("CLICK"); w.practiceEvenButton.onClick(); still("one speed"); CHECK(w.practice.rounds.size() == 1, where << "STEADY SPEED"); w.practiceEvenButton.onClick(); w.strumSpeed.setSelectedId(1, juce::sendNotificationSync); still("half speed"); CHECK(std::abs(w.practice.rounds.back().speed - 0.5) < 1.0e-9, "half"); w.strumSpeed.setSelectedId(3, juce::sendNotificationSync);
        w.learnOn.setSelectedId(PnordeChordDiagram::piano + 1, juce::sendNotificationSync); if (!w.drilling()) d.c.press("START"); still("on the piano"); w.switchStrums(!strums); if (!w.drilling()) d.c.press("START"); still("the strum switch"); w.keySelect.setSelectedId(6, juce::sendNotificationSync); still("another key"); d.c.press("ONLY THIS CHANGE"); w.select(5); still("the last change");
        while (w.prog.size() > 1) { w.edit([&] { w.prog.remove(w.prog.size() - 1); w.selected = 0; }); if (!w.drilling()) d.c.press("START"); still("a chord less, " + juce::String(w.prog.size()) + " left"); }
        w.edit([&] { w.prog.clear(); w.selected = -1; }); run(3); w.followPlaying(); CHECK(!w.drilling() && w.drillShapes.empty() && !w.drillStart.isVisible(), where << "no chords, no practice"); tidy(w, where + "empty"); w.playDrill(); CHECK(!w.drilling(), "nothing to play"); run(3); if (!dawPlays) CHECK(on.empty(), where << on.size() << " notes hang at the end");
    }
    {   // PLAY: the song leads, and the picture goes along
        Drill d(songs[1].text, false); auto& w = d.w; d.c.press("PLAY"); CHECK(w.sounding == W::theSong, "PLAY"); for (int b = 0; b < 16; ++b) { w.followDrill(b + 0.5); CHECK(w.drillBlock() == b / 4 && w.drillBox() == b % 4 && w.drillNext() == (b / 4 + 1) % 4, "beat " << b << ": chord " << w.drillBlock()); } d.c.press("START"); CHECK(w.drilling() && w.practising, "START instead"); d.c.press("PLAY"); CHECK(w.sounding == W::theSong && !w.practising, "PLAY instead"); d.c.press("STOP"); CHECK(w.sounding == W::nothing, "STOP");
        d.c.press("START"); d.c.press("2  VOICES"); CHECK(!w.drilling(), "another page stops it"); d.c.press("5  LEARN"); CHECK(w.myDrill() && w.drillStart.isVisible(), "still there"); d.c.press("LOOPS"); CHECK(!w.drillStart.isVisible() && w.lessonPlay.isVisible() && w.lessonUse.isVisible(), "an example"); w.setMode(PnordeBand::melodyOnly); w.drillTab.onClick(); CHECK(!w.drillStart.isVisible() && !w.drillReady(), "MELODY only"); tidy(w, "MELODY only");
    }
}

// d: saved, and safe for older versions
static void theMemory()
{
    Drill d(songs[0].text, true); auto& w = d.w; for (const char* k : { "drillPair", "drillPlain", "drillClick" }) CHECK(d.c.value(k).isEmpty(), k << ": only when it is used"); CHECK(d.c.value("yourPractice") == "1" && d.c.value("lesson") == "-1" && d.c.value("yourStrum").isEmpty() && d.c.value("yourLine").isEmpty(), "an older PNORDE opens YOUR SONG");
    d.c.press("ONLY THIS CHANGE"); d.c.press("JUST THE CHORDS"); d.c.press("CLICK"); CHECK(d.c.value("drillPair") == "1" && d.c.value("drillPlain") == "1" && d.c.value("drillClick") == "0", "saved"); const auto number = w.songNumber();
    { Composer again(w.memory()); auto& v = again.panel(); CHECK(v.myDrill() && v.drillPair && v.drillPlain && !v.drillTicks && v.songNumber() == number, "and back"); v.setPage(W::learnPage); CHECK(v.drillStart.isVisible() && !v.drillShapes.empty(), "it can start at once"); for (const char* tab : { "YOUR SONG", "YOUR STRUM", "YOUR LINE", "LOOPS", "PRACTICE" }) { if (juce::String(tab) == "PRACTICE") again.press("YOUR SONG"); again.press(tab); CHECK(int(v.mySong()) + int(v.myStrum()) + int(v.myLine()) + int(v.myDrill()) + int(v.lesson >= 0) == 1, tab << ": exactly one topic"); if (!v.myLine()) for (auto* c : v.getChildren()) for (auto* o : v.getChildren()) if (c < o && c->isVisible() && o->isVisible() && c != &v.askBox && o != &v.askBox) CHECK(!c->getBounds().intersects(o->getBounds()), tab << ": two controls on one place"); } }
    { Composer old("v=1\nyourPractice=7\ndrillPair=-3\ndrillClick=99\ndrillPlain=x\n" + juce::String(songs[1].text).fromFirstOccurrenceOf("\n", false, false)); CHECK(old.panel().prog.size() == 4, "nonsense does no harm"); }
}

// e: the power button of PITCH
static void thePower()
{
    for (int columns : { 8, 16, 32 })
    {
        Rig r; auto& p = r.p; auto& e = *r.editor; e.setSize(1500, 1000); e.setVisibleSteps(columns); e.scrollY = e.targetScrollY = 0.0f; e.resized(); pump(30); p.setLaneLength(1, 32); e.syncFromProcessor(true);
        const auto cell = e.cell(1, 2), button = e.pitchPowerHandle(cell); CHECK(cell.contains(button) && button.getWidth() <= 11.0f && button.getWidth() >= 8.0f && !button.expanded(2.0f).intersects(e.copyHandle(cell)), columns << ": its size " << button.getWidth());
        const auto picture = [&] { return e.createComponentSnapshot(cell.getSmallestIntegerContainer()); }; const auto same = [](const juce::Image& a, const juce::Image& b) { int n = 0; for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) n += a.getPixelAt(x, y) != b.getPixelAt(x, y); return n; };
        // red dots in the corner: only while the mouse is in this cell, on or off
        const auto reds = [&](const juce::Image& i) { int n = 0; const auto from = button.getPosition() - cell.getSmallestIntegerContainer().getPosition().toFloat(); for (int y = 0; y < int(button.getHeight()); ++y) for (int x = 0; x < int(button.getWidth()); ++x) { const auto c = i.getPixelAt(int(from.x) + x, int(from.y) + y); n += c.getRed() > c.getGreen() + 60 && c.getRed() > c.getBlue() + 20; } return n; };
        for (bool on : { true, false })
        {
            p.setPitchCellEnabled(2, on); e.syncFromProcessor(true); e.trackMouse({ 5.0f, 5.0f }); const auto away = picture(); e.trackMouse(e.cell(1, 5).getCentre()); const auto other = picture(); e.trackMouse(cell.getCentre()); const auto over = picture();
            CHECK(same(away, other) == 0 || reds(other) == reds(away), columns << ": another cell"); CHECK(reds(over) > reds(away) + 10, columns << (on ? ", on" : ", off") << ": under the mouse " << reds(over) << ", else " << reds(away));
        }
        CHECK(e.pitchPowerAt(button.getCentre()).row == 1 && e.pitchPowerAt(button.getTopLeft() - juce::Point<float>(2.5f, 2.5f)).row != 1 && e.pitchPowerAt(cell.getCentre()).row != 1, columns << ": only where you see it");
    }
}

static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    const auto save = [&](juce::Component& c, const juce::String& name) { const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 1.4f); auto out = folder.getChildFile(name + ".png").createOutputStream(); if (out != nullptr) { out->setPosition(0); out->truncate(); juce::PNGImageFormat().writeImageToStream(image, *out); } };
    int theme = 0;
    for (const auto& song : songs) for (bool strums : { false, true })
    {
        Composer c(song.text, theme % 16); auto& w = c.panel(); w.setMoreTools(0); w.setPage(W::learnPage); pump(250); w.switchStrums(strums); w.drillTab.onClick(); pump(20); const auto name = juce::String(song.name).replace("/", "") + (strums ? "_strums" : "_block"); save(w, name + "_still");
        w.playDrill(); if (!w.drilling()) continue; w.followDrill(w.practice.count * 0.6); save(w, name + "_count"); const auto& r = w.practice.rounds[1]; for (double beat : { 1.6, 3.4 }) { w.followDrill(r.start + beat / r.speed); w.playingBeat = w.drillBeat / w.quarters(); w.playingBlock = w.drillBlock(); save(w, name + "_" + juce::String(int(beat))); } w.stopPlaying(); ++theme;
    }
    for (int on : { PnordeChordDiagram::piano, PnordeChordDiagram::banjo }) { Composer c(songs[0].text, on == PnordeChordDiagram::piano ? 3 : 7); auto& w = c.panel(); w.setMoreTools(0); w.setPage(W::learnPage); pump(250); w.switchStrums(true); w.drillTab.onClick(); w.learnOn.setSelectedId(on + 1, juce::sendNotificationSync); pump(20); w.select(3); save(w, "other_" + juce::String(on)); PnordeSheetMusic::on() = true; save(w, "sheet_" + juce::String(on)); PnordeSheetMusic::on() = false; }
    for (int columns : { 16, 64 }) { Rig r(0); auto& e = *r.editor; e.setSize(1500, 1000); e.setVisibleSteps(columns); r.p.setPitchCellEnabled(3, false); e.syncFromProcessor(true); e.resized(); pump(60); e.trackMouse(e.cell(1, 1).getCentre()); save(e, "pitch_" + juce::String(columns)); }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    std::cout << std::unitbuf; juce::String only;
    if (argc > 2 && juce::String(argv[1]) == "--pictures") { pictures(juce::File(juce::String::fromUTF8(argv[2]))); return 0; }
    for (int i = 1; i < argc; ++i) if (juce::String(argv[i]) == "--only" && i + 1 < argc) only = argv[++i];
    int ran = 0; const auto wanted = [&](const char* group) { const bool yes = only.isEmpty() || only.containsChar(juce::juce_wchar(group[0])); ran += yes; return yes; };
    if (wanted("a")) theCut();
    if (wanted("b")) thePicture();
    if (wanted("c")) theMachine();
    if (wanted("d")) theMemory();
    if (wanted("e")) thePower();
    CHECK(ran > 0 && (only.isEmpty() || ran == only.length()), "no such group: " << only);
    if (failures == 0) std::cout << "PASS: v0.25.3 practice\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
