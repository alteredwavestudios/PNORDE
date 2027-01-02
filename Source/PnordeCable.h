// ============================================================================
// PnordeCable.h - the PNORDE MIDI CABLE: macros, notes and everything else through a MIDI port of our own
// ============================================================================
// WHAT IT DOES
//   PNORDE has a MIDI port of its own, "PNORDE MIDI CABLE". It is good for two things:
//     1. A knob of the DAW. A DAW maps knobs to MIDI ports, not to the MIDI of a plug-in (Ableton Live: Ctrl + M). A MACRO
//        lane that is switched to the cable goes there, and no longer to the synth.
//     2. The music itself: notes, pitch bend, aftertouch, controllers. You tick what goes through the cable. That goes only
//        there, the rest goes to the DAW as always. So nothing is played twice and nothing is lost.
//   It is an extra: nothing of it happens before you switch it on in the settings (the cog), once for this computer.
//
// WHO USES IT
//   PluginProcessor.cpp sends. PluginEditor.cpp has the switch, the ticks, the button in the MACRO lane, and LEARN.
//
// HOW IT WORKS
//   Hub     one for all PNORDEs of a DAW, and only while somebody needs it. It has one thread and one port. Every PNORDE has
//           a Line of its own in it.
//   Line    the audio thread puts messages in, the thread of the hub takes them out and sends them at the right moment.
//   Channel every PNORDE has one of its own: the next free one, or the one you choose. It is saved in the song, because your DAW
//           has linked its knobs to it. Its MACROS go out there, and so does what PNORDE plays on its usual channel. What has
//           another channel on purpose (MPE, a CHANNEL lane, the channel of the bass) keeps that.
//   LEARN   the hub sends only one controller, once up and down. Notes that sound are ended first. What all the PNORDEs want to send
//           meanwhile is kept, the newest value of each, and goes out at the end. Notes of that time are left out.
//   Port    the port itself. Windows: midicable/PnordeMidiCable.cpp, a small DLL beside PNORDE. Mac and Linux: the system can do
//           it. Or another cable such as loopMIDI, for an older Windows.
//
// BE CAREFUL
//   - send(), message() and letGo() run on the audio thread: no lock, no memory. Everything else is for the window or for the
//     thread of the hub.
//   - Every note that went out has to end, whatever happens: the port closes, a song goes, a queue is full. `down` keeps them.
//   - Only ONE port may be open on a PC (see the DLL). If another program has it, the hub asks again every few seconds.
//   - Tests must never open a real port: testPort is there for them.
// ============================================================================
#pragma once
#include <JuceHeader.h>
#include "PnordeLearn.h"
#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <memory>

namespace PnordeCable
{
constexpr int lines = 64, channels = 16;
inline const char* portName() noexcept { return "PNORDE MIDI CABLE"; }

// What became of the port. The numbers 0 to 3 are also those of the DLL.
enum Answer { works = 0, notPossible = 1, usedElsewhere = 2, failed = 3, opening = 4, noCable = 5, notThere = 6, switchedOff = 7 };
// What goes through it besides the MACRO lanes: bits, saved in the song. Never change the numbers.
enum Passes { notes = 1, bends = 2, pressure = 4, controllers = 8, everything = 15, emergency = 16 };

// Which of these is this message? emergency: "all notes off" and the like, it has to go everywhere.
inline int kindOf(const std::uint8_t* d, int size) noexcept
{
    const int kind = size > 0 ? d[0] & 0xf0 : 0;
    if (kind == 0x80 || kind == 0x90) return notes;
    if (kind == 0xe0) return bends;
    if (kind == 0xa0 || kind == 0xd0) return pressure;
    if (kind != 0xb0 || size < 2) return controllers;
    if (d[1] >= 120) return emergency;
    return d[1] == 6 || d[1] == 38 || (d[1] >= 96 && d[1] <= 101) ? bends : controllers;      // these say how far a bend goes
}

// The switch in the settings of this computer ("cableOn"), for all PNORDEs of this DAW. -1: nobody has read it yet.
// While it is off no port is opened, and the DLL is not even loaded. A MACRO lane on the cable keeps its place in the song and
// is silent. Notes and the rest go to the DAW.
inline std::atomic<int>& switchState() noexcept { static std::atomic<int> state { -1 }; return state; }
inline bool isOn() noexcept { return switchState().load(std::memory_order_relaxed) == 1; }

struct Port
{
    virtual ~Port() = default;
    virtual bool send(const std::uint8_t* data, int size) = 0;      // one short message, 2 or 3 bytes
};
using Maker = std::function<std::unique_ptr<Port>(int& answer)>;
inline Maker& testPort() { static Maker maker; return maker; }

// An ordinary MIDI output: one that the system makes for us, or a cable that is there already.
struct JucePort final : Port
{
    explicit JucePort(std::unique_ptr<juce::MidiOutput> o) : out(std::move(o)) {}
    bool send(const std::uint8_t* d, int size) override { out->sendMessageNow(juce::MidiMessage(d, size)); return true; }
    std::unique_ptr<juce::MidiOutput> out;
};
#if JUCE_WINDOWS
// The port of the small DLL. The DLL stays loaded until the DAW ends: Windows may still be busy in it.
struct WindowsPort final : Port
{
    struct Library
    {
        Library()
        {
            const auto file = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("PnordeMidiCable.dll");
            if (!file.existsAsFile() || !dll.open(file.getFullPathName())) return;
            open = reinterpret_cast<int (__cdecl*)()>(dll.getFunction("cableOpen"));
            say = reinterpret_cast<int (__cdecl*)(int, int, int)>(dll.getFunction("cableSend"));
            close = reinterpret_cast<void (__cdecl*)()>(dll.getFunction("cableClose"));
        }
        bool complete() const noexcept { return open != nullptr && say != nullptr && close != nullptr; }
        juce::DynamicLibrary dll;
        int (__cdecl* open)() = nullptr;
        int (__cdecl* say)(int, int, int) = nullptr;
        void (__cdecl* close)() = nullptr;
    };
    static Library& library() { static auto* l = new Library; return *l; }
    ~WindowsPort() override { library().close(); }
    bool send(const std::uint8_t* d, int size) override { return library().say(d[0], d[1], size > 2 ? d[2] : 0) != 0; }
};
#endif

#if !JUCE_WINDOWS
std::unique_ptr<Port> openUnixPort(const juce::String& cable, int& answer);      // Linux and Mac: PnordeCableUnix.h
#endif

// Opens the port. cable: the name of an ordinary MIDI output, or empty for our own port.
inline std::unique_ptr<Port> openPort(const juce::String& cable, int& answer)
{
    if (testPort()) return testPort()(answer);
   #if JUCE_LINUX
    return openUnixPort(cable, answer);       // both kinds: JUCE's list of ports may change in the thread of the window while this one reads it
   #else
    if (cable.isNotEmpty())
    {
        answer = noCable;
        for (const auto& d : juce::MidiOutput::getAvailableDevices())
            if (d.name == cable)
                if (auto out = juce::MidiOutput::openDevice(d.identifier)) { answer = works; return std::make_unique<JucePort>(std::move(out)); }
        return {};
    }
   #if JUCE_WINDOWS
    if (!WindowsPort::library().complete()) { answer = notThere; return {}; }
    answer = WindowsPort::library().open();
    return answer == works ? std::make_unique<WindowsPort>() : nullptr;
   #else
    return openUnixPort(cable, answer);
   #endif
   #endif
}

// One PNORDE in the hub.
class Line
{
public:
    // ---- audio thread ----
    // A MACRO: this controller has to have this value at dueMs (the clock of juce::Time::getMillisecondCounterHiRes).
    void send(int cc, int value, double dueMs) noexcept
    {
        const std::uint8_t d[3] { 0xb0, static_cast<std::uint8_t>(cc & 127), static_cast<std::uint8_t>(juce::jlimit(0, 127, value)) };
        put(d, 3, dueMs, 0);
    }
    // Any short message. to: the channel it goes to, 0 = the channel of this PNORDE. The channel inside the message only tells
    // which note is which, so that its end finds it again, even when the channels were changed in between.
    void message(const std::uint8_t* d, int bytes, double dueMs, int to) noexcept { if ((bytes == 2 || bytes == 3) && d[0] >= 0x80 && d[0] < 0xf0) put(d, bytes, dueMs, to); }
    // Every note of this PNORDE ends, after everything that waits.
    void letGo() noexcept { put(nullptr, 0, 0.0, 0); }
    // Is there a port to send to?
    bool isOpen() const noexcept { return open.load(std::memory_order_acquire); }

    // ---- window ----
    void setBusy(bool musicToo) noexcept { music.store(musicToo); }            // notes need a hub that looks more often
    int channel() const noexcept { return onChannel.load(std::memory_order_relaxed); }

private:
    friend class Hub;
    static constexpr unsigned size = 2048;
    struct Event { double due = 0.0; std::array<std::uint8_t, 3> data {}; std::uint8_t size = 0, to = 0; };
    void put(const std::uint8_t* d, int bytes, double due, int to) noexcept
    {
        const auto w = write.load(std::memory_order_relaxed), next = (w + 1) % size;
        if (next == read.load(std::memory_order_acquire)) { lost.store(true); return; }      // full: the hub ends all notes, so none of them hangs
        auto& e = events[w];
        e.due = due; e.size = static_cast<std::uint8_t>(bytes); e.to = static_cast<std::uint8_t>(juce::jlimit(0, 16, to));
        for (int i = 0; i < bytes; ++i) e.data[static_cast<size_t>(i)] = d[i];
        write.store(next, std::memory_order_release);
    }
    std::array<Event, size> events {};
    std::atomic<unsigned> read { 0 }, write { 0 };
    std::atomic<bool> used { false }, leaving { false }, lost { false }, open { false }, music { false };
    std::atomic<int> onChannel { 0 }, downCount { 0 };
    std::array<std::uint8_t, 16 * 128> down {};   // thread of the hub: the notes of this PNORDE that sound, and the channel each of them went to. 0 = silent
};

class Hub final : private juce::Thread
{
public:
    Hub() : juce::Thread("PNORDE MIDI CABLE") { startThread(); }
    ~Hub() override { signalThreadShouldExit(); notify(); stopThread(4000); }

    // The hub of this DAW. It is made for the first PNORDE that needs it (or whose window is opened while the switch is on, so that
    // the DAW finds the port before anything uses it), and goes with the last one.
    static std::shared_ptr<Hub> get()
    {
        static juce::CriticalSection lock;
        static std::weak_ptr<Hub> only;
        const juce::ScopedLock guard(lock);
        auto hub = only.lock();
        if (hub == nullptr) { hub = std::make_shared<Hub>(); only = hub; }
        return hub;
    }

    // ---- for the window and for opening a song ------------------------------------
    // wish: the channel this PNORDE had in the song, 0 = none yet. keep = you chose it yourself, so it is taken in any case.
    Line* join(int wish, bool keep)
    {
        const juce::ScopedLock guard(seats);
        for (auto& line : all)
        {
            if (line.used.load()) continue;
            line.read.store(line.write.load());
            line.leaving.store(false); line.lost.store(false); line.music.store(false);
            line.onChannel.store(keep && wish > 0 ? juce::jlimit(1, channels, wish) : freeChannel(wish));
            line.open.store(isOpen());
            line.used.store(true);
            return &line;
        }
        return nullptr;
    }
    // Notes that still sound are ended by the thread of the hub. Only then the place is free.
    void leave(Line* line)
    {
        if (line == nullptr) return;
        stopLearning(line);
        const juce::ScopedLock guard(seats), two(teaching);
        line->onChannel.store(0);
        if (line->downCount.load() > 0) { line->leaving.store(true); notify(); }
        else line->used.store(false);
    }
    void setChannel(Line* line, int channel)
    {
        if (line == nullptr || line->channel() == channel) return;
        stopLearning(line);
        const juce::ScopedLock guard(seats);
        line->onChannel.store(juce::jlimit(1, channels, channel));
    }
    // The channel this PNORDE would get by itself.
    int nextFree(Line* line)
    {
        const juce::ScopedLock guard(seats);
        const int now = line->onChannel.exchange(0), best = freeChannel(0);
        line->onChannel.store(now);
        return best;
    }
    // How many other PNORDEs are on this channel? For the menu.
    int othersOn(int channel, const Line* me) const
    {
        const juce::ScopedLock guard(seats);
        int n = 0;
        for (const auto& line : all) n += line.used.load() && &line != me && line.channel() == channel ? 1 : 0;
        return n;
    }

    int answer() const noexcept { return state.load(std::memory_order_acquire); }
    bool isOpen() const noexcept { return answer() == works; }
    // "" = our own port, else the name of another MIDI cable.
    void setCable(const juce::String& name)
    {
        const juce::ScopedLock guard(seats);
        if (cable == name) return;
        cable = name;
        openAgain.store(true);
        notify();
    }
    juce::String getCable() const { const juce::ScopedLock guard(seats); return cable; }

    // ---- LEARN --------------------------------------------------------------------
    // home: the value the knob goes back to when this controller was never sent before.
    void startLearning(const Line* line, int cc, int home)
    {
        if (line == nullptr || !isOn()) return;
        const juce::ScopedLock guard(teaching);
        finishLearning();
        learner = line; learnChannel = line->channel(); learnCC = cc & 127; learnHome = juce::jlimit(0, 127, home);
        learnNext = juce::Time::getMillisecondCounterHiRes(); learnSent = 0;
        learning.store(true); notify();
    }
    void stopLearning(const Line* line)
    {
        const juce::ScopedLock guard(teaching);
        if (learner == line) finishLearning();
    }
    bool isLearning(const Line* line) const { const juce::ScopedLock guard(teaching); return learner != nullptr && learner == line; }

private:
    // seats must be locked. The one it had, if nobody sits there; else the next free one. With more than 16 PNORDEs they share.
    int freeChannel(int wish) const
    {
        std::array<int, channels + 1> taken {};
        for (const auto& line : all) if (line.used.load()) ++taken[static_cast<size_t>(juce::jlimit(0, channels, line.channel()))];
        if (wish >= 1 && wish <= channels && taken[static_cast<size_t>(wish)] == 0) return wish;
        int best = 1;
        for (int c = 1; c <= channels; ++c) if (taken[static_cast<size_t>(c)] < taken[static_cast<size_t>(best)]) best = c;
        return best;
    }
    static size_t place(int channel, int number) noexcept { return static_cast<size_t>((juce::jlimit(1, 16, channel) - 1) * 128 + (number & 127)); }
    // teaching must be locked. What waited goes out with the next turn of run().
    void finishLearning()
    {
        if (learner == nullptr) return;
        const auto i = place(learnChannel, learnCC);
        if (waiting[i] < 0) waiting[i] = last[i] >= 0 ? last[i] : static_cast<short>(learnHome);
        learner = nullptr;
        learning.store(false); flush.store(true); notify();
    }

    // ---- only the thread of the hub, `teaching` locked ----------------------------
    void say(const std::uint8_t* d, int size)
    {
        if (port == nullptr || port->send(d, size)) return;
        port.reset(); become(failed);
        tryAgainAt = juce::Time::getMillisecondCounterHiRes() + 3000.0;
    }
    void sayCC(size_t i, int value)
    {
        const std::uint8_t d[3] { static_cast<std::uint8_t>(0xb0 | (i / 128)), static_cast<std::uint8_t>(i % 128), static_cast<std::uint8_t>(value) };
        say(d, 3);
    }
    void become(int answer)
    {
        state.store(answer, std::memory_order_release);
        for (auto& line : all) line.open.store(answer == works, std::memory_order_release);
    }
    // A note begins or ends. Two PNORDEs may hold the same key: it goes up with the last of them.
    // key: the channel and the note as PNORDE sees them. Its end goes to the channel where it began, whatever you have chosen since.
    void note(Line& line, size_t key, const std::uint8_t* d)
    {
        const bool on = (d[0] & 0xf0) == 0x90 && d[2] > 0;
        auto& went = line.down[key];
        const int channel = (d[0] & 15) + 1;
        if (went != 0 && (!on || went != channel))
        {
            const auto i = place(went, d[1]);
            const std::uint8_t end[3] { static_cast<std::uint8_t>(0x80 | (went - 1)), d[1], static_cast<std::uint8_t>(on ? 0 : d[2]) };
            went = 0; --line.downCount;
            if (--sounding[i] == 0) say(end, 3);
        }
        if (!on) return;                           // the end of a note that never went out is left out as well
        if (went == 0) { went = static_cast<std::uint8_t>(channel); ++line.downCount; ++sounding[place(channel, d[1])]; }
        say(d, 3);
    }
    void releaseNotes(Line& line)
    {
        for (size_t i = 0; line.downCount.load() > 0 && i < line.down.size(); ++i)
            if (line.down[i] != 0) { const std::uint8_t d[3] { 0x80, static_cast<std::uint8_t>(i % 128), 0 }; note(line, i, d); }
    }
    void releaseAll() { for (auto& line : all) releaseNotes(line); }
    // One message of a PNORDE. to: see Line::message.
    void pass(Line& line, std::array<std::uint8_t, 3> bytes, int size, int to)
    {
        const auto* d = bytes.data();
        const int kind = d[0] & 0xf0;
        const auto key = place((d[0] & 15) + 1, d[1]);
        if (to == 0) to = line.channel();
        if (to < 1) return;
        bytes[0] = static_cast<std::uint8_t>(kind | (to - 1));
        const bool value = kind == 0xb0 && d[1] < 120 && !PnordeLearn::inOrder(d[1]);      // a controller of which only the newest value counts
        const auto i = place((d[0] & 15) + 1, d[1]);
        if (holding || learner != nullptr)
        {   // LEARN: only its controller goes out. The notes were ended, so an "all notes off" is not needed either.
            if (value) waiting[i] = d[2];
            else if (kind == 0x80 || kind == 0x90) { if (!gate.holds(d, size) && (kind == 0x80 || d[2] == 0)) note(line, key, d); }
            else if (!(kind == 0xb0 && d[1] >= 120)) gate.holds(d, size);
            return;
        }
        if (kind == 0x80 || kind == 0x90) { if (!gate.busy() || !gate.holds(d, size)) note(line, key, d); return; }
        if (value) last[i] = d[2];
        say(d, size);
    }
    // The port: open it, or ask again later.
    void lookAfterPort(double now)
    {
        if (!isOn())
        {
            if (state.load() == switchedOff) return;
            { const juce::ScopedLock guard(teaching); releaseAll(); finishLearning(); become(switchedOff); }
            port.reset(); tryAgainAt = 0.0;
            return;
        }
        if (state.load() == switchedOff) { const juce::ScopedLock guard(teaching); become(opening); }
        if (openAgain.exchange(false)) { { const juce::ScopedLock guard(teaching); releaseAll(); become(opening); } port.reset(); tryAgainAt = 0.0; }
        if (port != nullptr || now < tryAgainAt) return;
        int result = failed;
        port = openPort(getCable(), result);
        // What this PC cannot do will not change while the DAW runs. Everything else may.
        tryAgainAt = now + (result == notPossible || result == notThere ? 1.0e12 : 5000.0);
        const juce::ScopedLock guard(teaching);
        become(port != nullptr ? works : result);
        if (port != nullptr) { for (size_t i = 0; i < last.size(); ++i) if (waiting[i] < 0) waiting[i] = last[i]; flush.store(true); }
    }
    // LEARN: the next value of the wiggle when it is due. After the last one it ends by itself.
    void learnNow(double now)
    {
        constexpr double every = 1000.0 * PnordeLearn::seconds / PnordeLearn::values;
        const juce::ScopedLock guard(teaching);
        if (learner == nullptr) return;
        if (!holding) { releaseAll(); holding = true; }
        gate.shut(learnChannel, learnCC);
        if (state.load() == opening || now < learnNext) return;      // a port that is only just opening: wait, or nobody would hear it
        if (learnSent >= PnordeLearn::values) { finishLearning(); return; }
        sayCC(place(learnChannel, learnCC), PnordeLearn::valueAt(learnSent++));
        learnNext = now + every;
    }
    // After LEARN, or when a port is new: everything that waited, the newest values.
    void sendWhatWaited()
    {
        if (!flush.exchange(false)) return;
        const juce::ScopedLock guard(teaching);
        if (learner != nullptr) return;            // somebody learns again already: it waits on
        holding = false;
        gate.open([this](const std::uint8_t* d, int size) { say(d, size); });
        for (size_t i = 0; i < waiting.size(); ++i)
            if (waiting[i] >= 0) { last[i] = waiting[i]; waiting[i] = -1; sayCC(i, last[i]); }
    }
    // Everything of one PNORDE that is due. True: it had something to say.
    bool listenTo(Line& line, double now)
    {
        bool busy = false;
        for (;;)
        {
            const juce::ScopedLock guard(teaching);
            if (!line.used.load(std::memory_order_acquire)) return busy;
            if (line.leaving.load()) { releaseNotes(line); line.leaving.store(false); line.used.store(false); return busy; }
            const auto r = line.read.load(std::memory_order_relaxed);
            if (r == line.write.load(std::memory_order_acquire)) break;
            const auto e = line.events[r];
            busy = true;
            if (e.due > now + 1.0 && e.due < now + 2000.0) break;      // later. (A clock that jumped must not hold everything up.)
            line.read.store((r + 1) % Line::size, std::memory_order_release);
            if (e.size == 0) releaseNotes(line); else pass(line, e.data, e.size, e.to);
        }
        if (line.lost.exchange(false)) { const juce::ScopedLock guard(teaching); releaseNotes(line); }
        return busy;
    }
    // The thread of the hub: the port, LEARN, and then what every PNORDE wants to send.
    void run() override
    {
        while (!threadShouldExit())
        {
            const double now = juce::Time::getMillisecondCounterHiRes();
            lookAfterPort(now);
            sendWhatWaited();
            learnNow(now);
            bool busy = learning.load(), music = false;
            for (auto& line : all)
                if (line.used.load(std::memory_order_acquire)) { busy = listenTo(line, now) || busy; music = music || line.music.load(); }
            wait(!isOn() ? 50 : music ? 1 : busy ? 2 : 10);      // the audio thread never has to wake this one
        }
        { const juce::ScopedLock guard(teaching); releaseAll(); }
        port.reset();
    }

    std::array<Line, lines> all {};
    juce::CriticalSection seats, teaching;    // both at once: seats first
    juce::String cable;
    std::unique_ptr<Port> port;               // only the thread of the hub
    double tryAgainAt = 0.0;
    std::atomic<int> state { opening };
    std::atomic<bool> openAgain { false }, learning { false }, flush { false };
    const Line* learner = nullptr;            // from here on: `teaching` must be locked
    int learnChannel = 1, learnCC = 0, learnHome = 0, learnSent = 0;
    double learnNext = 0.0;
    bool holding = false;                     // LEARN has begun, and what waited is not out yet
    PnordeLearn::Gate gate;
    std::array<int, 16 * 128> sounding {};
    std::array<short, 16 * 128> last { filled() }, waiting { filled() };
    static std::array<short, 16 * 128> filled() { std::array<short, 16 * 128> a {}; a.fill(-1); return a; }
};
}
