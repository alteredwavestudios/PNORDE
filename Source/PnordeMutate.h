// ============================================================================
// PnordeMutate.h - the MUTATE lane: other lanes slowly change, and come back (v0.25.0)
// ============================================================================
//
// WHAT IT DOES
//   Every cell of the MUTATE lane says how much the lanes you chose change when it begins:
//     0          nothing
//     1 to 100   so many percent of their cells get a new idea
//     RESTORE    everything is again as you wrote it
//   This file decides what "a new idea" is: a hit of SEQ moves to the cell beside it, a note of PITCH becomes another note
//   of your melody or its neighbour in the scale, a velocity gets a little louder, a chord is swapped with another one ...
//
// WHO USES IT
//   PluginProcessor.cpp     mutateStep() when a cell begins; heardValue(), heardGate(), heardCell() when something is played
//   PnordeMutateLane.inl    the lane in the window, and the marks in the lanes that are changed
//
// HOW IT WORKS
//   What you wrote is NEVER touched. Beside the lanes lies a second sheet with a place for every cell. `asWritten` there
//   means: play what the lane says. Anything else is played instead of it. RESTORE simply wipes the sheet.
//   The dice are not real dice: the same MUTATE cell of the same song always throws the same numbers. So a clip you drag
//   out changes exactly like the song does when you play it from the start. REROLL gives the song other dice (the seed).
//
// HOW TO CHANGE IT
//   how wild a kind of lane gets      the numbers in idea(), and changeGates() for SEQ
//   a new kind of lane                one more Kind, one more branch in idea(), one line in mutateKind() (PluginProcessor.cpp)
//
// BE CAREFUL
//   The audio thread uses it: no memory, no locks. The numbers of the cells, the bits of the lanes and the seed are saved in
//   songs. When idea() changes, songs that are not locked will change in another way than before.
//   Pure C++17, no JUCE.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

struct PnordeMutate final
{
    // ---- the cells of the MUTATE lane -------------------------------------------
    static constexpr int nothing = 0, most = 100, restore = 101;
    // A new lane: eight bars. The first one is what you wrote, then it moves away a little further every bar.
    static constexpr int usualAmount = 20, usualLength = 8, usualDivision = 5;      // division 5 = 4 beats

    // ---- which lanes change: one bit each ---------------------------------------
    // 0 to 20 are the lanes themselves (their row), 21 would be PROGRAM and is never used.
    static constexpr int chordTarget = 22, strumTarget = 23, targetCount = 24;
    static constexpr int allTargets = (1 << targetCount) - 1 - (1 << 21), usualTargets = 0b11;      // SEQ and PITCH

    // ---- the second sheet -------------------------------------------------------
    using Cell = std::int16_t;
    static constexpr Cell asWritten = std::numeric_limits<Cell>::min();
    // RATCHET: a number below 128 is the cell whose roll is played, rollOf + n = a new roll of n hits.
    static constexpr int rollOf = 1000;

    enum Kind
    {
        none = -1,      // cannot change (PROGRAM, MUTATE itself, a lane that is not there)
        gates,          // SEQ: on / off
        pitches,        // PITCH: tenths of a semitone
        amounts,        // 0 to 100: VELOCITY, GATE, SLIDE, PRESSURE, controllers
        places,         // PAN: 0 to 127
        octaves,        // OCTAVE: -4 to 4
        switches,       // SUSTAIN
        numbers,        // MIDI CHANNEL
        rolls,          // RATCHET: which roll
        others          // CHORD and STRUM: which cell is played instead
    };

    // ---- dice that always fall the same way -------------------------------------
    // (SplitMix64: a well known, tiny number mixer in the public domain.)
    struct Dice final
    {
        std::uint64_t state;
        Dice(std::uint32_t seed, int target, std::int64_t tick, int cell) noexcept
            : state(static_cast<std::uint64_t>(seed) * 0x9E3779B97F4A7C15ull ^ static_cast<std::uint64_t>(tick) * 0xD1B54A32D192ED03ull
                    ^ (static_cast<std::uint64_t>(target + 1) << 40) ^ static_cast<std::uint64_t>(cell + 1) * 0x8CB92BA72F3D8DD7ull) {}
        std::uint32_t next() noexcept
        {
            auto z = (state += 0x9E3779B97F4A7C15ull);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            return static_cast<std::uint32_t>((z ^ (z >> 31)) >> 32);
        }
        int below(int n) noexcept { return n < 2 ? 0 : static_cast<int>((static_cast<std::uint64_t>(next()) * static_cast<std::uint64_t>(n)) >> 32); }
        bool yes(int percent) noexcept { return below(100) < percent; }
    };

    // ---- the notes a scale has --------------------------------------------------
    // All heights a PITCH cell can sound like (tenths of a semitone, -120 to 120), from low to high.
    struct Heights final
    {
        std::array<std::int16_t, 241> tenths {};
        int count = 0;
        // sounds(t): the height a cell with the number t really plays in this scale, in semitones
        template <typename Sounds> void read(Sounds&& sounds) noexcept
        {
            count = 0;
            for (int t = -120; t <= 120; ++t)
            {
                const int h = std::max(-120, std::min(120, static_cast<int>(std::lround(sounds(t) * 10.0))));
                if (count == 0 || h > tenths[static_cast<std::size_t>(count - 1)]) tenths[static_cast<std::size_t>(count++)] = static_cast<std::int16_t>(h);
            }
        }
        // The neighbour in the scale. In a scale with many small steps it is about a whole tone away.
        int beside(int from, int direction) const noexcept
        {
            if (count < 2) return from;
            int nearest = 0;
            for (int i = 1; i < count; ++i)
                if (std::abs(tenths[static_cast<std::size_t>(i)] - from) < std::abs(tenths[static_cast<std::size_t>(nearest)] - from)) nearest = i;
            const int stride = std::max(1, (count - 1) / 12);        // seven notes in an octave: 1, twelve: 2
            int to = nearest + direction * stride;
            if (to < 0 || to >= count) to = nearest - direction * stride;
            return tenths[static_cast<std::size_t>(std::max(0, std::min(count - 1, to)))];
        }
    };

    // ---- one lane that changes --------------------------------------------------
    struct Lane final
    {
        int target = 0;
        Kind kind = none;
        int first = 0, end = 0;              // its cells: first, first + 1 ... end - 1
        int low = 0, high = 100;             // the smallest and the biggest number a cell may get
    };

    // A cell of the MUTATE lane begins: `amount` percent of the cells of this lane get a new idea.
    //   written(cell)     what you wrote (rolls and others: the number of the cell itself)
    //   may(cell)         false = leave this cell alone, and do not copy it (a PITCH cell that is OFF, a CHORD cell without notes)
    //   now(cell)         what is on the second sheet
    //   set(cell, value)  write it there
    template <typename Written, typename May, typename Now, typename Set>
    static void change(const Lane& lane, int amount, std::uint32_t seed, std::int64_t tick, const Heights& heights,
                       Written&& written, May&& may, Now&& now, Set&& set) noexcept
    {
        if (lane.kind == none || lane.end <= lane.first || amount <= 0) return;
        if (lane.kind == gates) { changeGates(lane, amount, seed, tick, written, now, set); return; }
        for (int cell = lane.first; cell < lane.end; ++cell)
        {
            if (!may(cell)) continue;
            Dice dice(seed, lane.target, tick, cell);
            if (!dice.yes(amount)) continue;
            const int own = written(cell), value = idea(lane, cell, own, dice, heights, written, may);
            set(cell, value == own ? asWritten : static_cast<Cell>(value));
        }
    }

private:
    // What a cell plays instead of what you wrote. The answer always starts from what you wrote, so it never drifts away.
    template <typename Written, typename May>
    static int idea(const Lane& lane, int cell, int own, Dice& dice, const Heights& heights, Written&& written, May&& may) noexcept
    {
        const int luck = dice.below(100);
        const auto another = [&]() noexcept -> int                    // the content of another cell of the same lane
        {
            const int cells = lane.end - lane.first;
            for (int tries = 0; cells > 1 && tries < 5; ++tries)
            {
                int other = lane.first + dice.below(cells - 1);
                if (other >= cell) ++other;
                if (may(other) && written(other) != own) return written(other);
            }
            return own;
        };
        const auto around = [&](int least, int more) noexcept         // a little more, or a little less
        {
            const int by = least + dice.below(more);
            int to = dice.yes(50) ? own + by : own - by;
            if (to < lane.low || to > lane.high) to = to < lane.low ? own + by : own - by;
            return std::max(lane.low, std::min(lane.high, to));
        };
        switch (lane.kind)
        {
            case pitches:
            {
                if (luck < 45) if (const int other = another(); other != own) return other;
                if (luck < 82) return heights.beside(own, dice.yes(50) ? 1 : -1);
                if (luck < 90) return own > 0 ? own - 120 : own + 120;                 // now and then an octave
                return own;
            }
            case amounts: if (luck < 45) if (const int other = another(); other != own) return other; return luck < 88 ? around(8, 18) : own;
            case places:  if (luck < 45) if (const int other = another(); other != own) return other; return luck < 88 ? around(10, 30) : own;
            case octaves: return luck < 35 ? another() : luck < 70 ? around(1, 1) : own;
            case rolls:
                if (luck < 62) return another();
                return luck < 80 ? rollOf + 2 + dice.below(2) : own;                   // a new, short roll
            case switches: case numbers: case others: return luck < 85 ? another() : own;
            default: return own;
        }
    }

    // SEQ. Most hits that change move to the cell beside them, some disappear and some are added. There are always about
    // as many as you wrote, and the first cell of every four changes less often, so the beat stays where it is.
    template <typename Written, typename Now, typename Set>
    static void changeGates(const Lane& lane, int amount, std::uint32_t seed, std::int64_t tick, Written&& written, Now&& now, Set&& set) noexcept
    {
        const auto heard = [&](int cell) noexcept { const auto n = now(cell); return (n == asWritten ? written(cell) : static_cast<int>(n)) != 0; };
        const auto put = [&](int cell, bool on) noexcept { set(cell, on == (written(cell) != 0) ? asWritten : static_cast<Cell>(on ? 1 : 0)); };
        const int cells = lane.end - lane.first;
        int hits = 0, wrote = 0;
        for (int cell = lane.first; cell < lane.end; ++cell) { hits += heard(cell) ? 1 : 0; wrote += written(cell) != 0 ? 1 : 0; }
        if (wrote == 0) return;                                        // an empty lane stays empty
        const int spare = std::max(1, wrote * 3 / 10), fewest = std::max(1, wrote - spare), mostHits = std::min(cells, wrote + spare);
        std::array<bool, 128> arrived {};                              // a hit that has just moved had its turn
        for (int cell = lane.first; cell < lane.end; ++cell)
        {
            if (arrived[static_cast<std::size_t>(cell & 127)]) continue;
            Dice dice(seed, lane.target, tick, cell);
            const bool strong = (cell - lane.first) % 4 == 0;
            if (!dice.yes(strong ? (amount + amount * amount / 100) / 2 : amount)) continue;
            if (heard(cell))
            {
                const int before = cell > lane.first ? cell - 1 : lane.end - 1, after = cell + 1 < lane.end ? cell + 1 : lane.first;
                const bool roomBefore = before != cell && !heard(before), roomAfter = after != cell && !heard(after);
                if (dice.yes(62) && (roomBefore || roomAfter))
                {
                    const int to = roomBefore && (!roomAfter || dice.yes(50)) ? before : after;
                    put(cell, false); put(to, true); arrived[static_cast<std::size_t>(to & 127)] = true;
                }
                else if (hits > fewest) { put(cell, false); --hits; }
            }
            else if (hits < wrote ? dice.yes(75) : hits < mostHits && dice.yes(30)) { put(cell, true); ++hits; }
        }
    }
};
