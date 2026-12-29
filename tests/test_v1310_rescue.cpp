// v0.13.1 SAFE SONGS: a song PNORDE cannot read is kept, given back when the DAW saves, and the
// window says so. With the real processor and the real editor.
//   (no arguments)            every check, one after the other
//   --only a|b|c|d            one group: a songs, b Quick Programs, c the window, d random damage
//   --pictures <folder>       pictures only
// Every file goes into a folder of its own in the temporary files, never into your documents.
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <set>

using Bytes = juce::MemoryBlock;
static juce::File place;                              // everything this test writes
static juce::File rescued() { return place.getChildFile("Rescued songs"); }
static int files() { return rescued().getNumberOfChildFiles(juce::File::findFiles); }
static void startClean() { rescued().deleteRecursively(); PnordeSongRescue::folderForTests = rescued(); }
// From here on no file can be written: a file stands where the folder should be.
static void blockFiles() { const auto wall = place.getChildFile("wall"); wall.replaceWithText("a file, no folder"); PnordeSongRescue::folderForTests = wall.getChildFile("Rescued songs"); }

static Bytes saved(PolyrhythmMIDIProcessor& p) { Bytes b; p.getStateInformation(b); return b; }
static void open(PolyrhythmMIDIProcessor& p, const Bytes& b) { p.setStateInformation(b.getData(), static_cast<int>(b.getSize())); }
static Bytes inFile(const juce::File& f) { Bytes stored, data; f.loadFileAsData(stored); return PnordePresetFormat::decode(stored, data) ? data : stored; }
static Bytes bytesOf(const std::string& s) { return Bytes(s.data(), s.size()); }
static std::string text(const Bytes& b) { return std::string(static_cast<const char*>(b.getData()), b.getSize()); }
static Bytes replaced(const Bytes& b, const std::string& what, const std::string& with)
{
    auto s = text(b); const auto at = s.find(what);
    CHECK(at != std::string::npos && what.size() == with.size(), "nothing to replace: " << what);
    if (at != std::string::npos) s.replace(at, what.size(), with);
    return bytesOf(s);
}

// The same song? Everything counts but what PNORDE writes by itself when it opens a song: pn_reset_counter goes up
// by one, the program in use notes the columns of the window, too, the number of the program stands there twice
// (pn_program_slot = PnordeProgramSelected), and an open window notes its own size.
static bool same(const Bytes& a, const Bytes& b, bool tell = true)
{
    const auto plain = [](const Bytes& song)
    {
        juce::String all;
        std::function<void(const Bytes&, int)> add = [&](const Bytes& bytes, int depth)
        {
            const auto xml = juce::AudioProcessor::getXmlFromBinary(bytes.getData(), static_cast<int>(bytes.getSize()));
            if (xml == nullptr) { all << "cannot be read"; return; }
            for (int i = 0; i < xml->getNumAttributes(); ++i)
            {
                Bytes slot;
                if (depth == 0 && xml->getAttributeName(i).startsWith("PnordeProgramSlot") && slot.fromBase64Encoding(xml->getAttributeValue(i))) { all << "\nPROGRAM "; add(slot, 1); }
                else if (const auto name = xml->getAttributeName(i); name != "pn_program_slot" && !name.startsWith("NovaEditor") && (depth == 0 || name != "PnordeVisibleColumns")) all << xml->getAttributeName(i) << "=" << xml->getAttributeValue(i) << "\n";
            }
            for (auto* child : xml->getChildIterator()) if (child->getStringAttribute("id") != "pn_reset_counter") all << child->getStringAttribute("id") << ":" << child->getStringAttribute("value") << "\n";
        };
        add(song, 0); return all;
    };
    const auto left = juce::StringArray::fromLines(plain(a)), right = juce::StringArray::fromLines(plain(b));
    for (int i = 0; i < juce::jmax(left.size(), right.size()); ++i)
        if (left[i] != right[i])
        {
            if (tell) std::cout << "first difference: " << left[i].substring(0, 150) << "   <->   " << right[i].substring(0, 150) << "\n";
            return false;
        }
    return true;
}

// PNORDE without a window, in a DAW that can play.
struct Engine
{
    FakePlayHead head;
    PolyrhythmMIDIProcessor p;
    juce::AudioBuffer<float> audio { 2, 480 };
    juce::MidiBuffer midi;
    double ppq = 0.0;
    int ringing = 0;
    Engine() { p.setPlayHead(&head); p.prepareToPlay(48000.0, 480); head.info.setBpm(120.0); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); }
    // Notes that start during `beats`, the DAW running.
    int play(double beats)
    {
        int notes = 0;
        for (double end = ppq + beats; ppq < end - 1.0e-6; ppq += 0.02)
        {
            head.info.setIsPlaying(true); head.info.setPpqPosition(ppq); midi.clear();
            p.processBlock(audio, midi);
            for (const auto m : midi)
            {
                const auto e = m.getMessage();
                if (e.isNoteOn()) { ++notes; ++ringing; }
                else if (e.isNoteOff()) ringing = std::max(0, ringing - 1);
                else if (e.isAllNotesOff() || e.isAllSoundOff()) ringing = 0;
            }
        }
        return notes;
    }
};

// A song somebody has worked on: four programs, every one different.
static Bytes realSong()
{
    Engine e;
    for (int program = 0; program < 4; ++program)
    {
        e.p.selectProgram(program);
        for (int i = 0; i < 16; ++i) { e.p.setStepEnabled(i, (i + program) % 3 == 0); e.p.setLaneValue(1, i, 40 + i + program); }
        e.p.setCellProbability(0, 2, 60 + program);
    }
    e.p.selectProgram(0);
    e.p.setChordNotes(4, { 60, 64, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 }, 2);
    return saved(e.p);
}
// Everything that can happen to it on a disk, and one from the future.
static std::vector<std::pair<const char*, Bytes>> badSongs(const Bytes& song)
{
    std::vector<std::pair<const char*, Bytes>> list;
    list.push_back({ "the end is missing", Bytes(song.getData(), song.getSize() / 2) });
    list.push_back({ "the beginning is missing", Bytes(static_cast<const char*>(song.getData()) + 700, song.getSize() - 700) });
    auto hole = song; for (size_t i = 0; i < 600; ++i) hole[song.getSize() / 3 + i] = 0;
    list.push_back({ "a hole", hole });
    list.push_back({ "one broken letter", replaced(song, "<PARAM", "(PARAM") });
    list.push_back({ "one entry twice", replaced(song, "PnordeStrumLinked=", "PnordeStrumLength=") });
    list.push_back({ "a value that cannot be", replaced(song, "PnordeProgramSelected=\"0\"", "PnordeProgramSelected=\"9\"") });
    juce::Random dice(3); Bytes noise; noise.setSize(5000); for (size_t i = 0; i < 5000; ++i) noise[i] = static_cast<char>(dice.nextInt(256));
    list.push_back({ "noise", noise });
    Bytes zeros; zeros.setSize(3000, true);
    list.push_back({ "nothing but zeros", zeros });
    list.push_back({ "three letters", bytesOf("abc") });
    auto big = song; big.setSize(PnordePresetFormat::maxPayloadBytes + 100, true);
    list.push_back({ "far too big", big });
    const std::string now = PnordeProjectVersion::displayVersion;
    // (the made-up version has to be as long as the real one: the length of the text is saved, too)
    list.push_back({ "a newer PNORDE", replaced(replaced(song, "PnordeStateSchema=\"3\"", "PnordeStateSchema=\"4\""), "PnordeSavedPluginVersion=\"" + now, "PnordeSavedPluginVersion=\"9.9.9") });
    return list;
}

// ---- a: SONGS -----------------------------------------------------------------------------------------
static void songs()
{
    using News = PolyrhythmMIDIProcessor::News;
    const auto good = realSong();
    {   // the test itself: this song can be read, and it plays
        Engine e; open(e.p, good);
        CHECK(!e.p.songIsUnread() && same(saved(e.p), good) && e.p.takeNews() == News::none, "a good song"); CHECK(e.play(4) > 0, "a good song plays");
        Engine fresh; CHECK(fresh.p.nothingMadeYet() && fresh.play(4) > 0, "a new PNORDE has a pattern that plays");
        CHECK(fresh.p.nothingMadeYet(), "playing makes no music of its own");
    }
    startClean();
    const auto bad = badSongs(good);
    for (const auto& [name, data] : bad)
    {
        Engine e; open(e.p, data);
        CHECK(e.p.songIsUnread(), name << ": not noticed");
        CHECK(saved(e.p) == data && saved(e.p) == data, name << ": the song must come back as it was");
        CHECK(e.play(8) == 0, name << ": silent"); CHECK(e.p.takeNews() == News::none, name << ": the warning itself is no news");
        Bytes now; e.p.writeSong(now); CHECK(now != data && !now.isEmpty(), name << ": UNDO and presets get PNORDE as it is");
        CHECK(files() == 0, name << ": no file without a reason");
        // the DAW opens the saved song again: still the same
        { Engine again; open(again.p, saved(e.p)); CHECK(again.p.songIsUnread() && saved(again.p) == data, name << ": saved, closed, opened"); }
        juce::File file, second;
        CHECK(e.p.saveUnreadSong(file) && file.isAChildOf(rescued()) && inFile(file) == data, name << ": the file holds everything");
        CHECK(e.p.saveUnreadSong(second) && second == file && files() == 1, name << ": one file is enough");
        e.p.startNewSong();
        CHECK(!e.p.songIsUnread() && e.play(8) > 0, name << ": START NEW plays");
        const auto fresh = saved(e.p); Engine next; open(next.p, fresh); CHECK(!next.p.songIsUnread() && same(saved(next.p), fresh), name << ": and is a song like any other");
        startClean();
    }
    {   // the music plays when the song arrives: nothing keeps ringing
        Engine e; e.play(3.1); open(e.p, bad[0].second); e.play(0.1); CHECK(e.ringing == 0, e.ringing << " notes ring on"); CHECK(e.play(4) == 0, "silent");
    }
    {   // the DAW then loads a song that can be read (UNDO in the DAW, for example)
        Engine e; open(e.p, bad[0].second); open(e.p, good);
        CHECK(!e.p.songIsUnread() && same(saved(e.p), good) && e.play(4) > 0, "the good one is there");
        CHECK(e.p.takeNews() == News::oldSongInFile && e.p.takeNews() == News::none, "told once");
        CHECK(files() == 1 && inFile(e.p.getRescuedFile()) == bad[0].second, "the other one is in a file");
        startClean(); blockFiles();
        Engine f; open(f.p, bad[0].second); open(f.p, good);
        CHECK(!f.p.songIsUnread() && same(saved(f.p), good) && f.p.takeNews() == News::oldSongInFile && f.p.getRescuedFile() == juce::File(), "no file: the window says so");
        startClean();
    }
    {   // two songs that cannot be read, one after the other
        Engine e; open(e.p, bad[0].second); open(e.p, bad[0].second); CHECK(files() == 0 && e.p.takeNews() == News::none, "the same one again is nothing new");
        open(e.p, bad[1].second); CHECK(e.p.songIsUnread() && saved(e.p) == bad[1].second && files() == 1 && inFile(e.p.getRescuedFile()) == bad[0].second, "the first makes room");
        startClean();
    }
    {   // PNORDE holds music already: that music stays, and gets saved
        Engine e; open(e.p, good); open(e.p, bad[0].second);
        CHECK(!e.p.songIsUnread() && same(saved(e.p), good) && e.play(4) > 0, "the music stays");
        CHECK(e.p.takeNews() == News::hostDataUnread && e.p.takeNews() == News::none && inFile(e.p.getRescuedFile()) == bad[0].second, "and the other one is in a file");
        startClean();
    }
    {   // what counts as music, and what does not
        const std::vector<std::pair<const char*, std::function<void(PolyrhythmMIDIProcessor&)>>> music {
            { "a step", [](auto& p) { p.setStepEnabled(1, !p.getStepEnabled(1)); } }, { "a value", [](auto& p) { p.setLaneValue(2, 5, p.getLaneValue(2, 5) == 33 ? 34 : 33); } },
            { "a chance", [](auto& p) { p.setCellProbability(1, 3, 50); } }, { "a pitch cell", [](auto& p) { p.setPitchCellEnabled(2, false); } },
            { "a chord", [](auto& p) { p.setChordNotes(0, { 60, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 }, 1); } }, { "a strum", [](auto& p) { p.setStrumStep(2, 3); } }, { "a lane", [](auto& p) { p.addOptionalLane(static_cast<int>(PnordeLane::Type::pan)); } },
            { "a program step", [](auto& p) { p.setProgramLaneValue(4, 2); } }, { "a composition", [](auto& p) { p.setCompositionMemory("v=1\nkey=2"); } },
            { "program 3", [](auto& p) { p.selectProgram(2); p.setStepEnabled(1, !p.getStepEnabled(1)); p.selectProgram(0); } } };
        for (const auto& [name, change] : music)
        {
            Engine e; change(e.p); const auto before = saved(e.p); CHECK(!e.p.nothingMadeYet(), name << " is music");
            open(e.p, bad[2].second); CHECK(!e.p.songIsUnread() && same(saved(e.p), before), name << " must stay");
        }
        Engine e; e.p.setThemeIndex(7); e.p.setEditorSize(1600, 1000); e.p.setVisibleColumns(12); e.p.setKey(5); e.p.selectProgram(1); e.p.selectProgram(0); (void) saved(e.p);
        CHECK(e.p.nothingMadeYet(), "colours, size, key and looking at the programs are not music");
        open(e.p, bad[2].second); CHECK(e.p.songIsUnread() && saved(e.p) == bad[2].second, "so the song is kept");
        startClean();
    }
    {   // a test program must never write into your documents
        PnordeSongRescue::folderForTests = juce::File();
        const auto real = PnordeSongRescue::folder(); const bool was = real.exists(); const int before = real.getNumberOfChildFiles(juce::File::findFiles);
        CHECK(real.getFileName() == "Rescued songs" && real.getParentDirectory().getFileName() == "PNORDE", "beside the presets: " << real.getFullPathName());
        Engine e; open(e.p, bad[0].second); juce::File file; CHECK(!e.p.saveUnreadSong(file) && file == juce::File() && e.p.songIsUnread(), "no wrapper, no file");
        open(e.p, good); CHECK(real.exists() == was && real.getNumberOfChildFiles(juce::File::findFiles) == before, "your documents are untouched");
        startClean();
    }
    {   // versions
        const auto by = [](const char* v) { return PnordeSongRescue::savedBy(bytesOf(std::string("xx PnordeSavedPluginVersion=\"") + v + "\" yy")); };
        CHECK(PnordeSongRescue::savedBy(good) == PnordeProjectVersion::displayVersion && by("0.13.0-candidate") == "0.13.0" && by("") == "" && PnordeSongRescue::savedBy(Bytes()) == "" && PnordeSongRescue::savedBy(bytesOf("PnordeSavedPluginVersion=\"")) == "", "who saved it");
        for (const char* v : { "1.0.1", "1.0.10", "1.1.0", "2.0.0" }) CHECK(PnordeSongRescue::isNewer(v), v << " is newer");
        for (const char* v : { "", "0.6.30", "0.9.9", "0.13.0", "0.14.1", "0.15.0", "0.16.0", "0.17.0", "0.18.0", "0.19.0", "0.20.0", "0.25.3", PnordeProjectVersion::displayVersion, "0.13" }) CHECK(!PnordeSongRescue::isNewer(v), v << " is not newer");
    }
    {   // DRAG plays the very song, not another one
        Engine e; open(e.p, good); const auto clip = e.p.renderSequence(2, 0); CHECK(clip.lengthBeats == 8.0 && !clip.events.empty(), "a clip of two bars: " << clip.lengthBeats);
    }
}

// ---- b: QUICK PROGRAMS --------------------------------------------------------------------------------
// The good song with a value in one program that nobody can read. The song itself opens.
static Bytes withBadProgram(const Bytes& song, int program)
{
    auto xml = juce::AudioProcessor::getXmlFromBinary(song.getData(), static_cast<int>(song.getSize()));
    const auto name = "PnordeProgramSlot" + juce::String(program);
    Bytes slot; CHECK(slot.fromBase64Encoding(xml->getStringAttribute(name)), "a slot");
    xml->setAttribute(name, replaced(slot, "PnordeProbability0=\"1", "PnordeProbability0=\"p").toBase64Encoding());
    Bytes b; juce::AudioProcessor::copyXmlToBinary(*xml, b); return b;
}
static juce::String slotOf(const Bytes& song, int program) { return juce::AudioProcessor::getXmlFromBinary(song.getData(), static_cast<int>(song.getSize()))->getStringAttribute("PnordeProgramSlot" + juce::String(program)); }
static void programs()
{
    using News = PolyrhythmMIDIProcessor::News;
    const auto third = static_cast<News>(static_cast<int>(News::programUnread) + 2);
    const auto good = realSong(), song = withBadProgram(good, 2);
    Engine e; open(e.p, song);
    CHECK(!e.p.songIsUnread() && e.p.takeNews() == News::none, "the song opens");
    e.p.selectProgram(1); CHECK(e.p.getSelectedProgram() == 1 && e.p.takeNews() == News::none, "the others work"); e.p.selectProgram(0);
    e.p.selectProgram(2); CHECK(e.p.getSelectedProgram() == 0 && e.p.takeNews() == third && e.p.takeNews() == News::none, "stays, and says so");
    CHECK(slotOf(saved(e.p), 2) == slotOf(song, 2), "the damaged program stays in the song as it is");
    const auto before = saved(e.p);
    CHECK(!e.p.copyProgram(2, 3) && !e.p.copyProgram(2, 0) && same(saved(e.p), before), "it is never copied over a good one");
    // the PROGRAM lane asks for it again and again: told once. A click always gets an answer.
    for (int i = 0; i < 5; ++i) e.p.applyPendingProgramChange(2);
    CHECK(e.p.takeNews() == News::none, "told already"); e.p.selectProgram(2); CHECK(e.p.takeNews() == third, "a click");
    open(e.p, song); for (int i = 0; i < 5; ++i) e.p.applyPendingProgramChange(2); CHECK(e.p.takeNews() == third && e.p.takeNews() == News::none, "a song that was opened again");
    CHECK(e.play(4) > 0, "it plays on");
    CHECK(e.p.resetProgram(2), "Reset helps"); e.p.selectProgram(2); CHECK(e.p.getSelectedProgram() == 2 && e.p.takeNews() == News::none, "and it works again");
    Engine f; open(f.p, song); CHECK(f.p.copyProgram(1, 2), "so does a copy of a good one"); f.p.selectProgram(2); CHECK(f.p.getSelectedProgram() == 2 && f.p.getLaneValue(1, 0) == 41, "program 2 is in 3 now");
    Engine g; open(g.p, good); CHECK(g.p.copyProgram(2, 3) && g.p.copyProgram(3, 0) && g.p.getSelectedProgram() == 0 && g.p.getLaneValue(1, 0) == 42, "good ones are copied as before");
}

// ---- c: THE WINDOW ------------------------------------------------------------------------------------
static PnordeNotice* card(const Rig& r) { return r.editor->noticeOpen() ? dynamic_cast<PnordeNotice*>(r.editor->notice.get()) : nullptr; }
static juce::String title(const Rig& r) { auto* c = card(r); return c != nullptr ? c->words().title : juce::String("(nothing)"); }
static juce::String words(const Rig& r) { auto* c = card(r); if (c == nullptr) return {}; auto s = c->words().text + "\n" + c->words().safe; for (const auto& w : c->words().ways) s << "\n" << w.name << "\n" << w.text; return s; }
static void press(const Rig& r, const char* button) { r.press(button, button); pump(30); }
static void openWindow(Rig& r) { r.editor.reset(); r.editor.reset(dynamic_cast<PolyrhythmMIDIEditor*>(r.p.createEditor())); r.editor->setSize(1500, 900); }
static void edit(Rig& r) { r.p.setStepEnabled(9, !r.p.getStepEnabled(9)); }
static void clickAt(PnordeNotice& c, juce::Point<int> at)
{
    const auto f = at.toFloat(); const auto now = juce::Time::getCurrentTime();
    c.mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), f, juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, f, now, 1, false));
}
// Nothing behind the message can be reached, and every word has room, in every size of the window.
static void checkCard(Rig& r, const char* what)
{
    auto* c = card(r); if (c == nullptr) { CHECK(false, what << ": no message"); return; }
    auto& e = *r.editor;
    e.setVisible(true);                                          // otherwise nothing in it can be clicked anyway
    for (const auto size : { juce::Point<int>(960, 760), juce::Point<int>(1100, 700), juce::Point<int>(2400, 1500), juce::Point<int>(1500, 900) })
    {
        e.setSize(size.x, size.y);
        bool top = c->getBounds() == e.getLocalBounds();         // only the hints and the corner that changes the size may be above it
        for (int i = e.getIndexOfChildComponent(c) + 1; i < e.getNumChildComponents(); ++i) top = top && (dynamic_cast<juce::TooltipWindow*>(e.getChildComponent(i)) != nullptr || dynamic_cast<juce::ResizableCornerComponent*>(e.getChildComponent(i)) != nullptr);
        CHECK(top, what << ": over everything at " << e.getWidth() << " x " << e.getHeight());
        CHECK(c->everythingFits(), what << ": the words fit at " << e.getWidth() << " x " << e.getHeight());
        int free = 0;
        for (int x = 3; x < e.getWidth(); x += 23) for (int y = 3; y < e.getHeight(); y += 19) if (auto* hit = e.getComponentAt(x, y); hit != c && (hit == nullptr || !c->isParentOf(hit)) && dynamic_cast<juce::ResizableCornerComponent*>(hit) == nullptr) ++free;
        CHECK(free == 0, what << ": " << free << " places behind it take clicks");
    }
    for (const int key : { int('1'), int('2'), int(juce::KeyPress::leftKey), int(juce::KeyPress::deleteKey) }) CHECK(!e.routeEditorShortcut(juce::KeyPress(key)), what << ": shortcuts rest");
    CHECK(!c->keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)) && c->isVisible(), what << ": the space bar belongs to the DAW");
    if (c->mustChoose())
    {
        CHECK(!c->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)) && !c->keyPressed(juce::KeyPress(juce::KeyPress::returnKey)) && c->isVisible(), what << ": no key closes it");
        clickAt(*c, { 5, 5 }); clickAt(*c, c->cardBounds().getCentre()); CHECK(c->isVisible(), what << ": no click closes it");
    }
}
static void window()
{
    using News = PolyrhythmMIDIProcessor::News;
    const auto good = realSong(); const auto bad = badSongs(good);
    const auto& cut = bad[0].second; const auto& newer = bad.back().second;
    startClean();
    {   // nothing to say
        Rig r; open(r.p, good); openWindow(r); pump(300); CHECK(card(r) == nullptr && r.editor->notice == nullptr, "a good song: " << title(r));
        Rig fresh; pump(300); CHECK(card(fresh) == nullptr, "a new PNORDE");
    }
    {   // the window opens: the message is there at once, and again when the window opens again
        Rig r; open(r.p, cut); openWindow(r);
        CHECK(title(r) == "PNORDE CANNOT READ THIS SONG" && card(r)->mustChoose(), title(r)); checkCard(r, "damaged");
        CHECK(words(r).contains("is damaged") && words(r).contains("stays in your song exactly as it is") && words(r).contains("Backup") && !words(r).contains("INSTALL"), words(r));
        openWindow(r); pump(300); CHECK(title(r) == "PNORDE CANNOT READ THIS SONG", "again: " << title(r));
        CHECK(saved(r.p) == cut && files() == 0, "looking at it changes nothing");
        r.editor.reset(); CHECK(saved(r.p) == cut && r.p.songIsUnread(), "closing the window changes nothing");
    }
    {   // a newer version
        Rig r; open(r.p, newer); openWindow(r); checkCard(r, "newer");
        CHECK(words(r).contains("saved with PNORDE 9.9.9. This is PNORDE " + juce::String(PnordeProjectVersion::displayVersion)) && words(r).contains("INSTALL THE NEWER PNORDE") && !words(r).contains("damaged") && !words(r).contains("Backup"), words(r));
    }
    {   // the window is open already when the song arrives, then START NEW
        Rig r; r.editor->showHelpPanel(); pump(20); open(r.p, cut); pump(500); CHECK(title(r) == "PNORDE CANNOT READ THIS SONG", "the timer: " << title(r)); checkCard(r, "over a panel");
        r.editor->dismissContainedPanel();
        press(r, "START NEW");
        CHECK(!r.p.songIsUnread() && title(r) == "READY FOR SOMETHING NEW" && files() == 1, title(r)); checkCard(r, "ready");
        const auto file = rescued().findChildFiles(juce::File::findFiles, false)[0]; CHECK(inFile(file) == cut && words(r).contains(file.getFileName()), "the file: " << words(r));
        CHECK(r.panelWith("SHOW THE FILE") == card(r), "a button for it");
        press(r, "OK"); CHECK(card(r) == nullptr, "OK closes it"); pump(300); CHECK(card(r) == nullptr, "and it stays closed: " << title(r));
        Engine next; open(next.p, saved(r.p)); CHECK(!next.p.songIsUnread(), "the new song can be saved");
        startClean();
    }
    {   // no file can be written
        Rig r; open(r.p, cut); openWindow(r); blockFiles(); press(r, "START NEW");
        CHECK(title(r) == "THE FILE COULD NOT BE WRITTEN" && r.p.songIsUnread() && saved(r.p) == cut, title(r)); checkCard(r, "no file");
        press(r, "BACK"); CHECK(title(r) == "PNORDE CANNOT READ THIS SONG" && r.p.songIsUnread(), title(r));
        press(r, "START NEW"); press(r, "TRY AGAIN"); CHECK(title(r) == "THE FILE COULD NOT BE WRITTEN", title(r));
        PnordeSongRescue::folderForTests = rescued(); press(r, "TRY AGAIN"); CHECK(title(r) == "READY FOR SOMETHING NEW" && !r.p.songIsUnread() && files() == 1, title(r));
        startClean();
        Rig q; open(q.p, cut); openWindow(q); blockFiles(); press(q, "START NEW"); press(q, "NEW WITHOUT A FILE");
        CHECK(card(q) == nullptr && !q.p.songIsUnread(), "without a file: " << title(q)); startClean(); CHECK(files() == 0, "none");
    }
    {   // the DAW loads something else meanwhile
        Rig r; open(r.p, cut); openWindow(r); open(r.p, good); pump(500);
        CHECK(title(r) == "THE UNREAD DATA IS IN A FILE" && files() == 1, title(r)); checkCard(r, "in a file"); press(r, "OK"); CHECK(card(r) == nullptr, title(r));
        blockFiles(); Rig q; open(q.p, cut); openWindow(q); open(q.p, good); pump(500);
        CHECK(title(q) == "THE UNREAD DATA IS NOT IN PNORDE ANY MORE", title(q)); checkCard(q, "not in a file"); CHECK(q.panelWith("SHOW THE FILE") == nullptr, "no file, no button"); startClean();
        // PNORDE had music
        Rig m; open(m.p, good); openWindow(m); open(m.p, cut); pump(500);
        CHECK(title(m) == "PNORDE CANNOT READ WHAT YOUR DAW SENT" && same(saved(m.p), good), title(m)); checkCard(m, "host data"); startClean(); blockFiles();
        Rig n; open(n.p, good); open(n.p, cut); openWindow(n); CHECK(words(n).contains("could not save it to a file"), words(n)); checkCard(n, "host data, no file"); startClean();
    }
    {   // presets
        const auto write = [](const char* name, const Bytes& data, bool wrapped) { Bytes b = data; if (wrapped) PnordePresetFormat::encode(data, b); const auto f = place.getChildFile(name); f.replaceWithData(b.getData(), b.getSize()); return f; };
        Rig r; const auto before = saved(r.p);
        r.editor->loadPresetFile(write("Broken.pnorde", cut, true)); CHECK(title(r) == "THIS PRESET CANNOT BE READ" && words(r).contains("\"Broken.pnorde\" is damaged") && same(saved(r.p), before) && !r.p.songIsUnread(), words(r)); checkCard(r, "preset");
        CHECK(card(r)->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)) && card(r) == nullptr, "Esc closes it");
        r.editor->loadPresetFile(write("Later.pnorde", newer, true)); CHECK(words(r).contains("\"Later.pnorde\" was saved with PNORDE 9.9.9"), words(r));
        clickAt(*card(r), card(r)->cardBounds().getCentre()); CHECK(card(r) != nullptr, "a click on the card does nothing"); clickAt(*card(r), { 4, 4 }); CHECK(card(r) == nullptr, "a click beside it closes it");
        r.editor->loadPresetFile(write("Letter.pnorde", bytesOf("Dear friend, this is no preset at all."), false)); CHECK(title(r) == "THIS PRESET CANNOT BE READ", title(r));
        CHECK(card(r)->keyPressed(juce::KeyPress(juce::KeyPress::returnKey)) && card(r) == nullptr && same(saved(r.p), before), "Return closes it");
        r.editor->loadPresetFile(place.getChildFile("Nowhere.pnorde")); CHECK(title(r) == "THIS PRESET CANNOT BE READ", title(r)); press(r, "OK");
        r.editor->loadPresetFile(write("Fine.pnorde", good, true)); CHECK(card(r) == nullptr && same(saved(r.p), good), "a good one: " << title(r));
        const auto target = place.getChildFile("Mine.pnorde"); r.editor->savePresetFile(target); CHECK(card(r) == nullptr && same(inFile(target), good), "saved");
        r.editor->savePresetFile(place.getChildFile("no folder").getChildFile("Mine.pnorde")); CHECK(title(r) == "THE PRESET WAS NOT SAVED", title(r)); checkCard(r, "not saved"); press(r, "OK");
        r.editor->sayNoPresetFolder(); checkCard(r, "no preset folder"); press(r, "OK");
        // a file that was rescued opens as soon as it can be read
        juce::File kept; CHECK(PnordeSongRescue::putIntoFile(good, kept), "a file"); edit(r); r.editor->loadPresetFile(kept); CHECK(card(r) == nullptr && same(saved(r.p), good), "rescued"); startClean();
    }
    {   // UNDO, REDO and the programs
        Rig r; auto& e = *r.editor;
        const auto edit = [&](int step) { e.beginEdit(); r.p.setStepEnabled(step, !r.p.getStepEnabled(step)); e.finishEdit(); };
        edit(1); edit(3); const auto now = saved(r.p); e.undoStates.back() = cut; e.undoEdit();
        CHECK(title(r) == "THIS STEP CANNOT BE UNDONE" && same(saved(r.p), now) && e.undoStates.size() == 1, title(r)); checkCard(r, "undo"); press(r, "OK");
        e.undoEdit(); CHECK(card(r) == nullptr && !same(saved(r.p), now, false) && e.redoStates.size() == 1, "the step before it works"); e.redoStates.back() = cut; e.redoEdit(); CHECK(title(r) == "THIS STEP CANNOT BE REPEATED", title(r)); press(r, "OK");
        open(r.p, withBadProgram(good, 2)); pump(300); CHECK(card(r) == nullptr, title(r)); e.quickPrograms[2].onClick(); pump(500);
        CHECK(title(r) == "PROGRAM 3 CANNOT BE READ" && words(r).contains("stays on program 1") && r.p.getSelectedProgram() == 0, title(r) << words(r)); checkCard(r, "program"); press(r, "OK");
        CHECK(r.p.takeNews() == News::none, "told once");
    }
    {   // looks: another theme, drawn over everything, readable in every theme
        Rig r; open(r.p, cut); openWindow(r); auto& e = *r.editor;
        for (int t = 0; t < themeCount; ++t)
        {
            r.p.setThemeIndex(t); e.themeIndex = t; e.applyTheme(); auto* c = card(r); const auto& look = themes[t];
            CHECK(c->palette.paper == look.paper && c->everythingFits(), "theme " << t);
            const auto box = look.paper.interpolatedWith(look.teal, 0.18f);
            CHECK(PnordeStyle::contrast(look.paper, look.ink) >= 4.5f && PnordeStyle::contrast(box, look.ink) >= 4.5f, "readable in theme " << look.name << ": " << PnordeStyle::contrast(look.paper, look.ink) << ", " << PnordeStyle::contrast(box, look.ink));
            for (auto* b : c->buttons) CHECK(PnordeStyle::contrast(b->findColour(juce::TextButton::buttonColourId), b->findColour(juce::TextButton::textColourOffId)) >= 4.5f, "a button in theme " << look.name);
        }
        const auto image = e.createComponentSnapshot(e.getLocalBounds(), true, 1.0f); const auto area = card(r)->cardBounds().reduced(12); const auto& look = themes[e.themeIndex];
        const auto box = look.paper.interpolatedWith(look.teal, 0.18f); int plain = 0, all = 0;
        for (int x = area.getX(); x < area.getRight(); x += 3) for (int y = area.getY(); y < area.getBottom(); y += 3) { const auto p = image.getPixelAt(x, y); ++all; if (p == look.paper || p == box) ++plain; }
        CHECK(plain > all * 6 / 10, "nothing shines through the card: " << plain << " of " << all);
    }
    {   // the window closes while a click is on its way
        Rig r; open(r.p, cut); openWindow(r); r.press("START NEW", "START NEW"); r.editor.reset(); pump(50); CHECK(r.p.songIsUnread() && saved(r.p) == cut, "nothing happened");
        Rig q; q.editor->say("ONE", "word"); q.press("OK", "OK"); q.editor->say("TWO", "words"); pump(50); CHECK(title(q) == "TWO", "a new message is not closed by an old click: " << title(q));
        q.editor->say("A LONG PATH", "C:\\" + juce::String::repeatedString("averylongfoldernamewithoutanyspaces", 6)); checkCard(q, "a long path");
    }
}

// ---- d: RANDOM DAMAGE ---------------------------------------------------------------------------------
// Whatever happens to a song on a disk: PNORDE reads it, or gives it back unchanged. It never crashes.
static void randomDamage(int seed, int rounds)
{
    startClean();
    const auto good = realSong(); juce::Random dice(seed);
    int read = 0, kept = 0, programsLost = 0;
    for (int n = 0; n < rounds; ++n)
    {
        auto song = good; const auto size = static_cast<int>(song.getSize());
        const auto any = [&] { return static_cast<size_t>(dice.nextInt(static_cast<int>(song.getSize()))); };
        switch (dice.nextInt(6))
        {
            case 0: for (int i = dice.nextInt(4) + 1; --i >= 0;) song[any()] = static_cast<char>(dice.nextInt(256)); break;                       // wrong bytes
            case 1: { const auto at = any(); song[at] = static_cast<char>(song[at] ^ (1 << dice.nextInt(8))); break; }                              // one wrong bit
            case 2: song.setSize(static_cast<size_t>(dice.nextInt(size) + 1)); break;                                                                // cut
            case 3: { const auto from = any(), to = any(); const auto many = juce::jmin(size_t(512), song.getSize() - juce::jmax(from, to)); std::memmove(static_cast<char*>(song.getData()) + to, static_cast<const char*>(song.getData()) + from, many); break; }  // a piece in the wrong place
            case 4: { const auto at = any(); song.removeSection(at, static_cast<size_t>(dice.nextInt(300) + 1)); break; }                            // a piece missing
            default: { auto letters = text(song); const char* signs[] { "\"", "<", ">", "=", "&", "," }; const char* wrong[] { "<", "&#0;", "\"\"", "]]>", "-", "9" }; const auto at = letters.find(signs[dice.nextInt(6)], any()); if (at != std::string::npos) letters.replace(at, 1, wrong[dice.nextInt(6)]); song = bytesOf(letters); }   // a wrong letter
        }
        Engine e; open(e.p, song);
        if (e.p.songIsUnread()) { ++kept; CHECK(saved(e.p) == song, "round " << n << ": not given back as it was"); continue; }
        ++read;
        for (int program = 1; program < 4; ++program)
        {
            e.p.selectProgram(program); const auto news = e.p.takeNews();
            if (e.p.getSelectedProgram() != program) { ++programsLost; CHECK(static_cast<int>(news) == static_cast<int>(PolyrhythmMIDIProcessor::News::programUnread) + program, "round " << n << ": program " << program + 1 << " says nothing"); }
        }
        const auto again = saved(e.p); Engine f; open(f.p, again); CHECK(!f.p.songIsUnread(), "round " << n << ": what was read can be saved and read again");
        if (const auto keep = juce::SystemStats::getEnvironmentVariable("PNORDE_KEEP", {}); f.p.songIsUnread() && keep.isNotEmpty())     // look at both files yourself
        { const juce::File folder(keep); folder.createDirectory(); folder.getChildFile("damaged.txt").replaceWithData(song.getData(), song.getSize()); folder.getChildFile("saved.txt").replaceWithData(again.getData(), again.getSize()); }
    }
    std::cout << "random damage " << seed << ": " << rounds << " songs, " << read << " could be read, " << kept << " were kept as they were, " << programsLost << " single programs could not be read\n";
    CHECK(read > rounds / 20 && kept > rounds / 20, "the damage is too weak or too strong for a test");
}

static void pictures(const juce::File& folder)
{
    folder.createDirectory(); startClean();
    const auto save = [&](Rig& r, const juce::String& name)
    {
        pump(60); const auto image = r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f);
        const auto file = folder.getChildFile("v0131_" + name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out);
    };
    const auto good = realSong(); const auto bad = badSongs(good);
    // As in the plug-in: the places are in your documents. (Only shown here, nothing is written there.)
    const auto real = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Altered Wave Studios").getChildFile("PNORDE").getChildFile("Rescued songs");
    for (const int theme : { 0, 3, 12 })
    {
        const auto end = "_" + juce::String(theme);
        Rig r(theme); open(r.p, bad[0].second); r.p.setThemeIndex(theme); openWindow(r); save(r, "song_damaged" + end);
        Rig q(theme); open(q.p, bad.back().second); q.p.setThemeIndex(theme); openWindow(q); save(q, "song_newer" + end);
        if (theme == 0) { q.editor->setSize(960, 760); save(q, "song_newer_small" + end); }
        PnordeSongRescue::folderForTests = real; r.editor->showSongWarning(true); save(r, "no_file" + end); startClean();
        Rig s(theme); open(s.p, withBadProgram(good, 2)); s.p.setThemeIndex(theme); openWindow(s);
        s.editor->say("READY FOR SOMETHING NEW", "The pattern you see is yours to use now. What PNORDE could not read is saved in this file:\n" + pnordeWhere(real.getChildFile("Song 2026-12-23 14.30.12.pnorde")) + "\nIf a later PNORDE can read it, LOAD PRESET will open it.", place, true); save(s, "ready" + end);
        s.editor->notice->setVisible(false); s.p.selectProgram(2); s.editor->tellNews(); save(s, "program" + end);
    }
}

int main(int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    place = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("PNORDE rescue test " + juce::String::toHexString(juce::Random::getSystemRandom().nextInt64()), {}, false);
    place.createDirectory(); startClean();
    const juce::String how = argc > 1 ? juce::String::fromUTF8(argv[1]) : juce::String(), what = argc > 2 ? juce::String::fromUTF8(argv[2]) : juce::String();
    const auto wanted = [&](const char* group) { return how.isEmpty() || (how == "--only" && what == group); };
    if (how == "--pictures") pictures(juce::File(what));
    if (wanted("a")) songs();
    if (wanted("b")) programs();
    if (wanted("c")) window();
    if (wanted("d")) randomDamage(argc > 3 ? std::atoi(argv[3]) : 1, argc > 4 ? std::atoi(argv[4]) : 150);
    place.deleteRecursively();
    if (failures == 0) std::cout << "PASS: v0.13.1 safe songs\n";
    else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
