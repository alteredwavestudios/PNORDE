// ============================================================================
// PNORDE developer tool: editor snapshot (v0.9.4)
// ============================================================================
// Builds a real processor + editor in memory, sets up a chord progression with
// STRUM styles and a NOTE REPEAT lane, plays a moment of fake transport so the
// playhead lights are on, scrolls to the CHORD lane and saves a PNG.
// v0.9.1 also saves every theme (top of the editor, all lanes added, KEYS THRU
// on) as theme_NN.png, to check lane colours and the Japanese palettes.
// v0.9.2 also saves the BAND panel for several genres (band_*.png) and the
// lanes after applying a BAND song (band_applied_*.png).
// v0.9.3: the merged COMPOSITION panel (composition_*.png) in chords, modal,
// grammar, orchestral and maqam-melody setups, and the lanes after applying.
// v0.9.4: footer OUT + EXPRESS (wide and narrow), the OUTPUT + EXPRESS panel
// in MPE and KEYMAP, the STRUM EDITOR on presets and on a MY PATTERN, and
// maqam chords from COMPOSITION.
// Usage: PnordeEditorSnapshot <out-folder>
// ============================================================================
#include <JuceHeader.h>
#include <array>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <vector>
#define _ALLOW_KEYWORD_MACROS
#define private public      // developer tool only: reach the scroll position
#include "../Source/PluginEditor.h"
#include "../Source/PnordeBand.h"
#include "../Source/PnordeStrum.h"
#undef private
#include "../Source/PnordeMidiExport.h"
#include "../Source/PnordeDiagramView.h"

namespace
{
class FakePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return info; }
    PositionInfo info;
};
int strumIndex(const char* shortName)
{
    for (int k_ = 0, i = 0; k_ < PnordeStrum::libraryCount() && ((i = PnordeStrum::libraryIndex(k_)), true); ++k_)
        if (std::string(PnordeStrum::pattern(i).shortName) == shortName) return i;
    return 0;
}
// Scroll to the bottom (the timer does not scroll an editor that is not on
// screen). 10 visible rows: 7 core + NOTE REPEAT + PROGRAM + CHORD.
void scrollToBottom(PolyrhythmMIDIEditor& editor, bool strumShown)
{
    const float h = static_cast<float>(editor.getHeight());
    editor.targetScrollY = editor.scrollY =
        h * (0.155f + 9 * 0.110f + 0.105f - 0.918f) + (strumShown ? h * 0.064f : 0.0f);
    editor.scrollContent.setTopLeftPosition(0, -juce::roundToInt(editor.scrollY));
    editor.resized();
}
void save(PolyrhythmMIDIEditor& editor, const juce::File& file)
{
    for (int i = 0; i < 40; ++i) editor.timerCallback();
    auto image = editor.createComponentSnapshot(editor.getLocalBounds(), true, 1.0f);
    file.deleteFile();
    juce::FileOutputStream out(file);
    juce::PNGImageFormat().writeImageToStream(image, out);
    std::cout << "wrote " << file.getFullPathName() << '\n';
}
}

// v0.10.0: the CHORD window, STRUM EDITOR, COMPOSITION (simple / advanced), the
// drawn strum menu rows, and a new instance without the CHORD lane.
static int shootV0100(const juce::File& folder)
{
    FakePlayHead head;
    PolyrhythmMIDIProcessor p;
    p.setPlayHead(&head);
    p.prepareToPlay(48000.0, 480);
    std::unique_ptr<PolyrhythmMIDIEditor> editor;
    const auto fresh = [&](int theme)
    {
        p.setThemeIndex(theme);
        editor.reset();
        editor.reset(dynamic_cast<PolyrhythmMIDIEditor*>(p.createEditor()));
        editor->setSize(1500, 900);
    };
    const auto panelWith = [&](const juce::String& buttonText) -> juce::Component*
    {
        juce::Component* found = nullptr;
        std::function<void(juce::Component&)> look = [&](juce::Component& c)
        {
            if (auto* b = dynamic_cast<juce::TextButton*>(&c); b != nullptr && b->isVisible() && b->getButtonText() == buttonText) found = b->getParentComponent();
            for (auto* child : c.getChildren()) look(*child);
        };
        look(*editor);
        return found;
    };
    const auto press = [&](const juce::String& text)
    {
        if (auto* panel = panelWith(text))
            for (auto* child : panel->getChildren())
                if (auto* b = dynamic_cast<juce::TextButton*>(child); b != nullptr && b->getButtonText() == text) { b->onClick(); return; }
        std::cerr << "no button " << text << "\n";
    };
    const auto click = [&](juce::Component* panel, float x, float y, bool moveOnly = false)
    {
        if (panel == nullptr) { std::cerr << "no panel\n"; return; }
        const auto now = juce::Time::getCurrentTime();
        const juce::Point<float> at(x, y);
        const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 1.0f,
                                 juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                                 juce::MouseInputSource::defaultTiltY, panel, panel, now, at, now, 1, false);
        if (moveOnly) { panel->mouseMove(e); return; }
        panel->mouseDown(e); panel->mouseUp(e);
    };
    const auto shot = [&](const char* name) { save(*editor, folder.getChildFile(juce::String("v0100_") + name + ".png")); };
    fresh(0);
    shot("new_instance_no_chord_lane");
    p.setChordLaneShown(true);
    // CHORD window: piano, then guitar (the guitar is the default: the setting ends where it began).
    fresh(12);
    editor->showChordRecorder(0);
    auto* chord = panelWith("APPLY CHORD");
    click(chord, 20 + 83.7f + 20, 218);            // PIANO
    click(chord, 20 + 9 * 41.8f + 10, 100);        // A
    click(chord, 20 + 4 * 100.4f + 10, 130);       // Minor 7
    click(chord, 44 + 113.5f * 2 + 20, 260);       // a feel
    shot("chord_simple_piano");
    press("APPLY CHORD");
    fresh(1);
    editor->showChordRecorder(1);
    chord = panelWith("APPLY CHORD");
    click(chord, 20 + 2 * 83.7f + 20, 218);        // UKULELE
    click(chord, 44 + 113.5f * 1 + 20, 260);
    shot("chord_simple_ukulele");
    click(chord, 20 + 20, 218);                    // GUITAR
    click(chord, 20 + 7 * 41.8f + 10, 100);        // G
    click(chord, 44 + 113.5f * 3 + 20, 260);
    shot("chord_simple_guitar");
    press("APPLY CHORD");
    // APPLY wrote the chord AND its rhythm into the step, and the lane is visible.
    if (p.getChordNoteCount(1) != 6 || PnordeStrum::pattern(PnordeStrum::patternOf(p.getStrumStep(1))).family != PnordeStrum::guitar
        || PnordeStrum::patternOf(p.getStrumStep(0)) == 0) { std::cerr << "APPLY CHORD did not write chord + feel\n"; return 1; }
    press("ADVANCED");
    shot("chord_advanced");
    press("SIMPLE");
    press("RECORD MIDI");
    shot("chord_record");
    // STRUM EDITOR
    fresh(0);
    editor->showStrumEditor(PnordeStrum::findPattern("FOLK", PnordeStrum::guitar), 1);
    shot("strum_simple_guitar");
    {   // A click walks a column: nothing -> down -> up -> stop -> nothing (on a THIS SONG copy).
        const auto strokes = [&](int step)
        {
            const int notes[5] { 48, 52, 55, 60, 64 };
            const auto board = PnordeChordDiagram::fretboard(notes, 5, PnordeChordDiagram::guitar);
            const auto& pattern = PnordeStrum::pattern(PnordeStrum::patternOf(p.getStrumStep(step)));
            return PnordeChordDiagram::strokeLine(PnordeChordDiagram::strip(pattern, pattern.grid, notes, 5, &board, PnordeChordDiagram::guitar));
        };
        p.setStrumStep(1, PnordeStrum::pack(PnordeStrum::findPattern("FOLK", PnordeStrum::guitar), -1));
        auto* strum = panelWith("USE ON EVERY STRUM STEP");
        const char* expected[] { "v v v ^ . ^ v ^", "v ^ v ^ . ^ v ^", "v x v ^ . ^ v ^", "v . v ^ . ^ v ^" };
        for (const char* want : expected)
        {
            click(strum, 405.0f, 300.0f);
            if (strokes(1) != want) { std::cerr << "column click: " << strokes(1) << ", expected " << want << "\n"; return 1; }
        }
        std::cout << "COLUMN CLICKS OK (" << PnordeStrum::pattern(PnordeStrum::patternOf(p.getStrumStep(1))).name << ")\n";
    }
    press("ADVANCED");
    shot("strum_advanced_guitar");
    press("SIMPLE");
    fresh(2);
    editor->showStrumEditor(PnordeStrum::findPattern("P MTUNO", PnordeStrum::piano), 0);
    shot("strum_simple_montuno");
    fresh(5);
    editor->showStrumEditor(PnordeStrum::findPattern("FWD", PnordeStrum::banjo));
    shot("strum_simple_banjo");
    // COMPOSITION
    const auto composition = [&](int theme, int genre, int player, bool advanced, const char* name)
    {
        fresh(theme);
        p.setCompositionMemory("v=1\ngenre=" + juce::String(genre + 1) + "\nperformer=" + juce::String(player + 1) + "\nbars=4\nseed=4242"
                               + (advanced ? "\nadvanced=1" : ""));
        editor->showBandPanel();
        press("2  VOICES");
        shot(name);
    };
    composition(0, PnordeBand::Ballad, PnordeBand::piano, false, "composition_ballad_piano");
    composition(3, PnordeBand::Rock, PnordeBand::guitar, false, "composition_rock_guitar");
    composition(12, PnordeBand::Jazz, PnordeBand::piano, false, "composition_jazz_piano");
    composition(1, PnordeBand::PsychRock, PnordeBand::keys, true, "composition_psych_advanced");
    // The rows of the STRUM menu.
    {
        juce::Image image(juce::Image::RGB, 460, 28 * 24, true);
        {
        juce::Graphics g(image);
        g.fillAll(editor->getLookAndFeel().findColour(juce::PopupMenu::backgroundColourId));
        int y = 0;
        for (const char* name : { "FOLK", "POP", "BOSSA", "TRAVIS", "SKANK", "RUMBA", "ISLAND", "FWD", "CHOP", "MAQSUM", "ARP UD", "CLAV16",
                                  "P BALL", "P POP", "P ROCK", "P STRID", "P COMP", "P BOSSA", "P MTUNO", "P FUNK", "P HOUSE", "P SKA", "P NEO", "P NOCT" })
        {
            PnordeDiagramView::PatternItem item(strumIndex(name), nullptr, 0, y == 0, true);
            item.setLookAndFeel(&editor->getLookAndFeel());
            item.setSize(460, 28);
            g.drawImageAt(item.createComponentSnapshot(item.getLocalBounds(), true, 1.0f), 0, y);
            item.setLookAndFeel(nullptr);
            y += 28;
        }
        }
        const auto file = folder.getChildFile("v0100_strum_menu_rows.png");
        file.deleteFile();
        juce::FileOutputStream out(file);
        juce::PNGImageFormat().writeImageToStream(image, out);
    }
    editor.reset();
    return 0;
}

int main(int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;
    // Its own settings file: never the one the installed PNORDE uses.
    const juce::TemporaryFile testSettings(".settings");
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    const juce::File folder(argc > 1 ? juce::String::fromUTF8(argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    folder.createDirectory();
    if (shootV0100(folder) != 0) return 1;
    if (argc > 2 && std::string(argv[2]) == "new") return 0;   // only the newest windows
    PolyrhythmMIDIProcessor p;
    FakePlayHead head;
    p.setPlayHead(&head);
    p.prepareToPlay(48000.0, 480);
    p.setPlayEnabled(true);
    p.setChordLaneLength(8);
    const int roots[] { 52, 57, 50, 55, 52, 57, 59, 52 };
    for (int s = 0; s < 8; ++s)
    {
        std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> chord {};
        chord.fill(-1);
        const int r = roots[s];
        chord[0] = r; chord[1] = r + 7; chord[2] = r + 12; chord[3] = r + 16; chord[4] = r + 19;
        p.setChordNotes(s, chord, s == 6 ? 3 : 5);
    }
    const char* styles[] { "DOWN", "FOLK", "BOSSA", "TRAVIS", "FWD", "ARP UD", "SKANK", "RASG" };
    for (int s = 0; s < 8; ++s)
        p.setStrumStep(s, PnordeStrum::pack(strumIndex(styles[s]), s == 5 ? PnordeStrum::g8T : -1));
    p.setStrumShown(true);
    p.setChordLaneShown(true);   // v0.10.0: hidden in new projects
    const int repeatRow = p.addOptionalLane(static_cast<int>(PnordeLane::Type::noteRepeat));
    for (int s = 0; s < 16; ++s) p.setLaneValue(repeatRow, s, s % 4 == 3 ? 3 : s % 8 == 6 ? 2 : 0);

    // Play ~2.3 beats so the playhead is mid-way through a step.
    juce::AudioBuffer<float> audio(2, 480);
    double clock = 0.0;
    for (int b = 0; b < 115; ++b)
    {
        head.info.setIsPlaying(true);
        head.info.setBpm(120.0);
        head.info.setPpqPosition(clock);
        juce::MidiBuffer midi;
        p.processBlock(audio, midi);
        clock += 480.0 / 48000.0 * 2.0;
    }

    std::unique_ptr<juce::AudioProcessorEditor> base(p.createEditor());
    auto* editor = dynamic_cast<PolyrhythmMIDIEditor*>(base.get());
    if (editor == nullptr) { std::cerr << "no editor\n"; return 1; }
    editor->setSize(1500, 900);
    scrollToBottom(*editor, true);
    save(*editor, folder.getChildFile("strum_linked.png"));

    p.setStrumLinked(false);
    p.setStrumLength(3);
    editor->resized();
    save(*editor, folder.getChildFile("strum_free.png"));

    p.setStrumShown(false);
    scrollToBottom(*editor, false);
    save(*editor, folder.getChildFile("strum_hidden.png"));

    // Every theme, with many lanes so the lane colours can be compared.
    p.setStrumShown(true);
    p.setStrumLinked(true);
    p.setKeysThru(true);
    for (int type = 0; type < 7; ++type) p.addOptionalLane(type);
    for (int i = 0; i < 6; ++i) p.addOptionalLane(0);
    // A fresh editor per theme: an off-screen editor's timer idles, so it
    // would never pick up the theme change itself.
    for (int theme = 0; theme < 16; ++theme)
    {
        p.setThemeIndex(theme);
        base.reset();
        base.reset(p.createEditor());
        editor = dynamic_cast<PolyrhythmMIDIEditor*>(base.get());
        editor->setSize(1500, 1400);
        const juce::String stem = juce::String("theme_") + (theme < 10 ? "0" : "") + juce::String(theme);
        save(*editor, folder.getChildFile(stem + ".png"));
        // ... and scrolled down to the MACRO / CC lanes.
        editor->targetScrollY = editor->scrollY = 1400.0f * 0.110f * 6.0f;
        editor->scrollContent.setTopLeftPosition(0, -juce::roundToInt(editor->scrollY));
        editor->resized();
        save(*editor, folder.getChildFile(stem + "_lanes.png"));
    }
    // ---- v0.9.2 BAND panel --------------------------------------------------
    // A fresh processor: 7 core lanes + NOTE REPEAT + PROGRAM + CHORD, so the
    // CHORD/STRUM lanes sit where scrollToBottom() expects them.
    base.reset();
    PolyrhythmMIDIProcessor bp;
    bp.setPlayHead(&head);
    bp.prepareToPlay(48000.0, 480);
    bp.setPlayEnabled(true);
    bp.setChordLaneShown(true);
    bp.addOptionalLane(static_cast<int>(PnordeLane::Type::noteRepeat));
    struct Shot { int genre, theme, mode, scale, progression, bars; const char* name; bool applyIt; };
    const std::vector<Shot> shots {
        { PnordeBand::Jazz,       0, PnordeBand::chordsOnly, -1, 1, 8, "jazz",            true  },
        { PnordeBand::Funk,       3, PnordeBand::chordsOnly, -1, 1, 4, "funk",            true  },
        { PnordeBand::Orchestral, 1, PnordeBand::chordsOnly, -1, 1, 8, "orchestral",      true  },
        { PnordeBand::Cinematic,  2, PnordeBand::chordsOnly, -1, 2, 8, "cinematic_grammar", false },
        { PnordeBand::Pop,        1, PnordeBand::chordsOnly,  3, 3, 4, "pop_in_dorian",   false },
        { PnordeBand::Blues,      3, PnordeBand::chordsOnly, -1, 2, 8, "blues_grammar",   false },
        { PnordeBand::Gospel,     0, PnordeBand::chordsOnly, -1, 1, 8, "gospel",          false },
        { PnordeBand::Jazz,       2, PnordeBand::melodyOnly, PnordeTunings::catalogueFirst + 26, 1, 4, "maqam_bayati_melody", true },
        { PnordeBand::Flamenco,   1, PnordeBand::melodyOnly, PnordeTunings::catalogueFirst + 38, 1, 4, "makam_hicaz_melody", false },
        { PnordeBand::Cinematic,  0, PnordeBand::chordsOnly, PnordeTunings::catalogueFirst + 25, 1, 4, "maqam_chords", true },
    };
    for (const auto& shot : shots)
    {
        bp.setThemeIndex(shot.theme);
        base.reset();
        base.reset(bp.createEditor());
        editor = dynamic_cast<PolyrhythmMIDIEditor*>(base.get());
        editor->setSize(1500, 960);
        // The window opens the way its memory says (see PnordeComposerPanel::restore()).
        bp.setCompositionMemory("v=1\ngenre=" + juce::String(shot.genre + 1) + "\nmode=" + juce::String(shot.mode + 1) + "\nbars=" + juce::String(shot.bars)
                                + "\nprogression=" + juce::String(shot.progression) + "\nscale=" + juce::String(shot.scale < 0 ? 1 : shot.scale + 2) + "\nseed=4242\ncomplexity=65\nhuman=70");
        editor->showBandPanel();
        juce::TextButton* apply = nullptr;
        std::function<void(juce::Component&)> collect = [&](juce::Component& c)
        {
            if (auto* b = dynamic_cast<juce::TextButton*>(&c); b != nullptr && b->getButtonText() == "APPLY") apply = b;
            for (auto* child : c.getChildren()) collect(*child);
        };
        collect(*editor);
        if (apply == nullptr) { std::cerr << "no COMPOSITION panel\n"; return 1; }
        if (shot.applyIt)
        {
            apply->onClick();
            base.reset();
            base.reset(bp.createEditor());
            editor = dynamic_cast<PolyrhythmMIDIEditor*>(base.get());
            editor->setSize(1500, 960);
            scrollToBottom(*editor, true);
            save(*editor, folder.getChildFile(juce::String("composition_applied_") + shot.name + ".png"));
            editor->targetScrollY = editor->scrollY = 0.0f;
            editor->scrollContent.setTopLeftPosition(0, 0);
            editor->resized();
            save(*editor, folder.getChildFile(juce::String("composition_applied_") + shot.name + "_top.png"));
        }
    }
    // ---- v0.9.4 footer, OUTPUT + EXPRESS panel, STRUM EDITOR --------------
    {
        bp.setThemeIndex(0);
        bp.setOutputMode(PnordeTuningOutput::mpe);
        bp.setExpressValue(PolyrhythmMIDIProcessor::exDepth, 70);
        bp.setExpressValue(PolyrhythmMIDIProcessor::exSpread, 85);
        bp.setExpressValue(PolyrhythmMIDIProcessor::exMotion, PnordeTuningOutput::breathe);
        bp.setExpressValue(PolyrhythmMIDIProcessor::exRate, 1);
        bp.setExpressValue(PolyrhythmMIDIProcessor::exDetune, 8);
        bp.setExpressValue(PolyrhythmMIDIProcessor::exTimbre, 40);
        for (int width : { 1500, 960 })
        {
            base.reset();
            base.reset(bp.createEditor());
            editor = dynamic_cast<PolyrhythmMIDIEditor*>(base.get());
            editor->setSize(width, 900);
            editor->syncOutputControls();
            save(*editor, folder.getChildFile("footer_out_express_" + juce::String(width) + ".png"));
        }
        editor->setSize(1500, 900);
        editor->showExpressPanel();
        save(*editor, folder.getChildFile("express_panel_mpe.png"));
        editor->dismissContainedPanel();
        bp.setOutputMode(PnordeTuningOutput::keymap);
        editor->showExpressPanel();
        save(*editor, folder.getChildFile("express_panel_keymap.png"));
        editor->dismissContainedPanel();
        bp.setOutputMode(PnordeTuningOutput::standard);
        const auto strumShot = [&](int pattern, const char* name, int theme)
        {
            bp.setThemeIndex(theme);
            base.reset();
            base.reset(bp.createEditor());
            editor = dynamic_cast<PolyrhythmMIDIEditor*>(base.get());
            editor->setSize(1500, 900);
            editor->showStrumEditor(pattern);
            save(*editor, folder.getChildFile(juce::String("strum_editor_") + name + ".png"));
        };
        strumShot(PnordeStrum::findPattern("FOLK", PnordeStrum::guitar), "folk", 0);
        strumShot(PnordeStrum::findPattern("FWD", PnordeStrum::banjo), "banjo_forward", 2);
        strumShot(PnordeStrum::findPattern("STRIDE", PnordeStrum::keys), "stride", 3);
        PnordeStrum::UserSlot mine;
        mine.used = true; mine.family = PnordeStrum::guitar; mine.grid = PnordeStrum::g16; mine.swing = 0.56f;
        std::snprintf(mine.name, sizeof mine.name, "GHOST FUNK");
        std::snprintf(mine.score, sizeof mine.score, "%s",
            "s+1:110:150+2:100:150+3:100:150+4:100:150 . z+3:45:25+4:45:25 . 2:70:50+3:70:50 . z+4:120:300+5:110:300+6:110:300 . . "
            "s+1:60:25+2:60:25 . O:90:200 z+5:50:25+6:50:25 - . 4:80:100");
        PnordeStrum::userBank().set(0, mine);
        strumShot(PnordeStrum::userFirst, "my_pattern", 1);
        PnordeStrum::userBank().clear(0);
    }
    // (Typing, palette, dragging and .mid drop: see tests/test_v1200_window.cpp.)
    {
        // The strum editor's velocity lollipops on a busy MY PATTERN.
        PnordeStrum::UserSlot mine;
        mine.used = true; mine.family = PnordeStrum::guitar; mine.grid = PnordeStrum::g16;
        std::snprintf(mine.name, sizeof mine.name, "LOLLIPOPS");
        std::snprintf(mine.score, sizeof mine.score, "%s",
            "s+1:120:100+2:95:100+3:80:100+4:70:100+5:60:100+6:50:100 . z+3:45:25+4:65:25 . 1:100:50+3:70:50+5:40:50 . "
            "z+4:130:300+5:110:300+6:90:300 . . s+1:60:25+2:75:25+3:90:25 . O:90:200 - . 4:80:100");
        PnordeStrum::userBank().set(1, mine);
        bp.setThemeIndex(0);
        base.reset();
        base.reset(bp.createEditor());
        editor = dynamic_cast<PolyrhythmMIDIEditor*>(base.get());
        editor->setSize(1500, 900);
        editor->showStrumEditor(PnordeStrum::userFirst + 1);
        save(*editor, folder.getChildFile("strum_editor_lollipops.png"));
        PnordeStrum::userBank().clear(1);
    }
    // ---- v0.9.7 FEEL: rolls drawn where they sound, a preset edited from a cell
    // (THIS SONG copy), the HUMAN FEEL panel and COMPOSITION remembering ------------
    {
        const auto fresh = [&](int theme)
        {
            bp.setThemeIndex(theme);
            base.reset();
            base.reset(bp.createEditor());
            editor = dynamic_cast<PolyrhythmMIDIEditor*>(base.get());
            editor->setSize(1500, 900);
        };
        bp.setStrumHumanise(40);
        fresh(0);
        editor->showStrumEditor(PnordeStrum::findPattern("RASG", PnordeStrum::guitar), 0);
        save(*editor, folder.getChildFile("strum_editor_v097_rolled.png"));
        // Edit the preset from STEP 1: the first change makes a THIS SONG copy and puts it in the cell.
        fresh(0);
        bp.setStrumStep(0, PnordeStrum::pack(PnordeStrum::findPattern("FOLK", PnordeStrum::guitar), -1));
        editor->showStrumEditor(PnordeStrum::findPattern("FOLK", PnordeStrum::guitar), 0);
        std::vector<juce::Slider*> sliders;
        std::function<void(juce::Component&)> collect = [&](juce::Component& c)
        {
            if (auto* s = dynamic_cast<juce::Slider*>(&c)) sliders.push_back(s);
            for (auto* child : c.getChildren()) collect(*child);
        };
        collect(*editor);
        juce::Slider* speed = nullptr;
        for (auto* s : sliders) if (s->getTooltip().startsWith("STRUM ms")) speed = s;
        if (speed == nullptr) { std::cerr << "no strum speed slider\n"; return 1; }
        speed->setValue(32.0, juce::sendNotificationSync);
        const int cell = bp.getStrumStep(0) & 255;
        std::cout << "STEP 1 now plays " << PnordeStrum::pattern(cell).name << " (song " << (PnordeStrum::isSong(cell) ? "yes" : "no") << ")\n";
        if (!PnordeStrum::isSong(cell)) { std::cerr << "editing a preset made no THIS SONG copy\n"; return 1; }
        save(*editor, folder.getChildFile("strum_editor_v097_song_copy.png"));
        fresh(2);
        bp.setHumanFeel(PnordeFeel::preset(3).values);
        editor->showFeelPanel();
        save(*editor, folder.getChildFile("human_feel_panel.png"));
        // COMPOSITION reopens as it was left.
        fresh(1);
        bp.setCompositionMemory("v=1\ngenre=" + juce::String(PnordeBand::Flamenco + 1) + "\nfeel=13\nhuman=55\nhumanTouched=1\nchords=Am G F E\nseed=77");
        editor->showBandPanel();
        save(*editor, folder.getChildFile("composition_remembered.png"));
        bp.setStrumHumanise(0);
    }
    // ---- v0.9.8 FLOW: odd meters, new players, hand offsets, the oud ------------------
    {
        const auto fresh = [&](int theme)
        {
            bp.setThemeIndex(theme);
            base.reset();
            base.reset(bp.createEditor());
            editor = dynamic_cast<PolyrhythmMIDIEditor*>(base.get());
            editor->setSize(1500, 900);
        };
        const auto composition = [&](int theme, int genre, int player, int meter, const char* file)
        {
            fresh(theme);
            bp.setCompositionMemory("v=1\ngenre=" + juce::String(genre + 1) + "\nperformer=" + juce::String(player + 1)
                                    + "\nmeter=" + juce::String(meter + 1) + "\nbars=4\nseed=1234");
            editor->showBandPanel();
            save(*editor, folder.getChildFile(file));
        };
        composition(0, PnordeBand::Flamenco, PnordeBand::oud, PnordeMeter::m78, "composition_v098_oud_7_8.png");
        composition(1, PnordeBand::Pop, PnordeBand::ukulele, PnordeMeter::m68, "composition_v098_ukulele_6_8.png");
        composition(2, PnordeBand::Orchestral, PnordeBand::strings, PnordeMeter::m54, "composition_v098_strings_5_4.png");
        // Hand offsets: notes drawn late, where they sound.
        PnordeStrum::UserSlot late;
        late.used = true; late.family = PnordeStrum::guitar; late.grid = PnordeStrum::g8; late.strumMs = 0.0f;
        std::snprintf(late.name, sizeof late.name, "LATE HANDS");
        std::snprintf(late.score, sizeof late.score, "1:100:100 3+4:80:50:25 2:100:100:10 . 1:100:40 3+4:80:50:50 2:90:100 4:70:25:75");
        PnordeStrum::userBank().set(1, late);
        fresh(0);
        editor->showStrumEditor(PnordeStrum::userFirst + 1);
        save(*editor, folder.getChildFile("strum_editor_v098_offsets.png"));
        PnordeStrum::userBank().clear(1);
        fresh(1);
        editor->showStrumEditor(PnordeStrum::findPattern("MAQSUM", PnordeStrum::oud));
        save(*editor, folder.getChildFile("strum_editor_v098_oud_maqsum.png"));
    }
    // ---- v0.9.9 RENDER: DRAG SEQUENCE in the header, J-Rock / Disco / Prog --------
    {
        const auto fresh = [&](int theme)
        {
            bp.setThemeIndex(theme);
            base.reset();
            base.reset(bp.createEditor());
            editor = dynamic_cast<PolyrhythmMIDIEditor*>(base.get());
            editor->setSize(1500, 900);
        };
        bp.setRenderLength(8, 0);
        fresh(0);
        save(*editor, folder.getChildFile("header_v099_drag_8_bars.png"));
        bp.setRenderLength(2, 3);
        fresh(2);
        save(*editor, folder.getChildFile("header_v099_drag_2_plus_3.png"));
        bp.setRenderLength(4, 0);
        const auto composition = [&](int theme, int genre, int player, int meter, int progressionId, int scaleId, const char* file)
        {
            fresh(theme);
            bp.setCompositionMemory("v=1\ngenre=" + juce::String(genre + 1) + "\nperformer=" + juce::String(player + 1)
                                    + "\nmeter=" + juce::String(meter + 1) + "\nbars=4\nseed=909"
                                    + (progressionId > 0 ? "\nprogression=" + juce::String(progressionId) : juce::String())
                                    + (scaleId > 0 ? "\nscale=" + juce::String(scaleId) : juce::String()));
            editor->showBandPanel();
            save(*editor, folder.getChildFile(file));
        };
        composition(0, PnordeBand::JRock, PnordeBand::guitar, 0, 0, 0, "composition_v099_jrock.png");
        composition(1, PnordeBand::Disco, PnordeBand::guitar, 0, 0, 0, "composition_v099_disco.png");
        composition(2, PnordeBand::ProgRock, PnordeBand::keys, PnordeMeter::m78, 0, 0, "composition_v099_prog_7_8.png");
    }
    base.reset();
    return 0;
}
