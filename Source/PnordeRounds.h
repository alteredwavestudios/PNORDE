// ============================================================================
// PnordeRounds.h - a cell that only plays every 2nd, 3rd, 4th ... time around (v0.25.0)
// ============================================================================
//
// WHAT IT DOES
//   A lane goes round and round. A cell can sit out some of those rounds: "only every 4th time", or, more freely,
//   "of every 4 rounds play in the 1st and the 3rd". That turns a short loop into a long one: a fill at the end of
//   every fourth bar, a note that is only there every other time.
//
// WHO USES IT
//   PluginProcessor.cpp     asks plays() for every cell, together with its chance
//   PnordeCellWindow.inl    the window of a cell (right-click): HOW OFTEN, and the little dots in the corner of such a cell
//   Whole (at the end)      all cells of a lane together: is SEQ silent now, and for how long? The window says so
//
// HOW IT WORKS
//   One number per cell. 0 = every time, that is how all cells begin and what every older song has. Otherwise
//   "how many rounds" (2 to 8) and one bit for each of them: does the cell play in that round?
//   Round 1 is the first one after play, after a restart of the lane, or after RESET.
//   A lane that sits out does what it does when its chance says no: SEQ plays nothing, the RATCHET lane does not
//   roll, and all others stay on the cell before. When every cell of a lane sits out from the start, it rests on the
//   cell it begins with. No player ever searches for "the next cell that plays", so nothing can hang, whatever is set.
//   And nothing can be silent for ever: every cell plays at least once in its own cycle, so SEQ rests for 7 rounds at most.
//
// HOW TO CHANGE IT
//   more than 8 rounds     `most` (the window draws one box for each of them)
//
// BE CAREFUL
//   The numbers are saved in songs. New kinds need new bits, the old ones must keep their meaning.
//   Pure C++17, no JUCE, nothing is allocated: the audio thread uses it.
// ============================================================================
#pragma once
#include "PnordePlayback.h"
#include <algorithm>
#include <cstdint>
#include <string>

namespace PnordeRounds
{
constexpr int most = 8;                                      // the longest cycle, in rounds
constexpr int everyTime = 0;

// How many rounds until it begins again. 1 = the cell always plays.
inline int cycle(int setting) noexcept { return setting <= 0 ? 1 : (setting >> 8) & 0xff; }
// One bit for every round, bit 0 = the first one.
inline int rounds(int setting) noexcept { return setting <= 0 ? 1 : setting & 0xff; }

// Put both together. A cell that would play in every round, or in none, is a normal one.
inline int make(int many, int which) noexcept
{
    many = std::max(1, std::min(most, many));
    const int all = (1 << many) - 1;
    which &= all;
    return many < 2 || which == 0 || which == all ? everyTime : (many << 8) | which;
}
// A number from a file: anything that is not a real setting means "every time".
inline int tidy(int setting) noexcept
{
    if (setting <= 0 || setting > 0xffff) return everyTime;
    const int many = (setting >> 8) & 0xff;
    return many < 2 || many > most ? everyTime : make(many, setting & 0xff);
}

// How many steps a lane needs for one round. There and back counts as one.
inline int stepsInRound(int begin, int length, int direction) noexcept
{
    const int n = std::max(1, std::min(128, length) - std::max(0, begin));
    return direction == PnordePlayback::pingPong && n > 1 ? 2 * (n - 1) : n;
}
// Which round is this? position: the step count of the lane after REVERSE (PnordeGlobalReverse::Phase::position).
inline std::int64_t roundAt(std::int64_t position, int stepsOfOne) noexcept
{
    const std::int64_t n = std::max(1, stepsOfOne);
    return position >= 0 ? position / n : -((-position + n - 1) / n);
}
// Its place in a cycle, 0 = the first round. Also right for rounds before the start (REVERSE).
inline int place(std::int64_t round, int many) noexcept
{
    const std::int64_t n = std::max(1, many), rest = round % n;
    return static_cast<int>(rest < 0 ? rest + n : rest);
}
// Does the cell play in this round?
inline bool plays(int setting, std::int64_t round) noexcept
{ return setting <= 0 || ((rounds(setting) >> place(round, cycle(setting))) & 1) != 0; }

// For the display: a number that fits every cycle at once (840 can be divided by 1 to 8).
constexpr int displayCycle = 840;

// "every 4th time", "in round 1 and 3 of 4".
inline std::string words(int setting)
{
    if (setting <= 0) return "every time";
    const int many = cycle(setting), which = rounds(setting);
    int count = 0, last = 0;
    for (int i = 0; i < many; ++i) if ((which >> i) & 1) { ++count; last = i; }
    if (count == 1 && last == many - 1) return "every " + std::to_string(many) + (many == 2 ? "nd" : many == 3 ? "rd" : "th") + " time";
    std::string list; int left = count;
    for (int i = 0; i < many; ++i)
        if ((which >> i) & 1) { if (!list.empty()) list += left == 1 ? " and " : ", "; list += std::to_string(i + 1); --left; }
    return "in round " + list + " of " + std::to_string(many);
}

// All cells of a lane together. add() every cell that could play (a step that is off can not), then ask.
struct Whole
{
    int together[most + 1] {};                               // for every cycle: the rounds in which at least one of its cells plays
    bool any = false, always = false;                        // is there a cell at all? Is there one that plays every time?
    void add(int setting) noexcept { any = true; if (setting <= 0) always = true; else together[cycle(setting)] |= rounds(setting); }
    bool playsIn(std::int64_t round) const noexcept
    {
        for (int many = 2; many <= most; ++many) if ((together[many] >> place(round, many)) & 1) return true;
        return always;
    }
    // In how many rounds does something play again? 0 = in this one, never more than most - 1. No cell at all: 0, too.
    int wait(std::int64_t round) const noexcept
    {
        for (int n = 0; n < most; ++n) if (!any || playsIn(round + n)) return n;
        return 0;
    }
    // After so many rounds everything begins again (1 to displayCycle).
    int period() const noexcept
    {
        int all = 1;
        for (int many = 2; many <= most; ++many)
        {
            if (together[many] == 0) continue;
            int step = all; while (all % many != 0) all += step;
        }
        return all;
    }
    // The rounds in which nothing plays: "round 1, 2 and 3 of 4", or "5 of 12 rounds". Empty: there are none.
    std::string silence() const
    {
        if (!any || always) return {};
        const int all = period(); int count = 0, left; std::string list;
        for (int i = 0; i < all; ++i) count += !playsIn(i);
        if (count == 0) return {};
        if (all > most) return std::to_string(count) + " of " + std::to_string(all) + " rounds";
        left = count;
        for (int i = 0; i < all; ++i) if (!playsIn(i)) { if (!list.empty()) list += left == 1 ? " and " : ", "; list += std::to_string(i + 1); --left; }
        return "round " + list + " of " + std::to_string(all);
    }
};
}
