// ============================================================================
// PnordeMess.h - v0.23.0 the button FCK MY SH*T UP of the RHYTHM window
// ============================================================================
// WHAT IT DOES
//   Takes the finished lanes and breaks them on purpose, digital hardcore style:
//     stuck     short bits of the bar play again and again, like a sampler that hangs (every lane that runs with SEQ)
//     rolls     more than half of the hits become a burst in the RATCHET lane: up to 64 hits, getting faster, diving, with holes
//     jumps     OCTAVE leaps, PITCH grabs a note from somewhere else in the line, SLIDE tears notes together
//     motion    MACRO, MOD WHEEL, PAN, VIBRATO, AFTERTOUCH ... change their shape on every beat
//
// WHO USES IT
//   PnordeRhythmPanel.inl, update(): only when the button was pressed, and only lanes that are ticked.
//
// HOW IT WORKS
//   Everything comes from one number, `seed`. It is saved with the rhythm ("mess="), so BACK, UNDO and an old song bring
//   back exactly the same mess. The next press rolls a new number. RESET, or another STYLE, tidies up.
//
// BE CAREFUL
//   Every dice() call stands in a line of its own, and always happens, whatever the lane is: else a saved number
//   would mean something else. No JUCE; runs on the editor's thread only.
// ============================================================================
#pragma once
#include "PnordeRatchet.h"
#include "PnordeRhythm.h"

namespace PnordeMess
{
using namespace PnordeRhythm;
struct Stuck { int from = 0, size = 1, until = 0; };        // the steps [from, from + size) play again up to `until`

// Which bits hang. About one per bar.
inline std::vector<Stuck> stuckBits(int length, int barSteps, std::uint32_t seed)
{
    std::vector<Stuck> list;
    const int bar = std::clamp(barSteps, 4, maxSteps);
    Rng rng(mix(seed, 101u));
    for (int start = 0; start < length; start += bar)
    {
        const int size = 1 + rng.below(3), place = rng.below(std::max(1, bar / 2)), times = 3 + rng.below(3), skip = rng.below(5);
        if (skip == 0) continue;
        const int from = start + place + bar / 4;
        list.push_back({ from, size, std::min({ from + size * times, start + bar, length }) });
    }
    return list;
}
// The step that really plays at step i.
inline int sourceOf(const std::vector<Stuck>& list, int i) noexcept
{
    for (const auto& s : list) if (i >= s.from && i < s.until) return s.from + (i - s.from) % s.size;
    return i;
}

// One burst for the RATCHET lane.
inline PnordeRatchet::Own burst(Rng& rng, bool ratchet, int& hits)
{
    static constexpr int many[] { 3, 4, 6, 8, 8, 12, 16, 16, 24, 32, 48, 64 };
    const int pick = rng.below(12), loud = rng.below(5), speed = rng.below(4), pitch = rng.below(12), gate = rng.below(4), part = rng.below(7), holes = rng.below(3), where = rng.below(1 << 16);
    PnordeRatchet::Own o;
    hits = many[pick];
    if (!ratchet) { hits = std::min(8, hits); return o; }          // an older NOTE REPEAT has no settings per cell
    o.open = hits > PnordeRatchet::usualMost;
    o.loud = loud;                                                  // like the lane, even, build up, fade out, first loud
    o.speed = speed;                                                // like the lane, steady, faster, slower
    o.pitch = pitch < PnordeRatchet::pitchCount ? pitch : int(PnordeRatchet::sameNote);
    o.gate = gate == 0 ? 25 : gate == 1 ? 50 : 0;
    o.part = part == 1 ? int(PnordeRatchet::lastHalf) : part == 2 ? int(PnordeRatchet::firstHalf) : int(PnordeRatchet::wholeCell);
    if (holes == 0 && hits > 3) o.mutes = where & 0xfffe & ((1 << std::min(16, hits)) - 1) & 0x5b6c;       // the first hit always plays
    return PnordeRatchet::unpackOwn(PnordeRatchet::packOwn(o));
}

// lanes: what arrange() made; only the ticked ones (selected) change. rhythm: the picture, changed the same way.
inline void wreck(std::vector<PnordeRhythm::Lane>& lanes, PnordeRhythm::Result& rhythm, const PnordeRhythm::Options& options, std::uint32_t seed)
{
    if (lanes.empty() || seed == 0) return;
    const auto& seq = lanes.front();
    const auto bits = seq.selected ? stuckBits(rhythm.length, rhythm.barSteps, seed) : std::vector<Stuck> {};
    // 1. rolls: one list for the steps of SEQ, so that the picture and the lane agree
    std::array<int, maxSteps> hits {}; std::array<std::int64_t, maxSteps> own {};
    bool ratchet = false;
    for (const auto& l : lanes) ratchet = ratchet || (l.role == roleRepeat && l.ratchet);
    Rng rolls(mix(seed, 202u));
    for (int i = 0; i < maxSteps; ++i)
    {
        int n = 0;
        const float chance = rolls.unit();
        const auto wish = burst(rolls, ratchet, n);
        if (i >= rhythm.length || !rhythm.steps[static_cast<size_t>(i)].on || chance > 0.62f) continue;
        hits[static_cast<size_t>(i)] = n; own[static_cast<size_t>(i)] = PnordeRatchet::packOwn(wish);
    }
    // 2. the lanes
    for (auto& l : lanes)
    {
        Rng rng(mix(seed, 303u + static_cast<std::uint32_t>(l.row)));
        if (!l.selected) continue;
        const int steps = std::clamp(l.length, 1, maxSteps);
        const auto before = l.values;
        if (l.role == roleRepeat)
        {
            for (int i = 0; i < steps; ++i)
            {
                const int step = static_cast<int>(std::floor(i * l.stepBeats / rhythm.stepBeats + 1.0e-6)) % rhythm.length;
                const auto at = static_cast<size_t>(i), from = static_cast<size_t>(step);
                l.values[at] = hits[from];
                if (l.ratchet) l.rolls[at] = own[from];
            }
        }
        else if (l.role == rolePitch || l.role == roleOctave || l.role == roleSlide)
            for (int i = 0; i < steps; ++i)
            {
                const auto at = static_cast<size_t>(i);
                const float dice = rng.unit(); const int other = rng.below(steps), way = rng.below(6);
                if (l.role == rolePitch && i > 0 && dice < 0.30f) l.values[at] = before[static_cast<size_t>(other)];
                if (l.role == roleOctave) { static constexpr int leap[] { 1, 1, -1, 2, -1, -2 }; l.values[at] = std::clamp(i > 0 && dice < 0.34f ? leap[way] : before[at], l.low, l.high); }
                if (l.role == roleSlide) l.values[at] = dice < 0.28f ? 40 + 10 * way : 0;
            }
        else if (l.role == roleVelocity || l.role == roleLength)
            for (int i = 0; i < steps; ++i)
            {
                const auto at = static_cast<size_t>(i);
                const float dice = rng.unit(); const int size = rng.below(30);
                if (l.role == roleVelocity) l.values[at] = std::clamp(dice < 0.62f ? 100 - size / 4 : before[at], l.low, l.high);     // mostly far too loud
                else l.values[at] = std::clamp(dice < 0.60f ? 12 + size : dice < 0.74f ? 100 : before[at], l.low, l.high);             // chopped, now and then one that rings
            }
        else if (l.role != roleGate && l.role != roleSustain)
        {   // every beat another shape
            static constexpr int kinds[] { PnordeLaneShape::random, PnordeLaneShape::square, PnordeLaneShape::sawDown, PnordeLaneShape::wobble, PnordeLaneShape::sawUp, PnordeLaneShape::random };
            std::array<Values, 6> shapes; std::array<Values, 6> glides;
            for (int k = 0; k < 6; ++k)
            {
                const int speed = rng.below(5), turn = rng.below(4);
                const auto made = writeShape(options, l, PnordeLaneShape::clean({ kinds[k], speed, 100, turn * 25 }), 100);
                shapes[static_cast<size_t>(k)] = made.values; glides[static_cast<size_t>(k)] = made.second;
            }
            std::array<int, 64> choice {};
            for (auto& c : choice) c = rng.below(6);
            for (int i = 0; i < steps; ++i)
            {
                const auto at = static_cast<size_t>(i), k = static_cast<size_t>(choice[static_cast<size_t>(static_cast<int>(i * l.stepBeats) % 64)]);
                l.values[at] = shapes[k][at];
                if (l.hasSecond) l.second[at] = std::min(glides[k][at], 30);                                        // hard edges
            }
        }
    }
    // 3. stuck: the same bit again, in SEQ and in every lane that runs with it
    if (bits.empty()) return;
    for (auto& l : lanes)
    {
        if (!l.selected || l.length != seq.length || std::abs(l.stepBeats - rhythm.stepBeats) > 1.0e-6) continue;
        const auto was = l;
        for (int i = 0; i < std::min(l.length, maxSteps); ++i)
        {
            const auto at = static_cast<size_t>(i), from = static_cast<size_t>(sourceOf(bits, i));
            l.copyCell(at, was, from);
        }
    }
    const auto steps = rhythm.steps;
    rhythm.hits = 0;
    for (int i = 0; i < rhythm.length; ++i)
    {
        auto& hit = rhythm.steps[static_cast<size_t>(i)];
        const auto from = static_cast<size_t>(sourceOf(bits, i));
        hit = steps[from]; hit.repeat = std::min(16, hits[from]);
        rhythm.hits += hit.on ? 1 : 0;
    }
}
}
