// OldRatchets.h - test helper (v0.22.0): songs with the NOTE REPEAT lane of v0.9.0 - v0.21.0 must sound the same.
// An older PNORDE saves random songs (`--make folder count`); then it and the new one play them (`--hear folder file`)
// and write down every MIDI event with its sample. Both lists must be equal. Uses only what those versions have.
#pragma once
#include <fstream>
#include <random>
#include <array>
#include <cstdint>
#include <string>
static void makeOldSongs(const juce::File& folder, int count)
{
    folder.createDirectory();
    for (int n = 0; n < count; ++n)
    {
        std::mt19937 any(unsigned(n * 31 + 5)); const auto pick = [&](int low, int high) { return low + int(any() % unsigned(high - low + 1)); };
        PolyrhythmMIDIProcessor p; p.prepareToPlay(48000.0, 480);
        const int row = p.addOptionalLane(int(PnordeLane::Type::noteRepeat)); if (pick(0, 2) == 0) p.addOptionalLane(int(PnordeLane::Type::ccMacro));
        for (int r = 0; r < 9; ++r) { p.setLaneLength(r, pick(1, 20)); p.setLaneDivision(r, pick(0, 3)); p.setLaneTiming(r, pick(0, 3) ? 0 : pick(1, 2)); p.setLaneSwing(r, pick(0, 1) ? 50 : pick(50, 75)); p.setLaneDirection(r, pick(0, 3)); p.setLaneStartStep(r, pick(0, 3)); p.setLaneRotation(r, pick(-3, 3)); }
        for (int i = 0; i < 128; ++i) { p.setStepEnabled(i, pick(0, 3) > 0); p.setLaneValue(1, i, pick(0, 12) * 10); p.setLaneValue(2, i, pick(20, 100)); p.setLaneValue(3, i, pick(5, 100)); p.setLaneValue(4, i, pick(-1, 1)); p.setLaneValue(5, i, pick(0, 3) ? 0 : pick(20, 90)); p.setLaneValue(row, i, pick(0, 2) == 0 ? 0 : pick(1, 16)); p.setPitchCellEnabled(i, pick(0, 9) > 0); }
        if (n % 2) { p.setChordLaneShown(true); p.setChordPlayMode(n % 4 == 1 ? 0 : pick(0, 1)); if (n % 3 == 0) p.setStrumShown(true); std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> c {}; for (int i = 0; i < 16; ++i) { c.fill(-1); const int root = 48 + pick(0, 11); c[0] = root; c[1] = root + pick(3, 4); c[2] = root + 7; if (pick(0, 1)) c[3] = root + pick(9, 14); p.setChordNotes(i, c, c[3] >= 0 ? 4 : 3); } }
        p.setKeysThru(n % 7 == 6); p.setGlobalReverse(n % 11 == 3); p.setGlobalClockIndex(n % 5 == 4 ? pick(1, 3) : 2);
        juce::MemoryBlock song; p.getStateInformation(song); folder.getChildFile(juce::String(n).paddedLeft('0', 4) + ".song").replaceWithData(song.getData(), song.getSize());
    }
}
template <class Head> static void hearOldSongs(const juce::File& folder, const char* file)
{
    std::ofstream out(file); auto songs = folder.findChildFiles(juce::File::findFiles, false, "*.song"); songs.sort();
    for (int n = 0; n < songs.size(); ++n)
    {
        juce::MemoryBlock song; songs[n].loadFileAsData(song); const int block = n % 3 == 0 ? 64 : n % 3 == 1 ? 480 : 1024; Head head; PolyrhythmMIDIProcessor p; p.setPlayHead(&head); p.prepareToPlay(48000.0, block); p.setStateInformation(song.getData(), int(song.getSize()));
        juce::AudioBuffer<float> audio(2, block); juce::MidiBuffer midi; const double bpm = 90.0 + n % 5 * 21.0, sample = bpm / 60.0 / 48000.0; head.info.setBpm(bpm); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); int events = 0; std::uint64_t h = 1469598103934665603ull;
        std::string first; for (juce::int64 at = 0; at * sample < 24.0; at += block)
        {
            head.info.setIsPlaying(true); head.info.setPpqPosition(double(at) * sample); midi.clear();
            if (p.getKeysThru()) { const auto k = at / block; if (k % 90 == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 60 + int(k / 90 % 5), juce::uint8(90)), 0); if (k % 90 == 70) midi.addEvent(juce::MidiMessage::noteOff(1, 60 + int(k / 90 % 5)), 3); }
            p.processBlock(audio, midi); for (const auto meta : midi) { const auto m = meta.getMessage(); ++events; const auto text = std::to_string(at + meta.samplePosition) + ":" + m.getDescription().toStdString() + " "; for (char c : text) h = (h ^ std::uint64_t(std::uint8_t(c))) * 1099511628211ull; if (m.isNoteOn() && first.size() < 900) first += std::to_string(at + meta.samplePosition) + "/" + std::to_string(m.getNoteNumber()) + " "; }
        }
        out << songs[n].getFileName() << " " << events << " " << std::hex << h << std::dec << " " << first << "\n";
    }
}
