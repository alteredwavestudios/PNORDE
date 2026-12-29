// ============================================================================
// PnordeStandalone.h - what is different when PNORDE is a program of its own (v1.0.0)
// ============================================================================
// WHAT IT DOES
//   PNORDE can also run without a DAW, as "PNORDE - Dream Sequencer.exe". This file holds the few things the window
//   of PNORDE and that program have to tell each other, and two small decisions about MIDI ports.
// WHO USES IT
//   PnordeStandaloneApp.cpp  the program: its window, your sound card, your MIDI keyboard, saving. It fills in the functions below.
//   PnordeFooter.inl         the button SETUP (it stands where a plug-in has WITH DAW) calls `openSetup`.
//   tests/test_beta1_program.cpp
// HOW IT WORKS
//   The sequencer itself is exactly the same in a DAW and in the program. PolyrhythmMIDIProcessor::runsAlone() says
//   which one it is. When it runs alone:
//     - the play button always works (there is no DAW that could start it), and the BPM box is always the tempo.
//       Both are only ANSWERED differently (getPlayback(), getManualTempoEnabled()). What the song has stored stays as it
//       is, so a song can go from a DAW to the program and back without any change.
//     - MIDI OUT is the only way out for the notes. The program remembers the port, the song does not.
// HOW TO CHANGE IT
//   Something else that only makes sense without a DAW: ask runsAlone() at that place, and add a line to this list.
// BE CAREFUL
//   A plug-in never fills in `openSetup` and `portChosen`, so always check that they are there.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================
#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <functional>

struct PnordeStandalone
{
    // Opens the window "sound card and MIDI keyboard". Empty in a plug-in.
    inline static std::function<void()> openSetup;
    // You chose another MIDI OUT ("" = none). The program keeps it for the next start. Empty in a plug-in.
    inline static std::function<void(const juce::String&)> portChosen;

    // Is this port a virtual cable (loopMIDI, "Loopback" of Windows, IAC on a Mac, "Midi Through" on Linux)? The program does not listen to a new one by
    // itself: when you also send INTO that cable, every note would come straight back in, again and again.
    static bool isCable(const juce::String& name)
    {
        for (const char* word : { "loop", "virtual", "iac ", "through" }) if (name.containsIgnoreCase(word)) return true;
        return false;
    }
    // The first start: a port that makes sound at once, so PLAY is not silent. Windows brings a simple synth along.
    // "" = there is none, then you choose MIDI OUT yourself.
    static juce::String firstPort(const juce::Array<juce::MidiDeviceInfo>& ports)
    {
       #if JUCE_LINUX
        for (const char* synth : { "FLUID", "TiMidity" }) for (const auto& port : ports) if (port.name.containsIgnoreCase(synth)) return port.identifier;
       #endif
        for (const auto& port : ports) if (port.name.containsIgnoreCase("Wavetable Synth")) return port.identifier;
        return {};
    }
    // Which MIDI keyboards are switched on by themselves? Every one the program has never seen before, once. After that it is
    // your choice in SETUP. `seen` is the list of the names that were there before, and it grows.
    static juce::StringArray newKeyboards(const juce::Array<juce::MidiDeviceInfo>& ports, juce::StringArray& seen)
    {
        juce::StringArray fresh;
        for (const auto& port : ports)
            if (seen.addIfNotAlreadyThere(port.name) && !isCable(port.name)) fresh.add(port.identifier);
        return fresh;
    }
};
