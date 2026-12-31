// v0.25.0 EVOLVE: cells that play every Nth time, steps that come early or late, mutes, the MUTATE lane, a sequence
// that follows your keys, and clips that hold exactly what you hear.
//   --only a … (see main), --pictures <folder>, --processor yes (everything painted as on Linux)
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <atomic>
#include <chrono>
#include <set>
#include <thread>
using Editor = PolyrhythmMIDIEditor;
using P = PolyrhythmMIDIProcessor;
namespace N = PnordeRounds;
constexpr int rollType = int(PnordeLane::Type::noteRepeat);

namespace
{
juce::MemoryBlock songOf(P& p) { juce::MemoryBlock m; p.writeSong(m); return m; }
std::unique_ptr<juce::XmlElement> xmlOf(const juce::MemoryBlock& m) { return juce::AudioProcessor::getXmlFromBinary(m.getData(), int(m.getSize())); }
bool open(P& p, const juce::MemoryBlock& m) { return p.loadValidatedState(m.getData(), int(m.getSize())); }
void forget() { PolyrhythmMIDIEditor::settingsFileForTests.deleteFile(); PnordeAccess::set({}); }

// An empty PNORDE that is easy to follow: 1/16 steps, all steps off, C3 (60), GATE 50, no chords.
void plain(P& p)
{
    for (int row = 0; row < 7; ++row) { p.clearLane(row); p.setLaneBegin(row, 0); p.setLaneLength(row, 16); p.setLaneStartStep(row, 0); p.setLaneRotation(row, 0); p.setLaneDirection(row, 0); p.setLaneDivision(row, 1); p.setLaneTiming(row, 0); p.setLaneSwing(row, 50); }
    p.setChordLaneShown(false); p.setPlayEnabled(true);
}
struct Event { double beat; juce::int64 sample; int size; std::array<int, 3> data; bool operator==(const Event& o) const { return sample == o.sample && size == o.size && data == o.data; } };
struct Note { double at, end; int key, velocity, channel; };
// Plays a PNORDE from the top. sizes: how long the audio blocks are, one after the other.
struct Player
{
    P& p; FakePlayHead head; double sampleRate = 48000.0, bpm = 120.0; juce::int64 done = 0; std::vector<Event> heard; juce::MidiBuffer midi; juce::AudioBuffer<float> audio { 2, 8192 };
    explicit Player(P& processor, double tempo = 120.0, double rate = 48000.0) : p(processor), sampleRate(rate), bpm(tempo) { p.setPlayHead(&head); p.prepareToPlay(rate, 8192); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); head.info.setBpm(bpm); }
    ~Player() { p.setPlayHead(nullptr); }
    double beatOf(juce::int64 sample) const { return double(sample) * bpm / 60.0 / sampleRate; }
    // Your keyboard: a key goes down at this beat, and up again. samples: the DAW may be a sample too early or too late.
    struct Press { juce::int64 sample; int note; bool down; };
    std::vector<Press> keys;
    void key(double beat, int note, double until, int samples = 0) { const auto at = [&](double b) { return juce::int64(std::llround(b * 60.0 / bpm * sampleRate)) + samples; }; keys.push_back({ at(beat), note, true }); keys.push_back({ at(until), note, false }); }
    void touch(int note, bool down) { midi.addEvent(down ? juce::MidiMessage::noteOn(1, note, juce::uint8(90)) : juce::MidiMessage::noteOff(1, note), 0); }      // in the very next block, whether it plays or not
    void block(int n, bool playing = true)
    {
        if (playing) for (const auto& k : keys) if (k.sample >= done && k.sample < done + n) midi.addEvent(k.down ? juce::MidiMessage::noteOn(1, k.note, juce::uint8(90)) : juce::MidiMessage::noteOff(1, k.note), int(k.sample - done));
        head.info.setIsPlaying(playing); head.info.setPpqPosition(beatOf(done)); audio.setSize(2, n, false, false, true); p.processBlock(audio, midi);
        for (const auto m : midi) { const auto msg = m.getMessage(); Event e { beatOf(done + m.samplePosition), done + m.samplePosition, msg.getRawDataSize(), {} }; for (int i = 0; i < juce::jmin(3, e.size); ++i) e.data[size_t(i)] = msg.getRawData()[i]; heard.push_back(e); }
        midi.clear(); if (playing) done += n;
    }
    void play(double beats, std::initializer_list<int> sizes = { 480 })
    {
        const auto total = done + juce::int64(std::ceil(beats * 60.0 / bpm * sampleRate)); size_t i = 0;
        while (done < total) { const int n = int(juce::jmin(juce::int64(sizes.begin()[i % sizes.size()]), total - done)); ++i; block(n); }
    }
    void stop() { block(480, false); }
    void again() { stop(); done = 0; heard.clear(); }
    std::vector<Note> notes() const
    {
        std::vector<Note> out; std::map<std::pair<int, int>, size_t> down;
        for (const auto& e : heard)
        {
            const int kind = e.data[0] & 0xf0, channel = (e.data[0] & 15) + 1; if (e.size != 3 || (kind != 0x90 && kind != 0x80)) continue;
            const auto key = std::make_pair(channel, e.data[1]);
            if (kind == 0x90 && e.data[2] > 0) { CHECK(down.count(key) == 0, "key " << e.data[1] << " is struck twice at " << e.beat); down[key] = out.size(); out.push_back({ e.beat, -1.0, e.data[1], e.data[2], channel }); }
            else if (const auto it = down.find(key); it != down.end()) { out[it->second].end = e.beat; down.erase(it); }
        }
        return out;
    }
    std::vector<double> starts() const { std::vector<double> t; for (const auto& n : notes()) t.push_back(n.at); return t; }
    int hanging() const { int n = 0; for (const auto& x : notes()) n += x.end < 0.0; return n; }
};
// Which 1/16 steps have a note. Every note must be right on its step.
std::set<int> stepsOf(const std::vector<Note>& notes, double step = 0.25)
{ std::set<int> s; for (const auto& n : notes) { const int k = int(std::lround(n.at / step)); CHECK(std::abs(n.at - k * step) < 1.0e-4, "on its step: " << n.at); s.insert(k); } return s; }
std::string text(const std::set<int>& s) { std::string t; for (int v : s) t += std::to_string(v) + " "; return t; }
void same(const std::vector<Event>& a, const std::vector<Event>& b, const juce::String& what)
{
    if (a == b) return; size_t i = 0; while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;
    const auto show = [](const std::vector<Event>& l, size_t k) { return k < l.size() ? std::to_string(l[k].beat) + ":" + std::to_string(l[k].data[0]) + "/" + std::to_string(l[k].data[1]) + "/" + std::to_string(l[k].data[2]) : std::string("nothing"); };
    CHECK(false, what << ": " << a.size() << " and " << b.size() << " events, first different one: " << i << " " << show(a, i) << " | " << show(b, i));
}
}

// a: every Nth time
static void theRounds()
{
    // the numbers
    CHECK(N::make(4, 8) == ((4 << 8) | 8) && N::cycle(N::make(4, 8)) == 4 && N::rounds(N::make(4, 8)) == 8, "a number and its bits"); CHECK(N::make(1, 1) == 0 && N::make(4, 0) == 0 && N::make(4, 15) == 0 && N::make(4, 31) == 0, "all or none = every time");
    for (int v = -3; v < 70000; ++v) { const int t = N::tidy(v); CHECK(t == 0 || (N::tidy(t) == t && N::cycle(t) == ((v >> 8) & 0xff) && N::cycle(t) >= 2 && N::cycle(t) <= 8 && N::rounds(t) > 0 && N::rounds(t) < (1 << N::cycle(t)) - 1), "tidy " << v); CHECK(t <= PnordeLimits::cellRounds.highest, "the list of limits knows it"); }
    CHECK(N::words(0) == "every time" && N::words(N::make(2, 2)) == "every 2nd time" && N::words(N::make(3, 4)) == "every 3rd time" && N::words(N::make(4, 8)) == "every 4th time" && N::words(N::make(4, 5)) == "in round 1 and 3 of 4" && N::words(N::make(5, 11)) == "in round 1, 2 and 4 of 5" && N::words(N::make(2, 1)) == "in round 1 of 2", N::words(N::make(4, 5)));
    for (int n = 1; n < 20; ++n) for (int t = -60; t < 60; ++t) CHECK(N::roundAt(t, n) == std::int64_t(std::floor(double(t) / n)), "round");
    CHECK(N::stepsInRound(0, 16, 0) == 16 && N::stepsInRound(4, 16, 1) == 12 && N::stepsInRound(0, 16, 2) == 30 && N::stepsInRound(0, 1, 2) == 1 && N::stepsInRound(0, 2, 2) == 2, "one round");
    // SEQ: every cell and every setting plays when it should
    for (int setting : { N::make(4, 8), N::make(4, 5), N::make(2, 1), N::make(3, 4), N::make(8, 0x81), N::make(7, 1), 0 }) for (int length : { 4, 3, 1, 5 })
    {
        P p; plain(p); p.setLaneLength(0, length); for (int i = 0; i < length; ++i) p.setStepEnabled(i, true); const int cell = length - 1; p.setCellRounds(0, cell, setting); Player play(p); play.play(length * 4.0); std::set<int> want;
        for (int t = 0; t < length * 16; ++t) if (t % length != cell || setting == 0 || ((N::rounds(setting) >> ((t / length) % N::cycle(setting))) & 1)) want.insert(t);
        CHECK(stepsOf(play.notes()) == want, "length " << length << ", " << N::words(setting) << ": " << text(stepsOf(play.notes())) << "| " << text(want));
    }
    // its chance is asked, too: 0 % never plays, whatever round it is
    { P p; plain(p); p.setLaneLength(0, 4); p.setStepEnabled(0, true); p.setCellRounds(0, 0, N::make(2, 1)); p.setCellProbability(0, 0, 0); Player play(p); play.play(8.0); CHECK(play.notes().empty(), "0 %"); }
    // the other lanes stay on the cell before
    for (int row : { 1, 2, 3, 4, 5 })
    {
        P p; plain(p); for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, true); p.setLaneValue(3, i, 40); } p.setLaneLength(row, 4); const int low = row == 1 ? 0 : row == 4 ? 0 : row == 5 ? 0 : 40, high = row == 1 ? 70 : row == 4 ? 1 : row == 5 ? 100 : 90; for (int i = 0; i < 16; ++i) p.setLaneValue(row, i, i == 2 ? high : low);
        const auto show = [&](const Note& n) { return row == 1 || row == 4 ? double(n.key) : row == 2 ? double(n.velocity) : n.end - n.at; }; Player before(p); before.play(16.0); const auto all = before.notes(); before.again(); p.setCellRounds(row, 2, N::make(4, 8)); before.play(16.0); const auto some = before.notes(); before.stop();
        CHECK(all.size() == 64 && some.size() == 64, "notes " << all.size() << " " << some.size()); if (all.size() != 64 || some.size() != 64 || row == 5) continue;
        for (int t = 0; t < 64; ++t) { const bool turn = t % 4 == 2 && (t / 4) % 4 != 3; CHECK(turn ? std::abs(show(some[size_t(t)]) - show(all[size_t(t - 1)])) < 1.0e-3 : std::abs(show(some[size_t(t)]) - show(all[size_t(t)])) < 1.0e-3, "row " << row << " step " << t << ": " << show(some[size_t(t)])); }
        CHECK(std::abs(show(all[2]) - show(all[1])) > 0.01, "row " << row << ": the cell does something");
    }
    // a RATCHET cell does not roll in the other rounds
    {
        P p; plain(p); const int row = p.addOptionalLane(rollType); p.setRatchet({ true, 0, 0, 0, false, false }); p.setLaneLength(row, 4); p.setLaneDivision(row, 1); for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, true); p.setLaneValue(row, i, i == 1 ? 4 : 0); } p.setCellRounds(row, 1, N::make(3, 2)); Player play(p); play.play(12.0);
        std::map<int, int> n; for (const auto& x : play.notes()) ++n[int(std::floor(x.at * 4.0 + 1.0e-4))]; for (int t = 0; t < 48; ++t) CHECK(n[t] == (t % 4 == 1 && (t / 4) % 3 == 1 ? 4 : 1), "step " << t << ": " << n[t]);
    }
    // directions, a beginning marker, a start marker, a turned lane, another speed
    for (int direction : { 0, 1, 2 }) for (int begin : { 0, 2 }) for (int turn : { 0, 1 })
    {
        P p; plain(p); p.setLaneLength(0, 6); p.setLaneBegin(0, begin); p.setLaneStartStep(0, begin + 1); p.setLaneDirection(0, direction); p.setLaneRotation(0, turn); for (int i = 0; i < 6; ++i) p.setStepEnabled(i, true); const int cells = 6 - begin, round = direction == 2 ? 2 * (cells - 1) : cells; p.setCellRounds(0, 3, N::make(2, 2)); Player play(p); play.play(round * 4 * 0.25);
        const auto s = stepsOf(play.notes()); int first = 0, second = 0; for (int t = 0; t < round * 4; ++t) ((t / round) % 2 == 0 ? first : second) += int(s.count(t)); CHECK(second == round * 2 && first == (round - (direction == 2 && cells > 2 ? 1 : 1)) * 2 || (direction == 2 && first < second && second == round * 2), "direction " << direction << " begin " << begin << " turned " << turn << ": " << first << " " << second << " " << text(s));
    }
    // a restart of the lane is round 1 again
    {
        P p; plain(p); p.setLaneLength(0, 4); p.setStepEnabled(0, true); p.setCellRounds(0, 0, N::make(4, 1)); Player play(p); play.play(3.0); CHECK(play.starts().size() == 1, "round 1 of 4"); p.requestLaneReset(0); play.play(3.0); const auto t = play.starts(); CHECK(t.size() == 2 && std::abs(t[1] - 3.0) < 0.03, "RESET: round 1 again, " << (t.size() > 1 ? t[1] : -1.0));
    }
    // the PROGRAM lane only changes in its round
    {
        P p; plain(p); p.setProgramLaneEnabled(true); p.setProgramLaneLength(2); p.setProgramLaneDivision(3); for (int i = 0; i < 128; ++i) p.setProgramLaneValue(i, 0); p.setProgramLaneValue(0, 2); p.setCellRounds(P::laneCount, 0, N::make(2, 2)); Player play(p); std::vector<int> asked;
        for (int k = 0; k < 8; ++k) { p.pendingSequencedProgram.store(0); play.play(1.0); asked.push_back(p.pendingSequencedProgram.load() != 0); } CHECK((asked == std::vector<int> { 0, 0, 1, 0, 0, 0, 1, 0 } || asked == std::vector<int> { 0, 0, 0, 1, 0, 0, 0, 1 }), "PROGRAM: " << asked[0] << asked[1] << asked[2] << asked[3] << asked[4] << asked[5] << asked[6] << asked[7]);
    }
    // the display knows which round it is
    { P p; plain(p); p.setLaneLength(0, 4); CHECK(p.getRoundNow(0) < 0, "nothing plays"); Player play(p); play.play(0.5); CHECK(p.getRoundNow(0) == 0, "round 1: " << p.getRoundNow(0)); play.play(1.0); CHECK(p.getRoundNow(0) == 1, "round 2: " << p.getRoundNow(0)); play.play(4.0); CHECK(p.getRoundNow(0) == 5, "round 6: " << p.getRoundNow(0)); play.stop(); CHECK(p.getRoundNow(0) < 0, "stopped"); }
}

// b: a step early or late
namespace { void chords(P& p, int mode, int division = 3); }
static void theNudge()
{
    const auto expected = [](int step, int percent) { return step * 0.25 + 0.25 * percent / 100.0; };
    // exactly where it should be, whatever the size of the blocks
    for (int percent : { -45, -20, -1, 1, 13, 45 }) for (const auto& sizes : { std::initializer_list<int> { 480 }, { 64 }, { 7, 1000, 33 }, { 4096 }, { 6000 } })
    {
        P p; plain(p); for (int i = 0; i < 16; ++i) p.setStepEnabled(i, i % 4 == 0 || i == 5); p.setStepNudge(4, percent); p.setStepNudge(5, percent); Player play(p); play.play(8.0, sizes); const auto t = play.starts(); std::vector<double> want; for (int k = 0; k < 32; ++k) if (k % 16 % 4 == 0 || k % 16 == 5) want.push_back(k % 16 == 4 || k % 16 == 5 ? expected(k, percent) : k * 0.25);
        CHECK(t.size() == want.size(), percent << " %: " << t.size() << " notes"); for (size_t i = 0; i < t.size() && i < want.size(); ++i) CHECK(t[i] >= want[i] - 1.0e-9 && t[i] < want[i] + 2.0e-4, percent << " %: note " << i << " at " << t[i] << " instead of " << want[i]);
        play.stop(); CHECK(play.hanging() == 0, "nothing hangs");
    }
    // the first step, pulled back: not before the song begins, and early in every later round
    {
        P p; plain(p); p.setLaneLength(0, 4); p.setStepEnabled(0, true); p.setStepNudge(0, -40); Player play(p); play.play(4.0); const auto t = play.starts(); const std::vector<double> want { 0.0, 0.9, 1.9, 2.9, 3.9 }; CHECK(t.size() == 5, "five notes: " << t.size()); for (size_t i = 0; i < t.size() && i < 5; ++i) CHECK(std::abs(t[i] - want[i]) < 1.0e-4, "note " << i << " at " << t[i]);
    }
    // it plays what its place in the pattern says, not what is there at the moment it sounds
    for (int percent : { -40, 40 })
    {
        P p; plain(p); for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, true); p.setLaneValue(1, i, i * 10); p.setLaneValue(2, i, 20 + i * 5); p.setStepNudge(i, i % 3 == 1 ? percent : i % 3 == 2 ? -percent : 0); } Player play(p); play.play(4.0); const auto a = play.notes(); p.setScale(0);
        for (int i = 0; i < 16; ++i) p.setStepNudge(i, 0); play.again(); play.play(4.0); const auto b = play.notes(); CHECK(a.size() == b.size() && a.size() == 16, "16 notes: " << a.size() << " " << b.size()); for (size_t i = 0; i < a.size() && i < b.size(); ++i) CHECK(a[i].velocity == b[i].velocity, "step " << i << " plays its own velocity: " << a[i].velocity << " " << b[i].velocity);
    }
    // its length: until GATE of the way to the next step, wherever that one is; two notes never overlap
    for (int gate : { 50, 100 })
    {
        P p; plain(p); for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, true); p.setLaneValue(3, i, gate); } p.setStepNudge(3, 40); p.setStepNudge(8, -40); Player play(p); play.play(4.0); play.stop(); const auto n = play.notes(); CHECK(n.size() == 16, "16"); for (size_t i = 0; i + 1 < n.size(); ++i) CHECK(n[i].end > n[i].at && n[i].end <= n[i + 1].at + 1.0e-9, "note " << i << " ends " << n[i].end << " before " << n[i + 1].at);
        if (n.size() == 16) for (const auto& [i, span] : std::map<int, double> { { 2, 0.35 }, { 3, 0.15 }, { 7, 0.15 }, { 8, 0.35 }, { 10, 0.25 } }) CHECK(std::abs((n[size_t(i)].end - n[size_t(i)].at) - span * gate / 100.0) < 2.0e-3, "GATE " << gate << ", note " << i << " is " << n[size_t(i)].end - n[size_t(i)].at << " long, not " << span * gate / 100.0);
    }
    // with SWING: counted from where the step swings to
    {
        P p; plain(p); p.setLaneSwing(0, 66); for (int i = 0; i < 16; ++i) p.setStepEnabled(i, true); Player play(p); play.play(4.0); const auto a = play.starts(); p.setStepNudge(5, 30); p.setStepNudge(6, -30); play.again(); play.play(4.0); const auto b = play.starts(); CHECK(a.size() == 16 && b.size() == 16, "16");
        if (a.size() == 16 && b.size() == 16) for (size_t i = 0; i < 16; ++i) { const double want = i == 5 ? a[5] + 0.3 * (a[6] - a[5]) : i == 6 ? a[6] - 0.3 * (a[6] - a[5]) : a[i]; CHECK(std::abs(b[i] - want) < 2.0e-4, "swing, step " << i << ": " << b[i] << " instead of " << want); }
    }
    // a step that rolls stays on the beat
    {
        P p; plain(p); const int row = p.addOptionalLane(rollType); p.setRatchet({ true, 0, 0, 0, false, false }); for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, i % 4 == 0); p.setLaneValue(row, i, i == 4 ? 4 : 0); p.setStepNudge(i, 30); } p.setLaneDivision(row, 1); p.setLaneLength(row, 16); Player play(p); play.play(4.0); const auto t = play.starts(); CHECK(t.size() == 7, "one roll of four and three notes: " << t.size());
        if (t.size() == 7) { CHECK(std::abs(t[0] - 0.075) < 1.0e-4, "late: " << t[0]); for (int i = 0; i < 4; ++i) CHECK(std::abs(t[size_t(1 + i)] - (1.0 + i * 0.0625)) < 1.0e-4, "the roll is on the beat: " << t[size_t(1 + i)]); CHECK(std::abs(t[5] - 2.075) < 1.0e-4, "late: " << t[5]); }
    }
    // a chord of the CHORD lane on SEQ moves along with its strum
    {
        P p; plain(p); p.setChordLaneShown(true); p.setChordPlayMode(0); p.setChordPriority(false); std::array<int, P::maxChordNotes> n {}; n.fill(-1); n[0] = 48; n[1] = 55; n[2] = 64; p.markChordRecordedInCurrentKey(0); p.setChordNotes(0, n, 3); p.setChordLaneLength(1); p.setStepEnabled(0, true); p.setStepEnabled(8, true); for (int i = 0; i < 16; ++i) p.setPitchCellEnabled(i, false);
        Player play(p); play.play(4.0); const auto a = play.notes(); p.setStepNudge(8, 24); play.again(); play.play(4.0); const auto b = play.notes(); CHECK(a.size() == b.size() && a.size() >= 6, "chords: " << a.size() << " " << b.size()); for (size_t i = 0; i < a.size() && i < b.size(); ++i) CHECK(std::abs(b[i].at - a[i].at - (a[i].at > 1.5 ? 0.06 : 0.0)) < 1.0e-3 && a[i].key == b[i].key, "voice " << i << ": " << a[i].at << " " << b[i].at);
    }
    // so late (or early) that the next STRUM step has begun meanwhile: the strum steps go along, too. Until this was so, the first string came too early
    for (int nudge : { 45, 25, -45 }) for (int strums : { 9, 18, 27, 0 })
    {
        P p; plain(p); p.setLaneDivision(0, 2); chords(p, 0, 0); p.setStrumShown(true); std::array<int, 12> n {}; n.fill(-1); n[0] = 48; n[1] = 55; n[2] = 64; for (int i = 0; i < 4; ++i) { p.setChordNotes(i, n, 3); p.setStrumStep(i, PnordeStrum::pack(i % 2 ? strums : 9, 0)); } for (int i = 0; i < 16; ++i) { p.setPitchCellEnabled(i, false); p.setLaneValue(3, i, 60); } p.setStepEnabled(4, true); p.setStrumHumanise(0);
        Player play(p); play.play(4.0); play.stop(); const auto on = play.notes(); p.setStepNudge(4, nudge); CHECK(on.size() >= 3, "a chord: " << on.size());
        for (const auto& sizes : { std::initializer_list<int> { 480 }, { 64 }, { 2000 }, { 7, 333 } }) { play.again(); play.play(4.0, sizes); play.stop(); const auto late = play.notes(); CHECK(late.size() >= 3 && late.size() <= on.size() && (nudge > 0 || late.size() == on.size()) && play.hanging() == 0 /* a late chord is shorter: its last stroke may not fit */, "strum " << strums << ", " << nudge << " %: " << late.size() << " and " << on.size()); for (size_t i = 0; i < on.size() && i < late.size(); ++i) CHECK(std::abs(late[i].at - on[i].at - nudge * 0.005) < 2.0e-4 && late[i].key == on[i].key, "strum " << strums << ", " << nudge << " %, voice " << i << ": " << on[i].at << " " << late[i].at); }
    }
    // many random songs: nothing hangs, nothing is struck twice, the size of the blocks does not matter
    juce::Random dice(250); int songs = 0, notes = 0;
    for (int round = 0; round < 120; ++round)
    {
        P p; plain(p); for (int row = 0; row < 7; ++row) { p.setLaneLength(row, 1 + dice.nextInt(16)); p.setLaneDirection(row, dice.nextInt(4)); if (row < 4) p.setLaneSwing(row, 50 + dice.nextInt(26)); }
        for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, dice.nextInt(3) > 0); p.setLaneValue(1, i, dice.nextInt(14) * 10); p.setLaneValue(3, i, dice.nextInt(4) == 0 ? 100 : 5 + dice.nextInt(95)); p.setLaneValue(5, i, dice.nextInt(4) == 0 ? 60 : 0); p.setStepNudge(i, dice.nextInt(2) == 0 ? dice.nextInt(91) - 45 : 0); p.setCellRounds(0, i, dice.nextInt(4) == 0 ? N::make(2 + dice.nextInt(7), 1 + dice.nextInt(255)) : 0); p.setCellProbability(0, i, dice.nextInt(4) == 0 ? 50 : 100); }
        if (dice.nextInt(3) == 0) { const int row = p.addOptionalLane(rollType); p.setRatchet({ true, dice.nextInt(4), dice.nextInt(5), dice.nextInt(4), false, false }); for (int i = 0; i < 16; ++i) p.setLaneValue(row, i, dice.nextInt(4) == 0 ? 2 + dice.nextInt(7) : 0); }
        const double bpm = 60.0 + dice.nextInt(120); Player a(p, bpm); a.play(16.0, { 480 }); a.stop(); const auto one = a.notes(); CHECK(a.hanging() == 0, "song " << round << " hangs"); a.again(); a.play(16.0, { 64, 1111, 17, 512 }); a.stop(); const auto two = a.notes(); CHECK(a.hanging() == 0, "song " << round << " hangs");
        CHECK(one.size() == two.size(), "song " << round << ": " << one.size() << " and " << two.size() << " notes"); for (size_t i = 0; i < one.size() && i < two.size(); ++i) if (std::abs(one[i].at - two[i].at) > 2.0e-3 || one[i].key != two[i].key) { CHECK(false, "song " << round << ", note " << i << ": " << one[i].at << "/" << one[i].key << " and " << two[i].at << "/" << two[i].key); break; }
        ++songs; notes += int(one.size());
    }
    std::cout << songs << " random songs, " << notes << " notes\n"; CHECK(notes > 2000, "enough of them");
}

// c: saved, carried along, and gone again
static void theMemory()
{
    juce::Random dice(251);
    const auto fill = [&](P& p) { for (int row = 0; row < P::probabilityRows; ++row) for (int i = 0; i < 128; ++i) p.setCellRounds(row, i, dice.nextInt(5) == 0 ? N::make(2 + dice.nextInt(7), 1 + dice.nextInt(255)) : 0); for (int i = 0; i < 128; ++i) p.setStepNudge(i, dice.nextInt(4) == 0 ? dice.nextInt(91) - 45 : 0); };
    const auto look = [](P& p) { std::string s; for (int row = 0; row < P::probabilityRows; ++row) for (int i = 0; i < 128; ++i) s += std::to_string(p.getCellRounds(row, i)) + ","; for (int i = 0; i < 128; ++i) s += std::to_string(p.getStepNudge(i)) + ","; return s; };
    P empty; const auto nothing = look(empty); const auto old = songOf(empty); const auto x = xmlOf(old); CHECK(x != nullptr, "a song"); if (x == nullptr) return;
    for (int i = 0; i < x->getNumAttributes(); ++i) CHECK(!x->getAttributeName(i).startsWith("PnordeRounds") && x->getAttributeName(i) != "PnordeStepNudge", "nothing is written when nothing is used: " << x->getAttributeName(i));
    for (int round = 0; round < 6; ++round)
    {
        P a; fill(a); const auto saved = songOf(a); P b; fill(b); CHECK(open(b, saved), "it opens"); CHECK(look(a) == look(b), "round " << round << ": the same after opening"); CHECK(open(b, old) && look(b) == nothing, "an older song: every time, on the beat"); const auto again = xmlOf(songOf(b)); for (int i = 0; i < again->getNumAttributes(); ++i) CHECK(!again->getAttributeName(i).startsWith("PnordeRounds") && again->getAttributeName(i) != "PnordeStepNudge", "gone again: " << again->getAttributeName(i));
    }
    // damaged numbers
    {
        P a; fill(a); auto y = xmlOf(songOf(a)); y->setAttribute("PnordeRounds0", "1,2,3"); y->setAttribute("PnordeStepNudge", "4000,-4000," + juce::String::repeatedString("x,", 126)); juce::String wild; for (int i = 0; i < 128; ++i) wild << (i ? "," : "") << (i % 5 == 0 ? "99999999999" : i % 5 == 1 ? "-5" : i % 5 == 2 ? "257" : i % 5 == 3 ? "2304" : "1032"); y->setAttribute("PnordeRounds1", wild);
        juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(*y, m); P b; CHECK(open(b, m), "a damaged song still opens"); for (int i = 0; i < 128; ++i) { CHECK(b.getCellRounds(0, i) == N::tidy(b.getCellRounds(0, i)), "row 0"); const int v = b.getCellRounds(1, i); CHECK(v == N::tidy(v) && (i % 5 != 4 || v == 1032), "row 1, cell " << i << ": " << v); CHECK(std::abs(b.getStepNudge(i)) <= 45, "nudge"); }
    }
    // copy, paste, double, clear, crop, pages, Quick Programs
    {
        P p; plain(p); for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, true); p.setCellRounds(0, i, i % 2 ? N::make(2 + i % 7, 1) : 0); p.setStepNudge(i, i - 8); p.setCellProbability(0, i, 50 + i); }
        const auto clip = p.copyLane(0); CHECK(p.duplicateLanePattern(0) && p.getLaneLength(0) == 32, "doubled"); for (int i = 0; i < 16; ++i) CHECK(p.getCellRounds(0, i + 16) == p.getCellRounds(0, i) && p.getStepNudge(i + 16) == i - 8 && p.getCellProbability(0, i + 16) == 50 + i, "doubled with everything");
        for (int i = 16; i < 32; ++i) p.setStepNudge(i, 9); p.deletePage(0, 0); for (int i = 0; i < 16; ++i) CHECK(p.getStepNudge(i) == 9 && p.getCellRounds(0, i) == (i % 2 ? N::make(2 + i % 7, 1) : 0) && p.getCellProbability(0, i) == 50 + i, "a page is gone, the rest moved up: " << p.getStepNudge(i)); for (int i = 16; i < 128; ++i) CHECK(p.getStepNudge(i) == 0 && p.getCellRounds(0, i) == 0 && p.getCellProbability(0, i) == 100, "nothing behind it " << i);
        CHECK(p.pasteLane(0, clip), "pasted"); for (int i = 0; i < 16; ++i) CHECK(p.getStepNudge(i) == i - 8, "pasted with everything"); p.setLaneBegin(0, 4); p.setLaneLength(0, 12); CHECK(p.cropLane(0), "cropped"); for (int i = 0; i < 8; ++i) CHECK(p.getStepNudge(i) == i - 4 && p.getCellRounds(0, i) == ((i + 4) % 2 ? N::make(2 + (i + 4) % 7, 1) : 0), "cropped with everything " << i);
        p.clearLane(0); for (int i = 0; i < 128; ++i) CHECK(p.getStepNudge(i) == 0 && p.getCellRounds(0, i) == 0, "cleared"); CHECK(p.nudgedSteps.load() == 0, "no moved step is left: " << p.nudgedSteps.load());
        // every kind of lane: one cell with all it has
        for (int type : { 0, 1, 2, 3, 4, 5, 6, 7 }) { P q; plain(q); const int row = q.addOptionalLane(type); CHECK(row >= 7, "a lane"); if (row < 7) continue; q.setLaneLength(row, 16); q.setLaneValue(row, 3, 9); q.setOptionalGlide(row, 3, 44); q.setCellProbability(row, 3, 33); q.setCellRounds(row, 3, N::make(3, 2)); if (type == 0) q.setCCTransitionMs(row - 7, 3, 55); if (type == 3) q.setVibratoDepth(3, 66); if (type == 7) { PnordeRatchet::Own o; o.gate = 25; q.setRatchetCell(3, o); }
            q.copyCell(row, 3, 7); CHECK(q.getLaneValue(row, 7) == q.getLaneValue(row, 3) && q.getOptionalGlide(row, 7) == q.getOptionalGlide(row, 3) && q.getCellProbability(row, 7) == 33 && q.getCellRounds(row, 7) == N::make(3, 2) && (type != 0 || q.getCCTransitionMs(row - 7, 7) == 55) && (type != 3 || q.getVibratoDepth(7) == 66) && (type != 7 || q.getRatchetCell(7).gate == 25), "type " << type); q.clearCell(row, 7); CHECK(q.getLaneValue(row, 7) == (type == 4 ? 64 : 0) && q.getCellRounds(row, 7) == 0 && q.getCellProbability(row, 7) == 100 && (type != 7 || q.getRatchetCell(7).plain()), "cleared, type " << type); }
    }
}

// RHYTHM and COMPOSITION: what stays with its cell, and what is new
static void theGenerators()
{
    const auto wishes = [](P& p, int row) { for (int i = 0; i < 128; ++i) { p.setCellRounds(row, i, N::make(2 + i % 7, 1 + i % 2)); p.setCellProbability(row, i, 30 + i % 60); if (row == 0) p.setStepNudge(i, i % 91 - 45); } };
    const auto look = [](P& p) { std::string s; for (int row = 0; row < 21; ++row) for (int i = 0; i < 128; ++i) s += std::to_string(p.getCellRounds(row, i)) + "/" + std::to_string(p.getCellProbability(row, i)) + (row == 0 ? "/" + std::to_string(p.getStepNudge(i)) : "") + ","; return s; };
    using namespace PnordeRhythm;
    // read and written back: nothing is lost, also in turned lanes and behind a BEGINNING marker
    for (int turn : { 0, 3 }) for (int begin : { 0, 5 })
    {
        forget(); Rig r(0); auto& p = r.p; const int roll = p.addOptionalLane(rollType); for (int row : { 0, 1, 2, 3, roll }) { p.setLaneLength(row, 24); p.setLaneBegin(row, begin); p.setLaneRotation(row, turn); wishes(p, row); } const auto before = look(p); r.editor->syncFromProcessor(true); auto list = r.editor->captureRhythmLanes(); CHECK(list.size() >= 8, "lanes " << list.size());
        for (auto& l : list) { int some = 0; for (size_t i = 0; i < 128; ++i) some += l.rounds[i] != 0; CHECK((some > 90) == (l.row < 4 || l.row == roll) && (some == 0) == (l.row > 3 && l.row != roll), "it knows them, row " << l.row << ": " << some); } r.editor->writeRhythmLanes(list); CHECK(look(p) == before, "written back: the same"); for (int row : { 0, 1, 2, 3, roll }) p.clearLane(row); r.editor->writeRhythmLanes(list); CHECK(look(p) == before, "brought back");
        // a new rhythm: clean notes. Lanes that are not ticked keep what they have
        Plan plan; plan.options.style = 0; plan.options.seed = 77; for (auto& l : list) l.selected = l.row == 0 || l.row == 2; const auto made = arrange(plan, list); for (const auto& l : made.lanes) for (size_t i = 0; i < size_t(l.length); ++i) CHECK((l.row == 0 || l.row == 2 ? l.rounds[i] == 0 && l.nudge[i] == 0 : l.rounds[i] == list[size_t(&l - made.lanes.data())].rounds[i]), "row " << l.row << " cell " << i);
        // only half of it: what is not new keeps its wishes; and MY OWN SEQ keeps all of them
        plan.amount = 50; const auto half = arrange(plan, list); int kept = 0, fresh = 0; for (size_t i = 0; i < size_t(half.lanes[0].length); ++i) (half.lanes[0].rounds[i] ? kept : fresh)++; CHECK(kept > 0 && fresh > 0, "half of them: " << kept << " " << fresh); plan.amount = 100; for (auto& l : list) l.selected = l.row == 2; const auto mine = arrange(plan, list); for (size_t i = 0; i < 128; ++i) CHECK(mine.lanes[0].rounds[i] == list[0].rounds[i] && mine.lanes[0].nudge[i] == list[0].nudge[i], "my own SEQ");
        // a longer lane repeats its cells with everything they have
        auto longer = list[0]; PnordeRhythm::setLength(longer, 60); for (size_t i = 24 - size_t(begin); i < 60; ++i) CHECK(longer.rounds[i] == longer.rounds[i % (24 - size_t(begin))] && longer.nudge[i] == longer.nudge[i % (24 - size_t(begin))] && longer.chance[i] == longer.chance[i % (24 - size_t(begin))], "repeated " << i);
    }
    // the RHYTHM window: REROLL, then CANCEL
    {
        forget(); Rig r(0); auto& p = r.p; for (int row = 0; row < 4; ++row) { p.setLaneLength(row, 16); wishes(p, row); } r.editor->syncFromProcessor(true); const auto before = look(p); r.editor->showRhythmPanel(0); pump(5); auto* w = dynamic_cast<PnordeRhythmPanel*>(r.panelWith("REROLL")); CHECK(w != nullptr, "the RHYTHM window"); if (w == nullptr) return;
        CHECK(look(p) == before, "opening changes nothing"); w->reroll.onClick(); w->write(); int left = 0; for (int i = 0; i < 16; ++i) left += p.getCellRounds(0, i) != 0 || p.getStepNudge(i) != 0; CHECK(left == 0, "a new rhythm: clean, " << left); w->cancel.onClick(); pump(20); CHECK(look(p) == before, "CANCEL brings everything back");
    }
    // COMPOSITION: no note of a new line goes missing because of an old chance
    {
        forget(); Composer c(pianoPop); auto& p = c.r.p; for (int row = 0; row < 7; ++row) wishes(p, row); const auto before = look(p); c.press("4  MELODY"); c.press("BOTH"); c.press("APPLY"); pump(20); CHECK(p.getLaneLength(0) >= 16, "a melody"); for (int row = 0; row < 7; ++row) for (int i = 0; i < p.getLaneLength(row); ++i) CHECK(p.getCellRounds(row, i) == 0 && p.getCellProbability(row, i) == 100 && (row != 0 || p.getStepNudge(i) == 0), "row " << row << " cell " << i << ": a clean cell"); c.r.editor->dismissContainedPanel(); c.r.editor->undoEdit(); CHECK(look(p) == before, "UNDO brings the old wishes back");
    }
    // a built-in pattern
    { forget(); Rig r(0); auto& p = r.p; for (int row = 0; row < 7; ++row) wishes(p, row); r.editor->applyFactoryPreset(0); for (int row : { 0, 1, 2, 5 }) for (int i = 0; i < 16; ++i) CHECK(p.getCellRounds(row, i) == 0 && p.getCellProbability(row, i) == 100, "pattern: row " << row << " cell " << i); CHECK(p.getStepNudge(3) == 0, "on the beat"); }
}


// ---- m: a muted lane is silent, and comes back exactly as it was ------------------------------------------------
namespace
{
constexpr int chordLane = P::chordRow, programLane = P::programRow;
// Something in every cell of every fixed lane.
void full(P& p)
{
    plain(p);
    for (int i = 0; i < 16; ++i)
    {
        p.setStepEnabled(i, i % 3 != 1); p.setLaneValue(1, i, (i * 5 % 12) * 10); p.setLaneValue(2, i, 30 + i * 4); p.setLaneValue(3, i, 20 + i * 5);
        p.setLaneValue(4, i, i % 5 == 0 ? 1 : 0); p.setLaneValue(5, i, i % 4 == 2 ? 60 : 0); p.setLaneValue(6, i, i * 6);
    }
}
// Chords on steps 0, 2, 3 of a lane of 4 steps, one beat each. mode: 0 CHORDS, 1 MELODY, 2 BOTH
void chords(P& p, int mode, int division)
{
    p.setChordLaneShown(true); p.setChordLaneLength(4); p.setChordLaneDivision(division); p.setChordPlayMode(mode == 2 ? 1 : 0); p.setChordPriority(mode == 0);
    for (int s : { 0, 2, 3 }) { std::array<int, 12> n {}; n.fill(-1); n[0] = 48 + s; n[1] = 55 + s; n[2] = 64 + s; p.setChordNotes(s, n, 3); }
}
void noChords(P& p) { std::array<int, 12> none {}; none.fill(-1); for (int s = 0; s < 128; ++s) p.setChordNotes(s, none, 0); }
std::vector<Event> played(P& p, double beats = 16.0, std::initializer_list<int> sizes = { 480 })
{ Player play(p); play.play(beats, sizes); play.stop(); CHECK(play.hanging() == 0, "nothing hangs"); return play.heard; }
// Every note that starts: when (in 1/960 of a beat), which, how loud
std::vector<std::array<int, 3>> struck(const std::vector<Note>& l) { std::vector<std::array<int, 3>> v; for (const auto& n : l) v.push_back({ int(std::lround(n.at * 960.0)), n.key, n.velocity }); std::sort(v.begin(), v.end()); return v; }
}
static void theMutes()
{
    // the switches: the last parameters of the DAW, one for each lane
    {
        P p; juce::StringArray ids; for (auto* q : p.getParameters()) if (auto* named = dynamic_cast<juce::RangedAudioParameter*>(q)) ids.add(named->paramID);
        const int first = ids.indexOf("pn_lane_mute_0"); CHECK(P::muteRows == 23 && first > 0 && ids.indexOf("pn_ex_cc") == first - 1, "they come after all older ones");
        for (int row = 0; row < P::muteRows; ++row)
        {
            CHECK(ids[first + row] == "pn_lane_mute_" + juce::String(row), "in order " << row); auto* q = p.parameters.getParameter(ids[first + row]); CHECK(!p.isLaneMuted(row) && !p.anyLaneMuted(), "off at first");
            q->setValueNotifyingHost(1.0f); CHECK(p.isLaneMuted(row) && p.anyLaneMuted(), "the DAW switches it"); for (int other = 0; other < P::muteRows; ++other) CHECK(p.isLaneMuted(other) == (other == row), "only this one"); p.setLaneMuted(row, false); CHECK(q->getValue() < 0.5f && !p.anyLaneMuted(), "and it sees when you do");
            CHECK(q->getName(40).startsWith("Mute "), "its name: " << q->getName(40));
        }
        CHECK(!p.isLaneMuted(-1) && !p.isLaneMuted(23), "no such lane"); p.setLaneMuted(-1, true); p.setLaneMuted(23, true); CHECK(!p.anyLaneMuted(), "nothing happens");
    }
    // VELOCITY, GATE, OCTAVE, SLIDE, PRESSURE: as if every cell were at rest. PITCH: the key note. And back again
    for (int row : { 1, 2, 3, 4, 5, 6 })
    {
        P a, b; full(a); full(b); const auto before = played(a); const auto song = songOf(a); a.setLaneMuted(row, true); if (row == 1) for (int i = 0; i < 16; ++i) b.setLaneValue(1, i, 0); else b.clearLane(row);
        const auto muted = played(a, 16.0, { 64, 1000, 7 }), empty = played(b, 16.0, { 64, 1000, 7 }); same(muted, empty, "row " + juce::String(row) + " muted"); CHECK(!(muted == before), "row " << row << ": you hear a difference");
        a.setLaneMuted(row, false); same(played(a), before, "row " + juce::String(row) + " back"); CHECK(songOf(a) == song, "row " << row << ": nothing in the song has changed");
    }
    // a PITCH cell that is off does not matter then; the key counts
    { P p; full(p); p.setKey(5); p.setPitchCellEnabled(0, false); p.setPitchCellEnabled(3, false); p.setLaneMuted(1, true); p.clearLane(4); Player play(p); play.play(4.0); const auto l = play.notes(); CHECK(l.size() == 11, "the rhythm goes on: " << l.size()); for (const auto& n : l) CHECK(n.key == (p.getLowPitchAnchor() ? 53 : 65), "F: " << n.key); }
    // SEQ: silent at once, right in the middle of a long note, and back in the same beat
    for (const auto& sizes : { std::initializer_list<int> { 480 }, { 64 }, { 999 } })
    {
        P p, q; for (auto* x : { &p, &q }) { full(*x); x->setLaneDivision(0, 3); x->clearLane(3); for (int i = 0; i < 16; ++i) x->setLaneValue(3, i, 100); } Player all(q); all.play(16.0, sizes); all.stop();
        Player play(p); play.play(3.5, sizes); CHECK(play.hanging() == 1, "a note sounds"); p.setLaneMuted(0, true); play.play(0.05, sizes); CHECK(play.hanging() == 0, "it ends at once"); play.play(4.45, sizes); const auto silent = play.notes().size(); p.setLaneMuted(0, false); play.play(8.0, sizes); play.stop(); CHECK(play.hanging() == 0, "nothing hangs");
        std::vector<Note> late, lateAll; for (const auto& n : play.notes()) { CHECK(n.at < 3.51 || n.at > 7.99, "silent: " << n.at); if (n.at > 7.99) late.push_back(n); } for (const auto& n : all.notes()) if (n.at > 7.99) lateAll.push_back(n); CHECK(struck(late) == struck(lateAll) && late.size() == 6 && silent == 3, "the same notes as without it: " << late.size() << ", " << silent);
    }
    // CHORD and PITCH, whoever plays
    for (int mode : { 0, 1, 2 })
    {
        const juce::String what = "mode " + juce::String(mode);
        { P a, b; for (auto* x : { &a, &b }) { full(*x); chords(*x, mode); } const auto before = played(a); a.setLaneMuted(chordLane, true); noChords(b); same(played(a), played(b), what + ": CHORD muted"); a.setLaneMuted(chordLane, false); same(played(a), before, what + ": CHORD back"); }
        { P a, b; for (auto* x : { &a, &b }) { full(*x); chords(*x, mode); } const auto before = played(a); a.setLaneMuted(1, true); for (int i = 0; i < 128; ++i) b.setPitchCellEnabled(i, false); same(played(a), played(b), what + ": PITCH muted"); a.setLaneMuted(1, false); same(played(a), before, what + ": PITCH back"); }
        { P a; full(a); chords(a, mode); a.setLaneMuted(1, true); a.setLaneMuted(chordLane, true); Player play(a); play.play(8.0); CHECK(play.notes().empty(), what + ": both muted = silence, " << play.notes().size()); }
        { P a; full(a); chords(a, mode); a.setLaneMuted(0, true); Player play(a); play.play(8.0); for (const auto& n : play.notes()) CHECK(mode == 2 && n.key != 60, what + ": SEQ muted"); CHECK(play.notes().empty() == (mode != 2), what + ": only chords on their own clock are left"); }
    }
    // a step whose PITCH is off plays the chord. Its chord is muted: silent, it does not repeat the last pitch
    { P p; full(p); chords(p, 1); for (int i = 0; i < 16; ++i) p.setStepEnabled(i, true); p.setPitchCellEnabled(2, false); p.setPitchCellEnabled(5, false); p.setLaneMuted(chordLane, true); Player play(p); play.play(4.0); const auto s = stepsOf(play.notes()); CHECK(s.count(2) == 0 && s.count(5) == 1 && s.size() == 15, "step 3 is silent, step 6 has no chord and repeats: " << text(s)); }
    // a long chord on its own clock: silent at once, back at once
    {
        P p; full(p); chords(p, 2, 6); for (int i = 0; i < 16; ++i) p.setStepEnabled(i, false); Player play(p); play.play(2.0); CHECK(play.hanging() == 3, "a chord sounds: " << play.hanging()); p.setLaneMuted(chordLane, true); play.play(0.05); CHECK(play.hanging() == 0, "silent"); play.play(0.95); const auto n = play.notes().size(); p.setLaneMuted(chordLane, false); play.play(0.05);
        CHECK(play.hanging() == 3 && play.notes().size() == n + 3 && play.notes().back().key == 64, "back, the same chord"); play.stop(); CHECK(play.hanging() == 0, "nothing hangs");
    }
    // RATCHET and the old NOTE REPEAT: no rolls. MIDI CHANNEL: the normal channel
    for (int kind : { 0, 1, 2 })
    {
        P a, b; for (auto* x : { &a, &b }) { full(*x); x->clearLane(5); } const int row = a.addOptionalLane(kind == 2 ? int(PnordeLane::Type::midiChannel) : rollType); if (kind == 1) a.setRatchet({ false, 0, 0, 0, false, false }); for (int i = 0; i < 16; ++i) a.setLaneValue(row, i, kind == 2 ? 1 + i : i % 5);
        const auto before = played(a); a.setLaneMuted(row, true); same(played(a), played(b), "extra lane " + juce::String(kind)); CHECK(!(before == played(b)), "it did something"); a.setLaneMuted(row, false); same(played(a), before, "back"); a.removeOptionalLane(row); CHECK(!a.anyLaneMuted(), "off");
    }
    // chords that roll go on rolling while SEQ is muted; rolls of the line do not strike anything
    { P p; full(p); chords(p, 2, 5); const int row = p.addOptionalLane(rollType); p.setRatchet({ true, 0, 0, 0, true, false }); for (int i = 0; i < 16; ++i) p.setLaneValue(row, i, 4); p.setLaneMuted(0, true); Player play(p); play.play(4.0); const auto l = play.notes(); CHECK(l.size() > 40, "the chord rolls: " << l.size()); for (const auto& n : l) CHECK(n.key == 48 || n.key == 55 || n.key == 64, "only its notes: " << n.key); play.stop(); CHECK(play.hanging() == 0, "nothing hangs"); }
    // controllers: MACRO stops where it is; the others go back to rest, once
    for (int type : { 0, 1, 2, 3, 4, 5 })
    {
        P p; plain(p); const int row = p.addOptionalLane(type); p.setLaneDivision(row, 2); p.setLaneLength(row, 4); for (int i = 0; i < 4; ++i) { p.setLaneValue(row, i, type == 5 ? (i % 2) * 100 : 20 + i * 15); if (type == 3) p.setVibratoDepth(i, 40 + i); }
        const auto sent = [&](const Player& play, double from) { std::vector<std::pair<int, int>> v; for (const auto& e : play.heard) if ((e.data[0] & 0xf0) == 0xb0 && e.beat >= from && e.data[1] < 120) v.push_back({ e.data[1], e.data[2] }); return v; };
        Player play(p); play.play(3.7); CHECK(sent(play, 0.0).size() >= 4, "type " << type << " sends: " << sent(play, 0.0).size()); p.setLaneMuted(row, true); play.play(4.3); const auto rest = sent(play, 3.7); const int cc = type == 3 ? 77 : PnordeLane::cc(PnordeLane::Type(type)), value = type == 2 ? 127 : type == 4 ? 64 : 0;
        if (type == 0) CHECK(rest.empty(), "MACRO: silent, " << rest.size()); else CHECK(rest.size() == 1 && rest[0].first == cc && rest[0].second == value, "type " << type << ": back to rest once, " << rest.size() << (rest.empty() ? "" : " " + std::to_string(rest[0].first) + "=" + std::to_string(rest[0].second)));
        p.setLaneMuted(row, false); play.play(2.0); CHECK(sent(play, 8.0).size() >= 3, "type " << type << " is back: " << sent(play, 8.0).size()); { P q; plain(q); const int r2 = q.addOptionalLane(type); for (int i = 0; i < 4; ++i) q.setLaneValue(r2, i, 50 + i); q.setLaneMuted(r2, true); Player quiet(q); quiet.play(4.0); CHECK(sent(quiet, 0.0).empty(), "type " << type << ": muted from the start, it touches nothing"); }
    }
    // PROGRAM: stays where it is
    { P p; plain(p); p.setProgramLaneEnabled(true); p.setProgramLaneLength(2); p.setProgramLaneDivision(3); for (int i = 0; i < 128; ++i) p.setProgramLaneValue(i, 0); p.setProgramLaneValue(1, 2); p.setLaneMuted(programLane, true); Player play(p); play.play(6.0); CHECK(p.pendingSequencedProgram.load() == 0, "no change"); p.setLaneMuted(programLane, false); play.play(2.0); CHECK(p.pendingSequencedProgram.load() != 0, "now it does"); p.pendingSequencedProgram.store(0); }
    // the light of the PROGRAM lane stands on the cell that plays, also behind a BEGINNING marker
    for (int begin : { 0, 2, 3 }) for (int start : { begin, begin + 1 }) for (int cell = begin; cell < 6; ++cell)
    {
        P p; plain(p); p.setProgramLaneEnabled(true); p.setProgramLaneLength(6); p.setProgramLaneDivision(3); p.setLaneBegin(programLane, begin); p.setProgramLaneStart(start); for (int i = 0; i < 128; ++i) p.setProgramLaneValue(i, i == cell ? 2 : 0); Player play(p); play.play(0.5); int seen = 0;      // a cell does its work when it ends
        for (int k = 0; k < 12; ++k) { const int light = p.getProgramLaneCurrentStep(); p.pendingSequencedProgram.store(0); play.play(1.0); if (p.pendingSequencedProgram.load() == 0) continue; ++seen; CHECK(light == cell, "begin " << begin << ", start " << start << ": the light was on " << light << ", playing " << cell); } CHECK(seen >= 12 / (6 - begin), "it played " << seen); p.pendingSequencedProgram.store(0);
    }
    // saving; an older song has no mutes; every Quick Program has its own
    {
        P a, b; full(a); for (int row : { 0, 4, chordLane }) a.setLaneMuted(row, true); CHECK(open(b, songOf(a)), "opens"); for (int row = 0; row < P::muteRows; ++row) CHECK(b.isLaneMuted(row) == (row == 0 || row == 4 || row == chordLane), "saved " << row);
        auto old = xmlOf(songOf(a)); CHECK(old != nullptr, "xml"); int gone = 0; const std::function<void(juce::XmlElement&)> clean = [&](juce::XmlElement& e) { for (auto* c = e.getFirstChildElement(); c != nullptr;) { auto* next = c->getNextElement(); if (c->getStringAttribute("id").startsWith("pn_lane_mute_")) { e.removeChildElement(c, true); ++gone; } else clean(*c); c = next; } }; clean(*old); CHECK(gone >= 23, "taken out: " << gone);
        juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(*old, m); CHECK(open(b, m) && !b.anyLaneMuted(), "a song from before: everything plays");
        P c; full(c); c.setLaneMuted(0, true); c.selectProgram(1); pump(5); CHECK(c.isLaneMuted(0), "an empty program begins as a copy"); c.setLaneMuted(0, false); c.setLaneMuted(2, true); c.selectProgram(0); pump(5); CHECK(c.isLaneMuted(0) && !c.isLaneMuted(2), "program 1"); c.selectProgram(1); pump(5); CHECK(!c.isLaneMuted(0) && c.isLaneMuted(2), "program 2");
    }
    // the clip you drag holds exactly what you hear. LEARN reads what is written
    for (int row : { -1, 0, 1, 2, 3, 4, 5, 6, chordLane }) for (int mode : { 0, 1, 2 })
    {
        P p; full(p); chords(p, mode); if (row >= 0) p.setLaneMuted(row, true); Player play(p); play.play(16.0); play.stop(); const auto clip = p.renderSequence(4, 0); std::vector<std::array<int, 3>> drawn; for (const auto& e : clip.events) if ((e.data[0] & 0xf0) == 0x90 && e.data[2] > 0) drawn.push_back({ int(std::lround(e.beat * 960.0)), e.data[1], e.data[2] });
        std::sort(drawn.begin(), drawn.end()); const auto live = struck(play.notes()); CHECK(drawn.size() == live.size(), "row " << row << ", mode " << mode << ": " << drawn.size() << " in the clip, " << live.size() << " heard"); if (drawn.size() == live.size()) for (size_t i = 0; i < live.size(); ++i) CHECK(std::abs(drawn[i][0] - live[i][0]) <= 1 && drawn[i][1] == live[i][1] && drawn[i][2] == live[i][2], "row " << row << ", mode " << mode << ", note " << i);
        const auto lesson = p.renderSequence(4, 0, 48000.0, 128, P::onlyTheChords); int notes = 0; for (const auto& e : lesson.events) notes += (e.data[0] & 0xf0) == 0x90 && e.data[2] > 0; CHECK(notes > 0, "row " << row << ", mode " << mode << ": LEARN still has the chords");
    }
    // a lane that moves up when one above it is removed keeps everything
    for (int removed = 0; removed < 4; ++removed)
    {
        P p; const int types[] { 0, 3, 0, 4 }; for (int i = 0; i < 4; ++i) { p.setCustomCCCount(i); CHECK(p.setOptionalLaneType(7 + i, types[i]), "type"); p.setCustomCCCount(i + 1); }
        for (int i = 0; i < 4; ++i)
        {
            const int row = 7 + i; p.setLaneLength(row, 5 + i); p.setLaneBegin(row, i % 2); p.setLaneStartStep(row, 2 + i % 3); p.setLaneDivision(row, 1 + i); p.setLaneTiming(row, i % 3); p.setLaneSwing(row, 55 + i); p.setLaneDirection(row, (i + 1) % 4); p.setLaneRotation(row, 1 + i % 2); p.setLaneMuted(row, i % 2 == 1);
            p.setCustomCCNumber(i, 20 + i); p.setCustomCCLabel(i, "KNOB " + juce::String(i)); p.setLaneName(row, "NAME " + juce::String(i)); for (int s = 0; s < 128; ++s) { p.setLaneValue(row, s, (i * 20 + s) % 100); p.setCellProbability(row, s, 40 + i); p.setCellRounds(row, s, N::make(2 + i, 1)); p.setOptionalGlide(row, s, 10 + i + s % 7); if (types[i] == 0) p.setCCTransitionMs(i, s, 5 + i + s % 9); if (types[i] == 3) p.setVibratoDepth(s, s % 90); }
        }
        const auto look = [](P& x, int i)
        {
            const auto c = x.copyLane(7 + i); std::string t = std::to_string(c.kind) + "|" + std::to_string(c.begin) + "/" + std::to_string(c.length) + "/" + std::to_string(c.start) + "/" + std::to_string(c.rotation) + "/" + std::to_string(c.direction) + "/" + std::to_string(c.division) + "/" + std::to_string(c.timing) + "/" + std::to_string(c.swing);
            for (size_t s = 0; s < 128; ++s) t += "," + std::to_string(c.value[s]) + ":" + std::to_string(c.chance[s]) + ":" + std::to_string(c.glide[s]) + ":" + std::to_string(c.extra[s]) + ":" + std::to_string(c.rounds[s]);
            return t + "|" + std::to_string(x.getCustomCCNumber(i)) + x.getCustomCCLabel(i).toStdString() + x.getLaneName(7 + i).toStdString() + (x.isLaneMuted(7 + i) ? "M" : "");
        };
        std::vector<std::string> was; for (int i = 0; i < 4; ++i) was.push_back(look(p, i)); p.removeOptionalLane(7 + removed); CHECK(p.getCustomCCCount() == 3, "three are left"); std::vector<std::string> want = was; want.erase(want.begin() + removed);
        for (int i = 0; i < 3; ++i) CHECK(look(p, i) == want[size_t(i)], "without lane " << removed + 1 << ", lane " << i + 1 << ": " << look(p, i).substr(0, 40) << " | " << want[size_t(i)].substr(0, 40)); CHECK(!p.isLaneMuted(10), "the empty row is not muted"); P q; CHECK(open(q, songOf(p)), "opens"); for (int i = 0; i < 3; ++i) CHECK(look(q, i) == want[size_t(i)], "saved, too");
        int depth = 0; for (int s = 0; s < 128; ++s) depth += p.getVibratoDepth(s); CHECK((depth == 0) == (removed == 1), "the depth of VIBRATO goes only with its lane");
    }
}

// ---- the main window --------------------------------------------------------------------------------------------
namespace
{
struct Clock
{
    explicit Clock(double start = 1000.0) { PnordeMotion::testClock() = start; }
    ~Clock() { PnordeMotion::testClock() = -1.0; }
};
constexpr int leftButton = juce::ModifierKeys::leftButtonModifier, rightButton = juce::ModifierKeys::rightButtonModifier;
juce::MouseEvent at(juce::Component& e, juce::Point<float> where, juce::Point<float> from, int buttons = leftButton)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), where, juce::ModifierKeys(buttons), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &e, &e, now, from, now, 1, where != from };
}
void clickAt(juce::Component& c, juce::Point<float> where, int buttons = leftButton) { c.mouseDown(at(c, where, where, buttons)); c.mouseUp(at(c, where, where, buttons)); }
void showRow(Editor& e, int row)
{
    e.syncFromProcessor(true); e.syncCCVisibility(); e.resized();
    e.scrollY = e.targetScrollY = juce::jlimit(0.0f, e.maxScroll(), e.scrollY + e.rowTop(row) - e.getHeight() * 0.5f); e.resized();
}
PnordeCellWindow* cellWindow(Editor& e) { return dynamic_cast<PnordeCellWindow*>(e.cellWindow.getComponent()); }
void press(juce::Button& b) { if (b.isEnabled() && b.onClick) b.onClick(); }
juce::Image picture(juce::Component& e) { return e.createComponentSnapshot(e.getLocalBounds(), true, 1.0f, juce::SoftwareImageType()); }
void save(const juce::Image& image, const juce::File& folder, const juce::String& name)
{ folder.createDirectory(); const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out); }
int differing(const juce::Image& a, const juce::Image& b, juce::Rectangle<int> area)
{
    int n = 0; area = area.getIntersection(a.getBounds());
    for (int y = area.getY(); y < area.getBottom(); ++y) for (int x = area.getX(); x < area.getRight(); ++x)
    { const auto p = a.getPixelAt(x, y), q = b.getPixelAt(x, y); n += std::abs(p.getRed() - q.getRed()) + std::abs(p.getGreen() - q.getGreen()) + std::abs(p.getBlue() - q.getBlue()) > 12; }
    return n;
}
}

// d: the window of a cell, and the signs in the cells
static void theWindow()
{
    for (int theme : { 0, 5 })
    {
        forget(); Rig r(theme); auto& e = *r.editor; auto& p = r.p; p.setProgramLaneEnabled(true); p.setProgramLaneLength(16); for (int row = 0; row < 7; ++row) p.setLaneLength(row, 16); showRow(e, 0); e.scrollY = e.targetScrollY = 0.0f; e.resized(); r.head.info.setBpm(120.0);
        for (int row : { 0, 1, 2, 3, Editor::lanes })
        {
            const auto b = row == Editor::lanes ? e.programLaneCell(2) : e.cell(row, 2); if (b.getBottom() > e.getHeight() * 0.9f || b.getY() < e.getHeight() * 0.115f) continue;
            clickAt(e, b.getCentre(), rightButton); auto* w = cellWindow(e); CHECK(w != nullptr && w->laneRow() == row, "a right-click opens it, row " << row); if (w == nullptr) continue; const int s = w->storedStep(); const auto undos = e.undoStates.size();
            CHECK(w->timing.isVisible() == (row == 0), "TIMING only in SEQ"); CHECK(!w->normal.isEnabled(), "a new cell is normal"); CHECK(w->every[0].getToggleState() && !w->round[0].isVisible(), "every time");
            const auto area = e.popupOverlay->getPanelBounds(); CHECK(!area.toFloat().intersects(b), "it does not cover its cell: " << area.toString() << " / " << b.toString()); CHECK(e.getLocalBounds().contains(area), "inside the window");
            // CHANCE: works while you drag, one drag is one UNDO step
            w->chance.onDragStart(); for (int v : { 90, 70, 60 }) { w->chance.setValue(v, juce::sendNotificationSync); CHECK(p.getCellProbability(row, s) == v, "at once"); } w->chance.onDragEnd(); CHECK(e.undoStates.size() == undos + 1, "one step: " << e.undoStates.size() - undos); CHECK(w->normal.isEnabled(), "BACK TO NORMAL works now");
            CHECK(w->chance.getTextFromValue(60.0) == "60 %" && w->chance.getTextFromValue(100.0) == "ALWAYS" && w->chance.getTextFromValue(0.0) == "NEVER" && w->chance.getValueFromText("35%") == 35.0 && w->chance.getValueFromText("always") == 100.0, "the words");
            // PLAYS EVERY 4th, then also in round 1; the last bright box stays
            press(w->every[3]); CHECK(p.getCellRounds(row, s) == N::make(4, 8), "every 4th time: " << p.getCellRounds(row, s)); CHECK(w->round[3].isVisible() && w->round[3].getToggleState() && !w->round[0].getToggleState() && !w->round[4].isVisible(), "four boxes, the last is bright");
            press(w->round[0]); CHECK(p.getCellRounds(row, s) == N::make(4, 9), "1 and 4"); press(w->round[3]); press(w->round[0]); CHECK(p.getCellRounds(row, s) == N::make(4, 1) && w->round[0].getToggleState(), "the last one stays"); for (int i = 1; i < 4; ++i) press(w->round[size_t(i)]); CHECK(p.getCellRounds(row, s) == 0 && w->round[3].isVisible() && w->round[3].getToggleState(), "all four = every time, the boxes stay"); press(w->round[1]); CHECK(p.getCellRounds(row, s) == N::make(4, 13), "and one off again");
            CHECK(e.cellWords(row, s) == "60 % chance, in round 1, 3 and 4 of 4", e.cellWords(row, s)); CHECK(e.cellHint(row, s).contains("Now: 60 % chance"), "the tooltip: " << e.cellHint(row, s));
            if (row == 0)
            {
                w->timing.onDragStart(); w->timing.setValue(-20.0, juce::sendNotificationSync); w->timing.onDragEnd(); CHECK(p.getStepNudge(s) == -20, "early"); const double ms = p.getLaneStepBeats(0) * 500.0 * 0.2; CHECK(std::abs(e.nudgeMs(-20) + ms) < 1.0e-6, "in ms: " << e.nudgeMs(-20)); CHECK(e.cellWords(row, s).endsWith(e.nudgeWords(-20)) && e.nudgeWords(-20).endsWith("ms early"), e.cellWords(row, s));
                CHECK(std::abs(w->timing.getValueFromText(juce::String(ms, 2) + " ms late") - 20.0) < 0.6 && w->timing.getValueFromText("10 % early") == -10.0, "you can type it: " << w->timing.getValueFromText(juce::String(ms, 2) + " ms late"));
            }
            // UNDO while it is open: it follows
            const int before = int(e.undoStates.size()); e.undoEdit(); w = cellWindow(e); if (w != nullptr) { w->timerCallback(); CHECK(w->round[1].isVisible() == (row == 0) && w->every[0].getToggleState() == (row != 0), "it follows: " << e.cellWords(row, s)); } CHECK(int(e.undoStates.size()) == before - 1, "one back"); e.redoEdit(); if (cellWindow(e) == nullptr) clickAt(e, b.getCentre(), rightButton); w = cellWindow(e); CHECK(w != nullptr, "open"); if (w == nullptr) continue;
            press(w->normal); CHECK(p.getCellProbability(row, s) == 100 && p.getCellRounds(row, s) == 0 && (row != 0 || p.getStepNudge(s) == 0) && !w->normal.isEnabled() && e.cellWords(row, s).isEmpty(), "BACK TO NORMAL");
            // a right-click on another cell goes on with that one, a click beside it closes it
            const auto next = row == Editor::lanes ? e.programLaneCell(9) : e.cell(row, 9); if (!e.popupOverlay->getPanelBounds().toFloat().intersects(next)) { e.popupOverlay->mouseDown(at(*e.popupOverlay, next.getCentre(), next.getCentre(), rightButton)); pump(40); w = cellWindow(e); CHECK(w != nullptr && w->storedStep() == (row == Editor::lanes ? e.storedProgramStepAt(9) : e.storedStepAt(row, 9)), "the other cell"); }
            e.popupOverlay->mouseDown(at(*e.popupOverlay, { 700.0f, 20.0f }, { 700.0f, 20.0f })); pump(40); for (int i = 0; i < 30; ++i) e.timerCallback(); CHECK(cellWindow(e) == nullptr, "closed");
        }
        // it never covers its cell, whatever the size of the window
        for (const auto& size : { std::pair<int, int> { 1500, 900 }, { 1080, 660 }, { 1900, 1150 } }) for (int row = 0; row < 7; ++row)
        {
            e.setSize(size.first, size.second); showRow(e, row); for (int i : { 0, 7, 15 }) { const auto b = e.cell(row, i); clickAt(e, b.getCentre(), rightButton); auto* w = cellWindow(e); CHECK(w != nullptr, "open"); if (w == nullptr) continue; const auto area = e.popupOverlay->getPanelBounds(); CHECK(!area.toFloat().intersects(b) && e.getLocalBounds().contains(area), size.first << ", row " << row << ": " << area.toString() << " / " << b.toString()); e.dismissContainedPanel(); }
        }
    }
    // the signs: only in cells that have something to say, and inside the cell
    for (int theme : { 0, 1, 5 }) for (int columns : { 8, 16, 32 })
    {
        forget(); Rig r(theme); auto& e = *r.editor; auto& p = r.p; e.motion.on = false; e.setVisibleSteps(columns); e.scrollY = e.targetScrollY = 0.0f; e.syncFromProcessor(true); e.resized(); const auto clean = picture(e); const int s = e.storedStepAt(0, 2);
        const auto b = e.cell(0, 2); const auto box = b.getSmallestIntegerContainer().expanded(1); const auto test = [&](const char* what) { const auto now = picture(e); const int in = differing(clean, now, box), all = differing(clean, now, e.getLocalBounds()); CHECK(in > 20 && in == all, what << ", theme " << theme << ", " << columns << " columns: " << in << " points in the cell, " << all << " everywhere"); };
        p.setCellProbability(0, s, 50); test("chance"); p.setCellRounds(0, s, N::make(8, 0x81)); test("chance and rounds"); p.setStepNudge(s, -45); test("everything"); p.setCellProbability(0, s, 100); p.setCellRounds(0, s, 0); test("early"); p.setStepNudge(s, 45); test("late"); p.setStepNudge(s, 0); CHECK(differing(clean, picture(e), e.getLocalBounds()) == 0, "clean again");
    }
}


// n: the M of every lane
static void theMuteButtons()
{
    for (int theme : { 0, 1, 5 }) for (const auto& size : { std::pair<int, int> { 1500, 900 }, { 1080, 660 }, { 1900, 1150 } })
    {
        forget(); Rig r(theme); auto& e = *r.editor; auto& p = r.p; e.motion.on = false; e.setSize(size.first, size.second); p.setProgramLaneEnabled(true); chords(p, 2); p.addOptionalLane(0); p.addOptionalLane(4); p.addOptionalLane(rollType); showRow(e, 0); e.scrollY = e.targetScrollY = 0.0f; e.resized();
        for (int row = 0; row <= Editor::lanes + 1; ++row)
        {
            if (!e.rowVisible(row)) { CHECK(e.muteAt(e.muteButton(row).getCentre()) != row, "a hidden lane has none"); continue; }
            e.scrollY = e.targetScrollY = juce::jlimit(0.0f, e.maxScroll(), e.scrollY + e.visualLaneTop(row) - e.getHeight() * 0.5f); e.resized(); e.syncFromProcessor(true);
            const auto b = e.muteButton(row); CHECK(b.getWidth() >= 12.0f && b.getY() > e.visualLaneTop(row) && b.getBottom() < e.visualLaneTop(row) + e.getHeight() * 0.092f, "in its lane, row " << row << ": " << b.toString());
            CHECK(!b.intersects(e.laneMenuButton(row)), "beside the arrow"); if (row < Editor::lanes) CHECK(!b.intersects(e.lengthBox(row)) && b.getRight() < e.workLeft() + 210.0f, "beside the length");
            if (row == Editor::lanes + 1) { for (int m = 0; m < 3; ++m) CHECK(!b.intersects(e.chordModeBox(m).reduced(0.5f)), "beside the switch " << m); CHECK(!b.intersects(e.chordLengthBox()), "beside the length"); const auto fader = e.getLocalArea(e.chordFader.getParentComponent(), e.chordFader.getBounds()).toFloat(); CHECK(!e.chordFader.isVisible() || !b.intersects(fader), "above VOLUME: " << b.toString() << " / " << fader.toString()); }
            // a click: silent, one UNDO step, only this lane looks different
            const auto clean = picture(e); const int undos = int(e.undoStates.size()); CHECK(e.muteAt(b.getCentre()) == row && e.muteHint(row).startsWith("MUTE: "), e.muteHint(row)); clickAt(e, b.getCentre()); CHECK(p.isLaneMuted(row) && int(e.undoStates.size()) == undos + 1, "muted, row " << row); CHECK(e.muteHint(row).startsWith("This lane is muted"), "the words");
            const auto now = picture(e); const auto lane = juce::Rectangle<float>(0.0f, e.visualLaneTop(row), float(e.getWidth()), e.getHeight() * 0.098f).getSmallestIntegerContainer(); const int in = differing(clean, now, lane), all = differing(clean, now, e.getLocalBounds().withTrimmedTop(e.getHeight() / 9)), box = differing(clean, now, b.getSmallestIntegerContainer());      // not the header: UNDO wakes up there
             CHECK(in > 1500 && in == all && box > 80, "row " << row << ", theme " << theme << ": " << in << " points in the lane, " << all << " everywhere, " << box << " in the box");
            e.undoEdit(); CHECK(!p.isLaneMuted(row), "UNDO"); e.redoEdit(); CHECK(p.isLaneMuted(row), "REDO"); clickAt(e, b.getCentre()); CHECK(!p.isLaneMuted(row), "back"); e.undoStates.clear(); e.redoStates.clear(); e.updateUndoButtons();
            CHECK(!e.muteItemChosen(12, row) && e.muteItemChosen(50, row) && p.isLaneMuted(row), "the menu can do it, too"); p.setLaneMuted(0, true); CHECK(e.muteItemChosen(51, row) && !p.anyLaneMuted(), "all at once");
        }
    }
    // the DAW switches one while the window is open: the page sees it
    { forget(); Clock clock; Rig r(0); auto& e = *r.editor; e.timerCallback(); r.p.setLaneMuted(3, true); PnordeMotion::testClock() += 40.0; e.timerCallback(); CHECK(e.mutesSeen == 8, "seen: " << int(e.mutesSeen)); r.p.setLaneMuted(3, false); PnordeMotion::testClock() += 40.0; e.timerCallback(); CHECK(e.mutesSeen == 0, "and back"); }
    // what a generator writes is heard
    const auto muteAll = [](P& p) { for (int row = 0; row < P::muteRows; ++row) p.setLaneMuted(row, true); };
    { forget(); Composer c(pianoPop); auto& p = c.r.p; muteAll(p); c.press("APPLY"); pump(20); CHECK(!p.isLaneMuted(chordLane), "COMPOSITION: the chords"); for (int row : { 0, 2, 3, 6 }) CHECK(!p.isLaneMuted(row), "and what strikes them, row " << row); CHECK(p.isLaneMuted(8), "a lane it does not write stays muted"); }
    { forget(); Composer c(pianoPop); auto& p = c.r.p; muteAll(p); c.press("4  MELODY"); c.press("BOTH"); c.press("APPLY"); pump(20); CHECK(!p.isLaneMuted(chordLane), "BOTH: the chords"); for (int row = 0; row < 7; ++row) CHECK(!p.isLaneMuted(row), "BOTH: row " << row); }
    { forget(); Rig r(0); auto& p = r.p; muteAll(p); r.editor->applyFactoryPreset(0); for (int row : { 0, 1, 2, 5 }) CHECK(!p.isLaneMuted(row), "a built-in pattern, row " << row); CHECK(p.isLaneMuted(3), "not written"); }
    {
        forget(); Rig r(0); auto& p = r.p; r.editor->syncFromProcessor(true); auto list = r.editor->captureRhythmLanes(); muteAll(p); for (auto& l : list) l.selected = l.row == 0 || l.row == 2; r.editor->writeRhythmLanes(list); for (int row = 0; row < 7; ++row) CHECK(p.isLaneMuted(row) == (row != 0 && row != 2), "RHYTHM: only the lanes it writes, row " << row);
        muteAll(p); r.editor->quickRhythm(Editor::QuickRhythm::clocks, 1); for (int row = 0; row < 7; ++row) CHECK(p.isLaneMuted(row), "only lengths and speeds: still muted, row " << row); r.editor->quickRhythm(Editor::QuickRhythm::newLane, 2); for (int row = 0; row < 7; ++row) CHECK(p.isLaneMuted(row) == (row != 2), "a new pattern for one lane, row " << row);
    }
    // CHORD is taken away while it is muted: it does not come back silent
    { forget(); Rig r(0); chords(r.p, 0); r.p.setLaneMuted(chordLane, true); r.editor->hideChordLane(); CHECK(!r.p.isLaneMuted(chordLane), "off"); }
}

// ---- k: MUTATE. Other lanes change and come back; what was written is never touched ----------------------------
namespace
{
using M = PnordeMutate;
constexpr int mutateType = int(PnordeLane::Type::mutate);
// + ADD LANE > MUTATE with these cells. Each lasts a bar (division 5) or a beat (3).
int mutate(P& p, std::initializer_list<int> cells, int targets = M::usualTargets, int division = 5)
{
    const int row = p.addOptionalLane(mutateType); CHECK(row >= 7 && row == p.getMutateRow(), "MUTATE has a place: " << row); if (row < 0) return row;
    p.setLaneLength(row, int(cells.size())); p.setLaneDivision(row, division); int i = 0; for (int v : cells) p.setLaneValue(row, i++, v);
    p.setMutateTargets(targets); return row;
}
// Something in every kind of lane: the seven fixed ones, CHORD with STRUM, RATCHET, controllers, PAN, SUSTAIN.
void everything(P& p, int mode = 2)
{
    full(p); chords(p, mode); p.setStrumShown(true); for (int i = 0; i < 4; ++i) p.setStrumStep(i, PnordeStrum::pack(i * 9, 0));
    for (int type : { 0, 1, 2, 3, 4, 5, rollType })
    {
        const int row = p.addOptionalLane(type); p.setLaneLength(row, 12); p.setLaneDivision(row, type == rollType ? 1 : 2);
        for (int i = 0; i < 12; ++i) { p.setLaneValue(row, i, type == rollType ? (i % 3 == 0 ? 2 + i / 3 : 0) : type == 5 ? (i % 3 == 0 ? 100 : 0) : (i * 17 + type * 9) % 100); if (type == 3) p.setVibratoDepth(i, 30 + i); }
        if (type == rollType) { p.setRatchet({ true, 0, 0, 0, false, false }); PnordeRatchet::Own o; o.loud = 2; p.setRatchetCell(3, o); }
    }
    p.setPitchCellEnabled(5, false); p.setPitchCellEnabled(11, false);
}
// The notes of one bar, counted from its beginning.
std::vector<std::array<int, 3>> bar(const std::vector<Note>& all, int number, int bars = 1)
{ std::vector<Note> in; for (auto n : all) if (n.at > number * 4.0 - 1.0e-3 && n.at < (number + bars) * 4.0 - 1.0e-3) { n.at -= number * 4.0; in.push_back(n); } return struck(in); }
// Everything that is played instead of what was written: "lane:cell=value".
std::string sheet(const P& p) { std::string s; for (int t = 0; t < M::targetCount; ++t) for (int c = 0; c < 128; ++c) if (const int v = p.getMutation(t, c); v != M::asWritten) s += std::to_string(t) + ":" + std::to_string(c) + "=" + std::to_string(v) + " "; return s; }
// What the song says, without the numbers that change whenever a song is opened (a RESET is counted, the packed Quick Programs).
std::string entries(P& p) { std::string s; const auto x = xmlOf(songOf(p)); if (x != nullptr) for (int i = 0; i < x->getNumAttributes(); ++i) if (const auto n = x->getAttributeName(i); n != "pn_program_slot" && !n.startsWith("PnordeProgramSlot")) s += (n + "=" + x->getAttributeValue(i) + "\n").toStdString(); return s; }
int marks(const P& p, int target) { int n = 0; for (int c = 0; c < 128; ++c) n += p.getMutation(target, c) != M::asWritten; return n; }
// The same notes at the same time (to a hair), in whatever order they come.
void alike(const std::vector<Note>& a, const std::vector<Note>& b, const juce::String& what, double hair = 2.0e-4)
{
    std::map<int, std::vector<std::pair<double, int>>> x, y; for (const auto& n : a) x[n.key].push_back({ n.at, n.velocity }); for (const auto& n : b) y[n.key].push_back({ n.at, n.velocity }); CHECK(a.size() == b.size() && !a.empty(), what << ": " << a.size() << " and " << b.size() << " notes");
    for (auto& [key, l] : x)
    {
        auto& m = y[key]; if (l.size() != m.size()) { CHECK(false, what << ": key " << key << ", " << l.size() << " and " << m.size() << " times"); continue; }
        for (const auto& n : l) { const auto it = std::find_if(m.begin(), m.end(), [&](const auto& o) { return std::abs(n.first - o.first) <= hair && n.second == o.second; }); if (it == m.end()) { CHECK(false, what << ": key " << key << " at " << n.first << ", velocity " << n.second << ", is only in the first"); break; } m.erase(it); }
    }
}
std::vector<Note> clipNotes(P& p, int bars) { const auto clip = p.renderSequence(bars, 0); std::vector<Note> l; for (const auto& e : clip.events) if ((e.data[0] & 0xf0) == 0x90 && e.data[2] > 0) l.push_back({ e.beat, e.beat, e.data[1], e.data[2], 1 }); return l; }
std::vector<Note> played4(P& p) { Player play(p); play.play(16.0); play.stop(); return play.notes(); }
}
static void theMutation()
{
    // the dice: always the same, and fair
    { int hits = 0; for (int c = 0; c < 10000; ++c) { M::Dice a(7, 1, c / 100, c % 100), b(7, 1, c / 100, c % 100); const int v = a.below(100); CHECK(v == b.below(100) && v >= 0 && v < 100, "the same dice"); hits += v < 20; } CHECK(hits > 1800 && hits < 2200, "20 %: " << hits); }
    // SEQ: about as many hits as you wrote, however long it goes on. An empty lane stays empty
    for (int wrote : { 0, 1, 3, 7, 12, 16 }) for (int amount : { 10, 50, 100 })
    {
        std::array<int, 128> own {}; std::array<M::Cell, 128> now {}; now.fill(M::asWritten); for (int i = 0; i < wrote; ++i) own[size_t(i * 7 % 16)] = 1; M::Lane l; l.kind = M::gates; l.end = 16; l.high = 1; const M::Heights none; int different = 0; const int spare = juce::jmax(1, wrote * 3 / 10);
        for (int t = 0; t < 300; ++t)
        {
            M::change(l, amount, 5, t, none, [&](int c) noexcept { return own[size_t(c)]; }, [](int) noexcept { return true; }, [&](int c) noexcept { return now[size_t(c)]; }, [&](int c, M::Cell v) noexcept { now[size_t(c)] = v; }); int hits = 0;
            for (size_t c = 0; c < 128; ++c) { CHECK(now[c] == M::asWritten || (c < 16 && (now[c] == 0 || now[c] == 1) && now[c] != own[c]), "only what is different is noted, and only in the lane"); hits += (now[c] == M::asWritten ? own[c] : int(now[c])); different += now[c] != M::asWritten; }
            CHECK(wrote == 0 ? hits == 0 : hits >= juce::jmax(1, wrote - spare) && hits <= juce::jmin(16, wrote + spare), wrote << " hits, " << amount << " %: " << hits);
        }
        CHECK((different > 0) == (wrote > 0), wrote << " hits, " << amount << " %: it changes");
    }
    // + ADD LANE: one of them, eight bars, the first is what you wrote
    {
        P p; CHECK(p.getMutateRow() < 0 && p.roomForLane(mutateType) && !p.isMutated() && !p.isMutateLocked(), "none at first"); const int row = p.addOptionalLane(mutateType);
        CHECK(row >= 7 && p.getMutateRow() == row && p.isOptionalLaneEnabled(row) && p.getOptionalLaneType(row) == mutateType && p.hasActiveLaneType(mutateType) && !p.roomForLane(mutateType) && p.addOptionalLane(mutateType) < 0, "there is one, and only one"); CHECK(p.getLaneLength(row) == 8 && p.getLaneDivision(row) == 5 && p.getLaneValue(row, 0) == M::restore && p.getLaneValue(row, 1) == 20 && p.getLaneValue(row, 7) == 20 && p.getLaneValue(row, 8) == 0, "eight bars");
        CHECK(p.getMutateTargets() == 3, "SEQ and PITCH"); CHECK(p.mutateKind(row) == M::none && p.mutateKind(P::laneCount) == M::none && p.mutateKind(-1) == M::none && p.mutateKind(99) == M::none && p.mutateKind(M::chordTarget) == M::none, "what cannot change"); p.setMutateTargets(-1); CHECK(!((p.getMutateTargets() >> row) & 1) && !((p.getMutateTargets() >> 21) & 1), "never itself, never PROGRAM");
        p.setLaneValue(row, 2, 500); CHECK(p.getLaneValue(row, 2) == M::restore, "the highest number is RESTORE"); p.setLaneValue(row, 2, -5); CHECK(p.getLaneValue(row, 2) == 0, "the lowest is nothing"); CHECK(!p.setOptionalLaneType(row, 0) && p.getOptionalLaneType(row) == mutateType, "it cannot be turned into something else");
        CHECK(!p.setOptionalLaneType(p.addOptionalLane(0), mutateType), "and nothing else into it");
    }
    // every kind of lane changes all the time, for sixteen bars: what you wrote stays, byte for byte. Nothing hangs
    for (int mode : { 0, 1, 2 })
    {
        P p; everything(p, mode); const int row = mutate(p, { 100, 60, 100, 30 }, M::allTargets, 1); const auto song = songOf(p); Player play(p); std::array<int, M::targetCount> most {}; const auto look = p.copyLane(1);
        for (int k = 0; k < 64; ++k)
        {
            play.play(1.0, { 480, 64, 7, 2000 }); for (int t = 0; t < M::targetCount; ++t) most[size_t(t)] = juce::jmax(most[size_t(t)], marks(p, t));
            for (int t = 0; t < P::laneCount; ++t) for (int c = 0; c < 128; ++c)
            {
                const auto kind = p.mutateKind(t); if (p.getMutation(t, c) == M::asWritten) continue; CHECK(c < p.getLaneLength(t), "only in the lane: " << t << "/" << c); const int v = p.heardValue(t, c);
                const bool good = kind == M::gates ? p.heardGate(c) != p.getStepEnabled(c) : kind == M::pitches ? v >= -120 && v <= 120 && p.getPitchCellEnabled(c) : kind == M::octaves ? v >= -4 && v <= 4 : kind == M::places ? v >= 0 && v <= 127 : kind == M::rolls ? v >= 0 && v <= 8 : v >= (t == 2 || t == 3 ? 1 : 0) && v <= 100; CHECK(good, "row " << t << " cell " << c << ": " << v);
            }
            for (int c = 0; c < 4; ++c) { const int h = p.heardCell(M::chordTarget, c); CHECK(h >= 0 && h < 4 && p.getChordNoteCount(h) == (c == 1 ? 0 : 3), "a chord for a chord: " << c << " " << h); CHECK(p.heardCell(M::strumTarget, c) < 4, "a strum of the lane"); }
        }
        for (int t = 0; t < M::targetCount; ++t) CHECK((most[size_t(t)] > 0) == (p.mutateKind(t) != M::none), "lane " << t << " changes: " << most[size_t(t)]); play.stop(); CHECK(play.hanging() == 0, "nothing hangs"); CHECK(songOf(p) == song, "nothing you wrote has changed, mode " << mode); CHECK(p.copyLane(1).value == look.value && row > 0, "PITCH as it was");
        // the lane is taken away: every note is back
        P q; everything(q, mode); p.removeOptionalLane(row); CHECK(p.getMutateRow() < 0 && !p.isMutated() && sheet(p).empty(), "gone"); same(played(p), played(q), "as if it had never been there");
    }
    // RESTORE: exactly what you wrote. 0: nothing changes. Everything else is different, and the same again every time
    for (const auto& sizes : { std::initializer_list<int> { 480 }, { 64 }, { 7, 1000, 33 }, { 6000 } })
    {
        P a, b, c; full(a); full(b); full(c); mutate(a, { M::restore, 40, 40, 40 }); mutate(b, { M::restore, 60, 0, 0 }); Player one(a), two(b), clean(c); for (auto* x : { &one, &two, &clean }) { x->play(48.0, sizes); x->stop(); CHECK(x->hanging() == 0, "nothing hangs"); } const auto p = one.notes(), q = two.notes(), o = clean.notes(); const auto wrote = bar(o, 0); CHECK(wrote.size() == 11, "eleven notes: " << wrote.size());
        for (int n = 0; n < 12; ++n) { CHECK((bar(p, n) == wrote) == (n % 4 == 0), "bar " << n << ": only the first of four is what you wrote"); CHECK((bar(q, n) == wrote) == (n % 4 == 0), "bar " << n << ", then nothing changes"); if (n % 4 > 1) CHECK(bar(q, n) == bar(q, n - 1), "bar " << n << " repeats the one before"); if (n % 4 > 0) CHECK(!(bar(p, n) == bar(p, n - 1)), "bar " << n << " goes on changing"); }
        for (int seed : { 1, 2 }) { P d; full(d); mutate(d, { M::restore, 40, 40, 40 }); d.setMutateSeed(seed); Player again(d); again.play(48.0); again.stop(); CHECK((struck(again.notes()) == struck(p)) == (seed == 1), "the same dice, the same song; REROLL: another one " << seed); }
    }
    // it walks away from what you wrote little by little
    { P p; full(p); mutate(p, { M::restore, 15, 15, 15, 15, 15, 15, 15 }); int first = 0, last = 0; for (int seed = 1; seed <= 12; ++seed) { p.setMutateSeed(seed); Player play(p); play.play(4.5); first += marks(p, 0) + marks(p, 1); play.play(24.0); last += marks(p, 0) + marks(p, 1); play.stop(); } CHECK(first > 0 && last > first * 2, "different steps after one bar and after seven: " << first << " " << last); }
    // LOCK: it goes on exactly as it sounds now; saved and opened somewhere else, too. What you wrote is still there
    {
        P p, clean; full(p); full(clean); const auto wrote = p.copyLane(1).value; const int row = mutate(p, { M::restore, 40, 40, 40 }); Player play(p); play.play(11.0); p.setMutateLocked(true); const auto kept = sheet(p); CHECK(!kept.empty() && p.isMutateLocked(), "locked"); play.play(21.0); play.stop(); const auto all = play.notes(); for (int n = 3; n < 8; ++n) CHECK(bar(all, n) == bar(all, 2), "bar " << n << " is the locked one"); CHECK(sheet(p) == kept, "nothing has changed"); CHECK(!(bar(all, 2) == bar(all, 0)), "it is another version");
        const auto song = songOf(p); P q; CHECK(open(q, song) && q.isMutateLocked() && sheet(q) == kept && q.getMutateRow() == row, "saved with the song"); CHECK(q.copyLane(1).value == wrote && q.copyLane(0).value == clean.copyLane(0).value, "and what you wrote, too"); Player other(q); other.play(16.0); other.stop(); for (int n = 0; n < 4; ++n) CHECK(bar(other.notes(), n) == bar(all, 2), "it begins with the locked version, bar " << n); CHECK(entries(q) == entries(p), "saving it again: the same song"); alike(clipNotes(q, 4), other.notes(), "the clip is the locked version");
        // RESTORE by hand while it is locked: what you wrote, and it stays like that. Unlocked: it goes on from there
        q.restoreMutation(); other.again(); other.play(16.0); for (int n = 0; n < 4; ++n) CHECK(bar(other.notes(), n) == bar(all, 0), "locked on what you wrote, bar " << n); q.setMutateLocked(false); other.play(16.0); other.stop(); const auto more = other.notes(); CHECK(bar(more, 4) == bar(all, 0) && !(bar(more, 5) == bar(all, 0)) && bar(more, 8).empty(), "and it goes on"); CHECK(songOf(q) != song, "another song");
    }
    // LOCK before anything has changed; LOCK in the middle of a bar; a song that begins again while it is locked
    { P p, q; full(p); full(q); mutate(p, { M::restore, 40 }); p.setMutateLocked(true); Player play(p); play.play(16.0); play.stop(); CHECK(struck(play.notes()) == struck([&] { Player o(q); o.play(16.0); o.stop(); return o.notes(); }()), "locked from the start: what you wrote"); }
    { P p; full(p); mutate(p, { 60 }, 3, 3); Player play(p); play.play(5.3); p.setMutateLocked(true); const auto kept = sheet(p); play.play(3.0); play.stop(); play.again(); play.play(8.0); CHECK(sheet(p) == kept && !kept.empty(), "it begins again, still locked"); p.setMutateLocked(false); play.again(); play.play(0.5); play.stop(); CHECK(sheet(p) != kept, "unlocked: from the top it is what you wrote, then the first step changes it"); }
    // MUTATE is muted: you hear what you wrote; it goes on underneath
    {
        P p, q, all; for (auto* x : { &p, &q, &all }) full(*x); const int row = mutate(p, { M::restore, 40, 40, 40 }); mutate(all, { M::restore, 40, 40, 40 }); p.setLaneMuted(row, true); Player play(p), clean(q), whole(all); for (auto* x : { &play, &clean }) x->play(24.0); whole.play(32.0); same(play.heard, clean.heard, "MUTATE muted"); p.setLaneMuted(row, false); play.play(8.0); CHECK(bar(play.notes(), 7) == bar(whole.notes(), 7) && !(bar(play.notes(), 7) == bar(clean.notes(), 1)), "back, as if it had never been away");
        P r; full(r); const int again = mutate(r, { M::restore, 40, 40, 40 }); r.setLaneMuted(again, true); alike(clipNotes(r, 4), played4(q), "the clip of a muted MUTATE is what you wrote");
    }
    // you stop, and only then you find that you liked it: the last version is still there for LOCK. Without LOCK the song begins as you wrote it
    {
        P p, q; for (auto* x : { &p, &q }) { full(*x); mutate(*x, { M::restore, 40, 40, 40 }); } Player straight(q); straight.play(16.0); straight.stop(); const auto wrote = bar(straight.notes(), 0), third = bar(straight.notes(), 2); CHECK(!(wrote == third), "they are different");
        Player play(p); play.play(11.0); const auto heard = sheet(p); play.again(); CHECK(!heard.empty() && sheet(p) == heard && p.isMutated(), "after the stop it is still there"); play.play(4.0); CHECK(sheet(p).empty() && !p.isMutated(), "but the song begins with what you wrote"); play.again(); CHECK(sheet(p).empty(), "stopped in the first bar: nothing to keep");
        play.play(11.0); play.again(); p.setMutateLocked(true); CHECK(sheet(p) == heard, "LOCK after the stop"); play.play(8.0); play.stop(); CHECK(bar(play.notes(), 0) == third && bar(play.notes(), 1) == third, "and that is what it plays from now on"); p.setMutateLocked(false); play.again(); play.play(4.0); play.stop(); CHECK(bar(play.notes(), 0) == wrote, "open again: from the top, as you wrote it");
        play.again(); play.play(11.0); play.again(); CHECK(p.isMutated(), "changed"); p.requestSequenceReset(); play.block(480, false); CHECK(!p.isMutated() && sheet(p).empty(), "RESET: as you wrote it, at once"); p.setResetOnStop(false); play.play(11.0); play.stop(); const auto there = sheet(p); play.block(480); CHECK(!there.empty() && sheet(p) == there, "STOP: STAY goes on where it was");
    }
    // a clip has every lane, in whatever row it is. Only CHANNEL stays behind: the notes of a clip are all on one channel
    for (int others : { 0, 3, 5 })
    {
        P p; full(p); for (int type = 1; type <= others; ++type) p.addOptionalLane(type); const int roll = p.addOptionalLane(rollType); p.setRatchet({ true, 0, 0, 0, false, false }); p.setLaneLength(roll, 4); p.setLaneDivision(roll, 1); p.setLaneValue(roll, 0, 3); const int channel = p.addOptionalLane(int(PnordeLane::Type::midiChannel)); CHECK(roll >= 7 && channel >= 7, "both have a row"); for (int i = 0; i < 16; ++i) p.setLaneValue(channel, i, 5);
        Player play(p); play.play(16.0); play.stop(); for (const auto& n : play.notes()) CHECK(n.channel == 5, "live on channel 5"); CHECK(play.notes().size() > 44, "it rolls: " << play.notes().size()); alike(clipNotes(p, 4), play.notes(), "a clip with RATCHET in row " + juce::String(roll)); const auto clip = p.renderSequence(4, 0); for (const auto& e : clip.events) if ((e.data[0] & 0xe0) == 0x80) CHECK((e.data[0] & 15) == p.getDefaultMidiChannel() - 1, "the notes are on one channel: " << (e.data[0] & 15));
    }
    // only the lanes you chose change
    for (int t : { 0, 1, 2, 3, 4, 5, 6, int(M::chordTarget), int(M::strumTarget) })
    { P p; everything(p, 2); mutate(p, { 100 }, 1 << t, 3); Player play(p); play.play(8.0); for (int o = 0; o < M::targetCount; ++o) CHECK((marks(p, o) > 0) == (o == t), "only lane " << t << ", not " << o); p.setMutateTargets(0); CHECK(sheet(p).empty(), "taken off the list: as written at once"); play.play(2.0); CHECK(sheet(p).empty(), "and it stays so"); }
    // you change a step yourself: you hear what you wrote
    {
        P p; everything(p, 2); mutate(p, { 100, 0, 0, 0, 0, 0, 0, 0 }, M::allTargets, 5); Player play(p); play.play(1.0); int done = 0;
        for (int t = 1; t < P::laneCount; ++t) for (int c = 0; c < 16; ++c) if (p.getMutation(t, c) != M::asWritten) { p.setLaneValue(t, c, p.getLaneValue(t, c)); CHECK(p.getMutation(t, c) == M::asWritten && p.heardValue(t, c) == p.getLaneValue(t, c), "row " << t << " cell " << c); ++done; }
        for (int c = 0; c < 16; ++c) if (p.getMutation(0, c) != M::asWritten) { p.setStepEnabled(c, !p.getStepEnabled(c)); CHECK(p.heardGate(c) == p.getStepEnabled(c), "SEQ " << c); ++done; }
        for (int c = 0; c < 4; ++c) { p.setStrumStep(c, PnordeStrum::pack(3, 0)); CHECK(p.heardCell(M::strumTarget, c) == c, "STRUM"); if (c != 1) { std::array<int, 12> n {}; n.fill(-1); n[0] = 60; p.setChordNotes(c, n, 1); CHECK(p.heardCell(M::chordTarget, c) == c, "CHORD"); } } CHECK(done > 40, "many: " << done); CHECK(sheet(p).empty(), "all are written again: " << sheet(p));
    }
    // its own cells have a chance and every Nth time, a beginning, directions and a speed like all others
    { P p; full(p); const int row = mutate(p, { 60, 60 }, 3, 3); p.setCellProbability(row, 0, 0); p.setCellProbability(row, 1, 0); Player play(p); play.play(8.0); CHECK(sheet(p).empty(), "never"); p.setCellProbability(row, 1, 100); p.setCellRounds(row, 1, N::make(3, 4)); play.again(); std::vector<int> when; std::string before; for (int k = 0; k < 12; ++k) { play.play(1.0); if (sheet(p) != before) { when.push_back(k); before = sheet(p); } } CHECK((when == std::vector<int> { 5, 11 }), "step 2, every third time: " << when.size() << (when.empty() ? 0 : when[0])); }
    { P p; full(p); const int row = mutate(p, { M::restore, 50, 50, M::restore }, 3, 3); p.setLaneBegin(row, 1); Player play(p); play.play(0.5); CHECK(!sheet(p).empty(), "it begins at step 2"); play.play(2.0); CHECK(sheet(p).empty(), "then RESTORE: " << sheet(p)); play.play(1.0); CHECK(!sheet(p).empty(), "and step 2 again"); }
    // a reset of its lane, and a jump back with RESET ON STOP
    { P p; full(p); const int row = mutate(p, { M::restore, 50, 50, 50 }, 3, 3); Player play(p); play.play(2.5); CHECK(!sheet(p).empty(), "changed"); p.requestLaneReset(row); play.play(0.1); CHECK(sheet(p).empty(), "RESTART THIS LANE: step 1 is RESTORE"); play.play(1.0); CHECK(!sheet(p).empty(), "and on"); play.again(); play.play(0.5); CHECK(sheet(p).empty(), "from the top"); }
    // a chord that sounds when its cell changes is not cut or struck twice; the next one is the new one
    for (int mode : { 0, 2 }) { P p; full(p); chords(p, mode, 5); if (mode == 2) p.setLaneMuted(0, true); mutate(p, { 100, 100, 100 }, 1 << M::chordTarget, 3); Player play(p); play.play(64.0, { 480, 33, 700 }); play.stop(); CHECK(play.hanging() == 0, "mode " << mode << ": nothing hangs"); if (mode == 2) { std::map<int, int> at; for (const auto& n : play.notes()) if (n.key != 60 && n.end - n.at > 1.5) ++at[int(std::lround(n.at * 24.0))]; for (const auto& [t, n] : at) CHECK(t % 96 == 0 && n == 3, "chords begin on their own clock: " << t / 24.0 << ", " << n); CHECK(at.size() >= 8, "chords (the same one twice in a row goes on sounding): " << at.size()); } }
    // removing it gives back exactly the song you had, wherever it has found a place
    int places = 0; std::set<int> rows;
    for (int filled = 0; filled <= 14; ++filled)
    {
        P p; full(p); const int types[] { 5, 4, 3, 2, 1, 6, rollType, 0, 0, 0, 0, 0, 0, 0 }; for (int i = 0; i < filled; ++i) { const int row = p.addOptionalLane(types[i]); CHECK(row >= 7, "lane " << i); p.setLaneValue(row, 0, 5 + i); p.setLaneName(row, "LANE " + juce::String(i)); } const auto song = songOf(p); const bool room = p.roomForLane(mutateType); const int row = p.addOptionalLane(mutateType); CHECK(room == (row >= 7) && room == (filled < 14), filled << " lanes: room " << room << ", row " << row); if (row < 0) { CHECK(songOf(p) == song, "nothing has happened"); continue; }
        ++places; rows.insert(row); p.setMutateTargets(M::allTargets); p.setLaneValue(row, 1, 90); p.setLaneMuted(row, true); p.setLaneMuted(row, false); p.setCellRounds(row, 1, N::make(2, 1)); p.setLaneSwing(row, 60); p.setMutateSeed(99); Player play(p); play.play(9.0); play.stop(); p.setMutateLocked(true); p.removeOptionalLane(row); CHECK(songOf(p) == song, filled << " lanes: the same song again"); CHECK(p.addOptionalLane(mutateType) == row && !p.isMutateLocked() && p.getMutateSeed() == 1 && p.getMutateTargets() == 3 && p.getLaneValue(row, 1) == 20, "a new one is new");
    }
    CHECK(places == 14 && rows.size() >= 6, "places: " << places << ", rows: " << rows.size());
    // MUTATE sits on the last CC row: seven more knobs fit below it, the eighth does not. Taking one away moves the marks along
    {
        P p; full(p); for (int type : { 5, 4, 3, 2, 1, 6 }) p.addOptionalLane(type); const int row = p.addOptionalLane(mutateType); CHECK(row == 14, "the last CC row: " << row); int knobs = 0; for (; knobs < 9 && p.roomForLane(0); ++knobs) { const int r = p.addOptionalLane(0); CHECK(r == 7 + knobs, "a knob: " << r); p.setLaneLength(r, 8); for (int i = 0; i < 8; ++i) p.setLaneValue(r, i, knobs * 10 + i); } CHECK(knobs == 7 && p.addOptionalLane(0) < 0 && p.getMutateRow() == 14, "seven: " << knobs);
        for (int i = 0; i < 8; ++i) p.setLaneValue(row, i, i == 0 ? 100 : 0); p.setMutateTargets((1 << 8) | (1 << 10) | (1 << 13)); Player play(p); play.play(1.0); const auto look = [&](int r) { std::string s; for (int i = 0; i < 8; ++i) s += std::to_string(p.heardValue(r, i)) + ","; return s; }; const auto second = look(8), fourth = look(10), last = look(13); CHECK(marks(p, 8) > 0 && marks(p, 10) > 0 && marks(p, 13) > 0, "all three change");
        p.removeOptionalLane(9); CHECK(p.getMutateRow() == 14 && p.getMutateTargets() == ((1 << 8) | (1 << 9) | (1 << 12)), "the list moves along: " << p.getMutateTargets()); CHECK(look(8) == second && look(9) == fourth && look(12) == last && marks(p, 13) == 0 && marks(p, 10) == 0, "and what is heard"); play.play(1.0); p.removeOptionalLane(8); CHECK(p.getMutateTargets() == ((1 << 8) | (1 << 11)) && look(8) == fourth && look(11) == last, "once more"); CHECK(p.roomForLane(0), "room again");
    }
    // "write what I hear into the lanes": the lanes alone now play what was heard
    for (int mode : { 0, 1, 2 })
    {
        P p; everything(p, mode); const int row = mutate(p, { M::restore, 70, 0, 0 }, M::allTargets); { Player play(p); play.play(5.0); play.stop(); } CHECK(p.isMutated(), "changed"); p.setMutateLocked(true); const auto heard = played(p); CHECK(p.keepMutation() && !p.isMutated() && !p.keepMutation(), "written, once"); p.removeOptionalLane(row); same(played(p), heard, "mode " + juce::String(mode) + ": the lanes play it by themselves");
    }
    // saved and opened; an older PNORDE sees an empty row and plays what you wrote
    for (int round = 0; round < 12; ++round)
    {
        juce::Random dice(300 + round); P a; everything(a, round % 3); const int row = mutate(a, { M::restore, 30 + round, 5, 100 }, round % 2 ? int(M::allTargets) : 3 + (1 << M::chordTarget)); a.setMutateSeed(1 + dice.nextInt(5000)); a.setLaneDirection(row, round % 4); a.setLaneRotation(row, round % 3); a.setCellProbability(row, 1, 70); a.setCellRounds(row, 2, N::make(3, 5)); a.setLaneName(row, round % 2 ? "MY CHANGES" : ""); a.setLaneMuted(row, round == 5); const auto song = songOf(a);
        P b; everything(b, 0); mutate(b, { 100 }, 1, 1); { Player play(b); play.play(3.0); } CHECK(open(b, song) && entries(b) == entries(a) && sheet(b).empty() && b.getMutateRow() == row && b.getMutateTargets() == a.getMutateTargets() && b.getMutateSeed() == a.getMutateSeed() && b.getLaneName(row) == a.getLaneName(row), "round " << round << ": the same song"); for (int i = 0; i < 128; ++i) CHECK(b.getLaneValue(row, i) == a.getLaneValue(row, i), "cell " << i);
        Player x(a), y(b); x.again(); y.again(); x.play(32.0); y.play(32.0); same(x.heard, y.heard, "it plays the same");      // again(): a song that has just been opened ends all notes first
        // an older version: it does not know these entries. The row is not in use, everything else is there
        auto old = xmlOf(song); juce::StringArray ours; for (int i = 0; i < old->getNumAttributes(); ++i) if (old->getAttributeName(i).startsWith("PnordeMutate")) ours.add(old->getAttributeName(i)); CHECK(ours.contains("PnordeMutateRow") && ours.contains("PnordeMutateCells") && !ours.contains("PnordeMutateNow"), ours.joinIntoString(" ")); for (const auto& n : ours) old->removeAttribute(n);
        juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(*old, m); P c; CHECK(open(c, m) && c.getMutateRow() < 0 && !c.isOptionalLaneEnabled(row) && !c.hasActiveLaneType(mutateType), "the row is empty"); a.removeOptionalLane(row); Player u(a), v(c); u.again(); v.again(); u.play(16.0); v.play(16.0); same(u.heard, v.heard, "it plays what you wrote");
        // there the row gets another lane; back here both are there
        const int kinds[] { int(PnordeLane::Type::midiChannel), 0 }; const int added = c.addOptionalLane(kinds[round % 2]); if (added < 0) continue; c.setLaneValue(added, 0, 3); auto mixed = xmlOf(songOf(c)); const auto was = xmlOf(song); for (const auto& n : ours) mixed->setAttribute(n, was->getStringAttribute(n)); mixed->setAttribute("PnordeMutateRow", added); juce::MemoryBlock both; juce::AudioProcessor::copyXmlToBinary(*mixed, both);
        P d; CHECK(open(d, both), "it opens"); const int now = d.getMutateRow(); CHECK(d.isOptionalLaneEnabled(added) && d.getOptionalLaneType(added) == kinds[round % 2] && d.getLaneValue(added, 0) == 3, "the new lane is untouched"); CHECK(now != added && now >= 7 && d.getLaneLength(now) == 8, "MUTATE has moved to " << now); for (int i = 0; i < 128 && now > 0; ++i) CHECK(d.getLaneValue(now, i) == b.getLaneValue(row, i), "with its cells " << i);
    }
    // no row is free any more: every other lane is there, MUTATE is not
    { P p; full(p); mutate(p, { 50 }); const auto x = xmlOf(songOf(p)); P q; full(q); for (int type : { 5, 4, 3, 2, 1, 6, 0, 0, 0, 0, 0, 0, 0, 0 }) CHECK(q.addOptionalLane(type) >= 7, "full"); const auto song = songOf(q); auto y = xmlOf(song); for (int i = 0; i < x->getNumAttributes(); ++i) if (x->getAttributeName(i).startsWith("PnordeMutate")) y->setAttribute(x->getAttributeName(i), x->getAttributeValue(i)); juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(*y, m); P r; CHECK(open(r, m) && r.getMutateRow() < 0, "no room"); for (int row = 7; row < 21; ++row) CHECK(r.isOptionalLaneEnabled(row) && r.getOptionalLaneType(row) == q.getOptionalLaneType(row), "row " << row); }
    // damaged numbers
    for (const auto& [name, value] : std::vector<std::pair<juce::String, juce::String>> { { "PnordeMutateRow", "3" }, { "PnordeMutateRow", "99" }, { "PnordeMutateRow", "-7" }, { "PnordeMutateRow", "abc" }, { "PnordeMutateCells", "1,2,3" }, { "PnordeMutateCells", juce::String::repeatedString("9999999999,", 128) }, { "PnordeMutateCells", juce::String::repeatedString("-50,", 128) }, { "PnordeMutateLanes", "-1" }, { "PnordeMutateLanes", "99999999999" }, { "PnordeMutateSeed", "0" }, { "PnordeMutateSeed", "-99999999999" },
        { "PnordeMutateNow", "1:2=9999,0:300=1,99:1=1,-1:-1=-1,x,=,:,1:3=,0:1=1,2:5=-40,3:1=100,4:0=7,22:2=200,22:0=3,23:1=2,1:1=-32768" } })
    {
        P p; everything(p, 2); const int row = mutate(p, { 50, 50 }, M::allTargets, 3); { Player play(p); play.play(3.0); } p.setMutateLocked(true); auto x = xmlOf(songOf(p)); CHECK(x->hasAttribute("PnordeMutateNow"), "locked"); x->setAttribute(name, value); juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(*x, m); P q; CHECK(open(q, m), name << " = " << value << ": it still opens"); const int there = q.getMutateRow(); if (there >= 0) for (int i = 0; i < 128; ++i) { const int v = q.getLaneValue(there, i); CHECK(v >= 0 && v <= M::restore, "a cell: " << v); }
        CHECK(q.getMutateSeed() >= 1 && !((q.getMutateTargets() >> 21) & 1) && q.getMutateTargets() >= 0, "in range"); Player play(q); play.play(9.0, { 480, 100 }); play.stop(); CHECK(play.hanging() == 0, "it plays"); q.setMutateLocked(false); play.again(); play.play(9.0); play.stop(); CHECK(play.hanging() == 0 && row > 0, "unlocked, too");
        if (name == "PnordeMutateNow") { P r; open(r, m); CHECK(r.getMutation(1, 2) == M::asWritten && r.getMutation(0, 1) == 1 && r.getMutation(2, 5) == M::asWritten && r.getMutation(3, 1) == 100 && r.getMutation(4, 0) == M::asWritten && r.getMutation(M::chordTarget, 2) == M::asWritten && r.getMutation(M::chordTarget, 0) == 3 && r.getMutation(M::strumTarget, 1) == 2, "only what makes sense: " << sheet(r)); }
    }
    // every Quick Program has its own; a program without MUTATE plays what is written
    {
        P p; full(p); const int row = mutate(p, { M::restore, 60 }, 3, 3); Player play(p); play.play(1.5); CHECK(p.isMutated(), "changed"); p.selectProgram(1); pump(5); CHECK(p.getMutateRow() == row && !p.isMutated(), "an empty program begins as a copy, as it is written"); p.removeOptionalLane(row); play.play(4.0); CHECK(!p.isMutated(), "nothing there"); p.selectProgram(0); pump(5); CHECK(p.getMutateRow() == row && p.getLaneValue(row, 1) == 60, "and back"); for (int k = 0; k < 4 && !p.isMutated(); ++k) play.play(1.0); CHECK(p.isMutated(), "it changes again"); p.setMutateLocked(true); const auto kept = sheet(p); p.selectProgram(1); pump(5); CHECK(!p.isMutateLocked() && p.getMutateRow() < 0 && sheet(p).empty(), "not locked there"); p.selectProgram(0); pump(5); CHECK(p.isMutateLocked() && sheet(p) == kept, "still locked here, with its version: " << kept.size() << " " << sheet(p).size());
    }
    // the DAW can lock it, too: the last of all parameters
    { P p; juce::StringArray ids; for (auto* q : p.getParameters()) if (auto* named = dynamic_cast<juce::RangedAudioParameter*>(q)) ids.add(named->paramID); CHECK(ids[ids.size() - 1] == "pn_mutate_lock" && ids[ids.size() - 2] == "pn_lane_mute_22", "at the end of the list: " << ids[ids.size() - 1]); auto* q = p.parameters.getParameter("pn_mutate_lock"); q->setValueNotifyingHost(1.0f); CHECK(p.isMutateLocked(), "locked"); q->setValueNotifyingHost(0.0f); CHECK(!p.isMutateLocked(), "open"); }
    // the clip holds what you hear from the beginning: sixteen bars that evolve
    for (int mode : { 0, 1, 2 }) for (int nudged : { 0, 1 })
    { P p; everything(p, mode); mutate(p, { M::restore, 40, 20, 60, 30 }, M::allTargets, 5); if (nudged) for (int i = 1; i < 16; i += 3) p.setStepNudge(i, i % 2 ? 25 : -30); Player play(p); play.play(64.0); play.stop(); alike(clipNotes(p, 16), play.notes(), "the clip, mode " + juce::String(mode) + (nudged ? ", early and late" : ""), 1.0e-3); }
    // many random songs: the size of the blocks does not matter, nothing hangs, what is written stays
    juce::Random dice(2500); int notes = 0, changed = 0;
    for (int round = 0; round < 90; ++round)
    {
        P p; plain(p); for (int row = 0; row < 7; ++row) { p.setLaneLength(row, 1 + dice.nextInt(16)); p.setLaneDirection(row, dice.nextInt(4)); p.setLaneSwing(row, 50 + dice.nextInt(26)); if (dice.nextInt(4) == 0) p.setLaneBegin(row, dice.nextInt(p.getLaneLength(row))); }
        for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, dice.nextInt(3) > 0); p.setLaneValue(1, i, dice.nextInt(14) * 10 - 40); p.setLaneValue(2, i, 1 + dice.nextInt(100)); p.setLaneValue(3, i, 5 + dice.nextInt(95)); p.setLaneValue(5, i, dice.nextInt(4) == 0 ? 60 : 0); if (dice.nextInt(3) == 0) p.setStepNudge(i, dice.nextInt(91) - 45); }
        if (dice.nextInt(2) == 0) chords(p, dice.nextInt(3), 1 + dice.nextInt(5)); if (dice.nextInt(3) == 0) { const int r = p.addOptionalLane(rollType); p.setRatchet({ true, dice.nextInt(4), dice.nextInt(5), dice.nextInt(4), false, false }); for (int i = 0; i < 16; ++i) p.setLaneValue(r, i, dice.nextInt(4) == 0 ? 2 + dice.nextInt(7) : 0); }
        const int row = p.addOptionalLane(mutateType), length = 1 + dice.nextInt(6); p.setLaneLength(row, length); p.setLaneDivision(row, dice.nextInt(7)); p.setLaneTiming(row, dice.nextInt(3)); p.setLaneDirection(row, dice.nextInt(4)); for (int i = 0; i < length; ++i) p.setLaneValue(row, i, dice.nextInt(5) == 0 ? int(M::restore) : dice.nextInt(101)); p.setMutateTargets(dice.nextInt(M::allTargets)); p.setMutateSeed(1 + dice.nextInt(9999)); const auto song = songOf(p);
        const double bpm = 60.0 + dice.nextInt(120); Player a(p, bpm); a.play(16.0, { 480 }); changed += p.isMutated(); a.stop(); const auto one = a.notes(); CHECK(a.hanging() == 0, "song " << round << " hangs"); a.again(); a.play(16.0, { 64, 1111, 17, 512, 1 }); a.stop(); CHECK(a.hanging() == 0, "song " << round << " hangs with other blocks"); if (!one.empty() || !a.notes().empty()) alike(one, a.notes(), "song " + juce::String(round), 2.0e-3); notes += int(one.size()); CHECK(songOf(p) == song, "song " << round << ": written as before");
    }
    std::cout << "90 random songs with MUTATE, " << notes << " notes, " << changed << " changed at their end\n"; CHECK(notes > 1500 && changed > 40, "enough of them");
    // how much work it is: everything there is, 128 steps long, new ideas on every 1/16
    {
        P p; everything(p, 2); for (int row = 0; row < P::laneCount; ++row) if (row < 7 || p.isOptionalLaneEnabled(row)) p.setLaneLength(row, 128); p.setChordLaneLength(128); for (int s = 0; s < 128; ++s) { std::array<int, 12> n {}; n.fill(-1); for (int v = 0; v < 6; ++v) n[size_t(v)] = 40 + v * 5 + s % 7; p.setChordNotes(s, n, 6); } p.setStrumLength(128);
        const auto time = [&](bool with) { const int row = with ? mutate(p, { 100 }, M::allTargets, 1) : -1; Player play(p); double worst = 0.0, sum = 0.0; int blocks = 0; for (int k = 0; k < 4000; ++k) { const auto t = std::chrono::steady_clock::now(); play.block(128); const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t).count(); sum += us; ++blocks; worst = juce::jmax(worst, us); } if (with) p.removeOptionalLane(row); return std::make_pair(sum / blocks, worst); };
        const auto without = time(false), with = time(true); std::cout << "a block of 128 samples (2667 us of music): " << without.first << " us, worst " << without.second << "; with the biggest MUTATE there can be " << with.first << " us, worst " << with.second << "\n"; CHECK(with.first < 300.0, "fast enough: " << with.first);
    }
}


// ---- l: the MUTATE lane in the window -------------------------------------------------------------------------
namespace
{
// Menus are looked at here instead of on the screen.
struct Menus
{
    juce::StringArray texts; std::vector<int> ids; std::vector<bool> ticks, on; std::function<void(int)> chosen; int opened = 0;
    Menus() { Editor::menuForTests = [this](juce::PopupMenu& m, const std::function<void(int)>& f) { ++opened; texts.clear(); ids.clear(); ticks.clear(); on.clear(); chosen = f; for (juce::PopupMenu::MenuItemIterator it(m, true); it.next();) { const auto& i = it.getItem(); if (i.isSeparator) continue; texts.add(i.text); ids.push_back(i.isSectionHeader ? 0 : i.itemID); ticks.push_back(i.isTicked); on.push_back(i.isEnabled); } }; }
    ~Menus() { Editor::menuForTests = nullptr; }
    int find(const juce::String& start) const { for (int i = 0; i < texts.size(); ++i) if (texts[i].startsWith(start)) return i; return -1; }
    bool has(const juce::String& start) const { return find(start) >= 0; }
    void choose(const juce::String& start) { const int i = find(start); CHECK(i >= 0 && on[size_t(i)], "in the menu: " << start << " | " << texts.joinIntoString(" / ")); if (i >= 0) { const auto f = chosen; f(ids[size_t(i)]); } }
};
// JUCE uses the page's layers only when something else draws the editor, as the DAW's window does.
struct Holder final : juce::Component
{
    explicit Holder(Editor& e) { setSize(e.getWidth(), e.getHeight()); addAndMakeVisible(e); e.setTopLeftPosition(0, 0); }
    ~Holder() override { removeAllChildren(); }
   #if JUCE_MAC
    static inline bool byProcessor = true;                               // its own painter makes other edges and letters than JUCE, so nothing could be compared
   #else
    static inline bool byProcessor = false;                              // --processor yes: JUCE's own painter makes it, as on Linux, and not the graphics card
   #endif
    juce::Image picture() { return byProcessor ? createComponentSnapshot(getLocalBounds(), true, 1.0f, juce::SoftwareImageType()) : createComponentSnapshot(getLocalBounds(), true, 1.0f); }
};
// How many points differ, and by how much (pictures of the whole window, any kind of image).
std::pair<int, int> compared(const juce::Image& a, const juce::Image& b)
{
    int points = 0, most = 0; if (a.getBounds() != b.getBounds()) return { -1, 999 }; const juce::Image::BitmapData x(a, juce::Image::BitmapData::readOnly), y(b, juce::Image::BitmapData::readOnly);
    for (int r = 0; r < a.getHeight(); ++r) for (int c = 0; c < a.getWidth(); ++c) { const auto p = x.getPixelColour(c, r), q = y.getPixelColour(c, r); const int d = juce::jmax(std::abs(p.getRed() - q.getRed()), std::abs(p.getGreen() - q.getGreen()), std::abs(p.getBlue() - q.getBlue())); most = juce::jmax(most, d); points += d > 8; } return { points, most };
}
// Where the processor paints (Mac, Linux, --processor yes), the page is tried twice: painted by JUCE, and by PNORDE itself.
std::vector<bool> painters() { return Holder::byProcessor || PnordeGraphics::byProcessor() ? std::vector<bool> { false, true } : std::vector<bool> { false }; }
// The page as its layers show it, of which only the changed parts have been drawn, must look like a page that is drawn completely
// anew. own: PNORDE's own painter makes both, and they are the same. Else JUCE makes the second one, without any layers.
void lookAnew(Editor& e, Holder& h, bool own, const juce::String& what)
{
    const auto parts = h.picture(); if (own) e.layers->releaseResources(); else e.useLayers(false);
    const auto anew = h.picture(); if (!own) e.useLayers(true);
    const auto [points, most] = compared(parts, anew); juce::Rectangle<int> place;      // place: where they are different
    if (points > 40) for (int y = 0; y < anew.getHeight(); ++y) for (int x = 0; x < anew.getWidth(); ++x)
    {
        const auto a = parts.getPixelAt(x, y), b = anew.getPixelAt(x, y);
        if (juce::jmax(std::abs(a.getRed() - b.getRed()), std::abs(a.getGreen() - b.getGreen()), std::abs(a.getBlue() - b.getBlue())) > 8) place = place.isEmpty() ? juce::Rectangle<int>(x, y, 1, 1) : place.getUnion({ x, y, 1, 1 });
    }
    CHECK(points >= 0 && points <= (own ? 0 : 40) && most <= (own ? 1 : 24), what << ", painted by " << (own ? "PNORDE" : "JUCE") << ": " << points << " points, " << most << " in " << place.toString());
}
void dragAt(juce::Component& c, juce::Point<float> from, juce::Point<float> to, int buttons = leftButton)
{ c.mouseDown(at(c, from, from, buttons)); for (int i = 1; i <= 8; ++i) c.mouseDrag(at(c, from + (to - from) * (i / 8.0f), from, buttons)); c.mouseUp(at(c, to, from, buttons)); }
void playIn(Rig& r, double beats, double from = 0.0)
{ juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; r.head.info.setBpm(120.0); r.head.info.setIsPlaying(true); for (int i = 0; i < int(std::lround(beats * 50.0)); ++i) { r.head.info.setPpqPosition(from + i * 0.02); midi.clear(); r.p.processBlock(audio, midi); } }
void stopIn(Rig& r) { juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; r.head.info.setIsPlaying(false); r.p.processBlock(audio, midi); }
}
static void theMutateWindow()
{
    // + ADD LANE > MUTATE, UNDO and REDO
    {
        forget(); Menus menus; Rig r(0); auto& e = *r.editor; auto& p = r.p; e.addCCButton.onClick(); CHECK(menus.has("MUTATE  -  other lanes change"), "it is in the menu: " << menus.texts.joinIntoString(" / ")); CHECK(!e.mutateWhich.isVisible() && !e.mutateLockButton.isVisible(), "no controls without the lane"); menus.choose("MUTATE"); const int row = p.getMutateRow(); CHECK(row >= 7 && e.rowVisible(row), "it is there"); CHECK(e.mutateWhich.isVisible() && e.mutateLockButton.isVisible() && e.mutateReroll.isVisible() && e.mutateBack.isVisible() && !e.laneTypeSelect[row - 7].isVisible(), "with its own controls");
        CHECK(e.laneDisplayName(row) == "MUTATE", "its name: " << e.laneDisplayName(row)); e.addCCButton.onClick(); CHECK(menus.find("MUTATE") >= 0 && !menus.on[size_t(menus.find("MUTATE"))] && menus.texts[menus.find("MUTATE")].contains("already added"), "only one"); e.undoEdit(); CHECK(p.getMutateRow() < 0 && !e.mutateWhich.isVisible(), "UNDO: gone"); e.redoEdit(); CHECK(p.getMutateRow() == row && e.mutateWhich.isVisible(), "REDO: back"); press(e.deleteCC[row - 7]); pump(30); CHECK(p.getMutateRow() < 0 && !e.mutateWhich.isVisible() && !e.rowVisible(row), "X removes it"); e.undoEdit(); CHECK(p.getMutateRow() == row && p.getLaneValue(row, 0) == M::restore && p.getLaneValue(row, 1) == 20, "UNDO brings it back with its cells");
        for (int type : { 1, 2, 3, 4, 5, 6 }) p.addOptionalLane(type); while (p.roomForLane(0)) p.addOptionalLane(0); e.syncCCVisibility(); e.showAddLaneMenu(-1); const int cc = menus.find("CC MACRO"), roll = menus.find("RATCHET"); CHECK(cc >= 0 && !menus.on[size_t(cc)] && roll >= 0 && !menus.on[size_t(roll)] && menus.texts[roll].contains("no room"), "all rows are in use: " << menus.texts.joinIntoString(" / "));
    }
    // where everything is: in its lane, beside each other, in every size and theme
    for (int theme : { 0, 1, 5 }) for (const auto& size : { std::pair<int, int> { 1500, 900 }, { 1080, 660 }, { 1900, 1150 }, { 1280, 1100 } })
    {
        forget(); Rig r(theme); auto& e = *r.editor; auto& p = r.p; e.setSize(size.first, size.second); const int row = mutate(p, { M::restore, 20, 0, 100 }); showRow(e, row); const float h = float(e.getHeight()); const auto lane = juce::Rectangle<float>(e.gridStartX() - 2.0f, e.rowTop(row) - h * 0.0125f, float(e.getWidth()) - e.gridStartX(), h * 0.030f); juce::Rectangle<int> last;
        for (auto* c : std::initializer_list<juce::Component*> { &e.mutateWhich, &e.mutateLockButton, &e.mutateReroll, &e.mutateBack }) { const auto b = e.getLocalArea(c->getParentComponent(), c->getBounds()); CHECK(c->isVisible() && lane.contains(b.toFloat()), "above the cells: " << b.toString() << " / " << lane.toString()); CHECK(last.isEmpty() || (b.getX() >= last.getRight() + 4 && b.getY() == last.getY()), "side by side"); last = b; for (int i = 0; i < 16; ++i) CHECK(!b.toFloat().intersects(e.cell(row, i)), "not over a cell"); }
        CHECK(e.mutateWhich.getText() == "CHANGES: SEQ + PITCH", e.mutateWhich.getText()); CHECK(juce::GlyphArrangement::getStringWidthInt(e.themeLookAndFeel.getComboBoxFont(e.mutateWhich), e.mutateWhich.getText()) <= e.mutateWhich.getWidth() - 25, "the words fit: " << juce::GlyphArrangement::getStringWidthInt(e.themeLookAndFeel.getComboBoxFont(e.mutateWhich), e.mutateWhich.getText()) << " of " << e.mutateWhich.getWidth() - 25);
    }
    // which lanes change
    {
        forget(); Menus menus; Rig r(0); auto& e = *r.editor; auto& p = r.p; everything(p, 2); const int row = mutate(p, { M::restore, 50 }); showRow(e, row); e.mutateWhich.showPopup(); CHECK(menus.opened == 1 && menus.has("SEQ") && menus.has("PITCH") && menus.has("CHORD") && menus.has("STRUM") && menus.has("RATCHET") && !menus.has("MUTATE") && !menus.has("PROGRAM"), "every lane that can change: " << menus.texts.joinIntoString(" / ")); CHECK(menus.ticks[size_t(menus.find("SEQ"))] && menus.ticks[size_t(menus.find("PITCH"))] && !menus.ticks[size_t(menus.find("VELOCITY"))], "ticks");
        menus.choose("CHORD"); CHECK(p.getMutateTargets() == (3 | (1 << M::chordTarget)) && menus.opened == 2 && menus.ticks[size_t(menus.find("CHORD"))], "CHORD too; the list stays open"); CHECK(e.mutateWhich.getText() == "CHANGES: SEQ + PITCH + CHORD" || e.mutateWhich.getText() == "CHANGES: 3 LANES", e.mutateWhich.getText()); e.undoEdit(); CHECK(p.getMutateTargets() == 3 && e.mutateWhich.getText() == "CHANGES: SEQ + PITCH", "one UNDO step: " << e.mutateWhich.getText()); menus.choose("PITCH"); menus.choose("SEQ"); CHECK(p.getMutateTargets() == 0 && e.mutateWhich.getText() == "CHANGES: CHOOSE LANES" && !e.mutateReroll.isEnabled(), "none: " << e.mutateWhich.getText()); menus.choose("All of them"); int n = 0; for (int t = 0; t < M::targetCount; ++t) n += ((p.getMutateTargets() >> t) & 1) && p.mutateKind(t) != M::none; CHECK(n == 16 && e.mutateWhich.getText() == "CHANGES: 16 LANES", "all: " << n << " " << e.mutateWhich.getText()); e.showMutateLanes(); menus.choose("Only SEQ + PITCH"); CHECK(p.getMutateTargets() == 3, "and back"); const int count = menus.opened; menus.chosen(0); CHECK(p.getMutateTargets() == 3 && menus.opened == count, "clicked beside it: closed");
        // a lane that is hidden is not in the list, and not in the text
        e.mutateDo([&] { p.setMutateTargets(3 | (1 << M::chordTarget)); }); e.hideChordLane(); e.timerCallback(); CHECK(e.mutateWhich.getText() == "CHANGES: SEQ + PITCH", "without CHORD: " << e.mutateWhich.getText()); e.showMutateLanes(); CHECK(!menus.has("CHORD") && !menus.has("STRUM"), "not in the list");
    }
    // a click on a cell opens its list; a drag sets any amount; a double-click changes nothing
    for (int columns : { 8, 16, 32 })
    {
        forget(); Menus menus; Rig r(0); auto& e = *r.editor; auto& p = r.p; const int row = mutate(p, { M::restore, 20, 0, 100, 35, 60, 7, 80 }); e.setVisibleSteps(columns); showRow(e, row); const auto cellOf = [&](int s) { return e.cell(row, s).getCentre(); }; const auto undos = [&] { return int(e.undoStates.size()); }; const int u = undos();
        clickAt(e, cellOf(1)); CHECK(menus.opened == 1 && menus.texts[0] == "WHEN STEP 2 BEGINS" && menus.has("BACK TO WHAT I WROTE") && menus.has("Nothing changes") && menus.has("Half of it changes"), "the list: " << menus.texts.joinIntoString(" / ")); CHECK(undos() == u && p.getLaneValue(row, 1) == 20, "nothing has changed yet"); int ticked = 0; for (const bool t : menus.ticks) ticked += t; CHECK(ticked == 0, "20 % is not in the list"); menus.choose("Half of it changes"); CHECK(p.getLaneValue(row, 1) == 50 && undos() == u + 1, "chosen, one UNDO step"); clickAt(e, cellOf(1)); CHECK(menus.ticks[size_t(menus.find("Half of it"))], "now it is ticked"); menus.choose("BACK TO"); CHECK(p.getLaneValue(row, 1) == M::restore, "RESTORE"); menus.choose("Nothing changes"); CHECK(p.getLaneValue(row, 1) == 0, "nothing"); e.undoEdit(); e.undoEdit(); e.undoEdit(); CHECK(p.getLaneValue(row, 1) == 20, "UNDO three times"); clickAt(e, cellOf(0)); CHECK(menus.ticks[size_t(menus.find("BACK TO"))], "the first one is RESTORE");
        const int before = menus.opened; const auto c = cellOf(4); dragAt(e, c, c.translated(0.0f, -40.0f)); CHECK(menus.opened == before && p.getLaneValue(row, 4) > 40 && p.getLaneValue(row, 4) <= 100, "a drag: " << p.getLaneValue(row, 4)); dragAt(e, c, c.translated(0.0f, -900.0f)); CHECK(p.getLaneValue(row, 4) == 100, "never higher than 100: " << p.getLaneValue(row, 4)); dragAt(e, c, c.translated(0.0f, 900.0f)); CHECK(p.getLaneValue(row, 4) == 0, "nor lower than 0: " << p.getLaneValue(row, 4));
        const auto z = cellOf(0); dragAt(e, z, z.translated(0.0f, -30.0f)); CHECK(p.getLaneValue(row, 0) > 5 && p.getLaneValue(row, 0) < 100, "a RESTORE cell begins at 0: " << p.getLaneValue(row, 0)); e.undoEdit(); CHECK(p.getLaneValue(row, 0) == M::restore, "UNDO"); e.mouseDown(at(e, z, z)); e.mouseDrag(at(e, z.translated(0.0f, -40.0f), z)); CHECK(p.getLaneValue(row, 0) < 101, "on its way"); e.mouseDrag(at(e, z, z)); e.mouseUp(at(e, z, z)); CHECK(p.getLaneValue(row, 0) == M::restore && menus.opened == before, "back where it began: RESTORE again, no list");
        e.mouseDoubleClick(at(e, cellOf(3), cellOf(3))); CHECK(p.getLaneValue(row, 3) == 100, "a double-click changes nothing"); clickAt(e, cellOf(3), leftButton | juce::ModifierKeys::shiftModifier); CHECK(menus.opened == before, "with SHIFT it is no click"); clickAt(e, cellOf(3), rightButton); auto* w = cellWindow(e); CHECK(w != nullptr && w->laneRow() == row && !w->timing.isVisible(), "a right-click: its window"); if (w != nullptr) CHECK(w->sitsOut().contains("nothing changes"), w->sitsOut()); e.dismissContainedPanel();
        // drawing across cells with ALT
        if (columns == 16) { const auto a = cellOf(5), b = cellOf(7); const int alt = leftButton | juce::ModifierKeys::altModifier; e.mouseDown(at(e, a, a, alt)); for (int i = 1; i <= 20; ++i) e.mouseDrag(at(e, a + (b - a) * (i / 20.0f), a, alt)); e.mouseUp(at(e, b, a, alt)); CHECK(p.getLaneValue(row, 6) == 60 && p.getLaneValue(row, 7) == 60, "ALT: " << p.getLaneValue(row, 6) << " " << p.getLaneValue(row, 7)); e.mouseDown(at(e, z, z, alt)); for (int i = 1; i <= 20; ++i) e.mouseDrag(at(e, z + (cellOf(2) - z) * (i / 20.0f), z, alt)); e.mouseUp(at(e, cellOf(2), z, alt)); CHECK(p.getLaneValue(row, 0) == M::restore && p.getLaneValue(row, 1) == M::restore && p.getLaneValue(row, 2) == M::restore, "ALT from a RESTORE cell: " << p.getLaneValue(row, 1) << " " << p.getLaneValue(row, 2)); }
        CHECK(menus.opened == before, "no list has opened by itself");
    }
    CHECK(Editor::draggedMutate(101, 0) == 101 && Editor::draggedMutate(101, 5) == 5 && Editor::draggedMutate(101, -5) == 0 && Editor::draggedMutate(50, 60) == 100 && Editor::draggedMutate(50, 0) == 50, "the numbers of a drag");
    // LOCK, REROLL, RESTORE; the lane's menu; "write it into the lanes"
    {
        forget(); Menus menus; Clock clock; Rig r(0); auto& e = *r.editor; auto& p = r.p; full(p); const int row = mutate(p, { M::restore, 70, 70, 70 }); showRow(e, row); const auto tick = [&] { PnordeMotion::testClock() += 40.0; e.timerCallback(); }; tick(); CHECK(!e.mutateBack.isEnabled() && e.mutateReroll.isEnabled() && e.mutateLockButton.getButtonText() == "LOCK", "nothing has changed yet"); playIn(r, 5.0); tick(); CHECK(p.isMutated() && e.mutateBack.isEnabled(), "now RESTORE can be pressed"); const auto wrote = p.copyLane(1).value;
        press(e.mutateLockButton); CHECK(p.isMutateLocked() && e.mutateLockButton.getButtonText() == "LOCKED" && e.mutateLockButton.getToggleState() && !e.mutateReroll.isEnabled(), "LOCK"); const auto kept = sheet(p); e.undoEdit(); CHECK(!p.isMutateLocked() && e.mutateLockButton.getButtonText() == "LOCK", "UNDO"); e.redoEdit(); CHECK(p.isMutateLocked() && sheet(p) == kept, "REDO: locked with the same version"); press(e.mutateBack); CHECK(!p.isMutated() && p.isMutateLocked(), "RESTORE: what you wrote, still locked"); e.undoEdit(); CHECK(sheet(p) == kept, "UNDO brings the locked version back"); press(e.mutateLockButton); CHECK(!p.isMutateLocked(), "open again");
        const int seed = p.getMutateSeed(); press(e.mutateReroll); CHECK(p.getMutateSeed() != seed, "REROLL"); playIn(r, 5.0, 5.0); CHECK(p.isMutated() && sheet(p) != kept, "another version"); stopIn(r); press(e.mutateReroll); CHECK(!p.isMutated(), "REROLL while nothing plays: worked out with the next PLAY");
        // the menu of the lane
        playIn(r, 5.0); tick(); e.showLaneDirectionMenu(row); CHECK(menus.has("Which lanes it changes") && menus.has("Lock what I hear") && menus.has("Reroll") && menus.has("Restore what I wrote") && menus.has("Write what I hear") && !menus.has("New pattern") && !menus.has("Vary this") && !menus.has("Swing"), "its menu: " << menus.texts.joinIntoString(" / ")); menus.choose("Which lanes"); CHECK(menus.has("THESE LANES CHANGE"), "the list"); e.showLaneDirectionMenu(row); menus.choose("Lock what"); CHECK(p.isMutateLocked(), "locked"); e.showLaneDirectionMenu(row); CHECK(menus.ticks[size_t(menus.find("Lock what"))] && !menus.on[size_t(menus.find("Reroll"))], "ticked, no REROLL"); menus.choose("Lock what"); e.showLaneDirectionMenu(1); CHECK(menus.has("New pattern") && !menus.has("Which lanes it changes"), "other lanes are as before");
        const auto heard = sheet(p); e.showLaneDirectionMenu(row); menus.choose("Write what I hear"); CHECK(e.askBox.open() && p.copyLane(1).value == wrote, "it asks first"); e.askBox.choose(2); CHECK(!e.askBox.open() && p.copyLane(1).value == wrote && sheet(p) == heard, "CANCEL"); e.askToKeepMutation(); e.askBox.choose(0); CHECK(p.isMutateLocked() && p.copyLane(1).value == wrote && sheet(p) == heard, "LOCK keeps both"); std::vector<int> now; for (int i = 0; i < 16; ++i) now.push_back(p.heardValue(1, i) + (p.heardGate(i) ? 1000 : 0)); const int undos = int(e.undoStates.size()); e.askToKeepMutation(); e.askBox.choose(1); CHECK(!p.isMutated() && !p.isMutateLocked() && !(p.copyLane(1).value == wrote) && int(e.undoStates.size()) == undos + 1, "REPLACE"); for (int i = 0; i < 16; ++i) CHECK(p.getLaneValue(1, i) + (p.getStepEnabled(i) ? 1000 : 0) == now[size_t(i)], "cell " << i << " is what was heard"); e.undoEdit(); CHECK(p.copyLane(1).value == wrote && sheet(p) == heard && p.isMutateLocked(), "UNDO brings what you wrote back"); e.askToKeepMutation(); CHECK(e.askBox.open(), "again"); e.askBox.choose(2); press(e.mutateBack); e.askToKeepMutation(); CHECK(!e.askBox.open(), "nothing to write");
    }
    // the words: what a cell does, what a changed step plays now
    {
        forget(); Rig r(0); auto& e = *r.editor; auto& p = r.p; everything(p, 2); const int row = mutate(p, { M::restore, 20, 0 }, M::allTargets); showRow(e, row); CHECK(e.mutateCellHint(0).contains("back to what you wrote") && e.mutateCellHint(1).contains("20 %") && e.mutateCellHint(2).contains("nothing changes"), "the cells"); CHECK(e.cellHint(row, 1).contains("how often it works"), e.cellHint(row, 1)); CHECK(e.muteHint(row).contains("plays what you wrote"), e.muteHint(row));
        CHECK(e.mutateWords(1, 0).isEmpty(), "nothing to say"); p.setLaneValue(row, 1, 100); playIn(r, 6.0); int said = 0; for (int t = 0; t < M::targetCount; ++t) for (int c = 0; c < 16; ++c) if (p.getMutation(t, c) != M::asWritten) { const auto s = e.mutateWords(t, c); CHECK(s.startsWith(" MUTATE plays ") && s.endsWith(" here now.") && s.length() > 22 && !s.contains("  "), "lane " << t << ": " << s); ++said; } CHECK(said > 100, "many: " << said); p.setLaneMuted(row, true); for (int c = 0; c < 16; ++c) CHECK(e.mutateWords(1, c).isEmpty(), "muted: silent"); p.setLaneMuted(row, false);
        for (int c = 0; c < 16; ++c) if (p.getMutation(1, c) != M::asWritten) CHECK(e.heardText(1, c).getDoubleValue() > -12.1 && e.heardText(1, c).contains("."), "PITCH: " << e.heardText(1, c)); CHECK(e.heardText(0, 0) == (p.heardGate(0) ? "ON" : "OFF"), "SEQ");
    }
    // RHYTHM leaves the lane alone, and the lights behind the page live with it
    { forget(); Rig r(0); auto& e = *r.editor; auto& p = r.p; full(p); const int row = mutate(p, { M::restore, 50, 60 }); e.syncFromProcessor(true); auto list = e.captureRhythmLanes(); for (const auto& l : list) CHECK(l.row != row, "not in RHYTHM"); const auto cells = p.copyLane(row).value; for (auto kind : { Editor::QuickRhythm::clocks, Editor::QuickRhythm::newLane, Editor::QuickRhythm::varyLane }) e.quickRhythm(kind, 0); CHECK(p.copyLane(row).value == cells && p.getLaneDivision(row) == 5 && p.getLaneLength(row) == 3, "untouched"); p.setPsychedelicEnabled(true); p.setPsychedelicIntensity(80); playIn(r, 6.0); for (int i = 0; i < 20; ++i) { e.timerCallback(); e.animationTick(); } picture(e); }
    // every changed step has a frame, and a strip with what it plays. Nothing else on the page is different
    for (int theme : { 0, 1, 5, 9 }) for (int columns : { 8, 16, 32 })
    {
        forget(); Rig r(theme); auto& e = *r.editor; auto& p = r.p; e.motion.on = false; if (theme == 9) p.setDarknessPercent(70); everything(p, 2); p.setLaneLength(1, 14); const int row = mutate(p, { 60 }, M::allTargets); e.setVisibleSteps(columns); playIn(r, 0.5); p.setMutateLocked(true); CHECK(p.isMutated(), "changed"); const auto hue = e.cellColour(row); int looked = 0, left = 0;
        const auto one = [&](int target, int step, juce::Rectangle<float> b, const juce::Image& clean, const juce::Image& now)
        {
            if (b.getY() - 6.0f < e.getHeight() * 0.112f || b.getBottom() + 6.0f > e.getHeight() * 0.915f) return; const bool changed = p.getMutation(target, step) != M::asWritten; const auto edge = b.expanded(0.5f); int lit = 0, points = 0; const auto ink = PnordeStyle::readableOn(themes[theme].paper.interpolatedWith(juce::Colours::black, e.cellsDimmed()), hue, 3.6f);
            for (int side = 0; side < 4; ++side) for (float along = 0.25f; along < 0.8f; along += 0.05f) { const auto q = side < 2 ? juce::Point<float>(edge.getX() + edge.getWidth() * along, side == 0 ? edge.getY() : edge.getBottom()) : juce::Point<float>(side == 2 ? edge.getX() : edge.getRight(), edge.getY() + edge.getHeight() * along); int best = 999; for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy) { const auto c = now.getPixelAt(int(q.x) + dx, int(q.y) + dy); best = juce::jmin(best, std::abs(c.getRed() - ink.getRed()) + std::abs(c.getGreen() - ink.getGreen()) + std::abs(c.getBlue() - ink.getBlue())); } ++points; lit += best < 60; }
            const int in = differing(clean, now, b.reduced(2.0f).toNearestInt()); if (changed) { ++looked; CHECK(lit >= points * 3 / 4, "theme " << theme << ", " << columns << " columns, lane " << target << " step " << step << ": a frame all around, " << lit << " of " << points); CHECK(in > 12, "and what it plays: " << in); } else { ++left; CHECK(in == 0, "lane " << target << " step " << step << " is as it was: " << in); }
        };
        for (int top = 0; top <= 6; ++top)
        {
            const float where = e.maxScroll() * float(top) / 6.0f; e.scrollY = e.targetScrollY = where; e.syncFromProcessor(true); e.resized(); const auto now = picture(e); const auto song = songOf(p); p.restoreMutation(); const auto clean = picture(e); CHECK(open(p, song), "back"); e.syncFromProcessor(true);
            for (int target = 0; target < P::laneCount; ++target) if (e.rowVisible(target) && p.mutateKind(target) != M::none) for (int i = 0; i < juce::jmin(columns, p.getLaneLength(target)); ++i) one(target, e.storedStepAt(target, i), e.cell(target, i), clean, now);
            for (int i = 0; i < 4; ++i) { one(M::chordTarget, i, e.chordCell(i), clean, now); one(M::strumTarget, i, e.strumCell(i), clean, now); }
        }
        CHECK(looked > 60 && left > 40, "looked at " << looked << " changed steps and " << left << " others"); p.setLaneMuted(row, true); const auto muted = picture(e); p.restoreMutation(); CHECK(differing(muted, picture(e), e.getLocalBounds().withTrimmedTop(e.getHeight() / 9).withTrimmedBottom(e.getHeight() / 10)) < 900, "MUTATE muted: no frames");
    }
    // the page draws only what has changed, and it looks like a page drawn completely anew
    for (const bool own : painters()) for (int theme : { 0, 5 }) for (const bool lights : { false, true })
    {
        PnordeLayers::quickPainter() = own;
        forget(); Rig r(theme); auto& e = *r.editor; Holder h(e); Clock clock; auto& p = r.p; everything(p, 2); p.setExperimentalLightsEnabled(lights); p.setDarknessPercent(lights ? 45 : 0); p.setPsychedelicEnabled(true); p.setPsychedelicIntensity(20); const int row = mutate(p, { M::restore, 50, 60, 0 }, M::allTargets, 3); p.setAnimationsEnabled(false); e.syncFromProcessor(true); e.resized();
        const auto go = [&](double beats, double from) { playIn(r, beats, from); for (int i = 0; i < 40; ++i) { PnordeMotion::testClock() += 40.0; e.timerCallback(); e.animationTick(); h.picture(); } };
        const auto same = [&](const char* what) { lookAnew(e, h, own, what + juce::String(", theme ") + juce::String(theme) + ", lights " + juce::String(int(lights))); };
        go(0.5, 0.0); CHECK(e.layers != nullptr, "layers"); same("what you wrote"); go(1.0, 0.5); CHECK(p.isMutated(), "changed"); same("changed"); h.picture(); const int ground = e.layers->timesDrawn(PnordeLayers::back); go(1.0, 1.5); CHECK(e.layers->timesDrawn(PnordeLayers::back) == ground, "the background is kept"); same("changed again"); press(e.mutateBack); for (int i = 0; i < 10; ++i) { PnordeMotion::testClock() += 40.0; e.timerCallback(); h.picture(); } same("RESTORE"); go(2.5, 2.5); p.setLaneMuted(row, true); for (int i = 0; i < 10; ++i) { PnordeMotion::testClock() += 40.0; e.timerCallback(); h.picture(); } same("muted"); p.setLaneMuted(row, false); for (int i = 0; i < 10; ++i) { PnordeMotion::testClock() += 40.0; e.timerCallback(); h.picture(); } same("heard again");
    }
    PnordeLayers::quickPainter() = false;
    // your DAW opens another song while the window is open; another Quick Program
    { forget(); Clock clock; Rig r(0); auto& e = *r.editor; auto& p = r.p; const auto empty = songOf(p); const auto tick = [&] { for (int i = 0; i < 4; ++i) { PnordeMotion::testClock() += 40.0; e.timerCallback(); } }; mutate(p, { M::restore, 50 }); tick(); CHECK(e.mutateWhich.isVisible(), "added from outside: seen"); const auto with = songOf(p); CHECK(open(p, empty), "a song without it"); tick(); CHECK(!e.mutateWhich.isVisible() && !e.mutateBack.isVisible(), "gone"); CHECK(open(p, with), "with it"); tick(); CHECK(e.mutateWhich.isVisible() && e.mutateWhich.getText() == "CHANGES: SEQ + PITCH", "back"); }
}


// s: what you see when cells sit out: pale cells, SEQ says that it rests, the window warns, and there is a way back
static void theSafetySigns()
{
    // a fast SEQ of 4 steps (one round = one beat), every step only every 4th time
    const auto rests = [](P& p) { plain(p); p.setLaneLength(0, 4); for (int i = 0; i < 4; ++i) { p.setStepEnabled(i, true); p.setCellRounds(0, i, N::make(4, 8)); } };
    for (const bool own : painters()) for (int theme : { 0, 5 }) for (const bool lights : { false, true })
    {
        PnordeLayers::quickPainter() = own;
        forget(); Rig r(theme); auto& e = *r.editor; Holder h(e); Clock clock; auto& p = r.p; rests(p); p.setExperimentalLightsEnabled(lights); p.setDarknessPercent(lights ? 45 : 0); p.setAnimationsEnabled(false); p.setCellRounds(2, 1, N::make(2, 1)); p.setCellRounds(3, 5, N::make(8, 128)); e.syncFromProcessor(true); e.resized();
        const auto settle = [&](int ticks = 24) { for (int i = 0; i < ticks; ++i) { PnordeMotion::testClock() += 40.0; e.timerCallback(); e.animationTick(); h.picture(); } };
        const auto same = [&](const juce::String& what) { lookAnew(e, h, own, what + ", theme " + juce::String(theme) + ", lights " + juce::String(int(lights))); };
        const auto plate = e.restPlate().toNearestInt(); juce::Image empty; const auto sign = [&] { return differing(h.picture(), empty, plate) * 100 / juce::jmax(1, plate.getWidth() * plate.getHeight()); };      // how much of the plate looks different from a page without it, in %
        settle(); empty = h.picture().createCopy(); CHECK(e.restRounds() == 0, "it stands still"); same("before"); double at = 0.0;
        for (int round = 0; round < 9; ++round) { if (round > 0) { playIn(r, 0.5, at); at += 0.5; settle(6); } playIn(r, 0.5, at); at += 0.5; settle();      // in small steps, as the real timer sees it
            CHECK(e.restRounds() == 3 - round % 4, "round " << round << ": plays again in " << e.restRounds()); CHECK(round % 4 == 3 ? sign() < 9 : sign() > 15, "round " << round << ": the sign " << sign() << " %"); same("round " + juce::String(round)); }
        // the notes come from somewhere else, or SEQ is silent anyway: no sign
        p.setLaneMuted(0, true); settle(); CHECK(e.restRounds() == 0, "muted"); same("muted"); p.setLaneMuted(0, false); p.setKeysThru(true); settle(); CHECK(e.restRounds() == 0, "KEYS THRU"); p.setKeysThru(false); settle(); CHECK(e.restRounds() == 3, "back"); same("back");
        // one step that plays every time: nothing rests any more. And all steps off: that is no rest, either (the window of a cell asks for the drawing itself)
        p.setCellRounds(0, 2, 0); e.repaintEditedLane(0); settle(); CHECK(e.restRounds() == 0, "one plays"); same("one plays"); for (int i = 0; i < 4; ++i) p.setStepEnabled(i, false); settle(); CHECK(e.restRounds() == 0, "an empty SEQ"); for (int i = 0; i < 4; ++i) { p.setStepEnabled(i, true); p.setCellRounds(0, i, N::make(4, 8)); } settle(); CHECK(e.restRounds() == 3, "again"); stopIn(r); settle(); CHECK(e.restRounds() == 0 && sign() < 9, "stopped: " << sign() << " %"); same("stopped");
    }
    PnordeLayers::quickPainter() = false;
    // pale cells: exactly those that sit out now, in every lane, also in PROGRAM; nothing beside them
    for (int theme : { 0, 1, 5 }) for (int columns : { 8, 16, 32 })
    {
        forget(); Clock clock; Rig r(theme); auto& e = *r.editor; auto& p = r.p; e.motion.on = false; e.setVisibleSteps(columns); full(p); p.setProgramLaneEnabled(true); p.setProgramLaneLength(8); e.scrollY = e.targetScrollY = 0.0f; e.syncFromProcessor(true); e.resized();
        const auto brightness = [&](const juce::Image& i, juce::Rectangle<float> b) { double sum = 0.0; const auto box = b.reduced(b.getWidth() * 0.2f, b.getHeight() * 0.32f).toNearestInt(); for (int y = box.getY(); y < box.getBottom(); ++y) for (int x = box.getX(); x < box.getRight(); ++x) { const auto c = i.getPixelAt(x, y); sum += std::abs(c.getRed() - themes[size_t(theme)].paper.getRed()) + std::abs(c.getGreen() - themes[size_t(theme)].paper.getGreen()) + std::abs(c.getBlue() - themes[size_t(theme)].paper.getBlue()); } return sum / juce::jmax(1, box.getWidth() * box.getHeight()); };
        const std::array<int, 3> cells { 1, 3, 6 }; for (int row = 1; row < 4; ++row) { p.setCellRounds(row, cells[0], N::make(2, 1)); p.setCellRounds(row, cells[1], N::make(2, 2)); p.setCellRounds(row, cells[2], N::make(3, 4)); } p.setCellRounds(programLane, 1, N::make(2, 2)); const auto down = [&] { e.scrollY = e.targetScrollY = juce::jlimit(0.0f, e.maxScroll(), e.scrollY + e.visualLaneTop(Editor::lanes) - e.getHeight() * 0.5f); e.resized(); const auto image = picture(e); return std::make_pair(image, e.programLaneCell(1)); }; const auto up = [&] { e.scrollY = e.targetScrollY = 0.0f; e.resized(); return picture(e); };
        const auto program = down(); const auto still = up(); playIn(r, 1.0); e.watchRounds(); const auto now = up();
        for (int row = 1; row < 4; ++row) for (int k = 0; k < 3; ++k) { const auto b = e.cell(row, cells[size_t(k)]); if (b.getBottom() > e.getHeight() * 0.9f) continue; const double was = brightness(still, b), is = brightness(now, b); if (was < 25.0) continue; CHECK(k == 0 ? is > was * 0.9 : is < was * 0.75, "theme " << theme << ", " << columns << " columns, row " << row << ", cell " << cells[size_t(k)] << ": " << was << " " << is); }
        const auto later = down(); const double was = brightness(program.first, program.second), is = brightness(later.first, later.second); CHECK(later.second.getBottom() < e.getHeight() * 0.918f && later.second == program.second, "PROGRAM is there: " << later.second.toString() << " / " << program.second.toString()); CHECK(is < was * 0.8 || was < 12.0, "PROGRAM: " << was << " " << is);
    }
    // the window of a cell warns: as soon as there are rounds without any note, and only then
    {
        forget(); Rig r(0); auto& e = *r.editor; auto& p = r.p; plain(p); p.setLaneLength(0, 4); for (int i = 0; i < 4; ++i) p.setStepEnabled(i, true); showRow(e, 0); e.scrollY = e.targetScrollY = 0.0f; e.resized(); const auto openAt = [&](int row, int i) { const auto b = e.cell(row, i); clickAt(e, b.getCentre(), rightButton); return cellWindow(e); };
        for (int i = 0; i < 4; ++i) { auto* w = openAt(0, i); CHECK(w != nullptr, "open"); if (w == nullptr) return; CHECK(w->careful.isEmpty() && w->whole.isVisible() == (i > 0), "cell " << i << ": nothing to worry about"); press(w->every[3]); CHECK(w->careful == (i == 3 ? "round 1, 2 and 3 of 4" : ""), "cell " << i << ": " << w->careful); if (i == 3) { press(w->round[0]); CHECK(w->careful == "round 2 and 3 of 4", w->careful); press(w->every[1]); CHECK(w->careful == "round 1 and 3 of 4", w->careful); press(w->every[4]); CHECK(w->careful == "12 of 20 rounds", w->careful); } }
        // behind it another step is switched off or on: it follows
        auto* w = cellWindow(e); p.setCellRounds(0, 0, 0); w->timerCallback(); CHECK(w->careful.isEmpty(), "one plays every time: " << w->careful); p.setStepEnabled(0, false); w->timerCallback(); CHECK(w->careful == "12 of 20 rounds", "it is off: " << w->careful); p.setStepEnabled(0, true); p.setCellProbability(0, 0, 0); w->timerCallback(); CHECK(w->careful == "12 of 20 rounds", "it never plays: " << w->careful);
        // WHOLE LANE TO NORMAL: all of it, one UNDO step
        p.setStepNudge(2, 20); w->timerCallback(); const auto undos = e.undoStates.size(); CHECK(p.cellsWithWishes(0) == 4 && w->whole.isVisible(), "four cells: " << p.cellsWithWishes(0)); press(w->whole); CHECK(p.cellsWithWishes(0) == 0 && !w->whole.isVisible() && !w->normal.isEnabled() && w->careful.isEmpty() && e.undoStates.size() == undos + 1, "all normal"); for (int i = 0; i < 4; ++i) CHECK(p.getStepEnabled(i), "the notes stay"); e.undoEdit(); CHECK(p.cellsWithWishes(0) == 4 && p.getStepNudge(2) == 20 && p.getCellProbability(0, 0) == 0 && p.getCellRounds(0, 1) == N::make(4, 8), "UNDO brings them back"); e.dismissContainedPanel();
        w = openAt(1, 2); CHECK(w != nullptr && !w->whole.isVisible() && w->careful.isEmpty(), "PITCH has nothing"); if (w != nullptr) { press(w->every[1]); CHECK(w->careful.isEmpty() && !w->whole.isVisible(), "only this one"); } e.dismissContainedPanel(); CHECK(w == nullptr || p.cellsWithWishes(1) == 1, "one cell");
        // in the menus of the lanes, too, and only when there is something to do
        Menus m; e.showLaneDirectionMenu(2); CHECK(m.opened == 1 && !m.has("Every cell back"), "VELOCITY has nothing"); e.showLaneDirectionMenu(1); CHECK(m.has("Every cell back to normal  (chance, every Nth time)"), m.texts.joinIntoString(" / ")); m.choose("Every cell back"); CHECK(p.cellsWithWishes(1) == 0, "gone"); e.showLaneDirectionMenu(0); CHECK(m.has("Every cell back to normal  (chance, every Nth time, early / late)"), m.texts.joinIntoString(" / ")); m.choose("Every cell back"); CHECK(p.cellsWithWishes(0) == 0, "gone"); e.undoEdit(); e.undoEdit(); CHECK(p.cellsWithWishes(0) == 4 && p.cellsWithWishes(1) == 1, "UNDO, twice"); p.setProgramLaneEnabled(true); p.setCellRounds(programLane, 3, N::make(2, 1)); CHECK(p.cellsWithWishes(programLane) == 1 && e.normalItemChosen(52, Editor::lanes) && p.cellsWithWishes(programLane) == 0 && !e.normalItemChosen(50, 0), "PROGRAM, too");
    }
    // DRAG: the clip would be empty. PNORDE says so, and how long it has to be
    {
        forget(); Rig r(0); auto& e = *r.editor; auto& p = r.p; plain(p); for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, true); p.setCellRounds(0, i, N::make(4, 8)); } p.setRenderLength(2, 0); const auto said = [&] { auto* c = e.noticeOpen() ? dynamic_cast<PnordeNotice*>(e.notice.get()) : nullptr; return c != nullptr ? c->message.title + " | " + c->message.text : juce::String(); };
        auto file = e.writeSequenceMidi(); CHECK(!file.existsAsFile() && said() == "THIS CLIP WOULD BE EMPTY | Every step of SEQ sits out the first 3 rounds, and the clip is over before that. Click DRAG and choose at least 4 bars.", said()); e.notice->setVisible(false); p.setRenderLength(4, 0); file = e.writeSequenceMidi(); CHECK(file.existsAsFile() && !e.noticeOpen(), "four bars: a clip " << said()); file.getParentDirectory().deleteRecursively();
        for (int i = 0; i < 16; ++i) p.setCellRounds(0, i, N::make(2, 2)); p.setLaneLength(0, 8); p.setRenderLength(0, 1); file = e.writeSequenceMidi(); CHECK(!file.existsAsFile() && said().contains("the first round,") && said().endsWith("at least 1 bar."), said()); e.notice->setVisible(false); p.setRenderLength(1, 0); file = e.writeSequenceMidi(); CHECK(file.existsAsFile(), "one bar is enough"); file.getParentDirectory().deleteRecursively();
        for (int i = 0; i < 16; ++i) p.setStepEnabled(i, false); p.setRenderLength(2, 0); file = e.writeSequenceMidi(); CHECK(file.existsAsFile() && !e.noticeOpen(), "an empty SEQ is your business: " << said()); file.getParentDirectory().deleteRecursively();
    }
}

namespace { PnordeKeysPanel* keysWindow(Editor& e) { return e.popupOverlay != nullptr ? dynamic_cast<PnordeKeysPanel*>(e.popupOverlay->getContent()) : nullptr; } }
// y: the window of KEYS, its button, and the plate over SEQ
static void theKeysWindow()
{
    forget(); Clock clock; Rig r(0); auto& e = *r.editor; auto& p = r.p; full(p); e.motion.on = false; const auto song = songOf(p); CHECK(e.keysButton.getButtonText() == "KEYS: OFF" && e.keysButton.isVisible(), "the button: " << e.keysButton.getButtonText());
    const auto look = [&] { PnordeMotion::testClock() += 40.0; e.timerCallback(); pump(5); };
    // it opens above its button, inside the window, and a click beside it closes it
    press(e.keysButton); auto* w = keysWindow(e); CHECK(w != nullptr, "it opens"); if (w == nullptr) return; const auto place = e.popupOverlay->getPanelBounds(); CHECK(e.getLocalBounds().contains(place) && place.getBottom() <= e.keysButton.getY() && place.getWidth() == PnordeKeysPanel::wide && place.getHeight() == PnordeKeysPanel::tall, "above its button: " << place.toString()); CHECK(songOf(p) == song, "looking changes nothing");
    const auto inside = [&] { const auto all = w->getLocalBounds().reduced(8); std::vector<juce::Component*> seen; for (auto* c : w->getChildren()) if (c->isVisible()) { CHECK(all.contains(c->getBounds()), "inside: " << c->getTitle()); for (auto* o : seen) CHECK(!o->getBounds().intersects(c->getBounds()), "side by side: " << c->getTitle() << " and " << o->getTitle()); seen.push_back(c); } };
    // the three cards. One click is one UNDO step
    for (int which : { 1, 2, 0, 2, 1, 0 })
    {
        const int before = PnordeKeysPanel::chosen(p); press(*w->cards[size_t(which)]); CHECK(PnordeKeysPanel::chosen(p) == which && p.getKeysThru() == (which == 1) && p.getKeysMove().on == (which == 2), "card " << which); for (int i = 0; i < 3; ++i) CHECK(w->cards[size_t(i)]->isChosen() == (i == which), "it is lit"); CHECK(w->strum.isVisible() == (which == 1) && w->answers[0][0].isVisible() == (which == 2), "its switches"); inside(); look(); CHECK(e.keysButton.getButtonText() == PnordeKeysCard::onButton(which), "the button says it: " << e.keysButton.getButtonText());
        e.undoEdit(); pump(5); look(); w->timerCallback(); CHECK(PnordeKeysPanel::chosen(p) == before && w->cards[size_t(before)]->isChosen(), "UNDO, and the window shows it"); e.redoEdit(); pump(5); look(); w->timerCallback(); CHECK(PnordeKeysPanel::chosen(p) == which, "REDO"); press(*w->cards[size_t(which)]); CHECK(PnordeKeysPanel::chosen(p) == which, "once more: it stays");
    }
    // the answers of MOVE. They stay when you try something else in between
    press(*w->cards[2]); for (int q = 0; q < 3; ++q) for (int a : { 1, 0, 1 }) { press(w->answers[size_t(q)][size_t(a)]); CHECK((p.getKeysMove().packed() >> PnordeKeysPanel::questions()[size_t(q)].bit & 1) == a && p.getKeysMove().on, "question " << q << ", answer " << a); CHECK(w->answers[size_t(q)][size_t(a)].getToggleState() && !w->answers[size_t(q)][size_t(1 - a)].getToggleState(), "it is lit"); } CHECK(p.getKeysMove().packed() == 15, "all three");
    press(*w->cards[0]); CHECK(!p.getKeysMove().on && !p.getKeysThru(), "OFF"); press(*w->cards[1]); press(*w->cards[2]); CHECK(p.getKeysMove().packed() == 15, "your answers are still there: " << p.getKeysMove().packed()); e.undoEdit(); e.undoEdit(); e.undoEdit(); pump(5); CHECK(p.getKeysMove().packed() == 15 && p.getKeysMove().on, "three steps back"); w->timerCallback();
    // STOPS: it waits for a key. The button, the window and the plate say so; then they show the key
    const auto play = [&](double beats, int key, bool down) { juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; static double at = 0.0; bool first = true; for (double b = 0.0; b < beats; b += 0.02) { r.head.info.setBpm(120.0); r.head.info.setIsPlaying(true); r.head.info.setPpqPosition(at); at += 0.02; midi.clear(); if (first && key >= 0) midi.addEvent(down ? juce::MidiMessage::noteOn(1, key, juce::uint8(90)) : juce::MidiMessage::noteOff(1, key), 0); first = false; p.processBlock(audio, midi); } look(); w->timerCallback(); };
    CHECK(e.keysButton.getButtonText() == "KEYS: MOVE", "it stands still: " << e.keysButton.getButtonText()); play(1.0, -1, false); CHECK(e.keysButton.getButtonText() == "PRESS A KEY" && e.restRounds() == -1 && w->says().startsWith("Silent until"), "it waits: " << e.keysButton.getButtonText() << ", " << w->says()); const auto waits = picture(e);
    play(1.0, 66, true); CHECK(e.keysButton.getButtonText() == "KEYS: F#" && e.restRounds() == 0 && w->says() == "F#: 3 steps of your scale higher than you wrote it.", "the key: " << e.keysButton.getButtonText() << ", " << w->says()); CHECK(differing(waits, picture(e), e.restPlate().getSmallestIntegerContainer()) > 300, "the plate is gone");
    press(w->answers[2][0]); CHECK(w->says() == "F#: 6 keys higher than you wrote it.", w->says()); play(0.2, 66, false); play(0.2, 72, true); CHECK(w->says() == "C: one octave higher than you wrote it.", w->says()); play(0.2, 72, false); play(0.2, 60, true); CHECK(w->says() == "C: as you wrote it.", w->says()); play(0.2, 60, false); play(0.2, 36, true); CHECK(w->says() == "C: 2 octaves lower than you wrote it.", w->says()); play(0.2, 36, false); play(0.2, 59, true); CHECK(w->says() == "B: 1 key lower than you wrote it." && e.keysButton.getButtonText() == "KEYS: B", w->says());
    p.setKey(2); w->timerCallback(); CHECK(w->says() == "B: 3 keys lower than you wrote it.", "another KEY: " << w->says()); p.setKey(0); play(0.2, 59, false); play(0.2, 127, true); CHECK(w->says().startsWith("G: 67 keys higher"), w->says()); play(0.2, 127, false); play(0.2, 0, true); CHECK(w->says() == "C: 5 octaves lower than you wrote it.", w->says()); const auto low = picture(*w); play(0.2, 0, false); play(0.2, 60, true); CHECK(differing(low, picture(*w), { 250, 70, 372, 52 }) > 100, "the small keyboard follows"); play(0.2, 60, false);
    // a scale between the piano keys, and KEYMAP: STAY IN MY SCALE cannot work, so it is not offered. Your choice comes back
    p.setKeysMove({ true, 0, 0, 1 }); w->timerCallback(); CHECK(w->answers[2][1].isEnabled() && w->answers[2][1].getToggleState(), "in my scale"); p.setOutputMode(PnordeTuningOutput::keymap); w->timerCallback(); CHECK(!w->answers[2][1].isEnabled() && w->answers[2][0].getToggleState() && p.getKeysMove().notes == 1, "KEYMAP"); p.setOutputMode(0); w->timerCallback(); CHECK(w->answers[2][1].isEnabled() && w->answers[2][1].getToggleState(), "and back");
    // THRU: the strum switch brings the STRUM lane, and one step of UNDO takes both away
    press(*w->cards[1]); const bool strummed = p.getKeysFollowStrum(); p.setKeysFollowStrum(false); p.setChordLaneShown(false); p.setStrumShown(false); w->refresh(); press(w->strum); CHECK(p.getKeysFollowStrum() && p.getChordLaneShown() && p.getStrumShown() && w->strum.getToggleState(), "strummed, and there is its lane"); e.undoEdit(); pump(5); w->timerCallback(); CHECK(!p.getKeysFollowStrum() && !p.getChordLaneShown() && !w->strum.getToggleState(), "UNDO"); p.setKeysFollowStrum(strummed);
    const bool heard = p.getChordInputMonitor(); press(w->hear); CHECK(p.getChordInputMonitor() != heard && w->hear.getToggleState() != heard, "hear my keys"); press(w->hear); CHECK(p.getChordInputMonitor() == heard, "and back");
    w->close.onClick(); pump(20); CHECK(e.popupOverlay == nullptr, "X closes it"); press(e.keysButton); CHECK(keysWindow(e) != nullptr, "again"); clickAt(*e.popupOverlay, { 1300.0f, 20.0f }); pump(20); CHECK(e.popupOverlay == nullptr, "a click beside it, too");
    // small windows: it is inside, and the button has room for its longest word
    for (const auto& size : { std::make_pair(900, 540), std::make_pair(1100, 660), std::make_pair(2000, 1200) }) { e.setSize(size.first, size.second); pump(5); if (!e.keysButton.isVisible()) continue; press(e.keysButton); CHECK(keysWindow(e) != nullptr && e.getLocalBounds().contains(e.popupOverlay->getPanelBounds()), "a window of " << size.first); e.dismissContainedPanel(); }
}
// ---- o ------------------------------------------------------------------------------------------------------------------
// o: chords as Roman numerals
static void theNumerals()
{
    namespace R = PnordeNumerals; namespace T = PnordeTheory; R::on() = false;
    const auto wide = [](const char* s) { return juce::String::fromUTF8(s); };
    // the names of all windows, with signs and written out
    { const std::vector<std::array<const char*, 3>> table { { "C", "I", "0" }, { "Dm7", "ii7", "0" }, { "G7", "V7", "0" }, { "Cmaj7", "Imaj7", "0" }, { "C\xce\x94" "7", "I\xce\x94" "7", "0" }, { "Am", "vi", "0" }, { "Bdim", "vii\xc2\xb0", "0" }, { "B\xc2\xb0", "vii\xc2\xb0", "0" }, { "Bm7b5", "vii\xc3\xb8" "7", "0" }, { "B\xc3\xb8" "7", "vii\xc3\xb8" "7", "0" }, { "Bdim7", "vii\xc2\xb0" "7", "0" }, { "B\xe2\x99\xad", "\xe2\x99\xad" "VII", "0" }, { "A#", "\xe2\x99\xad" "VII", "0" }, { "Bb7", "\xe2\x99\xad" "VII7", "0" },
          { "C/E", "I/III", "0" }, { "G7/B", "V7/VII", "0" }, { "C6/9", "I6/9", "0" }, { "Cm6/9", "i6/9", "0" }, { "C6/9/E", "I6/9/III", "0" }, { "Cmadd9", "i add9", "0" }, { "Cadd9", "Iadd9", "0" }, { "Cm maj7", "i maj7", "0" }, { "Cm\xce\x94" "7", "i\xce\x94" "7", "0" }, { "C+", "I+", "0" }, { "Csus4", "Isus4", "0" }, { "C5", "I5", "0" }, { "G7alt", "V7alt", "0" }, { "Em", "i", "4" }, { "D\xe2\x99\xaf\xc2\xb0", "vii\xc2\xb0", "4" }, { "F\xe2\x99\xafm7", "ii7", "4" }, { "A\xe2\x99\xad" "maj9", "\xe2\x99\xad" "VImaj9", "0" } };
      for (const auto& t : table) CHECK(R::of(t[0], juce::String(t[2]).getIntValue()) == t[1], wide(t[0]) << " in " << t[2] << ": " << wide(R::of(t[0], juce::String(t[2]).getIntValue()).c_str()));
      for (const char* s : { "OFF", "--", "4N", "MIC", "", "step 3" }) CHECK(R::of(s, 5) == s, "no chord: " << s); }
    // every chord there is, in every key: the same numeral; big or small by its third; and the root is where it says
    int seen = 0; std::set<std::string> all; for (const auto& k : T::kinds()) for (int up = 0; up < 12; ++up) for (int bass : { -1, 4, 7, 10 })
    {
        std::string first; for (int key = 0; key < 12; ++key)
        {
            auto c = T::chordOf(k, T::pc(key + up)); if (bass >= 0) c.bass = T::pc(c.root + bass); const auto name = T::symbol(c), n = R::of(name, key); if (key == 0) first = n; else if (n != first) CHECK(false, wide(name.c_str()) << " in key " << key << ": " << wide(n.c_str()) << ", not " << wide(first.c_str())); ++seen;
            size_t at = 0; while (at < n.size() && n[at] != 'I' && n[at] != 'V' && n[at] != 'i' && n[at] != 'v') ++at; if (at >= n.size() || (std::islower(static_cast<unsigned char>(n[at])) != 0) != (!c.power && T::minorThird(c.quality))) CHECK(false, "big or small: " << wide(n.c_str()));
            if (c.tensions == 0 && c.quality != int(PnordeBand::Q::MinorMajor7) && c.quality != int(PnordeBand::Q::Major7)) { const auto old = wide(T::roman(c, key).c_str()).replace("b", wide("\xe2\x99\xad")).replace("#", wide("\xe2\x99\xaf")).replace("su" + wide("\xe2\x99\xad"), "sub"); if (wide(n.c_str()) != old) CHECK(false, wide(n.c_str()) << " was " << old); }
        }
        if (bass < 0) all.insert(first);
    }
    CHECK(all.size() == T::kinds().size() * 12, "no two chords have the same numeral: " << all.size()); std::cout << seen << " chords in all keys\n";
    // the CHORD lane: one switch, and the song does not notice
    {
        forget(); Menus menus; Rig r(0); auto& e = *r.editor; auto& p = r.p; chords(p, 0, 3); e.motion.on = false; showRow(e, P::chordRow); e.timerCallback(); pump(5); const auto letters = picture(e); const auto song = songOf(p); const auto lane = juce::Rectangle<int>(30, int(e.chordLaneTop()) - 8, 900, 90);
        CHECK(e.chordLabelForStep(0) == "C" && e.chordOtherLabel(0) == "I" && e.chordOtherLabel(1).isEmpty(), "letters: " << wide(e.chordLabelForStep(0).c_str()) << " / " << e.chordOtherLabel(0)); for (int s : { 2, 3 }) CHECK(wide(e.chordNumeralForStep(s).c_str()) == wide(R::of(e.chordLettersForStep(s), p.getKey()).c_str()), "step " << s);
        e.showChordLaneMenu(); CHECK(menus.has("Chords as Roman numerals"), menus.texts.joinIntoString(" / ")); CHECK(!menus.ticks[size_t(menus.find("Chords as Roman"))], "no tick yet"); menus.choose("Chords as Roman numerals"); pump(5); CHECK(R::on() && e.chordLabelForStep(0) == "I" && e.chordOtherLabel(0) == "C", "numerals"); const auto numerals = picture(e); CHECK(differing(letters, numerals, lane) > 60, "you see them"); CHECK(songOf(p) == song, "the song does not change");
        CHECK(e.presetPreferences->getBoolValue("romanNumerals", false), "it is remembered"); { Rig again(0); CHECK(R::on() && again.editor->chordLabelForStep(0) != "x", "the next PNORDE knows it"); } e.showChordLaneMenu(); CHECK(menus.ticks[size_t(menus.find("Chords as Roman"))], "now it has a tick");
        // another key, turned by hand or by the DAW: other numerals at once, and the key beside the name of the lane
        CHECK(e.laneKeyWords() == "C", e.laneKeyWords()); { Holder h(e); (void) h.picture(); p.setKey(7); e.timerCallback(); pump(5); const auto now = h.picture(); e.repaint(); pump(5); const auto fresh = h.picture(); CHECK(e.laneKeyWords() == "G", e.laneKeyWords()); CHECK(compared(now, fresh).first == 0, "everything is up to date: " << compared(now, fresh).first << " points"); for (int s : { 0, 2, 3 }) CHECK(wide(e.chordLabelForStep(s).c_str()) == wide(R::of(e.chordLettersForStep(s), 7).c_str()), "in G: " << wide(e.chordLabelForStep(s).c_str())); }
        p.setKey(9); p.setScale(2); CHECK(e.laneKeyWords() == "Am", e.laneKeyWords()); p.setScale(3); CHECK(e.laneKeyWords() == "Am", "Dorian: " << e.laneKeyWords()); p.setKey(6); p.setScale(1); CHECK(e.laneKeyWords() == wide("F\xe2\x99\xaf"), e.laneKeyWords()); p.setKey(0); e.timerCallback(); pump(5);
        // the gear menu, and back: exactly the picture from before
        e.showSettingsMenu(); CHECK(menus.has("Chords as Roman numerals") && menus.ticks[size_t(menus.find("Chords as Roman"))], "the gear menu"); menus.choose("Chords as Roman numerals"); pump(5); CHECK(!R::on() && !e.presetPreferences->getBoolValue("romanNumerals", true), "off"); CHECK(differing(letters, picture(e), e.getLocalBounds()) == 0, "and everything is as it was");
        // the Preferences
        e.openPreferencesPanel(); pump(10); PnordePreferencesPanel* prefs = nullptr; std::function<void(juce::Component&)> in = [&](juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* f = dynamic_cast<PnordePreferencesPanel*>(k)) prefs = f; in(*k); } }; in(e); CHECK(prefs != nullptr, "the Preferences"); if (prefs != nullptr) { CHECK(!prefs->numerals.getToggleState(), "off here, too"); prefs->numerals.triggerClick(); pump(20); CHECK(R::on() && e.presetPreferences->getBoolValue("romanNumerals", false), "switched on here"); prefs->numerals.triggerClick(); pump(20); CHECK(!R::on(), "and off");
            std::vector<juce::Component*> parts; for (auto* c : prefs->getChildren()) if (c->isVisible()) { for (auto* o : parts) CHECK(!o->getBounds().intersects(c->getBounds()), "side by side: " << c->getBounds().toString() << " " << o->getBounds().toString()); parts.push_back(c); CHECK(prefs->getLocalBounds().contains(c->getBounds()), "inside"); } } e.dismissContainedPanel();
        // the arrows on a chord show both names
        e.offerChordArrows(e.chordCell(0).getCentre()); CHECK(e.chordStrip != nullptr, "the arrows"); if (e.chordStrip != nullptr) { e.chordStrip->openNow(); CHECK(e.chordStrip->label == "C" && e.chordStrip->side == "I", e.chordStrip->label << " / " << e.chordStrip->side); e.moveLaneChord(0, 1, 1); CHECK(e.chordStrip->side == wide(e.chordNumeralForStep(0).c_str()), "moved: " << e.chordStrip->label << " / " << e.chordStrip->side); }
    }
    // COMPOSITION: on every page both names change places, nothing else does
    {
        forget(); R::on() = false; Composer c(pianoPop); auto& w = c.panel(); const auto memory = w.memory(); CHECK(w.nameOf(w.chordAt(1)) == "Am" && w.sideNameOf(w.chordAt(1)) == "vi", w.nameOf(w.chordAt(1)) << w.sideNameOf(w.chordAt(1)));
        for (const char* page : { "1  CHORDS", "2  VOICES", "3  STRUM", "4  MELODY", "5  LEARN" })
        {
            c.press(page); pump(5); w.message = {}; const auto before = picture(w); CHECK(w.numeralButton.isVisible(), "NUMERALS on page " << page); press(w.numeralButton); pump(5); CHECK(R::on() && w.nameOf(w.chordAt(1)) == "vi" && w.sideNameOf(w.chordAt(1)) == "Am", "on: " << w.nameOf(w.chordAt(1))); w.message = {}; const auto on = picture(w); CHECK(differing(before, on, { 10, 108, 900, 500 }) > 60, "you see them on " << page);
            std::vector<juce::Component*> top; for (auto* b : std::initializer_list<juce::Component*> { &w.moreButton, &w.sheetButton, &w.numeralButton, &w.useThese }) if (b->isVisible()) { for (auto* o : top) CHECK(!o->getBounds().intersects(b->getBounds()), "side by side on " << page); top.push_back(b); CHECK(b->getRight() <= 894, "inside"); if (auto* t = dynamic_cast<juce::TextButton*>(b)) CHECK(w.widthOf(PnordeFonts::ui(10.0f, true), t->getButtonText()) < float(t->getWidth()) - 6.0f, "its word fits: " << t->getButtonText()); }
            press(w.numeralButton); pump(5); w.message = {}; w.repaint(); pump(5); CHECK(!R::on() && differing(before, picture(w), w.getLocalBounds()) == 0, "off again, all as before on " << page);
        }
        CHECK(w.memory().upToFirstOccurrenceOf("page=", false, false) == memory.upToFirstOccurrenceOf("page=", false, false), "the song does not change"); press(w.numeralButton); c.press("1  CHORDS"); pump(5);
        // words that mean a chord go along
        CHECK(w.placeText(5) == "IV" && w.placeText(10) == wide("\xe2\x99\xad" "VII") && w.describe(w.chordAt(3)).startsWith("V   G   "), w.describe(w.chordAt(3))); CHECK(w.laneNameOf("Dm7") == "ii7" && w.laneNameOf("C\xce\x94" "7") == "Imaj7", w.laneNameOf("C\xce\x94" "7")); w.keySelect.setSelectedId(4); pump(5); CHECK(w.nameOf(w.chordAt(1)) == "vi" && w.sideNameOf(w.chordAt(1)) == "Cm", "in E flat: " << w.nameOf(w.chordAt(1)) << " " << w.sideNameOf(w.chordAt(1)));
        c.press("APPLY"); pump(20); if (w.askBox.open()) { w.askBox.choose(0); pump(5); } auto& e = *c.r.editor; CHECK(e.chordLabelForStep(0) == "I" && e.laneKeyWords() == wide("E\xe2\x99\xad"), "the lane says the same: " << wide(e.chordLabelForStep(0).c_str()) << " in " << e.laneKeyWords()); R::on() = false;
    }
}
// ---- t: strums by their time signature --------------------------------------------------------------------------
namespace
{
std::vector<Note> fromTape(const PnordeHearLoop::Loop& tape) { std::vector<Note> l; for (const auto& e : tape.events) if (e.on && e.code < 128) l.push_back({ e.beat, e.beat, e.code, e.value, 1 }); return l; }
std::vector<Note> fromClip(const std::vector<PnordeMidiExport::Note>& clip) { std::vector<Note> l; for (const auto& n : clip) l.push_back({ n.start, n.start + n.length, n.note, n.velocity, 1 }); return l; }
// The slots of a strum that strike when it goes round and round without a look at the bars ...
std::set<int> slotsOf(int pattern, double beats, const int* notes, int count)
{
    const auto& p = PnordeStrum::pattern(pattern); const int length = PnordeStrum::scoreLength(p.score, count); std::set<int> s;
    for (int k = 0; k * PnordeStrum::gridBeats(p.grid) < beats - 1.0e-6; ++k) if (PnordeStrum::hitAt(p.score, k % length, count, notes).kind == PnordeStrum::Hit::strike) s.insert(k);
    return s;
}
// ... and those where something begins to sound (swing and the hand of a player come a little late).
std::multiset<std::pair<int, int>> heardIn(const std::vector<Note>& l, double grid) { std::multiset<std::pair<int, int>> s; for (const auto& n : l) s.insert({ int(std::floor(n.at / grid + 0.25)), n.key }); return s; }
std::set<int> slotsOf(const std::multiset<std::pair<int, int>>& heard) { std::set<int> s; for (const auto& h : heard) s.insert(h.first); return s; }
// Every row of a menu below the entry that starts like this, whatever deep it is: the name of its own submenu and its number.
void rowsBelow(const juce::PopupMenu& menu, const juce::String& start, bool inside, const juce::String& under, std::vector<std::pair<juce::String, int>>& out)
{
    for (juce::PopupMenu::MenuItemIterator it(menu); it.next();)
    {
        const auto& i = it.getItem(); if (i.subMenu != nullptr) rowsBelow(*i.subMenu, start, inside || i.text.startsWith(start), i.text, out); else if (inside && i.itemID > 0) out.push_back({ under, i.itemID });
    }
}
juce::String bars(const char* blocks, int player, int genre = 8, int meter = 0, const char* more = "")
{ return "v=1\nseed=5\ngenre=" + juce::String(genre + 1) + "\nperformer=" + juce::String(player + 1) + "\nkey=1\nscale=2\nhuman=0\nmeter=" + juce::String(meter + 1) + "\n" + more + "blocks=" + blocks; }
constexpr const char* fourChords = "0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,";
}
static void theTimes(int part, int parts)
{
    namespace S = PnordeStrum; namespace F = PnordeFlow; namespace T = PnordeMeter; using Picker = PnordeRhythmPicker; using W = PnordeComposerPanel; using B = PnordeBand::Performer;
    constexpr int before = 361, odd = 1 << T::m54 | 1 << T::m78 | 1 << T::m98; std::vector<int> library; for (int k = 0; k < S::libraryCount(); ++k) library.push_back(S::libraryIndex(k));
    if (part == 0)
    {
        // the library: every name fits its cell and is there once; a strum has the length of the time it says
        std::map<std::pair<int, juce::String>, int> names; std::map<int, std::map<int, int>> many; CHECK(int(library.size()) == before + 33, library.size() << " strums");
        for (size_t k = 0; k < library.size(); ++k)
        {
            const int i = library[k]; const auto& p = S::pattern(i); const int times = F::timesOf(i), bar = F::barOf(i); const double beats = F::lengthBeats(i); const juce::String words = juce::String(p.name) + " " + p.style; const std::string name = std::string(p.name) + " (" + p.shortName + ")";
            const auto key = std::make_pair(p.family, juce::String(p.shortName).toLowerCase()); CHECK(++names[key] == 1, name << ": the name is there twice"); CHECK(juce::String(p.shortName).length() <= 7, name << " is too long for a cell"); CHECK(F::fitsMeter(i, bar), name << " in " << T::shortName(bar));
            for (int m = 0; m < T::count; ++m)
            {
                const bool has = (times >> m & 1) != 0; many[m][p.family] += has; if (has) CHECK(T::fits(m, beats) || (m == T::m128 && T::fits(T::m44, beats)), name << ": " << beats << " beats are not " << T::shortName(m));
                if (words.contains(juce::String(" ") + T::shortName(m)) || words.startsWith(T::shortName(m))) CHECK(has, name << " says " << T::shortName(m));
            }
            CHECK(((times >> T::m44 & 1) != 0) == (times != 0 && T::fits(T::m44, beats)), name << " and 4/4"); if (times == 0) CHECK(p.oneShot || p.score[0] == '@' || beats < 0.51, name << " has no time");
            if (k < before) continue;
            CHECK((times & odd) != 0 && (times & ~odd) == 0, name << " is new, and odd"); CHECK(words.contains(T::shortName(bar)) || words.contains("10/8"), name << ": its words say the time"); CHECK(k >= size_t(S::classicCount), "older songs do not know it");
            const auto& note = PnordeStrumGuide::noteOf(i); CHECK(note.tags != 0 && !note.moods.empty(), name << ": tags and moods"); for (int mood : note.moods) CHECK(mood >= 0, name << ": an unknown mood");
            for (int count = 3; count <= 6; ++count) { const int chord[] { 48, 55, 60, 64, 67, 71 }; const auto hits = slotsOf(i, beats, chord, count); CHECK(hits.size() >= 3 && *hits.begin() == 0, name << ": it begins on ONE and moves, " << hits.size() << " strokes"); }
        }
        for (int m : { T::m54, T::m78, T::m98 }) { int all = 0; std::cout << T::shortName(m) << ":"; for (const auto& [family, n] : many[m]) { all += n; if (n > 0) std::cout << " " << S::familyName(family) << " " << n; } std::cout << " = " << all << "\n"; CHECK(all >= (m == T::m98 ? 10 : 20) && many[m][S::guitar] >= 2 && many[m][S::piano] >= 2, "enough to choose from"); for (int family : { S::ukulele, S::banjo, S::mandolin, S::oud, S::bowed, S::keys, S::arp }) CHECK(many[m][family] >= 1, S::familyName(family) << " has one in " << T::shortName(m)); }
        // the counting below a strum: 1 to 5 in 5/4, 1 to 7 in 7/8, the groups are strong. The same as in LEARN; in 4/4 as it always was
        for (int m = 0; m < T::count; ++m)
        {
            Composer c(bars(fourChords, B::guitar, 8, m)); auto& w = c.panel(); CHECK(w.result.meter == m, "the song is in " << T::shortName(m)); int most = 0;
            for (int grid = 1; grid < S::gridCount; ++grid) for (int k = 0; k < 96; ++k)
            {
                bool strong = false, onBeat = false; const double at = S::gridBeats(grid) * k, inBar = std::fmod(at + 1.0e-7, T::barBeats(m)); const auto word = PnordeStrumEdit::countIn(m, grid, k, strong); const auto learn = w.countAt(at, m, onBeat); const int weight = T::weight(m, inBar);
                CHECK(word == learn.toStdString(), T::shortName(m) << ", " << S::gridName(grid) << ", " << k << ": " << word << " and " << learn); CHECK(strong == (T::get(m).denominator == 8 ? weight >= 1 : weight >= 0), T::shortName(m) << ", " << at << ": strong or not"); most = std::max(most, juce::String(word).getIntValue());
                if (m == T::m44) CHECK(word == PnordeStrumEdit::countName(grid, k), "4/4 as before: " << word);
            }
            CHECK(most == T::get(m).units, T::shortName(m) << " counts to " << most);
        }
        // the picture of every strum shows whole bars of its time
        for (int i : library)
        {
            const int chord[] { 45, 57, 60, 64, 69 }; PnordeDiagramView::Picture pic; pic.set(chord, 5, int(PnordeChordDiagram::piano), S::pack(i, 0)); const auto& s = pic.strip; const int bar = F::barOf(i); CHECK(!s.columns.empty() && s.meter == bar && s.columns[0].onBeat && s.columns[0].count == "1", S::pattern(i).name << ": it begins with ONE");
            const double beats = s.slotBeats * double(s.columns.size()), whole = beats / T::barBeats(bar); if (!s.once && !s.more && F::timesOf(i) != 0) CHECK(std::abs(whole - std::round(whole)) < 1.0e-6, S::pattern(i).name << ": " << beats << " beats shown");
            if (bar == T::m44) for (size_t k = 0; k < s.columns.size(); ++k) if (s.columns[k].count != PnordeStrumEdit::countName(S::gridOf(S::pack(i, 0)), int(k))) { CHECK(false, S::pattern(i).name << ": other numbers than before"); break; }
        }
        // the menus: STRUM cell, STRUM lane, STRUM EDITOR
        {
            forget(); Rig r(0); auto& e = *r.editor; auto& p = r.p; chords(p, 0, 3); showRow(e, P::chordRow); e.timerCallback(); pump(5); std::vector<std::pair<juce::String, int>> found; std::function<void(int)> chosen; int opened = 0;
            Editor::menuForTests = [&](juce::PopupMenu& m, const std::function<void(int)>& f) { ++opened; chosen = f; found.clear(); rowsBelow(m, "BY TIME SIGNATURE", false, {}, found); };
            const auto right = [&](int first, const std::function<bool(int)>& mayPlay) { std::map<juce::String, std::set<int>> want, is; for (int m = 1; m < T::count; ++m) for (int i : library) if ((F::timesOf(i) >> m & 1) != 0 && mayPlay(i)) want[T::shortName(m)].insert(i); for (const auto& [name, id] : found) is[name].insert(id - first); size_t n = 0; for (const auto& [name, l] : is) n += l.size(); return want == is && n == found.size() && !want.empty(); };
            e.showStrumCellMenu(0); CHECK(opened == 1 && right(100, [&](int i) { return e.strumUnavailableReason(0, i) == nullptr; }), "the menu of a STRUM cell: " << found.size() << " strums by time"); const int seven = S::findPattern("P7 STAB", S::piano); CHECK(seven > 0, "a strum in 7/8"); chosen(100 + seven); CHECK(S::patternOf(p.getStrumStep(0)) == seven && S::patternOf(p.getStrumStep(2)) == 0, "one cell");
            e.showStrumLaneMenu(); CHECK(opened == 2 && right(5000, [](int) { return true; }), "the menu of the STRUM lane: " << found.size()); const int five = S::findPattern("5 RIFF", S::guitar); chosen(5000 + five); CHECK(S::patternOf(p.getStrumStep(0)) == five && S::patternOf(p.getStrumStep(3)) == five, "every step");
            Editor::menuForTests = nullptr; e.showStrumEditor(0); pump(10); PnordeStrumEditorPanel* panel = nullptr; std::function<void(juce::Component&)> in = [&](juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* f = dynamic_cast<PnordeStrumEditorPanel*>(k)) panel = f; in(*k); } }; in(e); CHECK(panel != nullptr, "the STRUM EDITOR");
            if (panel != nullptr) { found.clear(); rowsBelow(*panel->patternSelect.getRootMenu(), "BY TIME SIGNATURE", false, {}, found); CHECK(right(1, [](int) { return true; }), "its list: " << found.size()); panel->patternSelect.setSelectedId(1 + seven, juce::sendNotificationSync); pump(5); CHECK(panel->patternSelect.getText() == S::pattern(seven).name && panel->current == seven, "it opens: " << panel->patternSelect.getText()); }
        }
    }
    // the list of strums: TIME shows what it says, for every player, in a song of every time
    std::map<int, int> oddOnes; int lists = 0;
    for (int player = 1; player < PnordeBand::performerCount; ++player) for (int meter = 0; meter < T::count; ++meter)
    {
        if ((player * T::count + meter) % parts != part) continue;
        Composer c(bars("0,0,0,0,-1,4,,;5,0,0,0,-1,4,,", player, 8, meter)); auto& w = c.panel(); c.press("3  STRUM"); w.openPicker(0); auto& k = w.picker; const int now = k.wish.now; k.clearFilters(); CHECK(k.isVisible() && k.wish.meter == meter, "open");
        for (int choice : { int(Picker::myBar), int(Picker::anyTime), int(Picker::oddTimes), int(T::m44), int(T::m34), int(T::m68), int(T::m54), int(T::m78), int(T::m98), int(T::m128) })
        {
            k.timeBox.setSelectedId(choice >= 0 ? 10 + choice : -choice, juce::sendNotificationSync); ++lists; std::set<int> want { now }, is; bool runs = false; int count = 0;
            for (int i : library)
            {
                if (!F::playerUses(player, S::pattern(i).family)) continue; const int times = F::timesOf(i); const bool fits = F::fitsMeter(i, meter);
                const bool wanted = choice == Picker::myBar ? fits : choice == Picker::anyTime ? true : choice == Picker::oddTimes ? (times & odd) != 0 : choice == T::m128 && meter == T::m128 ? fits && (times & (1 << T::m68 | 1 << T::m128)) != 0 : (times >> choice & 1) != 0;
                if (wanted) { want.insert(i); ++count; runs = runs || (choice >= 0 && !fits); }
            }
            for (int i = 0; i < S::userCount; ++i) if (S::userBank().get(i).used) { const int u = S::userFirst + i, times = F::timesOf(u); if (choice == Picker::myBar || choice == Picker::anyTime || (choice == Picker::oddTimes ? (times & odd) != 0 : (times >> choice & 1) != 0)) want.insert(u); }
            for (int row : k.rows) is.insert(k.all[size_t(row)].pattern); CHECK(is == want && int(is.size()) == k.shown(), PnordeBand::performerName(player) << " in " << T::shortName(meter) << ", " << k.timeBox.getText() << ": " << is.size() << " instead of " << want.size());
            CHECK(k.songIn.isVisible() == runs, PnordeBand::performerName(player) << " in " << T::shortName(meter) << ", " << k.timeBox.getText() << ": the button about the bar"); if (runs) { const int bar = k.otherBar(); CHECK(k.songIn.getButtonText() == "PUT THE SONG IN " + juce::String(T::shortName(bar)), k.songIn.getButtonText()); CHECK(std::any_of(k.rows.begin(), k.rows.end(), [&](int row) { const int i = k.all[size_t(row)].pattern; return !F::fitsMeter(i, meter) && F::fitsMeter(i, bar) && k.inTime(i); }), "one of them wants " << T::shortName(bar)); }
            if (choice == Picker::oddTimes) oddOnes[player] = count; if (runs) CHECK(k.acrossWords() == "Your song is in " + juce::String(T::shortName(meter)) + ": these strums run across its bars.", k.acrossWords());
        }
        k.clearFilters(); CHECK(k.timeShown == Picker::myBar && k.timeBox.getText() == "MY BAR: " + juce::String(T::shortName(meter)), "SHOW ALL: " << k.timeBox.getText());
        // NEW PERFORMANCE: strums of this time, and not always the same
        w.closePicker(); std::set<int> played; for (int take = 0; take < 8; ++take) { w.newPerformance(); for (const auto& s : w.result.chords) { const int i = S::patternOf(s.strumPacked); played.insert(i); CHECK(F::usable(i, player, meter), S::pattern(i).name << " in " << T::shortName(meter)); } } if (meter == T::m54 || meter == T::m78) CHECK(played.size() >= 2, PnordeBand::performerName(player) << " in " << T::shortName(meter) << ": " << played.size() << " strums");
    }
    for (const auto& [player, n] : oddOnes) CHECK(n >= 5, PnordeBand::performerName(player) << " has " << n << " odd strums"); std::cout << lists << " lists\n";
    // a strum in another time really plays, and runs across the bars: PLAY, DRAG CHORDS, the lanes, and a clip of the whole song
    int strums = 0, number = 0; size_t notes = 0;
    for (int player = 1; player < PnordeBand::performerCount; ++player) for (int turn : { 0, 1 })
    {
        if ((player * 2 + turn) % parts != part) continue;
        Composer c(bars(fourChords, player)); auto& w = c.panel(); auto& p = c.r.p; const int instrument = PnordeVoiceLeading::instrumentOf(w.result.performer); (void) instrument;
        for (int i : library)
        {
            const int times = F::timesOf(i); if (!F::playerUses(player, S::pattern(i).family) || times == 0 || F::fitsMeter(i, T::m44) || ++number % 2 != turn) continue;
            const std::string name = std::string(PnordeBand::performerName(player)) + ", " + S::pattern(i).name; const double grid = S::gridBeats(S::pattern(i).grid);
            w.edit([&] { w.strumsOn = true; for (auto& b : w.prog.blocks) b.rhythm = PnordeBand::rhythmFor(i, w.result.performer, w.meterNow); }); CHECK(w.prog.blocks[0].rhythm == PnordeBand::acrossRhythm + i, name << ": kept as a strum of another time"); for (const auto& s : w.result.chords) CHECK(S::patternOf(s.strumPacked) == i && s.role == 3, name << ": it plays, not another one");
            const auto want = slotsOf(i, 16.0, w.result.chords[0].notes.data(), w.result.chords[0].count); const auto tape = fromTape(PnordeMidiExport::hearLoop(w.result, 120.0, w.hands(), true, false)); const auto heard = heardIn(tape, grid); CHECK(slotsOf(heard) == want, name << ": PLAY, " << text(slotsOf(heard)) << "instead of " << text(want));
            CHECK(heardIn(fromClip(PnordeMidiExport::renderChords(w.result)), grid) == heard, name << ": DRAG CHORDS"); c.press("APPLY"); pump(5); if (w.askBox.open()) { w.askBox.choose(0); pump(5); }
            { Player play(p); play.play(32.0); play.stop(); CHECK(play.hanging() == 0, name << ": nothing hangs"); const auto song = play.notes(); std::vector<Note> first; for (const auto& n : song) if (n.at < 16.0 - grid * 0.25) first.push_back(n); CHECK(heardIn(first, grid) == heard, name << ": the lanes"); CHECK(slotsOf(heardIn(song, grid)) == slotsOf(i, 32.0, w.result.chords[0].notes.data(), w.result.chords[0].count), name << ": it goes on where it was"); alike(clipNotes(p, 8), song, name + ": the clip of the song", 1.0e-3); notes += song.size(); }
            p.setPlayHead(&c.r.head); ++strums;
            // choosing by ear: whole bars of its own time
            const auto loop = PnordeMidiExport::patternLoop(w.result, w.result.chords[0].notes.data(), w.result.chords[0].count, S::pack(i, -1), 2, 120.0, w.hands()); const double bars_ = loop.length / T::barBeats(F::barOf(i)), rounds = loop.length / F::lengthBeats(i); CHECK(std::abs(bars_ - 2.0) < 1.0e-6 && (std::abs(rounds - std::round(rounds)) < 1.0e-6 || rounds < 1.0), name << ": " << loop.length << " beats by ear");
            if (strums % 6 == 1)
            {   // saved and opened, and back from the lanes
                Composer again(w.memory()); auto& v = again.panel(); CHECK(v.result.chords.size() == w.result.chords.size() && v.prog.blocks[2].rhythm == PnordeBand::acrossRhythm + i && v.result.chords[2].strumPacked == w.result.chords[2].strumPacked, name << ": saved with the song"); CHECK(v.isLocked(1), "its padlock is closed");
                c.r.editor->dismissContainedPanel(); pump(20); c.r.editor->showBandPanel(); pump(20); auto& u = c.panel(); u.takeLane(); CHECK(u.strumsOn && u.prog.size() == 4 && u.prog.blocks[1].rhythm == PnordeBand::acrossRhythm + i && S::patternOf(u.result.chords[1].strumPacked) == i, name << ": FROM LANE"); break;
            }
        }
    }
    std::cout << strums << " strums across the bars, " << notes << " notes\n"; if (part != 0) return;
    // PUT THE SONG IN 7/8, and back
    for (int player : { int(B::guitar), int(B::piano) }) for (int bar : { int(T::m78), int(T::m54), int(T::m98), int(T::m34) })
    {
        forget(); Composer c(bars(fourChords, player)); auto& w = c.panel(); auto& k = w.picker; c.press("3  STRUM"); w.openPicker(1); const auto old = w.songNumber(); const auto memory = w.memory(); k.genreBox.setSelectedId(1, juce::sendNotificationSync); k.timeBox.setSelectedId(10 + bar, juce::sendNotificationSync); int row = 0; while (row < k.shown() - 1 && F::fitsMeter(k.all[size_t(k.rows[size_t(row)])].pattern, T::m44)) ++row; const int strum = k.all[size_t(k.rows[size_t(row)])].pattern; k.choose(row); pump(5);
        CHECK(w.strumOf(1) == strum && w.isLocked(1) && !w.isLocked(0) && F::fitsMeter(w.strumOf(0), T::m44), "one chord in another time: " << S::pattern(strum).name); CHECK(k.songIn.isVisible() && k.isVisible(), "the button"); const auto across = w.songNumber(); press(k.songIn); pump(5);
        CHECK(w.meterNow == bar && w.meterSelect.getSelectedId() == bar + 1 && k.wish.meter == bar && k.isVisible() && !k.songIn.isVisible(), "the song is in " << T::shortName(w.meterNow)); CHECK(k.timeBox.getItemText(0) == "MY BAR: " + juce::String(T::shortName(bar)) && k.timeShown == bar, k.timeBox.getItemText(0)); CHECK(w.strumOf(1) == strum && w.isLocked(1), "your strum stays");
        for (int i = 0; i < w.prog.size(); ++i) { CHECK(w.prog.blocks[size_t(i)].beats == w.barBeats(), "one bar each: " << w.prog.blocks[size_t(i)].beats); CHECK(F::fitsMeter(w.strumOf(i), bar), S::pattern(w.strumOf(i)).name << " fits " << T::shortName(bar)); } CHECK(w.message.isEmpty() || !w.message.contains("?"), w.message);
        w.goBack(); pump(5); CHECK(w.meterNow == T::m44 && k.wish.meter == T::m44 && w.songNumber() == across && w.prog.blocks[0].beats == 4 && w.strumOf(1) == strum && k.songIn.isVisible(), "UNDO: 4/4 again, the list too"); w.goForward(); pump(5); CHECK(w.meterNow == bar && k.wish.meter == bar && !k.songIn.isVisible(), "REDO"); w.goBack(); w.goBack(); pump(5); CHECK(w.songNumber() == old && !w.isLocked(1), "and before the choice"); (void) memory;
        const auto rowOf = [&](int pattern) { for (int i = 0; i < k.shown(); ++i) if (k.all[size_t(k.rows[size_t(i)])].pattern == pattern) return i; return -1; }; CHECK(rowOf(w.strumOf(1)) >= 0, "the strum of now is in the list again: " << S::pattern(w.strumOf(1)).name); CHECK(rowOf(strum) >= 0, "and yours, too");
        // for all chords; then PNORDE chooses again, in 4/4
        k.choose(rowOf(strum)); w.strumForAll(1); pump(5); for (int i = 0; i < 4; ++i) CHECK(w.strumOf(i) == strum && w.prog.blocks[size_t(i)].rhythm == PnordeBand::acrossRhythm + strum, "USE FOR ALL CHORDS"); w.toggleLock(2); CHECK(!w.isLocked(2) && F::fitsMeter(w.strumOf(2), T::m44), "its padlock opens"); w.copyStrum(0, 2); CHECK(w.strumOf(2) == strum, "copied onto it"); w.strumForAll(-1); for (int i = 0; i < 4; ++i) CHECK(!w.isLocked(i) && F::fitsMeter(w.strumOf(i), T::m44), "PNORDE chooses");
        w.closePicker(); w.meterSelect.setSelectedId(T::m68 + 1, juce::sendNotificationSync); w.openPicker(0); CHECK(k.timeShown == Picker::myBar && k.timeBox.getText() == "MY BAR: 6/8", "opened anew it shows what fits: " << k.timeBox.getText());
    }
    // strums you drew yourself: they stay yours in every bar, and TIME finds them by their length
    {
        forget(); const auto kept = S::userBank().get(9); S::UserSlot slot; slot.used = true; std::strncpy(slot.name, "MY SEVEN", sizeof(slot.name) - 1); std::strncpy(slot.score, "1 2 3 4 1 2 3", sizeof(slot.score) - 1); slot.grid = S::pattern(S::findPattern("5 RIFF", S::guitar)).grid; S::userBank().set(9, slot); const int mine = S::userFirst + 9;
        Composer c(bars(fourChords, B::guitar)); auto& w = c.panel(); auto& k = w.picker; c.press("3  STRUM"); w.openPicker(0); k.clearFilters(); CHECK(!k.cardOf(mine).isEmpty() || std::any_of(k.rows.begin(), k.rows.end(), [&](int r) { return k.all[size_t(r)].pattern == mine; }), "yours are in MY BAR"); CHECK(F::timesOf(mine) == 1 << T::m78, "seven eighths: " << F::timesOf(mine));
        for (int m : { T::m78, T::m54 }) { k.timeBox.setSelectedId(10 + m, juce::sendNotificationSync); CHECK(std::any_of(k.rows.begin(), k.rows.end(), [&](int r) { return k.all[size_t(r)].pattern == mine; }) == (m == T::m78), "in 7/8, not in 5/4"); } w.pickRhythm(mine); CHECK(w.strumOf(0) == mine && w.prog.blocks[0].rhythm == PnordeBand::ownRhythm + mine, "saved as before"); w.closePicker(); S::userBank().set(9, kept);
    }
    // broken numbers in a song do no harm
    for (const char* broken : { "0,0,0,0,-1,4,,,0,10000", "0,0,0,0,-1,4,,,0,10999", "0,0,0,0,-1,4,,,0,11023", "0,0,0,0,-1,4,,,0,20000", "0,0,0,0,-1,4,,,0,2147483647" }) { Composer c(bars(broken, B::guitar)); auto& w = c.panel(); CHECK(w.prog.size() == 1 && PnordeBand::validRhythm(w.prog.blocks[0].rhythm) && w.result.valid && !w.result.chords.empty(), broken); }
    // the page: nothing overlaps, every word fits, in every theme and every time
    for (int theme : { 0, 1, 5, 9 }) for (int bar : { int(T::m44), int(T::m78), int(T::m128) })
    {
        forget(); Composer c(bars(fourChords, B::piano), theme); auto& w = c.panel(); auto& k = w.picker; c.press("3  STRUM"); w.openPicker(1); k.timeBox.setSelectedId(10 + bar, juce::sendNotificationSync); pump(5); std::vector<juce::Component*> parts_;
        for (auto* child : k.getChildren()) if (child->isVisible())
        {
            CHECK(k.getLocalBounds().contains(child->getBounds()), "inside the page: " << child->getBounds().toString()); for (auto* o : parts_) CHECK(!o->getBounds().intersects(child->getBounds()), "side by side: " << child->getBounds().toString() << " and " << o->getBounds().toString()); parts_.push_back(child);
            if (auto* b = dynamic_cast<juce::TextButton*>(child)) { const int need = juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(12.0f, true), b->getButtonText())); CHECK(need + 8 <= b->getWidth(), b->getButtonText() << ": " << need << " in " << b->getWidth()); }
        }
        CHECK(k.songIn.isVisible() == (bar == T::m78), "the button in theme " << theme << " (slow triplets, called 12/8, fit 4/4)"); if (k.songIn.isVisible()) { const int room = k.songIn.getX() - 458, need = juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(11.0f, true), k.acrossWords())); CHECK(need <= room * 2, "the sentence has two lines: " << need << " in " << room); }
    }
}
static void keysPictures(const juce::File& folder)
{
    for (int theme : { 0, 1, 5, 9 }) for (int which : { 0, 1, 2, 3, 4 })
    {
        if (theme != 0 && which == 4) continue;
        forget(); Clock clock; Rig r(theme); auto& e = *r.editor; auto& p = r.p; e.motion.on = false; full(p); p.setExperimentalLightsEnabled(true); if (which == 1) p.setKeysThru(true); if (which >= 2) p.setKeysMove({ true, which == 3 ? 1 : 0, which == 3 ? 1 : 0, which == 3 ? 1 : 0 }); if (which == 4) p.setKey(9);
        juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; for (int i = 0; i < 90; ++i) { r.head.info.setBpm(120.0); r.head.info.setIsPlaying(true); r.head.info.setPpqPosition(i * 0.02); midi.clear(); if (i == 20 && which != 3) midi.addEvent(juce::MidiMessage::noteOn(1, which == 4 ? 93 : 66, juce::uint8(90)), 0); p.processBlock(audio, midi); }
        e.syncFromProcessor(true); e.resized(); for (int i = 0; i < 30; ++i) { PnordeMotion::testClock() += 40.0; e.timerCallback(); } const auto name = "keys_" + juce::String(theme) + "_" + juce::String(which); if (which == 3) save(picture(e), folder, name + "_page");
        e.keysButton.onClick(); if (auto* w = keysWindow(e)) { e.popupOverlay->setAlpha(1.0f); save(picture(*w), folder, name); if (which == 2) save(picture(e), folder, name + "_page"); }
    }
}
// SHOW ME AROUND with every new lane, the page with all gestures, and the GUIDE of the list of strums
static void guidePictures(const juce::File& folder)
{
    for (int theme : { 0, 5, 1 }) for (int small : { 0, 1 })
    {
        if (small && theme != 0) continue;
        forget(); Clock clock; Rig r(theme); auto& e = *r.editor; auto& p = r.p; e.motion.on = false; if (small) e.setSize(960, 760); full(p); chords(p, 2); p.setStrumShown(true); const int roll = p.addOptionalLane(rollType); p.setRatchet({ true }); p.setLaneValue(roll, 0, 4); p.setLaneValue(roll, 5, 8); mutate(p, { 20, 40, M::restore, 0, 10 });
        p.setCellRounds(0, 2, N::make(4, 8)); p.setCellRounds(0, 5, N::make(2, 2)); p.setStepNudge(3, 30); e.syncFromProcessor(true); e.resized(); e.showGuide(); auto* g = dynamic_cast<PnordeGuide*>(e.guide.get()); if (g == nullptr) continue;
        for (int i = 0; i < int(g->all().size()); ++i) { const auto title = g->all()[size_t(i)].title; if (!juce::StringArray { "NOT EVERY TIME", "M IS FOR MUTE", "MORE LANES", "YOUR CHORDS", "ROLLS", "IT CHANGES BY ITSELF", "YOUR KEYBOARD", "MORE HELP" }.contains(title)) continue; g->show(i); for (int k = 0; k < 20; ++k) { PnordeMotion::testClock() += 40.0; e.timerCallback(); } save(picture(e), folder, "tour_" + juce::String(theme) + (small ? "s_" : "_") + title.toLowerCase().retainCharacters("abcdefghijklmnopqrstuvwxyz")); }
        g->finish(); if (theme == 0) { e.showHelpPanel(); pump(5); if (e.popupOverlay != nullptr) { e.popupOverlay->setAlpha(1.0f); save(picture(e), folder, juce::String("tour_help") + (small ? "_s" : "")); PnordeHelpPanel* page = nullptr; std::function<void(juce::Component&)> find = [&](juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* f = dynamic_cast<PnordeHelpPanel*>(k)) page = f; find(*k); } }; find(e); if (page != nullptr) save(picture(*page), folder, "tour_helppage"); } e.dismissContainedPanel(); }
    }
    for (int theme : { 0, 5 })
    {
        forget(); Composer c(bars(fourChords, PnordeBand::guitar), theme); auto& w = c.panel(); c.press("3  STRUM"); w.openPicker(1); c.press("GUIDE"); if (!w.guideOpen()) continue; for (int i = 0; i < 3; ++i) { w.guide->show(i); pump(20); save(picture(w), folder, "tour_strums_" + juce::String(theme) + "_" + juce::String(i)); }
    }
}
static void pictures(const juce::File& folder)
{
    if (juce::SystemStats::getEnvironmentVariable("ONLY_GUIDE", {}).isNotEmpty()) { guidePictures(folder); return; }
    if (juce::SystemStats::getEnvironmentVariable("ONLY_KEYS", {}).isNotEmpty()) { keysPictures(folder); return; }
    // SEQ rests, pale cells, and the window that warns
    for (int theme : { 0, 1, 5, 9 }) for (int columns : { 16, 32, 8 })
    {
        if (columns != 16 && theme != 0) continue;
        forget(); Clock clock; Rig r(theme); auto& e = *r.editor; auto& p = r.p; e.motion.on = false; e.setVisibleSteps(columns); full(p); p.setExperimentalLightsEnabled(true); if (theme == 9) p.setDarknessPercent(60); for (int i = 0; i < 16; ++i) { p.setCellRounds(0, i, N::make(4, 8)); if (i % 3 == 0) p.setCellRounds(1, i, N::make(2, 2)); if (i % 4 == 2) p.setCellRounds(2, i, N::make(3, 1)); } p.setStepNudge(3, 25); p.setCellProbability(0, 6, 60); e.syncFromProcessor(true); e.resized();
        playIn(r, 5.2); for (int i = 0; i < 40; ++i) { PnordeMotion::testClock() += 40.0; e.timerCallback(); } const auto name = "rests_" + juce::String(theme) + (columns == 16 ? juce::String() : "_" + juce::String(columns)); save(picture(e), folder, name); if (columns != 16) continue;
        clickAt(e, e.cell(0, 6).getCentre(), rightButton); if (auto* w = cellWindow(e)) { w->timerCallback(); e.popupOverlay->setAlpha(1.0f); save(picture(e), folder, name + "_window"); } e.dismissContainedPanel();
    }
    if (juce::SystemStats::getEnvironmentVariable("ONLY_RESTS", {}).isNotEmpty()) return;
    // MUTATE: the lane, its controls, and the frames in all the lanes it has changed
    for (int theme : { 0, 1, 5, 9 }) for (int columns : { 16, 32, 8 })
    {
        if (columns != 16 && theme != 0) continue;
        forget(); Clock clock; Rig r(theme); auto& e = *r.editor; auto& p = r.p; e.motion.on = false; e.setVisibleSteps(columns); p.setExperimentalLightsEnabled(true); if (theme == 9) p.setDarknessPercent(65); everything(p, 2); const int row = mutate(p, { M::restore, 20, 35, 0, 60, 80, 100, M::restore }, M::allTargets, 3); p.moveVisualLaneBefore(row, 1);
        juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; for (int i = 0; i < 180; ++i) { r.head.info.setBpm(120.0); r.head.info.setIsPlaying(true); r.head.info.setPpqPosition(i * 0.02); midi.clear(); p.processBlock(audio, midi); if (i % 8 == 0) { PnordeMotion::testClock() += 40.0; e.timerCallback(); } }
        const auto name = "mutate_" + juce::String(theme) + (columns == 16 ? juce::String() : "_" + juce::String(columns)); e.syncFromProcessor(true); e.resized(); save(picture(e), folder, name + "_a"); e.scrollY = e.targetScrollY = e.maxScroll() * 0.5f; e.resized(); save(picture(e), folder, name + "_b"); e.scrollY = e.targetScrollY = e.maxScroll(); e.resized(); save(picture(e), folder, name + "_c");
        if (theme == 0 && columns == 16) { p.setMutateLocked(true); e.timerCallback(); e.scrollY = e.targetScrollY = 0.0f; e.resized(); save(picture(e), folder, name + "_locked"); p.setLaneMuted(row, true); e.timerCallback(); save(picture(e), folder, name + "_muted"); }
    }
    for (int theme : { 0, 1, 5, 9 })
    {
        forget(); Clock clock; Rig r(theme); auto& e = *r.editor; auto& p = r.p; e.motion.on = false; r.head.info.setBpm(120.0); p.setExperimentalLightsEnabled(true); if (theme == 9) p.setDarknessPercent(60); full(p); chords(p, 2); p.setProgramLaneEnabled(true); p.setCellRounds(1, 4, N::make(3, 4)); for (int row : { 1, 3, chordLane, programLane }) p.setLaneMuted(row, true);
        juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; for (int i = 0; i < 130; ++i) { r.head.info.setIsPlaying(true); r.head.info.setPpqPosition(i * 0.02); midi.clear(); p.processBlock(audio, midi); if (i % 8 == 0) { PnordeMotion::testClock() += 40.0; e.timerCallback(); } }
        e.syncFromProcessor(true); e.resized(); save(picture(e), folder, "mute_" + juce::String(theme)); e.scrollY = e.targetScrollY = e.maxScroll(); e.resized(); save(picture(e), folder, "mute_low_" + juce::String(theme));
    }
    for (int theme : { 0, 5, 1 })
    {
        forget(); Clock clock; Rig r(theme); auto& e = *r.editor; auto& p = r.p; p.setProgramLaneEnabled(true); e.motion.on = false; r.head.info.setBpm(120.0); p.setExperimentalLightsEnabled(theme != 1);
        for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, i % 3 != 1); p.setLaneValue(1, i, (i * 5 % 12) * 10); p.setLaneValue(2, i, 40 + i * 3); }
        p.setCellRounds(0, 2, N::make(4, 8)); p.setCellRounds(0, 5, N::make(4, 5)); p.setCellRounds(0, 6, N::make(8, 0x81)); p.setCellRounds(0, 8, N::make(2, 2)); p.setCellProbability(0, 6, 60); p.setCellProbability(0, 9, 30); p.setStepNudge(3, 30); p.setStepNudge(6, -45); p.setStepNudge(11, -12); p.setCellRounds(1, 4, N::make(3, 4)); p.setCellRounds(2, 7, N::make(7, 0x29)); p.setCellProbability(2, 7, 50); p.setCellRounds(P::laneCount, 1, N::make(4, 8));
        juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; for (int i = 0; i < 230; ++i) { r.head.info.setIsPlaying(true); r.head.info.setPpqPosition(i * 0.02); midi.clear(); p.processBlock(audio, midi); if (i % 8 == 0) { PnordeMotion::testClock() += 40.0; e.timerCallback(); } }
        e.syncFromProcessor(true); e.resized(); save(picture(e), folder, "signs_" + juce::String(theme));
        for (int columns : { 8, 32 }) { e.setVisibleSteps(columns); e.syncFromProcessor(true); e.resized(); save(picture(e), folder, "signs_" + juce::String(theme) + "_" + juce::String(columns)); } e.setVisibleSteps(16); e.resized();
        const auto b = e.cell(0, 6); clickAt(e, b.getCentre(), rightButton); if (auto* w = cellWindow(e)) { w->timerCallback(); e.popupOverlay->setAlpha(1.0f); save(picture(e), folder, "cell_" + juce::String(theme)); } e.dismissContainedPanel();
        const auto c = e.cell(1, 7); clickAt(e, c.getCentre(), rightButton); if (auto* w = cellWindow(e)) { e.popupOverlay->setAlpha(1.0f); save(picture(*w), folder, "cell_pitch_" + juce::String(theme)); } e.dismissContainedPanel();
    }
}

// ---- r: safety. What if EVERY cell sits out most of the time? -------------------------------------------------
namespace
{
// Everything PNORDE has, each lane with its own length, place and speed, and nearly every cell only every Nth time.
void wild(P& p, juce::Random& d, bool everyCell, bool programs = false)
{
    everything(p, d.nextInt(3)); if (p.getMutateRow() < 0 && d.nextBool()) mutate(p, { M::restore, 100, 50, 20 }, M::allTargets, 1 + d.nextInt(4));
    if (programs) { p.setProgramLaneEnabled(true); p.setProgramLaneLength(4); p.setProgramLaneDivision(3); for (int i = 0; i < 4; ++i) p.setProgramLaneValue(i, 1 + d.nextInt(4)); }
    p.setGlobalReverse(d.nextInt(4) == 0); p.setGlobalClockIndex(d.nextInt(5));
    for (int row = 0; row <= P::laneCount; ++row)
    {
        if (row >= 7 && row < P::laneCount && !p.isOptionalLaneEnabled(row)) continue;
        if (row < P::laneCount)
        {
            const int length = 1 + d.nextInt(d.nextInt(4) == 0 ? 128 : 20), begin = d.nextInt(3) == 0 ? d.nextInt(length) : 0; const bool changes = row == p.getMutateRow();
            p.setLaneLength(row, length); p.setLaneBegin(row, begin); p.setLaneStartStep(row, begin + d.nextInt(length - begin)); p.setLaneRotation(row, d.nextInt(9) - 4); p.setLaneDirection(row, d.nextInt(4)); p.setLaneTiming(row, d.nextInt(3));
            if (!changes) { p.setLaneDivision(row, d.nextInt(5)); p.setLaneSwing(row, 50 + d.nextInt(26)); }
        }
        for (int i = 0; i < 128; ++i)
        {
            p.setCellRounds(row, i, everyCell || d.nextInt(4) > 0 ? N::make(2 + d.nextInt(7), 1 << d.nextInt(8)) : 0); if (d.nextInt(6) == 0) p.setCellProbability(row, i, d.nextInt(101));
            if (row == 0) { p.setStepEnabled(i, d.nextInt(3) > 0); if (d.nextInt(4) == 0) p.setStepNudge(i, d.nextInt(91) - 45); }
        }
    }
}
bool sane(const std::vector<Event>& all)
{ for (const auto& e : all) { const int kind = e.data[0] & 0xf0; if (e.size < 1 || e.size > 3 || kind < 0x80 || kind == 0xf0) return false; for (int i = 1; i < e.size; ++i) if (e.data[size_t(i)] < 0 || e.data[size_t(i)] > 127) return false; } return true; }
}
static void theSafety()
{
    juce::Random d(4711);
    // the maths: when does something play again? Never later than after seven rounds. Compared with plain counting
    for (int n = 0; n < 3000; ++n)
    {
        N::Whole w; std::vector<int> cells; for (int i = d.nextInt(6); i > 0; --i) { cells.push_back(d.nextInt(30) == 0 ? 0 : N::make(2 + d.nextInt(7), d.nextBool() ? 1 << d.nextInt(8) : 1 + d.nextInt(255))); w.add(cells.back()); }
        const auto plays = [&](std::int64_t r) { return std::any_of(cells.begin(), cells.end(), [&](int c) { return N::plays(c, r); }); }; const int all = w.period(); CHECK(all >= 1 && N::displayCycle % all == 0, "it begins again after " << all); int silent = 0;
        for (int r = -20; r < all + 20; ++r) { CHECK(w.playsIn(r) == plays(r) && w.playsIn(r) == w.playsIn(r + all), "round " << r); const int wait = w.wait(r); CHECK(wait >= 0 && wait < N::most, "seven rounds at most: " << wait); if (!cells.empty()) { CHECK(plays(r + wait), "then it plays"); for (int k = 0; k < wait; ++k) CHECK(!plays(r + k), "and not before"); } else CHECK(wait == 0, "an empty lane does not wait"); silent += r >= 0 && r < all && !plays(r); }
        CHECK(w.silence().empty() == (cells.empty() || silent == 0), "in words: " << w.silence()); if (!cells.empty() && silent > 0 && all > 8) CHECK(w.silence() == std::to_string(silent) + " of " + std::to_string(all) + " rounds", w.silence());
    }
    { N::Whole w; w.add(N::make(4, 8)); CHECK(w.silence() == "round 1, 2 and 3 of 4", w.silence()); w.add(N::make(4, 2)); CHECK(w.silence() == "round 1 and 3 of 4", w.silence()); N::Whole two; two.add(N::make(2, 2)); CHECK(two.silence() == "round 1 of 2", two.silence()); two.add(0); CHECK(two.silence().empty() && two.wait(0) == 0, "one plays every time"); }
    // the question of the user: every step of SEQ plays every Nth time. Silent, then it plays, then silent again. For all N, forwards and backwards
    for (int many = 2; many <= 8; ++many) for (int in = 0; in < many; ++in) for (int direction : { 0, 1 })
    {
        P p; plain(p); p.setLaneLength(0, 4); p.setLaneDirection(0, direction); for (int i = 0; i < 4; ++i) { p.setStepEnabled(i, true); p.setCellRounds(0, i, N::make(many, 1 << in)); } Player play(p); play.play(many * 2.0); play.stop();
        std::set<int> want; for (int turn : { in, in + many }) for (int k = 0; k < 4; ++k) want.insert(turn * 4 + k); CHECK(stepsOf(play.notes()) == want, "every " << many << ", in round " << in + 1 << ": " << text(stepsOf(play.notes()))); CHECK(play.hanging() == 0, "nothing hangs"); CHECK(p.seqTogether().wait(0) == in, "it says when: " << p.seqTogether().wait(0));
    }
    // every cell of every lane: SEQ plays in its rounds, all others rest on the cell they begin with, then on the last one that played. Again after STOP: the same
    for (int turned : { 0, 3 }) for (int start : { 0, 2 }) for (int begin : { 0, 1 })
    {
        P p; plain(p); for (int row = 0; row < 7; ++row) { p.setLaneLength(row, 4); p.setLaneBegin(row, begin); p.setLaneStartStep(row, begin + start % (4 - begin)); p.setLaneRotation(row, turned); } for (int i = 0; i < 4; ++i) { p.setStepEnabled(i, true); p.setLaneValue(2, i, 20 + i * 20); p.setLaneValue(1, i, i * 20); } for (int i = 0; i < 128; ++i) { p.setCellRounds(1, i, N::make(3, 4)); p.setCellRounds(2, i, N::make(2, 2)); }
        const int n = 4 - begin; const auto cell = [&](int k) { return PnordeRotation::sourceFrom(PnordePlayback::indexFrom(k, begin, 4, 0, begin + start % n, 0), begin, 4, turned); }; Player play(p); std::vector<Event> before;
        for (int pass = 0; pass < 3; ++pass)
        {
            play.play(n * 12 * 0.25); play.stop(); const auto notes = play.notes(); CHECK(int(notes.size()) == n * 12, "a note on every step: " << notes.size()); int loud = cell(0), high = cell(0);
            for (int k = 0; k < juce::jmin(n * 12, int(notes.size())); ++k) { if ((k / n) % 2 == 1) loud = cell(k); if ((k / n) % 3 == 2) high = cell(k); CHECK(notes[size_t(k)].velocity == juce::roundToInt((20 + loud * 20) * 1.27) && notes[size_t(k)].key == 48 + juce::roundToInt(p.getEffectivePitchOffsetSemitones(high * 20)), "step " << k << ", turned " << turned << ", start " << start << ", begin " << begin << ", pass " << pass << ": " << notes[size_t(k)].velocity << "/" << notes[size_t(k)].key); }
            if (pass > 0) same(before, play.heard, "from the top it is the same again"); before = play.heard; play.again();
        }
    }
    // a lane gets shorter while it rests on a cell that is gone now: it takes one that is there
    { P p; plain(p); p.setLaneDivision(2, 1); for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, true); p.setLaneValue(2, i, i < 4 ? 40 : 90); p.setCellRounds(2, i, N::make(2, i < 4 ? 2 : 1)); } Player play(p); play.play(4.0); p.setLaneLength(2, 4); for (int i = 0; i < 4; ++i) p.setCellRounds(2, i, N::make(8, 128)); play.play(1.0); play.stop(); const auto notes = play.notes(); CHECK(!notes.empty() && notes.back().velocity == juce::roundToInt(40 * 1.27), "a cell of the lane: " << (notes.empty() ? -1 : notes.back().velocity)); }
    // anything goes: whole songs full of it. Nothing hangs, nothing is struck twice, every number is a real one, and it stays fast
    double busy = 0.0, calm = 0.0; int events = 0, silentOnes = 0;
    for (int seed = 0; seed < 90; ++seed)
    {
        juce::Random dice(seed * 77 + 5); P p; wild(p, dice, seed % 2 == 0); const double tempo = seed % 9 == 8 ? 999.0 : seed % 9 == 7 ? 20.0 : 120.0; const auto song = songOf(p);
        Player play(p, tempo); const auto t0 = std::chrono::steady_clock::now(); if (seed % 3 == 0) play.play(48.0, { 480 }); else if (seed % 3 == 1) play.play(48.0, { 64, 2000, 7, 512 }); else play.play(48.0, { 8192 }); play.stop(); busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        CHECK(play.hanging() == 0, "song " << seed << ": " << play.hanging() << " notes hang"); CHECK(sane(play.heard), "song " << seed << ": real MIDI only"); CHECK(songOf(p) == song, "song " << seed << ": playing changes nothing"); events += int(play.heard.size()); silentOnes += play.notes().empty();
        // the same song without: it must not be much faster
        if (seed % 3 != 2) continue; for (int row = 0; row <= P::laneCount; ++row) p.clearWishes(row); for (int row = 0; row <= P::laneCount; ++row) CHECK(p.cellsWithWishes(row) == 0, "row " << row << " is normal again"); Player plain(p, tempo); const auto t1 = std::chrono::steady_clock::now(); plain.play(48.0, { 8192 }); plain.stop(); calm += std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count(); CHECK(plain.hanging() == 0, "nothing hangs without, either");
    }
    CHECK(busy < 90.0 && events > 20000, "90 songs of 48 beats: " << busy << " s, " << events << " events"); std::cout << "90 wild songs: " << busy << " s, " << events << " events, " << silentOnes << " without a note; a third of them without wishes: " << calm << " s\n";
    // the block size does not matter, a clip is what you hear, and a saved song plays the same
    for (int seed = 0; seed < 24; ++seed)
    {
        juce::Random dice(seed * 131 + 9); P p; wild(p, dice, seed % 3 != 0); p.setGlobalClockIndex(2); if (const int row = [&] { for (int r = 7; r < P::laneCount; ++r) if (p.isOptionalLaneEnabled(r) && p.getOptionalLaneType(r) == int(PnordeLane::Type::midiChannel)) return r; return -1; }(); row >= 0) p.removeOptionalLane(row);
        const auto live = [&](P& q, std::initializer_list<int> sizes) { Player play(q); play.play(16.0, sizes); play.stop(); CHECK(play.hanging() == 0, "nothing hangs"); return play.notes(); }; const auto one = live(p, { 480 }); if (one.empty()) continue; alike(one, live(p, { 64, 1000, 33 }), "song " + juce::String(seed) + ", other blocks", 1.0e-3); alike(clipNotes(p, 4), one, "the clip of song " + juce::String(seed), 1.0e-3);
        P q; CHECK(open(q, songOf(p)), "it opens"); alike(live(q, { 480 }), one, "song " + juce::String(seed) + ", saved and opened", 1.0e-3);
    }
    // four Quick Programs that switch each other, all of them full of it
    for (int seed = 0; seed < 6; ++seed)
    {
        juce::Random dice(seed * 19 + 3); P p; for (int slot = 0; slot < 4; ++slot) { p.selectProgram(slot); pump(5); wild(p, dice, true, true); } p.selectProgram(0); pump(5); Player play(p); for (int k = 0; k < 40; ++k) { play.play(1.0, { 480, 1024 }); pump(1); } play.stop(); CHECK(play.hanging() == 0 && sane(play.heard), "four programs, seed " << seed << ": " << play.hanging() << " hang");
    }
    // as fast as it can be: one step per lane, 1/32 at four times the speed, 999 BPM, and the longest blocks
    { P p; everything(p); mutate(p, { 100 }, M::allTargets, 0); p.setGlobalClockIndex(0); for (int row = 0; row < P::laneCount; ++row) { if (row >= 7 && !p.isOptionalLaneEnabled(row)) continue; p.setLaneLength(row, 1); p.setLaneDivision(row, 0); p.setLaneTiming(row, 1); for (int i = 0; i < 128; ++i) p.setCellRounds(row, i, N::make(8, 128)); } p.setStepEnabled(0, true); Player play(p, 999.0); const auto t0 = std::chrono::steady_clock::now(); play.play(400.0, { 8192 }); play.stop(); const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), real = 400.0 * 60.0 / 999.0; CHECK(play.hanging() == 0 && sane(play.heard) && took < real * 0.5, "as fast as it can be: " << took << " s for " << real << " s"); std::cout << "as fast as it can be: " << took << " s for " << real << " s of music\n"; }
}

// ---- v: KEYS: MOVE. The key you press moves the whole sequence ------------------------------------------------
namespace
{
using K = PnordeKeysMove;
void moves(P& p, int newKey = K::goesOn, int letGo = K::keepsPlaying, int notes = K::sameShape) { p.setKeysMove({ true, newKey, letGo, notes }); }
void bass(P& p) { p.setBassOn(true); p.setBassLength(8); p.setBassDivision(2); juce::Random d(9); PnordeBassLines::Wish w; w.idea = 3; PnordeBassLines::Song song; const auto lane = PnordeBassLines::write(song, w).lane; for (int i = 0; i < 128; ++i) p.setBassCell(i, lane.at(i)); p.setBassLength(lane.length); }
// The keys that sound at this moment. Empty when something begins or ends too near to it.
bool sounds(const std::vector<Note>& l, double at, std::multiset<int>& out, double near_ = 0.003)
{ out.clear(); for (const auto& n : l) { if (std::abs(n.at - at) < near_ || (n.end >= 0.0 && std::abs(n.end - at) < near_)) return false; if (n.at < at && (n.end < 0.0 || n.end > at)) out.insert(n.key); } return true; }
std::multiset<int> moved(const std::multiset<int>& s, int by, int octave = 12) { std::multiset<int> m; for (int k : s) { k += by; while (k < 0) k += octave; while (k > 127) k -= octave; m.insert(k); } return m; }
std::string text(const std::multiset<int>& s) { std::string t; for (int v : s) t += std::to_string(v) + " "; return t; }
// The same music from `from` to `to`, `by` keys higher; b is `later` beats behind a.
void sameMusic(const std::vector<Note>& a, const std::vector<Note>& b, double from, double to, int by, const juce::String& what, double later = 0.0, int octave = 12)
{
    int looked = 0, notes = 0, wrong = 0; std::multiset<int> x, y;
    for (double t = from + 0.0071; t < to; t += 0.0373) if (sounds(a, t, x) && sounds(b, t + later, y)) { ++looked; notes += int(x.size()); if (moved(x, by, octave) != y && ++wrong == 1) CHECK(false, what << ": at " << t + later << " " << text(y) << "instead of " << text(moved(x, by, octave))); }
    CHECK(wrong == 0 && looked > int((to - from) * 10.0), what << ": " << wrong << " of " << looked << " moments are different"); CHECK(notes > 0, what << ": there is music");
}
}
static void theKeys()
{
    // the maths of it
    constexpr int major = 0xAB5;
    for (int key = 0; key < 12; ++key) for (bool stay : { false, true })
    {
        const int scale = ((major << key) | (major >> (12 - key))) & 0xfff; const auto m = K::Map::of(60 + key, key, scale, stay, 12), up = K::Map::of(72 + key, key, scale, stay, 12), none = K::Map::of(K::never, key, scale, stay, 12);
        for (int n = 0; n < 128; ++n) { CHECK(m(n) == n && none(n) == n, "the KEY note in the middle plays as written"); if (n < 116) CHECK(up(n) == n + 12, "an octave higher"); }
        for (int pressed = 0; pressed < 128; ++pressed) { const auto any = K::Map::of(pressed, key, scale, stay, 12); for (int n = 0; n < 128; ++n) { const int to = any(n); CHECK(to >= 0 && to < 128, "on the keyboard"); if (!stay) CHECK((to - n - (pressed - 60 - key)) % 12 == 0, "so many keys"); else if ((scale >> (n % 12)) & 1) CHECK((scale >> (to % 12)) & 1, "a note of the scale stays one: " << n << " > " << to); } }
    }
    { const auto d = K::Map::of(62, 0, major, true, 12), f = K::Map::of(65, 0, major, false, 12); CHECK(d(60) == 62 && d(64) == 65 && d(67) == 69 && d(61) == 63, "STAY IN MY SCALE: C E G becomes D F A"); CHECK(f(60) == 65 && f(64) == 69 && f(127) == 120, "SAME SHAPE, folded at the end of the keyboard"); }
    { K::Keys k; CHECK(k.press(64, 1.0) == K::Keys::fresh && k.press(60, 1.01) == K::Keys::lower && k.press(67, 1.02) == K::Keys::nothing && k.key() == 60, "a chord: its lowest note counts"); CHECK(k.press(72, 2.0) == K::Keys::fresh && k.key() == 72, "the newest key counts"); k.release(72); CHECK(k.key() == 60 && k.any(), "back to the one before"); k.release(60); CHECK(k.key() == K::never && k.any(), "the others do not count, but they are down"); k.release(64); k.release(67); CHECK(!k.any(), "all up"); for (int n = 0; n < 60; ++n) k.press(n, 5.0 + n); k.clear(); CHECK(!k.any() && k.key() == K::never, "nothing overflows"); }
    // off: your keys go straight through, and the song is as always. MOVE without a key: as written, a hair later
    for (int mode : { 0, 1, 2 })
    {
        P p; everything(p, mode); bass(p); Player play(p); play.play(12.0); play.stop(); const auto before = play.notes(); play.again(); play.key(1.0, 20, 9.0); play.key(3.1, 21, 5.0); play.play(12.0); play.stop(); const auto through = play.notes(); std::vector<Note> yours, song; for (const auto& n : through) (n.key < 22 ? yours : song).push_back(n);
        CHECK(yours.size() == 2 && std::abs(yours[0].at - 1.0) < 1.0e-6 && std::abs(yours[0].end - 9.0) < 1.0e-6, "KEYS: OFF: you hear your keys: " << yours.size()); alike(before, song, "KEYS: OFF, mode " + juce::String(mode), 1.0e-9);
        play.again(); play.keys.clear(); moves(p); play.play(12.0); play.stop(); alike(before, play.notes(), "MOVE, no key, mode " + juce::String(mode)); CHECK(play.hanging() == 0 && p.getMovingKey() == K::never, "nothing hangs");
    }
    // the key from the beginning, all outputs, all players: everything is so much higher
    for (int output : { 0, 1, 2, 3 }) for (int mode : { 0, 1, 2 }) for (int pressed : { 66, 53, 60, 84 })
    {
        P p; everything(p, mode); bass(p); p.setOutputMode(output); moves(p); Player play(p); play.play(8.0); play.stop(); const auto before = play.notes(); play.again(); play.key(0.0, pressed, 7.5); play.play(8.0); const int by = output == PnordeTuningOutput::keymap ? int(std::lround((pressed - 60) * p.getKeymapDivisions() / 12.0)) : pressed - 60;
        CHECK(p.getMovingKey() == pressed && !p.isWaitingForKey(), "the button knows the key: " << p.getMovingKey()); play.stop(); const juce::String what = "output " + juce::String(output) + ", mode " + juce::String(mode) + ", key " + juce::String(pressed);
        sameMusic(before, play.notes(), 0.0, 8.0, by, what, 0.0, output == PnordeTuningOutput::keymap ? p.getKeymapDivisions() : 12); CHECK(play.hanging() == 0, what << ": nothing hangs"); CHECK(before.size() == play.notes().size(), what << ": " << before.size() << " and " << play.notes().size() << " notes");
    }
    // GOES ON: a new key in the middle. Until then as before, and what rings goes along. Whatever sample it comes on
    for (int mode : { 0, 1, 2 }) for (double at : { 5.1, 6.0, 7.24, 4.0 }) for (int samples : { 0, -1, 1 })
    {
        P p; everything(p, mode); bass(p); p.setStrumHumanise(0); moves(p); Player play(p); play.play(12.0); play.stop(); const auto before = play.notes(); play.again(); play.key(at, 65, 11.0, samples); play.play(12.0); play.stop(); const auto after = play.notes(); const juce::String what = "mode " + juce::String(mode) + ", a key at " + juce::String(at) + (samples < 0 ? " early" : samples > 0 ? " late" : "");
        sameMusic(before, after, 0.0, at - 0.01, 0, what + ", before"); sameMusic(before, after, at + 0.13, 12.0, 5, what + ", after"); CHECK(play.hanging() == 0, what << ": nothing hangs"); CHECK(after.size() >= before.size() && after.size() <= before.size() + 14, what << ": only what rings is struck again: " << before.size() << " " << after.size());
        for (const auto& n : after) CHECK(n.end - n.at > 0.004 || std::any_of(before.begin(), before.end(), [&](const Note& o) { return std::abs((n.end - n.at) - (o.end - o.at)) < 0.002; }), what << ": no blip at " << n.at << ", " << n.end - n.at);
    }
    // STOPS: silence without a key. With one, everything is there at once, also in the middle of a long note
    for (int mode : { 0, 1, 2 })
    {
        P p; everything(p, mode); bass(p); p.setStrumHumanise(0); moves(p); Player play(p); play.play(12.0); play.stop(); const auto before = play.notes(); play.again(); moves(p, K::goesOn, K::stops); play.key(2.1, 60, 4.6); play.key(6.0, 72, 7.0); play.key(6.5, 67, 9.0); play.play(1.0); CHECK(p.isWaitingForKey(), "it waits for a key"); play.play(11.0); play.stop(); const auto after = play.notes(); const juce::String what = "STOPS, mode " + juce::String(mode);
        sameMusic(before, after, 2.24, 4.59, 0, what); sameMusic(before, after, 6.13, 6.49, 12, what); sameMusic(before, after, 6.63, 8.99, 7, what); for (const auto& n : after) { CHECK((n.at > 2.099 && n.at < 4.601) || (n.at > 5.999 && n.at < 9.001), what << ": silent at " << n.at); CHECK(n.end < 4.601 || (n.end > 5.999 && n.end < 9.001), what << ": it ends with your key: " << n.end); } CHECK(play.hanging() == 0, what << ": nothing hangs");
    }
    // back to the key before when you let go of the newest one; a chord counts with its lowest note
    {
        P p; full(p); moves(p); Player play(p); play.play(12.0); play.stop(); const auto before = play.notes(); play.again(); play.key(1.0, 62, 9.0); play.key(3.0, 67, 5.0); play.key(6.0, 76, 8.0); play.key(6.01, 72, 8.0); play.key(6.02, 79, 8.0); play.play(12.0); play.stop(); const auto after = play.notes();
        sameMusic(before, after, 1.13, 2.99, 2, "D"); sameMusic(before, after, 3.13, 4.99, 7, "G"); sameMusic(before, after, 5.13, 5.99, 2, "D again"); sameMusic(before, after, 6.15, 7.99, 12, "a chord: its lowest note"); sameMusic(before, after, 8.13, 12.0, 2, "D goes on, also when all keys are up");
    }
}
// ---- w: KEYS: MOVE, a new key STARTS AGAIN, and everything that can go wrong with it -------------------------
namespace
{
// Each controller and its value at this moment (CC, channel pressure 200, pitch bend 201).
std::map<int, int> levels(const std::vector<Event>& l, double at)
{ std::map<int, int> m; for (const auto& e : l) { if (e.beat >= at) break; const int kind = e.data[0] & 0xf0, ch = (e.data[0] & 15) * 1000; if (kind == 0xb0) m[ch + e.data[1]] = e.data[2]; else if (kind == 0xd0) m[ch + 200] = e.data[1]; else if (kind == 0xe0) m[ch + 201] = e.data[1] + 128 * e.data[2]; } return m; }
// A wild song, and somebody who plays wild keys to it. Returns its tempo.
double wildKeys(P& p, int seed, std::vector<Player::Press>& keys)
{
    juce::Random d(8256 + seed * 7919); wild(p, d, false); p.setOutputMode(seed % 4); if (d.nextInt(3) == 0) bass(p); p.setStrumHumanise(0); p.setResetOnStop(d.nextInt(3) > 0); moves(p, d.nextInt(2), d.nextInt(2), d.nextInt(2)); if (seed % 3 == 1) { auto s = p.getKeysMove(); s.chords = K::stayAsWritten; p.setKeysMove(s); } const double bpm = 70.0 + d.nextInt(110);
    Player any(p, bpm); double t = d.nextInt(3) == 0 ? 0.0 : d.nextDouble() * 2.0;
    while (t < 12.0) { const double end = t + 0.05 + d.nextDouble() * 3.0; const int root = 36 + d.nextInt(49), many = 1 + d.nextInt(3); for (int k = 0; k < many; ++k) any.key(t + k * 0.01, root + k * 4, end); t += d.nextInt(4) == 0 ? 0.03 : d.nextInt(2) == 0 ? 0.25 * (1 + d.nextInt(8)) : d.nextDouble() * 2.5; }
    keys = any.keys; std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) { return a.sample < b.sample; }); return bpm;
}
}
static void theKeysAgain()
{
    // from the top with every key, on the nearest 1/16. Early: it waits. Late: at once, and it catches up
    struct Case { double at, begins; int samples; };
    for (int mode : { 0, 1, 2 }) for (const auto& c : { Case { 5.0, 5.0, 0 }, { 5.0, 5.0, -1 }, { 5.0, 5.0, 1 }, { 4.94, 5.0, 0 }, { 5.06, 5.0, 0 }, { 5.11, 5.0, 0 }, { 5.14, 5.25, 0 }, { 3.75, 3.75, 0 } }) for (const auto& sizes : { std::initializer_list<int> { 480 }, { 1024 } })
    {
        P p; everything(p, mode); bass(p); p.setStrumHumanise(0); moves(p); Player play(p); play.play(14.0); play.stop(); const auto before = play.notes(); const auto all = play.heard; play.again(); moves(p, K::startsAgain); play.key(c.at, 65, 11.0, c.samples); play.play(13.0, sizes); play.stop(); const auto after = play.notes(); const juce::String what = "STARTS AGAIN, mode " + juce::String(mode) + ", a key at " + juce::String(c.at) + (c.samples < 0 ? " early" : c.samples > 0 ? " late" : "");
        sameMusic(before, after, 0.0, juce::jmin(c.at, c.begins) - 0.01, 0, what + ", before"); sameMusic(before, after, juce::jmax(0.0, 2.0 * (c.at - c.begins)) + 0.01, 7.0, 5, what + ", after", c.begins); CHECK(play.hanging() == 0, what << ": nothing hangs");
        int late = 0; for (double t = juce::jmax(0.02, 2.0 * (c.at - c.begins)) + 0.6; t < 7.0; t += 0.05) { const auto x = levels(all, t), y = levels(play.heard, c.begins + t); for (const auto& [n, v] : x) if (const auto i = y.find(n); i == y.end() || std::abs(i->second - v) > (n % 1000 == 201 ? 400 : 3)) ++late; } CHECK(late < 30, what << ": the controllers, too: " << late);
    }
    // the same key again, a key before that is still down, and from standing still
    {
        P p; full(p); moves(p); Player play(p); play.play(14.0); play.stop(); const auto before = play.notes(); play.again(); moves(p, K::startsAgain); play.key(0.0, 62, 1.9); play.key(3.0, 62, 11.0); play.key(6.25, 67, 8.1); play.play(13.0); play.stop(); const auto after = play.notes();
        sameMusic(before, after, 0.0, 2.99, 2, "D from the beginning"); sameMusic(before, after, 0.01, 3.24, 2, "D again: from the top", 3.0); sameMusic(before, after, 0.01, 1.84, 7, "G: from the top", 6.25); sameMusic(before, after, 2.0, 6.7, 2, "G is up: in D again, and it goes on", 6.25);
    }
    // STARTS AGAIN and STOPS: every key plays the line from the top, until you let go
    for (int mode : { 0, 1, 2 })
    {
        P p; everything(p, mode); bass(p); p.setStrumHumanise(0); moves(p); Player play(p); play.play(14.0); play.stop(); const auto before = play.notes(); play.again(); moves(p, K::startsAgain, K::stops); play.key(1.0, 60, 2.4); play.key(4.0, 72, 5.9); play.key(6.5, 55, 9.0); play.play(12.0); play.stop(); const auto after = play.notes(); const juce::String what = "STARTS AGAIN + STOPS, mode " + juce::String(mode);
        sameMusic(before, after, 0.01, 1.39, 0, what, 1.0); sameMusic(before, after, 0.01, 1.89, 12, what, 4.0); sameMusic(before, after, 0.01, 2.49, -5, what, 6.5); CHECK(play.hanging() == 0, what << ": nothing hangs"); for (const auto& n : after) CHECK((n.at > 0.99 && n.at < 2.41) || (n.at > 3.99 && n.at < 5.91) || (n.at > 6.49 && n.at < 9.01), what << ": silent at " << n.at);
    }
    // however long the blocks of the DAW are: the same notes. And they all end
    int songs = 0, notes = 0, silentSongs = 0;
    for (int seed = 0; seed < 90; ++seed)
    {
        P p; std::vector<Player::Press> keys; const double bpm = wildKeys(p, seed, keys);
        const auto song = songOf(p); std::vector<Note> one; const juce::String what = "song " + juce::String(seed) + " (" + juce::String(p.getKeysMove().packed()) + ", output " + juce::String(seed % 4) + ")";
        for (const auto& sizes : { std::initializer_list<int> { 480 }, { 64 }, { 1024, 17, 333 } })
        {
            P q; CHECK(open(q, song) && q.getKeysMove().packed() == p.getKeysMove().packed(), what << ": it opens"); Player play(q, bpm); play.keys = keys; play.play(0.01); play.again(); play.play(14.0, sizes); play.stop(); CHECK(play.hanging() == 0, what << ": " << play.hanging() << " notes hang"); CHECK(sane(play.heard), what << ": real MIDI");
            const auto now = play.notes(); notes += int(now.size()); if (one.empty()) { one = now; silentSongs += now.empty(); } else alike(one, now, what + ", blocks of " + juce::String(*sizes.begin()), 3.0e-4);
        }
        ++songs;
    }
    std::cout << songs << " wild songs with keys, " << notes << " notes, " << silentSongs << " silent\n"; CHECK(silentSongs < 25, "most of them play");
}
// ---- x: KEYS: MOVE and all the rest: STOP, saving, clips, every Nth time, MUTATE, THRU, PANIC ----------------
static void theKeysAround()
{
    // STOP and play again: from the top in the key you hold, as written when you hold none. Without RESET ON STOP it stays where it is, and the key stays, too
    for (bool top : { true, false })
    {
        P p; full(p); p.setResetOnStop(top); moves(p); Player play(p); play.play(14.0); play.stop(); const auto before = play.notes(); play.again(); if (!top) { p.requestSequenceReset(); play.block(480, false); }
        play.key(1.0, 65, 3.0); play.play(6.0); play.stop(); CHECK(play.hanging() == 0, "STOP: nothing hangs"); sameMusic(before, play.notes(), 1.13, 6.0, 5, "F, until STOP");
        play.keys.clear(); play.done = 0; play.heard.clear(); play.play(6.0); play.stop(); if (top) sameMusic(before, play.notes(), 0.0, 6.0, 0, "from the top, as written"); else sameMusic(before, play.notes(), 6.02, 12.0, 5, "it goes on in F", -6.0); CHECK(play.hanging() == 0, "nothing hangs");
        // while the DAW stands still, a key chooses the key of the next round, and you hear it yourself
        play.done = 0; play.heard.clear(); play.touch(69, true); play.block(480, false); play.block(480, false); CHECK(play.heard.size() == 1 && play.heard[0].data[1] == 69, "you hear your own key: " << play.heard.size()); CHECK(p.getMovingKey() == 69, "it is noted: " << p.getMovingKey());
        if (top) { play.play(6.0); play.touch(69, false); play.play(0.5); play.stop(); auto now = play.notes(); CHECK(play.hanging() == 0, "your key goes up, too"); now.erase(std::remove_if(now.begin(), now.end(), [](const Note& n) { return n.velocity == 90 && n.key == 69 && n.at < 0.001; }), now.end()); sameMusic(before, now, 0.02, 6.0, 9, "it starts in A"); }
    }
    // saved with the song and with every Quick Program, gone when it is off, and an older PNORDE finds nothing it does not know
    {
        P p; full(p); auto x = xmlOf(songOf(p)); CHECK(!x->hasAttribute("PnordeKeysMove") && x->getStringAttribute("PnordeKeysThru") == "0", "nothing is written when it is off");
        for (int bits = 0; bits < 16; ++bits) { p.setKeysMove(K::Settings::from(bits)); const auto s = songOf(p); P q; q.setKeysMove(K::Settings::from(15 - bits)); CHECK(open(q, s) && q.getKeysMove().packed() == bits, "saved: " << bits << " " << q.getKeysMove().packed()); CHECK(songOf(q).getSize() > 0 && !q.getKeysThru(), "and not THRU"); }
        p.setKeysThru(true); CHECK(!p.getKeysMove().on && p.getKeysMove().newKey == 1, "THRU switches MOVE off, and it remembers your choices"); moves(p); CHECK(!p.getKeysThru() && p.getKeysMove().on, "and the other way round"); x = xmlOf(songOf(p)); CHECK(x->getStringAttribute("PnordeKeysThru") == "0" && x->getIntAttribute("PnordeKeysMove") == 1, "an older PNORDE plays it as written");
        for (const auto* bad : { "-7", "4711", "x", "" }) { x->setAttribute("PnordeKeysMove", bad); juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(*x, m); P q; CHECK(open(q, m), "a damaged number"); CHECK(q.getKeysMove().packed() >= 0 && q.getKeysMove().packed() <= 15, "it stays in its range: " << q.getKeysMove().packed()); }
        // a song without it switches it off, whatever was there before
        P plainSong; full(plainSong); CHECK(open(p, songOf(plainSong)) && p.getKeysMove().packed() == 0, "an older song: OFF");
    }
    // a dragged clip is in the key that plays now. Without a key, and with THRU, as written
    for (int mode : { 0, 1, 2 }) for (int pressed : { K::never, 67, 55 }) for (int notes : { 0, 1 })
    {
        P p; everything(p, mode); bass(p); moves(p, K::startsAgain, K::stops, notes); Player play(p); if (pressed >= 0) play.touch(pressed, true); play.block(480, false); play.heard.clear(); CHECK(p.getMovingKey() == pressed, "the key: " << p.getMovingKey()); const auto clip = clipNotes(p, 4); CHECK(p.getKeysMove().packed() == (1 | 2 | 4 | notes << 3), "nothing has changed");
        P q; CHECK(open(q, songOf(p)), "a copy"); if (pressed < 0) moves(q, K::goesOn, K::keepsPlaying, notes); Player live(q); if (pressed >= 0) live.key(0.0, pressed, 15.99); live.play(16.0); live.stop(); auto now = live.notes(); if (pressed >= 0) now.erase(std::remove_if(now.begin(), now.end(), [](const Note& n) { return n.at > 15.985; }), now.end()); auto dragged = clip; dragged.erase(std::remove_if(dragged.begin(), dragged.end(), [](const Note& n) { return n.at > 15.985; }), dragged.end());
        alike(dragged, now, "the clip, mode " + juce::String(mode) + ", key " + juce::String(pressed) + (notes ? ", in my scale" : ""));
        if (pressed >= 0 && notes == 0) { P w; CHECK(open(w, songOf(p)), "another"); w.setKeysMove({}); auto written = clipNotes(w, 4); for (auto& n : written) n.key += pressed - 60; auto all = clip; alike(written, all, "it is the written one, moved, mode " + juce::String(mode)); }
    }
    // EVERY Nth TIME goes on counting: each key is the next round
    {
        P p; plain(p); p.setStepEnabled(0, true); p.setStepEnabled(4, true); p.setCellRounds(0, 0, N::make(3, 2)); moves(p, K::startsAgain); Player play(p); for (int k = 0; k < 9; ++k) play.key(k * 2.0, 60, k * 2.0 + 1.0); play.play(18.0); play.stop(); std::vector<double> first; int second = 0; for (const auto& n : play.notes()) { const double in = std::fmod(n.at + 1.0e-3, 2.0); if (in < 0.1) first.push_back(n.at); else { ++second; CHECK(std::abs(in - 1.0) < 0.01, "the fifth step: " << n.at); } }
        CHECK(second == 9 && first.size() == 3, "every third key: " << first.size() << ", " << second); for (size_t i = 0; i < first.size(); ++i) CHECK(std::abs(first[i] - (2.0 + 6.0 * double(i))) < 0.001, "the second one of three: " << first[i]);
    }
    // CHANCE throws new dice for every key, and they are fair
    {
        P p; plain(p); for (int i = 0; i < 8; ++i) { p.setStepEnabled(i, true); p.setCellProbability(0, i, 50); } moves(p, K::startsAgain); Player play(p); for (int k = 0; k < 40; ++k) play.key(k * 2.0, 60, k * 2.0 + 1.0); play.play(80.0); play.stop(); std::map<int, std::set<int>> bars; const auto l = play.notes(); for (const auto& n : l) bars[int((n.at + 0.01) / 2.0)].insert(int((std::fmod(n.at + 0.01, 2.0)) * 4.0)); std::set<std::set<int>> kinds; for (const auto& [b, s] : bars) kinds.insert(s);
        CHECK(kinds.size() > 25, "nearly every bar is different: " << kinds.size()); CHECK(l.size() > 120 && l.size() < 200, "half of them: " << l.size());
    }
    // MUTATE goes on in the song, whatever you press, and it does not change twice
    for (int newKey : { 0, 1 })
    {
        P a, b; for (auto* p : { &a, &b }) { full(*p); mutate(*p, { M::restore, 60, 60, 60 }, M::allTargets, 3); moves(*p, newKey); } Player one(a), two(b); for (int k = 0; k < 8; ++k) two.key(k * 1.5 + 0.01, 60, k * 1.5 + 1.0); std::string x, y; for (int k = 0; k < 13; ++k) { one.play(1.0); two.play(1.0); x += sheet(a) + "|"; y += sheet(b) + "|"; } CHECK(x == y && x.size() > 60, "the same changes at the same time, " << (newKey ? "STARTS AGAIN" : "GOES ON"));
    }
    // THRU or MOVE is switched while a key is down: it goes up where it went down. (Before v0.25.0 its note hung)
    for (int from : { 0, 1, 2 }) for (int to : { 0, 1, 2 }) for (bool playing : { true, false })
    {
        if (from == to) continue; P p; plain(p); const auto set = [&](int what) { if (what == 1) p.setKeysThru(true); else if (what == 2) moves(p); else { p.setKeysThru(false); p.setKeysMove({}); } }; set(from); Player play(p); play.block(480, playing); play.touch(50, true); play.block(480, playing); play.block(480, playing); set(to); play.block(480, playing); play.block(480, playing); play.touch(50, false); for (int i = 0; i < 4; ++i) play.block(480, playing); play.stop();
        CHECK(play.hanging() == 0, "KEYS from " << from << " to " << to << (playing ? ", playing" : ", standing still") << ": the note hangs");
    }
    // PANIC, a RESET, UNDO, another Quick Program in the middle: nothing hangs, and it goes on in your key
    for (int what : { 0, 1, 2, 3 }) for (int mode : { 0, 2 })
    {
        P p; everything(p, mode); bass(p); p.setStrumHumanise(0); moves(p); const auto song = songOf(p); if (what == 3) { p.selectProgram(1); pump(5); p.selectProgram(0); pump(5); } Player play(p); play.play(12.0); play.stop(); const auto before = play.notes(); play.again(); play.key(1.0, 64, 11.0); play.play(4.99);
        if (what == 0) p.requestMidiPanic(); else if (what == 1) p.requestSequenceReset(); else if (what == 2) CHECK(open(p, song), "UNDO"); else p.selectProgram(1); play.play(6.0); play.stop(); CHECK(play.hanging() == 0, "case " << what << ": " << play.hanging() << " hang"); CHECK(p.getMovingKey() == 64, "case " << what << ": the key stays"); int low = 0; for (const auto& n : play.notes()) low += n.at > 5.2; CHECK(low > 10, "it goes on: " << low);
        if (what == 1) { std::multiset<int> s; const auto now = play.notes(); double first = 99.0; for (const auto& n : now) if (n.at > 4.985) first = juce::jmin(first, n.at); sameMusic(before, now, 0.2, 5.5, 4, "RESET: from the top in E", first); }
    }
    // KEY and SCALE are turned while a chord rings: what rings stays, the next one is new. With MOVE on, too
    {
        P p; plain(p); chords(p, 2, 5); p.setChordNotes(0, [] { std::array<int, 12> n {}; n.fill(-1); n[0] = 48; n[1] = 55; n[2] = 64; return n; }(), 3); moves(p); Player play(p); play.key(0.0, 62, 40.0); play.play(2.0); const int ringing = play.hanging(); p.setKey(4); play.play(1.0); CHECK(ringing == 3 && play.hanging() == 3 && play.notes().size() == 3, "it goes on ringing: " << ringing << " " << play.hanging() << " " << play.notes().size()); play.play(14.0); play.stop(); CHECK(play.hanging() == 0, "and it ends");
    }
    // somebody lies on the keyboard: 128 keys in every block. It must not get slow, and nothing may hang
    {
        P p; everything(p, 2); bass(p); moves(p, K::startsAgain, K::stops); Player play(p); juce::Random d(5); const auto t0 = std::chrono::steady_clock::now(); int blocks = 0;
        for (; blocks < 1500; ++blocks) { for (int i = 0; i < 128; ++i) { const int note = d.nextInt(128); play.midi.addEvent(d.nextBool() ? juce::MidiMessage::noteOn(1, note, juce::uint8(90)) : juce::MidiMessage::noteOff(1, note), d.nextInt(512)); } play.block(512); }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / blocks; for (int i = 0; i < 128; ++i) play.touch(i, false); play.block(512); play.stop(); CHECK(play.hanging() == 0, "nothing hangs: " << play.hanging()); std::cout << "128 random keys in a block of 512 samples (10.7 ms of music): " << ms << " ms\n"; CHECK(ms < 8.0, "slow: " << ms);          // usually 1.1; it must stay faster than the music, also while the computer is busy
    }
}
// ---- f: a dragged clip is what you hear, with everything together ---------------------------------------------------
static void theClips()
{
    size_t notes = 0, looks = 0; int silent = 0; std::map<int, int> lengths;
    for (int seed = 0; seed < 120; ++seed)
    {
        juce::Random dice(seed * 131 + 9); P p; wild(p, dice, seed % 3 == 0); if (seed % 4 == 1) bass(p); p.setOutputMode(seed % 7 == 6 ? 1 : seed % 7 == 5 ? 2 : 0); if (seed % 5 == 0) for (int row = 0; row < 24; ++row) p.setLaneMuted(row, dice.nextInt(4) == 0); if (seed % 6 == 1) p.setMutateLocked(true); if (seed % 2 == 0) for (int s = 0; s < 4; ++s) p.setStrumStep(s, PnordeStrum::pack(PnordeStrum::libraryIndex(1 + dice.nextInt(PnordeStrum::libraryCount() - 1)), -1));
        for (int row = 7; row < P::laneCount; ++row) if (p.isOptionalLaneEnabled(row) && p.getOptionalLaneType(row) == int(PnordeLane::Type::midiChannel)) for (int i = 0; i < 128; ++i) p.setLaneValue(row, i, 0);      // a clip has one channel
        const int bars = 1 + (seed < 100 ? dice.nextInt(12) : dice.nextInt(48)); const double length = bars * 4.0, tempo = 60.0 + dice.nextInt(140); ++lengths[bars]; const auto what = "song " + juce::String(seed) + ", " + juce::String(bars) + " bars";
        Player play(p, tempo); play.stop(); play.heard.clear(); const auto song = songOf(p); const auto clip = p.renderSequence(bars, 0); CHECK(songOf(p) == song && clip.lengthBeats == length && std::abs(clip.bpm - tempo) < 1.0e-6, what << ": the song stays as it is"); play.play(length + 0.5, { 128 }); play.stop();
        // A first step that comes early belongs to the next time around: live it is there, just before the end (theNudge() looks at that).
        bool early = false; for (int i = 0; i < 128; ++i) early = early || p.getStepNudge(i) < 0; const double last = length - (early ? 0.46 * p.getLaneStepBeats(0) : 0.0);
        // every note: when it begins, how loud, when it ends
        P other; Player tape(other); for (const auto& e : clip.events) { Event x { e.beat, 0, e.size, {} }; for (int i = 0; i < e.size; ++i) x.data[size_t(i)] = e.data[size_t(i)]; tape.heard.push_back(x); }
        std::map<int, std::vector<Note>> a, b; for (auto n : tape.notes()) if (n.at < last - 1.0e-6) { n.end = std::min(n.end, last); a[n.key].push_back(n); } for (auto n : play.notes()) if (n.at < last - 1.0e-6) { n.end = std::min(n.end, last); b[n.key].push_back(n); } size_t in = 0; bool fine = true; for (const auto& [key, l] : a) in += l.size(); for (const auto& [key, l] : b) if (a[key].size() != l.size()) { fine = false; CHECK(false, what << ": key " << key << " " << a[key].size() << " times in the clip, " << l.size() << " times live"); break; }
        for (const auto& [key, l] : a) for (size_t i = 0; fine && i < l.size(); ++i) { if (b[key].size() != l.size()) { fine = false; CHECK(false, what << ": key " << key << " is only in the clip"); break; } const auto& x = l[i]; const auto& y = b[key][i]; if (std::abs(x.at - y.at) > 2.0e-4 || std::abs(x.end - y.end) > 2.0e-4 || x.velocity != y.velocity) { fine = false; CHECK(false, what << ": key " << key << " at " << x.at << ".." << x.end << " velocity " << x.velocity << " in the clip, " << y.at << ".." << y.end << " velocity " << y.velocity << " live"); } }
        notes += in; silent += in == 0;
        // every controller, pressure and bend, all the time
        int wrong = 0; for (double t = 0.0137; t < last - 0.01; t += 0.0731 * (1.0 + bars * 0.1)) { ++looks; auto x = levels(tape.heard, t), y = levels(play.heard, t); for (const auto& [n, v] : y) if ((n % 1000 < 120 || n % 1000 >= 200) && (x.count(n) == 0 || x[n] != v) && ++wrong == 1) CHECK(false, what << ": controller " << n << " at " << t << " is " << (x.count(n) ? x[n] : -1) << " in the clip, " << v << " live"); } CHECK(wrong == 0, what << ": " << wrong << " differences");
    }
    std::cout << "120 songs, " << notes << " notes, " << looks << " looks at the controllers, " << silent << " silent\n"; CHECK(notes > 6000 && silent < 30, "enough of them");
}
// ---- g: SHOW ME AROUND, the page with all gestures, and the GUIDE of the list of strums -----------------------------
namespace
{
// Every note stands beside its part, inside the window, and its text fits. Returns the titles.
juce::StringArray checkTour(PnordeGuide& g, const juce::String& where)
{
    juce::StringArray titles; const auto room = g.getLocalBounds();
    for (int round = 0; round < 2; ++round) for (int k = 0; k < int(g.all().size()); ++k)
    {
        const int i = round == 0 ? k : int(g.all().size()) - 1 - k; g.show(i); const auto s = g.all()[size_t(i)]; const auto what = where + ", " + s.title; if (round == 0) titles.add(s.title);      // forwards, then all the way back
        CHECK(g.now() == i && !s.area.isEmpty() && room.contains(s.area), what << ": its part is " << s.area.toString()); CHECK(room.contains(g.noteBounds()) && g.noteBounds().getIntersection(s.area).isEmpty(), what << ": the note " << g.noteBounds().toString() << " and its part " << s.area.toString());
        CHECK(g.laid.getHeight() + 96 <= g.noteBounds().getHeight() + 1, what << ": the text does not fit"); for (auto* b : { &g.next, &g.done }) CHECK(g.noteBounds().contains(b->getBounds()), what << ": a button outside"); for (const char c : (s.title + s.text + s.tryIt).toStdString()) CHECK(static_cast<unsigned char>(c) < 128, what << ": a sign nobody can read");
        CHECK(g.next.getButtonText() == (i + 1 < int(g.all().size()) ? "NEXT" : "DONE") && g.back.isVisible() == (i > 0), what << ": the buttons");
    }
    for (int i = 0; i < titles.size(); ++i) CHECK(titles.indexOf(titles[i]) == i, where << ": twice: " << titles[i]); return titles;
}
}
static void theGuide()
{
    for (const auto& size : { std::pair<int, int> { 1500, 900 }, { 960, 760 }, { 1120, 700 }, { 2200, 1300 } }) for (int what : { 0, 1, 2 })
    {
        forget(); Rig r(0); auto& e = *r.editor; auto& p = r.p; e.motion.on = false; e.setSize(size.first, size.second); if (what == 1) { full(p); chords(p, 2); p.setStrumShown(true); const int roll = p.addOptionalLane(rollType); p.setRatchet({ true }); p.setLaneValue(roll, 0, 4); mutate(p, { 20, 40, M::restore }); } if (what == 2) { full(p); for (int k = 0; k < 6; ++k) p.addOptionalLane(0); mutate(p, { 20, 40, M::restore }); p.moveVisualLaneAfter(1, 5); }
        e.syncFromProcessor(true); e.resized(); e.scrollY = e.targetScrollY = e.maxScroll() * 0.7f; e.resized(); const float was = e.scrollY; const auto song = songOf(p); e.showGuide(); auto* g = dynamic_cast<PnordeGuide*>(e.guide.get()); CHECK(g != nullptr && g->isVisible() && e.scrollY == 0.0f, "it begins at the top"); if (g == nullptr) continue;
        const auto name = juce::String(size.first) + (what == 0 ? "" : what == 1 ? " with every lane" : " with many lanes"); const auto titles = checkTour(*g, name); for (const char* t : { "A LANE", "NOT EVERY TIME", "M IS FOR MUTE", "MORE LANES", "MORE HELP" }) CHECK(titles.contains(t), name << ": " << t);
        CHECK(titles.contains("YOUR KEYBOARD") == e.keysButton.isVisible() && e.keysButton.isVisible(), name << ": KEYS (v0.25.1: in every window)"); CHECK(titles.contains("WHEN IT PLAYS"), name << ": playing"); { const auto& last = g->all().back(); CHECK(last.title == "MORE HELP" && last.text.contains("KEYS") != e.keysButton.isVisible(), "in a narrow window it is said where KEYS is: " << last.text); Menus menus; e.showSettingsMenu(); CHECK(menus.has("What my MIDI keyboard does"), "the cog has it, too"); }
        CHECK(titles.contains("YOUR CHORDS") == (what == 1) && titles.contains("ROLLS") == (what == 1) && titles.contains("IT CHANGES BY ITSELF") == (what > 0), name << ": only the lanes you have: " << titles.joinIntoString(" / "));
        // the lanes come into sight, between header and bottom row, and their controls are where the frame is
        const auto goTo = [&](const char* title) { g->show(titles.indexOf(title)); return g->all()[size_t(g->now())].area.toFloat(); }; const auto in = [&](juce::Rectangle<float> a) { return a.getY() >= size.second * 0.109f && a.getBottom() <= size.second * 0.919f; };
        for (const auto& [title, row] : { std::pair<const char*, int> { "YOUR CHORDS", P::chordRow }, { "ROLLS", what == 1 ? 15 : -1 }, { "IT CHANGES BY ITSELF", p.getMutateRow() } })
        { if (!titles.contains(title)) continue; CHECK(row >= 0, title); const auto a = goTo(title); const auto cells = row == P::chordRow ? e.chordCell(0).getUnion(e.chordCell(e.visibleSteps - 1)) : e.cell(row, 0).getUnion(e.cell(row, e.visibleSteps - 1)); CHECK(in(a) && a.contains(cells), name << ", " << title << ": the whole lane is in the frame, " << a.toString() << " / " << cells.toString()); }
        { const auto a = goTo("M IS FOR MUTE"); int row = 0; for (int k = 0; k < 7; ++k) if (e.visualLaneTop(k) < e.visualLaneTop(row)) row = k; CHECK(a.contains(e.muteButton(row)), name << ": the M is in its frame"); CHECK(e.scrollY == 0.0f, "and back at the top"); }
        g->finish(); CHECK(!g->isVisible() && std::abs(e.scrollY - was) < 1.0f && songOf(p) == song, name << ": everything is as it was, " << e.scrollY << " / " << was);
        { Menus menus; e.showSettingsMenu(); menus.choose("What my MIDI keyboard does"); pump(5); auto* keys = keysWindow(e); CHECK(keys != nullptr && e.getLocalBounds().contains(e.popupOverlay->getPanelBounds()), name << ": KEYS opens from there"); if (keys != nullptr) CHECK(e.popupOverlay->getPanelBounds().getHeight() >= PnordeKeysPanel::tall, "all of it"); e.dismissContainedPanel(); pump(5); }
        // the page with all gestures: every line fits
        e.showHelpPanel(); pump(5); PnordeHelpPanel* page = nullptr; std::function<void(juce::Component&)> find = [&](juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* f = dynamic_cast<PnordeHelpPanel*>(k)) page = f; find(*k); } }; find(e); CHECK(page != nullptr, "the page"); if (page == nullptr) continue; int rows = 0;
        for (const auto& group : page->groups) for (const auto& row : group.rows)
        {
            ++rows; const int words = juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(12.0f), row.what)); CHECK(words <= 206, "too long: " << row.what << ", " << words); int keys = 0; for (const auto& key : juce::StringArray::fromTokens(row.keys, "+", "")) keys += (keys > 0 ? 12 : 0) + 14 + juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(11.0f, true), key.trim())); CHECK(keys <= 174, "too long: " << row.keys << ", " << keys);
        }
        CHECK(rows > 60, rows << " lines"); e.dismissContainedPanel();
    }
    {   // DRAG says what MUTATE does in a clip
        forget(); Clock clock; Rig r(0); auto& e = *r.editor; auto& p = r.p; e.motion.on = false; full(p); int row = -1;
        const auto says = [&](const char* tip, const char* line, const juce::String& what)
        {
            e.timerCallback(); const auto now = e.sequenceDrag.getTooltip(); Menus menus; e.showSequenceDragMenu(); int lines = 0; for (const auto& t : menus.texts) lines += t.contains("MUTATE");
            CHECK(tip == nullptr ? !now.contains("MUTATE") && lines == 0 : now.contains(tip) && lines == 1 && menus.has(line), what << ": " << now << " | " << menus.texts.joinIntoString(" / ")); CHECK(menus.has("Plays from the start") && now.endsWith("Click for the length."), what << ": the rest is still there");
        };
        const char *along = "MUTATE is included", *held = "MUTATE is locked"; says(nullptr, nullptr, "no such lane"); row = mutate(p, { 20, 40, M::restore }); says(along, along, "it changes"); p.setMutateLocked(true); says(held, held, "locked"); p.setLaneMuted(row, true); says(nullptr, nullptr, "muted"); p.setLaneMuted(row, false); says(held, held, "back"); p.setMutateLocked(false); says(along, along, "unlocked"); p.setMutateTargets(0); says(nullptr, nullptr, "no lane chosen"); p.setMutateTargets(3); says(along, along, "two lanes");
        { Menus menus; e.showSequenceDragMenu(); const int i = menus.find(along); CHECK(i >= 0 && !menus.on[size_t(i)], "only to read"); menus.choose("8 bars"); CHECK(p.getRenderBars() == 8, "the length still works: " << p.getRenderBars()); }
        p.removeOptionalLane(row); says(nullptr, nullptr, "the lane is gone");
    }
    // the GUIDE of COMPOSITION, while the list of strums is open
    for (int theme : { 0, 5 })
    {
        forget(); Composer c(bars(fourChords, PnordeBand::guitar), theme); auto& w = c.panel(); c.press("3  STRUM"); w.openPicker(1); c.press("GUIDE"); CHECK(w.guideOpen(), "open"); if (!w.guideOpen()) continue; const auto titles = checkTour(*w.guide, "the list of strums"); CHECK(titles.contains("MATH ROCK? A WALTZ?") && titles.contains("FIND THE RIGHT ONE") && titles.contains("THE PATTERNS"), titles.joinIntoString(" / "));
        const auto at = [&](const char* title) { w.guide->show(titles.indexOf(title)); return w.guide->all()[size_t(w.guide->now())].area.translated(-w.picker.getX(), -w.picker.getY()); }; CHECK(at("MATH ROCK? A WALTZ?").contains(w.picker.timeBox.getBounds()), "around the TIME box"); const auto two = at("FIND THE RIGHT ONE"); for (auto* k : std::initializer_list<juce::Component*> { &w.picker.genreBox, &w.picker.instrumentBox, &w.picker.timeBox, &w.picker.hearts, &w.picker.mine, &w.picker.showAll }) CHECK(two.contains(k->getBounds()), "both rows of filters"); CHECK(at("THE PATTERNS").contains(w.picker.view.getBounds()), "all the cards");
        w.guide->finish(); w.closePicker(); for (const char* page : { "1  CHORDS", "2  VOICES", "3  STRUM", "4  MELODY", "5  LEARN" }) { c.press(page); c.press("GUIDE"); checkTour(*w.guide, page); w.guide->finish(); }
    }
}

// i: LEARN shows and counts a strum of another time in its own bars, alone and in the song
static void theLesson()
{
    namespace S = PnordeStrum; namespace F = PnordeFlow; namespace T = PnordeMeter; using W = PnordeComposerPanel; using B = PnordeBand::Performer;
    // the rule itself: nothing changes for a strum that fits, for LOCK, and for a single stroke
    for (int k = 0; k < S::libraryCount(); ++k) for (int m = 0; m < T::count; ++m)
    {
        const int i = S::libraryIndex(k); CHECK(F::barAlone(i, m, true) == m, "LOCK: the bars of the song"); const int own = F::barAlone(i, m, false);
        CHECK(own == (F::fitsMeter(i, m) || F::timesOf(i) == 0 ? m : F::barOf(i)), S::pattern(i).name); CHECK(own == m || F::fitsMeter(i, own), S::pattern(i).name << " fits its own bar");
    }
    int strums = 0, strokes = 0, number = 0;
    for (int player : { int(B::guitar), int(B::piano), int(B::ukulele), int(B::synth) }) for (int meter : { int(T::m44), int(T::m34), int(T::m78) })
    {
        forget(); Composer c(bars(fourChords, player, 8, meter)); auto& w = c.panel(); auto& p = c.r.p; c.press("5  LEARN"); c.press("YOUR STRUM"); pump(5);
        for (int k = 0; k < S::libraryCount(); ++k)
        {
            const int i = S::libraryIndex(k); if (!F::playerUses(player, S::pattern(i).family) || F::timesOf(i) == 0 || F::fitsMeter(i, meter) || ++number % 4 != 0) continue;
            const std::string name = std::string(S::pattern(i).name) + " in a song in " + T::shortName(meter); const int own = F::barOf(i), counts = PnordeBand::beatsPerBar(own); const double bar = T::barBeats(own);
            w.edit([&] { w.strumsOn = true; for (auto& b : w.prog.blocks) b.rhythm = PnordeBand::rhythmFor(i, w.result.performer, w.meterNow); }); w.refreshMyStrum(); const auto& s = w.shownStrum;
            CHECK(S::patternOf(s.packed) == i && s.meter == own && s.bars <= 2 && std::abs(s.total - s.bars * bar) < 1.0e-9, name << ": " << s.bars << " bars of " << T::shortName(s.meter)); if (s.moments.empty()) continue; ++strums;
            // 1 2 3 4 5 6 7, and a line where a bar begins
            const double each = bar / counts; int lines = 0;
            for (const auto& m : s.moments) { const double straight = std::round(m.at / (s.grid * 0.5)) * s.grid * 0.5; if (w.result.swing == 0 && S::pattern(i).swing < 0.501f && m.onBeat) CHECK(m.count == juce::String(int(std::lround(straight / each)) % counts + 1), name << ": " << m.count << " at " << m.at); lines += m.barStart; }
            CHECK(lines == s.bars, name << ": " << lines << " bar lines");
            // PRACTICE counts you in with one bar of it
            w.practising = true; w.sounding = W::aRhythm; const auto tape = w.practiceTape(); w.practising = false; w.sounding = W::nothing; CHECK(!tape.empty() && w.practice.counts == counts && std::abs(w.practice.count - bar * 2.0) < 1.0e-6, name << ": it counts to " << w.practice.counts);
            // PLAY: whenever something is struck in the song, the picture is on a step where something is struck
            const auto song = fromTape(PnordeMidiExport::hearLoop(w.result, 120.0, w.hands(), true, false)); w.sounding = W::theSong; int wrong = 0; std::set<std::pair<int, int>> lit;
            for (const auto& n : song) { w.followStrum(n.at + 0.004); const auto* column = s.column(w.strumStep); wrong += column == nullptr || column->stroke == PnordeChordDiagram::none || column->stroke == PnordeChordDiagram::stop; lit.insert({ int(n.at / s.total + 1.0e-6), w.strumStep }); }
            w.sounding = W::nothing; w.strumBeat = -1.0; CHECK(wrong == 0 && !song.empty(), name << ": " << wrong << " of " << song.size() << " notes are not in the picture"); strokes += int(lit.size());
            // alone it has all its notes, however fast it is: as many as in the song (without the dice of the human feel)
            {
                const auto kept = w.result; auto& r = w.result; r.humanise = 0; r.grooveDepth = 0; r.feelPreset = 0; r.keepFeel = false;
                const auto many = [&](double speed, int n) { int on = 0; for (const auto& e : w.strumAtSpeed(n, speed).events) on += e.on && e.code < 128 && e.value > 0; return on; }; const int once = many(1.0, s.bars);
                for (double speed : { 0.5, 0.75, 1.0 }) CHECK(many(speed, 2 * s.bars) == 2 * once, name << ", " << speed << ": " << many(speed, 2 * s.bars) << " notes, once " << once);
                const auto exact = fromTape(PnordeMidiExport::hearLoop(r, 120.0, w.hands(), true, false)); int inSong = 0; for (const auto& n : exact) inSong += n.at < s.total - 0.01; if (s.total <= T::barBeats(meter) * 1.0001 && w.voices[0].count == s.chord.count) CHECK(inSong == once, name << ": " << once << " notes alone, " << inSong << " in the song"); w.result = kept;
            }
            // LOCK: it begins again on every step, so it is counted in the bars of the song
            if (strums % 5 == 0) { p.setStrumLock(1); w.shownStrum.key.clear(); w.refreshMyStrum(); CHECK(s.meter == meter && std::abs(w.strumAtSpeed(1, 1.0).length - T::barBeats(meter)) < 1.0e-6, name << ", LOCK: " << T::shortName(s.meter)); p.setStrumLock(0); w.shownStrum.key.clear(); w.refreshMyStrum(); CHECK(s.meter == own, name << ": and back"); }
            if (strums % 9 == 0) picture(w);
        }
    }
    CHECK(strums > 40, strums << " strums"); std::cout << strums << " strums of another time in LEARN, " << strokes << " strokes\n";
}

// h: the music and the window at the same time
// In your DAW the music runs in a thread of its own while you click around in the window. So here, too: one thread plays, block after
// block, as fast as it can, with keys coming in, stops and jumps. The other one changes everything there is, opens and saves
// songs, renders clips and draws the window. Nothing may crash, stand still, hang, or send nonsense.
namespace
{
struct Music
{
    P& p; FakePlayHead head; std::atomic<bool> go { true }, stops { true }; std::atomic<juce::int64> blocks { 0 }; std::atomic<int> nonsense { 0 }; int hanging = 0; double worst = 0.0; std::map<int, int> down; std::thread thread;
    explicit Music(P& processor, int seed) : p(processor)
    {
        p.setPlayHead(&head); p.prepareToPlay(48000.0, 2048); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
        thread = std::thread([this, seed] { run(seed); });
    }
    ~Music() { finish(); }
    void finish() { if (!thread.joinable()) return; go = false; thread.join(); p.setPlayHead(nullptr); }
    // Whatever the music was doing is over. false: it stands still
    bool wait(int more = 2) const
    {
        const auto until = blocks.load() + more; const auto begin = juce::Time::getMillisecondCounter();
        while (blocks.load() < until) { if (juce::Time::getMillisecondCounter() - begin > 20000) return false; std::this_thread::yield(); }
        return true;
    }
    void look(const juce::MidiBuffer& midi)
    {
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage(); const auto* raw = m.getRawData(); const int size = m.getRawDataSize(), kind = raw[0] & 0xf0;
            if (size < 1 || size > 3 || kind < 0x80 || (size > 1 && raw[1] > 127) || (size > 2 && raw[2] > 127)) ++nonsense;
            const int id = m.getChannel() * 128 + m.getNoteNumber();
            if (m.isNoteOn()) down[id] = 1; else if (m.isNoteOff()) down.erase(id);
        }
    }
    void run(int seed)
    {
        juce::Random d(seed); juce::AudioBuffer<float> audio(2, 2048); juce::MidiBuffer midi; double beat = 0.0, bpm = 120.0; bool playing = true; std::vector<int> keys;
        const auto block = [&](int n)
        {
            head.info.setIsPlaying(playing); head.info.setPpqPosition(beat); head.info.setBpm(bpm); audio.setSize(2, n, false, false, true);
            const double from = juce::Time::getMillisecondCounterHiRes(); p.processBlock(audio, midi); worst = juce::jmax(worst, juce::Time::getMillisecondCounterHiRes() - from);
            look(midi); midi.clear(); if (playing) beat += n * bpm / 60.0 / 48000.0; ++blocks;
        };
        while (go)
        {
            const int n = 1 + d.nextInt(d.nextInt(4) == 0 ? 2048 : 256);
            if (stops) { if (d.nextInt(600) == 0) playing = !playing; if (d.nextInt(1500) == 0) beat = d.nextInt(64); if (d.nextInt(900) == 0) bpm = 40.0 + d.nextInt(260); }
            if (d.nextInt(12) == 0)
            {
                if (!keys.empty() && (keys.size() > 5 || d.nextBool())) { midi.addEvent(juce::MidiMessage::noteOff(1, keys.back()), d.nextInt(n)); keys.pop_back(); }
                else if (const int key = 36 + d.nextInt(60); std::find(keys.begin(), keys.end(), key) == keys.end()) { midi.addEvent(juce::MidiMessage::noteOn(1, key, juce::uint8(1 + d.nextInt(127))), d.nextInt(n)); keys.push_back(key); }
            }
            block(n);
        }
        // the song is over: you let go of all keys, and nothing may sound any more
        playing = false; for (int key : keys) midi.addEvent(juce::MidiMessage::noteOff(1, key), 0);
        for (int i = 0; i < 4; ++i) block(480);
        hanging = int(down.size());
    }
};
// One thing somebody could do in the window right now.
int change(P& p, juce::Random& d)
{
    const int row = d.nextInt(P::laneCount), step = d.nextInt(d.nextBool() ? 16 : 128), what = d.nextInt(58), mutateRow = p.getMutateRow();
    switch (what)
    {
        case 0: p.addOptionalLane(int(PnordeLane::Type::mutate)); break;
        case 1: if (mutateRow >= 0) p.removeOptionalLane(mutateRow); break;
        case 2: case 3: p.setMutateTargets(d.nextBool() ? M::allTargets : d.nextInt(M::allTargets)); break;
        case 4: p.setMutateLocked(d.nextInt(3) == 0); break;
        case 5: p.setMutateSeed(1 + d.nextInt(99999)); break;
        case 6: p.restoreMutation(); break;
        case 7: if (d.nextInt(4) == 0) p.keepMutation(); break;
        case 8: case 9: if (mutateRow >= 0) { p.setLaneValue(mutateRow, step % 8, d.nextInt(102)); p.setLaneDivision(mutateRow, d.nextInt(5)); } break;
        case 10: case 11: p.setCellRounds(d.nextInt(P::laneCount + 1), step, N::make(2 + d.nextInt(7), 1 + d.nextInt(255))); break;
        case 12: p.clearWishes(d.nextInt(P::laneCount + 1)); break;
        case 13: case 14: p.setStepNudge(step, d.nextInt(91) - 45); break;
        case 15: p.setCellProbability(d.nextInt(P::laneCount + 1), step, d.nextInt(101)); break;
        case 16: case 17: p.setLaneMuted(d.nextInt(P::muteRows), d.nextInt(3) == 0); break;
        case 18: case 19: p.setKeysMove({ d.nextInt(3) > 0, d.nextInt(2), d.nextInt(2), d.nextInt(2) }); break;
        case 20: p.setKeysThru(d.nextInt(4) == 0); break;
        case 21: case 22: p.addOptionalLane(d.nextInt(PnordeLane::typeCount)); break;
        case 23: p.removeOptionalLane(P::baseLanes + d.nextInt(P::laneCount - P::baseLanes)); break;
        case 24: p.setLaneLength(row, 1 + d.nextInt(128)); break;
        case 25: p.setLaneBegin(row, d.nextInt(p.getLaneLength(row))); break;
        case 26: p.setLaneDivision(row, d.nextInt(11)); break;
        case 27: p.setLaneDirection(row, d.nextInt(4)); break;
        case 28: p.setLaneSwing(row, 50 + d.nextInt(26)); break;
        case 29: p.deletePage(row, d.nextInt(8)); break;
        case 30: if (const int to = d.nextInt(P::laneCount); p.laneClipKind(row) == p.laneClipKind(to)) p.pasteLane(to, p.copyLane(row)); break;
        case 31: p.setChordLaneShown(d.nextInt(5) > 0); break;
        case 32: p.setStrumShown(d.nextInt(4) > 0); break;
        case 33: p.setStrumStep(step, PnordeStrum::pack(PnordeStrum::libraryIndex(d.nextInt(PnordeStrum::libraryCount())), 0)); break;
        case 34: { std::array<int, P::maxChordNotes> notes {}; const int count = d.nextInt(6), low = 40 + d.nextInt(24); for (int i = 0; i < count; ++i) notes[size_t(i)] = low + i * 4; p.setChordNotes(step, notes, count); break; }
        case 35: p.setChordPlayMode(d.nextInt(2)); break;
        case 36: p.setOutputMode(d.nextInt(int(PnordeTuningOutput::modeCount))); break;
        case 37: p.setScale(d.nextInt(40)); break;
        case 38: p.setKey(d.nextInt(12)); break;
        case 39: p.requestSequenceReset(); break;
        case 40: p.requestLaneReset(row); break;
        case 41: p.requestMidiPanic(); break;
        case 42: p.setGlobalReverse(d.nextInt(3) == 0); break;
        case 43: p.setGlobalClockIndex(d.nextInt(5)); break;
        case 44: { PnordeRatchet::Own own; own.open = d.nextBool(); own.hits = d.nextInt(6); own.speed = d.nextInt(6); own.pitch = d.nextInt(5); own.mutes = d.nextInt(16); p.setRatchetCell(step, own); break; }
        case 45: p.setProgramLaneEnabled(d.nextInt(3) == 0); p.setProgramLaneValue(step % 4, d.nextInt(5)); p.setProgramLaneLength(1 + d.nextInt(8)); break;
        case 46: p.selectProgram(d.nextInt(4)); break;
        case 47: p.setManualTempoEnabled(d.nextInt(3) == 0); p.setManualTempoBpm(40.0 + d.nextInt(200)); break;
        case 48: p.setPlayEnabled(d.nextInt(8) > 0); break;
        case 49: case 50: p.setStepEnabled(step, d.nextInt(3) > 0); break;
        case 51: p.setLaneValue(row, step, d.nextInt(100)); break;
        case 52: p.setResetOnStop(d.nextBool()); break;
        case 53: p.cropLane(row); break;
        case 54: p.setPitchCellEnabled(step, d.nextInt(4) > 0); break;
        case 55: p.setChordLaneLength(1 + d.nextInt(16)); p.setChordLaneDivision(d.nextInt(8)); break;
        case 56: p.setStrumLinked(d.nextBool()); break;
        case 57: p.setCellRounds(0, step, 0); break;
    }
    return what;
}
}
static void theTwoThreads(double seconds = 9.0, int seed = 2026)
{
    // songs with everything in them, to be opened while the music plays
    std::vector<juce::MemoryBlock> songs; for (int n = 0; n < 6; ++n) { forget(); juce::Random d(500 + n); P p; wild(p, d, n % 2 == 0); p.setKeysMove({ n % 2 == 1, n & 1, n >> 1 & 1, 0 }); if (n == 3) { Player play(p); play.play(4.0); p.setMutateLocked(true); play.stop(); } songs.push_back(songOf(p)); }
    forget(); Clock clock; Rig rig; auto& p = rig.p; auto& e = *rig.editor; juce::Random d(seed); { juce::Random first(seed + 77); wild(p, first, false); }
    int changes = 0, opened = 0, saved = 0, drawn = 0, clips = 0, alone = 0, last = -1; bool runs = true;
    {
        Music music(p, seed + 11); const auto until = juce::Time::getMillisecondCounterHiRes() + seconds * 1000.0;
        while (runs && juce::Time::getMillisecondCounterHiRes() < until)
        {
            for (int i = d.nextInt(30); i > 0; --i) { last = change(p, d); ++changes; }
            const int now = d.nextInt(60);
            if (now == 0) { last = 100; CHECK(open(p, songs[size_t(d.nextInt(int(songs.size())))]), "a song is opened while the music plays"); ++opened; }
            else if (now == 1) { last = 101; juce::MemoryBlock m; p.getStateInformation(m); P q; CHECK(q.loadValidatedState(m.getData(), int(m.getSize())), "a song that was saved while the music played opens again"); ++saved; }
            else if (now < 6) { last = 102; if (d.nextBool()) e.syncFromProcessor(true); for (int i = 0; i < 3; ++i) { PnordeMotion::testClock() += 40.0; e.timerCallback(); } pump(1); if (d.nextInt(3) == 0) picture(e); ++drawn; }
            else if (now == 6) { last = 103; const auto clip = p.renderSequence(1, 0); CHECK(clip.lengthBeats > 0.0, "a clip while the music plays"); ++clips; }
            else if (now < 12)
            {   // MUTATE is taken away just when it is busy: nothing of it may stay behind
                last = 104; if (p.getMutateRow() < 0) p.addOptionalLane(int(PnordeLane::Type::mutate));
                if (const int row = p.getMutateRow(); row >= 0) { p.setMutateTargets(M::allTargets); p.setLaneDivision(row, 0); p.setGlobalClockIndex(4); for (int i = 0; i < 8; ++i) p.setLaneValue(row, i, 100); for (int i = d.nextInt(2000); i > 0; --i) std::atomic_signal_fence(std::memory_order_seq_cst); p.removeOptionalLane(row); }
                runs = music.wait(); CHECK(p.getMutateRow() >= 0 || !p.isMutated(), "MUTATE is gone, and everything is as it was written"); ++alone;
            }
            if (runs) runs = music.wait(1);
        }
        CHECK(runs, "the music stands still after " << last); if (!runs) { std::cout.flush(); std::_Exit(3); }
        p.setPlayEnabled(true); music.finish(); CHECK(music.nonsense == 0, music.nonsense.load() << " messages that make no sense"); CHECK(music.hanging == 0, music.hanging << " notes hang");
        std::cout << "   both at once: " << changes << " changes, " << opened << " songs opened, " << saved << " saved, " << drawn << " looks at the window, " << clips << " clips, " << alone << " times without MUTATE, " << music.blocks.load() << " blocks, the longest " << juce::String(music.worst, 1) << " ms\n";
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    std::cout << std::unitbuf; juce::String only;
    if (argc > 2 && juce::String(argv[1]) == "--pictures") { pictures(juce::File(juce::String::fromUTF8(argv[2]))); return 0; }
    PnordeLayers::quickPainter() = false;                         // layers are compared with JUCE's drawing, point by point. PNORDE's own painter (Mac, Linux) only where a test asks for it
    for (int i = 1; i + 1 < argc; ++i) { if (juce::String(argv[i]) == "--only") only = argv[++i]; else if (juce::String(argv[i]) == "--processor") Holder::byProcessor = PnordeGraphics::byProcessor() = juce::String(argv[++i]) == "yes"; }
    int ran = 0; const auto wanted = [&](const char* group) { const bool yes = only.isEmpty() || only.containsChar(juce::juce_wchar(group[0])); ran += yes; return yes; };      // --only ab: both
    if (wanted("a")) theRounds();
    if (wanted("b")) theNudge();
    if (wanted("c")) theMemory();
    if (wanted("d")) theWindow();
    if (wanted("e")) theGenerators();
    if (wanted("m")) theMutes();
    if (wanted("n")) theMuteButtons();
    if (wanted("k")) theMutation();
    if (wanted("l")) theMutateWindow();
    if (wanted("r")) theSafety();
    if (wanted("s")) theSafetySigns();
    if (wanted("v")) theKeys();
    if (wanted("w")) theKeysAgain();
    if (wanted("x")) theKeysAround();
    if (wanted("y")) theKeysWindow();
    if (wanted("o")) theNumerals();
    if (wanted("f")) theClips();
    if (wanted("g")) theGuide();
    if (wanted("t")) theTimes(0, 3);          // three parts, so that they can run side by side
    if (wanted("u")) theTimes(1, 3);
    if (wanted("z")) theTimes(2, 3);
    if (wanted("i")) theLesson();
    if (wanted("h")) theTwoThreads();
    CHECK(ran > 0 && (only.isEmpty() || ran == only.length()), "no such group: " << only);
    if (failures == 0) std::cout << "PASS: v0.25.0 evolve\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
