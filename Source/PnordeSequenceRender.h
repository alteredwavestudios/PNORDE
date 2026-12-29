// ============================================================================
// PnordeSequenceRender.h - v0.9.9 DRAG SEQUENCE (pure C++17, no JUCE).
// ============================================================================
// WHAT IT DOES
// The processor plays a copy of itself ahead of time (every lane, from the
// start, for N bars + beats) and hands the raw MIDI it produced to this file,
// which turns it into a clean clip:
//   * PROGRAM CHANGES are dropped (they are for PNORDE, not for a clip), and
//     so are channel-mode messages (all notes off, reset ...).
//   * Every note still sounding at the end is ended there; a pedal that is
//     down is lifted and a bent channel is set back to centre, so the clip
//     loops cleanly.
//   * A note that would end on the tick it started gets one tick.
// The file is a Standard MIDI File, format 0, 960 ticks per quarter, with
// the tempo and time signature of the render and an end-of-track marker at
// the exact length (so the DAW clip is exactly N bars + beats long).
//
// WHO USES IT
//   DRAG in the header: renderSequence() in PluginProcessor.cpp plays, PluginEditor.cpp drags the file.
// BE CAREFUL
//   The clip must hold exactly what is heard. PnordeV2500EvolveTests compares both for many random songs.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <initializer_list>

namespace PnordeSequenceRender
{
constexpr int maxBars = 256;          // a render never runs away (256 bars of 32 beats at most)
constexpr int maxBeats = 31;
constexpr int ticksPerQuarter = 960;

// One MIDI message the copy produced, at `beat` quarter notes from the start.
struct Event { double beat = 0.0; std::uint8_t data[3] { 0, 0, 0 }; int size = 0; };

// Quarter notes in `bars` bars + `beats` beats of numerator / denominator.
inline double lengthInQuarters(int bars, int beats, int numerator, int denominator) noexcept
{
    numerator = std::clamp(numerator, 1, 32);
    if (denominator != 1 && denominator != 2 && denominator != 4 && denominator != 8 && denominator != 16 && denominator != 32) denominator = 4;
    bars = std::clamp(bars, 0, maxBars);
    beats = std::clamp(beats, 0, maxBeats);
    return (static_cast<double>(bars) * numerator + beats) * 4.0 / denominator;
}

// True for what belongs in a clip: notes, poly / channel pressure, CCs that
// are not channel-mode messages, and pitch bend. No program changes, SysEx,
// clock or meta.
inline bool keep(const Event& e) noexcept
{
    if (e.size < 2 || e.size > 3) return false;
    const int type = e.data[0] & 0xF0;
    switch (type)
    {
        case 0x80: case 0x90: case 0xA0: case 0xE0: return e.size == 3;
        case 0xD0: return e.size >= 2;
        case 0xB0: return e.size == 3 && e.data[1] < 120;   // 120..127 = channel mode (all notes off, reset ...)
        default: return false;                               // 0xC0 program change, 0xF0 system
    }
}

// Clean a raw render: keep() filter, events after the end dropped, notes /
// pedal / bends closed at `lengthBeats`. Order is kept (the processor's own).
// v0.13.0: `moved` = the controller EXPRESS also moves (0 = none); it ends at its resting value, or a
// clip that ends quietly would leave your synth quiet.
inline std::vector<Event> finish(const std::vector<Event>& raw, double lengthBeats, int moved = 0, int resting = 0)
{
    std::vector<Event> out;
    out.reserve(raw.size() + 64);
    std::array<std::array<int, 128>, 16> sounding {};      // note-on count per channel / key
    std::array<bool, 16> pedal {}, bent {}, pressed {}, away {};
    const double end = std::max(0.0, lengthBeats);
    for (const auto& e : raw)
    {
        if (!keep(e) || !(e.beat >= 0.0) || e.beat >= end - 1.0e-9) continue;
        const int type = e.data[0] & 0xF0, ch = e.data[0] & 0x0F;
        const int key = e.data[1] & 0x7F;
        if (type == 0x90 && e.data[2] > 0) ++sounding[static_cast<size_t>(ch)][static_cast<size_t>(key)];
        else if (type == 0x80 || type == 0x90)
        {
            auto& n = sounding[static_cast<size_t>(ch)][static_cast<size_t>(key)];
            if (n <= 0) continue;                             // an off for a note that began before the clip
            --n;
        }
        else if (type == 0xB0 && key == 64) pedal[static_cast<size_t>(ch)] = e.data[2] >= 64;
        else if (type == 0xB0 && moved > 0 && key == moved) away[static_cast<size_t>(ch)] = e.data[2] != resting;
        else if (type == 0xE0) bent[static_cast<size_t>(ch)] = !(e.data[1] == 0 && e.data[2] == 64);
        else if (type == 0xD0) pressed[static_cast<size_t>(ch)] = (e.data[1] & 0x7F) != 0;
        out.push_back(e);
    }
    for (int ch = 0; ch < 16; ++ch)
    {
        for (int key = 0; key < 128; ++key)
            for (int n = sounding[static_cast<size_t>(ch)][static_cast<size_t>(key)]; n > 0; --n)
            {
                Event off; off.beat = end; off.size = 3;
                off.data[0] = static_cast<std::uint8_t>(0x80 | ch); off.data[1] = static_cast<std::uint8_t>(key); off.data[2] = 64;
                out.push_back(off);
            }
        const auto control = [&](std::uint8_t status, std::uint8_t a, std::uint8_t b, int size)
        {
            Event c; c.beat = end; c.size = size;
            c.data[0] = static_cast<std::uint8_t>(status | ch); c.data[1] = a; c.data[2] = b;
            out.push_back(c);
        };
        if (pedal[static_cast<size_t>(ch)]) control(0xB0, 64, 0, 3);
        if (bent[static_cast<size_t>(ch)]) control(0xE0, 0, 64, 3);
        if (pressed[static_cast<size_t>(ch)]) control(0xD0, 0, 0, 2);
        if (away[static_cast<size_t>(ch)]) control(0xB0, static_cast<std::uint8_t>(moved), static_cast<std::uint8_t>(resting), 3);
    }
    return out;
}

inline void varLen(std::vector<std::uint8_t>& b, std::uint32_t v)
{
    std::uint8_t buf[5]; int n = 0;
    buf[n++] = static_cast<std::uint8_t>(v & 0x7F);
    while ((v >>= 7) != 0) buf[n++] = static_cast<std::uint8_t>((v & 0x7F) | 0x80);
    while (n > 0) b.push_back(buf[--n]);
}

// A finished event list -> Standard MIDI File bytes.
inline std::vector<std::uint8_t> writeFile(const std::vector<Event>& events, double bpm, double lengthBeats,
                                           int numerator, int denominator, const std::string& name)
{
    const auto tick = [](double beats) { return static_cast<std::uint32_t>(std::max(0.0, std::round(beats * ticksPerQuarter))); };
    const std::uint32_t endTick = tick(lengthBeats);
    struct Ev { std::uint32_t tick; std::uint8_t d[3]; int size; };
    std::vector<Ev> ev;
    ev.reserve(events.size());
    std::array<std::array<std::uint32_t, 128>, 16> onAt {};
    for (auto& row : onAt) row.fill(UINT32_MAX);
    for (const auto& e : events)
    {
        Ev x { std::min(tick(e.beat), endTick), { e.data[0], e.data[1], e.data[2] }, e.size };
        const int type = e.data[0] & 0xF0, ch = e.data[0] & 0x0F, key = e.data[1] & 0x7F;
        if (type == 0x90 && e.data[2] > 0) onAt[static_cast<size_t>(ch)][static_cast<size_t>(key)] = x.tick;
        else if (type == 0x80 || type == 0x90)
        {   // a note never ends on the tick it began (it would vanish in the DAW)
            auto& began = onAt[static_cast<size_t>(ch)][static_cast<size_t>(key)];
            if (began != UINT32_MAX && x.tick <= began) x.tick = std::min(began + 1, std::max(endTick, began + 1));
            began = UINT32_MAX;
        }
        ev.push_back(x);
    }
    std::stable_sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.tick < b.tick; });
    std::vector<std::uint8_t> track;
    const auto put = [](std::vector<std::uint8_t>& to, std::initializer_list<int> list) { for (int v : list) to.push_back(static_cast<std::uint8_t>(v)); };
    const std::string title = name.substr(0, 64);
    put(track, { 0, 0xFF, 0x03 }); varLen(track, static_cast<std::uint32_t>(title.size()));
    track.insert(track.end(), title.begin(), title.end());
    const auto us = static_cast<std::uint32_t>(std::lround(60000000.0 / std::clamp(std::isfinite(bpm) ? bpm : 120.0, 20.0, 999.0)));
    put(track, { 0, 0xFF, 0x51, 0x03 });
    for (int s = 16; s >= 0; s -= 8) track.push_back(static_cast<std::uint8_t>(us >> s));
    int power = 2;
    for (int d = std::max(1, denominator), p = 0; d >= 1; d >>= 1, ++p) power = p;
    numerator = std::clamp(numerator, 1, 32);
    put(track, { 0, 0xFF, 0x58, 0x04, numerator, power, power >= 3 ? 36 : 24, 8 });
    std::uint32_t last = 0;
    for (const auto& e : ev)
    {
        varLen(track, e.tick - last);
        last = e.tick;
        for (int i = 0; i < e.size; ++i) track.push_back(e.d[i]);
    }
    varLen(track, endTick > last ? endTick - last : 0);   // end of track = the exact clip length
    put(track, { 0xFF, 0x2F, 0x00 });
    std::vector<std::uint8_t> file { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1 };
    file.push_back(static_cast<std::uint8_t>(ticksPerQuarter >> 8));
    file.push_back(static_cast<std::uint8_t>(ticksPerQuarter & 0xFF));
    for (char c : std::string("MTrk")) file.push_back(static_cast<std::uint8_t>(c));
    const auto size = static_cast<std::uint32_t>(track.size());
    for (int s = 24; s >= 0; s -= 8) file.push_back(static_cast<std::uint8_t>(size >> s));
    file.insert(file.end(), track.begin(), track.end());
    return file;
}

// "8 bars", "1 bar + 3 beats", "2 beats"
inline std::string describe(int bars, int beats)
{
    std::string s;
    if (bars > 0) s = std::to_string(bars) + (bars == 1 ? " bar" : " bars");
    if (beats > 0) s += (s.empty() ? "" : " + ") + std::to_string(beats) + (beats == 1 ? " beat" : " beats");
    return s.empty() ? std::string("nothing") : s;
}
} // namespace PnordeSequenceRender
