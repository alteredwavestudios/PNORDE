// ============================================================================
// PluginEditor.h - the parts of the main window
// ============================================================================
// WHAT IT DOES
//   The list of controls, small states (which cell is being dragged, which page is shown) and
//   helper functions of the main window, without their contents.
// WHO USES IT
//   PluginEditor.cpp contains the matching code.
// HOW TO CHANGE IT
//   declare a new control here, create it in the constructor and place it in resized().
// BE CAREFUL
//   nothing musical is stored here. When the window closes, all of this is thrown away.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once
#include "PnordeFonts.h"
#include "PnordeUiCost.h"
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PnordeDials.h"
#include "PnordeChordFader.h"
#include "PnordeDarknessMeter.h"
#include "PnordeChordNaming.h"
#include "PnordeMidiExport.h"
#include "PnordeSpelling.h"
#include "PnordeNumerals.h"
#include "PnordeChordColour.h"      // v0.23.0: a colour for every chord
#include "PnordeAskBox.h"           // v0.21.0: "keep my melody?"
#include "PnordeStandalone.h"       // v1.0.0: PNORDE without a DAW
#include "PnordeUserPreferences.h"
#include "PnordeShortcutScopes.h"
#include "PnordeCompositionEngine.h"
#include "PnordeRhythm.h"
#include "PnordeBassLines.h"
#include "PnordeLaneLine.h"         // v0.21.0: what SEQ + PITCH play, as a list of notes
#include "PnordeHearLoop.h"
#include "PnordeVibes.h"
#include "PnordeHppdPanel.h"
#include "PnordeSecrets.h"
#include "PnordeMotion.h"
#include "PnordeLayers.h"
#include "PnordePictures.h"
#include <optional>
#include "PnordeScaleDegreeEdit.h"
#include "PnordeChordArrows.h"
#include "PnordeUnsaved.h"
#include "PnordeAccess.h"
#include "PnordeGraphics.h"
#include "PnordeHandedness.h"
#include "PnordeFooterGeometry.h"
#include "PnordeSheetMusic.h"
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

// v0.7.7: one editor-wide "cybernetic HUD" LookAndFeel. Every child control
// inherits it, so buttons, combo boxes, popups, toggles, sliders, scrollbars
// and tooltips share chamfered geometry and hairline edges. Per-control
// colours set in applyTheme() are still respected; this class only decides
// shape, light and type. The colour-theme picker keeps its swatch rendering
// (identified by the "pnordeThemePicker" component property).
class PnordeThemeLookAndFeel : public juce::LookAndFeel_V4
{
public:
    // Called from applyTheme(): the palette used where JUCE gives no component.
    void setHudPalette(juce::Colour paper, juce::Colour ink, juce::Colour accent) noexcept
    { hudPaper = paper; hudInk = ink; hudAccent = accent; }
    PnordeMotion* motion = nullptr;                      // v0.24.0: buttons light up and fade. nullptr: at once
    float lit(juce::Component& c, bool over) const { return motion != nullptr ? motion->ease(c, PnordeMotion::mouseOver, over ? 1.0f : 0.0f) : over ? 1.0f : 0.0f; }
    static juce::Colour between(juce::Colour a, juce::Colour b, float t) { return t <= 0.0f ? a : t >= 1.0f ? b : a.interpolatedWith(b, t); }

    void drawComboBox(juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    void drawPopupMenuItem(juce::Graphics&, const juce::Rectangle<int>&, bool, bool, bool, bool,
                           bool, const juce::String&, const juce::String&, const juce::Drawable*,
                           const juce::Colour*) override;
    void drawPopupMenuBackground(juce::Graphics&, int width, int height) override;
    juce::Font getPopupMenuFont() override;
    // v0.7.7: JUCE's default sans (Labels, toggles, text boxes) -> Chakra Petch.
    juce::Typeface::Ptr getTypefaceForFont(const juce::Font&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour& background,
                              bool highlighted, bool down) override;
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
    // v0.7.8: button labels always meet 4.5:1 contrast against the button.
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawTickBox(juce::Graphics&, juce::Component&, float x, float y, float w, float h,
                     bool ticked, bool enabled, bool highlighted, bool down) override;
    void drawLinearSlider(juce::Graphics&, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle, juce::Slider&) override;
    // v0.25.0: the number beside a slider always has PNORDE's letters, whatever font JUCE has remembered.
    juce::Label* createSliderTextBox(juce::Slider&) override;
    void drawScrollbar(juce::Graphics&, juce::ScrollBar&, int x, int y, int width, int height,
                       bool vertical, int thumbStart, int thumbSize, bool over, bool down) override;
    juce::Rectangle<int> getTooltipBounds(const juce::String&, juce::Point<int>,
                                          juce::Rectangle<int> parentArea) override;
    void drawTooltip(juce::Graphics&, const juce::String& text, int width, int height) override;

private:
    juce::Colour hudPaper { 0xff10141c }, hudInk { 0xffe8eef6 }, hudAccent { 0xff00e5ff };
};

// JUCE ComboBox normally opens its menu on click; a second click resets
// the clock division without opening the menu again.
class PnordeResetComboBox : public juce::ComboBox
{
public:
    std::function<void()> onReset;
    void mouseDoubleClick(const juce::MouseEvent& event) override
    {
        if (onReset) onReset();
        else juce::ComboBox::mouseDoubleClick(event);
    }
};

// v0.25.0: looks like every other list, but its owner opens the menu (a list with ticks, for example).
class PnordeMenuBox final : public juce::ComboBox
{
public:
    std::function<void()> onOpen;
    void showPopup() override { hidePopup(); if (onOpen) onOpen(); }
};

// Dedicated shortcut buttons also forward key presses to the EDITOR-wide
// dispatcher before the ordinary JUCE button handler can consume arrow keys.
// This is only an early-delivery path, NOT a requirement to focus this button.
// The editor also receives keys bubbled up from ordinary child components.
// Both paths use the same shortcut mappings and text-entry protections.
class PnordeShortcutButton : public juce::TextButton
{
public:
    explicit PnordeShortcutButton(const juce::String& text = {})
        : juce::TextButton(text)
    {
        setWantsKeyboardFocus(true);
        setMouseClickGrabsKeyboardFocus(true);
    }

    std::function<bool(const juce::KeyPress&)> onFocusedShortcut;

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (onFocusedShortcut && onFocusedShortcut(key)) return true;
        return juce::TextButton::keyPressed(key);
    }
};

// Quick-program buttons keep their ordinary left-click behaviour; right-click
// owns a bank management menu without changing the selected program.
class PnordeQuickProgramButton : public PnordeShortcutButton
{
public:
    std::function<void()> onContext;
    void mouseDown(const juce::MouseEvent& event) override
    {
        if (event.mods.isPopupMenu()) { if (onContext) onContext(); return; }
        PnordeShortcutButton::mouseDown(event);
    }
};

// v0.9.9 DRAG SEQUENCE handle (header, under UNDO / REDO).
// Drag it out = PNORDE plays every lane ahead into a .mid and hands the file to
// the DAW. Click (or right-click) = the length / save menu.
class PnordeSequenceDragHandle final : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<juce::File()> render;       // writes the clip, returns the file (or none)
    std::function<void()> onMenu;             // length / save menu
    juce::String text { "DRAG 4 BARS" };
    juce::Colour fill { juce::Colours::orange }, ink { juce::Colours::black };
    bool busy = false;
    void paint(juce::Graphics& g) override;
    void mouseEnter(const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseDown(const juce::MouseEvent& e) override
    {
        moved = false;
        menuPress = e.mods.isPopupMenu();
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (moved || menuPress || e.getDistanceFromDragStart() < 5 || !render) return;
        moved = true;
        busy = true; repaint();
        const auto file = render();
        busy = false; repaint();
        if (file.existsAsFile())
            juce::DragAndDropContainer::performExternalDragDropOfFiles({ file.getFullPathName() }, false, this);
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (!moved && onMenu) onMenu();
        moved = false;
        repaint();
    }
private:
    bool hover = false, moved = false, menuPress = false;
};

// Vector-drawn gear: never relies on missing platform glyphs or emoji fonts.
class PnordeCogButton final : public juce::TextButton
{
public:
    PnordeCogButton() : juce::TextButton("Settings") {}
    void paintButton(juce::Graphics& g, bool hovered, bool pressed) override
    {
        const auto bg = findColour(juce::TextButton::buttonColourId);
        const auto fg = findColour(juce::TextButton::textColourOffId);
        auto r = getLocalBounds().toFloat().reduced(0.7f);
        g.setColour(bg.brighter(pressed ? 0.0f : hovered ? 0.08f : 0.0f));
        g.fillRoundedRectangle(r, 5.0f);
        g.setColour(fg.withAlpha(0.60f));
        g.drawRoundedRectangle(r, 5.0f, 1.0f);
        juce::Path wheel;
        const float cx = r.getCentreX(), cy = r.getCentreY();
        const float outer = juce::jmin(r.getWidth(), r.getHeight()) * 0.36f;
        for (int i = 0; i < 32; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * i / 32.0f;
            const float rad = i % 4 == 1 || i % 4 == 2 ? outer : outer * 0.78f;
            const float x = cx + rad * std::cos(a), y = cy + rad * std::sin(a);
            if (i == 0) wheel.startNewSubPath(x, y); else wheel.lineTo(x, y);
        }
        wheel.closeSubPath();
        g.setColour(fg);
        g.fillPath(wheel);
        g.setColour(bg);
        g.fillEllipse(cx - outer * 0.31f, cy - outer * 0.31f,
                      outer * 0.62f, outer * 0.62f);
    }
};

// Keeps editable Macro names and playback-direction menus independent.
class PnordeMacroNameEditor final : public juce::TextEditor
{
public:
    PnordeMacroNameEditor()
    {
        setOpaque(false);
        setBorder(juce::BorderSize<int>(0));
        setIndents(0, 0);
    }
    std::function<void()> onDirectionMenu;
    std::function<void()> onDirectionDial;
    void setEditingTextColour(juce::Colour colour)
    {
        editingTextColour = colour;
        updateTextVisibility();
    }
    void focusGained(FocusChangeType cause) override
    {
        juce::TextEditor::focusGained(cause);
        updateTextVisibility();
    }
    void focusLost(FocusChangeType cause) override
    {
        juce::TextEditor::focusLost(cause);
        updateTextVisibility();
    }
    void mouseDown(const juce::MouseEvent& event) override
    {
        if (event.mods.isCommandDown() && event.mods.isLeftButtonDown())
        { if (onDirectionDial) onDirectionDial(); return; }
        if (event.mods.isPopupMenu())
        { if (onDirectionMenu) onDirectionMenu(); return; }
        juce::TextEditor::mouseDown(event);
    }
    void paint(juce::Graphics& g) override
    {
        // The editor's final luminous pass owns the ordinary label pixels.
        // Showing this TextEditor at the same time caused doubled names in
        // v0.6.12/13. Display the native editor ONLY while actually editing.
        // v0.23.0: it is only visible while you type.
        const auto bg = findColour(juce::TextEditor::backgroundColourId);
        if (!bg.isTransparent())
        {
            g.setColour(bg);
            g.fillRoundedRectangle(getLocalBounds().toFloat(), 4.0f);
        }
        juce::TextEditor::paint(g);
    }
private:
    void updateTextVisibility()
    {
        // A native TextEditor may paint its glyphs using internal child
        // components, so skipping paint() alone is insufficient.
        // v0.23.0: setColour() alone leaves letters that are there already as they were. That was the doubled text.
        applyColourToAllText(editingTextColour);
    }
    juce::Colour editingTextColour { juce::Colours::white };
};

namespace PnordeBand { struct Result; }
class PnordeOverlayHost;
class PnordeChordStrip;                  // v0.14.0: the arrows on a chord (PnordeChordStrip.inl)

// Header readout: its tiny SECOND LINE is intentionally inside the button,
// so beginners can see the keyboard shortcut without hovering a tooltip.
// This is a view setting, not a JUCE host automation parameter.
class PnordeColumnsReadout final : public PnordeShortcutButton
{
public:
    PnordeColumnsReadout() : PnordeShortcutButton("16") {}
    std::function<void()> onRightClick;
    void mouseUp(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); }
        else PnordeShortcutButton::mouseUp(e);
    }
    juce::String shortcutHint { "LEFT / RIGHT" };
    void paintButton(juce::Graphics& g, bool hovered, bool pressed) override
    {
        auto background = findColour(juce::TextButton::buttonColourId);
        const auto foreground = findColour(juce::TextButton::textColourOffId);
        if (pressed) background = background.darker(0.12f);
        else if (hovered) background = background.brighter(0.09f);
        const auto rect = getLocalBounds().toFloat().reduced(0.5f);
        const auto face = PnordeStyle::chamfer(rect, juce::jmin(PnordeStyle::controlCut, rect.getHeight() * 0.3f));
        g.setColour(background);
        g.fillPath(face);
        g.setColour(foreground.withAlpha(0.45f));
        g.strokePath(face, juce::PathStrokeType(0.8f));
        g.setColour(foreground);
        // Vector magnifier: no special Unicode font required on Windows.
        const float x = juce::jmin(12.0f, getWidth() * 0.22f), y = getHeight()*0.48f;
        g.drawEllipse(x-4.5f,y-4.5f,9.0f,9.0f,1.5f);
        g.drawLine(x+3.5f,y+3.5f,x+7.5f,y+7.5f,1.6f);
        g.setFont(PnordeFonts::ui(10.0f, false));
        PnordeText::fitted(g, getButtonText(), {juce::roundToInt(x + 9.0f), 2,
                         juce::jmax(8, getWidth() - juce::roundToInt(x + 11.0f)), getHeight()-4},
                         juce::Justification::centred, 1);
    }
};

// Fixed toolbar at the bottom of PNORDE. This is intentionally NOT a floating
// overlay: it cannot obscure steps, cannot be dragged off-screen and does not
// read the retired showStepsOverlay preference. The buttons remain accessible
// but are NOT the only components allowed to trigger keyboard shortcuts.
class PnordeStepsToolbar final : public juce::Component
{
public:
    PnordeShortcutButton previous { "<" }, next { ">" };
    PnordeColumnsReadout display;

    PnordeStepsToolbar()
    {
        setWantsKeyboardFocus(false);
        addAndMakeVisible(previous);
        addAndMakeVisible(display);
        addAndMakeVisible(next);
        setInterceptsMouseClicks(false, true);
    }
    void setPalette(juce::Colour bg, juce::Colour fg)
    { background = bg; foreground = fg; repaint(); }
    void resized() override
    {
        // Parent footer height changes with window scaling. Keep all three
        // children vertically centred instead of letting them clip below it.
        // v0.7.9: sized from the actual width; equal 3 px inset and gaps.
        constexpr int pad = 3, gap = 3;
        const int childH = juce::jmax(16, getHeight() - 2 * pad);
        const int y = (getHeight() - childH) / 2;
        const int arrowW = juce::jmax(20, juce::roundToInt(getWidth() * 0.22f));
        previous.setBounds(pad, y, arrowW, childH);
        next.setBounds(getWidth() - pad - arrowW, y, arrowW, childH);
        display.setBounds(previous.getRight() + gap, y,
                          juce::jmax(10, next.getX() - gap - previous.getRight() - gap), childH);
    }
    void paint(juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        const auto shape = PnordeStyle::chamfer(r, PnordeStyle::controlCut);
        g.setColour(background.withAlpha(0.66f));
        g.fillPath(shape);
        g.setColour(foreground.withAlpha(0.45f));
        g.strokePath(shape, juce::PathStrokeType(0.9f));
    }
private:
    juce::Colour background { 0xff171026 }, foreground { 0xffeec2ea };
};

// The editor is PNORDE's window. It inherits PnordeFonts::Lifetime FIRST, so
// the fonts are loaded before anything is drawn and released only after every
// part of the window has been taken down (see PnordeFonts.h for why).
class PolyrhythmMIDIEditor : private PnordeFonts::Lifetime,
                             public juce::AudioProcessorEditor, public juce::TooltipClient, public PnordeHandedness, public PnordeSheetMusic::Switch, public PnordeNumerals::Switch, public PnordeMoves, private juce::Timer
{
public:
    explicit PolyrhythmMIDIEditor(PolyrhythmMIDIProcessor&);
    ~PolyrhythmMIDIEditor() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void paintOverLanes(juce::Graphics&);
    // v0.24.0: paint() and paintOverChildren() in parts, so that they can be kept in layers (PnordeLayers.h).
    void paintGround(juce::Graphics&);                  // background and header
    void paintHppdBehind(juce::Graphics&);
    void paintDimmer(juce::Graphics&);                  // DARKNESS over the lanes, and what shines through it all the time
    std::vector<PnordePictures::Glow> glows() const;    // v1.0.0: the glow of every lit cell, as it is now
    void paintGlows(juce::Graphics&);
    void paintLights(juce::Graphics&);                  // the dimmer and what shines above it
    void paintHppdOver(juce::Graphics&);
    void paintNames(juce::Graphics&);                   // names, markers, handles
    void keepWindowsClear(juce::Graphics&) const;       // nothing of these may be drawn over an open window
    juce::RectangleList<int> windowsInFront() const;    // ... and these are the open windows
    PnordeOnePass::Sheet sheetBetween() const;          // v1.0.0: HPPD and the glows, for the page that is put together in one go
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    bool routeEditorShortcut(const juce::KeyPress&);
    void openPreferencesPanel();
    void refreshShortcutHints();
    void applyUserPreferencesToNewInstance();
    void saveUserPreference(const juce::String&, const juce::var&);
    // v0.19.0 INTERFACE SIZE (PnordeInterfaceSize.h): everything bigger or smaller, 75 % to 150 %.
    void setScaleFactor(float hostsOwn) override;
    void applyInterfaceSize();                          // reads the preference and changes the window
    int interfacePercent() const noexcept { return percentNow; }
    juce::Rectangle<int> screenForWindow() const;
    inline static juce::Rectangle<int> screenForTests;  // a test names its own screen; empty = the real one, or none in a test
    // v0.19.0 LEFT-HANDED PICTURES (PnordeHandedness in PnordeDiagramView.h)
    void setLeftHanded(bool on) override;
    // v0.20.0 SHEET MUSIC instead of diagrams (PnordeSheetMusic.h)
    void setSheetMusic(bool shown) override;
    // v0.25.0 chords as Roman numerals (PnordeNumerals.h)
    void setNumerals(bool shown) override;
    // v0.19.0 STARTER SONGS (PnordeStarterSongs.h): writes one of them into the lanes, one Undo step.
    bool openStarterSong(int index);
    bool altPaintingEnabled() const;
    // v0.9.2 BAND: genre composer for CHORDS + STRUM + MELODY.
    void showBandPanel();
    std::unique_ptr<class PnordeComposerPanel> makeBandPanel();      // v0.19.0: also for the starter songs
    // v0.11.0: the RHYTHM window, the GENERATE menu and its one-click ideas.
    void showRhythmPanel(int tab = -1);                     // -1 = where you left it, 2 = BASS
    void showGenerateMenu();
    enum class QuickRhythm { surprise, varyAll, varyLane, newLane, clocks };
    void quickRhythm(QuickRhythm what, int option);
    // v0.9.4 (public: the snapshot tool opens them)
    void syncOutputControls();
    bool expressWanted() const;                         // v0.13.0: are there chords EXPRESS could move?
    void showExpressPanel();
    void showOutputPanel(bool fromExpress);
    static std::unique_ptr<juce::PropertiesFile> openSettings();      // PNORDE.settings of this computer
    static void readCableSwitch();                                  // is PNORDE MIDI CABLE on here? Reads the file only the first time
    inline static juce::File settingsFileForTests;   // v0.11.0: empty in the plug-in
    // Where every clip you drag out is written: Documents\PNORDE\MIDI. v0.18.0: a test writes beside its own
    // settings instead, so it can never replace or delete one of your clips.
    static juce::File midiClipFolder()
    {
        if (settingsFileForTests != juce::File()) return settingsFileForTests.getSiblingFile(settingsFileForTests.getFileNameWithoutExtension() + " clips");
        return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("PNORDE").getChildFile("MIDI");
    }
    void showChordRecorder(int step);
    void showHelpPanel();
    void showAbout();                                        // v1.0.0: who made it, the licence, where the source is
    void showGuide();                                   // v0.13.0: SHOW ME AROUND
    bool bringIntoSight(int row);                       // v0.25.0: scrolls until this lane can be seen (SHOW ME AROUND)
    void tintHelpButton();
    std::unique_ptr<juce::Component> guide;             // the guide while it is (or was) open: PnordeGuide.inl
    // v0.13.1: messages you must not miss (PnordeNotice.inl)
    void tellNews();                                    // asked by the timer: is there anything to say?
    void showSongWarning(bool fileFailed = false);      // a song PNORDE could not read
    void say(const juce::String& title, const juce::String& text, const juce::File& file = {}, bool good = false);
    bool noticeOpen() const { return notice != nullptr && notice->isVisible(); }
    // v1.0.0: Ableton Live takes no MIDI from an AU. Only the VST3, or a virtual MIDI cable, reaches a synth on another track there.
    bool dawTakesNoMidi() const;
    void tellAboutBridge();                             // says so, once on this computer
    inline static bool liveForTests = false;            // a test pretends to be in Ableton Live
    inline static bool rawForTests = false;             // a test pretends to be in REAPER on Linux
    std::unique_ptr<juce::Component> notice;            // the message while it is (or was) open
    // v0.11.0: one lane, copied. Shared by every PNORDE in this program (message thread).
    inline static PolyrhythmMIDIProcessor::LaneClip copiedLane;
    void laneClipAction(int row, int action);      // row = lanes+1 for CHORD; 40 copy, 41 paste, 42 clear
    void showStrumEditor(int patternIndex, int step = -1);   // v0.9.7: step = the STRUM cell it edits
    void showFeelPanel();                                    // v0.9.7 HUMAN FEEL
    void dismissContainedPanel();
    void applyBand(const PnordeBand::Result& result);
    // v0.18.0 COMPOSITION, WHOLE SONG: the lanes go along when they still hold `before` (one Undo step).
    bool shiftBand(const PnordeBand::Result& before, const PnordeBand::Result& after);


    juce::String getTooltip() override;
private:
    static constexpr int lanes = 21;
    int visibleSteps = 16; // UI only; adjustable 4..32 in increments of four.
    void setVisibleSteps(int count); // Keep the first step visible when switching views.
    PnordeStepsToolbar stepsToolbar;
    PnordeShortcutButton& columnsPrevious = stepsToolbar.previous;
    PnordeShortcutButton& columnsNext = stepsToolbar.next;
    PnordeColumnsReadout& columnsDisplay = stepsToolbar.display;
    std::array<juce::KeyPress, PnordeUserPreferences::shortcutCount> shortcuts;
    void loadShortcutPreferences();
    float stepStride() const noexcept;
    float workWidth() const noexcept;
public:
    float workLeft() const noexcept;
private:
    float gridStartX() const noexcept;
    float clockStartX() const noexcept;
    float timingStartX() const noexcept;
    float pageStartX() const noexcept;
    juce::Rectangle<int> headerBounds(int control) const noexcept;
    static constexpr int channelRow = PolyrhythmMIDIProcessor::channelLane;
    static constexpr int modRow = PolyrhythmMIDIProcessor::modRow;
    static constexpr int expressionRow = PolyrhythmMIDIProcessor::expressionRow;
    static constexpr int vibratoRow = PolyrhythmMIDIProcessor::vibratoRow;
    static constexpr int panRow = PolyrhythmMIDIProcessor::panRow;
    static constexpr int sustainRow = PolyrhythmMIDIProcessor::sustainRow;
    struct Lane
    {
        int length = 16, division = 2, page = 0, hovered = -1;
        bool markerDrag = false, lengthDrag = false, numberDrag = false;
        float rangeOpacity[128] {};
        float cellLight[128] {};   // v0.24.0: the part of rangeOpacity the cell itself is drawn with (its lights use rangeOpacity)
        float interactionFlash[128] {};
        float stepLed = 0.0f;
        float stepPhase = 0.0f;
        double stepDurationMs = 500.0;
        int lastLedStep = -1;
        int startLength = 16, activeStep = -1, dragStartValue = 0, draggedStep = -1;
        int dragStartTransitionMs = 0, dragStartDepth = 0;
        bool valueDrag = false;
        float visualFill[128] {};
        // 0..1 UI-only row-hover animation; never saved to the host state.
        float hoverFade = 0.0f;
        float hoverOpacity = 0.0f;
        int hoverStep = -1;
        juce::Point<int> dragOrigin;
        float drawnPhase = 0.0f;   // stepPhase of the last redraw (v0.11.0)
        float displayX = -1.0f, markerVelocity = 0.0f, rippleX = 0.0f, rippleProgress = 1.0f;
        std::array<int, 128> values {};
    };
    std::array<Lane, lanes> lane;

    // ROTATION HELPERS: The user's on-screen position and the original
    // stored cell are NOT always the same. A rotated lane shows its cells
    // in a different order without physically modifying the saved array.
    // Used equally by painting, mouse editing, probability and MIDI playback.
    int storedStepAt(int row, int visibleStep) const noexcept;
    int visibleStepOf(int row, int storedStep) const noexcept;
    int storedProgramStepAt(int visibleStep) const noexcept;
    void changeLaneRotation(int row, int delta, bool reset);
    void changeProgramRotation(int delta, bool reset);

    // ALT+PAINT (only ONE lane at a time): drag across adjacent cells and
    // optionally move vertically to draw a contour. The first click holds
    // an unmodified reference value. One release = ONE Undo history entry.
    int paintRow = -1; // -1 means no painting; lanes means PROGRAM row.
    int paintLastVisibleStep = -1;
    int paintStartY = 0;
    int paintBaseValue = 0;
    int paintBaseDegree = 0;
    int paintGateOrProgram = 0;
    PnordeScaleDegreeEdit::AllowedPitches paintAllowedPitches {};
    void updateAltPainting(const juce::MouseEvent& e);

    // CTRL+drag works on a frozen copy of the VISIBLE page, not on values
    // modified by the previous mouse movement. This prevents accumulating
    // rounding errors when the user drags up, down and back to the start.
    // Only one lane can be edited by a mouse gesture at a time.
    int groupDragRow = -1;
    int groupDragFirstStep = 0;
    int groupDragCellCount = 0;
    int groupDragScale = 0;
    std::array<int, PolyrhythmMIDIProcessor::maxSteps> groupOriginal {};
    std::array<int, PolyrhythmMIDIProcessor::maxSteps> groupDegreeIndex {};
    PnordeScaleDegreeEdit::AllowedPitches groupAllowedPitches;
    // Ordinary PITCH dragging also walks through the same allowed-note list.
    // Remember which note was closest when the mouse was first pressed.
    // This prevents skipped degrees (e.g. C major's sixth, A / +9).
    int singleDragDegreeIndex = 0;
    PnordeVibesRenderer vibes;
    PnordeUiCost uiCost;   // how much of the host's UI thread we use (v0.8.2)
    // True when a lane's strip lies outside the area being repainted, so the
    // paint code can skip it (most repaints only cover one or two lanes).
    bool rowOutsideClip(const juce::Graphics& g, int row, float reach = 0.0f) const;
    // v0.11.0 partial redraws (see glowReach in the .cpp).
    float glowReach(float cellWidth, bool auxiliary) const;
    juce::Rectangle<int> workArea() const;
    struct CellFlash { float beat, edit, hover; float all() const noexcept { return juce::jlimit(0.0f, 1.0f, juce::jmax(beat, edit) + hover); } };
    CellFlash flashOf(int row, int display, int index) const;
    juce::Rectangle<float> columnArea(juce::Rectangle<float> box, float laneTop) const;
    void repaintColumn(juce::Rectangle<float> box, float laneTop, float reach, int which = PnordeLayers::all);      // which: the layers (v0.24.0)
    juce::Rectangle<int> hoverArea(juce::Point<float> point, int& zone) const;
public:
    void trackMouse(juce::Point<float> point);
    // Lane header: the drop-down button, and CHORDS | MELODY | BOTH.
    juce::Rectangle<float> laneMenuButton(int row) const noexcept;
    juce::Rectangle<float> chordModeBox(int mode) const noexcept;
    int chordMode() const noexcept;
    void setChordMode(int mode);
    void openLaneMenu(int row);
    bool laneMenuShown(int row) const;
    int laneMenuAt(juce::Point<float> point) const;
    // v0.25.0 MUTE (PnordeMuteButtons.inl): the box with the M. Rows 0..20, PROGRAM, CHORD.
    juce::Rectangle<float> muteButton(int row) const noexcept;
    int muteAt(juce::Point<float> point) const;
    void switchMute(int row);
    void unmuteAll();
    juce::String muteHint(int row) const;
private:
    void addMuteItems(juce::PopupMenu& menu, int row) const;
    bool muteItemChosen(int id, int row);
    void paintMuteVeils(juce::Graphics& g);
    void paintMuteButtons(juce::Graphics& g);
    void watchMutes();
    std::uint32_t mutesSeen = 0;
    void paintLaneMenuButtons(juce::Graphics& g);
    void paintLaneCaptions(juce::Graphics& g, float top, int page, int length, int timing) const;
    void repaintEditedLane(int row);
    juce::Point<float> mousePoint { -1000.0f, -1000.0f };      // last seen here; painting never asks the system
    juce::Rectangle<int> hoverBounds;
    int hoverZone = 0;
    void repaintRail(float laneTop, int which = PnordeLayers::all);
    void repaintLayers(juce::Rectangle<int> area, int which);
    // v0.24.0: how bright a cell is drawn, in 40 steps. A step is too small to see, and saves drawing the cell every time.
    static float shownActivity(float light) noexcept { return PnordeGraphics::retro() ? PnordeGraphics::oldLight(light) : std::round(juce::jlimit(0.0f, 1.0f, light) * 40.0f) / 40.0f; }
    // v0.7.9 HPPD v2: footer control, patch/effect config and the open panel.
    PnordeHppdButton hppdButton;
    // v0.24.0: HPPD is a hidden extra (PnordeSecrets.h). It has a button when HPPD MODE is on, or when this song uses it.
    bool hppdShown() const { return PnordeSecrets::hppd() || hppdSeen; }
    void switchHppdMode(bool on);                       // the switch in SETTINGS; asks first, because the pictures move
    void placeHppdButton();                             // the footer gets a place for it, or takes it away
    bool hppdSeen = false, hppdPlaced = false;          // seen: this song had it on while the window was open
    PnordeHppd::Config hppdConfig;
    juce::String lastHppdConfigText { "<unset>" };
    juce::Component::SafePointer<juce::Component> hppdPanel;
    int lastCycleIndex = -2;          // v0.8.0: CYCLE variation last applied
    int lastCycleBars = 0;
    void showHppdPanel();
    void advanceHppdCycle(bool playing);
    void syncHppdConfigFromProcessor();

    PolyrhythmMIDIProcessor& processor;
    std::array<PnordeResetComboBox, lanes> divisions;
    std::array<juce::ComboBox, lanes> timings;
    std::array<PnordeClockDial, lanes> clockDials;
    std::array<PnordeTimingDial, lanes> timingDials;
    std::array<PnordePageButton, lanes> prev, next, addPage, removePage;
    PnordeThemeLookAndFeel themeLookAndFeel;
    // v0.7.7 HUD textures: tiny tiles rebuilt only when the theme changes,
    // then composited with a tiled fill (no per-frame image generation).
    juce::Image hudDotGrid, hudScanlines;
    void rebuildHudTextures();
    juce::ComboBox themeSelect;
    juce::ComboBox midiOutputSelect;
    juce::TextButton cableChannelButton;                // right beside MIDI OUT while PNORDE MIDI CABLE is on: its channel
    bool cablePlaced = false;                           // the footer has a place for it
    void placeCableChannel();
    juce::PopupMenu cableChannelMenu(int first);        // first = the next free one, first + 1 to 16 = that channel
    // Draws a circular arrow instead of a letter.
    struct RefreshButton final : juce::TextButton
    {
        void paintButton(juce::Graphics& g, bool over, bool down) override
        {
            juce::TextButton::paintButton(g, over, down);
            const auto c = getLocalBounds().toFloat().getCentre();
            const float r = juce::jmin(getWidth(), getHeight()) * 0.24f, end = 5.3f;
            juce::Path ring, head;
            ring.addCentredArc(c.x, c.y, r, r, 0.0f, 0.55f, end, true);
            const juce::Point<float> tip(c.x + std::sin(end) * r, c.y - std::cos(end) * r);
            head.addTriangle(-r * 0.55f, -r * 0.55f, -r * 0.55f, r * 0.55f, r * 0.45f, 0.0f);
            g.setColour(findColour(juce::TextButton::textColourOffId));
            g.strokePath(ring, juce::PathStrokeType(1.8f));
            g.fillPath(head, juce::AffineTransform::rotation(end).translated(tip));
        }
    } refreshMidiOutputs;
    juce::TextButton keysButton { "KEYS: OFF" };        // v0.9.1, its window since v0.25.0 (PnordeKeysPanel.inl)
    juce::ComboBox outputSelect;                        // v0.9.4 OUTPUT mode
    juce::TextButton expressButton { "EXPRESS" };       // v0.9.4 EXPRESS panel
    juce::String keysWords() const;
    void syncKeysButton();
    void showKeysPanel();
    juce::TextButton stopButton { "STOP: RESET" };     // v0.15.0: what the lanes do when the DAW stops
    void switchStop();
    void syncStopButton();
    juce::StringArray midiOutputIds;
    void refreshMidiOutputMenu();
    int themeIndex = 0;
    void applyTheme();
    juce::ComboBox keySelect, scaleSelect, bendRangeSelect;
    juce::ToggleButton manualTempoToggle { "MANUAL" };
    juce::TextEditor manualTempoInput;
    PnordeChoiceDial octaveDial, keyDial, scaleDial, globalClockDial;
    PnordeResetComboBox globalClockSelect;
    juce::TextButton addCCButton { "+ ADD LANE" };
    // All optional lanes use these same controls, irrespective of MIDI role.
    static constexpr int optionalLanes = PolyrhythmMIDIProcessor::optionalCount;
    std::array<juce::ComboBox, optionalLanes> laneTypeSelect;
    PnordeCogButton settingsButton;
    juce::TextButton helpButton { "?" };               // v0.11.0: every gesture on one page
    juce::TextButton savePresetButton { "SAVE" };
    juce::TextButton loadPresetButton { "LOAD" };
    juce::TextButton playButton { "PAUSE" }, resetButton { "RESTART" };
    // v0.25.1 (PnordeFooter.inl): when PNORDE plays, and the colours of the groups in the bottom row
    juce::TextButton withDawButton { "WITH DAW" }, holdKeyButton { "HOLD A KEY" };
    enum FooterGroup { yourKeys, playing, making };
    bool hintsWanted = true;
    juce::String playWordsSeen;
    juce::Colour footerGroup(FooterGroup group) const;
    void colourFooterButton(juce::TextButton& button, FooterGroup group, bool lit, juce::Colour light);
    void makeFooter();
    void placeFooter(const PnordeFooterGeometry::Layout& footer);
    void placeKeys();
    void switchPlayback(int which);
    void syncPlayButtons();
    juce::String playWords() const;
    juce::TextButton undoButton { "UNDO" }, redoButton { "REDO" };

    // UNDO HISTORY FOR BEGINNERS:
    // A MemoryBlock is a binary snapshot of all the saved sequencer settings,
    // including the four Quick Programs. We store a bounded number of copies.
    // History is saved ONLY when the user edits, never on every audio tick.
    std::vector<juce::MemoryBlock> undoStates, redoStates;
    // v0.19.0: your DAW hears about changes that are not saved yet (PnordeUnsaved.h)
    PnordeUnsaved unsaved;
    int songsSeen = 0, keyInputs = 0;
    const void* focusSeen = nullptr;
    void noteSong();                                    // the song as it is now is the known one
    void lookForChanges(bool closing = false);
    // v0.19.0 INTERFACE SIZE
    float hostScale = 1.0f;
    int percentNow = 100;
    juce::Point<int> sizeWanted, sizeGiven;             // before and after the screen was too small for it
    juce::MemoryBlock editBefore;
    bool editInProgress = false;
    bool restoringEdit = false;
public:
    void beginEdit();
    void finishEdit();
private:
    void undoEdit();
    void takeBackEdit();
    void redoEdit();
    void updateUndoButtons();
    // v0.25.0 THE WINDOW OF A CELL (PnordeCellWindow.inl): chance, every Nth time, early / late. Row `lanes` = PROGRAM.
    struct CellHit { int row = -1, step = -1; juce::Rectangle<float> area; };
    CellHit cellUnder(juce::Point<float> p) const;
    void showCellWindow(int row, int step, juce::Rectangle<int> anchor);
    void paintCellSigns(juce::Graphics&);
    void watchRounds();
    juce::Colour cellColour(int row) const;
    juce::String cellName(int row) const, cellWords(int row, int step) const, cellHint(int row, int step) const, nudgeWords(int percent) const;
    int shownStepOf(int row, int stored) const;
    double nudgeMs(int percent) const;
    juce::Component::SafePointer<juce::Component> cellWindow;      // the open one. cellOpen: { row, stored step } or { -1, -1 }
    std::pair<int, int> cellOpen() const;
    std::array<int, lanes + 3> roundSeen {};
    // v0.25.0 safety: every step of SEQ sits out this round. In how many rounds does it play again? 0 = it does not rest,
    // -1 = PNORDE is silent until you press a key (KEYS: MOVE)
    int restRounds() const;
    juce::Rectangle<float> restPlate() const;
    void paintRests(juce::Graphics&);
    int restSeen = 0;
    void addNormalItem(juce::PopupMenu& menu, int row) const;      // "Every cell back to normal" in the lane menus
    bool normalItemChosen(int id, int row);
    void wholeLaneToNormal(int row);
    // v0.25.0: menus of the lanes open here. A test looks at them with its own function, so nothing appears on the screen.
    static inline std::function<void(juce::PopupMenu&, const std::function<void(int)>&)> menuForTests;
    static void openMenu(juce::PopupMenu& menu, const juce::PopupMenu::Options& where, std::function<void(int)> chosen)
    { if (menuForTests) menuForTests(menu, chosen); else menu.showMenuAsync(where, std::move(chosen)); }
    // v0.25.0 THE MUTATE LANE (PnordeMutateLane.inl). A target is a row, or PnordeMutate::chordTarget / strumTarget.
    bool isMutate(int row) const noexcept { return isLaneType(row, PnordeLane::Type::mutate); }
    float cellFill(int row, int value) const noexcept;       // how high the bar of a cell with this value is, 0 to 1. Every kind of lane
    PnordeMenuBox mutateWhich;
    juce::TextButton mutateLockButton, mutateReroll, mutateBack;
    void makeMutateControls();
    void placeMutateControls(int x, int y, int h);
    void syncMutateControls();
    void colourMutateControls(juce::Colour ground);
    void mutateDo(const std::function<void()>& change);
    void rerollMutation();
    std::vector<int> mutateChoices() const;
    void showMutateLanes();
    void chooseMutateLanes(int id);
    void showMutateCellMenu(int stored);
    void chooseMutateCell(int stored, int id);
    void setMutateCell(int row, int stored, int value);
    static int draggedMutate(int from, int by) noexcept;
    void addMutateItems(juce::PopupMenu& menu) const;
    bool mutateItemChosen(int id);
    void askToKeepMutation();
    void keepMutationNow();
    juce::String mutateName(int target) const, mutateCellHint(int stored) const, heardText(int target, int stored), mutateWords(int target, int stored);
    static void paintBackArrow(juce::Graphics&, juce::Rectangle<float> area, juce::Colour);
    void paintMutations(juce::Graphics&);
    bool stripShown(int target, int stored) const;
    static float stripHeight(juce::Rectangle<float> box) noexcept;
    juce::Rectangle<float> roomForWords(int target, int stored, juce::Rectangle<float> box) const;
    void watchMutation();
    std::array<int, 6> mutateSeen {};
    int mutatePressed = -1;                                  // the mouse went down on this cell of it. A click opens the list, a drag changes the amount
    void showLoadPresetMenu();
    void applyFactoryPreset(int index);
    void freshCell(int row, int step);                       // v0.25.0: always, every time, on the beat
    void showLaneDirectionMenu(int row);
    void showLaneDirectionPanel(int row);
    juce::TextButton randomiseButton { "GENERATE" };
    juce::TextButton globalReverseButton { "REV: OFF" };
    std::array<PnordeQuickProgramButton, 4> quickPrograms {};
    PnordeSequenceDragHandle sequenceDrag;   // v0.9.9 DRAG SEQUENCE
    int shownRenderLength = -1;
    void showSequenceDragMenu();
    void refreshSequenceDrag();
    int clipMutation() const noexcept;                  // v0.25.0: what MUTATE does in a dragged clip. 0 = nothing, 1 = it changes, 2 = locked
public:
    juce::File writeSequenceMidi();          // v0.9.9: render + write Documents/PNORDE/MIDI/...mid
private:
    void showProgramMenu(int index);
    void showProgramLaneMenu();
    PnordeClockDial programClockDial;
    PnordeTimingDial programTimingDial;
    int programHoverStep = -1;
    float programHoverFade = 0.0f; // UI-only, parallels ordinary lane hover.
    int lastProgramPlayheadStep = -2;
    int programLanePage = 0;
    // CHORD is a genuine independent polymetric lane; SEQ gates still trigger voices.
    PnordeClockDial chordClockDial;
    PnordeTimingDial chordTimingDial;
    PnordeChordFader chordFader;                     // v0.20.0 the VOLUME of the chords (PnordeChordFader.h)
    void showChordLaneMenu();
    int chordPage = 0;
    int strumClipboard = -1;   // v0.9.8: a copied STRUM cell (packed pattern + note value)
    // Drag-to-copy is GUI-only. Cells are addressed by the PHYSICAL lane
    // ID and the stored step, not by a potentially rotated screen index.
    struct CopyCell { int row=-1, step=-1; juce::Rectangle<float> bounds; };
    CopyCell copyCellAt(juce::Point<float> point, bool requireHandle) const;
    juce::Rectangle<float> copyHandle(juce::Rectangle<float> bounds) const noexcept;
    juce::Rectangle<float> pitchPowerHandle(juce::Rectangle<float> bounds) const noexcept;
    CopyCell pitchPowerAt(juce::Point<float> point) const;
    // v0.25.2: the small x in the corner of a CHORD or STRUM cell under the mouse. One click and the cell is empty.
    juce::Rectangle<float> emptyButton(juce::Rectangle<float> bounds) const noexcept;
    CopyCell emptyButtonAt(juce::Point<float> point) const;      // row: lanes + 1 CHORD, lanes + 2 STRUM
    void paintEmptyButtons(juce::Graphics&);
    bool hasCopySource(int row, int step) const noexcept;
    void commitCellCopy(int row, int source, int destination);
    int copySourceRow=-1, copySourceStep=-1;
    int copyTargetRow=-1, copyTargetStep=-1;
    juce::Rectangle<float> copySourceBounds, copyTargetBounds;
    juce::Point<float> copyCursor;
    float copyTargetGlow=0.0f;
    int copyFlashRow=-1, copyFlashStep=-1;
    float copyFlashIntensity=0.0f;
    int lastChordPlayheadStep = -2;
    float chordHoverFade = 0.0f;
    float chordMarkerX = -1.0f, chordMarkerVelocity = 0.0f;
    float programMarkerX = -1.0f, programMarkerVelocity = 0.0f;
public:
    float chordLaneTop() const noexcept;
    juce::Rectangle<float> chordLengthBox() const noexcept;
    void refreshChordFader();
    void placeChordFader();
private:
    juce::Rectangle<float> chordCell(int localStep) const noexcept;
    void paintChordLane(juce::Graphics&);
    void paintChordLaneForeground(juce::Graphics&);
    // v0.23.0 a colour for every chord (PnordeChordColour.h)
    PnordeChordColour::Palette chordPalette;
    PnordeChordColour::Look chordLookOf(int step) const;
    juce::Colour chordHue(int step);                       // the lane's own colour for an empty cell, or with the switch off
    void paintChordNotes(juce::Graphics&, juce::Rectangle<float>, const PnordeChordColour::Look&, float darkness);
    void paintChordBar(juce::Graphics&, juce::Rectangle<float>, juce::Colour, float darkness);
    juce::ColourGradient chordWheel(float strength, bool asText);       // the rainbow of the header
    PnordeDeleteButton deleteChord;                        // the X in front of the lane
    void hideChordLane();
    void setChordColours(bool shown);
    // v0.23.1 ACCESSIBILITY (PnordeAccess.h)
    void readAccess();
    void setAccess(const PnordeAccess::Wishes&);
    void applyAccess();
    void showAccessPanel();
    bool animationsOn() const;                          // the song allows movement, and nobody asked for CALM
    // v0.24.0 SMOOTH MOVEMENT (PnordeMovement.inl)
    PnordeMotion& movement() override { return motion; }
    PnordeMotion motion;
    PnordeCursor cursor;                                // the brackets around what the mouse is over
    PnordePictures::Shared pictures;                    // keeps them as long as a window is open
    PnordeLayers* layers = nullptr;                     // belongs to JUCE; nullptr = the page is drawn directly
    double layersUntil = 0.0;
    static constexpr int everything = -1;
    int paintPart = everything;                         // or the layer that is drawn now
    std::unique_ptr<juce::VBlankAttachment> screen;     // calls beatOfScreen() for each picture of the screen
    double lastScreenBeat = -1.0e9, screenMs = 16.7;
    int cellTurns = 0;                                  // the cells follow their lights every second time
    int beatsWaited = 0, beatsPerTick = 1;
    PnordeGraphics::Pace pace;                           // how often the lanes may be drawn
    double wantedHz = 0.0, monitorHz = 60.0;             // v1.0.0: how many pictures a second should come now (0 = it does not matter), and how many the screen shows
    // The arrows < > of a lane: the new steps slide into their place. shown = the page before, x = how far they still are.
    struct Slide { int shown = -1; float x = 0.0f; };
    std::array<Slide, lanes + 2> slides {};             // [lanes] = PROGRAM, [lanes + 1] = CHORD
    bool slidePage(size_t which, int page, float keep);
    bool windowWaits = false;                           // just opened, its picture is taken at the next beat
    juce::Point<int> testMouse;                         // tests: where the mouse is
    bool onScreen() const;
    bool movementAllowed() const;
    void beatOfScreen();
    bool beatDrives() const;
    int lanePace(int usual, bool lively) const;
public:                                                 // (the speed test uses these. It must stay public: a private one gets another name there)
    inline static bool noMovementForTests = false;
    void moveOn();
    void animationTick();                               // lanes, lights, HPPD: what timerCallback() was before v0.24.0
    bool layersHelp(double now);
    void useLayers(bool);
private:
    void paintLayer(juce::Graphics&, int);
    void openWindowSoftly();
    void closeWindowSoftly();
    void windowArrived();
    bool windowGliding() const;
    void changeColours(int theme);
    std::optional<juce::Rectangle<float>> thingUnderMouse();
    bool glowOn() const;
    int accessSeen = 0;
    // v1.0.0 GRAPHICS QUALITY (PnordeGraphics.h)
    void readGraphics();
    void setGraphics(int mode);
    void setCrt(bool on);
    void useGraphics(int wish, int found);
    PnordeGraphics::Judge graphicsJudge;
    // v0.23.0 the BEGINNING marker and CROP (PnordeLaneMarkers.inl)
    juce::Rectangle<float> anyCell(int row, int local) const;
    int pageOf(int row) const noexcept;
    float beginMarkerX(int row) const;
    int beginMarkerAt(juce::Point<float>) const;
    bool beginMarkerDown(const juce::MouseEvent&);
    void beginMarkerDrag(const juce::MouseEvent&);
    void paintBeginMarkers(juce::Graphics&);
    bool numberBringsBegin(int row, int step);
    std::pair<int, int> stepNumberAt(juce::Point<float>) const;
    juce::String cropWords(int row) const;
    void showStepMenu(int row, int step);
    void stepMenuAction(int row, int step, int what);
    void askToCrop(int row);
    void cropNow(int row);
    int beginDragRow = -1, beginHoverRow = -1;
    // ---- v0.9.0 STRUM strip, attached under the CHORD lane ----------------
    bool strumStripVisible() const noexcept { return processor.getChordLaneShown() && processor.getStrumShown(); }
    float strumExtra() const noexcept;            // extra height it adds (0 = hidden)
    // v0.17.0 BASS (PnordeBassStrip.inl)
    bool bassStripVisible() const noexcept;
    float bassExtra() const noexcept;             // the height of its strip (0 = hidden)
    float underRow(int row) const noexcept;       // the strips that hang below this lane (v0.25.2: any lane, before that always CHORD)
    // v0.25.2: STRUM and BASS can be dragged by their rail, like a lane. In the drag code they have numbers of their own.
    static constexpr int strumStrip = lanes + 2, bassStrip = lanes + 3;
    int stripLane(int strip) const noexcept;      // the visible lane it hangs below. strip: 0 STRUM, 1 BASS
    struct StripSlot { int row = -1; bool above = false; float y = 0.0f; };      // above: over the other strip that hangs there, too
    StripSlot stripSlotAt(float y) const;
    void dropStrip();
    StripSlot dragSlot;
    void paintGrips(juce::Graphics&);
    juce::Rectangle<float> reorderBody(int row) const;
    float bassTop() const noexcept;
    juce::Rectangle<float> bassChip() const noexcept;
    juce::Rectangle<float> bassSwitch() const noexcept;
    juce::Rectangle<float> bassPicture() const noexcept;
    std::uint64_t bassPrintNow() const noexcept;
    bool refreshBassStrip();
    void tickBassStrip();
    void paintBassStrip(juce::Graphics&);
    void paintBassStripForeground(juce::Graphics&);
    juce::String bassTitle() const;
    juce::String bassTooltipAt(juce::Point<float>) const;
    bool bassMouseDown(const juce::MouseEvent&, juce::Point<float>);
    void showBassMenu();
    void showBassLine();                                                       // v0.21.0
    void showLearnPage();                                                      // v0.24.0
    void showLaneLine();
    void askToMoveBass();
    bool moveBass(bool really);
    bool rhythmWritesLine = false;
    PnordeAskBox askBox;
    PnordeLaneLine::Line readLanes();                                          // v0.21.0: what SEQ + PITCH play
    PnordeHearLoop::Loop laneChords(double beats);                             // v0.21.0: and what the CHORD lane plays to it
    juce::int64 lineMark() const;                                              // v0.21.0: whose melody is in SEQ + PITCH?
    PnordeCompositionEngine::Phrase laneLine(const PnordeBand::Result&) const;
    bool lanesHoldLine(const PnordeBand::Result&) const;
    std::vector<PnordeBand::ChordSlot> chordsInLane(int& laneSteps) const;     // v0.23.0
    bool laneHoldsChordsOf(const PnordeBand::Result& result) const;            // v0.24.1: may a bass line for these chords play together with the CHORD lane?
    bool chordsRest() const;                                                   // v0.24.1: there are chords in the CHORD lane, but only the melody plays
    juce::int64 rollMark() const;
    void writeRolls(const PnordeBand::Result&);
    bool rollsWritten = false;                                                 // by the last APPLY
    PnordeBassLines::Setting bassNow() const;
    void writeBass(const PnordeBassLines::Setting&);
    double bassClock() const noexcept;
    int bassKey(int note) const noexcept;
    PnordeBassLines::Song bassSongNow(std::vector<std::string>* names);
    PnordeBassLines::Around bassAroundNow();
    PnordeHearLoop::Loop bassBand(double beats, int part);
    juce::File writeBassClip(PnordeHearLoop::Loop tape, double beats);
    struct BassStripNote { double start = 0.0, end = 0.0; int note = 0, strength = 100; };
    std::vector<BassStripNote> bassNotes;         // the picture
    double bassRound = 0.0;                       // how many beats it shows
    std::uint64_t bassPrint = 0;
    bool bassNotesWritten = false;
    int bassTicks = 0;
    float bassPlayhead = -1.0f;
    float strumTop() const noexcept;              // top of the strip body
    juce::Rectangle<float> strumCell(int localStep) const noexcept;
    juce::Rectangle<float> strumToggleChip() const noexcept;   // on the CHORD lane
    juce::Rectangle<float> strumLinkChip() const noexcept;
public:
    juce::Rectangle<float> strumKeysChip() const noexcept;   // v0.9.3, only with KEYS THRU
private:
    juce::Rectangle<float> strumLengthBox() const noexcept;
    void paintStrumStrip(juce::Graphics&);
    void paintStrumStripForeground(juce::Graphics&);
    bool strumMouseDown(const juce::MouseEvent&, juce::Point<float>);
    void showStrumCellMenu(int step);
    void showStrumLaneMenu();
    juce::String strumTooltipAt(juce::Point<float>) const;
    const char* strumUnavailableReason(int step, int patternIndex) const;
    PnordeClockDial strumClockDial;
    PnordeTimingDial strumTimingDial;
    int lastStrumPlayheadStep = -2;
    // MIDI CHANNEL and RATCHET (NOTE REPEAT) lanes hold 0..16 instead of 0..100.
    bool isSixteenLane(int row) const noexcept
    { return row >= PnordeLane::firstRow && PnordeLane::sixteenStep(processor.getOptionalLaneType(row)); }
    // GUI-only chord-name cache. The transformed sounding notes form its key.
    // This avoids re-running harmonic analysis on every 120-Hz paint frame.
    const std::string& chordLabelForStep(int step);        // what you want to see: one of the two below (v0.25.0)
    const std::string& chordLettersForStep(int step);      // "Dm7"
    const std::string& chordNumeralForStep(int step);      // "ii7"
    juce::String chordOtherLabel(int step);                // the one of the two that the cell does not show
    juce::String laneKeyWords();                           // "C", "Am": the key the numerals count from
    // v0.21.0: the same before it is spelled for the key (G sharp or A flat), and the names of the song's key.
    const std::string& plainChordLabel(int step);
    const PnordeSpelling::Names& laneNames();
    PnordeSpelling::Names laneNamesNow;
    std::uint64_t laneNamesPrint = 0;
    bool laneIsMinor = false;
    std::array<std::string, 128> spelledFrom {}, spelledText {}, numeralFrom {}, numeralText {};
    std::array<std::uint64_t, 128> spelledPrint {}, numeralPrint {};
    // v0.25.1 (PnordeChordHeader.inl): the same with the key you press, and the two buttons in the header of the lane
    std::array<std::uint64_t, 128> plainPrint {}, movedPrint {};
    std::array<std::string, 128> plainText {}, movedText {};
    int laneScaleSteps = 0xfff, shownMoveSeen = -1;
    PnordeKeysMove::Map shownMove() const;
    int shownKey() const;
    std::string nameOfChord(int step, const PnordeKeysMove::Map& move) const;
    std::uint64_t chordNamePrint(int step, const PnordeKeysMove::Map& move) const;
    const std::string& shownChordLabel(int step);          // what the cell says
    bool restoreShown() const;
    juce::Rectangle<float> chordMatchBox() const noexcept;
    juce::Rectangle<float> chordRestoreBox() const noexcept;
    void paintChordSwitches(juce::Graphics& g, juce::Colour accent);
    juce::String chordSwitchHelp(juce::Point<float> p) const;
    bool clickChordSwitch(juce::Point<float> p);
    void switchChordMatch();
    void watchShownMove();


    float programLaneTop() const noexcept;
    juce::Rectangle<float> programLaneCell(int localStep) const noexcept;
    void paintProgramLane(juce::Graphics&);
    void paintProgramLaneForeground(juce::Graphics&);

    int lastDisplayedProgram = -1;
    void refreshProgramButtons();
    void showClocksMenu(int row);
    void openContainedPanel(std::unique_ptr<juce::Component> panel,
                            juce::Rectangle<int> anchor,
                            std::function<void()> beforeClose = {});
    std::unique_ptr<PnordeOverlayHost> popupOverlay;
    // v0.14.0: the arrows on the chords of the CHORD lane (PnordeLaneArrows.inl).
    std::unique_ptr<PnordeChordStrip> chordStrip;
    PnordeChordArrows::Walk chordWalk;                   // where the last walk through the scale began
    int chordStripTheme = -1;                            // the colours it was made with
    void makeChordStrip();
    void offerChordArrows(juce::Point<float> point);
    bool laneChordAt(int step, PnordeVoiceLeading::Voicing&, PnordeTheory::Chord&, bool& known) const;
    PnordeVoiceLeading::Player lanePlayer(int step) const;
    int laneInstrument(int step) const;
    void moveLaneChord(int step, int kind, int by);
    juce::TextButton presetFolderButton { "DIR" };
    std::unique_ptr<juce::PropertiesFile> presetPreferences;
    juce::File presetDirectory;
    juce::File defaultPresetDirectory() const;
    void initialisePresetDirectory();
    void showPresetFolderMenu();
    void choosePresetDirectory();
    std::unique_ptr<juce::FileChooser> activeFileChooser;
    void savePreset();
    void loadPreset(const juce::File& from = {});       // from = this folder. None = the folder of your presets
    void loadPresetFile(const juce::File& file);
    void savePresetFile(const juce::File& file);
    void sayNoPresetFolder();
    std::vector<PnordeRhythm::Lane> captureRhythmLanes() const;
    void writeRhythmLanes(const std::vector<PnordeRhythm::Lane>& list);
    // Preview is editor-owned, never included in a saved preset or MIDI state.
    void applyMusicalPhrase(const PnordeCompositionEngine::Phrase& phrase,
                            bool preserveLaneTiming=false,
                            bool panicAfterApply=true,
                            bool pitchOnly=false);
public:
    void syncFromProcessor(bool preserveViewport = false);
private:
    juce::Slider darknessSlider;
    PnordeDarknessMeter darknessMeter; // v0.7.8 footer dark-mode control
    bool lastTransportPlaying = false;
    int animationTimerHz = 24;
    double nextVibesFrameMs = 0.0; // Message thread; HPPD 1-60 FPS deadline
    int lastVibesIntensity = -1;
    int lastVibesMode = -1;
    bool lastVibesEnabled = false;
    void showSettingsMenu();
    void showPerformanceSettingsPanel();
    void applyTooltips();
    bool rowVisible(int row) const noexcept;
    int visibleIndex(int row) const noexcept;
    int visibleRowCount() const noexcept;
    std::array<juce::ComboBox, optionalLanes> ccSelect;
    std::array<PnordeMacroNameEditor, optionalLanes> ccLabelEditors;
    std::array<PnordeMacroNameEditor, lanes> laneNameEditors;
    std::array<juce::String, lanes> savedLaneNames;
    bool bottomLeftResizeActive = false;
    juce::Point<int> bottomLeftResizeOrigin;
    juce::Rectangle<float> footerCreditBounds() const noexcept;
    juce::Rectangle<int> bottomLeftResizeBounds() const noexcept
    {
        const int h = getHeight();
        return { 8, juce::roundToInt(h * 0.925f) + 6, 22, juce::jmax(16, juce::roundToInt(h * 0.040f)) };
    }
    juce::String midiDescription(int row) const;
    juce::String laneHoverDescription(int row) const;
    void syncLaneNames();
    std::array<juce::String, optionalLanes> committedCCLabels;
    float ccPopupAlpha = 0.0f;
    int ccPopupRow = -1, ccPopupStep = -1;
    int dragFromRow = -1, dragTargetRow = -1;
    bool laneDragActive = false;
    int insertAfterRow = -1;
    float insertPlusFade = 0.0f;
    juce::Point<float> laneDragOrigin;
    juce::Point<float> ccPopupPoint;
    std::array<PnordeDeleteButton, optionalLanes> deleteCC;
    std::array<juce::TextButton, optionalLanes> learnCC;    // v0.23.0: LEARN, next to the CC number
    // PNORDE MIDI CABLE (PnordeCable.h): where a MACRO goes, to the synth or to a knob of the DAW
    std::array<juce::TextButton, optionalLanes> cableCC;
    void showCables();
    juce::PopupMenu cableMenu(int slot);
    void cableChosen(int slot, int id);
    void explainCable();
    void explainCableMusic();
    bool needsRawPort() const;
    void explainRawPort();
    void explainNoPort();
    juce::PopupMenu cableSettingsMenu();                    // cog, PNORDE MIDI CABLE: the switch, what goes through it, channel, port
    void showCableSettings();
    std::pair<int, int> macrosOnCable() const;
    juce::String cableKey() const;
    juce::String cableInMidiOut;                            // what MIDI OUT knows about the cable
    void setCableSwitch(bool on);                        // the one in the settings
    bool cableShown(int slot) const { return PnordeCable::isOn() || processor.isOnCable(slot); }
    juce::String cableProblem() const;
    juce::StringArray cablePorts;                        // the outputs in the open menu
    int learningSlot = -1;                                  // which one is lit
    void showLearning();
    int renamingRow = -1;                                   // v0.23.0: whose name is being typed
    void startRename(int row);
    void endRename(bool keep);
    bool isLaneType(int row, PnordeLane::Type type) const noexcept
    { return row >= PnordeLane::firstRow &&
        processor.getOptionalLaneType(row) == static_cast<int>(type); }
    juce::String laneDisplayName(int row) const;
    // v0.22.0 RATCHET: is this lane one (and not the NOTE REPEAT of an older song)? How is this cell split, and in words?
    bool isRatchet(int row) const noexcept { return isLaneType(row, PnordeLane::Type::noteRepeat) && processor.getRatchet().on; }
    PnordeRatchet::Split ratchetSplit(int row, int step) const noexcept;
    juce::String ratchetWords(int row, int step) const;
    float cellsDimmed() const;
    void paintCellWords(juce::Graphics&, int row, int i, juce::Colour, bool lit);
    struct HitLight { float darkness = 0.0f, motion = 0.0f, pulse = 0.0f, phase = -1.0f; };      // v0.24.1: phase = how far the playhead is in this cell, -1 = elsewhere
    void paintRatchetHits(juce::Graphics&, juce::Rectangle<float> cell, const PnordeRatchet::Split&, const PnordeRatchet::Own&, juce::Colour, const HitLight* light = nullptr) const;
    void startRatchetLane(int row);
    juce::uint32 learnClicked = 0;                          // when LEARN was clicked
    void startMacroLane(int row);                           // to the synth or to the cable, as in PREFERENCES
    void setRatchet(const PnordeRatchet::Setting&);
    // v0.23.0 the window of one ratchet cell (PnordeRatchetCell.inl)
    friend class PnordeRatchetCellPanel;
    friend class PnordeCellWindow;
    friend class PnordeKeysPanel;
    std::unique_ptr<class PnordeRatchetCellPanel> ratchetCell;
    int ratchetCellRow = -1;
    juce::Rectangle<int> ratchetCellBox() const;
    std::pair<int, int> cogHover { -1, -1 };                // row, step on the screen
    std::pair<int, int> cogPressed { -1, -1 };              // v0.24.1: the mouse went down on this cog. A click opens the window, a drag changes the number of hits
    std::pair<int, int> cogLeaves { -1, -1 };               // the one the mouse has just left: it fades
    static constexpr double cogFades = 150.0;
    double cogSince = 0.0, cogBeat = 0.0, cogLeft = 0.0;    // when it appeared, when it was turned last, when the mouse left (ms)
    float cogTurn = 0.0f, cogShown = 0.0f;                  // how far it has turned (radians), how visible it is
    bool cogTouched = false;                                // the mouse is on the cog itself: it spins faster
    void hoverCog(std::pair<int, int> cell, bool onCog);
    void moveCog(double now);
    juce::Rectangle<int> cogArea(std::pair<int, int> cell) const;
    juce::Rectangle<float> ratchetCog(juce::Rectangle<float> cellArea) const;
    juce::Rectangle<float> ratchetCorner(juce::Rectangle<float> cellArea) const;       // v0.25.0: where a click meets the cog
    std::pair<int, int> ratchetCellAt(juce::Point<float>, bool onlyCog) const;
    void openRatchetCell(int row, int display);
    void leaveRatchetCell(juce::Point<float>);
    void paintRatchetCogs(juce::Graphics&);
    int cellMost(int row, int stored) const noexcept        // the highest number of a MIDI CHANNEL, NOTE REPEAT or RATCHET cell
    { return isRatchet(row) ? processor.ratchetMost(stored) : 16; }
    void paintStaticLabels(juce::Graphics&);
    void refreshMacroPlaceholders();
    // Weak pointer: modal CallOutBox is owned by JUCE and can dismiss itself.
    juce::Component::SafePointer<juce::CallOutBox> settingsCallout;
    juce::Component::SafePointer<juce::CallOutBox> directionCallout;
    juce::Component::SafePointer<juce::CallOutBox> infoCallout;
    // Child controls live inside a clipped viewport; the fixed header never scrolls.
    juce::Component scrollViewport, scrollContent;
    float scrollY = 0.0f, targetScrollY = 0.0f;
public:
    float maxScroll() const;
private:
public:
    void syncCCVisibility();
private:
    double pulse = 0.0, backgroundPhase = 0.0, huePhase = 0.0;
    bool logoHover = false, creditHover = false;
    float scrollbarOpacity = 0.0f;
    juce::TooltipWindow tooltipWindow { this, 700 };
    
    juce::Rectangle<float> cell(int row, int step) const;
    juce::Rectangle<float> lengthBox(int row) const;
    juce::Rectangle<float> reorderHandle(int row) const;
    juce::Rectangle<float> markerBox(int row) const;
    float markerX(int row) const;
    float markerXFor(int row, int length) const;
    float rowTop(int row) const;
    float visualLaneTop(int row) const noexcept;
    juce::Rectangle<float> insertLaneButton(int preceding) const noexcept;
    int insertionLaneAt(juce::Point<float> point) const noexcept;
    void showAddLaneMenu(int insertAfterRow);
    void setLength(int row, int length, bool follow);
    void updateDragValue(int row, const juce::MouseEvent& e);
    void updateButtons();
    void timerCallback() override;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PolyrhythmMIDIEditor)
};
