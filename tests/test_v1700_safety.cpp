// v0.17.0 SAFETY: nothing PNORDE reads can harm it.
//   (no arguments)       every group, one after the other
//   --only <letters>     a the list of limits      b one wrong value at a time      c host parameters
//                        d random damage in songs  e the texts of the windows       f MIDI: files, keys, the host
//                        g strums and presets      h no internet
//   --seed <n> --rounds <n>   longer or other random runs (default: seed 1, rounds 1)
// Built with -DPNORDE_ASAN=ON the same test finds every read and write outside a list.
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include "../Source/PnordeLimits.h"
#include "../Source/PnordeSongGate.h"
#include "../Source/PnordeStrumEdit.h"
#include <cmath>
#include <set>

using Bytes = juce::MemoryBlock;
static int seedWanted = 1, rounds = 1;
struct Dice
{
    std::uint64_t s;
    explicit Dice(std::uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 12345) {}
    std::uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return static_cast<std::uint32_t>(s >> 11); }
    int below(int n) { return n <= 0 ? 0 : static_cast<int>(next() % static_cast<std::uint32_t>(n)); }
    template <typename T> const T& of(const std::vector<T>& v) { return v[static_cast<size_t>(below(static_cast<int>(v.size())))]; }
};
static const std::vector<juce::String>& nonsense()
{
    static const std::vector<juce::String> list { "nan", "NaN", "inf", "-inf", "1e999", "-1e999", "1e30", "", " ", "-", "--5", "abc", "true", "0x7FFFFFFF", "2147483647", "2147483648", "-2147483648", "-2147483649",
        "4294967295", "99999999999999999999999", "-99999999999999999999999", "3.9", "-1", "128", "129", "255", "256", "1000000", ",", ",,,,", ";;;;", "||||", "%n%s%s%n", "\xc3\xa9", "0,0", "1 2 3", "1;2;3" };
    return list;
}
static Bytes pack(const juce::XmlElement& x) { Bytes b; juce::AudioProcessor::copyXmlToBinary(x, b); return b; }
static Bytes saved(PolyrhythmMIDIProcessor& p) { Bytes b; p.getStateInformation(b); return b; }
static std::unique_ptr<juce::XmlElement> open(const Bytes& b) { return juce::AudioProcessor::getXmlFromBinary(b.getData(), static_cast<int>(b.getSize())); }
static void load(PolyrhythmMIDIProcessor& p, const Bytes& b) { p.setStateInformation(b.getData(), static_cast<int>(b.getSize())); }

// The DAW plays for some blocks, at any speed and with any block size.
static int play(PolyrhythmMIDIProcessor& p, int blocks = 12, double bpm = 120.0, double ppq = 0.0, int size = 512, juce::MidiBuffer* in = nullptr)
{
    static FakePlayHead head;
    head.info.setIsPlaying(true); head.info.setBpm(bpm); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
    p.setPlayHead(&head);
    juce::AudioBuffer<float> audio(2, juce::jmax(0, size)); juce::MidiBuffer midi; int notes = 0;
    for (int i = 0; i < blocks; ++i)
    {
        head.info.setPpqPosition(ppq); midi.clear(); if (in != nullptr && i == 1) midi = *in;
        p.processBlock(audio, midi);
        for (const auto m : midi) if (m.getMessage().isNoteOn()) { ++notes; CHECK(m.getMessage().getNoteNumber() < 128, "a note above 127"); }
        ppq += size * bpm / (60.0 * 48000.0);
    }
    return notes;
}
// Is everything PNORDE would save now inside its limits?
static void insideLimits(PolyrhythmMIDIProcessor& p, const juce::String& why)
{
    const auto xml = open(saved(p));
    if (xml == nullptr) { CHECK(false, "cannot save: " << why); return; }
    for (int i = 0; i < xml->getNumAttributes(); ++i)
    {
        const auto name = xml->getAttributeName(i), value = xml->getAttributeValue(i);
        const auto* rule = PnordeLimits::ruleFor(name.toRawUTF8());
        if (rule == nullptr) continue;
        int better = 0; juce::String mended;
        if (rule->kind == PnordeLimits::whole) CHECK(PnordeSongGate::wholeIsFine(value, rule->range, better), why << ": " << name << " = " << value);
        if (rule->kind == PnordeLimits::list) CHECK(value.isEmpty() || PnordeSongGate::listIsFine(value, *rule, mended), why << ": " << name << " = " << value.substring(0, 60));
        if (rule->kind == PnordeLimits::text) CHECK(value.length() <= rule->most, why << ": " << name << " has " << value.length() << " letters");
    }
    for (auto* child : xml->getChildIterator())
        CHECK(std::isfinite(child->getStringAttribute("value").getDoubleValue()), why << ": " << child->getStringAttribute("id") << " = " << child->getStringAttribute("value"));
}
// A song with something in every lane, as a start for damage.
static Bytes richSong()
{
    static Bytes song;
    if (!song.isEmpty()) return song;
    Composer c("v=1\nseed=77\ngenre=3\nperformer=2\nmode=3\nscale=2\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,4,0,-1,4,,");
    c.press("APPLY"); pump(10);
    auto& p = c.r.p;
    p.setRhythmMemory("v=1\nstyle=3\nseed=5\ntwist=2\npins=1201\nrows=0,1,2\ntab=1\nring=1\nrings=0:1:16:5:0:0:0:0:50:95:35:0:0:5");
    p.setLaneName(3, "my lane"); p.setKeysThru(false); p.setStrumShown(true);
    p.setPsychedelicEnabled(true); p.setHppdConfig(juce::String(PnordeHppd::Config().serialise()));
    song = saved(p);
    return song;
}

// ---- a: the list ---------------------------------------------------------------------
static void theList()
{
    std::set<std::string> names; int highestTotal = 0;
    for (const auto& r : PnordeLimits::rules())
    {
        CHECK(names.insert(r.name).second, "twice in the list: " << r.name);
        CHECK(r.range.lowest <= r.range.normal && r.range.normal <= r.range.highest && r.range.highest <= r.range.room, r.name << ": the range is upside down");
        CHECK(r.most <= r.mostRoom, r.name);
        CHECK((std::string(r.name).find('#') != std::string::npos) == (r.count > 0), r.name << ": '#' and count belong together");
        const juce::String one = juce::String(r.name).replace("#", juce::String(r.first));
        CHECK(PnordeLimits::ruleFor(one.toRawUTF8()) == &r, one << " is not found");
        if (r.count > 0) CHECK(PnordeLimits::ruleFor(juce::String(r.name).replace("#", juce::String(r.first + r.count)).toRawUTF8()) != &r, r.name << ": one too many");
        // How long can this entry get when everything is raised to its room?
        const int digits = juce::jmax(juce::String(r.range.room).length(), juce::String(r.range.lowest).length());
        const int longest = r.kind == PnordeLimits::list ? r.mostRoom * (digits + 1) : r.kind == PnordeLimits::whole ? digits : r.mostRoom;
        CHECK(longest <= PnordeStateLimits::longestText, r.name << " would not fit any more: " << longest);
        // Texts that are big today are rarely all full at once: they count with what they hold today.
        highestTotal += juce::jmax(1, r.count) * (juce::String(r.name).length() + 6 + (r.kind == PnordeLimits::text ? juce::jmin(r.mostRoom, 16384) : longest));
    }
    std::cout << names.size() << " lines, the biggest program with all the room used: " << highestTotal / 1024 << " kB of " << PnordeStateLimits::mostProgramBytes / 1024 << " kB\n";
    CHECK(highestTotal < PnordeStateLimits::mostProgramBytes, "a program would get too big");
    CHECK(5 * (PnordeStateLimits::mostProgramBytes / 3 * 4) <= PnordeStateLimits::mostSongBytes, "a song with four full programs would get too big");
    CHECK(PnordeStateLimits::longestProgram > PnordeStateLimits::mostProgramBytes / 3 * 4, "a full program would not fit as letters");
    const auto xml = open(richSong()); int entries = 0;
    for (int i = 0; i < xml->getNumAttributes(); ++i, ++entries)
        CHECK(PnordeLimits::ruleFor(xml->getAttributeName(i).toRawUTF8()) != nullptr, "PNORDE saves " << xml->getAttributeName(i) << ", but PnordeLimits.h does not know it");
    CHECK(entries * 2 < PnordeStateLimits::mostEntries, "no room for more entries: " << entries);
    std::cout << entries << " entries in a song, " << xml->getNumChildElements() << " host parameters, " << richSong().getSize() / 1024 << " kB\n";
    // a good song is not touched
    PolyrhythmMIDIProcessor p; auto tree = juce::ValueTree::fromXml(*xml); const auto before = tree.toXmlString();
    CHECK(PnordeSongGate::tidy(tree, p.parameters) == 0 && tree.toXmlString() == before, "a good song was changed");
    insideLimits(p, "a new PNORDE");
}

// ---- b: one wrong value at a time -------------------------------------------------------
static void oneWrongValue()
{
    const auto xml = open(richSong()); int songs = 0, taken = 0; Dice dice(static_cast<std::uint64_t>(seedWanted));
    PolyrhythmMIDIProcessor p;
    for (int i = 0; i < xml->getNumAttributes(); ++i)
    {
        const auto name = xml->getAttributeName(i), good = xml->getAttributeValue(i);
        const auto* rule = PnordeLimits::ruleFor(name.toRawUTF8());
        if (rule == nullptr || rule->kind == PnordeLimits::program_) continue;
        // of a row of the same entries, some are enough
        if (rule->count > 4 && dice.below(rule->count) > 3) continue;
        std::vector<juce::String> tries { juce::String(rule->range.lowest - 1), juce::String(rule->range.highest + 1), juce::String(rule->range.room), "-999999999", "99999999999999", "nan" };
        for (int k = 0; k < 2 * rounds; ++k) tries.push_back(dice.of(nonsense()));
        if (rule->kind == PnordeLimits::list)
        {   // one wrong entry in a good list, and a list that is far too long
            for (auto& t : tries) { auto parts = juce::StringArray::fromTokens(good, ",", ""); if (parts.size() > 1) { parts.set(dice.below(parts.size()), t); t = parts.joinIntoString(","); } }
            tries.push_back(juce::String::repeatedString("7,", 5000));
        }
        if (rule->kind == PnordeLimits::text) tries.push_back(juce::String::repeatedString("x", juce::jmin(60000, rule->mostRoom + 1)));
        for (const auto& t : tries)
        {
            juce::XmlElement song(*xml); song.setAttribute(name, t); ++songs;
            load(p, pack(song)); const bool read = !p.songIsUnread(); if (read) ++taken;
            if (read && songs % 3 == 0) insideLimits(p, name + " = " + t.substring(0, 40));
            if (songs % 5 == 0) play(p, 3);
        }
    }
    load(p, richSong()); insideLimits(p, "after all of them"); play(p, 40);
    std::cout << songs << " songs with one wrong value, " << taken << " of them opened and mended, the others kept unread\n";
    CHECK(songs > 800 && taken > songs / 4, "too few songs were opened for this test: " << taken);
    // a wrong value in a song costs nothing else
    juce::XmlElement song(*xml); song.setAttribute("PnordeStrumFeel", juce::String("100")); song.setAttribute("PnordeDarknessPercent", "nan"); song.setAttribute("NovaKey", "900"); load(p, pack(song));
    CHECK(p.getKey() == 11 && p.getDarknessPercent() == 0, "key " << p.getKey() << ", darkness " << p.getDarknessPercent());
}

// ---- c: the host's parameters ------------------------------------------------------------
static void hostParameters()
{
    const auto xml = open(richSong()); int songs = 0; PolyrhythmMIDIProcessor p;
    for (int n = 0; n < xml->getNumChildElements(); ++n)
        for (const char* value : { "nan", "inf", "-1e30", "1e30", "x" })
        {
            juce::XmlElement song(*xml); auto* e = song.getChildElement(n); const auto id = e->getStringAttribute("id"); e->setAttribute("value", value); load(p, pack(song)); ++songs;
            const auto* raw = p.parameters.getRawParameterValue(id); if (raw == nullptr) continue;
            const auto range = p.parameters.getParameterRange(id); const float v = raw->load();
            CHECK(std::isfinite(v) && v >= range.start && v <= range.end, id << " = " << value << " gives " << v);
        }
    play(p, 40); insideLimits(p, "parameters");
    // the same from the host, live
    for (float bad : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), 1.0e30f, -5.0f })
    {
        for (auto* one : p.getParameters()) one->setValue(bad);
        CHECK(std::isfinite(p.getManualTempoBpm()), "tempo"); (void) p.getThemeIndex(); (void) p.getScale(); (void) p.getKey(); play(p, 6);
        CHECK(juce::isPositiveAndBelow(p.getThemeIndex(), 16) && juce::isPositiveAndBelow(p.getKey(), 12) && juce::isPositiveAndBelow(p.getScale(), PnordeScales::count)
              && p.getDefaultMidiChannel() >= 1 && p.getDefaultMidiChannel() <= 16, "theme " << p.getThemeIndex() << " key " << p.getKey() << " scale " << p.getScale());
    }
    std::cout << songs << " songs with wrong host parameters\n";
}

// ---- d: random damage ----------------------------------------------------------------------
static juce::String damaged(const juce::String& text, Dice& dice)
{
    auto t = text;
    for (int n = 1 + dice.below(4); --n >= 0;)
        switch (dice.below(6))
        {
            case 0: t = t.substring(0, dice.below(t.length() + 1)); break;
            case 1: { const int at = dice.below(t.length() + 1); t = t.substring(0, at) + dice.of(nonsense()) + t.substring(at); break; }
            case 2: { const int at = dice.below(t.length() + 1); t = t.substring(0, at) + t.substring(at + dice.below(40)); break; }
            case 3: { const int at = dice.below(t.length() + 1); const auto piece = t.substring(at, at + dice.below(60)); t = t.substring(0, at) + piece + piece + piece + t.substring(at); break; }
            case 4: { auto parts = juce::StringArray::fromTokens(t, ",:;|=\n-", ""); if (parts.size() > 1) { const auto what = parts[dice.below(parts.size())]; if (what.isNotEmpty()) t = t.replaceFirstOccurrenceOf(what, dice.of(nonsense())); } break; }
            default: { const int at = dice.below(t.length() + 1); t = t.replaceSection(at, 1, juce::String::charToString(static_cast<juce::juce_wchar>(1 + dice.below(300)))); break; }
        }
    return t.substring(0, 60000).removeCharacters("\x01\x02\x03\x04\x05\x06\x07\x08\x0b\x0c\x0e\x0f\x10\x11\x12\x13\x14\x15\x16\x17\x18\x19\x1a\x1b\x1c\x1d\x1f");
}
static void randomSongs()
{
    const auto xml = open(richSong()); PolyrhythmMIDIProcessor p; Dice dice(static_cast<std::uint64_t>(seedWanted) + 100); int taken = 0; const int songs = 500 * rounds;
    for (int n = 0; n < songs; ++n)
    {
        juce::XmlElement song(*xml);
        for (int k = 1 + dice.below(5); --k >= 0;) { const int at = dice.below(song.getNumAttributes()); const auto name = song.getAttributeName(at); if (!name.startsWith("PnordeProgramSlot")) song.setAttribute(name, damaged(song.getStringAttribute(name), dice)); }
        for (int k = dice.below(3); --k >= 0;) if (auto* e = song.getChildElement(dice.below(song.getNumChildElements()))) e->setAttribute(dice.below(5) == 0 ? "id" : "value", dice.of(nonsense()));
        auto bytes = pack(song);
        if (dice.below(4) == 0) for (int k = 1 + dice.below(6); --k >= 0;) bytes[dice.below(static_cast<int>(bytes.getSize()))] = static_cast<char>(dice.below(256));      // single letters of the file
        if (dice.below(12) == 0) bytes.setSize(static_cast<size_t>(dice.below(static_cast<int>(bytes.getSize()))));                                                    // a file that was cut off
        load(p, bytes); const bool read = !p.songIsUnread(); if (read) ++taken;
        if (n % 2 == 0) play(p, 8, 60.0 + dice.below(200), dice.below(100000) / 7.0, 32 + dice.below(2000));
        if (read) insideLimits(p, "random song " + juce::String(n));
        if (n % 40 == 0) { p.selectProgram(dice.below(4)); pump(12); (void) p.renderSequence(1 + dice.below(4), 0, 48000.0, 512); }
    }
    std::cout << songs << " songs with random damage, " << taken << " could be opened\n";
    CHECK(taken > songs / 5, "too few songs could be opened for this test: " << taken);
}

// ---- e: the texts the windows remember --------------------------------------------------------
static void windowTexts()
{
    Dice dice(static_cast<std::uint64_t>(seedWanted) + 200); const auto xml = open(richSong());
    const auto composition = xml->getStringAttribute("PnordeCompositionMemory"), rhythm = xml->getStringAttribute("PnordeRhythmMemory"), look = xml->getStringAttribute("PnordeHppdConfig");
    CHECK(composition.isNotEmpty() && rhythm.isNotEmpty() && look.isNotEmpty(), "nothing to damage");
    juce::Image picture(juce::Image::ARGB, 922, 664, true); int windows = 0;
    // every setting once with every kind of nonsense
    const auto lineByLine = [&](const juce::String& text, const std::function<void(const juce::String&)>& look_)
    {
        const auto lines = juce::StringArray::fromLines(text);
        for (int i = 0; i < lines.size(); ++i)
            for (int k = 0; k < 2 * rounds; ++k) { auto other = lines; other.set(i, lines[i].upToFirstOccurrenceOf("=", true, false) + dice.of(nonsense())); look_(other.joinIntoString("\n")); }
        for (int k = 0; k < 40 * rounds; ++k) look_(damaged(text, dice));
    };
    {
        Composer c(composition); auto& w = c.panel();
        lineByLine(composition, [&](const juce::String& text)
        {
            w.restore(text); ++windows; w.setPage(dice.below(5)); juce::Graphics g(picture); w.paint(g);
            if (dice.below(3) == 0) { c.press("APPLY"); if (dice.below(3) == 0) play(c.r.p, 6); }
            if (dice.below(6) == 0) w.reroll.onClick();          // GENERATE, NEW PERFORMANCE, NEW MELODY ...
        });
        insideLimits(c.r.p, "after COMPOSITION");
    }
    {
        Rig r; load(r.p, richSong()); r.editor->showRhythmPanel(); pump(20); auto* w = dynamic_cast<PnordeRhythmPanel*>(r.panel()); CHECK(w != nullptr, "no RHYTHM window");
        if (w != nullptr)
            lineByLine(rhythm, [&](const juce::String& text) { w->restore(text); ++windows; juce::Graphics g(picture); w->paint(g); if (dice.below(3) == 0) r.press("VARY"); if (dice.below(3) == 0) r.press("REROLL"); w->write(); });
        insideLimits(r.p, "after RHYTHM"); play(r.p, 20);
    }
    for (int n = 0; n < 3000 * rounds; ++n)
    {   // the visual settings: whatever comes in, the result is a complete set of settings
        const auto c = PnordeHppd::Config::parse(damaged(look, dice).toStdString());
        for (float v : c.base) CHECK(v >= 0.0f && v <= 1.0f, "base " << v);
        for (const auto& m : c.mods) CHECK(m.target >= 0 && m.target < PnordeHppd::paramCount && m.source >= -1 && m.source < PnordeHppd::sourceCount && std::abs(m.depth) <= 1.0f, "patch");
        CHECK(PnordeHppd::Config::parse(c.serialise()) == c, "does not read back what it writes");
    }
    std::cout << windows << " times a window opened with damaged settings, " << 3000 * rounds << " visual settings\n";
}

// ---- f: MIDI and the host ----------------------------------------------------------------------
static void midiAndHost()
{
    Dice dice(static_cast<std::uint64_t>(seedWanted) + 300);
    // .mid files: a good one, damaged in every way
    std::vector<PnordeMidiExport::Note> notes; for (int i = 0; i < 60; ++i) notes.push_back({ i * 0.5, 1.5, 40 + (i * 7) % 48, 90 });
    std::vector<std::uint8_t> good { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 2, 1, 0xE0 };
    for (int t = 0; t < 2; ++t)
    {
        std::vector<std::uint8_t> track { 0, 0xFF, 3, 4, 'p', 'a', 'r', 't' };
        for (const auto& n : notes) { track.insert(track.end(), { 0, static_cast<std::uint8_t>(0x90 + t), static_cast<std::uint8_t>(n.note), 90, 0x83, 0x60, static_cast<std::uint8_t>(0x80 + t), static_cast<std::uint8_t>(n.note), 0 }); }
        track.insert(track.end(), { 0, 0xFF, 0x2F, 0 }); good.insert(good.end(), { 'M', 'T', 'r', 'k', 0, 0, static_cast<std::uint8_t>(track.size() >> 8), static_cast<std::uint8_t>(track.size() & 255) }); good.insert(good.end(), track.begin(), track.end());
    }
    CHECK(PnordeMidiExport::parts(good).size() == 2 && PnordeMidiExport::chordsFromFile(good, 32).size() > 4, "the good file cannot be read");
    int files = 0;
    for (; files < 40000 * rounds; ++files)
    {
        auto bad = good;
        for (int k = 1 + dice.below(8); --k >= 0;)
            switch (dice.below(5))
            {
                case 0: bad[static_cast<size_t>(dice.below(static_cast<int>(bad.size())))] = static_cast<std::uint8_t>(dice.below(256)); break;
                case 1: bad.resize(static_cast<size_t>(1 + dice.below(static_cast<int>(bad.size())))); break;
                case 2: { const auto at = static_cast<size_t>(dice.below(static_cast<int>(bad.size()))); for (size_t i = at; i < bad.size() && i < at + 4; ++i) bad[i] = 0xFF; break; }
                case 3: { const auto at = static_cast<size_t>(4 + dice.below(juce::jmin(24, static_cast<int>(bad.size())))); if (at < bad.size()) bad[at] = static_cast<std::uint8_t>(dice.below(256)); break; }
                default: bad.push_back(static_cast<std::uint8_t>(dice.below(256))); break;
            }
        (void) PnordeMidiExport::parts(bad);
        for (const auto& chord : PnordeMidiExport::chordsFromFile(bad, 32, dice.below(3) == 0 ? dice.below(1024) : -1)) for (int pc : chord) CHECK(pc >= 0 && pc < 12, "pitch " << pc);
        if (bad.size() < 14) (void) PnordeMidiExport::chordsFromFile({}, 32);
    }
    // keys that are no keys: a broken driver can send note numbers above 127
    PolyrhythmMIDIProcessor p; load(p, richSong()); p.prepareToPlay(48000.0, 512);
    for (int mode = 0; mode < 4; ++mode)
    {
        p.setKeysThru(mode % 2 == 1); p.setKeysFollowStrum(mode > 1); p.beginChordRecording(mode);
        for (int n = 0; n < 200; ++n)
        {
            juce::MidiBuffer in;
            for (int k = 0; k < 12; ++k) { const std::uint8_t raw[3] { static_cast<std::uint8_t>(0x80 + dice.below(112)), static_cast<std::uint8_t>(dice.below(256)), static_cast<std::uint8_t>(dice.below(256)) }; in.addEvent(raw, 3, dice.below(512)); }
            for (int k = 0; k < 3; ++k) { const std::uint8_t on[3] { 0x90, static_cast<std::uint8_t>(128 + dice.below(128)), 255 }; in.addEvent(on, 3, dice.below(512)); }
            play(p, 3, 120.0, n * 0.2, 512, &in);
        }
        p.cancelChordRecording();
    }
    // a host that says strange things
    for (double tempo : { 120.0, 0.0, -10.0, 1.0e-300, 999.0, 1.0e9, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity() })
        for (double at : { 0.0, -1000.0, 1.0e11, 1.0e300, std::numeric_limits<double>::quiet_NaN(), -std::numeric_limits<double>::infinity() })
            for (int size : { 0, 1, 7, 512, 8192 }) play(p, 2, tempo, at, size);
    for (double rate : { 0.0, -48000.0, 1.0, 8000.0, 768000.0, 1.0e300, std::numeric_limits<double>::quiet_NaN() }) { p.prepareToPlay(rate, 512); play(p, 3); }
    p.setKeysThru(false); p.prepareToPlay(48000.0, 512); CHECK(play(p, 200) > 0, "PNORDE does not play any more");
    std::cout << files << " damaged MIDI files\n";
}

// ---- g: strums and presets -------------------------------------------------------------------------
static void strumsAndPresets()
{
    Dice dice(static_cast<std::uint64_t>(seedWanted) + 400); PolyrhythmMIDIProcessor p; int strums = 0;
    const std::vector<juce::String> words { "A", "d", "u", "D", "U", ".", "-", "@", "1", "123", "6x", "B5", "~", "!", ">", "(", ")", "[", "A:100", "d:0", "u:999", "^", "*", "=", "|", "aaaaaaaa", "1:2:3:4", "A~2", "h", "p", "/", "\\", "0", "99999999999" };
    for (; strums < 1500 * rounds; ++strums)
    {
        juce::String score = "A";
        if (dice.below(2) == 0) { const auto& lib = PnordeStrum::library()[static_cast<size_t>(dice.below(PnordeStrum::libraryCount()))]; score = damaged(lib.score, dice); }
        else { score.clear(); for (int k = 1 + dice.below(60); --k >= 0;) score << dice.of(words) << (dice.below(6) ? " " : ""); }
        const auto line = juce::String(dice.below(18)) + "|" + dice.of(nonsense()) + "|" + dice.of(nonsense()) + "|" + dice.of(nonsense()) + "|" + dice.of(nonsense()) + "|" + damaged("my strum", dice) + "|" + score;
        const auto where = p.restoreMyStrums(line);
        for (int to : where) if (to >= 0)
        {
            const int packed = PnordeStrum::pack(PnordeStrum::userFirst + to, dice.below(12)); p.setStrumStep(0, packed);
            const int six[6] { 40, 47, 52, 56, 59, 64 }; const auto model = PnordeStrumEdit::fromPattern(PnordeStrum::pattern(PnordeStrum::userFirst + to), six, 6); (void) PnordeStrumEdit::toScore(model);
            PnordeStrum::Performer performer; std::array<int, 12> chord { 40, 47, 52, 56, 59, 64, 67, 71, 74, 76, 79, 83 }; PnordeStrum::Performer::Setup setup;
            setup.notes = chord.data(); setup.count = 1 + dice.below(12); setup.patternIndex = PnordeStrum::userFirst + to; setup.grid = PnordeStrum::gridBeats(1 + dice.below(8)); setup.end = 8.0; setup.stepEnd = 8.0; setup.strumBeatsPerMs = 0.002;
            performer.begin(setup); int guard = 0; int sounding = 0;
            const auto hear = [&](double, bool on, int note, int) { if (note >= 0 && note < 128) sounding += on ? 1 : 0; };
            while (performer.nextTime() < 8.0 && ++guard < 20000) performer.fire(performer.nextTime(), hear);
            CHECK(guard < 20000, "a strum that never ends: " << score); performer.stop(0.0, hear);
            PnordeStrum::userBank().clear(to);
        }
    }
    // preset files
    Bytes file; CHECK(PnordePresetFormat::encode(richSong(), file), "no preset"); int read = 0;
    for (int n = 0; n < 4000 * rounds; ++n)
    {
        auto bad = file; for (int k = 1 + dice.below(4); --k >= 0;) bad[dice.below(dice.below(2) == 0 ? 16 : static_cast<int>(bad.getSize()))] = static_cast<char>(dice.below(256));
        if (dice.below(3) == 0) bad.setSize(static_cast<size_t>(dice.below(64)));
        Bytes inside; if (PnordePresetFormat::decode(bad, inside) && ++read % 10 == 0) load(p, inside);
    }
    std::cout << strums << " strums made of nonsense, 4000 damaged presets\n"; play(p, 20);
}

// ---- h: no internet --------------------------------------------------------------------------------------
static void noInternet()
{
    // JUCE's own network code runs into the dead ends of PnordeNoInternet.cpp
    int status = 0; const auto stream = juce::URL("http://127.0.0.1/").createInputStream(juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs(300).withStatusCode(&status));
    CHECK(stream == nullptr || stream->readEntireStreamAsString().isEmpty(), "a web page could be read"); CHECK(status == 0, "a web server answered: " << status);
    juce::StreamingSocket out; CHECK(!out.connect("127.0.0.1", 135, 300), "a connection was made");
    juce::StreamingSocket in; CHECK(!in.createListener(0, "127.0.0.1"), "somebody could connect to PNORDE");
    juce::DatagramSocket udp; CHECK(!udp.bindToPort(0), "PNORDE can listen"); CHECK(udp.write("127.0.0.1", 9, "x", 1) < 0, "PNORDE can send");
    // and the two Windows libraries are not part of this program
    const auto me = juce::File::getSpecialLocation(juce::File::currentExecutableFile); Bytes program; CHECK(me.loadFileAsData(program), "cannot read myself");
    const std::string all(static_cast<const char*>(program.getData()), program.getSize());
    for (const std::string name : { "WININET.dll", "WS2_32.dll", "WINHTTP.dll", "WSOCK32.dll", "urlmon.dll" })
    {
        const auto same = [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); };
        const auto end = name.size(); int found = 0;
        for (auto at = std::search(all.begin(), all.end(), name.begin(), name.end(), same); at != all.end(); at = std::search(at + 1, all.end(), name.begin(), name.end(), same)) if (at + static_cast<std::ptrdiff_t>(end) == all.end() || *(at + static_cast<std::ptrdiff_t>(end)) == 0) ++found;
        CHECK(found <= 1, "the program uses " << name);          // once: the name in this very list
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings"); PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    const juce::TemporaryFile rescue("songs"); PnordeSongRescue::folderForTests = rescue.getFile();
    std::string only = "abcdefgh";
    for (int i = 1; i + 1 < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--only") only = argv[i + 1]; else if (a == "--seed") seedWanted = std::atoi(argv[i + 1]); else if (a == "--rounds") rounds = std::max(1, std::atoi(argv[i + 1]));
    }
    const auto group = [&](char letter, void (*run)())
    {
        if (only.find(letter) == std::string::npos) return;
        const auto start = juce::Time::getMillisecondCounter(); run(); std::cout << "  " << letter << ": " << (juce::Time::getMillisecondCounter() - start) / 1000.0 << " s\n" << std::flush;
    };
    group('a', theList); group('b', oneWrongValue); group('c', hostParameters); group('d', randomSongs); group('e', windowTexts); group('f', midiAndHost); group('g', strumsAndPresets); group('h', noInternet);
    rescue.getFile().deleteRecursively();
    if (failures > 0) { std::cout << failures << " FAILURES\n"; return 1; }
    std::cout << "PASS: v0.17.0 safety\n";
    return 0;
}
