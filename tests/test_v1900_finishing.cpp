// v0.19.0 FINISHING: unsaved changes, interface size, left-handed pictures, PRACTICE, starter songs.
//   (no arguments)        every check, one after the other
//   --only a|b|c|d|e      one group, to run them side by side
//                         a your DAW hears about every change, and about nothing else
//                         b INTERFACE SIZE: every screen, the window, songs keep their size, preferences of two PNORDEs
//                         c LEFT-HANDED: the pictures are mirrored, the switch is remembered
//                         d PRACTICE: count-in, rounds, every strum, picture = sound, with and without the DAW
//                         e STARTER SONGS: chords, strum, bass, one UNDO step, your setup stays
//   --pictures <folder>   draws all of it
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <algorithm>
#include <set>
#include <vector>

using P = PolyrhythmMIDIProcessor;
using W = PnordeComposerPanel;

static juce::MemoryBlock songOf(P& p) { juce::MemoryBlock m; p.writeSong(m); return m; }
// What is different between two songs, in words (for a failure).
// PNORDE counts how often its sequence was started again (pn_reset_counter); that is no part of the music.
static juce::String difference(const juce::MemoryBlock& a, const juce::MemoryBlock& b)
{
    const auto x = juce::AudioProcessor::getXmlFromBinary(a.getData(), int(a.getSize())), y = juce::AudioProcessor::getXmlFromBinary(b.getData(), int(b.getSize())); if (x == nullptr || y == nullptr) return "unreadable";
    for (auto* z : { x.get(), y.get() }) { if (auto* c = z->getChildByAttribute("id", "pn_reset_counter")) z->removeChildElement(c, true); z->removeAttribute("PnordeProgramSlot" + z->getChildByAttribute("id", "pn_program_slot")->getStringAttribute("value").upToFirstOccurrenceOf(".", false, false)); }
    juce::String s; for (int i = 0; i < x->getNumAttributes(); ++i) if (const auto n = x->getAttributeName(i); y->getStringAttribute(n) != x->getAttributeValue(i)) s << n << ": " << x->getAttributeValue(i).substring(0, 50) << " / " << y->getStringAttribute(n).substring(0, 50) << "; ";
    for (int i = 0; i < y->getNumAttributes(); ++i) if (!x->hasAttribute(y->getAttributeName(i))) s << "+" << y->getAttributeName(i) << "; ";
    for (auto* c : x->getChildIterator()) if (auto* d = y->getChildByAttribute("id", c->getStringAttribute("id")); d == nullptr || !d->isEquivalentTo(c, true)) s << c->getStringAttribute("id") << " " << c->getStringAttribute("value") << " / " << (d == nullptr ? juce::String("-") : d->getStringAttribute("value")) << "; "; return s.substring(0, 700);
}
static const char* const guitarSong = "v=1\nseed=5\ngenre=4\nperformer=2\nkey=10\nscale=4\nselected=0\ncomplexity=80\nblocks=9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,";
static const char* const pianoSong = "v=1\nseed=5\ngenre=11\nperformer=10\nkey=1\nscale=3\nselected=0\ncomplexity=70\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,";

// ---- a: unsaved changes --------------------------------------------------------------------------------------
struct Daw final : juce::AudioProcessorListener
{
    P& p; int told = 0, other = 0;
    explicit Daw(P& processor) : p(processor) { p.addListener(this); }
    ~Daw() override { p.removeListener(this); }
    void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& d) override { if (d.nonParameterStateChanged) ++told; else ++other; }
    int take() { const int n = told; told = 0; return n; }
};
static void unsavedChanges()
{
    P p; p.prepareToPlay(48000.0, 480);
    Daw daw(p);
    auto open = [&] { return std::unique_ptr<PolyrhythmMIDIEditor>(dynamic_cast<PolyrhythmMIDIEditor*>(p.createEditor())); };
    auto e = open(); pump(1400);
    CHECK(daw.take() == 0, "opening the window is not a change");
    e->keyPressed(juce::KeyPress('q')); pump(2600); CHECK(daw.take() == 0, "a key that does nothing is not a change");
    // looking changes nothing: a program you never used still starts as a copy of the one you come from
    p.setLaneValue(3, 2, 33); for (int i = 0; i < 3; ++i) { ++e->keyInputs; e->unsaved.looked = -1.0e9; e->lookForChanges(); } CHECK(daw.take() == 1, "found"); p.setLaneValue(3, 2, 34); { P q; q.prepareToPlay(48000.0, 480); juce::MemoryBlock x, y; q.lookAtSong(x); q.lookAtSong(y); CHECK(x == y, "twice the same"); q.writeSong(y); CHECK(x == y, "and the same bytes as a real save"); }
    p.selectProgram(2); CHECK(p.getLaneValue(3, 2) == 34, "program 3 starts as a copy: " << p.getLaneValue(3, 2)); p.selectProgram(0); ++e->keyInputs; e->unsaved.looked = -1.0e9; e->lookForChanges(); daw.take();
    // with and without an Undo step
    e->beginEdit(); p.setLaneValue(2, 3, 17); e->finishEdit(); CHECK(daw.take() == 1, "a change with Undo is told at once");
    e->beginEdit(); p.setLaneValue(2, 3, 17); e->finishEdit(); CHECK(daw.take() == 0, "the same value again is no change");
    e->undoEdit(); CHECK(daw.take() == 1, "UNDO"); e->redoEdit(); CHECK(daw.take() == 1, "REDO"); e->keyPressed(juce::KeyPress('q')); pump(2600); daw.take();
    p.setLaneValue(1, 5, 9); e->keyPressed(juce::KeyPress('q')); pump(1500); CHECK(daw.take() == 1, "a change without Undo is found within a second or so"); pump(1300); CHECK(daw.take() == 0, "and told once");
    // every list and every switch in the main window
    const auto look = [&] { ++e->keyInputs; e->unsaved.looked = -1.0e9; e->lookForChanges(); return daw.take(); };
    look(); int lists = 0, changedOnes = 0;
    std::vector<juce::ComboBox*> boxes; std::function<void(juce::Component&)> walk = [&](juce::Component& c) { for (auto* child : c.getChildren()) { if (auto* b = dynamic_cast<juce::ComboBox*>(child)) boxes.push_back(b); walk(*child); } }; walk(*e);
    for (auto* b : boxes)
    {
        const auto before = songOf(p); const int was = b->getSelectedId();
        for (int i = 0; i < b->getNumItems(); ++i) if (b->getItemId(i) != was && b->getItemId(i) > 0) { b->setSelectedId(b->getItemId(i), juce::sendNotificationSync); break; }
        const bool differs = songOf(p) != before; ++lists; changedOnes += differs;
        const int heard = daw.take() + look(); CHECK((heard > 0) == differs, "list " << b->getName() << " / " << b->getTooltip() << ": changed " << differs << ", told " << heard);
    }
    CHECK(changedOnes >= 5, "lists that change the song: " << changedOnes); std::cout << lists << " lists, " << changedOnes << " of them change the song, all told\n";
    // the DAW opens another song
    P other; other.prepareToPlay(48000.0, 480); for (int i = 0; i < 16; ++i) other.setLaneValue(1, i, i - 7); juce::MemoryBlock theirs; other.getStateInformation(theirs);
    p.setStateInformation(theirs.getData(), int(theirs.getSize())); pump(700); e->keyPressed(juce::KeyPress('q')); pump(2600);
    CHECK(daw.take() == 0 && p.getLaneValue(1, 3) == -4, "a song your DAW opens is not a change");
    // playing
    juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; FakePlayHead head; p.setPlayHead(&head); head.info.setBpm(120.0); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
    const auto before = songOf(p);
    for (int b = 0; b < 1600; ++b) { head.info.setIsPlaying(true); head.info.setPpqPosition(b * 0.02); midi.clear(); p.processBlock(audio, midi); if (b % 400 == 0) CHECK(look() == 0, "playing is not a change"); }
    CHECK(difference(before, songOf(p)).isEmpty(), "the song is the same while it plays"); head.info.setIsPlaying(false); midi.clear(); p.processBlock(audio, midi);
    // COMPOSITION and closing at once
    e->showBandPanel(); pump(30); look(); if (auto* w = dynamic_cast<W*>(e->popupOverlay == nullptr ? nullptr : [&]() -> juce::Component* { juce::Component* f = nullptr; std::function<void(juce::Component&)> in = [&](juce::Component& c) { for (auto* k : c.getChildren()) { if (dynamic_cast<W*>(k)) f = k; in(*k); } }; in(*e); return f; }())) { w->applyNow(); CHECK(daw.take() == 1, "APPLY"); } else CHECK(false, "no COMPOSITION window");
    look(); p.setLaneValue(1, 6, 11); ++e->keyInputs; e.reset(); CHECK(daw.take() == 1, "a change just before the window closes");
    e = open(); ++e->keyInputs; e.reset(); CHECK(daw.take() == 0, "opened and closed: no change"); CHECK(daw.other == 0, "nothing else was told: " << daw.other); p.setPlayHead(nullptr);
    // the number itself
    juce::MemoryBlock m = songOf(p); const auto one = PnordeUnsaved::fingerprint(m.getData(), m.getSize()); int same = 0; for (size_t i = 0; i < m.getSize(); i += 997) { m[i] = char(m[i] ^ 1); same += PnordeUnsaved::fingerprint(m.getData(), m.getSize()) == one; m[i] = char(m[i] ^ 1); } CHECK(same == 0 && PnordeUnsaved::fingerprint(m.getData(), m.getSize()) == one, "one bit anywhere is seen");
    const auto t = juce::Time::getMillisecondCounterHiRes(); juce::uint64 sum = 0; for (int i = 0; i < 100; ++i) sum += PnordeUnsaved::fingerprint(m.getData(), m.getSize()); std::cout << "one look: " << (juce::Time::getMillisecondCounterHiRes() - t) / 100.0 << " ms for " << m.getSize() / 1024 << " KB" << (sum == 1 ? "!" : "") << " (without writing the song)\n";
}

// ---- b: interface size ------------------------------------------------------------------------------------------
static void interfaceSize()
{
    using namespace PnordeInterfaceSize;
    for (const auto& [w, h, automaticSize] : std::initializer_list<std::tuple<int, int, int>> { { 1920, 1152, 100 }, { 1920, 1032, 100 }, { 1280, 672, 80 }, { 1536, 816, 100 }, { 1366, 720, 90 }, { 2560, 1392, 100 }, { 3840, 2112, 100 }, { 800, 560, 75 }, { 0, 0, 100 } })
    {
        const auto r = room(w, h); CHECK(automatic(r) == automaticSize, w << " x " << h << ": AUTO " << automatic(r));
        for (int preference = -50; preference <= 500; preference += 5)
        {
            const int percent = percentFor(preference, r); CHECK(std::find(choices.begin(), choices.end(), percent) != choices.end() && (fits(percent, r) || percent == 75), w << " x " << h << ", " << preference << ": " << percent);
            for (const auto wanted : { Size { 960, 760 }, Size { 1720, 1080 }, Size { 2800, 1620 } })
            {
                const auto s = window(wanted, percent, r); CHECK(s.w >= 960 && s.h >= 760 && s.w <= std::max(960, wanted.w) && s.h <= std::max(760, wanted.h), "never bigger than wanted");
                if (fits(percent, r)) CHECK(s.w * percent <= r.w * 100 && s.h * percent <= r.h * 100, "it fits");
                if (wanted.w * percent <= r.w * 100 && wanted.h * percent <= r.h * 100) CHECK(s.w == wanted.w && s.h == wanted.h, "what fits stays");
            }
        }
    }
    P p; p.prepareToPlay(48000.0, 480);
    const auto open = [&] { return std::unique_ptr<PolyrhythmMIDIEditor>(dynamic_cast<PolyrhythmMIDIEditor*>(p.createEditor())); };
    const auto onScreen = [](juce::Component& c) { return c.localAreaToGlobal(c.getLocalBounds()); };
    PolyrhythmMIDIEditor::screenForTests = { 0, 0, 1920, 1200 };
    {
        auto e = open(); CHECK(e->interfacePercent() == 100 && e->getWidth() == 1720 && e->getHeight() == 1080 && !e->isTransformed(), "nothing chosen: as before, " << e->getWidth() << " x " << e->getHeight());
        juce::Component host; host.addAndMakeVisible(*e); e->setTopLeftPosition(0, 0);
        for (int c : choices)
        {
            e->saveUserPreference("interfaceSize", c); e->applyInterfaceSize(); const auto now = onScreen(*e);
            CHECK(e->interfacePercent() == c && std::abs(e->getTransform().mat00 - float(c) / 100.0f) < 0.001f, c << " %"); CHECK(now.getWidth() <= 1920 && now.getHeight() <= 1168 && e->getWidth() >= 960 && e->getHeight() >= 760, c << " %: " << now.toString());
            const auto needs = e->getBoundsInParent(); CHECK(std::abs(needs.getWidth() - now.getWidth()) <= 1 && std::abs(needs.getHeight() - now.getHeight()) <= 1, "the DAW gives it the room it needs: " << needs.toString());
            host.setSize(needs.getWidth(), needs.getHeight()); const auto picture = host.createComponentSnapshot(needs.withZeroOrigin(), true, 1.0f); CHECK(picture.isValid(), "drawn");
        }
        e->saveUserPreference("interfaceSize", 0); e->applyInterfaceSize(); CHECK(e->getWidth() == 1720 && e->getHeight() == 1080 && e->interfacePercent() == 100, "back to 100 %: the old size, " << e->getWidth() << " x " << e->getHeight());
        e->saveUserPreference("interfaceSize", 150); e->applyInterfaceSize(); e->setSize(1000, 762); e->saveUserPreference("interfaceSize", 0); e->applyInterfaceSize(); CHECK(e->getWidth() == 1000 && e->getHeight() == 762, "a size you dragged yourself stays");
        e->setScaleFactor(1.5f); e->saveUserPreference("interfaceSize", 80); e->applyInterfaceSize(); CHECK(std::abs(e->getTransform().mat00 - 1.2f) < 0.001f, "together with the scale of the DAW: " << e->getTransform().mat00);
        e->saveUserPreference("interfaceSize", 0); host.removeAllChildren();
    }
    PolyrhythmMIDIEditor::screenForTests = { 0, 0, 1280, 672 };                              // a 1080p laptop at 150 %
    { p.setEditorSize(1720, 1080); auto e = open(); const auto now = onScreen(*e); CHECK(e->interfacePercent() == 80 && now.getWidth() <= 1280 && now.getHeight() <= 640, "a small laptop: " << now.toString() << ", " << e->interfacePercent() << " %"); }
    PolyrhythmMIDIEditor::screenForTests = {};
    {   // two PNORDEs, one file: neither forgets what the other saved
        P q; q.prepareToPlay(48000.0, 480); auto a = open(); std::unique_ptr<PolyrhythmMIDIEditor> b(dynamic_cast<PolyrhythmMIDIEditor*>(q.createEditor()));
        b->saveUserPreference("strumCardView", 2); a->saveUserPreference("guideSeen", true); b->saveUserPreference("compositionMoreTools", 3);
        juce::PropertiesFile::Options o; o.storageFormat = juce::PropertiesFile::storeAsXML; juce::PropertiesFile f(PolyrhythmMIDIEditor::settingsFileForTests, o); CHECK(f.getIntValue("strumCardView") == 2 && f.getBoolValue("guideSeen") && f.getIntValue("compositionMoreTools") == 3, "all three are in the file");
        a->saveUserPreference("strumCardView", 0); a->saveUserPreference("guideSeen", false); a->saveUserPreference("compositionMoreTools", 0);
        // the Preferences window
        PnordePreferencesPanel* prefs = nullptr; std::function<void(juce::Component&)> in = [&](juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* f2 = dynamic_cast<PnordePreferencesPanel*>(k)) prefs = f2; in(*k); } };
        for (const bool found : { true, false })      // v0.24.0: with the two lines about HPPD, and without them
        {
        PnordeSecrets::setHppd(found); a->openPreferencesPanel(); pump(20); prefs = nullptr; in(*a);
        if (prefs == nullptr) { CHECK(false, "no Preferences"); return; }
        CHECK(prefs->hppd.isVisible() == found && prefs->fps.isVisible() == found, "HPPD is " << (found ? "there" : "hidden"));
        std::vector<juce::Component*> kids; for (auto* k : prefs->getChildren()) if (k->isVisible()) kids.push_back(k);
        CHECK(kids.size() > 20, "the controls: " << kids.size());
        for (size_t i = 0; i < kids.size(); ++i) { CHECK(prefs->getLocalBounds().contains(kids[i]->getBounds()) && !kids[i]->getBounds().isEmpty(), "inside"); for (size_t k = 0; k < i; ++k) CHECK(!kids[i]->getBounds().intersects(kids[k]->getBounds()), "two controls on one place: " << kids[i]->getBounds().toString() << " / " << kids[k]->getBounds().toString()); }
        }
        prefs->interfaceSize.setSelectedId(125, juce::sendNotificationSync); CHECK(a->interfacePercent() == 125, "Preferences: 125 %"); prefs->interfaceSize.setSelectedId(1, juce::sendNotificationSync); CHECK(a->interfacePercent() == 100, "AUTO");
        prefs->leftHanded.setToggleState(true, juce::dontSendNotification); prefs->leftHanded.onClick(); CHECK(PnordeHandedness::left(), "Preferences: left-handed"); prefs->leftHanded.setToggleState(false, juce::dontSendNotification); prefs->leftHanded.onClick(); CHECK(!PnordeHandedness::left(), "and back");
    }
    std::cout << "every screen, every size\n";
}

// ---- c: left-handed ---------------------------------------------------------------------------------------------
static void leftHanded()
{
    const juce::Colour hot(0xffff0000);
    PnordeDiagramView::Look look { juce::Colours::black, juce::Colours::white, hot, hot, juce::Colours::blue };
    const auto mask = [&](const juce::Image& i, int x, int y) { const auto c = i.getPixelAt(x, y); return c.getRed() > 200 && c.getGreen() < 60 && c.getBlue() < 60; };
    int boards = 0;
    for (int on = 0; on < PnordeChordDiagram::instrumentCount; ++on)
    {
        if (!PnordeChordDiagram::isStringed(on)) continue;
        for (int root = 48; root < 60; ++root) for (const auto& shape : { std::vector<int> { 0, 4, 7, 12 }, { 0, 3, 7, 10 } })
        {
            std::vector<int> notes; for (int n : shape) notes.push_back(root + n); PnordeDiagramView::Picture p; p.set(notes.data(), int(notes.size()), on, -1); if (!p.board.valid) continue;
            const auto draw = [&](bool left, bool tiny) { PnordeHandedness::left() = left; juce::Image i(juce::Image::RGB, 200, 200, true); juce::Graphics g(i); if (tiny) PnordeDiagramView::tinyNeck(g, { 0, 0, 200, 60 }, p.board, look, [&](int) { return hot; }); else PnordeDiagramView::fretboard(g, { 0, 0, 200, 200 }, p.board, look, 1.0f, [&](int) { return hot; }); PnordeHandedness::left() = false; return i; };
            for (bool tiny : { false, true })
            {
                const auto r = draw(false, tiny), l = draw(true, tiny); int both = 0, one = 0;
                for (int y = 0; y < 200; ++y) for (int x = 0; x < 200; ++x) { const bool a = mask(r, 199 - x, y), b = mask(l, x, y); both += a && b; one += a != b; }
                CHECK(both > 10 && one < both * (tiny ? 1.2 : 0.35), PnordeChordDiagram::instrumentName(on) << " " << root << (tiny ? " tiny" : "") << ": mirrored " << both << ", different " << one);
            }
            ++boards;
        }
    }
    CHECK(boards > 60, boards << " chord charts"); std::cout << boards << " chord charts, mirrored\n";
    // the moving guitar: the neck changes sides, the thick string stays on top
    Composer c(guitarSong); auto& w = c.panel(); c.press("5  LEARN"); c.press("YOUR STRUM"); pump(10);
    const auto stage = [&] { juce::Image i(juce::Image::RGB, 922, 664, true); juce::Graphics g(i); w.paintMyStrum(g); return i; };
    const auto normal = stage(); CHECK(PnordeHandedness::left() == false, "off to begin with");
    auto* owner = w.findParentComponentOfClass<PnordeHandedness>(); CHECK(owner == c.r.editor.get(), "the menu finds the window"); if (owner == nullptr) return;
    owner->setLeftHanded(true); const auto mirrored = stage(); int different = 0; for (int y = 264; y < 470; y += 2) for (int x = 242; x < 894; x += 2) different += normal.getPixelAt(x, y) != mirrored.getPixelAt(x, y); CHECK(different > 2000, "another picture: " << different);
    int below = 0; for (int y = 480; y < 574; y += 2) for (int x = 242; x < 894; x += 2) below += normal.getPixelAt(x, y) != mirrored.getPixelAt(x, y); CHECK(below == 0, "the count is the same");
    { Rig again; CHECK(PnordeHandedness::left(), "remembered"); } owner->setLeftHanded(false); { Rig again; CHECK(!PnordeHandedness::left(), "and off again"); } const auto back = stage(); int off = 0; for (int y = 234; y < 580; ++y) for (int x = 20; x < 900; ++x) off += back.getPixelAt(x, y) != normal.getPixelAt(x, y); CHECK(off == 0, "exactly as before: " << off);
}

// ---- d: practice ------------------------------------------------------------------------------------------------
static void practice()
{
    using namespace PnordeHearLoop;
    int plans = 0, strokes_ = 0;
    // every strum there is, on its chord
    for (const char* song : { guitarSong, pianoSong })
        for (int meter : { 0, 1, 2 })
        {
            Composer c(song); auto& w = c.panel(); c.press("5  LEARN"); c.press("YOUR STRUM"); w.meterSelect.setSelectedId(meter + 1, juce::sendNotificationSync); pump(5);
            for (int k = 0; k < PnordeStrum::libraryCount(); k += song == guitarSong && meter == 0 ? 1 : 5)
            {
                const int pattern = PnordeStrum::libraryIndex(k);
                w.showStrumOf(0, PnordeBand::packedFor(w.result, 3, pattern)); const auto& s = w.shownStrum; if (s.moments.empty()) continue;
                const int bars = juce::jlimit(1, 8, s.bars); w.practising = true; w.sounding = W::aRhythm; const auto tape = w.practiceTape(); w.practising = false; w.sounding = W::nothing; const auto& plan = w.practice;
                const juce::String name = juce::String(PnordeStrum::pattern(pattern).name) + " " + PnordeMeter::get(meter).name;
                if (tape.empty()) { CHECK(w.strumAtSpeed(bars, 1.0).empty(), name << ": no practice"); continue; }
                CHECK(plan.rounds.size() == 6 && plan.counts == PnordeBand::beatsPerBar(s.meter) && std::abs(plan.count - PnordeMeter::barBeats(s.meter) * 2.0) < 1.0e-6, name << ": count " << plan.counts << " in " << plan.count);
                const auto once = w.strumAtSpeed(bars, 1.0); int hits = 0; for (const auto& e : once.events) hits += e.on && e.code < 128 && e.value > 0;
                double at = plan.count; auto ordered = tape; ordered.tidy();
                for (size_t r = 0; r < plan.rounds.size(); ++r)
                {
                    const auto& round = plan.rounds[r]; const double music = round.length * round.speed, bar = PnordeMeter::barBeats(s.meter);
                    CHECK(std::abs(round.start - at) < 1.0e-6 && music >= 4 * bar - 1.0e-6 && music <= 11 * bar + 1.0e-6 && std::abs(std::fmod(music / bar + 0.5, 1.0) - 0.5) < 1.0e-5, name << ", round " << r << ": " << music << " beats"); at += round.length;
                    if (r > 0) CHECK(round.speed > plan.rounds[r - 1].speed, "faster"); int here = 0; std::map<std::pair<int, int>, int> on;
                    for (const auto& e : ordered.events) if (e.beat > round.start - 1.0e-7 && e.beat < round.start + round.length - 1.0e-7 && e.on && e.code < 128) ++here;
                    CHECK(here == hits * juce::roundToInt(music / (bars * bar)), name << ", round " << r << ": " << here << " notes, once " << hits); strokes_ += here;
                    for (const auto& e : ordered.events) { if (e.beat > round.start + round.length + 1.0e-7) break; if (e.code < 128 && !(e.on && e.beat > round.start + round.length - 1.0e-7)) on[{ e.part, e.code }] = e.on ? 1 : 0; } for (const auto& [n, sounds] : on) CHECK(sounds == 0, name << ": note " << n.second << " hangs at the end of round " << r);
                    const auto middle = PnordePractice::where(plan, round.start + round.length * 0.5); CHECK(middle.round == int(r) && middle.counting == 0 && std::abs(middle.beat - music * 0.5) < 1.0e-6, "where");
                }
                CHECK(std::abs(tape.length - at) < 1.0e-6 && std::abs(plan.rounds.back().speed - 1.0) < 1.0e-9 && std::abs(tape.loopStart - plan.rounds.back().start) < 1.0e-9 && tape.ownTime, "the last one repeats"); ++plans;
            }
        }
    CHECK(plans > 150, plans << " strums"); std::cout << plans << " strums practised, " << strokes_ << " notes\n";
    // the tape machine: it goes on from the last round, and nothing hangs
    {
        Loop l; for (int i = 0; i < 8; ++i) { l.add(i, true, 60 + i, 90); l.add(i + 0.5, false, 60 + i, 0); } l.length = 8.0; l.loopStart = 6.0; l.ownTime = true; Player player; player.start(l); std::vector<int> heard; std::set<int> on; const auto out = [&](double, const Event& e) { if (e.code < 128) { if (e.on) { heard.push_back(e.code); on.insert(e.code); } else on.erase(e.code); } };
        for (int i = 0; i < 1400; ++i) player.process(0.01, i * 0.01 + 3.7, out);        // a DAW that plays, somewhere else: it does not care
        CHECK((heard == std::vector<int> { 60, 61, 62, 63, 64, 65, 66, 67, 66, 67, 66, 67, 66, 67 }), heard.size() << " notes"); player.stop(); player.process(0.01, -1.0, out); CHECK(on.empty(), "STOP: nothing hangs");
        l.loopStart = 0.0; l.ownTime = false; heard.clear(); player.start(l); for (int i = 0; i < 1000; ++i) player.process(0.01, -1.0, out); CHECK(heard.size() == 10 && heard[8] == 60, "without it: from the start"); player.stop(); player.process(0.01, -1.0, out);
        Player far_; l.loopStart = 7.99; far_.start(l); heard.clear(); for (int i = 0; i < 1000; ++i) far_.process(0.01, -1.0, out); CHECK(heard.size() == 10, "a loop too short to play is not used");
    }
    // the button
    for (bool dawPlays : { false, true })
    {
        Composer d(guitarSong); auto& v = d.panel(); v.setMoreTools(0); d.press("5  LEARN"); d.press("YOUR STRUM"); pump(10); auto& p = d.r.p; auto& info = d.r.head.info; juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; info.setBpm(120.0); info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
        double ppq = 1.3; int notes = 0; std::set<int> on; const auto block = [&] { info.setIsPlaying(dawPlays); info.setPpqPosition(ppq); if (dawPlays) ppq += 0.02; midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) { const auto msg = m.getMessage(); if (msg.isNoteOn()) { ++notes; on.insert(msg.getNoteNumber()); } else if (msg.isNoteOff()) on.erase(msg.getNoteNumber()); } };
        for (int row = 0; row < 1; ++row) for (int i = 0; i < 128; ++i) p.setStepEnabled(i, false);
        block(); block(); d.press("PRACTICE"); CHECK(v.practising && v.sounding == W::aRhythm && v.practiceButton.getButtonText() == "STOP" && v.lessonPlay.getButtonText() == "HEAR IT", "PRACTICE");
        CHECK(v.practiceCounts() && v.practiceWords().startsWith("GET READY"), "it counts first"); double beat = 0.0; int wrong = 0, seen = 0, counts = 0, last = 0; std::set<int> rounds; const auto plan = v.practice;
        for (int b = 0; beat < plan.tape.length + 12.0; ++b)
        {
            block(); beat += 0.02; v.followPlaying(); if (v.practiceAt.counting != last) { last = v.practiceAt.counting; counts += last > 0; }
            const double inTape = beat < plan.tape.length ? beat : plan.tape.loopStart + std::fmod(beat - plan.tape.loopStart, plan.tape.length - plan.tape.loopStart); const auto should = PnordePractice::where(plan, inTape);
            if (std::abs(inTape - plan.count) < 0.05) continue; bool edge = false; for (const auto& r : plan.rounds) edge = edge || std::abs(inTape - r.start) < 0.05 || std::abs(inTape - r.start - r.length) < 0.05; if (edge) continue;
            ++seen; wrong += should.counting != v.practiceAt.counting || should.round != v.practiceAt.round || (should.counting > 0 ? v.strumBeat >= 0.0 || v.strumStep != 0 : std::abs(should.beat - v.strumBeat) > 0.03 || v.strumStep != v.shownStrum.at(std::fmod(v.strumBeat, v.shownStrum.total))) || std::abs(v.strumTempo() - v.tempoNow() * should.speed) > 1.0e-6; rounds.insert(v.practiceAt.round);
        }
        CHECK(wrong == 0 && seen > 1500 && rounds.size() == 6, "DAW " << dawPlays << ": " << seen << " pictures, " << wrong << " wrong, " << rounds.size() << " rounds"); CHECK(counts == 4, "it counts to " << counts << (dawPlays ? " (playing)" : "")); CHECK(notes > 100, notes << " notes"); CHECK(v.practiceWords().startsWith("LAST ROUND"), v.practiceWords());
        d.press("STOP"); block(); block(); CHECK(!v.practising && v.sounding == W::nothing && v.strumBeat < 0.0 && v.practiceButton.getButtonText() == "PRACTICE", "STOP"); if (!dawPlays) CHECK(on.empty(), on.size() << " notes hang");
        // from one to the other, another speed, another strum, another page
        d.press("PRACTICE"); block(); d.press("HEAR IT"); CHECK(!v.practising && v.sounding == W::aRhythm && v.lessonPlay.getButtonText() == "STOP", "HEAR IT instead"); d.press("PRACTICE"); CHECK(v.practising && v.practiceCounts(), "PRACTICE instead"); block();
        v.strumSpeed.setSelectedId(1, juce::sendNotificationSync); CHECK(v.practising && std::abs(v.practice.rounds.back().speed - 0.5) < 1.0e-9, "up to the speed you chose"); v.strumSpeed.setSelectedId(3, juce::sendNotificationSync);
        for (int i = 0; i < 700; ++i) { block(); v.followPlaying(); } CHECK(!v.practiceCounts(), "it plays"); const auto rows = v.strumRows(); if (rows.size() > 1) { d.click(W::strumRowBounds(1).getCentre()); block(); block(); v.followPlaying(); CHECK(v.practising && v.practiceCounts(), "another strum begins with counting"); }
        d.press("2  VOICES"); CHECK(!v.practising && v.sounding == W::nothing, "another page stops it"); d.press("5  LEARN"); CHECK(v.practiceButton.isVisible(), "still there"); d.press("YOUR SONG"); CHECK(!v.practiceButton.isVisible(), "only for strums"); d.press("LOOPS"); CHECK(!v.practiceButton.isVisible() && v.lessonUse.isVisible(), "not on an example"); d.press("PLAY"); CHECK(v.sounding == W::theSong && !v.practising, "PLAY"); d.press("STOP");
    }
}

// ---- e: starter songs -------------------------------------------------------------------------------------------
static void starterSongs()
{
    const auto& all = PnordeStarterSongs::songs(); CHECK(all.size() >= 8, all.size() << " songs"); std::set<std::string> names, genres, players;
    Rig r; auto& p = r.p; auto& e = *r.editor;
    for (int i = 0; i < 16; ++i) p.setLaneValue(1, i, (i * 5) % 12); p.setOutputMode(PnordeTuningOutput::mpe); p.setKeysThru(true); p.setResetOnStop(true); p.selectProgram(2); pump(30); p.setLaneValue(1, 2, 7); p.selectProgram(0); pump(30);
    const auto mine = songOf(p);
    for (int i = 0; i < int(all.size()); ++i)
    {
        const auto& s = all[size_t(i)]; const juce::String name(s.name); CHECK(names.insert(s.name).second, "two are called " << name); genres.insert(PnordeBand::genreName(s.genre)); players.insert(PnordeBand::performerName(s.performer));
        for (const auto& t : PnordeBand::parseProgression(s.chords)) CHECK(t.ok, name << ": a chord nobody can read");
        const auto prog = PnordeStarterSongs::progressionOf(s); const int bars = prog.beats() / PnordeBand::beatsPerBar(s.meter); CHECK(prog.size() >= 3 && bars >= 4 && bars <= 8 && prog.beats() % PnordeBand::beatsPerBar(s.meter) == 0, name << ": " << prog.size() << " chords, " << bars << " bars");
        for (const auto& b : prog.blocks) CHECK(PnordeTheory::valid(b.chord), name << ": chord");
        const size_t undo = e.undoStates.size(); CHECK(e.openStarterSong(i), name << " opens"); CHECK(e.undoStates.size() == undo + 1, name << ": one UNDO step"); CHECK(e.targetScrollY > 0.0f && e.targetScrollY == e.maxScroll(), name << ": down to its chords");
        CHECK(p.getChordLaneShown() && p.getChordPriority() && p.getStrumShown() && p.strumInUse() && p.getChordPlayMode() == 1 && !p.getBassOn() && !e.bassNow().anyNote() && !e.bassStripVisible() && e.lineMark() != 0, name << ": chords and strum, and the bass in SEQ + PITCH (v0.21.0)"); CHECK(p.getKey() == s.key && (p.getScale() == s.scale || p.getScale() == 0) && p.getStrumMeter() == s.meter, name << ": key " << p.getKey() << ", scale " << p.getScale());
        CHECK(p.getOutputMode() == PnordeTuningOutput::mpe && !p.getKeysThru() && p.getResetOnStop() && p.getSelectedProgram() == 0, name << ": your setup stays");
        // what sounds
        const double round = bars * PnordeMeter::barBeats(s.meter); const auto song = e.bassSongNow(nullptr); CHECK(std::abs(song.beats() - round) < 1.0e-6 && int(song.chords.size()) >= 2, name << ": the CHORD lane holds it once, " << song.beats() << " / " << round);
        std::map<int, int> on; int low = 0, high = 0; std::set<int> starts; for (const auto& [at, m] : r.listen(round * 2.0)) { const int key = m.getChannel() * 200 + m.getNoteNumber(); if (m.isNoteOn()) { ++on[key]; (m.getNoteNumber() < 48 ? low : high)++; starts.insert(int(at * 4.0 + 0.25)); } else if (m.isNoteOff()) on[key] = std::max(0, on[key] - 1); }
        for (const auto& [key, n] : on) CHECK(n == 0, name << ": note " << key % 200 << " hangs"); CHECK(low >= bars && high >= bars * 6, name << ": " << low << " low notes, " << high << " others"); CHECK(int(starts.size()) >= bars * 2, name << ": something happens " << starts.size() << " times");
        std::cout << name << ": " << bars << " bars, " << low << " + " << high << " notes, " << PnordeStrum::pattern(PnordeStrum::patternOf(p.getStrumStep(0))).name << "\n";
        const auto written = songOf(p); { P q; q.prepareToPlay(48000.0, 480); q.setStateInformation(written.getData(), int(written.getSize())); CHECK(!q.songIsUnread() && difference(written, songOf(q)).isEmpty(), name << ": saved and opened again " << difference(written, songOf(q))); }
        // COMPOSITION and the BASS tab show it
        e.showBandPanel(); pump(10); if (auto* w = dynamic_cast<W*>(r.panelWith("APPLY"))) { CHECK(w->wasRestored() && w->prog.encode() == PnordeProgression::Progression::decode(prog.encode()).encode() && w->genre.getSelectedId() == s.genre + 1 && w->performer.getSelectedId() == s.performer + 1 && w->strumsOn, name << ": COMPOSITION shows it"); CHECK(w->applied == w->songNumber(), name << ": and knows that it is in the lanes"); } else CHECK(false, "no COMPOSITION"); e.dismissContainedPanel(); pump(10);
        CHECK(p.getCompositionMemory().contains("tuneKind=1") , name << ": page 4 knows that it is a bass line"); CHECK(difference(written, songOf(p)).isEmpty(), name << ": looking changes nothing");
        e.undoEdit(); CHECK(difference(mine, songOf(p)).isEmpty(), name << ": UNDO brings your song back " << difference(mine, songOf(p))); e.redoEdit(); CHECK(difference(written, songOf(p)).isEmpty(), name << ": REDO"); e.undoEdit();
    }
    CHECK(genres.size() == all.size() && players.size() >= 5, genres.size() << " genres, " << players.size() << " players"); CHECK(!e.openStarterSong(-1) && !e.openStarterSong(int(all.size())) && difference(mine, songOf(p)).isEmpty(), "no such song");
    // the other three programs, and a song opened twice
    e.openStarterSong(0); const auto first = songOf(p); e.openStarterSong(3); e.openStarterSong(0); CHECK(difference(first, songOf(p)).isEmpty(), "always the same song"); p.selectProgram(2); pump(30); CHECK(p.getLaneValue(1, 2) == 7 && !p.getBassOn(), "program 3 is still yours");
    // factory presets: UNDO, too
    p.selectProgram(0); pump(30); const auto before = songOf(p); e.beginEdit(); e.applyFactoryPreset(4); e.finishEdit(); CHECK(songOf(p) != before, "a factory preset"); e.undoEdit(); CHECK(difference(before, songOf(p)).isEmpty(), "UNDO after a factory preset");
}

// ---- pictures -----------------------------------------------------------------------------------------------------
static void save(juce::Component& c, const juce::File& folder, const juce::String& name, float scale = 1.0f)
{ const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, scale); const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out); }
static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    for (int theme : { 0, 5 }) for (bool left : { false, true })
    {
        const juce::String end = juce::String(left ? "_left_" : "_right_") + juce::String(theme);
        Composer c(guitarSong, theme); PnordeHandedness::left() = left; auto& w = c.panel(); w.setMoreTools(0); c.press("5  LEARN"); c.press("YOUR STRUM"); save(w, folder, "strum" + end);
        juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; const auto run = [&](int blocks) { c.r.head.info.setBpm(120.0); c.r.head.info.setIsPlaying(false); for (int i = 0; i < blocks; ++i) { midi.clear(); c.r.p.processBlock(audio, midi); w.followPlaying(); } };
        c.press("PRACTICE"); run(140); save(w, folder, "practice_count" + end); run(500); save(w, folder, "practice_round" + end); run(3300); save(w, folder, "practice_last" + end); c.press("STOP");
        c.press("YOUR KEY"); save(w, folder, "key" + end); c.press("3  STRUM"); w.showCardView(W::shapesView); save(w, folder, "cards" + end); if (theme == 0 && !left) { c.press("5  LEARN"); c.press("YOUR STRUM"); c.press("GUIDE"); for (int i = 0; i < int(w.guide == nullptr ? 0 : dynamic_cast<PnordeGuide*>(w.guide.get())->all().size()); ++i) { dynamic_cast<PnordeGuide*>(w.guide.get())->show(i); save(w, folder, "guide_" + juce::String(i)); } }
        PnordeHandedness::left() = false;
    }
    { Composer c(pianoSong); auto& w = c.panel(); w.setMoreTools(0); c.press("5  LEARN"); c.press("YOUR STRUM"); juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; c.press("PRACTICE"); for (int i = 0; i < 60; ++i) { midi.clear(); c.r.p.processBlock(audio, midi); w.followPlaying(); } save(w, folder, "practice_piano"); }
    for (int i : { 0, 3, 6, 11 }) { Rig r; r.editor->openStarterSong(i); r.editor->setSize(1720, 1080); pump(30); r.editor->scrollY = r.editor->targetScrollY; r.editor->scrollContent.setTopLeftPosition(0, -juce::roundToInt(r.editor->scrollY)); save(*r.editor, folder, "starter_" + juce::String(i)); r.editor->showBandPanel(); pump(20); save(*r.editor, folder, "starter_open_" + juce::String(i)); }
    for (int percent : { 75, 100, 150 })
    {
        PolyrhythmMIDIEditor::screenForTests = { 0, 0, 1920, 1152 }; P p; p.prepareToPlay(48000.0, 480); std::unique_ptr<PolyrhythmMIDIEditor> e(dynamic_cast<PolyrhythmMIDIEditor*>(p.createEditor())); e->saveUserPreference("interfaceSize", percent); e->applyInterfaceSize(); e->openStarterSong(6); e->openPreferencesPanel(); pump(30);
        juce::Component host; host.addAndMakeVisible(*e); e->setTopLeftPosition(0, 0); host.setSize(e->getBoundsInParent().getWidth(), e->getBoundsInParent().getHeight()); save(host, folder, "size_" + juce::String(percent)); e->saveUserPreference("interfaceSize", 0); host.removeAllChildren(); PolyrhythmMIDIEditor::screenForTests = {};
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    juce::String only;
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String(argv[i]) == "--pictures" && i + 1 < argc) { pictures(juce::File(juce::String::fromUTF8(argv[i + 1]))); return failures == 0 ? 0 : 1; }
        if (juce::String(argv[i]) == "--only" && i + 1 < argc) only = argv[++i];
    }
    const auto wanted = [&](const char* group) { return only.isEmpty() || only == group; };
    if (wanted("a")) unsavedChanges();
    if (wanted("b")) interfaceSize();
    if (wanted("c")) leftHanded();
    if (wanted("d")) practice();
    if (wanted("e")) starterSongs();
    if (failures == 0) std::cout << "PASS: v0.19.0 finishing\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
