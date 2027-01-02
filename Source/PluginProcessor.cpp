// ============================================================================
// PluginProcessor.cpp - the MIDI engine
// ============================================================================
// WHAT IT DOES
//   The DAW calls processBlock() again and again, many times a second, and asks "which MIDI
//   notes happen in the next few milliseconds?". This file answers. It also stores every
//   value the user can edit, saves and loads projects, and switches Quick Programs.
//
//   HOW ONE BLOCK WORKS (processBlock, the longest function here)
//     1. read the host clock (tempo, position, playing or stopped)
//     2. every lane finds its own step: length, clock, swing, direction, rotation
//     3. SEQ decides whether a step plays, PROB rolls the dice
//     4. PITCH / CHORD decide what plays, STRUM decides when each note of a chord starts
//     5. note offs, glides, controllers and pitch bend are added at the exact sample
//     6. the finished list goes to the DAW (and to the external MIDI port, when one is chosen)
//
//   CHAPTERS, from top to bottom
//     external MIDI port - the constructor and the list of host parameters - small setters and
//     getters for the dials - my strums and song strums - lanes (length, clock, optional lanes) -
//     CHORD lane - STRUM lane - chord recording - processBlock - Quick Programs - saving and
//     loading - DRAG SEQUENCE (rendering without the DAW)
// WHO USES IT
//   the DAW, and PluginEditor.cpp, which only calls the public functions of PluginProcessor.h.
// HOW TO CHANGE IT
//   a new saved value needs four things: the variable in PluginProcessor.h, a getter and a
//   setter, one line in getStateInformation() and one in loadValidatedState(). A new
//   automatable control goes at the very END of createParameterLayout().
// BE CAREFUL
//   processBlock runs on the audio thread. In there: no files, no text building, no locks
//   that can wait, no new memory. Never reorder or rename a parameter: old songs find
//   their values by those names.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#include "PluginProcessor.h"
#include <charconv>
#include <string>
#include <chrono>
#include "PnordeProjectVersion.h"
#include "PnordeProgramPolling.h"
#include "PnordeStateLimits.h"
#include "PnordeSongGate.h"
#include <string>
#include "PnordeSafeCC.h"
#include "PnordeSafeAutomation.h"
#include "PnordeVisualOrder.h"
#include "PnordeFullLaneOrder.h"
#include "PnordeAftertouchGlide.h"
#include "PnordeTempoGlide.h"
#include "PnordeManualTempo.h"
#include "PnordeRetainedTransport.h"
#include "PnordeSwing.h"
#include "PnordeProgramLane.h"
#include "PnordeChordClock.h"
#include "PnordeProgramRequests.h"
#include "PnordeRelativePitch.h"
#include "PnordeLegacyTuning.h"
#include "PnordeProbability.h"
#include "PnordeTheory.h"
#include "PnordeSpelling.h"
#include "PluginEditor.h"
#include "PnordeShutdownTrace.h"
#if !JUCE_WINDOWS
 #include "PnordeCableUnix.h"
#endif

#include <cmath>
#include <memory>
#include <cstdint>
#include <atomic>
#include <limits>

// Fixed-capacity SPSC queue: processBlock never opens ports, locks, or sends to Windows.
// Short channel MIDI messages (notes, CC, pressure, pitch bend) only.
class PolyrhythmMIDIProcessor::ExternalMidiWorker : public juce::Thread
{
public:
    // v0.8.1: the thread starts only when the user picks an external MIDI port.
    // Most people send MIDI through the host (HOST / ABLETON), so most PNORDE
    // instances now run no extra thread at all and have nothing to stop on exit.
    ExternalMidiWorker() : juce::Thread("Pnorde MIDI Output") {}
    ~ExternalMidiWorker() override
    {
        signalThreadShouldExit(); notify(); stopThread(1500);
        // Close the port only after the thread has stopped using it.
        std::atomic_store(&port, std::shared_ptr<juce::MidiOutput>());
    }
    struct Event { double dueMs = 0; juce::uint8 data[3] {}; int size = 0; };
    static constexpr unsigned capacity = 8192;
    std::array<Event, capacity> events {};
    std::atomic<unsigned> read { 0 }, write { 0 };
    std::shared_ptr<juce::MidiOutput> port;
    // Publish only an atomic flag to processBlock; atomic_load(shared_ptr)
    // may use an internal lock and must stay on the worker/UI threads.
    std::atomic<bool> outputReady { false };
    std::atomic<unsigned> droppedEvents { 0 };

    void setPort(std::shared_ptr<juce::MidiOutput> next)
    {
        const bool ready = (next != nullptr);
        if (ready && !isThreadRunning()) startThread();
        std::atomic_store(&port, std::move(next));
        outputReady.store(ready, std::memory_order_release);
        // Flush pending messages so events from the old port don't leak to the new one.
        // The worker owns the read index; it notices the generation change.
        generation.fetch_add(1, std::memory_order_release);
        notify();
    }
    bool active() const noexcept { return outputReady.load(std::memory_order_acquire); }
    // Audio thread: a message that has to go out at dueMs. Takes no lock and no memory.
    void enqueue(const juce::MidiMessage& msg, double dueMs)
    {
        if (msg.getRawDataSize() < 1 || msg.getRawDataSize() > 3) return;
        const auto w = write.load(std::memory_order_relaxed);
        const auto next = (w + 1) % capacity;
        const auto r = read.load(std::memory_order_acquire);
        if (next == r)
        {
            droppedEvents.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        const bool wasEmpty = (w == r);
        auto& e = events[w];
        e.dueMs = dueMs; e.size = msg.getRawDataSize();
        for (int i = 0; i < e.size; ++i) e.data[i] = msg.getRawData()[i];
        write.store(next, std::memory_order_release);
        // Notify only when transitioning from empty to nonempty. While the
        // queue contains events the worker polls their due timestamps itself.
        if (wasEmpty) notify();
    }
    // The thread that sends the messages of the queue at the right moment.
    void run() override
    {
        unsigned currentGeneration = generation.load();
        while (!threadShouldExit())
        {
            const auto gen = generation.load(std::memory_order_acquire);
            if (gen != currentGeneration)
            {
                read.store(write.load(std::memory_order_acquire), std::memory_order_release);
                currentGeneration = gen;
            }
            const auto r = read.load(std::memory_order_relaxed);
            if (r == write.load(std::memory_order_acquire)) { wait(50); continue; }
            const auto e = events[r];
            const double remaining = e.dueMs - juce::Time::getMillisecondCounterHiRes();
            if (remaining > 1.5) { wait(juce::jlimit(1, 5, int(remaining))); continue; }
            if (auto output = std::atomic_load(&port))
                output->sendMessageNow(juce::MidiMessage(e.data, e.size));
            read.store((r + 1) % capacity, std::memory_order_release);
        }
    }
private:
    std::atomic<unsigned> generation { 0 };
};

// Logs "plug-in file loaded/unloaded" to %TEMP%\PNORDE_shutdown.log.
static PnordeShutdownTrace::ModuleMarker pnordeModuleMarker;

// ---- EXTERNAL MIDI PORT -----------------------------------------------------
// Optional: PNORDE can also send its notes straight to a MIDI port of the computer.
// The ports the user can choose from.
juce::Array<juce::MidiDeviceInfo> PolyrhythmMIDIProcessor::getAvailableMidiOutputs() const
{
    return juce::MidiOutput::getAvailableDevices();
}
// The port in use ("" = none, notes only go to the DAW).
juce::String PolyrhythmMIDIProcessor::getMidiOutputIdentifier() const
{
    if (getCablePasses() == PnordeCable::everything && PnordeCable::isOn()) return PnordeCable::portName();
    return selectedMidiOutputId;
}
// Open a port. Returns "" when it worked, otherwise a sentence for the user.
juce::String PolyrhythmMIDIProcessor::setMidiOutputIdentifier(const juce::String& id)
{
    // The PNORDE MIDI CABLE is no port of somebody else: everything is ticked, that is all.
    if (id == PnordeCable::portName()) { selectedMidiOutputId.clear(); externalMidiWorker->setPort({}); setCablePasses(PnordeCable::everything); return {}; }
    if (getCablePasses() == PnordeCable::everything) setCablePasses(0);
    if (id.isEmpty())
    {
        selectedMidiOutputId.clear();
        externalMidiWorker->setPort({});
        return {};
    }
    auto device = juce::MidiOutput::openDevice(id); // call from UI/message thread ONLY
    if (!device) return "Could not open MIDI output. Is the port connected or in use?";
    selectedMidiOutputId = id;
    externalMidiWorker->setPort(std::shared_ptr<juce::MidiOutput>(std::move(device)));
    return {};
}
// Is a port open right now?
bool PolyrhythmMIDIProcessor::isExternalMidiOutputActive() const noexcept
{
    return externalMidiWorker != nullptr && externalMidiWorker->active();
}
// How many messages did not fit into the queue of the port (0 = all is well).
unsigned PolyrhythmMIDIProcessor::getExternalMidiDroppedEvents() const noexcept
{
    return externalMidiWorker != nullptr
        ? externalMidiWorker->droppedEvents.load(std::memory_order_relaxed) : 0u;
}
// ---- PNORDE MIDI CABLE ----------------------------------------------------------------
// MACRO lanes, notes and the rest through a MIDI port of our own (PnordeCable.h). Nothing of it exists before somebody needs it.
// Take a place in the hub. Called when a lane is switched on, when you tick something, and when a song opens.
void PolyrhythmMIDIProcessor::joinCable()
{
    if (renderTwin || cableLine.load() != nullptr) return;      // a copy for DRAG must not move your knobs
    bool needed = cablePasses.load() != 0;
    for (auto& h : onCable) needed = needed || h.load();
    if (!needed) return;
    PolyrhythmMIDIEditor::readCableSwitch();                // a song can open without a window
    const juce::ScopedLock lock(cableLock);
    cableHub = PnordeCable::Hub::get();
    if (cablePortName.isNotEmpty()) cableHub->setCable(cablePortName);
    auto* line = cableHub->join(cableChannel.load(), cablePicked.load());
    if (line == nullptr) return;
    cableChannel.store(line->channel());
    line->setBusy(cablePasses.load() != 0);
    cableLine.store(line, std::memory_order_release);
}
// The switch is on: then the port is there, even before a lane uses it, so you can choose it in your DAW. Called by the window,
// never when a DAW only looks at its plug-ins. This PNORDE gets no channel yet.
void PolyrhythmMIDIProcessor::keepCableReady()
{
    if (renderTwin || !PnordeCable::isOn()) return;
    const juce::ScopedLock lock(cableLock);
    if (cableHub != nullptr) return;
    cableHub = PnordeCable::Hub::get();
    if (cablePortName.isNotEmpty()) cableHub->setCable(cablePortName);
}
// SYNTH or PNORDE MIDI CABLE for one MACRO lane.
void PolyrhythmMIDIProcessor::setOnCable(int slot, bool on)
{
    if (slot < 0 || slot >= optionalCount || isOnCable(slot) == on) return;
    if (learnSlot() == slot) stopLearn();
    onCable[static_cast<size_t>(slot)].store(on, std::memory_order_relaxed);
    if (on) joinCable();
}
// What goes through the cable besides the MACRO lanes (PnordeCable::Passes). It goes there and not to the DAW.
void PolyrhythmMIDIProcessor::setCablePasses(int what)
{
    cablePasses.store(what & PnordeCable::everything);
    joinCable();
    if (auto* line = cableLine.load(); line != nullptr) line->setBusy(getCablePasses() != 0);
}
// The channel of this PNORDE.
int PolyrhythmMIDIProcessor::getCableChannel() const noexcept { return cableChannel.load(); }
// You choose it, and it stays. 0 = PNORDE takes the next free one.
void PolyrhythmMIDIProcessor::setCableChannel(int channel)
{
    const juce::ScopedLock lock(cableLock);
    cablePicked.store(channel > 0);
    auto* line = cableLine.load();
    if (channel > 0) cableChannel.store(juce::jlimit(1, PnordeCable::channels, channel));
    if (line == nullptr) { if (channel <= 0) cableChannel.store(0); return; }
    cableHub->setChannel(line, channel > 0 ? channel : cableHub->nextFree(line));
    cableChannel.store(line->channel());
}
// How many other PNORDEs are on it.
int PolyrhythmMIDIProcessor::othersOnCableChannel(int channel) const
{
    const juce::ScopedLock lock(cableLock);
    return cableHub != nullptr ? cableHub->othersOn(channel, cableLine.load()) : 0;
}
// What became of the port.
int PolyrhythmMIDIProcessor::getCableAnswer() const
{
    const juce::ScopedLock lock(cableLock);
    return cableHub != nullptr ? cableHub->answer() : static_cast<int>(PnordeCable::opening);
}
// PNORDE's own port, or a MIDI cable such as loopMIDI. For all PNORDEs of the DAW.
void PolyrhythmMIDIProcessor::setCablePort(const juce::String& name)
{
    const juce::ScopedLock lock(cableLock);
    cablePortName = name;
    if (cableHub != nullptr) cableHub->setCable(name);
}
juce::String PolyrhythmMIDIProcessor::getCablePort() const
{
    const juce::ScopedLock lock(cableLock);
    return cableHub != nullptr ? cableHub->getCable() : cablePortName;
}
// The slot that learns through PNORDE MIDI CABLE, or -1.
int PolyrhythmMIDIProcessor::cableLearnSlot() const
{
    const int slot = cableLearns.load();
    if (slot < 0) return -1;
    const juce::ScopedLock lock(cableLock);
    return cableHub != nullptr && cableHub->isLearning(cableLine.load()) ? slot : -1;
}
// LEARN: the controller of this lane wiggles once, and everything else is silent for that moment.
void PolyrhythmMIDIProcessor::sendLearn(int slot)
{
    if (slot < 0 || slot >= optionalCount) return;
    stopLearn();
    if (!isOnCable(slot)) { learnWanted.store(slot, std::memory_order_release); return; }
    const juce::ScopedLock lock(cableLock);
    if (cableHub == nullptr) return;
    const int row = baseLanes + slot;
    cableHub->startLearning(cableLine.load(), getCustomCCNumber(slot), juce::roundToInt(getLaneValue(row, getLaneStartStep(row)) * 1.27f));
    cableLearns.store(slot);
}
// The wiggle ends now.
void PolyrhythmMIDIProcessor::stopLearn()
{
    learnWanted.store(PnordeLearn::stopIt, std::memory_order_release);
    cableLearns.store(-1);
    const juce::ScopedLock lock(cableLock);
    if (cableHub != nullptr) cableHub->stopLearning(cableLine.load());
}
// The plugin is being removed: stop the timer and the MIDI thread first, then let go of everything.
PolyrhythmMIDIProcessor::~PolyrhythmMIDIProcessor()
{
    if (!renderTwin) PnordeShutdownTrace::note("processor: deleting");
    // v0.9.7: give this PNORDE's THIS SONG pattern slots back.
    for (int i = 0; i < PnordeStrum::songCount; ++i)
        if (PnordeStrum::songOwners().owns(i, songOwnerId()))
        {
            PnordeStrum::songBank().clear(i);
            PnordeStrum::songOwners().release(i, songOwnerId());
        }
    externalMidiWorker.reset();   // stop the MIDI thread (if it ever started) first
    if (cableHub != nullptr) { cableHub->leave(cableLine.exchange(nullptr)); cableHub.reset(); }      // the last PNORDE takes the PNORDE MIDI CABLE port away
    if (!renderTwin) PnordeShutdownTrace::note("processor: MIDI output closed");
}

PolyrhythmMIDIProcessor::PolyrhythmMIDIProcessor()
    : AudioProcessor(
        BusesProperties()
            .withOutput(
                "Output",
                juce::AudioChannelSet::stereo(),
                true)),
      parameters(
          *this,
          nullptr,
          "PARAMETERS",
          createParameterLayout())
{
    externalMidiWorker = std::make_unique<ExternalMidiWorker>();
    loadMyStrumLibrary();   // v0.9.4 MY PATTERNS
    for (int i = 0; i < optionalCount; ++i)
    {
        customCCNumbers[i].store(PnordeSafeCC::first + (i % 8));
        laneTypes[i].store(static_cast<int>(PnordeLane::defaultType(i + baseLanes)));
        displayOrder[i].store(i + baseLanes, std::memory_order_relaxed);
    }
    for (int i=0; i<visualLaneCount; ++i)
        allVisualOrder[static_cast<size_t>(i)].store(i, std::memory_order_relaxed);
    lastOptionalType.fill(-1);
    dedicatedTargetStep.fill(-1); dedicatedController.fill(-1);
    lastCCSent.fill(-1); lastCCStep.fill(-1); lastCCNumber.fill(-1);
    lastCCEmitPpq.fill(-1.0e12);
    // New or legacy projects: an unset probability is ALWAYS 100%, never 0.
    for (auto& row : cellProbabilities)
        for (auto& cell : row) cell.store(100, std::memory_order_relaxed);
    probabilityLastTick.fill(std::numeric_limits<std::int64_t>::min());
    probabilityHeldStep.fill(0);
    for (auto& step : pattern)
        step.store(false, std::memory_order_relaxed);
    for (auto& enabled : pitchCellsEnabled)
        enabled.store(true, std::memory_order_relaxed);
    for (auto& count : chordCounts) count.store(0, std::memory_order_relaxed);
    for (auto& row : chordNotes)
        for (auto& pitch : row) pitch.store(-1, std::memory_order_relaxed);
    for (auto& pitch : capturedChordVelocities) pitch.store(0, std::memory_order_relaxed);
    capturedChordCount.store(0, std::memory_order_relaxed);
    for (auto& glide : aftertouchGlide)
        glide.store(0, std::memory_order_relaxed);
    for (auto& row : optionalGlides)
        for (auto& glide : row) glide.store(0, std::memory_order_relaxed);

    for (int row = 0; row < laneCount; ++row)
    {
        laneRotations[row].store(0, std::memory_order_relaxed);
        laneLengths[row].store(row == 0 ? 16 : row == 1 ? 7 : row == 2 ? 5 : row == 3 ? 3 : 16);
        laneDivisions[row].store(2);
        laneTimings[row].store(0);
        laneCurrentSteps[row].store(-1);
        laneStartSteps[row].store(0, std::memory_order_relaxed);
        for (int i = 0; i < maxSteps; ++i)
            laneValues[row][i].store(row == channelLane || row == 1 || row == 4 || row == 5 || row == 6 || row >= 7 ? (getOptionalLaneType(row) == 4 ? 64 : 0) : row == 2 ? 70 : row == 3 ? 50 : 80);
    }

    for (int row = 0; row < laneCount; ++row)
    {
        const auto suffix = juce::String(row);
        hostedDivisions[row] = parameters.getRawParameterValue("pn_lane_div_" + suffix);
        hostedTimings[row] = parameters.getRawParameterValue("pn_lane_timing_" + suffix);
        hostedDirections[row] = parameters.getRawParameterValue("pn_lane_direction_" + suffix);
        hostedRandomDirections[row] = parameters.getRawParameterValue("pn_lane_random_" + suffix);
        hostedSwings[row] = parameters.getRawParameterValue("pn_lane_swing_" + suffix);
        laneResetParameters[row] = parameters.getRawParameterValue("pn_lane_restart_" + suffix);
        previousLaneResetCounters[row] = getLaneResetCounter(row);
        publishedLanePhaseOrigins[row].store(0.0, std::memory_order_relaxed);
    }
    for (int row = 0; row < muteRows; ++row)               // v0.25.0
        hostedMutes[static_cast<size_t>(row)] = parameters.getRawParameterValue("pn_lane_mute_" + juce::String(row));
    mutateLock = parameters.getRawParameterValue("pn_mutate_lock");
    for (int target = 0; target < PnordeMutate::targetCount; ++target) playAsWritten(target);
    previousResetCounter = getResetCounter();
    // Restore the familiar original 16-step pattern.
    for (int i = 0; i < 16; i += 2)
        pattern[static_cast<size_t>(i)].store(
            true, std::memory_order_relaxed);
    captureCurrentProgram(factoryProgram);
    // A small experimental responsiveness change for v0.6.26: check for
    // PROGRAM-lane/host automation requests twice as often as before.
    // This is a JUCE MESSAGE-THREAD timer, not an audio-thread scheduler:
    // a busy message thread may still delay the callback, and loading an
    // entire program still happens here rather than sample-accurately.
    // Do NOT increase the GUI/HPPD frame rate or the rate of CC output.
    startTimerHz(PnordeProgramPolling::rateHz);
}

// ---- HOST PARAMETERS --------------------------------------------------------
// Everything the DAW can automate.
// One line per parameter: its id (stored in songs, never change it), its name, its range, its default.
// NEW ONES GO AT THE VERY END. The DAW remembers automation by position.
juce::AudioProcessorValueTreeState::ParameterLayout
PolyrhythmMIDIProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    // Stable host-visible identifiers; used by Ableton automation. Editor code
    // reads their atomic values; no listener/heap allocation in processBlock.
    const auto addInt = [&layout](const char* id, const char* name,
                                  int low, int high, int initial)
    {
        layout.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID { id, 1 }, name, low, high, initial));
    };
    addInt("pn_clock", "Global Clock", 0, 4, 2);
    addInt("pn_channel", "Default MIDI Channel", 1, 16, 1);
    addInt("pn_bend", "Pitch Bend Range", 0, 3, 2);
    addInt("pn_darkness", "Dark Mode Amount", 0, 75, 0);
    addInt("pn_theme", "Colour Theme", 0, 7, 0);
    addInt("pn_key", "Key", 0, 11, 0);
    addInt("pn_scale", "Scale", 0, 13, PnordeProjectVersion::newInstanceMajorScale);
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "pn_animations", 1 }, "Lighting Animations", true));
    // Append, NEVER insert, host-visible parameters: protects older automation indices.
    addInt("pn_octave", "Global Octave", -2, 2, 0);
    // New host IDs appended so old pn_scale automation stays normalized correctly.
    addInt("pn_scale_ex", "Extended Scale", 0, 20, 0);
    addInt("pn_manual_mode", "Manual Tempo On", 0, 1, 0);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "pn_manual_bpm", 1 }, "Manual Tempo BPM",
        juce::NormalisableRange<float>(20.0f, 300.0f, 0.1f), 120.0f));
    // Append new parameter: do NOT change legacy pn_scale / pn_scale_ex
    // normalised ranges or old Ableton automation would be reinterpreted.
    addInt("pn_scale_edo", "Scale (reserved)", 0, PnordeTunings::reservedCount, 0);   // v0.10.0: any value = FREE; ID and range stay for old automation
    // Append-only IDs: do not renumber older Live automation parameters.
    addInt("pn_micro_mode", "Microtonal Output Mode", 0, 2, 0);
    addInt("pn_poly_pressure", "Experimental Poly Aftertouch", 0, 1, 0);
    // Append-only automation IDs. Keep old pn_octave (-2..2) normalisation.
    addInt("pn_octave_v2", "Global Octave Expanded", -3, 3, 0);
    addInt("pn_octave_v2_active", "Expanded Octave Active", 0, 1, 0);
    addInt("pn_play_enabled", "PNORDE Play", 0, 1, 1);
    addInt("pn_reset_counter", "PNORDE Reset Trigger", 0, 127, 0);
    for (int row=0; row<laneCount; ++row)
    {
        addInt(("pn_lane_div_"+std::to_string(row)).c_str(),
               ("Lane "+std::to_string(row+1)+" Clock Division").c_str(),0,10,2);
        addInt(("pn_lane_timing_"+std::to_string(row)).c_str(),
               ("Lane "+std::to_string(row+1)+" Timing").c_str(),0,2,0);
        addInt(("pn_lane_direction_"+std::to_string(row)).c_str(),
               ("Lane "+std::to_string(row+1)+" Direction").c_str(),0,2,0);
    }
    // v0.6.1: append at the end to preserve the index/order of all v0.6.0 automation.
    addInt("pn_vibes_bleed", "HPPD Main-Area Bleed", 0, 50, 25);
    for (int row = 0; row < laneCount; ++row)
        addInt(("pn_lane_restart_" + std::to_string(row)).c_str(),
               ("Restart Lane " + std::to_string(row + 1) + " Trigger").c_str(),
               0, 127, 0);
    // v0.6.7 append-only automation ID: never reorder earlier parameters.
    addInt("pn_hppd_fps", "HPPD Frames Per Second", 1, 60, 12);
    // v0.6.9: extension slot 0=legacy colour, 1..4=new appended themes.
    // Never change pn_theme's original 0..7 normalised range.
    addInt("pn_theme_extension", "Colour Theme Extension", 0, 4, 0);
    addInt("pn_hypnosis", "HPPD Glow Strength", 0, 100, 100);
    // Append only: existing pn_lane_direction_0..20 IDs keep their values/indices.
    addInt("pn_global_reverse", "Global Reverse", 0, 1, 0);
    // v0.6.15: append-only. MIDI mapping/Live Configure -> 0..3.
    addInt("pn_program_slot", "PNORDE Quick Program", 0, 3, 0);
    // v0.6.22: append AFTER existing parameters so Ableton automation IDs
    // remain byte-for-byte compatible. Swing is per lane, per Quick Program.
    for (int row = 0; row < laneCount; ++row)
        addInt(("pn_lane_swing_" + std::to_string(row)).c_str(),
               ("Lane " + std::to_string(row + 1) + " Swing %").c_str(),
               PnordeSwing::straight, PnordeSwing::maximum, PnordeSwing::straight);
    // APPEND these IDs ONLY after the older parameters. Increasing the range
    // of pn_lane_direction_* from 0..2 to 0..3 would CHANGE the meaning of
    // existing normalised Ableton automation: do not do that.
    // Instead, each new 0/1 switch overrides its lane's old direction with
    // RANDOM when ON, and returns to FWD/REV/PING when OFF.
    for (int row = 0; row < laneCount; ++row)
        addInt(("pn_lane_random_" + std::to_string(row)).c_str(),
               ("Lane " + std::to_string(row + 1) + " Random Direction").c_str(),
               0, 1, 0);
    // v0.7.7: APPEND-ONLY cyber theme slot. 0 = use pn_theme/extension,
    // 1..4 = themes 12..15. Widening pn_theme_extension instead would
    // reinterpret existing normalised Ableton automation, so don't.
    addInt("pn_theme_cyber", "Colour Theme Cyber", 0, 4, 0);
    // v0.9.3: APPEND-ONLY scale catalogue (jazz scales, maqam / makam tunings).
    // 0 = use pn_scale / pn_scale_ex / pn_scale_edo as before.
    addInt("pn_scale_cat", "Scale Catalogue", 0, PnordeTunings::catalogueParamCount, 0);   // never widen
    // v0.9.4: APPEND-ONLY; v0.10.0: every value is reserved (= FREE).
    addInt("pn_scale_cat2", "Scale (reserved 2)", 0, PnordeTunings::catalogue2Count, 0);
    // v0.9.4: APPEND-ONLY OUTPUT + EXPRESS (footer; generators may set them).
    addInt("pn_out_mode", "Output Mode", 0, PnordeTuningOutput::modeCount - 1, 0);
    addInt("pn_mpe_members", "MPE Channels", 1, 15, 15);
    addInt("pn_ex_depth", "Express Depth", 0, 100, 0);
    addInt("pn_ex_spread", "Express Spread", 0, 100, 50);
    addInt("pn_ex_motion", "Express Motion", 0, PnordeTuningOutput::firstMotions - 1, 0);   // never widen, see pn_ex_more
    addInt("pn_ex_rate", "Express Rate", 0, PnordeTuningOutput::rateCount - 1, 2);
    addInt("pn_ex_detune", "Express Detune", 0, 50, 0);
    addInt("pn_ex_timbre", "Express Timbre", 0, 100, 0);
    // v0.13.0: APPEND-ONLY, more EXPRESS.
    // More motions: 0 = "Express Motion" counts, 1 = FADE, 2 = RIPPLE ... (numbers without a motion count as 0).
    addInt("pn_ex_more", "Express More Motions", 0, 15, 0);
    addInt("pn_ex_restart", "Express Restart", 0, 1, 0);
    addInt("pn_ex_cc", "Express Also Moves CC", 0, 127, 0);   // 0 = no controller
    // v0.25.0: APPEND-ONLY MUTE, one switch for every lane: 0..20 as above, 21 = PROGRAM, 22 = CHORD.
    static constexpr const char* fixedLanes[] { "SEQ", "PITCH", "VELOCITY", "GATE LENGTH", "OCTAVE", "SLIDE", "AFTERTOUCH" };
    for (int row = 0; row < muteRows; ++row)
        addInt(("pn_lane_mute_" + std::to_string(row)).c_str(),
               ("Mute " + (row < baseLanes ? std::string(fixedLanes[row]) : row == programRow ? std::string("PROGRAM") : row == chordRow ? std::string("CHORD")
                          : "Lane " + std::to_string(row + 1))).c_str(), 0, 1, 0);
    addInt("pn_mutate_lock", "Mutate Lock", 0, 1, 0);         // v0.25.0: APPEND-ONLY
    return layout;
}

namespace
{
// JUCE APVTS saves parameter values in child ValueTrees identified by `id`
// (typically <PARAM id="..." value="..."/>), not as root properties.
// Keep compatibility with older/root-property representations as well.
juce::ValueTree pnordeFindSavedParameter(const juce::ValueTree& tree,
                                         const juce::String& parameterId)
{
    for (int i = 0; i < tree.getNumChildren(); ++i)
    {
        auto child = tree.getChild(i);
        if (child.getProperty("id").toString() == parameterId)
            return child;
    }
    return {};
}

// Does this saved song contain the parameter? (Old songs do not know newer ones.)
bool pnordeSavedParameterExists(const juce::ValueTree& tree,
                                const juce::String& parameterId)
{
    return tree.hasProperty(juce::Identifier(parameterId)) ||
           pnordeFindSavedParameter(tree, parameterId).isValid();
}

// Preserve a live host parameter when loading a musical program. Copy its
// actual APVTS child value; adding a same-named root property alone has no
// effect on the plug-in parameter and previously caused selection snap-back.
void pnordeKeepLiveParameter(juce::ValueTree& scene,
                             const juce::ValueTree& live,
                             const juce::String& parameterId)
{
    const auto liveChild = pnordeFindSavedParameter(live, parameterId);
    if (liveChild.isValid())
    {
        auto sceneChild = pnordeFindSavedParameter(scene, parameterId);
        if (sceneChild.isValid())
            sceneChild.copyPropertiesFrom(liveChild, nullptr);
        else
            scene.addChild(liveChild.createCopy(), -1, nullptr);
    }
    const auto property = juce::Identifier(parameterId);
    if (live.hasProperty(property))
        scene.setProperty(property, live.getProperty(property), nullptr);
}

// Change a host parameter so that the DAW sees it and can record it.
void pnordeSetAutomatable(juce::AudioProcessorValueTreeState& tree,
                         const char* id, int value)
{
    if (auto* parameter = tree.getParameter(id))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(
            static_cast<float>(value)));
}
}

// ---- GLOBAL SETTINGS --------------------------------------------------------
// What the dials of the header, the footer and the SETTINGS window change.
// All of them are host parameters: the setter tells the DAW, the DAW tells everybody else.
// DARKNESS: dims the theme, 0 = as designed.
void PolyrhythmMIDIProcessor::setDarknessPercent(int v) noexcept
{ pnordeSetAutomatable(parameters, "pn_darkness", PnordeLimits::darkness.keep(v)); }
// Lights and moving parts of the window, on or off.
void PolyrhythmMIDIProcessor::setAnimationsEnabled(bool b) noexcept
{ pnordeSetAutomatable(parameters, "pn_animations", b ? 1 : 0); }
// The MIDI channel for all notes, unless a MIDI CHANNEL lane says otherwise.
void PolyrhythmMIDIProcessor::setDefaultMidiChannel(int v) noexcept
{ pnordeSetAutomatable(parameters, "pn_channel", PnordeLimits::channel.keep(v)); }
// The OCTAVE dial: moves the melody by whole octaves (a chord only when its MOVE switch is on).
void PolyrhythmMIDIProcessor::setGlobalOctave(int v) noexcept
{
    pnordeSetAutomatable(parameters, "pn_octave_v2", PnordeLimits::octave.keep(v));
    pnordeSetAutomatable(parameters, "pn_octave_v2_active", 1);
}
// The CLOCK dial: all lanes together from 1/4 speed to 4x.
void PolyrhythmMIDIProcessor::setGlobalClockIndex(int v) noexcept
{ pnordeSetAutomatable(parameters, "pn_clock", PnordeLimits::clock.keep(v)); }
// How many semitones a full pitch bend means. The synth must use the same number.
void PolyrhythmMIDIProcessor::setBendRangeIndex(int v) noexcept
{ pnordeSetAutomatable(parameters, "pn_bend", PnordeLimits::bendRange.keep(v)); }
// The colour theme (a position in themes[] of PluginEditor.cpp).
void PolyrhythmMIDIProcessor::setThemeIndex(int v) noexcept
{
    v = PnordeLimits::theme.keep(v);
    // Both IDs remain appended/unchanged so existing Ableton automation IDs
    // and old saved theme selections are not reinterpreted.
    if (v >= 12)
    {
        pnordeSetAutomatable(parameters, "pn_theme_cyber", v - 11);
        return;
    }
    pnordeSetAutomatable(parameters, "pn_theme_cyber", 0);
    if (v >= 8)
        pnordeSetAutomatable(parameters, "pn_theme_extension", v - 7);
    else
    {
        pnordeSetAutomatable(parameters, "pn_theme_extension", 0);
        pnordeSetAutomatable(parameters, "pn_theme", v);
    }
}
// HPPD: how strongly the picture glows.
void PolyrhythmMIDIProcessor::setHypnosis(int n) noexcept
{ pnordeSetAutomatable(parameters, "pn_hypnosis", PnordeLimits::percent.keep(n)); }
// KEY dial, 0 = C ... 11 = B.
void PolyrhythmMIDIProcessor::setKey(int v) noexcept
{ pnordeSetAutomatable(parameters, "pn_key", PnordeLimits::key.keep(v)); }
// SCALE dial. Old scale numbers that no longer exist are translated first.
void PolyrhythmMIDIProcessor::setScale(int v) noexcept
{
    v = PnordeTunings::effective(juce::jlimit(0, PnordeScales::count - 1, v));
    if (PnordeTunings::isCatalogue(v))
    {
        pnordeSetAutomatable(parameters, "pn_scale_edo", 0);
        pnordeSetAutomatable(parameters, "pn_scale_ex", 0);
        pnordeSetAutomatable(parameters, "pn_scale", 0);
        const bool second = v >= PnordeTunings::catalogue2First;
        pnordeSetAutomatable(parameters, "pn_scale_cat", second ? 0 : v - (PnordeTunings::catalogueFirst - 1));
        pnordeSetAutomatable(parameters, "pn_scale_cat2", second ? v - (PnordeTunings::catalogue2First - 1) : 0);
        return;
    }
    pnordeSetAutomatable(parameters, "pn_scale_cat", 0);
    pnordeSetAutomatable(parameters, "pn_scale_cat2", 0);
    pnordeSetAutomatable(parameters, "pn_scale_edo", 0);
    if (v < PnordeScales::legacyCount)
    {
        pnordeSetAutomatable(parameters, "pn_scale_ex", 0);
        pnordeSetAutomatable(parameters, "pn_scale", v);
    }
    else
    {
        pnordeSetAutomatable(parameters, "pn_scale", 0);
        pnordeSetAutomatable(parameters, "pn_scale_ex", v - (PnordeScales::legacyCount - 1));
    }
}

// ---- OUTPUT AND EXPRESSION --------------------------------------------------
// How notes leave PNORDE: normal, MPE or tuned keys (PnordeTuningOutput.h).
// The OUT menu.
void PolyrhythmMIDIProcessor::setOutputMode(int mode) noexcept
{
    pnordeSetAutomatable(parameters, "pn_out_mode", juce::jlimit(0, PnordeTuningOutput::modeCount - 1, mode));
    // The v0.8 experimental MPE switch is folded into OUTPUT.
    pnordeSetAutomatable(parameters, "pn_micro_mode", 0);
}
// MPE: how many channels notes may spread over.
void PolyrhythmMIDIProcessor::setMpeMembers(int members) noexcept
{ pnordeSetAutomatable(parameters, "pn_mpe_members", juce::jlimit(1, 15, members)); }
static const char* const pnordeExpressIds[] { "pn_ex_depth", "pn_ex_spread", "pn_ex_motion", "pn_ex_rate", "pn_ex_detune", "pn_ex_timbre", "pn_ex_restart", "pn_ex_cc" };
// One control of the EXPRESS window (depth, spread, motion, rate, detune, timbre, restart, controller).
int PolyrhythmMIDIProcessor::getExpressValue(int field) const noexcept
{
    if (field < 0 || field >= exFieldCount) return 0;
    const int value = static_cast<int>(parameters.getRawParameterValue(pnordeExpressIds[field])->load());
    if (field == exMotion)
    {   // the motions of v0.13.0 have a parameter of their own
        const int more = static_cast<int>(parameters.getRawParameterValue("pn_ex_more")->load());
        return more > 0 && more <= PnordeTuningOutput::motionCount - PnordeTuningOutput::firstMotions ? PnordeTuningOutput::firstMotions + more - 1 : value;
    }
    if (field == exController) return PnordeTuningOutput::usableController(value) ? value : 0;
    return value;
}
// Change one control of the EXPRESS window. `high` holds the largest value of each.
void PolyrhythmMIDIProcessor::setExpressValue(int field, int value) noexcept
{
    static constexpr int high[] { 100, 100, PnordeTuningOutput::motionCount - 1, PnordeTuningOutput::rateCount - 1, 50, 100, 1, 127 };
    if (field < 0 || field >= exFieldCount) return;
    value = juce::jlimit(0, high[field], value);
    if (field == exMotion)
    {
        const int more = value - PnordeTuningOutput::firstMotions + 1;
        pnordeSetAutomatable(parameters, "pn_ex_more", juce::jmax(0, more));
        if (more > 0) return;
    }
    if (field == exController && !PnordeTuningOutput::usableController(value)) value = 0;
    pnordeSetAutomatable(parameters, pnordeExpressIds[field], value);
}
// Is there a lane that moves this controller already? (Custom CC lanes have a number of their own.)
bool PolyrhythmMIDIProcessor::laneMoves(int controller) const noexcept
{
    if (controller <= 0) return false;
    for (int row = baseLanes; row < laneCount; ++row)
    {
        if (!isOptionalLaneEnabled(row) || isLaneMuted(row)) continue;
        const auto type = static_cast<PnordeLane::Type>(getOptionalLaneType(row));
        if (type == PnordeLane::Type::ccMacro && isOnCable(row - baseLanes)) continue;      // that one does not reach the synth
        const int number = type == PnordeLane::Type::ccMacro ? getCustomCCNumber(row - baseLanes) : PnordeLane::cc(type);
        if (number == controller || (type == PnordeLane::Type::vibrato && controller == PnordeLane::vibratoDepthCC)) return true;
    }
    return false;
}

// ---- MY STRUMS AND SONG STRUMS ----------------------------------------------
// Rhythms the user made in the strum editor.
// MY STRUMS are shared by all songs (a small file on this computer), SONG STRUMS live in one song.
// MY STRUMS as text, one line per rhythm. This is also what a song stores.
juce::String PolyrhythmMIDIProcessor::serializeMyStrums()
{
    juce::StringArray lines;
    for (int i = 0; i < PnordeStrum::userCount; ++i)
    {
        const auto slot = PnordeStrum::userBank().get(i);
        if (!slot.used) continue;
        const auto clean = [](const char* text) { return juce::String::fromUTF8(text).replaceCharacters("|\r\n", "   "); };
        lines.add(juce::String(i) + "|" + juce::String(slot.family) + "|" + juce::String(slot.grid) + "|"
                  + juce::String(slot.swing, 3) + "|" + juce::String(slot.strumMs, 1) + "|" + clean(slot.name) + "|" + clean(slot.score));
    }
    return lines.joinIntoString("\n");
}
// Read them back. A rhythm that already exists is found again, a new one gets a free place.
// The answer says where each one went, so the STRUM lane can be corrected.
std::array<int, PnordeStrum::userCount> PolyrhythmMIDIProcessor::restoreMyStrums(const juce::String& text)
{
    std::array<int, PnordeStrum::userCount> where {};
    where.fill(-1);
    std::vector<PnordeStrum::UserSlot> incoming(static_cast<size_t>(PnordeStrum::userCount));      // v0.17.0: not on the stack, it is large
    std::array<bool, PnordeStrum::userCount> present {};
    int lines = 0;
    for (const auto& line : juce::StringArray::fromLines(text))
    {
        if (++lines > 256) break;                       // a sane file has at most 16 lines
        const auto f = juce::StringArray::fromTokens(line, "|", "");
        if (f.size() < 7) continue;
        const auto digits = f[0].trim();
        if (digits.isEmpty() || digits.length() > 2 || !digits.containsOnly("0123456789")) continue;
        const int index = digits.getIntValue();
        if (!juce::isPositiveAndBelow(index, PnordeStrum::userCount) || f[6].trim().isEmpty()) continue;
        PnordeStrum::UserSlot slot;
        slot.used = true;
        slot.family = juce::jlimit(0, PnordeStrum::familyCount - 1, f[1].getIntValue());
        slot.grid = juce::jlimit(1, PnordeStrum::gridCount - 1, f[2].getIntValue());
        const double swing = f[3].getDoubleValue(), ms = f[4].getDoubleValue();
        slot.swing = std::isfinite(swing) ? static_cast<float>(juce::jlimit(0.5, 0.75, swing)) : 0.5f;
        slot.strumMs = std::isfinite(ms) ? static_cast<float>(juce::jlimit(0.0, 80.0, ms)) : 14.0f;
        f[5].replaceCharacters("\r\n\t", "   ").copyToUTF8(slot.name, sizeof(slot.name));
        (juce::String("MY ") + juce::String(index + 1)).copyToUTF8(slot.shortName, sizeof(slot.shortName));
        f[6].copyToUTF8(slot.score, sizeof(slot.score));
        incoming[static_cast<size_t>(index)] = slot;
        present[static_cast<size_t>(index)] = true;
    }
    auto& bank = PnordeStrum::userBank();
    std::array<bool, PnordeStrum::userCount> claimed {};
    // Pass 1: the pattern's own slot when it is free or already holds it.
    for (int i = 0; i < PnordeStrum::userCount; ++i)
    {
        if (!present[static_cast<size_t>(i)]) continue;
        const auto now = bank.get(i);
        if (!now.used || PnordeStrum::UserBank::same(now, incoming[static_cast<size_t>(i)]))
        { where[static_cast<size_t>(i)] = i; claimed[static_cast<size_t>(i)] = true; }
    }
    // Pass 2: the rest reuse an identical slot, else take a free one.
    for (int i = 0; i < PnordeStrum::userCount; ++i)
    {
        if (!present[static_cast<size_t>(i)] || where[static_cast<size_t>(i)] >= 0) continue;
        for (int j = 0; j < PnordeStrum::userCount && where[static_cast<size_t>(i)] < 0; ++j)
            if (PnordeStrum::UserBank::same(bank.get(j), incoming[static_cast<size_t>(i)])) where[static_cast<size_t>(i)] = j;
        for (int j = 0; j < PnordeStrum::userCount && where[static_cast<size_t>(i)] < 0; ++j)
            if (!claimed[static_cast<size_t>(j)] && !bank.get(j).used && !present[static_cast<size_t>(j)])
            { where[static_cast<size_t>(i)] = j; claimed[static_cast<size_t>(j)] = true; }
        if (where[static_cast<size_t>(i)] < 0) where[static_cast<size_t>(i)] = i;   // bank full: the old behaviour
    }
    for (int i = 0; i < PnordeStrum::userCount; ++i)
    {
        const int to = where[static_cast<size_t>(i)];
        if (to < 0) continue;
        auto slot = incoming[static_cast<size_t>(i)];
        (juce::String("MY ") + juce::String(to + 1)).copyToUTF8(slot.shortName, sizeof(slot.shortName));
        if (!PnordeStrum::UserBank::same(bank.get(to), slot)) bank.set(to, slot);
    }
    return where;
}
// Copy a rhythm into the song only. Returns its number, or -1 when all places are taken.
int PolyrhythmMIDIProcessor::makeSongPattern(const PnordeStrum::UserSlot& source)
{
    const int slot = PnordeStrum::songOwners().claim(songOwnerId());
    if (slot < 0) return -1;
    auto copy = source;
    copy.used = true;
    (juce::String("SONG ") + juce::String(slot + 1)).copyToUTF8(copy.shortName, sizeof(copy.shortName));
    PnordeStrum::songBank().set(slot, copy);
    return PnordeStrum::songFirst + slot;
}
// Remove a rhythm of this song and clear the STRUM cells that used it.
void PolyrhythmMIDIProcessor::deleteSongPattern(int index)
{
    if (!PnordeStrum::isSong(index) || !PnordeStrum::songOwners().owns(index - PnordeStrum::songFirst, songOwnerId())) return;
    for (int step = 0; step < maxSteps; ++step)
        if (PnordeStrum::writtenPattern(getStrumStep(step)) == index) setStrumStep(step, 0);
    PnordeStrum::songBank().clear(index - PnordeStrum::songFirst);
    PnordeStrum::songOwners().release(index - PnordeStrum::songFirst, songOwnerId());
}
// The rhythms of this song as text, for saving.
juce::String PolyrhythmMIDIProcessor::serializeSongStrums() const
{
    juce::StringArray lines;
    for (int i = 0; i < PnordeStrum::songCount; ++i)
    {
        if (!PnordeStrum::songOwners().owns(i, songOwnerId())) continue;
        const auto slot = PnordeStrum::songBank().get(i);
        if (!slot.used) continue;
        const auto clean = [](const char* text) { return juce::String::fromUTF8(text).replaceCharacters("|\r\n\t", "    "); };
        lines.add(juce::String(i) + "|" + juce::String(slot.family) + "|" + juce::String(slot.grid) + "|"
                  + juce::String(slot.swing, 3) + "|" + juce::String(slot.strumMs, 1) + "|" + clean(slot.name) + "|" + clean(slot.score));
    }
    return lines.joinIntoString("\n");
}
// Read them back from a saved song.
void PolyrhythmMIDIProcessor::restoreSongStrums(const juce::String& text)
{
    // Same hardening as MY PATTERNS: digits only, finite clamped numbers, 256 lines at most.
    std::array<PnordeStrum::UserSlot, PnordeStrum::songCount> incoming {};
    std::array<bool, PnordeStrum::songCount> present {};
    int lineCount = 0, written = 0;
    for (const auto& line : juce::StringArray::fromLines(text))
    {
        if (++lineCount > 256) break;
        if (line.trim().isNotEmpty()) ++written;
        const auto f = juce::StringArray::fromTokens(line, "|", "");
        if (f.size() < 7) continue;
        const auto digits = f[0].trim();
        if (digits.isEmpty() || digits.length() > 2 || !digits.containsOnly("0123456789")) continue;
        const int index = digits.getIntValue();
        if (!juce::isPositiveAndBelow(index, PnordeStrum::songCount) || f[6].trim().isEmpty()) continue;
        PnordeStrum::UserSlot slot;
        slot.used = true;
        slot.family = juce::jlimit(0, PnordeStrum::familyCount - 1, f[1].getIntValue());
        slot.grid = juce::jlimit(1, PnordeStrum::gridCount - 1, f[2].getIntValue());
        const double swing = f[3].getDoubleValue(), ms = f[4].getDoubleValue();
        slot.swing = std::isfinite(swing) ? static_cast<float>(juce::jlimit(0.5, 0.75, swing)) : 0.5f;
        slot.strumMs = std::isfinite(ms) ? static_cast<float>(juce::jlimit(0.0, 80.0, ms)) : 14.0f;
        f[5].replaceCharacters("\r\n\t", "   ").copyToUTF8(slot.name, sizeof(slot.name));
        f[6].copyToUTF8(slot.score, sizeof(slot.score));
        incoming[static_cast<size_t>(index)] = slot;
        present[static_cast<size_t>(index)] = true;
    }
    auto& owners = PnordeStrum::songOwners();
    auto& bank = PnordeStrum::songBank();
    const auto me = songOwnerId();
    std::array<int, PnordeStrum::songCount> where {};
    where.fill(-1);
    std::array<bool, PnordeStrum::songCount> kept {};
    // Reuse this PNORDE's own slots that already hold the pattern (a Quick Program reload)...
    for (int i = 0; i < PnordeStrum::songCount; ++i)
        for (int j = 0; present[static_cast<size_t>(i)] && where[static_cast<size_t>(i)] < 0 && j < PnordeStrum::songCount; ++j)
        {
            auto candidate = incoming[static_cast<size_t>(i)];
            (juce::String("SONG ") + juce::String(j + 1)).copyToUTF8(candidate.shortName, sizeof(candidate.shortName));
            if (!kept[static_cast<size_t>(j)] && owners.owns(j, me) && PnordeStrum::UserBank::same(bank.get(j), candidate))
            { where[static_cast<size_t>(i)] = j; kept[static_cast<size_t>(j)] = true; }
        }
    // ... give back the rest of this PNORDE's slots (from the state being replaced) ...
    for (int j = 0; j < PnordeStrum::songCount; ++j)
        if (!kept[static_cast<size_t>(j)] && owners.owns(j, me)) { bank.clear(j); owners.release(j, me); }
    // ... and claim new ones for the others.
    for (int i = 0; i < PnordeStrum::songCount; ++i)
    {
        if (!present[static_cast<size_t>(i)] || where[static_cast<size_t>(i)] >= 0) continue;
        const int j = owners.claim(me);
        if (j < 0) continue;                                    // all 12 in use: those steps become BLOCK
        auto slot = incoming[static_cast<size_t>(i)];
        (juce::String("SONG ") + juce::String(j + 1)).copyToUTF8(slot.shortName, sizeof(slot.shortName));
        bank.set(j, slot);
        where[static_cast<size_t>(i)] = j;
    }
    // v0.14.1: is there something in the song that could not be read or found no place? Then saving keeps its text.
    songStrumsLeftOut.store(std::count_if(where.begin(), where.end(), [](int place) { return place >= 0; }) < written, std::memory_order_relaxed);
    // STRUM steps follow their pattern to its slot.
    for (int step = 0; step < maxSteps; ++step)
    {
        const int packed = strumSteps[static_cast<size_t>(step)].load(std::memory_order_relaxed);
        const int index = PnordeStrum::writtenPattern(packed);
        if (!PnordeStrum::isSong(index)) continue;
        const int to = where[static_cast<size_t>(index - PnordeStrum::songFirst)];
        strumSteps[static_cast<size_t>(step)].store(to >= 0 ? (packed & ~255) | (PnordeStrum::songFirst + to) : 0, std::memory_order_relaxed);
    }
    recountStrumSteps();
}
// Where MY STRUMS are kept on this computer.
juce::File PolyrhythmMIDIProcessor::myStrumLibraryFile()
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("PNORDE").getChildFile("Strums").getChildFile("MyPatterns.txt");
}
// Write MY STRUMS to that file.
bool PolyrhythmMIDIProcessor::saveMyStrumLibrary()
{
    const auto file = myStrumLibraryFile();
    return file.getParentDirectory().createDirectory() && file.replaceWithText(serializeMyStrums());
}
// Read MY STRUMS once, when the first instance starts.
void PolyrhythmMIDIProcessor::loadMyStrumLibrary()
{
    // Once per process: the library only fills an empty bank (a project's
    // own patterns, loaded later, take their slots over).
    static std::atomic<bool> loaded { false };
    if (loaded.exchange(true)) return;
    if (PnordeStrum::userBank().usedCount() > 0) return;
    const auto file = myStrumLibraryFile();
    if (file.existsAsFile() && file.getSize() < 1024 * 1024) restoreMyStrums(file.loadFileAsString());
}

// ---- TUNING, TEMPO AND TRANSPORT --------------------------------------------
// Tuning files, manual BPM, resetting lanes, REVERSE, rotation, direction.
// Write the tuning as .scl / .kbm files into Documents/PNORDE/Tunings, for synths that read them.
juce::File PolyrhythmMIDIProcessor::exportTuningFiles() const
{
    static const char* keys[12] { "C", "Cs", "D", "Ds", "E", "F", "Fs", "G", "Gs", "A", "As", "B" };
    const int divisions = getKeymapDivisions();
    const int tonic = getKey();
    auto folder = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("PNORDE").getChildFile("Tunings");
    if (!folder.createDirectory()) return {};
    const juce::String stem = "PNORDE_" + juce::String(divisions) + "STEP_" + keys[juce::jlimit(0, 11, tonic)];
    const auto scl = folder.getChildFile(stem + ".scl");
    const auto kbm = folder.getChildFile(stem + ".kbm");
    if (!scl.replaceWithText(juce::String(PnordeTuningOutput::sclText(divisions)), false, false, "\r\n")) return {};
    if (!kbm.replaceWithText(juce::String(PnordeTuningOutput::kbmText(tonic, divisions)), false, false, "\r\n")) return {};
    return scl;
}
// How notes between the piano keys are sent (PnordeMicroOutput.h).
void PolyrhythmMIDIProcessor::setMicroOutputMode(int mode) noexcept
{ pnordeSetAutomatable(parameters, "pn_micro_mode", PnordeLimits::outputMode.keep(mode)); }
// PRESSURE per note instead of per channel.
void PolyrhythmMIDIProcessor::setExperimentalPolyPressure(bool yes) noexcept
{ pnordeSetAutomatable(parameters, "pn_poly_pressure", yes ? 1 : 0); }
// MANUAL BPM on or off.
void PolyrhythmMIDIProcessor::setManualTempoEnabled(bool yes) noexcept
{ pnordeSetAutomatable(parameters, "pn_manual_mode", yes ? 1 : 0); }
// The manual tempo, 20 to 300.
void PolyrhythmMIDIProcessor::setManualTempoBpm(double bpm) noexcept
{
    if (!std::isfinite(bpm)) return;
    if (auto* parameter = parameters.getParameter("pn_manual_bpm"))
    {
        const float value = juce::jlimit(20.0f, 300.0f, static_cast<float>(bpm));
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    }
}

// WHAT HAPPENS HERE: INITIALISATION: Called when the host selects a sample rate or block size. Reset scheduler state carefully so old timing cannot leak into the next transport run.
void PolyrhythmMIDIProcessor::prepareToPlay(
    double sampleRate,
    int)
{
    const PnordeShutdownTrace::Timed trace("audio: prepareToPlay");
    currentSampleRate = sampleRate;
    developerSampleRate.store(sampleRate, std::memory_order_relaxed);
    noteIsActive = false;
    activeChordCount = 0;
    thruScratch.ensureSize(16384);
    ownMidi.ensureSize(16384); ownMidi.clear();
    wholeMidi.ensureSize(16384); pieceMidi.ensureSize(16384); pieceStart = 0;
    mutationFromTheTop(false);
    // v0.25.3: something sounds at this moment (the DAW has changed its audio settings). Every player begins anew below, so
    // the first block has to end what the synth still holds, as PANIC does. Before that, such a note could hang.
    if (sharedKeys.anyDown() || activeBend != 8192) requestMidiPanic();
    sharedKeys.prepare(); lineSounds = false;
    const auto forget = [](double, bool, int, int) {};
    strumPerformer.stop(0.0, forget); bandPerformer.stop(0.0, forget); keysPerformer.stop(0.0, forget); bassPlayer.stop(0.0, forget);
    strumPerformer.forgetLastChord(); bandPerformer.forgetLastChord(); keysPerformer.forgetLastChord(); bassPlayer.forget();
    router.forgetVoices();
    bassNote = -1; hearingCount = 0;
    strumStepTick = bandStrumTick = keysStrumTick = -1;
    bandLastTick = std::numeric_limits<std::int64_t>::min();
    lastSeqBoundary = -1.0e300; repeatHitsLeft = 0;
    roller.forget(); bandRoller.forget(); rollChord.on = bandChord.on = rollSingle = false;
    keysBurstEnd = keysPendingBegin = -1.0; keysPlainSounding.fill(false); keysHeld.fill(0);
    previousMicroMode = -1; mpeZoneConfigured = false;
    moving.forget(); moving.stopped(); moving.sounding.clear(); moving.starts = 0;      // v0.25.0 KEYS: MOVE
    roundsBefore.fill(0); chordRoundsBefore.fill(0); chordLaneOrigin = 0.0;
    chordRecordingStep.store(-1, std::memory_order_release);
    previousPlayEnabled = getPlayEnabled();
    playsItself.store(false, std::memory_order_relaxed); heldKeys.clear(); ownBeat = 0.0; lastSource = PnordeTransport::nobody;      // v0.25.1
    playWasOn = previousPlayEnabled; dawPlayedBefore = false; beatFinder.forget(); beatIsFound = false;
    previousResetCounter = getResetCounter();
    retainedBeatPpq = 0.0;
    for (int row = 0; row < laneCount; ++row)
    {
        lanePhaseOrigins[row] = 0.0;
        publishedLanePhaseOrigins[row].store(0.0, std::memory_order_relaxed);
        previousLaneResetCounters[row] = getLaneResetCounter(row);
    }
    // Reset probability memory when a new audio session begins.
    probabilityLastTick.fill(std::numeric_limits<std::int64_t>::min());
    probabilityHeldStep.fill(0);
    previousBlockWasPlaying = false;
    previousManualMode = false;
    manualBlockEndPpq = previousHostBlockEndPpq = 0.0;
    activeNote = 60;
    activeChannel = getDefaultMidiChannel();
    activeBend = 8192;
    lastSlide = -1;
    glideStartPpq = glideEndPpq = 0.0;
    lastPitchSemis = glideFromSemis = glideToSemis = 60.0;
    lastPressure = pressureFrom = pressureTo = 0.0;
    pressureStartPpq = pressureEndPpq = 0.0;
    nextModulationPpq = 0.0;
    lastPressureSent = -1;
    lastAftertouchStep = -1;
    noteOffPpq = 0.0;
    hadPreviousPitch = false;
    hasEffectivePitchMemory = false;
    legatoVoice = false;
    lastCCSent.fill(-1);
    lastCCStep.fill(-1);
    lastCCNumber.fill(-1);
    lastCCEmitPpq.fill(-1.0e12);
    lastOptionalType.fill(-1);
    dedicatedTargetStep.fill(-1); dedicatedController.fill(-1);
    dedicatedSent.fill(-1); dedicatedSentChannel.fill(-1);
    for (auto& step : laneCurrentSteps) step.store(-1);
    currentStep.store(-1, std::memory_order_relaxed);
    globalReversePhase.reset(getGlobalReverse());
    chordReversePhase.reset(getGlobalReverse() && getChordReverse() == withReverse);
    hostPlaying.store(false, std::memory_order_relaxed);
    hostPpq.store(0.0, std::memory_order_relaxed);
    hostClockUpdateMs.store(0.0, std::memory_order_relaxed);
    hostBpm.store(120.0, std::memory_order_relaxed);
}

// WHAT HAPPENS HERE: CLEANUP: Host releases audio resources. This is separate from saving project state.
void PolyrhythmMIDIProcessor::releaseResources()
{
    const PnordeShutdownTrace::Timed trace("audio: releaseResources");
    hostPlaying.store(false, std::memory_order_relaxed);
    hostPpq.store(0.0, std::memory_order_relaxed);
    hostClockUpdateMs.store(0.0, std::memory_order_relaxed);
    previousBlockWasPlaying = false;
    if (auto* line = cableLine.load(); line != nullptr && cablePassesNow != 0) { line->letGo(); cablePassesNow = cableSwapNow = 0; }      // no note hangs on the cable
}

// Stereo only. A DAW wants an audio output even though PNORDE only makes MIDI.
bool PolyrhythmMIDIProcessor::isBusesLayoutSupported(
    const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet()
        == juce::AudioChannelSet::stereo();
}

// WHAT HAPPENS HERE: PLAY CONTROL: Request a change in PNORDE playback state; this must not silently become a property of one Quick Program.
void PolyrhythmMIDIProcessor::requestPlay()
{ setPlayEnabled(true); }
// WHAT HAPPENS HERE: PLAY CONTROL: Store the global playback switch. Program switching must preserve the user/host-selected setting.
void PolyrhythmMIDIProcessor::setPlayEnabled(bool enabled) noexcept
{ pnordeSetAutomatable(parameters,"pn_play_enabled",enabled ? 1 : 0); }
// v0.25.1: the two switches of the bottom row. WITH DAW ONLY again: what plays by itself ends.
void PolyrhythmMIDIProcessor::setPlayback(int switches) noexcept
{
    switches &= PnordeTransport::allSwitches;
    playback.store(switches, std::memory_order_relaxed);
    if (!playsAlsoAlone()) playsItself.store(false, std::memory_order_relaxed);
}
// The play button has two meanings when PNORDE may play by itself: while the DAW stands still it starts and stops PNORDE's
// own clock, otherwise it says whether PNORDE plays along (as always).
bool PolyrhythmMIDIProcessor::isPlayPressed() const noexcept
{
    const bool own = getPlayback() == PnordeTransport::alsoAlone && !dawPlays.load(std::memory_order_relaxed);
    return getPlayEnabled() && (!own || playsItself.load(std::memory_order_relaxed));
}
void PolyrhythmMIDIProcessor::pressPlay() noexcept
{
    if (getPlayback() != PnordeTransport::alsoAlone || dawPlays.load(std::memory_order_relaxed)) { setPlayEnabled(!getPlayEnabled()); return; }
    if (isPlayPressed()) { playsItself.store(false, std::memory_order_relaxed); return; }       // only a pause. The DAW can still start it
    playsItself.store(true, std::memory_order_relaxed);
    if (!getPlayEnabled()) setPlayEnabled(true);
}
// v0.25.1: are we playing, and where? The answer of the DAW, or PNORDE's own clock. Everything in the engine asks here.
juce::Optional<juce::AudioPlayHead::PositionInfo> PolyrhythmMIDIProcessor::transportNow() const noexcept
{
    const auto* head = getPlayHead();
    auto where = head != nullptr ? head->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo> {};
    if (beatIsFound && where.hasValue() && where->getIsPlaying() && !where->getPpqPosition().hasValue()) where->setPpqPosition(foundBeat);
    const int how = renderTwin ? 0 : getPlayback();
    if (how == 0) return where;                              // as always
    const bool hold = (how & PnordeTransport::whileKeyIsDown) != 0;
    if (where.hasValue() && where->getIsPlaying()) { where->setIsPlaying(!hold || heldKeys.any()); return where; }
    const bool alone = (how & PnordeTransport::alsoAlone) != 0 && (hold ? heldKeys.any() && heldKeys.fresh : playsItself.load(std::memory_order_relaxed));
    if (!alone) return where;
    auto own = where.hasValue() ? *where : juce::AudioPlayHead::PositionInfo {};
    const auto tempo = own.getBpm();
    if (!tempo.hasValue() || !std::isfinite(*tempo) || *tempo <= 0.0 || *tempo > 1000.0) own.setBpm(getHostBpm());
    own.setPpqPosition(ownBeat);
    own.setIsPlaying(true);
    return own;
}
// RESET: every lane starts at its first step again.
void PolyrhythmMIDIProcessor::requestSequenceReset() noexcept
{ pnordeSetAutomatable(parameters,"pn_reset_counter", (getResetCounter()+1)%128); }
// How often this lane was restarted. The audio thread restarts it when the number changes.
int PolyrhythmMIDIProcessor::getLaneResetCounter(int row) const noexcept
{
    if (row < 0 || row >= laneCount || laneResetParameters[row] == nullptr) return 0;
    return PnordeSafeAutomation::truncate(laneResetParameters[row]->load(std::memory_order_relaxed), 0, 127, 0);
}
// Restart one lane. A counter, so the DAW can automate it.
void PolyrhythmMIDIProcessor::requestLaneReset(int row) noexcept
{
    if (row < 0 || row >= laneCount) return;
    const auto id = "pn_lane_restart_" + juce::String(row);
    if (auto* parameter = parameters.getParameter(id))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(
            static_cast<float>((getLaneResetCounter(row) + 1) % 128)));
}
// The beat on which this lane last started: the window needs it to draw the playhead.
double PolyrhythmMIDIProcessor::getLanePhaseOrigin(int row) const noexcept
{
    return row >= 0 && row < laneCount
        ? publishedLanePhaseOrigins[row].load(std::memory_order_relaxed) : 0.0;
}
// The look of HPPD as text (PnordeHppdModel.h reads and writes it).
juce::String PolyrhythmMIDIProcessor::getHppdConfig() const
{
    const juce::SpinLock::ScopedLockType lock(hppdConfigLock);
    return hppdConfig;
}
// Change the look of HPPD. The text is stored in the song.
void PolyrhythmMIDIProcessor::setHppdConfig(const juce::String& text)
{
    const juce::SpinLock::ScopedLockType lock(hppdConfigLock);
    hppdConfig = text.substring(0, 4096);   // bounded: plain-text, UI only
}
// HPPD pictures per second.
void PolyrhythmMIDIProcessor::setHppdFps(int fps) noexcept
{ pnordeSetAutomatable(parameters, "pn_hppd_fps", PnordeLimits::picturesPerSecond.keep(fps)); }
// HPPD: how far the picture shines into the lanes.
void PolyrhythmMIDIProcessor::setVibesBleed(int amount) noexcept
{ pnordeSetAutomatable(parameters, "pn_vibes_bleed", PnordeLimits::vibesBleed.keep(amount)); }
// The REVERSE button.
void PolyrhythmMIDIProcessor::setGlobalReverse(bool on) noexcept
{ pnordeSetAutomatable(parameters, "pn_global_reverse", on ? 1 : 0); }

// This setting is independent of the direction dial. Forward/Reverse/Random
// choose a VISIBLE slot, then rotation decides which STORED cell occupies it.
// The MIDI thread only reads an atomic integer; it never rearranges arrays.
int PolyrhythmMIDIProcessor::getLaneRotation(int row) const noexcept
{
    return row >= 0 && row < laneCount
        ? laneRotations[static_cast<size_t>(row)].load(std::memory_order_relaxed) : 0;
}
// WHAT HAPPENS HERE: LANE ROTATION: Change the visual/logical start offset without rewriting every step. Rotation and stored step data are different concepts.
void PolyrhythmMIDIProcessor::setLaneRotation(int row, int steps) noexcept
{
    if (row < 0 || row >= laneCount) return;
    laneRotations[static_cast<size_t>(row)].store(
        PnordeRotation::wrap(steps, getLaneLength(row)), std::memory_order_relaxed);
}
// v0.25.3: a shift out of a song or out of a copied lane comes back as the very number it was. A lane that was shifted and then
// made shorter can have a shift beyond its end; with a BEGINNING marker, wrapping that at the length would play other cells.
void PolyrhythmMIDIProcessor::bringBackRotation(int row, int steps) noexcept
{
    steps = juce::jlimit(0, maxSteps - 1, steps);
    if (row == programRow) programLaneRotation.store(steps, std::memory_order_relaxed);
    else if (row >= 0 && row < laneCount) laneRotations[static_cast<size_t>(row)].store(steps, std::memory_order_relaxed);
}
// How far the PROGRAM lane is shifted.
int PolyrhythmMIDIProcessor::getProgramLaneRotation() const noexcept
{
    return programLaneRotation.load(std::memory_order_relaxed);
}
// Shift the PROGRAM lane. The cells stay where they are.
void PolyrhythmMIDIProcessor::setProgramLaneRotation(int steps) noexcept
{
    programLaneRotation.store(PnordeRotation::wrap(steps, getProgramLaneLength()),
                              std::memory_order_relaxed);
}
// Forward, backward, ping-pong or random (PnordePlayback.h).
int PolyrhythmMIDIProcessor::getLaneDirection(int row) const noexcept
{
    if (row < 0 || row >= laneCount) return PnordePlayback::forward;
    // Read only simple atomic numbers on the real-time audio thread.
    // RANDOM is a separate host parameter for backwards compatibility.
    if (hostedRandomDirections[row] != nullptr &&
        hostedRandomDirections[row]->load(std::memory_order_relaxed) >= 0.5f)
        return PnordePlayback::randomStep;
    return hostedDirections[row] != nullptr
        ? PnordeSafeAutomation::truncate(hostedDirections[row]->load(std::memory_order_relaxed), 0, 2, 0)
        : PnordePlayback::forward;
}
// Choose the direction of one lane.
void PolyrhythmMIDIProcessor::setLaneDirection(int row, int direction) noexcept
{
    if (row < 0 || row >= laneCount) return;
    direction = PnordeLimits::direction.keep(direction);
    // The new RANDOM toggle is ON only for choice 3. Switching back to the
    // original modes turns it OFF; choosing RANDOM leaves the previous
    // non-random setting available underneath for old Ableton automation.
    const auto randomId = "pn_lane_random_" + juce::String(row);
    if (auto* parameter = parameters.getParameter(randomId))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(
            direction == PnordePlayback::randomStep ? 1.0f : 0.0f));
    if (direction != PnordePlayback::randomStep)
    {
        const auto oldDirectionId = "pn_lane_direction_" + juce::String(row);
        if (auto* parameter = parameters.getParameter(oldDirectionId))
            parameter->setValueNotifyingHost(parameter->convertTo0to1(
                static_cast<float>(direction)));
    }
}

// ---- LANES ------------------------------------------------------------------
// Rows 0 to 6: SEQ, PITCH, VELOCITY, DURATION, OCTAVE, SLIDE, PRESSURE. From 7 on: optional lanes.
// Every lane has its own length, clock, timing, swing, start, direction and rotation.
// Does this SEQ step play?
bool PolyrhythmMIDIProcessor::getStepEnabled(
    int index) const noexcept
{
    if (index < 0 || index >= static_cast<int>(pattern.size()))
        return false;

    return pattern[static_cast<size_t>(index)].load(
        std::memory_order_relaxed);
}

// Switch a SEQ step on or off.
void PolyrhythmMIDIProcessor::setStepEnabled(
    int index,
    bool enabled) noexcept
{
    if (index < 0 || index >= static_cast<int>(pattern.size()))
        return;

    playAsWritten(0, index);                                 // v0.25.0: what you draw is what you hear
    pattern[static_cast<size_t>(index)].store(
        enabled, std::memory_order_relaxed);
}

// Off = this cell steps aside and the CHORD lane may play here.
bool PolyrhythmMIDIProcessor::getPitchCellEnabled(int step) const noexcept
{
    return step >= 0 && step < maxSteps
        ? pitchCellsEnabled[static_cast<size_t>(step)].load(std::memory_order_relaxed)
        : true;
}
// The small power mark in the corner of a PITCH cell.
void PolyrhythmMIDIProcessor::setPitchCellEnabled(int step, bool enabled) noexcept
{
    if (step < 0 || step >= maxSteps) return;
    playAsWritten(1, step);                                  // v0.25.0
    pitchCellsEnabled[static_cast<size_t>(step)].store(enabled, std::memory_order_relaxed);
}

// Length of the SEQ lane.
int PolyrhythmMIDIProcessor::getSequenceLength() const noexcept
{
    return sequenceLength.load(std::memory_order_relaxed);
}

// Change the length of the SEQ lane.
void PolyrhythmMIDIProcessor::setSequenceLength(
    int length) noexcept
{
    sequenceLength.store(
        PnordeLimits::laneLength.keep(length),
        std::memory_order_relaxed);
    laneLengths[0].store(getSequenceLength(), std::memory_order_relaxed);
    setLaneStartStep(0, juce::jmin(getLaneStartStep(0), getSequenceLength() - 1));
}

// Clock of the SEQ lane (index: 0 = 1/32, 1 = 1/16 ...).
// v1.0 beta: asks the knob itself. The number beside it did not hear when the DAW turned the knob, and the song was saved
// with the old speed.
int PolyrhythmMIDIProcessor::getClockDivisionIndex() const noexcept
{
    return getLaneDivision(0);
}

// Change the clock of the SEQ lane.
void PolyrhythmMIDIProcessor::setClockDivisionIndex(
    int index) noexcept
{
    clockDivisionIndex.store(
        PnordeLimits::division.keep(index),
        std::memory_order_relaxed);
    laneDivisions[0].store(clockDivisionIndex.load(std::memory_order_relaxed), std::memory_order_relaxed);
    const auto id="pn_lane_div_0";
    if (auto* param=parameters.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(clockDivisionIndex.load(std::memory_order_relaxed))));
}

// How many steps before this lane starts over, 1 to 128.
int PolyrhythmMIDIProcessor::getLaneLength(int row) const noexcept
{
    return row >= 0 && row < laneCount ? laneLengths[row].load(std::memory_order_relaxed) : 16;
}
// WHAT HAPPENS HERE: LANE LENGTH: Clamp the number of active steps to the range the engine supports. Inactive stored steps may still matter when expanding again.
void PolyrhythmMIDIProcessor::setLaneLength(int row, int length) noexcept
{
    if (row < 0 || row >= laneCount) return;
    if (row == 0) { setSequenceLength(length); return; }
    const int clamped = PnordeLimits::laneLength.keep(length);
    laneLengths[row].store(clamped, std::memory_order_relaxed);
    setLaneStartStep(row, juce::jmin(getLaneStartStep(row), clamped - 1));
}
// How long one step of this lane is.
int PolyrhythmMIDIProcessor::getLaneDivision(int row) const noexcept
{
    return row>=0 && row<laneCount && hostedDivisions[row]!=nullptr
        ? PnordeSafeAutomation::truncate(hostedDivisions[row]->load(std::memory_order_relaxed), 0, 10, 2) : 2;
}
// Change it. The DAW can automate it.
void PolyrhythmMIDIProcessor::setLaneDivision(int row, int division) noexcept
{
    if (row < 0 || row >= laneCount) return;
    division = PnordeLimits::division.keep(division);
    laneDivisions[row].store(division,std::memory_order_relaxed);
    const auto id="pn_lane_div_"+juce::String(row);
    if (auto* param=parameters.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(division)));
    if (row==0) clockDivisionIndex.store(division,std::memory_order_relaxed);
}
// The step a lane begins with after RESET.
int PolyrhythmMIDIProcessor::getLaneStartStep(int row) const noexcept
{
    if (row < 0 || row >= laneCount) return 0;
    return juce::jlimit(getLaneBegin(row), juce::jmax(0, getLaneLength(row) - 1),
        laneStartSteps[static_cast<size_t>(row)].load(std::memory_order_relaxed));
}

// Change it.
void PolyrhythmMIDIProcessor::setLaneStartStep(int row, int step) noexcept
{
    if (row < 0 || row >= laneCount) return;
    laneStartSteps[static_cast<size_t>(row)].store(
        juce::jlimit(0, juce::jmax(0, getLaneLength(row) - 1), step),
        std::memory_order_relaxed);
}

// v0.23.0 the BEGINNING marker. Never behind the last step of its lane.
int PolyrhythmMIDIProcessor::getLaneBegin(int row) const noexcept
{
    if (row < 0 || row > chordRow) return 0;
    const int begin = laneBegins[static_cast<size_t>(row)].load(std::memory_order_relaxed);
    return begin <= 0 ? 0 : juce::jmin(begin, juce::jmax(0, lengthOf(row) - 1));
}
void PolyrhythmMIDIProcessor::setLaneBegin(int row, int step) noexcept
{
    if (row < 0 || row > chordRow) return;
    const int before = getLaneBegin(row), now = juce::jlimit(0, juce::jmax(0, lengthOf(row) - 1), step), start = startOf(row);
    laneBegins[static_cast<size_t>(row)].store(now, std::memory_order_relaxed);
    if (start != before && start >= now) return;             // a start of its own, still inside: it stays where it is
    if (row == programRow) setProgramLaneStart(now); else if (row == chordRow) setChordLaneStart(now); else setLaneStartStep(row, now);
}

// The rows are numbered from zero. Row 1 is PITCH. Its integer values are
// stored as an offset of tenths of a semitone from the SELECTED KEY.
//
// .load() reads a std::atomic<int>. Think of an atomic as a small shared
// number that the editor and sound-processing thread can access without
// taking turns holding a mutex (lock). 'relaxed' is sufficient for each
// independent lane cell; it does not promise a whole-pattern snapshot.
int PolyrhythmMIDIProcessor::getCellProbability(int row, int step) const noexcept
{
    if (!juce::isPositiveAndBelow(row, probabilityRows) ||
        !juce::isPositiveAndBelow(step, maxSteps)) return 100;
    return cellProbabilities[static_cast<size_t>(row)][static_cast<size_t>(step)]
        .load(std::memory_order_relaxed);
}
// WHAT HAPPENS HERE: PROBABILITY: Each step has a percentage; zero means never trigger, one hundred means always trigger.
void PolyrhythmMIDIProcessor::setCellProbability(int row, int step, int percent) noexcept
{
    if (!juce::isPositiveAndBelow(row, probabilityRows) ||
        !juce::isPositiveAndBelow(step, maxSteps)) return;
    cellProbabilities[static_cast<size_t>(row)][static_cast<size_t>(step)]
        .store(PnordeLimits::percent.keep(percent), std::memory_order_relaxed);
}

// v0.25.0 EVERY Nth TIME (PnordeRounds.h): in which rounds of the lane does this cell play? 0 = in all of them.
int PolyrhythmMIDIProcessor::getCellRounds(int row, int step) const noexcept
{
    if (!juce::isPositiveAndBelow(row, probabilityRows) || !juce::isPositiveAndBelow(step, maxSteps)) return PnordeRounds::everyTime;
    return cellRounds[static_cast<size_t>(row)][static_cast<size_t>(step)].load(std::memory_order_relaxed);
}
void PolyrhythmMIDIProcessor::setCellRounds(int row, int step, int setting) noexcept
{
    if (!juce::isPositiveAndBelow(row, probabilityRows) || !juce::isPositiveAndBelow(step, maxSteps)) return;
    cellRounds[static_cast<size_t>(row)][static_cast<size_t>(step)].store(PnordeRounds::tidy(setting), std::memory_order_relaxed);
}
// Which time around the lane is right now. The window lets the dot of this round shine.
int PolyrhythmMIDIProcessor::getRoundNow(int row) const noexcept
{ return juce::isPositiveAndBelow(row, probabilityRows) && isHostPlaying() ? roundsNow[static_cast<size_t>(row)].load(std::memory_order_relaxed) : -1; }

// Every step of SEQ that can play, with its rounds. For the safety signs: is SEQ silent now only because all of them sit out?
PnordeRounds::Whole PolyrhythmMIDIProcessor::seqTogether() const noexcept
{
    PnordeRounds::Whole all;
    const int begin = getLaneBegin(0), length = getLaneLength(0);
    for (int step = begin; step < length; ++step) if (heardGate(step) && getCellProbability(0, step) > 0) all.add(getCellRounds(0, step));
    return all;
}
int PolyrhythmMIDIProcessor::cellsWithWishes(int row) const noexcept
{
    int count = 0;
    const int length = row == strumRow ? getStrumLength() : lengthOf(row);
    for (int step = 0; step < length; ++step) count += getCellProbability(row, step) != 100 || getCellRounds(row, step) != PnordeRounds::everyTime || (row == 0 && getStepNudge(step) != 0);
    return count;
}
void PolyrhythmMIDIProcessor::clearWishes(int row) noexcept
{
    for (int step = 0; step < maxSteps; ++step)
    {
        setCellProbability(row, step, 100); setCellRounds(row, step, PnordeRounds::everyTime);
        if (row == 0) setStepNudge(step, 0);
    }
}

// ---- v0.25.2 CHANCE and EVERY Nth TIME for CHORD and STRUM ---------------------------------------------------------------
// They work like in every other lane, with one difference: a chord often lasts several cells, and nobody wants a hole in the
// middle of it. So neighbours with the same chord and the same wishes are ONE chord, and it throws its dice only once.
// A chord that sits out is an empty cell for that time, a strum that sits out is HOLD: the chord just sounds.
bool PolyrhythmMIDIProcessor::sameChordIn(int a, int b) const noexcept
{
    const int count = getChordNoteCount(a);
    if (count == 0 || count != getChordNoteCount(b) || getChordSemitones(a) != getChordSemitones(b) || getChordOctaves(a) != getChordOctaves(b)) return false;
    for (int voice = 0; voice < count; ++voice) if (getChordNote(a, voice) != getChordNote(b, voice)) return false;
    return true;
}
bool PolyrhythmMIDIProcessor::chordGoesOn(int from, int to) const noexcept
{ return getCellProbability(chordRow, from) == getCellProbability(chordRow, to) && getCellRounds(chordRow, from) == getCellRounds(chordRow, to) && sameChordIn(from, to); }
bool PolyrhythmMIDIProcessor::strumGoesOn(int from, int to) const noexcept
{
    return getStrumStep(from) == getStrumStep(to) && getStrumStep(from) != 0 && getCellProbability(strumRow, from) == getCellProbability(strumRow, to)
        && getCellRounds(strumRow, from) == getCellRounds(strumRow, to) && (!getStrumLinked() || sameChordIn(from, to));
}
std::pair<int, int> PolyrhythmMIDIProcessor::chordRun(int step) const noexcept
{
    int first = step, last = step;
    while (first > getLaneBegin(chordRow) && sameChordIn(first - 1, step)) --first;
    while (last + 1 < getChordLaneLength() && sameChordIn(last + 1, step)) ++last;
    return { first, last };
}
std::pair<int, int> PolyrhythmMIDIProcessor::strumRun(int step) const noexcept
{
    int first = step, last = step;
    const auto same = [&](int cell) { return getStrumStep(cell) == getStrumStep(step) && getStrumStep(step) != 0 && (!getStrumLinked() || sameChordIn(cell, step)); };
    while (first > (getStrumLinked() ? getLaneBegin(chordRow) : 0) && same(first - 1)) --first;
    while (last + 1 < getStrumLength() && same(last + 1)) ++last;
    return { first, last };
}
void PolyrhythmMIDIProcessor::emptyChordCell(int step) noexcept
{
    if (!juce::isPositiveAndBelow(step, maxSteps)) return;
    std::array<int, maxChordNotes> none {}; none.fill(-1);
    setChordNotes(step, none, 0); setChordSlides(step, 0);
    setCellProbability(chordRow, step, 100); setCellRounds(chordRow, step, PnordeRounds::everyTime);
}
void PolyrhythmMIDIProcessor::emptyStrumCell(int step) noexcept
{
    if (!juce::isPositiveAndBelow(step, maxSteps)) return;
    setStrumStep(step, 0);
    setCellProbability(strumRow, step, 100); setCellRounds(strumRow, step, PnordeRounds::everyTime);
}

// v0.25.0 EARLY / LATE (PnordeNudge.h): how far a step of SEQ is moved, in percent of the way to its neighbour.
int PolyrhythmMIDIProcessor::getStepNudge(int step) const noexcept
{ return juce::isPositiveAndBelow(step, maxSteps) ? stepNudges[static_cast<size_t>(step)].load(std::memory_order_relaxed) : 0; }
void PolyrhythmMIDIProcessor::setStepNudge(int step, int percent) noexcept
{
    if (!juce::isPositiveAndBelow(step, maxSteps)) return;
    const int now = PnordeNudge::keep(percent), before = stepNudges[static_cast<size_t>(step)].exchange(now, std::memory_order_relaxed);
    if ((before != 0) != (now != 0)) nudgedSteps.fetch_add(now != 0 ? 1 : -1, std::memory_order_relaxed);
}

// The number in one cell. What it means depends on the row: tenths of a semitone for PITCH,
// 0..127 for VELOCITY and controllers, percent for DURATION.
int PolyrhythmMIDIProcessor::getLaneValue(int row, int step) const noexcept
{
    if (row < 1 || row >= laneCount || step < 0 || step >= maxSteps) return 0;
    return laneValues[row][step].load(std::memory_order_relaxed);
}
// Write the ORIGINAL editable value. juce::jlimit(min, max, value) is JUCE's
// equivalent of 'keep this number inside the allowed interval'. The scale
// must NOT be applied here, or switching scales would lose the user's work.
void PolyrhythmMIDIProcessor::setLaneValue(int row, int step, int value) noexcept
{
    if (row < 1 || row >= laneCount || step < 0 || step >= maxSteps) return;
    const int kind = getOptionalLaneType(row);
    playAsWritten(row, step);                                // v0.25.0: what you draw is what you hear
    if (row == getMutateRow()) mutateAgain.store(true, std::memory_order_release);
    laneValues[row][step].store(juce::jlimit(row == 1 ? -120 : row == 4 ? -4 : row >= 5 ? 0 : 1,
                                             kind == static_cast<int>(PnordeLane::Type::mutate) ? PnordeMutate::restore :
                                             kind == static_cast<int>(PnordeLane::Type::noteRepeat) ? PnordeRatchet::most : PnordeLane::sixteenStep(kind) ? 16 : kind == 4 ? 127 : row == 1 ? 120 : row == 4 ? 4 : 100, value),
                                std::memory_order_relaxed);
}
// This is an optional PREVIEW helper. It must never be used when saving a
// PITCH cell, because snapping a stored value destroys the original melody.
// The octave argument is kept for compatibility with existing editor callers;
// scale positions repeat every octave, so it is not needed here.
int PolyrhythmMIDIProcessor::quantizePitchTenths(int tenths, int octave) const noexcept
{
    (void) octave;
    return juce::jlimit(-120, 120, static_cast<int>(std::lround(
        PnordeRelativePitch::scaleRelativeSemitones(tenths, getScale()) * 10.0)));
}

// What a PITCH cell SHOWS ON SCREEN. SCALE may change its displayed offset,
// but KEY must not: these are intervals relative to whichever key is chosen.
//
// A future MIDI-controlled KEY will therefore affect only the sounding note,
// not the numbers that the musician uses to programme the PITCH lane.
// Nothing here changes the underlying, saved laneValues[][] array.
double PolyrhythmMIDIProcessor::getDisplayedPitchOffsetSemitones(int storedTenths) const noexcept
{
    return PnordeRelativePitch::displaySemitones(storedTenths, getScale());
}

// What the PITCH cell will SOUND like after key transposition and scale
// correction. The original value in laneValues[][] remains unchanged.
// WHAT HAPPENS HERE: SCALE QUANTISATION: Interpret a stored relative pitch value using key and scale rules without altering the stored data.
double PolyrhythmMIDIProcessor::getEffectivePitchOffsetSemitones(int storedTenths) const noexcept
{
    return PnordeRelativePitch::outputSemitones(storedTenths, getKey(), getScale());
}

// v0.25.0: one cell with everything that belongs to it.
void PolyrhythmMIDIProcessor::copyCell(int row, int from, int to) noexcept
{
    if (row < 0 || row >= laneCount || !juce::isPositiveAndBelow(from, maxSteps) || !juce::isPositiveAndBelow(to, maxSteps) || from == to) return;
    if (row == 0) { setStepEnabled(to, getStepEnabled(from)); setStepNudge(to, getStepNudge(from)); }
    else setLaneValue(row, to, getLaneValue(row, from));
    if (row == 1) setPitchCellEnabled(to, getPitchCellEnabled(from));
    if (row == 6) setAftertouchGlide(to, getAftertouchGlide(from));
    if (row >= baseLanes)
    {
        const auto type = static_cast<PnordeLane::Type>(getOptionalLaneType(row));
        setOptionalGlide(row, to, getOptionalGlide(row, from));
        if (type == PnordeLane::Type::ccMacro) setCCTransitionMs(row - baseLanes, to, getCCTransitionMs(row - baseLanes, from));
        if (type == PnordeLane::Type::vibrato) setVibratoDepth(to, getVibratoDepth(from));
        if (type == PnordeLane::Type::noteRepeat) ratchetCells[static_cast<size_t>(to)].store(ratchetCells[static_cast<size_t>(from)].load(std::memory_order_relaxed), std::memory_order_relaxed);
    }
    setCellProbability(row, to, getCellProbability(row, from));
    setCellRounds(row, to, getCellRounds(row, from));
}
// A cell as it is in an empty lane (the same as a double-click, and always played).
void PolyrhythmMIDIProcessor::clearCell(int row, int step) noexcept
{
    if (row < 0 || row >= laneCount || !juce::isPositiveAndBelow(step, maxSteps)) return;
    const int type = row >= baseLanes ? getOptionalLaneType(row) : -1;
    if (row == 0) { setStepEnabled(step, false); setStepNudge(step, 0); }
    else setLaneValue(row, step, row == 2 ? 70 : row == 3 ? 50 : type == static_cast<int>(PnordeLane::Type::pan) ? 64 : 0);
    if (row == 1) setPitchCellEnabled(step, true);
    if (row == 6) setAftertouchGlide(step, 0);
    if (row >= baseLanes) setOptionalGlide(row, step, 0);
    if (type == static_cast<int>(PnordeLane::Type::ccMacro)) setCCTransitionMs(row - baseLanes, step, 0);
    if (type == static_cast<int>(PnordeLane::Type::vibrato)) setVibratoDepth(step, 0);
    if (type == static_cast<int>(PnordeLane::Type::noteRepeat)) setRatchetCell(step, {});
    setCellProbability(row, step, 100);
    setCellRounds(row, step, PnordeRounds::everyTime);
}

// Remove 16 steps. Everything behind them moves up.
void PolyrhythmMIDIProcessor::deletePage(int row, int page) noexcept
{
    if (row < 0 || row >= laneCount || page < 0 || page >= maxSteps / 16) return;
    const int length = getLaneLength(row);
    const int start = page * 16;
    if (start >= length || length <= 16) return;
    const int removed = juce::jmin(16, length - start);
    for (int i = start; i < maxSteps - removed; ++i) copyCell(row, i + removed, i);      // v0.25.0: with its chance and glide
    for (int i = maxSteps - removed; i < maxSteps; ++i) clearCell(row, i);
    const int oldStart = getLaneStartStep(row), begin = getLaneBegin(row);
    laneBegins[static_cast<size_t>(row)].store(begin >= start + removed ? begin - removed : juce::jmin(begin, start), std::memory_order_relaxed);
    setLaneLength(row, juce::jmax(1, length - removed));
    if (oldStart >= start + removed)
        setLaneStartStep(row, oldStart - removed);
    else if (oldStart >= start)
        setLaneStartStep(row, start);
}
// Add 16 empty steps at the end.
void PolyrhythmMIDIProcessor::appendPage(int row) noexcept
{
    if (row < 0 || row >= laneCount) return;
    const int oldLength = getLaneLength(row);
    const int newLength = juce::jmin(maxSteps, ((oldLength + 15) / 16 + 1) * 16);
    for (int i = oldLength; i < newLength; ++i) clearCell(row, i);
    setLaneLength(row, newLength);
}

// Are the older fixed lanes (MOD ... SUSTAIN) shown?
bool PolyrhythmMIDIProcessor::isDedicatedEnabled(int row) const noexcept
{
    return row >= modRow && row <= sustainRow &&
        dedicatedEnabled[static_cast<size_t>(row - modRow)].load(std::memory_order_relaxed);
}
// Show or hide one of them.
void PolyrhythmMIDIProcessor::setDedicatedEnabled(int row, bool enabled) noexcept
{
    if (row >= modRow && row <= sustainRow)
        dedicatedEnabled[static_cast<size_t>(row - modRow)].store(enabled, std::memory_order_relaxed);
}
// Is this optional row in use?
bool PolyrhythmMIDIProcessor::isOptionalLaneEnabled(int row) const noexcept
{
    if (row < baseLanes || row >= laneCount) return false;
    if (row == getMutateRow()) return true;                  // v0.25.0
    if (row < modRow) return row - baseLanes < getCustomCCCount();
    if (row == channelLane) return hasMidiChannelLane();
    return isDedicatedEnabled(row);
}
// What it does (PnordeLane.h).
int PolyrhythmMIDIProcessor::getOptionalLaneType(int row) const noexcept
{
    if (row < baseLanes || row >= laneCount) return -1;
    return laneTypes[static_cast<size_t>(row - baseLanes)].load(std::memory_order_relaxed);
}
// Most kinds may exist only once. Is there already one?
bool PolyrhythmMIDIProcessor::hasActiveLaneType(int type, int excludingRow) const noexcept
{
    if (type < 1 || type >= PnordeLane::typeCount) return false;
    for (int row = baseLanes; row < laneCount; ++row)
        if (row != excludingRow && isOptionalLaneEnabled(row) && getOptionalLaneType(row) == type)
            return true;
    return false;
}
// v0.22.0: where the RATCHET lane is.
int PolyrhythmMIDIProcessor::ratchetRow() const noexcept
{
    for (int row = baseLanes; row < laneCount; ++row)
        if (isOptionalLaneEnabled(row) && getOptionalLaneType(row) == static_cast<int>(PnordeLane::Type::noteRepeat)) return row;
    return -1;
}
// How long its cells are, and how they swing.
PnordeRatchet::Clock PolyrhythmMIDIProcessor::ratchetClock(int row) const noexcept
{
    constexpr double divisions[] {0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0, 128.0};   // as in processBlock()
    constexpr double multipliers[] {4.0, 2.0, 1.0, 0.5, 0.25}, timing[] {1.0, 2.0 / 3.0, 1.5};
    const double clock = multipliers[getGlobalClockIndex()];
    PnordeRatchet::Clock c;
    c.step = divisions[getLaneDivision(row)] * timing[getLaneTiming(row)] * clock; c.swing = getLaneSwing(row);
    c.seqStep = divisions[getLaneDivision(0)] * timing[getLaneTiming(0)] * clock; c.seqSwing = getLaneSwing(0);
    return c;
}
// How many CC MACRO lanes are in use.
int PolyrhythmMIDIProcessor::activeCCMacroCount() const noexcept
{
    int n = 0;
    for (int row = baseLanes; row < laneCount; ++row)
        if (isOptionalLaneEnabled(row) && getOptionalLaneType(row) == 0) ++n;
    return n;
}
// WHAT HAPPENS HERE: OPTIONAL LANES: A slot can be reassigned to a controller or other lane type; avoid breaking existing per-slot state.
bool PolyrhythmMIDIProcessor::setOptionalLaneType(int row, int type) noexcept
{
    if (row < baseLanes || row >= laneCount || type < 0 || type >= PnordeLane::savedTypeCount || row == getMutateRow()) return false;
    const int current = getOptionalLaneType(row);
    if (current == type) return true;
    if (type > 0 && hasActiveLaneType(type, row)) return false;
    if (type == 0 && isOptionalLaneEnabled(row) && activeCCMacroCount() >= maxCustomCC) return false;
    // The vertical step values stay attached to the row. Only the second
    // (horizontal vibrato-depth) axis is cleared when its role changes.
    if (current == 3 || type == 3)
        for (int step = 0; step < maxSteps; ++step) setVibratoDepth(step, 0);
    playAsWritten(row);
    laneTypes[static_cast<size_t>(row - baseLanes)].store(type, std::memory_order_relaxed);
    // v0.22.0: a lane you add is a RATCHET. Only a lane that came with an older song stays NOTE REPEAT.
    if (type == static_cast<int>(PnordeLane::Type::noteRepeat)) { setRatchet(PnordeRatchet::unpack(PnordeRatchet::usual)); clearRatchetCells(); }
    const int upper = PnordeLane::sixteenStep(type) ? 16 : type == 4 ? 127 : 100;
    for (int step = 0; step < maxSteps; ++step)
        laneValues[row][step].store(juce::jlimit(0, upper, getLaneValue(row, step)), std::memory_order_relaxed);
    return true;
}
// Is there room for one more lane of this kind? Most kinds exist only once.
bool PolyrhythmMIDIProcessor::roomForLane(int type) const noexcept
{
    if (type < 0 || type >= PnordeLane::typeCount || (type > 0 && hasActiveLaneType(type)) || (type == 0 && activeCCMacroCount() >= maxCustomCC)) return false;
    for (int row = baseLanes; row < laneCount; ++row) if (!isOptionalLaneEnabled(row)) return true;
    return false;
}
// ADD LANE: find a free row for this kind. Returns the row, or -1 when there is none.
int PolyrhythmMIDIProcessor::addOptionalLane(int type) noexcept
{
    if (type == static_cast<int>(PnordeLane::Type::mutate)) return addMutateLane();      // v0.25.0
    if (type < 0 || type >= PnordeLane::typeCount) return -1;
    if (type == 0 && activeCCMacroCount() >= maxCustomCC) return -1;
    if (type > 0 && hasActiveLaneType(type)) return -1;
    int row = -1;
    // the next CC row. MUTATE takes the last of them when all other rows are in use.
    const int nextCC = getCustomCCCount() < maxCustomCC && baseLanes + getCustomCCCount() != getMutateRow() ? baseLanes + getCustomCCCount() : -1;
    if (type == 0)
        row = nextCC;
    else if (type > 0)
    {
        // NOTE REPEAT (7) has no home row: it takes any free dedicated row.
        const int canonical = type == 1 ? modRow : type == 2 ? expressionRow :
                              type == 3 ? vibratoRow : type == 4 ? panRow :
                              type == 5 ? sustainRow : type == 6 ? channelLane : -1;
        if (canonical >= 0 && !isOptionalLaneEnabled(canonical)) row = canonical;
    }
    if (row < 0)
        for (int r = modRow; r < laneCount && row < 0; ++r)
            if (!isOptionalLaneEnabled(r)) row = r;
    if (row < 0) row = nextCC;
    if (row < 0) return -1;
    // Empty rows can change role without conflicts. Their original data is
    // deliberately left intact for re-use; only the type is changed.
    if (!setOptionalLaneType(row, type)) return -1;
    if (type == static_cast<int>(PnordeLane::Type::noteRepeat)) { setRatchet(PnordeRatchet::unpack(PnordeRatchet::usual)); clearRatchetCells(); }      // the row may have been one before
    setLaneMuted(row, false);                              // v0.25.0: a new lane is heard,
    onCable[static_cast<size_t>(row - baseLanes)].store(false);      // by the synth,
    forgetTarget(row);                                     // and MUTATE leaves it alone until you say so
    if (row < modRow) setCustomCCCount(getCustomCCCount() + 1);
    else if (row == channelLane) setMidiChannelLaneEnabled(true);
    else setDedicatedEnabled(row, true);
    return row;
}
// Remove an optional lane. The macro lanes behind it move up; other kinds get their normal type back.
void PolyrhythmMIDIProcessor::removeOptionalLane(int row) noexcept
{
    if (!isOptionalLaneEnabled(row)) return;
    if (cableLearnSlot() >= 0) stopLearn();              // the lanes behind it move up
    if (row == getMutateRow()) { removeMutateLane(); return; }      // v0.25.0
    if (row < modRow)
    {
        // Macro removal compacts physical MIDI rows. Rebase only the visual
        // permutation; the audio thread never reads displayOrder.
        const int lastRow = baseLanes + getCustomCCCount() - 1;
        PnordeVisualOrder::Rows order {};
        for (int i = 0; i < optionalCount; ++i) order[i] = getDisplayRowAt(i);
        const bool safeOrder = PnordeVisualOrder::removeCompacted(order, row, lastRow);
        removeCustomCC(row - baseLanes);
        if (!safeOrder) order = PnordeVisualOrder::identity();
        for (int i = 0; i < optionalCount; ++i)
            displayOrder[i].store(order[i], std::memory_order_relaxed);
        return;
    }
    setLaneName(row, {});
    setLaneMuted(row, false);                              // v0.25.0
    onCable[static_cast<size_t>(row - baseLanes)].store(false);
    forgetTarget(row);
    laneBegins[static_cast<size_t>(row)].store(0, std::memory_order_relaxed);
    setLaneStartStep(row, 0);
    const int previousKind = getOptionalLaneType(row);
    if (row == channelLane) setMidiChannelLaneEnabled(false);
    else setDedicatedEnabled(row, false);
    if (previousKind == 3)
        for (int step = 0; step < maxSteps; ++step) setVibratoDepth(step, 0);
    laneTypes[static_cast<size_t>(row - baseLanes)].store(
        static_cast<int>(PnordeLane::defaultType(row)), std::memory_order_relaxed);
}
// How a PRESSURE cell moves to its value (PnordeAftertouchGlide.h).
int PolyrhythmMIDIProcessor::getAftertouchGlide(int step) const noexcept
{
    return juce::isPositiveAndBelow(step, maxSteps)
        ? aftertouchGlide[static_cast<size_t>(step)].load(std::memory_order_relaxed) : 0;
}
// Change it.
void PolyrhythmMIDIProcessor::setAftertouchGlide(int step, int value) noexcept
{
    if (juce::isPositiveAndBelow(step, maxSteps))
        aftertouchGlide[static_cast<size_t>(step)].store(PnordeAftertouchGlide::clampSetting(value),
                                                        std::memory_order_relaxed);
}
// Which optional lane is drawn at this position?
int PolyrhythmMIDIProcessor::getDisplayRowAt(int optionalPosition) const noexcept
{
    return juce::isPositiveAndBelow(optionalPosition, optionalCount)
        ? displayOrder[static_cast<size_t>(optionalPosition)].load(std::memory_order_relaxed) : -1;
}
// Drag an optional lane to another place. Only the picture changes.
void PolyrhythmMIDIProcessor::moveDisplayRow(int sourceRow, int targetRow) noexcept
{
    if (sourceRow < baseLanes || sourceRow >= laneCount ||
        targetRow < baseLanes || targetRow >= laneCount || sourceRow == targetRow) return;
    PnordeVisualOrder::Rows order {};
    for (int i = 0; i < optionalCount; ++i) order[i] = getDisplayRowAt(i);
    if (!PnordeVisualOrder::move(order, sourceRow, targetRow)) return;
    for (int i = 0; i < optionalCount; ++i)
        displayOrder[i].store(order[i], std::memory_order_relaxed);
}


// Which lane is drawn at this position, counting ALL lanes (CHORD and PROGRAM too)?
int PolyrhythmMIDIProcessor::getVisualLaneAt(int position) const noexcept
{
    return juce::isPositiveAndBelow(position, visualLaneCount)
        ? allVisualOrder[static_cast<size_t>(position)].load(std::memory_order_relaxed) : -1;
}
// v0.25.2: where STRUM and BASS are drawn.
void PolyrhythmMIDIProcessor::setStripPlaces(int strum, int bass, bool bassFirst) noexcept
{
    if (!juce::isPositiveAndBelow(strum, visualLaneCount) || !juce::isPositiveAndBelow(bass, visualLaneCount)) return;
    stripPlaces[0].store(strum, std::memory_order_relaxed); stripPlaces[1].store(bass, std::memory_order_relaxed);
    bassStripFirst.store(bassFirst, std::memory_order_relaxed);
}
// A lane is about to move. What hangs below it stays where it is, except below CHORD: STRUM and BASS go along with their chords.
void PolyrhythmMIDIProcessor::letStripsStay(int movingLane) noexcept
{
    if (movingLane == chordRow) return;
    int before = 0;
    for (int i = 1; i < visualLaneCount && getVisualLaneAt(i) != movingLane; ++i) before = getVisualLaneAt(i);
    for (auto& place : stripPlaces) if (place.load(std::memory_order_relaxed) == movingLane) place.store(before, std::memory_order_relaxed);
}
// Drag a lane above another one.
bool PolyrhythmMIDIProcessor::moveVisualLaneBefore(int source, int target) noexcept
{
    PnordeFullLaneOrder::Rows<visualLaneCount> order{};
    for(int i=0;i<visualLaneCount;++i)order[i]=getVisualLaneAt(i);
    if (!PnordeFullLaneOrder::moveBefore(order,source,target))return false;
    letStripsStay(source);
    for(int i=0;i<visualLaneCount;++i)
        allVisualOrder[static_cast<size_t>(i)].store(order[i],std::memory_order_relaxed);
    return true;
}
// Drag a lane below another one.
bool PolyrhythmMIDIProcessor::moveVisualLaneAfter(int source, int preceding) noexcept
{
    PnordeFullLaneOrder::Rows<visualLaneCount> order{};
    for(int i=0;i<visualLaneCount;++i)order[i]=getVisualLaneAt(i);
    if (!PnordeFullLaneOrder::moveAfter(order,source,preceding))return false;
    letStripsStay(source);
    for(int i=0;i<visualLaneCount;++i)
        allVisualOrder[static_cast<size_t>(i)].store(order[i],std::memory_order_relaxed);
    return true;
}

// How deep the vibrato of this step is.
int PolyrhythmMIDIProcessor::getVibratoDepth(int step) const noexcept
{
    return step >= 0 && step < maxSteps ? vibratoDepthValues[static_cast<size_t>(step)].load() : 0;
}
// Change it.
void PolyrhythmMIDIProcessor::setVibratoDepth(int step, int value) noexcept
{
    if (step >= 0 && step < maxSteps)
        vibratoDepthValues[static_cast<size_t>(step)].store(PnordeLimits::percent.keep(value));
}

// ---- CC MACRO LANES ---------------------------------------------------------
// Controllers the user picks. Only safe numbers are allowed (PnordeSafeCC.h).
// What this macro slot does.
int PolyrhythmMIDIProcessor::getMacroType(int slot) const noexcept
{
    return slot >= 0 && slot < maxCustomCC ? macroTypes[slot].load() : 0;
}
// Change it.
void PolyrhythmMIDIProcessor::setMacroType(int slot, int type) noexcept
{
    if (slot >= 0 && slot < maxCustomCC)
        macroTypes[slot].store(PnordeLimits::macroType.keep(type));
}

// The MIDI channel of this macro, 0..16.
int PolyrhythmMIDIProcessor::getMacroChannel(int slot) const noexcept
{
    return slot >= 0 && slot < maxCustomCC ? macroChannels[slot].load() : 0;
}
// Change it.
void PolyrhythmMIDIProcessor::setMacroChannel(int slot, int channel) noexcept
{
    if (slot >= 0 && slot < maxCustomCC)
        macroChannels[slot].store(PnordeLimits::channelOrSame.keep(channel));
}

// The controller number it sends.
int PolyrhythmMIDIProcessor::getCustomCCNumber(int slot) const noexcept
{
    return slot >= 0 && slot < optionalCount ? customCCNumbers[slot].load() : 20;
}
// WHAT HAPPENS HERE: CUSTOM MIDI CC: Store the controller number for an optional Macro lane. MIDI CC messages use controller numbers 0–127.
void PolyrhythmMIDIProcessor::setCustomCCNumber(int slot, int number) noexcept
{
    if (slot >= 0 && slot < optionalCount)
    {
        customCCNumbers[slot].store(PnordeSafeCC::sanitise(number));
        if (cableLearnSlot() == slot) sendLearn(slot);      // the DAW learns the new number
    }
}
// The name the user gave it.
juce::String PolyrhythmMIDIProcessor::getCustomCCLabel(int slot) const
{
    if (slot < 0 || slot >= optionalCount) return {};
    const juce::SpinLock::ScopedLockType lock(customCCLabelsLock);
    return customCCLabels[static_cast<size_t>(slot)];
}
// Rename it.
void PolyrhythmMIDIProcessor::setCustomCCLabel(int slot, const juce::String& label)
{
    if (slot < 0 || slot >= optionalCount) return;
    const juce::SpinLock::ScopedLockType lock(customCCLabelsLock);
    customCCLabels[static_cast<size_t>(slot)] = label.substring(0, 12);
}
// The user's own name for any lane ("" = the normal name).
juce::String PolyrhythmMIDIProcessor::getLaneName(int row) const
{
    if (!juce::isPositiveAndBelow(row, laneCount)) return {};
    const juce::SpinLock::ScopedLockType lock(customCCLabelsLock);
    return customLaneNames[static_cast<size_t>(row)];
}
// Rename a lane.
void PolyrhythmMIDIProcessor::setLaneName(int row, const juce::String& name)
{
    if (!juce::isPositiveAndBelow(row, laneCount)) return;
    // Bounded names; never called from the audio callback. No MIDI impact.
    const auto clean = name.removeCharacters("\r\n\t").trim().substring(0, 24).trimEnd();
    const juce::SpinLock::ScopedLockType lock(customCCLabelsLock);
    customLaneNames[static_cast<size_t>(row)] = clean;
}
// How long a controller takes to reach the cell, in percent of the step.
int PolyrhythmMIDIProcessor::getOptionalGlide(int row, int step) const noexcept
{
    if (row < baseLanes || row >= laneCount || !juce::isPositiveAndBelow(step, maxSteps)) return 0;
    return optionalGlides[static_cast<size_t>(row - baseLanes)][static_cast<size_t>(step)].load(std::memory_order_relaxed);
}
// Change it.
void PolyrhythmMIDIProcessor::setOptionalGlide(int row, int step, int value) noexcept
{
    if (row < baseLanes || row >= laneCount || !juce::isPositiveAndBelow(step, maxSteps)) return;
    optionalGlides[static_cast<size_t>(row - baseLanes)][static_cast<size_t>(step)].store(
        PnordeTempoGlide::clamp(value), std::memory_order_relaxed);
}
// The same in milliseconds, from older songs.
int PolyrhythmMIDIProcessor::getCCTransitionMs(int slot, int step) const noexcept
{
    if (slot < 0 || slot >= optionalCount || step < 0 || step >= maxSteps) return 0;
    return ccTransitionMs[slot][step].load(std::memory_order_relaxed);
}
// Change it.
void PolyrhythmMIDIProcessor::setCCTransitionMs(int slot, int step, int ms) noexcept
{
    if (slot < 0 || slot >= optionalCount || step < 0 || step >= maxSteps) return;
    ccTransitionMs[slot][step].store(PnordeLimits::percent.keep(ms), std::memory_order_relaxed);
}
// v0.25.0: everything that belongs to an optional lane, into another row: cells, chances, length, speed, swing, name ...
void PolyrhythmMIDIProcessor::moveLane(int from, int to) noexcept
{
    if (from < baseLanes || from >= laneCount || to < baseLanes || to >= laneCount || from == to) return;
    const auto clip = copyLane(from);
    const int a = from - baseLanes, b = to - baseLanes;
    laneTypes[static_cast<size_t>(b)].store(laneTypes[static_cast<size_t>(a)].load());     // before pasteLane(): it asks for it
    pasteLane(to, clip);
    customCCNumbers[static_cast<size_t>(b)].store(customCCNumbers[static_cast<size_t>(a)].load());
    onCable[static_cast<size_t>(b)].store(onCable[static_cast<size_t>(a)].load());
    setCustomCCLabel(b, getCustomCCLabel(a));
    setLaneName(to, getLaneName(from));
    setLaneMuted(to, isLaneMuted(from));
    for (int step = 0; step < maxSteps; ++step) setCCTransitionMs(b, step, getCCTransitionMs(a, step));
    // MUTATE goes along: its tick, and what is on the sheet for this lane
    const int targets = mutateTargets.load(std::memory_order_relaxed);
    mutateTargets.store((targets & ~(1 << to)) | (((targets >> from) & 1) << to), std::memory_order_relaxed);
    for (size_t step = 0; step < static_cast<size_t>(maxSteps); ++step)
        mutations[static_cast<size_t>(to)][step].store(mutations[static_cast<size_t>(from)][step].load(std::memory_order_relaxed), std::memory_order_relaxed);
}
// Remove a macro and move the ones behind it up.
// Until v0.24.1 a lane that moved up lost its speed, swing, direction, rotation and chances (it took over those of the lane
// that was removed), and a VIBRATO lane lost its depth.
void PolyrhythmMIDIProcessor::removeCustomCC(int slot) noexcept
{
    const int count = getCustomCCCount();
    if (slot < 0 || slot >= count) return;
    const bool depthGoes = getOptionalLaneType(baseLanes + slot) == 3;
    for (int i = slot; i < count - 1; ++i)
    {
        moveLane(baseLanes + i + 1, baseLanes + i);
        setMacroType(i, getMacroType(i + 1));
        setMacroChannel(i, getMacroChannel(i + 1));
    }
    if (depthGoes)
        for (int step = 0; step < maxSteps; ++step) setVibratoDepth(step, 0);
    setLaneMuted(count - 1 + baseLanes, false);
    forgetTarget(count - 1 + baseLanes);
    setCustomCCLabel(count - 1, {});
    setLaneName(count - 1 + baseLanes, {});
    laneBegins[static_cast<size_t>(count - 1 + baseLanes)].store(0, std::memory_order_relaxed);
    setLaneStartStep(count - 1 + baseLanes, 0);
    setMacroType(count - 1, 0);
    onCable[static_cast<size_t>(count - 1)].store(false);
    laneTypes[count - 1].store(0);
    setMacroChannel(count - 1, 0);
    for (int j = 0; j < maxSteps; ++j)
    {
        setCCTransitionMs(count - 1, j, 0);
        setOptionalGlide(baseLanes + count - 1, j, 0);
    }
    setCustomCCCount(count - 1);
}

// Normal, triplet or dotted.
int PolyrhythmMIDIProcessor::getLaneTiming(int row) const noexcept
{
    return row>=0 && row<laneCount && hostedTimings[row]!=nullptr
        ? PnordeSafeAutomation::truncate(hostedTimings[row]->load(std::memory_order_relaxed), 0, 2, 0) : 0;
}
// Change it.
void PolyrhythmMIDIProcessor::setLaneTiming(int row, int mode) noexcept
{
    if (row<0 || row>=laneCount) return;
    mode = PnordeLimits::timing.keep(mode);
    laneTimings[row].store(mode,std::memory_order_relaxed);
    const auto id="pn_lane_timing_"+juce::String(row);
    if (auto* param=parameters.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(mode)));
}

// Swing of one lane, 50 = straight (PnordeSwing.h).
int PolyrhythmMIDIProcessor::getLaneSwing(int row) const noexcept
{
    return row >= 0 && row < laneCount && hostedSwings[row] != nullptr
        ? PnordeSafeAutomation::round(hostedSwings[row]->load(std::memory_order_relaxed),
            PnordeSwing::straight, PnordeSwing::maximum, PnordeSwing::straight)
        : PnordeSwing::straight;
}
// Change it.
void PolyrhythmMIDIProcessor::setLaneSwing(int row, int percent) noexcept
{
    if (row < 0 || row >= laneCount) return;
    const auto id = "pn_lane_swing_" + juce::String(row);
    if (auto* parameter = parameters.getParameter(id))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(
            juce::jlimit(PnordeSwing::straight, PnordeSwing::maximum, percent))));
}

// ---- v0.25.0 MUTE -----------------------------------------------------------
// WHAT IT DOES: a muted lane does nothing, and everything in it is kept. SEQ: no notes. PITCH: only the chords play; a song
// without a CHORD lane goes on with the key note. CHORD: PITCH plays. The others: as if their cells were at rest.
// Every switch is a parameter of the DAW (automation, MIDI mapping), and every Quick Program has its own.
// HOW IT WORKS: the player asks heardValue() instead of getLaneValue(). The other places: look for isLaneMuted in processBlock().
bool PolyrhythmMIDIProcessor::isLaneMuted(int row) const noexcept
{
    if (row < 0 || row >= muteRows) return false;
    const auto* now = hostedMutes[static_cast<size_t>(row)];
    return now != nullptr && now->load(std::memory_order_relaxed) >= 0.5f;
}
// Switch it on or off.
void PolyrhythmMIDIProcessor::setLaneMuted(int row, bool muted) noexcept
{
    if (row < 0 || row >= muteRows || isLaneMuted(row) == muted) return;
    pnordeSetAutomatable(parameters, ("pn_lane_mute_" + juce::String(row)).toRawUTF8(), muted ? 1 : 0);
}
bool PolyrhythmMIDIProcessor::anyLaneMuted() const noexcept
{
    for (int row = 0; row < muteRows; ++row) if (isLaneMuted(row)) return true;
    return false;
}
// What the player reads in a cell. A muted lane answers with the value a new, empty lane has.
int PolyrhythmMIDIProcessor::heardValue(int row, int step) const noexcept
{
    if (isLaneMuted(row)) return row == 2 ? 70 : row == 3 ? 50 : row >= baseLanes && getOptionalLaneType(row) == static_cast<int>(PnordeLane::Type::pan) ? 64 : 0;
    const int instead = getMutation(row, step);                                    // v0.25.0 MUTATE
    if (instead == PnordeMutate::asWritten || isLaneMuted(getMutateRow())) return getLaneValue(row, step);
    if (row < baseLanes || getOptionalLaneType(row) != static_cast<int>(PnordeLane::Type::noteRepeat)) return instead;
    return instead >= PnordeMutate::rollOf ? instead - PnordeMutate::rollOf : getLaneValue(row, instead);      // RATCHET: the roll of another cell, or a new one
}
// The same for SEQ: is there a hit?
bool PolyrhythmMIDIProcessor::heardGate(int step) const noexcept
{
    const int instead = getMutation(0, step);
    return instead == PnordeMutate::asWritten || isLaneMuted(getMutateRow()) ? getStepEnabled(step) : instead != 0;
}
// And for lanes that play another of their cells instead (CHORD, STRUM, the wishes of a RATCHET cell).
int PolyrhythmMIDIProcessor::heardCell(int target, int cell) const noexcept
{
    const int instead = getMutation(target, cell);
    return !juce::isPositiveAndBelow(instead, maxSteps) || isLaneMuted(getMutateRow()) ? cell : instead;
}

// ---- v0.25.0 MUTATE (PnordeMutate.h) ----------------------------------------
// WHAT IT DOES: every cell of the MUTATE lane changes other lanes a little, or brings them back (RESTORE).
// HOW IT WORKS: the lanes themselves are never written. `mutations` is a second sheet that lies beside them; the player looks
// there first (the three functions above). A cell begins: playPiece() -> advanceMutation() -> mutateStep() -> mutateOne().
// The dice only depend on the song and on how many cells have gone by. So it is the same every time you play from the start,
// and a clip you drag out changes in the same way.
// HOW TO CHANGE IT: what a lane does with a new idea is in PnordeMutate.h. Which lanes can change: mutateKind().
// BE CAREFUL: the lane has no number an older PNORDE knows. In the song it is an empty row for them (saveMutate()).
int PolyrhythmMIDIProcessor::getMutation(int target, int cell) const noexcept
{
    if (!mutated.load(std::memory_order_relaxed) || !juce::isPositiveAndBelow(target, PnordeMutate::targetCount) || !juce::isPositiveAndBelow(cell, maxSteps)) return PnordeMutate::asWritten;
    return mutations[static_cast<size_t>(target)][static_cast<size_t>(cell)].load(std::memory_order_relaxed);
}
// How a lane changes. none = this lane cannot change, or it is not there.
PnordeMutate::Kind PolyrhythmMIDIProcessor::mutateKind(int target) const noexcept
{
    using M = PnordeMutate;
    if (target == M::chordTarget || target == M::strumTarget) return getChordLaneShown() && (target == M::chordTarget || getStrumShown()) ? M::others : M::none;
    if (target >= 0 && target < baseLanes) return target == 0 ? M::gates : target == 1 ? M::pitches : target == 4 ? M::octaves : M::amounts;
    if (!isOptionalLaneEnabled(target)) return M::none;
    switch (static_cast<PnordeLane::Type>(getOptionalLaneType(target)))
    {
        case PnordeLane::Type::pan: return M::places;
        case PnordeLane::Type::sustain: return M::switches;
        case PnordeLane::Type::midiChannel: return M::numbers;
        case PnordeLane::Type::noteRepeat: return M::rolls;
        case PnordeLane::Type::mutate: return M::none;
        case PnordeLane::Type::ccMacro: case PnordeLane::Type::modWheel: case PnordeLane::Type::expression: case PnordeLane::Type::vibrato: break;
    }
    return M::amounts;
}
// Somebody has changed this cell by hand: from now on you hear what is written in it.
void PolyrhythmMIDIProcessor::playAsWritten(int target, int cell) noexcept
{
    if (juce::isPositiveAndBelow(target, PnordeMutate::targetCount) && juce::isPositiveAndBelow(cell, maxSteps))
        mutations[static_cast<size_t>(target)][static_cast<size_t>(cell)].store(PnordeMutate::asWritten, std::memory_order_relaxed);
}
void PolyrhythmMIDIProcessor::playAsWritten(int target) noexcept
{ for (int cell = 0; cell < maxSteps; ++cell) playAsWritten(target, cell); }
void PolyrhythmMIDIProcessor::forgetTarget(int target) noexcept
{ mutateTargets.fetch_and(~(1 << target), std::memory_order_relaxed); playAsWritten(target); }
// RESTORE: wipe the whole sheet.
void PolyrhythmMIDIProcessor::restoreMutation() noexcept
{
    if (!mutated.exchange(false, std::memory_order_acq_rel)) return;      // from here on nobody looks at the sheet: all lanes are back at the same moment
    for (int target = 0; target < PnordeMutate::targetCount; ++target) playAsWritten(target);
    mutateVersion.fetch_add(1, std::memory_order_relaxed);
}
// The lane goes away, or another song is opened. The music may be changing cells at this very moment. So wait until it has done
// that (some millionths of a second): otherwise a changed cell could stay behind, with no lane left to bring it back.
// The window waits for the music, never the other way round. And never for long, should the music stand still.
void PolyrhythmMIDIProcessor::endMutation() noexcept
{
    mutateLane.store(-1, std::memory_order_seq_cst);
    for (int i = 0; i < 200 && mutating.load(std::memory_order_seq_cst); ++i) juce::Thread::sleep(i < 50 ? 0 : 1);
    mutated.store(true, std::memory_order_relaxed);         // wipe the whole sheet in any case
    restoreMutation();
}
// Which lanes change. The present state is worked out afresh, so you hear at once what a lane does that you have just added.
void PolyrhythmMIDIProcessor::setMutateTargets(int bits) noexcept
{
    bits &= PnordeMutate::allTargets;
    if (const int row = getMutateRow(); row >= 0) bits &= ~(1 << row);
    const int before = mutateTargets.exchange(bits, std::memory_order_relaxed);
    for (int target = 0; target < PnordeMutate::targetCount; ++target)
        if (((before & ~bits) >> target) & 1) playAsWritten(target);
    if (before == bits) return;
    mutateAgain.store(true, std::memory_order_release);
    mutateVersion.fetch_add(1, std::memory_order_relaxed);
}
// REROLL: other dice.
void PolyrhythmMIDIProcessor::setMutateSeed(int seed) noexcept
{
    if (mutateSeed.exchange(PnordeLimits::mutateSeed.keep(seed), std::memory_order_relaxed) != seed) mutateAgain.store(true, std::memory_order_release);
}
// LOCK: nothing changes any more, and what you hear now is saved with the song.
void PolyrhythmMIDIProcessor::setMutateLocked(bool locked) noexcept
{ if (locked != isMutateLocked()) pnordeSetAutomatable(parameters, "pn_mutate_lock", locked ? 1 : 0); }

// Write what you hear now into the lanes. (The window makes one UNDO step of it.)
bool PolyrhythmMIDIProcessor::keepMutation()
{
    using M = PnordeMutate;
    bool any = false;
    // The whole sheet first: whoever writes a cell takes it off the sheet, and new chords bring their STRUM cells along.
    std::array<std::array<int, maxSteps>, M::targetCount> sheet {};
    for (int target = 0; target < M::targetCount; ++target)
        for (int cell = 0; cell < maxSteps; ++cell) sheet[static_cast<size_t>(target)][static_cast<size_t>(cell)] = getMutation(target, cell);
    for (int target = 0; target < M::targetCount; ++target)
    {
        const auto kind = mutateKind(target);
        if (kind == M::none) continue;
        const auto& now = sheet[static_cast<size_t>(target)];
        if (std::all_of(now.begin(), now.end(), [](int value) { return value == M::asWritten; })) continue;
        any = true;
        // Lanes that play another of their cells: that cell as it WAS, not as this loop has just made it.
        const auto chordsBefore = target == M::chordTarget ? copyChordLane() : LaneClip {};
        const auto rollsBefore = kind == M::rolls ? copyLane(target) : LaneClip {};
        std::array<int, maxSteps> strumsBefore {};
        if (target == M::strumTarget) for (int cell = 0; cell < maxSteps; ++cell) strumsBefore[static_cast<size_t>(cell)] = getStrumStep(cell);
        auto chordsAfter = chordsBefore;
        for (int cell = 0; cell < maxSteps; ++cell)
        {
            const int value = now[static_cast<size_t>(cell)];
            if (value == M::asWritten) continue;
            const bool inside = juce::isPositiveAndBelow(value, maxSteps);
            if (target == M::chordTarget)
            {
                if (!inside) continue;
                auto& chord = chordsAfter.chords[static_cast<size_t>(cell)];
                const int strum = chord.strum;
                chord = chordsBefore.chords[static_cast<size_t>(value)];
                chord.strum = strum; chord.slides = 0;                 // its ropes were tied to the chord that stood before it
            }
            else if (target == M::strumTarget) { if (inside) setStrumStep(cell, strumsBefore[static_cast<size_t>(value)]); }
            else if (kind == M::gates) setStepEnabled(cell, value != 0);
            else if (kind == M::rolls)
            {
                if (value >= M::rollOf) setLaneValue(target, cell, value - M::rollOf);
                else if (inside) { setLaneValue(target, cell, rollsBefore.value[static_cast<size_t>(value)]); setRatchetCell(cell, PnordeRatchet::unpackOwn(rollsBefore.rolls[static_cast<size_t>(value)])); }
            }
            else setLaneValue(target, cell, value);
        }
        if (target == M::chordTarget) pasteChordLane(chordsAfter);
    }
    restoreMutation();
    return any;
}

// A place for the lane: one of the six rows for special lanes (the least used one first), else the last CC row.
int PolyrhythmMIDIProcessor::freeMutateRow() const noexcept
{
    for (int row : { sustainRow, panRow, vibratoRow, expressionRow, modRow, channelLane }) if (!isOptionalLaneEnabled(row)) return row;
    return getCustomCCCount() < maxCustomCC ? modRow - 1 : -1;
}
// + ADD LANE. Eight bars: first what you wrote, then a little further away every bar.
int PolyrhythmMIDIProcessor::addMutateLane() noexcept
{
    const int row = getMutateRow() >= 0 ? -1 : freeMutateRow();
    if (row < 0) return -1;
    laneTypes[static_cast<size_t>(row - baseLanes)].store(static_cast<int>(PnordeLane::Type::mutate), std::memory_order_relaxed);
    for (int step = 0; step < maxSteps; ++step) clearCell(row, step);
    laneBegins[static_cast<size_t>(row)].store(0, std::memory_order_relaxed);
    setLaneLength(row, PnordeMutate::usualLength); setLaneStartStep(row, 0); setLaneRotation(row, 0);
    setLaneDivision(row, PnordeMutate::usualDivision); setLaneTiming(row, 0); setLaneDirection(row, 0); setLaneSwing(row, PnordeSwing::straight);
    setLaneName(row, {}); setLaneMuted(row, false); setMutateLocked(false);
    for (int step = 0; step < PnordeMutate::usualLength; ++step) setLaneValue(row, step, step == 0 ? PnordeMutate::restore : PnordeMutate::usualAmount);
    mutateSeed.store(1, std::memory_order_relaxed);
    mutateTargets.store(PnordeMutate::usualTargets, std::memory_order_relaxed);
    mutateLane.store(row, std::memory_order_release);
    mutateAgain.store(true, std::memory_order_release);
    return row;
}
// Everything is again as you wrote it, because nothing else was ever done to it.
void PolyrhythmMIDIProcessor::removeMutateLane() noexcept
{
    const int row = getMutateRow();
    if (row < 0) return;
    endMutation();
    mutateTargets.store(PnordeMutate::usualTargets, std::memory_order_relaxed);
    mutateSeed.store(1, std::memory_order_relaxed);
    setMutateLocked(false);
    // The row is as in a new song, for the next lane that comes here.
    laneTypes[static_cast<size_t>(row - baseLanes)].store(static_cast<int>(PnordeLane::defaultType(row)), std::memory_order_relaxed);
    for (int step = 0; step < maxSteps; ++step) clearCell(row, step);
    setLaneName(row, {}); setLaneMuted(row, false);
    laneBegins[static_cast<size_t>(row)].store(0, std::memory_order_relaxed);
    setLaneLength(row, 16); setLaneStartStep(row, 0); setLaneRotation(row, 0);
    setLaneDivision(row, 2); setLaneTiming(row, 0); setLaneDirection(row, 0); setLaneSwing(row, PnordeSwing::straight);
}

// ---- the same on the audio thread ----
// What the cell of this tick does: nothing (also when its CHANCE or its EVERY Nth TIME says no), so many percent, or RESTORE.
int PolyrhythmMIDIProcessor::mutateCellAt(std::int64_t tick) const noexcept
{
    const int row = getMutateRow();
    if (row < 0) return PnordeMutate::nothing;
    const int begin = getLaneBegin(row), length = getLaneLength(row), direction = getLaneDirection(row);
    const auto position = globalReversePhase.position(row, tick);
    const int cell = PnordeRotation::sourceFrom(PnordePlayback::indexFrom(position, begin, length, direction, getLaneStartStep(row), row), begin, length, getLaneRotation(row));
    const int turns = getCellRounds(row, cell);
    if (!PnordeProbability::passes(getCellProbability(row, cell), row, tick)) return PnordeMutate::nothing;
    if (turns != PnordeRounds::everyTime && !PnordeRounds::plays(turns, PnordeRounds::roundAt(position, PnordeRounds::stepsInRound(begin, length, direction)))) return PnordeMutate::nothing;
    return getLaneValue(row, cell);
}
void PolyrhythmMIDIProcessor::mutateStep(std::int64_t tick, int amount) noexcept
{
    if (amount <= PnordeMutate::nothing) return;
    if (amount >= PnordeMutate::restore) { restoreMutation(); return; }
    const int targets = getMutateTargets();
    for (int target = 0; target < PnordeMutate::targetCount; ++target)
        if ((targets >> target) & 1) mutateOne(target, amount, tick);
    mutateVersion.fetch_add(1, std::memory_order_relaxed);
}
// One lane gets new ideas.
void PolyrhythmMIDIProcessor::mutateOne(int target, int amount, std::int64_t tick) noexcept
{
    using M = PnordeMutate;
    M::Lane lane;
    lane.target = target; lane.kind = mutateKind(target);
    if (lane.kind == M::none) return;
    const bool chords = target == M::chordTarget, strums = target == M::strumTarget;
    lane.first = chords || (strums && getStrumLinked()) ? getLaneBegin(chordRow) : strums ? 0 : getLaneBegin(target);
    lane.end = chords ? getChordLaneLength() : strums ? getStrumLength() : getLaneLength(target);
    lane.low = target == 2 ? 15 : target == 3 ? 8 : lane.kind == M::octaves ? -4 : 0;
    lane.high = lane.kind == M::places ? 127 : lane.kind == M::octaves ? 4 : 100;
    if (lane.kind == M::pitches && mutateScale != getScale())
    {
        mutateScale = getScale();
        mutateHeights.read([this](int tenths) noexcept { return getDisplayedPitchOffsetSemitones(tenths); });
    }
    // Lanes that swap whole cells: every cell stands for the first one with the same content. So a chord is never swapped with itself.
    std::array<std::int16_t, maxSteps> alike {};
    if (lane.kind == M::rolls || lane.kind == M::others)
    {
        const auto same = [&](int a, int b) noexcept
        {
            if (strums) return getStrumStep(a) == getStrumStep(b);
            if (!chords) return getLaneValue(target, a) == getLaneValue(target, b) && ratchetCells[static_cast<size_t>(a)].load(std::memory_order_relaxed) == ratchetCells[static_cast<size_t>(b)].load(std::memory_order_relaxed);
            const int count = getChordNoteCount(a);
            bool equal = count == getChordNoteCount(b) && getChordSemitones(a) == getChordSemitones(b) && getChordOctaves(a) == getChordOctaves(b);
            for (int voice = 0; voice < count && equal; ++voice) equal = getChordNote(a, voice) == getChordNote(b, voice);
            return equal;
        };
        for (int cell = lane.first; cell < lane.end; ++cell)
        {
            int first = lane.first;
            while (first < cell && !(alike[static_cast<size_t>(first)] == first && same(first, cell))) ++first;
            alike[static_cast<size_t>(cell)] = static_cast<std::int16_t>(first);
        }
    }
    auto& sheet = mutations[static_cast<size_t>(target)];
    M::change(lane, amount, static_cast<std::uint32_t>(getMutateSeed()), tick, mutateHeights,
        [&](int cell) noexcept -> int { return lane.kind == M::gates ? (getStepEnabled(cell) ? 1 : 0) : lane.kind == M::rolls || lane.kind == M::others ? alike[static_cast<size_t>(cell)] : getLaneValue(target, cell); },
        [&](int cell) noexcept { return lane.kind == M::pitches ? getPitchCellEnabled(cell) : !chords || getChordNoteCount(cell) > 0; },
        [&](int cell) noexcept { return sheet[static_cast<size_t>(cell)].load(std::memory_order_relaxed); },
        [&](int cell, M::Cell value) noexcept
        {
            sheet[static_cast<size_t>(cell)].store(value, std::memory_order_relaxed);
            if (value != M::asWritten) mutated.store(true, std::memory_order_relaxed);
        });
}
// The song begins again: with what you wrote, or with the version you have locked.
// stopped: your DAW has stopped. Then the version you heard last stays there until the next PLAY. So you can still LOCK it.
void PolyrhythmMIDIProcessor::mutationFromTheTop(bool stopped) noexcept
{
    mutateTick = chordHeardTick = std::numeric_limits<std::int64_t>::min();
    chordHeardNow = chordHeardBefore = -1;
    mutationWaitsFor = -1.0e300;
    mutationIsOver = stopped;
    if (!stopped && !isMutateLocked()) restoreMutation();
}
// At the start of every piece of a block (processBlock() cuts the block where a cell of MUTATE begins): is it time?
void PolyrhythmMIDIProcessor::advanceMutation(double start, double perSample) noexcept
{
    if (getMutateRow() < 0) { mutateTick = std::numeric_limits<std::int64_t>::min(); return; }
    // As long as this is here, endMutation() waits. Then look again: is the lane still there?
    struct Busy
    {
        std::atomic<bool>& now;
        explicit Busy(std::atomic<bool>& flag) noexcept : now(flag) { now.store(true, std::memory_order_seq_cst); }
        ~Busy() { now.store(false, std::memory_order_release); }
    } busy(mutating);
    const int row = mutateLane.load(std::memory_order_seq_cst);
    if (row < 0) return;
    if (std::exchange(mutationIsOver, false) && !isMutateLocked()) restoreMutation();      // it plays again, from the top
    if (start + 1.001 * perSample < mutationWaitsFor) return;       // KEYS: MOVE has turned the clock back a little: no cell comes twice
    const double origin = lanePhaseOrigins[static_cast<size_t>(row)], step = getLaneStepBeats(row);
    const int swing = getLaneSwing(row);
    const auto tick = PnordeSwing::tickAt(start + 1.001 * perSample, origin, step, swing);
    const bool again = mutateAgain.exchange(false, std::memory_order_acq_rel), begins = tick != mutateTick
        && (tick == mutateTick + 1 || PnordeSwing::boundaryAt(tick, origin, step, swing) >= start - 2.0 * perSample);
    mutateTick = tick;
    if (isMutateLocked()) return;
    if (!again) { if (begins) mutateStep(tick, mutateCellAt(tick)); return; }
    // Something has been switched while it plays (other lanes, other dice, another song): what would be on the sheet by now?
    // Everything since the last RESTORE once more. A bound keeps that short, also with very many and very long lanes.
    int cells = 1;
    for (int target = 0; target < PnordeMutate::targetCount; ++target)
        if (((getMutateTargets() >> target) & 1) && mutateKind(target) != PnordeMutate::none)
            cells += target == PnordeMutate::chordTarget ? getChordLaneLength() : target == PnordeMutate::strumTarget ? getStrumLength() : getLaneLength(target);
    auto from = tick;
    for (int left = juce::jlimit(8, 256, 20000 / cells); left > 0 && from > 0 && mutateCellAt(from) != PnordeMutate::restore; --left) --from;
    restoreMutation();
    for (auto t = from; t <= tick; ++t) mutateStep(t, mutateCellAt(t));
}

// The step playing now. The audio thread writes it, the window draws it.
int PolyrhythmMIDIProcessor::getLaneCurrentStep(int row) const noexcept
{
    if (row < 0 || row >= laneCount) return -1;
    return laneCurrentSteps[row].load(std::memory_order_relaxed);
}

// ============================================================================
// PROCESS BLOCK: THE REAL-TIME HEART OF PNORDE
// ============================================================================
// Ableton calls this again and again with a small number of audio samples.
// PNORDE produces MIDI, not sound. This function calculates the note and CC
// messages that fall INSIDE this particular sample block.
//
//   audio         = sound buffer (we clear it because PNORDE makes no audio)
//   midiMessages  = container for MIDI messages sent back to Ableton
//   numSamples    = how many audio samples are in this callback
//
// VERY IMPORTANT: this is the AUDIO THREAD. Avoid locks, reading files,
// resizing vectors, long loops and UI operations here. If it waits too long,
// Ableton can crackle, stop responding or miss scheduled Program changes.
//
// The 'emit' lambda below is just a tiny local function: it schedules one
// message at a specific sample offset, preserving MIDI timing precision.
// Monotonic timestamps are for debugging ONLY; never schedule MIDI from
// wall-clock time. Host musical position remains the timing authority.
static std::uint64_t pnordeDevClockUs() noexcept
{
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<microseconds>(
        steady_clock::now().time_since_epoch()).count());
}

// CHORD's musical clock/length is independent of SEQ's gate pattern.
int PolyrhythmMIDIProcessor::getChordLaneLength() const noexcept
{ return chordLaneLength.load(std::memory_order_relaxed); }

// ---- CHORD LANE: LENGTH AND CLOCK -------------------------------------------
// CHORD walks at its own speed, so one chord can last a bar while the melody runs in 16ths.
// How many chord cells before it starts over.
void PolyrhythmMIDIProcessor::setChordLaneLength(int n) noexcept
{
    chordLaneLength.store(PnordeLimits::laneLength.keep(n), std::memory_order_relaxed);
    setChordLaneStart(getChordLaneStart());
}
// How long one chord cell is.
int PolyrhythmMIDIProcessor::getChordLaneDivision() const noexcept
{ return chordLaneDivision.load(std::memory_order_relaxed); }
// Change it.
void PolyrhythmMIDIProcessor::setChordLaneDivision(int n) noexcept
{ chordLaneDivision.store(PnordeLimits::division.keep(n), std::memory_order_relaxed); }
// Normal, triplet or dotted.
int PolyrhythmMIDIProcessor::getChordLaneTiming() const noexcept
{ return chordLaneTiming.load(std::memory_order_relaxed); }
// Change it.
void PolyrhythmMIDIProcessor::setChordLaneTiming(int n) noexcept
{ chordLaneTiming.store(PnordeLimits::timing.keep(n), std::memory_order_relaxed); }
// The cell it starts with after RESET.
int PolyrhythmMIDIProcessor::getChordLaneStart() const noexcept
{ return juce::jmax(getLaneBegin(chordRow), chordLaneStart.load(std::memory_order_relaxed)); }
// Change it.
void PolyrhythmMIDIProcessor::setChordLaneStart(int n) noexcept
{ chordLaneStart.store(juce::jlimit(0, getChordLaneLength() - 1, n), std::memory_order_relaxed); }
// The chord sounding now.
int PolyrhythmMIDIProcessor::getChordLaneCurrentStep() const noexcept
{ return chordLaneCurrent.load(std::memory_order_relaxed); }

// ---- STRUM (v0.9.0) ----------------------------------------------------------
// LINKED: the STRUM strip uses CHORD's own length / clock / start.
int PolyrhythmMIDIProcessor::getStrumLength() const noexcept
{ return getStrumLinked() ? getChordLaneLength() : strumLength.load(std::memory_order_relaxed); }
// The STRUM lane has its own length and clock when LINK is off.
void PolyrhythmMIDIProcessor::setStrumLength(int n) noexcept
{
    strumLength.store(PnordeLimits::laneLength.keep(n), std::memory_order_relaxed);
    setStrumStart(strumStart.load(std::memory_order_relaxed));
}
// How long one STRUM cell is.
int PolyrhythmMIDIProcessor::getStrumDivision() const noexcept
{ return getStrumLinked() ? getChordLaneDivision() : strumDivision.load(std::memory_order_relaxed); }
// Change it.
void PolyrhythmMIDIProcessor::setStrumDivision(int n) noexcept
{ strumDivision.store(PnordeLimits::division.keep(n), std::memory_order_relaxed); }
// Normal, triplet or dotted.
int PolyrhythmMIDIProcessor::getStrumTiming() const noexcept
{ return getStrumLinked() ? getChordLaneTiming() : strumTiming.load(std::memory_order_relaxed); }
// Change it.
void PolyrhythmMIDIProcessor::setStrumTiming(int n) noexcept
{ strumTiming.store(PnordeLimits::timing.keep(n), std::memory_order_relaxed); }
// The cell it starts with after RESET.
int PolyrhythmMIDIProcessor::getStrumStart() const noexcept
{ return getStrumLinked() ? getChordLaneStart() : strumStart.load(std::memory_order_relaxed); }
// Change it.
void PolyrhythmMIDIProcessor::setStrumStart(int n) noexcept
{ strumStart.store(juce::jlimit(0, strumLength.load(std::memory_order_relaxed) - 1, n), std::memory_order_relaxed); }
// One STRUM cell: rhythm number and options packed into one number (PnordeStrum::patternOf ...).
int PolyrhythmMIDIProcessor::getStrumStep(int step) const noexcept
{
    return juce::isPositiveAndBelow(step, maxSteps)
        ? strumSteps[static_cast<size_t>(step)].load(std::memory_order_relaxed) : 0;
}
// Write one STRUM cell.
void PolyrhythmMIDIProcessor::setStrumStep(int step, int packed) noexcept
{
    if (!juce::isPositiveAndBelow(step, maxSteps) || !PnordeStrum::validPacked(packed)) return;
    playAsWritten(PnordeMutate::strumTarget, step);          // v0.25.0
    strumSteps[static_cast<size_t>(step)].store(packed, std::memory_order_relaxed);
    recountStrumSteps();
}
// Count the used cells, so the audio thread can skip STRUM completely when there are none.
void PolyrhythmMIDIProcessor::recountStrumSteps() noexcept
{
    int used = 0;
    for (const auto& s : strumSteps)
        if (PnordeStrum::patternOf(s.load(std::memory_order_relaxed)) != 0 ||
            PnordeStrum::hasOwnGrid(s.load(std::memory_order_relaxed))) ++used;
    strumActiveSteps.store(used, std::memory_order_relaxed);
}
// How many beats one STRUM cell lasts, all clocks included.
// ---- BASS: what it needs to know (PnordeBass.h) ----
namespace
{
double pnordeCellBeats(int division, int timing, int clock) noexcept
{
    static constexpr double divisionBeats[] {0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0, 128.0};
    static constexpr double timingFactors[] {1.0, 2.0 / 3.0, 1.5};
    static constexpr double globalFactors[] {4.0, 2.0, 1.0, 0.5, 0.25};
    return divisionBeats[juce::jlimit(0, 10, division)] * timingFactors[juce::jlimit(0, 2, timing)] * globalFactors[juce::jlimit(0, 4, clock)];
}
}
double PolyrhythmMIDIProcessor::getLaneStepBeats(int row) const noexcept { return pnordeCellBeats(getLaneDivision(row), getLaneTiming(row), getGlobalClockIndex()); }
double PolyrhythmMIDIProcessor::getBassStepBeats() const noexcept { return pnordeCellBeats(getBassDivision(), getBassTiming(), getGlobalClockIndex()); }
double PolyrhythmMIDIProcessor::getChordStepBeats() const noexcept { return pnordeCellBeats(getChordLaneDivision(), getChordLaneTiming(), getGlobalClockIndex()); }
PnordeBass::Lane PolyrhythmMIDIProcessor::getBassLane() const noexcept
{
    PnordeBass::Lane lane;
    for (int i = 0; i < maxSteps; ++i) lane.cells[static_cast<size_t>(i)] = getBassCell(i);
    lane.length = getBassLength(); lane.step = getBassStepBeats(); lane.swing = getBassSwing(); lane.lowest = getBassLowest();
    return lane;
}
int PolyrhythmMIDIProcessor::getChordStepForTick(std::int64_t tick) const noexcept
{
    const bool reversed = getGlobalReverse() && getChordReverse() == withReverse;
    return PnordePlayback::indexFrom(reversed ? -tick : tick, getLaneBegin(chordRow), getChordLaneLength(), getChordDirection(), getChordLaneStart(), PnordeGlobalReverse::Phase::maxLanes);
}
PnordeBass::Tonality PolyrhythmMIDIProcessor::getBassTonality() const noexcept { return { getKey(), PnordeTheory::scaleNotes(getKey(), getScale()) }; }
// A CHORD step as the bass sees it, moved like its notes are (SEMITONES, KEY, SCALE). COMPOSITION and the chord
// builder write down which chord it is: then the root is known, even when the chord does not contain it (jazz
// pianists leave the root to the bass). Chords you played: PnordeBass::rootOf() finds the root.
PnordeBass::Harmony PolyrhythmMIDIProcessor::getChordHarmony(int step) const noexcept
{
    const int count = juce::jmin(getChordNoteCount(step), static_cast<int>(maxChordNotes));
    if (count <= 0) return {};
    const int scaleNotes = getBassTonality().scale;
    const bool follow = getChordFollowScale(step);
    int played = 0, lowest = 128;
    for (int voice = 0; voice < count; ++voice)
    {
        double cents = 0.0;
        const int note = chordVoicePitch(step, voice, false, 0, follow, cents);
        if (note < 0) continue;
        played |= 1 << (note % 12);
        lowest = juce::jmin(lowest, note);
    }
    if (played == 0) return {};
    PnordeChordBuilderState::Recipe recipe;
    if (!PnordeChordBuilderState::decode(getChordBuilderRecipe(step), recipe))
        return PnordeBass::harmonyOf(PnordeBass::rootOf(played, lowest % 12), played, scaleNotes);
    const auto moved = [&](int pitchClass) noexcept
    {
        const double exact = chordExact(step, 48 + pitchClass % 12);      // its octaves do not matter here
        return exact < 0.0 ? pitchClass % 12 : PnordeBass::pc(static_cast<int>(std::lround(exact)));
    };
    const auto& shape = PnordeChordBuilder::recipes[static_cast<size_t>(juce::jlimit(0, PnordeChordBuilder::qualityCount() - 1, recipe.quality))];
    int notes = 0;
    for (int v = 0; v < shape.voices; ++v)
    {
        int up = shape.intervals[static_cast<size_t>(v)];
        if (up == 7 && PnordeChordExtensions::has(recipe.extensions, PnordeChordExtensions::Flat5)) up = 6;
        else if (up == 7 && PnordeChordExtensions::has(recipe.extensions, PnordeChordExtensions::Sharp5)) up = 8;
        notes |= 1 << moved(recipe.root + up);
    }
    for (unsigned k = 0; k < static_cast<unsigned>(PnordeChordExtensions::Count); ++k)
        if (recipe.extensions & (PnordeChordExtensions::Mask(1) << k)) notes |= 1 << moved(recipe.root + PnordeChordExtensions::options[k].semitones);
    const int root = moved(recipe.root);
    // A power chord is written down as major, but has no third: the scale decides.
    const auto sounds = [&](int up) noexcept { return (played >> ((root + up) % 12) & 1) != 0; };
    if (shape.voices == 3 && recipe.extensions == 0 && !sounds(3) && !sounds(4)) notes = played;
    return PnordeBass::harmonyOf(root, notes, scaleNotes, recipe.bass >= 0 ? moved(recipe.bass) : -1);
}

int PolyrhythmMIDIProcessor::getChordPlayed(int step) const noexcept
{
    int played = 0;
    const bool follow = getChordFollowScale(step);
    for (int voice = 0; voice < juce::jmin(getChordNoteCount(step), static_cast<int>(maxChordNotes)); ++voice)
    {
        double cents = 0.0;
        if (const int note = chordVoicePitch(step, voice, false, 0, follow, cents); note >= 0) played |= 1 << (note % 12);
    }
    return played;
}

double PolyrhythmMIDIProcessor::getStrumStepBeats() const noexcept
{
    static constexpr double divisionBeats[] {0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0, 128.0};
    static constexpr double timingFactors[] {1.0, 2.0 / 3.0, 1.5};
    static constexpr double globalFactors[] {4.0, 2.0, 1.0, 0.5, 0.25};
    return divisionBeats[juce::jlimit(0, 10, getStrumDivision())]
         * timingFactors[juce::jlimit(0, 2, getStrumTiming())]
         * globalFactors[juce::jlimit(0, 4, getGlobalClockIndex())];
}
// How many notes a chord has and how high they are: the STRUM cell draws its lines from this.
PnordeStrum::ChordShape PolyrhythmMIDIProcessor::getChordShape(int step) const noexcept
{
    PnordeStrum::ChordShape shape;
    const int count = juce::jlimit(0, maxChordNotes, getChordNoteCount(step));
    shape.count = count;
    shape.lowest = 127; shape.highest = 0;
    for (int v = 0; v < count; ++v)
    {
        const int n = getChordNote(step, v);
        shape.lowest = juce::jmin(shape.lowest, n);
        shape.highest = juce::jmax(shape.highest, n);
    }
    if (count == 0) shape.lowest = shape.highest = 0;
    PnordeChordBuilderState::Recipe recipe;
    if (PnordeChordBuilderState::decode(getChordBuilderRecipe(step), recipe)) shape.voicingKind = recipe.voicing;
    return shape;
}
// 0..1: how far the current chord has played.
float PolyrhythmMIDIProcessor::getChordLaneProgress() const noexcept
{ return chordLaneProgress.load(std::memory_order_relaxed); }

// Each chord is a fixed-size, allocation-free set of absolute MIDI pitches.
// When editing, publish count=0 before changing notes and publish the final
// count with release semantics. The audio thread never sees half-filled data.
bool PolyrhythmMIDIProcessor::duplicateChordLanePattern() noexcept
{
    const int end = getChordLaneLength(), length = end - getLaneBegin(chordRow);      // v0.23.0: only what plays is doubled
    const int extended = end + length;
    if (extended > maxSteps) return false;
    for (int step = end - length; step < end; ++step)
    {
        const int destination = step + length;
        std::array<int, maxChordNotes> pitches {};
        pitches.fill(-1);
        const int count = juce::jlimit(0, maxChordNotes, getChordNoteCount(step));
        for (int voice = 0; voice < count; ++voice)
            pitches[static_cast<size_t>(voice)] = getChordNote(step, voice);
        // Hide the destination while writing the associated transforms. The
        // audio thread reads only published note counts, not partial chords.
        chordCounts[static_cast<size_t>(destination)].store(0, std::memory_order_release);
        chordSemitones[static_cast<size_t>(destination)].store(getChordSemitones(step));
        chordOctaves[static_cast<size_t>(destination)].store(getChordOctaves(step));
        chordOptions[static_cast<size_t>(destination)].store(
            chordOptions[static_cast<size_t>(step)].load(std::memory_order_relaxed));
        chordRecordedKeys[static_cast<size_t>(destination)].store(getChordRecordedKey(step));
        setChordNotes(destination, pitches, count);
        setChordBuilderRecipe(destination,getChordBuilderRecipe(step));
        setChordSlides(destination, getChordSlides(step));
        copyChordFollow(step, destination);
        if (getStrumLinked())
        {
            setStrumStep(destination, getStrumStep(step));
            setCellProbability(strumRow, destination, getCellProbability(strumRow, step)); setCellRounds(strumRow, destination, getCellRounds(strumRow, step));
        }
    }
    setChordLaneLength(extended);
    recountStrumSteps();
    return true;
}

// Copy complete recorded voicing and metadata. Publish the note count LAST,
// so the audio thread never sees a half-copied chord. Self-copy is a no-op.
bool PolyrhythmMIDIProcessor::copyChordStep(int source, int destination) noexcept
{
    if (!juce::isPositiveAndBelow(source,maxSteps) ||
        !juce::isPositiveAndBelow(destination,maxSteps) || source == destination)
        return false;
    std::array<int,maxChordNotes> pitches {};
    pitches.fill(-1);
    const int count = juce::jlimit(0,maxChordNotes,getChordNoteCount(source));
    for (int i=0; i<count; ++i)
        pitches[static_cast<size_t>(i)] = getChordNote(source,i);
    chordCounts[static_cast<size_t>(destination)].store(0,std::memory_order_release);
    chordSemitones[static_cast<size_t>(destination)].store(getChordSemitones(source));
    chordOctaves[static_cast<size_t>(destination)].store(getChordOctaves(source));
    chordOptions[static_cast<size_t>(destination)].store(
        chordOptions[static_cast<size_t>(source)].load(std::memory_order_relaxed));
    chordRecordedKeys[static_cast<size_t>(destination)].store(getChordRecordedKey(source));
    setChordNotes(destination,pitches,count);
    setChordBuilderRecipe(destination,getChordBuilderRecipe(source));
    setChordSlides(destination, getChordSlides(source));
    copyChordFollow(source, destination);
    return true;
}

// ---- CHORD LANE: THE CHORDS -------------------------------------------------
// Every cell holds up to 12 MIDI notes, a transposition and a few switches.
// How many notes the chord has (0 = empty cell).
int PolyrhythmMIDIProcessor::getChordNoteCount(int step) const noexcept
{
    return juce::isPositiveAndBelow(step, maxSteps)
        ? chordCounts[static_cast<size_t>(step)].load(std::memory_order_acquire) : 0;
}
// One note of it, -1 = there is none.
int PolyrhythmMIDIProcessor::getChordNote(int step, int voice) const noexcept
{
    return juce::isPositiveAndBelow(step, maxSteps) &&
           juce::isPositiveAndBelow(voice, maxChordNotes)
        ? chordNotes[static_cast<size_t>(step)][static_cast<size_t>(voice)].load(std::memory_order_relaxed)
        : -1;
}
// Write a whole chord. Everything that belonged to the old one (recipe, ropes) is cleared.
void PolyrhythmMIDIProcessor::setChordNotes(int step,
    const std::array<int, maxChordNotes>& notes, int count) noexcept
{
    if (!juce::isPositiveAndBelow(step, maxSteps) ||
        !PnordeChordMemory::validChord(notes, count)) return;
    playAsWritten(PnordeMutate::chordTarget, step);          // v0.25.0: what you play in is what you hear
    chordCounts[static_cast<size_t>(step)].store(0, std::memory_order_release);
    // A new raw MIDI recording or CLEAR invalidates the old builder recipe.
    // Copy/duplicate/load explicitly restore it after setting the notes.
    chordBuilderRecipes[static_cast<size_t>(step)].store(0,std::memory_order_relaxed);
    chordSlides[static_cast<size_t>(step)].store(0, std::memory_order_relaxed);
    {   // v0.25.1: they belong to the scale that is set now. (Copies and songs say it better, right after this.)
        const int now = PnordeChordFollow::fromOf(getScale()), from = now == PnordeChordFollow::everyNote ? PnordeChordFollow::unknown : now;
        chordFrom[static_cast<size_t>(step)].store((chordOptions[static_cast<size_t>(step)].load(std::memory_order_relaxed) & 2) != 0 ? from : PnordeChordFollow::unknown, std::memory_order_relaxed);
        chordMatchFrom[static_cast<size_t>(step)].store(getChordMatch() ? from : PnordeChordFollow::unknown, std::memory_order_relaxed);
    }
    for (int voice = 0; voice < maxChordNotes; ++voice)
        chordNotes[static_cast<size_t>(step)][static_cast<size_t>(voice)].store(
            voice < count ? notes[static_cast<size_t>(voice)] : -1,
            std::memory_order_relaxed);
    chordCounts[static_cast<size_t>(step)].store(count, std::memory_order_release);
}
// Remember in which key the chord was made. FOLLOW KEY measures from here.
void PolyrhythmMIDIProcessor::markChordRecordedInCurrentKey(int step) noexcept
{
    if (juce::isPositiveAndBelow(step, maxSteps))
        chordRecordedKeys[static_cast<size_t>(step)].store(getKey(),
            std::memory_order_relaxed);
}

// How the chord was built (root, kind, voicing), so the builder can open it again. 0 = played by hand.
int PolyrhythmMIDIProcessor::getChordBuilderRecipe(int step) const noexcept
{ return juce::isPositiveAndBelow(step,maxSteps) ?
    chordBuilderRecipes[static_cast<size_t>(step)].load(std::memory_order_relaxed) : 0; }
// Store the recipe.
void PolyrhythmMIDIProcessor::setChordBuilderRecipe(int step,int packed) noexcept
{
    if(juce::isPositiveAndBelow(step,maxSteps) &&
       PnordeChordBuilderState::validPacked(packed))
        chordBuilderRecipes[static_cast<size_t>(step)].store(packed,std::memory_order_relaxed);
}
// HEAR: play a few notes once, without touching the song. The COMPOSITION window uses it.
void PolyrhythmMIDIProcessor::hearNotes(const int* notes, int count, int velocity, double seconds) noexcept
{
    count = notes == nullptr ? 0 : juce::jlimit(0, 12, count);
    for (int i = 0; i < count; ++i) hearNote[static_cast<size_t>(i)].store(notes[i], std::memory_order_relaxed);
    hearCount.store(count, std::memory_order_relaxed);
    hearVelocity.store(velocity, std::memory_order_relaxed);
    hearMs.store(juce::roundToInt(seconds * 1000.0), std::memory_order_relaxed);
    hearRequest.fetch_add(1, std::memory_order_release);
}
// The tempo of a preview: MANUAL TEMPO if you use it, else the DAW's.
double PolyrhythmMIDIProcessor::previewBpm() const noexcept
{
    const double bpm = getManualTempoEnabled() ? getManualTempoBpm() : getHostBpm();
    return std::isfinite(bpm) ? juce::jlimit(20.0, 1000.0, bpm) : 120.0;
}
// The ropes: which voice of the chord before slides into which voice of this one (PnordeProgression.h packs them).
std::uint64_t PolyrhythmMIDIProcessor::getChordSlides(int step) const noexcept
{ return juce::isPositiveAndBelow(step, maxSteps) ? chordSlides[static_cast<size_t>(step)].load(std::memory_order_relaxed) : 0; }
// Store the ropes of one chord.
void PolyrhythmMIDIProcessor::setChordSlides(int step, std::uint64_t packed) noexcept
{ if (juce::isPositiveAndBelow(step, maxSteps)) chordSlides[static_cast<size_t>(step)].store(packed, std::memory_order_relaxed); }
// Transpose of this chord, in semitones.
int PolyrhythmMIDIProcessor::getChordSemitones(int step) const noexcept
{ return juce::isPositiveAndBelow(step,maxSteps) ? chordSemitones[static_cast<size_t>(step)].load() : 0; }
// Transpose of this chord, in octaves.
int PolyrhythmMIDIProcessor::getChordOctaves(int step) const noexcept
{ return juce::isPositiveAndBelow(step,maxSteps) ? chordOctaves[static_cast<size_t>(step)].load() : 0; }
// Does the OCTAVE lane move this chord?
bool PolyrhythmMIDIProcessor::getChordFollowOctave(int step) const noexcept
{ return juce::isPositiveAndBelow(step,maxSteps) && (chordOptions[static_cast<size_t>(step)].load() & 1) != 0; }
// Does the global OCTAVE dial move this chord?
bool PolyrhythmMIDIProcessor::getChordMoveOctave(int step) const noexcept
{ return juce::isPositiveAndBelow(step,maxSteps) && (chordOptions[static_cast<size_t>(step)].load() & 4) != 0; }
// Switch that on or off.
void PolyrhythmMIDIProcessor::setChordMoveOctave(int step, bool yes) noexcept
{
    if (!juce::isPositiveAndBelow(step,maxSteps)) return;
    auto& flags=chordOptions[static_cast<size_t>(step)];
    int old=flags.load();
    while(!flags.compare_exchange_weak(old, yes ? old|4 : old&~4)) {}
}
// The note a voice really plays, after transpose, octave and scale.
int PolyrhythmMIDIProcessor::chordVoicePitch(int step, int voice, bool useOctave, int octaveOffset,
                                             bool, double& cents) const noexcept
{
    // The exact pitch (microtonal scales keep their fraction): the MIDI note is the
    // nearest key, `cents` how far the real pitch is from it (MPE / KEYMAP).
    const double exact = chordExact(step, getChordNote(step, voice), useOctave, octaveOffset);
    cents = 0.0;
    if (exact < 0.0) return -1;
    const int nearest = static_cast<int>(std::lround(exact));
    if (nearest < 0 || nearest > 127) return -1;
    cents = 100.0 * (exact - nearest);
    return movedWithOctave(step, nearest);
}
// The same note after the global OCTAVE dial, -1 = out of the MIDI range.
int PolyrhythmMIDIProcessor::movedWithOctave(int step, int midi) const noexcept
{
    // v0.9.4 MOVE WITH OCTAVE: the chord follows the GLOBAL OCTAVE dial.
    if (midi < 0 || !getChordMoveOctave(step)) return midi;
    const int moved = midi + 12 * getGlobalOctave();
    return moved >= 0 && moved <= 127 ? moved : -1;
}
// Is this chord moved into the current key and scale?
bool PolyrhythmMIDIProcessor::getChordFollowScale(int step) const noexcept
{ return juce::isPositiveAndBelow(step,maxSteps) && (getChordMatch() ? !isChordException(step) : (chordOptions[static_cast<size_t>(step)].load() & 2) != 0); }
// v0.25.1: a stored note of this chord as it sounds now: with its SEMITONES and octaves, and in the global KEY and SCALE
// when it goes along with them. (Without the global OCTAVE dial: movedWithOctave().)
double PolyrhythmMIDIProcessor::chordExact(int step, int note, bool useOctave, int octaveOffset) const noexcept
{
    const auto s = static_cast<size_t>(juce::jlimit(0, maxSteps - 1, step));
    const bool match = getChordMatch(), follow = getChordFollowScale(step);
    const int from = (match ? chordMatchFrom : chordFrom)[s].load(std::memory_order_relaxed);
    if (!follow || (!match && from == PnordeChordFollow::unknown))      // as it is written, or a song from before v0.25.1
        return PnordeChordTransform::pitchExact(note, getChordSemitones(step), getChordOctaves(step), useOctave, octaveOffset, follow, getChordRecordedKey(step), getKey(), getScale());
    if (note < 0 || note > 127) return -1.0;
    const double exact = PnordeChordFollow::exact(note + getChordSemitones(step) + 12 * (getChordOctaves(step) + (useOctave ? octaveOffset : 0)),
                                                  getChordRecordedKey(step), from, getKey(), getScale());
    return exact >= -0.5 && exact < 127.5 ? exact : -1.0;
}
// Which scale were the chords of this lane written in? Asked when no chord remembers it.
int PolyrhythmMIDIProcessor::guessChordScale(int scale) const noexcept
{
    std::array<int, 12> counts {};
    for (int s = 0; s < maxSteps; ++s)
        for (int v = 0; v < juce::jmin(getChordNoteCount(s), static_cast<int>(maxChordNotes)); ++v)
            ++counts[static_cast<size_t>((((getChordNote(s, v) - getChordRecordedKey(s)) % 12) + 12) % 12)];
    return PnordeChordFollow::guess(counts, scale);
}
// MATCH KEY. Switched on, every chord finds out where it comes from. Nothing that is stored is lost.
void PolyrhythmMIDIProcessor::setChordMatch(bool on) noexcept
{
    if (on && !getChordMatch())
    {
        const int from = guessChordScale(getScale());
        for (int s = 0; s < maxSteps; ++s)
            if (auto& f = chordMatchFrom[static_cast<size_t>(s)]; f.load() == PnordeChordFollow::unknown && getChordNoteCount(s) > 0) f.store(from);
    }
    chordMatch.store(on, std::memory_order_relaxed);
}
// A generator has written this chord.
void PolyrhythmMIDIProcessor::setChordOwnFollow(int step, bool yes) noexcept
{
    if (!juce::isPositiveAndBelow(step, maxSteps)) return;
    auto& flags = chordOptions[static_cast<size_t>(step)];
    if (yes) flags.fetch_or(2); else flags.fetch_and(~2);
    chordExceptions[static_cast<size_t>(step)].store(false, std::memory_order_relaxed);
}
void PolyrhythmMIDIProcessor::chordWrittenIn(int step, int scale) noexcept
{
    if (!juce::isPositiveAndBelow(step, maxSteps)) return;
    const auto s = static_cast<size_t>(step);
    const int mask = PnordeChordFollow::fromOf(scale), from = mask == PnordeChordFollow::everyNote ? guessChordScale(scale) : mask;
    chordFrom[s].store((chordOptions[s].load() & 2) != 0 ? from : PnordeChordFollow::unknown);
    chordMatchFrom[s].store(getChordMatch() ? from : PnordeChordFollow::unknown);
}
// You are about to turn SCALE. A chord that goes along and does not know its scale yet notes the one it has been in until
// now. Then the way there and back always ends where it began. `old`: a song from before v0.25.1 (PnordeChordFollow.h).
void PolyrhythmMIDIProcessor::beforeScaleTurns() noexcept
{
    int guessed = PnordeChordFollow::unknown;
    const auto from = [&] { if (guessed == PnordeChordFollow::unknown) guessed = guessChordScale(getScale()); return guessed; };
    const int now = PnordeChordFollow::fromOf(getScale());
    for (int step = 0; step < maxSteps; ++step)
    {
        const auto s = static_cast<size_t>(step);
        if (getChordNoteCount(step) == 0) continue;
        if (getChordMatch()) { if (chordMatchFrom[s].load() == PnordeChordFollow::unknown) chordMatchFrom[s].store(from()); }
        else if ((chordOptions[s].load() & 2) != 0 && chordFrom[s].load() == PnordeChordFollow::unknown)
            chordFrom[s].store(PnordeChordFollow::old | (now == PnordeChordFollow::everyNote ? from() : now));
    }
}
void PolyrhythmMIDIProcessor::copyChordFollow(int source, int destination) noexcept
{
    const auto a = static_cast<size_t>(source), b = static_cast<size_t>(destination);
    chordFrom[b].store(chordFrom[a].load()); chordMatchFrom[b].store(chordMatchFrom[a].load()); chordExceptions[b].store(chordExceptions[a].load());
    setCellProbability(chordRow, destination, getCellProbability(chordRow, source)); setCellRounds(chordRow, destination, getCellRounds(chordRow, source));      // v0.25.2
}
// The key it was made in.
int PolyrhythmMIDIProcessor::getChordRecordedKey(int step) const noexcept
{ return juce::isPositiveAndBelow(step,maxSteps) ? chordRecordedKeys[static_cast<size_t>(step)].load() : 0; }
// Transpose in semitones.
void PolyrhythmMIDIProcessor::setChordSemitones(int step, int n) noexcept
{ if (juce::isPositiveAndBelow(step,maxSteps)) chordSemitones[static_cast<size_t>(step)].store(PnordeLimits::chordSemitones.keep(n)); }
// Transpose in octaves.
void PolyrhythmMIDIProcessor::setChordOctaves(int step, int n) noexcept
{ if (juce::isPositiveAndBelow(step,maxSteps)) chordOctaves[static_cast<size_t>(step)].store(PnordeLimits::chordOctaves.keep(n)); }
// Follow the OCTAVE lane, on or off.
void PolyrhythmMIDIProcessor::setChordFollowOctave(int step, bool yes) noexcept
{
    if (!juce::isPositiveAndBelow(step,maxSteps)) return;
    auto& flags=chordOptions[static_cast<size_t>(step)];
    int old=flags.load();
    while(!flags.compare_exchange_weak(old, yes ? old|1 : old&~1)) {}
}
// Follow key and scale, on or off. From now on the current key counts as its own.
// v0.25.1: while MATCH KEY is on, this chord becomes an exception instead (or stops being one).
void PolyrhythmMIDIProcessor::setChordFollowScale(int step, bool yes) noexcept
{
    if (!juce::isPositiveAndBelow(step,maxSteps)) return;
    if (getChordMatch()) { chordExceptions[static_cast<size_t>(step)].store(!yes); return; }
    auto& flags=chordOptions[static_cast<size_t>(step)];
    int old=flags.load();
    while(!flags.compare_exchange_weak(old, yes ? old|2 : old&~2)) {}
    if (yes && !(old&2))
    {
        chordRecordedKeys[static_cast<size_t>(step)].store(getKey());
        chordFrom[static_cast<size_t>(step)].store(guessChordScale(getScale()));      // v0.25.1
    }
    else if (!yes) chordFrom[static_cast<size_t>(step)].store(PnordeChordFollow::unknown);
}

// ---- CHORD LANE: RECORDING --------------------------------------------------
// Hold keys on your keyboard and they become the chord. Nothing changes until FINISH.
// Listen for this cell.
bool PolyrhythmMIDIProcessor::beginChordRecording(int step) noexcept
{
    if (!juce::isPositiveAndBelow(step, maxSteps)) return false;
    chordRecordingStep.store(-1, std::memory_order_release);
    for (auto& velocity : capturedChordVelocities) velocity.store(0, std::memory_order_relaxed);
    capturedChordCount.store(0, std::memory_order_relaxed);
    chordRecordingStep.store(step, std::memory_order_release);
    return true;
}
// How many keys were caught so far.
int PolyrhythmMIDIProcessor::capturedChordNoteCount() const noexcept
{ return capturedChordCount.load(std::memory_order_acquire); }
// Which ones, for the picture in the window.
int PolyrhythmMIDIProcessor::copyCapturedChordNotes(
    std::array<int, maxChordNotes>& output) const noexcept
{
    output.fill(-1);
    int count = 0;
    // Each MIDI pitch is written atomically by processBlock(). Reading is safe
    // on the GUI thread and never blocks the audio thread.
    for (int n = 0; n < 128 && count < maxChordNotes; ++n)
        if (capturedChordVelocities[static_cast<size_t>(n)].load(
                std::memory_order_acquire) != 0)
            output[static_cast<size_t>(count++)] = n;
    return count;
}
// Write the caught keys into the cell.
bool PolyrhythmMIDIProcessor::finishChordRecording() noexcept
{
    const int step = chordRecordingStep.exchange(-1, std::memory_order_acq_rel);
    if (!juce::isPositiveAndBelow(step, maxSteps)) return false;
    std::array<int, maxChordNotes> notes {};
    notes.fill(-1);
    int count = 0;
    for (int n = 0; n < 128 && count < maxChordNotes; ++n)
        if (capturedChordVelocities[static_cast<size_t>(n)].load(std::memory_order_relaxed) != 0)
            notes[static_cast<size_t>(count++)] = n;
    if (count == 0) return false; // empty recording does not destroy a chord
    setChordNotes(step, notes, count);
    // Store the key from recording time. Key/scale following is opt-in.
    chordRecordedKeys[static_cast<size_t>(step)].store(getKey());
    return true;
}
// Stop listening, change nothing.
void PolyrhythmMIDIProcessor::cancelChordRecording() noexcept
{ chordRecordingStep.store(-1, std::memory_order_release); }

// WHAT HAPPENS HERE: REAL-TIME CALLBACK: Ableton invokes this once per audio block. It calculates precisely timed MIDI event offsets. Never use blocking locks, dynamic file IO, UI calls or verbose logging here.
// v0.25.0: nearly always the whole block is played in one go. But when something begins in the middle of it that all players
// have to know at once (a cell of the MUTATE lane, a key with KEYS: MOVE), the block is played in pieces, and the change is
// the start of a new piece. So it comes exactly on its beat, however long the blocks of the DAW are, and a dragged clip is the same.
void PolyrhythmMIDIProcessor::processBlock(
    juce::AudioBuffer<float>& audio, juce::MidiBuffer& midiMessages)
{
    const juce::ScopedNoDenormals noDenormals;
    audio.clear();
    const int all = audio.getNumSamples();
    pieceStart = 0;
    // v0.25.1 (PnordeTransport.h): does the DAW play? And afterwards PNORDE's own clock goes on.
    struct OwnClock
    {
        PolyrhythmMIDIProcessor& p; const int samples; bool daw = false;
        ~OwnClock()
        {
            p.dawPlayedBefore = daw;
            if (p.lastSource != PnordeTransport::itself || !(p.currentSampleRate > 0.0)) return;
            p.ownBeat += samples * p.getHostBpm() / (60.0 * p.currentSampleRate);
            if (!(p.ownBeat < 1.0e9)) p.ownBeat = 0.0;
        }
    } clock { *this, all };
    {
        const auto* head = getPlayHead();
        const auto where = head != nullptr ? head->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo> {};
        clock.daw = where.hasValue() && where->getIsPlaying();
        beatIsFound = clock.daw && !where->getPpqPosition().hasValue();          // LV2: work it out (PnordeBeatFinder.h)
        if (beatIsFound)
        {
            const auto time = where->getTimeInSamples(); const auto bar = where->getBarCount(); const auto tempo = where->getBpm(); const auto meter = where->getTimeSignature();
            foundBeat = beatFinder.find(time.hasValue() ? *time : 0, time.hasValue(), bar.hasValue() ? *bar : 0, bar.hasValue(), tempo.hasValue() ? *tempo : 120.0,
                                        meter.hasValue() ? meter->numerator : 4, meter.hasValue() ? meter->denominator : 4, currentSampleRate, all);
        }
        else beatFinder.forget();
        dawPlays.store(clock.daw, std::memory_order_relaxed);
        if (clock.daw) playsItself.store(false, std::memory_order_relaxed);      // the DAW has taken over. When it stops, it is quiet
        else if (dawPlayedBefore) heldKeys.fresh = false;                        // ... and so it is when you still hold a key
        // The host parameter PLAY was switched on by a knob or a MIDI controller: the same as a click on the button.
        // (Not when a song or a preset has just been loaded: nothing begins to sound by itself.)
        const bool on = getPlayEnabled();
        const int loads = stateLoads.load(std::memory_order_acquire);
        if (on && !playWasOn && !clock.daw && getPlayback() == PnordeTransport::alsoAlone && loads == loadsSeen && (loads & 1) == 0)
            playsItself.store(true, std::memory_order_relaxed);
        playWasOn = on; loadsSeen = loads;
    }
    int length = samplesToNextChange(all, midiMessages, 0);
    if (length >= all) { playPiece(all, midiMessages); return; }
    wholeMidi.clear();
    wholeMidi.swapWith(midiMessages);
    int pieces = 0;
    for (int done = 0; done < all;)
    {
        pieceStart = done;
        pieceMidi.clear();
        pieceMidi.addEvents(wholeMidi, done, done + length < all ? length : -1, -done);
        playPiece(length, pieceMidi);
        midiMessages.addEvents(pieceMidi, 0, -1, done);
        done += length;
        length = ++pieces < 96 ? samplesToNextChange(all - done, wholeMidi, done) : all - done;      // somebody lies on the keyboard: the rest in one go
    }
    pieceStart = 0;
}

// How many samples until something begins that starts a new piece? `left` = not in this block.
// midi, done: the keys of this block, and how many samples of it are over already.
int PolyrhythmMIDIProcessor::samplesToNextChange(int left, const juce::MidiBuffer& midi, int done) const noexcept
{
    const int row = getMutateRow();
    const bool mutates = row >= 0 && !isMutateLocked() && getMutateTargets() != 0;
    const bool moves = getKeysMove().on && !getKeysThru(), keys = moves && chordRecordingStep.load(std::memory_order_acquire) < 0;
    if (left <= 1 || !getPlayEnabled() || songIsUnread() || !(currentSampleRate > 0.0)) return left;
    if (playsWhileKeyIsDown() && !renderTwin && chordRecordingStep.load(std::memory_order_acquire) < 0)
        for (auto i = midi.findNextSamplePosition(done); i != midi.cend(); ++i)
        {   // v0.25.1 HOLD A KEY: a key starts or stops everything, so it is the start of a piece
            const auto m = *i;
            if (m.numBytes < 3 || (m.data[0] & 0xe0) != 0x80) continue;
            if (m.samplePosition <= done) return 1;
            left = juce::jmin(left, m.samplePosition - done);
            break;
        }
    if (!(mutates || moves || moving.behind != 0.0)) return left;
    const auto where = transportNow();
    if (!where.hasValue() || !where->getIsPlaying()) return left;
    const auto tempo = where->getBpm();
    if (!tempo.hasValue() || !std::isfinite(*tempo) || *tempo <= 0.0) return left;
    // The clock of playPiece() (PnordeManualTempo.h), and the restarts it is going to do first.
    const double perSample = (getManualTempoEnabled() ? juce::jlimit(20.0, 300.0, getManualTempoBpm()) : juce::jlimit(1.0, 1000.0, *tempo)) / (60.0 * currentSampleRate);
    const bool top = getResetCounter() != previousResetCounter;
    // ---- KEYS: MOVE: every key begins a new piece, and so does everything it sets going (PnordeKeysMove.h)
    double most = left;
    const auto until = [&most](double samples) noexcept { most = juce::jmin(most, juce::jmax(1.0, samples)); };
    double faster = 1.0;                                     // while the clock catches up it can run twice as fast
    if (moves || moving.behind != 0.0)
    {
        if (keys)
            for (auto i = midi.findNextSamplePosition(done); i != midi.cend(); ++i)
            {
                const auto m = *i;
                if (m.numBytes < 3 || (m.data[0] & 0xe0) != 0x80) continue;      // 0x80 and 0x90: a key goes up or down
                // The very first sample by itself: what comes after it depends on what this key does.
                if (m.samplePosition <= done) return 1;
                until(m.samplePosition - done);
                break;
            }
        if (!top)
        {
            const double behind = moving.behind / perSample, apart = behind - (moves && clipEndPpq >= 1.0e299 ? PnordeKeysMove::later : 0.0);
            if (apart > 0.01) { until(std::ceil(apart)); faster = 2.0; } else if (apart < -0.01) until(std::ceil(-2.0 * apart));
            if (moving.begin && moving.beginAt < PnordeKeysMove::none)
            {
                const double samples = (moving.beginAt - retainedBeatPpq - moving.behind) / perSample;
                if (samples <= 1.001) return 1;
                until(std::floor(samples - 0.001));
            }
            if (moving.lookAgain < PnordeKeysMove::none) until(std::ceil((moving.lookAgain - retainedBeatPpq) / (perSample * faster) - 0.5));
        }
    }
    if (!mutates) return juce::jlimit(1, left, static_cast<int>(most));
    const double start = top ? 0.0 : retainedBeatPpq, step = getLaneStepBeats(row);
    const double origin = top || getLaneResetCounter(row) != previousLaneResetCounters[static_cast<size_t>(row)] ? start : lanePhaseOrigins[static_cast<size_t>(row)];
    const int swing = getLaneSwing(row);
    const auto next = PnordeSwing::tickAt(start + 1.001 * perSample, origin, step, swing) + 1;      // the one before has begun, or begins right now
    const double samples = (PnordeSwing::boundaryAt(next, origin, step, swing) - start) / (perSample * faster);
    // The last sample before it belongs to the new piece already: then no rounding can put its first note into the old one.
    if (samples <= left - 1.0e-6) until(std::floor(samples - 0.001));
    return juce::jlimit(1, left, static_cast<int>(most));
}

// One piece: everything PNORDE plays in these samples.
void PolyrhythmMIDIProcessor::playPiece(const int numSamples, juce::MidiBuffer& midiMessages)
{
    // A stack-local guard records total callback duration, including early
    // returns. Destructor only touches atomics. There is no allocation.
    struct DeveloperAudioScope
    {
        PnordeDeveloperStats::Counters& counters;
        const bool active;
        const std::uint64_t startUs;
        std::uint64_t emitted = 0;
        explicit DeveloperAudioScope(PnordeDeveloperStats::Counters& c) noexcept
            : counters(c), active(c.enabled()),
              startUs(active ? pnordeDevClockUs() : 0) {}
        ~DeveloperAudioScope() noexcept
        {
            if (active)
                counters.recordAudioBlock(pnordeDevClockUs() - startUs, emitted);
        }
    } devScope(developerStats);
    if (devScope.active)
    {
        developerBlockSize.store(numSamples, std::memory_order_relaxed);
        midiBlackBox.beginBlock(numSamples);
        const unsigned programMarker = midiTraceProgramMarker.exchange(0, std::memory_order_acq_rel);
        if (programMarker != 0)
            midiBlackBox.markProgram(static_cast<int>((programMarker >> 8) & 0xff) - 1,
                                     static_cast<int>(programMarker & 0xff) - 1);
    }
    if (numSamples <= 0) return;

    // v0.17.0: a channel message with a value above 127 is no MIDI (a broken driver, a damaged clip).
    // It goes no further: not into a chord, not to the synth.
    {
        const auto isMidi = [](const juce::MidiMessageMetadata& m) noexcept
        {
            if (m.numBytes < 1 || m.data[0] < 0x80) return false;
            for (int i = 1; m.data[0] < 0xf0 && i < m.numBytes; ++i) if (m.data[i] > 127) return false;
            return true;
        };
        bool clean = true;
        for (const auto metadata : midiMessages) clean = clean && isMidi(metadata);
        if (!clean)
        {
            thruScratch.clear();
            for (const auto metadata : midiMessages) if (isMidi(metadata)) thruScratch.addEvent(metadata.data, metadata.numBytes, metadata.samplePosition);
            midiMessages.swapWith(thruScratch);
        }
    }
    // v0.25.1: which keys are down? For HOLD A KEY. Always counted, so the switch works while you hold one.
    for (const auto metadata : midiMessages)
    {
        const auto* d = metadata.data;
        const int kind = d[0] & 0xf0, channel = (d[0] & 0x0f) + 1;
        if (metadata.numBytes < 3) continue;
        if (kind == 0x90 && d[2] > 0) { if (chordRecordingStep.load(std::memory_order_acquire) < 0) heldKeys.press(d[1], channel); }
        else if (kind == 0x80 || kind == 0x90) heldKeys.release(d[1], channel);
        else if (kind == 0xb0 && (d[1] == 120 || d[1] == 123)) heldKeys.clear();
    }
    // Capture incoming MIDI BEFORE generating output or checking host PLAY.
    // A performer may build the chord one note at a time while Ableton is
    // stopped. Never allocate/lock/call the UI from this callback.
    const bool keysThruNow = getKeysThru();
    const auto moveSet = getKeysMove();                      // v0.25.0 KEYS: MOVE (PnordeKeysMove.h)
    const bool movesNow = moveSet.on && !keysThruNow;
    // v0.13.0: while the COMPOSITION window plays a preview, PNORDE's own notes are silent too.
    const bool previewNow = hearLoop.playing();
    const bool ownMuted = keysThruNow || previewNow;
    keyEventCount = 0;
    seqTriggerCount = 0;
    const bool recordingChord = chordRecordingStep.load(std::memory_order_acquire) >= 0;
    if (recordingChord)
    {
        for (const auto metadata : midiMessages)
        {
            const auto& msg = metadata.getMessage();
            if (msg.isNoteOn())
            {
                // First twelve DISTINCT pitches played win. Never silently
                // discard the last note just because it is higher in pitch.
                auto& captured = capturedChordVelocities[static_cast<size_t>(msg.getNoteNumber() & 127)];
                if (captured.load(std::memory_order_relaxed) == 0 &&
                    capturedChordCount.load(std::memory_order_relaxed) < maxChordNotes)
                {
                    captured.store(msg.getVelocity(), std::memory_order_relaxed);
                    capturedChordCount.fetch_add(1, std::memory_order_release);
                }
            }
        }
    }
    // v0.9.1: by default you HEAR the keys you record (CHORD input
    // monitor). With the monitor off, nothing is echoed (old behaviour).
    const bool echo = !recordingChord || getChordInputMonitor();
    // KEYS THRU: take the incoming notes out of the buffer; they are played
    // back below (straight through, or strummed / repeated) on PNORDE's
    // channel so its bends, pressure and CCs apply to them.
    // KEYS: MOVE (v0.25.0): they are not played at all, they say in which key PNORDE plays. (A chord you record goes straight through.)
    const bool takesKeys = echo && (keysThruNow || (movesNow && !recordingChord));
    if (!midiMessages.isEmpty())
    {
        const bool asItIs = echo && !takesKeys;
        thruScratch.clear();
        for (const auto metadata : midiMessages)
        {
            const auto msg = metadata.getMessage();
            if (msg.isNoteOnOrOff())
            {
                // A key that went straight to the synth goes up there, too, whatever KEYS says by then. (Before v0.25.0 its note hung.)
                auto& through = passedOn[static_cast<size_t>(msg.getNoteNumber() & 127)];
                const int bit = 1 << (juce::jlimit(1, 16, msg.getChannel()) - 1);
                const bool ends = msg.isNoteOff() && (through & bit) != 0;
                if (msg.isNoteOff()) through = static_cast<std::uint16_t>(through & ~bit);
                else if (asItIs) through = static_cast<std::uint16_t>(through | bit);
                // v0.25.3: a key PNORDE plays for you goes up when you let go of it, also when you have pressed RECORD in between. (Before, it could hang.)
                const auto key = static_cast<size_t>(msg.getNoteNumber() & 127);
                const bool lastWord = msg.isNoteOff() && (keysPlainSounding[key] || keysHeld[key] > 0);
                if ((takesKeys || lastWord) && keyEventCount < static_cast<int>(keyEvents.size()))
                    keyEvents[static_cast<size_t>(keyEventCount++)] = { metadata.samplePosition, msg.isNoteOn(),
                        msg.getNoteNumber() & 127, msg.isNoteOn() ? msg.getVelocity() & 127 : 0 };
                else if (msg.isNoteOff()) moving.keys.release(msg.getNoteNumber());
                if (!ends) continue;
            }
            else if (!echo) continue;
            else if (movesNow && (msg.isAllNotesOff() || msg.isAllSoundOff())) moving.keys.clear();
            if (!asItIs) thruScratch.addEvent(msg, metadata.samplePosition);
        }
        if (!asItIs) midiMessages.swapWith(thruScratch);
    }
    // ---- KEYS: MOVE: which key counts now? -----------------------------------------
    if (movingKeyForgotten.exchange(false, std::memory_order_acq_rel)) moving.wanted = PnordeKeysMove::never;      // v0.25.1 RESTORE
    if (movesNow)
    {
        for (int i = 0; i < keyEventCount; ++i)
        {
            const auto& k = keyEvents[static_cast<size_t>(i)];
            if (!k.on) moving.keys.release(k.note);
            else if (moving.keys.press(k.note, static_cast<double>(moving.samples + k.sample) / juce::jmax(1.0, currentSampleRate)) == PnordeKeysMove::Keys::fresh)
            { moving.begin = true; moving.beginAt = PnordeKeysMove::none; }
        }
        if (const int key = moving.keys.key(); key >= 0) moving.wanted = key;      // the last one goes on counting when all are up
        if (moveSet.newKey != PnordeKeysMove::startsAgain) moving.begin = false;
        moving.samples += numSamples;
    }
    else if (moving.wasOn) moving.forget();

    const bool external = isExternalMidiOutputActive();
    if (pieceStart == 0) wholeStartMs = juce::Time::getMillisecondCounterHiRes();
    const double blockStartMs = wholeStartMs + 1000.0 * pieceStart / juce::jmax(1.0, currentSampleRate);
    // PNORDE MIDI CABLE: what you ticked goes there and not to the DAW. An export cannot listen to a port, and without a port nothing
    // must get lost: then the DAW gets everything. When this changes, the old way is made quiet first (panicRequested, further down).
    auto* const cable = cableLine.load(std::memory_order_acquire);
    const int usualChannel = getOutputMode() == PnordeTuningOutput::mpe ? 0 : getDefaultMidiChannel();      // what goes out there has the channel of this PNORDE on the cable
    // A channel you picked (MIDI CHANNEL lane, CHANNEL of the bass or the chords) is meant as it is. Say the usual channel is 1 and this
    // PNORDE has 3 on the cable: then "1" must go to 1, and what has no number to 3. So inside PNORDE these two change places
    // (`picked`), and on the way out they change back (`send`). Without notes on the cable, or when both are the same, nothing changes.
    {
        const int wanted = cable != nullptr && PnordeCable::isOn() && cable->isOpen() && !isNonRealtime() ? cablePasses.load(std::memory_order_relaxed) : 0;
        const int swapped = (wanted & PnordeCable::notes) != 0 && usualChannel > 0 && cable->channel() != usualChannel ? cable->channel() : 0;
        if (wanted == cablePassesNow && swapped == cableSwapNow) cableChanges = false;
        else if (wanted == 0 && isNonRealtime()) { cable->letGo(); cablePassesNow = cableSwapNow = 0; cableChanges = false; }
        else if (!cableChanges) { panicRequested.store(true); cableChanges = true; }
        else if (!panicRequested.load()) { cablePassesNow = wanted; cableSwapNow = swapped; cableChanges = false; }
    }
    const int swapChannel = usualChannel > 0 ? cableSwapNow : 0;
    const auto picked = [&](int channel) noexcept { return swapChannel == 0 ? channel : channel == swapChannel ? usualChannel : channel == usualChannel ? swapChannel : channel; };
    bool keysEmitting = false, learnSpeaks = false;
    const int bassPartNow = getBassPart();       // v0.17.0: does this PNORDE play everything, only the bass, or all but the bass?
    const bool onlyBass = bassPartNow == onlyTheBass;
    // v0.24.1: everything PNORDE sends is collected in ownMidi. When the block is finished it goes out, and only then it is
    // decided which keys go up: a key that two players hold goes up with the last of them (PnordeSharedKeys.h).
    int keyPlayer = PnordeSharedKeys::line;                  // who presses the keys that `emit` gets now
    sharedKeys.newBlock();
    ownMidi.clear();
    const auto send = [&](const juce::MidiMessage& inside, int sample)
    {
        if (learnGate.busy() && learnGate.holds(inside.getRawData(), inside.getRawDataSize())) return;      // LEARN: only its controller goes out
        const bool changesBack = swapChannel != 0 && inside.getChannel() == swapChannel;      // you picked the usual channel yourself: see `picked`
        juce::MidiMessage changed;
        if (changesBack) { changed = inside; changed.setChannel(usualChannel); }
        const auto& message = changesBack ? changed : inside;
        if (devScope.active)
        {
            ++devScope.emitted;
            midiBlackBox.recordMidi(message.getRawData(), message.getRawDataSize(), sample);
        }
        if (cablePassesNow != 0)
        {
            const int kind = PnordeCable::kindOf(message.getRawData(), message.getRawDataSize());
            const bool all = kind == PnordeCable::emergency;
            if (all || (cablePassesNow & kind) != 0)
            {
                cable->message(inside.getRawData(), inside.getRawDataSize(), blockStartMs + 1000.0 * sample / juce::jmax(1.0, currentSampleRate), inside.getChannel() == usualChannel ? 0 : message.getChannel());
                if (!all || cablePassesNow == PnordeCable::everything) return;
            }
        }
        if (external)
            externalMidiWorker->enqueue(message,
                blockStartMs + 1000.0 * sample / juce::jmax(1.0, currentSampleRate));
        else
            midiMessages.addEvent(message, sample);
    };
    const auto finishBlock = [&]() noexcept
    {
        const bool changes = sharedKeys.settle();
        if (!changes && !external && cablePassesNow == 0 && !devScope.active && !learnGate.busy() && midiMessages.isEmpty()) midiMessages.data.addArray(ownMidi.data);      // nearly always: all of it at once
        else
        {
            int n = 0;
            for (const auto metadata : ownMidi)
            {
                const auto message = metadata.getMessage();
                if (message.isNoteOnOrOff())
                {
                    const auto what = sharedKeys.what(n++);
                    if (what == PnordeSharedKeys::leaveOut) continue;
                    if (what == PnordeSharedKeys::upFirst) send(juce::MidiMessage::noteOff(message.getChannel(), message.getNoteNumber()), metadata.samplePosition);
                }
                send(message, metadata.samplePosition);
            }
        }
        // A key that nobody holds any more goes up, whatever happened.
        const auto plays = [&](int who, int channel, int note) noexcept
        {
            if (who == PnordeSharedKeys::line) return lineSounds && noteIsActive && activeNote == note && activeChannel == channel;
            if (who == PnordeSharedKeys::bassLane) return bassNote == note && bassNoteChannel == channel;
            return who == PnordeSharedKeys::tape || router.holds(who, channel, note);
        };
        const auto up = [&](int channel, int note) { send(juce::MidiMessage::noteOff(channel, note), numSamples - 1); };
        if (moving.sounding.empty()) { sharedKeys.check(plays, up); return; }
        // v0.25.0 KEYS: MOVE: the key that is down is not the note that is written
        sharedKeys.check([&](int who, int channel, int key) noexcept
        {
            return PnordeKeysMove::moves(who) ? moving.sounding.holds(who, channel, key, [&](int written) { return plays(who, channel, written); }) : plays(who, channel, key);
        }, up);
        moving.sounding.tidy(plays);
    };
    // processBlock has many ways out. This one is taken on all of them.
    struct AtTheEnd { const decltype(finishBlock)& finish; ~AtTheEnd() { finish(); } } atTheEnd { finishBlock };
    const auto emit = [&](const juce::MidiMessage& message, int offset)
    {
        // KEYS THRU: PNORDE's own notes (and per-note pressure) stay silent;
        // every other message (CC, bend, channel pressure ...) still goes out.
        if (ownMuted && !keysEmitting && (message.isNoteOnOrOff() || message.isAftertouch())) return;
        // ONLY THE BASS: everything else stays silent. What ends something always goes out.
        if (onlyBass && !keysEmitting && !message.isNoteOff()
            && !(message.isController() && (message.getControllerNumber() >= 120 || (message.getControllerNumber() == 64 && message.getControllerValue() == 0)))) return;
        // v0.23.0 LEARN: the other controllers hold still while one of them wiggles. Everything else waits in `send`.
        if (!learnSpeaks && (message.isController() || message.isChannelPressure())
            && learn.holds(message.getChannel(), message.isController() ? message.getControllerNumber() : 0,
                           message.isController() ? message.getControllerValue() : message.getChannelPressureValue(), message.isChannelPressure())) return;
        const int sample = juce::jlimit(0, numSamples - 1, offset);
        if (message.isPitchWheel())
        {
            lastPitchWheel.store(message.getPitchWheelValue(), std::memory_order_relaxed);
            pitchWheelSends.fetch_add(1, std::memory_order_relaxed);
        }
        // v0.25.0 KEYS: MOVE: on its way out every note is moved to your key. Its end goes to the key that was really pressed for it.
        const bool list = movesNow || !moving.sounding.empty();
        if (message.isNoteOnOrOff())
        {
            int key = message.getNoteNumber();
            if (keyPlayer == PnordeSharedKeys::line) lineSounds = message.isNoteOn();
            if (list && (PnordeKeysMove::moves(keyPlayer) || keyPlayer == PnordeSharedKeys::everyone))
            {
                key = message.isNoteOn() ? moving.sounding.begin(moving.map, keyPlayer, message.getChannel(), key, message.getVelocity())
                                         : moving.sounding.end(keyPlayer, message.getChannel(), key);
                if (key < 0) return;                         // it is silent (LET GO: STOPS), or its key was taken by a newer note
            }
            sharedKeys.add(sample, message.getChannel(), key, keyPlayer, message.isNoteOn());
            if (key != message.getNoteNumber())
            {
                auto moved = message;
                moved.setNoteNumber(key);
                ownMidi.addEvent(moved, sample);
                return;
            }
        }
        else if (list && message.isAftertouch()
                 && moving.sounding.keysOf(message.getChannel(), message.getNoteNumber(), [&](int key)
                    { ownMidi.addEvent(juce::MidiMessage::aftertouchChange(message.getChannel(), key, message.getAfterTouchValue()), sample); })) return;
        ownMidi.addEvent(message, sample);
    };
    // ---- v0.23.0 LEARN (PnordeLearn.h) ----------------------------------------
    {
        const auto wiggle = [&](int channel, int cc, int value, int sample, bool pressure)
        {
            learnSpeaks = keysEmitting = true;
            emit(pressure ? juce::MidiMessage::channelPressureChange(channel, value) : juce::MidiMessage::controllerEvent(channel, cc, value), sample);
            learnSpeaks = keysEmitting = false;
        };
        int slot = learningNow.load(std::memory_order_relaxed);
        const int wanted = learnWanted.load(std::memory_order_acquire);
        const bool begins = wanted >= 0 && !isNonRealtime();
        if (begins) slot = wanted;
        // It ends after one wiggle, when its lane is gone, and for an export: a file must not be silent.
        const bool ends = learn.active() && !begins && (wanted == PnordeLearn::stopIt || learn.over() || isNonRealtime()
                                                        || slot < 0 || !isOptionalLaneEnabled(baseLanes + slot));
        thruScratch.clear();
        if (ends)
        {
            learnGate.open([&](const std::uint8_t* bytes, int size) { ownMidi.addEvent(bytes, size, 0); });
            thruGate.open([&](const std::uint8_t* bytes, int size) { thruScratch.addEvent(bytes, size, 0); });
            learn.end(wiggle);
            slot = -1;
        }
        else if (begins || (learn.active() && getCustomCCNumber(slot) != learn.controller()))      // the lane got another number: that one now
        {
            const int row = baseLanes + slot, channel = noteIsActive ? activeChannel : getDefaultMidiChannel(), number = getCustomCCNumber(slot);
            learn.begin(channel, number, juce::roundToInt(getLaneValue(row, getLaneStartStep(row)) * 1.27f));
            learnGate.shut(channel, number);
            thruGate.shut(1, -1);
        }
        learn.run(numSamples, currentSampleRate, wiggle);
        learningNow.store(slot, std::memory_order_relaxed);
        if (wanted != -1) { int same = wanted; learnWanted.compare_exchange_strong(same, -1, std::memory_order_acq_rel); }      // a click that came just now counts next time
        if (ends || thruGate.busy())
        {
            for (const auto metadata : midiMessages) if (!thruGate.holds(metadata.data, metadata.numBytes)) thruScratch.addEvent(metadata.data, metadata.numBytes, metadata.samplePosition);
            midiMessages.swapWith(thruScratch);
        }
    }
    // ---- v0.9.4 OUTPUT router ------------------------------------------------
    // Every polyphonic note (block chords, STRUM, OWN-CLOCK chords, KEYS) goes
    // through `router`, which turns OUTPUT + EXPRESS into MIDI.
    const auto routerOut = [&](int kind, int channel, int d1, int d2, int sample)
    {
        using R = PnordeTuningOutput::Router;
        channel = juce::jlimit(1, 16, channel);
        switch (kind)
        {
            case R::noteOnMsg:
                emit(juce::MidiMessage::noteOn(channel, juce::jlimit(0, 127, d1), static_cast<juce::uint8>(juce::jlimit(1, 127, d2))), sample); break;
            case R::noteOffMsg: emit(juce::MidiMessage::noteOff(channel, juce::jlimit(0, 127, d1)), sample); break;
            case R::bendMsg: emit(juce::MidiMessage::pitchWheel(channel, juce::jlimit(0, 16383, d1)), sample); break;
            case R::channelPressureMsg: emit(juce::MidiMessage::channelPressureChange(channel, juce::jlimit(0, 127, d1)), sample); break;
            case R::polyPressureMsg:
                emit(juce::MidiMessage::aftertouchChange(channel, juce::jlimit(0, 127, d1), juce::jlimit(0, 127, d2)), sample); break;
            default: emit(juce::MidiMessage::controllerEvent(channel, juce::jlimit(0, 127, d1), juce::jlimit(0, 127, d2)), sample); break;
        }
    };
    {
        PnordeTuningOutput::Router::Settings rs;
        static constexpr int ranges[] { 2, 12, 24, 48 };
        rs.mode = getOutputMode();
        rs.members = getMpeMembers();
        rs.bendRange = ranges[juce::jlimit(0, 3, getBendRangeIndex())];
        rs.keyPc = getKey();
        rs.divisions = getKeymapDivisions();
        rs.express = getExpress();
        // A lane moves this controller already, or (MPE) TIMBRE moves the brightness of every single note.
        const bool taken = laneMoves(rs.express.cc);
        if (taken || (rs.mode == PnordeTuningOutput::mpe && rs.express.cc == 74)) rs.express.cc = 0;
        rs.seed = 0x5eedu;
        if (rs.mode != router.mode())
        {
            keysEmitting = true;                      // offs always go out
            keyPlayer = PnordeSharedKeys::everyone;
            router.allOff(-1, 0, routerOut);          // old channels / old notes
            keyPlayer = PnordeSharedKeys::line;
            keysEmitting = false;
            mpeZoneConfigured = false;
        }
        const auto& was = router.current();
        if (was.members != rs.members || was.bendRange != rs.bendRange) mpeZoneConfigured = false;
        router.configure(rs);
        // v0.13.0 ALSO MOVES: the controller goes back to its resting place when EXPRESS lets go of it.
        if (router.alsoLeft()) { if (taken) router.forgetAlso(); else router.restAlso(0, routerOut); }
        if (alsoRestLeft > 0 && (alsoRestLeft -= numSamples) <= 0) router.restAlso(0, routerOut);
    }
    // Performer / keys events -> router. source: 0 block chord, 1 STRUM,
    // 2 OWN-CLOCK chords, 3 KEYS THRU. Codes >= 128 are performer extras.
    const auto performerOut = [&](int source, int channel, int sample, double at, bool on, int note, int value)
    {
        // KEYS THRU: PNORDE's own notes stay silent (their note-offs still go out).
        if (source < 3 && ownMuted && on && note < 128) return;
        if (source < 3 && onlyBass && (on || note >= 128)) return;
        keysEmitting = true;
        keyPlayer = source;
        if (note >= PnordeStrum::Performer::noteSlideCode)      // v0.12.0: one note slides (MPE)
            router.setNoteSlide(source, note - PnordeStrum::Performer::noteSlideCode, (value - 8192) / 64.0, sample, routerOut);
        else if (note >= PnordeStrum::Performer::pitchBendCode)
        {
            if (router.mode() == PnordeTuningOutput::mpe)
                router.setSourceBend(source, (value - 8192) * router.current().bendRange / 8191.0, sample, routerOut);
            else emit(juce::MidiMessage::pitchWheel(channel, juce::jlimit(0, 16383, value)), sample);
        }
        else if (note >= PnordeStrum::Performer::polyPressureCode)
        {
            const int key = note - PnordeStrum::Performer::polyPressureCode;
            if (router.mode() == PnordeTuningOutput::standard)
                emit(juce::MidiMessage::aftertouchChange(channel, juce::jlimit(0, 127, router.outNoteOf(source, key) >= 0 ? router.outNoteOf(source, key) : key),
                                                         juce::jlimit(0, 127, value)), sample);
            else router.pressureHint(source, key, value);
        }
        else if (on) router.noteOn(source, channel, note, value, sample, at, routerOut);
        else router.noteOff(source, channel, note, sample, routerOut);
        keyPlayer = PnordeSharedKeys::line;
        keysEmitting = false;
    };
    // ---- v0.12.0 HEAR: chord previews ---------------------------------------
    // v0.13.0: what a preview needs to know about the DAW. Asked only when there is one.
    // The keys you hold (KEYS) move with EXPRESS too, also while the song stands still.
    const bool keysMove = keysThruNow && router.current().express.active() && (keyEventCount > 0 || router.activeCount() > 0);
    const bool previewWork = previewNow || hearLoop.busyNow() || hearingCount > 0 || hearPressureSent || keysMove
        || hearRequest.load(std::memory_order_acquire) != heardRequest;
    double previewTempo = previewBpm(), songBeat = -1.0;     // songBeat < 0 = the song stands still
    bool lanesRun = false;                                   // then the lanes keep EXPRESS moving
    if (previewWork)
        {
            if (const auto where = transportNow())
            {
                const auto tempo = where->getBpm(), beat = where->getPpqPosition();
                if (!getManualTempoEnabled() && tempo.hasValue() && std::isfinite(*tempo) && *tempo > 0.0 && *tempo <= 1000.0) previewTempo = *tempo;
                if (where->getIsPlaying() && beat.hasValue() && std::isfinite(*beat) && *beat >= 0.0 && *beat < 1.0e12)
                {
                    lanesRun = getPlayEnabled() && !songIsUnread();
                    if (!getManualTempoEnabled()) songBeat = pieceStart == 0 ? *beat : *beat + pieceStart * previewTempo / (60.0 * juce::jmax(1.0, currentSampleRate));
                }
            }
        }
    const double previewPerSample = previewTempo / (60.0 * juce::jmax(1.0, currentSampleRate));
    const double hearAt = lanesRun ? retainedBeatPpq : previewNow ? hearLoop.clock() : hearClock;
    {
        const auto silence = [&](int sample)
        {
            for (int i = 0; i < hearingCount; ++i) performerOut(4, getDefaultMidiChannel(), sample, 0.0, false, hearing[static_cast<size_t>(i)], 0);
            hearingCount = 0;
        };
        const auto request = hearRequest.load(std::memory_order_acquire);
        if (request != heardRequest)
        {
            heardRequest = request;
            silence(0);
            const int wanted = juce::jlimit(0, 12, hearCount.load(std::memory_order_relaxed));
            router.clearCents(4);
            for (int i = 0; i < wanted; ++i)
            {
                const int note = hearNote[static_cast<size_t>(i)].load(std::memory_order_relaxed);
                if (!PnordeChordMemory::validMidiNote(note)) continue;
                hearing[static_cast<size_t>(hearingCount++)] = note;
            }
            router.setChord(4, hearing.data(), hearingCount);
            for (int i = 0; i < hearingCount; ++i)
                performerOut(4, getDefaultMidiChannel(), 0, hearAt, true, hearing[static_cast<size_t>(i)], juce::jlimit(1, 127, hearVelocity.load(std::memory_order_relaxed)));
            hearingLeft = static_cast<std::int64_t>(getSampleRate() * 0.001 * juce::jlimit(50, 8000, hearMs.load(std::memory_order_relaxed)));
        }
        else if (hearingCount > 0 && (hearingLeft -= numSamples) <= 0) silence(0);
    }
    // ---- KEYS THRU helpers ------------------------------------------------
    keysChannel = getDefaultMidiChannel();
    const auto keyOut = [&](bool on, int note, int velocity, int offset)
    {
        if (on) router.setChord(3, nullptr, 0);          // plain keys: whatever sounds together is the chord
        performerOut(3, keysChannel, offset, keysMove && !lanesRun ? hearAt : retainedBeatPpq, on, note, velocity);
    };
    const auto keysAllPlainOff = [&](int offset)
    {
        for (int n = 0; n < 128; ++n)
            if (keysPlainSounding[static_cast<size_t>(n)]) { keyOut(false, n, 0, offset); keysPlainSounding[static_cast<size_t>(n)] = false; }
    };
    const auto keysPerformerStop = [&](int offset)
    {
        if (!keysPerformer.active() && !keysPerformer.anythingSounding()) return;
        keysPerformer.stop(0.0, [&](double at, bool on, int note, int value)
        { if (!on || note >= 128) performerOut(3, keysChannel, offset, at, on, note, value); });
        keysStrumTick = -1;
    };
    const auto keysHeldSoundPlain = [&](int offset)
    {
        for (int n = 0; n < 128; ++n)
            if (keysHeld[static_cast<size_t>(n)] > 0 && !keysPlainSounding[static_cast<size_t>(n)])
            { keyOut(true, n, keysHeld[static_cast<size_t>(n)], offset); keysPlainSounding[static_cast<size_t>(n)] = true; }
    };
    const auto keysPublish = [&]()
    {
        int held = 0;
        for (int v : keysHeld) held += v > 0 ? 1 : 0;
        keysHeldPublished.store(held, std::memory_order_relaxed);
    };
    // Leaving KEYS THRU (or KEYS: MOVE): release whatever it was holding.
    if ((previousKeysThru && !keysThruNow) || (moving.wasOn && !movesNow))
    {
        keysPerformerStop(0);
        keysBurstEnd = -1.0;
        keysPendingBegin = -1.0;
        keysAllPlainOff(0);
        keysHeld.fill(0);
        keysPublish();
    }
    previousKeysThru = keysThruNow;
    moving.wasOn = movesNow;
    const auto showMoving = [&]() noexcept                   // for the KEYS button
    {
        movingKey.store(movesNow ? moving.now : PnordeKeysMove::never, std::memory_order_relaxed);
        movingWaits.store(movesNow && moving.silent, std::memory_order_relaxed);
    };
    // Transport stopped (or PNORDE paused): keys simply pass straight through.
    // With KEYS: MOVE, too: so you hear which key you choose for the next PLAY.
    const auto keysPassThroughOnly = [&]()
    {
        moving.now = movesNow ? moving.wanted : PnordeKeysMove::never;
        moving.silent = movesNow && moveSet.letGo == PnordeKeysMove::stops && !moving.keys.any();
        showMoving();
        if (!keysThruNow && !movesNow) return;
        keysBurstEnd = -1.0;
        keysPendingBegin = -1.0;
        if (keysPerformer.active() || keysPerformer.anythingSounding())
        {
            keysPerformerStop(0);
            keysHeldSoundPlain(0);
        }
        for (int i = 0; i < keyEventCount; ++i)
        {
            const auto& k = keyEvents[static_cast<size_t>(i)];
            keysHeld[static_cast<size_t>(k.note)] = k.on ? juce::jmax(1, k.velocity) : 0;
            if (k.on)
            {
                if (keysPlainSounding[static_cast<size_t>(k.note)]) keyOut(false, k.note, 0, k.sample);
                keyOut(true, k.note, k.velocity, k.sample);
                keysPlainSounding[static_cast<size_t>(k.note)] = true;
            }
            else if (keysPlainSounding[static_cast<size_t>(k.note)])
            {
                keyOut(false, k.note, 0, k.sample);
                keysPlainSounding[static_cast<size_t>(k.note)] = false;
            }
        }
        keysPublish();
    };
    if (panicRequested.exchange(false))
    {
        for (int ch = 1; ch <= 16; ++ch)
        {
            emit(juce::MidiMessage::controllerEvent(ch, 64, 0), 0);
            emit(juce::MidiMessage::controllerEvent(ch, 123, 0), 0);
            emit(juce::MidiMessage::controllerEvent(ch, 120, 0), 0);
            emit(juce::MidiMessage::pitchWheel(ch, 8192), 0);
        }
        router.restAlso(0, routerOut);
        router.forgetVoices();                   // v0.24.1: nobody holds a key any more, so sharedKeys ends each of them, also for synths that ignore CC 120 and 123
        moving.sounding.clear();                 // v0.25.0
        noteIsActive = lineSounds = false;
        activeChordCount = 0;
        if (chordsGoOn.exchange(false))
        {   // v0.24.1: a new line was written, it was not the PANIC button. The chord on its own clock begins again right now.
            bandPerformer.stop(0.0, [](double, bool, int, int) {});
            bandLastTick = std::numeric_limits<std::int64_t>::min();
        }
        bassPlayer.stop(0.0, [](double, bool, int, int) {});      // every note was ended just now
        bassPlayer.forget();
        bassNote = -1;
        dedicatedSent.fill(-1); dedicatedSentChannel.fill(-1);
        dedicatedTargetStep.fill(-1); dedicatedController.fill(-1);
        lastCCSent.fill(-1);
    }
    const auto noteOff = [&](int offset)
    {
        if (!noteIsActive) return;
        if (getExperimentalPolyPressure() && getMicroOutputMode() == 1)
            emit(juce::MidiMessage::aftertouchChange(activeChannel, activeNote, 0), offset);
        emit(juce::MidiMessage::noteOff(activeChannel, activeNote), offset);
        noteIsActive = false;
        // No bend is left on an inactive voice. This is emitted after note-off
        // so the released voice does not change pitch before it ends.
        if (activeBend != 8192)
        {
            emit(juce::MidiMessage::pitchWheel(activeChannel, 8192), offset);
            activeBend = 8192;
        }
    };
    // v0.9.0 STRUM: chords played through a pattern are owned by
    // strumPerformer; this silences them (and forgets pending strings).
    const auto strumStop = [&](int offset)
    {
        if (!strumPerformer.active() && !strumPerformer.anythingSounding()) return;
        strumPerformer.stop(0.0, [&](double at, bool on, int note, int value)
        { performerOut(1, strumPerformerChannel, offset, at, on, note, value); });
        router.setSourceBend(1, 0.0, offset, routerOut);
    };
    // v0.9.2 OWN CLOCK chords.
    const auto bandStop = [&](int offset)
    {
        if (!bandPerformer.active() && !bandPerformer.anythingSounding()) return;
        bandPerformer.stop(0.0, [&](double at, bool on, int note, int value)
        { performerOut(2, bandChannel, offset, at, on, note, value); });
        router.setSourceBend(2, 0.0, offset, routerOut);
        bandStrumTick = -1;
    };
    // v0.17.0 BASS: straight to the synth, past the router. EXPRESS and the slides belong to the chords.
    const auto bassOut = [&](int sample, bool on, int note, int velocity)
    {
        keysEmitting = true;                     // it asks here itself whether it may sound
        keyPlayer = PnordeSharedKeys::bassLane;
        if (!on)
        {
            if (bassNote >= 0) emit(juce::MidiMessage::noteOff(bassNoteChannel, bassNote), sample);
            bassNote = -1;
        }
        else if (!ownMuted && bassPartNow != allButTheBass)
        {
            const int out = router.mode() == PnordeTuningOutput::keymap ? PnordeTuningOutput::keymapNote(note, getKey(), getKeymapDivisions()) : note;
            if (out >= 0 && out < 128)
            {
                bassNote = out;
                bassNoteChannel = getBassChannel() == 0 ? getDefaultMidiChannel() : picked(getBassChannel());
                emit(juce::MidiMessage::noteOn(bassNoteChannel, out, static_cast<juce::uint8>(juce::jlimit(1, 127, velocity))), sample);
            }
        }
        keyPlayer = PnordeSharedKeys::line;
        keysEmitting = false;
    };
    const auto bassStop = [&](int offset)
    {
        bassPlayer.stop(0.0, [&](double, bool on, int note, int velocity) { bassOut(offset, on, note, velocity); });
        bassPlayer.forget();
    };
    const auto chordOff = [&](int offset)
    {
        for (int voice = 0; voice < activeChordCount; ++voice)
            performerOut(0, activeChordChannel, offset, 0.0, false, activeChordNotes[static_cast<size_t>(voice)], 0);
        activeChordCount = 0;
        strumStop(offset);
    };
    const auto reset = [&]()
    {
        noteOff(0);
        chordOff(0);
        bandStop(0);
        bassStop(0);
        bassBeat.store(-1.0, std::memory_order_relaxed);
        strumPerformer.forgetLastChord();      // v0.12.0: after a stop there is nothing to slide from
        bandPerformer.forgetLastChord();
        bandLastTick = std::numeric_limits<std::int64_t>::min();
        repeatHitsLeft = 0;
        roller.forget(); bandRoller.forget(); rollChord.on = bandChord.on = false;      // v0.22.0
        lastSeqBoundary = -1.0e300;
        strumStepTick = -1;
        if (activeBend != 8192) emit(juce::MidiMessage::pitchWheel(activeChannel, 8192), 0);
        emit(juce::MidiMessage::channelPressureChange(activeChannel, 0), 0);
        router.forgetPressure();               // v0.13.0: a still EXPRESS shape was silent after a restart
        alsoRestLeft = static_cast<int>(currentSampleRate);   // the controller of EXPRESS goes back to rest when the chord has rung out
        activeBend = 8192;
        lastPressureSent = -1;
        lastAftertouchStep = -1;
        lastSlide = -1;
        hadPreviousPitch = false;
        hasEffectivePitchMemory = false;
        legatoVoice = false;
        lastCCSent.fill(-1); lastCCStep.fill(-1); lastCCNumber.fill(-1);
    lastCCEmitPpq.fill(-1.0e12);
        dedicatedSent.fill(-1); dedicatedSentChannel.fill(-1);
        dedicatedTargetStep.fill(-1); dedicatedController.fill(-1);
        nextModulationPpq = 0.0;
        previousBlockWasPlaying = false;
        previousManualMode = false;
        moving.stopped();                      // v0.25.0 KEYS: MOVE: its clock is the usual one again
        globalReversePhase.reset(getGlobalReverse());
        chordReversePhase.reset(getGlobalReverse() && getChordReverse() == withReverse);
        mpeZoneConfigured = false;
        previousMicroMode = -1;
        hostPlaying.store(false, std::memory_order_relaxed);
        hostPpq.store(retainedBeatPpq, std::memory_order_relaxed);
        hostClockUpdateMs.store(0.0, std::memory_order_relaxed);
        // Do not wipe the lane positions. Pausing must preserve each polymetric phase.
    };

    // PNORDE's own notes fall silent (KEYS THRU was switched on, or a preview starts):
    // end what is sounding now, because its note-offs would be kept back as well.
    if (ownMuted && !previousOwnMuted)
    {
        keysEmitting = true; noteOff(0); keysEmitting = false;
        chordOff(0);
        bandStop(0);
        bassStop(0);
    }
    previousOwnMuted = ownMuted;
    {   // v0.25.0 MUTE: what sounds ends at once, not only when its time is over
        const bool seq = isLaneMuted(0), chords = isLaneMuted(chordRow), line = seq || (isLaneMuted(1) && getChordLaneShown());
        if (line && !lineWasMuted) { noteOff(0); repeatHitsLeft = 0; rollSingle = false; }
        if ((seq && !seqWasMuted) || (chords && !chordsWereMuted)) { chordOff(0); rollChord.on = false; }
        seqWasMuted = seq; lineWasMuted = line; chordsWereMuted = chords;
    }
    // ---- v0.13.0 PREVIEW: a whole progression with its strum (PnordeHearLoop.h) ----
    if (previewWork)
    {
        const int channel = getDefaultMidiChannel();
        const bool mpeNow = getOutputMode() == PnordeTuningOutput::mpe;
        if (previewNow && mpeNow && !mpeZoneConfigured)
        {   // the synth must know how far a bend reaches before the first slide
            router.sendMpeConfiguration(0, routerOut);
            mpeZoneConfigured = true;
        }
        const double blockBeats = numSamples * previewPerSample, clock = hearLoop.clock();
        hearLoop.process(blockBeats, songBeat, [&](double offset, const PnordeHearLoop::Event& e)
        {
            const int sample = juce::jlimit(0, numSamples - 1, static_cast<int>(offset / previewPerSample));
            if (e.part == PnordeHearLoop::bassPart)
            {   // v0.17.0: the BASS tab lets you hear its line with the chords, on the channel of the bass
                keysEmitting = true;
                keyPlayer = PnordeSharedKeys::tape;
                const int low = getBassChannel() == 0 ? channel : picked(getBassChannel());
                emit(e.on ? juce::MidiMessage::noteOn(low, e.code, static_cast<juce::uint8>(juce::jlimit(1, 127, e.value))) : juce::MidiMessage::noteOff(low, e.code), sample);
                keyPlayer = PnordeSharedKeys::line;
                keysEmitting = false;
                return;
            }
            const int source = e.part == PnordeHearLoop::melodyPart ? 5 : 4;
            if (e.code == PnordeHearLoop::chordCode) { const auto& c = hearLoop.chord(e.value); router.setChord(4, c.notes.data(), c.count); return; }
            if (e.code == PnordeHearLoop::pedalCode) { emit(juce::MidiMessage::controllerEvent(mpeNow ? 1 : channel, 64, juce::jlimit(0, 127, e.value)), sample); return; }
            if (e.on && e.code < 128) router.setCents(source, e.code, e.cents);
            performerOut(source, channel, sample, lanesRun ? retainedBeatPpq + offset : clock + offset, e.on, e.code, e.value);
        });
        const bool sounds = hearingCount > 0 || hearLoop.busyNow() || (keysMove && router.activeCount() > 0);
        if (sounds && !lanesRun)
        {   // EXPRESS moves the held notes, as it does while the song plays: about 50 times a second
            const double until = hearAt + blockBeats, every = previewTempo / 3000.0;
            const int pressed = juce::jlimit(0, 127, juce::roundToInt(heardValue(6, juce::jlimit(0, maxSteps - 1, laneCurrentSteps[6].load(std::memory_order_relaxed))) * 1.27f));
            if (nextHearExpress < hearAt || nextHearExpress > until + 1.0) nextHearExpress = hearAt;
            for (int guard = 0; nextHearExpress < until && guard < 512; ++guard, nextHearExpress += every)
            {
                keysEmitting = true;
                router.tick(nextHearExpress, pressed, juce::jlimit(0, numSamples - 1, static_cast<int>((nextHearExpress - hearAt) / previewPerSample)), routerOut);
                keysEmitting = false;
            }
            hearPressureSent = true;
            alsoRestLeft = 0;
        }
        else if (!sounds && hearPressureSent)
        {
            hearPressureSent = false;
            if (!lanesRun && getOutputMode() == PnordeTuningOutput::standard && getExpress().depth > 0)
            { emit(juce::MidiMessage::channelPressureChange(channel, 0), numSamples - 1); router.forgetPressure(); }
            if (!lanesRun) alsoRestLeft = static_cast<int>(currentSampleRate);      // a second later: the end of the chord may ring out first
        }
        hearClock = previewNow ? hearLoop.clock() : hearClock + blockBeats;
    }

    // Trigger counters are absolute host-visible parameters; each change is
    // a restart impulse (suitable for stepped automation in Ableton).
    // Consume while paused too, so RESET immediately sets visual positions to 1.
    const auto backToTheTop = [&](bool stopped)          // RESET, and since v0.15.0 also a stop of the DAW
    {
        reset();
        retainedBeatPpq = 0.0;
        for (int row = 0; row < laneCount; ++row)
        {
            lanePhaseOrigins[row] = 0.0;
            publishedLanePhaseOrigins[row].store(0.0, std::memory_order_relaxed);
            laneCurrentSteps[row].store(getLaneStartStep(row), std::memory_order_relaxed);
        }
        currentStep.store(getLaneStartStep(0), std::memory_order_relaxed);
        probabilityLastTick.fill(std::numeric_limits<std::int64_t>::min());      // v0.25.0: every lane decides anew
        roundsBefore.fill(0); chordRoundsBefore.fill(0); moving.starts = 0;
        if (stopped) moving.wanted = moving.keys.key();      // KEYS: MOVE: the next PLAY is as written, or in the key you hold
        chordLaneOrigin = 0.0;
        chordLaneCurrent.store(getChordLaneStart(), std::memory_order_relaxed);
        hostPpq.store(0.0, std::memory_order_relaxed);
        mutationFromTheTop(stopped);         // v0.25.0
    };
    const int globalReset = getResetCounter();
    if (globalReset != previousResetCounter)
    {
        previousResetCounter = globalReset;
        backToTheTop(false);
    }
    // Individual restarts are applied below when audio starts, or immediately
    // here when paused. The actual phase-origin adjustment is sample-block exact.
    // v0.13.1: silent while a song waits that could not be read. What plays now is not your music.
    const bool canAdvance = getPlayEnabled() && !songIsUnread();
    if (!canAdvance)
    {
        for (int row = 0; row < laneCount; ++row)
        {
            const int counter = getLaneResetCounter(row);
            if (counter == previousLaneResetCounters[row]) continue;
            previousLaneResetCounters[row] = counter;
            lanePhaseOrigins[row] = retainedBeatPpq;
            publishedLanePhaseOrigins[row].store(retainedBeatPpq, std::memory_order_relaxed);
            laneCurrentSteps[row].store(getLaneStartStep(row), std::memory_order_relaxed);
            if (row == 0) currentStep.store(getLaneStartStep(0), std::memory_order_relaxed);
        }
    }
    if (!canAdvance)
    {
        keysPassThroughOnly();
        if (previousPlayEnabled)
        {
            reset();
            if (devScope.active) midiBlackBox.markStop(1); // PNORDE Play OFF
        }
        previousPlayEnabled = false;
        return;
    }
    previousPlayEnabled = true;
    constexpr double divisions[] {0.125, 0.25, 0.5, 1.0, 2.0, 4.0,
                                   8.0, 16.0, 32.0, 64.0, 128.0};
    constexpr double multipliers[] {4.0, 2.0, 1.0, 0.5, 0.25};
    constexpr double timing[] {1.0, 2.0 / 3.0, 1.5};
    // Host stop can span thousands of audio callbacks. Reset MIDI just once
    // instead of emitting redundant pressure resets every silent buffer.
    const auto stopNow = [&]()
    {
        if (previousBlockWasPlaying || noteIsActive || activeChordCount > 0
            || strumPerformer.anythingSounding() || bandPerformer.anythingSounding())
        {
            // v0.25.1: the play button only pauses what plays by itself, as it always did when the DAW plays
            const bool onlyAPause = lastSource == PnordeTransport::itself && !playsWhileKeyIsDown();
            if (previousBlockWasPlaying && getResetOnStop() && !onlyAPause)
            {   // v0.15.0: the next play starts at the first steps
                backToTheTop(true);
                // The PROGRAM lane keeps its part of the song (the program you hear would not fit another
                // cell), but that part starts again too. Otherwise it would change in the middle of a bar.
                const double cell = divisions[getProgramLaneDivision()] * timing[getProgramLaneTiming()] * multipliers[getGlobalClockIndex()];
                if (cell > 1.0e-9) programLaneBeat = programLaneOrigin + std::floor((programLaneBeat - programLaneOrigin) / cell + 1.0e-9) * cell;
                programLaneProgress.store(0.0f, std::memory_order_relaxed);
            }
            else reset();
            if (devScope.active) midiBlackBox.markStop(2); // Ableton transport stop
        }
        else hostPlaying.store(false, std::memory_order_relaxed);
    };
    const auto stopIfNecessary = [&]() { keysPassThroughOnly(); stopNow(); };
    const auto position = transportNow();
    const bool dawNow = dawPlays.load(std::memory_order_relaxed);
    waitsForHeldKey.store(playsWhileKeyIsDown() && !renderTwin && (dawNow || playsAlsoAlone()) && !(position.hasValue() && position->getIsPlaying()), std::memory_order_relaxed);
    if (!position.hasValue() || !position->getIsPlaying())
    {
        // v0.13.0: windows and previews use the DAW's tempo before the song was ever played.
        if (position.hasValue())
            if (const auto tempo = position->getBpm(); tempo.hasValue() && std::isfinite(*tempo) && *tempo > 0.0 && *tempo <= 1000.0 && !getManualTempoEnabled())
                hostBpm.store(*tempo, std::memory_order_relaxed);
        // Keep user lane resets responsive even when the DAW is stopped.
        for (int row = 0; row < laneCount; ++row)
        {
            const int counter = getLaneResetCounter(row);
            if (counter == previousLaneResetCounters[row]) continue;
            previousLaneResetCounters[row] = counter;
            lanePhaseOrigins[row] = retainedBeatPpq;
            publishedLanePhaseOrigins[row].store(retainedBeatPpq, std::memory_order_relaxed);
            laneCurrentSteps[row].store(getLaneStartStep(row), std::memory_order_relaxed);
            if (row == 0) currentStep.store(getLaneStartStep(0), std::memory_order_relaxed);
        }
        stopIfNecessary(); return;
    }
    const auto ppq = position->getPpqPosition();
    const auto bpm = position->getBpm();
    if (const auto signature = position->getTimeSignature())   // v0.9.9: DRAG SEQUENCE counts bars in it
    {
        if (signature->numerator >= 1 && signature->numerator <= 32) hostNumerator.store(signature->numerator, std::memory_order_relaxed);
        if (signature->denominator >= 1 && signature->denominator <= 32) hostDenominator.store(signature->denominator, std::memory_order_relaxed);
    }
    if (!ppq.hasValue() || !bpm.hasValue() || !std::isfinite(*ppq) ||
        std::abs(*ppq) > 1.0e12 || !std::isfinite(*bpm) || *bpm > 1000.0 ||
        *bpm <= 0.0 || !std::isfinite(currentSampleRate) || currentSampleRate <= 0.0)
    { stopIfNecessary(); return; }
    // v0.25.1: it has played by itself until now, and here comes the DAW: that is a new start
    const int source = dawNow || renderTwin ? PnordeTransport::daw : PnordeTransport::itself;
    if (source != lastSource && lastSource != PnordeTransport::nobody)
    {
        if (previousBlockWasPlaying) { lastSource = PnordeTransport::daw; stopNow(); }
        else if (source == PnordeTransport::daw && getResetOnStop()) backToTheTop(true);
    }
    lastSource = source;
    if (movesNow && !previousBlockWasPlaying) keysAllPlainOff(0);      // KEYS: MOVE: from here on your keys are silent, the sequence plays

    constexpr int bendRanges[] {2, 12, 24, 48};
    const bool microtonal = isMicrotonalScaleSelected();
    // v0.9.4: MPE is an OUTPUT mode (not only for microtonal scales).
    const bool mpe = getOutputMode() == PnordeTuningOutput::mpe;
    const bool keymapOut = getOutputMode() == PnordeTuningOutput::keymap;
    // +/-2 is forced for all microtonal scales, including MPE member channel 2.
    // The saved pn_bend parameter is *not* changed (older projects remain intact).
    const int bendRange = mpe ? bendRanges[getBendRangeIndex()]
        : PnordeMicroOutput::bendRange(microtonal, getMicroOutputMode(), bendRanges[getBendRangeIndex()]);
    const double clockMultiplier = multipliers[getGlobalClockIndex()];
    const auto laneDuration = [&](int row)
    {
        return divisions[getLaneDivision(row)] * timing[getLaneTiming(row)] * clockMultiplier;
    };
    const double hostBeat = pieceStart == 0 ? *ppq : *ppq + pieceStart * juce::jlimit(1.0, 1000.0, *bpm) / (60.0 * currentSampleRate);      // the DAW says where the whole block begins
    const auto beats = PnordeManualTempo::advance({
        hostBeat, *bpm, getManualTempoBpm(), currentSampleRate, numSamples,
        getManualTempoEnabled(), previousBlockWasPlaying, previousManualMode,
        previousHostBlockEndPpq, manualBlockEndPpq
    });
    // ---- v0.25.0 KEYS: MOVE, STARTS AGAIN (PnordeKeysMove.h) ----------------------
    const double realPerSample = beats.bpm / (60.0 * currentSampleRate), whole = realPerSample * numSamples;
    // All lanes begin at their first step, right here. Except PROGRAM, the plan of the song, and MUTATE, which would never get on.
    const auto beginAgain = [&](double at)
    {
        noteOff(0); chordOff(0); bandStop(0); bassStop(0);
        strumPerformer.forgetLastChord(); bandPerformer.forgetLastChord();
        bandLastTick = chordHeardTick = std::numeric_limits<std::int64_t>::min();
        chordHeardNow = chordHeardBefore = -1;
        repeatHitsLeft = 0; strumStepTick = -1; lastSeqBoundary = -1.0e300;
        roller.forget(); bandRoller.forget(); rollChord.on = bandChord.on = rollSingle = false;
        hadPreviousPitch = hasEffectivePitchMemory = legatoVoice = false;
        lastCCStep.fill(-1); dedicatedTargetStep.fill(-1);
        for (int row = 0; row < laneCount; ++row)
        {
            if (row == getMutateRow()) continue;
            const auto r = static_cast<size_t>(row);
            const double step = laneDuration(row);
            // EVERY Nth TIME: the round that was playing until now is over, this is the next one. (A key that comes a little late
            // begins on the line before it: what the lane has played since then does not count.)
            const auto before = globalReversePhase.position(row, PnordeSwing::tickAt(at - juce::jmin(0.01, 0.4 * step), lanePhaseOrigins[r], step, getLaneSwing(row)));
            const auto round = PnordeRounds::roundAt(before, PnordeRounds::stepsInRound(getLaneBegin(row), getLaneLength(row), getLaneDirection(row)));
            roundsBefore[r] = PnordeRounds::place(roundsBefore[r] + round + (getGlobalReverse() ? 0 : 1), PnordeRounds::displayCycle);
            lanePhaseOrigins[r] = at;
            publishedLanePhaseOrigins[r].store(at, std::memory_order_relaxed);
            globalReversePhase.resetLane(row);
            probabilityLastTick[r] = std::numeric_limits<std::int64_t>::min();
            probabilityHeldStep[r] = getLaneStartStep(row);
            laneCurrentSteps[r].store(getLaneStartStep(row), std::memory_order_relaxed);
        }
        currentStep.store(getLaneStartStep(0), std::memory_order_relaxed);
        for (int k = 0; k < 2; ++k)
        {   // v0.25.2: the same for CHORD and STRUM
            const bool free = k == 1 && !getStrumLinked();
            const double step = free ? divisions[getStrumDivision()] * timing[getStrumTiming()] * clockMultiplier : divisions[getChordLaneDivision()] * timing[getChordLaneTiming()] * clockMultiplier;
            const auto before = chordReversePhase.position(free ? 1 : 0, PnordeChordClock::tickAt(at - juce::jmin(0.01, 0.4 * step), chordLaneOrigin, step));
            const auto round = PnordeRounds::roundAt(before, free ? PnordeRounds::stepsInRound(0, getStrumLength(), getStrumDirection()) : PnordeRounds::stepsInRound(getLaneBegin(chordRow), getChordLaneLength(), getChordDirection()));
            auto& gone = chordRoundsBefore[static_cast<size_t>(k)];
            gone = PnordeRounds::place(gone + round + (getGlobalReverse() && getChordReverse() == withReverse ? 0 : 1), PnordeRounds::displayCycle);
        }
        chordLaneOrigin = at;
        chordReversePhase.reset(getGlobalReverse() && getChordReverse() == withReverse);
        nextModulationPpq = nextExpressPpq = glideStartPpq = glideEndPpq = pressureStartPpq = pressureEndPpq = previousBlockEndPpq = at;
        mutationWaitsFor = juce::jmax(mutationWaitsFor, retainedBeatPpq);
        moving.starts = (moving.starts + 1) & 0xfffff;       // new dice
        retainedBeatPpq = at;
    };
    if (moving.begin)
    {
        const double now = retainedBeatPpq + moving.behind;  // in the real time
        const bool justNow = moving.beginAt >= PnordeKeysMove::none, plays = previousBlockWasPlaying;
        if (justNow)
        {   // On which line? The nearest one of the song. When the DAW has only just started, right now.
            const double along = getManualTempoEnabled() || source == PnordeTransport::itself ? now - lanePhaseOrigins[0] : hostBeat;
            moving.beginAt = plays ? now - (along - std::round(along / PnordeKeysMove::line) * PnordeKeysMove::line) : now;
        }
        if ((moving.beginAt - now) / realPerSample <= (justNow ? 4.0 : 1.001))
        {
            if (plays || retainedBeatPpq > 0.0) { const double at = moving.beginAt; beginAgain(at); moving.behind = now - at; }      // otherwise they are there already
            moving.begin = false; moving.beginAt = PnordeKeysMove::none;
        }
    }
    // v0.25.1 HOLD A KEY, and the DAW was playing already: the first note comes now, and the clock finds the grid of the song.
    if (!previousBlockWasPlaying && playsWhileKeyIsDown() && dawPlayedBefore && dawNow && !renderTwin && !getManualTempoEnabled())
        moving.behind = PnordeTransport::behindTheSong(hostBeat, retainedBeatPpq - lanePhaseOrigins[0], PnordeKeysMove::line);
    // With KEYS: MOVE PNORDE's clock is a hair behind (`later`). After a restart it can be further away: then it runs faster
    // (or slower) for a moment. In all other songs `length` is `whole`, and everything is as it always was.
    double length = whole;
    if (const double lag = movesNow && clipEndPpq >= 1.0e299 ? PnordeKeysMove::later * realPerSample : 0.0; moving.behind != lag)
    {
        const double wanted = whole + moving.behind - lag;
        length = juce::jlimit(0.5 * whole, 2.0 * whole, wanted);
        moving.behind = length == wanted ? lag : moving.behind + whole - length;
    }
    const double effectiveBpm = length == whole ? beats.bpm : beats.bpm * (length / whole);
    const double perSample = effectiveBpm / (60.0 * currentSampleRate);
    // Independent local beat clock: Ableton can stop, pause or seek without
    // moving the retained lane phases. Tempo changes still take effect immediately.
    const double start = retainedBeatPpq;
    const double end = PnordeRetainedTransport::endOfBlock(start, effectiveBpm, numSamples, currentSampleRate);
    retainedBeatPpq = end;
    // ---- v0.25.0 KEYS: MOVE: which key plays in this piece?
    {
        if (!moving.begin) moving.now = movesNow ? moving.wanted : PnordeKeysMove::never;      // STARTS AGAIN: until then the key before goes on
        moving.silent = movesNow && ((moveSet.letGo == PnordeKeysMove::stops && !moving.keys.any()) || (moving.begin && moving.silent));
        const bool stay = moveSet.notes == PnordeKeysMove::inMyScale && !isMicrotonalScaleSelected() && getOutputMode() != PnordeTuningOutput::keymap;
        auto map = movesNow ? PnordeKeysMove::Map::of(moving.now, getKey(), stay ? getBassTonality().scale : 0xfff, stay,
                                                       getOutputMode() == PnordeTuningOutput::keymap ? getKeymapDivisions() : 12) : PnordeKeysMove::Map {};
        map.silent = moving.silent;
        map.chordsStay = movesNow && moveSet.chords == PnordeKeysMove::stayAsWritten;      // v0.25.1
        const int setNow = movesNow ? moveSet.packed() : 0;
        if (!map.same(moving.map))
        {
            if (moving.now != moving.heard || setNow != moving.before || map.silent != moving.map.silent) moving.pressed = moving.lookAgain = start;      // what sounds goes along (see below)
            else moving.sounding.leaveAlone();               // you have turned KEY or SCALE: that is for the next notes
            moving.map = map;
        }
        moving.heard = moving.now; moving.before = setNow;
        showMoving();
    }
    // Dedicated PROGRAM lane is independent of the 21 musical lanes and
    // continues across scene changes. Trigger at the END of a cell; publish
    // ONLY a tiny atomic request, never XML or locks on the audio thread.
    // Message thread commits the bank at its next timer tick (~8.3 ms at 120 Hz).
    if (programLaneRestartRequested.exchange(false, std::memory_order_acq_rel))
    {
        // Message/host state thread never writes the audio thread's doubles.
        programLaneBeat = 0.0;
        programLaneOrigin = 0.0;
        lastProgramLaneBoundary = -1.0;
    }
    const double progStart = programLaneBeat;
    const double progEnd = progStart + (length == whole ? end - start : whole);
    programLaneBeat = progEnd;
    const double programDuration = divisions[getProgramLaneDivision()] *
        timing[getProgramLaneTiming()] * clockMultiplier;
    if (getProgramLaneEnabled() && std::isfinite(programDuration) && programDuration > 1.0e-9)
    {
        const auto firstTick = PnordeRetainedTransport::nextBoundaryTick(progStart,
            programLaneOrigin, programDuration);
        const auto lastTick = PnordeRetainedTransport::nextBoundaryTick(progEnd,
            programLaneOrigin, programDuration);
        // Bound iteration for pathological host blocks or tempo values.
        for (auto t = firstTick; t < lastTick && t < firstTick + 256; ++t)
        {
            const double at = PnordeRetainedTransport::boundaryAt(t,
                programLaneOrigin, programDuration);
            if (t <= 0 || at < progStart - 1.0e-9 || at >= progEnd - 1.0e-9 ||
                at <= lastProgramLaneBoundary + 1.0e-9) continue;
            lastProgramLaneBoundary = at;
            const int programBegin = getLaneBegin(programRow);
            const int outgoing = programBegin + PnordeProgramLane::completedIndex(
                t, getProgramLaneLength() - programBegin, getProgramLaneStart() - programBegin);
            const int source = PnordeRotation::sourceFrom(outgoing, programBegin,
                getProgramLaneLength(), getProgramLaneRotation());
            const int slot = getProgramLaneValue(source);
            // PROGRAM probability is checked once at the completed cell
            // boundary. A failed roll means NO program request is sent.
            if (slot >= 1 && slot <= programCount && !isLaneMuted(programRow) &&
                PnordeProbability::passes(getCellProbability(laneCount, source),
                                 laneCount, t - 1) &&
                PnordeRounds::plays(getCellRounds(laneCount, source), PnordeRounds::roundAt(t - 1, getProgramLaneLength() - programBegin)))
            {
                if (devScope.active)
                    programRequestTimestampUs.store(pnordeDevClockUs(), std::memory_order_relaxed);
                const auto previousRequest = pendingSequencedProgram.exchange(
                    PnordeProgramRequests::pack(
                        manualProgramEpoch.load(std::memory_order_acquire), slot),
                    std::memory_order_acq_rel);
                developerStats.recordRequest(previousRequest != 0);
            }
        }
        const auto currentTick = PnordeRetainedTransport::tickAt(progEnd,
            programLaneOrigin, programDuration);
        const int len = getProgramLaneLength(), first = getLaneBegin(programRow);
        programLaneCurrent.store(first + PnordeProgramLane::activeIndex(      // v0.25.0: with a BEGINNING marker, the light was on another cell than the one that plays
            currentTick, len - first, getProgramLaneStart() - first), std::memory_order_relaxed);
        const double distance = (progEnd - programLaneOrigin) / programDuration;
        programLaneProgress.store(static_cast<float>(juce::jlimit(0.0, 1.0,
            distance - std::floor(distance))), std::memory_order_relaxed);
        roundsNow[static_cast<size_t>(programRow)].store(PnordeRounds::place(PnordeRounds::roundAt(currentTick, len - getLaneBegin(programRow)), PnordeRounds::displayCycle), std::memory_order_relaxed);
    }
    for (int row = 0; row < laneCount; ++row)
    {
        const int counter = getLaneResetCounter(row);
        if (counter == previousLaneResetCounters[row]) continue;
        previousLaneResetCounters[row] = counter;
        lanePhaseOrigins[row] = start;
        roundsBefore[static_cast<size_t>(row)] = 0;
        globalReversePhase.resetLane(row);
        probabilityLastTick[static_cast<size_t>(row)] = std::numeric_limits<std::int64_t>::min();
        probabilityHeldStep[static_cast<size_t>(row)] = getLaneStartStep(row);
        publishedLanePhaseOrigins[row].store(start, std::memory_order_relaxed);
        laneCurrentSteps[row].store(getLaneStartStep(row), std::memory_order_relaxed);
        if (row == 0)
        {
            // Re-phasing SEQ also ends its currently sounding note safely.
            noteOff(0);
            roller.forget();
            lastSeqBoundary = -1.0e300;
            currentStep.store(getLaneStartStep(0), std::memory_order_relaxed);
            nextModulationPpq = start;
            hadPreviousPitch = false;
            hasEffectivePitchMemory = false;
        }
        lastCCStep.fill(-1);
        dedicatedTargetStep.fill(-1);
    }
    manualBlockEndPpq = beats.end;
    previousHostBlockEndPpq = beats.hostEnd;
    previousManualMode = beats.manualMode;
    constexpr double eps = 1.0e-9;
    hostPlaying.store(true, std::memory_order_relaxed);
    hostPpq.store(start, std::memory_order_relaxed);
    hostClockUpdateMs.store(blockStartMs, std::memory_order_relaxed);
    hostBpm.store(beats.bpm, std::memory_order_relaxed);
    if (previousBlockWasPlaying && std::abs(start - previousBlockEndPpq) >
        juce::jmax(0.01, perSample * numSamples * 2.0))
    {
        noteOff(0);
        roller.forget(); bandRoller.forget();
        hadPreviousPitch = false;
        hasEffectivePitchMemory = false;
        lastCCSent.fill(-1); lastCCStep.fill(-1); lastCCNumber.fill(-1);
    lastCCEmitPpq.fill(-1.0e12);
        dedicatedSent.fill(-1); dedicatedSentChannel.fill(-1);
        dedicatedTargetStep.fill(-1); dedicatedController.fill(-1);
        nextModulationPpq = start;
        glideStartPpq = glideEndPpq = start;
        pressureStartPpq = pressureEndPpq = start;
    }
    // Live global reversal: preserve each lane's currently sounding cell by
    // reflecting its independent tick coordinate at this block boundary.
    // Applied once per block; host automation is block-quantised, never MIDI CC.
    {
        std::array<std::int64_t, laneCount> currentTicks {};
        for (int row = 0; row < laneCount; ++row)
            currentTicks[static_cast<size_t>(row)] = PnordeSwing::tickAt(
                start, lanePhaseOrigins[row], laneDuration(row), getLaneSwing(row));
        globalReversePhase.update(getGlobalReverse(), currentTicks);
    }
    previousBlockWasPlaying = true;
    previousBlockEndPpq = end;

    const auto offsetAt = [&](double at)
    {
        return juce::jlimit(0, numSamples - 1,
            static_cast<int>(std::ceil((at - start) / perSample - eps)));
    };
    // v0.25.0 EVERY Nth TIME: position = where the lane is, counted in steps, after REVERSE.
    const auto roundOf = [&](int row, std::int64_t position) noexcept
    { return roundsBefore[static_cast<size_t>(row)] + PnordeRounds::roundAt(position, PnordeRounds::stepsInRound(getLaneBegin(row), getLaneLength(row), getLaneDirection(row))); };
    const auto itsTurn = [&](int row, int cell, std::int64_t position) noexcept
    {
        const int setting = getCellRounds(row, cell);
        return setting == PnordeRounds::everyTime || PnordeRounds::plays(setting, roundOf(row, position));
    };
    // CHANCE and RANDOM throw their dice for (lane, step). With KEYS: MOVE, STARTS AGAIN the steps begin at 0 with every key:
    // then these are other dice every time. As long as nobody does that, it is simply the number of the lane.
    const auto diceOf = [this, own = getMutateRow(), more = 64 * moving.starts](int row) noexcept { return row == own ? row : row + more; };
    advanceMutation(start, perSample);       // v0.25.0: from here on, everybody asks heardValue(), heardGate() and heardCell()
    const auto stepAt = [&](int row, double at)
    {
        const auto tick = PnordeSwing::tickAt(
            at, lanePhaseOrigins[row], laneDuration(row), getLaneSwing(row));
        // selected = VISIBLE clock location, the answer = ORIGINAL stored cell.
        // Use the stored cell for BOTH the value and probability. They must never
        // separate when a pattern is rotated.
        const auto cellAt = [&](std::int64_t position) noexcept
        {
            const int selected = PnordePlayback::indexFrom(position, getLaneBegin(row),
                getLaneLength(row), getLaneDirection(row), getLaneStartStep(row), diceOf(row));
            return PnordeRotation::sourceFrom(selected, getLaneBegin(row), getLaneLength(row), getLaneRotation(row));
        };
        // Row zero (the note gate) has separate skip-trigger semantics.
        if (row == 0) return cellAt(globalReversePhase.position(row, tick));
        // A modulation lane may be queried 200 times per second, but it
        // makes ONE decision per lane-clock tick: does this cell play (its chance, and every Nth time)?
        // If not, the lane stays on the last cell that played: sample-and-hold.
        const auto r = static_cast<size_t>(row);
        auto& held = probabilityHeldStep[r];
        if (probabilityLastTick[r] != tick)
        {
            // v0.25.0: it must not matter who asks, and when. A lane that is faster than the audio blocks is not asked for every
            // step, and for a note that comes early it is asked ahead of time. So it looks back to the last cell that played.
            const auto last = std::exchange(probabilityLastTick[r], tick);
            const bool goesOn = last != std::numeric_limits<std::int64_t>::min() && last < tick;
            const auto until = juce::jmax(goesOn ? last + 1 : juce::jmin(std::int64_t { 0 }, tick), tick - 1023);
            bool found = false;
            for (auto t = tick; t >= until && !found; --t)
            {
                const auto position = globalReversePhase.position(row, t);
                const int cell = cellAt(position);
                found = itsTurn(row, cell, position) && PnordeProbability::passes(getCellProbability(row, cell), diceOf(row), t);
                if (found) held = cell;
            }
            // Nothing has played yet: the lane rests on the cell it begins with.
            if (!found && (!goesOn || held < getLaneBegin(row) || held >= getLaneLength(row)))
            {
                const auto first = globalReversePhase.position(row, 0);
                held = itsTurn(row, cellAt(first), first) ? getLaneStartStep(row) : cellAt(first);
            }
        }
        return held;
    };
    const auto interpolated = [](double at, double t0, double t1, double from, double to)
    {
        if (t1 <= t0 || at >= t1) return to;
        if (at <= t0) return from;
        const double f = juce::jlimit(0.0, 1.0, (at - t0) / (t1 - t0));
        return from + (to - from) * f;
    };
    const auto bendFor = [&](double semis)
    {
        if (keymapOut) return 8192;   // KEYMAP: the synth's tuning file does the pitch
        const double delta = juce::jlimit(-static_cast<double>(bendRange),
                                           static_cast<double>(bendRange), semis - activeNote);
        return juce::jlimit(0, 16383,
            static_cast<int>(std::lround(8192.0 + delta * 8191.0 / bendRange)));
    };
    // At regular short intervals this updates expression: custom MIDI CCs,
    // aftertouch, pitch bend and the optional dedicated controller lanes.
    // A 'lambda' is a helper function written inside another function.
    // '[&]' lets it reuse local variables such as 'effectiveBpm' and 'emit'.
    const auto sendModulation = [&](double at)
    {
        const int offset = offsetAt(at);
        // v0.9.4 EXPRESS: animate held chord / strum / keys voices every ~20 ms.
        if (at >= nextExpressPpq - 1.0e-9 || nextExpressPpq > at + 1.0)
        {
            nextExpressPpq = at + effectiveBpm / 3000.0;
            const int base = juce::jlimit(0, 127, juce::roundToInt(heardValue(6, stepAt(6, at)) * 1.27f));
            keysEmitting = true;   // EXPRESS of the KEYS voices is wanted in KEYS THRU
            router.tick(at, base, offset, routerOut);
            keysEmitting = false;
            alsoRestLeft = 0;
        }
        // All optional parameter rows use the same PnordeLane model.
        // The MIDI scheduler stays on the audio thread: no dynamic allocation,
        // text lookup or locks when switching between lane roles.
        const int ch = noteIsActive ? activeChannel : getDefaultMidiChannel();
        for (int row = baseLanes; row < laneCount; ++row)
        {
            if (!isOptionalLaneEnabled(row)) continue;
            const int slot = row - baseLanes;
            const int type = getOptionalLaneType(row);
            if (type != lastOptionalType[slot])
            {
                lastOptionalType[slot] = type;
                lastCCSent[slot] = lastCCStep[slot] = lastCCNumber[slot] = -1;
                dedicatedSent[slot * 2] = dedicatedSent[slot * 2 + 1] = -1;
                dedicatedSentChannel[slot * 2] = dedicatedSentChannel[slot * 2 + 1] = -1;
                dedicatedTargetStep[slot * 2] = dedicatedTargetStep[slot * 2 + 1] = -1;
            }
            if (PnordeLane::sendsNothing(type)) continue; // MIDI Channel Select / NOTE REPEAT affect note triggers, MUTATE other lanes.
            if (isLaneMuted(row))
            {   // v0.25.0 MUTE: the lane lets go of its controller. A knob of a MACRO stays where it is, now it is yours. The others go to rest, once.
                const auto rest = [&](int cc, int value)
                { emit(juce::MidiMessage::controllerEvent(dedicatedSentChannel[slot * 2] > 0 ? dedicatedSentChannel[slot * 2] : ch, cc, value), offset); };
                if (laneMovedIt[slot] && type == 3) rest(PnordeLane::vibratoDepthCC, 0);
                else if (laneMovedIt[slot] && type != 0) rest(PnordeLane::cc(static_cast<PnordeLane::Type>(type)), type == 2 ? 127 : type == 4 ? 64 : 0);
                laneMovedIt[slot] = false;
                lastCCSent[slot] = lastCCStep[slot] = lastCCNumber[slot] = -1;
                for (int axis : { 0, 1 }) dedicatedSent[slot * 2 + axis] = dedicatedSentChannel[slot * 2 + axis] = dedicatedTargetStep[slot * 2 + axis] = dedicatedController[slot * 2 + axis] = -1;
                continue;
            }
            const int step = stepAt(row, at);
            const int vertical = heardValue(row, step);
            if (type == 0)
            {
                const int number = getCustomCCNumber(slot);
                // PNORDE MIDI CABLE: to the port, and not to the synth. Never in an export: that runs faster than your DAW can turn a knob.
                auto* const hot = isOnCable(slot) ? cableLine.load(std::memory_order_acquire) : nullptr;
                const int route = (isOnCable(slot) ? 17 : ch) * 128 + number;
                const double target = juce::jlimit(0.0, 127.0, vertical * 127.0 / 100.0);
                const auto valueAt = [&](double t)
                {
                    return interpolated(t, ccStartPpq[slot], ccEndPpq[slot],
                                        ccFrom[slot], ccTo[slot]);
                };
                if (step != lastCCStep[slot] || target != ccTo[slot] ||
                    route != lastCCNumber[slot])
                {
                    const double current = lastCCSent[slot] < 0 ? target : valueAt(at);
                    ccFrom[slot] = current;
                    ccTo[slot] = target;
                    ccStartPpq[slot] = at;
                    ccEndPpq[slot] = at + juce::jmin(10.0 * (effectiveBpm / 60.0),
                        laneDuration(row) * getCCTransitionMs(slot, step) / 100.0);
                    lastCCStep[slot] = step;
                    if (route != lastCCNumber[slot]) lastCCSent[slot] = -1;
                    lastCCNumber[slot] = route;
                }
                const int value = juce::jlimit(0, 127, static_cast<int>(std::lround(valueAt(at))));
                // ------------------------------------------------------------
                // CUSTOM MACRO MIDI FLOOD PROTECTION
                // ------------------------------------------------------------
                // The pitch-bend/aftertouch engine checks movement 200 times
                // per second. CC Macros don't need to send at that same rate:
                // hundreds of little changes from MANY lanes can clog the
                // host MIDI stream or a physical MIDI output device.
                //
                // Keep the original high-resolution glide calculation, but
                // transmit at most about 60 changes/second per Macro inside
                // Ableton (30/second for a potentially slower hardware port).
                // First values and changes of CC/channel routing still send
                // immediately; repeated values are already de-duplicated.
                // If the BPM changes, the interval converts real seconds to
                // beats, because 'at' is measured in quarter-note beats.
                const double ccIntervalBeats = effectiveBpm /
                    (60.0 * (external ? 30.0 : 60.0));
                const double previous = lastCCEmitPpq[slot];
                const bool clockReset = at < previous - 1.0e-8;
                if (value != lastCCSent[slot] &&
                    (lastCCSent[slot] < 0 || clockReset ||
                     at >= previous + ccIntervalBeats - 1.0e-8))
                {
                    if (!isOnCable(slot)) emit(juce::MidiMessage::controllerEvent(ch, number, value), offset);
                    else if (hot != nullptr && !isNonRealtime() && !onlyBass) hot->send(number, value, blockStartMs + 1000.0 * offset / juce::jmax(1.0, currentSampleRate));
                    lastCCSent[slot] = value;
                    lastCCEmitPpq[slot] = at;
                }
                continue;
            }
            const auto emitDedicated = [&](int axis, int cc, int target)
            {
                target = juce::jlimit(0, 127, target);
                const int index = slot * 2 + axis;
                const bool changedRoute = dedicatedController[index] != cc || dedicatedSentChannel[index] != ch;
                const bool changedStep = dedicatedTargetStep[index] != step;
                if (changedRoute || changedStep || std::abs(dedicatedTo[index] - target) > 0.01)
                {
                    const double previous = (changedRoute || dedicatedTargetStep[index] < 0)
                        ? static_cast<double>(target)
                        : interpolated(at, dedicatedStartPpq[index], dedicatedEndPpq[index],
                                       dedicatedFrom[index], dedicatedTo[index]);
                    dedicatedFrom[index] = previous;
                    dedicatedTo[index] = target;
                    dedicatedStartPpq[index] = at;
                    dedicatedEndPpq[index] = at + (type == 5 ? 0.0
                        : PnordeTempoGlide::durationBeats(getOptionalGlide(row, step), laneDuration(row)));
                    dedicatedTargetStep[index] = step;
                    dedicatedController[index] = cc;
                    if (changedRoute) dedicatedSent[index] = -1;
                }
                const int value = juce::jlimit(0, 127, static_cast<int>(std::lround(
                    interpolated(at, dedicatedStartPpq[index], dedicatedEndPpq[index],
                                 dedicatedFrom[index], dedicatedTo[index]))));
                if (dedicatedSent[index] != value || dedicatedSentChannel[index] != ch)
                {
                    emit(juce::MidiMessage::controllerEvent(ch, cc, value), offset);
                    laneMovedIt[slot] = true;
                    dedicatedSent[index] = value;
                    dedicatedSentChannel[index] = ch;
                }
            };
            // STAGE 5 MAINTAINABILITY: One MIDI controller-number definition.
            //
            // Previously these six numbers (1, 11, 76, 77, 10, 64) were
            // typed a SECOND time here even though PnordeLane::cc() already
            // defined them for the editor. Now UI and audio code agree by
            // construction. This does NOT change the targets, output values,
            // message order, update rate, or glide calculations.
            //
            // `Type::` picks a named lane role. `cc(...)` returns the existing
            // controller number as an ordinary integer (no allocation/lock).
            if (type == 1)
                emitDedicated(0, PnordeLane::cc(PnordeLane::Type::modWheel), juce::roundToInt(vertical * 1.27f));
            else if (type == 2)
                emitDedicated(0, PnordeLane::cc(PnordeLane::Type::expression), juce::roundToInt(vertical * 1.27f));
            else if (type == 3)
            {
                emitDedicated(0, PnordeLane::cc(PnordeLane::Type::vibrato), juce::roundToInt(vertical * 1.27f));
                emitDedicated(1, PnordeLane::vibratoDepthCC, juce::roundToInt(getVibratoDepth(step) * 1.27f));
            }
            else if (type == 4)
                emitDedicated(0, PnordeLane::cc(PnordeLane::Type::pan), vertical);
            else if (type == 5)
                emitDedicated(0, PnordeLane::cc(PnordeLane::Type::sustain), vertical >= 50 ? 127 : 0);
        }
        if (!noteIsActive) return;
        const double semis = interpolated(at, glideStartPpq, glideEndPpq,
                                          glideFromSemis, glideToSemis);
        const int bend = bendFor(semis);
        if (bend != activeBend)
        {
            emit(juce::MidiMessage::pitchWheel(activeChannel, bend), offset);
            activeBend = bend;
        }
        const int afterStep = stepAt(6, at);
        if (afterStep != lastAftertouchStep)
        {
            const double current = interpolated(at, pressureStartPpq,
                pressureEndPpq, pressureFrom, pressureTo);
            pressureFrom = current;
            pressureTo = heardValue(6, afterStep) * 127.0 / 100.0;
            pressureStartPpq = at;
            // Negative sentinel restores v0.5.4's automatic timing in old projects.
            pressureEndPpq = at + PnordeAftertouchGlide::durationBeats(
                getAftertouchGlide(afterStep), effectiveBpm, laneDuration(6));
            lastAftertouchStep = afterStep;
        }
        const int pressure = juce::jlimit(0, 127, static_cast<int>(std::lround(
            interpolated(at, pressureStartPpq, pressureEndPpq, pressureFrom, pressureTo))));
        if (pressure != lastPressureSent)
        {
            // MPE pressure is per-member-channel Channel Pressure. Polyphonic
            // Key Pressure is a distinct, optional compatibility event.
            emit(juce::MidiMessage::channelPressureChange(activeChannel, pressure), offset);
            // Independent optional Poly Key Pressure, not an MPE synonym.
            // Standard channel pressure remains the default for compatibility.
            if (getExperimentalPolyPressure() || getOutputMode() == PnordeTuningOutput::polyAT
                || getOutputMode() == PnordeTuningOutput::keymap)
                emit(juce::MidiMessage::aftertouchChange(activeChannel, activeNote, pressure), offset);
            lastPressureSent = pressure;
        }

    };

    // MPE lower zone consists of master channel 1 and a single member channel 2.
    // Configure zone and member bend range only on mode entry, never every block.
    const int microModeNow = mpe ? 1 : 0;
    if (previousMicroMode != microModeNow)
    {
        noteOff(0);
        mpeZoneConfigured = false;
        previousMicroMode = microModeNow;
        lastCCSent.fill(-1);
        dedicatedSent.fill(-1);
        lastPressureSent = -1;
    }
    if (mpe && !mpeZoneConfigured)
    {
        // v0.9.4: RPN 0,6 lower MPE zone with N member channels (2..1+N) and
        // RPN 0,0 member bend range = the BEND dial (MPE default +/-48). The
        // SEQ melody voice keeps member 2; chords / strums / keys use 3..
        router.sendMpeConfiguration(0, routerOut);
        mpeZoneConfigured = true;
    }

    const double chordStepDuration = divisions[getChordLaneDivision()] *
        timing[getChordLaneTiming()] * clockMultiplier;
    const double strumStepDuration = divisions[getStrumDivision()] *
        timing[getStrumTiming()] * clockMultiplier;
    // v0.14.0: REVERSE turns CHORD and STRUM round at the cell they are on, like the other lanes.
    const bool chordsReversed = getGlobalReverse() && getChordReverse() == withReverse;
    {
        std::array<std::int64_t, PnordeGlobalReverse::Phase::maxLanes> ticks {};
        ticks[0] = PnordeChordClock::tickAt(start + 1.0e-7, chordLaneOrigin, chordStepDuration);
        ticks[1] = PnordeChordClock::tickAt(start + 1.0e-7, chordLaneOrigin, strumStepDuration);
        chordReversePhase.update(chordsReversed, ticks);
    }
    const int chordRandomRow = diceOf(PnordeGlobalReverse::Phase::maxLanes), strumRandomRow = chordRandomRow + 1;   // each its own dice
    const auto chordStepAtBeat = [&](double at) noexcept -> int
    {
        return PnordePlayback::indexFrom(chordReversePhase.position(0, PnordeChordClock::tickAt(at, chordLaneOrigin, chordStepDuration)), getLaneBegin(chordRow),
                                              getChordLaneLength(), getChordDirection(), getChordLaneStart(), chordRandomRow);
    };
    // v0.25.2 CHANCE and EVERY Nth TIME: does the chord play that the lane is on then? Whoever asks, and how often, gets the same answer.
    const bool chordWishes = cellsWithWishes(chordRow) > 0, strumWishes = cellsWithWishes(strumRow) > 0;
    const auto passesFor = [&](int row, std::int64_t tick, const auto& placeOf, const auto& cellOf, int inRound, int before, int dice, const auto& goesOn) noexcept -> bool
    {
        const auto place = placeOf(tick);
        const int cell = cellOf(place), turns = getCellRounds(row, cell), chance = getCellProbability(row, cell);
        if (turns != PnordeRounds::everyTime && !PnordeRounds::plays(turns, before + PnordeRounds::roundAt(place, inRound))) return false;
        if (chance >= 100) return true;
        auto first = tick;                                    // where this long chord began: there it threw its dice
        for (int at_ = cell, n = 0; n < 2 * maxSteps; ++n)
        {
            const auto earlier = placeOf(first - 1);
            const int cellBefore = cellOf(earlier);
            if (std::abs(cellBefore - at_) != 1 || PnordeRounds::roundAt(earlier, inRound) != PnordeRounds::roundAt(place, inRound) || !goesOn(cellBefore, at_)) break;
            at_ = cellBefore; --first;
        }
        return PnordeProbability::passes(chance, dice, first);
    };
    const auto chordPlaysAt = [&](double at) noexcept -> bool
    {
        if (!chordWishes) return true;
        return passesFor(chordRow, PnordeChordClock::tickAt(at, chordLaneOrigin, chordStepDuration), [&](std::int64_t t) noexcept { return chordReversePhase.position(0, t); },
            [&](std::int64_t p) noexcept { return PnordePlayback::indexFrom(p, getLaneBegin(chordRow), getChordLaneLength(), getChordDirection(), getChordLaneStart(), chordRandomRow); },
            PnordeRounds::stepsInRound(getLaneBegin(chordRow), getChordLaneLength(), getChordDirection()), chordRoundsBefore[0], chordRandomRow + 2,
            [&](int a, int b) noexcept { return chordGoesOn(a, b); });
    };
    // v0.25.0 MUTATE: the chord you hear there. (chordStepAtBeat() is where the lane is, and there its light stays.)
    const auto chordHeardAt = [&](double at) noexcept { return heardCell(PnordeMutate::chordTarget, chordStepAtBeat(at)); };
    const bool chordsSwap = getMutateRow() >= 0 && ((getMutateTargets() >> PnordeMutate::chordTarget) & 1) != 0;
    const auto chordBegins = [&](double at, int cell) noexcept       // which chord sounded before this one? Its ropes are tied to it
    {
        const auto tick = PnordeChordClock::tickAt(at, chordLaneOrigin, chordStepDuration);
        if (!chordsSwap || tick == chordHeardTick) return;
        chordHeardTick = tick; chordHeardBefore = chordHeardNow; chordHeardNow = cell;
    };
    // The ropes of a chord (PnordeChordMemory::slideOf) were tied to the chord before it. When that is
    // not the one that sounded last, the rope is taken from its other end, or there is none.
    const auto ropeOf = [&](double at, int cell, int voice) noexcept -> int
    {
        if (chordWishes && !chordPlaysAt(at - chordStepDuration)) return 0;      // v0.25.2: the chord before it sat out
        if (getChordDirection() == PnordePlayback::forward && !chordsReversed && !chordsSwap)
            return PnordeChordMemory::slideOf(getChordSlides(cell), voice);
        const int count = getChordLaneLength(), last = chordsSwap && chordHeardBefore >= 0 ? chordHeardBefore : chordStepAtBeat(at - chordStepDuration);
        const auto after = [&](int step) noexcept { return step + 1 >= count ? getLaneBegin(chordRow) : step + 1; };
        if (after(last) == cell) return PnordeChordMemory::slideOf(getChordSlides(cell), voice);
        if (after(cell) == last)
            for (int v = 0; v < getChordNoteCount(last); ++v)
                if (const int from = PnordeChordMemory::slideOf(getChordSlides(last), v); from != 0 && getChordNote(last, v) + from == getChordNote(cell, voice)) return -from;
        return 0;
    };
    chordLaneCurrent.store(chordStepAtBeat(end), std::memory_order_relaxed);
    chordLaneProgress.store(PnordeChordClock::progressAt(
        end, chordLaneOrigin, chordStepDuration), std::memory_order_relaxed);
    // ---- STRUM clock (v0.9.0): shares CHORD's origin; LINKED = same clock.
    const bool strumLinkedNow = getStrumLinked();
    const auto strumPlace = [&](double at) noexcept
    { return chordReversePhase.position(strumLinkedNow ? 0 : 1, PnordeChordClock::tickAt(at, chordLaneOrigin, strumStepDuration)); };
    const auto strumStepAtBeat = [&](double at) noexcept -> int
    {
        return PnordePlayback::indexFrom(strumPlace(at), strumLinkedNow ? getLaneBegin(chordRow) : 0, getStrumLength(), strumLinkedNow ? getChordDirection() : getStrumDirection(),
                                              getStrumStart(), strumLinkedNow ? chordRandomRow : strumRandomRow);
    };
    const auto strumPlaysAt = [&](double at) noexcept -> bool       // v0.25.2: its chance, and every Nth time
    {
        if (!strumWishes) return true;
        const int begin = strumLinkedNow ? getLaneBegin(chordRow) : 0, way = strumLinkedNow ? getChordDirection() : getStrumDirection();
        return passesFor(strumRow, PnordeChordClock::tickAt(at, chordLaneOrigin, strumStepDuration), [&](std::int64_t t) noexcept { return chordReversePhase.position(strumLinkedNow ? 0 : 1, t); },
            [&](std::int64_t p) noexcept { return PnordePlayback::indexFrom(p, begin, getStrumLength(), way, getStrumStart(), strumLinkedNow ? chordRandomRow : strumRandomRow); },
            PnordeRounds::stepsInRound(begin, getStrumLength(), way), chordRoundsBefore[strumLinkedNow ? 0 : 1], chordRandomRow + 3,
            [&](int a, int b) noexcept { return strumGoesOn(a, b); });
    };
    // A strum that sits out is HOLD (0): the chord sounds, or rings on.
    const auto strumHeardAt = [&](double at) noexcept { return strumPlaysAt(at) ? getStrumStep(heardCell(PnordeMutate::strumTarget, strumStepAtBeat(at))) : 0; };      // v0.25.0 MUTATE
    {   // for the signs in the cells: which round is it now?
        const auto show = [&](int row, std::int64_t place, int inRound, int before) { roundsNow[static_cast<size_t>(row)].store(PnordeRounds::place(before + PnordeRounds::roundAt(place, inRound), PnordeRounds::displayCycle), std::memory_order_relaxed); };
        const double now = juce::jmax(start, end - 1.0e-7);
        show(chordRow, chordReversePhase.position(0, PnordeChordClock::tickAt(now, chordLaneOrigin, chordStepDuration)), PnordeRounds::stepsInRound(getLaneBegin(chordRow), getChordLaneLength(), getChordDirection()), chordRoundsBefore[0]);
        show(strumRow, strumPlace(now), strumLinkedNow ? PnordeRounds::stepsInRound(getLaneBegin(chordRow), getStrumLength(), getChordDirection()) : PnordeRounds::stepsInRound(0, getStrumLength(), getStrumDirection()), chordRoundsBefore[strumLinkedNow ? 0 : 1]);
    }
    // "Play patterns backwards": never, always, or whenever the lane is on its way back.
    const auto strumReadsBack = [&](double at) noexcept -> bool
    {
        const int wish = getStrumBackwards();
        return wish == strumsAlwaysBack || (wish == strumsWithChords && PnordePlayback::goesBack(strumPlace(at), getStrumLength() - (strumLinkedNow ? getLaneBegin(chordRow) : 0),
            strumLinkedNow ? getChordDirection() : getStrumDirection(), chordsReversed));
    };
    strumCurrent.store(strumStepAtBeat(end), std::memory_order_relaxed);
    strumProgress.store(PnordeChordClock::progressAt(
        end, chordLaneOrigin, strumStepDuration), std::memory_order_relaxed);
    const bool strumOn = strumInUse();
    const double strumBeatsPerMs = effectiveBpm / 60000.0;
    // v0.9.3 HUMAN feel. The seed is the song position, so a render is
    // repeatable but every bar is played a little differently.
    const auto humaniseSetup = [&](PnordeStrum::Performer::Setup& setup)
    {
        setup.humanise = getStrumHumanise();
        setup.groove = getStrumGroove();
        setup.grooveDepth = getStrumGrooveDepth();
        setup.balance = getVoiceBalance();
        setup.noteLength = getStrumNoteLength();   // v0.13.1
        setup.backwards = strumReadsBack(setup.start + 1.0e-7);   // v0.14.0
        setup.feel = getHumanFeel();
        setup.meter = getStrumMeter();   // v0.9.8: accents follow the bar's grouping
        setup.driftSeed = 0x50d0u;   // one song-wide drift curve (a pure function of song time)
        setup.seed = static_cast<std::uint32_t>(static_cast<std::int64_t>(std::llround(setup.start * 96.0)));
        constexpr int ranges[] {2, 12, 24, 48};
        setup.slideRange = getStrumSlides() && (!isMicrotonalScaleSelected() || getOutputMode() == PnordeTuningOutput::mpe)
            ? ranges[juce::jlimit(0, 3, getEffectiveBendRangeIndex())] : 0;
        setup.polyPressure = (getExperimentalPolyPressure() || PnordeTuningOutput::perNotePressure(getOutputMode()))
                             && setup.humanise > 0;
        // KEYMAP has no pitch bend: no slides there.
        if (getOutputMode() == PnordeTuningOutput::keymap) setup.slideRange = 0;
        setup.noteBends = getOutputMode() == PnordeTuningOutput::mpe;
        setup.bendRange = isMicrotonalScaleSelected() || getOutputMode() == PnordeTuningOutput::keymap
            ? 0 : ranges[juce::jlimit(0, 3, getEffectiveBendRangeIndex())];
    };
    const auto emitStrum = [&](double at, bool on, int note, int velocity)
    { performerOut(1, strumPerformerChannel, offsetAt(at), at, on, note, velocity); };
    // When the STRUM step changes under a held chord, switch pattern there.
    // (Not while a NOTE REPEAT burst owns the performer: strumStepTick < 0.)
    const auto nextStrumStepPpq = [&]() noexcept -> double
    {
        if (!strumPerformer.active() || strumStepTick < 0 || strumStepDuration <= 1.0e-9) return end + 1.0;
        return chordLaneOrigin + static_cast<double>(strumStepTick + 1) * strumStepDuration + strumMoved;
    };
    // v0.9.1: a pattern's slot is a real note value at the song's tempo
    // (scaled by the global clock like every lane), with optional swing.
    const auto strumGridFor = [&](int packed) noexcept -> double
    {
        return PnordeStrum::gridBeats(PnordeStrum::gridOf(packed)) * clockMultiplier;
    };
    const auto strumSwingFor = [&](int packed) noexcept -> double
    {
        const int lane = getStrumSwing();
        return lane > 0 ? lane / 100.0 : PnordeStrum::pattern(PnordeStrum::patternOf(packed)).swing;
    };
    // LOCK: bar = the pattern clock runs from the CHORD lane's origin (bar 1),
    // step = it restarts at the STRUM step that contains `at`.
    const auto strumOriginFor = [&](double at) noexcept -> double
    {
        if (getStrumLock() == 0 || strumStepDuration <= 1.0e-9) return chordLaneOrigin;
        // v0.13.1 fix: a block can begin a hair before the step (7.9999999 instead of 8). Without the
        // tiny extra, the chord then got the step before it and began in the middle of its rhythm.
        return chordLaneOrigin + static_cast<double>(PnordeChordClock::tickAt(
            at + 1.0e-7, chordLaneOrigin, strumStepDuration)) * strumStepDuration;
    };
    // The NOTE REPEAT lane's value for a SEQ trigger (0 = lane off / no repeat).
    const auto noteRepeatValueAt = [&](double at) noexcept -> int
    {
        if (getRatchet().on) return 0;                       // v0.22.0: a RATCHET rolls by its own clock (see below)
        for (int optionalRow = baseLanes; optionalRow < laneCount; ++optionalRow)
            if (isOptionalLaneEnabled(optionalRow) && !isLaneMuted(optionalRow)
                && getOptionalLaneType(optionalRow) == static_cast<int>(PnordeLane::Type::noteRepeat))
                return juce::jmin(PnordeRatchet::usualMost, heardValue(optionalRow, stepAt(optionalRow, at)));
        return 0;
    };
    const double seqDuration = laneDuration(0);
    const int seqLength = getLaneLength(0);
    const double seqOrigin = lanePhaseOrigins[0];
    // Re-read swing at each block (host automation is block-granular). Only
    // odd SEQ boundaries move; incoming note events stay sample-accurate.
    const int seqSwing = getLaneSwing(0);
    // 200 Hz bend/pressure sampling; event offsets remain sample-accurate.
    const double modInterval = juce::jmax(perSample, effectiveBpm / 12000.0);
    if (nextModulationPpq < start || nextModulationPpq > end + 1.0)
        nextModulationPpq = start;

    // ---- v0.22.0 RATCHET (PnordeRatchet.h) -------------------------------
    // The lane's cells decide when a note is struck again. An older song has no RATCHET setting: rollOn is false,
    // and everything below plays exactly as it did before.
    const auto ratchet = getRatchet();
    const int ratchetLane = ratchet.on ? ratchetRow() : -1, rollRow = ratchetLane >= 0 && !isLaneMuted(ratchetLane) ? ratchetLane : -1;
    const bool rollOn = rollRow >= 0;
    auto rollClock = rollOn ? ratchetClock(rollRow) : PnordeRatchet::Clock {};
    if (rollOn) { rollClock.origin = lanePhaseOrigins[rollRow]; rollClock.seqOrigin = seqOrigin; }
    const double rollShortest = PnordeRatchet::shortestMs * effectiveBpm / 60000.0;
    const auto rollSource = [&](std::int64_t cellTick) noexcept
    {
        return PnordeRotation::sourceFrom(PnordePlayback::indexFrom(globalReversePhase.position(rollRow, cellTick), getLaneBegin(rollRow), getLaneLength(rollRow),
            getLaneDirection(rollRow), getLaneStartStep(rollRow), diceOf(rollRow)), getLaneBegin(rollRow), getLaneLength(rollRow), getLaneRotation(rollRow));
    };
    const auto rollCell = [&](std::int64_t cellTick) noexcept
    {
        // CHANCE: when the dice say no, this cell does not roll. (Other lanes would keep the cell before.)
        const int cell = rollSource(cellTick);
        const bool rollsNow = PnordeProbability::passes(getCellProbability(rollRow, cell), diceOf(rollRow), cellTick) && itsTurn(rollRow, cell, globalReversePhase.position(rollRow, cellTick));
        const int value = rollsNow ? heardValue(rollRow, cell) : 0;
        return PnordeRatchet::cellOf(rollClock, cellTick, ratchet, getRatchetCell(heardCell(rollRow, cell)), value, getLaneTiming(rollRow), cell - getLaneBegin(rollRow), rollShortest);
    };
    // The notes of SEQ ask this one. Without SEQ (MUTE) there is nothing to roll; chords on their own clock go on rolling.
    const auto lineCell = [&](std::int64_t cellTick) noexcept { auto c = rollCell(cellTick); if (isLaneMuted(0)) c.count = 1; return c; };
    if (rollOn) roller.refresh(start, rollClock, lineCell);
    else { roller.forget(); rollChord.on = rollSingle = false; }

    // ---- the steps of SEQ: which cell, does it play, and when ---------------
    struct SeqStep { int shown = 0, stored = 0; bool plays = false; };
    const auto seqStepAt = [&](std::int64_t t) noexcept
    {
        // Keep the playhead at the VISIBLE position; fetch gate ON/OFF
        // and probability from the rotated SOURCE position instead.
        SeqStep s;
        const auto position = globalReversePhase.position(0, t);
        s.shown = PnordePlayback::indexFrom(position, getLaneBegin(0), seqLength, getLaneDirection(0), getLaneStartStep(0), diceOf(0));
        s.stored = PnordeRotation::sourceFrom(s.shown, getLaneBegin(0), seqLength, getLaneRotation(0));
        // A failed SEQ gate probability means skip this note trigger.
        // Unlike parameter lanes, we DON'T hold the previous gate ON:
        // that could accidentally retrigger or sustain a stuck note.
        s.plays = heardGate(s.stored) && !isLaneMuted(0) && PnordeProbability::passes(getCellProbability(0, s.stored), diceOf(0), t) && itsTurn(0, s.stored, position);
        return s;
    };
    const auto onTheBeat = [&](std::int64_t t) noexcept { return PnordeSwing::boundaryAt(t, seqOrigin, seqDuration, seqSwing); };
    // v0.25.0 EARLY / LATE: when a step is really played. As long as no step is moved, nothing here changes anything.
    const bool nudges = nudgedSteps.load(std::memory_order_relaxed) > 0;
    const auto seqTimeOf = [&](std::int64_t t) noexcept
    {
        const double beat = onTheBeat(t);
        if (!nudges) return beat;
        const auto s = seqStepAt(t);
        const int percent = s.plays ? getStepNudge(s.stored) : 0;
        if (percent == 0) return beat;
        const double at = PnordeNudge::timeOf(t, percent, seqOrigin, seqDuration, seqSwing);
        // the hits of a RATCHET cell have places of their own: a step that is cut up stays on the beat
        if (rollOn && (rollCell(rollClock.tickAt(beat + 1.0e-7)).rolls() || rollCell(rollClock.tickAt(at + 1.0e-7)).rolls())) return beat;
        return at;
    };
    auto tick = PnordeSwing::nextBoundaryTick(start, seqOrigin, seqDuration, seqSwing);
    double boundary = onTheBeat(tick);
    // v0.22.0: a step right on the edge of two audio blocks could be played by both of them (once in a very long while,
    // when the rounding went the wrong way): the note was struck twice, one sample apart.
    if (std::abs(boundary - lastSeqBoundary) < 1.0e-6)
        boundary = onTheBeat(++tick);
    if (nudges)
    {
        // The step before may have been pulled back until into this block. And a step can never come before the song has begun.
        if (std::abs(onTheBeat(tick - 1) - lastSeqBoundary) > 1.0e-6 && seqTimeOf(tick - 1) >= start - 1.0e-9) --tick;
        boundary = juce::jmax(start, seqTimeOf(tick));
    }
    const auto hitVelocity = [](int velocity, const PnordeRatchet::Answer& a) noexcept
    { return juce::jlimit(1, 127, static_cast<int>(std::lround(velocity * a.level))); };
    // When the note of a hit ends: GATE of the time to the next hit. The last hit of a longer note rings on.
    const auto hitEnd = [&](double at, const PnordeRatchet::Answer& a) noexcept
    {
        const double own = at + (a.until - at) * juce::jlimit(0.01f, 1.0f, a.gate > 0 ? static_cast<float>(a.gate) / 100.0f : rollGate);
        return a.rings ? juce::jmax(own, rollRings) : own;
    };
    // KEYS THRU: the keys you hold are struck with every hit.
    const auto keysHit = [&](double at, const PnordeRatchet::Answer& a) noexcept
    {
        if (keysThruNow && seqTriggerCount < static_cast<int>(seqTriggers.size()))
            seqTriggers[static_cast<size_t>(seqTriggerCount++)] = { at, a.until - at, -1, a.gate > 0 ? static_cast<float>(a.gate) / 100.0f : rollGate, a.level };
    };
    const auto keepForRoll = [&](const int* notes, const double* cents, int count, int channel, int velocity, int pattern, int gate, double rings) noexcept
    {
        rollChord.count = juce::jlimit(0, maxChordNotes, count);
        for (int i = 0; i < rollChord.count; ++i) { rollChord.notes[static_cast<size_t>(i)] = notes[i]; rollChord.cents[static_cast<size_t>(i)] = cents[i]; }
        rollChord.channel = channel; rollChord.velocity = velocity; rollChord.pattern = pattern;
        rollChord.flows = !PnordeStrum::pattern(pattern).oneShot; rollChord.on = count > 0; rollSingle = false;
        rollGate = static_cast<float>(gate) / 100.0f; rollRings = rings;
    };
    // v0.23.0: the notes of a hit that climbs, falls ... Every voice goes along inside the scale.
    const int rollScale = rollOn ? getBassTonality().scale : 0xfff;
    const auto hitChord = [&](const RollChord& c, const PnordeRatchet::Answer& a)
    {
        RollChord out = c;
        if (a.pitch == PnordeRatchet::sameNote || a.hit == 0) return out;
        out.count = 0;
        for (int i = 0; i < c.count; ++i)
        {
            const int note = c.notes[static_cast<size_t>(i)], moved = note + a.shiftFrom(note, rollScale);
            if (!PnordeChordMemory::validMidiNote(moved) || std::find(out.notes.begin(), out.notes.begin() + out.count, moved) != out.notes.begin() + out.count) continue;
            out.cents[static_cast<size_t>(out.count)] = c.cents[static_cast<size_t>(i)]; out.notes[static_cast<size_t>(out.count++)] = moved;
        }
        return out;
    };
    // One hit of a chord: the first stroke of its strum, as long as the hit.
    const auto hitSetup = [&](const RollChord& c, double at, double until, const PnordeRatchet::Answer& a)
    {
        PnordeStrum::Performer::Setup setup;
        setup.notes = c.notes.data(); setup.count = c.count;
        setup.velocity = hitVelocity(c.velocity, a);
        setup.patternIndex = c.pattern;
        setup.strumBeatsPerMs = strumBeatsPerMs;
        setup.strumSpeed = static_cast<float>(getStrumFeel()) / 100.0f;
        setup.start = setup.origin = at;
        setup.end = setup.stepEnd = until;
        setup.grid = until - at; setup.swing = 0.5; setup.gate = 1.0f;
        setup.eachHitGated = setup.repeatFirstHit = true;
        humaniseSetup(setup);
        setup.backwards = false;
        return setup;
    };
    const auto strikeChord = [&](double at, const PnordeRatchet::Answer& a, const int* slideFrom)
    {
        const auto chord = hitChord(rollChord, a);
        const int offset = offsetAt(at);
        if (noteIsActive) noteOff(offset);
        chordOff(offset);
        router.clearCents(1);
        for (int i = 0; i < chord.count; ++i) router.setCents(1, chord.notes[static_cast<size_t>(i)], chord.cents[static_cast<size_t>(i)]);
        router.setChord(1, chord.notes.data(), chord.count);
        // A running strum pattern takes over again when the cell is over (see the end of a cell below).
        auto setup = hitSetup(chord, at, a.rings && rollChord.flows ? a.until : hitEnd(at, a), a);
        setup.slideFrom = slideFrom;
        strumPerformerChannel = rollChord.channel;
        strumPerformer.begin(setup);
        strumStepTick = -1;
        if (strumPerformer.active()) strumPerformer.fire(at, emitStrum);
        keysHit(at, a);
    };
    // The same single note once more. It keeps its place in a slide.
    const auto strikeNote = [&](double at, const PnordeRatchet::Answer& a)
    {
        const int offset = offsetAt(at);
        if (noteIsActive) noteOff(offset);
        if (const int shift = a.shiftFrom(static_cast<int>(std::lround(rollPitch)), rollScale); shift != rollShift)
        {   // v0.23.0: this hit is another note
            const double semis = juce::jlimit(0.0, 127.0, rollPitch + shift);
            activeNote = keymapOut ? juce::jlimit(0, 127, PnordeTuningOutput::keymapNote(semis, getKey(), getKeymapDivisions())) : static_cast<int>(std::lround(semis));
            glideFromSemis = glideToSemis = semis; rollShift = shift;
        }
        const int bend = bendFor(interpolated(at, glideStartPpq, glideEndPpq, glideFromSemis, glideToSemis));
        if (bend != activeBend) { emit(juce::MidiMessage::pitchWheel(activeChannel, bend), offset); activeBend = bend; }
        emit(juce::MidiMessage::noteOn(activeChannel, activeNote, static_cast<juce::uint8>(hitVelocity(repeatVelocity, a))), offset);
        noteIsActive = true;
        noteOffPpq = hitEnd(at, a);
        keysHit(at, a);
    };
    // The roll is over and its chord still sounds: the strum pattern goes on from here.
    const auto resumeStrum = [&](double at)
    {
        const int packed = strumOn ? strumHeardAt(at + 1.0e-7) : 0;
        PnordeStrum::Performer::Setup setup;
        setup.notes = rollChord.notes.data(); setup.count = rollChord.count; setup.velocity = rollChord.velocity;
        setup.patternIndex = PnordeStrum::patternOf(packed);
        setup.strumBeatsPerMs = strumBeatsPerMs;
        setup.strumSpeed = static_cast<float>(getStrumFeel()) / 100.0f;
        setup.start = at; setup.end = rollRings; setup.gate = rollGate;
        const auto strumTick = PnordeChordClock::tickAt(at + 1.0e-7, chordLaneOrigin, strumStepDuration);
        setup.stepEnd = chordLaneOrigin + static_cast<double>(strumTick + 1) * strumStepDuration;
        setup.origin = strumOriginFor(at); setup.grid = strumGridFor(packed); setup.swing = strumSwingFor(packed);
        strumStop(offsetAt(at));
        humaniseSetup(setup);
        strumPerformer.begin(setup);
        strumStepTick = strumTick; strumMoved = 0.0;
        if (strumPerformer.active()) strumPerformer.fire(at, emitStrum);
    };
    // ---- a step of SEQ starts to sound ------------------------------------
    // stepTick / asked: which step it is and when it began; the lanes are asked for THAT moment. at: when it plays.
    // They are the same, except for a note that waited for the next hit of a RATCHET: then roll says how it plays
    // and rollAsked holds the cells it asked for.
    const auto startStep = [&](std::int64_t stepTick, double asked, double at, const PnordeRatchet::Answer* roll, bool waited)
    {
        const int offset = offsetAt(at);
        const bool voiceAtBoundary = noteIsActive;
        const bool rolled = roll != nullptr && roll->rolled;
        // v0.25.0 EARLY / LATE: this step, or the one after it, was moved by hand. Then `roll` only says when the next one
        // comes, and everything that belongs to the step (its strum, its NOTE REPEAT) moves along by `moved`.
        const bool byHand = roll != nullptr && !rolled && !waited && nudges;
        const double moved = byHand ? at - asked : 0.0;
        if (waited) chordOff(offset);                        // what the roll was playing until now
        const auto cellFor = [&](int row) { return waited ? rollAsked[static_cast<size_t>(row)] : stepAt(row, asked); };
        // CHORD MEMORY has priority on filled steps. This is a fixed
        // chord-memory button: no key transpose, scale snapping or
        // existing PITCH/OCTAVE/SLIDE modification. Every voice starts
        // at this sample offset and ends with its own note-off.
        const int chordIndex = chordHeardAt(asked);
        const int pitchIndex = cellFor(1);
        // v0.25.0 MUTE. PITCH is muted: only the chords play. Without a CHORD lane the rhythm goes on, with the key note.
        // CHORD is muted: PITCH plays. A step whose PITCH is OFF, so that its chord can sound, is silent then.
        const bool withChords = getChordLaneShown(), pitchMuted = isLaneMuted(1), chordMuted = isLaneMuted(chordRow);
        const bool pitchOn = pitchMuted ? !withChords : getPitchCellEnabled(pitchIndex);
        // PITCH priority: ON wins; OFF yields to CHORD. In CHORD
        // priority, populated chords win as before. Both use SEQ gates.
        const int writtenChordCount = withChords ? getChordNoteCount(chordIndex) : 0, storedChordCount = chordMuted ? 0 : writtenChordCount;
        const bool sitsOut = writtenChordCount > 0 && !chordPlaysAt(asked);      // v0.25.2: then the cell is empty this time
        // OWN CLOCK: CHORD plays by itself, so SEQ only ever plays PITCH.
        const bool chordsOnSeq = getChordPlayMode() == 0;
        const auto selectedVoice = PnordePitchPriority::choose(
            pitchOn, chordsOnSeq && storedChordCount > 0 && !sitsOut, getChordPriority(),
            hasEffectivePitchMemory && !pitchMuted && !((chordMuted || sitsOut) && chordsOnSeq && writtenChordCount > 0));
        const int chordCount = selectedVoice == PnordePitchPriority::Trigger::chord
            ? storedChordCount : 0;
        if (chordCount > 0) chordBegins(asked, chordIndex);
        // KEYS THRU: remember each SEQ trigger (NOTE REPEAT bursts on held keys).
        if (keysThruNow && !rollOn && seqTriggerCount < static_cast<int>(seqTriggers.size()))
            seqTriggers[static_cast<size_t>(seqTriggerCount++)] = { asked + moved,
                byHand ? roll->until - at : PnordeSwing::stepSpan(stepTick, seqOrigin, seqDuration, seqSwing),
                noteRepeatValueAt(asked), heardValue(3, cellFor(3)) / 100.0f };
        const auto slides = getChordSlides(chordIndex);     // v0.12.0: only the strum engine can slide
        if (chordCount > 0 && (strumOn || slides != 0 || rolled || noteRepeatValueAt(asked) >= 2))
        {
            // ---- v0.9.0 STRUM / NOTE REPEAT chord, v0.22.0 RATCHET ------
            if (noteIsActive) noteOff(offset);
            const int channel = getDefaultMidiChannel();
            const int velocity = juce::jlimit(1, 127,
                static_cast<int>(std::lround(heardValue(2, cellFor(2)) * 1.27)));
            const bool useOctave = getChordFollowOctave(chordIndex);
            const bool followScale = getChordFollowScale(chordIndex);
            const int octaveOffset = useOctave ? heardValue(4, cellFor(4)) : 0;
            std::array<int, maxChordNotes> sounding {}, slideFrom {};
            std::array<double, maxChordNotes> soundingCents {};
            int soundingCount = 0;
            router.clearCents(1);
            for (int voice = 0; voice < juce::jmin(chordCount, maxChordNotes); ++voice)
            {
                double cents = 0.0;
                const int midi = chordVoicePitch(chordIndex, voice, useOctave, octaveOffset, followScale, cents);
                if (!PnordeChordMemory::validMidiNote(midi)) continue;
                bool duplicate = false;
                for (int heard = 0; heard < soundingCount; ++heard)
                    duplicate |= sounding[static_cast<size_t>(heard)] == midi;
                if (duplicate) continue;
                slideFrom[static_cast<size_t>(soundingCount)] = ropeOf(asked, chordIndex, voice);
                soundingCents[static_cast<size_t>(soundingCount)] = cents;
                sounding[static_cast<size_t>(soundingCount++)] = midi;
                router.setCents(1, midi, cents);
            }
            router.setChord(1, sounding.data(), soundingCount);
            const int gate = heardValue(3, cellFor(3));
            const double swungSpan = byHand ? roll->until - at : PnordeSwing::stepSpan(stepTick, seqOrigin, seqDuration, seqSwing);
            const double gateEnd = roll != nullptr && !rolled ? at + (roll->until - at) * gate / 100.0 : asked + swungSpan * gate / 100.0;
            const int packed = strumOn || (slides == 0 && !rollOn) ? strumHeardAt(asked) : 0;   // 0 = plain block chord
            const int patternIndex = PnordeStrum::patternOf(packed);
            const int hits = PnordeStrum::repeatHits(noteRepeatValueAt(asked), swungSpan);
            const bool singleStroke = PnordeStrum::pattern(patternIndex).oneShot;
            if (rollOn)
            {
                keepForRoll(sounding.data(), soundingCents.data(), soundingCount, channel, velocity, patternIndex, gate, gateEnd);
                if (rolled)
                {
                    const bool roped = std::any_of(slideFrom.begin(), slideFrom.end(), [](int s) { return s != 0; });
                    strikeChord(at, *roll, roped ? slideFrom.data() : nullptr);
                    hadPreviousPitch = false;
                    legatoVoice = false;
                    return;
                }
            }
            PnordeStrum::Performer::Setup setup;
            setup.notes = sounding.data();
            setup.count = soundingCount;
            if (std::any_of(slideFrom.begin(), slideFrom.end(), [](int s) { return s != 0; })) setup.slideFrom = slideFrom.data();
            setup.velocity = velocity;
            setup.strumBeatsPerMs = strumBeatsPerMs;
            setup.strumSpeed = static_cast<float>(getStrumFeel()) / 100.0f;
            setup.start = at;
            setup.gate = static_cast<float>(gate) / 100.0f;
            setup.patternIndex = patternIndex;
            if (hits >= 2 && singleStroke)
            {
                // NOTE REPEAT: the chord (or its single strum) N times
                // in this SEQ step, each hit gated.
                strumStop(offset);
                setup.origin = asked + moved;
                setup.stepEnd = asked + moved + swungSpan;
                setup.grid = swungSpan / hits;
                setup.swing = 0.5;
                setup.end = asked + moved + swungSpan;
                setup.eachHitGated = true;
                setup.repeatFirstHit = true;
                strumPerformerChannel = channel;
                humaniseSetup(setup);
                strumPerformer.begin(setup);
                strumStepTick = -1;
            }
            else if (strumPerformer.active() && strumStepTick >= 0
                     && strumPerformer.sameChord(sounding.data(), soundingCount)
                     && strumPerformerChannel == channel)
            {
                // The same chord again while it still rings: keep the
                // pattern flowing (like holding keys on an arpeggiator).
                strumPerformer.extend(gateEnd);
            }
            else
            {
                strumStop(offset);
                const std::int64_t strumTick = PnordeChordClock::tickAt(
                    byHand ? asked + 1.0e-7 : at, chordLaneOrigin, strumStepDuration);
                setup.stepEnd = chordLaneOrigin + static_cast<double>(strumTick + 1) * strumStepDuration + moved;
                setup.origin = strumOriginFor(byHand ? asked : at) + moved;
                setup.grid = strumGridFor(packed);
                setup.swing = strumSwingFor(packed);
                setup.end = gateEnd;
                strumPerformerChannel = channel;
                humaniseSetup(setup);
                strumPerformer.begin(setup);
                strumStepTick = strumTick; strumMoved = moved;
            }
            if (strumPerformer.active())
                strumPerformer.fire(at, emitStrum);
            hadPreviousPitch = false;
            legatoVoice = false;
            return;
        }
        strumStop(offset);   // a PITCH note or silence replaces a strummed chord
        if (chordCount > 0)
        {
            if (noteIsActive) noteOff(offset);
            const int channel = getDefaultMidiChannel();
            const int velocity = juce::jlimit(1, 127,
                static_cast<int>(std::lround(heardValue(2, cellFor(2)) * 1.27)));
            activeChordCount = 0;
            activeChordChannel = channel;
            const bool useOctave = getChordFollowOctave(chordIndex);
            const bool followScale = getChordFollowScale(chordIndex);
            const int octaveOffset = useOctave
                ? heardValue(4, cellFor(4)) : 0;
            std::array<double, maxChordNotes> soundingCents {};
            router.clearCents(0);
            for (int voice = 0; voice < juce::jmin(chordCount, maxChordNotes); ++voice)
            {
                // Original notes are not modified by the MIDI engine.
                double cents = 0.0;
                const int midi = chordVoicePitch(chordIndex, voice, useOctave, octaveOffset, followScale, cents);
                if (!PnordeChordMemory::validMidiNote(midi)) continue;
                // Scale quantisation may merge two chord tones.
                bool duplicate = false;
                for (int heard = 0; heard < activeChordCount; ++heard)
                    duplicate |= activeChordNotes[static_cast<size_t>(heard)] == midi;
                if (duplicate) continue;
                soundingCents[static_cast<size_t>(activeChordCount)] = cents;
                activeChordNotes[static_cast<size_t>(activeChordCount++)] = midi;
                router.setCents(0, midi, cents);
            }
            router.setChord(0, activeChordNotes.data(), activeChordCount);
            strumPerformer.rememberChord(activeChordNotes.data(), activeChordCount);   // v0.12.0
            for (int voice = 0; voice < activeChordCount; ++voice)
                performerOut(0, channel, offset, at, true, activeChordNotes[static_cast<size_t>(voice)], velocity);
            const int gate = heardValue(3, cellFor(3));
            const double swungSpan = PnordeSwing::stepSpan(
                stepTick, seqOrigin, seqDuration, seqSwing);
            chordOffPpq = roll != nullptr ? at + (roll->until - at) * gate / 100.0 : asked + swungSpan * gate / 100.0;
            if (rollOn) keepForRoll(activeChordNotes.data(), soundingCents.data(), activeChordCount, channel, velocity, 0, gate, chordOffPpq);
            hadPreviousPitch = false;
            legatoVoice = false;
            return;
        }
        // If the first SEQ trigger finds PITCH OFF and no chord, no
        // earlier monophonic pitch exists to repeat. Do not invent one.
        if (selectedVoice == PnordePitchPriority::Trigger::silence)
        {
            if (noteIsActive) noteOff(offset);
            if (rollOn) { rollChord.on = rollSingle = false; rollGate = static_cast<float>(heardValue(3, cellFor(3))) / 100.0f; }   // KEYS THRU still rolls
            if (rolled) keysHit(at, *roll);
            return;
        }
        const int octave = heardValue(4, cellFor(4));
        const int rawPitch = heardValue(1, pitchIndex);
        // IMPORTANT: the PITCH cell is a NON-DESTRUCTIVE offset from
        // the current key, not an absolute note name. Every new note
        // is derived from rawPitch; key/scale changes never overwrite
        // that cell or accumulate rounding errors.
        //
        // Example: rawPitch=40 (+4), key=D (+2), scale=Minor:
        // nearest Minor degree to +4 is +3, so final offset=+5.
        // This calculation retains the fractions of quarter tones.
        const double pitchOffset = getEffectivePitchOffsetSemitones(rawPitch);
        double targetSemis = pitchOn
            ? juce::jlimit(0.0, 127.0,
                (getLowPitchAnchor() ? 48.0 : 60.0)
                + (octave + getGlobalOctave()) * 12.0 + pitchOffset)
            : lastPitchSemis; // OFF keeps the last effective pitch, including octave.
        const double plainSemis = targetSemis;
        rollPitch = plainSemis; rollShift = 0;
        if (rolled)                                          // v0.23.0: the first hits were silent, so it begins further up (or down)
            if (rollShift = roll->shiftFrom(static_cast<int>(std::lround(plainSemis)), rollScale); rollShift != 0) targetSemis = juce::jlimit(0.0, 127.0, plainSemis + rollShift);
        // KEYMAP: the MIDI key is the scale-grid step (key 60 = the KEY's tonic).
        const int keymapKey = keymapOut
            ? PnordeTuningOutput::keymapNote(targetSemis, getKey(), getKeymapDivisions()) : 0;
        const int newNote = keymapOut ? juce::jlimit(0, 127, keymapKey)
            : juce::jlimit(0, 127, static_cast<int>(std::lround(targetSemis)));
        lastTuningOffsetCents.store(microtonal
            ? static_cast<int>(std::lround(100.0 * (targetSemis - newNote))) : 0,
            std::memory_order_relaxed);
        // SLIDE is never bypassed in microtonal scales: it specifies the time to
        // approach the exact target pitch, in % of the gate duration.
        const int slide = heardValue(5, cellFor(5));
        int channelStep = 0;
        for (int optionalRow = baseLanes; optionalRow < laneCount; ++optionalRow)
            if (isOptionalLaneEnabled(optionalRow) && !isLaneMuted(optionalRow) && getOptionalLaneType(optionalRow) == 6)
            {
                channelStep = heardValue(optionalRow, cellFor(optionalRow));
                break;
            }
        // Monophonic MPE lower-zone voice: member channel 2, master channel 1.
        // Existing note-channel lane is preserved and resumes outside MPE.
        const int newChannel = mpe ? 2 : channelStep == 0
            ? getDefaultMidiChannel() : picked(juce::jlimit(1, 16, channelStep));
        const double previousPitch = interpolated(at, glideStartPpq,
            glideEndPpq, glideFromSemis, glideToSemis);
        const int gate = heardValue(3, cellFor(3));
        // Legato is possible only if the previous note is still held,
        // its outgoing gate actually reaches this boundary, and the
        // entire new target is representable around that MIDI note.
        const bool connected = voiceAtBoundary && noteOffPpq >= at - eps && !rolled && !waited;      // every hit of a roll is struck
        const bool canLegato = !keymapOut && connected && activeChannel == newChannel && slide > 0
            && std::abs(targetSemis - activeNote) <= bendRange
            && (moving.sounding.empty() || !moving.sounding.inOldKey(moving.map, PnordeSharedKeys::line, activeChannel, activeNote));      // KEYS: MOVE
        if (!canLegato)
        {
            const bool routeChanged = (activeChannel != newChannel);
            if (noteIsActive) noteOff(offset);
            activeNote = newNote;
            activeChannel = newChannel;
            lastCCSent.fill(-1); // Re-send macros on the new note.
            dedicatedSent.fill(-1); // Re-send dedicated CC at current interpolated position.
            if (routeChanged)
            {
                dedicatedSentChannel.fill(-1);
                dedicatedTargetStep.fill(-1);
                dedicatedController.fill(-1);
            }
            lastPressureSent = -1;
        }
        // Retrigger: anchor the new MIDI note at the destination and
        // bend back toward the previous pitch. Legato: retain the old
        // MIDI note number and move its bend continuously.
        // When the interval exceeds the available range, clamp the
        // starting pitch (no false promise of a full-range glide).
        glideFromSemis = slide > 0 && hadPreviousPitch
            ? juce::jlimit(static_cast<double>(activeNote - bendRange),
                           static_cast<double>(activeNote + bendRange), previousPitch)
            : targetSemis;
        glideToSemis = targetSemis;
        glideStartPpq = at;
        // SLIDE: 0% = instant; 100% = reach the microtonal target
        // at note-off. Tempo-based beats, so BPM changes affect it.
        const double swungSpan = byHand ? roll->until - at : PnordeSwing::stepSpan(
            stepTick, seqOrigin, seqDuration, seqSwing);
        glideEndPpq = at + PnordeMicroOutput::slideApproachBeats(
            slide, roll != nullptr && !byHand ? juce::jmax(0.0, asked + swungSpan - at) : swungSpan, gate);
        lastPitchSemis = plainSemis;
        hasEffectivePitchMemory = true;
        const int velocity = juce::jlimit(1, 127, static_cast<int>(std::lround(
            heardValue(2, cellFor(2)) * 127.0 / 100.0)));
        const int bend = bendFor(glideFromSemis);
        if (bend != activeBend || !canLegato)
            emit(juce::MidiMessage::pitchWheel(activeChannel, bend), offset);
        activeBend = bend;
        if (!canLegato)
            emit(juce::MidiMessage::noteOn(activeChannel, activeNote,
                 static_cast<juce::uint8>(rolled ? hitVelocity(velocity, *roll) : velocity)), offset);
        noteIsActive = true;
        hadPreviousPitch = true;
        legatoVoice = canLegato;
        // Relative gate length follows the actual time to the next
        // swung onset, so 100% gates end precisely at that boundary.
        noteOffPpq = roll != nullptr && !rolled ? at + (roll->until - at) * gate / 100.0 : asked + swungSpan * gate / 100.0;
        if (rollOn)
        {
            rollChord.on = false; rollSingle = true;
            repeatVelocity = velocity; rollGate = static_cast<float>(gate) / 100.0f; rollRings = noteOffPpq;
            if (rolled) { noteOffPpq = hitEnd(at, *roll); keysHit(at, *roll); }
        }
        // v0.9.0 NOTE REPEAT: N even hits in this step, each gated.
        const int repeatHits = PnordeStrum::repeatHits(noteRepeatValueAt(asked), swungSpan);
        if (repeatHits >= 2)
        {
            repeatSpacing = swungSpan / repeatHits;
            repeatLength = repeatSpacing * gate / 100.0;
            noteOffPpq = asked + moved + repeatLength;
            repeatNextPpq = asked + moved + repeatSpacing;
            repeatHitsLeft = repeatHits - 1;
            repeatVelocity = velocity;
        }
        lastAftertouchStep = -1; // Begin pressure ramp from current value on the new voice.
        nextModulationPpq = at;
    };

    // ---- v0.25.0 KEYS: MOVE: you have pressed another key, and what sounds goes along (PnordeKeysMove.h) ----
    if (moving.lookAgain < PnordeKeysMove::none && start >= moving.lookAgain - 0.5 * perSample)
    {
        constexpr double none = PnordeKeysMove::none;
        const auto written = [&](const PnordeKeysMove::Note& n) noexcept { return router.keyOf(n.who, n.channel, n.written); };      // the note of the chord
        const auto endsAt = [&](const PnordeKeysMove::Note& n) noexcept
        {
            return n.who == 0 ? chordOffPpq : n.who == 1 ? strumPerformer.endOf(written(n)) : n.who == 2 ? bandPerformer.endOf(written(n))
                : n.who == PnordeSharedKeys::bassLane ? bassPlayer.endsAt() : noteOffPpq;
        };
        const auto struckAt = [&](const PnordeKeysMove::Note& n) noexcept
        {
            if (n.who == 1) return juce::jmin(strumPerformer.strikesAgain(written(n)), nextStrumStepPpq(), rollOn && rollChord.on ? roller.hitAt() : none);
            if (n.who == 2) return juce::jmin(bandPerformer.strikesAgain(written(n)), bandChord.on ? bandRoller.hitAt() : none);
            if (n.who == PnordeSharedKeys::bassLane)          // it goes along with the next chord
                return chordLaneOrigin + static_cast<double>(PnordeChordClock::tickAt(start + 1.0e-7, chordLaneOrigin, chordStepDuration) + 1) * chordStepDuration;
            return n.who != PnordeSharedKeys::line ? none : juce::jmin(repeatHitsLeft > 0 ? repeatNextPpq : none, rollOn && rollSingle ? roller.hitAt() : none);
        };
        const bool perNote = PnordeTuningOutput::perNotePressure(getOutputMode()) || getExperimentalPolyPressure();
        const double again = moving.sounding.move(moving.map, start, moving.pressed, endsAt, struckAt, [&](const PnordeKeysMove::Note& n, int key, bool down)
        {
            if (perNote && !down && !mpe) ownMidi.addEvent(juce::MidiMessage::aftertouchChange(n.channel, key, 0), 0);
            sharedKeys.add(0, n.channel, key, n.who, down);
            ownMidi.addEvent(down ? juce::MidiMessage::noteOn(n.channel, key, static_cast<juce::uint8>(n.velocity)) : juce::MidiMessage::noteOff(n.channel, key), 0);
            if (!perNote || !down || mpe) return;            // the new key has no pressure yet: it is sent again at once
            if (n.who == PnordeSharedKeys::line) lastPressureSent = -1; else router.withoutPressure(n.who, n.channel, n.written);
            nextModulationPpq = nextExpressPpq = start;
        });
        moving.lookAgain = again < none ? again + 2.0 * perSample : none;
    }

    // Merge trigger, gate-off and modulation events chronologically.
    // A malformed host block, extreme tempo automation or scheduler regression
    // must not spin for 200,000 iterations on the real-time audio thread.
    const int iterationBudget = juce::jlimit(128, 32768,
        juce::jmin(numSamples, 4096) * 8);
    int guard = 0;
    while (++guard < iterationBudget)
    {
        const double offTime = juce::jmin(juce::jmin(noteIsActive ? noteOffPpq : end + 1.0,
                                         activeChordCount > 0 ? chordOffPpq : end + 1.0),
                                         strumPerformer.active() ? strumPerformer.endTime() : end + 1.0);
        const double modTime = nextModulationPpq;
        // v0.9.0: strummed strings / arpeggio notes, STRUM step changes, and
        // NOTE REPEAT hits are three more kinds of timed event.
        const double strumStepTime = nextStrumStepPpq();
        const double strumTime = juce::jmin(strumPerformer.nextTime(), strumStepTime);
        const double repeatTime = repeatHitsLeft > 0 ? repeatNextPpq : end + 1.0;
        const double rollTime = rollOn ? roller.nextTime() : end + 1.0;                  // v0.22.0
        const double nextTime = juce::jmin(juce::jmin(boundary, juce::jmin(offTime, modTime)),
                                           juce::jmin(juce::jmin(strumTime, repeatTime), rollTime));
        if (nextTime >= end - eps) break;
        // A full-length gate is handled at the next SEQ boundary so that
        // connected slides can retain their held MIDI note.
        if (offTime <= nextTime + eps && offTime < boundary - eps)
        {
            sendModulation(offTime);
            if (noteIsActive && noteOffPpq <= offTime + eps) noteOff(offsetAt(offTime));
            if (activeChordCount > 0 && chordOffPpq <= offTime + eps)
                chordOff(offsetAt(offTime));
            if (strumPerformer.active() && strumPerformer.endTime() <= offTime + eps)
                strumStop(offsetAt(offTime));
            if (offTime < nextModulationPpq + eps) nextModulationPpq = offTime + modInterval;
            continue;
        }
        if (rollOn && roller.changesAt() <= nextTime + PnordeRatchet::same)
        {
            // The next RATCHET cell. A note that waited for a hit that no longer comes starts now.
            const double at = roller.changesAt();
            const bool rolledBefore = roller.rolls();
            const auto answer = roller.change(lineCell);
            if (answer.what == PnordeRatchet::Answer::play) startStep(rollTick, rollBoundary, at, &answer, true);
            else if (rolledBefore && !roller.rolls() && roller.holdsNote() && rollChord.on && rollChord.flows && rollRings > at + PnordeRatchet::same)
                resumeStrum(at);
            continue;
        }
        if (boundary <= nextTime + (rollOn ? PnordeRatchet::same : eps))
        {
            const int offset = offsetAt(boundary);
            const double asked = nudges ? onTheBeat(tick) : boundary;                    // v0.25.0: the lanes are asked for the moment on the beat
            lastSeqBoundary = asked;
            if (nudges && asked >= clipEndPpq - 1.0e-9) { ++tick; boundary = seqTimeOf(tick); continue; }
            if (noteIsActive) sendModulation(boundary);
            const auto step = seqStepAt(tick);
            currentStep.store(step.shown, std::memory_order_relaxed);
            const bool plays = step.plays;
            // RATCHET: a step that is off, or one between two hits, leaves the running roll alone.
            const bool rollGoesOn = rollOn && (plays ? roller.mustWait(boundary)
                                                     : roller.rest(boundary).what == PnordeRatchet::Answer::nothing);
            if (activeChordCount > 0 && !rollGoesOn) chordOff(offset);
            repeatHitsLeft = 0;   // a new SEQ step ends the previous NOTE REPEAT burst
            // A strummed chord whose gate reaches this step may carry on (see
            // below: the same chord again just extends it). Otherwise it ends.
            if (strumPerformer.active() && strumPerformer.endTime() < boundary - eps) strumStop(offset);
            if (plays)
            {
                if (rollOn)
                {
                    // RATCHET: does this note start now, or with the next hit?
                    const double until = nudges ? seqTimeOf(tick + 1) : 0.0;
                    const bool byHand = nudges && (boundary != asked || until != onTheBeat(tick + 1));
                    const double span = byHand ? until - boundary : PnordeSwing::stepSpan(tick, seqOrigin, seqDuration, seqSwing);
                    auto answer = roller.note(boundary, span, true, lineCell);
                    if (!answer.rolled) answer.until = boundary + span;
                    if (answer.what == PnordeRatchet::Answer::wait)
                    {
                        rollTick = tick; rollBoundary = asked;
                        for (int row = 1; row < laneCount; ++row) rollAsked[static_cast<size_t>(row)] = stepAt(row, asked);
                    }
                    else startStep(tick, asked, boundary, answer.rolled || byHand ? &answer : nullptr, false);
                }
                else if (!nudges) startStep(tick, boundary, boundary, nullptr, false);
                else
                {   // v0.25.0: this note ends where the next step begins, also when one of them was moved
                    PnordeRatchet::Answer next;
                    next.what = PnordeRatchet::Answer::play; next.until = seqTimeOf(tick + 1);
                    startStep(tick, asked, boundary, boundary != asked || next.until != onTheBeat(tick + 1) ? &next : nullptr, false);
                }
            }
            else if (!rollGoesOn)
            {
                if (noteIsActive) noteOff(offset);
                strumStop(offset);
            }
            ++tick;
            boundary = seqTimeOf(tick);
            continue;
        }
        if (rollOn && roller.hitAt() <= nextTime + eps)
        {
            const double at = roller.hitAt();
            const auto answer = roller.hit(lineCell);
            if (answer.what == PnordeRatchet::Answer::play) startStep(rollTick, rollBoundary, at, &answer, true);
            else if (answer.what == PnordeRatchet::Answer::again)
            {
                if (rollChord.on) strikeChord(at, answer, nullptr);
                else if (rollSingle) strikeNote(at, answer);
                else keysHit(at, answer);
            }
            continue;
        }
        if (strumTime <= nextTime + eps)
        {
            // A new STRUM step under a held chord: its pattern starts here.
            if (strumStepTime <= strumTime + eps && strumPerformer.active())
            {
                const double due = strumStepTime - strumMoved;                 // v0.25.0: where it stands in the STRUM lane
                strumStepTick = PnordeChordClock::tickAt(due + eps, chordLaneOrigin, strumStepDuration);
                const int packed = strumHeardAt(due + eps);
                const double stepStart = chordLaneOrigin + static_cast<double>(strumStepTick) * strumStepDuration + strumMoved;
                // A plain BLOCK step just lets the held chord keep ringing.
                const bool strike = PnordeStrum::patternOf(packed) != 0 || PnordeStrum::hasOwnGrid(packed);
                strumPerformer.readBackwards(strumReadsBack(due + eps));
                strumPerformer.retarget(PnordeStrum::patternOf(packed), strumGridFor(packed),
                    strumSwingFor(packed), getStrumLock() == 0 ? chordLaneOrigin + strumMoved : stepStart,
                    stepStart + strumStepDuration, strumStepTime, strike);
            }
            strumPerformer.fire(strumTime, emitStrum);
            continue;
        }
        if (repeatTime <= nextTime + eps)
        {
            // NOTE REPEAT: strike the same single note again. Keep any pitch
            // bend (microtonal / slide) - noteOff() resets it to centre.
            const int offset = offsetAt(repeatTime);
            const int bend = activeBend;
            if (noteIsActive) noteOff(offset);
            if (bend != 8192) { emit(juce::MidiMessage::pitchWheel(activeChannel, bend), offset); activeBend = bend; }
            emit(juce::MidiMessage::noteOn(activeChannel, activeNote,
                 static_cast<juce::uint8>(repeatVelocity)), offset);
            noteIsActive = true;
            noteOffPpq = repeatTime + repeatLength;
            --repeatHitsLeft;
            repeatNextPpq += repeatSpacing;
            continue;
        }
        if (modTime <= nextTime + eps)
        {
            sendModulation(modTime);
            nextModulationPpq += modInterval;
            continue;
        }
        break;
    }
    if (guard >= iterationBudget)
    {
        // Fail closed rather than hanging the DAW or leaving a voice held.
        noteOff(numSamples - 1);
        strumStop(numSamples - 1);
        repeatHitsLeft = 0;
        roller.forget();
        nextModulationPpq = end;
        lastCCStep.fill(-1);
        dedicatedTargetStep.fill(-1);
    }
    // ---- KEYS THRU while playing (v0.9.1) ---------------------------------
    // Held keys are the chord. On a BLOCK STRUM step they pass straight
    // through; on a styled step they are played through its pattern (locked
    // to the bar like everything else); on a SEQ step with NOTE REPEAT they
    // are re-struck N times. Released keys stop at once.
    if (keysThruNow)
    {
        const double beatsPerSample = (end - start) / juce::jmax(1, numSamples);
        const auto keysStyledAt = [&](double at) noexcept -> int
        {
            if (!strumOn || !getKeysFollowStrum()) return -1;   // v0.9.3: opt-in
            const int packed = strumHeardAt(at);
            return PnordeStrum::patternOf(packed) != 0 || PnordeStrum::hasOwnGrid(packed) ? packed : -1;
        };
        const auto emitKeysStrum = [&](double at, bool on, int note, int velocity)
        {
            performerOut(3, keysChannel, offsetAt(at), at, on, note, velocity);
        };
        const auto heldChord = [&](std::array<int, maxChordNotes>& notes, int& velocity) noexcept -> int
        {
            int count = 0; velocity = 1;
            for (int n = 0; n < 128 && count < maxChordNotes; ++n)
                if (keysHeld[static_cast<size_t>(n)] > 0)
                { notes[static_cast<size_t>(count++)] = n; velocity = juce::jmax(velocity, keysHeld[static_cast<size_t>(n)]); }
            return count;
        };
        const auto keysBegin = [&](double at, int packed)
        {
            std::array<int, maxChordNotes> notes {};
            int velocity = 100;
            const int count = heldChord(notes, velocity);
            router.setChord(3, notes.data(), count);
            keysPerformerStop(offsetAt(at));
            keysAllPlainOff(offsetAt(at));
            if (count == 0) return;
            PnordeStrum::Performer::Setup setup;
            setup.notes = notes.data();
            setup.count = count;
            setup.velocity = velocity;
            setup.patternIndex = PnordeStrum::patternOf(packed);
            setup.grid = strumGridFor(packed);
            setup.swing = strumSwingFor(packed);
            setup.origin = strumOriginFor(at);
            keysStrumTick = PnordeChordClock::tickAt(at, chordLaneOrigin, strumStepDuration);
            setup.stepEnd = chordLaneOrigin + static_cast<double>(keysStrumTick + 1) * strumStepDuration;
            setup.strumBeatsPerMs = strumBeatsPerMs;
            setup.strumSpeed = static_cast<float>(getStrumFeel()) / 100.0f;
            setup.start = at;
            setup.end = at + 1.0e6;   // until the keys are released
            setup.gate = 0.9f;
            humaniseSetup(setup);
            keysPerformer.begin(setup);
            keysPerformer.fire(at, emitKeysStrum);
        };
        // NOTE REPEAT on held keys: the burst lasts the whole SEQ step, so keys
        // pressed (or released) during it join (or leave) from the next hit.
        const auto keysBeginBurst = [&](double at)
        {
            std::array<int, maxChordNotes> notes {};
            int velocity = 100;
            const int count = heldChord(notes, velocity);
            router.setChord(3, notes.data(), count);
            keysPerformerStop(offsetAt(at));
            keysAllPlainOff(offsetAt(at));
            if (count == 0) return;
            PnordeStrum::Performer::Setup setup;
            setup.notes = notes.data();
            setup.count = count;
            setup.velocity = juce::jlimit(1, 127, static_cast<int>(std::lround(velocity * keysBurstLevel)));
            setup.patternIndex = keysBurstPattern;
            setup.origin = keysBurstOrigin;
            setup.grid = keysBurstGrid;
            setup.swing = 0.5;
            setup.stepEnd = keysBurstEnd;
            setup.strumBeatsPerMs = strumBeatsPerMs;
            setup.strumSpeed = static_cast<float>(getStrumFeel()) / 100.0f;
            setup.start = at;
            setup.end = keysBurstEnd;
            setup.gate = keysBurstGate;
            setup.eachHitGated = true;
            setup.repeatFirstHit = true;
            humaniseSetup(setup);
            keysPerformer.begin(setup);
            keysStrumTick = -1;
            keysPerformer.fire(at, emitKeysStrum);
        };
        int keyIndex = 0, triggerIndex = 0, keyGuard = 0;
        const double gatherBeats = 20.0 * strumBeatsPerMs;
        while (++keyGuard < 4096)
        {
            const double keyTime = keyIndex < keyEventCount
                ? start + keyEvents[static_cast<size_t>(keyIndex)].sample * beatsPerSample : end + 1.0;
            while (triggerIndex < seqTriggerCount && seqTriggers[static_cast<size_t>(triggerIndex)].repeat >= 0 && PnordeStrum::repeatHits(seqTriggers[static_cast<size_t>(triggerIndex)].repeat,
                       seqTriggers[static_cast<size_t>(triggerIndex)].span) < 2) ++triggerIndex;
            const double triggerTime = triggerIndex < seqTriggerCount ? seqTriggers[static_cast<size_t>(triggerIndex)].at : end + 1.0;
            const double pendingTime = keysPendingBegin >= 0.0 ? keysPendingBegin : end + 1.0;
            const double burstTime = keysBurstEnd >= 0.0 ? keysBurstEnd : end + 1.0;
            const double stepTime = keysPerformer.active() && keysStrumTick >= 0 && keysBurstEnd < 0.0 && strumStepDuration > 1.0e-9
                ? chordLaneOrigin + static_cast<double>(keysStrumTick + 1) * strumStepDuration : end + 1.0;
            const double performerTime = keysPerformer.nextTime();
            // Order at equal times: the burst ends, then keys, then a new SEQ trigger.
            const double t = juce::jmin(juce::jmin(keyTime, triggerTime), juce::jmin(juce::jmin(pendingTime, burstTime),
                                        juce::jmin(stepTime, performerTime)));
            if (t >= end - eps) break;
            if (burstTime <= t + eps)
            {
                // The burst is over: keys still held carry on as before it.
                keysPerformer.fire(t, emitKeysStrum);
                keysPerformerStop(offsetAt(t));
                keysBurstEnd = -1.0;
                keysPendingBegin = -1.0;
                const bool triggerNow = triggerTime <= t + eps;
                const int packed = keysStyledAt(t);
                if (triggerNow) {}
                else if (packed >= 0) keysBegin(t, packed);
                else keysHeldSoundPlain(offsetAt(t));
                continue;
            }
            if (keyTime <= t + eps)
            {
                const auto& k = keyEvents[static_cast<size_t>(keyIndex++)];
                keysHeld[static_cast<size_t>(k.note)] = k.on ? juce::jmax(1, k.velocity) : 0;
                // v0.25.3: a key that sounds plainly ends the moment you let go. On a STRUM step it used to wait for the next strum (20 ms),
                // and when the music stopped just then, it hung.
                if (!k.on && keysPlainSounding[static_cast<size_t>(k.note)])
                { keyOut(false, k.note, 0, offsetAt(t)); keysPlainSounding[static_cast<size_t>(k.note)] = false; }
                const int packed = keysStyledAt(t);
                const bool anyHeld = std::any_of(keysHeld.begin(), keysHeld.end(), [](int v) { return v > 0; });
                const bool triggerNow = triggerTime <= t + eps;   // a NOTE REPEAT trigger at this very moment plays it
                if (keysBurstEnd >= 0.0)
                {
                    if (!anyHeld) { keysPerformerStop(offsetAt(t)); keysPendingBegin = -1.0; }
                    else if (!k.on && keysPerformer.anythingSounding())
                    {
                        // Let go of one key: it stops now, the rest re-join at the next hit.
                        keysBeginBurst(t);
                    }
                    else keysPendingBegin = t + gatherBeats;
                }
                else if (packed < 0)
                {
                    // BLOCK step: straight through.
                    if (keysPerformer.active()) { keysPerformerStop(offsetAt(t)); keysHeldSoundPlain(offsetAt(t)); }
                    else if (k.on && !triggerNow)
                    {
                        if (keysPlainSounding[static_cast<size_t>(k.note)]) keyOut(false, k.note, 0, offsetAt(t));
                        keyOut(true, k.note, k.velocity, offsetAt(t));
                        keysPlainSounding[static_cast<size_t>(k.note)] = true;
                    }
                }
                else if (!anyHeld)
                {
                    keysPerformerStop(offsetAt(t));
                    keysAllPlainOff(offsetAt(t));
                    keysPendingBegin = -1.0;
                }
                else if (keysPendingBegin < 0.0 && !triggerNow) keysPendingBegin = t + gatherBeats;
                continue;
            }
            if (triggerTime <= t + eps)
            {
                const auto& trig = seqTriggers[static_cast<size_t>(triggerIndex++)];
                const int hits = trig.repeat < 0 ? 1 : PnordeStrum::repeatHits(trig.repeat, trig.span);   // -1: one hit of a RATCHET
                if (hits < 2 && trig.repeat >= 0) continue;
                keysBurstLevel = trig.level;
                const int packed = keysStyledAt(t);
                keysBurstPattern = packed >= 0 && PnordeStrum::pattern(PnordeStrum::patternOf(packed)).oneShot
                    ? PnordeStrum::patternOf(packed) : 0;
                keysBurstOrigin = t;
                keysBurstGrid = trig.span / hits;
                keysBurstGate = juce::jlimit(0.05f, 1.0f, trig.gate);
                keysBurstEnd = t + trig.span;
                keysPendingBegin = -1.0;
                keysBeginBurst(t);
                continue;
            }
            if (pendingTime <= t + eps)
            {
                keysPendingBegin = -1.0;
                if (keysBurstEnd >= 0.0) { keysBeginBurst(t); continue; }
                const int packed = keysStyledAt(t);
                if (packed >= 0) keysBegin(t, packed);
                else { keysPerformerStop(offsetAt(t)); keysHeldSoundPlain(offsetAt(t)); }
                continue;
            }
            if (stepTime <= t + eps)
            {
                // A new STRUM step under held keys.
                keysStrumTick = PnordeChordClock::tickAt(t + eps, chordLaneOrigin, strumStepDuration);
                const int packed = keysStyledAt(t + eps);
                if (packed < 0) { keysPerformerStop(offsetAt(t)); keysHeldSoundPlain(offsetAt(t)); continue; }
                const double stepStart = chordLaneOrigin + static_cast<double>(keysStrumTick) * strumStepDuration;
                keysPerformer.readBackwards(strumReadsBack(t + eps));
                keysPerformer.retarget(PnordeStrum::patternOf(packed), strumGridFor(packed), strumSwingFor(packed),
                    getStrumLock() == 0 ? chordLaneOrigin : stepStart, stepStart + strumStepDuration, t, true);
                keysPerformer.fire(t, emitKeysStrum);
                continue;
            }
            keysPerformer.fire(t, emitKeysStrum);
        }
        keysPublish();
    }
    // ---- CHORD PLAY: OWN CLOCK (v0.9.2) ----------------------------------
    // Every CHORD step with notes plays for its whole length through its
    // STRUM pattern, on its own (optional) channel, whatever SEQ does.
    const bool bandMuted = isLaneMuted(chordRow);          // v0.25.0: a long chord stops at once, and is back at once
    if (getChordPlayMode() == 1 && chordStepDuration > 1.0e-9 && !bandMuted)
    {
        bandChannel = getChordChannel() == 0 ? getDefaultMidiChannel() : picked(getChordChannel());
        const int volume = getChordVolume();
        const auto bandEmit = [&](double at, bool on, int note, int velocity)
        {
            // v0.20.0 VOLUME: the finished note, louder or quieter. The swell of a key (poly pressure) goes along.
            const bool swell = note >= PnordeStrum::Performer::polyPressureCode && note < PnordeStrum::Performer::pitchBendCode;
            if ((on && note < 128) || swell)
            {
                velocity = PnordeChordVolume::apply(velocity, volume);
                if (velocity <= 0) return;                   // 0 % = silence. What sounds already gets its end as usual
            }
            performerOut(2, bandChannel, offsetAt(at), at, on, note, velocity);
        };
        // v0.22.0 RATCHET: these chords only roll when the lane's menu says so.
        const bool bandRolls = rollOn && ratchet.chords;
        if (bandRolls) bandRoller.refresh(start, rollClock, rollCell);
        else { bandRoller.forget(); bandChord.on = false; }
        const auto bandChordEnd = [&]() noexcept { return chordLaneOrigin + static_cast<double>(bandLastTick + 1) * chordStepDuration; };
        const auto bandReady = [&](const RollChord& chord)     // its notes and their fine tuning, for the synth
        {
            router.clearCents(2);
            for (int i = 0; i < chord.count; ++i) router.setCents(2, chord.notes[static_cast<size_t>(i)], chord.cents[static_cast<size_t>(i)]);
            router.setChord(2, chord.notes.data(), chord.count);
        };
        const auto bandHit = [&](double at, const PnordeRatchet::Answer& a, const int* slideFrom)
        {
            const auto chord = hitChord(bandChord, a);
            bandStop(offsetAt(at));
            bandReady(chord);
            const double until = a.rings ? (bandChord.flows ? a.until : bandChordEnd()) : at + (a.until - at) * (a.gate > 0 ? a.gate / 100.0 : 0.9);
            auto setup = hitSetup(chord, at, until, a);
            setup.slideFrom = slideFrom;
            bandPerformer.begin(setup);
            bandStrumTick = -1; bandHitPlays = true;
            bandPerformer.fire(at, bandEmit);
        };
        // The chord plays through its strum from here: after a roll.
        const auto bandResume = [&](double at)
        {
            const double chordEnd = bandChordEnd();
            const int packed = strumOn ? strumHeardAt(at + 1.0e-7) : 0;
            bandStop(offsetAt(at));
            bandReady(bandChord);
            bandStrumTick = strumStepDuration > 1.0e-9 ? PnordeChordClock::tickAt(at + 1.0e-7, chordLaneOrigin, strumStepDuration) : -1;
            PnordeStrum::Performer::Setup setup;
            setup.notes = bandChord.notes.data(); setup.count = bandChord.count; setup.velocity = bandChord.velocity;
            setup.patternIndex = PnordeStrum::patternOf(packed); setup.grid = strumGridFor(packed); setup.swing = strumSwingFor(packed);
            setup.origin = strumOriginFor(at);
            setup.stepEnd = bandStrumTick >= 0 ? juce::jmin(chordEnd, chordLaneOrigin + static_cast<double>(bandStrumTick + 1) * strumStepDuration) : chordEnd;
            setup.strumBeatsPerMs = strumBeatsPerMs;
            setup.strumSpeed = static_cast<float>(getStrumFeel()) / 100.0f;
            setup.start = at; setup.end = chordEnd; setup.gate = 0.9f;
            humaniseSetup(setup);
            bandPerformer.begin(setup);
            bandHitPlays = false;
            bandPerformer.fire(at, bandEmit);
        };
        const auto bandBegin = [&](double at, std::int64_t tick)
        {
            bandLastTick = tick;
            const int chordIndex = chordHeardAt(at + 1.0e-7);
            const int storedCount = getChordLaneShown() && chordPlaysAt(at + 1.0e-7) ? getChordNoteCount(chordIndex) : 0;
            if (storedCount > 0) chordBegins(at + 1.0e-7, chordIndex);
            if (storedCount <= 0)
            {
                if (bandRolls && bandRoller.rest(at).what == PnordeRatchet::Answer::nothing) return;      // the roll ends with its cell
                bandChord.on = false;
                bandStop(offsetAt(at)); return;
            }
            const bool useOctave = getChordFollowOctave(chordIndex);
            const int octaveOffset = useOctave ? heardValue(4, stepAt(4, at + 1.0e-7)) : 0;
            std::array<int, maxChordNotes> sounding {}, slideFrom {};
            std::array<double, maxChordNotes> soundingCents {};
            int soundingCount = 0;
            for (int voice = 0; voice < juce::jmin(storedCount, maxChordNotes); ++voice)
            {
                double cents = 0.0;
                const int midi = chordVoicePitch(chordIndex, voice, useOctave, octaveOffset, getChordFollowScale(chordIndex), cents);
                if (!PnordeChordMemory::validMidiNote(midi)) continue;
                bool duplicate = false;
                for (int heard = 0; heard < soundingCount; ++heard)
                    duplicate |= sounding[static_cast<size_t>(heard)] == midi;
                if (!duplicate) { slideFrom[static_cast<size_t>(soundingCount)] = ropeOf(at + 1.0e-7, chordIndex, voice);
                                  soundingCents[static_cast<size_t>(soundingCount)] = cents; sounding[static_cast<size_t>(soundingCount++)] = midi; }
            }
            const double chordEnd = chordLaneOrigin + static_cast<double>(tick + 1) * chordStepDuration;
            const int packed = strumOn ? strumHeardAt(at + 1.0e-7) : 0;
            bandStrumTick = strumStepDuration > 1.0e-9
                ? PnordeChordClock::tickAt(at + 1.0e-7, chordLaneOrigin, strumStepDuration) : -1;
            if (bandRolls && soundingCount > 0)
            {
                bandChord.notes = sounding; bandChord.cents = soundingCents; bandChord.count = soundingCount;
                bandChord.velocity = getChordVelocity(); bandChord.pattern = PnordeStrum::patternOf(packed);
                bandChord.flows = !PnordeStrum::pattern(bandChord.pattern).oneShot; bandChord.on = true;
                const bool roped = std::any_of(slideFrom.begin(), slideFrom.end(), [](int s) { return s != 0; });
                const auto answer = bandRoller.note(at, chordEnd - at, true, rollCell);
                if (answer.what == PnordeRatchet::Answer::wait) return;
                if (answer.rolled) { bandHit(at, answer, roped ? slideFrom.data() : nullptr); return; }
            }
            // v0.9.8: the same chord on the next CHORD step keeps the strum flowing (a held
            // chord in 3/4, 7/8 ... is written as one chord per beat) instead of re-starting.
            if (soundingCount > 0 && !bandHitPlays && bandPerformer.active() && bandPerformer.sameChord(sounding.data(), soundingCount))
            {
                const double stepStart = bandStrumTick >= 0 ? chordLaneOrigin + static_cast<double>(bandStrumTick) * strumStepDuration : at;
                bandPerformer.extend(chordEnd);
                bandPerformer.readBackwards(strumReadsBack(at + 1.0e-7));
                bandPerformer.retarget(PnordeStrum::patternOf(packed), strumGridFor(packed), strumSwingFor(packed),
                    getStrumLock() == 0 ? chordLaneOrigin : stepStart,
                    bandStrumTick >= 0 ? juce::jmin(chordEnd, stepStart + strumStepDuration) : chordEnd, at,
                    PnordeStrum::patternOf(packed) != 0 || PnordeStrum::hasOwnGrid(packed));
                bandPerformer.fire(at, bandEmit);
                return;
            }
            bandStop(offsetAt(at));
            router.clearCents(2);
            for (int i = 0; i < soundingCount; ++i) router.setCents(2, sounding[static_cast<size_t>(i)], soundingCents[static_cast<size_t>(i)]);
            router.setChord(2, sounding.data(), soundingCount);
            if (soundingCount == 0) return;
            PnordeStrum::Performer::Setup setup;
            setup.notes = sounding.data();
            setup.count = soundingCount;
            if (std::any_of(slideFrom.begin(), slideFrom.end(), [](int s) { return s != 0; })) setup.slideFrom = slideFrom.data();
            setup.velocity = getChordVelocity();
            setup.patternIndex = PnordeStrum::patternOf(packed);
            setup.grid = strumGridFor(packed);
            setup.swing = strumSwingFor(packed);
            setup.origin = strumOriginFor(at);
            setup.stepEnd = bandStrumTick >= 0
                ? juce::jmin(chordEnd, chordLaneOrigin + static_cast<double>(bandStrumTick + 1) * strumStepDuration)
                : chordEnd;
            setup.strumBeatsPerMs = strumBeatsPerMs;
            setup.strumSpeed = static_cast<float>(getStrumFeel()) / 100.0f;
            setup.start = at;
            setup.end = chordEnd;
            setup.gate = 0.9f;
            humaniseSetup(setup);
            bandPerformer.begin(setup);
            bandHitPlays = false;
            bandPerformer.fire(at, bandEmit);
        };
        // Starting (or looping back) part-way through a step: chase its chord.
        const std::int64_t startTick = PnordeChordClock::tickAt(start + 1.0e-7, chordLaneOrigin, chordStepDuration);
        if (startTick != bandLastTick) bandBegin(start, startTick);
        double cursor = start;
        int bandGuard = 0;
        while (++bandGuard < 4096)
        {
            std::int64_t k = static_cast<std::int64_t>(std::ceil((cursor - chordLaneOrigin) / chordStepDuration - 1.0e-9));
            if (k <= bandLastTick) k = bandLastTick + 1;
            const double boundaryTime = chordLaneOrigin + static_cast<double>(k) * chordStepDuration;
            const double performerTime = bandPerformer.nextTime();
            const double endTime = bandPerformer.active() ? bandPerformer.endTime() : end + 1.0;
            const double strumChange = bandPerformer.active() && bandStrumTick >= 0 && strumStepDuration > 1.0e-9
                ? chordLaneOrigin + static_cast<double>(bandStrumTick + 1) * strumStepDuration : end + 1.0;
            const double rollTime = bandRolls ? bandRoller.nextTime() : end + 1.0;
            const double t = juce::jmin(juce::jmin(juce::jmin(boundaryTime, performerTime), juce::jmin(endTime, strumChange)), rollTime);
            if (t >= end - eps) break;
            cursor = t;
            if (bandRolls && bandRoller.changesAt() <= t + PnordeRatchet::same)
            {
                const double at = bandRoller.changesAt();
                const bool rolledBefore = bandRoller.rolls();
                const bool starts = bandRoller.change(rollCell).what == PnordeRatchet::Answer::play;
                if (bandChord.on && (starts || (rolledBefore && !bandRoller.rolls() && bandRoller.holdsNote() && bandChord.flows))) bandResume(at);
                continue;
            }
            if (boundaryTime <= t + (bandRolls ? PnordeRatchet::same : eps)) { bandBegin(boundaryTime, k); continue; }
            if (bandRolls && bandRoller.hitAt() <= t + eps)
            {
                const double at = bandRoller.hitAt();
                const auto answer = bandRoller.hit(rollCell);
                if (bandChord.on && answer.what != PnordeRatchet::Answer::nothing) bandHit(at, answer, nullptr);
                continue;
            }
            if (endTime <= t + eps) { bandPerformer.fire(t, bandEmit); bandStop(offsetAt(t)); continue; }
            if (strumChange <= t + eps)
            {
                // A FREE STRUM lane changes pattern in the middle of the chord.
                bandStrumTick = PnordeChordClock::tickAt(t + 1.0e-7, chordLaneOrigin, strumStepDuration);
                const int packed = strumOn ? strumHeardAt(t + 1.0e-7) : 0;
                const double stepStart = chordLaneOrigin + static_cast<double>(bandStrumTick) * strumStepDuration;
                const double chordEnd = chordLaneOrigin + static_cast<double>(bandLastTick + 1) * chordStepDuration;
                bandPerformer.readBackwards(strumReadsBack(t + 1.0e-7));
                bandPerformer.retarget(PnordeStrum::patternOf(packed), strumGridFor(packed), strumSwingFor(packed),
                    getStrumLock() == 0 ? chordLaneOrigin : stepStart,
                    juce::jmin(chordEnd, stepStart + strumStepDuration), t,
                    PnordeStrum::patternOf(packed) != 0 || PnordeStrum::hasOwnGrid(packed));
                bandPerformer.fire(t, bandEmit);
                continue;
            }
            bandPerformer.fire(t, bandEmit);
        }
    }
    else if (bandPerformer.active() || bandPerformer.anythingSounding())
    {
        bandStop(0);
        bandLastTick = std::numeric_limits<std::int64_t>::min();
    }
    if (bandMuted) { bandRoller.forget(); bandChord.on = false; bandLastTick = std::numeric_limits<std::int64_t>::min(); }
    // ---- v0.17.0 BASS ------------------------------------------------------
    // Its cells ask which chord sounds, whoever plays the chords. A CHORD step without notes keeps the
    // chord before it. The first step is where the CHORD lane's first step is.
    if (bassPlays())
    {
        bassLane = getBassLane();
        const auto chordAt = [&](double at) noexcept
        {
            const auto tick = PnordeChordClock::tickAt(at, chordLaneOrigin, chordStepDuration);
            for (int back = 0; back < 2 * getChordLaneLength(); ++back)
            {
                const int cell = heardCell(PnordeMutate::chordTarget, PnordePlayback::indexFrom(chordReversePhase.position(0, tick - back), getLaneBegin(chordRow), getChordLaneLength(), getChordDirection(), getChordLaneStart(), chordRandomRow));
                if (getChordNoteCount(cell) > 0) return getChordHarmony(cell);
            }
            return PnordeBass::Harmony {};
        };
        const auto chordAfter = [&](double at) noexcept
        { return chordLaneOrigin + static_cast<double>(PnordeChordClock::tickAt(at + 1.0e-7, chordLaneOrigin, chordStepDuration) + 1) * chordStepDuration; };
        if (bassPartNow == allButTheBass && bassNote >= 0) bassOut(0, false, 0, 0);      // just left to another PNORDE: do not let a long note ring on
        if (bassPlayer.sounding() && !bassLane.anyNote()) bassStop(0);                    // the notes were taken away
        bassPlayer.process(bassLane, getBassTonality(), chordLaneOrigin, start, end, chordAt, chordAfter,
                           [&](double at, bool on, int note, int velocity) { bassOut(offsetAt(at), on, note, velocity); });
        bassBeat.store(end - chordLaneOrigin, std::memory_order_relaxed);
    }
    else if (bassPlayer.sounding() || bassNote >= 0) { bassStop(0); bassOut(0, false, 0, 0); bassBeat.store(-1.0, std::memory_order_relaxed); }
    const double lastPpq = start + (numSamples - 1) * perSample;
    for (int row = 0; row < laneCount; ++row)
    {
        const int source = row == rollRow ? rollSource(rollClock.tickAt(lastPpq)) : stepAt(row, lastPpq);
        // Publish the POSITION the user sees, not the source-cell index.
        // This keeps the glowing playhead at the correct rotated slot.
        const int visible = PnordeRotation::visibleFrom(source, getLaneBegin(row),
            getLaneLength(row), getLaneRotation(row));
        laneCurrentSteps[row].store(visible, std::memory_order_relaxed);
        if (row == 0) currentStep.store(visible, std::memory_order_relaxed);
        roundsNow[static_cast<size_t>(row)].store(PnordeRounds::place(roundOf(row, globalReversePhase.position(row, row == rollRow ? rollClock.tickAt(lastPpq)
            : PnordeSwing::tickAt(lastPpq, lanePhaseOrigins[row], laneDuration(row), getLaneSwing(row)))), PnordeRounds::displayCycle), std::memory_order_relaxed);
    }
}

// The DAW wants to show the window.
juce::AudioProcessorEditor*
PolyrhythmMIDIProcessor::createEditor()
{
    const PnordeShutdownTrace::Timed trace("editor: open");
    return new PolyrhythmMIDIEditor(*this);
}

// WHAT HAPPENS HERE: QUICK PROGRAM SAVE: Read current editable state into the outgoing slot before another Quick Program replaces it.
// v0.11.0: "1,2,3" lists for saved cells. juce::String += re-measures the whole
// text for every number, which made each save (and each Undo step) slow.
template <typename Getter>
static juce::String pnordeJoinNumbers(int count, Getter getter, char separator = ',')
{
    std::string text;
    text.reserve(static_cast<size_t>(count) * 4);
    char number[16];
    for (int i = 0; i < count; ++i)
    {
        if (i > 0 && separator != 0) text.push_back(separator);
        const auto end = std::to_chars(number, number + sizeof(number), static_cast<int>(getter(i))).ptr;
        text.append(number, end);
    }
    return juce::String(text.c_str(), text.size());
}

// ---- MUTATE in the song (v0.25.0) ----
// For an older PNORDE the row is simply not in use: it shows the song without the MUTATE lane, and plays what you wrote.
void PolyrhythmMIDIProcessor::saveMutate(juce::ValueTree& state) const
{
    const int row = getMutateRow();
    const auto entry = [&state](const char* name, bool used, const juce::var& value)
    { if (used) state.setProperty(name, value, nullptr); else state.removeProperty(name, nullptr); };
    entry("PnordeMutateRow", row >= 0, row);
    entry("PnordeMutateCells", row >= 0, row >= 0 ? pnordeJoinNumbers(maxSteps, [this, row](int i) { return getLaneValue(row, i); }) : juce::String());
    entry("PnordeMutateLanes", row >= 0 && getMutateTargets() != PnordeMutate::usualTargets, getMutateTargets());
    entry("PnordeMutateSeed", row >= 0 && getMutateSeed() != 1, getMutateSeed());
    juce::StringArray now;                                   // LOCKED: "lane:cell=what is played there"
    if (row >= 0 && isMutateLocked())
        for (int target = 0; target < PnordeMutate::targetCount; ++target)
            for (int cell = 0; cell < maxSteps; ++cell)
                if (const int value = getMutation(target, cell); value != PnordeMutate::asWritten) now.add(juce::String(target) + ":" + juce::String(cell) + "=" + juce::String(value));
    entry("PnordeMutateNow", !now.isEmpty(), now.joinIntoString(","));
}
// The last thing when a song or a Quick Program is opened: all other lanes are there already.
void PolyrhythmMIDIProcessor::loadMutate(const juce::ValueTree& state)
{
    using M = PnordeMutate;
    const int saved = static_cast<int>(state.getProperty("PnordeMutateRow", 0));
    if (saved < baseLanes || saved >= laneCount) return;
    int row = saved;
    if (isOptionalLaneEnabled(row)) row = freeMutateRow();   // an older PNORDE has put another lane there in the meantime
    if (row < 0) return;
    laneTypes[static_cast<size_t>(row - baseLanes)].store(static_cast<int>(PnordeLane::Type::mutate), std::memory_order_relaxed);
    if (row != saved)
    {
        for (int step = 0; step < maxSteps; ++step) clearCell(row, step);
        setLaneBegin(row, 0); setLaneLength(row, M::usualLength); setLaneStartStep(row, 0); setLaneRotation(row, 0);
        setLaneDivision(row, M::usualDivision); setLaneTiming(row, 0); setLaneDirection(row, 0);
    }
    const auto cells = juce::StringArray::fromTokens(state.getProperty("PnordeMutateCells").toString(), ",", "");
    for (int step = 0; step < maxSteps; ++step) setLaneValue(row, step, cells.size() == maxSteps ? cells[step].getIntValue() : step == 0 ? M::restore : 0);
    mutateSeed.store(PnordeLimits::mutateSeed.keep(static_cast<int>(state.getProperty("PnordeMutateSeed", 1))), std::memory_order_relaxed);
    mutateTargets.store(static_cast<int>(state.getProperty("PnordeMutateLanes", static_cast<int>(M::usualTargets))) & M::allTargets & ~(1 << row), std::memory_order_relaxed);
    mutateLane.store(row, std::memory_order_release);
    if (isMutateLocked())
        for (const auto& one : juce::StringArray::fromTokens(state.getProperty("PnordeMutateNow").toString(), ",", ""))
        {
            const int target = one.upToFirstOccurrenceOf(":", false, false).getIntValue(), cell = one.fromFirstOccurrenceOf(":", false, false).getIntValue();
            const int value = one.contains("=") ? one.fromFirstOccurrenceOf("=", false, false).getIntValue() : static_cast<int>(M::asWritten);
            const auto kind = one.contains(":") && juce::isPositiveAndBelow(target, M::targetCount) ? mutateKind(target) : M::none;
            const bool allowed = kind == M::gates || kind == M::switches || kind == M::amounts ? value >= 0 && value <= 100
                : kind == M::pitches ? value >= -120 && value <= 120 : kind == M::places ? value >= 0 && value <= 127
                : kind == M::octaves ? value >= -4 && value <= 4 : kind == M::numbers ? value >= 0 && value <= 16
                : kind == M::others ? juce::isPositiveAndBelow(value, maxSteps)
                : kind == M::rolls && (juce::isPositiveAndBelow(value, maxSteps) || (value > M::rollOf && value <= M::rollOf + 16));
            if (!allowed || !juce::isPositiveAndBelow(cell, maxSteps)) continue;
            mutations[static_cast<size_t>(target)][static_cast<size_t>(cell)].store(static_cast<M::Cell>(value), std::memory_order_relaxed);
            mutated.store(true, std::memory_order_relaxed);
        }
    mutateAgain.store(!isMutateLocked(), std::memory_order_release);
    mutateVersion.fetch_add(1, std::memory_order_relaxed);
}

// Writes the scene into destData and returns the same scene as XML, so a
// project save need not read back what it has just written (v0.11.0).
std::unique_ptr<juce::XmlElement> PolyrhythmMIDIProcessor::captureCurrentProgram(
    juce::MemoryBlock& destData)
{
    // This copy still holds every entry of the song as it was OPENED.
    auto state = parameters.copyState();
    // v0.14.1 BACK TO NORMAL. Some settings are only written when they are not at their normal value, so
    // that songs which do not use them stay as they are. "Normal" then has to take the old entry out again,
    // or the old value is back the next time the song is opened (also after UNDO, a Quick Program and DRAG).
    // NEW SETTING OF THIS KIND? Always write it with this line, never with "if (...) state.setProperty(...)".
    // tests/test_juce_program_state.cpp finds every entry of this kind and fails when one does not go away.
    const auto onlyWhenUsed = [&state](const char* property, bool used, const juce::var& value)
    {
        if (used) state.setProperty(property, value, nullptr); else state.removeProperty(property, nullptr);
    };

    // Save all 256 gates as a compact string of 0s and 1s.
    const auto patternData = pnordeJoinNumbers(static_cast<int>(pattern.size()),
        [this](int i) { return getStepEnabled(i) ? 1 : 0; }, 0);

    state.setProperty(
        "NovaPattern", patternData, nullptr);
    // An optional 128-bit ASCII mask is simple to validate, copy between Quick
    // Programs and read without allocating anything on the MIDI audio thread.
    const auto pitchOnMask = pnordeJoinNumbers(maxSteps, [this](int i) { return getPitchCellEnabled(i) ? 1 : 0; }, 0);
    state.setProperty("PnordePitchCellEnabled", pitchOnMask, nullptr);

    state.setProperty(
        "NovaSequenceLength", getSequenceLength(), nullptr);

    state.setProperty(
        "NovaClockDivision", getClockDivisionIndex(), nullptr);

    // New project-state version marker: keeps new instances Major while giving
    // genuinely old, unversioned projects their original Free 0.1 behaviour.
    // Save it with host state/presets so moving machines requires no registry.
    state.setProperty("PnordeStateSchema", PnordeProjectVersion::schema, nullptr);
    state.setProperty("PnordeSavedBuild", PnordeProjectVersion::build, nullptr);
    state.setProperty("PnordeSavedPluginVersion", PnordeProjectVersion::release, nullptr);
    // Each bank snapshot owns all PROGRAM lane musical data, so scene reset,
    // copy and ordinary preset save/load have independent trigger patterns.
    state.setProperty("PnordeProgramLaneLength", getProgramLaneLength(), nullptr);
    state.setProperty("PnordeProgramLaneDivision", getProgramLaneDivision(), nullptr);
    state.setProperty("PnordeProgramLaneTiming", getProgramLaneTiming(), nullptr);
    state.setProperty("PnordeProgramLaneStart", getProgramLaneStart(), nullptr);
    state.setProperty("PnordeProgramLaneRotation", getProgramLaneRotation(), nullptr);
    const auto programValues = pnordeJoinNumbers(maxSteps, [this](int n) { return getProgramLaneValue(n); });
    state.setProperty("PnordeProgramLaneValues", programValues, nullptr);
    state.setProperty("PnordeHppdFps", getHppdFps(), nullptr);
    state.setProperty("PnordeHypnosis", getHypnosis(), nullptr);
    state.setProperty("PnordeVisualGlowEnabled", getVisualGlowEnabled(), nullptr);
    for (int row = 0; row < laneCount; ++row)
    {
        state.setProperty("PnordeLaneName" + juce::String(row), getLaneName(row), nullptr);
        state.setProperty("PnordeLaneStart" + juce::String(row), getLaneStartStep(row), nullptr);
        state.setProperty("PnordeLaneRotation" + juce::String(row), getLaneRotation(row), nullptr);
    }

    {   // v0.23.0: only written when there are any. An older PNORDE does not know them and plays the whole lane.
        bool any = false;
        for (int row = 0; row <= chordRow; ++row) any = any || getLaneBegin(row) > 0;
        onlyWhenUsed("PnordeLaneBegins", any, any ? pnordeJoinNumbers(chordRow + 1, [this](int row) { return getLaneBegin(row); }) : juce::String());
    }
    // Versioned lane data; older saved projects still load the original SEQ properties.
    // CHORD memory lives in each musical scene, not in computer preferences.
    // One compact property contains 128 semicolon-separated step entries.
    // '-' means empty; otherwise decimal MIDI notes separated by dots.
    std::string chordMemory;
    for (int step = 0; step < maxSteps; ++step)
    {
        if (step) chordMemory += ";";
        const int count = getChordNoteCount(step);
        if (count == 0) { chordMemory += "-"; continue; }
        for (int voice = 0; voice < count; ++voice)
        {
            if (voice) chordMemory += ".";
            chordMemory += std::to_string(getChordNote(step, voice));
        }
    }
    state.setProperty("PnordeChordNotes", juce::String(chordMemory), nullptr);
    state.setProperty("PnordeChordLaneLength", getChordLaneLength(), nullptr);
    state.setProperty("PnordeChordLaneDivision", getChordLaneDivision(), nullptr);
    state.setProperty("PnordeChordLaneTiming", getChordLaneTiming(), nullptr);
    state.setProperty("PnordeChordLaneStart", getChordLaneStart(), nullptr);
    state.setProperty("PnordeChordPriority", getChordPriority() ? 1 : 0, nullptr);
    // Scene-local metadata is separate from the original notes. Chord edits
    // stay reversible and survive project/preset saves and Program copies.
    const auto serializeChordValues = [&](auto getter) { return pnordeJoinNumbers(maxSteps, getter); };
    state.setProperty("PnordeChordSemitones", serializeChordValues(
        [this](int i) { return getChordSemitones(i); }), nullptr);
    state.setProperty("PnordeChordOctaves", serializeChordValues(
        [this](int i) { return getChordOctaves(i); }), nullptr);
    state.setProperty("PnordeChordOptions", serializeChordValues(
        [this](int i) { return (getChordFollowOctave(i) ? 1 : 0) |
            (chordOptions[static_cast<size_t>(i)].load() & 2); }), nullptr);      // its own setting, also while MATCH KEY is on
    {   // v0.25.1 MATCH KEY, and the scales the chords come from. An older PNORDE leaves them alone and plays every chord by its own setting.
        const auto any = [this](const auto& list) { return std::any_of(list.begin(), list.end(), [](const auto& v) { return static_cast<int>(v.load()) != 0; }); };
        onlyWhenUsed("PnordeChordMatch", getChordMatch(), 1);
        onlyWhenUsed("PnordeChordExceptions", any(chordExceptions), serializeChordValues([this](int i) { return isChordException(i) ? 1 : 0; }));
        onlyWhenUsed("PnordeChordFrom", any(chordFrom), serializeChordValues([this](int i) { return chordFrom[static_cast<size_t>(i)].load(); }));
        onlyWhenUsed("PnordeChordMatchFrom", any(chordMatchFrom), serializeChordValues([this](int i) { return chordMatchFrom[static_cast<size_t>(i)].load(); }));
    }
    // v0.9.4 MOVE WITH OCTAVE (own property: older versions ignore it).
    state.setProperty("PnordeChordMoveOctave", serializeChordValues(
        [this](int i) { return getChordMoveOctave(i) ? 1 : 0; }), nullptr);
    state.setProperty("PnordeChordRecordedKeys", serializeChordValues(
        [this](int i) { return getChordRecordedKey(i); }), nullptr);
    state.setProperty("PnordeChordBuilderRecipes", serializeChordValues(
        [this](int i) { return getChordBuilderRecipe(i); }), nullptr);
    // v0.12.0 ROPES: only written when there are any, so other projects stay as they were.
    {
        juce::StringArray slides;
        bool any = false;
        for (int i = 0; i < maxSteps; ++i) { const auto s = getChordSlides(i); any |= s != 0; slides.add(juce::String(static_cast<juce::int64>(s))); }
        onlyWhenUsed("PnordeChordSlides", any, slides.joinIntoString(","));   // v0.14.0: the arrows cut ropes, and they stay cut
    }
    // v0.9.0 STRUM strip (older versions simply ignore these).
    state.setProperty("PnordeStrumShown", getStrumShown() ? 1 : 0, nullptr);
    state.setProperty("PnordeStrumLinked", getStrumLinked() ? 1 : 0, nullptr);
    state.setProperty("PnordeStrumLength", getStrumOwnLength(), nullptr);
    state.setProperty("PnordeStrumDivision", strumDivision.load(std::memory_order_relaxed), nullptr);
    state.setProperty("PnordeStrumTiming", strumTiming.load(std::memory_order_relaxed), nullptr);
    state.setProperty("PnordeStrumStart", strumStart.load(std::memory_order_relaxed), nullptr);
    state.setProperty("PnordeStrumFeel", getStrumFeel(), nullptr);
    // v0.9.1: real-note-value library (numbering 2), LOCK and SWING.
    state.setProperty("PnordeStrumLibrary", 2, nullptr);
    // v0.9.4 MY PATTERNS used by this project travel with it.
    state.setProperty("PnordeMyStrums", serializeMyStrums(), nullptr);
    // THIS SONG strums. When some of them found no place while the song was opened, their text stays in
    // the song as it is: they are not gone because somebody deleted them.
    if (const auto song = serializeSongStrums(); song.isNotEmpty() || !songStrumsLeftOut.load(std::memory_order_relaxed))
        onlyWhenUsed("PnordeSongStrums", song.isNotEmpty(), song);
    // v0.14.0 DIRECTION: only written when it is not as it always was, so an older song stays as it is.
    static_assert(undecided == 0, "nothing written = undecided");
    onlyWhenUsed("PnordeChordDirection", getChordDirection() != 0, getChordDirection());
    onlyWhenUsed("PnordeStrumDirection", getStrumDirection() != 0, getStrumDirection());
    onlyWhenUsed("PnordeChordReverse", getChordReverse() != undecided, getChordReverse());
    onlyWhenUsed("PnordeStrumBackwards", getStrumBackwards() != 0, getStrumBackwards());
    state.setProperty("PnordeStrumLock", getStrumLock(), nullptr);
    state.setProperty("PnordeStrumSwing", getStrumSwing(), nullptr);
    state.setProperty("PnordeChordPlay", getChordPlayMode(), nullptr);
    state.setProperty("PnordeChordChannel", getChordChannel(), nullptr);
    state.setProperty("PnordeChordVelocity", getChordVelocity(), nullptr);
    onlyWhenUsed("PnordeRatchet", getRatchet().on, PnordeRatchet::pack(getRatchet()));                          // v0.22.0
    {   // v0.23.0: the wishes of single cells
        juce::StringArray cells; bool any = false;
        for (const auto& c : ratchetCells) { const auto v = c.load(std::memory_order_relaxed); any = any || v != 0; cells.add(juce::String(static_cast<juce::int64>(v))); }
        any = any && getRatchet().on;
        onlyWhenUsed("PnordeRatchetCells", any, any ? cells.joinIntoString(",") : juce::String());
    }
    onlyWhenUsed("PnordeChordVolume", getChordVolume() != PnordeChordVolume::asBefore, getChordVolume());      // v0.20.0
    state.setProperty("PnordeStrumHumanise", getStrumHumanise(), nullptr);
    state.setProperty("PnordeStrumNoteLength", getStrumNoteLength(), nullptr);
    state.setProperty("PnordeStrumGroove", getStrumGroove(), nullptr);
    state.setProperty("PnordeStrumGrooveDepth", getStrumGrooveDepth(), nullptr);
    state.setProperty("PnordeVoiceBalance", getVoiceBalance(), nullptr);
    {
        juce::StringArray feelText;
        for (int v : getHumanFeel()) feelText.add(juce::String(v));
        state.setProperty("PnordeHumanFeel", feelText.joinIntoString(","), nullptr);
    }
    const auto compositionText = getCompositionMemory(), rhythmText = getRhythmMemory();
    onlyWhenUsed("PnordeCompositionMemory", compositionText.isNotEmpty(), compositionText);
    onlyWhenUsed("PnordeRhythmMemory", rhythmText.isNotEmpty(), rhythmText);
    {   // v0.17.0 BASS: nothing at all in songs without one
        const auto text = getBassMemory();
        bool used = getBassOn() || text.isNotEmpty();
        for (int i = 0; i < maxSteps && !used; ++i) used = getBassCell(i) != 0;
        onlyWhenUsed("PnordeBassOn", used, getBassOn() ? 1 : 0);
        onlyWhenUsed("PnordeBassCells", used, used ? pnordeJoinNumbers(maxSteps, [this](int i) { return getBassCell(i); }) : juce::String());
        onlyWhenUsed("PnordeBassLength", used, getBassLength());
        onlyWhenUsed("PnordeBassDivision", used, getBassDivision());
        onlyWhenUsed("PnordeBassTiming", used, getBassTiming());
        onlyWhenUsed("PnordeBassSwing", used, getBassSwing());
        onlyWhenUsed("PnordeBassChannel", used, getBassChannel());
        onlyWhenUsed("PnordeBassLowest", used, getBassLowest());
        onlyWhenUsed("PnordeBassMemory", text.isNotEmpty(), text);
    }
    {   // v0.11.0: only when an instrument is not in standard tuning
        juce::StringArray setups;
        bool special = false;
        for (int i = 0; i < 6; ++i) { setups.add(juce::String(getStringSetup(i))); special = special || getStringSetup(i) != 0; }
        onlyWhenUsed("PnordeStringSetup", special, setups.joinIntoString(","));
    }
    state.setProperty("PnordeStrumSlides", getStrumSlides() ? 1 : 0, nullptr);
    onlyWhenUsed("PnordeStrumMeter", getStrumMeter() != 0, getStrumMeter());   // v0.9.8
    onlyWhenUsed("PnordeRenderLength", getRenderBars() != 4 || getRenderBeats() != 0, getRenderBars() * 64 + getRenderBeats());   // v0.9.9 DRAG SEQUENCE length
    // v0.14.0: strums that older versions do not know are saved twice: in the old place a similar one
    // they can play (PnordeStrum::standIn), the real one beside it.
    state.setProperty("PnordeStrumSteps", serializeChordValues(
        [this](int i) { return PnordeStrum::standIn(getStrumStep(i)); }), nullptr);
    bool newer = false;
    for (int i = 0; i < maxSteps; ++i) newer = newer || PnordeStrum::standIn(getStrumStep(i)) != getStrumStep(i);
    onlyWhenUsed("PnordeStrumStepsNew", newer, newer ? serializeChordValues([this](int i) { return getStrumStep(i); }) : juce::String());
    state.setProperty("NovaLaneDataVersion", 13, nullptr);
    state.setProperty("PnordePitchAnchorLow", getLowPitchAnchor(), nullptr);
    state.setProperty("PnordeOctaveV2Used", parameters.getRawParameterValue("pn_octave_v2_active")->load()>=0.5f,nullptr);
    state.setProperty("PnordePsychedelicEnabled",getPsychedelicEnabled(),nullptr);
    state.setProperty("PnordePsychedelicIntensity",getPsychedelicIntensity(),nullptr);
    state.setProperty("PnordeVibesBleed",getVibesBleed(),nullptr);
    state.setProperty("PnordeVibesMode",getVibesMode(),nullptr);
    state.setProperty("PnordeHppdConfig", getHppdConfig(), nullptr); // v0.7.9
    state.setProperty("PnordeAftertouchGlideUnits", 1, nullptr); // New tempo percentage units
    state.setProperty("PnordeExperimentalReorder", getExperimentalReorderEnabled(), nullptr);
    state.setProperty("PnordeMicroMode", getMicroOutputMode(), nullptr);
    state.setProperty("PnordePolyPressure", getExperimentalPolyPressure(), nullptr);
    const auto visualOrder = pnordeJoinNumbers(optionalCount, [this](int i) { return getDisplayRowAt(i); });
    const auto pressureGlide = pnordeJoinNumbers(maxSteps, [this](int i) { return getAftertouchGlide(i); });
    state.setProperty("PnordeVisualOrder", visualOrder, nullptr);
    juce::String fullOrder;
    for (int i=0; i<visualLaneCount; ++i)
    {
        if (i) fullOrder += ",";
        fullOrder += juce::String(getVisualLaneAt(i));
    }
    state.setProperty("PnordeFullVisualOrder", fullOrder, nullptr);
    onlyWhenUsed("PnordeStripPlaces", getStripPlace(0) != chordRow || getStripPlace(1) != chordRow || getBassFirst(), stripPlacesText());      // v0.25.2
    state.setProperty("PnordeAftertouchGlide", pressureGlide, nullptr);
    state.setProperty("PnordeGlobalOctave", getGlobalOctave(), nullptr);
    state.setProperty("PnordeDefaultMidiChannel", getDefaultMidiChannel(), nullptr);
    state.setProperty("PnordeChannelLaneEnabled", hasMidiChannelLane(), nullptr);
    state.setProperty("PnordeTheme", getThemeIndex(), nullptr);
    state.setProperty("PnordeDarknessPercent", getDarknessPercent(), nullptr);
    state.setProperty("PnordeAnimations", getAnimationsEnabled(), nullptr);
    state.setProperty("PnordeScrollFades", getScrollFadesEnabled(), nullptr);
    state.setProperty("PnordeTooltips", getTooltipsEnabled(), nullptr);
    state.setProperty("PnordeExperimentalLights", getExperimentalLightsEnabled(), nullptr);
    for (int row = modRow; row <= sustainRow; ++row)
        state.setProperty("PnordeDedicated" + juce::String(row), isDedicatedEnabled(row), nullptr);
    const auto vibDepth = pnordeJoinNumbers(maxSteps, [this](int i) { return getVibratoDepth(i); });
    state.setProperty("PnordeVibratoDepth", vibDepth, nullptr);
    // Lane 0's direction also needs a saved readable value. Older snapshots
    // had no NovaLane0Direction property, so their default remains Forward.
    state.setProperty("NovaLane0Direction", getLaneDirection(0), nullptr);
    // Each scene stores its OWN per-cell probability grid. A missing entry
    // in an old preset means 100% on every cell (original behaviour).
    for (int row = 0; row < probabilityRows; ++row)
    {
        const auto percentages = pnordeJoinNumbers(maxSteps, [this, row](int step) { return getCellProbability(row, step); });
        const auto chances = "PnordeProbability" + juce::String(row);
        if (row <= programRow) state.setProperty(chances, percentages, nullptr);
        else
        {   // v0.25.2 CHORD and STRUM: a song that does not use it looks exactly as before
            bool any = false; for (int i = 0; i < maxSteps; ++i) any = any || getCellProbability(row, i) != 100;
            onlyWhenUsed(chances.toRawUTF8(), any, any ? percentages : juce::String());
        }
        // v0.25.0 EVERY Nth TIME, only for a lane that uses it
        bool turns = false; for (int i = 0; i < maxSteps; ++i) turns = turns || getCellRounds(row, i) != PnordeRounds::everyTime;
        const auto property = "PnordeRounds" + juce::String(row);
        onlyWhenUsed(property.toRawUTF8(), turns, turns ? pnordeJoinNumbers(maxSteps, [this, row](int step) { return getCellRounds(row, step); }) : juce::String());
    }
    onlyWhenUsed("PnordeStepNudge", nudgedSteps.load(std::memory_order_relaxed) > 0, pnordeJoinNumbers(maxSteps, [this](int step) { return getStepNudge(step); }));      // v0.25.0 EARLY / LATE
    state.setProperty("NovaKey", getKey(), nullptr);
    state.setProperty("NovaScale", getScale(), nullptr);
    state.setProperty("NovaGlobalClock", getGlobalClockIndex(), nullptr);
    state.setProperty("NovaBendRange", getBendRangeIndex(), nullptr);
    state.setProperty("NovaCustomCCCount", getCustomCCCount(), nullptr);
    onlyWhenUsed("PnordeCableChannel", getCableChannel() > 0, getCableChannel());
    onlyWhenUsed("PnordeCablePicked", isCableChannelPicked(), 1);
    onlyWhenUsed("PnordeCablePasses", getCablePasses() != 0, getCablePasses());
    // (Without a place on the cable only the song's own word counts: the port belongs to all PNORDEs of the DAW.)
    const auto cablePort = [this] { const juce::ScopedLock lock(cableLock); return cableLine.load() != nullptr && cableHub != nullptr ? cableHub->getCable() : cablePortName; }();
    onlyWhenUsed("PnordeCablePort", cablePort.isNotEmpty(), cablePort);
    for (int i = 0; i < optionalCount; ++i)
    {
        state.setProperty("PnordeOptionalType" + juce::String(i), i + baseLanes == getMutateRow() ? static_cast<int>(PnordeLane::defaultType(i + baseLanes)) : getOptionalLaneType(i + baseLanes), nullptr);
        state.setProperty("NovaCustomCC" + juce::String(i), getCustomCCNumber(i), nullptr);
        onlyWhenUsed(("PnordeCable" + juce::String(i)).toRawUTF8(), isOnCable(i), 1);
        state.setProperty("PnordeMacroType" + juce::String(i), getMacroType(i), nullptr);
        state.setProperty("PnordeMacroChannel" + juce::String(i), getMacroChannel(i), nullptr);
        state.setProperty("NovaCustomCCLabel" + juce::String(i), getCustomCCLabel(i), nullptr);
        const auto transitions = pnordeJoinNumbers(maxSteps, [this, i](int j) { return getCCTransitionMs(i, j); });
        state.setProperty("NovaCCGlidePercent" + juce::String(i), transitions, nullptr);
        const auto dedicatedGlides = pnordeJoinNumbers(maxSteps, [this, i](int j) { return getOptionalGlide(i + baseLanes, j); });
        state.setProperty("PnordeOptionalGlide" + juce::String(i), dedicatedGlides, nullptr);
    }
    for (int row = 1; row < laneCount; ++row)
    {
        const auto prefix = "NovaLane" + juce::String(row);
        state.setProperty(prefix + "Length", getLaneLength(row), nullptr);
        state.setProperty(prefix + "Division", getLaneDivision(row), nullptr);
        state.setProperty(prefix + "Timing", getLaneTiming(row), nullptr);
        state.setProperty(prefix + "Direction", getLaneDirection(row), nullptr);
        const bool hidden = row == getMutateRow();           // v0.25.0: an empty row for an older PNORDE
        const auto values = pnordeJoinNumbers(maxSteps, [this, row, hidden](int i) { return !hidden ? getLaneValue(row, i) : row == panRow ? 64 : 0; });
        state.setProperty(prefix + "Values", values, nullptr);
    }
    saveMutate(state);

    state.setProperty(
        "NovaEditorWidth", getEditorWidth(), nullptr);

    state.setProperty(
        "NovaEditorHeight", getEditorHeight(), nullptr);

    std::unique_ptr<juce::XmlElement> xml(state.createXml());

    if (xml != nullptr)
        copyXmlToBinary(*xml, destData);
    return xml;
}

// The bounded XML-envelope checker is implemented below with the other
// native-preset validators. Forward-declare it for the internal bank path.
namespace { bool pnordeStateEnvelopeIsSafe(const void*, int, int) noexcept; }

// Performance appearance is intentionally GLOBAL. Host and preset project
// restore may change it, but selecting a musical program cannot.
bool PolyrhythmMIDIProcessor::restoreProgramSnapshot(
    const juce::MemoryBlock& snapshot, int destination,
    std::uint64_t* preparationUs, std::uint64_t* validatedLoadUs, bool onlyLook)
{
    // A timer is deliberately NOT started for ordinary switches with
    // diagnostics disabled. Scene parsing and loading are unchanged.
    const bool measure = preparationUs != nullptr && validatedLoadUs != nullptr;
    if (preparationUs) *preparationUs = 0;
    if (validatedLoadUs) *validatedLoadUs = 0;
    const auto preparationStartUs = measure ? pnordeDevClockUs() : 0;
    // Do NOT load a scene's old theme/darkness/HPPD parameters then change
    // them back. APVTS replacement may notify Live and momentarily render the
    // wrong scene appearance, even when the final values seem correct.
    // Instead overwrite visual-only fields in a PRIVATE snapshot before
    // the normal validated loader sees it. Musical fields remain untouched.
    // The internal bank still stores normal bounded JUCE binary state.
    // Check its envelope before decoding, as the old validated loader did.
    if (!pnordeStateEnvelopeIsSafe(snapshot.getData(),
        static_cast<int>(snapshot.getSize()), getParameters().size())) return false;
    std::unique_ptr<juce::XmlElement> input(getXmlFromBinary(
        snapshot.getData(), static_cast<int>(snapshot.getSize())));
    if (!input || !input->hasTagName(parameters.state.getType())) return false;
    auto scene = juce::ValueTree::fromXml(*input);
    if (!scene.isValid()) return false;
    const auto liveParameters = parameters.copyState();
    // Keep display controls GLOBAL while also pinning the host's Quick
    // Program parameter. All these are APVTS child nodes, not root properties.
    // Deliberately DO NOT preserve pn_global_reverse: it belongs to each scene.
    // A parameter ID is a local name, not the processor's musical KEY.
    for (const char* globalParameterId : {"pn_darkness", "pn_theme", "pn_theme_extension", "pn_theme_cyber",
                            "pn_animations", "pn_vibes_bleed", "pn_hppd_fps",
                            "pn_hypnosis", "pn_program_slot", "pn_play_enabled"})
        pnordeKeepLiveParameter(scene, liveParameters, globalParameterId);

    scene.setProperty("PnordeTheme", getThemeIndex(), nullptr);
    scene.setProperty("PnordeDarknessPercent", getDarknessPercent(), nullptr);
    scene.setProperty("PnordeAnimations", getAnimationsEnabled(), nullptr);
    scene.setProperty("PnordeScrollFades", getScrollFadesEnabled(), nullptr);
    scene.setProperty("PnordeTooltips", getTooltipsEnabled(), nullptr);
    scene.setProperty("PnordeExperimentalLights", getExperimentalLightsEnabled(), nullptr);
    scene.setProperty("PnordeVisualGlowEnabled", getVisualGlowEnabled(), nullptr);
    scene.setProperty("PnordePsychedelicEnabled", getPsychedelicEnabled(), nullptr);
    scene.setProperty("PnordePsychedelicIntensity", getPsychedelicIntensity(), nullptr);
    scene.setProperty("PnordeVibesMode", getVibesMode(), nullptr);
    scene.setProperty("PnordeHppdConfig", getHppdConfig(), nullptr);
    scene.setProperty("PnordeVibesBleed", getVibesBleed(), nullptr);
    scene.setProperty("PnordeHypnosis", getHypnosis(), nullptr);
    scene.setProperty("PnordeHppdFps", getHppdFps(), nullptr);
    scene.setProperty("PnordeExperimentalReorder", getExperimentalReorderEnabled(), nullptr);
    scene.setProperty("NovaEditorWidth", getEditorWidth(), nullptr);
    scene.setProperty("NovaEditorHeight", getEditorHeight(), nullptr);
    juce::String visualOrder;
    for (int i = 0; i < optionalCount; ++i)
    {
        if (i != 0) visualOrder += ",";
        visualOrder += juce::String(getDisplayRowAt(i));
    }
    scene.setProperty("PnordeVisualOrder", visualOrder, nullptr);
    juce::String fullOrder;
    for (int i=0; i<visualLaneCount; ++i)
    {
        if (i) fullOrder += ",";
        fullOrder += juce::String(getVisualLaneAt(i));
    }
    scene.setProperty("PnordeFullVisualOrder", fullOrder, nullptr);
    scene.setProperty("PnordeStripPlaces", stripPlacesText(), nullptr);

    // v0.6.29: the original path converted this already validated ValueTree
    // back to XML + JUCE binary, then parsed XML into another ValueTree.
    // That did redundant work on every Quick Program switch. Keep exactly
    // the same strict loadValidatedTree() checks, without the round trip.
    // The destination is authoritative. Never infer it from the APVTS raw
    // value while replacing a scene: that was the program snap-back race.
    snapshotTargetProgram = juce::jlimit(0, programCount - 1, destination);
    applyingProgramSnapshot = true;
    const auto loadStartUs = measure ? pnordeDevClockUs() : 0;
    if (measure) *preparationUs = loadStartUs - preparationStartUs;
    const bool success = loadValidatedTree(std::move(scene), onlyLook);
    if (measure) *validatedLoadUs = pnordeDevClockUs() - loadStartUs;
    applyingProgramSnapshot = false;
    snapshotTargetProgram = -1;
    return success;
}

// ---- PROGRAM LANE -----------------------------------------------------------
// Changes the Quick Program while the song plays.
// 0 = nothing, 1..4 = switch to that program.
int PolyrhythmMIDIProcessor::getProgramLaneValue(int step) const noexcept
{
    return step >= 0 && step < maxSteps
        ? programLaneCells[static_cast<size_t>(step)].load(std::memory_order_relaxed) : 0;
}
// Change one cell.
void PolyrhythmMIDIProcessor::setProgramLaneValue(int step, int value) noexcept
{
    if (step >= 0 && step < maxSteps)
        programLaneCells[static_cast<size_t>(step)].store(PnordeLimits::programCell.keep(value), std::memory_order_relaxed);
}
// Its length.
int PolyrhythmMIDIProcessor::getProgramLaneLength() const noexcept
{ return programLaneLength.load(std::memory_order_relaxed); }
// Change it.
void PolyrhythmMIDIProcessor::setProgramLaneLength(int n) noexcept
{
    programLaneLength.store(PnordeLimits::laneLength.keep(n), std::memory_order_relaxed);
    setProgramLaneStart(getProgramLaneStart());
}
// How long one cell is.
int PolyrhythmMIDIProcessor::getProgramLaneDivision() const noexcept
{ return programLaneDivision.load(std::memory_order_relaxed); }
// Change it.
void PolyrhythmMIDIProcessor::setProgramLaneDivision(int n) noexcept
{ programLaneDivision.store(PnordeLimits::division.keep(n), std::memory_order_relaxed); }
// Normal, triplet or dotted.
int PolyrhythmMIDIProcessor::getProgramLaneTiming() const noexcept
{ return programLaneTiming.load(std::memory_order_relaxed); }
// Change it.
void PolyrhythmMIDIProcessor::setProgramLaneTiming(int n) noexcept
{ programLaneTiming.store(PnordeLimits::timing.keep(n), std::memory_order_relaxed); }
// The cell it starts with after RESET.
int PolyrhythmMIDIProcessor::getProgramLaneStart() const noexcept
{ return juce::jmax(getLaneBegin(programRow), programLaneStart.load(std::memory_order_relaxed)); }
// Change it.
void PolyrhythmMIDIProcessor::setProgramLaneStart(int n) noexcept
{ programLaneStart.store(juce::jlimit(0, getProgramLaneLength() - 1, n), std::memory_order_relaxed); }
// The cell playing now.
int PolyrhythmMIDIProcessor::getProgramLaneCurrentStep() const noexcept
{ return programLaneCurrent.load(std::memory_order_relaxed); }
// 0..1: how far that cell has played.
float PolyrhythmMIDIProcessor::getProgramLaneProgress() const noexcept
{ return programLaneProgress.load(std::memory_order_relaxed); }

// ---- COPY, PASTE, CLEAR -----------------------------------------------------
// What the lane menus do.
// Repeat the lane behind itself, twice as long.
bool PolyrhythmMIDIProcessor::duplicateLanePattern(int row)
{
    if (row < 0 || row >= laneCount) return false;
    const int end = getLaneLength(row), length = end - getLaneBegin(row);      // v0.23.0: only what plays is doubled
    if (length < 1 || end + length > maxSteps) return false;
    for (int i = end - length; i < end; ++i) copyCell(row, i, i + length);
    setLaneLength(row, end + length);
    return true;
}

// Everything about a lane (cells, length, clock ...) in one package.
PolyrhythmMIDIProcessor::LaneClip PolyrhythmMIDIProcessor::copyLane(int row) const
{
    LaneClip clip;
    if (row < 0 || row >= laneCount) return clip;
    clip.kind = laneClipKind(row);
    clip.begin = getLaneBegin(row);
    clip.length = getLaneLength(row); clip.start = getLaneStartStep(row); clip.rotation = getLaneRotation(row);
    clip.direction = getLaneDirection(row); clip.division = getLaneDivision(row); clip.timing = getLaneTiming(row); clip.swing = getLaneSwing(row);
    const int type = row >= baseLanes ? getOptionalLaneType(row) : -1;
    for (int i = 0; i < maxSteps; ++i)
    {
        const auto s = static_cast<size_t>(i);
        clip.value[s] = row == 0 ? (getStepEnabled(i) ? 1 : 0) : getLaneValue(row, i);
        clip.chance[s] = getCellProbability(row, i);
        clip.glide[s] = row == 6 ? getAftertouchGlide(i) : row >= baseLanes ? getOptionalGlide(row, i) : 0;
        clip.extra[s] = row == 1 ? (getPitchCellEnabled(i) ? 1 : 0) : type == 0 ? getCCTransitionMs(row - baseLanes, i) : type == 3 ? getVibratoDepth(i) : 0;
        if (type == static_cast<int>(PnordeLane::Type::noteRepeat)) clip.rolls[s] = ratchetCells[s].load(std::memory_order_relaxed);
        clip.rounds[s] = getCellRounds(row, i); clip.nudge[s] = row == 0 ? getStepNudge(i) : 0;
    }
    return clip;
}

// Put such a package into another lane.
bool PolyrhythmMIDIProcessor::pasteLane(int row, const LaneClip& clip)
{
    if (clip.kind < 0 || clip.kind != laneClipKind(row)) return false;
    const int type = row >= baseLanes ? getOptionalLaneType(row) : -1;
    for (int i = 0; i < maxSteps; ++i)
    {
        const auto s = static_cast<size_t>(i);
        if (row == 0) setStepEnabled(i, clip.value[s] != 0); else setLaneValue(row, i, clip.value[s]);
        setCellProbability(row, i, clip.chance[s]);
        setCellRounds(row, i, clip.rounds[s]); if (row == 0) setStepNudge(i, clip.nudge[s]);
        if (row == 6) setAftertouchGlide(i, clip.glide[s]);
        else if (row >= baseLanes) setOptionalGlide(row, i, clip.glide[s]);
        if (row == 1) setPitchCellEnabled(i, clip.extra[s] != 0);
        else if (type == 0) setCCTransitionMs(row - baseLanes, i, clip.extra[s]);
        else if (type == 3) setVibratoDepth(i, clip.extra[s]);
        else if (type == static_cast<int>(PnordeLane::Type::noteRepeat)) setRatchetCell(i, PnordeRatchet::unpackOwn(clip.rolls[s]));
    }
    setLaneLength(row, clip.length); setLaneBegin(row, clip.begin); setLaneStartStep(row, clip.start); bringBackRotation(row, clip.rotation);
    setLaneDirection(row, clip.direction); setLaneDivision(row, clip.division); setLaneTiming(row, clip.timing); setLaneSwing(row, clip.swing);
    return true;
}

// All cells back to their normal value.
void PolyrhythmMIDIProcessor::clearLane(int row)
{
    for (int i = 0; i < maxSteps; ++i) clearCell(row, i);
}

// v0.23.0 CROP: what is outside the two markers is thrown away (UNDO brings it back). What was left sounds the same.
bool PolyrhythmMIDIProcessor::cropLane(int row)
{
    if (row < 0 || row > chordRow) return false;
    const int begin = getLaneBegin(row), length = lengthOf(row), left = length - begin, start = startOf(row) - begin;
    bool anything = begin > 0;
    if (row == chordRow)
    {
        auto clip = copyChordLane();
        std::vector<LaneClip::Chord> kept(static_cast<size_t>(maxSteps));
        for (auto& c : kept) { c.notes.fill(-1); c.key = getKey(); }
        for (int i = 0; i < maxSteps; ++i) if (i < left) kept[static_cast<size_t>(i)] = clip.chords[static_cast<size_t>(i + begin)];
            else if (i + begin < maxSteps) anything = anything || clip.chords[static_cast<size_t>(i + begin)].count > 0;
        if (!anything) return false;
        clip.chords = std::move(kept); clip.length = left; clip.begin = 0; clip.start = start;
        laneBegins[static_cast<size_t>(row)].store(0, std::memory_order_relaxed);
        return pasteChordLane(clip);
    }
    if (row == programRow)
    {
        std::array<int, maxSteps> kept {}, chances {}, turns {}; chances.fill(100);
        for (int i = 0; i < maxSteps; ++i)
        {
            if (i < left) { kept[static_cast<size_t>(i)] = getProgramLaneValue(i + begin); chances[static_cast<size_t>(i)] = getCellProbability(laneCount, i + begin); turns[static_cast<size_t>(i)] = getCellRounds(laneCount, i + begin); }
            else if (i + begin < maxSteps) anything = anything || getProgramLaneValue(i + begin) != 0;
        }
        if (!anything) return false;
        for (int i = 0; i < maxSteps; ++i) { setProgramLaneValue(i, kept[static_cast<size_t>(i)]); setCellProbability(laneCount, i, chances[static_cast<size_t>(i)]); setCellRounds(laneCount, i, turns[static_cast<size_t>(i)]); }
        laneBegins[static_cast<size_t>(row)].store(0, std::memory_order_relaxed);
        setProgramLaneLength(left); setProgramLaneStart(start);
        return true;
    }
    auto clip = copyLane(row);
    const auto was = clip;
    clearLane(row);
    const auto empty = copyLane(row);
    for (size_t i = 0; i < static_cast<size_t>(maxSteps); ++i)
    {
        const auto from = i + static_cast<size_t>(begin);
        const bool in = static_cast<int>(i) < left;
        if (!in && from < static_cast<size_t>(maxSteps)) anything = anything || was.value[from] != empty.value[from] || was.chance[from] != 100 || was.rounds[from] != 0 || was.nudge[from] != 0;
        clip.value[i] = in ? was.value[from] : empty.value[i]; clip.chance[i] = in ? was.chance[from] : 100;
        clip.glide[i] = in ? was.glide[from] : 0; clip.extra[i] = in ? was.extra[from] : empty.extra[i]; clip.rolls[i] = in ? was.rolls[from] : 0;
        clip.rounds[i] = in ? was.rounds[from] : 0; clip.nudge[i] = in ? was.nudge[from] : 0;
    }
    if (!anything) { pasteLane(row, was); return false; }
    clip.length = left; clip.begin = 0; clip.start = start;
    laneBegins[static_cast<size_t>(row)].store(0, std::memory_order_relaxed);
    return pasteLane(row, clip);
}

// The same for CHORD, with its strums and ropes.
PolyrhythmMIDIProcessor::LaneClip PolyrhythmMIDIProcessor::copyChordLane() const
{
    LaneClip clip;
    clip.kind = chordClip;
    clip.begin = getLaneBegin(chordRow);
    clip.length = getChordLaneLength(); clip.start = getChordLaneStart(); clip.division = getChordLaneDivision(); clip.timing = getChordLaneTiming(); clip.direction = getChordDirection();
    clip.chords.resize(static_cast<size_t>(maxSteps));
    for (int i = 0; i < maxSteps; ++i)
    {
        auto& c = clip.chords[static_cast<size_t>(i)];
        c.notes.fill(-1);
        c.count = juce::jlimit(0, juce::jmin(maxChordNotes, 12), getChordNoteCount(i));
        for (int v = 0; v < c.count; ++v) c.notes[static_cast<size_t>(v)] = getChordNote(i, v);
        c.semitones = getChordSemitones(i); c.octaves = getChordOctaves(i); c.key = getChordRecordedKey(i); c.recipe = getChordBuilderRecipe(i); c.slides = getChordSlides(i);
        c.options = chordOptions[static_cast<size_t>(i)].load(std::memory_order_relaxed); c.strum = getStrumStep(i);
        c.from = chordFrom[static_cast<size_t>(i)].load(); c.matchFrom = chordMatchFrom[static_cast<size_t>(i)].load(); c.exception = isChordException(i);      // v0.25.1
        c.chance = getCellProbability(chordRow, i); c.rounds = getCellRounds(chordRow, i); c.strumChance = getCellProbability(strumRow, i); c.strumRounds = getCellRounds(strumRow, i);      // v0.25.2
    }
    return clip;
}

// Put it back.
bool PolyrhythmMIDIProcessor::pasteChordLane(const LaneClip& clip)
{
    if (clip.kind != chordClip || clip.chords.size() != static_cast<size_t>(maxSteps)) return false;
    for (int i = 0; i < maxSteps; ++i)
    {
        const auto s = static_cast<size_t>(i);
        const auto& c = clip.chords[s];
        std::array<int, maxChordNotes> notes {};
        notes.fill(-1);
        for (int v = 0; v < c.count; ++v) notes[static_cast<size_t>(v)] = c.notes[static_cast<size_t>(v)];
        chordCounts[s].store(0, std::memory_order_release);      // hidden from the audio thread until complete
        setChordSemitones(i, c.semitones); setChordOctaves(i, c.octaves);
        chordOptions[s].store(c.options, std::memory_order_relaxed);
        chordRecordedKeys[s].store(c.key, std::memory_order_relaxed);
        setChordNotes(i, notes, c.count);
        setChordBuilderRecipe(i, c.recipe);
        setChordSlides(i, c.slides);
        if (c.from != 0 || (c.options & 2) == 0) chordFrom[s].store(c.from);
        if (c.matchFrom != 0) chordMatchFrom[s].store(c.matchFrom);      // copied where MATCH KEY was off: the scale that is set now
        chordExceptions[s].store(c.exception);
        setCellProbability(chordRow, i, c.chance); setCellRounds(chordRow, i, c.rounds);
        if (getStrumLinked()) { setStrumStep(i, c.strum); setCellProbability(strumRow, i, c.strumChance); setCellRounds(strumRow, i, c.strumRounds); }
    }
    setChordLaneLength(clip.length); setLaneBegin(chordRow, clip.begin); setChordLaneStart(clip.start); setChordLaneDivision(clip.division); setChordLaneTiming(clip.timing); setChordDirection(clip.direction);
    recountStrumSteps();
    return true;
}

// ---- QUICK PROGRAMS ---------------------------------------------------------
// Four complete songs in one instance. The one being edited lives in the normal variables,
// the others are stored as text blocks and swapped in.
// Copy one program over another.
bool PolyrhythmMIDIProcessor::copyProgram(int source, int destination)
{
    if (source < 0 || destination < 0 || source >= programCount ||
        destination >= programCount || source == destination) return false;
    const juce::ScopedLock lock(programMutex);
    if (source == getSelectedProgram()) captureCurrentProgram(savedPrograms[static_cast<size_t>(source)]);
    const auto& from = savedPrograms[static_cast<size_t>(source)];
    juce::MemoryBlock replacement = from.isEmpty() ? factoryProgram : from;
    if (replacement.isEmpty()) return false;
    if (source != getSelectedProgram() && !programIsReadable(replacement)) return false;   // v0.13.1: never over a good one
    if (destination == getSelectedProgram())
    {
        if (!restoreProgramSnapshot(replacement, destination)) return false;
        requestMidiPanic(); requestSequenceReset();
    }
    savedPrograms[static_cast<size_t>(destination)] = std::move(replacement);
    return true;
}

// Back to the factory state.
bool PolyrhythmMIDIProcessor::resetProgram(int index)
{
    if (index < 0 || index >= programCount || factoryProgram.isEmpty()) return false;
    const juce::ScopedLock lock(programMutex);
    if (index == getSelectedProgram())
    {
        if (!restoreProgramSnapshot(factoryProgram, index)) return false;
        requestMidiPanic(); requestSequenceReset();
    }
    savedPrograms[static_cast<size_t>(index)] = factoryProgram;
    return true;
}

// The program in use, 0..3.
int PolyrhythmMIDIProcessor::getSelectedProgram() const noexcept
{
    return activeProgram.load(std::memory_order_relaxed);
}

// The user clicked a program button: switch now.
void PolyrhythmMIDIProcessor::selectProgram(int index)
{
    index = juce::jlimit(0, programCount - 1, index);
    // Manual selection wins immediately. Cancel an ALREADY-QUEUED trigger,
    // but leave the PROGRAM lane running if its On/Off switch is ON.
    // A later musical trigger may select another Program as expected.
    manualProgramEpoch.fetch_add(1, std::memory_order_acq_rel);
    pendingSequencedProgram.store(0, std::memory_order_release);
    if (auto* manager = juce::MessageManager::getInstanceWithoutCreating())
        if (manager->isThisTheMessageThread())
        {
            { const juce::ScopedLock lock(programMutex); programsTold &= ~(1u << index); }   // a click always gets an answer
            switchSource = 2;
            switchQueueDelayUs = 0;
            applyPendingProgramChange(index);
            const int committed = getSelectedProgram();
            observedHostProgram = committed;
            if (juce::roundToInt(parameters.getRawParameterValue("pn_program_slot")->load()) != committed)
                pnordeSetAutomatable(parameters, "pn_program_slot", committed);
        }
}

// Called by JUCE's 120-Hz MESSAGE-THREAD timer, not by the audio callback.
//
// A PROGRAM step can request a scene switch while the audio thread is
// running. Actually loading that scene involves copying state and XML;
// doing it on the audio thread could freeze Ableton. So processBlock()
// leaves a small integer request in an atomic mailbox, and this timer
// picks it up here. A busy message thread can therefore DELAY a switch;
// further profiling in Ableton is needed to verify real-world reliability.
// WHAT HAPPENS HERE: MESSAGE THREAD TIMER: UI/message-thread work is deliberately separated from processBlock. Program restoration may take milliseconds; do not run it on the audio callback.
void PolyrhythmMIDIProcessor::timerCallback()
{
    // v1.0.0: a song is being opened or saved on another thread? Then look again in 8 ms. Never wait for it here.
    const juce::ScopedTryLock free(programMutex);
    if (!free.isLocked()) return;
    const auto request = pendingSequencedProgram.exchange(0, std::memory_order_acq_rel);
    // Read the request timestamp only for an active diagnostic session.
    // This is a best-effort measurement: fast overwritten requests may
    // share the latest timestamp, so it is not a sample-accurate timeline.
    const auto stampedUs = (request != 0 && developerStats.enabled())
        ? programRequestTimestampUs.load(std::memory_order_relaxed) : 0;
    const auto timerNowUs = stampedUs == 0 ? 0 : pnordeDevClockUs();
    switchQueueDelayUs = (stampedUs != 0 && timerNowUs >= stampedUs)
        ? timerNowUs - stampedUs : 0;
    switchSource = 1;
    int queuedIndex = -1;
    if (PnordeProgramRequests::unpack(request,
          manualProgramEpoch.load(std::memory_order_acquire), queuedIndex))
    {
        // Programme lane is an explicit destination command. Keep the VST3
        // parameter in sync exactly once for Ableton/hardware visibility.
        if (getProgramLaneEnabled())
            applyPendingProgramChange(queuedIndex);
        // A PROGRAM-lane trigger is only a request. Publish the committed
        // destination AFTER state restoration; this avoids a stale-parameter echo.
        const int committed = getSelectedProgram();
        observedHostProgram = committed;
        if (juce::roundToInt(parameters.getRawParameterValue("pn_program_slot")->load()) != committed)
            pnordeSetAutomatable(parameters, "pn_program_slot", committed);
        return;
    }
    const int hostIndex = juce::jlimit(0, programCount - 1,
        juce::roundToInt(parameters.getRawParameterValue("pn_program_slot")
            ->load(std::memory_order_acquire)));
    if (hostIndex != observedHostProgram)
    {
        switchSource = 2;
        switchQueueDelayUs = 0;
        // Live automation/manual choices also cancel older pending triggers.
        // They do not turn the PROGRAM lane off or silently disarm it.
        manualProgramEpoch.fetch_add(1, std::memory_order_acq_rel);
        pendingSequencedProgram.store(0, std::memory_order_release);
        applyPendingProgramChange(hostIndex);
        observedHostProgram = getSelectedProgram();
        // If a bad program was rejected, restore the host-visible selection.
        if (observedHostProgram != hostIndex)
            pnordeSetAutomatable(parameters, "pn_program_slot", observedHostProgram);
    }
}

// A program change that came from the audio thread (PROGRAM lane, automation, MIDI).
void PolyrhythmMIDIProcessor::applyPendingProgramChange(int selected)
{
    selected = juce::jlimit(0, programCount - 1, selected);
    if (selected == activeProgram.load(std::memory_order_acquire)) return;

    const juce::ScopedLock lock(programMutex);
    const int previous = activeProgram.load(std::memory_order_acquire);      // only now: a song that was just opened may have changed it
    if (selected == previous) return;
    const auto restoreStartUs = developerStats.enabled() ? pnordeDevClockUs() : 0;
    juce::MemoryBlock current;
    captureCurrentProgram(current);
    const auto captureEndUs = restoreStartUs != 0 ? pnordeDevClockUs() : 0;
    const auto captureUs = captureEndUs >= restoreStartUs
        ? captureEndUs - restoreStartUs : 0;
    savedPrograms[static_cast<size_t>(previous)] = std::move(current);
    if (savedPrograms[static_cast<size_t>(selected)].isEmpty())
        savedPrograms[static_cast<size_t>(selected)] = savedPrograms[static_cast<size_t>(previous)];

    std::uint64_t prepareUs = 0, loadUs = 0;
    // Do not display the previous switch's parameter-replace duration if
    // malformed input fails validation before replacement begins.
    if (restoreStartUs != 0) developerStats.recordParameterReplace(0);
    // The failure path still uses the exact same validation and rollback.
    // We pass timing pointers only when Developer Tools is enabled.
    if (!restoreProgramSnapshot(savedPrograms[static_cast<size_t>(selected)], selected,
            restoreStartUs != 0 ? &prepareUs : nullptr,
            restoreStartUs != 0 ? &loadUs : nullptr))
    {
        // Failed states cannot advance the selection. Preserve the bank and
        // recover previous music, then restore host-visible selection.
        (void) restoreProgramSnapshot(savedPrograms[static_cast<size_t>(previous)], previous);
        observedHostProgram = previous;
        // v0.13.1: say so. Once is enough: the PROGRAM lane may ask for it again in every bar.
        if ((programsTold & (1u << selected)) == 0) { programsTold |= 1u << selected; tell(News::programUnread, selected); }
        if (restoreStartUs != 0)
        {
            developerStats.recordRestoreBreakdown(captureUs, prepareUs, loadUs);
            developerStats.recordSwitch(previous, selected, switchSource,
                switchQueueDelayUs, pnordeDevClockUs() - restoreStartUs, false);
        }
        return;
    }
    if (restoreStartUs != 0)
    {
        developerStats.recordRestoreBreakdown(captureUs, prepareUs, loadUs);
        developerStats.recordSwitch(previous, selected, switchSource,
            switchQueueDelayUs, pnordeDevClockUs() - restoreStartUs, true);
    }
    activeProgram.store(selected, std::memory_order_release);
    if (developerStats.enabled())
        midiTraceProgramMarker.store(static_cast<unsigned>(((previous+1)<<8)|(selected+1)),
                                    std::memory_order_release);
    // Do not notify Ableton AGAIN after scene load: repeated notifications
    // during parameter replacement were causing value echo/reversion.
    requestMidiPanic();
    requestSequenceReset();
}

// Built on the Settings/message thread only. Never call this from
// processBlock(): juce::String may allocate, which real-time code must avoid.
juce::String PolyrhythmMIDIProcessor::getDeveloperReport() const
{
    const auto s = developerStats.snapshot();
    juce::String report;
    report << "PNORDE v" << PnordeProjectVersion::displayVersion << "  |  Developer Tools\n";
    report << "Saved-state compatibility: " << PnordeProjectVersion::build << "\n";
    report << "Diagnostics: " << (developerStats.enabled() ? "ON" : "OFF") << " (not saved)\n";
    report << "Program: P" << (getSelectedProgram() + 1) << " / 4\n";
    report << "Host BPM (observed): " << juce::String(getHostBpm(), 2) << "\n";
    report << "Sample rate: " << juce::String(developerSampleRate.load(std::memory_order_relaxed), 0) << " Hz\n";
    report << "Last audio block: " << developerBlockSize.load(std::memory_order_relaxed) << " samples\n";
    report << "Active custom CC Macro lanes: " << activeCCMacroCount() << "\n";
    report << "Callbacks sampled: " << juce::String(static_cast<juce::int64>(s.audioBlocks)) << "\n";
    if (s.audioBlocks != 0)
        report << "Callback average: "
               << juce::String(static_cast<double>(s.audioTotalUs) / s.audioBlocks / 1000.0, 3)
               << " ms\n";
    report << "Callback peak: " << juce::String(s.audioPeakUs / 1000.0, 3) << " ms\n";
    report << "MIDI messages emitted: " << juce::String(static_cast<juce::int64>(s.midiMessages)) << "\n";
    report << "Peak emitted MIDI per audio block: "
           << juce::String(static_cast<juce::int64>(s.midiPeakPerBlock)) << "\n";
    report << "Program requests queued: " << juce::String(static_cast<juce::int64>(s.programRequests)) << "\n";
    report << "Overwritten pending requests: " << juce::String(static_cast<juce::int64>(s.overwrittenRequests)) << "\n";
    report << "Successful switches: " << juce::String(static_cast<juce::int64>(s.programSwitches)) << "\n";
    report << "Failed restores: " << juce::String(static_cast<juce::int64>(s.programRestoreFailures)) << "\n";
    if (s.programSwitches != 0)
    {
        report << "Restoration average / peak: "
               << juce::String(static_cast<double>(s.restoreTotalUs) / s.programSwitches / 1000.0, 3)
               << " / " << juce::String(s.restorePeakUs / 1000.0, 3) << " ms\n";
        report << "Queue wait average / peak: "
               << juce::String(static_cast<double>(s.queueTotalUs) / s.programSwitches / 1000.0, 3)
               << " / " << juce::String(s.queuePeakUs / 1000.0, 3) << " ms\n";
    }
    if (s.lastFrom >= 0 && s.lastTo >= 0)
    {
        report << "Last switch: P" << s.lastFrom + 1 << " -> P" << s.lastTo + 1
               << " (" << (s.lastSource == 1 ? "PROGRAM lane" : "manual/host") << ")\n";
        report << "Last queue wait (approx): " << juce::String(s.lastQueueUs / 1000.0, 3) << " ms\n";
        report << "Last save + restoration: " << juce::String(s.lastRestoreUs / 1000.0, 3) << " ms\n";
        // These three timers divide the expensive path into testable parts.
        // Sum may differ slightly from total due to overhead outside phases.
        report << "  Outgoing snapshot capture: " << juce::String(s.lastCaptureUs / 1000.0, 3) << " ms\n";
        report << "  Incoming snapshot preparation: " << juce::String(s.lastPrepareUs / 1000.0, 3) << " ms\n";
        report << "  Validated state loading: " << juce::String(s.lastLoadUs / 1000.0, 3) << " ms\n";
        report << "    of which JUCE parameter replace: "
               << juce::String(s.lastParameterReplaceUs / 1000.0, 3) << " ms\n";
    }
    if (developerStats.enabled())
    {
        const auto m = midiBlackBox.summary();
        report << "\nMIDI BLACK BOX (output-side, optional)\n";
        report << "Note Ons / Offs: " << juce::String(static_cast<juce::int64>(m.emittedNoteOns))
               << " / " << juce::String(static_cast<juce::int64>(m.emittedNoteOffs)) << "\n";
        report << "Outstanding channel+note keys (approx): " << m.outstandingKeys << "\n";
        report << "Unmatched emitted Note Offs: "
               << juce::String(static_cast<juce::int64>(m.unmatchedNoteOffs)) << "\n";
        report << "CC64 ON/OFF: " << juce::String(static_cast<juce::int64>(m.emittedCC64On))
               << " / " << juce::String(static_cast<juce::int64>(m.emittedCC64Off)) << "\n";
        report << "CC120 / CC123: " << juce::String(static_cast<juce::int64>(m.emittedCC120))
               << " / " << juce::String(static_cast<juce::int64>(m.emittedCC123)) << "\n";
        report << "Other CCs emitted: " << juce::String(static_cast<juce::int64>(m.otherCCs)) << "\n";
        report << "Pitch-wheel messages: " << juce::String(static_cast<juce::int64>(m.pitchWheels)) << "\n";
        report << "Trace buffer wraps: " << juce::String(static_cast<juce::int64>(m.droppedTraceEvents)) << "\n";
        report << "External MIDI queue drops (lifetime): " << juce::String(getExternalMidiDroppedEvents()) << "\n";
        report << "Captured stop: " << (m.stopKind==1 ? "PNORDE Play off" :
                       m.stopKind==2 ? "Host stopped" : "none")
               << (m.frozen ? " (trace frozen until Reset)" : "") << "\n";
        // Show up to the last 64 relevant output events. No MIDI is sent,
        // and no allocations happen until the user explicitly asks for text.
        const std::uint64_t first = m.totalEvents > 96 ? m.totalEvents-96 : 0;
        for (std::uint64_t i=first; i<m.totalEvents; ++i)
        {
            PnordeMidiBlackBox::Event e;
            if (!midiBlackBox.read(i,e)) continue;
            const auto relMs = m.stopKind != 0
                ? (static_cast<double>(e.frame)-static_cast<double>(m.stopFrame)) * 1000.0 /
                    juce::jmax(1.0, developerSampleRate.load(std::memory_order_relaxed))
                : 0.0;
            if (m.stopKind != 0 && relMs < -200.0) continue;
            report << "  #" << juce::String(static_cast<juce::int64>(i+1));
            if (m.stopKind != 0) report << " [" << juce::String(relMs, 1) << " ms]";
            if (e.marker == 4)
                report << " <QUICK PROGRAM P" << int(e.data1) << " -> P" << int(e.data2)
                       << " (next audio block)>";
            else if (e.marker != 0)
                report << " <TRANSPORT STOP: " << (e.marker == 1 ? "PNORDE Play off" : "host") << ">";
            else
            {
                const int kind=e.status&0xf0, channel=(e.status&0x0f)+1;
                report << " ch" << channel << " ";
                if (kind==0x90 && e.data2!=0) report << "NOTE ON " << int(e.data1) << " vel " << int(e.data2);
                else if (kind==0x80 || (kind==0x90 && e.data2==0)) report << "NOTE OFF " << int(e.data1);
                else if (kind==0xb0) report << "CC" << int(e.data1) << "=" << int(e.data2);
                else if (kind==0xe0) report << "PITCH WHEEL "
                                              << (int(e.data1)|(int(e.data2)<<7));
                else report << "MIDI status=" << int(e.status);
            }
            report << "\n";
        }
        report << "Black box is evidence of EMITTED MIDI only; not proof of a synth's sounding voices.\n";
        report << "Trace freezes after stop; click Reset counters to capture another stop.\n";
    }
    report << "NOTE: Figures are approximate; output is what PNORDE emitted, not downstream CPU cost.\n";
    report << "No project name, file paths or identifying information included.\n";
    return report;
}

// WHAT HAPPENS HERE: PROJECT SAVE: your DAW asks for everything it has to store in the song.
void PolyrhythmMIDIProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    const PnordeShutdownTrace::Timed trace("state: save for host");
    // v0.13.1: a song PNORDE could not read goes back exactly as it came, so saving never destroys it.
    if (!unreadSong.giveBack(destData)) writeSong(destData);
}

// Everything PNORDE is now, as bytes. Do not change the schema lightly: old projects depend on it.
// onlyLooking: nothing in PNORDE changes by it (lookAtSong).
void PolyrhythmMIDIProcessor::writeSong(juce::MemoryBlock& destData, bool onlyLooking)
{
    const juce::ScopedLock lock(programMutex);
    juce::MemoryBlock current;
    const auto xml = captureCurrentProgram(current);
    if (!onlyLooking) savedPrograms[static_cast<size_t>(getSelectedProgram())] = current;
    if (xml == nullptr) { destData = current; return; }
    // Only the bank/project envelope owns viewport layout; quick-program
    // snapshots must never alter it when scenes change during playback.
    xml->setAttribute("PnordeVisibleColumns",
        getVisibleColumns() == 0 ? 16 : getVisibleColumns());
    xml->setAttribute("PnordeProgramSelected", getSelectedProgram());
    xml->setAttribute("PnordeKeysThru", getKeysThru() ? 1 : 0);
    if (const int moves = getKeysMove().packed() & PnordeKeysMove::inOldSongs; moves != 0) xml->setAttribute("PnordeKeysMove", moves);      // v0.25.0. An older PNORDE plays it as written
    else xml->removeAttribute("PnordeKeysMove");
    if (getKeysMove().chords != 0) xml->setAttribute("PnordeKeysChords", 1);      // v0.25.1 THE CHORDS: STAY
    else xml->removeAttribute("PnordeKeysChords");
    xml->setAttribute("PnordeResetOnStop", getResetOnStop() ? 1 : 0);      // v0.15.0
    if (savedPlayback() != 0) xml->setAttribute("PnordePlayback", savedPlayback());      // v0.25.1. An older PNORDE plays with the DAW, as always
    else xml->removeAttribute("PnordePlayback");
    if (getBassPart() != bassAndAll) xml->setAttribute("PnordeBassPart", getBassPart());      // v0.17.0
    else xml->removeAttribute("PnordeBassPart");
    xml->setAttribute("PnordeKeysStrum", getKeysFollowStrum() ? 1 : 0);
    xml->setAttribute("PnordeChordMonitor", getChordInputMonitor() ? 1 : 0);
    xml->setAttribute("PnordeProgramLaneEnabled", getProgramLaneEnabled() ? 1 : 0);
    xml->setAttribute("PnordeChordLaneShown", getChordLaneShown() ? 1 : 0);
    // Historic project files expect this field. It is now just a mirror of ON.
    xml->setAttribute("PnordeProgramLaneAutoArmed", getProgramLaneEnabled() ? 1 : 0);
    xml->setAttribute("PnordeProgramLaneLength", getProgramLaneLength());
    xml->setAttribute("PnordeProgramLaneDivision", getProgramLaneDivision());
    xml->setAttribute("PnordeProgramLaneTiming", getProgramLaneTiming());
    xml->setAttribute("PnordeProgramLaneStart", getProgramLaneStart());
    xml->setAttribute("PnordeProgramLaneRotation", getProgramLaneRotation());
    xml->setAttribute("PnordeProgramLaneValues",
        pnordeJoinNumbers(maxSteps, [this](int n) { return getProgramLaneValue(n); }));
    for (int i = 0; i < programCount; ++i)
    {
        if (!onlyLooking && savedPrograms[static_cast<size_t>(i)].isEmpty()) savedPrograms[static_cast<size_t>(i)] = current; // all four scenes always persist
        const auto& saved = i == getSelectedProgram() || savedPrograms[static_cast<size_t>(i)].isEmpty() ? current : savedPrograms[static_cast<size_t>(i)];
        // v0.11.0: three of the four scenes are normally unchanged since the
        // last save; keep their text instead of encoding them again.
        auto& text = savedProgramText[static_cast<size_t>(i)];
        if (text.first != saved || text.second.isEmpty()) text = { saved, saved.toBase64Encoding() };
        xml->setAttribute("PnordeProgramSlot" + juce::String(i), text.second);
    }
    copyXmlToBinary(*xml, destData);
}

namespace
{
// Preflight untrusted state BEFORE JUCE's XML parser is invoked. Reject XML
// declarations that could introduce entities/DTDs, excessively deep or large
// trees, and invalid tags. The test is intentionally conservative because
// PNORDE generates a shallow, predictable state tree.
// The parameter count comes from AudioProcessor::getParameters(), so this
// validator automatically knows when a later version adds automation IDs.
// Do not restore the old hardcoded 400-tag cap: every new <PARAM> can need
// both an opening and a closing tag in the XML serialization.
bool pnordeStateEnvelopeIsSafe(const void* data, int size,
                               int registeredParameters) noexcept
{
    if (data == nullptr || size < 16 || size > PnordeStateLimits::mostSongBytes) return false;
    const auto* bytes = static_cast<const unsigned char*>(data);
    int tagCount = 0, depth = 0;
    for (int i = PnordeStateLimits::headerBytes; i + 1 < size; ++i)   // the text only, see headerBytes
    {
        if (bytes[i] != '<') continue;
        const unsigned char next = bytes[i + 1];
        if (next == '!') return false; // DTD, ENTITY, CDATA, comments
        if (next == '?') continue; // ordinary XML declaration
        const bool closing = next == '/';
        if (++tagCount > PnordeStateLimits::allowedXmlTags(registeredParameters)) return false;
        if (closing)
        {
            if (--depth < 0) return false;
        }
        else if (++depth > 8) return false;
        int end = i + 1;
        unsigned char quote = 0;
        for (; end < size; ++end)
        {
            const auto c = bytes[end];
            if (quote != 0) { if (c == quote) quote = 0; }
            else if (c == '\'' || c == '"') quote = c;
            else if (c == '>') break;
        }
        if (end >= size || quote != 0) return false;
        if (!closing && end > i && bytes[end - 1] == '/') --depth;
        i = end;
    }
    return tagCount > 0 && depth == 0;
}

// A ValueTree child is normally one automatable PARAM value. The permitted
// count must follow the current registered parameter count. Otherwise a new
// control can make a perfectly valid Quick Program impossible to restore.
bool pnordeStateTreeIsSafe(const juce::ValueTree& state,
                           int registeredParameters)
{
    // v0.14.0: no entry may be there twice. PNORDE never writes one twice, so the file is damaged, and
    // the second one would replace the good one when the song is saved.
    std::vector<const void*> names;
    names.reserve(static_cast<size_t>(juce::jmax(0, state.getNumProperties())));
    for (int n = 0; n < state.getNumProperties(); ++n) names.push_back(state.getPropertyName(n).getCharPointer().getAddress());   // (every name exists once in memory)
    std::sort(names.begin(), names.end(), std::less<const void*>());
    if (std::adjacent_find(names.begin(), names.end()) != names.end()) return false;
    // CHILDREN are host-automation PARAM entries (151 in v0.6.25).
    // PROPERTIES are separate attributes such as saved cell grids and labels.
    // These are different counts and deliberately use different safeguards.
    // The children limit now grows with the plugin's real automation count;
    // PnordeStateLimits::mostEntries is the limit for the entries.
    if (!state.isValid() ||
        !PnordeStateLimits::acceptsChildren(state.getNumChildren(), registeredParameters) ||
        state.getNumProperties() > PnordeStateLimits::mostEntries)
        return false;
    for (int p = 0; p < state.getNumProperties(); ++p)
    {
        const auto name = state.getPropertyName(p).toString();
        const bool programBlob = name.startsWith("PnordeProgramSlot") &&
            name.length() == 18 && name.getLastCharacter() >= '0' &&
            name.getLastCharacter() <= '3';
        if (name.length() > 96 ||
            state.getProperty(state.getPropertyName(p)).toString().length() >
                (programBlob ? PnordeStateLimits::longestProgram : PnordeStateLimits::longestText))
            return false;
    }
    for (int i = 0; i < state.getNumChildren(); ++i)
    {
        const auto child = state.getChild(i);
        if (child.getNumChildren() != 0 || child.getNumProperties() > 12) return false;
        for (int p = 0; p < child.getNumProperties(); ++p)
        {
            const auto name = child.getPropertyName(p);
            if (name.toString().length() > 64 || child.getProperty(name).toString().length() > 256)
                return false;
        }
    }
    return true;
}
}

// WHAT HAPPENS HERE: PROJECT LOAD: Validate incoming saved bytes before applying them. A corrupted or older file must not cause unsafe memory access.
void PolyrhythmMIDIProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    const PnordeShutdownTrace::Timed trace("state: load from host");
    struct Count { std::atomic<int>& n; ~Count() { n.fetch_add(1, std::memory_order_relaxed); } } count { loadedByHost };     // v0.19.0: when it is done
    playsItself.store(false, std::memory_order_relaxed);      // v0.25.1: a song that opens is silent until somebody presses play
    // Hosts can supply state too, so apply the same limits as preset imports.
    cableFromHost.store(true);
    const bool read = data == nullptr || sizeInBytes <= 0 || loadValidatedState(data, sizeInBytes);
    cableFromHost.store(false);
    if (read) return;
    // v0.13.1: it cannot be read, but it is never lost (PnordeSongRescue.h).
    const juce::MemoryBlock unread(data, static_cast<size_t>(sizeInBytes));
    juce::MemoryBlock waiting;
    if (unreadSong.giveBack(waiting))
    {   // one is waiting already, and this is another one: the first makes room for it
        if (waiting != unread) putAside(waiting, News::oldSongInFile);
    }
    else if (!nothingMadeYet())
    {   // This PNORDE holds music, and that has to be saved with the song. So the other one goes into a file.
        putAside(unread, News::hostDataUnread);
        return;
    }
    unreadSong.keep(unread);
    PnordeShutdownTrace::note("state: could not be read; the data is kept and goes back into the song");
}

// ---- A SONG THAT CANNOT BE READ (v0.13.1) -----------------------------------
// WHAT IT DOES: decides what happens to it, and tells the window. PnordeSongRescue.h keeps the data.
// BE CAREFUL: only a real plug-in may write into your documents. A test program has no wrapper; it
//   must name a folder of its own first (PnordeSongRescue::folderForTests).
static bool pnordePutIntoFile(const juce::AudioProcessor& plugin, const juce::MemoryBlock& data, juce::File& where)
{
    const bool mayWrite = plugin.wrapperType != juce::AudioProcessor::wrapperType_Undefined || PnordeSongRescue::folderForTests != juce::File();
    return mayWrite && PnordeSongRescue::putIntoFile(data, where);
}
// START NEW: the unread song goes into a file first.
bool PolyrhythmMIDIProcessor::saveUnreadSong(juce::File& where) const
{
    juce::MemoryBlock data;
    return unreadSong.giveBack(data) && pnordePutIntoFile(*this, data, where);
}
// This data has no place in PNORDE: into a file. The window tells where it went, or that it could not be written.
void PolyrhythmMIDIProcessor::putAside(const juce::MemoryBlock& unread, News why)
{
    juce::File file;
    (void) pnordePutIntoFile(*this, unread, file);
    const juce::ScopedLock lock(programMutex);
    rescuedFile = file;
    tell(why);
}
// A song that can be read has arrived. If another one was waiting unread, it is put aside.
void PolyrhythmMIDIProcessor::songArrived()
{
    { const juce::ScopedLock lock(programMutex); programsTold = 0; }
    juce::MemoryBlock waiting;
    if (!unreadSong.giveBack(waiting)) return;
    putAside(waiting, News::oldSongInFile);
    unreadSong.forget();
}
// The next thing the window should tell.
PolyrhythmMIDIProcessor::News PolyrhythmMIDIProcessor::takeNews() noexcept
{
    const auto waiting = news.load(std::memory_order_acquire);
    for (int what = 1; what < static_cast<int>(News::programUnread) + programCount; ++what)
        if ((waiting & (1u << what)) != 0)
        {
            news.fetch_and(~(1u << what), std::memory_order_acq_rel);
            return static_cast<News>(what);
        }
    return News::none;
}
// What somebody has put into one program: lanes, steps, chords, strums, names, a composition. Not the dials,
// the colours or the size of the window. It only decides whether a PNORDE is still new, so a new kind
// of lane needs no change here.
juce::String PolyrhythmMIDIProcessor::musicOf(const juce::MemoryBlock& program)
{
    juce::String music;
    if (const auto xml = getXmlFromBinary(program.getData(), static_cast<int>(program.getSize())))
        for (int i = 0; i < xml->getNumAttributes(); ++i)
        {
            const auto& name = xml->getAttributeName(i);
            if (name == "NovaPattern" || (name.startsWith("NovaLane") && name.endsWith("Values")) || name == "PnordePitchCellEnabled"
                || name == "PnordeChordNotes" || name == "PnordeStrumSteps" || name == "PnordeStrumStepsNew" || name == "PnordeProgramLaneValues" || name == "PnordeCompositionMemory"
                || name == "NovaCustomCCCount" || name == "PnordeChannelLaneEnabled" || name.startsWith("PnordeDedicated") || name.startsWith("PnordeOptionalType")
                || name.startsWith("PnordeProbability") || name.startsWith("PnordeLaneName"))
                music << name << '=' << xml->getAttributeValue(i) << '\n';
        }
    return music;
}
// Is this still a new PNORDE, in all four programs?
bool PolyrhythmMIDIProcessor::nothingMadeYet()
{
    const juce::ScopedLock lock(programMutex);
    const auto fresh = musicOf(factoryProgram);
    juce::MemoryBlock now;
    captureCurrentProgram(now);
    if (musicOf(now) != fresh) return false;
    for (const auto& program : savedPrograms)
        if (!program.isEmpty() && musicOf(program) != fresh) return false;
    return true;
}
// Would a switch to this program work? Nothing is changed.
bool PolyrhythmMIDIProcessor::programIsReadable(const juce::MemoryBlock& program)
{
    return restoreProgramSnapshot(program, getSelectedProgram(), nullptr, nullptr, true);
}

// Read a saved song. Every value is checked first; when something is wrong, nothing is changed.
bool PolyrhythmMIDIProcessor::loadValidatedState(const void* data, int sizeInBytes)
{
    // v0.25.1: an odd number = a song is being loaded. The engine must not take its PLAY for a click on the button.
    struct Loading { std::atomic<int>& n; explicit Loading(std::atomic<int>& c) : n(c) { ++n; } ~Loading() { ++n; } } loading(stateLoads);
    // Don't partially apply rejected host states. Hosts may invoke this while
    // loading old projects; complete PNORDE snapshots must pass the bounded
    // structural checks, including the optional-lane arrays.
    // This number includes all host-visible parameters registered by JUCE.
    // It is obtained at runtime, NOT copied into a manually maintained list.
    // No host parameter IDs, ranges or orders are changed by this safety fix.
    const int registeredParameters = getParameters().size();
    jassert(PnordeStateLimits::hasExpansionRoom(registeredParameters));
    if (!pnordeStateEnvelopeIsSafe(data, sizeInBytes, registeredParameters)) return false;
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml == nullptr || !xml->hasTagName(parameters.state.getType()))
        return false;
    auto state = juce::ValueTree::fromXml(*xml);
    if (!loadValidatedTree(std::move(state))) return false;
    songArrived();
    return true;
}

// One loader, one set of guards. The Quick Program path has already decoded
// its incoming scene so we don't need to encode+decode it a second time.
// Calling this NEVER skips malformed-state rejection or the legacy defaults.
bool PolyrhythmMIDIProcessor::loadValidatedTree(juce::ValueTree state, bool onlyLook)
{
    // v1.0.0: a DAW may open a song on one thread while a program is being switched on another (always so on Linux). One after
    // the other: otherwise the song is taken for a single program, and three programs are lost. (Test: test_beta1_program.cpp, g.)
    const juce::ScopedLock oneAtATime(programMutex);
    const int registeredParameters = getParameters().size();
    jassert(PnordeStateLimits::hasExpansionRoom(registeredParameters));
    if (!pnordeStateTreeIsSafe(state, registeredParameters)) return false;
    // Refuse a structurally valid but incomplete XML document: otherwise a
    // truncated/malicious preset could silently reset lanes or gate states.
    if (!state.hasProperty("NovaPattern") ||
        !state.hasProperty("NovaLaneDataVersion") ||
        !state.hasProperty("NovaSequenceLength") ||
        !state.hasProperty("NovaCustomCCCount")) return false;
    const auto requiredPattern = state.getProperty("NovaPattern").toString();
    if (requiredPattern.length() != 256) return false;
    for (int step = 0; step < 256; ++step)
        if (requiredPattern[step] != '0' && requiredPattern[step] != '1')
            return false;
    // A missing marker identifies v0.6.6 and earlier. A partial/future schema
    // is refused rather than risking unpredictable restoration.
    const bool hasSchema = state.hasProperty("PnordeStateSchema");
    const bool hasBuild = state.hasProperty("PnordeSavedBuild");
    if (hasSchema != hasBuild) return false;
    if (hasSchema)
    {
        const auto schemaText = state.getProperty("PnordeStateSchema").toString();
        const auto buildText = state.getProperty("PnordeSavedBuild").toString();
        if (!schemaText.containsOnly("0123456789") ||
            !buildText.containsOnly("0123456789") ||
            schemaText.getIntValue() < 1 ||
            schemaText.getIntValue() > PnordeProjectVersion::schema ||
            buildText.getIntValue() < 1 ||
            buildText.getIntValue() > PnordeProjectVersion::build)
            return false;
    }
    // Prevalidate optional 0..100 probability data BEFORE touching any
    // live MIDI parameters. Old files may omit this entire section.
    for (int row = 0; row < probabilityRows; ++row)
    {
        const auto property = "PnordeProbability" + juce::String(row);
        if (!state.hasProperty(property)) continue;
        const auto parts = juce::StringArray::fromTokens(
            state.getProperty(property).toString(), ",", "");
        if (parts.size() != maxSteps) return false;
        for (const auto& part : parts)
            if (part.isEmpty() || part.length() > 3 ||
                !part.containsOnly("0123456789") || part.getIntValue() > 100)
                return false;
    }
    // Validate PITCH OFF flags before changing live state. Absent in all old
    // presets => every cell defaults ON, matching the historical behaviour.
    const auto pitchOnMask = state.getProperty("PnordePitchCellEnabled", "").toString();
    if (state.hasProperty("PnordePitchCellEnabled") &&
        (pitchOnMask.length() != maxSteps ||
         !pitchOnMask.containsOnly("01"))) return false;
    // Validate the entire incoming chord memory before modifying ANY live
    // scene data. Older presets omit this property and get empty chord cells.
    std::array<std::array<int, maxChordNotes>, maxSteps> restoredChords {};
    std::array<int, maxSteps> restoredChordCounts {};
    for (auto& notes : restoredChords) notes.fill(-1);
    if (state.hasProperty("PnordeChordNotes"))
    {
        const auto items = juce::StringArray::fromTokens(
            state.getProperty("PnordeChordNotes").toString(), ";", "");
        if (items.size() != maxSteps) return false;
        for (int step = 0; step < maxSteps; ++step)
        {
            if (items[step] == "-") continue;
            const auto entries = juce::StringArray::fromTokens(items[step], ".", "");
            if (entries.isEmpty() || entries.size() > maxChordNotes) return false;
            for (int voice = 0; voice < entries.size(); ++voice)
            {
                const auto& number = entries[voice];
                if (number.isEmpty() || number.length() > 3 ||
                    !number.containsOnly("0123456789")) return false;
                restoredChords[static_cast<size_t>(step)][static_cast<size_t>(voice)] = number.getIntValue();
            }
            if (!PnordeChordMemory::validChord(
                    restoredChords[static_cast<size_t>(step)], entries.size())) return false;
            restoredChordCounts[static_cast<size_t>(step)] = entries.size();
        }
    }
    const int stateVersion = static_cast<int>(state.getProperty("NovaLaneDataVersion"));
    if (stateVersion < 1 || stateVersion > 16) return false;
    // Version 7 introduced the complete 21-lane format; all lanes must be
    // present together or nothing should be restored.
    if (stateVersion >= 7)
    {
        for (int row = 1; row < laneCount; ++row)
        {
            const auto prefix = "NovaLane" + juce::String(row);
            if (!state.hasProperty(prefix + "Values") ||
                !state.hasProperty(prefix + "Length") ||
                !state.hasProperty(prefix + "Division")) return false;
        }
    }

    // Reject malformed optional-lane assignments BEFORE applying any state.
    // Fixed types must be unique, and a maximum of eight CC Macro lanes may
    // exist across all fourteen optional row slots.
    if (stateVersion >= 8)
    {
        const int occupiedMacroRows = juce::jlimit(0, maxCustomCC,
            static_cast<int>(state.getProperty("NovaCustomCCCount", 0)));
        int seenKinds = 0, ccCount = 0;
        for (int row = baseLanes; row < laneCount; ++row)
        {
            const int slot = row - baseLanes;
            const int kind = static_cast<int>(state.getProperty(
                "PnordeOptionalType" + juce::String(slot),
                static_cast<int>(PnordeLane::defaultType(row))));
            if (kind < 0 || kind >= PnordeLane::savedTypeCount) return false;
            const bool enabled = row < modRow ? slot < occupiedMacroRows
                : row == channelLane ? static_cast<bool>(state.getProperty("PnordeChannelLaneEnabled", false))
                : static_cast<bool>(state.getProperty("PnordeDedicated" + juce::String(row), false));
            if (!enabled) continue;
            if (kind == 0) ++ccCount;
            else
            {
                if ((seenKinds & (1 << kind)) != 0) return false;
                seenKinds |= (1 << kind);
            }
        }
        if (ccCount > maxCustomCC) return false;
    }
    // Reject invalid saved permutations and pressure arrays before touching
    // live state. Old states omit both properties and remain loadable.
    if (state.hasProperty("PnordeVisualOrder"))
    {
        const auto parts = juce::StringArray::fromTokens(
            state.getProperty("PnordeVisualOrder").toString(), ",", "");
        if (parts.size() != optionalCount) return false;
        PnordeVisualOrder::Rows rows {};
        for (int i = 0; i < optionalCount; ++i)
        {
            const auto text = parts[i].trim();
            if (text.isEmpty() || text.containsAnyOf(".abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ")) return false;
            rows[i] = text.getIntValue();
        }
        if (!PnordeVisualOrder::valid(rows)) return false;
    }
    if (state.hasProperty("PnordeAftertouchGlide"))
    {
        const auto parts = juce::StringArray::fromTokens(
            state.getProperty("PnordeAftertouchGlide").toString(), ",", "");
        if (parts.size() != maxSteps) return false;
        for (const auto& text : parts)
            if (text.trim().isEmpty() || text.containsAnyOf(".abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") ||
                text.getIntValue() < -1 || text.getIntValue() > (state.hasProperty("PnordeAftertouchGlideUnits") ? 201 : 100)) return false;
    }
    // Malformed optional-glide arrays cannot be partially loaded.
    for (int row = 0; row < optionalCount; ++row)
    {
        const auto property = "PnordeOptionalGlide" + juce::String(row);
        if (!state.hasProperty(property)) continue; // pre-v0.5.7 state
        const auto parts = juce::StringArray::fromTokens(state.getProperty(property).toString(), ",", "");
        if (parts.size() != maxSteps) return false;
        for (const auto& text : parts)
            if (text.isEmpty() || text.containsAnyOf(".abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") ||
                text.getIntValue() < 0 || text.getIntValue() > 100) return false;
    }
    // Prevent unexpectedly large or malformed label payloads in a saved state.
    for (int row = 0; row < laneCount; ++row)
        if (state.getProperty("PnordeLaneName" + juce::String(row), "")
                .toString().length() > 64)
            return false;
    // Validate new v0.6.11+ start fields before ANY live parameter writes.
    for (int row = 0; row < laneCount; ++row)
    {
        const auto prop = "PnordeLaneStart" + juce::String(row);
        if (!state.hasProperty(prop)) continue;
        const auto startText = state.getProperty(prop).toString();
        if (startText.isEmpty() || !startText.containsOnly("0123456789") ||
            startText.getIntValue() < 0 || startText.getIntValue() >= maxSteps)
            return false;
    }
    // v0.6.25: Reject malformed rotation offsets before modifying live MIDI.
    // Old presets lack these properties and therefore use rotation zero.
    for (int row = 0; row < laneCount; ++row)
    {
        // This string identifies a saved rotation property, not musical key.
        const auto rotationPropertyId = "PnordeLaneRotation" + juce::String(row);
        if (!state.hasProperty(rotationPropertyId)) continue;
        const auto text = state.getProperty(rotationPropertyId).toString();
        if (text.isEmpty() || !text.containsOnly("0123456789") ||
            text.getIntValue() >= maxSteps) return false;
    }
    if (state.hasProperty("PnordeProgramLaneRotation"))
    {
        const auto text = state.getProperty("PnordeProgramLaneRotation").toString();
        if (text.isEmpty() || !text.containsOnly("0123456789") ||
            text.getIntValue() >= maxSteps) return false;
    }
    // Older projects/presets had CHORD memories but no independent clock.
    // Keep their original sound by inheriting SEQ's length and timing.
    const auto readChordField = [&](const char* name, int lo, int hi, int fallback, int& out)
    {
        if (!state.hasProperty(name)) { out = fallback; return true; }
        const auto value = state.getProperty(name).toString();
        if (value.isEmpty() || !value.containsOnly("0123456789")) return false;
        out = value.getIntValue();
        return out >= lo && out <= hi;
    };
    int restoredChordLength = 16, restoredChordDivision = 2;
    int restoredChordTiming = 0, restoredChordStart = 0;
    // APVTS stores SEQ's saved clock settings in PARAM children. Read from
    // the incoming snapshot, not the previously selected Quick Program.
    // Otherwise old v0.6.42 chord memories would change pace on bank switch.
    const auto savedSeqClock = [&](const char* parameterId, int fallback, int hi)
    {
        const auto child = pnordeFindSavedParameter(state, parameterId);
        if (!child.isValid()) return fallback;
        const auto raw = child.getProperty("value", fallback).toString();
        const double candidate = raw.getDoubleValue();
        return std::isfinite(candidate) ? juce::jlimit(0, hi,
            juce::roundToInt(candidate)) : fallback;
    };
    const int oldChordLength = juce::jlimit(1, maxSteps,
        static_cast<int>(state.getProperty("NovaSequenceLength", 16)));
    if (!readChordField("PnordeChordLaneLength", 1, maxSteps,
                        oldChordLength, restoredChordLength) ||
        !readChordField("PnordeChordLaneDivision", 0, 10,
                        savedSeqClock("pn_lane_div_0", 2, 10), restoredChordDivision) ||
        !readChordField("PnordeChordLaneTiming", 0, 2,
                        savedSeqClock("pn_lane_timing_0", 0, 2), restoredChordTiming) ||
        !readChordField("PnordeChordLaneStart", 0, restoredChordLength - 1,
                        0, restoredChordStart)) return false;
    // New chord transformation metadata is optional for older saves. Reject
    // malformed input BEFORE restoring any musical state (atomic load).
    std::array<int,maxSteps> restoredChordSemis {}, restoredChordOctaves {},
                              restoredChordOptions {}, restoredChordKeys {}, restoredMoveOctave {};
    const auto parseChordValues = [&](const char* name, int lo, int hi,
                                      std::array<int,maxSteps>& output) -> bool
    {
        if (!state.hasProperty(name)) return true;
        const auto list = juce::StringArray::fromTokens(state.getProperty(name).toString(), ",", "");
        if (list.size() != maxSteps) return false;
        for (int i = 0; i < maxSteps; ++i)
        {
            const auto str=list[i];
            if (str.isEmpty() || str.length() > 4) return false;
            int first=0;
            if (str[0]=='-') { if (str.length()==1) return false; first=1; }
            for (int c=first;c<str.length();++c)
                if (str[c]<'0' || str[c]>'9') return false;
            const int value=str.getIntValue();
            if (value<lo || value>hi) return false;
            output[static_cast<size_t>(i)]=value;
        }
        return true;
    };
    std::array<int,maxSteps> restoredBuilderRecipes {};
    if(state.hasProperty("PnordeChordBuilderRecipes"))
    {
        const auto parts=juce::StringArray::fromTokens(
            state.getProperty("PnordeChordBuilderRecipes").toString(),",","");
        if(parts.size()!=maxSteps) return false;
        for(int i=0;i<maxSteps;++i)
        {
            const auto str=parts[i];
            if(str.isEmpty() || str.length()>9) return false;
            for(int c=0;c<str.length();++c)
                if(str[c]<'0'||str[c]>'9')return false;
            const int packed=str.getIntValue();
            if(!PnordeChordBuilderState::validPacked(packed))return false;
            restoredBuilderRecipes[static_cast<size_t>(i)]=packed;
        }
    }
    // v0.9.0 STRUM. Missing in older saves: hidden, LINKED, every step BLOCK.
    int restoredStrumShown = 0, restoredStrumLinked = 1, restoredStrumLength = 16;
    int restoredStrumDivision = 2, restoredStrumTiming = 0, restoredStrumStart = 0, restoredStrumFeel = 100;
    std::array<int,maxSteps> restoredStrumSteps {};
    if (!readChordField("PnordeStrumShown", 0, 1, 0, restoredStrumShown) ||
        !readChordField("PnordeStrumLinked", 0, 1, 1, restoredStrumLinked) ||
        !readChordField("PnordeStrumLength", 1, maxSteps, 16, restoredStrumLength) ||
        !readChordField("PnordeStrumDivision", 0, 10, 2, restoredStrumDivision) ||
        !readChordField("PnordeStrumTiming", 0, 2, 0, restoredStrumTiming) ||
        !readChordField("PnordeStrumStart", 0, restoredStrumLength - 1, 0, restoredStrumStart) ||
        !readChordField("PnordeStrumFeel", 25, 300, 100, restoredStrumFeel)) return false;
    int restoredStrumLibrary = 1, restoredStrumLock = 0, restoredStrumSwing = 0;
    if (!readChordField("PnordeStrumLibrary", 1, 2, 1, restoredStrumLibrary) ||
        !readChordField("PnordeStrumLock", 0, 1, 0, restoredStrumLock) ||
        !readChordField("PnordeStrumSwing", 0, 75, 0, restoredStrumSwing) ||
        (restoredStrumSwing != 0 && restoredStrumSwing < 50)) return false;
    int restoredChordWay = 0, restoredStrumWay = 0, restoredChordReverse = undecided, restoredStrumBack = 0;   // v0.14.0; older songs: forwards
    if (!readChordField("PnordeChordDirection", 0, 3, 0, restoredChordWay) ||
        !readChordField("PnordeStrumDirection", 0, 3, 0, restoredStrumWay) ||
        !readChordField("PnordeChordReverse", 0, 2, undecided, restoredChordReverse) ||
        !readChordField("PnordeStrumBackwards", 0, 2, 0, restoredStrumBack)) return false;
    int restoredChordPlay = 0, restoredChordChannel = 0, restoredChordVelocity = 96;
    if (!readChordField("PnordeChordPlay", 0, 1, 0, restoredChordPlay) ||
        !readChordField("PnordeChordChannel", 0, 16, 0, restoredChordChannel) ||
        !readChordField("PnordeChordVelocity", 1, 127, 96, restoredChordVelocity)) return false;
    int restoredChordVolume = PnordeChordVolume::asBefore;   // v0.20.0; older songs: exactly as they always sounded
    if (!readChordField("PnordeChordVolume", 0, PnordeChordVolume::highest, PnordeChordVolume::asBefore, restoredChordVolume)) return false;
    // v0.22.0; older songs: NOTE REPEAT, exactly as it always sounded. A strange number is no reason to refuse a song.
    const int restoredRatchet = PnordeRatchet::pack(PnordeRatchet::unpack(state.getProperty("PnordeRatchet", 0).toString().getIntValue()));
    int restoredHumanise = 0, restoredSlides = 0;   // v0.9.3; older songs: machine-exact
    if (!readChordField("PnordeStrumHumanise", 0, 100, 0, restoredHumanise) ||
        !readChordField("PnordeStrumSlides", 0, 1, 0, restoredSlides)) return false;
    int restoredNoteLength = 0;   // v0.13.1; older songs: as written, so they sound as they always did
    if (!readChordField("PnordeStrumNoteLength", 0, 100, 0, restoredNoteLength)) return false;
    int restoredGroove = 0, restoredGrooveDepth = 70, restoredBalance = 0;   // v0.9.5; older songs: grid, flat
    if (!readChordField("PnordeStrumGroove", 0, PnordeGroove::templateCount - 1, 0, restoredGroove) ||
        !readChordField("PnordeStrumGrooveDepth", 0, 100, 70, restoredGrooveDepth) ||
        !readChordField("PnordeVoiceBalance", 0, 100, 0, restoredBalance)) return false;
    if (state.hasProperty("PnordeStrumSteps"))
    {
        const auto parts = juce::StringArray::fromTokens(state.getProperty("PnordeStrumSteps").toString(), ",", "");
        if (parts.size() != maxSteps) return false;
        for (int i = 0; i < maxSteps; ++i)
        {
            const auto str = parts[i];
            if (str.isEmpty() || str.length() > 5 || !str.containsOnly("0123456789")) return false;
            const int packed = str.getIntValue();
            if (restoredStrumLibrary == 1)
            {
                // v0.9.0 numbering: 40 patterns, rate in bits 8..11 (0..10).
                if ((packed & ~0xF7F) != 0 || (packed & 127) >= 40 || ((packed >> 8) & 15) > 10) return false;
                restoredStrumSteps[static_cast<size_t>(i)] = PnordeStrum::migrateV0900(packed);
                continue;
            }
            if (!PnordeStrum::validPacked(packed)) return false;
            restoredStrumSteps[static_cast<size_t>(i)] = packed;
        }
        // v0.14.0: the real strums, where the old place only holds a similar one. A step that an older
        // version has changed since then no longer matches and keeps that change.
        const auto newer = juce::StringArray::fromTokens(state.getProperty("PnordeStrumStepsNew").toString(), ",", "");
        if (newer.size() == maxSteps && restoredStrumLibrary != 1)
            for (int i = 0; i < maxSteps; ++i)
            {
                const auto& text = newer[i];
                if (text.isEmpty() || text.length() > 5 || !text.containsOnly("0123456789")) continue;
                const int packed = text.getIntValue();
                if (PnordeStrum::validPacked(packed) && PnordeStrum::standIn(packed) == restoredStrumSteps[static_cast<size_t>(i)])
                    restoredStrumSteps[static_cast<size_t>(i)] = packed;
            }
    }
    int restoredChordPriority = 1;
    if (!readChordField("PnordeChordPriority",0,1,1,restoredChordPriority) ||
        !parseChordValues("PnordeChordSemitones",-24,24,restoredChordSemis) ||
        !parseChordValues("PnordeChordOctaves",-4,4,restoredChordOctaves) ||
        !parseChordValues("PnordeChordOptions",0,3,restoredChordOptions) ||
        !parseChordValues("PnordeChordMoveOctave",0,1,restoredMoveOctave) ||
        !parseChordValues("PnordeChordRecordedKeys",0,11,restoredChordKeys)) return false;
    // v0.6.15 bank migration: old/unversioned files become Program 1.
    // Each bank snapshot must be a complete, bounded legacy-format tree.
    // Do this BEFORE writing any live values, so corrupt banks can't erase
    // otherwise recoverable material. No nested banks are accepted.
    std::array<juce::MemoryBlock, programCount> restoredPrograms;
    const bool isBanked = state.hasProperty("PnordeProgramSelected");
    int restoredSelection = 0;
    if (!applyingProgramSnapshot && isBanked)
    {
        const auto indexText = state.getProperty("PnordeProgramSelected").toString();
        if (!indexText.containsOnly("0123456789")) return false;
        restoredSelection = indexText.getIntValue();
        if (restoredSelection < 0 || restoredSelection >= programCount) return false;
        for (int i = 0; i < programCount; ++i)
        {
            const auto name = "PnordeProgramSlot" + juce::String(i);
            if (!state.hasProperty(name) ||
                !restoredPrograms[static_cast<size_t>(i)].fromBase64Encoding(
                    state.getProperty(name).toString())) return false;
            const auto& slot = restoredPrograms[static_cast<size_t>(i)];
            if (slot.getSize() > static_cast<size_t>(PnordeStateLimits::mostProgramBytes) ||
                !pnordeStateEnvelopeIsSafe(slot.getData(), static_cast<int>(slot.getSize()),
                                           registeredParameters))
                return false;
            std::unique_ptr<juce::XmlElement> slotXml(getXmlFromBinary(
                slot.getData(), static_cast<int>(slot.getSize())));
            if (!slotXml || !slotXml->hasTagName(parameters.state.getType())) return false;
            const auto slotTree = juce::ValueTree::fromXml(*slotXml);
            if (!pnordeStateTreeIsSafe(slotTree, registeredParameters) ||
                !slotTree.hasProperty("NovaPattern") ||
                slotTree.getProperty("NovaPattern").toString().length() != 256 ||
                !slotTree.hasProperty("NovaLaneDataVersion") ||
                slotTree.hasProperty("PnordeProgramSelected")) return false;
        }
    }
    // Visibility and AUTO/MANUAL state are GLOBAL; musical trigger cells
    // belong to each of the four program snapshots.
    const auto armText = state.getProperty("PnordeProgramLaneAutoArmed", "0").toString();
    if (!applyingProgramSnapshot && armText != "0" && armText != "1") return false;
    const auto keysThruText = state.getProperty("PnordeKeysThru", "0").toString();
    const auto monitorText = state.getProperty("PnordeChordMonitor", "1").toString();
    const bool keysStrumSaved = state.getProperty("PnordeKeysStrum", "0").toString() == "1";
    const bool resetOnStopSaved = state.getProperty("PnordeResetOnStop", "1").toString() != "0";   // v0.15.0: missing = on
    if (!applyingProgramSnapshot && ((keysThruText != "0" && keysThruText != "1")
        || (monitorText != "0" && monitorText != "1"))) return false;
    // v0.10.0: no flag = saved by an older PNORDE, where the CHORD lane was always there.
    const auto chordShownText = state.getProperty("PnordeChordLaneShown", "1").toString();
    if (!applyingProgramSnapshot && chordShownText != "0" && chordShownText != "1") return false;
    // Dedicated PROGRAM lane is global and optional for all historical states.
    // Validate fully before changing ANY live values. Missing means OFF.
    std::array<int, maxSteps> restoredProgramSteps {};
    bool restoredProgramEnabled = false;
    int restoredProgramLength = 16, restoredProgramDivision = 2;
    int restoredProgramTiming = 0, restoredProgramStart = 0;
    const bool haveProgramLaneData = state.hasProperty("PnordeProgramLaneValues");
    if (haveProgramLaneData)
    {
        const auto parts = juce::StringArray::fromTokens(
            state.getProperty("PnordeProgramLaneValues").toString(), ",", "");
        if (parts.size() != maxSteps) return false;
        for (int i = 0; i < maxSteps; ++i)
        {
            if (parts[i].length() != 1 || !parts[i].containsOnly("01234")) return false;
            restoredProgramSteps[static_cast<size_t>(i)] = parts[i].getIntValue();
        }
        const auto safeInt = [&](const char* key, int minimum, int maximum, int& target)
        {
            const auto s = state.getProperty(key, "").toString();
            if (s.isEmpty() || !s.containsOnly("0123456789")) return false;
            target = s.getIntValue();
            return target >= minimum && target <= maximum;
        };
        // Old v0.6.16/17 banks had an always-visible PROGRAM lane. Keep it
        // visible if they contain triggers, but keep an empty lane optional.
        bool anyTriggers = false;
        for (int target : restoredProgramSteps) anyTriggers = anyTriggers || target != 0;
        if (!applyingProgramSnapshot)
        {
            if (state.hasProperty("PnordeProgramLaneEnabled"))
            {
                const auto raw = state.getProperty("PnordeProgramLaneEnabled").toString();
                if (raw != "0" && raw != "1") return false;
                restoredProgramEnabled = raw == "1";
            }
            else restoredProgramEnabled = anyTriggers;
        }
        if (!safeInt("PnordeProgramLaneLength", 1, maxSteps, restoredProgramLength) ||
            !safeInt("PnordeProgramLaneDivision", 0, 10, restoredProgramDivision) ||
            !safeInt("PnordeProgramLaneTiming", 0, 2, restoredProgramTiming) ||
            !safeInt("PnordeProgramLaneStart", 0, restoredProgramLength - 1, restoredProgramStart))
            return false;
    }
    // Migrate v0.6.15-18 banks: those versions saved the PROGRAM lane once
    // at bank level, not within each scene. Seed any missing scene lane data
    // with that old common lane. After switching/editing, each scene can
    // evolve its trigger sequence independently without losing the old one.
    if (!applyingProgramSnapshot && isBanked && haveProgramLaneData)
    {
        for (auto& oldScene : restoredPrograms)
        {
            std::unique_ptr<juce::XmlElement> oldXml(getXmlFromBinary(
                oldScene.getData(), static_cast<int>(oldScene.getSize())));
            if (!oldXml) return false;
            auto oldTree = juce::ValueTree::fromXml(*oldXml);
            if (!oldTree.isValid()) return false;
            if (oldTree.hasProperty("PnordeProgramLaneValues")) continue;
            // Name each saved property explicitly to avoid shadowing the KEY control.
            for (const char* programPropertyId : {"PnordeProgramLaneLength", "PnordeProgramLaneDivision",
                                    "PnordeProgramLaneTiming", "PnordeProgramLaneStart",
                                    "PnordeProgramLaneValues", "PnordeProgramLaneRotation"})
                oldTree.setProperty(programPropertyId, state.getProperty(programPropertyId), nullptr);
            juce::MemoryBlock migrated;
            if (auto migratedXml = std::unique_ptr<juce::XmlElement>(oldTree.createXml()))
                copyXmlToBinary(*migratedXml, migrated);
            if (migrated.isEmpty() || migrated.getSize() > static_cast<size_t>(PnordeStateLimits::mostProgramBytes)) return false;
            oldScene = std::move(migrated);
        }
    }
    if (onlyLook) return true;          // v0.13.1: everything has been checked, nothing has been changed so far
    PnordeSongGate::tidy(state, parameters);   // v0.17.0: single wrong values are mended (PnordeLimits.h); a good song stays as it is
    if (!applyingProgramSnapshot)
    {
        // Snapshot of the selected program without banking metadata.
        auto plain = state.createCopy();
        plain.removeProperty("PnordeProgramSelected", nullptr);
        for (int i = 0; i < programCount; ++i)
            plain.removeProperty("PnordeProgramSlot" + juce::String(i), nullptr);
        for (const char* property : {"PnordeProgramLaneEnabled", "PnordeProgramLaneAutoArmed",
                                     "PnordeKeysThru", "PnordeKeysMove", "PnordeKeysChords", "PnordeKeysStrum", "PnordeChordMonitor", "PnordeResetOnStop", "PnordePlayback", "PnordeBassPart",
                                     "PnordeChordLaneShown"})
            plain.removeProperty(property, nullptr);
        juce::MemoryBlock legacySnapshot;
        if (auto xmlCopy = std::unique_ptr<juce::XmlElement>(plain.createXml()))
            copyXmlToBinary(*xmlCopy, legacySnapshot);
        const juce::ScopedLock lock(programMutex);
        if (isBanked) savedPrograms = std::move(restoredPrograms);
        else
        {
            // v0.6.14 and earlier: preserve everything as Program 1.
            for (auto& slot : savedPrograms) slot = legacySnapshot;
        }
        activeProgram.store(restoredSelection, std::memory_order_relaxed);
        setProgramLaneEnabled(restoredProgramEnabled);
        setChordLaneShown(chordShownText == "1");
        auto keysMove = PnordeKeysMove::Settings::from(static_cast<int>(state.getProperty("PnordeKeysMove", 0)));      // v0.25.0
        keysMove.chords = static_cast<int>(state.getProperty("PnordeKeysChords", 0)) == 1 ? 1 : 0;      // v0.25.1
        setKeysMove(keysMove);
        setKeysThru(keysThruText == "1");
        setKeysFollowStrum(keysStrumSaved);
        setResetOnStop(resetOnStopSaved);
        setPlayback(static_cast<int>(state.getProperty("PnordePlayback", 0)));      // v0.25.1
        setBassPart(static_cast<int>(state.getProperty("PnordeBassPart", 0)));      // v0.17.0
        setChordInputMonitor(monitorText == "1");
        // The legacy AUTO flag is intentionally ignored from v0.6.22 fixes
        // onwards. The saved PROGRAM lane On/Off switch is the only authority.
        // An old project with Lane=ON and AUTO=OFF now plays its triggers.
        (void) armText;
        programLaneRestartRequested.store(true, std::memory_order_release);
        programLaneCurrent.store(-1, std::memory_order_relaxed);
        pendingSequencedProgram.store(0, std::memory_order_relaxed);
        state = plain;
    }
    if (haveProgramLaneData)
    {
        setProgramLaneLength(restoredProgramLength);
        setProgramLaneDivision(restoredProgramDivision);
        setProgramLaneTiming(restoredProgramTiming);
        setProgramLaneStart(restoredProgramStart);
    // Restore the PROGRAM rotation in each Quick Program snapshot too.
    bringBackRotation(programRow, static_cast<int>(state.getProperty(
        "PnordeProgramLaneRotation", 0)));
        for (int i = 0; i < maxSteps; ++i)
            setProgramLaneValue(i, restoredProgramSteps[static_cast<size_t>(i)]);
        programLaneRestartRequested.store(true, std::memory_order_release);
    }
    // Program selection is a live host control, NEVER a per-scene parameter.
    // Otherwise loading a scene can revert the selection on the next timer tick.
    const int pinnedProgram = applyingProgramSnapshot
        ? juce::jlimit(0, programCount - 1, snapshotTargetProgram)
        : restoredSelection;
    state.setProperty("pn_program_slot", pinnedProgram, nullptr);
    // v0.6.21 or older state has no swing children. Explicitly seed straight
    // swing in the incoming private tree so changing Quick Programs can never
    // leak swing from the previously active one into a legacy scene.
    for (int row = 0; row < laneCount; ++row)
    {
        // Each swing parameter belongs to one lane. It is not the musical KEY.
        const auto swingParameterId = "pn_lane_swing_" + juce::String(row);
        if (!pnordeSavedParameterExists(state, swingParameterId))
        {
            juce::ValueTree param("PARAM");
            param.setProperty("id", swingParameterId, nullptr);
            param.setProperty("value", PnordeSwing::straight, nullptr);
            state.addChild(param, -1, nullptr);
        }
    }
    // Older projects contain no pn_lane_random_* parameters. Explicitly
    // default every missing one to OFF, so loading an older Quick Program
    // never inherits RANDOM from whichever newer bank was selected before.
    for (int row = 0; row < laneCount; ++row)
    {
        const auto id = "pn_lane_random_" + juce::String(row);
        if (!pnordeSavedParameterExists(state, id))
        {
            juce::ValueTree param("PARAM");
            param.setProperty("id", id, nullptr);
            param.setProperty("value", 0, nullptr);
            state.addChild(param, -1, nullptr);
        }
    }
    for (int row = 0; row <= muteRows; ++row)              // v0.25.0: the same for MUTE and the LOCK of MUTATE, off
    {
        const auto id = row < muteRows ? "pn_lane_mute_" + juce::String(row) : juce::String("pn_mutate_lock");
        if (pnordeSavedParameterExists(state, id)) continue;
        juce::ValueTree param("PARAM");
        param.setProperty("id", id, nullptr);
        param.setProperty("value", 0, nullptr);
        state.addChild(param, -1, nullptr);
    }
    // v0.13.0: the same for EXPRESS. A song or program from before it existed plays without it,
    // whatever was switched on before the song was loaded.
    for (const auto& known : { std::pair<const char*, int> { "pn_ex_depth", 0 }, { "pn_ex_spread", 50 }, { "pn_ex_motion", 0 }, { "pn_ex_rate", 2 },
                               { "pn_ex_detune", 0 }, { "pn_ex_timbre", 0 }, { "pn_ex_more", 0 }, { "pn_ex_restart", 0 }, { "pn_ex_cc", 0 } })
    {
        if (pnordeSavedParameterExists(state, known.first)) continue;
        juce::ValueTree param("PARAM");
        param.setProperty("id", known.first, nullptr);
        param.setProperty("value", known.second, nullptr);
        state.addChild(param, -1, nullptr);
    }
    // All validation happens before modifying any live sequencer parameters.
    // This is often the most consequential restoration operation: JUCE
    // updates the host-facing parameter tree. Measure just this operation
    // (only while diagnostics are enabled), but don't change its semantics.
    const bool measureParameterReplace = applyingProgramSnapshot && developerStats.enabled();
    const auto parameterReplaceStartUs = measureParameterReplace ? pnordeDevClockUs() : 0;
    endMutation();                                         // v0.25.0: no MUTATE until loadMutate() at the very end
    // Cancel an unfinished live recording when a program/preset changes.
    // Chord data is already validated, and each program owns its own notes.
    cancelChordRecording();
    setChordLaneLength(restoredChordLength);
    setChordLaneDivision(restoredChordDivision);
    setChordLaneTiming(restoredChordTiming);
    setChordLaneStart(restoredChordStart);
    setChordPriority(restoredChordPriority != 0);
    for (int i=0; i<maxSteps; ++i)
    {
        chordSemitones[static_cast<size_t>(i)].store(restoredChordSemis[static_cast<size_t>(i)]);
        chordOctaves[static_cast<size_t>(i)].store(restoredChordOctaves[static_cast<size_t>(i)]);
        chordOptions[static_cast<size_t>(i)].store(restoredChordOptions[static_cast<size_t>(i)]
                                                   | (restoredMoveOctave[static_cast<size_t>(i)] ? 4 : 0));
        chordRecordedKeys[static_cast<size_t>(i)].store(restoredChordKeys[static_cast<size_t>(i)]);
    }
    for (int step = 0; step < maxSteps; ++step)
        setChordNotes(step, restoredChords[static_cast<size_t>(step)],
                      restoredChordCounts[static_cast<size_t>(step)]);
    for(int step=0;step<maxSteps;++step)
        setChordBuilderRecipe(step,restoredBuilderRecipes[static_cast<size_t>(step)]);
    {   // v0.12.0 ROPES (missing in older projects = none; anything odd = none)
        const auto parts = juce::StringArray::fromTokens(state.getProperty("PnordeChordSlides").toString(), ",", "");
        for (int step = 0; step < maxSteps && parts.size() == maxSteps; ++step)
            setChordSlides(step, static_cast<std::uint64_t>(parts[step].getLargeIntValue()) & ((std::uint64_t(1) << 60) - 1));
    }
    {   // v0.25.1 MATCH KEY. Missing (an older song) = off, and no chord knows its scale: it sounds as it always did.
        const auto list = [&state](const char* name)
        {
            std::array<int, maxSteps> out {};
            const auto parts = juce::StringArray::fromTokens(state.getProperty(name).toString(), ",", "");
            for (int i = 0; i < maxSteps && parts.size() == maxSteps; ++i) out[static_cast<size_t>(i)] = parts[i].getIntValue();
            return out;
        };
        const auto from = list("PnordeChordFrom"), matchFrom = list("PnordeChordMatchFrom"), exceptions = list("PnordeChordExceptions");
        for (size_t i = 0; i < static_cast<size_t>(maxSteps); ++i)
        {
            chordFrom[i].store(PnordeChordFollow::tidy(from[i]));
            chordMatchFrom[i].store(PnordeChordFollow::tidy(matchFrom[i]));
            chordExceptions[i].store(exceptions[i] == 1);
        }
        chordMatch.store(static_cast<int>(state.getProperty("PnordeChordMatch", 0)) == 1, std::memory_order_relaxed);
    }
    setStrumShown(restoredStrumShown != 0);
    setStrumLinked(restoredStrumLinked != 0);
    setStrumLength(restoredStrumLength);
    setStrumDivision(restoredStrumDivision);
    setStrumTiming(restoredStrumTiming);
    setStrumStart(restoredStrumStart);
    setStrumFeel(restoredStrumFeel);
    setStrumLock(restoredStrumLock);
    setChordDirection(restoredChordWay);
    setStrumDirection(restoredStrumWay);
    setChordReverse(restoredChordReverse);
    setStrumBackwards(restoredStrumBack);
    setStrumSwing(restoredStrumSwing);
    setChordPlayMode(restoredChordPlay);
    setChordChannel(restoredChordChannel);
    setChordVelocity(restoredChordVelocity);
    setChordVolume(restoredChordVolume);
    ratchetSetting.store(restoredRatchet, std::memory_order_relaxed);
    {   // v0.23.0 (missing or odd = everything like the lane)
        const auto parts = juce::StringArray::fromTokens(state.getProperty("PnordeRatchetCells").toString(), ",", "");
        for (int step = 0; step < maxSteps; ++step)
            setRatchetCell(step, PnordeRatchet::unpackOwn(parts.size() == maxSteps ? static_cast<std::int64_t>(parts[step].getLargeIntValue()) : 0));
    }
    setStrumHumanise(restoredHumanise);
    setStrumNoteLength(restoredNoteLength);
    setStrumGroove(restoredGroove);
    setStrumGrooveDepth(restoredGrooveDepth);
    setVoiceBalance(restoredBalance);
    {
        // v0.9.7 FEEL: anything unreadable stays AUTO (older songs: all AUTO).
        PnordeFeel::Values feel = PnordeFeel::automatic;
        const auto parts = juce::StringArray::fromTokens(state.getProperty("PnordeHumanFeel", "").toString(), ",", "");
        if (parts.size() == PnordeFeel::fieldCount)
            for (int f = 0; f < PnordeFeel::fieldCount; ++f)
            {
                const auto text = parts[f].trim();
                if (text.isNotEmpty() && text.length() <= 4 && text.trimCharactersAtStart("-").containsOnly("0123456789"))
                    feel[static_cast<size_t>(f)] = text.getIntValue();
            }
        setHumanFeel(feel);
        setStrumMeter(static_cast<int>(state.getProperty("PnordeStrumMeter", 0)));   // v0.9.8 (old songs: 4/4)
        {   // v0.9.9 DRAG SEQUENCE length (default 4 bars)
            const int packed = juce::jlimit(0, 1 << 20, static_cast<int>(state.getProperty("PnordeRenderLength", 4 * 64)));
            setRenderLength(packed / 64, packed % 64);
        }
        setCompositionMemory(state.getProperty("PnordeCompositionMemory", "").toString());
        setRhythmMemory(state.getProperty("PnordeRhythmMemory", "").toString());
        {   // v0.17.0 BASS. Songs without one: none. The gate has looked at every number already.
            const auto cells = juce::StringArray::fromTokens(state.getProperty("PnordeBassCells", "").toString(), ",", "");
            for (int i = 0; i < maxSteps; ++i) setBassCell(i, cells[i].getIntValue());
            setBassLength(static_cast<int>(state.getProperty("PnordeBassLength", 16)));
            setBassDivision(static_cast<int>(state.getProperty("PnordeBassDivision", 1)));
            setBassTiming(static_cast<int>(state.getProperty("PnordeBassTiming", 0)));
            setBassSwing(static_cast<int>(state.getProperty("PnordeBassSwing", 50)));
            setBassChannel(static_cast<int>(state.getProperty("PnordeBassChannel", 0)));
            setBassLowest(static_cast<int>(state.getProperty("PnordeBassLowest", 28)));
            setBassMemory(state.getProperty("PnordeBassMemory", "").toString());
            setBassOn(static_cast<int>(state.getProperty("PnordeBassOn", 0)) != 0);
        }
        const auto setups = juce::StringArray::fromTokens(state.getProperty("PnordeStringSetup", "").toString().substring(0, 200), ",", "");
        for (int i = 0; i < 6; ++i) setStringSetup(i, setups[i].getIntValue());
    }
    setStrumSlides(restoredSlides != 0);
    for (int step = 0; step < maxSteps; ++step)
        strumSteps[static_cast<size_t>(step)].store(restoredStrumSteps[static_cast<size_t>(step)], std::memory_order_relaxed);
    recountStrumSteps();
    parameters.replaceState(state);
    if (measureParameterReplace)
        developerStats.recordParameterReplace(pnordeDevClockUs() - parameterReplaceStartUs);
    if (!applyingProgramSnapshot)
    {
        pnordeSetAutomatable(parameters, "pn_program_slot", restoredSelection);
        observedHostProgram = restoredSelection;
        manualProgramEpoch.fetch_add(1, std::memory_order_acq_rel);
        requestMidiPanic();
        requestSequenceReset();
    }
    // The append-only global-reverse parameter does not exist in pre-v0.6.13
    // states; old sessions must always return to their original forward default.
    // Only truly historical projects lacking this host parameter default OFF.
    // APVTS serialises "pn_global_reverse" under its PARAM child (`id`), not
    // as a property of the PARAMETERS root. Checking hasProperty() here
    // previously forced OFF after EVERY quick-program restore.
    if (!pnordeSavedParameterExists(state, "pn_global_reverse"))
        setGlobalReverse(false);
    for (int row = 0; row < laneCount; ++row)
    {
        setLaneName(row, state.getProperty("PnordeLaneName" + juce::String(row), "").toString());
    }

    setSequenceLength(
        static_cast<int>(state.getProperty(
            "NovaSequenceLength", 16)));

    setClockDivisionIndex(
        static_cast<int>(state.getProperty(
            "NovaClockDivision", 2)));

    if (!applyingProgramSnapshot)
    {
        // Legacy projects without this property keep the current per-instance
        // layout, or use 16 if a user preference has not yet been applied.
        const int previous = getVisibleColumns();
        setVisibleColumns(static_cast<int>(state.getProperty(
            "PnordeVisibleColumns", previous > 0 ? previous : 16)));
        restoredProjectState.store(true, std::memory_order_relaxed);
    }
    setEditorSize(
        static_cast<int>(state.getProperty(
            "NovaEditorWidth", 1500)),
        static_cast<int>(state.getProperty(
            "NovaEditorHeight", 1000)));

    setThemeIndex(static_cast<int>(state.getProperty("PnordeTheme", 0)));
    setDarknessPercent(static_cast<int>(state.getProperty("PnordeDarknessPercent", 0)));
    setAnimationsEnabled(static_cast<bool>(state.getProperty("PnordeAnimations", true)));
    setScrollFadesEnabled(static_cast<bool>(state.getProperty("PnordeScrollFades", true)));
    setTooltipsEnabled(static_cast<bool>(state.getProperty("PnordeTooltips", true)));
    setExperimentalLightsEnabled(static_cast<bool>(state.getProperty("PnordeExperimentalLights", true)));
    setExperimentalReorderEnabled(static_cast<bool>(state.getProperty("PnordeExperimentalReorder", false)));
    lowPitchAnchor.store(static_cast<bool>(state.getProperty("PnordePitchAnchorLow",false)),std::memory_order_relaxed);
    setPsychedelicEnabled(static_cast<bool>(state.getProperty("PnordePsychedelicEnabled",false)));
    setPsychedelicIntensity(static_cast<int>(state.getProperty("PnordePsychedelicIntensity",20)));
    setVibesBleed(static_cast<int>(state.getProperty("PnordeVibesBleed",25)));
    setVibesMode(static_cast<int>(state.getProperty("PnordeVibesMode",4)));
    // v0.7.9: HPPD v2 effect parameters and lane patching. Older saves have
    // no property, so the editor falls back to the starter patch.
    setHppdConfig(state.getProperty("PnordeHppdConfig", juce::String()).toString());
    setHppdFps(static_cast<int>(state.getProperty("PnordeHppdFps",12)));
    setHypnosis(static_cast<int>(state.getProperty("PnordeHypnosis",100)));
    setVisualGlowEnabled(static_cast<bool>(state.getProperty("PnordeVisualGlowEnabled", true)));
    setLaneDirection(0,static_cast<int>(state.getProperty("NovaLane0Direction",0)));
    // v0.5.8 had no micro-mode switch (mode 2 is an alias of mode 0 today).
    const int savedMicroMode = state.hasProperty("PnordeMicroMode")
        ? static_cast<int>(state.getProperty("PnordeMicroMode"))
        : PnordeMicroOutput::bendSafe;
    setMicroOutputMode(juce::jlimit(0, 2, savedMicroMode));
    setExperimentalPolyPressure(static_cast<bool>(state.getProperty("PnordePolyPressure", false)));
    // v0.9.4 MY PATTERNS stored with the project.
    // v0.9.9: a DRAG SEQUENCE copy leaves the shared banks alone - the live PNORDE it
    // was copied from already holds these patterns in the very slots its steps name.
    if (const auto mine = state.getProperty("PnordeMyStrums", "").toString(); mine.isNotEmpty() && !renderTwin)
    {
        // v0.9.6: patterns that moved to a free slot take their STRUM steps with them.
        const auto where = restoreMyStrums(mine);
        for (int step = 0; step < maxSteps; ++step)
        {
            const int packed = strumSteps[static_cast<size_t>(step)].load(std::memory_order_relaxed);
            const int index = PnordeStrum::writtenPattern(packed);
            if (!PnordeStrum::isUser(index)) continue;
            const int to = where[static_cast<size_t>(index - PnordeStrum::userFirst)];
            if (to >= 0 && to != index - PnordeStrum::userFirst)
                strumSteps[static_cast<size_t>(step)].store((packed & ~255) | (PnordeStrum::userFirst + to), std::memory_order_relaxed);
        }
    }
    // v0.9.7 THIS SONG patterns (after the STRUM steps, which follow them to their slots).
    if (!renderTwin) restoreSongStrums(state.getProperty("PnordeSongStrums", "").toString());
    const auto order = juce::StringArray::fromTokens(
        state.getProperty("PnordeVisualOrder", "").toString(), ",", "");
    for (int i = 0; i < optionalCount; ++i)
        displayOrder[i].store(order.size() == optionalCount
            ? order[i].getIntValue() : i + baseLanes, std::memory_order_relaxed);
    // A Quick Program switches music, not the screen layout. Only whole
    // project/preset restore may replace the global visual order.
    if (!applyingProgramSnapshot)
    {
        auto incoming = PnordeFullLaneOrder::defaults<visualLaneCount>();
        const auto text = juce::StringArray::fromTokens(
            state.getProperty("PnordeFullVisualOrder", "").toString(), ",", "");
        if (text.size()==visualLaneCount)
        {
            for(int i=0;i<visualLaneCount;++i) incoming[i]=text[i].getIntValue();
        }
        else if (order.size()==optionalCount)
        {
            // Old files only saved optional-lane ordering.
            for(int i=0;i<optionalCount;++i)incoming[baseLanes+i]=getDisplayRowAt(i);
        }
        if (!PnordeFullLaneOrder::valid(incoming))
            incoming=PnordeFullLaneOrder::defaults<visualLaneCount>();
        for (int i=0;i<visualLaneCount;++i)
            allVisualOrder[static_cast<size_t>(i)].store(incoming[i], std::memory_order_relaxed);
        const auto strips = juce::StringArray::fromTokens(state.getProperty("PnordeStripPlaces", "").toString(), ",", "");      // v0.25.2
        setStripPlaces(chordRow, chordRow, false);
        if (strips.size() == 3) setStripPlaces(strips[0].getIntValue(), strips[1].getIntValue(), strips[2].getIntValue() == 1);
    }
    const auto glide = juce::StringArray::fromTokens(
        state.getProperty("PnordeAftertouchGlide", "").toString(), ",", "");
    for (int i = 0; i < maxSteps; ++i)
        // No saved glide parameter means the original automatic pressure ramp.
        setAftertouchGlide(i, glide.size() == maxSteps
            ? (state.hasProperty("PnordeAftertouchGlideUnits") || glide[i].getIntValue() < 0
                ? glide[i].getIntValue() : glide[i].getIntValue() + 101)
            : -1);
    for (int row = modRow; row <= sustainRow; ++row)
        setDedicatedEnabled(row, static_cast<bool>(state.getProperty("PnordeDedicated" + juce::String(row), false)));
    const auto vibDepth = juce::StringArray::fromTokens(
        state.getProperty("PnordeVibratoDepth", "").toString(), ",", "");
    for (int i = 0; i < maxSteps; ++i)
        setVibratoDepth(i, vibDepth.size() == maxSteps ? vibDepth[i].getIntValue() : 0);
    // New optional clock parameters must not leak from the previously loaded
    // project into pre-v0.5.8 saved projects that don't know about them.
    if (stateVersion < 11)
    {
        setManualTempoEnabled(false);
        setManualTempoBpm(120.0);
    }
    if (static_cast<bool>(state.getProperty("PnordeOctaveV2Used",false)))
        setGlobalOctave(static_cast<int>(state.getProperty("PnordeGlobalOctave",0)));
    else
    {
        pnordeSetAutomatable(parameters,"pn_octave_v2_active",0);
        pnordeSetAutomatable(parameters,"pn_octave",juce::jlimit(-2,2,
            static_cast<int>(state.getProperty("PnordeGlobalOctave",0))));
    }
    setKey(static_cast<int>(state.getProperty("NovaKey", 0)));
    // An unversioned old project is intentionally restored to Free 0.1.
    // A versioned project retains its exact saved scale; none of its source
    // pitch steps are ever requantised by this migration.
    const int savedScale = static_cast<int>(state.getProperty(
        "NovaScale", PnordeProjectVersion::newInstanceMajorScale));
    // v0.10.0: the coarse Rast / Bayati copies move onto their maqam entries, and
    // the removed equal-division scales become FREE (their PITCH cells are baked
    // below, once the lane values are in place, so the melody sounds the same).
    const int storedScale = PnordeProjectVersion::restoredScale(hasSchema, savedScale);
    setScale(PnordeTunings::replacementFor(storedScale));
    setGlobalClockIndex(static_cast<int>(state.getProperty("NovaGlobalClock", 2)));
    setBendRangeIndex(static_cast<int>(state.getProperty("NovaBendRange", 2)));
    setDefaultMidiChannel(static_cast<int>(state.getProperty("PnordeDefaultMidiChannel", 1)));
    // Older 3C.1A projects had the channel lane permanently enabled.
    setMidiChannelLaneEnabled(static_cast<bool>(state.getProperty("PnordeChannelLaneEnabled",
        state.hasProperty("PnordeDefaultMidiChannel"))));
    setCustomCCCount(static_cast<int>(state.getProperty("NovaCustomCCCount", 0)));
    // PNORDE MIDI CABLE: the channel, and what goes through it, come from the song. UNDO, a preset or another program must not change them: your DAW is set up for it.
    if (cableLearns.load() >= 0) stopLearn();
    if (cableFromHost.load())
    {
        cablePasses.store(static_cast<int>(state.getProperty("PnordeCablePasses", 0)) & PnordeCable::everything);
        if (auto* line = cableLine.load(); line != nullptr) line->setBusy(getCablePasses() != 0);
    }
    if (cableFromHost.load() || cableLine.load() == nullptr)
    {
        const int wish = juce::jlimit(0, PnordeCable::channels, static_cast<int>(state.getProperty("PnordeCableChannel", 0)));
        const bool picked = cableFromHost.load() && wish > 0 && static_cast<int>(state.getProperty("PnordeCablePicked", 0)) != 0;
        const juce::ScopedLock lock(cableLock);
        cablePortName = state.getProperty("PnordeCablePort", "").toString();
        if (auto* line = cableLine.load(); line != nullptr)
        {
            if (wish > 0 && (picked || cableHub->othersOn(wish, line) == 0)) cableHub->setChannel(line, wish);
            cableHub->setCable(cablePortName);
            cableChannel.store(line->channel());
        }
        else cableChannel.store(wish);
        cablePicked.store(picked);
    }
    for (int i = 0; i < optionalCount; ++i)
    {
        setCustomCCNumber(i, static_cast<int>(state.getProperty("NovaCustomCC" + juce::String(i),
                                                    PnordeSafeCC::older + (i % 8))));      // v0.23.1: a song without numbers is an old one
        onCable[static_cast<size_t>(i)].store(static_cast<int>(state.getProperty("PnordeCable" + juce::String(i), 0)) != 0);
        setCustomCCLabel(i, state.getProperty("NovaCustomCCLabel" + juce::String(i), "").toString());
        if (i < maxCustomCC)
        {
            setMacroType(i, 0);
            setMacroChannel(i, static_cast<int>(state.getProperty("PnordeMacroChannel" + juce::String(i), 0)));
        }
        laneTypes[i].store(static_cast<int>(PnordeLane::defaultType(i + baseLanes)));
        const auto tempoGlides = juce::StringArray::fromTokens(
            state.getProperty("PnordeOptionalGlide" + juce::String(i), "").toString(), ",", "");
        for (int j = 0; j < maxSteps; ++j)
            setOptionalGlide(i + baseLanes, j, tempoGlides.size() == maxSteps ? tempoGlides[j].getIntValue() : 0);
        const auto transitions = juce::StringArray::fromTokens(
            state.getProperty("NovaCCGlidePercent" + juce::String(i), "").toString(), ",", "");
        const auto legacy = juce::StringArray::fromTokens(
            state.getProperty("NovaCCTransition" + juce::String(i), "").toString(), ",", "");
        for (int j = 0; j < maxSteps; ++j)
            setCCTransitionMs(i, j, transitions.size() == maxSteps
                ? transitions[j].getIntValue() : legacy.size() == maxSteps
                ? juce::jlimit(0, 100, juce::roundToInt(legacy[j].getIntValue() / 1.25)) : 0);
    }
    // Types are applied BEFORE step values so the correct Pan (0..127),
    // MIDI-channel (0..16), and CC (0..100) bounds are used on import.
    // Type allocation is validated before mutation, and all rows use the
    // shared PnordeLane dispatch model regardless of their original slot.
    for (int i = 0; i < optionalCount; ++i)
    {
        int kind = static_cast<int>(state.getProperty(
            "PnordeOptionalType" + juce::String(i),
            static_cast<int>(PnordeLane::defaultType(i + baseLanes))));
        if (kind < 0 || kind >= PnordeLane::savedTypeCount) kind = static_cast<int>(PnordeLane::defaultType(i + baseLanes));
        laneTypes[i].store(kind, std::memory_order_relaxed);
    }
    const int savedVersion = static_cast<int>(state.getProperty("NovaLaneDataVersion", 1));
    for (int row = 1; row < laneCount; ++row)
    {
        const int savedRow = savedVersion < 6 && row == channelLane ? (savedVersion < 5 ? 11 : 15) : row;
        const auto prefix = "NovaLane" + juce::String(savedRow);
        if (savedVersion < 6 && row >= (savedVersion < 5 ? 11 : 15) && row < channelLane) continue;
        setLaneLength(row, static_cast<int>(state.getProperty(prefix + "Length",
                                  row == 1 ? 7 : row == 2 ? 5 : row == 3 ? 3 : 16)));
        setLaneDivision(row, static_cast<int>(state.getProperty(prefix + "Division", 2)));
        setLaneTiming(row, static_cast<int>(state.getProperty(prefix + "Timing", 0)));
        setLaneDirection(row, static_cast<int>(state.getProperty(prefix + "Direction",0)));
        // Rotation is a separate saved offset, NOT a change to source values.
        bringBackRotation(row, static_cast<int>(state.getProperty(
            "PnordeLaneRotation" + juce::String(row), 0)));
        const auto values = juce::StringArray::fromTokens(
            state.getProperty(prefix + "Values").toString(), ",", "");
        if (values.size() == maxSteps)
            for (int i = 0; i < maxSteps; ++i)
                setLaneValue(row, i, row == 1 && savedVersion < 2 ? values[i].getIntValue() * 10 : values[i].getIntValue());
    }

    if (PnordeTunings::isReserved(storedScale))
        for (int i = 0; i < maxSteps; ++i)
            setLaneValue(1, i, PnordeLegacyTuning::bake(getLaneValue(1, i), storedScale));

    // Apply the optional mask after the fully validated values are restored.
    // Older presets and Quick Program snapshots contain no mask: ALL ON.
    for (int i=0; i<maxSteps; ++i)
        setPitchCellEnabled(i, pitchOnMask.isEmpty() || pitchOnMask[i]=='1');

    // Restore start markers only AFTER every saved lane length has been loaded.
    // v0.6.10 and earlier have no PnordeLaneStart property: step 1 remains
    // the migration default. A corrupt oversized offset is bounded safely.
    {   // v0.23.0: the BEGINNING markers first (a start marker is never before them)
        const auto parts = juce::StringArray::fromTokens(state.getProperty("PnordeLaneBegins").toString(), ",", "");
        for (int row = 0; row <= chordRow; ++row)
            laneBegins[static_cast<size_t>(row)].store(row < parts.size() ? PnordeLimits::laneStart.keep(parts[row].getIntValue()) : 0, std::memory_order_relaxed);
    }
    for (int row = 0; row < laneCount; ++row)
        setLaneStartStep(row, static_cast<int>(
            state.getProperty("PnordeLaneStart" + juce::String(row), 0)));

    // Apply probabilities only after validation. ALL old songs/presets
    // automatically get the default 100% and therefore sound unchanged.
    for (int row = 0; row < probabilityRows; ++row)
    {
        const auto property = "PnordeProbability" + juce::String(row);
        const auto parts = juce::StringArray::fromTokens(
            state.getProperty(property, "").toString(), ",", "");
        for (int step = 0; step < maxSteps; ++step)
            setCellProbability(row, step,
                parts.size() == maxSteps ? parts[step].getIntValue() : 100);
        const auto turns = juce::StringArray::fromTokens(state.getProperty("PnordeRounds" + juce::String(row), "").toString(), ",", "");      // v0.25.0: not there = every time
        for (int step = 0; step < maxSteps; ++step)
            setCellRounds(row, step, turns.size() == maxSteps ? turns[step].getIntValue() : PnordeRounds::everyTime);
    }
    {   // v0.25.0 EARLY / LATE: not there = on the beat
        const auto parts = juce::StringArray::fromTokens(state.getProperty("PnordeStepNudge", "").toString(), ",", "");
        for (int step = 0; step < maxSteps; ++step) setStepNudge(step, parts.size() == maxSteps ? parts[step].getIntValue() : 0);
    }
    // Do not touch probabilityLastTick here: it belongs exclusively to
    // processBlock's audio thread. Next visited tick will evaluate its roll.
    // SEQ (lane 0) has no numeric "NovaLane0" group; restore rotation here.
    bringBackRotation(0, static_cast<int>(state.getProperty("PnordeLaneRotation0", 0)));
    const juce::String patternData =
        state.getProperty("NovaPattern").toString();

    if (patternData.length() >= 256)
    {
        for (int i = 0; i < 256; ++i)
        {
            setStepEnabled(i, patternData[i] == '1');
        }
    }
    loadMutate(state);
    joinCable();      // only when this song needs it
    return true;
}

// ---- v0.9.9 DRAG SEQUENCE ----------------------------------------------------
void PolyrhythmMIDIProcessor::becomeRenderTwin()
{
    renderTwin = true;
    stopTimer();   // no PROGRAM switching on the copy
}

namespace
{
// A host transport that is always playing, at one tempo, from beat 0.
struct PnordeRenderPlayHead final : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    juce::int64 samples = 0;
    int numerator = 4, denominator = 4;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying(true);
        info.setBpm(bpm);
        info.setPpqPosition(ppq);
        info.setTimeInSamples(samples);
        info.setTimeSignature(juce::AudioPlayHead::TimeSignature { numerator, denominator });
        return info;
    }
};
} // namespace

// Play the song silently in a copy of the engine and collect the notes. DRAG SEQUENCE uses it.
PolyrhythmMIDIProcessor::SequenceRender PolyrhythmMIDIProcessor::renderSequence(int bars, int beats, double renderRate, int renderBlock, int part)
{
    SequenceRender out;
    out.numerator = juce::jlimit(1, 32, getHostNumerator());
    const int den = getHostDenominator();
    out.denominator = den == 1 || den == 2 || den == 4 || den == 8 || den == 16 || den == 32 ? den : 4;
    out.lengthBeats = PnordeSequenceRender::lengthInQuarters(bars, beats, out.numerator, out.denominator);
    double bpm = getManualTempoEnabled() ? getManualTempoBpm() : getHostBpm();
    if (!std::isfinite(bpm) || bpm < 20.0 || bpm > 999.0) bpm = 120.0;
    out.bpm = bpm;
    if (out.lengthBeats <= 0.0) return out;
    renderRate = std::isfinite(renderRate) ? juce::jlimit(8000.0, 192000.0, renderRate) : 48000.0;
    renderBlock = juce::jlimit(16, 4096, renderBlock);

    // The copy: this PNORDE's whole state, minus what a clip must not carry.
    juce::MemoryBlock state;
    writeSong(state);
    auto twin = std::make_unique<PolyrhythmMIDIProcessor>();
    twin->becomeRenderTwin();
    if (!twin->loadValidatedState(state.getData(), static_cast<int>(state.getSize())))
    { out.lengthBeats = 0.0; return out; }    // v0.13.1: no clip is better than one with other notes
    for (int row = baseLanes; row < laneCount; ++row)      // the CHANNEL lane stays a PNORDE thing: every note is on the usual channel
        if (twin->isOptionalLaneEnabled(row) && twin->getOptionalLaneType(row) == static_cast<int>(PnordeLane::Type::midiChannel))
        {   // v0.25.0: until now the ROW was switched off where this lane usually is. A RATCHET lane can be there, too: then the clip had no rolls
            twin->setMutateTargets(twin->getMutateTargets() & ~(1 << row));
            for (int step = 0; step < maxSteps; ++step) twin->setLaneValue(row, step, 0);
        }
    twin->setProgramLaneEnabled(false);       // no PROGRAM switching / program changes
    twin->setKeysThru(false);                 // nobody is playing the keys ahead of time
    const int key = part < 0 && getKeysMove().on ? getMovingKey() : PnordeKeysMove::never;      // v0.25.0 KEYS: MOVE: the clip is in the key you hear
    auto moves = getKeysMove();
    moves.on = key >= 0; moves.newKey = PnordeKeysMove::goesOn; moves.letGo = PnordeKeysMove::keepsPlaying;
    twin->setKeysMove(moves);
    twin->setPlayEnabled(true);
    twin->clipEndPpq = out.lengthBeats;       // v0.25.0: a first step that is played early belongs to the next time around
    if (part >= static_cast<int>(allButTheBass)) twin->setOutputMode(PnordeTuningOutput::standard);      // to be played again by the preview: plain keys
    if (part >= 0) twin->setBassPart(part == onlyTheChords ? static_cast<int>(allButTheBass) : part);
    if (part == onlyTheChords)                                      // v0.25.0: LEARN shows and plays what is written, also in a muted lane
        for (int row = 0; row < muteRows; ++row) twin->setLaneMuted(row, row == twin->getMutateRow());
    if (part == onlyTheChords && getChordPlayMode() == 1)           // chords on their own clock: without the melody of SEQ
        for (int i = 0; i < maxSteps; ++i) twin->setStepEnabled(i, false);
    PnordeRenderPlayHead head;
    head.bpm = bpm;
    head.numerator = out.numerator;
    head.denominator = out.denominator;
    twin->setPlayHead(&head);
    twin->setRateAndBufferSizeDetails(renderRate, renderBlock);
    twin->prepareToPlay(renderRate, renderBlock);
    twin->moving.wanted = key;

    juce::AudioBuffer<float> audio(juce::jmax(2, twin->getTotalNumOutputChannels()), renderBlock);
    juce::MidiBuffer midi;
    midi.ensureSize(16384);
    const double beatsPerSample = bpm / (60.0 * renderRate);
    const auto total = static_cast<juce::int64>(std::ceil(out.lengthBeats / beatsPerSample));
    out.events.reserve(4096);
    for (juce::int64 done = 0; done < total; done += renderBlock)
    {
        head.ppq = static_cast<double>(done) * beatsPerSample;
        head.samples = done;
        audio.clear();
        midi.clear();
        twin->processBlock(audio, midi);
        for (const auto metadata : midi)
        {
            const auto& message = metadata.getMessage();
            PnordeSequenceRender::Event e;
            e.beat = static_cast<double>(done + metadata.samplePosition) * beatsPerSample;
            e.size = juce::jmin(3, message.getRawDataSize());
            for (int i = 0; i < e.size; ++i) e.data[i] = message.getRawData()[i];
            out.events.push_back(e);
        }
    }
    twin->releaseResources();
    twin->setPlayHead(nullptr);
    const int also = twin->getExpress().depth > 0 && !twin->laneMoves(twin->getExpress().cc) ? twin->getExpress().cc : 0;
    out.events = PnordeSequenceRender::finish(out.events, out.lengthBeats, also, PnordeTuningOutput::restingValue(also));
    return out;
}

// The first function a DAW calls: "make me one PNORDE".
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PolyrhythmMIDIProcessor();
}