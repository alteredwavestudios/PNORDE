// v0.25.3 audit: PNORDE in a DAW that does everything a DAW can do, with every setting turned to something random.
//   --only a ... (see main), --seeds <how many more>
// The random settings are the ones of test_juce_program_state.cpp (scramble), so a new setting is in here, too.
#define main programStateMain
#include "test_juce_program_state.cpp"
#undef main
#include <atomic>
#include <chrono>
#include <iostream>
#include <sstream>
#include <thread>

namespace
{
using P = PolyrhythmMIDIProcessor;
int failures = 0, onlySong = -1;          // --song <n>: this one, and tell what happened after the note that hangs
#define CHECK(c, text) do { if (!(c)) { ++failures; std::ostringstream s; s << "FAIL line " << __LINE__ << ": " << #c << "  " << text << "\n"; std::cout << s.str(); } } while (0)

class WildHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return nothing ? juce::Optional<PositionInfo> {} : juce::Optional<PositionInfo> { info }; }
    PositionInfo info; bool nothing = false;
};
// What the synth behind PNORDE hears.
struct Synth
{
    std::set<int> on; std::map<int, int> began; int notes = 0, wrong = 0, blocks = 0; juce::String why; std::vector<juce::String> story;
    void hear(const juce::MidiBuffer& midi, int samples)
    {
        ++blocks; int last = 0; const auto bad = [&](const juce::String& w) { ++wrong; if (why.isEmpty()) why = w; };
        for (const auto m : midi)
        {
            if (m.samplePosition < last) bad("not in the order of time"); last = m.samplePosition;
            if (m.samplePosition < 0 || m.samplePosition >= juce::jmax(1, samples)) bad("sample " + juce::String(m.samplePosition) + " of " + juce::String(samples));
            if (m.numBytes < 1 || m.data[0] < 0x80) { bad("no MIDI"); continue; }
            for (int i = 1; m.data[0] < 0xf0 && i < m.numBytes; ++i) if (m.data[i] > 127) bad("a byte above 127");
            const auto msg = m.getMessage(); const int key = msg.getChannel() * 128 + msg.getNoteNumber();
            if (msg.isNoteOn()) { ++notes; on.insert(key); began[key] = blocks; } else if (msg.isNoteOff()) on.erase(key);
        }
    }
};
struct Dawn { P p; WildHead head; Synth synth; juce::MidiBuffer midi; std::set<int> held; double rate = 48000.0, ppq = 0.0, bpm = 120.0; bool plays = false; Dawn() { p.setPlayHead(&head); prepare(rate, 512); } void prepare(double newRate, int samples) { rate = newRate; p.setRateAndBufferSizeDetails(rate, samples); p.prepareToPlay(rate, samples); } };      // as a DAW does it

// Many random songs are silent (everything muted, no step is on). This one can be heard.
void loud(P& p, Dice& d)
{
    p.setPlayEnabled(true); p.setBassPart(P::bassAndAll); for (int row = 0; row <= P::strumRow; ++row) p.setLaneMuted(row, false); p.setLaneBegin(0, 0); p.setLaneLength(0, d(1, 32)); p.setLaneDivision(0, d(0, 3)); p.setLaneLength(3, 16); p.setChordLaneShown(d(0, 3) != 0); p.setChordLaneDivision(d(1, 5)); p.setGlobalClockIndex(2);
    for (int i = 0; i < P::maxSteps; ++i) { p.setStepEnabled(i, d(0, 3) != 0); p.setCellProbability(0, i, 100); p.setCellRounds(0, i, 0); p.setLaneValue(2, i, d(20, 100)); p.setLaneValue(3, i, d(30, 100)); }
}
void block(Dawn& w, int samples, Dice* d = nullptr)
{
    juce::AudioBuffer<float> audio(2, samples); w.midi.clear();
    int time = 0;
    if (d != nullptr) for (int k = (*d)(-3, 3); k > 0 && samples > 0; --k)
    {   // somebody plays on the keyboard
        const int note = (*d)(30, 90), at = time = (*d)(time, samples - 1); if (onlySong >= 0) w.synth.story.push_back(juce::String(w.synth.blocks + 1) + (w.held.count(note) ? " you let go of " : " you press ") + juce::String(note) + " at " + juce::String(at));
        if (w.held.count(note)) { w.held.erase(note); w.midi.addEvent(juce::MidiMessage::noteOff(1, note), at); } else { w.held.insert(note); w.midi.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8((*d)(1, 127))), at); }
    }
    w.head.info.setIsPlaying(w.plays); w.head.info.setPpqPosition(w.ppq); w.head.info.setBpm(w.bpm);
    w.p.processBlock(audio, w.midi); w.synth.hear(w.midi, samples);
    for (int c = 0; c < 2; ++c) if (samples > 0) CHECK(audio.getMagnitude(c, 0, samples) == 0.0f, "PNORDE makes no sound of its own");
    if (w.plays) w.ppq += samples * (std::isfinite(w.bpm) ? w.bpm : 120.0) / (60.0 * w.rate);
}
// Everything stops, every key is let go. Now it has to be quiet.
void quiet(Dawn& w, const juce::String& where)
{
    w.plays = false; w.bpm = 120.0; w.head.nothing = false; juce::AudioBuffer<float> audio(2, 256);
    w.midi.clear(); for (int n : w.held) w.midi.addEvent(juce::MidiMessage::noteOff(1, n), 0); w.held.clear();
    w.head.info.setIsPlaying(false); w.p.setPlayback(0); w.p.preview().stop(); w.p.processBlock(audio, w.midi); w.synth.hear(w.midi, 256);
    for (int i = 0; i < 1900 && (i < 3 || !w.synth.on.empty()); ++i) block(w, 256);        // (a chord you only wanted to hear rings for up to 8 seconds)
    if (onlySong >= 0) for (int k : w.synth.on) { std::cout << "   " << k / 128 << ":" << k % 128 << " began in block " << w.synth.began[k] << "\n"; for (const auto& s : w.synth.story) if (s.getIntValue() >= w.synth.began[k] - 3) std::cout << "      " << s << "\n"; }
    juce::String all; for (int k : w.synth.on) all << (k / 128) << ":" << (k % 128) << " ";
    CHECK(w.synth.on.empty(), where << ": these notes hang: " << all); CHECK(w.synth.wrong == 0, where << ": " << w.synth.wrong << " bad messages, " << w.synth.why); w.synth.on.clear(); w.synth.wrong = 0; w.synth.why = {};
}
}

// a: a wild DAW. Loops, jumps, stops, odd blocks and tempos, no answer at all, and a user who turns everything meanwhile
static void theWildHost(int seeds)
{
    std::int64_t notes = 0; double worst = 0.0; int worstSeed = -1;
    for (int seed = 0; seed < seeds; ++seed)
    {
        if (onlySong >= 0 && seed != onlySong) continue; Dice d { std::uint64_t(seed) * 7919 + 253 }; auto w = std::make_unique<Dawn>(); scramble(w->p, d); w->p.setPlayHead(&w->head); if (seed % 4 != 0) loud(w->p, d); w->p.setPlayEnabled(true); w->plays = true; juce::MemoryBlock song; w->p.writeSong(song); const auto where = "song " + juce::String(seed);
        for (int n = 0; n < 420; ++n)
        {
            static constexpr int sizes[] { 1, 16, 32, 64, 128, 441, 480, 512, 1024, 2048, 4096, 0 }; const int samples = d(0, 4) == 0 ? d(1, 3000) : sizes[d(0, 11)];
            const int what = d(0, 40); if (what < 20) w->synth.story.push_back(juce::String(w->synth.blocks + 1) + " action " + juce::String(what) + " keysThru " + juce::String(int(w->p.getKeysThru())) + " move " + juce::String(w->p.getKeysMove().packed()) + " playback " + juce::String(w->p.getPlayback()) + " out " + juce::String(w->p.getOutputMode()) + " plays " + juce::String(int(w->plays)));
            switch (what)
            {
                case 0: w->plays = !w->plays; break;
                case 1: w->ppq = d(-8, 4000) * 0.25; break;                    // a jump, also before the first bar
                case 2: w->bpm = d(5, 999); break;
                case 3: w->bpm = d.yes() ? std::numeric_limits<double>::quiet_NaN() : d.yes() ? 0.0 : -30.0; break;
                case 4: w->head.nothing = !w->head.nothing; break;
                case 5: w->p.requestMidiPanic(); break;
                case 6: w->p.requestSequenceReset(); break;
                case 7: w->p.setPlayEnabled(d.yes()); break;
                case 8: w->p.selectProgram(d(0, 3)); break;
                case 9: w->p.setKeysThru(d.yes()); w->p.setKeysMove(PnordeKeysMove::Settings::from(d(0, 31))); break;
                case 10: w->p.setPlayback(d(0, 3)); break;
                case 11: { const int list[] { d(30, 50), d(51, 70), d(71, 90) }; w->p.hearNotes(list, 3, 100, 0.2); } break;
                case 12: w->p.setStateInformation(song.getData(), int(song.getSize())); break;
                case 13: { const auto& all = w->p.getParameters(); all[d(0, all.size() - 1)]->setValueNotifyingHost(d(0, 100) / 100.0f); } break;
                case 14: w->p.setOutputMode(d(0, 3)); break;
                case 15: w->p.setGlobalReverse(d.yes()); break;
                case 16: w->p.removeOptionalLane(d(P::baseLanes, P::laneCount - 1)); break;
                case 17: w->p.addOptionalLane(d(0, PnordeLane::typeCount)); break;
                case 18: if (d.yes()) w->p.beginChordRecording(d(0, 127)); else w->p.cancelChordRecording(); break;
                case 19: { juce::MemoryBlock now; w->p.getStateInformation(now); } break;
                default: break;
            }
            const auto from = std::chrono::steady_clock::now(); block(*w, samples, &d); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(); if (ms > worst) { worst = ms; worstSeed = seed; }
        }
        w->p.cancelChordRecording(); notes += w->synth.notes; quiet(*w, where);
    }
    std::cout << "   " << seeds << " songs, " << notes << " notes, slowest block " << worst << " ms (song " << worstSeed << ")\n"; CHECK(notes > seeds * 50 || onlySong >= 0, "enough");
}

// b: the DAW changes its audio settings in the middle of the song
static void newSettings(int seeds)
{
    int sounded = 0, compared = 0;
    for (int seed = 0; seed < seeds; ++seed)
    {
        if (onlySong >= 0 && seed != onlySong) continue; Dice d { std::uint64_t(seed) * 104729 + 17 }; Dawn w; scramble(w.p, d); w.p.setPlayHead(&w.head); loud(w.p, d); w.p.setPlayback(0); w.p.setKeysMove({}); w.p.setKeysThru(false); juce::MemoryBlock early; w.p.writeSong(early);
        w.plays = true; for (int i = 0; i < 200; ++i) block(w, 480, nullptr); sounded += !w.synth.on.empty();
        if (seed % 2 == 0) w.p.releaseResources(); static constexpr double rates[] { 22050.0, 44100.0, 88200.0, 96000.0, 192000.0 }; { const double rate = rates[d(0, 4)]; w.prepare(rate, 64 << d(0, 5)); }
        // From here on it plays exactly like a PNORDE that has only just been opened
        juce::MemoryBlock song; w.p.writeSong(song); Dawn fresh; fresh.p.setStateInformation(song.getData(), int(song.getSize())); fresh.prepare(w.rate, 512); fresh.ppq = w.ppq; if (!w.p.isMutateLocked()) w.p.restoreMutation();
        const bool goesOn = seed % 5 != 4; w.plays = fresh.plays = goesOn; int other = 0; const auto starts = [](const juce::MidiBuffer& midi) { juce::String s;      // (MPE: which channel is free may differ)
            for (const auto m : midi) if (const auto msg = m.getMessage(); msg.isNoteOn()) s << m.samplePosition << ":" << msg.getNoteNumber() << ":" << int(msg.getVelocity()) << " "; return s; };
        int twinOther = 0; Dawn twin; { twin.p.setStateInformation(early.getData(), int(early.getSize())); twin.prepare(w.rate, 512); twin.ppq = w.ppq; twin.plays = goesOn; }
        for (int i = 0; i < 100; ++i) { const int samples = d(1, 900); block(w, samples); block(fresh, samples); compared += fresh.midi.getNumEvents(); block(twin, samples); if (starts(twin.midi) != starts(fresh.midi)) ++twinOther; if (i == 99 && (other || twinOther)) { juce::MemoryBlock again; fresh.p.writeSong(again); juce::MemoryBlock t2; twin.p.writeSong(t2); std::cout << "differences: " << differences(song, again) << " // " << differences(song, t2) << "\n"; } if (starts(w.midi) != starts(fresh.midi)) { ++other; if (onlySong >= 0 || other < 3) std::cout << "   block " << i << ", beat " << fresh.ppq << "\n      " << starts(w.midi) << "\n      " << starts(fresh.midi) << "\n      " << starts(twin.midi) << "\n"; } }
        CHECK(other == 0, "audio settings, song " << seed << ": TWIN " << twinOther << " other notes than a fresh one in " << other << " blocks"); quiet(w, "audio settings, song " + juce::String(seed));
    }
    std::cout << "   " << sounded << " of " << seeds << " times something sounded at that moment\n"; CHECK(sounded > seeds / 4 && compared > seeds * 20, "enough: " << compared);
}

// c: the DAW plays, saves and automates while somebody turns the knobs: four PNORDEs, each with an audio thread
static void threads(double seconds)
{
    std::array<std::unique_ptr<Dawn>, 4> all; std::vector<std::thread> players; std::atomic<bool> stop { false }; std::atomic<std::int64_t> blocks { 0 }; Dice d { 99 }; std::vector<juce::MemoryBlock> songs; for (int i = 0; i < 12; ++i) { P one; scramble(one, d); loud(one, d); songs.push_back(saved(one)); }      // (scramble() plays, so it must not touch a PNORDE that has a thread)
    for (auto& w : all) { w = std::make_unique<Dawn>(); scramble(w->p, d); w->p.setPlayHead(&w->head); loud(w->p, d); w->plays = true; }
    for (auto& w : all) players.emplace_back([one = w.get(), &stop, &blocks] { Dice own { reinterpret_cast<std::uintptr_t>(one) }; while (!stop) { block(*one, own(1, 1024), &own); ++blocks; std::this_thread::yield(); } });
    const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds); int edits = 0;
    while (std::chrono::steady_clock::now() < until)
        for (auto& w : all)
        {
            auto& p = w->p; ++edits;
            switch (d(0, 9))
            {
                case 0: juce::ignoreUnused(loads(p, songs[size_t(d(0, 11))])); p.setPlayEnabled(true); break;
                case 1: juce::ignoreUnused(saved(p)); break;
                case 2: for (auto* x : p.getParameters()) if (d(0, 20) == 0) x->setValueNotifyingHost(d(0, 100) / 100.0f); break;
                case 3: p.selectProgram(d(0, 3)); break;
                case 4: p.requestMidiPanic(); break;
                case 5: { const int list[] { 60, 64, 67 }; p.hearNotes(list, 3, 90, 0.1); } break;
                case 6: juce::ignoreUnused(p.keepMutation()); break;
                default: for (int i = 0; i < 40; ++i) { p.setLaneValue(d(0, 20), d(0, 127), d(0, 100)); p.setStrumStep(d(0, 127), PnordeStrum::pack(d(0, 200), 0)); } break;
            }
        }
    stop = true; for (auto& t : players) t.join(); std::cout << "   " << blocks.load() << " blocks, " << edits << " edits\n"; int n = 0; for (auto& w : all) { w->p.cancelChordRecording(); quiet(*w, "thread " + juce::String(n++)); } CHECK(blocks > 500, "enough");
}

// d: every bug the audit has found, one by one, so that none of them comes back
static void foundByTheAudit()
{
    const auto key = [](Dawn& w, bool down, int note, int samples = 480)
    {
        juce::AudioBuffer<float> audio(2, samples); w.midi.clear();
        w.midi.addEvent(down ? juce::MidiMessage::noteOn(1, note, juce::uint8(90)) : juce::MidiMessage::noteOff(1, note), 0);
        w.head.info.setIsPlaying(w.plays); w.head.info.setPpqPosition(w.ppq); w.head.info.setBpm(w.bpm);
        w.p.processBlock(audio, w.midi); w.synth.hear(w.midi, samples); if (w.plays) w.ppq += samples / w.rate * w.bpm / 60.0;
    };
    {   // A lane that was shifted, then made shorter, and has a BEGINNING marker: other cells played after opening, UNDO and PASTE
        P p; for (int row : { 0, 1, 3 }) { p.setLaneLength(row, 64); p.setLaneRotation(row, 42); p.setLaneLength(row, 16); p.setLaneBegin(row, 5); }
        p.setProgramLaneLength(64); p.setProgramLaneRotation(42); p.setProgramLaneLength(16); p.setLaneBegin(P::programRow, 5);
        for (int cell = 0; cell < P::maxSteps; ++cell) p.setLaneValue(1, cell, cell * 5);
        const auto cells = [](P& of, int row) { juce::String s; for (int i = 0; i < 16; ++i) s << PnordeRotation::sourceFrom(i, of.getLaneBegin(row), of.lengthOf(row), row == P::programRow ? of.getProgramLaneRotation() : of.getLaneRotation(row)) << " "; return s; };
        P again; CHECK(loads(again, saved(p)), "loads"); P pasted; for (int row : { 0, 1, 3 }) CHECK(pasted.pasteLane(row, p.copyLane(row)), "pastes");
        for (int row : { 0, 1, 3, int(P::programRow) }) { CHECK(cells(again, row) == cells(p, row), "row " << row << " after opening: " << cells(again, row) << "| " << cells(p, row)); if (row != P::programRow) CHECK(cells(pasted, row) == cells(p, row), "row " << row << " pasted"); }
    }
    {   // KEYS THRU: you hold a key, press RECORD (without hearing it) and let go
        Dawn w; w.p.setKeysThru(true); key(w, true, 60); CHECK(w.synth.on.size() == 1, "sounds"); w.p.setChordInputMonitor(false); w.p.beginChordRecording(0); key(w, false, 60); CHECK(w.synth.on.empty(), "RECORD"); w.p.cancelChordRecording(); block(w, 480); CHECK(w.synth.on.empty(), "after RECORD");
    }
    {   // KEYS THRU + STRUM: two keys sound plainly, the song starts on a strummed step, you let go of one, the song stops at once
        Dawn w; w.p.setPlayEnabled(true); w.p.setKeysThru(true); w.p.setKeysFollowStrum(true); w.p.setChordLaneShown(true); w.p.setStrumShown(true); for (int i = 0; i < P::maxSteps; ++i) w.p.setStrumStep(i, PnordeStrum::pack(1, 0));
        key(w, true, 60); key(w, true, 64); CHECK(w.synth.on.size() == 2, "two keys"); w.plays = true; key(w, false, 60, 64); w.plays = false; block(w, 64); block(w, 64); key(w, false, 64); block(w, 480); CHECK(w.synth.on.empty(), "a key you let go of still sounds");
    }
    for (const bool goesOn : { false, true })
    {   // The DAW changes its audio settings while a chord sounds
        Dawn w; w.p.setPlayEnabled(true); w.p.setChordLaneShown(true); const int notes[] { 60, 64, 67 }; w.p.hearNotes(notes, 3, 100, 8.0); block(w, 480); block(w, 480); CHECK(w.synth.on.size() == 3, "a chord: " << w.synth.on.size());
        w.prepare(96000.0, 256); w.plays = goesOn; for (int i = 0; i < 3; ++i) block(w, 256); for (int n : notes) if (!goesOn) CHECK(w.synth.on.count(128 + n) == 0, "note " << n << " hangs");
        quiet(w, "audio settings");
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; std::cout << std::unitbuf; juce::String only; int more = 1;
    for (int i = 1; i + 1 < argc; ++i) { if (juce::String(argv[i]) == "--only") only = argv[i + 1]; if (juce::String(argv[i]) == "--song") onlySong = juce::String(argv[i + 1]).getIntValue(); if (juce::String(argv[i]) == "--seeds") more = juce::jmax(1, juce::String(argv[i + 1]).getIntValue()); }
    int ran = 0; const auto wanted = [&](const char* group) { const bool yes = only.isEmpty() || only.containsChar(juce::juce_wchar(group[0])); ran += yes; return yes; };
    if (wanted("a")) theWildHost(60 * more);
    if (wanted("b")) newSettings(60 * more);
    if (wanted("c")) threads(6.0 * more);
    if (wanted("d")) foundByTheAudit();
    CHECK(ran > 0 && (only.isEmpty() || ran == only.length()), "no such group: " << only);
    if (failures == 0) std::cout << "PASS: v0.25.3 stress\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
