// v0.12.0 through the REAL editor: the EUCLIDEAN tab of RHYTHM and the progression
// editor of COMPOSITION. With a folder as argument it saves pictures instead.
#include "WindowRig.h"
#include "../Source/PnordeMidiExport.h"
#include "../Source/PnordeVoiceLeading.h"
#include "ComposerRig.h"
#include <set>

static void save(const Rig& r, const juce::File& folder, const juce::String& name)
{
    pump(60);
    const auto image = r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f);
    const auto file = folder.getChildFile("v0120_" + name + ".png");
    file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out);
}
static void euclidean()
{
    Rig r;
    for (int i = 0; i < 128; ++i) { r.p.setStepEnabled(i, i % 3 == 0); r.p.setLaneValue(2, i, 40 + i % 50); }
    const auto before = r.all();
    r.editor->showRhythmPanel(); pump(60);
    r.press("EUCLIDEAN"); pump(100);
    CHECK(r.all() == before, "changing tab writes nothing");
    auto* hits = r.withTip<juce::Slider>("How many hits");
    auto* steps = r.withTip<juce::Slider>("How long the ring");
    if (hits == nullptr || steps == nullptr) return;
    steps->setValue(8); hits->setValue(3); pump(120);
    CHECK(r.p.getStepEnabled(0) && !r.p.getStepEnabled(1) && r.p.getStepEnabled(3) && r.p.getStepEnabled(6) && r.p.getStepEnabled(8), "SEQ plays 3 in 8");
    CHECK(r.lane(2) == before.substr(before.find('\n', before.find('\n') + 1) + 1, r.lane(2).size()), "VELOCITY has no ring yet: untouched");
    // Its light switches a ring on; the click also chooses the lane.
    r.click(42, 86 + 2 * 44 + 18); pump(120);
    CHECK(r.p.getLaneValue(2, 0) > r.p.getLaneValue(2, 1), "VELOCITY follows its own ring");
    const auto made = r.all();
    // What you made goes with you to the other tab, which writes nothing by itself.
    r.press("STYLES"); pump(120);
    CHECK(r.all() == made, "back to STYLES writes nothing");
    r.press("EUCLIDEAN"); pump(60);
    r.press("DONE"); pump(60);
    CHECK(r.all() == made && r.editor->undoStates.size() == 1, "one Undo step");
    // It opens where you left it.
    r.editor->showRhythmPanel(); pump(100);
    auto* again = r.withTip<juce::Slider>("How long the ring");
    CHECK(again != nullptr && again->isVisible() && r.all() == made, "opens on the same tab, writes nothing");
    r.press("REROLL"); pump(120); CHECK(r.all() != made, "REROLL makes new rings");
    r.press("CANCEL"); pump(60); CHECK(r.all() == made, "CANCEL");
    r.editor->undoButton.onClick(); CHECK(r.all() == before, "Undo");
}
// Ropes in sound: one voice of a chord slides in from its old place.
static void slides()
{
    for (int output : { int(PnordeTuningOutput::standard), int(PnordeTuningOutput::mpe) })
        for (int clock : { 0, 1 })
            for (bool strum : { false, true })
            {
                Rig r;
                r.p.setOutputMode(output);
                r.p.setChordPlayMode(clock); r.p.setChordPriority(true); r.p.setChordLaneShown(true);
                r.p.setChordLaneDivision(5); r.p.setChordLaneLength(2); r.p.setLaneDivision(0, 5); r.p.setLaneLength(0, 2);
                for (int i = 0; i < 2; ++i) { r.p.setStepEnabled(i, clock == 0); r.p.setLaneValue(3, i, 100); }
                std::array<int, 12> first {}, second {};
                first.fill(-1); second.fill(-1);
                first[0] = 48; first[1] = 55; first[2] = 64;
                second[0] = 48; second[1] = 58; second[2] = 65;
                r.p.setChordNotes(0, first, 3); r.p.setChordNotes(1, second, 3);
                for (int i = 0; i < 2; ++i) { r.p.setChordFollowScale(i, false); r.p.setChordFollowOctave(i, false); r.p.markChordRecordedInCurrentKey(i); }
                if (strum) { r.p.setStrumShown(true); r.p.setStrumLinked(true); r.p.setStrumStep(0, PnordeStrum::pack(4, 0)); r.p.setStrumStep(1, PnordeStrum::pack(4, 0)); }
                std::array<int, 12> from {}; from[1] = -3;
                r.p.setChordSlides(1, PnordeChordMemory::packSlides(from));
                const auto label = juce::String("output ") + juce::String(output) + " clock " + juce::String(clock) + (strum ? " strum" : " block");
                const auto heard = r.listen(8.0);
                std::map<std::pair<int, int>, int> on;
                std::vector<int> way;
                int channel = 0, lowest = 99999, last = -1;
                for (const auto& [beat, m] : heard)
                {
                    if (m.isNoteOn()) { ++on[{ m.getChannel(), m.getNoteNumber() }]; if (beat >= 3.99 && beat < 4.6 && m.getNoteNumber() > 48 && m.getNoteNumber() < 60 && way.size() < 4) { way.push_back(m.getNoteNumber()); channel = m.getChannel(); } }
                    if (m.isNoteOff()) --on[{ m.getChannel(), m.getNoteNumber() }];
                }
                for (const auto& [beat, m] : heard) if (m.isPitchWheel() && m.getChannel() == channel && beat >= 3.99 && beat < 5.0) { lowest = juce::jmin(lowest, m.getPitchWheelValue()); last = m.getPitchWheelValue(); }
                for (const auto& [key, n] : on) CHECK(n <= 0, label << ": note " << key.second << " hangs");
                if (output == PnordeTuningOutput::mpe)
                {
                    CHECK(!way.empty() && way[0] == 58, label << ": the note itself, bent");
                    CHECK(std::abs(lowest - (8192 - 3 * 8191 / 24)) < 4, label << ": starts three semitones below: " << lowest);
                    CHECK(last == 8192, label << ": arrives exactly: " << last);
                }
                else CHECK(way.size() >= 4 && way[0] == 55 && way[1] == 56 && way[2] == 57 && way[3] == 58, label << ": quick notes on the way, " << way.size());
                // No rope into the very first chord after a stop.
                std::array<int, 12> both {}; both[1] = 5;
                r.p.setChordSlides(0, PnordeChordMemory::packSlides(both));
                int early = 0;
                for (const auto& [beat, m] : r.listen(1.0)) if (m.isNoteOn() && beat < 0.2 && m.getNoteNumber() > 55 && m.getNoteNumber() < 64) ++early;
                CHECK(early == 0, label << ": nothing to come from");
            }
    // Saving, copying, forgetting.
    PolyrhythmMIDIProcessor a, b;
    std::array<int, 12> notes {}, from {};
    notes.fill(-1); notes[0] = 60; notes[1] = 64; from[0] = 12; from[1] = -12;
    a.setChordNotes(3, notes, 2); a.setChordSlides(3, PnordeChordMemory::packSlides(from));
    CHECK(PnordeChordMemory::slideOf(a.getChordSlides(3), 0) == 12 && PnordeChordMemory::slideOf(a.getChordSlides(3), 1) == -12 && PnordeChordMemory::slideOf(a.getChordSlides(3), 2) == 0, "packed");
    juce::MemoryBlock state;
    a.getStateInformation(state); b.setStateInformation(state.getData(), int(state.getSize()));
    CHECK(b.getChordSlides(3) == a.getChordSlides(3) && b.getChordSlides(2) == 0, "saved in the project");
    a.copyChordStep(3, 5); CHECK(a.getChordSlides(5) == a.getChordSlides(3), "copied with the chord");
    a.setChordNotes(3, notes, 2); CHECK(a.getChordSlides(3) == 0, "new notes forget the ropes");
}
// ---- the COMPOSITION window ----------------------------------------------------------------------
static void progressionEditor()
{
    {   // the first look: a progression is there, and nothing was written into the lanes
        Rig fresh; const auto before = fresh.all();
        Composer c;
        CHECK(c.r.all() == before, "opening writes nothing");
        c.press("CLEAR");
        CHECK(c.chords().empty(), "CLEAR");
        c.press("UNDO");
        const auto made = c.names();
        CHECK(c.chords().size() >= 2 && c.chords().beats() == 16, "a generated progression to start with: " << made);
        int other = 0;
        for (int i = 0; i < 6; ++i) { c.press("GENERATE"); other += c.names() != made; CHECK(c.chords().beats() == 16, "4 bars"); }
        CHECK(other >= 4, "GENERATE writes new chords");
        c.press("CLEAR");
        // C  Am  F  G, one click each
        for (const auto& [kind, up] : { std::pair { 0, 0 }, { 1, 9 }, { 0, 5 }, { 0, 7 } }) c.click(Composer::cell(kind, up));
        CHECK(c.names() == "C | Am | F | G", c.names());
        CHECK(c.r.all() == before, "still nothing written: LIVE is off");
        // a chord from outside the key is grey, and still works
        c.click(Composer::cell(1, 5));
        CHECK(c.names() == "C | Am | F | G | Fm", c.names());
        c.press("DELETE");
        CHECK(c.names() == "C | Am | F | G", c.names());
        // CHANGE instead of ADD
        c.click(c.block(1).getCentre());
        c.press("CLICK ADDS"); c.click(Composer::cell(1, 4)); c.press("CLICK CHANGES");
        CHECK(c.names() == "C | Em | F | G", c.names());
        // move: pick up the last chord, put it down in front of the second
        c.drag(c.block(3).getCentre(), { c.block(1).getX() + 6.0f, 160.0f });
        CHECK(c.names() == "C | G | Em | F", c.names());
        // the copy rope: from the round handle of the first chord onto the third
        const auto handle = [&](int i) { const auto b = c.block(i); return juce::Point<float>(b.getRight() - 15.0f, b.getY() + 39.0f); };
        c.drag(handle(0), c.block(2).getCentre());
        CHECK(c.names() == "C | G | C | F", c.names());
        c.drag(handle(1), { c.block(3).getRight() - 3.0f, 160.0f });             // and to the end = one more
        CHECK(c.names() == "C | G | C | F | G", c.names());
        // from the table into the strip: between two chords, and onto one
        c.drag(Composer::cell(1, 2), { c.block(1).getX() + 4.0f, 160.0f });
        CHECK(c.names() == "C | Dm | G | C | F | G", c.names());
        c.drag(Composer::cell(1, 9), c.block(3).getCentre());
        CHECK(c.names() == "C | Dm | G | Am | F | G", c.names());
        // stretch and shrink with the right edge
        auto b = c.block(5);
        c.drag({ b.getRight() - 3.0f, 160.0f }, { b.getRight() - 3.0f - b.getWidth() * 0.5f, 160.0f });
        CHECK(c.chords().blocks[5].beats == 2, "half as long: " << c.chords().blocks[5].beats);
        // UNDO all the way back, REDO all the way forward
        const auto last = c.names();
        for (int i = 0; i < 9; ++i) c.press("UNDO");
        CHECK(c.names() == "C | Am | F | G | Fm" || c.names() == "C | Am | F | G", c.names());
        for (int i = 0; i < 9; ++i) c.press("REDO");
        CHECK(c.names() == last, c.names() << " / " << last);
        CHECK(c.r.all() == before, "none of this touched the song");
    }
    {   // helpers, KEY, METER, APPLY
        Composer c(pianoPop);
        CHECK(c.names() == "C | Am | F | G", c.names());
        c.press("RICHER");
        CHECK(c.names() == "Cmaj7 | Am7 | Fmaj7 | G7" || c.chords().blocks[3].chord.quality == int(PnordeChordBuilder::Quality::Dominant7), c.names());
        c.press("PLAINER");
        CHECK(c.names() == "C | Am | F | G", c.names());
        // a loop everybody uses, from the GENERATE menu
        auto* how = c.control<juce::ComboBox>("Where GENERATE takes");
        for (int i = 0; i < how->getNumItems(); ++i) if (how->getItemText(i).startsWith("ROYAL ROAD")) how->setSelectedItemIndex(i, juce::sendNotificationSync);
        c.press("GENERATE");
        { const auto p = c.chords(); CHECK(p.size() == 4 && p.blocks[0].chord.root == 5 && p.blocks[1].chord.root == 7 && p.blocks[2].chord.root == 4 && p.blocks[3].chord.root == 9, c.names()); }
        how->setSelectedId(1, juce::dontSendNotification);
        c.press("UNDO"); if (c.names() != "C | Am | F | G") c.press("UNDO");
        CHECK(c.names() == "C | Am | F | G", c.names());
        c.press("x 2");
        CHECK(c.chords().size() == 8 && c.chords().beats() == 32, "twice");
        c.press("UNDO");
        c.press("REHARMONISE");
        CHECK(c.chords().beats() == 16, "same length");
        c.press("UNDO");
        auto* key = c.control<juce::ComboBox>("The KEY");
        key->setSelectedId(3, juce::sendNotificationSync);                          // C -> D
        CHECK(c.names() == "D | Bm | G | A", c.names());
        key->setSelectedId(1, juce::sendNotificationSync);
        c.press("APPLY");
        CHECK(c.r.p.getChordLaneLength() == 4 && c.r.p.getChordNoteCount(0) >= 3, "written: " << c.r.p.getChordLaneLength());
        const int roots[4] { 0, 9, 5, 7 };
        for (int s = 0; s < 4; ++s)
        {
            bool has = false;
            for (int v = 0; v < c.r.p.getChordNoteCount(s); ++v) has |= c.r.p.getChordNote(s, v) % 12 == roots[s];
            CHECK(has, "step " << s << " holds its chord");
            CHECK(c.r.p.getChordSlides(s) == 0, "no rope, no slide");
        }
        CHECK(c.r.play(16.0) > 12, "and it plays");
        c.press("3  STRUM");
        c.control<juce::ComboBox>("How many beats a bar has.")->setSelectedId(PnordeMeter::m34 + 1, juce::sendNotificationSync);
        CHECK(c.chords().beats() == 12, "3/4: one bar each, " << c.chords().beats());
        c.press("APPLY");
        CHECK(c.r.p.getStrumMeter() == PnordeMeter::m34 && c.r.p.getChordLaneLength() == 12, "a step per beat");
    }
    {   // FROM LANE keeps the notes of the lane
        Composer c(pianoPop); c.press("APPLY");
        std::vector<int> lane;
        for (int v = 0; v < c.r.p.getChordNoteCount(1); ++v) lane.push_back(c.r.p.getChordNote(1, v));
        c.r.editor->dismissContainedPanel(); c.r.editor->showBandPanel(); pump(20);
        c.press("CLEAR"); c.press("FROM LANE");
        const auto p = c.chords();
        CHECK(p.size() == 4 && p.blocks[1].count == int(lane.size()), "four chords: " << c.names());
        for (size_t v = 0; v < lane.size() && p.size() == 4; ++v) CHECK(p.blocks[1].notes[v] == lane[v], "the same note " << v);
    }
    {   // a .mid file from the desktop
        std::vector<PnordeMidiExport::Note> notes;
        const int chords[4][4] { { 50, 53, 57, 60 }, { 43, 53, 59, 62 }, { 48, 52, 55, 59 }, { 45, 55, 61, 64 } };
        for (int k = 0; k < 4; ++k) for (int v : chords[k]) notes.push_back({ k * 4.0, 3.9, v, 90 });
        const auto bytes = PnordeMidiExport::writeFile(notes, 120.0, "drop test");
        const juce::TemporaryFile file(".mid");
        file.getFile().replaceWithData(bytes.data(), bytes.size());
        Composer c(pianoPop);
        auto* target = dynamic_cast<juce::FileDragAndDropTarget*>(c.window());
        CHECK(target != nullptr && target->isInterestedInFileDrag({ "x.mid" }) && !target->isInterestedInFileDrag({ "x.wav" }), "takes .mid files");
        if (target != nullptr) target->filesDropped({ file.getFile().getFullPathName() }, 100, 150);
        CHECK(c.chords().size() == 4 && c.chords().blocks[0].chord.root == 2 && c.chords().blocks[2].chord.root == 0, c.names());
    }
}
static void memoryAndLessons()
{
    {   // closing and opening shows the same window and writes nothing
        Composer c(pianoPop);
        c.press("2  VOICES"); c.press("SLIDE STEPS");
        const auto before = c.r.p.getCompositionMemory(); const auto lanes = c.r.all();
        c.r.editor->dismissContainedPanel(); pump(20); c.r.editor->showBandPanel(); pump(300);
        CHECK(c.r.p.getCompositionMemory() == before, "same memory");
        CHECK(c.r.all() == lanes, "nothing written");
        c.press("1  CHORDS");
        CHECK(c.names() == "C | Am | F | G" && c.value("mine") == "1", c.names());
    }
    {   // a project from v0.9.7 .. v0.11.0: typed chords, and a seed
        const char* old = "v=1\nadvanced=1\ngenre=1\nmode=1\nperformer=1\nbars=4\nprogression=2000\nkey=1\nscale=1\nswing=1\ntreatment=1\nvoicing=1\ngroove=1\nfeel=1\nmeter=1\nseed=77\nchords=Dm7 G7 | Cmaj7 | Am7 D7 | G7";
        Composer c(old);
        c.press("3  STRUM");
        CHECK(c.chords().size() == 6 && c.chords().blocks[0].chord.root == 2 && c.chords().blocks[0].beats == 2 && c.chords().blocks[2].beats == 4, c.names());
        const juce::String seeded = juce::String(old).replace("progression=2000", "progression=1").upToFirstOccurrenceOf("\nchords", false, false);
        Composer a(seeded), b(seeded);
        a.press("3  STRUM"); b.press("3  STRUM");
        CHECK(!a.chords().empty() && a.names() == b.names(), a.names() << " / " << b.names());
    }
    {   // every damaged memory still opens
        for (const char* broken : { "v=1\nblocks=;;;", "v=1\nblocks=99,99,1,1,1,1,1-1-1,9>9;0,0,0,0,-1,4", "v=1\nlesson=9999\npage=77\nselected=400\nownScale=999", "v=1\nrhythm0=99999\nperformer=99\ngenre=0" })
        { Composer c(broken); for (const char* tab : { "3  STRUM", "2  VOICES", "5  LEARN", "1  CHORDS" }) c.press(tab); CHECK(c.window() != nullptr, broken); }
    }
    {   // LEARN: every idea opens on every instrument, and can be taken along
        Composer c(pianoPop);
        c.press("5  LEARN");
        auto* on = c.control<juce::ComboBox>("Show the shapes");
        for (int i = 1; i <= PnordeChordDiagram::instrumentCount; ++i)
        {
            on->setSelectedId(i, juce::sendNotificationSync);
            for (const char* topic : { "YOUR KEY", "ENDINGS", "LOOPS", "BORROWED", "TENSION", "MOVES", "COLOUR" }) { c.press(topic); c.window()->createComponentSnapshot(c.window()->getLocalBounds(), true, 0.25f); }
        }
        c.press("ENDINGS"); c.press("ADD TO MY CHORDS");
        CHECK(c.names() == "C | Am | F | G | F | G7 | C", c.names());
        c.press("START WITH THESE");
        CHECK(c.names() == "F | G7 | C", c.names());
        c.press("UNDO"); c.press("UNDO");
        CHECK(c.names() == "C | Am | F | G", c.names());
    }
    {   // HEAR: notes come out while the host stands still, and end by themselves
        Composer c(pianoPop);
        juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi;
        const auto run = [&](int blocks) { std::map<int, int> open; int on = 0; for (int b = 0; b < blocks; ++b) { midi.clear(); c.r.p.processBlock(audio, midi); for (const auto m : midi) { const auto e = m.getMessage(); if (e.isNoteOn()) { ++on; ++open[e.getNoteNumber()]; } if (e.isNoteOff()) --open[e.getNoteNumber()]; } } int hanging = 0; for (const auto& [n, k] : open) hanging += k != 0; return std::pair { on, hanging }; };
        run(2);
        c.click(c.block(0).getCentre());
        const auto heard = run(300);
        CHECK(heard.first >= 3 && heard.second == 0, "chord " << heard.first << ", hanging " << heard.second);
        c.press("HEAR"); c.click(c.block(1).getCentre());
        CHECK(run(50).first == 0, "HEAR off = silent");
        c.press("PLAY"); CHECK(run(5).first >= 3, "PLAY sounds"); c.press("STOP");
        for (int b = 0; b < 40; ++b) { midi.clear(); c.r.p.processBlock(audio, midi); }
        CHECK(run(50).first == 0, "STOP stops");
    }
}
// The rows of WHOLE SONG on the VOICES page (v0.13.0: the chosen one shows its sentence, so it is taller).
static juce::Point<float> wayRow(int i) { return { 100.0f, i == 0 ? 293.0f : 310.0f + 20.0f * float(i) }; }
static void voicesPage()
{
    {   // picking a way through the chords changes the notes, not the chords
        Composer c(pianoPop);
        c.press("2  VOICES"); c.press("APPLY");
        std::set<std::string> sets;
        const auto lane = [&] { std::string s; for (int step = 0; step < 4; ++step) { for (int v = 0; v < c.r.p.getChordNoteCount(step); ++v) s += std::to_string(c.r.p.getChordNote(step, v)) + " "; s += "|"; } return s; };
        sets.insert(lane());
        for (int i = 0; i < 6; ++i) { c.press("NEXT WAY"); c.press("APPLY"); sets.insert(lane()); CHECK(c.names() == "C | Am | F | G", c.names()); }
        CHECK(sets.size() >= 5, "different voicings: " << sets.size());
        const auto way = c.value("way"); CHECK(way.isNotEmpty(), "remembered: " << way);
        c.click(wayRow(0)); CHECK(c.value("way").isEmpty(), "the first row = the genre's own");
    }
    {   // ropes
        Composer c(pianoPop);
        c.press("2  VOICES"); c.click(wayRow(1));
        c.press("SLIDE STEPS");
        auto p = c.chords();
        CHECK(c.value("mine") == "1" && !p.blocks[0].joins.empty(), "ropes from the first chord to the second");
        c.press("APPLY");
        CHECK(c.r.p.getChordSlides(1) != 0 && c.r.p.getChordSlides(2) == 0, "the second chord slides in");
        for (const auto& [a, b] : p.blocks[0].joins)
            CHECK(PnordeChordMemory::slideOf(c.r.p.getChordSlides(1), b) == p.blocks[0].notes[size_t(a)] - p.blocks[1].notes[size_t(b)], "voice " << b);
        c.press("CUT ROPES"); CHECK(c.chords().blocks[0].joins.empty(), "cut");
        // by hand: from the top voice of chord 2 to the top voice of chord 3, then back from 4 to 3
        p = c.chords();
        const int top1 = p.blocks[1].count - 1, top2 = p.blocks[2].count - 1;
        c.drag(c.dot(1, top1), c.dot(2, top2));
        CHECK(c.chords().blocks[1].joins.size() == 1 && c.chords().blocks[1].joins[0] == std::pair(top1, top2), "a rope by hand");
        c.drag(c.dot(3, 0), c.dot(2, 0));
        CHECK(c.chords().blocks[2].joins.size() == 1 && c.chords().blocks[2].joins[0] == std::pair(0, 0), "tied backwards is the same rope: " << c.value("blocks") << " / " << c.control<juce::TextButton>("Take off every rope.")->isEnabled());
        c.drag(c.dot(0, 0), c.dot(3, 0));
        CHECK(c.chords().blocks[0].joins.empty(), "too far away: no rope");
        // the last chord leads back to the first
        const int top0 = p.blocks[0].count - 1, top3 = p.blocks[3].count - 1;
        c.drag(c.dot(3, top3), c.dot(4, top0));
        CHECK(c.chords().blocks[3].joins.size() == 1, "round the loop");
        // moving a chord away cuts its ropes, nothing else
        c.press("1  CHORDS"); c.drag(c.block(0).getCentre(), { c.block(3).getRight() - 3.0f, 160.0f });
        CHECK(c.names() == "Am | F | G | C", c.names());
        for (int i : { 0, 1, 2 }) CHECK(c.chords().blocks[size_t(i)].joins.size() == 1, "in the loop they are all still neighbours: " << i);
        c.drag(c.block(0).getCentre(), { c.block(3).getX() + 4.0f, 160.0f });
        CHECK(c.names() == "F | G | Am | C", c.names());
        CHECK(c.chords().blocks[0].joins.size() == 1 && c.chords().blocks[1].joins.empty() && c.chords().blocks[2].joins.empty(), "a rope needs a neighbour");
    }
    {   // another note by hand; the other chords do not move
        Composer c(pianoPop);
        c.press("2  VOICES"); c.click(wayRow(1)); c.press("SLIDE STEPS"); c.press("CUT ROPES");
        const auto before = c.chords();
        const int top = before.blocks[2].count - 1;
        const auto from = c.dot(2, top);
        c.drag(from, { from.x, from.y - 30.0f });
        const auto after = c.chords();
        CHECK(after.blocks[2].hand && after.blocks[2].notes[size_t(top)] > before.blocks[2].notes[size_t(top)], "higher");
        for (int i : { 0, 1, 3 }) CHECK(after.blocks[size_t(i)].notes == before.blocks[size_t(i)].notes, "chord " << i << " stayed");
        c.press("NEXT WAY");
        CHECK(c.chords().blocks[2].hand && c.chords().blocks[2].notes == after.blocks[2].notes, "your own chord survives another way");
        c.press("LET PNORDE");
        CHECK(!c.chords().blocks[2].hand && c.chords().blocks[2].count == 0, "and can be let go");
    }
    for (int player : { 2, 3, 4, 5, 6, 7, 8, 9 })     // every other player: all pages, all ways, no trouble
    {
        Composer c(juce::String(pianoPop).replace("performer=10", "performer=" + juce::String(player)));
        c.press("2  VOICES");
        for (int i = 0; i < 11; ++i) { c.press("NEXT WAY"); if (i % 4 == 0) c.press("APPLY"); }
        c.press("SLIDE STEPS"); c.press("APPLY");
        CHECK(c.r.play(16.0) > 3, "player " << player);
        for (const char* tab : { "3  STRUM", "5  LEARN", "2  VOICES", "1  CHORDS" }) { c.press(tab); c.window()->createComponentSnapshot(c.window()->getLocalBounds(), true, 0.25f); }
    }
}
// Every genre of the menu: generates, shows its rhythm cards and reaches the lanes.
static void everyGenre()
{
    Composer c;
    c.press("STRUM");                                    // v0.16.0: a new song starts with BLOCK chords
    auto* genre = c.control<juce::ComboBox>("The style");
    auto* player = c.control<juce::ComboBox>("Who plays");
    if (genre == nullptr || player == nullptr) return;
    CHECK(genre->getNumItems() == PnordeBand::genreCount, "genres in the menu: " << genre->getNumItems());
    for (int g = 0; g < PnordeBand::genreCount; ++g)
    {
        genre->setSelectedId(g + 1, juce::sendNotificationSync);
        CHECK(genre->getText().isNotEmpty(), "genre " << g << " has a name in the menu");
        const int players[] { 1, 2 + g % 8 };                     // guitar, and each other player in turn
        for (int p : players)
        {
            player->setSelectedId(p + 1, juce::sendNotificationSync);
            c.press("1  CHORDS"); c.press("GENERATE");
            const auto chords = c.chords();
            CHECK(chords.size() >= 1, PnordeBand::genreName(g) << " writes chords");
            CHECK(c.value("performer").getIntValue() == p + 1, "the player really changed");
            c.press("3  STRUM"); c.press("2  VOICES"); c.press("NEXT WAY");
        }
        c.press("APPLY"); pump(5);
        if (c.r.panelWith("APPLY") == nullptr) { c.r.editor->showBandPanel(); pump(10); genre = c.control<juce::ComboBox>("The style"); player = c.control<juce::ComboBox>("Who plays"); if (genre == nullptr || player == nullptr) return; }
        int strums = 0, notes = 0;
        for (int i = 0; i < c.r.p.getChordLaneLength(); ++i) { notes += c.r.p.getChordNoteCount(i); strums += PnordeStrum::patternOf(c.r.p.getStrumStep(i)) != 0; }
        CHECK(notes > 0 && strums > 0, PnordeBand::genreName(g) << ": " << notes << " notes, " << strums << " strums in the lanes");
    }
}
static void composerPictures(const juce::File& folder, int theme)
{
    folder.createDirectory();
    const auto look = [&](Composer& c, const juce::String& name) { save(c.r, folder, "composer_" + name + "_" + juce::String(theme)); };
    {
        Composer c("v=1\ngenre=12\nperformer=10\nkey=1\nscale=3\nselected=1\nblocks=0,3,0,0,-1,4,,;9,4,0,0,-1,4,,;2,4,2,0,-1,2,,;7,2,0,0,-1,2,,;5,1,0,0,-1,4,,", theme);
        look(c, "chords"); c.press("3  STRUM"); look(c, "style"); c.press("2  VOICES"); c.press("SLIDE STEPS"); look(c, "voices"); c.press("5  LEARN"); c.press("ENDINGS"); look(c, "learn");
    }
    {
        Composer c("v=1\ngenre=4\nperformer=2\nkey=10\nscale=4\nselected=0\nblocks=9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,", theme);
        c.press("3  STRUM"); look(c, "style_guitar"); c.press("2  VOICES"); c.click(wayRow(2)); c.press("SLIDE STEPS"); look(c, "voices_guitar");
        c.press("5  LEARN"); look(c, "learn_scale"); c.press("LOOPS"); look(c, "learn_guitar");
        c.press("1  CHORDS"); c.press("COLOURS"); look(c, "chords_colours");
    }
    {   // new genres: shoegaze guitar, amapiano piano, country banjo
        const int genres[] { PnordeBand::Shoegaze, PnordeBand::Amapiano, PnordeBand::Country }, players[] { 1, 9, 6 };
        const int i = theme == 0 ? 0 : theme == 3 ? 1 : 2;
        Composer c("v=1\nseed=7\ngenre=" + juce::String(genres[i] + 1) + "\nperformer=" + juce::String(players[i] + 1), theme);
        c.press("GENERATE"); look(c, "genre_chords"); c.press("3  STRUM"); look(c, "genre_style"); c.press("2  VOICES"); look(c, "genre_voices");
    }
    { Rig r(theme); r.editor->helpButton.onClick(); pump(20); save(r, folder, "help_" + juce::String(theme)); }
}
static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    for (int theme : { 0, 3, 12 })
    {
        Rig r(theme);
        r.p.addOptionalLane(int(PnordeLane::Type::ccMacro)); r.p.addOptionalLane(int(PnordeLane::Type::pan));
        r.editor->syncFromProcessor(); r.editor->syncCCVisibility(); r.editor->resized();
        r.editor->showRhythmPanel(); pump(60);
        r.press("EUCLIDEAN"); pump(60);
        if (theme == 3) { r.click(150, 86 + 1 * 44 + 18); r.click(42, 86 + 1 * 44 + 18); }
        if (theme == 12) { r.click(42, 86 + 2 * 44 + 18); r.withTip<juce::Slider>("How long the ring")->setValue(11); }
        save(r, folder, "euclidean_" + juce::String(theme));
    }
}
int main(int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    // (no arguments)            every check, one after the other
    // --only a|b|c|d|e|f        one group; the test script runs the groups side by side
    // --pictures <folder> <n>   pictures only (0 EUCLIDEAN tab, 1.. COMPOSITION in a theme)
    const juce::String how = argc > 1 ? juce::String::fromUTF8(argv[1]) : juce::String(), what = argc > 2 ? juce::String::fromUTF8(argv[2]) : juce::String();
    if (how == "--pictures")
    {
        const int group = argc > 3 ? juce::String(argv[3]).getIntValue() : 0;
        const int themes[] { 0, 3, 12 };
        if (group == 0) pictures(juce::File(what)); else composerPictures(juce::File(what), themes[juce::jlimit(0, 2, group - 1)]);
        return 0;
    }
    const auto wanted = [&](const char* group) { return how != "--only" || what == group; };
    if (wanted("a")) euclidean();
    if (wanted("b")) slides();
    if (wanted("c")) progressionEditor();
    if (wanted("d")) memoryAndLessons();
    if (wanted("e")) voicesPage();
    if (wanted("f")) everyGenre();
    if (failures == 0) std::cout << "PASS: v0.12.0 windows\n";
    else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
