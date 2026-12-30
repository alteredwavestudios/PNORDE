// ============================================================================
// PNORDE - OPTIONAL JUCE PROGRAM STATE INTEGRATION TEST (WINDOWS)
// ============================================================================
// Why is this different from the other tests?
//
// The earlier C++ tests exercise individual calculations. They cannot tell
// whether loading a whole Ableton project works, because that requires JUCE's
// actual AudioProcessor and AudioProcessorValueTreeState (APVTS) objects.
//
// This executable creates REAL PNORDE processors in memory (without Ableton),
// stores different patterns in the four Quick Programs, serialises the bank,
// loads it into another instance, then visits all four programs again.
//
// Tests are OPT-IN (PNORDE_BUILD_PROGRAM_STATE_TESTS=ON) so the default VST3
// build remains unchanged. A real Ableton test is still needed afterwards.
// ============================================================================

#include "../Source/PluginProcessor.h"
#include "../Source/PnordeStateLimits.h"
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>

namespace
{
// "require" means "stop the test and say what failed if this is false".
void require(bool condition, const std::string& message)
{
    if (!condition) throw std::runtime_error(message);
}

void checkProgram(PolyrhythmMIDIProcessor& processor, int index,
                  int expectedPitch, int expectedChance, int expectedRotation, bool expectedPitchEnabled)
{
    processor.selectProgram(index);
    require(processor.getSelectedProgram() == index,
            "Quick Program selection did not commit: " + std::to_string(index + 1));
    require(processor.getLaneValue(1, 0) == expectedPitch,
            "Wrong PITCH value in Quick Program " + std::to_string(index + 1));
    require(processor.getCellProbability(1, 0) == expectedChance,
            "Wrong cell probability in Quick Program " + std::to_string(index + 1));
    require(processor.getLaneRotation(1) == expectedRotation,
            "Wrong non-destructive rotation in Quick Program " + std::to_string(index + 1));
    require(processor.getPitchCellEnabled(0) == expectedPitchEnabled,
            "Wrong PITCH ON/OFF flag in Quick Program " + std::to_string(index + 1));
    const PnordeChordBuilderState::Recipe recipe {
        int(PnordeChordBuilder::Quality::Dominant7), index,
        PnordeAdvancedVoicings::GuitarComp, -1, 0
    };
    require(processor.getChordBuilderRecipe(0)==PnordeChordBuilderState::encode(recipe),
            "Wrong builder settings in Quick Program " + std::to_string(index+1));
    require(processor.getChordBuilderRecipe(1)==PnordeChordBuilderState::encode(recipe),
            "Copied chord lost builder recipe in Quick Program " + std::to_string(index+1));
}

// ============================================================================
// v0.13.0: WHAT PNORDE SAVES, PNORDE MUST BE ABLE TO LOAD
// ============================================================================
// Until v0.12.0 about one song in 85 was saved correctly and refused when it was opened again (see
// PnordeStateLimits::headerBytes), and so was a song with many long strum patterns of your own
// (PnordeStateLimits::longestText). UNDO, Quick Programs and DRAG use the same loader, so they failed
// just as often. The tests below save songs of every length, the biggest possible song, and songs made
// of random settings. Each one must be accepted, and saving it again must give exactly the same song.
//
// NEW SETTING IN THE SONG? Add its setter to scramble(): then it is tested, too.

// v0.25.0: a DAW that plays, for the MUTATE lane: what it has changed is only saved when it has played and is locked.
struct Head final : juce::AudioPlayHead
{
    PositionInfo info;
    juce::Optional<PositionInfo> getPosition() const override { return info; }
};
void lockAMutation(PolyrhythmMIDIProcessor& p, int row)
{
    const bool plays = p.getPlayEnabled(), programs = p.getProgramLaneEnabled();
    p.setMutateLocked(false); p.setLaneMuted(row, false); p.setPlayEnabled(true); p.setProgramLaneEnabled(false);      // a PROGRAM lane would open another program
    Head head; head.info.setBpm(120.0); head.info.setIsPlaying(true);
    juce::AudioBuffer<float> audio(2, 4800); juce::MidiBuffer midi;
    p.setPlayHead(&head); p.prepareToPlay(48000.0, 4800);
    for (int i = 0; i < 60; ++i) { head.info.setPpqPosition(i * 0.2); midi.clear(); p.processBlock(audio, midi); }      // twelve beats
    p.setPlayHead(nullptr);
    p.setPlayEnabled(plays); p.setProgramLaneEnabled(programs); p.setMutateLocked(true);
}

// What a host does when it saves and when it opens a song.
juce::MemoryBlock saved(PolyrhythmMIDIProcessor& p) { juce::MemoryBlock m; p.getStateInformation(m); return m; }
bool loads(PolyrhythmMIDIProcessor& p, const juce::MemoryBlock& m) { return p.loadValidatedState(m.getData(), static_cast<int>(m.getSize())); }

// Which entries of two songs differ? Empty = the same song. Looks into the four Quick Programs, too.
// Not music, so not compared: how often the lanes were restarted, and two notes PNORDE keeps for itself
// (which program is open, how many columns the window shows) - a Quick Program has no say in those.
juce::String differences(const juce::MemoryBlock& a, const juce::MemoryBlock& b, const juce::String& where = {})
{
    if (a == b) return {};
    const auto x = juce::AudioProcessor::getXmlFromBinary(a.getData(), static_cast<int>(a.getSize()));
    const auto y = juce::AudioProcessor::getXmlFromBinary(b.getData(), static_cast<int>(b.getSize()));
    if (x == nullptr || y == nullptr) return where + "cannot be read";
    juce::StringArray found;
    std::set<juce::String> names;
    for (const auto* e : { x.get(), y.get() }) for (int i = 0; i < e->getNumAttributes(); ++i) names.insert(e->getAttributeName(i));
    for (const auto& n : names)
    {
        const auto one = x->getStringAttribute(n), two = y->getStringAttribute(n);
        if (one == two || n == "pn_program_slot" || (where.isNotEmpty() && n == "PnordeVisibleColumns")) continue;
        if (n.startsWith("PnordeProgramSlot"))
        {
            juce::MemoryBlock m, k; m.fromBase64Encoding(one); k.fromBase64Encoding(two);
            found.add(differences(m, k, where + "program " + juce::String(n.getTrailingIntValue() + 1) + ": "));
        }
        else found.add(where + n + " = " + one.substring(0, 70) + " | " + two.substring(0, 70));
    }
    std::map<juce::String, juce::String> values;
    for (const auto* c : x->getChildIterator()) values[c->getStringAttribute("id")] = c->getStringAttribute("value");
    for (const auto* c : y->getChildIterator())
        if (const auto id = c->getStringAttribute("id"), value = c->getStringAttribute("value"); id != "pn_reset_counter" && values[id] != value) found.add(where + id + " = " + values[id] + " | " + value);
    found.removeEmptyStrings();
    return found.joinIntoString("\n");
}

// Why was this song refused? Leaves out one entry after the other until it loads. (Looks inside the
// Quick Programs, too: a song is refused when one of its programs is.)
std::string culprit(PolyrhythmMIDIProcessor& p, const juce::MemoryBlock& song)
{
    const auto xml = juce::AudioProcessor::getXmlFromBinary(song.getData(), static_cast<int>(song.getSize()));
    if (xml == nullptr) return "it is not a song";
    std::string found;
    for (int i = 0; i < xml->getNumAttributes(); ++i)
    {
        const auto name = xml->getAttributeName(i);
        juce::XmlElement without(*xml); without.removeAttribute(name);
        juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(without, m);
        if (loads(p, m)) found += name.toStdString() + " = " + xml->getStringAttribute(name).substring(0, 300).toStdString() + "\n";
    }
    return found.empty() ? "no single entry" : found;
}

// Random numbers that are the same in every run.
struct Dice
{
    std::uint64_t s;
    int operator()(int low, int high) noexcept
    {
        s += 0x9E3779B97F4A7C15ull;
        auto z = s; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; z ^= z >> 31;
        return low + static_cast<int>(z % static_cast<std::uint64_t>(high - low + 1));
    }
    bool yes() noexcept { return (*this)(0, 1) == 1; }
    // Everything a person can type, including the letters that mean something in a saved song.
    juce::String text(int longest)
    {
        static const juce::juce_wchar letters[] { 'a', 'B', '7', ' ', '<', '>', '&', '"', '\'', '!', '?', '/', '=', ';', '|', ',', 0xe4, 0x20ac, 0x1f3b8, '-' };
        juce::String t;
        for (int n = (*this)(0, longest); n > 0; --n) t << letters[(*this)(0, 19)];
        return t;
    }
};

// Turn every setting of PNORDE to something random. The numbers go beyond what is allowed: hosts and
// old songs do that as well, and each setter must bring them back into range.
void scramble(PolyrhythmMIDIProcessor& p, Dice& d)
{
    using P = PolyrhythmMIDIProcessor;
    for (auto* parameter : p.getParameters())
        if (auto* named = dynamic_cast<juce::AudioProcessorParameterWithID*>(parameter); named != nullptr && named->paramID != "pn_program_slot")
            parameter->setValueNotifyingHost(static_cast<float>(d(0, 1000)) / 1000.0f);
    // Lanes come and go only through these three, like in the window: they never allow two of a kind.
    for (int i = 0; i < 6; ++i) { p.removeOptionalLane(d(P::baseLanes, P::laneCount - 1)); p.addOptionalLane(d(0, PnordeLane::typeCount)); p.setOptionalLaneType(d(0, P::laneCount), d(0, PnordeLane::typeCount)); }
    if (d.yes()) p.addOptionalLane(static_cast<int>(PnordeLane::Type::mutate));      // v0.25.0: more often than the others, it has most to save
    p.setRatchet({ d.yes(), d(-1, 6), d(-1, 7), d(-1, 6), d.yes(), d.yes() });
    for (int i = 0; i < 9; ++i) p.setRatchetCell(d(-1, 130), { d.yes(), d(-1, 6), d(-1, 7), d(-1, 6), d(-1, 9), d(-1, 120), d(-1, 5), d(-1, 70000) });
    for (int i = 0; i < 6; ++i) p.setLaneBegin(d(-1, 24), d(-1, 40));
    for (int row = 0; row < P::laneCount; ++row)
    {   // the length comes first: the start and the rotation are counted in steps of the lane
        p.setLaneLength(row, d(-2, 140)); p.setLaneDivision(row, d(-1, 12)); p.setLaneTiming(row, d(-1, 4)); p.setLaneStartStep(row, d(-2, 140));
        p.setLaneSwing(row, d(0, 100)); p.setLaneRotation(row, d(-200, 200)); p.setLaneDirection(row, d(-1, 5));
        if (d.yes()) p.setLaneName(row, d.text(40));
        for (int step = 0; step < P::maxSteps; ++step)
        {
            p.setLaneValue(row, step, d(-120, 140)); p.setCellProbability(row, step, d(-5, 105));
            p.setOptionalGlide(row, step, d(-5, 210));
        }
    }
    for (int slot = -1; slot <= P::optionalCount; ++slot)
    {
        p.setMacroChannel(slot, d(-1, 18)); p.setCustomCCNumber(slot, d(-1, 130)); p.setCustomCCLabel(slot, d.text(20));
        for (int step = 0; step < P::maxSteps; ++step) p.setCCTransitionMs(slot, step, d(-10, 9000));
    }
    for (int step = 0; step < P::maxSteps; ++step)
    {
        p.setStepEnabled(step, d.yes()); p.setPitchCellEnabled(step, d.yes()); p.setAftertouchGlide(step, d(-3, 230)); p.setVibratoDepth(step, d(-5, 140));
        std::array<int, P::maxChordNotes> notes {}; notes.fill(-1);
        const int count = d(0, P::maxChordNotes);
        for (int v = 0, note = d(20, 60); v < count; ++v, note += d(1, 5)) notes[static_cast<size_t>(v)] = note;
        p.setChordNotes(step, notes, count);
        p.setChordBuilderRecipe(step, d(0, 999999)); p.setChordSemitones(step, d(-30, 30)); p.setChordOctaves(step, d(-6, 6));
        p.setChordFollowOctave(step, d.yes()); p.setChordFollowScale(step, d.yes()); p.setChordMoveOctave(step, d.yes());
        if (d.yes()) p.setChordSlides(step, static_cast<std::uint64_t>(d(0, 0x3fffffff)) * static_cast<std::uint64_t>(d(1, 0x3fffffff)) & ((std::uint64_t(1) << 60) - 1));
        const int packed = d.yes() ? PnordeStrum::pack(d(-5, 420), d(-1, PnordeStrum::gridCount)) : d(-5, 20000);
        if (!PnordeStrum::isEditable(PnordeStrum::patternOf(packed))) p.setStrumStep(step, packed);   // nobody can choose a pattern of their own that does not exist
        p.setProgramLaneValue(step, d(-1, 6));
    }
    p.setChordLaneShown(d.yes()); p.setChordLaneLength(d(-1, 140)); p.setChordLaneDivision(d(-1, 12)); p.setChordLaneTiming(d(-1, 4)); p.setChordLaneStart(d(-1, 140)); p.setChordPriority(d.yes());
    p.setProgramLaneEnabled(d.yes()); p.setProgramLaneLength(d(-1, 140)); p.setProgramLaneDivision(d(-1, 12)); p.setProgramLaneTiming(d(-1, 4)); p.setProgramLaneStart(d(-1, 140)); p.setProgramLaneRotation(d(-200, 200));
    p.setStrumShown(d.yes()); p.setStrumLinked(d.yes()); p.setStrumLength(d(-1, 140)); p.setStrumDivision(d(-1, 12)); p.setStrumTiming(d(-1, 4)); p.setStrumStart(d(-1, 140));
    p.setChordDirection(d(-1, 5)); p.setStrumDirection(d(-1, 5)); p.setChordReverse(d(-1, 4)); p.setStrumBackwards(d(-1, 4));      // v0.14.0
    p.setStrumFeel(d(0, 400)); p.setStrumLock(d(-1, 3)); p.setStrumSwing(d(-5, 90)); p.setStrumHumanise(d(-5, 120)); p.setStrumGroove(d(-1, 60)); p.setStrumGrooveDepth(d(-5, 120)); p.setStrumSlides(d.yes()); p.setStrumMeter(d(-1, 30));
    p.setChordPlayMode(d(-1, 3)); p.setChordChannel(d(-1, 18)); p.setChordVelocity(d(-1, 140)); p.setVoiceBalance(d(-5, 120)); p.setKeysThru(d.yes()); p.setKeysFollowStrum(d.yes()); p.setChordInputMonitor(d.yes());
    PnordeFeel::Values feel {}; for (auto& f : feel) f = d(-1, 120);
    p.setHumanFeel(feel); p.setRenderLength(d(-1, 300), d(-1, 40));
    for (int i = 0; i < 6; ++i) p.setStringSetup(i, d(0, 300));
    p.setCompositionMemory(d.text(400)); p.setRhythmMemory(d.text(400)); p.setHppdConfig(d.text(400));
    p.setVibesMode(d(-1, 12)); p.setVibesBleed(d(-5, 120)); p.setHypnosis(d(-5, 250)); p.setHppdFps(d(0, 90)); p.setPsychedelicEnabled(d.yes()); p.setPsychedelicIntensity(d(-5, 60)); p.setVisualGlowEnabled(d.yes());
    p.setDarknessPercent(d(-5, 120)); p.setThemeIndex(d(-1, 40)); p.setAnimationsEnabled(d.yes()); p.setScrollFadesEnabled(d.yes()); p.setTooltipsEnabled(d.yes()); p.setExperimentalLightsEnabled(d.yes());
    p.setMicroOutputMode(d(-1, 4)); p.setExperimentalPolyPressure(d.yes()); p.setOutputMode(d(-1, 6)); p.setMpeMembers(d(0, 20)); for (int f = 0; f < P::exFieldCount; ++f) p.setExpressValue(f, d(-20, 140));
    p.setDefaultMidiChannel(d(-1, 20)); p.setGlobalOctave(d(-5, 5)); p.setGlobalClockIndex(d(-1, 12)); p.setBendRangeIndex(d(-1, 9)); p.setGlobalReverse(d.yes());
    p.setKey(d(-1, 13));
    do p.setScale(d(-1, 200)); while (PnordeTunings::replacementFor(p.getScale()) != p.getScale());   // removed scales become others when a song is loaded
    p.setManualTempoEnabled(d.yes()); p.setManualTempoBpm(d(-10, 400)); p.setPlayEnabled(d.yes());
    p.setVisibleColumns(d(0, 40)); p.setEditorSize(d(300, 4000), d(300, 3000));
    // v0.25.0: every Nth time, early or late, MUTATE, KEYS: MOVE. (The mutes and LOCK are parameters, see the first lines.)
    for (int row = 0; row <= P::laneCount; ++row) { const bool any = d.yes(); for (int step = 0; step < P::maxSteps; ++step) p.setCellRounds(row, step, any && d.yes() ? d(-5, 2600) : 0); }
    { const bool any = d.yes(); for (int step = 0; step < P::maxSteps; ++step) p.setStepNudge(step, any ? d(-60, 60) : 0); }
    p.setMutateTargets(d.yes() ? PnordeMutate::usualTargets : d(-1, 0x1ffffff)); p.setMutateSeed(d(-1, 2000000)); if (d.yes()) p.setKeysMove(PnordeKeysMove::Settings::from(d(0, 31)));
    // v0.25.1: with the DAW, a held key, MATCH KEY, its exceptions, and the scales the chords come from
    p.setPlayback(d(0, 3)); p.setChordMatch(d.yes()); for (int i = 0; i < 6; ++i) p.setChordFollowScale(d(0, PolyrhythmMIDIProcessor::maxSteps - 1), d.yes()); if (d.yes()) p.beforeScaleTurns();
    // v0.25.2: CHORD and STRUM have a chance and turns, too, and their strips can stand below any lane
    // (dice of their own, so the songs of the older versions stay as they were)
    static int nth = 0; Dice more { static_cast<std::uint64_t>(2520 + nth++) };
    for (int row : { P::chordRow, P::strumRow }) { const bool chance = more.yes(), turns = more.yes(); for (int step = 0; step < P::maxSteps; ++step) { p.setCellProbability(row, step, chance ? more(-5, 105) : 100); p.setCellRounds(row, step, turns && more.yes() ? more(-5, 2600) : 0); } }
    if (more.yes()) { const int strum = more(-2, 30), bass = more(-2, 30); p.setStripPlaces(strum, bass, more.yes()); }
    if (const int row = p.getMutateRow(); row >= 0 && d.yes()) { for (int step = 0; step < P::maxSteps; ++step) p.setLaneValue(row, step, d(30, PnordeMutate::most)); lockAMutation(p, row); }
    for (int i = 0; i < 8; ++i) { p.moveDisplayRow(d(P::baseLanes, P::laneCount), d(P::baseLanes, P::laneCount)); p.moveVisualLaneBefore(d(0, P::visualLaneCount), d(0, P::visualLaneCount)); p.moveVisualLaneAfter(d(0, P::visualLaneCount), d(0, P::visualLaneCount)); }
}

// 1. The length of a song is a number in its first bytes. Whatever the number is, the song must load.
void everyLength()
{
    PolyrhythmMIDIProcessor from, into;
    std::set<int> lengths;
    const auto lastByte = [](size_t bytes) { return static_cast<int>((bytes - 9) & 255); };
    for (int n = 0; n < 256; ++n)
    {
        from.setCompositionMemory("v=1\nway=" + juce::String::repeatedString("x", n));   // one letter longer each time
        from.setLaneValue(1, 0, n % 101);
        const auto song = saved(from);
        lengths.insert(lastByte(song.getSize()));
        require(loads(into, song), "A song of " + std::to_string(song.getSize()) + " bytes was refused");
        // The Quick Programs are songs inside the song, with a length of their own.
        into.selectProgram(1); require(into.getSelectedProgram() == 1, "Quick Program 2 cannot be opened");
        into.selectProgram(0); require(into.getSelectedProgram() == 0, "Quick Program 1 cannot be opened again, letters: " + std::to_string(n));
        require(into.getLaneValue(1, 0) == n % 101, "Quick Program 1 came back with other notes");
    }
    // The two lengths that were refused: the byte 0x3C ('<') at the end of the number and in the middle of it.
    const auto song = saved(from);
    for (const bool inside : { false, true })
        for (const int wanted : { 0x5803C, 0x53C00, 0x53C21, 0x53C2F, 0x53C3C, 0x53C3F, 0x63C3C })      // v0.25.0: longer, a song has more settings now
        {
            auto xml = juce::AudioProcessor::getXmlFromBinary(song.getData(), static_cast<int>(song.getSize()));
            const auto target = inside ? xml->getStringAttribute("PnordeProgramSlot1") : juce::String();
            juce::MemoryBlock scene, made;
            if (inside) { scene.fromBase64Encoding(target); xml = juce::AudioProcessor::getXmlFromBinary(scene.getData(), static_cast<int>(scene.getSize())); }
            const auto size = [&] { juce::AudioProcessor::copyXmlToBinary(*xml, made); return static_cast<int>(made.getSize()) - 9; };
            const int aim = inside ? (wanted & 0xffff) + 0x10000 : wanted;
            juce::String filler; int now = size();
            for (int k = 0; now < aim && k < 8; ++k) { const int more = std::min(60000, aim - now - (static_cast<int>(juce::String("Filler0").length()) + 4)); if (more < 0) break; xml->setAttribute("Filler" + juce::String(k), juce::String::repeatedString("f", more)); now = size(); }
            require(now == aim, "The test could not make a song of " + std::to_string(aim) + " letters, only " + std::to_string(now));
            if (inside)
            {
                auto outer = juce::AudioProcessor::getXmlFromBinary(song.getData(), static_cast<int>(song.getSize()));
                outer->setAttribute("PnordeProgramSlot1", made.toBase64Encoding());
                juce::AudioProcessor::copyXmlToBinary(*outer, made);
            }
            require(loads(into, made), std::string(inside ? "A Quick Program" : "A song") + " with " + std::to_string(aim) + " letters was refused");
            if (inside) { into.selectProgram(1); require(into.getSelectedProgram() == 1, "That Quick Program cannot be opened"); into.selectProgram(0); }
        }
    require(lengths.size() > 200, "The songs were not different enough in length: " + std::to_string(lengths.size()));
}

// 2. Everything as long as PNORDE lets it be: 16 strum patterns of your own, 12 of this song, all memories.
void theBiggestSong()
{
    auto& mine = PnordeStrum::userBank();   // in memory only: the file with the person's own patterns is never written here
    std::array<PnordeStrum::UserSlot, PnordeStrum::userCount> before {};
    for (int i = 0; i < PnordeStrum::userCount; ++i) before[static_cast<size_t>(i)] = mine.get(i);
    const auto longPattern = [](int number)
    {
        PnordeStrum::UserSlot slot; slot.used = true; slot.grid = 1 + number % (PnordeStrum::gridCount - 1); slot.swing = 0.62f; slot.strumMs = 33.5f; slot.family = number % PnordeStrum::familyCount;
        (juce::String("A NAME AS LONG AS IT CAN BE ") + juce::String(10 + number)).copyToUTF8(slot.name, sizeof(slot.name));
        juce::String score; while (score.length() < PnordeStrum::userScoreSize - 8) score << (score.length() % 3 == 0 ? "D " : "U ");
        score.copyToUTF8(slot.score, sizeof(slot.score));
        return slot;
    };
    std::string problem;
    juce::MemoryBlock song;
    {
        PolyrhythmMIDIProcessor from;
        for (int i = 0; i < PnordeStrum::userCount; ++i) mine.set(i, longPattern(i));
        for (int i = 0; i < PnordeStrum::songCount; ++i) if (from.makeSongPattern(longPattern(i)) < 0) problem = "No room for a pattern of this song";
        for (int program = 0; program < 4; ++program)
        {
            from.selectProgram(program);
            if (from.getSelectedProgram() != program) problem = "A full Quick Program cannot be opened: " + std::to_string(program + 1);
            const auto full = [](const char* letters) { return juce::String::repeatedString(letters, 20000); };
            from.setCompositionMemory(full("m")); from.setRhythmMemory(full("r")); from.setHppdConfig(full("h"));
            for (int row = 0; row < PolyrhythmMIDIProcessor::laneCount; ++row) from.setLaneName(row, full("N"));
            for (int step = 0; step < PolyrhythmMIDIProcessor::maxSteps; ++step)
            {
                std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> notes {}; notes.fill(-1);
                for (int v = 0; v < PolyrhythmMIDIProcessor::maxChordNotes; ++v) notes[static_cast<size_t>(v)] = 100 + v;
                from.setChordNotes(step, notes, PolyrhythmMIDIProcessor::maxChordNotes);
                from.setChordSlides(step, (std::uint64_t(1) << 60) - 1);
            }
            // v0.25.0: every cell has wishes of its own, and MUTATE has changed every single one of them and is locked
            if (from.getMutateRow() < 0) from.addOptionalLane(static_cast<int>(PnordeLane::Type::mutate));
            const int mutate = from.getMutateRow();
            if (mutate < 0) problem = "No MUTATE lane in the biggest song";
            for (const int kind : { 7, 1, 2, 3, 4, 5, 6, 0, 0, 0, 0, 0, 0, 0, 0 }) from.addOptionalLane(kind);      // every lane there is room for
            from.setChordLaneShown(true); from.setStrumShown(true); from.setStrumLinked(false); from.setChordLaneLength(PolyrhythmMIDIProcessor::maxSteps); from.setStrumLength(PolyrhythmMIDIProcessor::maxSteps);
            for (int row = 0; row < PolyrhythmMIDIProcessor::probabilityRows; ++row)
                for (int step = 0; step < PolyrhythmMIDIProcessor::maxSteps; ++step) { from.setCellRounds(row, step, PnordeRounds::make(8, 0x81)); if (row > PolyrhythmMIDIProcessor::laneCount) from.setCellProbability(row, step, 99); }
            from.setStripPlaces(3, 5, true);      // v0.25.2
            for (int row = 0; row < PolyrhythmMIDIProcessor::laneCount; ++row)
            {
                from.setLaneLength(row, PolyrhythmMIDIProcessor::maxSteps);
                for (int step = 0; step < PolyrhythmMIDIProcessor::maxSteps; ++step) if (row != mutate) from.setLaneValue(row, step, (step * 37 + row * 11) % 100);
            }
            for (int step = 0; step < PolyrhythmMIDIProcessor::maxSteps; ++step) { from.setStepNudge(step, -45); if (mutate >= 0) from.setLaneValue(mutate, step, PnordeMutate::most); }
            from.setMutateTargets(PnordeMutate::allTargets); from.setMutateSeed(PnordeLimits::mutateSeed.highest);
            if (mutate >= 0) lockAMutation(from, mutate);
            int changed = 0; for (int target = 0; target < PnordeMutate::targetCount; ++target) for (int cell = 0; cell < PolyrhythmMIDIProcessor::maxSteps; ++cell) changed += from.getMutation(target, cell) != PnordeMutate::asWritten;
            std::cout << changed << (program < 3 ? ", " : " cells changed by MUTATE. ");
            if (changed < 1500) problem = "MUTATE has changed only " + std::to_string(changed) + " cells of the biggest song";
        }
        song = saved(from);
    }
    {
        PolyrhythmMIDIProcessor into;
        std::cout << "The biggest song: " << song.getSize() / 1024 << " KB\n";
        if (problem.empty() && !loads(into, song)) problem = "The biggest song was refused";
        for (int program = 0; program < 4 && problem.empty(); ++program) { into.selectProgram(program); if (into.getSelectedProgram() != program) problem = "The biggest song: Quick Program " + std::to_string(program + 1) + " cannot be opened"; }
        if (problem.empty()) { into.selectProgram(3); if (const auto d = differences(song, saved(into)); d.isNotEmpty()) problem = "The biggest song came back changed:\n" + d.substring(0, 1500).toStdString(); }
    }
    for (int i = 0; i < PnordeStrum::userCount; ++i) mine.set(i, before[static_cast<size_t>(i)]);
    require(problem.empty(), problem);
}

// 3. Songs made of random settings, all four Quick Programs different.
void randomSongs(int songs)
{
    PolyrhythmMIDIProcessor from, into;
    Dice dice { 13 };
    for (int n = 0; n < songs; ++n)
    {
        from.selectProgram(n % 4);
        require(from.getSelectedProgram() == n % 4, "Random song " + std::to_string(n) + ": Quick Program " + std::to_string(n % 4 + 1) + " cannot be opened");
        scramble(from, dice);
        const auto song = saved(from);
        if (!loads(into, song)) require(false, "Random song " + std::to_string(n) + " was refused, because of:\n" + culprit(into, song));
        const auto d = differences(song, saved(into));
        require(d.isEmpty(), "Random song " + std::to_string(n) + " came back changed:\n" + d.substring(0, 2500).toStdString());
    }
}

// 4. BACK TO NORMAL (v0.14.1). Some settings are only written into the song when they are not at their
// normal value. Until v0.14.0 the old entry stayed in a song that was opened, set back to normal and
// saved: 7/8 set back to 4/4 was 7/8 again the next time. This test looks for every entry of that kind
// by itself. It fails when one of them is not in the list below or does not go away.
//
// NEW SETTING THAT IS ONLY WRITTEN WHEN IT IS USED? Add one line here: its name and how it gets normal.
using Entries = std::set<juce::String>;
Entries entriesOf(const juce::MemoryBlock& song)
{
    Entries names;
    if (const auto xml = juce::AudioProcessor::getXmlFromBinary(song.getData(), static_cast<int>(song.getSize())))
        for (int i = 0; i < xml->getNumAttributes(); ++i) names.insert(xml->getAttributeName(i));
    names.erase("pn_program_slot");      // PNORDE's own note about the open program (see differences())
    return names;
}
// Tells everything that is wrong at once, every sentence only one time.
struct Problems
{
    std::set<std::string> all;
    void check(bool fine, const std::string& problem) { if (!fine) all.insert(problem); }
    void tell() const { std::string text; for (const auto& t : all) text += "\n  " + t; require(all.empty(), "Back to normal:" + text); }
};
PnordeStrum::UserSlot aStrum(const char* name)
{
    PnordeStrum::UserSlot slot; slot.used = true; slot.grid = 1; slot.strumMs = 12.0f;
    juce::String(name).copyToUTF8(slot.name, sizeof(slot.name)); juce::String("D . D U . U D U").copyToUTF8(slot.score, sizeof(slot.score));
    return slot;
}
// (A whole PNORDE is too big to have several of them on the stack, so they are made with "new" here.)
struct Pnorde
{
    std::unique_ptr<PolyrhythmMIDIProcessor> owner = std::make_unique<PolyrhythmMIDIProcessor>();
    PolyrhythmMIDIProcessor& p = *owner;
};
void backToNormal(int songs)
{
    using P = PolyrhythmMIDIProcessor;
    std::map<juce::String, std::function<void(P&)>> normal {
        { "PnordeChordSlides",       [](P& p) { for (int i = 0; i < P::maxSteps; ++i) p.setChordSlides(i, 0); } },
        { "PnordeChordDirection",    [](P& p) { p.setChordDirection(0); } },
        { "PnordeStrumDirection",    [](P& p) { p.setStrumDirection(0); } },
        { "PnordeChordReverse",      [](P& p) { p.setChordReverse(P::undecided); } },
        { "PnordeStrumBackwards",    [](P& p) { p.setStrumBackwards(0); } },
        { "PnordeStrumStepsNew",     [](P& p) { for (int i = 0; i < P::maxSteps; ++i) p.setStrumStep(i, 0); } },
        { "PnordeSongStrums",        [](P& p) { for (int i = 0; i < PnordeStrum::songCount; ++i) p.deleteSongPattern(PnordeStrum::songFirst + i); } },
        { "PnordeCompositionMemory", [](P& p) { p.setCompositionMemory({}); } },
        { "PnordeRhythmMemory",      [](P& p) { p.setRhythmMemory({}); } },
        { "PnordeStringSetup",       [](P& p) { for (int i = 0; i < 6; ++i) p.setStringSetup(i, 0); } },
        { "PnordeStrumMeter",        [](P& p) { p.setStrumMeter(0); } },
        { "PnordeRenderLength",      [](P& p) { p.setRenderLength(4, 0); } },
        { "PnordeRatchet",           [](P& p) { p.setRatchet({}); } },
        { "PnordeRatchetCells",      [](P& p) { p.clearRatchetCells(); } },
        { "PnordeLaneBegins",        [](P& p) { for (int r = 0; r <= P::chordRow; ++r) p.setLaneBegin(r, 0); } },
        // v0.25.0
        { "PnordeStepNudge",         [](P& p) { for (int i = 0; i < P::maxSteps; ++i) p.setStepNudge(i, 0); } },
        { "PnordeKeysMove",          [](P& p) { PnordeKeysMove::Settings s; s.chords = p.getKeysMove().chords; p.setKeysMove(s); } },
        { "PnordeMutateRow",         [](P& p) { if (p.getMutateRow() >= 0) p.removeOptionalLane(p.getMutateRow()); } },
        { "PnordeMutateCells",       [](P& p) { if (p.getMutateRow() >= 0) p.removeOptionalLane(p.getMutateRow()); } },
        { "PnordeMutateLanes",       [](P& p) { p.setMutateTargets(PnordeMutate::usualTargets); } },
        { "PnordeMutateSeed",        [](P& p) { p.setMutateSeed(1); } },
        { "PnordeMutateNow",         [](P& p) { p.restoreMutation(); } },
        // v0.25.1
        { "PnordeKeysChords",        [](P& p) { auto s = p.getKeysMove(); s.chords = 0; p.setKeysMove(s); } },
        { "PnordePlayback",          [](P& p) { p.setPlayback(0); } },
        { "PnordeChordMatch",        [](P& p) { p.setChordMatch(false); } },
        { "PnordeChordExceptions",   [](P& p) { for (int i = 0; i < P::maxSteps; ++i) p.setChordOwnFollow(i, p.getChordOwnFollow(i)); } },
        { "PnordeChordFrom",         [](P& p) { p.setChordMatch(false); for (int i = 0; i < P::maxSteps; ++i) p.setChordFollowScale(i, false); } },
        { "PnordeChordMatchFrom",    [](P& p) { p.setChordMatch(false); for (int i = 0; i < P::maxSteps; ++i) p.chordWrittenIn(i, 0); } },
    };
    // v0.25.2
    normal["PnordeStripPlaces"] = [](P& p) { p.setStripPlaces(P::chordRow, P::chordRow, false); };
    for (int row : { P::chordRow, P::strumRow }) normal["PnordeProbability" + juce::String(row)] = [row](P& p) { for (int i = 0; i < P::maxSteps; ++i) p.setCellProbability(row, i, 100); };
    for (int row = 0; row < P::probabilityRows; ++row) normal["PnordeRounds" + juce::String(row)] = [row](P& p) { for (int i = 0; i < P::maxSteps; ++i) p.setCellRounds(row, i, PnordeRounds::everyTime); };
    Entries always, seen;
    { Pnorde fresh; always = entriesOf(saved(fresh.p)); }
    Dice dice { 14 };
    int checked = 0;
    Problems problems;
    for (int n = 0; n < songs; ++n)
    {
        juce::MemoryBlock song;
        { Pnorde from; scramble(from.p, dice); require(from.p.makeSongPattern(aStrum("ONLY HERE")) >= 0, "No room for a pattern of this song"); song = saved(from.p); }
        Entries special;
        for (const auto& name : entriesOf(song))
            if (always.count(name) == 0 || normal.count(name) == 1)      // (a new PNORDE writes PnordeChordReverse, an old song has none)
            {
                require(normal.count(name) == 1, name.toStdString() + " is only saved when it is used, but this test does not know how it gets normal again. Add it to the list");
                special.insert(name);
            }
        seen.insert(special.begin(), special.end());
        Pnorde one, two;     // the same two for every setting: what is left from the one before must not matter
        P& again = one.p; P& third = two.p;
        for (const auto& name : special)
        {
            const auto what = name.toStdString();
            require(loads(again, song), "Back to normal: the song was refused");
            normal.at(name)(again);
            const auto after = saved(again);
            problems.check(entriesOf(after).count(name) == 0, what + " set back to normal is still in the song");
            require(loads(third, after), what + " set back to normal: the song was refused");
            problems.check(entriesOf(saved(third)).count(name) == 0, what + " is back after the song was opened again");
            // Nothing else may change (deleting strums also empties the STRUM steps that used them).
            for (const auto& line : juce::StringArray::fromLines(differences(song, after)))
                problems.check(line.startsWith(name) || line.startsWith("program ") || (line.startsWith("PnordeStrumSteps") && (name == "PnordeStrumStepsNew" || name == "PnordeSongStrums"))
                                   || (name == "PnordeLaneBegins" && line.contains("LaneStart"))      // v0.23.0: the start of a lane goes along with its beginning
                                   || name == "PnordeMutateRow" || name == "PnordeMutateCells"         // v0.25.0: the whole lane is gone, the ones below it move up
                                   || (name == "PnordeChordFrom" && (line.startsWith("PnordeChordMatch = ") || line.startsWith("PnordeChordOptions")))      // v0.25.1: a chord forgets its scale when it stops going along
                                   || (name == "PnordeChordMatchFrom" && (line.startsWith("PnordeChordMatch = ") || line.startsWith("PnordeChordFrom")))
                                   || (name == "PnordeMutateLanes" && line.startsWith("PnordeMutateNow")),      // a lane that is taken out plays what you wrote
                       
                        what + " set back to normal also changed " + line.substring(0, 200).toStdString());
            // The same through a Quick Program and back.
            const int here = again.getSelectedProgram(), there = (here + 1) % 4;
            again.selectProgram(there); again.selectProgram(here);
            problems.check(again.getSelectedProgram() == here && entriesOf(saved(again)).count(name) == 0, what + " is back after another Quick Program");
            ++checked;
        }
        // Everything back to normal at once: the entries every PNORDE has, and no others.
        require(loads(again, song), "Back to normal: the song was refused");
        for (const auto& [name, set] : normal) set(again);
        const auto left = entriesOf(saved(again));
        for (const auto& name : left) problems.check(always.count(name) == 1, "Everything set back to normal, but the song still has " + name.toStdString());
        for (const auto& name : always) problems.check(left.count(name) == 1 || normal.count(name) == 1, "Everything set back to normal, but the song has no " + name.toStdString());
    }
    for (const auto& [name, set] : normal) require(seen.count(name) == 1, name.toStdString() + " was never tested");
    problems.tell();
    std::cout << "Back to normal: " << normal.size() << " settings, checked " << checked << " times\n";
}

// 5. The strums of a song are only taken out when somebody deleted them, not when they found no place.
void strumsWithoutAPlace()
{
    Pnorde first, second;
    auto& from = first.p; auto& reader = second.p;
    require(from.makeSongPattern(aStrum("PRECIOUS")) >= 0, "No room for a pattern of this song");
    const auto song = saved(from);
    require(loads(from, saved(reader)), "A new song was refused");      // gives its place back
    const auto text = [](PolyrhythmMIDIProcessor& p)
    { const auto m = saved(p); return juce::AudioProcessor::getXmlFromBinary(m.getData(), static_cast<int>(m.getSize()))->getStringAttribute("PnordeSongStrums"); };
    juce::MemoryBlock kept;
    {
        Pnorde other;                                        // another PNORDE uses all the places
        while (other.p.makeSongPattern(aStrum("OTHER")) >= 0) {}
        require(loads(reader, song), "The song was refused because there was no place for its strums");
        require(text(reader).contains("PRECIOUS"), "A strum that found no place was thrown out of the song");
        kept = saved(reader);
        // (a Quick Program and back keeps it, too)
        reader.selectProgram(1); reader.selectProgram(0);
        require(text(reader).contains("PRECIOUS"), "A strum that found no place was lost by a Quick Program");
    }
    require(loads(reader, kept) && text(reader).contains("PRECIOUS") && PnordeStrum::songOwners().owns(0, reader.songOwnerId()), "The strum is not back although there is a place again");
    for (int i = 0; i < PnordeStrum::songCount; ++i) reader.deleteSongPattern(PnordeStrum::songFirst + i);
    require(text(reader).isEmpty(), "A deleted strum of this song is still saved");
}

// 6. DRAG plays a copy of the song. A meter set back to 4/4 must sound like 4/4 there, too.
void dragAfterBackToNormal()
{
    const auto clip = [](int savedMeter, int meter)
    {
        Pnorde first, second;
        auto& from = first.p; auto& p = second.p;
        std::array<int, PolyrhythmMIDIProcessor::maxChordNotes> chord {}; chord.fill(-1); chord[0] = 48; chord[1] = 52; chord[2] = 55; chord[3] = 60;
        from.setChordLaneShown(true); from.setChordLaneLength(1); from.setChordNotes(0, chord, 4); from.setChordPlayMode(1);
        from.setStrumShown(true); from.setStrumHumanise(100); from.setStrumStep(0, PnordeStrum::pack(3, 0)); from.setPlayEnabled(true);
        from.setStrumMeter(savedMeter);
        require(loads(p, saved(from)), "The song for DRAG was refused");
        p.setStrumMeter(meter);
        std::string notes;
        for (const auto& e : p.renderSequence(2, 0).events) notes += std::to_string(juce::roundToInt(e.beat * 960.0)) + ":" + std::to_string(e.data[0]) + "," + std::to_string(e.data[1]) + "," + std::to_string(e.data[2]) + " ";
        return notes;
    };
    const auto four = clip(PnordeMeter::m44, PnordeMeter::m44), seven = clip(PnordeMeter::m78, PnordeMeter::m78), back = clip(PnordeMeter::m78, PnordeMeter::m44);
    require(four.size() > 100, "DRAG is empty in this test");
    require(four != seven, "4/4 and 7/8 sound the same in this test, so it proves nothing");
    require(back == four, "7/8 was set back to 4/4, but DRAG still plays 7/8");
}
}

int main()
{
    try
    {
        // JUCE creates its "message thread" here. PNORDE deliberately
        // restores Quick Programs on this thread, never from processBlock().
        juce::ScopedJuceInitialiser_GUI initialiseJuce;

        PolyrhythmMIDIProcessor original;
        const int registered = original.getParameters().size();
        std::cout << "Registered host parameters: " << registered << '\n';
        require(PnordeStateLimits::hasExpansionRoom(registered),
                "Too many automation parameters for the structural safety ceiling");

        // Give each scene visibly different data. If a change loads the wrong
        // snapshot or silently discards one, the values will not match.
        const int pitches[] = {10, 20, 30, 40};
        const int chances[] = {31, 42, 53, 64};
        const int rotations[] = {0, 1, 2, 3};
        for (int program = 0; program < 4; ++program)
        {
            original.selectProgram(program);
            require(original.getSelectedProgram() == program,
                    "Could not create Quick Program " + std::to_string(program + 1));
            original.setLaneValue(1, 0, pitches[program]);
            original.setCellProbability(1, 0, chances[program]);
            original.setLaneRotation(1, rotations[program]);
            original.setPitchCellEnabled(0, program % 2 == 0);
            // v0.7.6: construction metadata belongs to each CHORD step and
            // each Quick Program, not a single global editor preference.
            std::array<int,PolyrhythmMIDIProcessor::maxChordNotes> chord{};
            chord.fill(-1); chord[0]=48+program; chord[1]=52+program;
            chord[2]=55+program;
            original.setChordNotes(0,chord,3);
            const PnordeChordBuilderState::Recipe recipe {
                int(PnordeChordBuilder::Quality::Dominant7), program,
                PnordeAdvancedVoicings::GuitarComp, -1, 0
            };
            const int metadata=PnordeChordBuilderState::encode(recipe);
            original.setChordBuilderRecipe(0,metadata);
            require(original.copyChordStep(0,1),"CHORD copy failed");
            require(original.getChordBuilderRecipe(1)==metadata,
                    "CHORD copy did not preserve recipe");
        }

        // This is the normal AU/VST host save callback. It must store the
        // selected program AND all four musical snapshots.
        juce::MemoryBlock bank;
        original.getStateInformation(bank);
        require(!bank.isEmpty(), "Host save returned an empty data block");

        // This is the exact validated restore method used by the plugin.
        PolyrhythmMIDIProcessor restored;
        require(restored.loadValidatedState(bank.getData(),
                                             static_cast<int>(bank.getSize())),
                "VALID four-program bank rejected by state loader");
        require(restored.getSelectedProgram() == 3,
                "Saved active program was not restored");

        // Visit programs in a non-sequential order, then again in reverse.
        // This catches state leak/snap-back that a single P1->P2 test misses.
        for (int index : {0, 3, 1, 2, 0, 2, 3, 1})
            checkProgram(restored, index, pitches[index], chances[index],
                         rotations[index], index % 2 == 0);

        // Capturing NEW raw MIDI into the copied cell must invalidate an old
        // builder recipe; stale selectors must never be shown as authoritative.
        restored.selectProgram(3);
        std::array<int,PolyrhythmMIDIProcessor::maxChordNotes> replacement{};
        replacement.fill(-1); replacement[0]=48;replacement[1]=51;replacement[2]=55;
        restored.setChordNotes(1,replacement,3);
        require(restored.getChordBuilderRecipe(1)==0,
                "Raw note replacement retained a stale builder recipe");

        // v0.6.29: Play is GLOBAL, not part of any Quick Program snapshot.
        // This catches the exact P4-pauses-when-revisited bug, including
        // the optimised internal ValueTree restore path.
        restored.setPlayEnabled(false);
        restored.selectProgram(0);
        require(!restored.getPlayEnabled(),
                "Changing to P1 unexpectedly resumed playback");
        restored.setPlayEnabled(true);
        restored.selectProgram(3);
        require(restored.getPlayEnabled(),
                "Returning to P4 unexpectedly paused playback");
        restored.selectProgram(1);
        require(restored.getPlayEnabled(),
                "Another Quick Program overwrote global Play state");

        // Corrupt ONE nested scene while leaving the outer bank well-formed.
        // The state loader must validate EVERY saved program before touching
        // any current values, even programs that are not presently selected.
        auto corruptXml = std::unique_ptr<juce::XmlElement>(
            juce::AudioProcessor::getXmlFromBinary(bank.getData(),
                static_cast<int>(bank.getSize())));
        require(corruptXml != nullptr, "Could not decode freshly saved XML");
        corruptXml->setAttribute("PnordeProgramSlot1", "not_valid_base64!!");
        juce::MemoryBlock brokenBank;
        juce::AudioProcessor::copyXmlToBinary(*corruptXml, brokenBank);
        PolyrhythmMIDIProcessor protectedProcessor;
        protectedProcessor.setLaneValue(1, 0, 75);
        require(!protectedProcessor.loadValidatedState(brokenBank.getData(),
                 static_cast<int>(brokenBank.getSize())),
                "Bank with a corrupt nested scene was accepted");
        require(protectedProcessor.getLaneValue(1, 0) == 75,
                "Rejected nested scene changed the current musical pattern");

        // Corrupt PITCH mask must be rejected BEFORE replacing the existing
        // project; an invalid length must not become a half-migrated pattern.
        auto badPitchXml = std::unique_ptr<juce::XmlElement>(
            juce::AudioProcessor::getXmlFromBinary(bank.getData(),
                static_cast<int>(bank.getSize())));
        require(badPitchXml != nullptr, "Could not decode saved state to corrupt mask");
        badPitchXml->setAttribute("PnordePitchCellEnabled", "01bad");
        juce::MemoryBlock badPitchState;
        juce::AudioProcessor::copyXmlToBinary(*badPitchXml, badPitchState);
        PolyrhythmMIDIProcessor protectedPitch;
        protectedPitch.setPitchCellEnabled(0, false);
        require(!protectedPitch.loadValidatedState(badPitchState.getData(),
                static_cast<int>(badPitchState.getSize())),
                "Malformed per-step PITCH flag mask was accepted");
        require(!protectedPitch.getPitchCellEnabled(0),
                "Invalid mask changed a live PITCH flag before rejection");

        // v0.7.6: reject malformed builder metadata before changing a project.
        auto badRecipeXml=std::unique_ptr<juce::XmlElement>(
            juce::AudioProcessor::getXmlFromBinary(bank.getData(),
                static_cast<int>(bank.getSize())));
        require(badRecipeXml != nullptr, "Could not decode state for recipe safety test");
        badRecipeXml->setAttribute("PnordeChordBuilderRecipes","1,garbage");
        juce::MemoryBlock badRecipe;
        juce::AudioProcessor::copyXmlToBinary(*badRecipeXml,badRecipe);
        PolyrhythmMIDIProcessor protectedRecipe;
        protectedRecipe.setLaneValue(1,0,83);
        require(!protectedRecipe.loadValidatedState(badRecipe.getData(),
            static_cast<int>(badRecipe.getSize())),
            "Malformed builder metadata was accepted");
        require(protectedRecipe.getLaneValue(1,0)==83,
            "Bad builder metadata partially modified the loaded project");

        // Simulate the old PRE-BANK format by removing the newer bank-only
        // attributes. It should be accepted as a single-scene legacy preset.
        auto legacyXml = std::unique_ptr<juce::XmlElement>(
            juce::AudioProcessor::getXmlFromBinary(bank.getData(),
                static_cast<int>(bank.getSize())));
        require(legacyXml != nullptr, "Could not prepare legacy-style test XML");
        legacyXml->removeAttribute("PnordeProgramSelected");
        // Pre-v0.7.3 state had no per-step mute: it MUST default to all ON.
        legacyXml->removeAttribute("PnordePitchCellEnabled");
        // Older saved versions never contained construction recipes.
        legacyXml->removeAttribute("PnordeChordBuilderRecipes");
        for (int index = 0; index < 4; ++index)
            legacyXml->removeAttribute("PnordeProgramSlot" + juce::String(index));
        juce::MemoryBlock legacyState;
        juce::AudioProcessor::copyXmlToBinary(*legacyXml, legacyState);
        PolyrhythmMIDIProcessor legacyProcessor;
        require(legacyProcessor.loadValidatedState(legacyState.getData(),
                static_cast<int>(legacyState.getSize())),
                "Single-scene legacy-style state was rejected");
        require(legacyProcessor.getSelectedProgram() == 0,
                "Legacy state did not migrate to Program 1");
        require(legacyProcessor.getChordBuilderRecipe(0)==0,
                "Old preset without builder metadata didn't default to legacy mode");
        require(legacyProcessor.getPitchCellEnabled(0) &&
                legacyProcessor.getPitchCellEnabled(127),
                "Legacy state unexpectedly disabled a PITCH cell");

        // A broken/corrupted state should FAIL CLOSED (return false), WITHOUT
        // modifying existing live musical values. This is a major requirement.
        juce::MemoryBlock garbage;
        const char nonsense[] = "not a JUCE plugin state";
        garbage.append(nonsense, sizeof(nonsense));
        restored.setLaneValue(1, 0, 70);
        require(!restored.loadValidatedState(garbage.getData(),
                                             static_cast<int>(garbage.getSize())),
                "Malformed state was accepted");
        require(restored.getLaneValue(1, 0) == 70,
                "Rejected state modified a live lane");

        // The v0.6.25 parameter IDs must be unchanged by this maintenance
        // patch, especially the host-visible Quick Program automation ID.
        require(original.parameters.getParameter("pn_program_slot") != nullptr,
                "Lost pn_program_slot host automation parameter");

        everyLength();
        theBiggestSong();
        randomSongs(80);
        dragAfterBackToNormal();
        backToNormal(12);
        strumsWithoutAPlace();

        std::cout << "PASS: real JUCE save/load, four isolated programs, "
                     "pitch ON/OFF, rotation/probability, legacy migration, "
                     "invalid-state rejection, songs of every length, the "
                     "biggest song, random songs and settings that are "
                     "set back to normal\n";
        return 0;
    }
    catch (const std::exception& failure)
    {
        std::cerr << "FAIL: " << failure.what() << '\n';
        return 1;
    }
}
