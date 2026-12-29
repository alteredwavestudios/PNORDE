// ============================================================================
// PnordeWildRolls.h - v0.24.1 wild rolls for the RATCHET lane (style DIGITAL HARDCORE)
// ============================================================================
// WHAT IT DOES
//   Fills an UNLOCKED ratchet lane with machine gun rolls: 8 to 128 hits in one step, another speed in almost every step,
//   and they switch on and off by themselves. They come in attacks of a few notes, with holes between them:
//     ladder    faster with every note: 12, 24, 48, 96 ...
//     dropDown  the other way round, often diving
//     stutter   one speed, chopped: on, off, on, on, off. And holes inside the step
//     tone      so fast that it becomes a tone, which dives or rises over several notes
//     pieces    only a part of each step rolls: the first half, the last half, the last quarter
//     chaos     every note something else
//   Some rolls get a CHANCE below 100 %, so every time around sounds a little different.
//
// WHO USES IT
//   PnordeRhythmPanel.inl, goWild(): only in the style DIGITAL HARDCORE, only after you said yes to the question, and only
//   while the RATCHET lane is ticked.
//
// HOW IT WORKS
//   fill() goes through the cells of the lane. A cell whose note is off gets no roll. All others get what the attack
//   that is going on wishes for. Everything comes from one number, `seed`: the same number gives the same rolls.
//
// HOW TO CHANGE IT
//   How fast: `speeds`. How long the holes between two attacks are: `quiet`. A new kind of attack goes to the end of Kind.
//
// BE CAREFUL
//   A song keeps only the seed next to the finished lane, so the order of the dice must stay as it is: eight of them for
//   every cell, whatever they are used for. No JUCE; runs on the editor's thread only.
// ============================================================================
#pragma once
#include "PnordeRatchet.h"
#include "PnordeRhythm.h"

namespace PnordeWildRolls
{
enum Kind { ladder = 0, dropDown, stutter, tone, pieces, chaos, kindCount };
constexpr int speeds[] { 8, 12, 16, 24, 32, 48, 64, 96, 128 };          // hits in one step
constexpr int speedCount = 9;

inline void fill(PnordeRhythm::Lane& lane, const PnordeRhythm::Result& rhythm, std::uint32_t seed)
{
    namespace Q = PnordeRatchet;
    using namespace PnordeRhythm;
    const int cells = std::clamp(lane.length, 1, maxSteps), seqSteps = std::max(1, rhythm.length);
    // The lane is a RATCHET, and unlocked. What else you chose for it (hits, loudness, speed) stays.
    auto setting = Q::unpack(lane.setting);
    setting.on = setting.open = true;
    lane.setting = Q::pack(setting); lane.ratchet = true;
    // Does a note begin in this cell? (A slower lane has several steps of SEQ in one cell.)
    const auto sounds = [&](int cell)
    {
        const int first = static_cast<int>(std::floor(cell * lane.stepBeats / rhythm.stepBeats + 1.0e-6));
        const int many = std::max(1, static_cast<int>(std::lround(lane.stepBeats / rhythm.stepBeats)));
        for (int k = 0; k < many; ++k) if (rhythm.steps[static_cast<size_t>((first + k) % seqSteps)].on) return true;
        return false;
    };
    Rng rng(mix(seed, 404u));
    int kind = chaos, left = 0, quiet = rng.below(2), speed = 4, way = 1, place = 0, firstNote = -1;
    int rolls = 0;
    for (int i = 0; i < cells; ++i)
    {
        const auto at = static_cast<size_t>(i);
        const int a = rng.below(kindCount), b = rng.below(4), c = rng.below(speedCount), d = rng.below(6), e = rng.below(7), f = rng.below(5), h = rng.below(100), k = rng.below(4);
        lane.values[at] = 0; lane.rolls[at] = 0; lane.chance[at] = 100; lane.rounds[at] = 0;
        if (!sounds(i)) continue;
        if (firstNote < 0) firstNote = i;
        if (left == 0 && quiet > 0) { --quiet; continue; }                      // a hole between two attacks
        if (left == 0)
        {   // a new attack
            kind = a; left = 2 + b + (kind == chaos ? 1 : 0); place = 0; way = 1 + (d & 1);
            speed = kind == ladder ? c % 4 : kind == dropDown ? 5 + c % 4 : kind == tone ? 6 + c % 3 : kind == stutter ? 2 + c % 5 : c;
        }
        --left;
        if (left == 0) quiet = k == 0 ? 0 : k == 3 ? 2 : 1;
        Q::Own own; own.open = true;
        int hits = speeds[std::clamp(speed, 0, speedCount - 1)];
        bool rolling = true;
        switch (kind)
        {
            case ladder:   own.loud = Q::buildUp + 1; own.speed = e < 3 ? Q::speedUp + 1 : 0; if (left == 0 && f < 3) own.pitch = Q::rise; speed += way; break;
            case dropDown: own.loud = f < 2 ? Q::fadeOut + 1 : 0; own.speed = e < 3 ? Q::slowDown + 1 : 0; if (f > 1) own.pitch = Q::dive; speed -= way; break;
            case stutter:
            {   // the holes inside a step: long ones, short ones, the second half, the middle. Bit 0 stays free: the first hit always plays
                static constexpr int holes[] { 0xf0f0, 0xcccc, 0xff00, 0x0ff0, 0, 0xaaa0, 0xf000 };
                rolling = place == 0 || h >= 38;
                own.mutes = holes[e]; own.gate = k == 0 ? 25 : k == 1 ? 50 : 0;
                break;
            }
            case tone:     own.gate = 50; own.pitch = place == 0 && left > 0 ? Q::sameNote : f < 2 ? Q::dive : f == 2 ? Q::rise : f == 3 ? Q::octaveJumps : Q::sameNote; break;
            case pieces:   own.part = k == 0 ? Q::firstHalf : k == 1 ? Q::lastQuarter : Q::lastHalf; hits = speeds[std::clamp(1 + (c + place) % 6, 0, speedCount - 1)]; if (f == 0) own.pitch = Q::climb; break;
            default:       hits = speeds[c]; own.pitch = e; own.speed = f < 3 ? f : 0; own.loud = d < 5 ? d % 4 : 0; if (k == 0) own.gate = 25; break;
        }
        ++place;
        if (!rolling) continue;
        lane.values[at] = hits; lane.rolls[at] = Q::packOwn(own);
        if (place > 1 && h >= 74) lane.chance[at] = 40 + 10 * (h % 5);          // now and then it does not come
        ++rolls;
    }
    if (rolls == 0 && firstNote >= 0)
    {   // very few notes: at least the first one rolls
        Q::Own own; own.open = true; own.pitch = Q::dive;
        lane.values[static_cast<size_t>(firstNote)] = 32; lane.rolls[static_cast<size_t>(firstNote)] = Q::packOwn(own); lane.chance[static_cast<size_t>(firstNote)] = 100;
    }
}
// The small rolls in the picture of the rhythm, so that it shows what plays.
inline void show(PnordeRhythm::Result& rhythm, const PnordeRhythm::Lane& lane)
{
    for (int i = 0; i < rhythm.length; ++i)
    {
        auto& hit = rhythm.steps[static_cast<size_t>(i)];
        const int cell = static_cast<int>(std::floor(i * rhythm.stepBeats / lane.stepBeats + 1.0e-6)) % std::max(1, lane.length);
        hit.repeat = hit.on ? std::min(16, lane.values[static_cast<size_t>(cell)]) : 0;
    }
}
}
