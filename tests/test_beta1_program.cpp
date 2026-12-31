// ============================================================================
// test_beta1_program.cpp - v1.0.0 beta: PNORDE as a program without a DAW, and the About window
// ============================================================================
// WHAT IT CHECKS
//   a  it plays by itself, in the tempo of the BPM box, and a song stays the same between the program and a DAW
//   b  the bottom row, the tempo, MIDI OUT and the menu of the program; a plug-in still has all of its own
//   c  which MIDI ports are chosen by themselves
//   d  the About window: the credit, the licence, no warranty, the source. Nothing is cut off
//   e  a DAW that does not tell the beat (LV2): PNORDE works it out (PnordeBeatFinder.h)
//   f  whatever knob the DAW turns, the song remembers it
//   g  a DAW opens a song on a thread of its own (Linux) while a program is being switched: all four programs arrive
//   h  an AU in Ableton Live says how the notes get out (once), and nobody else is asked
// HOW TO USE IT
//   Build-And-Test.ps1 runs it.  --pictures <folder> saves pictures of the windows.
// The finished .exe itself is checked by Build-And-Test.ps1 (--self-test, PnordeStandaloneApp.cpp).
// ============================================================================
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include "PlayRig.h"
#include <atomic>
#include <thread>

namespace
{
constexpr auto program = juce::AudioProcessor::wrapperType_Standalone;
// Makes a PNORDE the way a DAW or the program does.
std::unique_ptr<P> make(juce::AudioProcessor::WrapperType type)
{ juce::AudioProcessor::setTypeOfNextNewPlugin(type); auto p = std::make_unique<P>(); juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined); p->prepareToPlay(48000.0, 480); return p; }
juce::MemoryBlock songIn(P& p) { juce::MemoryBlock b; p.getStateInformation(b); return b; }
void open(P& p, const juce::MemoryBlock& song) { p.setStateInformation(song.getData(), int(song.getSize())); }
juce::String textIn(const juce::MemoryBlock& song) { const auto xml = juce::AudioProcessor::getXmlFromBinary(song.getData(), int(song.getSize())); return xml == nullptr ? juce::String() : xml->toString(); }
// When notes begin, in seconds, without any DAW.
std::vector<double> listen(P& p, double seconds)
{
    std::vector<double> times; juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi;
    for (int block = 0; block < int(seconds * 100.0); ++block) { midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) if (m.getMessage().isNoteOn()) times.push_back((block * 480 + m.samplePosition) / 48000.0); }
    return times;
}
std::unique_ptr<PolyrhythmMIDIEditor> windowOf(P& p) { std::unique_ptr<PolyrhythmMIDIEditor> e(dynamic_cast<PolyrhythmMIDIEditor*>(p.createEditor())); e->setSize(1500, 900); return e; }
void picture(juce::Component& c, const juce::File& file)
{
    file.getParentDirectory().createDirectory(); file.deleteFile();
    if (auto out = file.createOutputStream()) juce::PNGImageFormat().writeImageToStream(c.createComponentSnapshot(c.getLocalBounds()), *out);
}
}

// a: playing
static void itPlaysAlone()
{
    for (double bpm : { 120.0, 60.0, 187.5 })
    {
        auto p = make(program); plain(*p);
        CHECK(p->runsAlone() && p->playsAlsoAlone() && p->getManualTempoEnabled(), "it knows that it is a program");
        p->setManualTempoBpm(bpm);
        CHECK(listen(*p, 1.0).empty() && !p->isPlayPressed(), "it does not start by itself");
        p->pressPlay(); const auto times = listen(*p, 4.0); const double step = 15.0 / bpm;
        CHECK(p->isPlayPressed() && p->isHostPlaying() && std::abs(int(times.size()) - int(4.0 / step)) <= 1, bpm << " BPM: " << times.size() << " notes");
        for (size_t i = 1; i < times.size(); ++i) CHECK(std::abs(times[i] - times[i - 1] - step) < 0.0005, bpm << " BPM: a step of " << times[i] - times[i - 1] << " s");
        p->pressPlay(); (void) listen(*p, 0.2); CHECK(listen(*p, 1.0).empty() && !p->isPlayPressed(), "and it stops");
    }
    // A song of a DAW, opened in the program and saved again, is the same song.
    for (int how : { 0, 1, 2, 3 }) for (bool manual : { false, true })
    {
        auto daw = make(juce::AudioProcessor::wrapperType_VST3); plain(*daw); daw->setPlayback(how); daw->setManualTempoEnabled(manual); daw->setManualTempoBpm(97.0);
        const auto song = songIn(*daw);
        auto alone = make(program); open(*alone, song); CHECK(alone->playsAlsoAlone() && alone->getManualTempoEnabled() && alone->getManualTempoBpm() == 97.0, "opened in the program");
        // Opening a song tidies a few things in it. So compare with what a DAW saves after opening the same song.
        auto other = make(juce::AudioProcessor::wrapperType_VST3); open(*other, song); const auto again = songIn(*alone), wanted = songIn(*other);
        CHECK(textIn(again) == textIn(wanted) && textIn(wanted).isNotEmpty(), "the program saves the same song as a DAW: " << how << manual);
        auto back = make(juce::AudioProcessor::wrapperType_VST3); open(*back, again); CHECK(back->getPlayback() == how && back->getManualTempoEnabled() == manual, "and back in the DAW");
    }
    // the plug-in is as it always was
    { auto p = make(juce::AudioProcessor::wrapperType_VST3); plain(*p); CHECK(!p->runsAlone() && !p->playsAlsoAlone() && !p->getManualTempoEnabled(), "a plug-in"); p->setPlayEnabled(true); CHECK(listen(*p, 1.0).empty(), "waits for its DAW"); }
    // HOLD A KEY works in the program, too, and switching it on and off does not stop what plays
    { auto p = make(program); plain(*p); p->pressPlay(); (void) listen(*p, 0.5); p->setPlayback(PnordeTransport::whileKeyIsDown); CHECK(p->playsWhileKeyIsDown() && listen(*p, 1.0).empty(), "waits for a key"); p->setPlayback(0); CHECK(!listen(*p, 1.0).empty(), "plays on"); }
}
// b: the window
static void itsWindow(const juce::File& pictures)
{
    auto p = make(program); auto e = windowOf(*p); pump(20);
    CHECK(e->withDawButton.getButtonText() == "SETUP" && e->manualTempoToggle.getButtonText() == "TEMPO" && e->manualTempoToggle.getToggleState() && e->manualTempoInput.isEnabled(), "its buttons");
    CHECK(e->midiOutputSelect.getItemText(0) == "NO PORT", "MIDI OUT: " << e->midiOutputSelect.getItemText(0));
    e->manualTempoToggle.setToggleState(false, juce::dontSendNotification); e->manualTempoToggle.onClick(); CHECK(e->manualTempoToggle.getToggleState(), "the tempo stays");
    int opened = 0; juce::String port = "?"; e->withDawButton.onClick(); CHECK(p->getPlayback() == PnordeTransport::alsoAlone, "SETUP is no switch");
    PnordeStandalone::openSetup = [&] { ++opened; }; PnordeStandalone::portChosen = [&](const juce::String& id) { port = id; };
    e->withDawButton.onClick(); CHECK(opened == 1, "SETUP opens"); e->midiOutputSelect.setSelectedId(1, juce::dontSendNotification); e->midiOutputSelect.onChange(); CHECK(port.isEmpty(), "your choice of MIDI OUT is kept");
    PnordeStandalone::openSetup = nullptr; PnordeStandalone::portChosen = nullptr;
    CHECK(e->playButton.getButtonText() == "PLAY" && !e->playButton.getTooltip().contains("DAW") && !e->withDawButton.getTooltip().contains("DAW"), "help"); e->playButton.onClick(); CHECK(e->playButton.getButtonText() == "PAUSE" && p->isPlayPressed(), "PLAY");
    e->holdKeyButton.onClick(); CHECK(p->savedPlayback() == PnordeTransport::whileKeyIsDown, "HOLD A KEY"); e->undoEdit(); CHECK(p->savedPlayback() == 0 && p->isPlayPressed(), "UNDO, and it plays on");
    if (pictures != juce::File()) picture(*e, pictures.getChildFile("program.png"));
    auto q = make(juce::AudioProcessor::wrapperType_Undefined); auto f = windowOf(*q); CHECK(f->withDawButton.getButtonText() == "WITH DAW" && f->midiOutputSelect.getItemText(0) == "HOST / DAW" && f->manualTempoToggle.getButtonText() == "MANUAL", "a plug-in has its own words");
    f->withDawButton.onClick(); CHECK(q->playsAlsoAlone(), "WITH DAW is a switch");
}
// c: the ports
static void thePorts()
{
    using S = PnordeStandalone; const auto port = [](const char* name) { return juce::MidiDeviceInfo(name, juce::String("id of ") + name); };
    CHECK(S::isCable("loopMIDI Port") && S::isCable("IAC Driver Bus 1") && S::isCable("Default App Loopback (A)") && !S::isCable("Launchkey MK3 49") && !S::isCable("Keystation 61"), "virtual cables");
    CHECK(S::firstPort({ port("loopMIDI Port"), port("Microsoft GS Wavetable Synth") }) == "id of Microsoft GS Wavetable Synth" && S::firstPort({ port("loopMIDI Port") }).isEmpty() && S::firstPort({}).isEmpty(), "the first port");
    juce::StringArray seen; CHECK(S::newKeyboards({ port("Launchkey"), port("loopMIDI Port") }, seen) == juce::StringArray("id of Launchkey") && seen.size() == 2, "a new keyboard, not the cable");
    CHECK(S::newKeyboards({ port("Launchkey"), port("loopMIDI Port") }, seen).isEmpty() && S::newKeyboards({ port("Launchkey"), port("Keystation") }, seen) == juce::StringArray("id of Keystation"), "only once: then it is your choice");
}
// d: About
static void about(const juce::File& pictures)
{
    auto p = make(juce::AudioProcessor::wrapperType_Undefined); auto e = windowOf(*p); e->showAbout(); pump(20);
    CHECK(e->popupOverlay != nullptr, "it opens"); if (e->popupOverlay == nullptr) return;
    juce::String all; int labels = 0; juce::Component* panel = nullptr;
    std::function<void(juce::Component&)> look = [&](juce::Component& c)
    {
        if (auto* t = dynamic_cast<juce::TextEditor*>(&c)) { all << t->getText() << "\n"; panel = c.getParentComponent(); return; }
        if (auto* l = dynamic_cast<juce::Label*>(&c))
        {
            ++labels; all << l->getText() << "\n"; juce::AttributedString words; words.append(l->getText(), l->getFont()); juce::TextLayout layout; const auto room = l->getBorderSize().subtractedFrom(l->getLocalBounds()); layout.createLayout(words, float(room.getWidth()));
            CHECK(layout.getHeight() <= float(room.getHeight()) + 1.0f, "cut off: " << l->getText().substring(0, 30) << " " << layout.getHeight() << " in " << room.getHeight());
        }
        for (auto* child : c.getChildren()) look(*child);
    };
    look(*e->popupOverlay);
    for (const char* need : { "1.0.0 beta", "NTERNS", "Altered Wave Studios", "2026", "GNU AGPL, version 3", "no warranty", "gnu.org/licenses/agpl-3.0", "github.com/alteredwavestudios/PNORDE" }) CHECK(all.contains(need), "missing: " << need);
    if (panel != nullptr && pictures != juce::File()) picture(*panel, pictures.getChildFile("about.png"));
}

// e: a DAW that does not tell the beat (LV2)
static void theBeatIsFound()
{
    // The same song with and without the beat: every message has to be the same, also after a jump and from the middle.
    struct Head final : juce::AudioPlayHead
    { bool tells = true; juce::int64 time = 0; double bpm = 120.0; juce::Optional<PositionInfo> getPosition() const override
      { PositionInfo i; i.setIsPlaying(true); i.setBpm(bpm); i.setTimeSignature(TimeSignature { 4, 4 }); i.setTimeInSamples(time); const double beat = double(time) / 48000.0 * (bpm / 60.0); i.setBarCount(juce::int64(beat / 4.0)); if (tells) i.setPpqPosition(beat); return i; } };
    for (double bpm : { 120.0, 97.0, 174.0 }) for (int block : { 64, 480, 1000 })
    {
        juce::StringArray heard[2];
        for (int which : { 0, 1 })
        {
            auto p = make(juce::AudioProcessor::wrapperType_LV2); plain(*p); p->setLaneLength(1, 7); Head head; head.tells = which == 0; head.bpm = bpm; p->setPlayHead(&head);
            juce::AudioBuffer<float> audio(2, block); juce::MidiBuffer midi;
            for (juce::int64 from : { juce::int64(0), juce::int64(48000 * 31), juce::int64(24000) })
                for (head.time = from; head.time < from + 48000 * 4; head.time += block)
                { midi.clear(); p->processBlock(audio, midi); for (const auto m : midi) heard[which].add(juce::String(head.time + m.samplePosition) + " " + juce::String::toHexString(m.data, m.numBytes)); }
            p->setPlayHead(nullptr);
        }
        CHECK(heard[0].size() > 100 && heard[0] == heard[1], bpm << " BPM, blocks of " << block << ": " << heard[0].size() << " / " << heard[1].size());
    }
    // The tempo changes at beat 32 from 90 to 140, and somebody presses play later. From the next bar on it fits, and it never goes back.
    const auto truth = [](double seconds) { const double change = 32.0 / 1.5; return seconds < change ? seconds * 1.5 : 32.0 + (seconds - change) * 140.0 / 60.0; };
    for (double from : { 0.0, 10.0, 21.0, 30.0, 47.3 }) for (int late : { 0, 1 }) for (int block : { 128, 512 })
    {
        PnordeBeatFinder finder; double before = -1.0; int backwards = 0, bars = 0; juce::int64 lastBar = -1, saysBar = -1; double worst = 0.0;
        for (juce::int64 t = juce::int64(from * 48000.0); t < juce::int64((from + 20.0) * 48000.0); t += block)
        {
            const double beat = truth(double(t) / 48000.0); const auto bar = juce::int64(beat / 4.0); const auto says = late != 0 && lastBar >= 0 ? lastBar : bar;
            if (saysBar >= 0 && says != saysBar) ++bars;
            saysBar = says; lastBar = bar;
            const double found = finder.find(t, true, says, true, double(t) / 48000.0 < 32.0 / 1.5 ? 90.0 : 140.0, 4, 4, 48000.0, block);
            if (found < before - 1.0e-9 && bars != 1) ++backwards;
            before = found; if (bars > 1) worst = juce::jmax(worst, std::abs(std::remainder(found - beat, 4.0)));
        }
        CHECK(backwards == 0 && bars > 5 && worst < 3.5 * block / 48000.0 * 2.4 + 0.021, "tempo change, from second " << from << ": " << worst << " beats off, " << backwards << " times back");
    }
    PnordeBeatFinder none; double beat = 0.0; for (int i = 0; i < 100; ++i) beat = none.find(0, false, 0, false, 120.0, 4, 4, 48000.0, 480);      // a DAW that says nothing at all
    CHECK(std::abs(beat - 99 * 0.02) < 1.0e-9, "it counts by itself: " << beat);
}

// f: whatever knob the DAW turns, the song remembers it
static void everyKnobIsSaved()
{
    for (int seed = 1; seed <= 30; ++seed)
    {
        auto p = make(juce::AudioProcessor::wrapperType_VST3); juce::Random dice(seed); std::map<juce::String, juce::String> before;
        for (auto* q : p->getParameters()) if (!q->getName(200).containsIgnoreCase("program") && dice.nextInt(3) == 0) q->setValueNotifyingHost(dice.nextFloat());
        for (auto* q : p->getParameters()) before[q->getName(200)] = q->getCurrentValueAsText();
        const int scale = p->getScale(); const auto song = songIn(*p); p = make(juce::AudioProcessor::wrapperType_VST3); open(*p, song);
        for (auto* q : p->getParameters())
        {
            const auto name = q->getName(200); if (name == "PNORDE Reset Trigger" || name.contains("Scale")) continue;      // the trigger only counts; the scale has several knobs, see below
            CHECK(before[name] == q->getCurrentValueAsText(), "seed " << seed << ", " << name << ": " << before[name] << " became " << q->getCurrentValueAsText());
        }
        CHECK(p->getScale() == PnordeTunings::replacementFor(scale), "seed " << seed << ", scale " << scale << " became " << p->getScale());
    }
}

// g: on Linux the song may come on another thread than the one that switches programs. Nothing may get mixed up.
static void aSongComesOnItsOwnThread()
{
    auto p = make(juce::AudioProcessor::wrapperType_VST3); const auto name = [](int song, int i) { return "SONG " + juce::String(song) + " PROGRAM " + juce::String(i + 1); };
    std::array<juce::MemoryBlock, 2> songs; for (int s = 0; s < 2; ++s) { for (int i = 0; i < 4; ++i) { p->selectProgram(i); p->setLaneName(0, name(s, i)); } p->selectProgram(0); songs[size_t(s)] = songIn(*p); }
    for (int round = 0; round < 200; ++round)
    {
        const int s = round & 1; std::atomic<bool> done { false }; std::thread daw([&] { open(*p, songs[size_t(s)]); done = true; });
        for (int k = round; !done; ++k) { p->selectProgram(k & 3); juce::Thread::sleep(k % 3 == 0 ? 1 : 0); }
        daw.join(); juce::String all; bool right = true;
        for (int i = 0; i < 4; ++i) { p->selectProgram(i); right = right && p->getLaneName(0) == name(s, i); all << p->getLaneName(0) << ", "; }
        CHECK(right, "round " << round << ", wanted song " << s << ": " << all);
    }
}

// h: Ableton Live takes no MIDI from an AU. PNORDE says so once, and what to do.
static void anAuInLive(const juce::File& pictures)
{
    using Type = juce::AudioProcessor; PolyrhythmMIDIEditor::liveForTests = true;
    for (auto type : { Type::wrapperType_VST3, Type::wrapperType_LV2, Type::wrapperType_Standalone }) { auto p = make(type); auto e = windowOf(*p); CHECK(!e->dawTakesNoMidi() && !e->noticeOpen(), "only the AU"); }
    PolyrhythmMIDIEditor::liveForTests = false; { auto p = make(Type::wrapperType_AudioUnit); auto e = windowOf(*p); CHECK(!e->dawTakesNoMidi() && !e->noticeOpen(), "an AU in another DAW"); }
    PolyrhythmMIDIEditor::liveForTests = true;
    { auto p = make(Type::wrapperType_AudioUnit); auto e = windowOf(*p); pump(20); CHECK(e->noticeOpen() && e->midiOutputSelect.getTooltip().contains("VST3"), "it says so");
      auto* card = dynamic_cast<PnordeNotice*>(e->notice.get()); CHECK(card != nullptr && !card->mustChoose(), "and you can close it"); if (pictures != juce::File()) picture(*e, pictures.getChildFile("au-in-live.png"));
      if (card != nullptr) card->finish(); pump(300); CHECK(!e->noticeOpen(), "closed"); }
    { auto p = make(Type::wrapperType_AudioUnit); auto e = windowOf(*p); CHECK(e->dawTakesNoMidi() && !e->noticeOpen(), "only once"); }
    PolyrhythmMIDIEditor::liveForTests = false;
}

int main(int count, char** words)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile settings(".settings"); PolyrhythmMIDIEditor::settingsFileForTests = settings.getFile();
    const auto rescued = juce::File::createTempFile("rescued"); PnordeSongRescue::folderForTests = rescued;
    juce::File pictures; for (int i = 1; i + 1 < count; ++i) if (juce::String(words[i]) == "--pictures") pictures = juce::File(juce::String(words[i + 1]));
    itPlaysAlone(); itsWindow(pictures); thePorts(); about(pictures); theBeatIsFound(); everyKnobIsSaved(); aSongComesOnItsOwnThread(); anAuInLive(pictures);
    rescued.deleteRecursively();
    if (failures == 0) std::cout << "PASS: v1.0.0 beta, the program and the About window\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
