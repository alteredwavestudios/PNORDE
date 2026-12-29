// v0.25.1 FOLLOW: PNORDE plays with the DAW, by itself or while a key is held; all chords follow KEY + SCALE;
// the CHORD lane shows the moved chords; the new bottom row.
//   --only a ... (see main), --pictures <folder>
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <map>
#include <set>
using Editor = PolyrhythmMIDIEditor;
using P = PolyrhythmMIDIProcessor;
using T = PnordeTransport;
using K = PnordeKeysMove;

namespace
{
juce::MemoryBlock songOf(P& p) { juce::MemoryBlock m; p.writeSong(m); return m; }
std::unique_ptr<juce::XmlElement> xmlOf(const juce::MemoryBlock& m) { return juce::AudioProcessor::getXmlFromBinary(m.getData(), int(m.getSize())); }
juce::MemoryBlock blockOf(const juce::XmlElement& x) { juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(x, m); return m; }
bool open(P& p, const juce::MemoryBlock& m) { return p.loadValidatedState(m.getData(), int(m.getSize())); }

// An empty PNORDE that is easy to follow: 1/16 steps, all steps off, C3 (60), GATE 50, no chords.
void plain(P& p)
{
    for (int row = 0; row < 7; ++row)
    {
        p.clearLane(row); p.setLaneBegin(row, 0); p.setLaneLength(row, 16); p.setLaneStartStep(row, 0); p.setLaneRotation(row, 0);
        p.setLaneDirection(row, 0); p.setLaneDivision(row, 1); p.setLaneTiming(row, 0); p.setLaneSwing(row, 50);
    }
    for (int i = 0; i < P::maxSteps; ++i) { p.setStepEnabled(i, false); p.setLaneValue(1, i, 0); p.setLaneValue(2, i, 80); p.setLaneValue(3, i, 50); }
    p.setKey(0); p.setScale(0); p.setGlobalOctave(0); p.setChordLaneShown(false); p.setPlayEnabled(true);
}
void chord(P& p, int step, std::initializer_list<int> notes, bool follow)
{
    std::array<int, P::maxChordNotes> n {}; n.fill(-1); int c = 0; for (int v : notes) n[size_t(c++)] = v;
    p.markChordRecordedInCurrentKey(step); p.setChordNotes(step, n, c); p.setChordFollowScale(step, follow); p.setChordFollowOctave(step, false);
}

struct Note { double at, end; int key; };
// Time goes on here whether the DAW plays or not. Every note is noted in seconds.
struct Room
{
    P& p; FakePlayHead head; double bpm, rate = 48000.0; juce::int64 now = 0, song = 0; bool daw = false;
    struct Key { juce::int64 at; int note; bool down; }; std::vector<Key> keys;
    struct Heard { juce::int64 at; int kind, note, value; }; std::vector<Heard> heard;
    juce::MidiBuffer midi; juce::AudioBuffer<float> audio { 2, 8192 };
    explicit Room(P& processor, double tempo = 120.0) : p(processor), bpm(tempo)
    { p.setPlayHead(&head); p.prepareToPlay(rate, 8192); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); head.info.setBpm(bpm); }
    ~Room() { p.setPlayHead(nullptr); }
    double beats(juce::int64 s) const { return double(s) * bpm / 60.0 / rate; }
    juce::int64 samples(double beat) const { return juce::int64(std::llround(beat * 60.0 / bpm * rate)); }
    void key(double from, int note, double until) { keys.push_back({ samples(from), note, true }); keys.push_back({ samples(until), note, false }); }
    void block(int n)
    {
        for (const auto& k : keys) if (k.at >= now && k.at < now + n)
            midi.addEvent(k.down ? juce::MidiMessage::noteOn(1, k.note, juce::uint8(90)) : juce::MidiMessage::noteOff(1, k.note), int(k.at - now));
        head.info.setIsPlaying(daw); head.info.setPpqPosition(beats(song)); head.info.setBpm(bpm);
        audio.setSize(2, n, false, false, true); p.processBlock(audio, midi);
        for (const auto m : midi) { const auto msg = m.getMessage(); if (msg.isNoteOnOrOff()) heard.push_back({ now + m.samplePosition, msg.isNoteOn() ? 1 : 0, msg.getNoteNumber(), int(msg.getVelocity()) }); }
        midi.clear(); now += n; if (daw) song += n;
    }
    void run(double length, int size = 480) { const auto end = now + samples(length); while (now < end) block(int(juce::jmin(juce::int64(size), end - now))); }
    std::vector<Note> notes() const
    {
        std::vector<Note> out; std::map<int, size_t> down;
        for (const auto& e : heard)
            if (e.kind == 1) { CHECK(down.count(e.note) == 0, "key " << e.note << " is struck twice"); down[e.note] = out.size(); out.push_back({ beats(e.at), -1.0, e.note }); }
            else if (const auto it = down.find(e.note); it != down.end()) { out[it->second].end = beats(e.at); down.erase(it); }
        return out;
    }
    int hanging() const { int n = 0; for (const auto& x : notes()) n += x.end < 0.0; return n; }
    void clear() { heard.clear(); }
};
// Steps 0 to 15 play 40, 41, 42 ... so every note says which step it is. KEYS: the keys themselves are never heard (PLAY THE NOTES off, MOVE on
// would move them), so held keys are far away from these notes: 100 and up.
void counting(P& p) { plain(p); for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, true); p.setLaneValue(1, i, (i - 8) * 10); } p.setLaneLength(1, 16); }
std::vector<Note> own(const Room& r) { std::vector<Note> out; for (const auto& n : r.notes()) if (n.key < 100) out.push_back(n); return out; }
int stepOf(const Note& n) { return n.key - 40; }
}

// a: what makes it play
static void thePlayback()
{
    // the switches: tidy, saved only when used, an old song has none
    {
        P p; CHECK(p.getPlayback() == 0 && !p.playsAlsoAlone() && !p.playsWhileKeyIsDown(), "a new PNORDE plays with the DAW");
        CHECK(!xmlOf(songOf(p))->hasAttribute("PnordePlayback"), "not in a song that does not use it");
        for (int v = 1; v < 4; ++v)
        {
            p.setPlayback(v); const auto song = songOf(p); CHECK(xmlOf(song)->getIntAttribute("PnordePlayback") == v, "saved");
            P q; CHECK(open(q, song) && q.getPlayback() == v, "and back: " << q.getPlayback()); q.setPlayback(0); CHECK(!xmlOf(songOf(q))->hasAttribute("PnordePlayback"), "gone again");
            // the four programs share it
            q.setPlayback(v); q.selectProgram(2); CHECK(q.getPlayback() == v, "the same for all programs"); q.selectProgram(0); CHECK(q.getPlayback() == v, "and back");
        }
        p.setPlayback(77); CHECK(p.getPlayback() == (77 & 3), "tidy");
        auto x = xmlOf(songOf(p)); for (const char* odd : { "17", "255", "-1", "x", "" }) { x->setAttribute("PnordePlayback", odd); P q; if (open(q, blockOf(*x))) CHECK(q.getPlayback() >= 0 && q.getPlayback() <= 3, "odd number " << odd << ": " << q.getPlayback()); }
    }
    // WITH DAW ONLY: nothing without the DAW, whatever is pressed
    for (int size : { 480, 64, 4096 })
    {
        P p; counting(p); Room r(p); r.run(2.0, size); CHECK(r.notes().empty() && !p.isHostPlaying(), "silent"); CHECK(p.isPlayPressed(), "PLAY is on"); p.pressPlay(); CHECK(!p.getPlayEnabled() && !p.isPlayPressed(), "off"); p.pressPlay(); r.run(2.0, size);
        CHECK(r.notes().empty(), "still silent"); r.daw = true; r.run(4.0, size); CHECK(own(r).size() == 16, "with the DAW: " << own(r).size());
    }
    // by itself: silent at first, then exactly as with the DAW
    for (int size : { 480, 64, 4096, 77 }) for (double tempo : { 120.0, 93.0 })
    {
        P p; counting(p); p.setPlayback(T::alsoAlone); Room r(p, tempo); r.run(2.0, size); CHECK(r.notes().empty() && !p.isPlayPressed(), "nothing starts by itself");
        p.pressPlay(); CHECK(p.isPlayPressed(), "it plays"); const double from = r.beats(r.now); r.run(4.0, size); const auto n = own(r); CHECK((n.size() == 16 || n.size() == 17) && p.isHostPlaying(), "16 steps: " << n.size());
        for (size_t i = 0; i < 16 && i < n.size(); ++i) CHECK(stepOf(n[i]) == int(i) && std::abs(n[i].at - from - double(i) * 0.25) < 2.0e-4, "step " << i << " at " << n[i].at - from << ", note " << n[i].key);
        // pause: it stays where it is, also with STOP: RESET. Then on from there
        r.clear(); r.run(1.5, size); p.pressPlay(); CHECK(!p.isPlayPressed() && p.getPlayEnabled(), "a pause, and the DAW can still start it"); r.run(1.0, size); CHECK(r.hanging() == 0 && !p.isHostPlaying(), "nothing hangs"); const auto before = own(r); r.clear();
        p.pressPlay(); r.run(1.0, size); const auto after = own(r); CHECK(!before.empty() && !after.empty() && stepOf(after[0]) == (stepOf(before.back()) + 1) % 16, "goes on: " << stepOf(before.back()) << " then " << (after.empty() ? -1 : stepOf(after[0])));
        // RESET
        p.requestSequenceReset(); r.clear(); r.run(0.9, size); const auto top = own(r); CHECK(!top.empty() && stepOf(top[0]) == 0, "RESET");
    }
    // the DAW takes over, from the top (STOP: RESET) or from there (STAY), and when it stops, all is quiet
    for (bool reset : { true, false }) for (bool running : { true, false })
    {
        P p; counting(p); p.setPlayback(T::alsoAlone); p.setResetOnStop(reset); Room r(p); p.pressPlay(); r.run(1.6); if (!running) { p.pressPlay(); r.run(0.5); } const int last = stepOf(own(r).back()); r.clear();
        r.daw = true; r.run(2.0); auto n = own(r); CHECK(n.size() >= 7 && stepOf(n[0]) == (reset ? 0 : last + 1), "the DAW takes over: " << stepOf(n[0]) << " after " << last); CHECK(r.hanging() <= 1, "nothing hangs");
        r.daw = false; r.run(2.0); CHECK(r.hanging() == 0, "nothing hangs"); r.clear(); r.run(2.0); CHECK(r.notes().empty() && !p.isPlayPressed() && !p.isHostPlaying(), "quiet when the DAW stops");
        p.pressPlay(); r.run(1.0); CHECK(!own(r).empty() && (!reset || stepOf(own(r)[0]) == 0), "and by itself again");
    }
    // switched back while it plays, another song opened by the DAW, another rate: it stops
    {
        P p; counting(p); p.setPlayback(T::alsoAlone); Room r(p); p.pressPlay(); r.run(1.0); p.setPlayback(0); r.run(0.5); CHECK(!p.isHostPlaying() && r.hanging() == 0, "WITH DAW ONLY again"); p.setPlayback(T::alsoAlone); r.clear(); r.run(1.0); CHECK(r.notes().empty(), "silent");
        const auto song = songOf(p); p.pressPlay(); r.run(1.0); CHECK(!own(r).empty(), "plays"); p.setStateInformation(song.getData(), int(song.getSize())); r.run(0.5); r.clear(); r.run(1.0); CHECK(r.notes().empty() && !p.isPlayPressed(), "a song that opens is silent");
        // UNDO and another program while it plays: it goes on
        p.pressPlay(); r.run(1.0); CHECK(open(p, songOf(p)), "undo"); r.clear(); r.run(1.0); CHECK(!own(r).empty() && p.isPlayPressed(), "it goes on after UNDO"); p.selectProgram(1); counting(p); r.run(1.0); CHECK(p.isHostPlaying(), "and with another program");
    }
    // the host parameter PLAY, moved by a knob: like a click. A song that is loaded is no click
    {
        P p; counting(p); p.setPlayback(T::alsoAlone); Room r(p); r.run(0.5); p.setPlayEnabled(false); const auto off = songOf(p); r.run(0.5); p.setPlayEnabled(true); const auto on = songOf(p); r.run(1.0); CHECK(!own(r).empty() && p.isPlayPressed(), "the knob starts it");
        p.setPlayEnabled(false); r.run(0.5); CHECK(r.hanging() == 0 && !p.isPlayPressed(), "and stops it"); p.setStateInformation(off.getData(), int(off.getSize())); r.run(0.5); r.clear(); p.setStateInformation(on.getData(), int(on.getSize())); r.run(1.0); CHECK(r.notes().empty(), "a loaded song does not start");
    }
    // HOLD A KEY, by itself: the key starts it, right on the sample; letting go ends it
    for (bool reset : { true, false }) for (int size : { 480, 64, 4096 })
    {
        P p; counting(p); p.setPlayback(T::alsoAlone | T::whileKeyIsDown); p.setResetOnStop(reset); Room r(p); r.key(1.013, 110, 2.501); r.key(4.007, 111, 5.0); r.run(0.5, size); CHECK(p.isWaitingForHeldKey(), "it waits for a key"); r.run(5.5, size);
        const auto n = own(r); CHECK(n.size() == 6 + (reset ? 4 : 4), "notes: " << n.size()); if (n.size() < 7) continue;
        for (size_t i = 0; i < 6; ++i) CHECK(stepOf(n[i]) == int(i) && std::abs(n[i].at - 1.013 - double(i) * 0.25) < 2.0e-4, "first key, step " << i << " at " << n[i].at);
        CHECK(std::abs(n[5].end - 2.388) < 0.01, "its own end " << n[5].end); if (reset) CHECK(stepOf(n[6]) == 0 && std::abs(n[6].at - 4.007) < 2.0e-4, "from the top: " << stepOf(n[6]) << " at " << n[6].at); else CHECK(stepOf(n[6]) == 6, "from there: " << stepOf(n[6]));
        CHECK(r.hanging() == 0 && p.isWaitingForHeldKey(), "quiet again");
        // a long note ends with the key
        P q; plain(q); q.setStepEnabled(0, true); q.setLaneValue(3, 0, 100); q.setLaneDivision(0, 5); q.setPlayback(3); Room s(q); s.key(1.0, 110, 1.7); s.run(4.0, size); const auto one = own(s); CHECK(one.size() == 1 && std::abs(one[0].end - 1.7) < 2.0e-4, "ends with the key: " << (one.empty() ? -1.0 : one[0].end));
    }
    // two keys: until the last one is up. A change of keys with no gap goes on
    {
        P p; counting(p); p.setPlayback(3); Room r(p); r.key(1.0, 110, 2.1); r.key(2.0, 111, 3.1); r.key(3.1, 112, 4.1); r.run(6.0); const auto n = own(r); CHECK(n.size() == 13, "13 notes: " << n.size()); for (size_t i = 0; i < n.size(); ++i) CHECK(stepOf(n[i]) == int(i), "without a break");
    }
    // PLAY off: a key does nothing
    { P p; counting(p); p.setPlayback(3); p.setPlayEnabled(false); Room r(p); r.key(1.0, 110, 2.0); r.run(3.0); CHECK(own(r).empty() && !p.isHostPlaying(), "PLAY is off"); }
    // HOLD A KEY with the DAW: silent until a key comes, and then on the grid of the song. Without the DAW a key does nothing
    for (double press : { 2.0, 2.04, 1.95, 2.12, 1.89, 3.3 }) for (int size : { 480, 64, 4096 })
    {
        P p; counting(p); p.setPlayback(T::whileKeyIsDown); Room r(p); r.key(0.5, 110, 0.9); r.run(1.0, size); CHECK(own(r).empty(), "the DAW stands still"); r.now = 0; r.keys.clear(); r.clear();
        r.daw = true; r.key(press, 110, 6.0); r.run(8.0, size); const auto n = own(r); CHECK(n.size() >= 10 && r.hanging() == 0, "it plays: " << n.size()); if (n.size() < 10) continue;
        const double line = std::round(press / 0.25) * 0.25; CHECK(stepOf(n[0]) == 0 && std::abs(n[0].at - press) < 2.0e-4, "the first note comes at once: " << n[0].at);
        for (size_t i = 2; i < n.size(); ++i) CHECK(std::abs(n[i].at - line - double(i) * 0.25) < 3.0e-4 && stepOf(n[i]) == int(i) % 16, "key at " << press << ", blocks " << size << ": step " << i << " at " << n[i].at);
        CHECK(n.back().at < 6.0 && n.back().end <= 6.0001, "and ends with the key");
    }
    // the DAW stops while a key is down: quiet, until a key is pressed again
    {
        P p; counting(p); p.setPlayback(3); Room r(p); r.daw = true; r.key(0.5, 110, 6.0); r.key(4.0, 111, 5.0); r.run(2.0); r.daw = false; r.run(1.0); r.clear(); r.run(0.9); CHECK(own(r).empty(), "the stop counts"); r.run(1.0); CHECK(!own(r).empty(), "a new key starts it");
    }
    // together with KEYS: MOVE: the key also says the key
    for (int playback : { 2, 3 })
    {
        P p; counting(p); p.setPlayback(playback); K::Settings s; s.on = true; s.newKey = K::startsAgain; s.letGo = K::keepsPlaying; p.setKeysMove(s); Room r(p); r.daw = playback == 2; r.key(1.0, 62, 1.9); r.key(3.0, 65, 3.9); r.run(5.0); const auto n = r.notes();
        CHECK(n.size() == 8, "4 and 4: " << n.size()); for (size_t i = 0; i < n.size(); ++i) CHECK((n[i].key - 40 - int(i % 4) + 24) % 12 == (i < 4 ? 2 : 5), "note " << i << ": " << n[i].key); CHECK(r.hanging() == 0, "nothing hangs");
        CHECK(p.getMovingKey() >= -1, "a key");
    }
    // a clip that is dragged out ignores all of it
    for (int v = 0; v < 4; ++v) { P p; counting(p); p.setPlayback(v); const auto clip = p.renderSequence(1, 0); int on = 0; for (const auto& e : clip.events) on += (e.data[0] & 0xf0) == 0x90 && e.data[2] > 0; CHECK(on == 16, "the clip has all notes: " << on); }
    // MUTATE and a manual tempo, by itself
    {
        P p; counting(p); p.setPlayback(1); p.setManualTempoEnabled(true); p.setManualTempoBpm(60.0f); Room r(p); p.pressPlay(); r.run(4.0); CHECK(own(r).size() == 8, "half as fast: " << own(r).size());
    }
}

// b: chords go along with KEY and SCALE
namespace
{
std::vector<int> soundOf(P& p, int step) { std::vector<int> v; for (int i = 0; i < p.getChordNoteCount(step); ++i) v.push_back(juce::roundToInt(p.chordExact(step, p.getChordNote(step, i)))); return v; }
std::string words(const std::vector<int>& v) { std::string t; for (int n : v) t += std::to_string(n) + " "; return t; }
using V = std::vector<int>;
constexpr int chromatic = 0, majorScale = 1, minorScale = 2;
}
static void theChords()
{
    namespace F = PnordeChordFollow;
    // the maths: a note of the scale is the same step of the new one, there and back, for all pairs of scales with as many notes
    for (int a = 0; a < PnordeScales::count; ++a) for (int b = 0; b < PnordeScales::count; ++b)
    {
        const int from = F::fromOf(a), to = F::fromOf(b); const auto now = F::notesOfScale(b); if (from == F::everyNote) continue;
        for (int n = 0; n < 12; ++n)
        {
            const double there = F::exact(60 + n, 0, from, 0, b); CHECK(there >= 59.0 && there <= 72.0 + 0.01, "scale " << a << " to " << b << ", note " << n << ": " << there);
            if (now.count == 0) { CHECK(there == 60 + n, "every note is allowed"); continue; }
            const double above = there - 60.0; bool inside = std::abs(above - 12.0) < 1.0e-6; for (int d = 0; d < now.count; ++d) inside = inside || std::abs(now.at[size_t(d)] - above) < 1.0e-6; CHECK(inside, "it is in the scale: " << a << " to " << b << ", note " << n << ": " << there);
            if (((from >> n) & 1) && F::howMany(from) == now.count && F::howMany(to) == F::howMany(from) && !now.tuned) CHECK(juce::roundToInt(F::exact(juce::roundToInt(there), 0, to, 0, a)) == 60 + n || F::notesOfScale(a).tuned, "there and back: " << a << " " << b << " note " << n);
            // two steps never change places
            if (n > 0 && ((from >> n) & 1)) CHECK(there >= F::exact(60, 0, from, 0, b), "in order");
        }
    }
    // major and minor, with a key: what musicians expect
    struct Case { V written; int key, scale; V want; };
    for (const auto& c : std::vector<Case> { { { 60, 64, 67 }, 0, minorScale, { 60, 63, 67 } }, { { 60, 64, 67 }, 2, majorScale, { 62, 66, 69 } }, { { 60, 64, 67, 71 }, 9, minorScale, { 69, 72, 76, 79 } }, { { 57, 60, 64 }, 0, minorScale, { 56, 60, 63 } }, { { 62, 65, 69, 72 }, 0, minorScale, { 62, 65, 68, 72 } } })
    {
        P p; plain(p); p.setScale(majorScale); chord(p, 0, { 60 }, false); std::array<int, P::maxChordNotes> n {}; n.fill(-1); for (size_t i = 0; i < c.written.size(); ++i) n[i] = c.written[i]; p.setChordNotes(0, n, int(c.written.size())); p.setChordMatch(true);
        p.beforeScaleTurns(); p.setKey(c.key); p.setScale(c.scale); CHECK(soundOf(p, 0) == c.want, words(c.written) << "is " << words(soundOf(p, 0)) << "not " << words(c.want)); p.setKey(0); p.setScale(majorScale); CHECK(soundOf(p, 0) == c.written, "and back");
    }
    // from minor to major: until now Cm became Csus2
    { P p; plain(p); p.setScale(minorScale); chord(p, 0, { 60, 63, 67, 70 }, true); p.beforeScaleTurns(); p.setScale(majorScale); CHECK((soundOf(p, 0) == V { 60, 64, 67, 71 }), "Cm7 is Cmaj7: " << words(soundOf(p, 0))); }
    // borrowed chords go to their letters
    { P p; plain(p); p.setScale(majorScale); chord(p, 0, { 58, 62, 65, 68 }, false); chord(p, 1, { 62, 66, 69 }, false); chord(p, 2, { 63, 67, 70 }, false); for (int s : { 3, 4, 5, 6 }) chord(p, s, { 60, 64, 67, 71 }, false); p.setChordMatch(true);
      CHECK((soundOf(p, 0) == V { 59, 62, 65, 69 }) && (soundOf(p, 1) == V { 62, 65, 69 }) && (soundOf(p, 2) == V { 64, 67, 71 }), "Bb7, D, Eb in C major: " << words(soundOf(p, 0)) << "| " << words(soundOf(p, 1)) << "| " << words(soundOf(p, 2))); }
    // CHROMATIC: only the key
    { P p; plain(p); chord(p, 0, { 60, 63, 66 }, false); p.setChordMatch(true); p.setKey(5); CHECK((soundOf(p, 0) == V { 65, 68, 71 }), "in F: " << words(soundOf(p, 0))); }
    // written in minor, the dial says minor, then MATCH KEY, then major. And: the dial was turned before MATCH KEY: the chords themselves know
    for (bool before : { false, true })
    {
        P p; plain(p); p.setScale(minorScale); chord(p, 0, { 60, 63, 67 }, false); chord(p, 1, { 56, 60, 63 }, false); chord(p, 2, { 58, 62, 65 }, false); if (before) p.setScale(majorScale); p.setChordMatch(true); if (!before) { p.beforeScaleTurns(); p.setScale(majorScale); }
        CHECK((soundOf(p, 0) == V { 60, 64, 67 }) && (soundOf(p, 1) == V { 57, 60, 64 }) && (soundOf(p, 2) == V { 59, 62, 65 }), "minor to major: " << words(soundOf(p, 0)) << words(soundOf(p, 1)) << words(soundOf(p, 2)));
    }
    // the switch: every chord's own setting is kept, an exception stays as it is, off = everything as before
    {
        P p; plain(p); p.setScale(majorScale); chord(p, 0, { 60, 64, 67 }, false); chord(p, 1, { 65, 69, 72 }, true); chord(p, 2, { 67, 71, 74 }, false); p.setChordMatch(true); p.setChordFollowScale(2, false); CHECK(p.isChordException(2) && p.getChordOwnFollow(1) && !p.getChordOwnFollow(0) && !p.getChordOwnFollow(2), "their own settings");
        p.setKey(2); CHECK(soundOf(p, 0)[0] == 62 && soundOf(p, 1)[0] == 67 && soundOf(p, 2)[0] == 67, "two go along, one stays"); const auto song = songOf(p); P q; CHECK(open(q, song) && q.getChordMatch() && q.isChordException(2) && soundOf(q, 0) == soundOf(p, 0) && soundOf(q, 1) == soundOf(p, 1) && soundOf(q, 2) == soundOf(p, 2), "saved");
        CHECK(xmlOf(song)->getStringAttribute("PnordeChordOptions").startsWith("0,2,0"), "an older PNORDE finds every chord's own setting: " << xmlOf(song)->getStringAttribute("PnordeChordOptions").substring(0, 9)); { const auto second = songOf(q); P again; CHECK(open(again, second), "opens again"); const auto a = xmlOf(second), b = xmlOf(songOf(again)); for (int i = 0; i < a->getNumAttributes(); ++i) { const auto name = a->getAttributeName(i); if (!name.startsWith("PnordeProgramSlot")) CHECK(b->getStringAttribute(name) == a->getAttributeValue(i), "the same again: " << name); } CHECK(a->getNumAttributes() == b->getNumAttributes(), "as many"); }
        p.setChordMatch(false); CHECK(soundOf(p, 0)[0] == 60 && soundOf(p, 1)[0] == 67 && soundOf(p, 2)[0] == 67, "off: by their own settings"); p.setKey(0); CHECK((soundOf(p, 1) == V { 65, 69, 72 }), "as written");
        // copies
        p.setChordMatch(true); p.copyChordStep(2, 5); CHECK(p.isChordException(5), "a copy of an exception"); const auto clip = p.copyChordLane(); P r; plain(r); CHECK(r.pasteChordLane(clip) && r.isChordException(2) && r.getChordOwnFollow(1), "the whole lane"); p.setChordLaneLength(4); p.duplicateChordLanePattern(); CHECK(p.isChordException(6) && p.getChordOwnFollow(5) && !p.getChordOwnFollow(4), "doubled");
        // a new chord while the switch is on
        p.setScale(minorScale); chord(p, 9, { 60, 63, 67 }, true); CHECK((soundOf(p, 9) == V { 60, 63, 67 }), "it is what you played"); p.beforeScaleTurns(); p.setScale(majorScale); CHECK((soundOf(p, 9) == V { 60, 64, 67 }), "and goes along: " << words(soundOf(p, 9)));
    }
    // a song from before v0.25.1: a chord that goes along plays by the old rule, to the note, in every scale and key. Also after SCALE was turned away and back
    {
        P p; plain(p); juce::Random dice(4); for (int s = 0; s < 12; ++s) { std::array<int, P::maxChordNotes> n {}; n.fill(-1); const int count = 2 + dice.nextInt(4); int low = 45 + dice.nextInt(12); for (int i = 0; i < count; ++i) { n[size_t(i)] = low; low += 1 + dice.nextInt(6); } p.markChordRecordedInCurrentKey(s); p.setChordNotes(s, n, count); p.setChordFollowScale(s, s % 3 != 0); p.setChordSemitones(s, dice.nextInt(5) - 2); }
        auto x = xmlOf(songOf(p)); for (const char* name : { "PnordeChordFrom", "PnordeChordMatchFrom", "PnordeChordMatch", "PnordeChordExceptions" }) x->removeAttribute(name); P q; CHECK(open(q, blockOf(*x)), "opens"); CHECK(!xmlOf(songOf(q))->hasAttribute("PnordeChordFrom"), "and nothing new is saved in it"); int wrong = 0;
        const auto oldRule = [&](int s, int v) { return PnordeChordTransform::pitchExact(q.getChordNote(s, v), q.getChordSemitones(s), 0, false, 0, s % 3 != 0, q.getChordRecordedKey(s), q.getKey(), q.getScale()); };
        for (int scale = 0; scale < PnordeScales::count; ++scale) { q.setScale(scale); for (int key : { 0, 5, 11 }) { q.setKey(key); for (int s = 0; s < 12; ++s) for (int v = 0; v < q.getChordNoteCount(s); ++v) wrong += std::abs(q.chordExact(s, q.getChordNote(s, v)) - oldRule(s, v)) > 1.0e-9; } } CHECK(wrong == 0, wrong << " notes of an old song are different");
        for (int scale = 0; scale < PnordeScales::count; ++scale) { P r; open(r, blockOf(*x)); r.setKey(7); r.setScale(scale); std::vector<V> was; for (int s = 0; s < 12; ++s) was.push_back(soundOf(r, s)); r.beforeScaleTurns(); r.setScale(scale == minorScale ? majorScale : minorScale); r.beforeScaleTurns(); r.setScale(scale); for (int s = 0; s < 12; ++s) CHECK(soundOf(r, s) == was[size_t(s)], "scale " << scale << ", chord " << s << ": back again is not the same: " << words(was[size_t(s)]) << "| " << words(soundOf(r, s))); }
    }
    // odd numbers in a song do no harm
    { P p; plain(p); p.setScale(majorScale); chord(p, 0, { 60, 64, 67 }, true); p.setChordMatch(true); auto x = xmlOf(songOf(p)); for (const char* name : { "PnordeChordFrom", "PnordeChordMatchFrom", "PnordeChordExceptions", "PnordeChordMatch" }) for (const char* odd : { "", "x", "7", "-5,3", "99999" }) { auto y = std::make_unique<juce::XmlElement>(*x); y->setAttribute(name, odd); P q; if (open(q, blockOf(*y))) CHECK(q.getChordNoteCount(0) == 3 && soundOf(q, 0).size() == 3, name << " = " << odd); } }
    // the engine plays exactly this, and the clip too
    {
        P p; plain(p); p.setScale(majorScale); p.setChordLaneShown(true); p.setChordPriority(true); p.setChordLaneLength(2); p.setChordLaneDivision(5); chord(p, 0, { 60, 64, 67 }, false); chord(p, 1, { 65, 69, 72 }, false); p.setStepEnabled(0, true); p.setChordMatch(true); p.beforeScaleTurns(); p.setKey(2); p.setScale(minorScale); Room r(p); r.daw = true; r.run(8.0); std::set<int> heard; for (const auto& n : r.notes()) heard.insert(n.key);
        CHECK((heard == std::set<int> { 62, 65, 69, 67, 70, 74 }), "Dm and Gm: " << words(V(heard.begin(), heard.end())));
    }
}

// n: the names in the lane, always what you hear
static void theNames()
{
    Rig r; auto& p = r.p; auto& e = *r.editor; plain(p); p.setScale(majorScale); p.setChordLaneShown(true); const auto name = [&](int s) { return e.chordLabelForStep(s); }; const auto shown = [&](int s) { return e.shownChordLabel(s); };
    PnordeNumerals::on() = false;
    chord(p, 0, { 60, 64, 67 }, false); CHECK(name(0) == "C", "C: " << name(0)); p.setKey(2); CHECK(name(0) == "C", "it does not go along, so the name stays: " << name(0));
    // a chord that was built, and does not go along: until now its name changed with KEY, its sound did not
    p.setKey(0); PnordeChordBuilderState::Recipe recipe; recipe.quality = 0; recipe.root = 0; p.setChordBuilderRecipe(0, PnordeChordBuilderState::encode(recipe)); CHECK(name(0) == "C", "built: " << name(0)); p.setKey(2); CHECK(name(0) == "C", "the name says what you hear: " << name(0)); p.setKey(0);
    p.setChordSemitones(0, 2); CHECK(name(0) == "D", "two semitones up: " << name(0)); p.setChordSemitones(0, 0);
    // MATCH KEY: with KEY, and with the kind of the scale
    p.setChordMatch(true); p.setKey(2); CHECK(name(0) == "D", "D: " << name(0)); p.beforeScaleTurns(); p.setScale(minorScale); CHECK(name(0) == "Dm", "Dm: " << name(0)); p.setKey(0); CHECK(name(0) == "Cm", "Cm: " << name(0)); p.setScale(majorScale); CHECK(name(0) == "C", "C again: " << name(0)); p.setChordMatch(false);
    // the same with the setting of one chord, by the dial in the window
    p.setChordFollowScale(0, true); e.scaleDial.onChange(minorScale); CHECK(name(0) == "Cm", "the dial: " << name(0)); e.scaleDial.onChange(majorScale); CHECK(name(0) == "C", "and back: " << name(0));
    // every chord of every song: the name fits the notes, for hundreds of settings
    juce::Random dice(77); const int qualities = PnordeChordBuilder::qualityCount(); int asked = 0, known = 0;
    for (int round = 0; round < 1500; ++round)
    {
        recipe = {}; recipe.quality = dice.nextInt(qualities); recipe.root = dice.nextInt(12); const auto made = PnordeChordExtensions::generate(recipe.quality, recipe.root, 0, 0); if (!made.valid) continue;
        std::array<int, P::maxChordNotes> n {}; n.fill(-1); for (int i = 0; i < made.count; ++i) n[size_t(i)] = made.notes[size_t(i)]; const int key = dice.nextInt(12); p.setChordMatch(false); p.setKey(key); p.setScale(1 + dice.nextInt(12)); p.markChordRecordedInCurrentKey(1); p.setChordNotes(1, n, made.count); p.setChordFollowScale(1, false); p.setChordBuilderRecipe(1, PnordeChordBuilderState::encode(recipe));
        p.setKey(dice.nextInt(12)); CHECK(name(1) == PnordeSpelling::respell(made.symbol, e.laneNames()), "it stays: " << made.symbol << " and " << name(1)); p.setChordMatch(true); p.beforeScaleTurns(); p.setScale(1 + dice.nextInt(12)); size_t used = 0; const int root = PnordeSpelling::read(name(1), 0, used); int set = 0; for (int v : soundOf(p, 1)) set |= 1 << PnordeSpelling::pc(v); ++asked;
        if (root >= 0) { ++known; CHECK((set >> root) & 1, made.symbol << " is called " << name(1) << ", but its root does not sound"); if (name(1).size() == used) CHECK((set >> ((root + 4) % 12)) & 1, name(1) << " has a major third: " << words(soundOf(p, 1))); if (name(1).substr(used) == "m") CHECK((set >> ((root + 3) % 12)) & 1, name(1) << " has a minor third"); }
    }
    std::cout << "   " << known << " of " << asked << " moved chords have a name\n";
    // KEYS: MOVE THE SEQUENCE: the cells say what you hear while a key counts
    p.setChordMatch(false); p.setKey(0); p.setScale(majorScale); chord(p, 0, { 60, 64, 67 }, false); chord(p, 1, { 57, 60, 64 }, false); chord(p, 2, { 67, 71, 74 }, false);
    for (int letGo : { int(K::stops), int(K::keepsPlaying) }) for (bool stay : { false, true })
    {
        K::Settings s; s.on = true; s.newKey = K::goesOn; s.letGo = decltype(s.letGo)(letGo); s.notes = decltype(s.notes)(stay ? int(K::inMyScale) : 0); p.setKeysMove(s); Room room(p); room.daw = true; room.key(1.0, 62, 2.0); room.run(0.9); CHECK(shown(0) == (letGo == K::stops ? "C" : "C") && !e.restoreShown(), "as written: " << shown(0)); room.run(0.5);
        CHECK(shown(0) == (stay ? "Dm" : "D") && shown(1) == (stay ? "B\xc2\xb0" : "Bm") && shown(2) == (stay ? "Am" : "A"), "D is down, " << (stay ? "in my scale: " : "same shape: ") << shown(0) << " " << shown(1) << " " << shown(2)); CHECK(name(0) == "C", "what is written stays: " << name(0)); CHECK(e.laneKeyWords() == (stay ? "C" : "D"), "the key: " << e.laneKeyWords());
        PnordeNumerals::on() = true; CHECK(shown(0) == (stay ? "ii" : "I") && shown(1) == (stay ? "vii\xc2\xb0" : "vi"), "numerals: " << shown(0) << " " << shown(1)); PnordeNumerals::on() = false;
        std::set<int> sounds; room.clear(); const auto notes = p.getChordNoteCount(0); (void) notes; room.run(1.0); // the key is up again
        if (letGo == K::stops) { CHECK(shown(0) == "C" && !e.restoreShown(), "let go: as written: " << shown(0)); }
        else
        {
            CHECK(shown(0) == (stay ? "Dm" : "D") && e.restoreShown(), "it keeps playing, and so do the names: " << shown(0)); const auto box = e.chordRestoreBox(); CHECK(!box.intersects(e.chordMatchBox()) && !box.intersects(e.chordLengthBox()) && !box.intersects(e.muteButton(e.lanes + 1)) && !e.chordMatchBox().intersects(e.muteButton(e.lanes + 1)), "its place");
            CHECK(e.clickChordSwitch(box.getCentre()), "a click"); CHECK(shown(0) == "C" && !e.restoreShown(), "RESTORE: " << shown(0)); room.run(0.5); CHECK(shown(0) == "C" && p.getMovingKey() < 0, "and it stays that way");
        }
        room.daw = false; room.run(0.5);
    }
    p.setKeysMove({});
    // MATCH KEY in the header: a click, its menu, UNDO, its help
    const auto box = e.chordMatchBox(); CHECK(box.getWidth() < e.chordLengthBox().getWidth() && box.getHeight() < e.chordLengthBox().getHeight() && !box.intersects(e.muteButton(e.lanes + 1)) && !box.intersects(e.chordLengthBox()), "its place"); CHECK(e.chordSwitchHelp(box.getCentre()).contains("MATCH KEY"), "help"); CHECK(!p.getChordMatch() && e.clickChordSwitch(box.getCentre()) && p.getChordMatch(), "on"); e.undoEdit(); CHECK(!p.getChordMatch(), "UNDO"); e.redoEdit(); CHECK(p.getChordMatch(), "REDO");
    CHECK(!e.clickChordSwitch(e.chordLengthBox().getCentre()), "the length is another button");
}

// e: KEYS: MOVE, THE CHORDS: STAY. Only the melody goes to your key. For all three ways to play chords, and the bass line
static void theChordsStay()
{
    for (int mode : { 0, 1, 2 }) for (bool stay : { false, true }) for (int letGo : { int(K::keepsPlaying), int(K::stops) })
    {
        P p; plain(p); p.setScale(majorScale); p.setChordLaneShown(true); p.setChordPlayMode(mode == 1 ? 1 : 0); p.setChordPriority(true); p.setChordLaneLength(1); p.setChordLaneDivision(5); chord(p, 0, { 48, 52, 55 }, false); p.setStrumShown(mode == 2); if (mode == 2) p.setStrumStep(0, PnordeStrum::pack(9, 0));
        for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, true); p.setLaneValue(1, i, 100); }                   // the melody: far above the chord
        K::Settings s; s.on = true; s.newKey = K::goesOn; s.letGo = decltype(s.letGo)(letGo); s.chords = stay ? K::stayAsWritten : K::moveToo; p.setKeysMove(s);
        std::set<int> low, high; Room r(p); r.daw = true; r.key(0.02, 65, 7.0); r.run(8.0); int late = 0; for (const auto& n : r.notes()) { if (n.at < 0.3 && n.end >= 0.0 && n.end < 0.3) continue; (n.key < 62 ? low : high).insert(n.key); late += n.at > 7.05; }
        const juce::String what = "mode " + juce::String(mode) + (stay ? ", stay" : ", move") + (letGo == K::stops ? ", stops" : ""); std::set<int> chordNow; for (int n : low) chordNow.insert(n % 12);
        CHECK((chordNow == (stay ? std::set<int> { 0, 4, 7 } : std::set<int> { 5, 9, 0 })) || low.empty(), what << ": the chord: " << words(V(low.begin(), low.end()))); if (mode != 1) CHECK(!low.empty(), what << ": chords sound"); if (mode == 1) { CHECK(!low.empty(), what << ": chords sound"); CHECK(high == std::set<int> { 62 }, what << ": the melody: " << words(V(high.begin(), high.end()))); }
        if (letGo == K::stops) CHECK(late == 0, what << ": let go is silent for everything: " << late); r.daw = false; r.run(0.5); CHECK(r.hanging() == 0, what << ": nothing hangs, " << r.hanging());
    }
    // the maths: who is moved
    { K::Map m = K::Map::of(65, 0, 0xfff, false, 12); m.chordsStay = true; for (int who : { 0, 1, 2, int(PnordeSharedKeys::bassLane) }) CHECK(m.of(who, 50) == 50, "stays: " << who); CHECK(m.of(PnordeSharedKeys::line, 50) == 55, "the melody"); K::Map n = m; n.chordsStay = false; CHECK(!m.same(n) && n.of(0, 50) == 55, "the usual way"); }
    // the switch turned while a long chord sounds: it goes along at once, and nothing hangs
    {
        P p; plain(p); p.setChordLaneShown(true); p.setChordPlayMode(1); p.setChordLaneLength(1); p.setChordLaneDivision(8); chord(p, 0, { 48, 52, 55 }, false); K::Settings s; s.on = true; p.setKeysMove(s); Room r(p); r.daw = true; r.key(0.02, 65, 0.5); r.run(1.0); const auto sounding = [&] { V v; for (const auto& n : r.notes()) if (n.end < 0.0) v.push_back(n.key); std::sort(v.begin(), v.end()); return v; };
        CHECK((sounding() == V { 53, 57, 60 }), "in F: " << words(sounding())); s.chords = K::stayAsWritten; p.setKeysMove(s); r.run(0.6); CHECK((sounding() == V { 48, 52, 55 }), "STAY: back as written: " << words(sounding())); s.chords = K::moveToo; p.setKeysMove(s); r.run(0.6); CHECK((sounding() == V { 53, 57, 60 }), "and along again: " << words(sounding())); r.daw = false; r.run(0.5); CHECK(r.hanging() == 0, "nothing hangs");
    }
    // saved, for all answers. v0.25.0 reads the first four as it always did
    for (int bits = 0; bits <= K::highest; ++bits) { P p; p.setKeysMove(K::Settings::from(bits)); const auto song = songOf(p); P q; q.setKeysMove(K::Settings::from(K::highest - bits)); CHECK(open(q, song) && q.getKeysMove().packed() == bits, "saved: " << bits); const auto x = xmlOf(song); CHECK(x->getIntAttribute("PnordeKeysMove", 0) == (bits & 15) && x->getIntAttribute("PnordeKeysChords", 0) == bits >> 4, "in the song: " << bits); if (bits < 16) CHECK(!x->hasAttribute("PnordeKeysChords"), "not used, not saved"); }
    // the names in the lane, and the window
    {
        Rig r; auto& p = r.p; auto& e = *r.editor; plain(p); p.setScale(majorScale); p.setChordLaneShown(true); chord(p, 0, { 60, 64, 67 }, false); K::Settings s; s.on = true; s.chords = K::stayAsWritten; p.setKeysMove(s); Room room(p); room.daw = true; room.key(0.2, 62, 0.6); room.run(1.0); CHECK(p.getMovingKey() >= 0 && e.shownChordLabel(0) == "C" && !e.restoreShown() && e.laneKeyWords() == "C", "the chords stay, so do their names: " << e.shownChordLabel(0));
        e.showKeysPanel(); PnordeKeysPanel w(e); w.refresh(); auto& moveToo = w.answers[3][0]; auto& stays = w.answers[3][1]; CHECK(moveToo.isVisible() && stays.getToggleState() && !moveToo.getToggleState(), "the fourth question"); for (const auto& row : w.answers) for (const auto& b : row) CHECK(w.getLocalBounds().contains(b.getBounds()) && !b.getBounds().intersects(w.hear.getBounds()), "its place"); for (const auto& c : w.cards) CHECK(!c->getBounds().intersects(w.hear.getBounds()), "a card");
        moveToo.onClick(); CHECK(p.getKeysMove().chords == K::moveToo && p.getKeysMove().on && e.shownChordLabel(0) == "D" && e.restoreShown(), "MOVE TOO: " << e.shownChordLabel(0)); stays.onClick(); CHECK(p.getKeysMove().chords == K::stayAsWritten && e.shownChordLabel(0) == "C", "STAY"); e.undoEdit(); CHECK(p.getKeysMove().chords == K::moveToo, "UNDO");
    }
}

// d: the bottom row: a place for everything, icons, clicks, all themes, UNDO, tooltips, presets
static void theFooter()
{
    Rig r; auto& p = r.p; auto& e = *r.editor; plain(p);
    for (const auto& size : { std::make_pair(960, 760), std::make_pair(1100, 760), std::make_pair(1200, 800), std::make_pair(1300, 900), std::make_pair(1500, 900), std::make_pair(2000, 1200), std::make_pair(2800, 1620) }) for (bool chords : { false, true })
    {
        p.setChordLaneShown(chords); e.setSize(size.first, size.second); e.resized(); const std::vector<juce::Component*> row { &e.midiOutputSelect, &e.refreshMidiOutputs, &e.darknessMeter, &e.keysButton, &e.expressButton, &e.playButton, &e.resetButton, &e.withDawButton, &e.holdKeyButton, &e.stopButton, &e.randomiseButton, &e.savePresetButton, &e.loadPresetButton, &e.presetFolderButton, &e.outputSelect, &e.stepsToolbar, &e.settingsButton, &e.helpButton, &e.themeSelect };
        for (size_t i = 0; i < row.size(); ++i) { if (!row[i]->isVisible()) continue; CHECK(row[i]->getWidth() >= 30 && row[i]->getHeight() >= 18 && e.getLocalBounds().contains(row[i]->getBounds()), size.first << ": number " << i << " " << row[i]->getBounds().toString()); for (size_t j = i + 1; j < row.size(); ++j) if (row[j]->isVisible()) CHECK(!row[i]->getBounds().intersects(row[j]->getBounds()), size.first << ": " << i << " and " << j); }
        const auto area = [](const juce::Component& c) { return c.getWidth() * c.getHeight(); }; for (auto* b : { &e.playButton, &e.resetButton, &e.savePresetButton, &e.loadPresetButton, &e.stopButton }) CHECK(area(e.keysButton) > area(*b), "KEYS is bigger than " << b->getButtonText());
        CHECK(e.keysButton.isVisible() && e.playButton.isVisible() && e.expressButton.isVisible() == chords, "always there"); if (chords) CHECK(e.expressButton.getY() > e.keysButton.getBottom() && e.expressButton.getX() == e.keysButton.getX(), "EXPRESS under KEYS"); if (size.first >= 1300) CHECK(e.stopButton.isVisible() && e.holdKeyButton.isVisible(), size.first << ": the switches");
    }
    e.setSize(1500, 900); p.setChordLaneShown(false);
    // play and pause
    CHECK(e.playButton.getButtonText() == "PAUSE", "as always"); e.playButton.onClick(); CHECK(e.playButton.getButtonText() == "PLAY" && !p.getPlayEnabled(), "a click"); e.playButton.onClick(); CHECK(p.getPlayEnabled(), "and back");
    // WITH DAW off: the button starts it
    CHECK(!p.playsAlsoAlone() && e.playWords() == "STOPPED", "WITH DAW is on, as always"); e.withDawButton.onClick(); CHECK(p.playsAlsoAlone() && e.playButton.getButtonText() == "PLAY", "nothing plays yet"); for (int i = 0; i < 16; ++i) p.setStepEnabled(i, true); Room room(p); e.playButton.onClick(); room.run(2.0); e.syncPlayButtons(); CHECK(e.playButton.getButtonText() == "PAUSE" && e.playWords() == "PLAYING" && !room.notes().empty(), "it plays by itself"); e.playButton.onClick(); room.run(0.5); CHECK(e.playButton.getButtonText() == "PLAY" && e.playWords() == "STOPPED", "and stops");
    // HOLD A KEY
    e.holdKeyButton.onClick(); CHECK(p.playsWhileKeyIsDown(), "HOLD A KEY"); room.run(0.5); CHECK(e.playWords() == "HOLD A KEY", e.playWords()); e.undoEdit(); CHECK(!p.playsWhileKeyIsDown() && p.playsAlsoAlone(), "UNDO"); e.redoEdit(); CHECK(p.playsWhileKeyIsDown(), "REDO");
    CHECK(e.withDawButton.getTooltip().isNotEmpty() && !e.playButton.getTooltip().contains("Ableton"), "help");
    // a preset does not change how you work
    { const juce::TemporaryFile file(".pnorde"); PolyrhythmMIDIProcessor plainOne; plain(plainOne); Rig other; plain(other.p); other.editor->savePresetFile(file.getFile()); e.loadPresetFile(file.getFile()); CHECK(p.getPlayback() == 3, "after loading a preset: " << p.getPlayback()); }
    // every theme: every button can be read
    for (int theme = 0; theme < themeCount; ++theme) for (int how : { 0, 3 })
    {
        p.setPlayback(how); e.themeIndex = theme; e.applyTheme(); for (auto* b : { &e.keysButton, &e.expressButton, &e.playButton, &e.resetButton, &e.withDawButton, &e.holdKeyButton, &e.stopButton, &e.randomiseButton, &e.savePresetButton })
        { const auto face = b->findColour(juce::TextButton::buttonColourId), words = PnordeStyle::readableOn(face, b->findColour(juce::TextButton::textColourOffId)); CHECK(PnordeStyle::contrast(face, words) >= 4.4f, "theme " << theme << ": " << b->getButtonText() << " " << PnordeStyle::contrast(face, words)); }
        CHECK(e.keysButton.findColour(juce::TextButton::buttonColourId) != e.randomiseButton.findColour(juce::TextButton::buttonColourId) && e.resetButton.findColour(juce::TextButton::buttonColourId) != e.randomiseButton.findColour(juce::TextButton::buttonColourId) && e.keysButton.findColour(juce::TextButton::buttonColourId) != e.savePresetButton.findColour(juce::TextButton::buttonColourId), "theme " << theme << ": the groups have their own colours");
    }
}

static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    const auto save = [&](PolyrhythmMIDIEditor& e, const juce::String& name) { const auto image = e.createComponentSnapshot(e.getLocalBounds()); auto out = folder.getChildFile(name + ".png").createOutputStream(); if (out != nullptr) { out->setPosition(0); out->truncate(); juce::PNGImageFormat().writeImageToStream(image, *out); } };
    for (int theme : { 0, 1, 3, 6 })
    {
        Rig r(theme); auto& p = r.p; auto& e = *r.editor; p.setScale(majorScale); p.setChordLaneShown(true); chord(p, 0, { 60, 64, 67 }, false); chord(p, 1, { 57, 60, 64, 67 }, false); chord(p, 2, { 65, 69, 72, 76 }, false); chord(p, 3, { 67, 71, 74, 77 }, false); pump(60); e.scrollY = e.targetScrollY = e.maxScroll(); e.resized(); pump(60); save(e, "page_" + juce::String(theme));
        if (theme != 0) continue;
        p.setChordMatch(true); p.beforeScaleTurns(); p.setKey(2); p.setScale(minorScale); p.setPlayback(1); K::Settings s; s.on = true; s.newKey = K::goesOn; s.letGo = K::keepsPlaying; s.notes = K::inMyScale; p.setKeysMove(s); Room room(p); room.daw = true; room.key(0.5, 64, 1.0); room.run(1.5); e.syncFromProcessor(); e.scrollY = e.targetScrollY = e.maxScroll(); e.resized(); pump(120); save(e, "page_moved"); { e.showKeysPanel(); pump(200); e.popupOverlay->setAlpha(1.0f); save(e, "page_keys"); e.dismissContainedPanel(); pump(50); } PnordeNumerals::on() = true; e.repaint(); save(e, "page_numerals"); PnordeNumerals::on() = false;
        for (int w : { 960, 1200, 2000 }) { e.setSize(w, w * 3 / 5 < 760 ? 760 : w * 3 / 5); pump(60); save(e, "page_" + juce::String(w)); }
    }
}

// c: KEYS: MOVE, KEEPS PLAYING: RESTORE brings the written key back
static void theRestore()
{
    P p; counting(p); K::Settings s; s.on = true; s.newKey = K::goesOn; s.letGo = K::keepsPlaying; p.setKeysMove(s); Room r(p); r.daw = true; r.key(0.6, 67, 0.7); r.run(2.0); CHECK(p.getMovingKey() == 7 || p.getMovingKey() == 67, "moved: " << p.getMovingKey());
    p.forgetMovingKey(); CHECK(p.getMovingKey() < 0, "the window knows at once"); r.run(0.1); r.clear(); r.run(1.0); for (const auto& n : own(r)) CHECK(n.key < 56, "as written: " << n.key); CHECK(p.getMovingKey() < 0, "as written");
    r.daw = false; r.run(0.5); CHECK(r.hanging() <= 1, "nothing hangs");
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    std::cout << std::unitbuf; juce::String only;
    if (argc > 2 && juce::String(argv[1]) == "--pictures") { pictures(juce::File(juce::String::fromUTF8(argv[2]))); return 0; }
    for (int i = 1; i < argc; ++i) if (juce::String(argv[i]) == "--only" && i + 1 < argc) only = argv[++i];
    int ran = 0; const auto wanted = [&](const char* group) { const bool yes = only.isEmpty() || only.containsChar(juce::juce_wchar(group[0])); ran += yes; return yes; };
    if (wanted("a")) thePlayback();
    if (wanted("b")) theChords();
    if (wanted("c")) theRestore();
    if (wanted("n")) theNames();
    if (wanted("d")) theFooter();
    if (wanted("e")) theChordsStay();
    CHECK(ran > 0 && (only.isEmpty() || ran == only.length()), "no such group: " << only);
    if (failures == 0) std::cout << "PASS: v0.25.1 follow\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
