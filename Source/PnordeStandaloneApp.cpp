// ============================================================================
// PnordeStandaloneApp.cpp - PNORDE as a program of its own, without a DAW (v1.0.0)
// ============================================================================
// WHAT IT DOES
//   Opens PNORDE in a window. It connects your sound card (only as a clock: PNORDE makes notes, not sound), your MIDI
//   keyboard, and it keeps everything for the next start.
// WHO USES IT
//   Only the target PnordeDreamSequencer_Standalone (CMakeLists.txt). The plug-ins do not contain this file.
// HOW IT WORKS
//   JUCE has a ready-made holder for "one plug-in in a window" (StandalonePluginHolder, StandaloneFilterWindow). This file
//   puts PNORDE's own wishes around it:
//     App     starts, saves, ends. Your work is saved when you close the window, and every 20 seconds if something changed.
//     Window  the window with the normal title bar of the computer. JUCE's button "Options" is hidden: it could reset
//             everything with one click, and PNORDE has its own SAVE, LOAD and SETUP.
//     Setup   sound card and MIDI keyboards. Opens with the button SETUP in the bottom row.
//   Everything is kept in one file: <your settings folder>/Altered Wave Studios/PNORDE/PNORDE App.settings
// HOW TO CHANGE IT
//   A new thing to remember: write it in save(), read it in initialise(). Give it a name of its own and never reuse one.
// BE CAREFUL
//   Only one window at a time (moreThanOneInstanceAllowed): two would overwrite each other's work.
//   --self-test=<folder> is for scripts/Build-And-Test.ps1. It shows no window, makes no sound and uses files in that folder.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================
#include <JuceHeader.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PnordeFonts.h"
#include "PnordeProjectVersion.h"
#include "PnordeStandalone.h"

namespace
{
// ---- the window SETUP ---------------------------------------------------------
class Setup final : public juce::Component
{
public:
    explicit Setup(juce::AudioDeviceManager& devices) : chooser(devices, 0, 0, 0, 2, true, false, true, false)
    {
        words.setText("PNORDE makes notes, not sound. MIDI OUT, at the bottom left of the main window, decides which synth or cable gets them.\n"
                      "The sound card below only keeps the time. Tick your keyboard under \"Active MIDI inputs\" to play along.", juce::dontSendNotification);
        words.setFont(PnordeFonts::ui(14.0f));
        words.setColour(juce::Label::textColourId, juce::Colours::white);
        words.setJustificationType(juce::Justification::topLeft);
        addAndMakeVisible(words); addAndMakeVisible(chooser);
        setSize(560, 520);
    }
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff141b29)); }
    void resized() override
    {
        auto area = getLocalBounds().reduced(14);
        words.setBounds(area.removeFromTop(78));
        chooser.setBounds(area);
    }
private:
    juce::Label words;
    juce::AudioDeviceSelectorComponent chooser;
};

// ---- the main window ----------------------------------------------------------
class Window final : public juce::StandaloneFilterWindow
{
public:
    Window(std::unique_ptr<juce::StandalonePluginHolder> holder, std::function<void()> whenClosed)
        : StandaloneFilterWindow("PNORDE - Dream Sequencer", juce::Colour(0xff10141f), std::move(holder)), closed(std::move(whenClosed))
    {
        for (int i = 0; i < juce::Component::getNumChildComponents(); ++i)
            if (auto* b = dynamic_cast<juce::TextButton*>(juce::Component::getChildComponent(i)); b != nullptr && b->getButtonText() == "Options") b->setVisible(false);
        // The title bar of the computer instead of a drawn one. The picture inside keeps its size.
        if (auto* content = getContentComponent())
        {
            const auto size = content->getBounds();
            setUsingNativeTitleBar(true);
            setContentComponentSize(size.getWidth(), size.getHeight());
        }
    }
    void closeButtonPressed() override { closed(); }
private:
    std::function<void()> closed;
};

// ---- the program --------------------------------------------------------------
class App final : public juce::JUCEApplication, private juce::Timer
{
public:
    const juce::String getApplicationName() override { return "PNORDE - Dream Sequencer"; }
    const juce::String getApplicationVersion() override { return PnordeProjectVersion::displayVersion; }
    bool moreThanOneInstanceAllowed() override { return testFolder() != juce::File(); }
    void anotherInstanceStarted(const juce::String&) override { if (window != nullptr) window->toFront(true); }

    // The program starts: settings, sound card, MIDI, window. With --self-test it only checks itself.
    void initialise(const juce::String&) override
    {
        const auto test = testFolder();
        testing = test != juce::File();
        if (testing) PolyrhythmMIDIEditor::settingsFileForTests = test.getChildFile("PNORDE.settings");      // never your own settings
        juce::PropertiesFile::Options options;
        options.applicationName = "PNORDE App";
        options.filenameSuffix = "settings";
       #if JUCE_LINUX
        options.folderName = ".config/Altered Wave Studios/PNORDE";      // JUCE begins in the home folder there
       #else
        options.folderName = "Altered Wave Studios/PNORDE";
       #endif
        options.osxLibrarySubFolder = "Application Support";
        kept = testing ? std::make_unique<juce::PropertiesFile>(test.getChildFile("PNORDE App.settings"), options) : std::make_unique<juce::PropertiesFile>(options);

        // The holder makes PNORDE, opens the sound card and reads what was saved the last time.
        auto holder = std::make_unique<juce::StandalonePluginHolder>(kept.get(), false);
        // Where the notes go: the port of the last time. The very first time: the simple synth of Windows.
        if (auto* p = dynamic_cast<PolyrhythmMIDIProcessor*>(holder->processor.get()); p != nullptr && !testing)
        {
            const auto port = kept->containsKey("midiOut") ? kept->getValue("midiOut") : PnordeStandalone::firstPort(p->getAvailableMidiOutputs());
            if (port.isNotEmpty()) (void) p->setMidiOutputIdentifier(port);            // not connected today: MIDI OUT says NO PORT, and it is kept
        }
        PnordeStandalone::openSetup = [this] { showSetup(); };
        PnordeStandalone::portChosen = [this](const juce::String& port) { kept->setValue("midiOut", port); };
        window = std::make_unique<Window>(std::move(holder), [this] { systemRequestedQuit(); });
        if (!testing) { window->setVisible(true); window->toFront(true); lookForKeyboards(); }
        startTimer(testing ? 1500 : 1000);
        if (testing && pnorde() != nullptr) pnorde()->pressPlay();
        if (!testing && window->getDeviceManager().getCurrentAudioDevice() == nullptr) showSetup();        // without a sound card there is no clock
    }
    void shutdown() override
    {
        stopTimer();
        PnordeStandalone::openSetup = nullptr;
        PnordeStandalone::portChosen = nullptr;
        setup = nullptr;
        window = nullptr;                                    // stops the sound card and deletes PNORDE
        if (kept != nullptr) kept->saveIfNeeded();
        kept = nullptr;
    }
    void systemRequestedQuit() override
    {
        save();
        if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())        // an open menu closes first
            juce::Timer::callAfterDelay(100, [] { if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit(); });
        else quit();
    }

private:
    PolyrhythmMIDIProcessor* pnorde() const { return window == nullptr ? nullptr : dynamic_cast<PolyrhythmMIDIProcessor*>(window->getAudioProcessor()); }
    // The folder behind --self-test=, or no file at all.
    static juce::File testFolder()
    {
        for (const auto& word : getCommandLineParameterArray())
            if (word.startsWith("--self-test=")) return juce::File::getCurrentWorkingDirectory().getChildFile(word.fromFirstOccurrenceOf("=", false, false).unquoted());
        return {};
    }
    // Everything for the next start.
    void save()
    {
        if (window == nullptr || kept == nullptr) return;
        window->pluginHolder->savePluginState();
        kept->saveIfNeeded();
    }
    void lookForKeyboards()
    {
        auto seen = juce::StringArray::fromLines(kept->getValue("keyboardsSeen"));
        seen.removeEmptyStrings();
        const int before = seen.size();
        for (const auto& id : PnordeStandalone::newKeyboards(juce::MidiInput::getAvailableDevices(), seen)) window->getDeviceManager().setMidiInputDeviceEnabled(id, true);
        if (seen.size() != before) kept->setValue("keyboardsSeen", seen.joinIntoString("\n"));
    }
    // SETUP: sound card, MIDI in and MIDI out.
    void showSetup()
    {
        if (window == nullptr || testing) return;
        if (setup != nullptr) { setup->toFront(true); return; }
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned(new Setup(window->getDeviceManager()));
        o.dialogTitle = "PNORDE: sound card and MIDI keyboard";
        o.dialogBackgroundColour = juce::Colour(0xff141b29);
        o.componentToCentreAround = window.get();
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        setup = o.launchAsync();
    }
    void timerCallback() override
    {
        if (testing) { finishTest(); return; }
        ++seconds;
        if (seconds % 2 == 0) lookForKeyboards();
        if (seconds % 20 == 0) save();
    }
    // The check of the real program: did it start, does it play, and does it keep what you made?
    void finishTest()
    {
        stopTimer();
        juce::StringArray report;
        auto* p = pnorde();
        bool good = p != nullptr && p->runsAlone() && window->getContentComponent() != nullptr && window->getContentComponent()->getWidth() > 600;
        report.add(good ? "PASS: the program opens PNORDE" : "FAIL: the program did not open PNORDE");
        if (good && window->getDeviceManager().getCurrentAudioDevice() == nullptr) report.add("SKIPPED: this computer has no sound card, so there is no clock to play with");
        else if (good)
        {
            const bool plays = p->isHostPlaying();
            report.add(plays ? "PASS: PLAY works without a DAW" : "FAIL: PLAY did not start it");
            good = plays;
        }
        if (good)
        {
            save();
            juce::MemoryBlock state;
            const bool written = state.fromBase64Encoding(kept->getValue("filterState")) && state.getSize() > 1000 && kept->getFile().existsAsFile();
            report.add(written ? "PASS: your work is kept for the next start" : "FAIL: nothing was saved");
            good = written;
        }
        // A picture of SETUP, to look at: it is a window of its own, so no other test can draw it.
        {
            Setup page(window->getDeviceManager());
            const auto file = testFolder().getChildFile("setup.png");
            file.deleteFile();
            if (auto out = file.createOutputStream()) juce::PNGImageFormat().writeImageToStream(page.createComponentSnapshot(page.getLocalBounds()), *out);
        }
        testFolder().getChildFile("result.txt").replaceWithText(report.joinIntoString("\n") + "\n");
        setApplicationReturnValue(good ? 0 : 1);
        quit();
    }

    std::unique_ptr<juce::PropertiesFile> kept;             // must live longer than the window: its holder writes into it
    std::unique_ptr<Window> window;
    juce::Component::SafePointer<juce::DialogWindow> setup;
    int seconds = 0;
    bool testing = false;
};
}

// JUCE starts the program through this function (JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP in CMakeLists.txt).
juce::JUCEApplicationBase* juce_CreateApplication();
juce::JUCEApplicationBase* juce_CreateApplication() { return new App(); }
