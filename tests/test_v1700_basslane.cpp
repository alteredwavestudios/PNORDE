// v0.17.0 BASS in the plug-in: the lane, the tab, the strip, and VARY.
//   (no arguments)       every group, one after the other
//   --only <letters>     a the picture = HEAR IT = DRAG BASS = the song     b saving, older songs, undo, CANCEL, LIVE
//                        c ONLY THE BASS / ALL BUT THE BASS, nothing hangs  d the mouse in the piano roll
//                        e VARY always gives something new                  f MELODY ONLY leaves the chord page alone
//   --part n of          group a and e: only every n-th genre / style
//   --pictures <folder>  draws the tab and the strip
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <algorithm>
#include <map>
#include <set>

using P = PolyrhythmMIDIProcessor;
using R = PnordeRhythmPanel;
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
        for (auto& [n, h] : open) { h.off = end; notes.push_back(h); }
        open.clear();
        std::sort(notes.begin(), notes.end(), [](const Heard& a, const Heard& b) { return std::abs(a.on - b.on) > 1.0e-3 ? a.on < b.on : a.note < b.note; });
        return notes;
    }
};
struct Dice
{
    std::uint64_t s; explicit Dice(std::uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 99) {}
    int below(int n) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return n <= 0 ? 0 : static_cast<int>((s >> 11) % static_cast<std::uint64_t>(n)); }
};
static juce::MemoryBlock saved(P& p) { juce::MemoryBlock b; p.getStateInformation(b); return b; }
static void load(P& p, const juce::MemoryBlock& b) { p.setStateInformation(b.getData(), static_cast<int>(b.getSize())); }
static juce::String text(const juce::MemoryBlock& b) { const auto x = juce::AudioProcessor::getXmlFromBinary(b.getData(), static_cast<int>(b.getSize())); return x != nullptr ? x->toString() : juce::String(); }
static const char* const progressions[] {
    "0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,",
    "2,4,0,0,-1,4,,;7,2,0,0,-1,4,,;0,3,0,0,-1,8,,",
    "9,1,0,0,-1,2,,;5,0,0,0,-1,2,,;0,0,0,0,4,3,,;7,0,0,0,11,1,,;9,1,0,0,-1,8,,",
    "0,0,0,0,-1,8,,;0,0,0,0,-1,4,,;5,1,0,0,-1,4,,;8,0,0,0,-1,16,," };

// A song with chords in its lanes, and the BASS tab open.
struct Bass
{
    Rig r;
    explicit Bass(int genre = 10, int which = 0, int meter = 0, int theme = 0, bool strums = true, bool open = true) : r(theme)
    {
        r.p.setCompositionMemory("v=1\nseed=" + juce::String(genre + 7) + "\ngenre=" + juce::String(genre + 1) + "\nperformer=1\nmode=1\nkey=" + juce::String(1 + genre % 12) + "\nscale=" + juce::String(2 + genre % 3)
                                 + "\nstrums=" + (strums ? "1" : "0") + "\nmeter=" + juce::String(meter + 1) + "\nblocks=" + progressions[which % 4]);
        r.editor->showBandPanel(); pump(10); r.press("APPLY", "APPLY"); pump(10);
        r.editor->dismissContainedPanel(); pump(5);
        for (int s = 0; s < 128; ++s) r.p.setStepEnabled(s, false);
        if (open) { r.editor->showRhythmPanel(2); pump(10); }
    }
    R& tab() const { return *dynamic_cast<R*>(r.panelWith("REROLL")); }
    // Everything the bass really plays, from bar 1. Channel 0 = the bass's own channel 16.
    std::vector<Heard> song(double beats, int channel = 16, int block = 480)
    {
        juce::AudioBuffer<float> audio(2, block); juce::MidiBuffer midi; const double each = block / 48000.0 * 2.0;
        r.head.info.setBpm(120.0); r.head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); r.p.requestSequenceReset();
        for (int b = 0; b < 3; ++b) { midi.clear(); r.head.info.setIsPlaying(false); r.head.info.setPpqPosition(0.0); r.p.processBlock(audio, midi); }
        Collector all;
        for (int b = 0; b * each < beats - 1.0e-9; ++b)
        {
            midi.clear(); r.head.info.setIsPlaying(true); r.head.info.setPpqPosition(b * each); r.p.processBlock(audio, midi);
            for (const auto m : midi)
                if (const auto e = m.getMessage(); e.isNoteOnOrOff() && e.getChannel() == channel)
                    if (const double at = b * each + m.samplePosition / 24000.0; at < beats - 1.0e-6) all.add(at, e.isNoteOn(), e.getNoteNumber(), e.getVelocity());
        }
        midi.clear(); r.head.info.setIsPlaying(false); r.p.processBlock(audio, midi);
        return all.done(beats);
    }
};
static std::vector<Heard> pictureOf(const R& w)
{
    std::vector<Heard> out;
    for (const auto& n : w.bassHeard) out.push_back({ n.start * w.bassAround.clock, n.end * w.bassAround.clock, n.note, n.strength });
    std::sort(out.begin(), out.end(), [](const Heard& a, const Heard& b) { return std::abs(a.on - b.on) > 1.0e-3 ? a.on < b.on : a.note < b.note; });
    return out;
}
static bool same(const std::vector<Heard>& a, const std::vector<Heard>& b, const std::string& name, double allowed)
{
    bool fine = a.size() == b.size();
    if (!fine) { CHECK(fine, name << ": " << a.size() << " notes and " << b.size()); return false; }
    for (size_t i = 0; i < a.size(); ++i)
    {
        const bool good = a[i].note == b[i].note && a[i].velocity == b[i].velocity && std::abs(a[i].on - b[i].on) < allowed && std::abs(a[i].off - b[i].off) < allowed;
        CHECK(good, name << ": " << a[i].note << " v" << a[i].velocity << " " << a[i].on << ".." << a[i].off << " and " << b[i].note << " v" << b[i].velocity << " " << b[i].on << ".." << b[i].off);
        if (!good) return false;
    }
    return true;
}
static std::vector<Heard> fromTape(const PnordeHearLoop::Loop& tape, double end)
{ auto t = tape; t.tidy(); Collector c; for (const auto& e : t.events) if (e.code < 128 && e.part == PnordeHearLoop::bassPart) c.add(e.beat, e.on, e.code, e.value); return c.done(end); }
static std::vector<Heard> fromFile(const juce::File& file, double end)
{
    Collector c; juce::FileInputStream in(file); juce::MidiFile midi;
    if (!in.openedOk() || !midi.readFrom(in)) return {};
    for (int t = 0; t < midi.getNumTracks(); ++t)
        for (const auto* e : *midi.getTrack(t)) if (e->message.isNoteOnOrOff()) c.add(e->message.getTimeStamp() / double(midi.getTimeFormat()), e->message.isNoteOn(), e->message.getNoteNumber(), e->message.getVelocity());
    return c.done(end);
}

// ---- a: what you see is what you hear, whatever way you hear it ------------------------------------------------
static void sameEverywhere(int part, int parts)
{
    int songs = 0; size_t notes = 0; Dice dice(5);
    for (int genre = part; genre < PnordeBand::genreCount; genre += parts)
    {
        const int meter = genre % 4 == 3 ? 1 + genre % (PnordeMeter::count - 1) : 0;
        Bass b(genre, genre, meter); auto& w = b.tab(); auto& p = b.r.p; const auto name = std::string(PnordeBand::genreName(genre)) + " " + PnordeMeter::get(meter).name;
        CHECK(w.tab == 2 && w.bassAround.song.chords.size() > 1 && w.bassAround.genre == genre, name << ": it knows the song: " << w.bassAround.song.chords.size() << " chords, genre " << w.bassAround.genre);
        CHECK(w.bassAround.song.meter == meter, name << ": the meter is " << w.bassAround.song.meter);
        CHECK(w.bassAround.fits() == PnordeBassLines::fitsFor(genre), name << ": suggestions");
        w.bassChannelBox.setSelectedId(17, juce::sendNotificationSync);
        for (int turn = 0; turn < 6; ++turn)
        {
            const int idea = turn < 3 ? w.bassAround.fits()[size_t(turn)] : (genre * 5 + turn * 7) % PnordeBassLines::ideaCount;
            const auto card = R::bassCard(idea).toFloat().getCentre();
            b.r.click(card.x, card.y); CHECK(w.bassIdea == idea && w.bass.anyNote() && w.bass.on, name << ": the card");
            if (turn % 2) b.r.press("REROLL");
            if (turn % 3 == 2) b.r.press("VARY");
            if (turn == 4) w.bassSwingDial.setValue(62.0, juce::sendNotificationSync);
            if (turn == 5) { w.bassLong.setValue(dice.below(101), juce::sendNotificationSync); w.bassBusy.setValue(dice.below(101), juce::sendNotificationSync); w.bassLow.setValue(24 + dice.below(20), juce::sendNotificationSync); }
            if (turn == 3) { p.setGlobalClockIndex(1 + genre % 3); w.openBass(); w.writeBassLine(); w.bassChanged(); }
            pump(50);                                                             // LIVE writes it
            const auto what = name + " " + PnordeBassLines::idea(idea).name; const double end = w.bassTotal() * w.bassAround.clock;
            CHECK(b.r.editor->bassNow() == w.bass, what << ": written");
            const auto seen = pictureOf(w), song = b.song(end); CHECK(!seen.empty(), what << ": silence");
            same(seen, song, what + ": the song", 0.004);
            same(seen, fromTape(w.bassLoop(), end), what + ": HEAR IT", 1.0e-6);
            const auto file = w.bassDrag.render(); same(seen, fromFile(file, end), what + ": DRAG BASS", 0.004);
            CHECK(file.existsAsFile() && !file.isAChildOf(juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)), "a test never writes into your documents: " << file.getFullPathName()); file.deleteFile();
            // HEAR IT holds the chords, too
            int chords = 0; for (const auto& e : w.bassBand.events) chords += e.on && e.code < 128; CHECK(chords > 2, what << ": " << chords << " chord notes in HEAR IT");
            ++songs; notes += seen.size();
            if (turn == 3) { p.setGlobalClockIndex(2); w.openBass(); }
        }
        // the lane follows whatever happens to the chords, and the strip in the main window shows it
        b.r.editor->dismissContainedPanel(); pump(5);
        for (int change = 0; change < 5; ++change)
        {
            if (change == 1) for (int s = 0; s < p.getChordLaneLength(); ++s) p.setChordSemitones(s, 1 + s % 5);
            if (change == 2) p.setChordLaneStart(p.getChordLaneLength() / 2);
            if (change == 3) p.setChordDirection(genre % 2 ? int(PnordePlayback::pingPong) : int(PnordePlayback::backward));
            if (change == 4) p.setKey((p.getKey() + 5) % 12);
            b.r.editor->refreshBassStrip();
            std::vector<Heard> strip; for (const auto& n : b.r.editor->bassNotes) strip.push_back({ n.start, n.end, n.note, n.strength });
            std::sort(strip.begin(), strip.end(), [](const Heard& x, const Heard& y) { return std::abs(x.on - y.on) > 1.0e-3 ? x.on < y.on : x.note < y.note; });
            same(strip, b.song(b.r.editor->bassRound), name + ": the strip after change " + std::to_string(change), 0.004);
        }
        // the block size of the DAW does not matter
        const auto one = b.song(b.r.editor->bassRound, 16, 64), other = b.song(b.r.editor->bassRound, 16, 1600); same(one, other, name + ": block size", 0.004);
    }
    std::cout << songs << " bass lines, " << notes << " notes: picture, HEAR IT, DRAG BASS and the song are the same\n";
}

// ---- b: saving -----------------------------------------------------------------------------------------------------
static void saving()
{
    {   // a song without a bass: not a single word about it, and opening the tab changes nothing
        Bass b(10, 0, 0, 0, true, false); const auto before = text(saved(b.r.p)); CHECK(!before.contains("PnordeBass"), "nothing about a bass");
        b.r.editor->showRhythmPanel(2); pump(150); auto& w = b.tab(); CHECK(!w.bass.anyNote() && w.bassIdea < 0, "empty");
        CHECK(!b.r.editor->editInProgress && b.r.editor->bassNow() == w.bassOpened, "opening writes nothing");
        b.r.press("DONE"); pump(20);
        const auto after = text(saved(b.r.p)).replace(b.r.p.getRhythmMemory().replace("\n", "&#10;"), ""); CHECK(!after.contains("PnordeBass"), "DONE without choosing writes nothing");
    }
    Bass b; auto& p = b.r.p; auto& e = *b.r.editor; const auto lanes = b.r.all(); const auto undo = e.undoStates.size();
    // REROLL without an idea takes the one that fits best
    b.r.press("REROLL"); pump(60); CHECK(b.tab().bassIdea == b.tab().bassAround.fits()[0] && p.getBassOn() && p.bassPlays(), "REROLL starts it"); CHECK(b.r.all() == lanes, "the lanes are left alone");
    b.r.press("VARY"); pump(60); const auto line = e.bassNow(); b.r.press("DONE"); pump(30);
    CHECK(e.undoStates.size() == undo + 1, "the visit is one Undo"); CHECK(e.bassStripVisible(), "there is a strip"); CHECK(b.r.all() == lanes, "the lanes are left alone");
    {   // saved and opened again, twice
        const auto song = saved(p); Rig other; load(other.p, song); other.editor.reset(); other.editor.reset(dynamic_cast<PolyrhythmMIDIEditor*>(other.p.createEditor())); other.editor->setSize(1500, 900); CHECK(other.editor->bassNow() == line, "opened again"); CHECK(other.editor->bassStripVisible(), "and shown");
        const auto again = saved(other.p); Rig third; load(third.p, again); CHECK(third.editor->bassNow() == line, "and again");
        other.editor->showRhythmPanel(2); pump(20); auto& w = *dynamic_cast<R*>(other.panelWith("REROLL")); CHECK(w.bass == line && w.bassIdea == b.r.p.getBassMemory().fromFirstOccurrenceOf("idea=", false, false).getIntValue(), "the tab knows it");
        const auto cells = w.bass.cells; w.writeBassLine(); CHECK(w.bass.cells == cells, "the same wish writes the same line");
    }
    // Undo, Redo
    const auto withBass = text(saved(p)); e.undoButton.onClick(); pump(20); CHECK(!e.bassNow().anyNote() && !p.getBassOn(), "Undo takes it out"); CHECK(!e.bassStripVisible(), "and the strip");
    e.redoButton.onClick(); pump(20); CHECK(e.bassNow() == line, "Redo brings it back");
    // Quick Programs: each has a bass of its own
    p.selectProgram(1); pump(30); e.showRhythmPanel(2); pump(20); b.r.press("REMOVE"); pump(50); b.r.press("DONE"); pump(20); CHECK(!e.bassNow().anyNote(), "none in Program 2");
    p.selectProgram(0); pump(30); CHECK(e.bassNow() == line, "Program 1 kept it");
    {   // REMOVE leaves no trace
        Bass c(3); const auto was = text(saved(c.r.p)).contains("PnordeBass"); b.r.editor->dismissContainedPanel(); c.r.press("REROLL"); pump(60); CHECK(text(saved(c.r.p)).contains("PnordeBassCells"), "saved");
        c.r.press("REMOVE"); pump(60); c.r.press("DONE"); pump(20); CHECK(!was && !text(saved(c.r.p)).contains("PnordeBass"), "REMOVE leaves no trace");
    }
    {   // CANCEL and LIVE
        Bass c(12); auto& q = *c.r.editor; q.dismissContainedPanel(); pump(5); c.r.p.setChordLaneShown(false); q.showRhythmPanel(2); pump(20); const auto before = q.bassNow(); const auto all = c.r.all();
        c.r.press("REROLL"); pump(60); CHECK(q.bassNow() != before && c.r.p.getChordLaneShown(), "written, and the CHORD lane is shown"); c.r.press("CANCEL"); pump(30);
        CHECK(q.bassNow() == before && !c.r.p.getChordLaneShown() && c.r.all() == all, "CANCEL");
        q.showRhythmPanel(2); pump(20); c.r.press("LIVE"); c.r.press("REROLL"); pump(80); CHECK(q.bassNow() == before, "LIVE off: nothing is written"); const auto wanted = c.tab().bass;
        c.r.press("DONE"); pump(30); CHECK(q.bassNow() == wanted, "DONE writes it");
        // LIVE off, a rhythm in STYLES and then a bass: DONE writes both
        q.showRhythmPanel(0); pump(20); CHECK(!c.tab().live.getToggleState(), "LIVE stays off"); c.r.press("REROLL"); pump(30); const auto made = c.tab().output; c.r.press("BASS"); pump(20); c.r.press("REROLL"); pump(30); const auto bassMade = c.tab().bass;
        CHECK(c.r.all() == all, "still nothing"); c.r.press("DONE"); pump(30); CHECK(c.r.all() != all && q.bassNow() == bassMade, "both");
        int different = 0; for (int s = 0; s < made.front().length; ++s) different += made.front().gates[size_t(s)] != c.r.p.getStepEnabled(s); CHECK(different == 0, "the rhythm of STYLES: " << different);
    }
    {   // BACK goes back one step at a time, also past REMOVE and a note drawn by hand
        Bass c(20); auto& w = c.tab(); std::vector<PnordeBassLines::Setting> steps { w.bass }; const auto settle = [&w] { pump(560); for (int i = 0; i < 100 && w.quiet < 12; ++i) pump(50); };      // (on a slow computer the 0.4 s of calm take longer)
        c.r.press("REROLL"); settle(); steps.push_back(w.bass); c.r.press("VARY"); settle(); steps.push_back(w.bass);
        w.bassLow.setValue(33, juce::sendNotificationSync); settle(); steps.push_back(w.bass); c.r.press("REMOVE"); settle(); steps.push_back(w.bass);
        for (size_t i = steps.size() - 1; i-- > 0;) { c.r.press("UNDO", "REROLL"); pump(60); CHECK(w.bass.cells == steps[i].cells && w.bass.on == steps[i].on && w.bass.lowest == steps[i].lowest, "BACK to " << i); }
    }
    // what this PNORDE plays belongs to the whole song, not to a Quick Program
    p.setBassPart(P::onlyTheBass); p.selectProgram(2); pump(30); CHECK(p.getBassPart() == P::onlyTheBass, "for all Programs"); { Rig other; load(other.p, saved(p)); CHECK(other.p.getBassPart() == P::onlyTheBass, "and saved"); }
    std::cout << "Saving, Undo, BACK, CANCEL, LIVE and the four Quick Programs\n";
}

// ---- c: who plays what, and nothing hangs -------------------------------------------------------------------------------
static std::vector<std::string> messages(Rig& r, double beats, int without)
{
    std::vector<std::string> out;
    for (const auto& [at, m] : r.listen(beats))
    {
        if (m.isNoteOnOrOff() && m.getChannel() == without) continue;
        std::string s = std::to_string(juce::roundToInt(at * 24000.0)); for (int i = 0; i < m.getRawDataSize(); ++i) s += " " + std::to_string(m.getRawData()[i]); out.push_back(s);
    }
    return out;
}
static void whoPlays()
{
    for (int genre : { 0, 4, 12, 30, 45 })
    {
        Bass b(genre, genre); auto& p = b.r.p; b.r.editor->dismissContainedPanel(); pump(5); for (int s = 0; s < 16; ++s) p.setStepEnabled(s, s % 3 == 0);
        const auto plain = messages(b.r, 16.0, 0);
        b.r.editor->showRhythmPanel(2); pump(10); b.tab().bassChannelBox.setSelectedId(17, juce::sendNotificationSync); b.r.press("REROLL"); pump(60); b.r.press("DONE"); pump(20);
        CHECK(messages(b.r, 16.0, 16) == plain, "the rest of the song is exactly what it was"); const auto bass = b.song(16.0);
        p.setBassPart(P::allButTheBass); CHECK(messages(b.r, 16.0, 0) == plain, "ALL BUT THE BASS = the song without a bass");
        p.setBassPart(P::onlyTheBass); int others = 0, notes = 0;
        for (const auto& [at, m] : b.r.listen(16.0)) { if (m.isNoteOn() && m.getChannel() == 16) ++notes; else if (!m.isNoteOff() && !(m.isController() && (m.getControllerNumber() >= 120 || m.getControllerValue() == 0))) ++others; }
        CHECK(others == 0 && notes >= int(bass.size()) - 1, "ONLY THE BASS: " << notes << " notes, " << others << " other things");
        p.setBassPart(P::bassAndAll);
        // after anything that can happen in the middle of a note, every note has ended
        for (int what = 0; what < 9; ++what)
        {
            const auto song = saved(p); std::array<int, 128> on {}; juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; bool stopped = false;
            for (int block = 0; block < 700; ++block)
            {
                if (block == 333)
                {
                    if (what == 0) stopped = true; else if (what == 1) p.setBassOn(false); else if (what == 2) p.setChordLaneShown(false); else if (what == 3) p.setBassPart(P::allButTheBass); else if (what == 4) p.setKeysThru(true);
                    else if (what == 5) p.requestMidiPanic(); else if (what == 6) p.setPlayEnabled(false); else if (what == 7) p.selectProgram(3); else for (int i = 0; i < 128; ++i) p.setBassCell(i, 0);
                }
                b.r.head.info.setIsPlaying(!stopped); b.r.head.info.setPpqPosition(block * 0.02); midi.clear(); p.processBlock(audio, midi);
                for (const auto m : midi) { const auto x = m.getMessage(); if (x.getChannel() != 16) continue; if (x.isNoteOn()) ++on[size_t(x.getNoteNumber())]; else if (x.isNoteOff()) --on[size_t(x.getNoteNumber())]; else if (x.isController() && x.getControllerNumber() == 123) on.fill(0); }
                if (block == 340 && what != 5 && what != 7) for (int n = 0; n < 128; ++n) CHECK(on[size_t(n)] <= 0, "note " << n << " hangs after " << what);
            }
            b.r.head.info.setIsPlaying(false); midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) { const auto x = m.getMessage(); if (x.getChannel() == 16 && x.isNoteOff()) --on[size_t(x.getNoteNumber())]; }
            for (int n = 0; n < 128; ++n) CHECK(on[size_t(n)] <= 0, "note " << n << " hangs at the end, " << what);
            p.setPlayEnabled(true); load(p, song); pump(5); CHECK(b.song(16.0).size() == bass.size(), "and it plays again after " << what);
        }
        // a new channel in the middle: the old note ends where it began
        p.setBassChannel(16); std::map<std::pair<int, int>, int> on; juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi;
        for (int block = 0; block < 500; ++block)
        {
            if (block % 37 == 20) p.setBassChannel(9 + block % 7);
            b.r.head.info.setIsPlaying(block < 499); b.r.head.info.setPpqPosition(block * 0.02); midi.clear(); p.processBlock(audio, midi);
            for (const auto m : midi) if (const auto x = m.getMessage(); x.getChannel() >= 9 && x.isNoteOnOrOff()) on[{ x.getChannel(), x.getNoteNumber() }] += x.isNoteOn() ? 1 : -1;
        }
        for (const auto& [where, count] : on) CHECK(count <= 0, "channel " << where.first << " note " << where.second << " hangs");
    }
    std::cout << "ONLY THE BASS, ALL BUT THE BASS, nothing hangs, nothing else changes\n";
}

// ---- d: the mouse ------------------------------------------------------------------------------------------------------------
static void mouse()
{
    Bass b(10); auto& w = b.tab(); const auto g = w.bassGrid(); CHECK(g.getWidth() > 700.0f && g.getHeight() > 150.0f, "room to draw");
    const auto at = [&](double beat, int note) { return juce::Point<float>(w.bassX(beat) + 1.5f, w.bassY(note) + w.bassRow() * 0.5f); };
    // the first note of an empty picture
    const auto root = PnordeBass::place(w.bassAround.song.chords[0].harmony.root, 28); auto p0 = at(0.0, root); b.r.click(p0.x, p0.y);
    CHECK(w.bassHeard.size() >= 1 && w.bassHeard[0].note == root && w.bass.on && w.bassOwn, "a click makes a note"); const auto count = [&] { int n = 0; for (int i = 0; i < w.bass.length; ++i) n += PnordeBass::isNote(w.bass.cells[size_t(i)]); return n; };
    CHECK(count() == 1, "one note");
    b.r.drag(at(2.0, root + 7), at(2.9, root + 7), "VARY"); CHECK(count() == 2 && w.bassNoteCells(8) == 4, "drag = longer: " << w.bassNoteCells(8) << " cells"); CHECK(PnordeBass::unpack(w.bass.cells[8]).role == PnordeBass::fifth, "it is the fifth");
    b.r.drag(at(2.2, root + 7), at(3.2, root + 12), "VARY"); CHECK(count() == 2 && w.bassNoteCells(12) == 4 && w.bass.cells[8] == 0, "moved"); { const auto c = PnordeBass::unpack(w.bass.cells[12]); CHECK(c.role == PnordeBass::root && c.octave == 1, "up to the octave"); }
    { const auto note = w.bassHeard[1]; const auto box = w.bassNoteBox(note); b.r.drag({ box.getRight() - 2.0f, box.getCentreY() }, { w.bassX(5.2), box.getCentreY() }, "VARY"); CHECK(w.bassNoteCells(12) == 9, "its end: " << w.bassNoteCells(12)); }
    { const auto spot = at(3.5, root + 12); b.r.click(spot.x, spot.y, true); CHECK(count() == 1, "right click removes it"); for (int i = 1; i < w.bass.length; ++i) CHECK(w.bass.cells[size_t(i)] == 0, "nothing is left of it"); }
    { const int loud = w.bassHeard[0].strength; CHECK(w.bassWheel(at(0.05, root), 1.0f) && w.bassHeard[0].strength > loud, "the wheel makes it louder"); }
    pump(60); CHECK(b.r.editor->bassNow() == w.bass, "written");
    // anything at all: the lane stays whole, and the picture is what would sound
    Dice dice(3); const float left = 0.0f, right = 922.0f;
    for (int i = 0; i < 2500; ++i)
    {
        const auto was = w.bass.cells; const int wasLength = w.bass.length; std::string did;
        const juce::Point<float> a(left + float(dice.below(int(right))), float(70 + dice.below(420))), c(left + float(dice.below(int(right))), float(70 + dice.below(420)));
        if (dice.below(3) == 0) b.r.click(a.x, a.y, dice.below(4) == 0); else b.r.drag(a, c, "VARY");
        if (i % 9 == 0) w.bassWheel(a, dice.below(2) ? 1.0f : -1.0f);
        if (i % 50 == 0) b.r.press(dice.below(2) ? "REROLL" : "VARY");
        if (i % 97 == 0) w.bassLong.setValue(dice.below(101), juce::sendNotificationSync);
        bool before = false; for (int k = 0; k < w.bass.length; ++k) { const int cell = w.bass.cells[size_t(k)]; before = PnordeBass::isHold(cell) ? before : PnordeBass::isNote(cell); }      // the last note may ring on into cell 1
        for (int k = 0; k < w.bass.length; ++k) { const int cell = w.bass.cells[size_t(k)]; if (PnordeBass::isHold(cell)) if (!before) { std::string x, y; for (int q = 0; q < w.bass.length; ++q) { x += std::to_string(was[size_t(q)]) + " "; y += std::to_string(w.bass.cells[size_t(q)]) + " "; } CHECK(before, "round " << i << " (" << a.x << "," << a.y << " to " << c.x << "," << c.y << "), a hold without a note in cell " << k << " of " << w.bass.length << ", was " << wasLength << "\n   " << x << "\n   " << y); return; } before = PnordeBass::isHold(cell) ? before : PnordeBass::isNote(cell); }
        for (const auto& n : w.bassHeard) CHECK(n.note >= w.bass.lowest && n.note <= 127 && n.end > n.start, "note " << n.note);
        if (failures > 20) return;
        if (i % 100 == 0) { pump(40); w.createComponentSnapshot(w.getLocalBounds(), true, 0.4f); CHECK(b.r.editor->bassNow().cells == w.bass.cells, "written"); }
    }
    b.r.press("HEAR IT"); CHECK(w.bassHearing && b.r.p.preview().playing(), "HEAR IT"); juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; int heard = 0; b.r.head.info.setIsPlaying(false);
    for (int i = 0; i < 800; ++i) { midi.clear(); b.r.p.processBlock(audio, midi); for (const auto m : midi) heard += m.getMessage().isNoteOn(); if (i % 100 == 50) { b.r.press("REROLL"); pump(40); } }
    CHECK(heard > 20, "it sounds while the DAW stands still: " << heard); CHECK(b.r.p.preview().playing(), "and goes on through changes"); b.r.press("STYLES"); CHECK(!b.r.p.preview().playing(), "another tab stops it");
    b.r.press("BASS"); b.r.press("HEAR IT"); b.r.editor->dismissContainedPanel(); pump(20); CHECK(!b.r.p.preview().playing(), "closing stops it");
    {   // no chords at all
        Rig r; r.editor->showRhythmPanel(2); pump(10); auto& e = *dynamic_cast<R*>(r.panelWith("REROLL")); CHECK(e.bassAround.song.chords.empty() && e.bassMakeChords.isVisible(), "MAKE CHORDS"); r.press("REROLL"); pump(60); CHECK(e.bass.anyNote(), "a bass on the key note");
        const int key = r.p.getKey(); for (const auto& n : e.bassHeard) if (std::abs(n.start / 4.0 - std::round(n.start / 4.0)) < 1.0e-6) CHECK(PnordeBass::pc(n.note) == key, "the key note");
        r.press("MAKE CHORDS"); pump(60); CHECK(r.panelWith("APPLY") != nullptr, "COMPOSITION opens");
    }
    std::cout << "2500 things done with the mouse\n";
}

// ---- e: VARY ---------------------------------------------------------------------------------------------------------------------
static void alwaysNew(int part, int parts)
{
    int pressed = 0; std::map<int, int> again;
    for (int style = part; style < PnordeRhythm::styleCount(); style += parts)
    {
        Rig r; r.editor->showRhythmPanel(0); pump(5); auto& w = *dynamic_cast<R*>(r.panelWith("REROLL")); w.stopTimer(); w.chooseStyle(style + 1);
        for (int seed = 0; seed < 4; ++seed)
        {
            if (seed > 0) { w.options.seed = std::uint32_t(style * 71 + seed * 13 + 1); w.options.twist = 0; w.changed(); }
            std::set<std::string> heard { w.heard() };
            for (int i = 0; i < 14; ++i) { w.vary(); ++pressed; if (!heard.insert(w.heard()).second) ++again[style]; }
        }
    }
    int all = 0; for (const auto& [style, n] : again) { all += n; if (n > 4) std::cout << "   " << PnordeRhythm::style(style).name << ": " << n << " of 56 heard before\n"; }
    CHECK(all * 200 <= pressed, "VARY repeated itself " << all << " times in " << pressed);
    if (part == 0)
    {
        Rig r; r.editor->showRhythmPanel(1); pump(5); auto& w = *dynamic_cast<R*>(r.panelWith("REROLL")); w.stopTimer(); int twice = 0;
        for (int start = 0; start < 12; ++start) { w.rollRings(false); std::set<std::string> heard { w.heard() }; for (int i = 0; i < 14; ++i) { w.vary(); ++pressed; if (!heard.insert(w.heard()).second) ++twice; } }
        CHECK(twice == 0, "EUCLIDEAN repeated itself " << twice << " times");
        // v0.19.0: one short ring alone has few patterns near by: VARY has to walk further, not repeat one
        twice = 0; for (int start = 0; start < 60; ++start) { for (size_t k = 0; k < w.rings.size(); ++k) w.rings[k].on = k == 0; w.rollRings(false); w.rings[0].steps = 8 + start % 3 * 4; w.rings[0].hits = 1 + start % 4; w.changed(); std::set<std::string> heard { w.heard() }; for (int i = 0; i < 14; ++i) { w.vary(); ++pressed; if (!heard.insert(w.heard()).second) ++twice; } }
        CHECK(twice == 0, "one ring repeated itself " << twice << " times");
        Bass b(10); auto& t = b.tab(); t.stopTimer(); twice = 0;
        for (int idea = 0; idea < PnordeBassLines::ideaCount; ++idea) { t.chooseIdea(idea); std::set<std::array<int, 128>> heard { t.bass.cells }; for (int i = 0; i < 70; ++i) { t.varyBass(); ++pressed; if (!heard.insert(t.bass.cells).second) ++twice; } }
        CHECK(twice == 0, "BASS repeated itself " << twice << " times");
    }
    std::cout << "VARY pressed " << pressed << " times, heard before: " << all << "\n";
}

// ---- f: the text that seemed burned into the chords ----------------------------------------------------------------------------------
static void noTextOverChords()
{
    // MELODY ONLY with "over my CHORD lane": the chords of COMPOSITION rest. They are drawn dimmer, but nothing may be written
    // across them. (Until v0.16.0 a sentence lay over them, on every page, and it was there again after closing and opening.)
    using W = PnordeComposerPanel; const auto strip = [](W& w, bool likeBefore = false)
    {   // how many sharp edges there are in the picture of the chords: letters are nothing but edges
        const int from = w.page == W::strumPage ? 140 : 126;      // v0.20.0: below the buttons of SHOW, they are letters too
        auto image = w.createComponentSnapshot({ 28, from, 866, 197 - from }, true, 1.0f); int edges = 0;
        if (likeBefore) { juce::Graphics g(image); g.setColour(image.getPixelAt(40, image.getHeight() - 11).getPerceivedBrightness() > 0.5f ? juce::Colours::black : juce::Colours::white); g.setFont(13.0f);
                          g.drawText("MELODY over your CHORD lane (switch that off on the MELODY page to use these chords)", image.getBounds(), juce::Justification::centred); }
        for (int y = 0; y < image.getHeight(); ++y) for (int x = 1; x < image.getWidth(); ++x)
            edges += std::abs(image.getPixelAt(x, y).getPerceivedBrightness() - image.getPixelAt(x - 1, y).getPerceivedBrightness()) > 0.12f;
        return edges;
    };
    for (int theme : { 0, 5, 11 })
    {
        Composer c("v=1\nseed=5\ngenre=11\nperformer=10\nkey=1\nscale=2\nstrums=0\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,", theme);
        c.press("APPLY"); pump(10); c.r.editor->dismissContainedPanel(); c.r.editor->showBandPanel(); pump(20);
        std::map<int, int> normal; for (int page : W::tabOrder) { c.panel().setPage(W::Page(page)); pump(5); normal[page] = strip(c.panel()); CHECK(normal[page] > 100, "names on the chords"); CHECK(!c.panel().useThese.isVisible(), "nothing to switch back"); }
        c.panel().setPage(W::melodyPage); c.panel().mode.setSelectedId(PnordeBand::melodyOnly + 1, juce::sendNotificationSync); c.panel().overLane.setToggleState(true, juce::sendNotificationSync); if (c.panel().overLane.onClick) c.panel().overLane.onClick();
        pump(20); CHECK(c.panel().overLaneNow(), "the melody follows the CHORD lane now"); c.press("APPLY"); pump(10);
        for (int visit = 0; visit < 2; ++visit)
        {
            for (int page : W::tabOrder)
            {
                auto& w = c.panel(); w.setPage(W::Page(page)); pump(5); CHECK(w.overLaneNow(), "still so, visit " << visit); const int edges = strip(w);
                CHECK(edges <= normal[page] + normal[page] / 20, "page " << page << ", visit " << visit << ": something is written over the chords: " << edges << " edges, normally " << normal[page]);
                CHECK(strip(w, true) > normal[page] + normal[page] / 20, "this test would not notice a sentence on page " << page);
                CHECK(w.useThese.isVisible() == (page != W::melodyPage), "the button that switches back, page " << page);
            }
            c.r.editor->dismissContainedPanel(); pump(5); c.r.editor->showBandPanel(); pump(20);      // closed and opened again: the setting is saved with the song
        }
        c.panel().setPage(W::chordsPage); pump(5); c.press("USE THESE CHORDS"); pump(20); CHECK(!c.panel().overLaneNow() && !c.panel().useThese.isVisible(), "switched back"); const int edges = strip(c.panel());
        CHECK(std::abs(edges - normal[W::chordsPage]) <= normal[W::chordsPage] / 20, "the chords look as before: " << edges << " and " << normal[W::chordsPage]);
    }
    std::cout << "Nothing is written over the chords of COMPOSITION\n";
}

static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    const auto save = [&](Rig& r, const juce::String& name)
    { pump(60); r.editor->scrollY = r.editor->targetScrollY = r.editor->maxScroll(); r.editor->resized(); const auto image = r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f); const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out); };
    for (int theme : { 0, 5, 11 })
    {
        const auto t = "_" + juce::String(theme);
        { Bass b(0, 0, 0, theme); save(b.r, "tab_empty" + t); b.r.press("REROLL"); b.tab().bassLine = 300.0f; save(b.r, "tab_funk" + t); b.r.press("DONE"); pump(400); save(b.r, "main_strip" + t); b.r.p.setStrumShown(true); b.r.editor->resized(); save(b.r, "main_strum" + t); }
        if (theme == 0)
        {
            { Bass b(4, 1); const auto card = R::bassCard(PnordeBassLines::walking).toFloat().getCentre(); b.r.click(card.x, card.y); save(b.r, "tab_walking"); }
            { Bass b(22, 3); b.r.press("REROLL"); b.r.click(100.0f, 200.0f); save(b.r, "tab_long"); }
            { Rig r; r.editor->showRhythmPanel(2); save(r, "tab_nochords"); }
            for (const auto size : { juce::Point<int>(960, 760), juce::Point<int>(2200, 1300) })
            {
                Bass b(12, 1); b.r.editor->setSize(size.x, size.y); b.r.press("REROLL"); save(b.r, "tab_" + juce::String(size.x)); b.r.press("DONE"); save(b.r, "main_" + juce::String(size.x));
            }
            { Bass b(10, 0, 0, 0, true, false); pump(300); b.r.p.setStrumShown(false); b.r.editor->resized(); save(b.r, "main_chip"); { Rig r; r.editor->showHelpPanel(); save(r, "help"); } b.r.p.setStrumShown(true); b.r.editor->resized(); save(b.r, "main_chip_strum"); }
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
    const auto wanted = [&](const char* group) { return only.isEmpty() || only.contains(group); };
    if (wanted("a")) sameEverywhere(part - 1, parts);
    if (wanted("b")) saving();
    if (wanted("c")) whoPlays();
    if (wanted("d")) mouse();
    if (wanted("e")) alwaysNew(part - 1, parts);
    if (wanted("f")) noTextOverChords();
    PolyrhythmMIDIEditor::midiClipFolder().deleteRecursively();           // the clips of this test, beside its own settings
    if (failures == 0) std::cout << "PASS: v0.17.0 bass lane\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
