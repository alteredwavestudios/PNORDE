// v0.13.1 NOTE LENGTH: short strokes sound longer, old songs do not change, and PLAY in the
// COMPOSITION window sounds exactly like the song that APPLY writes.
//   (no arguments)      every check, one after the other
//   --only a|b|c|d      one group; the test script runs the groups side by side
//                       a the strum engine, b songs, c the window, d PLAY = the song
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include "../Source/PnordeStrumEdit.h"
#include <algorithm>
#include <map>
#include <set>
#include <vector>

struct Heard { double on = 0.0, off = 0.0; int note = 0, velocity = 0; double length() const { return off - on; } };
static void sortNotes(std::vector<Heard>& v) { std::sort(v.begin(), v.end(), [](const Heard& a, const Heard& b) { return a.on < b.on - 1.0e-9 || (std::abs(a.on - b.on) <= 1.0e-9 && a.note < b.note); }); }

// Collects note-ons and note-offs into notes with a length.
struct Collector
{
    std::vector<Heard> notes;
    std::map<int, Heard> open;
    void add(double at, bool on, int note, int velocity)
    {
        if (const auto it = open.find(note); it != open.end()) { it->second.off = at; notes.push_back(it->second); open.erase(it); }
        if (on && velocity > 0) open[note] = { at, 0.0, note, velocity };
    }
    std::vector<Heard> done(double end) { for (auto& [n, h] : open) { h.off = end; notes.push_back(h); } open.clear(); sortNotes(notes); return notes; }
};

// One pattern on one chord, two bars, played by the engine alone.
static std::vector<Heard> engine(int pattern, int noteLength, int human, bool repeat = false, double swing = 0.0)
{
    static const int chord[6] { 48, 55, 60, 64, 67, 72 };
    PnordeStrum::Performer performer;
    PnordeStrum::Performer::Setup s;
    s.notes = chord; s.count = 6; s.velocity = 96; s.patternIndex = pattern; s.end = s.stepEnd = 8.0; s.strumBeatsPerMs = 120.0 / 60000.0;
    s.grid = PnordeStrum::gridBeats(PnordeStrum::pattern(pattern).grid); s.swing = swing > 0.0 ? swing : PnordeStrum::pattern(pattern).swing;
    s.humanise = human; s.seed = 77; s.gate = repeat ? 0.4f : 1.0f; s.eachHitGated = s.repeatFirstHit = repeat; s.noteLength = noteLength;
    Collector all;
    const auto emit = [&](double at, bool on, int code, int value) { if (code < 128) all.add(at, on, code, value); };
    performer.begin(s); performer.fire(0.0, emit);
    for (int guard = 0; guard < 100000 && performer.nextTime() < s.end; ++guard) performer.fire(performer.nextTime(), emit);
    performer.stop(s.end, emit);
    return all.done(s.end);
}
static int named(const char* shortName) { for (int k = 0; k < PnordeStrum::libraryCount(); ++k) if (const int i = PnordeStrum::libraryIndex(k); std::string(PnordeStrum::pattern(i).shortName) == shortName) return i; return -1; }
static double mean(const std::vector<Heard>& v) { double all = 0.0; for (const auto& n : v) all += n.length(); return v.empty() ? 0.0 : all / static_cast<double>(v.size()); }
// How much of the time something sounds, 0..1.
static double sounding(const std::vector<Heard>& v, double end)
{
    double all = 0.0, last = 0.0;
    for (const auto& n : v) { const double from = std::max(n.on, last), to = std::min(n.off, end); if (to > from) { all += to - from; last = to; } }
    return all / end;
}

// ---- a: the strum engine ------------------------------------------------------------------------------
static void theEngine()
{
    using namespace PnordeStrum;
    // the small functions
    CHECK(slotsToNext("D . . U . . . .", 0, 4) == 3 && slotsToNext("D . . U . . . .", 3, 4) == 5 && slotsToNext("D . . U . . . .", 11, 4) == 5, "the next stroke, also in the next round");
    CHECK(slotsToNext("D", 0, 4) == 1 && slotsToNext("@up", 5, 4) == 1 && slotsToNext("D . - .", 0, 4) == 2, "one stroke, an arpeggio, a stop");
    CHECK(strokeBeats(0.1, 2.0, false, 0) == 0.1 && strokeBeats(3.0, 2.0, false, 100) == 3.0, "0 = as written; what rings longer stays");
    CHECK(strokeBeats(0.1, 2.0, false, 100) == 2.0 && std::abs(strokeBeats(0.1, 2.0, false, 50) - 1.0 / 3.0) < 1.0e-9 && strokeBeats(0.1, 0.25, false, 50) == 0.15, "joined, natural, natural in quick strokes");
    CHECK(strokeBeats(0.02, 2.0, true, 50) == 0.09 && strokeBeats(0.02, 2.0, true, 100) == 2.0, "a muted scratch is short when natural, and joined like all others");
    for (int written = 1; written < 40; ++written)
        for (int next = 1; next < 40; ++next)
            for (int amount = 1; amount <= 100; ++amount)
                for (bool muted : { false, true })
                {
                    const double w = written * 0.05, n = next * 0.05, now = strokeBeats(w, n, muted, amount);
                    CHECK(now >= strokeBeats(w, n, muted, amount - 1) && now >= w && (now <= n + 1.0e-12 || now == w), "longer step by step, never too long: " << w << " " << n << " " << amount);
                }
    // every pattern: the same strokes, only longer
    int changed = 0; double choppy = 0.0, natural = 0.0; int choppyOnes = 0;
    for (int k = 0; k < libraryCount(); ++k)
        for (int human : { 0, 45 })
            for (double swing : { 0.0, 0.64 })
            {
                const int i = libraryIndex(k);
                const auto written = engine(i, 0, human, false, swing);
                std::set<double> starts; for (const auto& n : written) starts.insert(n.on);
                auto before = written;
                for (int amount : { 10, 50, 80, 100 })
                {
                    const auto now = engine(i, amount, human, false, swing);
                    CHECK(now.size() == written.size(), pattern(i).shortName << ": as many notes");
                    if (now.size() != written.size()) break;
                    for (size_t n = 0; n < now.size(); ++n)
                    {
                        CHECK(now[n].on == written[n].on && now[n].note == written[n].note && now[n].velocity == written[n].velocity, pattern(i).shortName << ": the same strokes");
                        CHECK(now[n].off >= before[n].off - 1.0e-9, pattern(i).shortName << " at " << amount << ": never shorter");
                    }
                    before = now;
                    if (amount != 50 || human != 0 || swing != 0.0) continue;
                    const double was = sounding(written, 8.0), is = sounding(now, 8.0);
                    if (is > was + 0.001) ++changed;
                    if (was < 0.25) { ++choppyOnes; choppy += was; natural += is; }
                }
                // joined, exact: nothing ends before something new starts
                if (human != 0 || pattern(i).oneShot || pattern(i).letRing) continue;
                std::string score(pattern(i).score);
                if (score.find('-') != std::string::npos) continue;              // a stop is silence on purpose
                CHECK(sounding(before, 8.0) > 0.99 - *starts.begin() / 8.0, pattern(i).shortName << " joined: sounds " << sounding(before, 8.0));
            }
    CHECK(changed > 45, "natural changes the short ones: " << changed);
    CHECK(choppyOnes >= 15 && natural / choppyOnes > 1.4 * choppy / choppyOnes, "the choppiest: from " << choppy / choppyOnes << " to " << natural / choppyOnes);
    std::cout << "the " << choppyOnes << " choppiest rhythms sound " << juce::roundToInt(100.0 * choppy / choppyOnes) << " % of the time as written, " << juce::roundToInt(100.0 * natural / choppyOnes) << " % natural; " << changed << " rhythms change\n";
    // nothing shorter than a click any more (120 BPM: a tenth of a beat = 50 ms)
    for (const char* name : { "SKANK", "2SKANK", "FUNK24", "HOUSE", "TRESIL", "DUB", "CITY EP", "AFRO EP", "UKG", "K DEMBO" })
    {
        const int i = named(name); CHECK(i >= 0, "no pattern " << name); if (i < 0) continue;
        std::string score(pattern(i).score);
        double least = 9.0; for (const auto& n : engine(i, lengthNatural, 0)) if (n.velocity > 40) least = std::min(least, n.length());
        CHECK(least >= 0.13, name << ": the shortest stroke lasts " << least << " beats");
    }
    // a chord that lasts two CHORD steps: a stroke before the middle rings on over it, "as written" cuts it as always
    for (int amount : { 0, 100 })
    {
        static const int chord[3] { 60, 64, 67 };
        PnordeStrum::Performer performer; PnordeStrum::Performer::Setup s;
        s.notes = chord; s.count = 3; s.velocity = 96; s.patternIndex = named("CITY EP"); s.grid = gridBeats(pattern(s.patternIndex).grid);
        s.end = s.stepEnd = 2.0; s.strumBeatsPerMs = 120.0 / 60000.0; s.noteLength = amount;
        Collector all; const auto emit = [&](double at, bool on, int code, int value) { if (code < 128) all.add(at, on, code, value); };
        const auto until = [&](double end) { for (int guard = 0; guard < 10000 && performer.nextTime() < end - 1.0e-9; ++guard) performer.fire(performer.nextTime(), emit); };
        performer.begin(s); performer.fire(0.0, emit); until(2.0);
        performer.extend(4.0); performer.retarget(s.patternIndex, s.grid, s.swing, 0.0, 4.0, 2.0); performer.fire(2.0, emit); until(4.0); performer.stop(4.0, emit);
        const auto notes = all.done(4.0), whole = [&] { Collector one; auto w = s; w.end = w.stepEnd = 4.0; PnordeStrum::Performer p; const auto to = [&](double at, bool on, int code, int value) { if (code < 128) one.add(at, on, code, value); };
            p.begin(w); p.fire(0.0, to); for (int guard = 0; guard < 10000 && p.nextTime() < 4.0 - 1.0e-9; ++guard) p.fire(p.nextTime(), to); p.stop(4.0, to); return one.done(4.0); }();
        CHECK(notes.size() == whole.size() && notes.size() > 6, "two steps: " << notes.size() << " notes, one step: " << whole.size());
        for (size_t i = 0; i < notes.size() && i < whole.size(); ++i)
            CHECK(std::abs(notes[i].on - whole[i].on) < 1.0e-9 && (std::abs(notes[i].off - whole[i].off) < 1.0e-9 || (amount == 0 && std::abs(notes[i].off - 2.0) < 1.0e-9)),
                  "length " << amount << ": the note at " << notes[i].on << " ends at " << notes[i].off << ", in one long step at " << whole[i].off);
    }
    // NOTE REPEAT: there the GATE lane decides
    for (const char* name : { "BLOCK", "DOWN", "SKANK" })
    {
        const auto a = engine(named(name), 0, 0, true), b = engine(named(name), 100, 0, true);
        CHECK(a.size() == b.size() && std::abs(mean(a) - mean(b)) < 1.0e-12, name << ": NOTE REPEAT keeps its gate");
    }
    // your own strums sound as you drew them
    const int own = userFirst + 3;
    const auto kept = userBank().get(3);
    UserSlot mine; mine.used = true; std::snprintf(mine.name, sizeof(mine.name), "TEST"); std::snprintf(mine.shortName, sizeof(mine.shortName), "MY 4");
    std::snprintf(mine.score, sizeof(mine.score), "1:90:20+3:90:20 . . . 2:90:35 . . ."); mine.grid = pattern(named("SKANK")).grid;
    userBank().set(3, mine);
    const auto a = engine(own, 0, 0), b = engine(own, 100, 0);
    CHECK(a.size() == b.size() && a.size() >= 6 && std::abs(mean(a) - mean(b)) < 1.0e-12, "your own strum: " << mean(a) << " / " << mean(b));
    // a copy of a preset in the strum editor sounds like the preset did
    static const int chord[6] { 48, 55, 60, 64, 67, 72 };
    for (const char* name : { "HOUSE", "CITY EP", "TRESIL", "P AFRO", "SKANK" })
    {
        const int i = named(name); int lost = 0;
        const auto model = PnordeStrumEdit::fromPattern(pattern(i), chord, 6, &lost, lengthNatural);
        auto copy = mine; std::snprintf(copy.score, sizeof(copy.score), "%s", PnordeStrumEdit::toScore(model).c_str());
        copy.grid = model.grid; copy.swing = static_cast<float>(model.swing); copy.strumMs = static_cast<float>(model.strumMs);
        userBank().set(3, copy);
        const auto preset = engine(i, lengthNatural, 0), yours = engine(own, lengthNatural, 0);
        CHECK(lost == 0 && preset.size() == yours.size() && std::abs(mean(preset) - mean(yours)) < 0.02, name << ": the copy sounds the same: " << mean(preset) << " / " << mean(yours));
    }
    userBank().set(3, kept);
}

// ---- b: songs -----------------------------------------------------------------------------------------
// PNORDE in a DAW that plays, for so many beats from the start of the song. RESET comes first: PNORDE keeps its
// place when the DAW stops, and the place decides which small differences HUMAN makes.
struct Player
{
    Rig& r;
    explicit Player(Rig& rig) : r(rig) { r.head.info.setBpm(120.0); r.head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); }
    std::vector<Heard> run(double beats)
    {
        juce::AudioBuffer<float> audio(2, 480);
        juce::MidiBuffer midi;
        const double each = 480.0 / 48000.0 * 2.0;
        r.p.requestSequenceReset();
        for (int b = 0; b < 4; ++b) { midi.clear(); r.head.info.setIsPlaying(false); r.head.info.setPpqPosition(0.0); r.p.processBlock(audio, midi); }
        Collector all;
        for (int b = 0; b < juce::roundToInt(beats / each); ++b)
        {
            midi.clear(); r.head.info.setIsPlaying(true); r.head.info.setPpqPosition(b * each);
            r.p.processBlock(audio, midi);
            for (const auto m : midi)
            {
                const auto e = m.getMessage();
                if (e.isNoteOnOrOff()) all.add(b * each + m.samplePosition / 480.0 * each, e.isNoteOn(), e.getNoteNumber(), e.isNoteOn() ? e.getVelocity() : 0);
            }
        }
        midi.clear(); r.head.info.setIsPlaying(false); r.p.processBlock(audio, midi);
        return all.done(beats);
    }
};
static void chordsWithStrum(PolyrhythmMIDIProcessor& p, int pattern)
{
    for (int s = 0; s < 4; ++s)
    {
        std::array<int, PnordeChordMemory::maxNotes> notes {}; notes.fill(-1);
        for (int i = 0; i < 4; ++i) notes[static_cast<size_t>(i)] = 48 + s * 2 + i * 4;
        p.setChordNotes(s, notes, 4); p.setChordFollowScale(s, false); p.setChordFollowOctave(s, false);
        p.setStrumStep(s, PnordeStrum::pack(pattern, 0));
    }
    p.setChordLaneShown(true); p.setChordLaneLength(4); p.setChordLaneDivision(5); p.setStrumLinked(true); p.setStrumShown(true);
    p.setChordPlayMode(1);                                                  // its own clock: SEQ does not matter
}
static juce::MemoryBlock saved(PolyrhythmMIDIProcessor& p) { juce::MemoryBlock b; p.getStateInformation(b); return b; }
// The song as an older version would have saved it: it does not know NOTE LENGTH, in no program.
static juce::MemoryBlock olderSong(const juce::MemoryBlock& song)
{
    auto xml = juce::AudioProcessor::getXmlFromBinary(song.getData(), static_cast<int>(song.getSize()));
    CHECK(xml != nullptr && xml->hasAttribute("PnordeStrumNoteLength"), "the song knows its note length");
    if (xml == nullptr) return song;
    xml->removeAttribute("PnordeStrumNoteLength");
    for (int i = 0; i < 4; ++i)
    {
        const auto name = "PnordeProgramSlot" + juce::String(i);
        juce::MemoryBlock slot;
        if (!slot.fromBase64Encoding(xml->getStringAttribute(name)) || slot.isEmpty()) continue;
        if (auto inside = juce::AudioProcessor::getXmlFromBinary(slot.getData(), static_cast<int>(slot.getSize())))
        {
            inside->removeAttribute("PnordeStrumNoteLength");
            juce::MemoryBlock again; juce::AudioProcessor::copyXmlToBinary(*inside, again);
            xml->setAttribute(name, again.toBase64Encoding());
        }
    }
    juce::MemoryBlock result; juce::AudioProcessor::copyXmlToBinary(*xml, result);
    return result;
}
static void theSongs()
{
    using namespace PnordeStrum;
    Rig fresh;
    CHECK(fresh.p.getStrumNoteLength() == lengthNatural, "a new song starts natural");
    for (const char* name : { "SKANK", "HOUSE", "CITY EP", "FOLK", "FUNK24", "P AFRO" })
    {
        const int pattern = named(name);
        Rig a; chordsWithStrum(a.p, pattern); a.p.setStrumHumanise(35);
        const auto song = saved(a.p);
        const auto natural = Player(a).run(16.0);
        a.p.setStrumNoteLength(0); const auto asWritten = Player(a).run(16.0);
        CHECK(natural.size() > 8 && natural.size() == asWritten.size(), name << ": " << natural.size() << " / " << asWritten.size());
        if (std::string(name) != "FOLK") CHECK(mean(natural) > mean(asWritten) * 1.1, name << ": longer, " << mean(asWritten) << " -> " << mean(natural));
        // saved and opened again
        Rig b; b.p.setStrumNoteLength(80); b.p.setStateInformation(song.getData(), static_cast<int>(song.getSize()));
        CHECK(b.p.getStrumNoteLength() == lengthNatural, "saved with the song");
        // a song from an older version sounds as it always did, note for note
        const auto old = olderSong(song);
        Rig c; c.p.setStateInformation(old.getData(), static_cast<int>(old.getSize()));
        CHECK(c.p.getStrumNoteLength() == 0, "an older song: as written");
        const auto now = Player(c).run(16.0);
        CHECK(now.size() == asWritten.size(), name << ": an older song has " << now.size() << " notes");
        for (size_t i = 0; i < now.size() && i < asWritten.size(); ++i)
            CHECK(now[i].on == asWritten[i].on && now[i].off == asWritten[i].off && now[i].note == asWritten[i].note && now[i].velocity == asWritten[i].velocity, name << ": an older song does not change");
        // and stays like that when it is saved again
        const auto twice = saved(c.p); Rig d; d.p.setStateInformation(twice.getData(), static_cast<int>(twice.getSize()));
        CHECK(d.p.getStrumNoteLength() == 0, "still as written");
    }
    {   // Quick Programs keep their own
        Rig r; chordsWithStrum(r.p, named("SKANK")); r.p.setStrumNoteLength(0);
        r.p.selectProgram(1); CHECK(r.p.getStrumNoteLength() == 0, "an unused program starts as a copy, not with " << r.p.getStrumNoteLength());
        r.p.setStrumNoteLength(90); r.p.selectProgram(0); CHECK(r.p.getStrumNoteLength() == 0, "program 1 kept its own");
        r.p.selectProgram(1); CHECK(r.p.getStrumNoteLength() == 90, "program 2, too");
    }
    {   // nonsense in a song is refused like everywhere else
        Rig r; auto xml = juce::AudioProcessor::getXmlFromBinary(saved(r.p).getData(), static_cast<int>(saved(r.p).getSize()));
        xml->setAttribute("PnordeStrumNoteLength", "101"); juce::MemoryBlock bad; juce::AudioProcessor::copyXmlToBinary(*xml, bad);
        r.p.setStrumNoteLength(20);
        const auto keep = PnordeSongRescue::folderForTests;
        PnordeSongRescue::folderForTests = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("PNORDE strum test " + juce::String(juce::Time::getHighResolutionTicks()));
        r.p.setStateInformation(bad.getData(), static_cast<int>(bad.getSize()));
        CHECK(r.p.getStrumNoteLength() == 20, "101 is no note length");
        PnordeSongRescue::folderForTests.deleteRecursively(); PnordeSongRescue::folderForTests = keep;
    }
}

// ---- c: the window ------------------------------------------------------------------------------------
static void theWindow()
{
    Composer c(pianoPop);
    CHECK(c.panel().preview().noteLength == PnordeStrum::lengthNatural, "COMPOSITION starts natural");
    c.press("3  STRUM");
    auto& panel = c.panel();
    CHECK(panel.noteLength.isVisible() && panel.noteLength.getWidth() > 150, "LENGTH is on the page");
    for (auto* other : panel.getChildren())
        if (other != &panel.noteLength && other->isVisible() && other != &panel.picker && other->getBounds().intersects(panel.noteLength.getBounds())) CHECK(false, "LENGTH lies on something at " << other->getX() << "," << other->getY());
    CHECK(panel.noteLength.getTextFromValue(50.0) == "50  natural" && panel.noteLength.getTextFromValue(0.0) == "0  short" && panel.noteLength.getTextFromValue(100.0) == "100  joined", "it says what its number means");
    panel.noteLength.setValue(80.0); pump(20);
    CHECK(c.panel().preview().noteLength == 80 && c.value("length") == "80", "into the result and the memory");
    c.press("APPLY");
    CHECK(c.r.p.getStrumNoteLength() == 80, "APPLY writes it into the song");
    // the list of patterns has the same slider
    panel.openPicker(0); pump(30);
    CHECK(panel.picker.isVisible() && panel.picker.length.getValue() == 80.0, "the list shows the same value");
    CHECK(panel.picker.view.getBottom() <= panel.picker.length.getY() && panel.picker.length.getBottom() <= panel.picker.getHeight(), "below the cards");
    panel.picker.length.setValue(20.0); pump(20);
    CHECK(panel.noteLength.getValue() == 20.0 && c.panel().preview().noteLength == 20, "one value, two sliders");
    // it changes what sounds at this moment
    const auto shortTape = panel.rhythmTape(PnordeStrum::pack(named("HOUSE"), 0));
    panel.picker.length.setValue(100.0); pump(20);
    const auto longTape = panel.rhythmTape(PnordeStrum::pack(named("HOUSE"), 0));
    const auto lengths = [](const PnordeHearLoop::Loop& tape) { Collector all; for (const auto& e : tape.events) if (e.code < 128) all.add(e.beat, e.on, e.code, e.value); return mean(all.done(tape.length)); };
    CHECK(lengths(longTape) > 2.0 * lengths(shortTape), "HOUSE: " << lengths(shortTape) << " -> " << lengths(longTape) << " beats");
    panel.hearRhythm(named("HOUSE")); pump(20);
    CHECK(panel.sounding == PnordeComposerPanel::aRhythm, "a pattern plays");
    panel.picker.length.setValue(0.0); pump(20);
    CHECK(panel.sounding == PnordeComposerPanel::aRhythm && panel.heardPattern == named("HOUSE"), "and goes on while LENGTH moves");
    panel.stopPlaying(); panel.closePicker(); pump(20);
    // remembered; a composition from an older version starts natural
    {   Composer again(c.r.p.getCompositionMemory()); CHECK(again.panel().preview().noteLength == 0, "remembered with the song"); }
    {   Composer old("v=1\nseed=5\ngenre=11\nperformer=2\nkey=1\nscale=3\nhuman=30\nblocks=0,0,0,0,-1,4,,;5,0,0,0,-1,4,,"); CHECK(old.panel().preview().noteLength == PnordeStrum::lengthNatural, "an older composition: natural"); }
    // the sustain pedal goes up when the chord changes, not in the middle of a chord that is held over two bars
    int pedals = 0, longest = 0;
    for (int genre = 1; genre <= PnordeBand::genreCount && pedals < 4; ++genre)
    {
        Composer keys("v=1\nseed=5\ngenre=" + juce::String(genre) + "\nperformer=1\nmode=2\nkey=1\nscale=2\nblocks=0,0,0,0,-1,8,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,");
        const auto& result = keys.panel().preview();
        if (!result.valid || !result.pedal || result.chords.size() != 4 || !result.chords[1].held) continue;
        ++pedals; keys.press("APPLY"); pump(20);
        int row = 7; while (row < 21 && !(keys.r.p.isOptionalLaneEnabled(row) && keys.r.p.getOptionalLaneType(row) == static_cast<int>(PnordeLane::Type::sustain))) ++row;
        CHECK(row < 21, PnordeBand::genreName(genre - 1) << ": a SUSTAIN lane"); if (row >= 21) continue;
        const int bar = keys.r.p.getLaneLength(row) / 4; std::string up; for (int s = 0; s < bar * 4; ++s) if (keys.r.p.getLaneValue(row, s) == 0) up += std::to_string(s / bar + 1) + (s % bar == 0 ? " " : "! ");
        CHECK(up == "1 3 4 ", PnordeBand::genreName(genre - 1) << ": the pedal goes up in bars " << up);
        // Songs of any length and meter: wherever a chord changes the pedal goes up, in every round. (The lane has 128 steps, a song can be longer.)
        for (int meter : { 1, 2, 3, 4 })
            for (const char* chords : { "0,0,0,0,-1,8,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,;0,0,0,0,-1,8,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,;0,0,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,;9,1,0,0,-1,4,,;0,0,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,;5,0,0,0,-1,4,,",
                                        "0,0,0,0,-1,8,,;5,0,0,0,-1,8,,;7,0,0,0,-1,4,,;0,0,0,0,-1,4,,;5,0,0,0,-1,8,,;7,0,0,0,-1,4,,;0,0,0,0,-1,4,,;5,0,0,0,-1,8,," })
            {
                Composer song("v=1\nseed=5\ngenre=" + juce::String(genre) + "\nperformer=1\nmode=2\nkey=1\nscale=2\nmeter=" + juce::String(meter) + "\nblocks=" + chords);
                const auto& r = song.panel().preview(); if (!r.valid || !r.pedal) continue;
                song.press("APPLY"); pump(20); longest = std::max(longest, static_cast<int>(r.chords.size()) * (r.barSteps / std::max(1, r.perBar)));
                int lane = 7; while (lane < 21 && !(song.r.p.isOptionalLaneEnabled(lane) && song.r.p.getOptionalLaneType(lane) == static_cast<int>(PnordeLane::Type::sustain))) ++lane;
                if (lane >= 21) { CHECK(false, "a SUSTAIN lane"); continue; }
                const int steps = r.barSteps / std::max(1, r.perBar), slots = static_cast<int>(r.chords.size()), length = song.r.p.getLaneLength(lane); int missing = 0, extra = 0;
                for (int round = 0; round < 8; ++round) for (int s = 0; s < slots; ++s)
                {
                    const bool isUp = song.r.p.getLaneValue(lane, (round * slots + s) * steps % length) == 0, changes = s == 0 || !r.chords[static_cast<size_t>(s)].held;
                    missing += changes && !isUp; extra += !changes && isUp && slots * steps <= 128;
                }
                CHECK(missing == 0 && extra == 0, PnordeBand::genreName(genre - 1) << " in " << PnordeMeter::get(r.meter).name << ", " << slots << " x " << steps << " steps: the pedal is missing " << missing << " times, cuts " << extra);
            }
    }
    CHECK(pedals > 0 && longest > 128, "a genre with a pedal, and songs longer than the lane (" << longest << " steps)");
    // opening the window alone changes nothing in the song
    {
        Rig r; chordsWithStrum(r.p, named("SKANK")); r.p.setStrumNoteLength(0); r.editor->showBandPanel(); pump(30);
        CHECK(r.p.getStrumNoteLength() == 0, "looking changes nothing");
    }
    // the pictures of piano patterns get longer bars
    PnordeDiagramView::Picture a, b; static const int chord[6] { 48, 55, 60, 64, 67, 72 };
    a.set(chord, 6, PnordeChordDiagram::piano, PnordeStrum::pack(named("P AFRO"), 0)); b.set(chord, 6, PnordeChordDiagram::piano, PnordeStrum::pack(named("P AFRO"), 0), 0, 100);
    float wide = 0.0f, narrow = 0.0f; for (const auto& column : a.strip.columns) narrow += column.length; for (const auto& column : b.strip.columns) wide += column.length;
    CHECK(a.strip.columns.size() == b.strip.columns.size() && wide > narrow * 1.3f, "the picture shows it: " << narrow << " / " << wide);
    CHECK(b.set(chord, 6, PnordeChordDiagram::piano, PnordeStrum::pack(named("P AFRO"), 0), 0, 50) && !b.set(chord, 6, PnordeChordDiagram::piano, PnordeStrum::pack(named("P AFRO"), 0), 0, 50), "drawn again only when something changed");
}

// ---- d: PLAY = the song -------------------------------------------------------------------------------
// What comes out of PNORDE while PLAY runs, one time round: the DAW stands still, or it plays, too.
static std::vector<Heard> heardFromPlay(Composer& c, double beats, bool rolling, double bpm)
{
    juce::AudioBuffer<float> audio(2, 480);
    juce::MidiBuffer midi;
    auto& p = c.r.p; auto& info = c.r.head.info;
    info.setBpm(bpm); info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
    const double each = 480.0 / 48000.0 * bpm / 60.0;
    const auto block = [&](double at) { midi.clear(); info.setIsPlaying(rolling && at >= 0.0); info.setPpqPosition(std::max(0.0, at)); p.processBlock(audio, midi); };
    for (int b = 0; b < 3; ++b) block(-1.0);
    c.panel().playProgression();
    Collector all;
    for (int b = 0; b * each < beats; ++b)
    {
        block(b * each);
        for (const auto m : midi)
        {
            const auto e = m.getMessage();
            const double at = b * each + m.samplePosition / 480.0 * each;
            if (e.isNoteOnOrOff() && at < beats - 0.002) all.add(at, e.isNoteOn(), e.getNoteNumber(), e.isNoteOn() ? e.getVelocity() : 0);
        }
    }
    c.panel().stopPlaying(); block(-1.0); block(-1.0);
    return all.done(beats);
}
// For looking at a difference: PNORDE_TELL=Funk prints both lists of every song of that genre.
static bool wantsToTell(const std::string& name) { const auto who = juce::SystemStats::getEnvironmentVariable("PNORDE_TELL", {}).toStdString(); return !who.empty() && name.find(who) == 0; }
static void tell(const char* which, const std::vector<Heard>& v) { std::cout << which << ":"; for (const auto& n : v) std::cout << " " << n.note << "@" << juce::String(n.on, 3) << "-" << juce::String(n.off, 3) << "v" << n.velocity; std::cout << "\n"; }
// Two lists of notes, pitch by pitch, so that two strings struck in the same millisecond cannot change places.
// allowed: beats, louder: velocity. Returns the greatest difference in beats, -1 = other notes.
static double difference(const std::vector<Heard>& a, const std::vector<Heard>& b, const std::string& name, double allowed, int louder = 1)
{
    if (wantsToTell(name)) { std::cout << name << "\n"; tell("  first ", a); tell("  second", b); }
    CHECK(a.size() == b.size(), name << ": " << a.size() << " notes and " << b.size());
    if (a.size() != b.size()) return -1.0;
    double worst = 0.0;
    std::map<int, std::vector<Heard>> left, right; for (const auto& n : a) left[n.note].push_back(n); for (const auto& n : b) right[n.note].push_back(n);
    for (auto& [note, list] : left)
    {
        auto& other = right[note]; CHECK(other.size() == list.size(), name << ": note " << note); if (other.size() != list.size()) return -1.0;
        for (size_t i = 0; i < list.size(); ++i)
        {
            const double off = std::max(std::abs(list[i].on - other[i].on), std::abs(list[i].off - other[i].off));
            worst = std::max(worst, off);
            CHECK(off < allowed && std::abs(list[i].velocity - other[i].velocity) <= louder, name << ": note " << note << " at " << list[i].on << ".." << list[i].off << " velocity " << list[i].velocity
                  << " and " << other[i].on << ".." << other[i].off << " velocity " << other[i].velocity);
        }
    }
    return worst;
}
// The same composition twice: from the tape of PLAY, and from the lanes after APPLY while the DAW plays.
// Every genre, chords alone and beside a melody: PLAY and the song must be the same, note for note, with everything a
// hand does. The genres share out the lengths, meters, LOCK settings and amounts of HUMAN between them.
static void playIsTheSong(int part, int parts)
{
    static const char* const own = "\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,2,,;7,0,0,0,-1,2,,;7,0,0,0,-1,4,,;0,0,0,0,-1,4,,";      // one chord twice in a row
    int songs = 0; double worst = 0.0, worstPlay = 0.0; size_t all = 0;
    for (int genre = part; genre < PnordeBand::genreCount; genre += parts)
        for (int mode : { int(PnordeBand::chordsOnly), int(PnordeBand::chordsAndMelody) })
        {
            const int turn = genre + (mode == PnordeBand::chordsOnly ? 0 : 1), meter = turn % 4 == 3 ? 1 + turn / 4 % (PnordeMeter::count - 1) : 0;
            Composer c("v=1\nseed=" + juce::String(genre * 31 + 5) + "\ngenre=" + juce::String(genre + 1) + "\nperformer=1\nmode=" + juce::String(mode + 1)
                       + "\nkey=1\nscale=2\nhuman=" + juce::String(turn % 5 * 15) + "\nlength=" + juce::String(turn % 3 * 50) + "\nmeter=" + juce::String(meter + 1) + (meter == 0 ? own : ""));
            c.r.p.setStrumLock(turn % 7 == 6 ? 1 : 0); c.r.p.setStrumFeel(turn % 2 ? 100 : 140);
            const auto& result = c.panel().preview();
            CHECK(result.valid && result.meter == meter, PnordeBand::genreName(genre) << ": there is a song in " << PnordeMeter::get(meter).name); if (!result.valid) continue;
            const auto tape = PnordeMidiExport::hearLoop(result, 120.0, c.panel().hands(), true, false);
            Collector played; for (const auto& e : tape.events) if (e.code < 128) played.add(e.beat, e.on, e.code, e.value);
            auto want = played.done(tape.length);
            // the button PLAY plays exactly this tape, at any tempo, with the DAW running or not
            for (bool rolling : { false, true })
            {
                const double bpm = rolling ? 93.7 : 151.3;
                const auto other = PnordeMidiExport::hearLoop(result, bpm, c.panel().hands(), true, false);        // the strings of a strum are milliseconds apart
                Collector real; for (const auto& e : other.events) if (e.code < 128 && e.beat < other.length - 0.002) real.add(e.beat, e.on, e.code, e.value);
                c.r.head.info.setBpm(bpm); c.panel().tempo = [bpm] { return bpm; };
                if (mode == PnordeBand::chordsOnly)
                    worstPlay = std::max(worstPlay, difference(real.done(other.length), heardFromPlay(c, other.length, rolling, bpm), std::string(PnordeBand::genreName(genre)) + (rolling ? ": PLAY while the DAW plays" : ": PLAY"), 0.002));
            }
            c.r.head.info.setBpm(120.0); c.panel().tempo = [] { return 120.0; };
            c.press("APPLY"); pump(20);
            if (mode == PnordeBand::chordsAndMelody) for (int s = 0; s < 128; ++s) c.r.p.setStepEnabled(s, false);          // only the chords
            auto is = Player(c.r).run(tape.length);
            ++songs; all += want.size();
            const auto name = std::string(PnordeBand::genreName(genre)) + (mode == PnordeBand::chordsOnly ? " chords" : " both") + " length " + std::to_string(result.noteLength) + " human " + std::to_string(result.humanise) + " in " + PnordeMeter::get(meter).name + (c.r.p.getStrumLock() ? " lock step" : "");
            worst = std::max(worst, difference(want, is, name + ": PLAY and the song", 0.012));
        }
    std::cout << songs << " songs, " << all << " notes: PLAY and the song differ by " << worst * 500.0 << " ms at most, PLAY and its tape by " << worstPlay * 640.0 << " ms\n";
}

// Pictures only: LENGTH on the STRUM page, in the list of patterns and in the GUIDE.
static const char* guitarSong = "v=1\nseed=5\ngenre=4\nperformer=2\nkey=10\nscale=4\nselected=0\ncomplexity=60\nblocks=9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,;2,1,0,0,-1,4,,;7,0,0,0,-1,4,,";
static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    const auto save = [&](Composer& c, const juce::String& name)
    {
        pump(60); const auto image = c.r.editor->createComponentSnapshot(c.r.editor->getLocalBounds(), true, 1.0f);
        const auto file = folder.getChildFile("v0131_" + name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out);
    };
    for (const int theme : { 0, 3, 12 })
    {
        const auto end = "_" + juce::String(theme);
        for (const bool piano : { true, false })
        {
            Composer c(piano ? pianoPop : guitarSong, theme); c.press("3  STRUM"); pump(30); save(c, (piano ? "strum_piano" : "strum_guitar") + end);
            if (piano && theme == 0) { c.r.editor->setSize(960, 760); save(c, "strum_small" + end); c.r.editor->setSize(1500, 900); }
            c.press("GUIDE"); pump(30);
            auto& guide = *c.panel().guide;
            for (int i = 0; i < static_cast<int>(guide.all().size()); ++i) if (juce::String(guide.all()[static_cast<size_t>(i)].title).contains("CHOPPED")) { guide.show(i); save(c, (piano ? "guide_piano" : "guide_guitar") + end); }
            guide.finish(); c.panel().openPicker(0); pump(30); save(c, (piano ? "list_piano" : "list_guitar") + end);
            c.panel().noteLength.setValue(0.0); save(c, (piano ? "list_piano_short" : "list_guitar_short") + end);
        }
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    juce::String only; int part = 1, parts = 1;
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String(argv[i]) == "--pictures" && i + 1 < argc) { pictures(juce::File(juce::String::fromUTF8(argv[i + 1]))); return failures == 0 ? 0 : 1; }
        if (juce::String(argv[i]) == "--only" && i + 1 < argc) only = argv[++i];
        else if (juce::String(argv[i]) == "--part" && i + 2 < argc) { part = juce::jmax(1, std::atoi(argv[i + 1])); parts = juce::jmax(1, std::atoi(argv[i + 2])); i += 2; }
    }
    const auto wanted = [&](const char* group) { return only.isEmpty() || only == group; };
    if (wanted("a")) theEngine();
    if (wanted("b")) theSongs();
    if (wanted("c")) theWindow();
    if (wanted("d")) playIsTheSong(part - 1, parts);
    if (failures == 0) std::cout << "PASS: v0.13.1 note length\n";
    else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
