// v0.11.0 RHYTHM through the REAL editor: open, click, hear it live, Undo,
// CANCEL, BACK, pins, one-click ideas, and the notes that come out.
// With a folder as argument it also saves pictures of the window.
#include <JuceHeader.h>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <sstream>
#include <vector>
#define _ALLOW_KEYWORD_MACROS
#define private public      // test only: Undo history and lane mapping
#include "../Source/PluginEditor.h"
#undef private
#include "MessagePump.h"

static int failures = 0;
#define CHECK(c, text) do { if (!(c)) { ++failures; std::cout << "FAIL line " << __LINE__ << ": " << #c << "  " << text << "\n"; } } while (0)

namespace
{
class FakePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return info; }
    PositionInfo info;
};
struct Rig
{
    FakePlayHead head;
    PolyrhythmMIDIProcessor p;
    std::unique_ptr<PolyrhythmMIDIEditor> editor;
    explicit Rig(int theme = 0)
    {
        p.setPlayHead(&head);
        p.prepareToPlay(48000.0, 480);
        p.setThemeIndex(theme);
        editor.reset(dynamic_cast<PolyrhythmMIDIEditor*>(p.createEditor()));
        editor->setSize(1500, 900);
    }
    // Everything the generator may touch, in stored order.
    std::string lane(int row) const
    {
        std::string s = std::to_string(p.getLaneLength(row)) + "/" + std::to_string(p.getLaneDivision(row)) + "/" + std::to_string(p.getLaneTiming(row)) + "/" + std::to_string(p.getLaneSwing(row)) + ":";
        for (int i = 0; i < 128; ++i)
        {
            s += row == 0 ? (p.getStepEnabled(i) ? "x" : ".") : std::to_string(p.getLaneValue(row, i)) + ",";
            if (p.getCellProbability(row, i) != 100) s += "%" + std::to_string(p.getCellProbability(row, i));
            if (row == 6) s += "g" + std::to_string(p.getAftertouchGlide(i));
            if (row >= 7) s += "g" + std::to_string(p.getOptionalGlide(row, i)) + "c" + std::to_string(p.getCCTransitionMs(row - 7, i)) + "v" + std::to_string(p.getVibratoDepth(i));
        }
        return s;
    }
    std::string all() const { std::string s; for (int r = 0; r < 21; ++r) s += lane(r) + "\n"; return s; }
    juce::Component* panel() const { return panelWith("VARY"); }
    juce::Component* panelWith(const char* button) const
    {
        juce::Component* found = nullptr;
        std::function<void(juce::Component&)> look = [&](juce::Component& c)
        {
            if (auto* b = dynamic_cast<juce::TextButton*>(&c); b != nullptr && b->getButtonText() == button) found = b->getParentComponent();
            for (auto* child : c.getChildren()) look(*child);
        };
        look(*editor);
        return found;
    }
    void press(const juce::String& text, const char* window = "VARY") const
    {
        if (auto* w = panelWith(window))
            for (auto* child : w->getChildren())
                if (auto* b = dynamic_cast<juce::Button*>(child); b != nullptr && b->getButtonText() == text)
                {
                    if (b->getClickingTogglesState() || dynamic_cast<juce::ToggleButton*>(b) != nullptr) b->setToggleState(!b->getToggleState(), juce::dontSendNotification);
                    b->onClick();
                    return;
                }
        CHECK(false, "no button " << text);
    }
    void click(float x, float y, bool right = false, const char* window = "VARY") const
    {
        auto* w = panelWith(window);
        if (w == nullptr) { CHECK(false, "no window"); return; }
        const auto now = juce::Time::getCurrentTime();
        const juce::Point<float> at(x, y);
        const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at,
                                 juce::ModifierKeys(right ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier), 1.0f,
                                 juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                                 juce::MouseInputSource::defaultTiltY, w, w, now, at, now, 1, false);
        w->mouseDown(e); w->mouseUp(e);
    }
    template <typename Kind> Kind* withTip(const juce::String& start) const
    {
        if (auto* w = panel())
            for (auto* child : w->getChildren())
                if (auto* k = dynamic_cast<Kind*>(child); k != nullptr && k->getTooltip().startsWith(start)) return k;
        CHECK(false, "no control: " << start);
        return nullptr;
    }
    int steps(int row) const { int n = 0; for (int i = 0; i < p.getLaneLength(row); ++i) n += p.getStepEnabled(i) ? 1 : 0; return n; }
    // Notes that start during `beats`, played from the top.
    int play(double beats)
    {
        juce::AudioBuffer<float> audio(2, 480);
        juce::MidiBuffer midi;
        int notes = 0;
        head.info.setBpm(120.0); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
        head.info.setIsPlaying(false); p.processBlock(audio, midi);
        const double perBlock = 480.0 / 48000.0 * 2.0;
        for (int block = 0; block * perBlock < beats - 1.0e-6; ++block)
        {
            head.info.setIsPlaying(true); head.info.setPpqPosition(block * perBlock);
            midi.clear();
            p.processBlock(audio, midi);
            for (const auto m : midi) if (m.getMessage().isNoteOn()) ++notes;
        }
        head.info.setIsPlaying(false); midi.clear(); p.processBlock(audio, midi);
        return notes;
    }
};
}

static void window()
{
    Rig r;
    // A song with its own values, a rotated lane and an odd length.
    for (int i = 0; i < 128; ++i) { r.p.setStepEnabled(i, i % 4 == 0); r.p.setLaneValue(1, i, (i % 7) * 10); r.p.setLaneValue(2, i, 40 + i % 50); }
    r.p.setLaneLength(1, 12); r.p.setLaneRotation(2, 3);
    const auto before = r.all();
    // Opening and closing changes nothing.
    r.editor->showRhythmPanel(); pump(120);
    CHECK(r.panel() != nullptr, "the window opens");
    CHECK(r.all() == before, "opening writes nothing");
    r.press("X"); pump(60);
    CHECK(r.panel() == nullptr && r.all() == before && r.editor->undoStates.empty(), "X without a change leaves no trace");
    // REROLL is heard at once; one Undo step for the whole visit.
    r.editor->showRhythmPanel(); pump(60);
    r.press("REROLL"); pump(120);
    const auto rolled = r.all();
    CHECK(rolled != before, "LIVE writes");
    CHECK(r.lane(1) == [&] { Rig q; for (int i = 0; i < 128; ++i) q.p.setLaneValue(1, i, (i % 7) * 10); q.p.setLaneLength(1, 12); return q.lane(1); }(), "PITCH is not ticked: untouched");
    r.press("VARY"); pump(120);
    r.press("VARY"); pump(120);
    for (int i = 0; i < 8 && r.all() == rolled; ++i) { r.press("VARY"); pump(120); }      // REROLL is random, and one time in twelve two steps lead back to where they began
    CHECK(r.all() != rolled, "VARY changes it");
    r.press("DONE"); pump(60);
    CHECK(r.panel() == nullptr && r.editor->undoStates.size() == 1, "one Undo step, has " << r.editor->undoStates.size());
    r.editor->undoButton.onClick();
    CHECK(r.all() == before, "Undo brings everything back");
    r.editor->redoButton.onClick();
    CHECK(r.all() != before, "Redo");
    r.editor->undoButton.onClick();
    // CANCEL: as if it never happened.
    r.editor->showRhythmPanel(); pump(60);
    r.press("REROLL"); pump(120); r.press("REROLL"); pump(120);
    CHECK(r.all() != before, "changed");
    r.press("CANCEL"); pump(60);
    CHECK(r.all() == before && r.panel() == nullptr && r.editor->undoStates.empty(), "CANCEL restores and leaves no Undo step (" << r.editor->undoStates.size() << ")");
    // LIVE off: only DONE writes.
    r.editor->showRhythmPanel(); pump(60);
    r.press("LIVE"); r.press("REROLL"); pump(150);
    CHECK(r.all() == before, "LIVE off: silent");
    r.press("DONE"); pump(60);
    CHECK(r.all() != before, "DONE writes");
    r.editor->undoButton.onClick();
    // BACK returns to the roll before.
    r.editor->showRhythmPanel(); pump(60);
    r.press("REROLL"); pump(600);
    const auto first = r.all();
    r.press("REROLL"); pump(600);
    CHECK(r.all() != first, "second roll");
    r.press("UNDO", "REROLL"); pump(120);
    CHECK(r.all() == first, "BACK");
    // A pinned step survives every roll. Step 6 of the first bar.
    const auto pin = [&](int step) { r.click(28 + 26 + (636 - 26) / 16.0f * (static_cast<float>(step) + 0.5f), 124 + 17 + 60); };
    const bool was = r.p.getStepEnabled(5);
    pin(5); pump(120);
    CHECK(r.p.getStepEnabled(5) != was, "a click flips the step");
    for (int i = 0; i < 6; ++i) { r.press("REROLL"); pump(60); CHECK(r.p.getStepEnabled(5) != was, "pinned through roll " << i); }
    // Ticks: SEQ off = your own pattern, the others follow it.
    r.press("CANCEL"); pump(60);
    r.editor->showRhythmPanel(); pump(60);
    r.click(700, 392); pump(120);                          // the first chip is SEQ
    CHECK(r.lane(0) == before.substr(0, before.find('\n')) && r.lane(2) != "", "SEQ kept");
    r.press("REROLL"); pump(120);
    CHECK(r.lane(0) == before.substr(0, before.find('\n')), "SEQ still kept");
    r.press("CANCEL"); pump(60);
    // The host switches Quick Program: the window closes and writes nothing there.
    r.editor->showRhythmPanel(); pump(60);
    r.p.selectProgram(1); pump(150);
    const auto other = r.all();
    r.press("REROLL"); pump(200);
    CHECK(r.panel() == nullptr && r.all() == other, "another program is never overwritten");
}
static void settings()
{
    // The window's settings travel with the project.
    Rig r;
    r.editor->showRhythmPanel(); pump(60);
    auto* style = r.withTip<juce::ComboBox>("The kind of rhythm");
    int samba = 0;
    for (int i = 0; i < PnordeRhythm::styleCount(); ++i) if (std::string(PnordeRhythm::style(i).name) == "SAMBA") samba = i;
    style->setSelectedId(samba + 1, juce::sendNotificationSync);
    r.withTip<juce::Slider>("Build-up")->setValue(77, juce::sendNotificationSync);
    pump(120);
    CHECK(r.p.getLaneSwing(0) == PnordeRhythm::style(samba).swing, "the style's swing is written");
    r.press("DONE"); pump(60);
    juce::MemoryBlock saved; r.p.getStateInformation(saved);
    Rig q; q.p.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    CHECK(q.p.getRhythmMemory().isNotEmpty() && q.p.getRhythmMemory() == r.p.getRhythmMemory(), "settings saved");
    CHECK(q.all() == r.all(), "lanes saved");
    q.editor->showRhythmPanel(); pump(60);
    CHECK(juce::roundToInt(q.withTip<juce::Slider>("Build-up")->getValue()) == 77 && q.withTip<juce::ComboBox>("The kind of rhythm")->getSelectedId() == samba + 1, "settings restored");
    // Broken memory text is harmless.
    for (const char* junk : { "", "v=1", "v=2\nstyle=9", "v=1\nstyle=99999\nhits=-5\nseed=abc\npins=0129x\nrows=0,99,abc\nmeter=77\nspeed=-3", "\x01\x02=\x03" })
    {
        q.p.setRhythmMemory(junk); q.editor->showRhythmPanel(); pump(40); q.press("REROLL"); pump(60);
        CHECK(q.p.getLaneLength(0) >= 1 && q.p.getLaneLength(0) <= 128, "junk"); q.press("CANCEL"); pump(40);
    }
}
static void oneClick()
{
    Rig r;
    using Quick = PolyrhythmMIDIEditor::QuickRhythm;
    for (int i = 0; i < 128; ++i) { r.p.setStepEnabled(i, i % 4 == 0); r.p.setLaneValue(1, i, (i % 5) * 20); }
    r.p.setLaneRotation(0, 2);
    r.p.setMidiChannelLaneEnabled(true);
    for (int i = 0; i < 128; ++i) r.p.setLaneValue(20, i, 3);
    const auto before = r.all(), channels = r.lane(20);
    const std::pair<Quick, int> ideas[] { { Quick::surprise, 0 }, { Quick::varyAll, 12 }, { Quick::varyAll, 75 }, { Quick::newLane, 0 }, { Quick::newLane, 1 }, { Quick::varyLane, 2 },
                                          { Quick::clocks, 1 }, { Quick::clocks, 2 }, { Quick::clocks, 3 }, { Quick::clocks, 4 } };
    for (const auto& [what, option] : ideas)
        for (int again = 0; again < 6; ++again)
        {
            r.editor->quickRhythm(what, option);
            CHECK(r.all() != before, "idea " << static_cast<int>(what) << "/" << option << " does something");
            CHECK(r.lane(20) == channels, "MIDI CHANNEL is never randomised");
            if (what == Quick::newLane || what == Quick::varyLane)
                for (int row = 0; row < 21; ++row)
                {
                    std::string old; { std::istringstream s(before); for (int k = 0; k <= row; ++k) std::getline(s, old); }
                    CHECK(row == option || r.lane(row) == old, "only lane " << option << " changes, not " << row);
                }
            CHECK(r.editor->undoStates.size() == 1, "one Undo step");
            r.editor->undoButton.onClick();
            CHECK(r.all() == before, "Undo");
        }
}
static void sounding()
{
    // What the picture promises is what plays: hits per bar = notes per bar.
    for (int style : { 1, 5, 10, 22, 33 })
    {
        Rig r;
        r.editor->showRhythmPanel(); pump(40);
        r.withTip<juce::ComboBox>("The kind of rhythm")->setSelectedId(style + 1, juce::sendNotificationSync);
        r.withTip<juce::Slider>("Build-up")->setValue(0, juce::sendNotificationSync);
        r.press("DONE"); pump(40);
        const int hits = r.steps(0), notes = r.play(r.p.getLaneLength(0) * PnordeRhythm::stepBeatsOf(r.p.getLaneDivision(0), r.p.getLaneTiming(0)));
        CHECK(hits > 1 && notes == hits, PnordeRhythm::style(style).name << ": " << hits << " hits, " << notes << " notes");
        std::cout << "  " << PnordeRhythm::style(style).name << ": " << hits << " hits -> " << notes << " notes\n";
    }
}
static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    const auto save = [&](Rig& r, const char* name)
    {
        for (int i = 0; i < 40; ++i) r.editor->timerCallback();
        const auto image = r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f);
        const auto file = folder.getChildFile(juce::String("v0110_") + name + ".png");
        file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out);
    };
    const auto shoot = [&](int theme, int style, int bars, bool advanced, const char* name, const char* extra = "")
    {
        Rig r(theme);
        juce::String memory = "v=1\nstyle=" + juce::String(style) + "\nlength=" + juce::String(bars == 0 ? 1 : 100 + bars) + "\nadvanced=" + (advanced ? "1" : "0") + "\nlive=1\nrows=0,2,3";
        r.p.setRhythmMemory(memory + "\n" + extra);
        r.editor->showRhythmPanel(); pump(40);
        r.p.laneCurrentSteps[0].store(6); r.p.hostPlaying.store(true);
        pump(80);
        save(r, name);
        r.p.hostPlaying.store(false);
    };
    shoot(0, 5, 0, false, "rhythm_simple_light");
    shoot(12, 10, 4, false, "rhythm_house_4_bars", "variation=45\nfill=60\nseed=77\nrepeats=20");
    shoot(3, 29, 2, true, "rhythm_advanced_dark", "variation=45\nfill=60\nseed=21\nalive=50\npins=0010002");
    shoot(5, 33, 0, false, "rhythm_bembe_triplets");
    shoot(1, 17, 8, true, "rhythm_footwork_8_bars", "variation=70\nseed=9");
}
// Step 5: the CHORD lane's CHORDS | MELODY | BOTH switch and the lane menus.
static void laneHeaders()
{
    Rig r;
    auto& e = *r.editor;
    r.p.setChordLaneShown(true); r.p.setProgramLaneEnabled(true); r.p.setStrumShown(true);
    e.syncCCVisibility(); e.resized();
    e.targetScrollY = e.scrollY = e.maxScroll();
    e.resized();
    const auto click = [&](juce::Point<float> at)
    {
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent m(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &e, &e, now, at, now, 1, false);
        e.mouseDown(m); e.mouseUp(m);
    };
    CHECK(e.chordModeBox(0).getY() > 100.0f && e.chordModeBox(2).getBottom() < 830.0f, "the CHORD header is on screen");
    for (int mode : { 2, 1, 0, 2, 0, 1 })
    {
        const size_t steps = e.undoStates.size();
        click(e.chordModeBox(mode).getCentre());
        CHECK(e.chordMode() == mode, "clicking segment " << mode << " selects it");
        CHECK(r.p.getChordPlayMode() == (mode == 2 ? 1 : 0), "play mode for " << mode);
        if (mode < 2) CHECK(r.p.getChordPriority() == (mode == 0), "who comes first for " << mode);
        CHECK(e.undoStates.size() == steps + 1, "one Undo step");
        click(e.chordModeBox(mode).getCentre());
        CHECK(e.undoStates.size() == steps + 1, "clicking the lit segment again changes nothing");
    }
    e.undoButton.onClick(); CHECK(e.chordMode() == 0, "Undo brings the last choice back");
    // The switch, the menu button, the title and the length box never overlap.
    for (int row = 0; row < PolyrhythmMIDIProcessor::visualLaneCount + 1; ++row)
    {
        if (!e.laneMenuShown(row)) continue;
        const auto box = e.laneMenuButton(row);
        CHECK(box.getX() > e.workLeft() + 184.0f && box.getRight() < e.workLeft() + 210.0f, "menu button " << row << " fits between name and pages");
        for (int mode = 0; mode < 3; ++mode) CHECK(!box.intersects(e.chordModeBox(mode)), "menu button " << row << " is clear of the switch");
        if (r.p.getKeysThru()) CHECK(!box.intersects(e.strumKeysChip()), "and of the KEYS chip");
        if (box.getY() > 99.0f && box.getBottom() < 826.0f) CHECK(e.laneMenuAt(box.getCentre()) == row, "lane " << row << " answers");
    }
    for (int w : { 1000, 1200, 1500, 2200 })
    {
        e.setSize(w, w * 3 / 5);
        const float h = float(e.getHeight());
        CHECK(e.chordModeBox(0).getY() >= e.laneMenuButton(PolyrhythmMIDIEditor::lanes + 1).getY(), "switch is under the title at " << w);
        CHECK(e.chordModeBox(0).getBottom() <= e.chordLaneTop() + h * 0.049f, "switch is above the length box at " << w);
        CHECK(e.chordModeBox(2).getRight() <= e.workLeft() + 208.0f, "switch is left of the page buttons at " << w);
    }
}
// Step 6: a tuning reaches the sound, the picture, Undo and the saved project.
static std::vector<int> chordNotes(const PolyrhythmMIDIProcessor& p, int step)
{
    std::vector<int> n;
    for (int i = 0; i < p.getChordNoteCount(step); ++i) n.push_back(p.getChordNote(step, i));
    std::sort(n.begin(), n.end());
    return n;
}
static void tunings()
{
    Rig r;
    const char* window = "APPLY CHORD";
    const auto chord = [&](int root)      // CHORD window, GUITAR, this root, Major, APPLY
    {
        r.editor->showChordRecorder(0); pump(30);
        r.click(20 + 20, 218, false, window);
        r.click(20 + float(root) * 41.8f + 10, 100, false, window);
        r.click(20 + 10, 130, false, window);
        r.press("APPLY CHORD", window);
        r.editor->dismissContainedPanel(); pump(30);
        return chordNotes(r.p, 0);
    };
    CHECK(chord(2) == (std::vector<int> { 50, 57, 62, 66 }), "standard D major = xx0232");
    r.p.setStringSetup(0, PnordeStringTunings::pack(9, 0));      // OPEN D
    CHECK(chord(2) == (std::vector<int> { 38, 45, 50, 54, 57, 62 }), "open D: all six strings open");
    r.p.setStringSetup(0, PnordeStringTunings::pack(0, 3));
    CHECK(chord(3) == (std::vector<int> { 51, 55, 58, 63, 67 }), "capo 3: Eb with the C shape");
    // Saved with the project, and only then.
    juce::MemoryBlock state; r.p.getStateInformation(state);
    { Rig other; other.p.setStateInformation(state.getData(), int(state.getSize())); CHECK(other.p.getStringSetup(0) == PnordeStringTunings::pack(0, 3), "tuning travels with the project"); CHECK(chordNotes(other.p, 0) == chordNotes(r.p, 0), "and the chord"); }
    { Rig other, fresh; juce::MemoryBlock plain; fresh.p.getStateInformation(plain); other.p.setStringSetup(0, 5); other.p.setStateInformation(plain.getData(), int(plain.getSize())); CHECK(other.p.getStringSetup(0) == 0, "a project without tunings is in standard"); }
    // Undo takes a tuning back.
    r.editor->beginEdit(); r.p.setStringSetup(0, 16); r.editor->finishEdit();
    r.editor->undoButton.onClick();
    CHECK(r.p.getStringSetup(0) == PnordeStringTunings::pack(0, 3), "Undo: back to capo 3");
}
// Copy / paste / clear a lane: between Quick Programs, between two PNORDEs, one Undo step.
static void laneClips()
{
    Rig r, other;
    const int chordRow = PolyrhythmMIDIProcessor::laneCount + 1;
    for (int i = 0; i < 128; ++i) { r.p.setLaneValue(1, i, (i * 5) % 12); r.p.setCellProbability(1, i, 30 + i % 70); r.p.setPitchCellEnabled(i, i % 3 != 0); r.p.setStepEnabled(i, i % 4 == 0); }
    r.p.setLaneLength(1, 13); r.p.setLaneStartStep(1, 2); r.p.setLaneRotation(1, 3); r.p.setLaneDirection(1, 2); r.p.setLaneDivision(1, 5); r.p.setLaneTiming(1, 1); r.p.setLaneSwing(1, 60);
    const auto pitch = [](Rig& x) { std::string s = x.lane(1); for (int i = 0; i < 128; ++i) s += std::to_string(x.p.getCellProbability(1, i)) + (x.p.getPitchCellEnabled(i) ? "a" : "b"); return s + std::to_string(x.p.getLaneStartStep(1)) + "/" + std::to_string(x.p.getLaneRotation(1)) + "/" + std::to_string(x.p.getLaneDirection(1)) + "/" + std::to_string(x.p.getLaneSwing(1)) + "/" + std::to_string(x.p.getLaneTiming(1)); };
    const auto before = pitch(other), source = pitch(r);
    CHECK(before != source, "different lanes");
    r.editor->laneClipAction(1, 40);
    const auto gates = other.lane(0), velocities = other.lane(2);
    other.editor->laneClipAction(1, 41);
    CHECK(pitch(other) == source, "PITCH pasted into another PNORDE");
    CHECK(other.lane(0) == gates && other.lane(2) == velocities, "nothing else moved");
    other.editor->laneClipAction(2, 41);
    CHECK(other.lane(2) == velocities, "a PITCH lane does not fit VELOCITY");
    other.editor->undoButton.onClick();
    CHECK(pitch(other) == before, "one Undo takes the paste back");
    // Between Quick Programs of one PNORDE.
    r.p.selectProgram(1); r.editor->laneClipAction(1, 41);
    CHECK(pitch(r) == source, "PITCH pasted into Quick Program 2");
    r.p.selectProgram(0); CHECK(pitch(r) == source, "Quick Program 1 unchanged");
    r.editor->laneClipAction(1, 42);
    for (int i = 0; i < 128; ++i) CHECK(r.p.getLaneValue(1, i) == 0 && r.p.getCellProbability(1, i) == 100 && r.p.getPitchCellEnabled(i), "cleared " << i);
    CHECK(r.p.getLaneLength(1) == 13, "clearing keeps the length");
    r.editor->laneClipAction(2, 42); CHECK(r.p.getLaneValue(2, 5) == 70, "velocity clears to 70");
    r.editor->laneClipAction(0, 42); CHECK(r.steps(0) == 0, "SEQ clears to off");
    // CHORD, with its strum cells.
    std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> notes {}; notes.fill(-1); notes[0] = 50; notes[1] = 57; notes[2] = 62; notes[3] = 66;
    r.p.setChordNotes(3, notes, 4); r.p.setChordSemitones(3, 2); r.p.setStrumStep(3, PnordeStrum::pack(4, 1)); r.p.setChordLaneLength(7); r.p.setChordLaneDivision(4);
    r.editor->laneClipAction(chordRow, 40); other.editor->laneClipAction(chordRow, 41);
    CHECK(chordNotes(other.p, 3) == chordNotes(r.p, 3) && other.p.getChordSemitones(3) == 2 && other.p.getStrumStep(3) == r.p.getStrumStep(3) && other.p.getChordLaneLength() == 7 && other.p.getChordLaneDivision() == 4, "CHORD lane pasted");
    other.editor->undoButton.onClick(); CHECK(other.p.getChordNoteCount(3) == 0, "Undo: no chord");
    r.editor->laneClipAction(chordRow, 42); CHECK(r.p.getChordNoteCount(3) == 0, "CHORD cleared");
    // Doubling a lane doubles its chances.
    r.p.setLaneLength(1, 8); r.p.setCellProbability(1, 2, 35); r.p.duplicateLanePattern(1); CHECK(r.p.getCellProbability(1, 10) == 35, "Double it keeps the chances");
}
static void chordPictures(const juce::File& folder)
{
    const auto save = [&](Rig& r, const char* name)
    {
        pump(60);
        const auto image = r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f);
        const auto file = folder.getChildFile(juce::String("v0110_") + name + ".png");
        file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out);
    };
    const char* window = "APPLY CHORD";
    const auto chordShot = [&](int theme, int player, int root, int quality, int feel, int setup, const char* name, bool advanced = false)
    {
        Rig r(theme);
        r.p.setStringSetup(player, setup);
        r.editor->showChordRecorder(0); pump(30);
        r.click(20 + float(player) * 83.7f + 20, 218, false, window);
        r.click(20 + float(root) * 41.8f + 10, 100, false, window);
        r.click(20 + float(quality % 5) * 100.4f + 10, 130 + float(quality / 5) * 27.0f, false, window);
        r.click(44 + 113.5f * float(feel) + 20, 260, false, window);
        if (advanced) r.press("ADVANCED", window);
        save(r, name);
        if (advanced) r.press("SIMPLE", window);
    };
    chordShot(1, 0, 7, 0, 3, 0, "chord_guitar_standard");
    chordShot(3, 0, 2, 0, 3, 16, "chord_guitar_dadgad");
    chordShot(0, 0, 4, 0, 2, PnordeStringTunings::pack(4, 2), "chord_guitar_drop_d_capo_2");
    chordShot(12, 1, 9, 4, 2, 0, "chord_piano");
    chordShot(5, 3, 0, 0, 1, 1, "chord_banjo_double_c");
    chordShot(1, 0, 9, 1, 2, 12, "chord_advanced_open_g", true);
    for (int setup : { 0, 7 })
    {
        Rig r(setup == 0 ? 0 : 12);
        r.p.setStringSetup(0, setup);
        r.editor->showStrumEditor(PnordeStrum::findPattern("FOLK", PnordeStrum::guitar)); pump(30);
        save(r, setup == 0 ? "strum_guitar_standard" : "strum_guitar_drop_c");
    }
    for (int theme : { 0, 12 })
    {
        Rig r(theme);
        r.editor->helpButton.onClick();
        save(r, theme == 0 ? "help_light" : "help_dark");
    }
    for (int genre : { 0, 3 })
    {
        Rig r(genre == 0 ? 3 : 0);
        r.p.setStringSetup(0, PnordeStringTunings::pack(1, 0));
        r.p.setCompositionMemory("v=1\nadvanced=0\ngenre=" + juce::String(genre + 1) + "\nmode=1\nperformer=" + juce::String(genre == 0 ? 2 : 1) + "\nbars=4\nprogression=1\nkey=1\nscale=1\nswing=1\ntreatment=1\nvoicing=1\ngroove=1\nfeel=1\nmeter=1");
        r.editor->showBandPanel(); pump(30);
        save(r, genre == 0 ? "composition_a" : "composition_b");
    }
}
static void mainPictures(const juce::File& folder)
{
    for (int theme : { 0, 3, 12 })
    {
        Rig r(theme);
        auto& e = *r.editor;
        r.p.setChordLaneShown(true); r.p.setProgramLaneEnabled(true); r.p.setStrumShown(true);
        r.p.addOptionalLane(int(PnordeLane::Type::ccMacro)); r.p.addOptionalLane(int(PnordeLane::Type::noteRepeat));
        for (int i = 0; i < 16; ++i) r.p.setCellProbability(0, i, i % 5 == 3 ? 60 : 100);
        e.syncFromProcessor(); e.syncCCVisibility(); e.resized();
        const auto save = [&](const char* name)
        {
            for (int i = 0; i < 60; ++i) e.timerCallback();
            const auto image = e.createComponentSnapshot(e.getLocalBounds(), true, 1.0f);
            const auto file = folder.getChildFile(juce::String("v0110_main_") + name + "_" + juce::String(theme) + ".png");
            file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out);
        };
        save("top");
        e.targetScrollY = e.scrollY = e.maxScroll(); e.resized();
        e.trackMouse(e.chordModeBox(2).getCentre());
        save("bottom");
    }
}
#include "RhythmList.h"
#include "OldRatchets.h"
int main(int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;
    // Its own settings file: never the one the installed PNORDE uses.
    const juce::TemporaryFile testSettings(".settings");
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    if (argc > 2 && juce::String(argv[1]) == "--rhythms") { rhythmList(argv[2]); return 0; }      // RhythmList.h: compare two versions
    if (argc > 3 && juce::String(argv[1]) == "--make") { makeOldSongs(juce::File(juce::String::fromUTF8(argv[2])), juce::String(argv[3]).getIntValue()); return 0; }      // OldRatchets.h
    if (argc > 3 && juce::String(argv[1]) == "--hear") { hearOldSongs<FakePlayHead>(juce::File(juce::String::fromUTF8(argv[2])), argv[3]); return 0; }
    if (argc > 1) { const juce::File folder(juce::String::fromUTF8(argv[1])); pictures(folder); mainPictures(folder); chordPictures(folder); return 0; }
    window(); settings(); oneClick(); sounding(); laneHeaders(); tunings(); laneClips();
    if (failures == 0) std::cout << "PASS: v0.11.0 RHYTHM window - live, one Undo per visit, CANCEL, BACK, pins, one-click ideas, saved settings, notes = hits; CHORDS | MELODY | BOTH switch, lane menus, tunings, copy and paste\n";
    else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
