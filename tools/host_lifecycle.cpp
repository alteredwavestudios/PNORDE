// PNORDE host lifecycle test (developer tool, OFF in normal builds).
//
// What it is for, in plain English:
//   Ableton loads PNORDE as a VST3 "plug-in" file, opens and closes its window,
//   plays audio through it, and finally unloads it when Ableton quits. If any
//   of those steps leaves something running (a thread, a timer, a font) or
//   waits on something that never answers, the host can freeze on exit.
//   This tool does exactly what a host does, many times over, and times it:
//
//     1. Load the real built .vst3, just as Ableton does.
//     2. Make an instance, play it on a pretend "audio thread" at 120 BPM,
//        open its window, let it draw (HPPD visuals on), close the window,
//        delete the instance. Repeat, cycling through the HPPD shapes.
//     3. Open three instances at once and close them in a mixed order
//        (several PNORDEs in one Live set).
//     4. Watch memory, threads and Windows handles between rounds: if they
//        keep climbing, something is leaking.
//     5. Shut JUCE down and unload the plug-in file. A watchdog kills the
//        test and reports FAIL if any step takes too long (a freeze).
//
//   Usage: PnordeHostLifecycle "<path to PNORDE - Dream Sequencer.vst3>" [rounds]
//      or: ... --perf                 how busy a real window is
//      or: ... --save-songs <folder> [part parts]  makes 400 different songs, saves them, opens them again
//      or: ... --open-songs <folder>  opens songs another version saved there
//      or: ... --damaged-songs        songs that cannot be read must go back to the host as they came
//      or: ... --strums <file> [part parts [name=value,...]]  plays every strum pattern and writes every note into the file. Do it with
//                                     two versions and compare the files: then you know whether a strum changed
//
//   Nobody sees its windows: they are fully see-through, clicks go through them and they never
//   take the keyboard, so you can go on making music while a test runs. PNORDE draws them all the same.
//   scripts/Test-HostLifecycle.ps1 builds and runs it with an outer timeout,
//   which also catches a hang after main() returns (the plug-in unloading).
#include <JuceHeader.h>
#include "PnordeHppdModel.h"
#include "PnordeStrum.h"
#include "PnordeStateLimits.h"
#include "PnordeBass.h"
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

namespace
{
//------------------------------------------------------------------------------
// Watchdog: if the current step runs past its deadline we treat it as a freeze.
std::atomic<const char*> phase { "start" };
std::atomic<double> deadlineMs { 0.0 };

double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }

void beginPhase(const char* name, double allowedMs)
{
    phase.store(name);
    deadlineMs.store(nowMs() + allowedMs);
}

void watchdog()
{
    for (;;)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const double d = deadlineMs.load();
        if (d > 0.0 && nowMs() > d)
        {
            std::printf("FAIL host lifecycle: HANG during '%s'\n", phase.load());
            std::fflush(stdout);
            TerminateProcess(GetCurrentProcess(), 2);
        }
    }
}

//------------------------------------------------------------------------------
// Resource snapshot: memory in use, live threads, Windows GDI/USER handles.
struct Usage { double privateMb = 0; int threads = 0, gdi = 0, user = 0, handles = 0; };

Usage usage()
{
    Usage u;
    PROCESS_MEMORY_COUNTERS_EX pmc {};
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc)))
        u.privateMb = static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0);
    u.gdi = static_cast<int>(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
    u.user = static_cast<int>(GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS));
    DWORD handles = 0;
    GetProcessHandleCount(GetCurrentProcess(), &handles);
    u.handles = static_cast<int>(handles);
    const DWORD pid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap != INVALID_HANDLE_VALUE)
    {
        THREADENTRY32 te {}; te.dwSize = sizeof(te);
        for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
            if (te.th32OwnerProcessID == pid) ++u.threads;
        CloseHandle(snap);
    }
    return u;
}

void printUsage(const char* label, const Usage& u)
{
    std::printf("  %-22s mem %7.1f MB  threads %3d  gdi %4d  user %4d  handles %5d\n",
                label, u.privateMb, u.threads, u.gdi, u.user, u.handles);
}

//------------------------------------------------------------------------------
// A pretend Ableton transport: always playing at 120 BPM in 4/4.
struct FakePlayHead final : juce::AudioPlayHead
{
    std::atomic<double> ppq { 0.0 };
    std::atomic<juce::int64> samples { 0 };
    std::atomic<bool> playing { true };
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying(playing.load());
        p.setBpm(120.0);
        p.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
        p.setPpqPosition(ppq.load());
        p.setTimeInSamples(samples.load());
        p.setPpqPositionOfLastBarStart(std::floor(ppq.load() / 4.0) * 4.0);
        return p;
    }
};

//------------------------------------------------------------------------------
// Saved state comes in two layers, each made by JUCE's copyXmlToBinary(): a
// 4-byte magic number ("VC2!"), a 4-byte length, then XML text.
//   outer: the VST3 host's <VST3PluginState>, with PNORDE's bytes in base64
//          inside <IComponent>
//   inner: PNORDE's own XML (plus a few private JUCE bytes after it)
// We open both layers to switch HPPD on and pick a shape, exactly as loading
// a saved Live set would.
struct Unwrapped { std::unique_ptr<juce::XmlElement> xml; juce::MemoryBlock tail; };

Unwrapped unwrap(const juce::MemoryBlock& block)
{
    Unwrapped u;
    if (block.getSize() < 9) return u;
    const auto* bytes = static_cast<const juce::uint8*>(block.getData());
    const auto magic = juce::ByteOrder::littleEndianInt(bytes);
    const auto length = static_cast<size_t>(juce::ByteOrder::littleEndianInt(bytes + 4));
    if (magic != 0x21324356u || 8 + length > block.getSize()) return u;
    u.xml = juce::parseXML(juce::String::fromUTF8(reinterpret_cast<const char*>(bytes + 8),
                                                 static_cast<int>(length)));
    if (8 + length < block.getSize()) u.tail.append(bytes + 8 + length, block.getSize() - 8 - length);
    return u;
}

juce::MemoryBlock wrap(const juce::XmlElement& xml, const juce::MemoryBlock& tail)
{
    juce::MemoryBlock out;
    const auto text = xml.toString(juce::XmlElement::TextFormat().singleLine());
    const auto utf8 = text.toUTF8();
    const auto n = static_cast<juce::uint32>(std::strlen(utf8.getAddress()) + 1);
    out.append("VC2!", 4);
    const auto le = juce::ByteOrder::swapIfBigEndian(n);
    out.append(&le, 4);
    out.append(utf8.getAddress(), n);
    out.append(tail.getData(), tail.getSize());
    return out;
}

// PNORDE's own bytes inside a saved song, and the same song with other bytes in their place.
bool innerOf(const juce::MemoryBlock& song, juce::MemoryBlock& bytes)
{
    const auto outer = unwrap(song);
    const auto* component = outer.xml != nullptr ? outer.xml->getChildByName("IComponent") : nullptr;
    return component != nullptr && bytes.fromBase64Encoding(component->getAllSubText().trim());
}
juce::MemoryBlock withInner(const juce::MemoryBlock& song, const juce::MemoryBlock& bytes)
{
    auto outer = unwrap(song);
    auto* component = outer.xml != nullptr ? outer.xml->getChildByName("IComponent") : nullptr;
    if (component == nullptr) return {};
    component->deleteAllTextElements();
    component->addTextElement(bytes.toBase64Encoding());
    return wrap(*outer.xml, outer.tail);
}
juce::MemoryBlock save(juce::AudioPluginInstance& plugin) { juce::MemoryBlock song; plugin.getStateInformation(song); return song; }
void load(juce::AudioPluginInstance& plugin, const juce::MemoryBlock& song) { plugin.setStateInformation(song.getData(), static_cast<int>(song.getSize())); }

// Take the saved state, change PNORDE's own part of it, give it back. 'change' says how many
// things it changed; 0 = something is wrong with the state.
bool changeState(juce::AudioPluginInstance& plugin, const std::function<int(juce::XmlElement&)>& change)
{
    const auto song = save(plugin);
    juce::MemoryBlock bytes;
    if (!innerOf(song, bytes)) return false;
    auto inner = unwrap(bytes);
    if (inner.xml == nullptr || change(*inner.xml) == 0) return false;
    load(plugin, withInner(song, wrap(*inner.xml, inner.tail)));
    return true;
}

// 'config' (optional) replaces the HPPD knob settings, e.g. SYMMETRY at max.
bool setHppdInState(juce::AudioPluginInstance& plugin, bool on, int shape, const juce::String& config = {})
{
    // Every saved program slot carries its own copy of these settings.
    int changed = 0;
    std::function<void(juce::XmlElement&)> apply = [&](juce::XmlElement& e)
    {
        if (e.hasAttribute("PnordePsychedelicEnabled"))
        {
            e.setAttribute("PnordePsychedelicEnabled", on ? 1 : 0);
            e.setAttribute("PnordePsychedelicIntensity", 60);
            e.setAttribute("PnordeVibesMode", shape);
            if (config.isNotEmpty()) e.setAttribute("PnordeHppdConfig", config);
            ++changed;
        }
        for (auto* c : e.getChildIterator()) apply(*c);
    };
    return changeState(plugin, [&](juce::XmlElement& song) { apply(song); return changed; });
}

//------------------------------------------------------------------------------
// SONGS: does everything that was saved come back, also in the next version?
// (Until v0.12.0 about one song in 85 was refused: PnordeStateLimits::headerBytes.)

// What a person would miss: the steps, the values and the names of all lanes, as one long text.
juce::String songText(const juce::MemoryBlock& saved)
{
    juce::MemoryBlock inner;
    if (!innerOf(saved, inner)) return "cannot be read";
    const auto song = unwrap(inner).xml;
    if (song == nullptr) return "cannot be read";
    juce::String all;
    for (int i = 0; i < song->getNumAttributes(); ++i)
        if (const auto name = song->getAttributeName(i); name == "NovaPattern" || name.startsWith("PnordeLaneName") || (name.startsWith("NovaLane") && name.endsWith("Values")))
            all << name << "=" << song->getAttributeValue(i) << "\n";
    return all;
}
// Everything a song says about its bass line (v0.17.0). Nothing = it has none.
juce::String bassText(const juce::MemoryBlock& saved)
{
    juce::MemoryBlock inner;
    const auto song = innerOf(saved, inner) ? unwrap(inner).xml : nullptr;
    juce::StringArray all;
    if (song != nullptr)
        for (int i = 0; i < song->getNumAttributes(); ++i)
            if (const auto name = song->getAttributeName(i); name.startsWith("PnordeBass")) all.add(name + "=" + song->getAttributeValue(i));
    all.sort(false);
    return all.joinIntoString("\n");
}
// The place in PNORDE's bytes where the version that saved them is written. nullptr = there is none.
char* versionIn(juce::MemoryBlock& bytes)
{
    const std::string name = "PnordeSavedPluginVersion=\"";
    auto* begin = static_cast<char*>(bytes.getData());
    auto* end = begin + bytes.getSize();
    auto* at = std::search(begin, end, name.begin(), name.end());
    return at == end ? nullptr : at + name.size();
}
// Open a song and look whether it is there. The same notes alone are no proof: since v0.13.1 a song that
// cannot be read goes back to the host as it came. So the song gets a mark first (its version becomes
// 0.00.0), and only a PNORDE that has read it writes its own version over the mark.
bool opens(juce::AudioPluginInstance& plugin, const juce::MemoryBlock& song)
{
    juce::MemoryBlock bytes;
    if (!innerOf(song, bytes)) return false;
    auto* version = versionIn(bytes);
    if (version == nullptr) return false;
    for (; *version != '"'; ++version) if (*version >= '0' && *version <= '9') *version = '0';
    load(plugin, withInner(song, bytes));
    const auto now = save(plugin);
    juce::MemoryBlock back;
    if (!innerOf(now, back)) return false;
    const auto* writer = versionIn(back);
    return writer != nullptr && std::strncmp(writer, "0.00.0", 6) != 0 && songText(now) == songText(song);
}
// 400 songs with other notes and names. The refused ones and a few others stay in the folder.
// part 1 of 4 makes every fourth song, so that four of these can run at the same time.
int saveSongs(juce::AudioPluginInstance& plugin, juce::AudioPluginInstance& another, const juce::File& folder, int part, int parts)
{
    folder.createDirectory();
    int refused = 0, kept = 0, made = 0, basses = 0;
    constexpr int songs = 400;
    const auto empty = save(plugin);         // every song begins with an empty PNORDE, so one bad song cannot spoil the ones after it
    for (int n = part - 1; n < songs; n += parts)
    {
        juce::Random dice(12 + n * 7919);
        ++made;
        load(plugin, empty);
        changeState(plugin, [&](juce::XmlElement& song)
        {
            for (int row = 0; row < 21; ++row) song.setAttribute("PnordeLaneName" + juce::String(row), juce::String::repeatedString("N", dice.nextInt(25)));
            juce::StringArray pitches;
            for (int step = 0; step < 128; ++step) pitches.add(juce::String(dice.nextInt(100)));
            song.setAttribute("NovaLane1Values", pitches.joinIntoString(","));
            if (n % 40 < 20)                 // every other group of twenty has a bass line, too
            {
                juce::StringArray cells;
                for (int step = 0; step < 128; ++step)
                { PnordeBass::Cell c; c.role = 1 + dice.nextInt(PnordeBass::roleCount - 1); c.octave = dice.nextInt(3) - 1; c.strength = 40 + dice.nextInt(80); cells.add(juce::String(PnordeBass::pack(c))); }
                song.setAttribute("PnordeBassOn", 1); song.setAttribute("PnordeBassCells", cells.joinIntoString(",")); song.setAttribute("PnordeBassLength", 1 + dice.nextInt(128));
                song.setAttribute("PnordeBassDivision", dice.nextInt(5)); song.setAttribute("PnordeBassTiming", dice.nextInt(3)); song.setAttribute("PnordeBassSwing", 50 + dice.nextInt(26));
                song.setAttribute("PnordeBassChannel", dice.nextInt(17)); song.setAttribute("PnordeBassLowest", 24 + dice.nextInt(20)); song.setAttribute("PnordeBassMemory", "v=1\nidea=" + juce::String(dice.nextInt(21)));
            }
            return 1;
        });
        const auto song = save(plugin);
        const bool lost = !opens(another, song) || bassText(save(another)) != bassText(song);
        basses += bassText(song).isNotEmpty() ? 1 : 0;
        refused += lost ? 1 : 0;
        if (lost || n % 20 == 0) { folder.getChildFile("song_" + juce::String(n).paddedLeft('0', 3) + (lost ? "_refused" : "") + ".bin").replaceWithData(song.getData(), song.getSize()); ++kept; }
    }
    std::printf("Saved %d songs (%d with a bass line), %d of them could not be opened again. %d songs kept in the folder.\n", made, basses, refused, kept);
    return refused == 0 ? 0 : 1;
}
// Open what another version saved.
int openSongs(juce::AudioPluginInstance& plugin, const juce::File& folder)
{
    int all = 0, good = 0, basses = 0, still = 0;
    for (const auto& file : folder.findChildFiles(juce::File::findFiles, false, "song_*.bin"))
    {
        juce::MemoryBlock song;
        file.loadFileAsData(song);
        ++all;
        if (opens(plugin, song)) ++good; else std::printf("  lost: %s\n", file.getFileName().toRawUTF8());
        if (const auto bass = bassText(song); bass.isNotEmpty()) { ++basses; still += bassText(save(plugin)) == bass ? 1 : 0; }
    }
    if (basses > 0) std::printf("%d of them have a bass line; saved again by this version, %d still have it.\n", basses, still);
    std::printf("%d of %d songs came back complete.\n", good, all);
    return all > 0 && good == all ? 0 : 1;
}

//------------------------------------------------------------------------------
// --strums (v0.13.1): does every strum still sound as it did in another version?
// Four chords, one bar each, once for every pattern of the library: exact and with HUMAN feel, and in both
// ways to play chords (CHORD goes first, as COMPOSITION writes it, and chords beside the melody).
// part 1 of 4 plays every fourth pattern, so that four of these can run at the same time.
// more = "name=value,name=value": other values of the song, for example pn_ex_depth=60.
int playStrums(juce::AudioPluginInstance& plugin, const juce::File& file, int part, int parts, const juce::String& more)
{
    const auto changes = juce::StringArray::fromTokens(more, ",", "");
    constexpr double rate = 48000.0;
    constexpr int block = 1200;                                              // 0.05 beats
    const auto lots = [](const juce::String& value) { juce::StringArray all; for (int i = 0; i < 128; ++i) all.add(value); return all.joinIntoString(","); };
    FakePlayHead head;
    plugin.setPlayHead(&head);
    plugin.prepareToPlay(rate, block);
    juce::String text;
    int notes = 0, silent = 0;
    for (int place = part - 1; place < PnordeStrum::libraryCount(); place += parts)
        for (int way = 0; way < 4; ++way)
        {
            const int index = PnordeStrum::libraryIndex(place);
            const bool ok = changeState(plugin, [&](juce::XmlElement& song)
            {
                const char* chords[] { "48.55.60.64.67", "55.59.62.67.71", "45.52.57.60.64", "53.57.60.65.69" };
                juce::StringArray steps;
                for (int i = 0; i < 128; ++i) steps.add(chords[i % 4]);
                song.setAttribute("PnordeChordNotes", steps.joinIntoString(";"));
                song.setAttribute("PnordeChordLaneShown", 1); song.setAttribute("PnordeChordLaneLength", 4);
                song.setAttribute("PnordeChordLaneDivision", 5); song.setAttribute("PnordeChordLaneTiming", 0); song.setAttribute("PnordeChordLaneStart", 0);
                song.setAttribute("PnordeChordPriority", 1); song.setAttribute("PnordeChordOptions", lots("0"));
                song.setAttribute("PnordeStrumShown", 1); song.setAttribute("PnordeStrumLinked", 1); song.setAttribute("PnordeStrumLibrary", 2);
                song.setAttribute("PnordeStrumSteps", lots(juce::String(PnordeStrum::pack(index, 0))));
                song.setAttribute("PnordeStrumHumanise", way % 2 == 0 ? 0 : 35);
                song.setAttribute("PnordeChordPlay", way / 2);
                song.setAttribute("NovaPattern", juce::String::repeatedString(way < 2 ? "1" : "0", song.getStringAttribute("NovaPattern").length()));
                for (int row : { 2, 3, 6 })
                {
                    const auto lane = "NovaLane" + juce::String(row);
                    song.setAttribute(lane + "Division", 5); song.setAttribute(lane + "Length", 4); song.setAttribute(lane + "Timing", 0);
                    song.setAttribute(lane + "Values", lots(row == 2 ? "80" : row == 3 ? "100" : "0"));
                }
                for (const auto& change : changes)
                {
                    const auto name = change.upToFirstOccurrenceOf("=", false, false), value = change.fromFirstOccurrenceOf("=", false, false);
                    if (!name.startsWith("pn_")) { song.setAttribute(name, value); continue; }
                    for (auto* p : song.getChildIterator()) if (p->getStringAttribute("id") == name) p->setAttribute("value", value);
                }
                // The speed of the first lanes is a host parameter, too.
                for (auto* p : song.getChildIterator())
                    for (int row : { 0, 2, 3, 6 })
                        if (p->getStringAttribute("id") == "pn_lane_div_" + juce::String(row)) p->setAttribute("value", 5);
                return 1;
            });
            if (!ok) { std::printf("FAIL: the song for pattern %d could not be made\n", index); return 1; }
            text << "PATTERN " << index << " " << PnordeStrum::pattern(index).shortName << (way % 2 == 0 ? " exact" : " human") << (way < 2 ? " chords first" : " beside the melody") << "\n";
            int here = 0;
            juce::AudioBuffer<float> audio(juce::jmax(2, plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels()), block);
            const auto run = [&](bool playing, double from, int blocks)
            {
                head.playing = playing;
                for (int b = 0; b < blocks; ++b)
                {
                    const double at = from + b * block / rate * 2.0;
                    head.ppq = at; head.samples = static_cast<juce::int64>(std::llround(at * rate / 2.0));
                    audio.clear();
                    juce::MidiBuffer midi;
                    plugin.processBlock(audio, midi);
                    if (!playing) continue;
                    for (const auto m : midi)
                    {
                        const auto* d = m.getMessage().getRawData();
                        text << juce::String(at + m.samplePosition / rate * 2.0, 4) << " " << juce::String::toHexString(d, m.getMessage().getRawDataSize()) << "\n";
                        if (m.getMessage().isNoteOn()) ++here;
                    }
                }
            };
            run(false, 0.0, 3);                                              // stopped: the pattern before this one ends
            run(true, 0.0, 340);                                             // 17 beats
            notes += here; if (here == 0) ++silent;
        }
    plugin.releaseResources();
    plugin.setPlayHead(nullptr);
    file.replaceWithText(text, false, false, "\n");
    std::printf("%d patterns, %d notes, %d runs without a note\n", PnordeStrum::libraryCount(), notes, silent);
    return silent == 0 ? 0 : 1;
}

//------------------------------------------------------------------------------
// One PNORDE "track": the instance, its audio thread and (optionally) its window.
// A window nobody sees or touches: fully see-through, behind all others, clicks go through it, it is not in the
// taskbar and never takes the keyboard. It has to stand ON the screen: beside it, Windows asks nobody to paint.
struct QuietWindow final : juce::DocumentWindow
{
    explicit QuietWindow(const juce::String& title) : DocumentWindow(title, juce::Colours::black, DocumentWindow::allButtons, false)
    { setUsingNativeTitleBar(true); setAlpha(0.0f); setTopLeftPosition(-20000, 60); addToDesktop(); }
    int getDesktopWindowStyleFlags() const override
    {
        using Peer = juce::ComponentPeer;
        return (DocumentWindow::getDesktopWindowStyleFlags() & ~Peer::windowAppearsOnTaskbar) | Peer::windowIgnoresKeyPresses | Peer::windowIgnoresMouseClicks;
    }
    // See-through first, then onto the screen: nothing flashes up.
    void showUnseen()
    {
        setAlpha(0.0f); setVisible(true); toBack();
        if (auto* peer = getPeer()) peer->setAlpha(0.0f);
        setTopLeftPosition(40, 40);
    }
};
struct Track
{
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    FakePlayHead head;
    std::atomic<bool> running { false };
    std::thread audio;
    std::unique_ptr<QuietWindow> window;
    juce::AudioProcessorEditor* editor = nullptr;
    std::atomic<int> blocks { 0 }, notes { 0 };

    static constexpr double rate = 48000.0;
    static constexpr int block = 256;

    void startAudio()
    {
        plugin->setPlayHead(&head);
        plugin->prepareToPlay(rate, block);
        running = true;
        audio = std::thread([this]
        {
            const int channels = juce::jmax(2, plugin->getTotalNumInputChannels(),
                                            plugin->getTotalNumOutputChannels());
            juce::AudioBuffer<float> buffer(channels, block);
            juce::MidiBuffer midi;
            while (running)
            {
                buffer.clear();
                midi.clear();
                plugin->processBlock(buffer, midi);
                for (const auto m : midi) if (m.getMessage().isNoteOn()) ++notes;
                head.samples += block;
                head.ppq = head.ppq.load() + block / rate * 2.0;   // 120 BPM = 2 beats/s
                ++blocks;
                std::this_thread::sleep_for(std::chrono::microseconds(5333)); // ~real time
            }
        });
    }

    void stopAudio()
    {
        running = false;
        if (audio.joinable()) audio.join();
        plugin->releaseResources();
    }

    void openWindow(const juce::String& title)
    {
        editor = plugin->createEditorIfNeeded();
        if (editor == nullptr) return;
        window = std::make_unique<QuietWindow>(title);
        window->setContentNonOwned(editor, true);
        window->showUnseen();
    }

    void closeWindow()
    {
        // A host deletes the plug-in's editor before the plug-in itself.
        if (window != nullptr) window->clearContentComponent();
        window.reset();
        if (editor != nullptr) { plugin->editorBeingDeleted(editor); delete editor; editor = nullptr; }
    }
};

void pump(int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); }

//------------------------------------------------------------------------------
// --damaged-songs (v0.13.1): what PNORDE cannot read goes back to the host exactly as it came: at once,
// after playing, after its window was open, and after the song was saved and opened again.
int damagedSongs(const std::function<std::unique_ptr<juce::AudioPluginInstance>()>& make, const juce::File& rescued)
{
    auto writer = make();
    if (writer == nullptr) return 1;
    changeState(*writer, [](juce::XmlElement& song)
    {
        for (int row = 7; row < 21; ++row) song.setAttribute("PnordeLaneName" + juce::String(row), "My lane " + juce::String(row));
        return 1;
    });
    const auto good = save(*writer);
    juce::MemoryBlock bytes;
    innerOf(good, bytes);
    auto tail = unwrap(bytes).tail;                                          // JUCE's own few bytes after PNORDE's ...
    tail.removeSection(0, 1);                                                // ... but the zero that ends the song is still PNORDE's
    const juce::MemoryBlock own(bytes.getData(), bytes.getSize() - tail.getSize());
    const auto with = [](juce::MemoryBlock a, const juce::MemoryBlock& b) { a.append(b.getData(), b.getSize()); return a; };

    std::vector<std::pair<const char*, juce::MemoryBlock>> songs;
    songs.push_back({ "the end is missing", juce::MemoryBlock(own.getData(), own.getSize() / 3) });
    { auto b = own; std::memset(static_cast<char*>(b.getData()) + 4000, 0, 900); songs.push_back({ "a hole", b }); }
    { auto b = own; std::memset(b.getData(), 'x', 8); songs.push_back({ "the beginning is damaged", b }); }
    { auto b = own; juce::Random dice(5); for (size_t i = 0; i < b.getSize(); ++i) b[i] = static_cast<char>(dice.nextInt(256)); songs.push_back({ "noise", b }); }
    { auto b = own; if (auto* v = versionIn(b)) std::memcpy(v, "9.99.9", 6); b.append("<!", 2); songs.push_back({ "a newer PNORDE", b }); }
    juce::MemoryBlock big(own); big.setSize(static_cast<size_t>(PnordeStateLimits::mostSongBytes) + 50, true); songs.push_back({ "far too big", big });

    int failed = 0;
    const auto check = [&](bool ok, const char* song, const char* when) { if (!ok) { ++failed; std::printf("  FAIL: %s, %s\n", song, when); } };
    for (const auto& [name, damaged] : songs)
    {
        // JUCE takes its own bytes from the end before PNORDE sees the song, and puts them there again.
        const auto sent = withInner(good, with(damaged, tail)), expected = with(damaged, tail);
        const auto same = [&](juce::AudioPluginInstance& plugin) { juce::MemoryBlock now; return innerOf(save(plugin), now) && now == expected; };
        Track t;
        t.plugin = make();
        if (t.plugin == nullptr) return 1;
        load(*t.plugin, sent);
        check(same(*t.plugin), name, "saved at once");
        t.startAudio();
        t.openWindow(name);
        pump(500);
        check(same(*t.plugin), name, "saved while the window is open and the song plays");
        check(t.notes == 0, name, "it must be silent");
        t.closeWindow();
        t.stopAudio();
        check(same(*t.plugin), name, "saved after the window was closed");
        const auto next = make();
        if (next == nullptr) return 1;
        load(*next, save(*t.plugin));
        check(same(*next), name, "saved, opened and saved again");
        // The host loads a good song: that one counts, and the other one is in a file.
        const int before = rescued.getNumberOfChildFiles(juce::File::findFiles);
        check(opens(*t.plugin, good), name, "a good song afterwards");
        bool inFile = false;
        for (const auto& f : rescued.findChildFiles(juce::File::findFiles, false, "*.pnorde"))
        {
            juce::MemoryBlock file;
            f.loadFileAsData(file);
            const size_t head = file.getSize() == damaged.getSize() ? 0 : 16;   // a preset begins with 16 bytes of its own
            inFile = inFile || (file.getSize() == damaged.getSize() + head && std::memcmp(static_cast<const char*>(file.getData()) + head, damaged.getData(), damaged.getSize()) == 0);
        }
        check(inFile && rescued.getNumberOfChildFiles(juce::File::findFiles) == before + 1, name, "it must be in a file now");
        std::printf("  %-26s %7d bytes: %s\n", name, static_cast<int>(damaged.getSize()), failed == 0 ? "came back every time, silent, then in a file" : "see above");
    }
    {   // the control: a good song plays, so the silence above means something
        Track t;
        t.plugin = make();
        load(*t.plugin, good);
        t.startAudio(); pump(700); t.stopAudio();
        check(t.notes > 0, "a good song", "it must play");
    }
    std::printf("%s damaged songs\n", failed == 0 ? "PASS" : "FAIL");
    return failed == 0 ? 0 : 1;
}

//------------------------------------------------------------------------------
// --perf: how much of the host's UI thread does PNORDE use while playing?
// For HPPD off, then every shape at default settings and at full SYMMETRY, the
// editor is opened for a few seconds with the plug-in's own cost meter logging
// (PNORDE_PERF_LOG), and its last reading is printed. Also times saving and
// loading the plug-in's state, which hosts do when saving or switching sets.
int runPerf(juce::AudioPluginFormatManager& formats, const juce::PluginDescription& type, int maxCases)
{
    _putenv_s("PNORDE_PERF_LOG", "1");
    const auto log = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("PNORDE_perf.log");
    PnordeHppd::Config symmetric; symmetric.base[PnordeHppd::symmetry] = 1.0f;
    const juce::String symConfig(symmetric.serialise());
    std::printf("%-28s %s\n", "case", "PNORDE's own meter (last 2 s)");
    for (int c = -1; c < juce::jmin(maxCases - 1, 2 * PnordeHppd::modeCount); ++c)
    {
        const bool on = c >= 0;
        const int shape = on ? c / 2 : 0;
        const bool sym = on && (c % 2) == 1;
        log.deleteFile();
        Track t;
        juce::String error;
        beginPhase("perf: create", 20000);
        t.plugin = formats.createPluginInstance(type, Track::rate, Track::block, error);
        if (t.plugin == nullptr) { std::printf("FAIL perf: %s\n", error.toRawUTF8()); return 1; }
        setHppdInState(*t.plugin, on, shape, sym ? symConfig : juce::String());
        if (c == -1)
        {   // state save / load timing (what Live does on save, undo, set switch)
            juce::MemoryBlock bytes;
            const double s0 = nowMs();
            for (int i = 0; i < 10; ++i) { bytes.reset(); t.plugin->getStateInformation(bytes); }
            const double s1 = nowMs();
            for (int i = 0; i < 10; ++i) t.plugin->setStateInformation(bytes.getData(), static_cast<int>(bytes.getSize()));
            const double s2 = nowMs();
            std::printf("state: %.0f KB, save %.2f ms, load %.2f ms (average of 10)\n",
                        bytes.getSize() / 1024.0, (s1 - s0) / 10.0, (s2 - s1) / 10.0);
        }
        beginPhase("perf: run", 30000);
        t.startAudio();
        t.openWindow("PNORDE perf");
        pump(4600);
        t.closeWindow();
        t.stopAudio();
        t.plugin.reset();
        pump(50);
        juce::StringArray lines;
        lines.addLines(log.loadFileAsString());
        lines.removeEmptyStrings();
        const juce::String label = on ? juce::String(PnordeHppd::modeName(shape)) + (sym ? " + SYMMETRY 12" : "")
                                      : juce::String("HPPD off");
        std::printf("%-28s %s\n", label.toRawUTF8(), lines.isEmpty() ? "(no reading)" : lines[lines.size() - 1].toRawUTF8());
        std::fflush(stdout);
    }
    return 0;
}
}

int main(int argc, char* argv[])
{
    if (argc < 2) { std::printf("usage: PnordeHostLifecycle <plugin.vst3> [rounds | --perf]\n"); return 1; }
    const juce::String path = juce::String::fromUTF8(argv[1]);
    const int rounds = argc > 2 && std::atoi(argv[2]) > 0 ? juce::jlimit(1, 50, std::atoi(argv[2])) : 9;
    std::thread(watchdog).detach();
    // PNORDE may write files with songs it cannot read. Here they go into the temporary files, not into your documents.
    const auto rescued = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("PNORDE host test " + juce::String(GetCurrentProcessId()));
    SetEnvironmentVariableW(L"PNORDE_RESCUED_SONGS", rescued.getFullPathName().toWideCharPointer());
    int failures = 0;
    Usage base, afterFirst, middle, last;
    {
        beginPhase("JUCE start-up", 15000);
        juce::ScopedJuceInitialiser_GUI juceRuntime;
        juce::AudioPluginFormatManager formats;
        juce::addDefaultFormatsToManager(formats);

        beginPhase("scan the .vst3", 30000);
        juce::OwnedArray<juce::PluginDescription> types;
        for (auto* f : formats.getFormats())
            if (f->getName() == "VST3") f->findAllTypesForFile(types, path);
        if (types.isEmpty()) { std::printf("FAIL host lifecycle: could not load %s\n", argv[1]); return 1; }
        std::printf("Loaded %s %s\n", types[0]->name.toRawUTF8(), types[0]->version.toRawUTF8());
        if (argc > 2 && juce::String(argv[2]) == "--perf") { const int r = runPerf(formats, *types[0], argc > 3 ? std::atoi(argv[3]) : 99); deadlineMs.store(0.0); return r; }

        const auto make = [&](const char* step) -> std::unique_ptr<juce::AudioPluginInstance>
        {
            beginPhase(step, 20000);
            juce::String error;
            auto p = formats.createPluginInstance(*types[0], Track::rate, Track::block, error);
            if (p == nullptr) { std::printf("FAIL: %s: %s\n", step, error.toRawUTF8()); ++failures; }
            return p;
        };

        if (argc > 2 && juce::String(argv[2]) == "--damaged-songs")
        {
            const int result = damagedSongs([&] { auto p = make("create instance"); beginPhase("damaged songs", 60000); return p; }, rescued);
            deadlineMs.store(0.0);
            rescued.deleteRecursively();
            return result;
        }
        const juce::String mode = argc > 3 ? juce::String(argv[2]) : juce::String();
        const int parts = argc > 5 ? juce::jlimit(1, 16, std::atoi(argv[5])) : 1, part = argc > 5 ? juce::jlimit(1, parts, std::atoi(argv[4])) : 1;
        if (mode == "--strums")
        {
            const auto one = make("create instance");
            if (one == nullptr) return 1;
            beginPhase("strums", 170000);
            const int result = playStrums(*one, juce::File(juce::String::fromUTF8(argv[3])), part, parts, argc > 6 ? juce::String::fromUTF8(argv[6]) : juce::String());
            deadlineMs.store(0.0);
            return result;
        }
        if (mode == "--save-songs" || mode == "--open-songs")
        {
            const juce::File folder(juce::String::fromUTF8(argv[3]));
            const auto one = make("create instance"), two = make("create a second instance");
            if (one == nullptr || two == nullptr) return 1;
            beginPhase("songs", 120000);
            const int result = mode == "--save-songs" ? saveSongs(*one, *two, folder, part, parts) : openSongs(*one, folder);
            deadlineMs.store(0.0);
            return result;
        }

        base = usage();
        printUsage("before any instance", base);

        // 1. Open / play / draw / close, one instance at a time, every HPPD shape.
        for (int r = 0; r < rounds; ++r)
        {
            const double t0 = nowMs();
            Track t;
            t.plugin = make("create instance");
            if (t.plugin == nullptr) break;
            beginPhase("load state (HPPD on)", 10000);
            const int shape = r % 9;   // every HPPD shape gets opened and closed
            if (!setHppdInState(*t.plugin, r % 5 != 4, shape))
            { std::printf("FAIL: could not switch HPPD on through the saved state\n"); ++failures; }
            beginPhase("start audio", 10000);
            t.startAudio();
            beginPhase("open editor", 20000);
            t.openWindow("PNORDE lifecycle");
            beginPhase("editor running", 20000);
            pump(1800);
            if (t.window != nullptr)
            {
                beginPhase("resize editor", 10000);
                t.window->setSize(t.window->getWidth() - 120, t.window->getHeight() - 80);
                pump(300);
            }
            const double tOpen = nowMs();
            beginPhase("close editor", 10000);
            t.closeWindow();
            pump(100);
            const double tClosed = nowMs();
            beginPhase("stop audio", 10000);
            t.stopAudio();
            beginPhase("delete instance", 10000);
            const double tDel0 = nowMs();
            t.plugin.reset();
            const double tDel = nowMs() - tDel0;
            pump(100);
            const auto u = usage();
            if (r == 0) afterFirst = u;
            if (r == rounds / 2) middle = u;
            last = u;
            char label[64];
            std::snprintf(label, sizeof(label), "round %d (HPPD %s)", r + 1, r % 5 != 4 ? "on" : "off");
            printUsage(label, u);
            std::printf("    blocks %d, close editor %.0f ms, delete instance %.0f ms, round %.0f ms\n",
                        t.blocks.load(), tClosed - tOpen, tDel, nowMs() - t0);
            if (t.blocks.load() < 50) { std::printf("FAIL: audio thread barely ran\n"); ++failures; }
            if (tDel > 1500.0) { std::printf("FAIL: deleting the instance took %.0f ms\n", tDel); ++failures; }
        }

        // 2. Three PNORDEs open together, closed in a mixed order. Done twice:
        //    the first pass may grow caches, the second must not grow again.
        Usage afterThree[2];
        for (int pass = 0; pass < 2; ++pass)
        {
            std::array<Track, 3> many;
            for (size_t i = 0; i < many.size(); ++i)
            {
                many[i].plugin = make("create one of three");
                if (many[i].plugin == nullptr) break;
                setHppdInState(*many[i].plugin, true, static_cast<int>(i) * 2);
                many[i].startAudio();
                beginPhase("open one of three", 20000);
                many[i].openWindow("PNORDE " + juce::String(static_cast<int>(i) + 1));
            }
            beginPhase("three editors running", 20000);
            pump(1500);
            for (size_t i : { size_t { 1 }, size_t { 0 }, size_t { 2 } })
            {
                if (many[i].plugin == nullptr) continue;
                beginPhase("close one of three", 10000);
                many[i].closeWindow();
                many[i].stopAudio();
                many[i].plugin.reset();
                pump(50);
            }
            afterThree[pass] = usage();
            printUsage(pass == 0 ? "after three at once" : "after three again", afterThree[pass]);
        }

        {
            const double again = afterThree[1].privateMb - afterThree[0].privateMb;
            std::printf("Growth between the two three-at-once passes: memory %+.1f MB, threads %+d\n",
                        again, afterThree[1].threads - afterThree[0].threads);
            if (again > 15.0) { std::printf("FAIL: memory not returned after closing instances (leak)\n"); ++failures; }
        }

        // Leak check: compare the last round with the first (the first round
        // pays one-off costs such as fonts, DirectX and JUCE's own caches).
        const double grow = last.privateMb - afterFirst.privateMb;
        const int threadGrow = last.threads - afterFirst.threads;
        const int gdiGrow = last.gdi - afterFirst.gdi, userGrow = last.user - afterFirst.user;
        std::printf("Growth from round 1 to round %d: memory %+.1f MB, threads %+d, gdi %+d, user %+d\n",
                    rounds, grow, threadGrow, gdiGrow, userGrow);
        if (rounds >= 3)
        {
            if (grow > 6.0 * (rounds - 1)) { std::printf("FAIL: memory keeps growing (leak)\n"); ++failures; }
            // Windows keeps a few pooled drawing threads after the first
            // windows open; a leak shows as threads still climbing late on.
            if (last.threads - middle.threads > 1)
            { std::printf("FAIL: threads keep piling up after instances close\n"); ++failures; }
            if (gdiGrow > 40 || userGrow > 20) { std::printf("FAIL: Windows handles leaking\n"); ++failures; }
        }
        beginPhase("JUCE shutdown + unload plug-in", 15000);
        std::fflush(stdout);
    }
    deadlineMs.store(0.0);
    std::printf(failures == 0 ? "PASS host lifecycle: no hang, no growth\n"
                              : "FAIL host lifecycle: %d problem(s)\n", failures);
    std::fflush(stdout);
    return failures == 0 ? 0 : 1;
}
