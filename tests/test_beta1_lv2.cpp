// ============================================================================
// test_beta1_lv2.cpp - v1.0.0 beta: the finished LV2 plug-in plays the same as the finished VST3
// ============================================================================
// WHAT IT CHECKS
//   This program is a very small DAW. It opens the two real plug-ins that were just built, side by side, gives both the
//   same settings and the same clock, and compares every MIDI message. Then it saves the LV2, opens it again in a second
//   one, and listens once more.
// HOW TO USE IT
//   Build-And-Test.ps1 runs it. CMakeLists.txt tells it where the plug-ins are (PNORDE_BUILT). No window, no sound.
// BE CAREFUL
//   It does not contain PNORDE itself, only JUCE as a host. So a mistake in packing the plug-ins shows here, and nowhere else.
// ============================================================================
#include <JuceHeader.h>
#include <iostream>
#include <map>

static int failures = 0;
#define CHECK(c, m) do { if (!(c)) { ++failures; std::cout << "FAIL line " << __LINE__ << ": " #c "  " << m << "\n"; } } while (false)

namespace
{
using Plugin = std::unique_ptr<juce::AudioPluginInstance>;
constexpr double rate = 48000.0;
constexpr int size = 480;

// The clock of a DAW: 120 BPM, 4/4.
struct Clock final : juce::AudioPlayHead
{
    juce::int64 samples = 0; bool plays = false;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; const double beats = double(samples) / rate * 2.0;
        p.setIsPlaying(plays); p.setBpm(120.0); p.setTimeSignature(TimeSignature { 4, 4 }); p.setTimeInSamples(samples); p.setTimeInSeconds(double(samples) / rate);
        p.setPpqPosition(beats); p.setPpqPositionOfLastBarStart(std::floor(beats / 4.0) * 4.0); p.setBarCount(juce::int64(beats / 4.0));
        return p;
    }
};
juce::File built(const char* path) { return juce::File(PNORDE_BUILT).getChildFile(path); }
// Opens a plug-in file the way a DAW does.
Plugin open(juce::AudioPluginFormat& format, const juce::String& what)
{
    juce::OwnedArray<juce::PluginDescription> found; format.findAllTypesForFile(found, what);
    if (found.isEmpty()) return nullptr;
    juce::String error; auto plugin = format.createInstanceFromDescription(*found.getFirst(), rate, size, error);
    if (plugin == nullptr) std::cout << error << "\n";
    return plugin;
}
// Every DAW lets its plug-ins do their window work all the time. A knob that is turned arrives at a VST3 on this way, too.
void windowWork() { juce::MessageManager::getInstance()->runDispatchLoopUntil(60); }
// Every MIDI message of some seconds, as text: when, and which bytes.
juce::StringArray listen(juce::AudioPluginInstance& plugin, double seconds)
{
    Clock clock; plugin.setPlayHead(&clock); plugin.enableAllBuses(); plugin.setRateAndBufferSizeDetails(rate, size); plugin.prepareToPlay(rate, size);
    juce::StringArray all; juce::AudioBuffer<float> audio(juce::jmax(2, plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels()), size);
    // The DAW stands still for a moment first. An LV2 DAW opens the song anew when it prepares the plug-in, and PNORDE then
    // ends all notes that could still sound. That is right, and it is not a part of the song.
    for (int block = 0; block < 8; ++block) { juce::MidiBuffer midi; audio.clear(); plugin.processBlock(audio, midi); }
    clock.plays = true;
    for (int block = 0; block < int(seconds * rate / size); ++block)
    {
        juce::MidiBuffer midi; audio.clear(); plugin.processBlock(audio, midi);
        for (const auto m : midi) all.add(juce::String(clock.samples + m.samplePosition) + " " + juce::String::toHexString(m.data, m.numBytes));
        clock.samples += size;
    }
    plugin.releaseResources(); plugin.setPlayHead(nullptr);
    return all;
}
int notesIn(const juce::StringArray& messages) { int n = 0; for (const auto& m : messages) if (m.fromFirstOccurrenceOf(" ", false, false).startsWith("9")) ++n; return n; }
// The same knob in both plug-ins: found by its name, because the two formats may count differently.
void turn(juce::AudioPluginInstance& a, juce::AudioPluginInstance& b, int seed)
{
    std::map<juce::String, juce::AudioProcessorParameter*> other; for (auto* p : b.getParameters()) other[p->getName(200)] = p;
    juce::Random dice(seed); int turned = 0;
    for (auto* p : a.getParameters())
    {
        const auto name = p->getName(200); const auto found = other.find(name);
        if (found == other.end() || name.containsIgnoreCase("program") || name.containsIgnoreCase("bypass") || name.equalsIgnoreCase("PNORDE Play") || dice.nextInt(3) != 0) continue;
        const float value = p->isBoolean() ? float(dice.nextInt(2)) : dice.nextFloat();
        p->setValueNotifyingHost(value); found->second->setValueNotifyingHost(value); ++turned;
    }
    CHECK(turned > 20, "only " << turned << " knobs have the same name in both formats");
}
juce::String firstDifference(const juce::StringArray& a, const juce::StringArray& b)
{ for (int i = 0; i < juce::jmin(a.size(), b.size()); ++i) if (a[i] != b[i]) return "number " + juce::String(i) + ": " + a[i] + " / " + b[i]; return juce::String(a.size()) + " / " + juce::String(b.size()) + " messages"; }
}

int main()
{
    std::cout << std::unitbuf;                       // what is written is there, even if a plug-in crashes
    juce::ScopedJuceInitialiser_GUI gui;
    juce::VST3PluginFormat vst3; juce::LV2PluginFormat lv2;
    // Songs find an LV2 plug-in by its name, not by its file. The name must never change (CMakeLists.txt, LV2URI).
    juce::OwnedArray<juce::PluginDescription> found; lv2.findAllTypesForFile(found, built("LV2/PNORDE - Dream Sequencer.lv2").getFullPathName());
    const juce::String name = "https://github.com/alteredwavestudios/PNORDE";
    CHECK(found.size() == 1 && found[0]->fileOrIdentifier == name, "the name of the LV2 plug-in, found: " << found.size());
    auto a = open(vst3, built("VST3/PNORDE - Dream Sequencer.vst3").getFullPathName()), b = open(lv2, name), again = open(lv2, name);
    CHECK(a != nullptr && b != nullptr && again != nullptr, "both plug-ins open"); std::cout << "both plug-ins are open\n";
    if (failures > 0) return 1;
    CHECK(b->acceptsMidi() && b->producesMidi() && b->getName() == a->getName(), "what a DAW is told: " << b->getName());
    int notes = 0, loud = 0;
    for (int seed = 1; seed <= 60; ++seed)
    {
        turn(*a, *b, seed); windowWork(); (void) listen(*a, 0.1); (void) listen(*b, 0.1); windowWork();        // the first block brings the new values
        // An LV2 is saved and opened every time it gets ready (JUCE does that). The VST3 has to do the same here, to be fair:
        // opening a song tidies up, for example three scales that are chosen at once.
        { juce::MemoryBlock song; a->getStateInformation(song); a->setStateInformation(song.getData(), int(song.getSize())); windowWork(); (void) listen(*a, 0.1); windowWork(); }
        const auto one = listen(*a, 8.0), two = listen(*b, 8.0);
        CHECK(one == two, "song " << seed << ", " << firstDifference(one, two));
        notes += notesIn(two); loud += notesIn(two) > 4 ? 1 : 0;
        juce::MemoryBlock song; b->getStateInformation(song); CHECK(song.getSize() > 1000, "it saves");
        again->setStateInformation(song.getData(), int(song.getSize())); windowWork(); (void) listen(*again, 0.1); windowWork();
        const auto three = listen(*again, 8.0); CHECK(three == two, "saved and opened, song " << seed << ", " << firstDifference(two, three));
    }
    CHECK(loud > 10, "most of them can be heard: " << loud << " songs");          // (chance leaves many of them silent, with a mute or a long pause)
    std::cout << loud << " songs with " << notes << " notes compared\n";
    if (failures == 0) std::cout << "PASS: v1.0.0 beta, LV2 plays the same as VST3\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
