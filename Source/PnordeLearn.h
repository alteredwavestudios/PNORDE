// ============================================================================
// PnordeLearn.h - v0.23.0 the LEARN button of a MACRO lane
// ============================================================================
// WHAT IT DOES
//   A synth's MIDI LEARN listens for the next controller that moves. A click on LEARN sends a short wiggle on the number
//   of that lane: up, down, and back to where it was. Meanwhile PNORDE's other controllers hold still, so the synth cannot
//   learn a wrong one. Notes and pitch bend go on.
//
// WHO USES IT
//   PluginProcessor.cpp: everything PNORDE sends goes through emit(), and emit() asks holds() first.
//
// HOW IT WORKS
//   begin() starts it. Every audio block calls run(), which sends the values that are due. What the other controllers
//   wanted to send is kept, only the newest value of each, and goes out at the end. So nothing stays wrong.
//
// HOW TO CHANGE IT
//   seconds = how long, wiggles = how often it goes up and down.
//
// BE CAREFUL
//   Runs on the audio thread: no memory, no locks. Numbers that belong together in a fixed order (bank select, RPN) and
//   the emergency messages (120 and up) are never held back.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace PnordeLearn
{
constexpr double seconds = 0.9;
constexpr int wiggles = 2, values = 60;           // how many values are sent in that time

class Wiggle
{
public:
    Wiggle() noexcept { last.fill(-1); held.fill(-1); }
    bool active() const noexcept { return number >= 0; }

    // A message PNORDE wants to send. True = keep it back for now. pressure: channel pressure, else a controller.
    bool holds(int channel, int cc, int value, bool pressure) noexcept
    {
        if (!pressure && (cc >= 120 || cc < 0 || cc == 0 || cc == 6 || cc == 32 || cc == 38 || (cc >= 96 && cc <= 101))) return false;
        const auto i = place(channel, pressure ? pressureAt : cc);
        if (!active()) { last[i] = static_cast<short>(value); return false; }
        held[i] = static_cast<short>(value);
        return true;
    }

    // send(cc, value, sample) for controllers, press(channel, value) for pressure. home: where it goes back to if this
    // number was never sent.
    template <typename Send> void begin(int channel, int cc, int home, Send&& send) noexcept
    {
        if (active()) finish(0, send);
        number = cc; onChannel = std::clamp(channel, 1, 16); rest = home; sent = 0; samples = 0.0;
    }
    // Audio thread: the next few values, up and down, so that the DAW or the synth notices the controller.
    template <typename Send> void run(int block, double sampleRate, Send&& send) noexcept
    {
        if (!active()) return;
        const double each = seconds * std::max(1.0, sampleRate) / values;
        while (sent < values && sent * each < samples + block)
        {
            const double turn = std::fmod(static_cast<double>(sent) * wiggles / (values - 1), 1.0);
            const int value = sent == values - 1 ? 0 : static_cast<int>(std::lround(127.0 * (1.0 - std::abs(2.0 * turn - 1.0))));
            send(onChannel, number, value, static_cast<int>(sent * each - samples), false);
            ++sent;
        }
        samples += block;
        if (sent >= values) finish(block - 1, send);
    }
private:
    static constexpr int pressureAt = 120, places = 121;
    static std::size_t place(int channel, int cc) noexcept { return static_cast<std::size_t>((std::clamp(channel, 1, 16) - 1) * places + cc); }
    template <typename Send> void finish(int sample, Send&& send) noexcept
    {
        const auto own = place(onChannel, number);
        if (held[own] < 0) held[own] = last[own] >= 0 ? last[own] : static_cast<short>(std::clamp(rest, 0, 127));
        number = -1;                              // from here on nothing is held back
        for (int channel = 1; channel <= 16; ++channel)
            for (int cc = 0; cc < places; ++cc)
                if (auto& h = held[place(channel, cc)]; h >= 0)
                {
                    send(channel, cc, static_cast<int>(h), sample, cc == pressureAt);
                    last[place(channel, cc)] = h; h = -1;
                }
    }
    std::array<short, 16 * places> last {}, held {};
    int number = -1, onChannel = 1, rest = 0, sent = 0;
    double samples = 0.0;
};
}
