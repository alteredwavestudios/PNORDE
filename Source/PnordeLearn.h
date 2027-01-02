// ============================================================================
// PnordeLearn.h - v0.23.0 the LEARN button of a MACRO lane
// ============================================================================
// WHAT IT DOES
//   A synth's MIDI LEARN listens for the next controller that moves. One click on LEARN, and the number of that lane
//   wiggles ONCE, up and down, for half a second. For that moment everything else is silent: notes, bends, pressure and all
//   other controllers, also what comes in from your keyboard. So the synth cannot learn a wrong one. Then it ends by itself.
//   Another click wiggles again.
//
// WHO USES IT
//   PluginProcessor.cpp: everything PNORDE sends goes through emit(), and emit() asks Wiggle::holds() first. What is
//   left goes through a Gate on its way out. A second Gate is for the MIDI that PNORDE only passes on.
//
// HOW IT WORKS
//   Wiggle  begin() starts it. Every audio block calls run(), which sends the values that are due. What the other
//           controllers wanted to send is kept, only the newest value of each, and end() sends it. So nothing stays wrong.
//   Gate    shut() closes it for everything but one controller. Notes are left out, and their ends, too. A note that was
//           sounding before still gets its end, so nothing hangs. open() sends the newest bends and pressure.
//
// HOW TO CHANGE IT
//   seconds = how long the wiggle is, wiggles = how often it goes up and down in that time. The cable (PnordeCable.h) uses them, too.
//
// BE CAREFUL
//   Runs on the audio thread: no memory, no locks. Numbers that belong together in a fixed order (bank select, RPN, and
//   the change of a program) wait in that order. The emergency messages (120 and up) are never held back.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace PnordeLearn
{
constexpr double seconds = 0.5;
constexpr int wiggles = 1, values = 40;           // how many values are sent in that time
constexpr int stopIt = -2;                        // instead of the number of a lane: LEARN ends
// The value number `step` of the wiggle: from 0 up to 127 and back to 0.
inline int valueAt(int step) noexcept
{
    if (step >= values - 1) return 0;
    const double turn = std::fmod(static_cast<double>(step) * wiggles / (values - 1), 1.0);
    return static_cast<int>(std::lround(127.0 * (1.0 - std::abs(2.0 * turn - 1.0))));
}

// Numbers that only make sense one after the other.
constexpr bool inOrder(int cc) noexcept { return cc == 0 || cc == 6 || cc == 32 || cc == 38 || (cc >= 96 && cc <= 101); }

class Wiggle
{
public:
    Wiggle() noexcept { last.fill(-1); held.fill(-1); }
    bool active() const noexcept { return number >= 0; }
    bool over() const noexcept { return active() && sent >= values; }       // every value is out: call end()
    int controller() const noexcept { return number; }

    // A message PNORDE wants to send. True = keep it back for now. pressure: channel pressure, else a controller.
    bool holds(int channel, int cc, int value, bool pressure) noexcept
    {
        if (!pressure && (cc >= 120 || cc < 0 || inOrder(cc))) return false;
        const auto i = place(channel, pressure ? pressureAt : cc);
        if (!active()) { last[i] = static_cast<short>(value); return false; }
        held[i] = static_cast<short>(value);
        return true;
    }

    // home: where the number goes back to if it was never sent. Another lane is learning already? Then the others go on
    // waiting: a synth that still listens must not hear them in between.
    void begin(int channel, int cc, int home) noexcept
    {
        if (active()) goesHome();
        number = cc; onChannel = std::clamp(channel, 1, 16); rest = home; sent = 0; samples = 0.0;
    }
    // Audio thread: the next few values, up and down, so that the DAW or the synth notices the controller.
    // send(channel, cc, value, sample, pressure)
    template <typename Send> void run(int block, double sampleRate, Send&& send) noexcept
    {
        if (!active()) return;
        const double rate = std::max(1.0, sampleRate), each = seconds * rate / values;
        for (; sent < values && sent * each < samples + block; ++sent)
            send(onChannel, number, valueAt(sent), std::clamp(static_cast<int>(sent * each - samples), 0, std::max(0, block - 1)), false);
        samples += block;
    }
    // Everything that waited goes out, and the number goes back to where it was.
    template <typename Send> void end(Send&& send) noexcept
    {
        if (!active()) return;
        goesHome();
        number = -1;                              // from here on nothing is held back
        for (int channel = 1; channel <= 16; ++channel)
            for (int cc = 0; cc < places; ++cc)
                if (auto& h = held[place(channel, cc)]; h >= 0)
                {
                    send(channel, cc, static_cast<int>(h), 0, cc == pressureAt);
                    last[place(channel, cc)] = h; h = -1;
                }
    }
private:
    static constexpr int pressureAt = 120, places = 121;
    static std::size_t place(int channel, int cc) noexcept { return static_cast<std::size_t>((std::clamp(channel, 1, 16) - 1) * places + cc); }
    void goesHome() noexcept
    {
        const auto own = place(onChannel, number);
        if (held[own] < 0) held[own] = last[own] >= 0 ? last[own] : static_cast<short>(std::clamp(rest, 0, 127));
    }
    std::array<short, 16 * places> last {}, held {};
    int number = -1, onChannel = 1, rest = 0, sent = 0;
    double samples = 0.0;                         // since begin()
};

class Gate
{
public:
    Gate() noexcept { forget(); }
    // channel 1 to 16, cc: the only controller that may pass. cc -1: nothing may.
    void shut(int channel, int cc) noexcept { closed = true; openChannel = std::clamp(channel, 1, 16) - 1; openNumber = cc; }
    // Is there anything to do? If not, no message has to be looked at.
    bool busy() const noexcept { return closed || missing > 0; }

    // True = this message does not go out.
    bool holds(const std::uint8_t* d, int size) noexcept
    {
        if (size < 1 || d[0] < 0x80 || d[0] >= 0xf0) return false;
        const int kind = d[0] & 0xf0;
        const auto channel = static_cast<std::size_t>(d[0] & 0x0f);
        if (size < (kind == 0xc0 || kind == 0xd0 ? 2 : 3)) return false;
        const auto first = static_cast<std::size_t>(d[1] & 127);
        if (kind == 0x80 || kind == 0x90)
        {
            auto& out = leftOut[channel * 128 + first];
            const bool on = kind == 0x90 && d[2] > 0;
            if (on && closed) { if (!out) { out = true; ++missing; } return true; }
            const bool was = out;
            if (was) { out = false; --missing; }
            return was && !on;                    // the end of a note that never went out
        }
        if (!closed) return false;
        if (kind == 0xb0)
        {
            const int cc = static_cast<int>(first);
            if (cc >= 120 || (cc == openNumber && static_cast<int>(channel) == openChannel)) return false;
            if (!inOrder(cc)) { controllers[channel * 128 + first] = d[2]; return true; }
        }
        else if (kind == 0xa0) { keys[channel * 128 + first] = d[2]; return true; }
        else if (kind == 0xd0) { pressure[channel] = d[1]; return true; }
        else if (kind == 0xe0) { bends[channel] = static_cast<short>(d[1] | d[2] << 7); return true; }
        if (count >= line.size()) return false;
        line[count++] = { d[0], d[1], static_cast<std::uint8_t>(size > 2 ? d[2] : 0) };
        return true;
    }
    // send(bytes, how many): what waited, the newest value of everything.
    template <typename Send> void open(Send&& send) noexcept
    {
        if (!closed) return;
        closed = false;
        const auto say = [&](int kind, std::size_t channel, int a, int b = -1)
        {
            const std::uint8_t bytes[3] { static_cast<std::uint8_t>(kind | static_cast<int>(channel)), static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(std::max(0, b)) };
            send(bytes, b < 0 ? 2 : 3);
        };
        for (std::size_t i = 0; i < count; ++i) { const int kind = line[i][0] & 0xf0; send(line[i].data(), kind == 0xc0 ? 2 : 3); }
        for (std::size_t c = 0; c < 16; ++c)
        {
            for (std::size_t n = 0; n < 128; ++n) if (controllers[c * 128 + n] >= 0) say(0xb0, c, static_cast<int>(n), controllers[c * 128 + n]);
            if (bends[c] >= 0) say(0xe0, c, bends[c] & 127, bends[c] >> 7);
            if (pressure[c] >= 0) say(0xd0, c, pressure[c]);
            for (std::size_t n = 0; n < 128; ++n) if (keys[c * 128 + n] >= 0) say(0xa0, c, static_cast<int>(n), keys[c * 128 + n]);
        }
        forget();
    }
private:
    void forget() noexcept { controllers.fill(-1); keys.fill(-1); bends.fill(-1); pressure.fill(-1); count = 0; }
    std::array<short, 16 * 128> controllers {}, keys {};
    std::array<short, 16> bends {}, pressure {};
    std::array<std::array<std::uint8_t, 3>, 128> line {};      // what has to stay in order
    std::size_t count = 0;
    std::array<bool, 16 * 128> leftOut {};                     // notes that began while it was shut
    int missing = 0, openChannel = 0, openNumber = -1;
    bool closed = false;
};
}
