// ============================================================================
// PnordeSharedKeys.h - v0.24.1: two players on one key do not cut each other off
// ============================================================================
// WHAT IT DOES
//   Chords, melody or bass line, STRUM and your own keys can all play at once. Often two of them want the very same
//   key on the same MIDI channel: a bass line starts nearly every chord on its root, and the root is in the chord, too.
//   A synth knows only one key C2. When the short bass note ended, its "key up" also ended the C2 of the chord that
//   should have gone on: a hole until the next chord.
//   Now a key goes up when the LAST player lets go of it, like two hands on a piano. When a second player presses a key
//   that is down already, it goes up and down again at once: you hear the new note, and the synth never gets two
//   "key down" without a "key up" between them.
//
// WHO USES IT
//   PluginProcessor.cpp. `emit` tells it about every note PNORDE wants to send in this block of audio, and at the end of
//   the block (`finishBlock`) it says which of them go out. Audio thread only.
//
// HOW IT WORKS
//   1. add()     the players are asked one after another, not in the order of time. So everything is collected first.
//   2. settle()  goes through the block in the order of time and decides for every note: asItIs, leaveOut or upFirst.
//   3. check()   looks at every key that is still down: does one of its players really hold it? If a player forgot its
//                note, the key goes up now. So nothing can hang, whatever happens. This also ends every key after PANIC:
//                there are synths that do not listen to "all notes off" (CC 120 and 123), so nobody relies on it here.
//
// BE CAREFUL
//   No waiting and no memory from the system: audio thread. The list has its memory from prepare(). When a block has more
//   notes than fit (nobody plays that), they go out as they are.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

class PnordeSharedKeys
{
public:
    // 0 to 5 are the sources of PnordeTuningOutput::Router (BLOCK chords, STRUM, chords on their own clock, your keys, HEAR, a preview).
    enum Player { everyone = -1, line = 6, bassLane, tape };
    enum What : std::uint8_t { asItIs, leaveOut, upFirst };

    // v0.25.3: a DAW can prepare PNORDE again in the middle of a song (another sample rate, another audio device). The synth
    // still holds its keys then, so they stay in the list: check() ends every key that nobody holds any more.
    void prepare() { list.reserve(most); list.clear(); }
    bool anyDown() const noexcept { return anyHeld; }
    void newBlock() noexcept { list.clear(); full = false; }

    // `who` presses a key or lets go of it. channel 1 to 16.
    void add(int sample, int channel, int note, int who, bool on) noexcept { put({ sample, 0, keyOf(channel, note), static_cast<std::int8_t>(who), on ? press : release, asItIs }); }

    // Returns true when a note has to be left out or gets a "key up" before it.
    bool settle() noexcept
    {
        if (full) { held.fill(0); anyHeld = false; return false; }
        std::sort(list.begin(), list.end(), [](const Event& a, const Event& b) { return a.sample != b.sample ? a.sample < b.sample : a.order < b.order; });
        bool changes = false;
        for (auto& e : list)
        {
            auto& now = held[static_cast<size_t>(e.key)];
            const auto me = static_cast<std::uint16_t>(e.who < 0 ? 0xffff : 1 << e.who);
            if (e.kind == press) { if (now != 0) e.what = upFirst; now = static_cast<std::uint16_t>(now | me); anyHeld = true; }
            else { now = static_cast<std::uint16_t>(now & ~me); if (now != 0) e.what = leaveOut; }
            changes = changes || e.what != asItIs;
        }
        return changes;
    }
    // The n-th note of this block, in the order of time.
    What what(int n) const noexcept { return full || n >= static_cast<int>(list.size()) ? asItIs : list[static_cast<size_t>(n)].what; }

    // holds(player, channel, note): does this player really hold it? up(channel, note): this key has to go up now.
    template <typename Holds, typename Up>
    void check(Holds&& holds, Up&& up) noexcept
    {
        if (!anyHeld) return;
        anyHeld = false;
        for (int key = 128; key < static_cast<int>(held.size()); ++key)
        {
            auto& now = held[static_cast<size_t>(key)];
            if (now == 0) continue;
            for (int who = 0; who <= tape; ++who)
                if ((now >> who & 1) != 0 && !holds(who, key / 128, key % 128)) now = static_cast<std::uint16_t>(now & ~(1 << who));
            if (now == 0) up(key / 128, key % 128); else anyHeld = true;
        }
    }

private:
    static constexpr size_t most = 4096;
    enum Kind : std::uint8_t { press, release };
    struct Event { int sample = 0, order = 0, key = 0; std::int8_t who = 0; Kind kind = press; What what = asItIs; };
    static int keyOf(int channel, int note) noexcept { return std::clamp(channel, 1, 16) * 128 + std::clamp(note, 0, 127); }
    void put(Event e) noexcept
    {
        if (list.size() >= list.capacity()) { full = true; return; }
        e.order = static_cast<int>(list.size()); list.push_back(e);
    }
    std::vector<Event> list;
    std::array<std::uint16_t, 17 * 128> held {};      // one bit for every player that holds this key
    bool full = false, anyHeld = false;
};
