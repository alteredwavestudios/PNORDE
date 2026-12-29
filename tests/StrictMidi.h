// StrictMidi.h - test helper (v0.21.0): reads a MIDI file as strictly as a DAW does.
//
// WHY IT EXISTS
//   Until v0.20.0 a pressure message was written with one byte too many. The older tests did not notice: their
//   reader skipped what it did not understand. A DAW does not, it took the extra byte for a pause of 12.8 beats.
//   This one says what is wrong with the file, or gives the notes in quarter notes.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include <utility>

namespace StrictMidi
{
struct Note { double start = 0.0, end = 0.0; int note = 0, velocity = 0, channel = 0; };
struct Clip { std::string wrong; std::vector<Note> notes; double beats = 0.0; int numerator = 4, denominator = 4, controls = 0; };

inline Clip read(const std::vector<std::uint8_t>& f)
{
    Clip c;
    const auto bad = [&c](const std::string& why) { if (c.wrong.empty()) c.wrong = why; return c; };
    const auto u32 = [&f](size_t i) { return std::uint32_t(f[i]) << 24 | std::uint32_t(f[i + 1]) << 16 | std::uint32_t(f[i + 2]) << 8 | f[i + 3]; };
    if (f.size() < 26 || std::string(f.begin(), f.begin() + 4) != "MThd" || u32(4) != 6) return bad("no header");
    if (f[8] != 0 || f[9] != 0 || f[10] != 0 || f[11] != 1) return bad("not format 0 with one track");
    const int perBeat = f[12] << 8 | f[13];
    if (std::string(f.begin() + 14, f.begin() + 18) != "MTrk") return bad("no track");
    if (22 + size_t(u32(18)) != f.size()) return bad("the track says it is " + std::to_string(u32(18)) + " bytes long, it is " + std::to_string(f.size() - 22));
    size_t i = 22; std::uint32_t now = 0; bool ended = false;
    std::map<int, std::pair<std::uint32_t, int>> on;
    const auto number = [&]() { std::uint32_t v = 0; for (int n = 0; n < 4 && i < f.size(); ++n) { const auto b = f[i++]; v = v << 7 | (b & 127); if ((b & 128) == 0) return v; } c.wrong = "a length without an end"; return v; };
    while (i < f.size() && !ended)
    {
        now += number(); if (!c.wrong.empty()) return c;
        if (i >= f.size()) return bad("a time without an event");
        const int status = f[i++];
        if (status < 0x80) return bad("byte " + std::to_string(i - 1) + ": a data byte where a message should start");
        if (status == 0xFF)
        {
            if (i >= f.size()) return bad("half a meta event");
            const int kind = f[i++]; const auto size = number(); if (i + size > f.size()) return bad("a meta event runs over the end");
            if (kind == 0x58 && size == 4) { c.numerator = f[i]; c.denominator = 1 << f[i + 1]; }
            i += size; ended = kind == 0x2F; continue;
        }
        if (status >= 0xF0) return bad("a message that has no place in a clip");
        const int type = status & 0xF0, bytes = type == 0xC0 || type == 0xD0 ? 1 : 2;
        int data[2] { 0, 0 };
        for (int k = 0; k < bytes; ++k) { if (i >= f.size() || f[i] > 127) return bad("byte " + std::to_string(i) + ": a data byte is missing"); data[k] = f[i++]; }
        const int key = (status & 15) << 8 | data[0];
        if (type == 0x90 && data[1] > 0) { if (on.count(key)) return bad("note " + std::to_string(data[0]) + " starts twice"); on[key] = { now, data[1] }; }
        else if (type == 0x90 || type == 0x80)
        {
            const auto it = on.find(key); if (it == on.end()) return bad("note " + std::to_string(data[0]) + " ends without a start");
            if (now <= it->second.first) return bad("a note without a length");
            c.notes.push_back({ double(it->second.first) / perBeat, double(now) / perBeat, data[0], it->second.second, status & 15 }); on.erase(it);
        }
        else ++c.controls;
    }
    if (!ended) return bad("no end of track");
    if (i != f.size()) return bad("something after the end of the track");
    if (!on.empty()) return bad("a note never ends");
    c.beats = double(now) / perBeat;
    return c;
}
}
