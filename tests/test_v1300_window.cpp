// v0.13.0 through the REAL editor and the real processor: PLAY with its strum, choosing
// patterns, big chord pictures, the easier VOICES page, EXPRESS and the GUIDE.
//   (no arguments)            every check, one after the other
//   --only a|b|c|d|e|f        one group; the test script runs the groups side by side
//   --pictures <folder> <n>   pictures only (0 other windows, 1.. COMPOSITION in a theme)
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <set>

static void save(const Rig& r, const juce::File& folder, const juce::String& name)
{
    pump(60);
    const auto image = r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f);
    const auto file = folder.getChildFile("v0130_" + name + ".png");
    file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out);
}

// The sound card of the test: blocks of 480 samples, the DAW stopped or running.
struct Listener
{
    Rig& r;
    juce::AudioBuffer<float> audio { 2, 480 };
    juce::MidiBuffer midi;
    double ppq = 0.0;
    std::map<std::pair<int, int>, int> open;          // channel, note -> how often on
    std::vector<std::pair<double, juce::MidiMessage>> heard;
    double now = 0.0;                                 // quarter notes at 120
    std::vector<juce::MidiMessage> keys;              // what somebody plays on a keyboard in the next block
    std::map<int, int> latest;                        // controller -> where the synth has it now
    explicit Listener(Rig& rig) : r(rig) { r.head.info.setBpm(120.0); r.head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); }
    void run(double beats, bool rolling = false)
    {
        const double each = 480.0 / 48000.0 * 2.0;
        for (int b = 0; b < juce::roundToInt(beats / each); ++b)
        {
            r.head.info.setIsPlaying(rolling); r.head.info.setPpqPosition(ppq);
            midi.clear();
            for (const auto& k : keys) midi.addEvent(k, 0);
            keys.clear();
            r.p.processBlock(audio, midi);
            for (const auto m : midi)
            {
                const auto e = m.getMessage();
                if (e.isNoteOn()) ++open[{ e.getChannel(), e.getNoteNumber() }];
                else if (e.isNoteOff()) { auto& n = open[{ e.getChannel(), e.getNoteNumber() }]; n = std::max(0, n - 1); }
                else if (e.isAllNotesOff() || e.isAllSoundOff()) open.clear();
                if (e.isController()) latest[e.getControllerNumber()] = e.getControllerValue();
                heard.push_back({ now + m.samplePosition / 480.0 * each, e });
            }
            now += each; if (rolling) ppq += each;
        }
    }
    int ringing() const { int n = 0; for (const auto& [k, v] : open) n += v; return n; }
    int notes() const { int n = 0; for (const auto& [at, m] : heard) n += m.isNoteOn(); return n; }
    void forget() { heard.clear(); }
    // Every value of a controller, in order. cc 128 = pressure of the channel, 129 = pressure of single notes.
    std::vector<int> values(int cc) const
    {
        std::vector<int> v;
        for (const auto& [at, m] : heard)
        {
            if (cc < 128 && m.isControllerOfType(cc)) v.push_back(m.getControllerValue());
            if (cc == 128 && m.isChannelPressure()) v.push_back(m.getChannelPressureValue());
            if (cc == 129 && m.isAftertouch()) v.push_back(m.getAfterTouchValue());
        }
        return v;
    }
    static int span(const std::vector<int>& v) { return v.empty() ? 0 : *std::max_element(v.begin(), v.end()) - *std::min_element(v.begin(), v.end()); }
};

// ---- a: PLAY ------------------------------------------------------------------------------------------
static void playing()
{
    {   // the DAW stands still, and the strum can be heard: the same notes as the .mid file
        Composer c("v=1\nseed=5\ngenre=11\nperformer=2\nkey=1\nscale=3\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,");
        Listener ear(c.r); ear.run(0.2); ear.forget();
        const auto lanes = c.r.all();
        const auto file = PnordeMidiExport::renderChords(c.panel().preview(), 120.0);
        std::multiset<int> inFile; for (const auto& n : file) inFile.insert(n.note);
        CHECK(file.size() > 16, "a strum, not four chords: " << file.size());
        c.press("PLAY");
        ear.run(15.9);
        std::multiset<int> played; for (const auto& [at, m] : ear.heard) if (m.isNoteOn()) played.insert(m.getNoteNumber());
        CHECK(played == inFile, "one time round = the .mid file: " << played.size() << " / " << inFile.size());
        const double before = ear.now; ear.forget(); ear.run(4.0);
        CHECK(ear.notes() >= 3, "and round again"); juce::ignoreUnused(before);
        c.press("STOP"); ear.run(0.3);
        CHECK(ear.ringing() == 0, "STOP leaves nothing ringing: " << ear.ringing());
        ear.forget(); ear.run(2.0); CHECK(ear.notes() == 0, "and it is silent");
        CHECK(c.r.all() == lanes, "PLAY writes nothing");
        // v0.16.0 STRUM off: BLOCK chords, one after the other (before that a switch WITH RHYTHM)
        c.press("STRUM"); CHECK(c.value("withRhythm") == "0" && c.value("strums") == "0", "remembered");
        ear.forget(); c.press("PLAY"); ear.run(15.8); c.press("STOP"); ear.run(0.3);
        int size = 0; for (int i = 0; i < 4; ++i) size += c.panel().voices[size_t(i)].count;
        CHECK(ear.notes() == size, "plain chords: " << ear.notes() << " / " << size);
        CHECK(ear.ringing() == 0, "nothing hangs");
        c.press("STRUM");
        // changes while it plays; the page can be changed too
        c.press("PLAY"); ear.run(3.0);
        c.press("GENERATE"); ear.run(3.0); c.press("3  STRUM"); c.press("NEW PERFORMANCE"); ear.run(3.0); c.press("2  VOICES"); c.press("NEXT WAY"); ear.forget(); ear.run(4.0);
        CHECK(ear.notes() > 3 && c.panel().sounding == PnordeComposerPanel::theSong, "still playing");
        // a click on a chord goes on from there
        c.press("1  CHORDS");
        const int last = c.chords().size() - 1;
        c.click(c.block(last).getCentre()); ear.run(0.1); pump(80);
        CHECK(c.panel().playingBlock == last, "from chord " << last << ", not " << c.panel().playingBlock);
        c.press("CLEAR"); ear.run(0.3);
        CHECK(ear.ringing() == 0 && c.panel().sounding == PnordeComposerPanel::nothing, "no chords, no sound");
        c.press("UNDO"); c.press("PLAY"); ear.run(1.0);
        for (int i = 0; i < 60 && ear.ringing() == 0; ++i) ear.run(0.05);          // between two short strokes nothing rings (v0.14.0: NEW PERFORMANCE chose any strum)
        CHECK(ear.ringing() > 0, "it sounds");
        c.r.editor->dismissContainedPanel(); pump(20); ear.run(0.3);
        CHECK(ear.ringing() == 0, "closing the window stops it: " << ear.ringing());
        ear.forget(); ear.run(2.0); CHECK(ear.notes() == 0, "silent");
    }
    for (int out : { int(PnordeTuningOutput::standard), int(PnordeTuningOutput::polyAT), int(PnordeTuningOutput::mpe), int(PnordeTuningOutput::keymap) })
    {   // the DAW plays PNORDE's own lanes: they keep quiet while you listen to something else, and come back
        Composer c("v=1\nseed=5\ngenre=11\nperformer=2\nkey=1\nscale=3\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,");
        c.r.p.setOutputMode(out);
        c.press("APPLY");
        Listener ear(c.r); ear.run(8.0, true);
        CHECK(ear.notes() > 6, "OUT " << out << ": the lanes play");
        c.press("CLEAR"); c.click(Composer::cell(1, 1));                    // C#m: no note of the lanes' chords is in the way
        c.press("PLAY"); ear.run(0.5, true); ear.forget(); ear.run(7.0, true);
        int foreign = 0, n = 0;
        for (const auto& [at, m] : ear.heard) if (m.isNoteOn()) { ++n; if (out != PnordeTuningOutput::keymap) { const int pc = m.getNoteNumber() % 12; foreign += pc != 1 && pc != 4 && pc != 8; } }
        CHECK(n > 3 && foreign == 0, "OUT " << out << ": only the preview: " << n << " notes, " << foreign << " of the lanes");
        c.press("STOP"); ear.run(4.0, true); ear.forget(); ear.run(4.0, true);
        CHECK(ear.notes() > 3, "OUT " << out << ": the lanes are back");
        ear.run(1.0, false); CHECK(ear.ringing() == 0, "OUT " << out << ": nothing hangs, " << ear.ringing());
    }
    {   // KEYS THRU switched on in the middle of a note
        Rig r; for (int i = 0; i < 16; ++i) { r.p.setStepEnabled(i, true); r.p.setLaneValue(4, i, 100); }
        Listener ear(r); ear.run(1.3, true);
        r.p.setKeysThru(true); ear.run(1.0, true);
        CHECK(ear.ringing() == 0, "the melody note ends: " << ear.ringing());
        r.p.setKeysThru(false); ear.run(1.0, true); CHECK(ear.notes() > 1, "and the melody comes back"); ear.run(0.5, false);
        CHECK(ear.ringing() == 0, "stop");
    }
    {   // the line next to APPLY
        Composer c(pianoPop);
        CHECK(c.panel().written == PnordeComposerPanel::notYet, "nothing written yet");
        c.press("APPLY"); CHECK(c.panel().written == PnordeComposerPanel::inLanes, "written");
        c.press("3  STRUM"); c.press("5  LEARN"); c.press("1  CHORDS"); CHECK(c.panel().written == PnordeComposerPanel::inLanes, "looking around changes nothing");
        c.press("RICHER"); CHECK(c.panel().written == PnordeComposerPanel::changedSince, "changed");
        c.press("UNDO"); CHECK(c.panel().written == PnordeComposerPanel::inLanes, "and back");
        c.r.editor->dismissContainedPanel(); pump(20); c.r.editor->showBandPanel(); pump(20);
        CHECK(c.panel().written == PnordeComposerPanel::inLanes, "remembered with the project");
    }
}

// ---- b: choosing strum patterns ---------------------------------------------------------------------
static void patterns()
{
    const char* guitar = "v=1\nseed=5\ngenre=11\nperformer=2\nkey=1\nscale=3\ncomplexity=60\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,";
    {   // the first chord: open the list, choose, hear, UNDO (v0.18.0: a card for every chord, before that MAIN / VARIATION / FILL)
        Composer c(guitar); auto& w = c.panel();
        Listener ear(c.r); ear.run(0.1);
        c.press("3  STRUM");
        const int before = w.strumOf(0);
        c.click(PnordeComposerPanel::cardStrumBox(w.songCardBounds(0)).getCentre());
        CHECK(w.picker.isVisible() && w.picker.shown() > 0, "the page with all patterns is open");
        CHECK(!w.picker.cardOf(before).isEmpty(), "the pattern of now can be seen");
        w.picker.clearFilters();
        std::set<int> all; int other = -1;
        for (int row : w.picker.rows) { const int p = w.picker.all[size_t(row)].pattern; all.insert(p); CHECK(PnordeFlow::usable(p, w.result.performer, w.meterNow), "usable " << p); if (p != before && other < 0 && !PnordeStrum::isEditable(p)) other = p; }
        CHECK(all.size() > 12 && int(all.size()) == w.picker.shown(), "every pattern once: " << all.size());
        for (int s = 0; s < 8; ++s) { w.picker.wantTags = s; w.picker.show(); w.picker.createComponentSnapshot(w.picker.getLocalBounds(), true, 0.25f); }      // v0.14.0: filters instead of shelves
        w.picker.clearFilters();
        w.pickRhythm(other); ear.forget(); ear.run(2.0);
        CHECK(w.strumOf(0) == other && w.isLocked(0) && !w.isLocked(1) && c.chords().blocks[0].rhythm == PnordeBand::rhythmFor(other, PnordeBand::guitar), "chosen");
        CHECK(ear.notes() > 0 && w.sounding == PnordeComposerPanel::aRhythm, "and heard");
        w.pickRhythm(other); ear.run(0.2); CHECK(w.sounding == PnordeComposerPanel::nothing && ear.ringing() == 0, "the same again = stop");
        w.pickRhythm(-1); CHECK(w.strumOf(0) == before && c.chords().blocks[0].rhythm == 0, "the style chooses again");
        w.pickRhythm(other); w.closePicker(); ear.run(0.3); CHECK(ear.ringing() == 0 && !w.picker.isVisible(), "DONE");
        c.press("UNDO"); CHECK(w.strumOf(0) == before, "UNDO brings the old strum back"); c.press("REDO"); CHECK(w.strumOf(0) == other, "REDO");
        // the triangle: only listening
        c.click(PnordeComposerPanel::cardHearBox(w.songCardBounds(1)).getCentre()); ear.forget(); ear.run(2.0);
        CHECK(ear.notes() > 0 && !w.picker.isVisible() && w.heardCard == 1, "the triangle plays the second chord");
        c.click(PnordeComposerPanel::cardHearBox(w.songCardBounds(1)).getCentre()); ear.run(0.2); CHECK(ear.ringing() == 0 && w.sounding == PnordeComposerPanel::nothing, "and stops it");
        // another meter: a 4/4 strum waits until it fits again
        auto* meter = c.control<juce::ComboBox>("How many beats a bar has.");
        meter->setSelectedId(PnordeMeter::m34 + 1, juce::sendNotificationSync);
        CHECK(PnordeFlow::fitsMeter(w.strumOf(0), PnordeMeter::m34), "3/4 gets a strum in 3/4");
        meter->setSelectedId(PnordeMeter::m44 + 1, juce::sendNotificationSync);
        CHECK(w.strumOf(0) == other, "and 4/4 the one you chose");
    }
    {   // one chord with its own strum
        Composer c(guitar); auto& w = c.panel();
        c.press("3  STRUM");
        CHECK(w.slotBlock.size() == w.result.chords.size() && w.slotBlock.back() == 3, "slots know their chord");
        w.openPicker(2); CHECK(w.picker.isVisible() && w.selected == 2, "for the third chord");
        int other = -1;
        w.picker.clearFilters();
        for (int row : w.picker.rows) if (const int p = w.picker.all[size_t(row)].pattern; p != w.result.mainPattern && p != w.result.variationPattern && p != w.result.fillPattern && !PnordeStrum::isEditable(p)) other = p;
        w.pickRhythm(other); w.closePicker();
        const auto strums = [&] { std::vector<int> v; for (const auto& s : w.result.chords) v.push_back(PnordeStrum::patternOf(s.strumPacked)); return v; };
        for (size_t s = 0; s < w.slotBlock.size(); ++s) CHECK((strums()[s] == other) == (w.slotBlock[s] == 2), "only the third chord, slot " << s);
        CHECK(w.result.chords[2].role == 3, "its own");
        w.edit([&] { w.prog.blocks[0].rhythm = 3; }); CHECK(strums()[0] == w.result.fillPattern, "songs from before v0.18.0: FILL on the first chord");
        // it moves and copies with its chord, and it is saved
        c.press("1  CHORDS"); c.drag(c.block(2).getCentre(), { c.block(0).getX() + 4.0f, 160.0f });
        CHECK(c.names() == "F | C | Am | G" && strums()[0] == other && strums()[1] == w.result.fillPattern, c.names());
        const auto blocks = c.value("blocks");
        CHECK(blocks == juce::String(PnordeProgression::Progression::decode(blocks.toStdString()).encode()), "the same after saving: " << blocks);
        c.press("APPLY");
        CHECK(PnordeStrum::patternOf(c.r.p.getStrumStep(0)) == other, "in the STRUM lane");
        c.r.editor->dismissContainedPanel(); pump(20); c.r.editor->showBandPanel(); pump(20);
        CHECK(c.panel().prog.blocks[0].rhythm == PnordeBand::ownRhythm + other, "and with the project");
        // a piano cannot strum: it uses its own until the guitar is back
        auto* player = c.control<juce::ComboBox>("Who plays");
        player->setSelectedId(PnordeBand::piano + 1, juce::sendNotificationSync);
        { const int now = PnordeStrum::patternOf(c.panel().result.chords[0].strumPacked); CHECK(now != other && PnordeFlow::usable(now, PnordeBand::piano, PnordeMeter::m44), "piano: " << PnordeStrum::pattern(now).name); }
        player->setSelectedId(PnordeBand::guitar + 1, juce::sendNotificationSync);
        CHECK(PnordeStrum::patternOf(c.panel().result.chords[0].strumPacked) == other, "guitar again");
    }
    for (const char* broken : { "0,0,0,0,-1,4,,,0,99999", "0,0,0,0,-1,4,,,0,-5", "0,0,0,0,-1,4,,,,7", "0,0,0,0,-1,4,,,1,3,9,9" })
    { Composer c("v=1\nblocks=" + juce::String(broken)); CHECK(c.chords().size() == 1 && PnordeBand::validRhythm(c.chords().blocks[0].rhythm), broken); }
    for (int player = 1; player < PnordeBand::performerCount; ++player)       // every player has something to choose from in every meter
        for (int meter = 0; meter < PnordeMeter::count; ++meter)
        {
            Composer c("v=1\ngenre=11\nperformer=" + juce::String(player + 1) + "\nmeter=" + juce::String(meter + 1) + "\nblocks=0,0,0,0,-1,4,,;5,0,0,0,-1,4,,");
            auto& w = c.panel(); c.press("3  STRUM"); w.openPicker(0);
            w.picker.clearFilters();
            CHECK(w.picker.shown() >= 1, "player " << player << " meter " << meter);
            if (meter % 5 == 0) w.createComponentSnapshot(w.getLocalBounds(), true, 0.25f);
        }
}

static const char* guitarSong = "v=1\nseed=5\ngenre=4\nperformer=2\nkey=10\nscale=4\nselected=0\ncomplexity=60\nblocks=9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,;2,1,0,0,-1,4,,;7,0,0,0,-1,4,,";
static bool same(const PnordeVoiceLeading::Voicing& v, const PnordeProgression::Block& b)
{ return v.count == b.count && std::equal(v.notes.begin(), v.notes.begin() + v.count, b.notes.begin()); }

// ---- c: the big picture next to the mouse -------------------------------------------------------------
static void bigPictures()
{
    const auto opens = [](Composer& c, juce::Rectangle<float> small_, const juce::String& what, int wait = 300) -> bool
    {
        auto& w = c.panel();
        w.zoom.leave(); c.hover({ 450.0f, 640.0f }); pump(400);
        CHECK(!w.zoom.isVisible(), what << ": nothing before");
        c.hover(small_.getCentre());
        CHECK(!w.zoom.isVisible(), what << ": not at once, only when the mouse rests");
        pump(wait);
        CHECK(w.zoom.isVisible(), what << ": a big picture");
        if (!w.zoom.isVisible()) return false;
        auto* host = w.zoom.getParentComponent();
        CHECK(host->getLocalBounds().contains(w.zoom.getBounds()), what << ": completely inside " << w.zoom.getBounds().toString());
        const auto from = host->getLocalArea(&w, small_.toNearestInt());
        const auto cut = from.getIntersection(w.zoom.getBounds());
        CHECK(cut.isEmpty() || cut.getWidth() * cut.getHeight() < from.getWidth() * from.getHeight() / 3, what << ": beside the small one, not on it");
        CHECK(w.zoom.getWidth() * w.zoom.getHeight() > 3 * small_.getWidth() * small_.getHeight(), what << ": much bigger");
        bool ignored = true; for (auto p : { w.zoom.getBounds().getCentre(), w.zoom.getBounds().getTopLeft() + juce::Point<int>(30, 30) }) ignored &= host->getComponentAt(p) != &w.zoom;
        CHECK(ignored, what << ": clicks go through it");
        CHECK(w.zoom.shown().name.isNotEmpty() && w.zoom.shown().hint.isNotEmpty(), what << ": with words");
        w.zoom.createComponentSnapshot(w.zoom.getLocalBounds(), true, 0.5f);
        return true;
    };
    for (const char* memory : { guitarSong, pianoPop })
        for (int on : { 100, 1, 2, 3, 4, 5, 6 })                // LIKE MY PLAYER, then every instrument
        {
            Composer c(memory); auto& w = c.panel();
            c.press("5  LEARN"); c.press("LOOPS");
            w.learnOn.setSelectedId(on, juce::sendNotificationSync);
            const auto& chords_ = w.lessonChords;
            for (int i = 0; i < int(chords_.size()); i += int(chords_.size()) - 1)
                if (opens(c, w.cardBounds(i), "LEARN card " + juce::String(i)))
                {
                    const auto& card = w.zoom.shown(); const auto& v = w.lessonVoices[size_t(i)];
                    CHECK(card.name == w.nameOf(chords_[size_t(i)]) && card.picture.count == v.count && std::equal(v.notes.begin(), v.notes.begin() + v.count, card.picture.notes.begin()), "the notes that are played");
                    CHECK(int(card.notes.size()) == v.count && !card.rhythm, "every note explained");
                    bool root = false; for (const auto& n : card.notes) { root |= n.job == "root"; CHECK(n.name.isNotEmpty() && n.job.isNotEmpty(), "a name and a job"); }
                    CHECK(root, "one of them is the root");
                    if (v.strings && v.board.valid) CHECK(card.picture.board.valid && card.picture.board.fret == v.board.fret, "the same grip as on the card");
                }
            c.hover(w.cardBounds(1).getCentre()); pump(20);
            CHECK(w.zoom.isVisible() && w.zoom.shown().name == w.nameOf(chords_[1]), "the next card at once, without waiting");
            CHECK(w.getTooltip().isEmpty() || !w.hasZoom(w.spotAt(w.getMouseXYRelative().toFloat())), "no tooltip on top of it");      // getTooltip() asks for the real mouse, wherever it is
            c.hover({ 450.0f, 640.0f }); CHECK(!w.zoom.isVisible(), "away = closed");
            if (on != 100) continue;
            c.hover(w.cardBounds(1).getCentre()); pump(300); c.press("1  CHORDS"); CHECK(!w.zoom.isVisible(), "another page closes it");
            if (opens(c, PnordeComposerPanel::thisChordPicture(), "THIS CHORD")) CHECK(w.zoom.shown().name == w.nameOf(w.chordAt(w.selected)), "the selected chord");
            c.press("3  STRUM");
            for (int k = 0; k < 3; ++k) if (opens(c, PnordeComposerPanel::cardPictureBox(w.songCardBounds(k)), "STRUM card " + juce::String(k), 1000)) CHECK(w.zoom.shown().rhythm && w.zoom.shown().name == juce::String(PnordeStrum::pattern(w.strumOf(k)).name), "its rhythm: " << w.zoom.shown().name);
            w.openPicker(0); CHECK(!w.zoom.isVisible(), "the pattern page closes it");
            const int first = w.picker.all[size_t(w.picker.rows[0])].pattern;
            w.picker.onHover(first, w.picker.cardOf(first)); pump(300);
            CHECK(w.zoom.isVisible() && w.zoom.shown().rhythm && w.zoom.shown().name == juce::String(PnordeStrum::pattern(first).name), "a card of the pattern page");
            w.picker.onHover(-1, {}); CHECK(!w.zoom.isVisible(), "away = closed");
            w.closePicker(); c.press("2  VOICES");
            for (int k = 0; k < 2; ++k) if (opens(c, w.pictureBounds(k), "VOICES picture " + juce::String(k))) CHECK(w.zoom.shown().name == w.nameOf(w.chordAt(w.pictured(k))), "that chord");
            c.press("THIS CHORD");
            if (opens(c, w.shapeBounds(1), "a shape")) CHECK(w.zoom.shown().words.contains(PnordeShapeBook::nameOf(w.chordAt(w.selected), w.shapeList[1].voicing)), "it says what it is: " << w.zoom.shown().words);
        }
    {   // the wheel, a drag and closing the window
        Composer c(guitarSong); auto& w = c.panel(); c.press("5  LEARN"); c.press("LOOPS");
        c.hover(w.cardBounds(0).getCentre()); pump(300); CHECK(w.zoom.isVisible(), "open");
        const auto a = w.cardBounds(0).getCentre(); c.drag(a, { 200.0f, 160.0f }); CHECK(!w.zoom.isVisible(), "a drag closes it");
        c.hover({ 450.0f, 640.0f }); c.hover(a); pump(300); c.r.editor->dismissContainedPanel(); pump(30);
        CHECK(c.window() == nullptr, "closing the window takes it along");
    }
}

// ---- d: VOICES, the easy way -------------------------------------------------------------------------------
static void easyVoices()
{
    for (const char* memory : { pianoPop, guitarSong })
    {
        const bool guitar = memory == guitarSong;
        Composer c(memory); auto& w = c.panel();
        c.press("2  VOICES");
        CHECK(w.ways.size() >= 4, "ways through the song: " << w.ways.size());
        c.click(w.wayBounds(2).getCentre()); CHECK(w.chosenWay == 2 && c.value("way") == juce::String(w.ways[2].name), "a click takes a way");
        c.click(w.wayBounds(3).getCentre()); CHECK(w.chosenWay == 3, "also below the open one");
        CHECK(w.wayBounds(3).getHeight() > w.wayBounds(2).getHeight() + 8.0f && w.wayBounds(3).getBottom() <= w.wayBounds(4).getY(), "the chosen one has room for its sentence");
        CHECK(w.wayBounds(11).getBottom() <= 556.0f, "twelve of them end above the buttons");
        c.press("THIS CHORD");
        CHECK(c.value("voicesSide") == "1" && w.lowerShape.isVisible() && !w.voiceLeading.isVisible(), "the other side");
        CHECK(w.shapeList.size() >= 8 && w.shapeNow() >= 0, "its shapes, and the one that sounds: " << w.shapeList.size() << ", " << w.shapeNow());
        std::set<int> bottoms; for (const auto& s : w.shapeList) bottoms.insert(s.lowest);
        CHECK(bottoms.count(0) && bottoms.count(1) && bottoms.count(2), "root position and inversions");
        for (const auto& s : w.shapeList)
        {
            if (guitar) { std::set<int> ring; for (int k = 0; k < s.voicing.board.neck.strings; ++k) if (s.voicing.board.note(k) >= 0) ring.insert(s.voicing.board.note(k)); CHECK(!s.voicing.board.valid || ring == std::set<int>(s.voicing.notes.begin(), s.voicing.notes.begin() + s.voicing.count), "picture and notes agree: " << s.name); }
            for (int k = 0; k < s.voicing.count; ++k) CHECK(PnordeTheory::notesOf(w.chordAt(w.selected)) >> PnordeTheory::pc(s.voicing.notes[size_t(k)]) & 1, "only notes of the chord");
        }
        // a click uses it, the others stay
        const auto before = w.voices; const int pick = w.shapeNow() == 0 ? 1 : 0; const auto wanted = w.shapeList[size_t(pick)];
        c.click(w.shapeBounds(pick).getCentre());
        CHECK(same(wanted.voicing, c.chords().blocks[size_t(w.selected)]) && c.chords().blocks[size_t(w.selected)].hand, "the chord has this shape now: " << wanted.name);
        CHECK(w.shapeNow() == pick, "and it is marked");
        for (size_t i = 0; i < before.size(); ++i) if (int(i) != w.selected) CHECK(before[i].same(w.voices[i]), "chord " << i << " stays");
        if (guitar && wanted.voicing.board.valid) CHECK(w.voices[size_t(w.selected)].board.fret == wanted.voicing.board.fret, "the hand does what the picture showed");
        // the lowest note
        for (int k = 1; k <= 3; ++k)
        {
            w.lowestNote[size_t(k)].onClick();
            const int note = w.shapeNotes()[size_t(k - 1)];
            CHECK(!w.shapeList.empty(), "shapes with " << note << " at the bottom");
            for (const auto& s : w.shapeList) CHECK(PnordeTheory::pc(s.voicing.low()) == note, "the note at the bottom");
        }
        w.lowestNote[0].onClick(); CHECK(w.shapeList.size() == w.shapesAll.size(), "ANY = all of them");
        // higher and lower
        const auto height = [&] { const auto& v = w.voices[size_t(w.selected)]; double sum = 0; for (int k = 0; k < v.count; ++k) sum += v.notes[size_t(k)]; return sum / v.count + v.top() * 0.001; };
        int steps = 0;
        for (double last = height(); w.higherShape.isEnabled() && steps < 60; ++steps) { c.press("HIGHER"); CHECK(height() > last, "HIGHER goes up"); last = height(); const auto r = w.shapeBounds(w.shapeNow()); CHECK(r.getY() >= 309.0f && r.getBottom() <= 539.0f, "and stays in view"); }
        CHECK(steps < 60 && !w.higherShape.isEnabled(), "until the top: " << steps);
        c.press("LOWER"); CHECK(w.higherShape.isEnabled(), "and back");
        // the others follow
        const auto shaped = w.voices[size_t(w.selected)]; const int far_ = PnordeVoiceLeading::journey(w.voices, true);
        c.press("LET THE OTHERS FOLLOW");
        CHECK(w.voices[size_t(w.selected)].same(shaped), "this one stays");
        CHECK(PnordeVoiceLeading::journey(w.voices, true) < far_ && c.value("mine") == "0", "the others came along: " << PnordeVoiceLeading::journey(w.voices, true) << " instead of " << far_ << " half steps");
        c.press("UNDO"); CHECK(PnordeVoiceLeading::journey(w.voices, true) == far_, "one UNDO step");
        // another chord, another list
        const auto old = w.shapesKey; const auto b = c.block(1); c.click({ b.getCentreX() - 8.0f, b.getY() + 20.0f });
        CHECK(w.selected == 1 && w.shapesKey != old && w.shapeNow() >= 0, "the list follows the chord you click");
        // the wheel
        w.scrollShapesTo(0.0f); juce::MouseWheelDetails wheel; wheel.deltaX = 0.0f; wheel.deltaY = -0.4f; wheel.isReversed = wheel.isSmooth = wheel.isInertial = false;
        CHECK(w.scrollShapes({ 100.0f, 400.0f }, wheel) && (w.shapesTop > 0.0f || w.shapesHeight() <= 228.0f), "the wheel scrolls");
        CHECK(!w.scrollShapes({ 600.0f, 400.0f }, wheel), "only over the list");
        w.scrollShapesTo(1.0e6f); CHECK(std::abs(w.shapesTop - juce::jmax(0.0f, w.shapesHeight() - 228.0f)) < 1.0f, "to the end and not further");
        w.createComponentSnapshot(w.getLocalBounds(), true, 0.5f);
        // NEXT SHAPE goes through the whole list and comes back
        std::set<std::string> seen; const size_t all = w.shapeList.size();
        for (size_t i = 0; i < all; ++i) { c.press("NEXT SHAPE"); std::string s; for (int k = 0; k < w.voices[1].count; ++k) s += std::to_string(w.voices[1].notes[size_t(k)]) + ","; seen.insert(s); }
        CHECK(seen.size() + 1 >= all, "NEXT SHAPE: " << seen.size() << " of " << all);
        c.press("LET PNORDE"); CHECK(!c.chords().blocks[1].hand && c.value("mine") == "0", "LET PNORDE forgets it all");
        const auto kept = c.r.p.getCompositionMemory();
        Composer again(kept); CHECK(again.panel().voicesSide == 1 && again.panel().page == PnordeComposerPanel::voicesPage, "the window remembers this side");
    }
    {   // WHAT IS THIS?
        Composer c(pianoPop); auto& w = c.panel(); Listener ear(c.r); ear.run(0.2);
        c.press("2  VOICES"); c.press("WHAT IS THIS?");
        CHECK(w.explaining && w.gotIt.isVisible() && w.exampleHear[0].isVisible(), "the explanation");
        const int alone = PnordeVoiceLeading::journey(w.examples[0], false), led = PnordeVoiceLeading::journey(w.examples[1], false);
        CHECK(led < alone && w.exampleChords.size() == 4, "your own chords: " << led << " half steps instead of " << alone);
        for (int k = 0; k < 2; ++k)
        {
            ear.forget(); w.exampleHear[size_t(k)].onClick(); ear.run(9.0); pump(80);
            int size = 0; for (const auto& v : w.examples[size_t(k)]) size += v.count;
            CHECK(ear.notes() == size && ear.ringing() == 0, "HEAR plays them once: " << ear.notes() << " of " << size);
        }
        w.exampleHear[1].onClick(); ear.run(1.0); c.press("GOT IT"); ear.run(0.3);
        CHECK(!w.explaining && ear.ringing() == 0 && !w.gotIt.isVisible(), "GOT IT closes it and stops the sound");
        c.press("WHAT IS THIS?"); c.click(w.wayBounds(1).getCentre()); CHECK(!w.explaining && w.chosenWay == 1, "choosing a way closes it too");
        c.press("WHAT IS THIS?"); c.press("1  CHORDS"); c.press("2  VOICES"); CHECK(!w.explaining, "and another page");
        c.press("WHAT IS THIS?"); const auto text = c.value("blocks"); c.click({ 500.0f, 400.0f }); c.click({ 500.0f, 400.0f }, true); CHECK(c.value("blocks") == text, "clicks on the text change nothing");
    }
    {   // no chords yet
        Composer c; auto& w = c.panel(); w.edit([&] { w.prog.clear(); });
        c.press("2  VOICES"); c.press("WHAT IS THIS?"); CHECK(w.exampleChords.size() == 4, "four chords everybody knows");
        w.createComponentSnapshot(w.getLocalBounds(), true, 0.5f);
        c.press("THIS CHORD"); CHECK(w.shapeList.empty() && !w.higherShape.isEnabled(), "nothing to choose from"); c.press("NEXT SHAPE"); c.press("LOWER"); c.press("LET THE OTHERS FOLLOW");
        w.createComponentSnapshot(w.getLocalBounds(), true, 0.5f);
    }
    for (int player = 1; player < PnordeBand::performerCount; ++player)       // every player, a rich chord and a power chord
    {
        Composer c("v=1\ngenre=11\nperformer=" + juce::String(player + 1) + "\nkey=1\nscale=3\nvoicesSide=1\npage=2\nblocks=0,5,2,0,-1,4,,;9,4,0,0,-1,4,,;0,0,0,1,-1,4,,;7,2,0,0,-1,4,,");
        auto& w = c.panel();
        for (int b = 0; b < 4; ++b)
        {
            w.select(b);
            CHECK(!w.shapeList.empty() && w.shapeNow() >= 0, "player " << player << " chord " << b << ": " << w.shapeList.size() << " shapes");
            w.createComponentSnapshot(w.getLocalBounds(), true, 0.25f);
        }
    }
}

static void composerPictures(const juce::File& folder, int theme)
{
    folder.createDirectory();
    const auto look = [&](Composer& c, const juce::String& name) { save(c.r, folder, "composer_" + name + "_" + juce::String(theme)); };
    {
        Composer c("v=1\nseed=5\ngenre=12\nperformer=10\nkey=1\nscale=3\nselected=1\ncomplexity=60\nblocks=0,3,0,0,-1,4,,;9,4,0,0,-1,4,,;2,4,2,0,-1,2,,;7,2,0,0,-1,2,,;5,1,0,0,-1,4,,", theme);
        look(c, "chords"); c.press("3  STRUM"); look(c, "strum"); c.panel().openPicker(0); look(c, "picker"); c.panel().closePicker();
        auto& w = c.panel(); const auto rest = [&](juce::Rectangle<float> r, const juce::String& name) { c.hover(r.getCentre()); pump(250); look(c, name); c.hover({ 450.0f, 640.0f }); };
        rest(PnordeComposerPanel::cardPictureBox(w.songCardBounds(0)), "zoom_strum");
        c.press("2  VOICES"); look(c, "voices"); rest(w.pictureBounds(0), "zoom_keys"); c.press("THIS CHORD"); look(c, "shapes"); rest(w.shapeBounds(3), "zoom_shape");
        c.press("WHAT IS THIS?"); look(c, "explain"); c.press("5  LEARN"); c.press("ENDINGS"); look(c, "learn"); rest(w.cardBounds(0), "zoom_learn");
    }
    {
        Composer c("v=1\nseed=5\ngenre=4\nperformer=2\nkey=10\nscale=4\nselected=0\ncomplexity=60\nblocks=9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,;2,1,0,0,-1,4,,;7,0,0,0,-1,4,,", theme);
        look(c, "chords_guitar"); c.press("3  STRUM"); look(c, "strum_guitar"); c.panel().openPicker(1); c.panel().picker.clearFilters(); look(c, "picker_guitar"); c.panel().closePicker();
        auto& w = c.panel(); const auto rest = [&](juce::Rectangle<float> r, const juce::String& name) { c.hover(r.getCentre()); pump(250); look(c, name); c.hover({ 450.0f, 640.0f }); };
        rest(PnordeComposerPanel::cardPictureBox(w.songCardBounds(0)), "zoom_strum_guitar");
        c.press("2  VOICES"); look(c, "voices_guitar"); c.press("THIS CHORD"); look(c, "shapes_guitar"); rest(w.shapeBounds(3), "zoom_shape_guitar");
        c.press("5  LEARN"); c.press("LOOPS"); look(c, "learn_guitar"); rest(w.cardBounds(1), "zoom_learn_guitar");
    }
}

// Two chords in the CHORD lane: Am7 and Fmaj7, one bar each.
static void twoChords(Rig& r)
{
    r.p.setChordLaneShown(true);
    r.p.setChordNotes(0, { 57, 60, 64, 67, -1, -1, -1, -1, -1, -1, -1, -1 }, 4);
    r.p.setChordNotes(4, { 53, 60, 64, 69, -1, -1, -1, -1, -1, -1, -1, -1 }, 4);
}
// ---- e: EXPRESS and OUTPUT ------------------------------------------------------------------------------
static void expressWindow()
{
    using P = PolyrhythmMIDIProcessor;
    const char* const inside = "4 bars";                       // a button only this window has
    {   // the button is there when there is something to move
        Rig r; auto& e = *r.editor;
        CHECK(!e.expressButton.isVisible() && e.outputSelect.isVisible(), "no CHORD lane: no EXPRESS, but OUT");
        r.p.setChordLaneShown(true); e.syncOutputControls(); CHECK(e.expressButton.isVisible(), "a CHORD lane: EXPRESS appears by itself");
        r.p.setChordLaneShown(false); e.syncOutputControls(); CHECK(!e.expressButton.isVisible(), "and goes again");
        r.p.setKeysThru(true); e.syncOutputControls(); CHECK(e.expressButton.isVisible(), "your own keys can move too");
        for (int w : { 960, 1500, 2200 }) { e.setSize(w, 900); CHECK(e.expressButton.isVisible(), "still there at width " << w); }
        r.p.setKeysThru(false); e.setSize(960, 900); CHECK(!e.expressButton.isVisible(), "gone at width 960");
        // OUT has a door of its own now
        e.outputSelect.setSelectedId(50, juce::sendNotificationSync); pump(40);
        CHECK(r.panelWith("EXPORT .SCL + .KBM") != nullptr && e.outputSelect.getSelectedId() == 1, "DETAILS opens OUTPUT and OUT still says STANDARD");
        r.press("MPE", "EXPORT .SCL + .KBM"); CHECK(r.p.getOutputMode() == PnordeTuningOutput::mpe && e.outputSelect.getSelectedId() == 3, "a card chooses the way out");
        r.press("CLOSE", "EXPORT .SCL + .KBM"); pump(60); CHECK(r.panelWith("EXPORT .SCL + .KBM") == nullptr, "closed");
    }
    Rig r; twoChords(r);
    const auto value = [&](int field) { return r.p.getExpressValue(field); };
    const auto panel = [&] { return dynamic_cast<PnordeExpressPanel*>(r.panelWith(inside)); };
    r.editor->showExpressPanel(); pump(20);
    CHECK(panel() != nullptr, "open"); if (panel() == nullptr) return;
    CHECK(panel()->chords[0].name == "Am7" && panel()->chords[1].count == 4, "it shows the chords of the lane: " << panel()->chords[0].name);
    CHECK(!panel()->onOff.getToggleState() && value(P::exDepth) == 0, "nothing moves before you say so");
    // every card does what it says, and lights up
    for (int i : panel()->order)
    {
        const auto& m = pnordeMovements()[size_t(i)];
        r.press(m.name, inside);
        const auto e = r.p.getExpress();
        CHECK(e.motion == m.e.motion && e.depth == m.e.depth && e.spread == m.e.spread && e.rate == m.e.rate && e.detune == m.e.detune && e.timbre == m.e.timbre, m.name);
        CHECK(panel()->cardNow() == i && panel()->onOff.getToggleState(), m.name << " is the chosen card");
        int chosen = 0; for (auto& c : panel()->cards) chosen += c->isChosen() ? 1 : 0;
        CHECK(chosen == 1, "one card lights up, not " << chosen);
    }
    // OFF and ON again: everything as it was
    r.press("FADE AWAY", inside); panel()->depth.setValue(37, juce::sendNotificationSync); r.press("1/8", inside); r.press("WITH EVERY CHORD", inside);
    r.press("ON", inside); CHECK(value(P::exDepth) == 0 && value(P::exTimbre) == 0 && !r.p.getExpress().active(), "OFF");
    r.press("ON", inside); CHECK(value(P::exDepth) == 37 && value(P::exTimbre) == 30 && value(P::exMotion) == PnordeTuningOutput::fade && value(P::exRate) == 5 && value(P::exRestart) == 1, "ON brings it all back");
    // what moves in your synth
    r.press("VOLUME", inside); CHECK(value(P::exController) == 11, "VOLUME"); r.press("MOD WHEEL", inside); CHECK(value(P::exController) == 1, "or the MOD WHEEL");
    r.press("MOD WHEEL", inside); CHECK(value(P::exController) == 0, "a second click switches it off");
    // the DAW moves a parameter: the window follows
    r.p.parameters.getParameter("pn_ex_motion")->setValueNotifyingHost(r.p.parameters.getParameter("pn_ex_motion")->convertTo0to1(2.0f));
    CHECK(value(P::exMotion) == PnordeTuningOutput::fade, "one of the later movements is chosen: it counts");
    r.p.parameters.getParameter("pn_ex_more")->setValueNotifyingHost(0.0f); pump(120);
    CHECK(value(P::exMotion) == PnordeTuningOutput::breathe && panel()->drawn.motion == PnordeTuningOutput::breathe, "back to the first list, and the window saw it");
    r.p.parameters.getParameter("pn_ex_more")->setValueNotifyingHost(1.0f); CHECK(value(P::exMotion) == PnordeTuningOutput::breathe, "a number without a movement changes nothing");

    // ---- hearing it, while the DAW stands still
    Listener l(r); r.p.setOutputMode(PnordeTuningOutput::standard);
    r.press("PUMP", inside); r.press("VOLUME", inside); l.run(0.1); l.forget();
    r.press("HEAR IT", inside); l.run(8.0); pump(60);
    CHECK(l.notes() == 8, "two chords of four notes: " << l.notes());
    CHECK(Listener::span(l.values(11)) > 60 && Listener::span(l.values(128)) > 60, "volume moves by " << Listener::span(l.values(11)) << ", pressure by " << Listener::span(l.values(128)));
    CHECK(panel()->playingBeat >= 0.0 && panel()->chips[1]->isOn(), "the line runs");
    l.forget(); r.press("ON", inside); l.run(4.0);
    CHECK(Listener::span(l.values(128)) == 0 && l.values(11).size() <= 1 && l.latest[11] == 127, "OFF while it plays: the volume is back, the chord stands still");
    r.press("ON", inside); l.run(1.0);
    // a slower movement: longer chords, without stopping
    l.forget(); r.press("4 bars", inside); l.run(16.0); CHECK(l.notes() >= 8 && l.notes() <= 12, "two bars for each chord: " << l.notes());
    r.press("STOP", inside); l.run(0.1); CHECK(l.ringing() == 0, "nothing rings on: " << l.ringing());
    l.run(3.0); CHECK(l.latest[11] == 127, "a moment later the volume is where it was: " << l.latest[11]);
    r.press("HEAR IT", inside); l.run(1.0); CHECK(l.ringing() == 4, "sounding"); r.editor->dismissContainedPanel(); l.run(0.1);
    CHECK(l.ringing() == 0 && !r.p.preview().playing(), "closing the window stops it");

    // ---- in the song
    r.p.setExpressValue(P::exRate, 2); r.p.setExpressValue(P::exMotion, PnordeTuningOutput::swell); r.p.setExpressValue(P::exDepth, 100); r.p.setExpressValue(P::exController, 11);
    for (int s = 0; s < 16; ++s) r.p.setStepEnabled(s, s % 8 == 0);
    l.run(4.0); l.forget(); l.run(8.0, true);
    CHECK(l.notes() > 0 && Listener::span(l.values(11)) > 40, "the CHORD lane moves the volume: " << Listener::span(l.values(11)));
    l.run(0.5); const auto now = l.values(11).size(); l.run(3.0); CHECK(l.latest[11] == 127 && l.values(11).size() <= now + 1, "after STOP: back to full, once");
    // a lane of its own is the boss of its controller
    r.p.setDedicatedEnabled(P::expressionRow, true); CHECK(r.p.laneMoves(11) && !r.p.laneMoves(1), "the EXPRESSION lane moves CC 11");
    l.forget(); l.ppq = 0.0; l.run(4.0, true); const auto lane = l.values(11);
    r.p.setExpressValue(P::exController, 0); l.run(1.0); l.forget(); l.ppq = 0.0; l.run(4.0, true);
    CHECK(lane == l.values(11), "EXPRESS keeps its hands off it (" << lane.size() << " and " << l.values(11).size() << " values)");
    r.p.setDedicatedEnabled(P::expressionRow, false);
    // DRAG SEQUENCE takes the movement along and leaves the synth at full volume
    r.p.setExpressValue(P::exController, 11);
    int last = -1, least = 127, count = 0;
    for (const auto& e : r.p.renderSequence(2, 0).events) if ((e.data[0] & 0xF0) == 0xB0 && e.data[1] == 11) { last = e.data[2]; least = std::min(least, last); ++count; }
    CHECK(count >= 6 && least < 30 && last == 127, "in the clip: " << count << " values, lowest " << least << ", last " << last);

    // ---- KEYS: the keys you hold move too, also while the song stands still
    r.p.setKeysThru(true); r.p.setOutputMode(PnordeTuningOutput::polyAT); r.p.setExpressValue(P::exMotion, PnordeTuningOutput::ripple); r.p.setExpressValue(P::exSpread, 100); r.p.setExpressValue(P::exRate, 3);
    l.run(2.5); l.forget();
    for (int n : { 60, 64, 67 }) l.keys.push_back(juce::MidiMessage::noteOn(1, n, juce::uint8(100)));
    l.run(4.0);
    std::map<int, std::set<int>> moved; for (const auto& [at, m] : l.heard) if (m.isAftertouch()) moved[m.getNoteNumber()].insert(m.getAfterTouchValue());
    CHECK(moved.size() == 3 && moved[60].size() > 10 && moved[64].size() > 10 && moved[67].size() > 10 && Listener::span(l.values(11)) > 20, "three keys, each with a wave of its own: " << moved.size());
    for (int n : { 60, 64, 67 }) l.keys.push_back(juce::MidiMessage::noteOff(1, n));
    l.run(0.1); CHECK(l.ringing() == 0, "let go"); l.run(3.0); CHECK(l.latest[11] == 127, "and at rest");
    r.p.setKeysThru(false); r.p.setOutputMode(PnordeTuningOutput::standard);

    // ---- saved, loaded, and a song from before
    r.p.setExpressValue(P::exMotion, PnordeTuningOutput::heartbeat); r.p.setExpressValue(P::exRestart, 1); r.p.setExpressValue(P::exController, 74);
    juce::MemoryBlock state; r.p.getStateInformation(state);
    Rig other; other.p.setStateInformation(state.getData(), int(state.getSize()));
    CHECK(other.p.getExpressValue(P::exMotion) == PnordeTuningOutput::heartbeat && other.p.getExpressValue(P::exRestart) == 1 && other.p.getExpressValue(P::exController) == 74 && other.p.getExpressValue(P::exDepth) == 100, "saved and loaded");
    auto xml = P::getXmlFromBinary(state.getData(), int(state.getSize()));
    int gone = 0;
    for (auto* c = xml->getFirstChildElement(); c != nullptr;)
    { auto* next = c->getNextElement(); if (c->getStringAttribute("id").startsWith("pn_ex_")) { xml->removeChildElement(c, true); ++gone; } c = next; }
    juce::MemoryBlock old; P::copyXmlToBinary(*xml, old);
    other.p.setStateInformation(old.getData(), int(old.getSize()));
    CHECK(gone == 9 && !other.p.getExpress().active() && other.p.getExpressValue(P::exMotion) == PnordeTuningOutput::still && other.p.getExpressValue(P::exController) == 0 && other.p.getExpressValue(P::exSpread) == 50,
          "a song from before EXPRESS stands still (" << gone << ")");
    // from EXPRESS to OUTPUT and back
    r.editor->showExpressPanel(); pump(20); panel()->output.onClick(); pump(60);
    CHECK(r.panelWith("EXPORT .SCL + .KBM") != nullptr && panel() == nullptr, "OUT opens OUTPUT"); r.press("CLOSE", "EXPORT .SCL + .KBM"); pump(60); CHECK(panel() != nullptr, "and CLOSE brings EXPRESS back");
}
// ---- f: MY KEY, GUIDE and the tour through the main window ----------------------------------------------
static std::string tilesOf(const PnordeComposerPanel& p)
{
    std::string s;
    for (int role = 0; role < 3; ++role) { for (const auto& t : p.keyTiles) if (t.role == role) s += p.nameOf(t.chord).toStdString() + " "; s += "| "; }
    return s;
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
// UNDO and REDO go one step per press. A step that cannot be loaded is dropped, it never blocks the others.
static void undoKeepsWorking()
{
    Rig r;
    auto& e = *r.editor;
    const auto change = [&](int value) { e.beginEdit(); r.p.setLaneValue(1, 0, value); e.finishEdit(); };
    const auto now = [&] { return r.p.getLaneValue(1, 0); };
    r.p.setLaneValue(1, 0, 10); change(20); change(30);
    CHECK(e.undoStates.size() == 2, "two changes are two steps");
    e.undoStates.push_back(juce::MemoryBlock("this is not a song", 18));
    e.undoButton.onClick(); CHECK(now() == 30 && e.undoStates.size() == 2, "the broken step is dropped: " << now());
    e.undoButton.onClick(); CHECK(now() == 20, "UNDO goes on behind it: " << now());
    e.undoButton.onClick(); CHECK(now() == 10 && !e.undoButton.isEnabled(), "and to the beginning: " << now());
    e.redoButton.onClick(); CHECK(now() == 20, "REDO: " << now());
    e.redoStates.push_back(juce::MemoryBlock("this is not a song", 18));
    e.redoButton.onClick(); CHECK(now() == 20, "a broken step changes nothing");
    e.redoButton.onClick(); CHECK(now() == 30 && !e.redoButton.isEnabled(), "REDO goes on behind it: " << now());
}
static void beginners()
{
    {   // MY KEY: the right chords in the right columns
        Composer c(pianoPop); auto& p = c.panel();
        CHECK(!p.myKey(), "the rig looks at the table"); c.press("MY KEY");
        CHECK(tilesOf(p) == "C Am Em | F Dm | G Bdim | ", tilesOf(p));
        CHECK(p.tryButton.isVisible() && p.tryButton.getButtonText() == "TRY   C  F  G  C", p.tryButton.getButtonText());
        c.press("4  SOFTER"); CHECK(tilesOf(p) == "Cmaj7 Am7 Em7 | Fmaj7 Dm7 | G7 Bm7b5 | ", tilesOf(p));
        c.press("5  LUSH"); CHECK(tilesOf(p).find("Cmaj9") != std::string::npos && tilesOf(p).find("Dm9") != std::string::npos && tilesOf(p).find("G9") != std::string::npos, tilesOf(p));
        c.press("3  PLAIN");
        // a click adds, a drag puts it where you want it
        const auto tile = [&](const char* name) { for (const auto& t : p.keyTiles) if (p.nameOf(t.chord) == name) return p.tileBounds(t).getCentre(); return juce::Point<float>(); };
        c.press("CLEAR"); for (const char* n : { "C", "F", "G" }) c.click(tile(n));
        CHECK(c.names() == "C | F | G", c.names());
        c.drag(tile("Am"), { c.block(1).getX() + 4.0f, 160.0f }); CHECK(c.names() == "C | Am | F | G", c.names());
        c.press("CLICK ADDS"); c.click(tile("Dm")); CHECK(c.names() == "C | Dm | F | G", "CLICK CHANGES works here, too: " << c.names()); c.press("CLICK CHANGES");
        // what follows well carries a flag
        p.select(3); CHECK(p.goodNext(p.keyTiles[0].chord), "after G comes C"); int flags = 0; for (const auto& t : p.keyTiles) flags += p.goodNext(t.chord) ? 1 : 0; CHECK(flags >= 1 && flags <= 3, flags << " flags");
        // the big picture waits for a resting mouse
        c.hover(tile("Am")); pump(300); CHECK(!p.zoom.isVisible(), "not at once"); pump(450); CHECK(p.zoom.isVisible() && p.zoom.shown().name == "Am", "but when the mouse rests");
        c.click(tile("Am")); CHECK(!p.zoom.isVisible(), "a click closes it");
        // TRY: four chords, and they play
        const auto before = c.names();
        c.r.press("TRY   C  F  G  C", "APPLY"); CHECK(c.names() == "C | F | G | C" && p.sounding == PnordeComposerPanel::theSong, "TRY: " << c.names());
        c.press("STOP"); c.press("UNDO"); CHECK(c.names() == before, "UNDO: " << c.names());
        // a click on the picture of THIS CHORD plays it
        { int heard = 0; const auto keep = p.onHear; p.onHear = [&](const int*, int count, double) { heard = count; }; p.select(0); c.click(p.thisChordPicture().getCentre()); CHECK(heard >= 3, "THIS CHORD: " << heard << " notes"); p.onHear = keep; }
        // switching tabs is not a change of the song
        c.press("APPLY"); const auto number = p.songNumber(); c.press("COLOURS"); c.press("MY KEY"); c.press("4  SOFTER"); CHECK(p.songNumber() == number && p.written == PnordeComposerPanel::inLanes, "only looking");
        CHECK(c.value("chordTab") == "0" && c.value("notesPerChord") == "4", "remembered");
        const auto memory = c.r.p.getCompositionMemory();
        Rig again; again.p.setCompositionMemory(memory); again.editor->showBandPanel(); pump(20);
        const auto* q = dynamic_cast<PnordeComposerPanel*>(again.panelWith("APPLY")); CHECK(q != nullptr && q->myKey() && q->notesPerChord == 4 && tilesOf(*q) == tilesOf(p), "and there again");
    }
    {   // a minor key brings the strong way home; guitar shapes are easy ones with the root at the bottom
        Composer c(guitarSong); auto& p = c.panel(); c.press("MY KEY");
        CHECK(tilesOf(p) == "Am C | Dm F Bdim | E G Em | ", tilesOf(p));
        CHECK(p.tryButton.getButtonText() == "TRY   Am  Dm  E  Am", p.tryButton.getButtonText());
        for (const auto& t : p.keyTiles)
        {
            CHECK(t.voice.strings && t.voice.board.valid && t.voice.count >= 3, p.nameOf(t.chord) << ": no shape");
            CHECK(t.chord.quality == int(PnordeChordBuilder::Quality::Diminished) || PnordeTheory::pc(t.voice.notes[0]) == t.chord.root, p.nameOf(t.chord) << ": the root is not at the bottom");
        }
        // every scale: all tiles have a place, none lies on another
        c.press("3  PLAIN");
        for (int id = 2; id < PnordeScales::count + 2; ++id)
        {
            p.scaleSelect.setSelectedId(id, juce::sendNotificationSync);
            CHECK(p.keyTiles.size() >= 7 && p.keyTiles.size() <= 8, PnordeScales::names[id - 2] << ": " << p.keyTiles.size() << " chords");
            for (size_t i = 0; i < p.keyTiles.size(); ++i)
            {
                const auto r = p.tileBounds(p.keyTiles[i]);
                CHECK(juce::Rectangle<float>(28.0f, 258.0f, 532.0f, 310.0f).contains(r) && r.getHeight() > 38.0f, PnordeScales::names[id - 2] << ": tile " << i << " at " << r.toString());
                for (size_t k = 0; k < i; ++k) CHECK(!r.intersects(p.tileBounds(p.keyTiles[k])), PnordeScales::names[id - 2] << ": two tiles on one place");
            }
        }
    }
    {   // GUIDE: lit until it was used, one note after the other, the tabs stay usable
        Composer c(pianoPop); auto& p = c.panel();
        CHECK(!p.guideSeen && p.guideButton.findColour(juce::TextButton::buttonColourId) == p.palette.amber, "lit");
        c.press("GUIDE"); CHECK(p.guideOpen() && p.guideSeen && p.guideButton.findColour(juce::TextButton::buttonColourId) != p.palette.amber, "used");
        auto& g = *p.guide; const int n = int(g.all().size());
        CHECK(g.now() == 0 && !g.back.isVisible(), "starts at the first");
        for (int i = 1; i < n; ++i) { g.next.onClick(); CHECK(g.now() == i && g.back.isVisible(), "NEXT"); }
        CHECK(g.next.getButtonText() == "DONE", g.next.getButtonText()); g.back.onClick(); CHECK(g.now() == n - 2 && g.next.getButtonText() == "NEXT", "BACK");
        g.next.onClick(); g.next.onClick(); CHECK(!p.guideOpen(), "DONE closes it");
        // a click on a part, a click beside, Esc
        const auto click = [&](juce::Point<int> at)
        {
            const auto now = juce::Time::getCurrentTime(); const auto f = at.toFloat();
            p.guide->mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), f, juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, p.guide.get(), p.guide.get(), now, f, now, 1, false));
        };
        c.press("GUIDE"); click({ 700, 515 }); CHECK(p.guide->all()[size_t(p.guide->now())].title == "WHERE NEXT?", "a click on a part: " << p.guide->all()[size_t(p.guide->now())].title);
        click(p.guide->noteBounds().getTopLeft().translated(60, 60)); CHECK(p.guideOpen(), "a click on the note does nothing");
        click({ 12, 650 }); CHECK(!p.guideOpen(), "a click beside everything closes it");
        c.press("GUIDE"); CHECK(!p.guide->keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)) && p.guideOpen(), "the space bar belongs to the DAW");
        p.guide->keyPressed(juce::KeyPress(juce::KeyPress::rightKey)); CHECK(p.guide->now() == 1, "arrow keys"); p.guide->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)); CHECK(!p.guideOpen(), "Esc");
        // the X takes its click even where the note lies over the tabs
        c.press("GUIDE"); for (int i = 0; i < n; ++i) { p.guide->show(i); const auto x = p.guide->done.getBounds().getCentre(); CHECK(p.guide->hitTest(x.x, x.y), "the X of note " << i + 1); }
        CHECK(!p.guide->hitTest(640, 34) || p.guide->noteBounds().contains(640, 34), "the tabs stay usable");
        // every page has a guide of its own
        checkGuide(*p.guide, "CHORDS, table"); c.press("MY KEY"); c.press("GUIDE"); checkGuide(*p.guide, "CHORDS, MY KEY");
        c.press("3  STRUM"); CHECK(p.guideOpen() && p.guide->now() == 0 && p.guide->all()[0].title == "ONE CARD FOR EVERY CHORD", "the guide goes along"); checkGuide(*p.guide, "STRUM");
        c.press("2  VOICES"); checkGuide(*p.guide, "VOICES, whole song"); c.press("THIS CHORD"); c.press("GUIDE"); checkGuide(*p.guide, "VOICES, this chord");
        c.press("5  LEARN"); checkGuide(*p.guide, "LEARN"); p.guide->finish();
        c.press("3  STRUM"); p.openPicker(1); c.press("GUIDE"); checkGuide(*p.guide, "the patterns"); p.guide->finish(); p.closePicker();
        c.press("2  VOICES"); c.press("WHAT IS THIS?"); CHECK(p.explaining, "explaining"); c.press("GUIDE"); CHECK(!p.explaining && p.guideOpen(), "one explanation at a time");
        Composer strings(guitarSong); strings.press("2  VOICES"); strings.press("GUIDE"); checkGuide(*strings.panel().guide, "VOICES, guitar");
        CHECK(strings.panel().guideSeen, "PNORDE remembers that GUIDE was used");
    }
    {   // every line of the help page can be reached: whole in a big window, with a scroll bar in the smallest one
        for (const auto& [w, h] : { std::pair { 960, 760 }, { 1500, 900 } })
        {
            Rig r; r.editor->setSize(w, h); r.editor->showHelpPanel();
            auto* frame = dynamic_cast<PnordeSettingsViewport*>(r.editor->popupOverlay->body.get()); CHECK(frame != nullptr, "the help page"); if (frame == nullptr) return;
            auto& view = frame->viewport; auto* page = dynamic_cast<PnordeHelpPanel*>(view.getViewedComponent()); CHECK(page != nullptr, "inside its frame"); if (page == nullptr) return;
            int tall[2] {}; for (size_t i = 0; i < page->groups.size(); ++i) tall[i % 2] += PnordeHelpPanel::groupHeight(page->groups[i]);
            CHECK(page->getHeight() >= 58 + juce::jmax(tall[0], tall[1]), "the page is too short for its lines");
            CHECK(view.getVerticalScrollBar().isVisible() == (page->getHeight() > frame->getHeight()), "a scroll bar when it is needed, at " << w << " x " << h);
            view.setViewPosition(0, 10000); CHECK(view.getViewPositionY() + view.getViewHeight() >= page->getHeight(), "the last line, at " << w << " x " << h);
            CHECK(view.getViewWidth() >= page->getWidth(), "nothing hides behind the scroll bar");
            r.editor->dismissContainedPanel();
        }
    }
    {   // the tour through the main window, at every size
        Rig r; auto& e = *r.editor;
        const auto amber = themes[e.themeIndex].amber;
        CHECK(e.helpButton.findColour(juce::TextButton::buttonColourId) == amber, "? is lit");
        e.showHelpPanel(); r.press("SHOW ME AROUND", "SHOW ME AROUND"); pump(60);
        auto* g = dynamic_cast<PnordeGuide*>(e.guide.get());
        CHECK(g != nullptr && g->isVisible() && e.popupOverlay == nullptr, "SHOW ME AROUND closes the help and starts"); if (g == nullptr) return;
        CHECK(e.helpButton.findColour(juce::TextButton::buttonColourId) != amber, "? is not lit any more");
        for (const auto& [w, h] : { std::pair { 960, 760 }, { 1120, 800 }, { 1500, 900 }, { 2200, 1300 } })
        {
            e.setSize(w, h); checkGuide(*g, "the main window, " + juce::String(w));
            CHECK(g->all().size() >= 12, "at width " << w << " only " << g->all().size() << " parts");
        }
        CHECK(!e.routeEditorShortcut(juce::KeyPress('2')), "the shortcuts of the window wait");
        g->finish(); CHECK(!e.guide->isVisible(), "over");
        // it still fits with a CHORD lane, and EXPRESS is part of it then
        twoChords(r); e.resized(); e.showGuide(); g = dynamic_cast<PnordeGuide*>(e.guide.get()); checkGuide(*g, "with chords"); g->finish();
    }
}
static void expressPictures(const juce::File& folder, int theme)
{
    const auto end = "_" + juce::String(theme);
    Rig r(theme);
    using P = PolyrhythmMIDIProcessor;
    pump(60); save(r, folder, "footer_without_chords" + end);
    twoChords(r); r.editor->resized(); r.editor->repaint(); pump(120);
    save(r, folder, "footer_with_chords" + end);
    r.editor->showExpressPanel(); pump(60); save(r, folder, "express_off" + end);
    r.press("STRING SWELL", "4 bars"); pump(30); save(r, folder, "express_swell" + end);
    r.p.setOutputMode(PnordeTuningOutput::mpe); r.press("AMBIENT BLOOM", "4 bars"); pump(30); save(r, folder, "express_bloom_mpe" + end);
    r.press("RIPPLE", "4 bars"); r.press("MOD WHEEL", "4 bars"); r.press("HEAR IT", "4 bars");
    juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi;
    for (int i = 0; i < 130; ++i) { midi.clear(); r.p.processBlock(audio, midi); }
    pump(80); save(r, folder, "express_ripple_playing" + end);
    r.editor->dismissContainedPanel(); r.editor->showOutputPanel(false); pump(30); save(r, folder, "output_mpe" + end);
    r.press("KEYMAP", "CLOSE"); pump(20); save(r, folder, "output_keymap" + end);
}

// MY KEY, the GUIDE of every page and the tour through the main window.
static void guidePictures(const juce::File& folder, int theme)
{
    const auto end = "_" + juce::String(theme);
    {
        Composer c(pianoPop, theme); c.press("MY KEY"); pump(20); save(c.r, folder, "mykey_piano" + end);
        c.hover(c.panel().tileBounds(c.panel().keyTiles[1]).getCentre()); pump(750); save(c.r, folder, "mykey_zoom" + end);
        c.hover({ 5.0f, 5.0f }); pump(20);
        c.press("GUIDE"); pump(30);
        const auto at = [&](int stop, const char* name) { c.panel().guide->show(stop); pump(20); save(c.r, folder, juce::String("guide_") + name + end); };
        at(0, "chords_key"); at(2, "chords_mykey"); at(3, "chords_song"); at(6, "chords_generate");
        c.press("3  STRUM"); pump(20); at(1, "strum_patterns"); at(5, "strum_who");
        c.press("2  VOICES"); pump(20); at(2, "voices_ways"); at(3, "voices_roll");
        c.press("5  LEARN"); pump(20); at(2, "learn_cards"); at(6, "learn_apply");
    }
    {
        Composer c(guitarSong, theme); c.press("MY KEY"); pump(20); save(c.r, folder, "mykey_guitar" + end);
        c.press("5  LUSH"); pump(20); save(c.r, folder, "mykey_guitar_lush" + end);
        c.press("3  STRUM"); c.panel().openPicker(0); c.press("GUIDE"); c.panel().guide->show(1); pump(30); save(c.r, folder, "guide_picker" + end);
    }
    {
        Rig r(theme); r.editor->showHelpPanel(); pump(30); save(r, folder, "help" + end);
        r.editor->showGuide(); pump(30);
        auto* g = dynamic_cast<PnordeGuide*>(r.editor->guide.get());
        for (int i = 0; g != nullptr && i < static_cast<int>(g->all().size()); ++i) { g->show(i); pump(15); save(r, folder, "around_" + juce::String(i + 1) + end); }
    }
}

int main(int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    const juce::String how = argc > 1 ? juce::String::fromUTF8(argv[1]) : juce::String(), what = argc > 2 ? juce::String::fromUTF8(argv[2]) : juce::String();
    if (how == "--pictures")
    {
        const int group = argc > 3 ? juce::String(argv[3]).getIntValue() : 0;
        const int looks[] { 0, 3, 12 };
        if (group >= 7) guidePictures(juce::File(what), looks[juce::jlimit(0, 2, group - 7)]);         // 7, 8, 9
        else if (group >= 4) expressPictures(juce::File(what), looks[juce::jlimit(0, 2, group - 4)]);       // 4, 5, 6
        else if (group > 0) composerPictures(juce::File(what), looks[juce::jlimit(0, 2, group - 1)]);  // 1, 2, 3
        return 0;
    }
    const auto wanted = [&](const char* group) { return how != "--only" || what == group; };
    if (wanted("a")) playing();
    if (wanted("b")) patterns();
    if (wanted("c")) bigPictures();
    if (wanted("d")) easyVoices();
    if (wanted("e")) { expressWindow(); undoKeepsWorking(); }
    if (wanted("f")) beginners();
    if (failures == 0) std::cout << "PASS: v0.13.0 windows\n";
    else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
