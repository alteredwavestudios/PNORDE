// ============================================================================
// PNORDE v0.9.1 - STRUM / NOTE REPEAT / KEYS THRU end-to-end MIDI test
// ============================================================================
// Plain English: this builds a REAL PNORDE processor (no DAW), gives it a
// fake playing transport at 120 BPM, runs its audio callback block by block
// and reads the MIDI that comes out. It checks that:
//   * BLOCK chords are unchanged: every note at the same sample;
//   * a down-strum spreads the notes low-to-high ~14 ms apart;
//   * an up-strum goes high-to-low;
//   * an arpeggio lands on its note-value grid (1/16 here);
//   * a FOLK strum is locked to the bar: D . D U . U D U on eighth notes;
//   * KEYS THRU: your keys play, PNORDE's own notes stay silent, CCs still
//     pass; held keys are strummed by a STRUM step and ratcheted by NOTE REPEAT;
//   * recording a chord echoes the keys (monitor on) or not (monitor off);
//   * v0.9.0 STRUM steps load into the new library;
//   * NOTE REPEAT re-strikes a single note N times per SEQ step, and a chord too;
//   * FREE STRUM steps cycle against the chord lane (polyrhythm);
//   * stopping the transport leaves no note hanging;
//   * STRUM settings survive save / load, and bad STRUM data is refused.
// ============================================================================
#include "../Source/PluginProcessor.h"
#include "../Source/PnordeLegacyTuning.h"
#include <cmath>
#include <functional>
#include <tuple>
#include <iostream>
#include <map>
#include <set>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
void require(bool condition, const std::string& message)
{
    if (!condition) throw std::runtime_error(message);
}

class FakePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return info; }
    PositionInfo info;
};

struct Event { double beat; bool on; int note; int velocity; int channel = 1; };
using Input = std::function<void(double blockStartBeat, juce::MidiBuffer&)>;
int ccSeen = 0;   // controller messages that came out of the last play()
int bendsAway = 0, lastBend = 8192;   // pitch-wheel messages (v0.9.3 slides)

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 480;           // 10 ms
constexpr double bpm = 120.0;

// Runs `beats` beats of playback and returns every note event, with its time in beats.
std::vector<Event> play(PolyrhythmMIDIProcessor& p, FakePlayHead& head, double beats, double& clock, bool stopAfter = true,
                        const Input& input = {})
{
    ccSeen = 0; bendsAway = 0; lastBend = 8192;
    std::vector<Event> events;
    juce::AudioBuffer<float> audio(2, blockSize);
    const double beatsPerBlock = blockSize / sampleRate * bpm / 60.0;
    const int blocks = static_cast<int>(std::ceil(beats / beatsPerBlock));
    for (int b = 0; b < blocks + (stopAfter ? 1 : 0); ++b)
    {
        const bool playing = b < blocks;
        head.info.setIsPlaying(playing);
        head.info.setBpm(bpm);
        head.info.setPpqPosition(clock);
        juce::MidiBuffer midi;
        if (input) input(clock, midi);
        audio.clear();
        p.processBlock(audio, midi);
        const double blockStart = clock;
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            const double at = blockStart + meta.samplePosition / sampleRate * bpm / 60.0;
            if (m.isNoteOn()) events.push_back({ at, true, m.getNoteNumber(), m.getVelocity(), m.getChannel() });
            else if (m.isNoteOff()) events.push_back({ at, false, m.getNoteNumber(), 0, m.getChannel() });
            else if (m.isController() && m.getControllerNumber() == 74) ++ccSeen;
            else if (m.isPitchWheel()) { lastBend = m.getPitchWheelValue(); if (lastBend != 8192) ++bendsAway; }
        }
        if (playing) clock += beatsPerBlock;
    }
    return events;
}
// A key event at `beat`, placed in whichever block contains it.
Input keys(std::vector<std::tuple<double, bool, int>> list)
{
    return [list](double blockStart, juce::MidiBuffer& midi)
    {
        const double beatsPerBlock = blockSize / sampleRate * bpm / 60.0;
        for (const auto& [beat, on, note] : list)
            if (beat >= blockStart - 1.0e-9 && beat < blockStart + beatsPerBlock - 1.0e-9)
            {
                const int sample = juce::jlimit(0, blockSize - 1,
                    static_cast<int>(std::lround((beat - blockStart) * 60.0 / bpm * sampleRate)));
                midi.addEvent(on ? juce::MidiMessage::noteOn(1, note, static_cast<juce::uint8>(90))
                                 : juce::MidiMessage::noteOff(1, note), sample);
            }
    };
}
// Distinct start times (a strum counts once).
std::vector<double> hitTimes(const std::vector<Event>& e)
{
    std::vector<double> t;
    for (auto& x : e) if (x.on && (t.empty() || x.beat - t.back() > 0.1)) t.push_back(x.beat);
    return t;
}
std::vector<Event> ons(const std::vector<Event>& e)
{ std::vector<Event> o; for (auto& x : e) if (x.on) o.push_back(x); return o; }
void requireNothingStuck(const std::vector<Event>& events, const std::string& where)
{
    std::map<int, int> balance;
    for (auto& e : events) balance[e.note] += e.on ? 1 : -1;
    for (auto& [note, n] : balance)
        require(n <= 0, where + ": note " + std::to_string(note) + " left hanging");
}

int strumIndex(const char* shortName)
{
    for (int k_ = 0, i = 0; k_ < PnordeStrum::libraryCount() && ((i = PnordeStrum::libraryIndex(k_)), true); ++k_)
        if (std::string(PnordeStrum::pattern(i).shortName) == shortName) return i;
    throw std::runtime_error(std::string("no pattern ") + shortName);
}

// One chord on step 0, SEQ = 1 beat per step with only step 0 on, 4 steps.
void setUp(PolyrhythmMIDIProcessor& p, FakePlayHead& head)
{
    p.setPlayHead(&head);
    p.prepareToPlay(sampleRate, blockSize);
    p.setPlayEnabled(true);
    p.setChordLaneShown(true);
    p.setGlobalClockIndex(2);   // x1
    p.setLaneLength(0, 4);
    p.setLaneDivision(0, 3);    // 1 beat
    for (int i = 0; i < 4; ++i) p.setStepEnabled(i, i == 0);
    for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) p.setLaneValue(3, i, 100);   // gate 100%
    p.setChordLaneLength(4);
    p.setChordLaneDivision(3);
    std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> chord {};
    chord.fill(-1); chord[0] = 60; chord[1] = 64; chord[2] = 67;
    p.setChordNotes(0, chord, 3);
}
}

int main()
{
    try
    {
        juce::ScopedJuceInitialiser_GUI initialiseJuce;
        const double msInBeats = bpm / 60000.0;

        // ---- BLOCK: unchanged classic chord --------------------------------
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            double clock = 0.0;
            const auto events = play(p, head, 3.5, clock);
            const auto o = ons(events);
            require(o.size() == 3, "BLOCK: expected 3 note-ons, got " + std::to_string(o.size()));
            require(o[0].beat == o[1].beat && o[1].beat == o[2].beat, "BLOCK: notes not together");
            requireNothingStuck(events, "BLOCK");
            require(!p.strumInUse(), "fresh processor should not be using STRUM");
        }
        // ---- Down strum ------------------------------------------------------
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            p.setStrumStep(0, PnordeStrum::pack(strumIndex("DOWN"), -1));
            require(p.strumInUse(), "STRUM step set but not in use");
            double clock = 0.0;
            const auto events = play(p, head, 3.5, clock);
            const auto o = ons(events);
            require(o.size() == 3, "DOWN: expected 3 note-ons, got " + std::to_string(o.size()));
            require(o[0].note == 60 && o[1].note == 64 && o[2].note == 67, "DOWN: not low to high");
            const double gap = o[1].beat - o[0].beat;
            require(std::abs(gap - 14.0 * msInBeats) < 0.002, "DOWN: string spacing " + std::to_string(gap / msInBeats) + " ms");
            requireNothingStuck(events, "DOWN");
        }
        // ---- Up strum, FEEL 200% -------------------------------------------
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            p.setStrumStep(0, PnordeStrum::pack(strumIndex("UP"), -1));
            p.setStrumFeel(200);
            double clock = 0.0;
            const auto o = ons(play(p, head, 2.0, clock));
            require(o.size() == 3 && o[0].note == 67 && o[2].note == 60, "UP: not high to low");
            require(std::abs((o[1].beat - o[0].beat) - 24.0 * msInBeats) < 0.002, "UP: FEEL 200% spacing wrong");
        }
        // ---- Arpeggio on a 1/16 grid ----------------------------------------
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            p.setStrumStep(0, PnordeStrum::pack(strumIndex("ARP UP"), PnordeStrum::g16));
            double clock = 0.0;
            const auto events = play(p, head, 0.99, clock);
            const auto o = ons(events);
            require(o.size() == 4, "ARP: expected 4 notes in one beat, got " + std::to_string(o.size()));
            const int expect[] { 60, 64, 67, 60 };
            for (int i = 0; i < 4; ++i)
            {
                require(o[static_cast<size_t>(i)].note == expect[i], "ARP: wrong note order");
                require(std::abs(o[static_cast<size_t>(i)].beat - 0.25 * i) < 0.003, "ARP: off the sixteenth grid");
            }
            requireNothingStuck(events, "ARP");
        }
        // ---- FOLK, locked to the bar: D . D U . U D U on eighth notes ---------
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            p.setLaneDivision(0, 5);           // SEQ step = 1 bar (4 beats)
            p.setChordLaneDivision(5);         // CHORD (and LINKED STRUM) step = 1 bar
            p.setStrumStep(0, PnordeStrum::pack(strumIndex("FOLK"), 0));
            double clock = 0.0;
            const auto events = play(p, head, 3.95, clock);
            const auto t = hitTimes(events);
            const double expect[] { 0.0, 1.0, 1.5, 2.5, 3.0, 3.5 };
            require(t.size() == 6, "FOLK: expected 6 strums in the bar, got " + std::to_string(t.size()));
            for (size_t i = 0; i < 6; ++i)
                require(std::abs(t[i] - expect[i]) < 0.003, "FOLK: strum " + std::to_string(i) + " at beat " + std::to_string(t[i]));
            requireNothingStuck(events, "FOLK");
            // Half-time override (1/4 instead of 1/8): the same strum over two bars.
            PolyrhythmMIDIProcessor q; FakePlayHead head2; setUp(q, head2);
            q.setLaneDivision(0, 5);
            q.setChordLaneDivision(5);
            q.setStrumStep(0, PnordeStrum::pack(strumIndex("FOLK"), PnordeStrum::g4));
            clock = 0.0;
            const auto slow = hitTimes(play(q, head2, 3.95, clock));
            require(slow.size() == 3 && std::abs(slow[1] - 2.0) < 0.003 && std::abs(slow[2] - 3.0) < 0.003,
                    "FOLK at 1/4: expected strums on beats 0, 2, 3");
        }
        // ---- v0.9.2 CHORD PLAY: OWN CLOCK (chords + melody together) ---------
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            p.setChordLaneLength(2);
            p.setChordLaneDivision(5);               // one chord per bar
            std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> f {};
            f.fill(-1); f[0] = 65; f[1] = 69; f[2] = 72;
            p.setChordNotes(1, f, 3);
            p.setStrumStep(1, PnordeStrum::pack(strumIndex("8THS"), 0));
            p.setChordPlayMode(1);
            p.setChordChannel(2);
            p.setChordVelocity(90);
            p.setChordPriority(true);                // would steal SEQ in classic mode
            double clock = 0.0;
            const auto events = play(p, head, 7.95, clock);
            std::vector<Event> chordEvents, melody;
            for (auto& e : events) (e.channel == 2 ? chordEvents : melody).push_back(e);
            const auto c = ons(chordEvents);
            require(c.size() >= 3 && c[0].beat < 0.003 && c[0].velocity == 90, "OWN CLOCK: C chord at beat 0 on channel 2");
            int cAtZero = 0;
            for (auto& e : c) cAtZero += e.beat < 0.1 && (e.note == 60 || e.note == 64 || e.note == 67) ? 1 : 0;
            require(cAtZero == 3, "OWN CLOCK: all of C major at beat 0");
            std::vector<Event> secondBar;
            for (auto& e : chordEvents) if (e.beat >= 3.99) secondBar.push_back(e);
            const auto strums = hitTimes(secondBar);
            require(strums.size() == 8, "OWN CLOCK: 8THS in bar 2, got " + std::to_string(strums.size()) + " strums");
            for (size_t i = 0; i < strums.size(); ++i)
                require(std::abs(strums[i] - (4.0 + 0.5 * static_cast<double>(i))) < 0.003, "OWN CLOCK: eighth strum timing");
            for (auto& e : ons(secondBar)) require(e.note == 65 || e.note == 69 || e.note == 72, "OWN CLOCK: F chord in bar 2");
            // SEQ step 0 every 4 beats plays the single PITCH note, not the chord.
            const auto m = ons(melody);
            require(m.size() == 2 && std::abs(m[0].beat) < 0.003 && std::abs(m[1].beat - 4.0) < 0.003,
                    "OWN CLOCK: SEQ melody should play 2 single notes, got " + std::to_string(m.size()));
            requireNothingStuck(events, "OWN CLOCK");
            // Starting in the middle of a bar chases the chord that should be sounding.
            PolyrhythmMIDIProcessor q; FakePlayHead head2; setUp(q, head2);
            for (int i = 0; i < 4; ++i) q.setStepEnabled(i, false);
            q.setChordLaneDivision(5);
            q.setChordPlayMode(1);
            clock = 2.0;
            const auto chased = ons(play(q, head2, 1.0, clock));
            require(chased.size() == 3 && std::abs(chased[0].beat - 2.0) < 0.003, "OWN CLOCK: chord chased on mid-bar start");
            // Classic mode again: the chord only plays when SEQ triggers.
            q.setChordPlayMode(0);
            clock = 2.0;
            require(ons(play(q, head2, 1.0, clock)).empty(), "classic mode: no SEQ trigger, no chord");
        }
        // ---- KEYS THRU: the keyboard plays, PNORDE's own notes stay silent ----
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            for (int i = 0; i < 4; ++i) p.setStepEnabled(i, true);
            p.setKeysThru(true);
            double clock = 0.0;
            const auto input = keys({ { 0.5, true, 62 }, { 1.7, false, 62 } });
            const auto inputWithCc = [&](double blockStart, juce::MidiBuffer& midi)
            {
                input(blockStart, midi);
                if (blockStart < 1.0e-9) midi.addEvent(juce::MidiMessage::controllerEvent(1, 74, 33), 0);
            };
            const auto events = play(p, head, 3.5, clock, true, inputWithCc);
            const auto o = ons(events);
            require(o.size() == 1 && o[0].note == 62 && std::abs(o[0].beat - 0.5) < 0.003,
                    "KEYS THRU: expected only the played key, got " + std::to_string(o.size()) + " note-ons");
            bool released = false;
            for (auto& e : events) if (!e.on && e.note == 62 && std::abs(e.beat - 1.7) < 0.003) released = true;
            require(released, "KEYS THRU: the key was not released when let go");
            require(ccSeen == 1, "KEYS THRU: an incoming CC did not pass through");
            requireNothingStuck(events, "KEYS THRU plain");
            // Off again: PNORDE plays its own chords and the keys pass through untouched.
            p.setKeysThru(false);
            const auto back = ons(play(p, head, 0.9, clock));
            require(back.size() == 3, "KEYS THRU off: PNORDE's chord did not come back");
        }
        // ---- KEYS THRU + a STRUM step: v0.9.3 keys play PLAIN by default -----
        {
            auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner; FakePlayHead head; setUp(p, head);
            p.setLaneDivision(0, 5);
            p.setChordLaneDivision(5);
            p.setStrumStep(0, PnordeStrum::pack(strumIndex("FOLK"), 0));
            p.setKeysThru(true);
            require(!p.getKeysFollowStrum(), "KEYS: strumming the held keys must be opt-in");
            double clock = 0.0;
            const auto plain = play(p, head, 3.95, clock, true,
                keys({ { 0.0, true, 48 }, { 0.0, true, 55 }, { 0.0, true, 64 },
                       { 3.9, false, 48 }, { 3.9, false, 55 }, { 3.9, false, 64 } }));
            require(hitTimes(plain).size() == 1 && ons(plain).size() == 3, "KEYS plain: the held chord was strummed");
            requireNothingStuck(plain, "KEYS plain");
        }
        // ---- KEYS THRU + KEYS chip on: held keys play the FOLK pattern -------
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            p.setLaneDivision(0, 5);
            p.setChordLaneDivision(5);
            p.setStrumStep(0, PnordeStrum::pack(strumIndex("FOLK"), 0));
            p.setKeysThru(true);
            p.setKeysFollowStrum(true);
            double clock = 0.0;
            const auto events = play(p, head, 3.95, clock, true,
                keys({ { 0.0, true, 48 }, { 0.0, true, 55 }, { 0.0, true, 64 },
                       { 3.9, false, 48 }, { 3.9, false, 55 }, { 3.9, false, 64 } }));
            const auto t = hitTimes(events);
            require(t.size() == 6, "KEYS THRU FOLK: expected 6 strums, got " + std::to_string(t.size()));
            const double expect[] { 0.0, 1.0, 1.5, 2.5, 3.0, 3.5 };
            for (size_t i = 0; i < t.size() && i < 6; ++i)
                require(std::abs(t[i] - expect[i]) < 0.05, "KEYS THRU FOLK: strum " + std::to_string(i) + " at " + std::to_string(t[i]));
            for (auto& e : ons(events))
                require(e.note == 48 || e.note == 55 || e.note == 64, "KEYS THRU FOLK: PNORDE's own chord leaked out");
            requireNothingStuck(events, "KEYS THRU FOLK");
        }
        // ---- KEYS THRU + NOTE REPEAT: a held key is ratcheted ----------------
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            for (int i = 0; i < 4; ++i) p.setStepEnabled(i, true);
            for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) p.setLaneValue(3, i, 50);
            const int row = p.addOptionalLane(static_cast<int>(PnordeLane::Type::noteRepeat)); p.setRatchet({});      // the lane of an older song
            p.setLaneDivision(row, 3);
            for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) p.setLaneValue(row, i, 4);
            p.setKeysThru(true);
            double clock = 0.0;
            const auto events = play(p, head, 1.95, clock, true, keys({ { 0.0, true, 62 }, { 1.6, false, 62 } }));
            // (NOTE REPEAT still ratchets held keys: it is SEQ's, not STRUM's.)
            const auto o = ons(events);
            // Beat 0: 4 hits. Beat 1: 4 hits until the key is let go at 1.6 (hits at 1, 1.25, 1.5).
            require(o.size() == 7, "KEYS THRU REPEAT: expected 7 hits, got " + std::to_string(o.size()));
            for (auto& e : o) require(e.note == 62, "KEYS THRU REPEAT: wrong note");
            require(std::abs(o[1].beat - 0.25) < 0.003 && std::abs(o[4].beat - 1.0) < 0.003, "KEYS THRU REPEAT: hits off the grid");
            requireNothingStuck(events, "KEYS THRU REPEAT");
        }
        // ---- v0.9.3 HUMAN: every chord note its own velocity, never early -----
        {
            auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner; FakePlayHead head; setUp(p, head);
            p.setLaneDivision(0, 5);
            p.setChordLaneDivision(5);
            std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> six {};
            six.fill(-1); six[0] = 40; six[1] = 47; six[2] = 52; six[3] = 56; six[4] = 59; six[5] = 64;
            p.setChordNotes(0, six, 6);
            p.setStrumStep(0, PnordeStrum::pack(strumIndex("FOLK"), 0));
            p.setStrumHumanise(60);
            double clock = 0.0;
            const auto events = play(p, head, 3.95, clock);
            const auto o = ons(events);
            std::map<int, int> velocities;
            for (auto& e : o) ++velocities[e.velocity];
            require(velocities.size() >= 6, "HUMAN: chord notes share velocities (" + std::to_string(velocities.size()) + ")");
            const double grid[] { 0.0, 1.0, 1.5, 2.5, 3.0, 3.5 };
            // A six-string strum is wider than hitTimes' 0.1-beat window: group by stroke.
            std::vector<double> t;
            for (auto& x : events) if (x.on && (t.empty() || x.beat - t.back() > 0.25)) t.push_back(x.beat);
            require(t.size() == 6, "HUMAN: FOLK lost strokes (" + std::to_string(t.size()) + ")");
            for (size_t i = 0; i < 6; ++i)
                require(t[i] >= grid[i] - 1.0e-6 && t[i] < grid[i] + 0.03, "HUMAN: stroke " + std::to_string(i) + " early or too late");
            requireNothingStuck(events, "HUMAN");
            require(p.getStrumHumanise() == 60 && std::make_unique<PolyrhythmMIDIProcessor>()->getStrumHumanise() == 0, "HUMAN default must stay 0 for old songs");
        }
        // ---- v0.9.3 SLIDES: a barre moved two frets glides (pitch bend) ------
        {
            auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner; FakePlayHead head; setUp(p, head);
            p.setLaneLength(0, 8);
            for (int i = 0; i < 8; ++i) p.setStepEnabled(i, true);
            p.setChordLaneLength(8);
            for (int s = 0; s < 8; ++s)
            {
                std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> barre {};
                barre.fill(-1);
                const int root = (s % 2 == 0) ? 41 : 43;      // F barre <-> G barre
                barre[0] = root; barre[1] = root + 7; barre[2] = root + 12; barre[3] = root + 16;
                p.setChordNotes(s, barre, 4);
                p.setStrumStep(s, PnordeStrum::pack(strumIndex("DOWN"), -1));
            }
            p.setStrumSlides(true);
            double clock = 0.0;
            const auto events = play(p, head, 7.95, clock);
            require(bendsAway > 0, "SLIDES: no glide between the barre shapes");
            require(lastBend == 8192, "SLIDES: pitch bend not returned to centre");
            requireNothingStuck(events, "SLIDES");
            auto qOwner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& q = *qOwner; FakePlayHead head2; setUp(q, head2);
            double clock2 = 0.0;
            play(q, head2, 3.5, clock2);
            require(bendsAway == 0, "SLIDES: bends without slides switched on");
        }
        // ---- v0.9.3 scale catalogue parameter -----------------------------------
        {
            auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner;
            for (int scale : { 0, 3, 13, 33, PnordeTunings::catalogueFirst, PnordeTunings::catalogueFirst + 12,
                               PnordeTunings::catalogueFirst + 26, PnordeTunings::catalogueFirst + 38, 5 })
            {
                p.setScale(scale);
                require(p.getScale() == scale, "scale " + std::to_string(scale) + " did not round-trip");
            }
            for (int removed : { 34, 46, PnordeTunings::catalogueFirst + 20, PnordeTunings::catalogue2First, PnordeScales::count - 1 })
            {
                p.setScale(removed);
                require(p.getScale() == 13, "removed scale " + std::to_string(removed) + " must read as FREE");
            }
            p.setScale(PnordeTunings::catalogueFirst + 26);
            require(p.isMicrotonalScaleSelected(), "a maqam must use microtonal output");
            p.setScale(PnordeTunings::catalogueFirst);   // Bebop Major: 12-TET
            require(!p.isMicrotonalScaleSelected(), "bebop major is not microtonal");
        }
        // ---- Recording a chord: you hear the keys (monitor), or not ---------
        for (const bool monitor : { true, false })
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            p.setChordInputMonitor(monitor);
            require(p.beginChordRecording(2), "could not arm CHORD recording");
            double clock = 0.0;
            const auto events = play(p, head, 0.5, clock, true,
                keys({ { 0.1, true, 50 }, { 0.1, true, 53 }, { 0.3, false, 50 }, { 0.3, false, 53 } }));
            int heard = 0; for (auto& e : ons(events)) if (e.note == 50 || e.note == 53) ++heard;
            require(heard == (monitor ? 2 : 0), std::string("chord monitor ") + (monitor ? "on" : "off")
                    + ": heard " + std::to_string(heard) + " recorded keys");
            requireNothingStuck(events, "chord monitor");
            p.cancelChordRecording();
        }
        // ---- NOTE REPEAT on a single note ------------------------------------
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> none {}; none.fill(-1);
            p.setChordNotes(0, none, 0);       // no chord: PITCH plays
            for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) p.setLaneValue(3, i, 50);
            const int row = p.addOptionalLane(static_cast<int>(PnordeLane::Type::noteRepeat)); p.setRatchet({});      // the lane of an older song
            require(row >= 7, "could not add a NOTE REPEAT lane");
            require(p.getOptionalLaneType(row) == 7, "NOTE REPEAT lane has the wrong type");
            p.setLaneDivision(row, 3);
            for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) p.setLaneValue(row, i, 4);
            p.setLaneValue(row, 0, 999);       // clamps to 128 (v0.23.0: an unlocked RATCHET), then the 1/64 limit applies
            require(p.getLaneValue(row, 0) == PnordeRatchet::most, "NOTE REPEAT value not limited to 128");
            p.setLaneValue(row, 0, 4);
            double clock = 0.0;
            const auto events = play(p, head, 0.99, clock);
            const auto o = ons(events);
            require(o.size() == 4, "REPEAT: expected 4 hits, got " + std::to_string(o.size()));
            for (int i = 0; i < 4; ++i)
                require(std::abs(o[static_cast<size_t>(i)].beat - 0.25 * i) < 0.003 && o[static_cast<size_t>(i)].note == o[0].note,
                        "REPEAT: hits not even or not the same note");
            requireNothingStuck(events, "REPEAT single");
        }
        // ---- NOTE REPEAT on a chord, limited by 1/64 -------------------------
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            p.setLaneDivision(0, 1);           // SEQ step = 1/16 (0.25 beat)
            const int row = p.addOptionalLane(static_cast<int>(PnordeLane::Type::noteRepeat)); p.setRatchet({});      // the lane of an older song
            for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) p.setLaneValue(row, i, 16);
            double clock = 0.0;
            const auto events = play(p, head, 0.24, clock);
            const auto o = ons(events);
            // 0.25 beat / 16 would be a 1/256 note: limited to 4 hits of 1/64.
            require(o.size() == 12, "REPEAT chord: expected 4 hits x 3 notes, got " + std::to_string(o.size()));
            requireNothingStuck(events, "REPEAT chord");
        }
        // ---- FREE strum lane: patterns cycle against the chords ---------------
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            for (int i = 0; i < 4; ++i) p.setStepEnabled(i, true);       // a chord every beat
            std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> chord {};
            chord.fill(-1); chord[0] = 60; chord[1] = 64; chord[2] = 67;
            for (int s = 1; s < 4; ++s) p.setChordNotes(s, chord, 3);
            for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) p.setLaneValue(3, i, 90);
            p.setStrumLinked(false);
            p.setStrumLength(3);
            p.setStrumDivision(3);
            p.setStrumStep(0, PnordeStrum::pack(strumIndex("DOWN"), -1));
            p.setStrumStep(1, PnordeStrum::pack(strumIndex("UP"), -1));
            p.setStrumStep(2, 0);
            require(p.getStrumLength() == 3 && p.getChordLaneLength() == 4, "FREE lengths wrong");
            double clock = 0.0;
            const auto events = play(p, head, 5.9, clock);
            const auto o = ons(events);
            require(o.size() == 18, "FREE: expected 6 chords x 3 notes, got " + std::to_string(o.size()));
            // Beat 3 uses STRUM step 0 again (3-step strum vs 4-step chords): down.
            std::vector<Event> beat3; for (auto& e : o) if (e.beat >= 2.99 && e.beat < 3.5) beat3.push_back(e);
            require(beat3.size() == 3 && beat3[0].note == 60 && beat3[2].note == 67 && beat3[1].beat > beat3[0].beat,
                    "FREE: STRUM step 0 did not come round again at beat 3");
            std::vector<Event> beat2; for (auto& e : o) if (e.beat >= 1.99 && e.beat < 2.5) beat2.push_back(e);
            require(beat2.size() == 3 && beat2[0].beat == beat2[2].beat, "FREE: BLOCK step was not a block");
            requireNothingStuck(events, "FREE");
        }
        // ---- Every pattern, stop mid-way: nothing stuck ---------------------
        for (int k_ = 0, pattern = 0; k_ < PnordeStrum::libraryCount() && ((pattern = PnordeStrum::libraryIndex(k_)), true); ++k_)
        {
            PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
            for (int i = 0; i < 4; ++i) p.setStepEnabled(i, i != 2);
            p.setStrumStep(0, PnordeStrum::pack(pattern, -1));
            p.setStrumStep(1, PnordeStrum::pack(PnordeStrum::libraryIndex((k_ * 7 + 3) % PnordeStrum::libraryCount()), -1));
            double clock = 0.0;
            const auto events = play(p, head, 2.63, clock);   // stops mid-pattern
            requireNothingStuck(events, std::string("pattern ") + PnordeStrum::pattern(pattern).name);
        }
        // ---- Save / load -----------------------------------------------------
        {
            PolyrhythmMIDIProcessor a;
            a.setStrumShown(true);
            a.setStrumLinked(false);
            a.setStrumLength(5);
            a.setStrumDivision(4);
            a.setStrumTiming(1);
            a.setStrumStart(2);
            a.setStrumFeel(150);
            a.setStrumStep(0, PnordeStrum::pack(strumIndex("FOLK"), -1));
            a.setStrumStep(4, PnordeStrum::pack(strumIndex("ARP UD"), PnordeStrum::g16T));
            a.setStrumLock(1);
            a.setStrumSwing(62);
            a.setKeysThru(true);
            a.setKeysFollowStrum(true);
            a.setStrumHumanise(45);
            a.setStrumSlides(true);
            a.setScale(PnordeTunings::catalogueFirst + 27);   // Maqam Saba
            a.setChordInputMonitor(false);
            juce::MemoryBlock state;
            a.getStateInformation(state);
            PolyrhythmMIDIProcessor b;
            require(b.loadValidatedState(state.getData(), static_cast<int>(state.getSize())), "STRUM state rejected");
            require(b.getStrumShown() && !b.getStrumLinked() && b.getStrumLength() == 5 && b.getStrumDivision() == 4
                    && b.getStrumTiming() == 1 && b.getStrumStart() == 2 && b.getStrumFeel() == 150, "STRUM settings lost");
            require(b.getStrumStep(0) == a.getStrumStep(0) && b.getStrumStep(4) == a.getStrumStep(4) && b.getStrumStep(1) == 0,
                    "STRUM steps lost");
            require(b.getStrumLock() == 1 && b.getStrumSwing() == 62, "STRUM timing lock / swing lost");
            require(b.getKeysThru() && !b.getChordInputMonitor(), "KEYS THRU / chord monitor lost");
            require(b.getKeysFollowStrum() && b.getStrumHumanise() == 45 && b.getStrumSlides(), "v0.9.3 KEYS / HUMAN / SLIDES lost");
            require(b.getScale() == PnordeTunings::catalogueFirst + 27, "catalogue scale lost on reload");
            require(b.strumInUse(), "STRUM in-use flag not rebuilt on load");
            // Each Quick Program keeps its own STRUM. (A never-visited Program
            // starts as a copy of the current one - PNORDE's normal rule.)
            b.selectProgram(1);
            require(b.getStrumStep(0) == a.getStrumStep(0), "new Quick Program did not start as a copy");
            b.setStrumStep(0, PnordeStrum::pack(strumIndex("TRAVIS"), -1));
            b.setStrumLinked(true);
            b.selectProgram(0);
            require(b.getStrumStep(0) == a.getStrumStep(0) && !b.getStrumLinked(), "Program 2's STRUM leaked into Program 1");
            b.selectProgram(1);
            require(b.getStrumStep(0) == PnordeStrum::pack(strumIndex("TRAVIS"), -1) && b.getStrumLinked(),
                    "Program 2 lost its own STRUM");
            b.selectProgram(0);
            // Bad data is refused without touching the project.
            auto xml = std::unique_ptr<juce::XmlElement>(juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize())));
            require(xml != nullptr, "could not decode state");
            xml->setAttribute("PnordeStrumSteps", "1,2,x");
            juce::MemoryBlock bad;
            juce::AudioProcessor::copyXmlToBinary(*xml, bad);
            PolyrhythmMIDIProcessor c;
            c.setStrumFeel(75);
            require(!c.loadValidatedState(bad.getData(), static_cast<int>(bad.getSize())), "bad STRUM steps accepted");
            require(c.getStrumFeel() == 75, "rejected STRUM data changed the project");
            // Swing 1..49 is not a swing amount.
            xml->setAttribute("PnordeStrumSteps", a.getStrumStep(0) == 0 ? "0" : juce::String(a.getStrumStep(0)));
            xml->setAttribute("PnordeStrumSwing", 30);
            juce::MemoryBlock badSwing;
            juce::AudioProcessor::copyXmlToBinary(*xml, badSwing);
            require(!c.loadValidatedState(badSwing.getData(), static_cast<int>(badSwing.getSize())), "swing 30 accepted");
            // A v0.9.0 project (no library number): old pattern 4 = FOLK, old 19 = banjo FWD.
            auto old = std::unique_ptr<juce::XmlElement>(juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize())));
            old->removeAttribute("PnordeStrumLibrary");
            old->removeAttribute("PnordeStrumLock");
            old->removeAttribute("PnordeStrumSwing");
            juce::String steps = "4," + juce::String(19 | (3 << 8));
            for (int i = 2; i < PolyrhythmMIDIProcessor::maxSteps; ++i) steps += ",0";
            old->setAttribute("PnordeStrumSteps", steps);
            // A single-program (unbanked) project keeps this test about STRUM only.
            for (int i = 0; i < 16; ++i) old->removeAttribute("PnordeProgramSlot" + juce::String(i));
            old->removeAttribute("PnordeProgramSelected");
            juce::MemoryBlock oldState;
            juce::AudioProcessor::copyXmlToBinary(*old, oldState);
            PolyrhythmMIDIProcessor d;
            require(d.loadValidatedState(oldState.getData(), static_cast<int>(oldState.getSize())), "v0.9.0 STRUM state rejected");
            require(d.getStrumStep(0) == PnordeStrum::pack(strumIndex("FOLK"), 0), "v0.9.0 FOLK did not migrate");
            require(PnordeStrum::pattern(PnordeStrum::patternOf(d.getStrumStep(1))).family == PnordeStrum::banjo
                    && !PnordeStrum::hasOwnGrid(d.getStrumStep(1)), "v0.9.0 banjo roll did not migrate");
            require(d.getStrumLock() == 0 && d.getStrumSwing() == 0, "v0.9.0 project did not get default timing");
        }
        // ---- v0.9.4 OUTPUT modes: microtonal chords, MOVE WITH OCTAVE, save/load ------
        {
            const int maqamRast = PnordeTunings::catalogueFirst + 25;   // E is a quarter tone low (3.5 semitones)
            const auto chordOns = [](const std::vector<Event>& e)
            {
                std::vector<Event> o;
                for (auto& x : e) if (x.on && x.beat < 0.9) o.push_back(x);
                return o;
            };
            {   // STANDARD: the old 12-TET chord on channel 1, unchanged.
                PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
                double clock = 0.0;
                const auto e = chordOns(play(p, head, 1.0, clock));
                require(e.size() == 3 && e[0].channel == 1 && e[1].channel == 1 && e[2].channel == 1, "STANDARD chord changed");
            }
            {   // MPE + Maqam Rast + FOLLOW SCALE: each note its own channel, tempered by bend.
                PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
                p.setScale(maqamRast);
                p.setChordFollowScale(0, true);
                p.setOutputMode(PnordeTuningOutput::mpe);
                double clock = 0.0;
                const auto e = chordOns(play(p, head, 1.0, clock));
                std::set<int> channels;
                for (auto& x : e) channels.insert(x.channel);
                require(e.size() == 3 && channels.size() == 3, "MPE chord: expected 3 notes on 3 channels");
                for (int c : channels) require(c >= 3 && c <= 16, "MPE chord on a non-member channel " + std::to_string(c));
                require(bendsAway > 0, "MPE maqam chord: no per-note pitch bend");
            }
            {   // KEYMAP + Maqam Rast: 24 keys per octave, so E (3.5 semitones) is key 67 and G key 74.
                PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
                p.setScale(maqamRast);
                p.setChordFollowScale(0, true);
                p.setOutputMode(PnordeTuningOutput::keymap);
                double clock = 0.0;
                const auto e = chordOns(play(p, head, 1.0, clock));
                std::set<int> notes;
                for (auto& x : e) notes.insert(x.note);
                require(notes == std::set<int> { 60, 67, 74 }, "KEYMAP maqam chord should be keys 60 67 74");
                require(bendsAway == 0, "KEYMAP must not bend");
            }
            {   // MOVE WITH OCTAVE: on = follows the global octave; off = stays.
                PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
                p.setGlobalOctave(1);
                p.setChordMoveOctave(0, true);
                double clock = 0.0;
                auto e = chordOns(play(p, head, 1.0, clock));
                require(e.size() == 3 && e[0].note == 72, "MOVE WITH OCTAVE on: chord did not move up an octave");
                PolyrhythmMIDIProcessor q; FakePlayHead head2; setUp(q, head2);
                q.setGlobalOctave(1);
                q.setChordMoveOctave(0, false);
                clock = 0.0;
                e = chordOns(play(q, head2, 1.0, clock));
                std::string got;
                for (auto& x : e) got += std::to_string(x.note) + " ";
                require(e.size() == 3 && e[0].note == 60, "MOVE WITH OCTAVE off: chord should stay put, got " + got);
            }
            {   // Save / load: OUT, EXPRESS, MPE channels, cat2 scale, MOVE WITH OCTAVE, MY PATTERNS.
                PolyrhythmMIDIProcessor a;
                a.setOutputMode(PnordeTuningOutput::polyAT);
                a.setMpeMembers(6);
                a.setExpressValue(PolyrhythmMIDIProcessor::exDepth, 60);
                a.setExpressValue(PolyrhythmMIDIProcessor::exMotion, PnordeTuningOutput::breathe);
                a.setExpressValue(PolyrhythmMIDIProcessor::exDetune, 12);
                a.setScale(PnordeTunings::catalogueFirst + 37);   // Makam Ussak
                a.setChordMoveOctave(5, false);
                a.setChordMoveOctave(4, true);
                require(!PolyrhythmMIDIProcessor().getChordMoveOctave(0), "MOVE WITH OCTAVE must be off by default (old projects)");
                PnordeStrum::UserSlot slot;
                slot.used = true; slot.grid = PnordeStrum::g8;
                std::snprintf(slot.name, sizeof slot.name, "TEST STRUM");
                std::snprintf(slot.score, sizeof slot.score, "s+1:90:100+2:70:50 . z+3:100:200 -");
                PnordeStrum::userBank().set(7, slot);
                a.setStrumStep(2, PnordeStrum::pack(PnordeStrum::userFirst + 7, -1));
                juce::MemoryBlock state;
                a.getStateInformation(state);
                PnordeStrum::userBank().clear(7);
                PolyrhythmMIDIProcessor b;
                require(b.loadValidatedState(state.getData(), static_cast<int>(state.getSize())), "v0.9.4 state rejected");
                require(b.getOutputMode() == PnordeTuningOutput::polyAT && b.getMpeMembers() == 6, "OUT / MPE channels lost");
                require(b.getExpressValue(PolyrhythmMIDIProcessor::exDepth) == 60
                        && b.getExpressValue(PolyrhythmMIDIProcessor::exMotion) == PnordeTuningOutput::breathe
                        && b.getExpressValue(PolyrhythmMIDIProcessor::exDetune) == 12, "EXPRESS lost");
                require(b.getScale() == PnordeTunings::catalogueFirst + 37, "makam scale lost on reload");
                require(!b.getChordMoveOctave(5) && b.getChordMoveOctave(4), "MOVE WITH OCTAVE flags lost");
                require(b.getStrumStep(2) == PnordeStrum::pack(PnordeStrum::userFirst + 7, -1), "MY PATTERN strum step lost");
                require(std::string(PnordeStrum::pattern(PnordeStrum::userFirst + 7).score) == "s+1:90:100+2:70:50 . z+3:100:200 -",
                        "MY PATTERN not restored from the project");
                PnordeStrum::userBank().clear(7);
                // v0.10.0: projects saved with a removed scale open in FREE, and
                // their melody keeps the pitches it had (within 0.05 semitone).
                for (const auto& [index, stored, expected] : { std::array<int, 3> { 78, 40, 39 }, std::array<int, 3> { 35, 40, 0 },
                                                               std::array<int, 3> { 86, 30, 0 }, std::array<int, 3> { 32, 40, 40 }, std::array<int, 3> { 73, 20, 20 } })
                {
                    PolyrhythmMIDIProcessor c;
                    c.setLaneValue(1, 3, stored);
                    juce::MemoryBlock current;
                    c.getStateInformation(current);
                    auto xml = std::unique_ptr<juce::XmlElement>(juce::AudioProcessor::getXmlFromBinary(current.getData(), static_cast<int>(current.getSize())));
                    xml->setAttribute("NovaScale", index);
                    for (int i = 0; i < 16; ++i) xml->removeAttribute("PnordeProgramSlot" + juce::String(i));
                    xml->removeAttribute("PnordeProgramSelected");
                    juce::MemoryBlock old;
                    juce::AudioProcessor::copyXmlToBinary(*xml, old);
                    PolyrhythmMIDIProcessor d;
                    require(d.loadValidatedState(old.getData(), static_cast<int>(old.getSize())), "old-scale state rejected");
                    require(d.getScale() == PnordeTunings::replacementFor(index), "old scale " + std::to_string(index) + " loaded as " + std::to_string(d.getScale()));
                    const int want = expected != 0 ? expected : PnordeLegacyTuning::bake(stored, index);
                    require(d.getLaneValue(1, 3) == want, "old scale " + std::to_string(index) + ": melody note moved to " + std::to_string(d.getLaneValue(1, 3)));
                }
            }
            {   // v0.10.0: the CHORD lane is opt-in; older projects always show it.
                require(!PolyrhythmMIDIProcessor().getChordLaneShown(), "a new PNORDE must start without the CHORD lane");
                PolyrhythmMIDIProcessor p; FakePlayHead head; setUp(p, head);
                double clock = 0.0;
                require(chordOns(play(p, head, 1.0, clock)).size() == 3, "a shown CHORD lane must play");
                p.setChordLaneShown(false);
                juce::MemoryBlock hidden;
                p.getStateInformation(hidden);
                clock = 0.0;
                require(chordOns(play(p, head, 1.0, clock)).size() <= 1, "a hidden CHORD lane must be silent");
                require(p.getChordNoteCount(0) == 3, "hiding CHORD must keep its chords");
                p.setChordLaneShown(true);
                p.selectProgram(1); p.selectProgram(0);
                require(p.getChordLaneShown(), "switching Quick Programs must not hide the lane");
                PolyrhythmMIDIProcessor q;
                q.setChordLaneShown(true);
                require(q.loadValidatedState(hidden.getData(), static_cast<int>(hidden.getSize())) && !q.getChordLaneShown() && q.getChordNoteCount(0) == 3,
                        "hidden CHORD lane not restored");
                auto xml = std::unique_ptr<juce::XmlElement>(juce::AudioProcessor::getXmlFromBinary(hidden.getData(), static_cast<int>(hidden.getSize())));
                xml->removeAttribute("PnordeChordLaneShown");
                juce::MemoryBlock old;
                juce::AudioProcessor::copyXmlToBinary(*xml, old);
                PolyrhythmMIDIProcessor r;
                require(r.loadValidatedState(old.getData(), static_cast<int>(old.getSize())) && r.getChordLaneShown(), "a v0.9.9 project must show CHORD");
            }
        }
        std::cout << "PASS v0.9.4 OUTPUT (STANDARD / MPE / KEYMAP maqam chords), MOVE WITH OCTAVE, OUT/EXPRESS/MY PATTERNS save/load, removed scales load as FREE, CHORD lane opt-in\n";
        // ---- v0.9.5 GROOVE / VOICE BALANCE: played, saved, old songs unchanged ------
        {
            {
                auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner;
                require(p.getStrumGroove() == 0 && p.getVoiceBalance() == 0 && p.getStrumGrooveDepth() == 70,
                        "v0.9.5 defaults must keep old songs on the grid and flat");
            }
            auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner; FakePlayHead head; setUp(p, head);
            p.setLaneDivision(0, 5);
            p.setChordLaneDivision(5);
            std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> six {};
            six.fill(-1); six[0] = 40; six[1] = 47; six[2] = 52; six[3] = 56; six[4] = 59; six[5] = 64;
            p.setChordNotes(0, six, 6);
            p.setStrumStep(0, PnordeStrum::pack(strumIndex("FOLK"), 0));
            p.setStrumGroove(PnordeGroove::laidBack);
            p.setStrumGrooveDepth(100);
            double clock = 0.0;
            const auto events = play(p, head, 3.95, clock);
            std::vector<double> t;
            for (auto& x : events) if (x.on && (t.empty() || x.beat - t.back() > 0.25)) t.push_back(x.beat);
            const double grid[] { 0.0, 1.0, 1.5, 2.5, 3.0, 3.5 };
            const double late[] { 0.06, 0.14, 0.16, 0.16, 0.14, 0.16 };   // LAID BACK, % of a 16th
            require(t.size() == 6, "GROOVE: FOLK lost strokes (" + std::to_string(t.size()) + ")");
            for (size_t i = 0; i < 6 && i < t.size(); ++i)
                require(std::abs(t[i] - (grid[i] + late[i] * 0.25)) < 0.004,
                        "GROOVE: stroke " + std::to_string(i) + " at " + std::to_string(t[i]));
            requireNothingStuck(events, "GROOVE");
            p.setVoiceBalance(55);
            juce::MemoryBlock state;
            p.getStateInformation(state);
            PolyrhythmMIDIProcessor b;
            require(b.loadValidatedState(state.getData(), static_cast<int>(state.getSize())), "v0.9.5 state rejected");
            require(b.getStrumGroove() == PnordeGroove::laidBack && b.getStrumGrooveDepth() == 100 && b.getVoiceBalance() == 55,
                    "GROOVE / VOICE BALANCE not saved");
        }
        std::cout << "PASS v0.9.5 GROOVE (LAID BACK strokes land late by the template), defaults, save/load\n";
        // ---- v0.9.6 MY PATTERNS hardening: damaged text, two projects in one session ----
        {
            for (int i = 0; i < PnordeStrum::userCount; ++i) PnordeStrum::userBank().clear(i);
            // Damaged / hostile lines: NaN, infinity, huge numbers, a newline in the name.
            const auto where = PolyrhythmMIDIProcessor::restoreMyStrums(
                "5|0|4|nan|inf|BAD|s+1:90:100 .\n6|99|-7|1e309|-1e309|ODD\tNAME|z+3:100:200 -\n77|0|4|0.5|10|OUT OF RANGE|s+1:90:100\n"
                "x9|0|4|0.5|10|NOT A NUMBER|s+1:90:100\n");
            const auto five = PnordeStrum::userBank().get(5), six = PnordeStrum::userBank().get(6);
            require(where[5] == 5 && where[6] == 6, "valid slots restored in place");
            require(std::isfinite(five.swing) && five.swing >= 0.5f && five.swing <= 0.75f && std::isfinite(five.strumMs)
                    && five.strumMs <= 80.0f, "NaN / inf swing or speed got through");
            require(std::isfinite(six.swing) && six.swing <= 0.75f && six.strumMs >= 0.0f && six.family < PnordeStrum::familyCount,
                    "overflowing numbers got through");
            require(std::string(six.name).find('\t') == std::string::npos, "control characters kept in a name");
            int used = 0;
            for (int i = 0; i < PnordeStrum::userCount; ++i) used += PnordeStrum::userBank().get(i).used ? 1 : 0;
            require(used == 2, "out-of-range / non-numeric slot lines must be ignored");
            for (int i = 0; i < PnordeStrum::userCount; ++i) PnordeStrum::userBank().clear(i);

            // Project A uses MY PATTERN 3 ...
            PnordeStrum::UserSlot mine;
            mine.used = true; mine.grid = PnordeStrum::g8;
            std::snprintf(mine.name, sizeof mine.name, "PROJECT A");
            std::snprintf(mine.score, sizeof mine.score, "s+1:90:100 . s+2:80:100 .");
            PnordeStrum::userBank().set(2, mine);
            PolyrhythmMIDIProcessor a;
            a.setStrumStep(0, PnordeStrum::pack(PnordeStrum::userFirst + 2, -1));
            juce::MemoryBlock state;
            a.getStateInformation(state);
            // ... while another PNORDE in the session holds a different MY PATTERN 3.
            PnordeStrum::UserSlot theirs = mine;
            std::snprintf(theirs.name, sizeof theirs.name, "PROJECT B");
            std::snprintf(theirs.score, sizeof theirs.score, "z+3:100:200 -");
            PnordeStrum::userBank().set(2, theirs);
            PolyrhythmMIDIProcessor b;
            require(b.loadValidatedState(state.getData(), static_cast<int>(state.getSize())), "v0.9.6 state rejected");
            require(std::string(PnordeStrum::userBank().get(2).name) == "PROJECT B", "loading project A overwrote B's MY PATTERN 3");
            const int moved = PnordeStrum::patternOf(b.getStrumStep(0));
            require(PnordeStrum::isUser(moved) && moved != PnordeStrum::userFirst + 2, "project A's strum step does not follow its pattern");
            require(std::string(PnordeStrum::pattern(moved).score) == "s+1:90:100 . s+2:80:100 .", "project A's pattern not restored");
            // Loading A again reuses that slot (no duplicates).
            PolyrhythmMIDIProcessor c;
            require(c.loadValidatedState(state.getData(), static_cast<int>(state.getSize())), "second load rejected");
            require(PnordeStrum::patternOf(c.getStrumStep(0)) == moved, "identical pattern copied to a second slot");
            for (int i = 0; i < PnordeStrum::userCount; ++i) PnordeStrum::userBank().clear(i);
        }
        std::cout << "PASS v0.9.6 MY PATTERNS: NaN / inf / out-of-range lines made safe, two projects keep their own patterns\n";
        // ---- v0.9.7 HUMAN FEEL, THIS SONG patterns, COMPOSITION memory save / load ----
        {
            juce::MemoryBlock state;
            int songIndex = -1;
            {
                PolyrhythmMIDIProcessor a;
                a.setHumanFeel({ 20, 70, -1, 85, 40, 12 });
                a.setCompositionMemory("v=1\ngenre=5\nchords=Am F C G");
                PnordeStrum::UserSlot slot;
                slot.used = true; slot.family = PnordeStrum::guitar; slot.grid = PnordeStrum::g8; slot.strumMs = 12.0f;
                std::snprintf(slot.name, sizeof slot.name, "RUMBA *");
                std::snprintf(slot.score, sizeof slot.score, "s+1:90:100 z+2:80:100 .");
                songIndex = a.makeSongPattern(slot);
                require(PnordeStrum::isSong(songIndex), "no THIS SONG slot");
                a.setStrumStep(2, PnordeStrum::pack(songIndex, -1));
                a.getStateInformation(state);
                // a goes away: its slot is given back.
            }
            require(PnordeStrum::songOwners().freeCount() == PnordeStrum::songCount, "THIS SONG slot not released");
            PolyrhythmMIDIProcessor other;   // another PNORDE takes the old slot first
            PnordeStrum::UserSlot theirs;
            theirs.used = true; std::snprintf(theirs.name, sizeof theirs.name, "THEIRS"); std::snprintf(theirs.score, sizeof theirs.score, "1:100:100");
            const int otherIndex = other.makeSongPattern(theirs);
            require(otherIndex == songIndex, "slot reuse order");
            PolyrhythmMIDIProcessor b;
            require(b.loadValidatedState(state.getData(), static_cast<int>(state.getSize())), "v0.9.7 state rejected");
            const auto feel = b.getHumanFeel();
            require(feel[0] == 20 && feel[1] == 70 && feel[2] == -1 && feel[3] == 85 && feel[4] == 40 && feel[5] == 12, "HUMAN FEEL not restored");
            require(b.getCompositionMemory().contains("chords=Am F C G"), "COMPOSITION memory not restored");
            const int moved = PnordeStrum::patternOf(b.getStrumStep(2));
            require(PnordeStrum::isSong(moved) && moved != otherIndex, "THIS SONG step does not follow its pattern");
            require(std::string(PnordeStrum::pattern(moved).name) == "RUMBA *" && std::string(PnordeStrum::pattern(otherIndex).name) == "THEIRS",
                    "THIS SONG patterns mixed up");
            // Reloading the same state into b reuses its slot.
            require(b.loadValidatedState(state.getData(), static_cast<int>(state.getSize())), "reload rejected");
            require(PnordeStrum::patternOf(b.getStrumStep(2)) == moved && PnordeStrum::songOwners().freeCount() == PnordeStrum::songCount - 2, "reload duplicated a slot");
            b.deleteSongPattern(moved);
            require(b.getStrumStep(2) == 0 && PnordeStrum::songOwners().freeCount() == PnordeStrum::songCount - 1, "delete keeps the step / slot");
            // Damaged text: rejected lines, bad numbers made safe.
            b.restoreSongStrums("x|1|2|0.5|10|A|1:100:100\n99|1|2|0.5|10|A|1:100:100\n3|99|99|nan|-inf|B\tC|s+1:100:100");
            int found = -1;
            for (int i = 0; i < PnordeStrum::songCount; ++i)
                if (PnordeStrum::songOwners().owns(i, b.songOwnerId())) found = i;
            require(found >= 0, "valid damaged line dropped");
            const auto kept = PnordeStrum::songBank().get(found);
            require(kept.family < PnordeStrum::familyCount && kept.grid < PnordeStrum::gridCount && std::isfinite(kept.swing) && kept.strumMs >= 0.0f,
                    "damaged THIS SONG line not made safe");
        }
        std::cout << "PASS v0.9.7 FEEL: HUMAN FEEL + COMPOSITION memory saved, THIS SONG patterns follow their steps, released, damaged text made safe\n";
        // ---- v0.9.8 FLOW ----------------------------------------------------------------
        {
            // 1. A THIS SONG pattern plays its own score (v0.9.7 played the last preset).
            auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner; FakePlayHead head; setUp(p, head);
            PnordeStrum::UserSlot slot;
            slot.used = true; slot.family = PnordeStrum::guitar; slot.grid = PnordeStrum::g4;
            std::snprintf(slot.name, sizeof slot.name, "MIDDLE *");
            std::snprintf(slot.score, sizeof slot.score, "2:100:90 2:100:90 2:100:90 2:100:90");
            const int song = p.makeSongPattern(slot);
            require(PnordeStrum::isSong(song), "v0.9.8: no THIS SONG slot");
            p.setStrumStep(0, PnordeStrum::pack(song, -1));
            double clock = 0.0;
            const auto events = play(p, head, 3.95, clock);
            const auto on = ons(events);
            require(!on.empty(), "THIS SONG pattern silent");
            for (const auto& e : on) require(e.note == 64, "THIS SONG pattern played note " + std::to_string(e.note) + " (not its own score)");
            requireNothingStuck(events, "THIS SONG playback");
            p.deleteSongPattern(song);
        }
        {
            // 2. METER is saved; old projects load as 4/4.
            PolyrhythmMIDIProcessor a;
            require(a.getStrumMeter() == 0, "METER default 4/4");
            juce::MemoryBlock plain;
            a.getStateInformation(plain);
            a.setStrumMeter(PnordeMeter::m78);
            juce::MemoryBlock state;
            a.getStateInformation(state);
            PolyrhythmMIDIProcessor b;
            require(b.loadValidatedState(state.getData(), static_cast<int>(state.getSize())) && b.getStrumMeter() == PnordeMeter::m78, "METER not saved");
            require(b.loadValidatedState(plain.getData(), static_cast<int>(plain.getSize())) && b.getStrumMeter() == 0, "old project not 4/4");
            b.setStrumMeter(99);
            require(b.getStrumMeter() == PnordeMeter::count - 1, "METER clamped");
        }
        {
            // 3. Own clock (CHORDS + MELODY): the same chord on the next CHORD step keeps the
            //    strum flowing - a 7/8 bar written as 7 eighth steps plays D U D U D U U, not 7 downstrokes.
            auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner; FakePlayHead head; setUp(p, head);
            for (int i = 0; i < 4; ++i) p.setStepEnabled(i, false);
            std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> six {};
            six.fill(-1); six[0] = 40; six[1] = 47; six[2] = 52; six[3] = 56; six[4] = 59; six[5] = 64;
            p.setChordLaneDivision(2);
            p.setChordLaneLength(7);
            for (int s = 0; s < 7; ++s) { p.setChordNotes(s, six, 6); p.setStrumStep(s, PnordeStrum::pack(strumIndex("7/8"), -1)); }
            p.setStrumLinked(true);
            p.setStrumMeter(PnordeMeter::m78);
            p.setChordPlayMode(1);
            double clock = 0.0;
            const auto events = play(p, head, 3.45, clock);
            std::vector<std::vector<int>> hits;
            double last = -1.0;
            for (const auto& e : ons(events))
            {
                if (hits.empty() || e.beat - last > 0.1) hits.emplace_back();
                hits.back().push_back(e.note);
                last = e.beat;
            }
            require(hits.size() == 7, "7/8 own clock: " + std::to_string(hits.size()) + " strokes");
            const auto up = [&](size_t i) { return i < hits.size() && hits[i].size() > 1 && hits[i].front() > hits[i].back(); };
            require(!up(0) && up(1) && !up(2) && up(3), "7/8 own clock restarted the pattern on every step (all downstrokes)");
            requireNothingStuck(events, "7/8 own clock");
        }
        std::cout << "PASS v0.9.8 FLOW: THIS SONG patterns play their own score, METER saved, own clock keeps a held chord's strum flowing\n";
        // ---- v0.9.9 DRAG SEQUENCE: a copy of PNORDE plays every lane ahead ----------------
        {
            using Ev = PnordeSequenceRender::Event;
            const auto noteOns = [](const std::vector<Ev>& list)
            {
                std::vector<Ev> o;
                for (const auto& e : list) if ((e.data[0] & 0xF0) == 0x90 && e.data[2] > 0) o.push_back(e);
                return o;
            };
            // 1. The render is what PNORDE plays live (same notes, same times), and the live
            //    PNORDE is untouched by it.
            {
                auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner; FakePlayHead head; setUp(p, head);
                for (int i = 0; i < 4; ++i) p.setStepEnabled(i, i != 2);
                juce::MemoryBlock before, after;
                p.getStateInformation(before);
                const auto clip = p.renderSequence(2, 0);
                p.getStateInformation(after);
                require(before == after, "DRAG SEQUENCE changed the live PNORDE's state");
                require(std::abs(clip.lengthBeats - 8.0) < 1.0e-9 && clip.numerator == 4 && clip.denominator == 4, "2 bars of 4/4 = 8 beats");
                auto fresh = std::make_unique<PolyrhythmMIDIProcessor>(); FakePlayHead head2; setUp(*fresh, head2);
                for (int i = 0; i < 4; ++i) fresh->setStepEnabled(i, i != 2);
                double clock = 0.0;
                const auto live = ons(play(*fresh, head2, 7.99, clock));
                const auto rendered = noteOns(clip.events);
                require(!rendered.empty() && rendered.size() == live.size(),
                        "render has " + std::to_string(rendered.size()) + " notes, live " + std::to_string(live.size()));
                for (size_t i = 0; i < live.size(); ++i)
                    require(std::abs(rendered[i].beat - live[i].beat) < 0.002 && rendered[i].data[1] == live[i].note,
                            "render differs from live at note " + std::to_string(i));
                int balance = 0;
                for (const auto& e : clip.events)
                {
                    const int type = e.data[0] & 0xF0;
                    if (type == 0x90 && e.data[2] > 0) ++balance;
                    else if (type == 0x80 || type == 0x90) --balance;
                    require(type != 0xC0, "program change in the clip");
                    require(e.beat <= clip.lengthBeats + 1.0e-9, "event after the end");
                }
                require(balance == 0, "a note is left open at the end of the clip");
                // The live PNORDE still plays normally afterwards.
                double liveClock = 0.0;
                require(!ons(play(p, head, 3.5, liveClock)).empty(), "live PNORDE silent after a render");
            }
            // 2. Every lane runs: SEQ 3 steps against VELOCITY 5 steps -> the accent pattern
            //    only repeats every 15 notes (the polyrhythm is in the clip).
            {
                auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner; FakePlayHead head;
                p.setPlayHead(&head);
                p.prepareToPlay(sampleRate, blockSize);
                p.setPlayEnabled(true);
                p.setGlobalClockIndex(2);
                p.setLaneLength(0, 3);
                p.setLaneDivision(0, 1);                       // 1/16
                for (int i = 0; i < 3; ++i) p.setStepEnabled(i, true);
                p.setLaneLength(2, 5);
                p.setLaneDivision(2, 1);
                const int velocities[] { 20, 40, 60, 80, 100 };
                for (int i = 0; i < 5; ++i) p.setLaneValue(2, i, velocities[i]);
                for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) p.setLaneValue(3, i, 50);
                const auto on = noteOns(p.renderSequence(4, 0).events);
                require(on.size() == 64, "4 bars of 1/16 = 64 notes, got " + std::to_string(on.size()));
                std::set<int> distinct;
                for (size_t i = 0; i < on.size(); ++i)
                {
                    distinct.insert(on[i].data[2]);
                    if (i >= 5) require(on[i].data[2] == on[i - 5].data[2], "VELOCITY lane is not cycling on its own 5 steps");
                }
                require(distinct.size() == 5, "VELOCITY lane values missing from the render");
                // 3. Bars + beats in the host's time signature: 7/8, 2 bars + 3 beats = 8.5 quarters.
                p.setHostTimeSignatureForTest(7, 8);
                const auto odd = p.renderSequence(2, 3);
                require(std::abs(odd.lengthBeats - 8.5) < 1.0e-9 && odd.numerator == 7 && odd.denominator == 8, "7/8 length");
                require(noteOns(odd.events).size() == 34, "8.5 beats of 1/16 = 34 notes");
                p.setHostTimeSignatureForTest(4, 4);
                // 4. Speed: 64 bars stay quick (message thread, on a drag).
                const double t0 = juce::Time::getMillisecondCounterHiRes();
                const auto big = p.renderSequence(64, 0);
                const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
                require(noteOns(big.events).size() == 1024, "64 bars");
                require(ms < 4000.0, "64-bar render took " + std::to_string(ms) + " ms");
                std::cout << "  DRAG SEQUENCE: 64 bars rendered in " << juce::roundToInt(ms) << " ms\n";
            }
            // 5. The CHANNEL lane stays a PNORDE thing: live it moves notes to channel 5,
            //    in the clip every note stays on PNORDE's own channel.
            {
                auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner; FakePlayHead head;
                p.setPlayHead(&head);
                p.prepareToPlay(sampleRate, blockSize);
                p.setPlayEnabled(true);
                p.setGlobalClockIndex(2);
                p.setLaneLength(0, 4);
                p.setLaneDivision(0, 3);
                for (int i = 0; i < 4; ++i) p.setStepEnabled(i, true);
                for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) p.setLaneValue(3, i, 50);
                p.setMidiChannelLaneEnabled(true);
                for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) p.setLaneValue(PolyrhythmMIDIProcessor::channelLane, i, 5);
                double clock = 0.0;
                const auto live = ons(play(p, head, 3.5, clock));
                bool moved = false;
                for (const auto& e : live) moved |= e.channel == 5;
                require(moved, "test set-up: the CHANNEL lane did not move notes live");
                const auto rendered = noteOns(p.renderSequence(1, 0).events);
                require(!rendered.empty(), "CHANNEL test render silent");
                for (const auto& e : rendered)
                    require((e.data[0] & 0x0F) + 1 == p.getDefaultMidiChannel(), "CHANNEL lane leaked into the clip");
                require(p.hasMidiChannelLane(), "the live CHANNEL lane was switched off");
            }
            // 6. THIS SONG patterns: the copy plays them and leaves the live PNORDE's slots alone.
            {
                auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner; FakePlayHead head; setUp(p, head);
                PnordeStrum::UserSlot slot;
                slot.used = true; slot.family = PnordeStrum::guitar; slot.grid = PnordeStrum::g4;
                std::snprintf(slot.name, sizeof slot.name, "MIDDLE *");
                std::snprintf(slot.score, sizeof slot.score, "2:100:90 2:100:90 2:100:90 2:100:90");
                const int song = p.makeSongPattern(slot);
                require(PnordeStrum::isSong(song), "v0.9.9: no THIS SONG slot");
                p.setStrumStep(0, PnordeStrum::pack(song, -1));
                const auto on = noteOns(p.renderSequence(1, 0).events);
                require(!on.empty(), "THIS SONG render silent");
                for (const auto& e : on) require(e.data[1] == 64, "THIS SONG pattern not played in the render");
                require(PnordeStrum::songBank().get(song - PnordeStrum::songFirst).used, "the render's copy released the live THIS SONG pattern");
                const auto again = noteOns(p.renderSequence(1, 0).events);
                require(again.size() == on.size(), "second render differs");
                p.deleteSongPattern(song);
            }
            // 7. The length is saved with the project (default 4 bars), and clamped.
            {
                PolyrhythmMIDIProcessor a;
                require(a.getRenderBars() == 4 && a.getRenderBeats() == 0, "DRAG SEQUENCE default 4 bars");
                a.setRenderLength(12, 3);
                juce::MemoryBlock state;
                a.getStateInformation(state);
                PolyrhythmMIDIProcessor b;
                require(b.loadValidatedState(state.getData(), static_cast<int>(state.getSize())) && b.getRenderBars() == 12 && b.getRenderBeats() == 3,
                        "DRAG SEQUENCE length not saved");
                b.setRenderLength(9999, 99);
                require(b.getRenderBars() == PnordeSequenceRender::maxBars && b.getRenderBeats() == PnordeSequenceRender::maxBeats, "length clamped");
                b.setRenderLength(0, 0);
                require(b.getRenderBars() == 1, "an empty length becomes 1 bar");
            }
            // 8. The clip file: tempo, meter and exact length.
            {
                auto owner = std::make_unique<PolyrhythmMIDIProcessor>(); auto& p = *owner; FakePlayHead head; setUp(p, head);
                const auto clip = p.renderSequence(1, 1);
                const auto bytes = PnordeSequenceRender::writeFile(clip.events, clip.bpm, clip.lengthBeats, clip.numerator, clip.denominator, "t");
                require(bytes.size() > 30 && bytes[0] == 'M' && bytes[8] == 0 && bytes[9] == 0, "SMF format 0 header");
            }
        }
        std::cout << "PASS v0.9.9 DRAG SEQUENCE: the render matches live playback, lanes cycle on their own lengths, bars + beats in the host meter, "
                     "no CHANNEL lane / program changes, live PNORDE and its THIS SONG patterns untouched, length saved\n";
        std::cout << "PASS v0.9.3 STRUM MIDI: KEYS plain by default (strum opt-in), HUMAN feel, guitar SLIDES, scale catalogue; block unchanged, chords on their own clock (BAND), down/up strums, arp grid, FOLK bar-locked (and half-time), "
                     "KEYS THRU (plain, strummed, ratcheted, CC pass), chord monitor, note repeat (note + chord, 1/64 limit), "
                     "FREE polyrhythm, all patterns stop cleanly, save/load per Quick Program, v0.9.0 migration\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
