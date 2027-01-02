#pragma once
// ============================================================================
// PnordeCableUnix.h - PNORDE MIDI CABLE on Linux and Mac: the MIDI port "PNORDE MIDI CABLE"
// ============================================================================
// WHAT IT DOES
//   Makes a MIDI port that every music program on this computer can see. Both systems can do that by themselves: no file of
//   somebody else, no driver, no program in the background. (Windows needs more: midicable/PnordeMidiCable.cpp.)
//
// WHO USES IT
//   PnordeCable.h, through openUnixPort(). Only PluginProcessor.cpp includes this file.
//
// HOW IT WORKS
//   Linux: a client of the ALSA sequencer called "PNORDE" with one port. PipeWire and JACK show it, too. JUCE could make such a
//          port as well, but its list of ports belongs to the thread of the window, and this port lives on the thread of the hub.
//          REAPER and Bitwig do not see the ports of programs, only "raw" MIDI devices. The go-between of Linux is both: the module
//          snd-virmidi. You choose it under PORT, and then this file connects PNORDE with it. (docs/LINUX.md)
//   Mac:   a source of CoreMIDI, made by JUCE. Nobody has tried it on a real Mac yet.
//   OnePerComputer: a file that is locked as long as the port is there. The system takes the lock away when a program crashes.
//
// BE CAREFUL
//   - The names stay the same for ever. A DAW finds its settings again by them.
//   - Only the thread of the hub may use the port.
// ============================================================================
#include "PnordeCable.h"
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#if JUCE_LINUX
 #include <alsa/asoundlib.h>
#endif

namespace PnordeCable
{
// Only one program of this person can have the port: the DAW, or the PNORDE program beside it. Else a DAW shows the same name twice.
class OnePerComputer
{
public:
    OnePerComputer()
    {
        const char* own = std::getenv("XDG_RUNTIME_DIR");
        const auto path = juce::String::fromUTF8(own != nullptr && *own != 0 ? own : "/tmp") + "/pnorde-midi-cable-" + juce::String(static_cast<int>(::getuid())) + ".lock";
        file = ::open(path.toRawUTF8(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (file < 0 || ::flock(file, LOCK_EX | LOCK_NB) == 0) return;      // no file, no lock: then the port is more important
        ::close(file);
        file = -1;
        taken = true;
    }
    ~OnePerComputer() { if (file >= 0) ::close(file); }
    bool mine() const noexcept { return !taken; }

private:
    int file = -1;
    bool taken = false;
    JUCE_DECLARE_NON_COPYABLE(OnePerComputer)
};

#if JUCE_LINUX
struct LinuxPort final : Port
{
    // cable: the name of a port that is there already, or empty for our own.
    explicit LinuxPort(const juce::String& cable) : only(cable.isEmpty() ? std::make_unique<OnePerComputer>() : nullptr)
    {
        if (taken()) return;
        if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0) { seq = nullptr; return; }
        snd_seq_addr_t to {};
        if (cable.isNotEmpty() && !find(cable, to)) return;
        snd_seq_set_client_name(seq, "PNORDE");
        port = snd_seq_create_simple_port(seq, portName(), SND_SEQ_PORT_CAP_READ | (cable.isEmpty() ? SND_SEQ_PORT_CAP_SUBS_READ : SND_SEQ_PORT_CAP_NO_EXPORT),
                                          SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_SOFTWARE | SND_SEQ_PORT_TYPE_APPLICATION);
        if (port >= 0 && cable.isNotEmpty() && snd_seq_connect_to(seq, port, to.client, to.port) < 0) port = -1;
        if (snd_midi_event_new(16, &coder) < 0) coder = nullptr;
    }
    // The port with this name. The number in "VirMIDI 1-0" changes with your sound cards, so for a song any VirMIDI will do.
    bool find(const juce::String& name, snd_seq_addr_t& to) const
    {
        snd_seq_client_info_t* client = nullptr;
        snd_seq_port_info_t* info = nullptr;
        snd_seq_client_info_alloca(&client);
        snd_seq_port_info_alloca(&info);
        bool similar = false;
        snd_seq_client_info_set_client(client, -1);
        while (snd_seq_query_next_client(seq, client) >= 0)
        {
            snd_seq_port_info_set_client(info, snd_seq_client_info_get_client(client));
            snd_seq_port_info_set_port(info, -1);
            while (snd_seq_query_next_port(seq, info) >= 0)
            {
                constexpr unsigned listens = SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE;
                if ((snd_seq_port_info_get_capability(info) & listens) != listens) continue;
                const auto here = juce::String::fromUTF8(snd_seq_port_info_get_name(info));
                if (here != name && (similar || !here.startsWith("VirMIDI") || !name.startsWith("VirMIDI"))) continue;
                to = *snd_seq_port_info_get_addr(info);
                if (here == name) return true;
                similar = true;
            }
        }
        return similar;
    }
    ~LinuxPort() override
    {
        if (coder != nullptr) snd_midi_event_free(coder);
        if (seq != nullptr) snd_seq_close(seq);      // the port goes with it
    }
    bool taken() const noexcept { return only != nullptr && !only->mine(); }      // another program has our own port
    bool there() const noexcept { return seq != nullptr && port >= 0 && coder != nullptr; }
    // To everybody who is connected with the port, at once. False = the port is gone. A program that reads too slowly only
    // misses this one message: the port stays for the others.
    bool send(const std::uint8_t* d, int size) override
    {
        snd_seq_event_t event;
        snd_seq_ev_clear(&event);
        snd_midi_event_reset_encode(coder);
        if (snd_midi_event_encode(coder, d, size, &event) != size || event.type == SND_SEQ_EVENT_NONE) return true;      // no whole message
        snd_seq_ev_set_source(&event, static_cast<unsigned char>(port));
        snd_seq_ev_set_subs(&event);
        snd_seq_ev_set_direct(&event);
        const int error = snd_seq_event_output_direct(seq, &event);
        return error != -EBADF && error != -ENODEV;
    }
    std::unique_ptr<OnePerComputer> only;      // first: it is asked before the port is made, and goes after it
    snd_seq_t* seq = nullptr;
    snd_midi_event_t* coder = nullptr;
    int port = -1;
};
#endif

// Makes the port. Called on the thread of the hub. cable: another port to use instead of our own (only on Linux, else it is empty).
std::unique_ptr<Port> openUnixPort(const juce::String& cable, int& answer)
{
   #if JUCE_LINUX
    auto made = std::make_unique<LinuxPort>(cable);
    // not possible: this Linux has no ALSA sequencer
    answer = made->taken() ? usedElsewhere : made->there() ? works : made->seq != nullptr && cable.isNotEmpty() ? noCable : notPossible;
    return answer == works ? std::move(made) : nullptr;
   #else
    juce::ignoreUnused(cable);
    struct MacPort final : Port
    {
        bool send(const std::uint8_t* d, int size) override { out->sendMessageNow(juce::MidiMessage(d, size)); return true; }
        OnePerComputer only;
        std::unique_ptr<juce::MidiOutput> out;
    };
    auto made = std::make_unique<MacPort>();
    if (!made->only.mine()) { answer = usedElsewhere; return {}; }
    made->out = juce::MidiOutput::createNewDevice(portName());
    answer = made->out != nullptr ? works : failed;
    return answer == works ? std::move(made) : nullptr;
   #endif
}
}
