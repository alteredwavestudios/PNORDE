// Helpers for the tests that listen to the real player: play(), a plain melody, a RATCHET lane, expect().
// USED BY: test_v2200_ratchet.cpp, test_v2300_colour.cpp (both include ComposerRig.h first).
#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <vector>
#include <initializer_list>
#include <iostream>
#include <memory>
using P = PolyrhythmMIDIProcessor;
namespace Q = PnordeRatchet;

// ---- the player ------------------------------------------------------------------------------------------------------
struct Sound { double at, end; int note, velocity, channel; };
struct Heard { std::vector<Sound> notes; int hanging = 0, doubled = 0; };
struct Key { double at; bool on; int note; };
// Plays from the top. block: how many samples at a time. keys: what somebody plays on a keyboard meanwhile.
static Heard play(P& p, FakePlayHead& head, double beats, int block = 480, double bpm = 120.0, const std::vector<Key>& keys = {})
{
    juce::AudioBuffer<float> audio(2, block); juce::MidiBuffer midi; Heard h; std::map<int, Sound> open;
    head.info.setBpm(bpm); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
    p.requestSequenceReset(); head.info.setIsPlaying(false); p.processBlock(audio, midi); midi.clear();
    const double sample = bpm / 60.0 / 48000.0; double at = 0.0;
    const auto take = [&](const juce::MidiBuffer& b, double from)
    {
        for (const auto meta : b)
        {
            const auto m = meta.getMessage(); if (!m.isNoteOnOrOff()) continue; const double t = from + meta.samplePosition * sample; const int id = m.getChannel() * 200 + m.getNoteNumber();
            const auto it = open.find(id);
            if (m.isNoteOn()) { if (it != open.end()) { ++h.doubled; it->second.end = t; h.notes.push_back(it->second); } open[id] = { t, 0.0, m.getNoteNumber(), m.getVelocity(), m.getChannel() }; }
            else if (it != open.end()) { it->second.end = t; h.notes.push_back(it->second); open.erase(it); }
        }
    };
    for (; at < beats - 1.0e-6; at += block * sample)
    {
        head.info.setIsPlaying(true); head.info.setPpqPosition(at); midi.clear();
        for (const auto& k : keys) if (k.at >= at - 1.0e-9 && k.at < at + block * sample - 1.0e-9) midi.addEvent(k.on ? juce::MidiMessage::noteOn(1, k.note, juce::uint8(90)) : juce::MidiMessage::noteOff(1, k.note), std::clamp(int((k.at - at) / sample), 0, block - 1));
        p.processBlock(audio, midi); take(midi, at);
    }
    head.info.setIsPlaying(false); midi.clear(); p.processBlock(audio, midi); take(midi, at);
    h.hanging = int(open.size());
    std::sort(h.notes.begin(), h.notes.end(), [](const auto& a, const auto& b) { return std::abs(a.at - b.at) > 1.0e-7 ? a.at < b.at : a.note < b.note; });
    return h;
}
// A plain melody: SEQ and all lanes in 1/16 (or 1/4), every step on, long notes.
static void plain(P& p, int seqDivision = 1, int gate = 100)
{
    for (int row = 0; row < 7; ++row) { p.setLaneLength(row, 16); p.setLaneDivision(row, seqDivision); p.setLaneTiming(row, 0); p.setLaneSwing(row, 50); p.setLaneRotation(row, 0); p.setLaneDirection(row, 0); p.setLaneStartStep(row, 0); }
    for (int i = 0; i < 128; ++i) { p.setStepEnabled(i, true); p.setPitchCellEnabled(i, true); p.setLaneValue(1, i, (i % 16) * 10 % 120); p.setLaneValue(2, i, 100); p.setLaneValue(3, i, gate); p.setLaneValue(4, i, 0); p.setLaneValue(5, i, 0); for (int r = 0; r < P::laneCount; ++r) p.setCellProbability(r, i, 100); }
    p.setScale(0); p.setKey(0);
}
static int ratchetLane(P& p, int division, int timing, std::initializer_list<int> values, Q::Setting s = {})
{
    int row = p.ratchetRow(); if (row < 0) row = p.addOptionalLane(int(PnordeLane::Type::noteRepeat));
    p.setLaneDivision(row, division); p.setLaneTiming(row, timing); p.setLaneSwing(row, 50); p.setLaneLength(row, int(values.size()));
    for (int i = 0; i < 128; ++i) p.setLaneValue(row, i, *(values.begin() + i % int(values.size())));
    s.on = true; p.setRatchet(s); return row;
}
static void expect(const Heard& h, const std::vector<double>& times, const juce::String& where, double within = 0.0012)
{
    CHECK(h.hanging == 0 && h.doubled == 0, where << ": " << h.hanging << " hanging, " << h.doubled << " struck twice");
    juce::String all; for (size_t i = 0; i < h.notes.size() && i < 24; ++i) all << juce::String(h.notes[i].at, 3) << " ";
    CHECK(h.notes.size() == times.size(), where << ": " << int(h.notes.size()) << " hits, " << int(times.size()) << " expected: " << all);
    for (size_t i = 0; i < std::min(times.size(), h.notes.size()); ++i) if (std::abs(h.notes[i].at - times[i]) > within) { CHECK(false, where << ": hit " << int(i) << " at " << h.notes[i].at << ", expected " << times[i] << ": " << all); break; }
}

// Random lanes: YOUR LINE (PnordeLaneLine.h) must show exactly the notes that the player plays.
// colour: with everything of v0.23.0, too: BEGINNING markers and RATCHET cells with wishes of their own.
static void lanesAgree(int seeds, bool colour)
{
    int notes = 0, rolled = 0, slid = 0; std::unique_ptr<Rig> rig;
    for (int seed = 0; seed < seeds; ++seed)
    {
        if (seed % 60 == 0) { rig.reset(); rig = std::make_unique<Rig>(); } auto& r = *rig; auto& p = r.p; juce::Random dice(seed * 6151 + 3);
        const auto of = [&](std::initializer_list<int> list) { return *(list.begin() + dice.nextInt(int(list.size()))); };
        const bool slides = seed % 4 == 1;
        for (int row = 0; row < 6; ++row) { const int length = of({ 1, 3, 4, 5, 7, 8, 12, 16, 16, 21, 32 }); p.setLaneLength(row, length); p.setLaneDivision(row, of({ 1, 1, 2, 2, 3 })); p.setLaneTiming(row, of({ 0, 0, 0, 1, 2 })); p.setLaneSwing(row, of({ 50, 50, 58, 66, 75 })); p.setLaneRotation(row, dice.nextInt(9) - 4); p.setLaneDirection(row, of({ 0, 0, 1, 2, 3 })); p.setLaneStartStep(row, dice.nextInt(length)); }
        for (int i = 0; i < 128; ++i)
        {
            p.setStepEnabled(i, dice.nextInt(3) != 0); p.setPitchCellEnabled(i, dice.nextInt(5) != 0); p.setLaneValue(1, i, 10 * (dice.nextInt(20) - 8)); p.setLaneValue(2, i, 1 + dice.nextInt(100)); p.setLaneValue(3, i, of({ 30, 60, 90, 100, 100 })); p.setLaneValue(4, i, dice.nextInt(3) - 1); p.setLaneValue(5, i, slides ? of({ 0, 40, 80 }) : 0);
            for (int row = 0; row < 6; ++row) p.setCellProbability(row, i, dice.nextInt(9) == 0 && seed % 4 == 3 ? 0 : 100);
        }
        if (colour) for (int row = 0; row < 6; ++row) if (dice.nextInt(3) > 0) p.setLaneBegin(row, dice.nextInt(p.getLaneLength(row)));
        for (int row = 1; row < 6; ++row) p.setCellProbability(row, PnordeRotation::sourceFrom(PnordePlayback::indexFrom(0, p.getLaneBegin(row), p.getLaneLength(row), p.getLaneDirection(row), p.getLaneStartStep(row), row), p.getLaneBegin(row), p.getLaneLength(row), p.getLaneRotation(row)), 100);
        p.setGlobalReverse(seed % 5 == 1); p.setGlobalClockIndex(of({ 1, 2, 2, 2, 3 })); p.setKey(dice.nextInt(12)); p.setScale(of({ 0, 1, 2, 5 }));
        const int row = ratchetLane(p, of({ 0, 1, 1, 2, 3, 4 }), of({ 0, 0, 1, 2 }), { of({ 0, 2, 3, 4, 8 }), of({ 0, 0, 3 }), of({ 0, 2, 5, 16 }), of({ 0, 6 }), of({ 0, 0, 1, 12 }) }, { true, dice.nextInt(4), dice.nextInt(5), dice.nextInt(4), false });
        p.setLaneSwing(row, of({ 50, 50, 50, 64 })); p.setLaneDirection(row, of({ 0, 0, 1, 2, 3 })); p.setLaneRotation(row, dice.nextInt(5) - 2); for (int i = 0; i < 128; ++i) p.setCellProbability(row, i, dice.nextInt(6) == 0 ? 0 : 100);
        p.clearRatchetCells(); p.setLaneBegin(row, 0);
        if (colour)
        {
            if (dice.nextInt(3) == 0) p.setLaneBegin(row, dice.nextInt(5)); if (dice.nextInt(4) == 0) { auto s = p.getRatchet(); s.open = true; p.setRatchet(s); }
            for (int i = 0; i < 5; ++i) if (dice.nextInt(4) > 0) p.setRatchetCell(i, { dice.nextInt(3) == 0, dice.nextInt(5), dice.nextInt(5), dice.nextInt(4), dice.nextInt(Q::pitchCount), dice.nextInt(3) == 0 ? 5 * (2 + dice.nextInt(19)) : 0, dice.nextInt(Q::partCount), dice.nextInt(3) == 0 ? dice.nextInt(65536) : 0 });
            for (int i = 0; i < 5; ++i) if (dice.nextInt(5) == 0) p.setLaneValue(row, i, 17 + dice.nextInt(112));
        }
        const auto line = r.editor->readLanes(); const double end = std::min(line.length, 24.0); const auto heard = play(p, r.head, end); const juce::String where = "lanes " + juce::String(seed) + ": ";
        CHECK(heard.hanging == 0 && heard.doubled == 0, where << heard.hanging << " hang, " << heard.doubled << " struck twice");
        std::vector<char> used(heard.notes.size(), 0); int lost = 0; juce::String first;
        for (const auto& n : line.notes)
        {
            if (n.start > end - 0.1) continue; ++notes; rolled += n.length < 0.12;  if (n.glides) ++slid;
            bool there = false; for (size_t i = 0; i < used.size() && !there; ++i) if (const auto& h = heard.notes[i]; !used[i] && std::abs(h.at - n.start) < 0.0025 && (h.note == n.note || n.glides) && std::abs(h.velocity - n.velocity) <= 1 && (slides || n.start + n.length > end - 0.05 || std::abs(h.end - n.start - n.length) < 0.0045)) { used[i] = 1; there = true; }
            if (!there && !(n.glides && slides) && ++lost == 1) { first << n.note << " at " << n.start << " for " << n.length << " v" << n.velocity << "; heard"; for (const auto& h : heard.notes) if (std::abs(h.at - n.start) < 0.3) first << " " << h.note << "@" << juce::String(h.at, 3) << "-" << juce::String(h.end, 3) << "v" << h.velocity; }
        }
        CHECK(lost == 0, where << lost << " notes of the lesson are not played. " << first);
        int more = 0; juce::String extra; for (size_t i = 0; i < used.size(); ++i) if (!used[i] && heard.notes[i].at < end - 0.1 && !std::any_of(line.notes.begin(), line.notes.end(), [&](const auto& n) { return n.glides && std::abs(n.start - heard.notes[i].at) < 0.0025; })) if (++more == 1) { const auto& h = heard.notes[i]; extra << h.note << " at " << h.at << " to " << h.end << " v" << h.velocity << "; shown"; for (const auto& n : line.notes) if (std::abs(n.start - h.at) < 0.7) extra << " " << n.note << "@" << juce::String(n.start, 4) << "-" << juce::String(n.start + n.length, 4) << "v" << n.velocity << (n.glides ? "g" : ""); extra << "; heard"; for (const auto& n : heard.notes) if (std::abs(n.at - h.at) < 0.7) extra << " " << n.note << "@" << juce::String(n.at, 4) << "-" << juce::String(n.end, 4); }
        if (more > 0) { extra << "; lanes"; for (int k : { 0, 1, 3, row }) extra << " [" << p.getLaneLength(k) << " div " << p.getLaneDivision(k) << " tim " << p.getLaneTiming(k) << " sw " << p.getLaneSwing(k) << " dir " << p.getLaneDirection(k) << "]"; const auto s = p.getRatchet(); extra << " hits " << s.hits << " loud " << s.loud << " speed " << s.speed << " clock " << p.getGlobalClockIndex() << " values"; for (int k = 0; k < 5; ++k) extra << " " << p.getLaneValue(row, k); extra << "; heard before"; for (const auto& n : heard.notes) if (n.at > heard.notes[0].at && std::abs(n.at - 12.0) < 1.6) extra << " " << n.note << "@" << juce::String(n.at, 5) << "-" << juce::String(n.end, 5); extra << "; shown before"; for (const auto& n : line.notes) if (std::abs(n.start - 12.0) < 1.6) extra << " " << n.note << "@" << juce::String(n.start, 7) << "-" << juce::String(n.start + n.length, 5); }
        CHECK(more == 0, where << more << " notes are played but not shown: " << extra);
        for (const auto& n : line.notes) if (n.written < -1.0e-6 || std::abs(n.written - n.start) > 1.6) { CHECK(false, where << "written at " << n.written << ", heard at " << n.start); break; }
    }
    CHECK(notes > 8000 && rolled > 1500, notes << " notes, " << rolled << " short ones"); std::cout << seeds << (colour ? " random lanes with markers and wishes, " : " random lanes, ") << notes << " notes: the lesson shows what the player plays\n";
}
