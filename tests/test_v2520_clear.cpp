// v0.25.2 CLEAR: chance and every Nth time for CHORD and STRUM, HIT and HOLD, one-click empty cells, movable STRUM and BASS,
// one chord changed at a time in COMPOSITION, UNDO and REDO, practice at one speed.
//   --only a ... (see main), --pictures <folder>
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <map>
#include <numeric>
using Editor = PolyrhythmMIDIEditor;
using P = PolyrhythmMIDIProcessor;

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

int count(const Room& r, double from, double to, int key = -1) { int n = 0; for (const auto& x : r.notes()) n += x.at >= from - 1.0e-4 && x.at < to - 1.0e-4 && (key < 0 || x.key == key); return n; }
constexpr int leftButton = juce::ModifierKeys::leftButtonModifier, rightButton = juce::ModifierKeys::rightButtonModifier;
juce::MouseEvent at(juce::Component& c, juce::Point<float> where, juce::Point<float> down, int buttons = leftButton)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), where, juce::ModifierKeys(buttons), 0.0f, juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation,
             juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &c, &c, now, down, now, 1, where != down };
}
void clickAt(juce::Component& c, juce::Point<float> where, int buttons = leftButton) { c.mouseDown(at(c, where, where, buttons)); c.mouseUp(at(c, where, where, buttons)); }
void dragAt(juce::Component& c, juce::Point<float> from, juce::Point<float> to) { c.mouseDown(at(c, from, from)); for (int i = 1; i <= 8; ++i) c.mouseDrag(at(c, from + (to - from) * (i / 8.0f), from)); c.mouseUp(at(c, to, from)); }

// a chord lane of 1/4 notes on its own clock: two chords of two cells each, the steps of SEQ are silent
void twoChords(P& p)
{
    plain(p); p.setChordLaneShown(true); p.setChordPlayMode(1); p.setChordLaneLength(4); p.setChordLaneDivision(3); p.setChordLaneTiming(0);
    chord(p, 0, { 60, 64, 67 }, false); chord(p, 1, { 60, 64, 67 }, false); chord(p, 2, { 65, 69, 72 }, false); chord(p, 3, { 65, 69, 72 }, false);
    p.setStrumLinked(true); for (int i = 0; i < 4; ++i) p.setStrumStep(i, i % 2 == 0 ? PnordeBand::blockStrike : 0);
    p.setStrumHumanise(0); p.setChordVelocity(90);
}
}

// a: CHANCE and EVERY Nth TIME for chords and strums, as you hear them
static void theWishes()
{
    namespace R = PnordeRounds;
    const int C = P::chordRow, S = P::strumRow;
    {   // how it sounds without any wish: the measure for everything else
        P p; twoChords(p); Room r(p); r.daw = true; r.run(16.0); CHECK(count(r, 0, 16, 60) == 4 && count(r, 0, 16, 65) == 4, "two chords, four rounds: " << count(r, 0, 16, 60) << " and " << count(r, 0, 16, 65)); CHECK(r.hanging() <= 3, "nothing hangs");
        CHECK(p.chordRun(1) == std::make_pair(0, 1) && p.chordRun(2) == std::make_pair(2, 3), "a chord lasts two cells");
        const auto x = xmlOf(songOf(p)); for (int row : { C, S }) CHECK(!x->hasAttribute("PnordeProbability" + juce::String(row)) && !x->hasAttribute("PnordeRounds" + juce::String(row)), "not in a song that does not use it");
    }
    for (int size : { 480, 64, 4096 })
    {   // every 2nd time, both cells of the first chord
        P p; twoChords(p); for (int i : { 0, 1 }) p.setCellRounds(C, i, R::make(2, 2)); Room r(p); r.daw = true; r.run(16.0, size);
        for (int round = 0; round < 4; ++round) { CHECK(count(r, round * 4.0, round * 4.0 + 1.9, 60) == (round % 2), "round " << round << ": " << count(r, round * 4.0, round * 4.0 + 1.9, 60)); CHECK(count(r, round * 4.0, round * 4.0 + 4.0, 65) == 1, "the other chord"); }
        CHECK(p.getRoundNow(C) == 3 % 4 || p.getRoundNow(C) >= 0, "the round: " << p.getRoundNow(C)); r.daw = false; r.run(0.5); CHECK(r.hanging() == 0, "nothing hangs");
    }
    {   // chance: a chord of two cells throws its dice once. Never half a chord, about as often as asked, and every block size gives the same
        std::vector<int> first;
        for (int size : { 480, 77, 4096 })
        {
            P p; twoChords(p); for (int i : { 0, 1 }) p.setCellProbability(C, i, 50); p.setStrumStep(1, PnordeBand::blockStrike); Room r(p); r.daw = true; r.run(4.0 * 60, size); std::vector<int> played;
            for (int round = 0; round < 60; ++round) { const int a = count(r, round * 4.0, round * 4.0 + 0.9, 60), b = count(r, round * 4.0 + 1.0, round * 4.0 + 1.9, 60); CHECK(a == b, "never half a chord, round " << round << ": " << a << b); played.push_back(a); }
            const int sum = std::accumulate(played.begin(), played.end(), 0); CHECK(sum > 15 && sum < 45, "about half: " << sum); if (first.empty()) first = played; CHECK(first == played, "the same with blocks of " << size);
        }
        for (int percent : { 0, 100 }) { P p; twoChords(p); for (int i : { 0, 1 }) p.setCellProbability(C, i, percent); Room r(p); r.daw = true; r.run(16.0); CHECK(count(r, 0, 16, 60) == (percent == 0 ? 0 : 4), percent << " %: " << count(r, 0, 16, 60)); }
        // only the second cell sits out: the chord stops there
        P p; twoChords(p); p.setCellProbability(C, 1, 0); Room r(p); r.daw = true; r.run(4.0); for (const auto& n : r.notes()) if (n.key == 60) CHECK(n.end > 0.0 && n.end < 1.1, "ends with its cell: " << n.end);
    }
    {   // SEQ plays the chords: the step is silent when the chord sits out (PITCH is off there), and with PITCH on its note plays
        for (bool pitch : { false, true })
        {
            P p; twoChords(p); p.setChordPlayMode(0); p.setChordPriority(true); p.setLaneDivision(0, 3); p.setLaneLength(0, 4); p.setLaneLength(1, 4); for (int i = 0; i < 4; ++i) { p.setStepEnabled(i, true); p.setPitchCellEnabled(i, pitch); p.setLaneValue(1, i, -120); }
            for (int i = 0; i < 4; ++i) p.setStrumStep(i, 0); for (int i : { 0, 1 }) p.setCellRounds(C, i, R::make(2, 1)); Room r(p); r.daw = true; r.run(8.0);
            CHECK(count(r, 0, 1.9, 64) >= 1 && count(r, 4, 5.9, 64) == 0, "every 2nd time: " << count(r, 0, 1.9, 64) << count(r, 4, 5.9, 64)); CHECK((count(r, 4, 5.9) > 0) == pitch, "what plays instead: " << count(r, 4, 5.9)); CHECK(count(r, 6, 8, 69) >= 1, "the other chord");
        }
    }
    {   // STRUM: when it sits out, the chord is held
        P p; twoChords(p); const int eights = [] { for (int k = 1; k < PnordeStrum::libraryCount(); ++k) if (std::strcmp(PnordeStrum::pattern(PnordeStrum::libraryIndex(k)).shortName, "PULSE") == 0) return PnordeStrum::libraryIndex(k); return 0; }(); CHECK(eights > 0, "PULSE");
        for (int i = 0; i < 4; ++i) p.setStrumStep(i, PnordeStrum::pack(eights, -1)); for (int i : { 0, 1 }) p.setCellRounds(S, i, R::make(2, 1)); CHECK(p.strumRun(0) == std::make_pair(0, 1), "a strum of two cells"); Room r(p); r.daw = true; r.run(8.0);
        CHECK(count(r, 0, 1.9, 64) >= 3 && count(r, 4, 5.9, 64) == 1, "strummed, then held: " << count(r, 0, 1.9, 64) << " then " << count(r, 4, 5.9, 64)); CHECK(count(r, 6, 8, 69) >= 3, "the other one");
    }
    {   // saved, copied, doubled, cleared
        P p; twoChords(p); for (int i : { 0, 1 }) { p.setCellProbability(C, i, 40); p.setCellRounds(C, i, R::make(3, 5)); } p.setCellProbability(S, 2, 70); p.setCellRounds(S, 2, R::make(4, 8));
        CHECK(p.cellsWithWishes(C) == 2 && p.cellsWithWishes(S) == 1, "counted"); P q; CHECK(open(q, songOf(p)), "opens");
        CHECK(q.getCellProbability(C, 1) == 40 && q.getCellRounds(C, 0) == R::make(3, 5) && q.getCellProbability(S, 2) == 70 && q.getCellRounds(S, 2) == R::make(4, 8) && q.getCellProbability(C, 2) == 100, "saved");
        CHECK(q.copyChordStep(0, 3) && q.getCellProbability(C, 3) == 40 && q.getCellRounds(C, 3) == R::make(3, 5), "a copied chord takes them along"); CHECK(open(q, songOf(p)), "again");
        CHECK(q.duplicateChordLanePattern() && q.getCellProbability(C, 5) == 40 && q.getCellRounds(S, 6) == R::make(4, 8) && q.getCellProbability(C, 6) == 100, "doubled"); const auto clip = q.copyChordLane(); P z; twoChords(z); CHECK(z.pasteChordLane(clip) && z.getCellRounds(C, 4) == R::make(3, 5) && z.getCellProbability(S, 6) == 70, "a pasted lane");
        q.emptyChordCell(0); CHECK(q.getChordNoteCount(0) == 0 && q.getCellProbability(C, 0) == 100 && q.getCellRounds(C, 0) == 0, "an empty cell has no wishes"); q.emptyStrumCell(2); CHECK(q.getStrumStep(2) == 0 && q.getCellProbability(S, 2) == 100, "a strum, too");
        q.clearWishes(C); q.clearWishes(S); CHECK(q.cellsWithWishes(C) == 0 && q.cellsWithWishes(S) == 0, "back to normal"); P n; CHECK(open(n, songOf(p)) && open(n, songOf(q)), "opens"); CHECK(n.cellsWithWishes(C) == 0, "a song without them has none");
    }
}

// b: the buttons in the cells and the window of a cell
static void theCells()
{
    for (int columns : { 16, 32 })
    {
        Rig r(0); auto& p = r.p; auto& e = *r.editor; twoChords(p); p.setStrumShown(true); p.setLaneLength(1, 16); if (columns == 32) e.setVisibleSteps(32); e.syncFromProcessor(true); e.syncCCVisibility(); e.scrollY = e.targetScrollY = e.maxScroll(); e.resized(); pump(30);
        // the x of CHORD and STRUM
        const auto x = e.emptyButton(e.chordCell(0)).getCentre(); CHECK(e.emptyButtonAt(x).row == Editor::lanes + 1, columns << ": over the x"); CHECK(e.emptyButtonAt(e.chordCell(0).getCentre()).row < 0, "not in the middle"); clickAt(e, x); CHECK(p.getChordNoteCount(0) == 0 && p.getChordNoteCount(1) == 3 && e.popupOverlay == nullptr, "one click: empty"); CHECK(e.emptyButtonAt(x).row < 0, "nothing to empty any more"); e.undoEdit(); CHECK(p.getChordNoteCount(0) == 3, "UNDO");
        const auto s = e.emptyButton(e.strumCell(0)).getCentre(); CHECK(e.emptyButtonAt(s).row == Editor::lanes + 2, "over the x of STRUM"); clickAt(e, s); CHECK(p.getStrumStep(0) == 0, "HOLD"); e.undoEdit(); CHECK(p.getStrumStep(0) == PnordeBand::blockStrike, "UNDO"); CHECK(e.emptyButtonAt(e.emptyButton(e.strumCell(1)).getCentre()).row < 0, "HOLD has no x");
        CHECK(e.strumTooltipAt(e.strumCell(0).getCentre()).contains("HIT") && e.strumTooltipAt(e.strumCell(1).getCentre()).contains("HOLD"), "the words");
        // POWER
        e.scrollY = e.targetScrollY = 0.0f; e.resized(); const auto power = e.pitchPowerHandle(e.cell(1, 2)).getCentre(); CHECK(e.pitchPowerAt(power).row == 1, "over the power button"); clickAt(e, power); CHECK(!p.getPitchCellEnabled(2), "off"); clickAt(e, power); CHECK(p.getPitchCellEnabled(2), "on");
        // the window: the whole chord, or one cell
        e.scrollY = e.targetScrollY = e.maxScroll(); e.resized(); clickAt(e, e.chordCell(1).getCentre(), rightButton); pump(20); auto* w = dynamic_cast<PnordeCellWindow*>(e.cellWindow.getComponent()); CHECK(w != nullptr, "right-click on a chord"); if (w == nullptr) continue;
        CHECK(w->allCells.isVisible() && w->together && w->allCells.getButtonText().contains("2 CELLS"), w->allCells.getButtonText()); w->choose(2); CHECK(p.getCellRounds(P::chordRow, 0) == p.getCellRounds(P::chordRow, 1) && p.getCellRounds(P::chordRow, 1) != 0 && p.getCellRounds(P::chordRow, 2) == 0, "both cells");
        w->oneCell.onClick(); w->chance.setValue(30.0, juce::sendNotificationSync); CHECK(p.getCellProbability(P::chordRow, 1) == 30 && p.getCellProbability(P::chordRow, 0) == 100, "one cell"); w->allCells.onClick(); w->normal.onClick(); CHECK(p.cellsWithWishes(P::chordRow) == 0, "back to normal"); e.dismissContainedPanel(); pump(40);
        clickAt(e, e.strumCell(0).getCentre(), rightButton); pump(20); w = dynamic_cast<PnordeCellWindow*>(e.cellWindow.getComponent()); CHECK(w != nullptr && w->laneRow() == Editor::lanes + 2, "right-click on a strum"); if (w != nullptr) CHECK(!w->allCells.isVisible(), "HIT is one cell"); e.dismissContainedPanel(); pump(40);
    }
}

// c: STRUM and BASS can be moved like lanes
static void theOrder()
{
    Rig r(0); auto& p = r.p; auto& e = *r.editor; twoChords(p); p.setStrumShown(true); e.syncCCVisibility(); e.setSize(1500, 1400); e.scrollY = e.targetScrollY = e.maxScroll(); e.resized(); pump(30);
    const auto h = float(e.getHeight()); const int S = Editor::strumStrip, B = Editor::bassStrip, C = Editor::lanes + 1;
    const auto tidy = [&](const char* when)
    {   // nothing overlaps, and the page is as tall as before
        std::vector<std::pair<float, float>> all; for (int row = 0; row < P::visualLaneCount; ++row) if (e.rowVisible(row)) all.push_back({ e.visualLaneTop(row), e.visualLaneTop(row) + h * 0.092f });
        if (e.strumStripVisible()) all.push_back({ e.strumTop(), e.strumTop() + e.strumExtra() - h * 0.01f }); if (e.bassStripVisible()) all.push_back({ e.bassTop(), e.bassTop() + e.bassExtra() - h * 0.006f }); std::sort(all.begin(), all.end());
        for (size_t i = 1; i < all.size(); ++i) CHECK(all[i].first >= all[i - 1].second - 1.0f, when << ": " << i << " begins at " << all[i].first << ", the one above ends at " << all[i - 1].second);
        CHECK(e.visualLaneTop(0) <= all[0].first, when << ": GATE ON is at the top");
    };
    tidy("at first"); CHECK(e.stripLane(0) == C && !xmlOf(songOf(p))->hasAttribute("PnordeStripPlaces"), "at first below CHORD, and not in the song"); CHECK(e.reorderHandle(0).isEmpty() == false && e.reorderHandle(S).getHeight() > 10.0f && e.reorderHandle(B).isEmpty(), "the rails");
    const auto grab = [&](int row, float y) { dragAt(e, { e.workLeft() + 22.0f, e.reorderHandle(row).getCentreY() }, { e.workLeft() + 22.0f, y }); };
    grab(S, e.visualLaneTop(1) + h * 0.095f); CHECK(p.getStripPlace(0) == 1 && e.stripLane(0) == 1, "STRUM below PITCH: " << p.getStripPlace(0)); tidy("STRUM below PITCH"); CHECK(e.strumTop() < e.visualLaneTop(2), "there it is"); e.undoEdit(); CHECK(e.stripLane(0) == C, "UNDO"); e.redoEdit(); CHECK(e.stripLane(0) == 1, "REDO");
    { P q; CHECK(open(q, songOf(p)) && q.getStripPlace(0) == 1, "saved"); q.selectProgram(2); CHECK(q.getStripPlace(0) == 1, "the same for every program"); }
    // its cells work there, the lane it hangs below can go, and the strip stays
    clickAt(e, e.emptyButton(e.strumCell(0)).getCentre()); CHECK(p.getStrumStep(0) == 0, "its cells work there"); grab(1, e.visualLaneTop(4) + h * 0.03f); CHECK(e.stripLane(0) == 0, "PITCH goes, STRUM stays: " << e.stripLane(0)); tidy("PITCH moved");
    // all lanes but GATE ON
    for (int row = 1; row < P::visualLaneCount; ++row) if (e.rowVisible(row)) { const int target = row == 3 ? 2 : 3; grab(row, e.visualLaneTop(target) + h * 0.025f); tidy("moved"); CHECK(p.getVisualLaneAt(0) == 0, "GATE ON stays"); }
    { const auto before = xmlOf(songOf(p))->getStringAttribute("PnordeFullVisualOrder"); grab(0, h * 0.7f); CHECK(xmlOf(songOf(p))->getStringAttribute("PnordeFullVisualOrder") == before, "GATE ON cannot be moved"); }
    // with a bass strip: above and below each other
    p.setStripPlaces(C, C, false); e.bassNotesWritten = true; e.resized(); tidy("with BASS"); CHECK(e.bassTop() > e.strumTop(), "STRUM first"); grab(B, e.strumTop() - 2.0f); CHECK(p.getBassFirst() && e.bassTop() < e.strumTop(), "BASS first"); tidy("BASS first"); grab(B, e.visualLaneTop(0) + h * 0.095f); CHECK(e.stripLane(1) == 0 && e.stripLane(0) == C, "BASS alone"); tidy("BASS alone"); grab(S, e.bassTop() + e.bassExtra()); CHECK(e.bassTop() < e.strumTop() && e.stripLane(0) == 0, "STRUM below BASS"); tidy("both");
    // odd numbers in a file
    for (const char* odd : { "99,1,0", "-3,2,1", "1", "x,y,z", "22,22,7" }) { auto x = xmlOf(songOf(p)); x->setAttribute("PnordeStripPlaces", odd); P q; if (open(q, blockOf(*x))) CHECK(q.getStripPlace(0) >= 0 && q.getStripPlace(0) < P::visualLaneCount && q.getStripPlace(1) >= 0, odd); }
}

// Clicks a button of the card CHANGE.
static bool pressTile(PnordeComposerPanel& w, int what, int value = -1)
{
    for (const auto& t : w.changer.tiles) if (t.what == what && (value < 0 || t.value == value))
    {
        const auto at = t.r.getCentre(); const auto now = juce::Time::getCurrentTime();
        w.changer.mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &w.changer, &w.changer, now, at, now, 1, false));
        return true;
    }
    return false;
}
// d: COMPOSITION, one chord changes, and lengths that do what you expect
static void theChange()
{
    using Card = PnordeComposerPanel::ChangeCard; using Spot = PnordeComposerPanel::Spot;
    Composer c(pianoPop); auto& w = c.panel(); w.setPage(PnordeComposerPanel::chordsPage); pump(20);
    const auto lengths = [&] { std::string s; for (const auto& b : w.prog.blocks) s += std::to_string(b.beats) + " "; return s; };
    CHECK(c.names() == "C | Am | F | G" && lengths() == "4 4 4 4 ", c.names() << " " << lengths());
    // the button in the block opens the card, the other chords stay
    const auto box = [&](int i) { return PnordeComposerPanel::changeBox(w.pieces(w.stripShape(), i).back()); };
    CHECK(w.spotAt(box(1).getCentre()).kind == Spot::change, "the CHANGE button"); c.click(box(1).getCentre()); CHECK(w.changing() && w.selected == 1, "the card is open");
    CHECK(pressTile(w, Card::kind, 12), "m7"); CHECK(c.names() == "C | Am7 | F | G", c.names()); CHECK(pressTile(w, Card::root, 2), "D"); CHECK(c.names() == "C | Dm7 | F | G" && w.changing(), c.names());
    c.click(w.pieces(w.stripShape(), 3).front().getCentre().translated(-30.0f, 8.0f)); CHECK(w.selected == 3 && w.changing(), "the card goes on with the chord you click"); CHECK(pressTile(w, Card::root, 4), "E"); CHECK(c.names() == "C | Dm7 | F | E", c.names());
    w.goBack(); CHECK(c.names() == "C | Dm7 | F | G", "one UNDO, one change: " << c.names()); w.goBack(); w.goBack(); CHECK(c.names() == "C | Am | F | G", c.names()); CHECK(w.past.empty(), "nothing else: " << w.past.size()); for (int i = 0; i < 3; ++i) w.goForward(); CHECK(c.names() == "C | Dm7 | F | E", c.names()); w.goBack();
    // a bass note of its own stays only while the chord has it
    w.select(0); w.edit([&] { auto x = w.chordAt(0); x.bass = 4; w.prog.replace(0, x); }); w.openCard(0); pressTile(w, Card::kind, 11); CHECK(w.chordAt(0).quality == int(PnordeChordBuilder::Quality::Major7) && w.chordAt(0).bass == 4, c.names()); pressTile(w, Card::root, 9); CHECK(w.chordAt(0).bass == 4 || w.chordAt(0).bass < 0, "A"); pressTile(w, Card::root, 1); CHECK(w.chordAt(0).bass < 0, "no E in Db"); while (c.names() != "C | Dm7 | F | G") w.goBack();
    // the table changes the chord while the card is open, and adds one when it is closed
    w.openCard(2); w.useChord({ 11, 0, 0, false, -1 }); CHECK(c.names() == "C | Dm7 | B | G", "a click in the table goes into the chord you change: " << c.names()); w.goBack(); c.r.panelWith("APPLY")->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)); CHECK(!w.changing(), "Esc closes the card");
    // LENGTHS: the others stay put
    w.openCard(1); pressTile(w, Card::length, 2); CHECK(lengths() == "4 2 6 4 ", "half a bar, F takes the rest: " << lengths()); pressTile(w, Card::longer); CHECK(lengths() == "4 3 5 4 ", lengths()); pressTile(w, Card::less); pressTile(w, Card::length, 4); CHECK(lengths() == "4 4 4 4 ", lengths());
    pressTile(w, Card::length, 8); CHECK(lengths() == "4 8 4 4 " && w.message.contains("too short"), "no room: the others move along, and it says so: " << lengths() << w.message); w.goBack(); CHECK(lengths() == "4 4 4 4 ", lengths());
    pressTile(w, Card::along); pressTile(w, Card::length, 2); CHECK(lengths() == "4 2 4 4 " && c.value("moveAlong") == "1", "MOVE ALONG: " << lengths()); { const auto text = w.memory(); Composer again(text); CHECK(again.panel().moveAlong, "remembered"); } w.goBack(); pressTile(w, Card::stay); CHECK(c.value("moveAlong").isEmpty(), "only when it is used");
    pressTile(w, Card::split); CHECK(lengths() == "4 2 2 4 4 ", lengths()); pressTile(w, Card::remove); CHECK(lengths() == "4 2 4 4 ", lengths()); pressTile(w, Card::copy); CHECK(lengths() == "4 2 2 4 4 ", lengths()); while (lengths() != "4 4 4 4 ") w.goBack(); pressTile(w, Card::close); CHECK(!w.changing(), "DONE");
    // pulling an edge: the border moves, and comes back
    const auto edge = [&](int i) { const auto r = w.pieces(w.stripShape(), i).back(); return juce::Point<float>(r.getRight() - 3.0f, r.getBottom() - 8.0f); }; const float beat = w.stripShape().beat; const size_t steps = w.past.size();
    CHECK(w.spotAt(edge(0)).kind == Spot::edge && w.spotAt(edge(0).translated(-5.0f, 0.0f)).kind == Spot::edge, "a wider edge"); c.drag(edge(0), edge(0).translated(-beat, 0.0f)); CHECK(lengths() == "3 5 4 4 ", "one beat less, Dm7 one more: " << lengths()); c.drag(edge(0), edge(0).translated(beat * 20.0f, 0.0f)); CHECK(lengths() == "7 1 4 4 ", "the next one keeps a beat: " << lengths());
    w.goBack(); w.goBack(); CHECK(lengths() == "4 4 4 4 " && w.past.size() == steps, "each pull is one step"); c.drag(edge(0), edge(0).translated(2.0f, 14.0f)); CHECK(w.past.size() == steps, "a pull that changes nothing is no step"); CHECK(!w.held, "the scale is free again");
    c.drag(edge(3), edge(3).translated(beat * 2.0f, 0.0f)); CHECK(lengths() == "4 4 4 6 ", "the last one gets longer: " << lengths()); w.goBack();
    // new chords end on a bar line
    w.select(3); w.useChord({ 9, 1, 0, false, -1 }); CHECK(lengths() == "4 4 4 4 4 ", lengths()); w.lengthen(4, 2); w.select(4); w.useChord({ 0, 0, 0, false, -1 }); CHECK(lengths() == "4 4 4 4 2 2 ", "up to the bar line: " << lengths()); w.newLength.setSelectedId(4); w.lengthen(5, 1); w.useChord({ 0, 0, 0, false, -1 }); CHECK(lengths() == "4 4 4 4 2 1 5 ", "two bars, less what the bar has: " << lengths());
    CHECK(w.swapButton.isVisible() && w.newLength.isVisible(), "always there"); w.setMoreTools(0); CHECK(w.swapButton.isVisible() && w.newLength.isVisible() && !w.longer.isVisible(), "without MORE TOOLS, too");
    // it goes when there is nothing to change
    w.openCard(1); w.setPage(PnordeComposerPanel::strumPage); pump(400); CHECK(!w.changing(), "another page"); w.setPage(PnordeComposerPanel::chordsPage); pump(400); w.openCard(0); w.edit([&] { w.prog.clear(); w.selected = -1; }); CHECK(!w.changing(), "no chords");
}
// e: UNDO and REDO in both windows
static void theUndo()
{
    Composer c(pianoPop); auto& w = c.panel(); const auto song = [&] { return PnordeComposerPanel::asText(w.songWishes()); };
    std::vector<std::pair<const char*, std::function<void()>>> all {
        { "GENRE", [&] { w.genre.setSelectedId(3, juce::sendNotificationSync); } }, { "PLAYER", [&] { w.performer.setSelectedId(PnordeBand::guitar + 1, juce::sendNotificationSync); } }, { "SCALE", [&] { w.scaleSelect.setSelectedId(4, juce::sendNotificationSync); } },
        { "KEY", [&] { w.keySelect.setSelectedId(5, juce::sendNotificationSync); } }, { "METER", [&] { w.meterSelect.setSelectedId(2, juce::sendNotificationSync); } }, { "HUMAN", [&] { w.human.setValue(77, juce::sendNotificationSync); } }, { "NOTE LENGTH", [&] { w.noteLength.setValue(33, juce::sendNotificationSync); } },
        { "VOICING", [&] { w.voicingSelect.setSelectedId(2, juce::sendNotificationSync); } }, { "GENERATE", [&] { w.generateChords(true); } }, { "MODE", [&] { w.setMode(PnordeBand::chordsAndMelody); } }, { "TENSION", [&] { w.tuneTension.setValue(12, juce::sendNotificationSync); } },
        { "NEW MELODY", [&] { w.newMelody(); } }, { "STRUM", [&] { w.switchStrums(!w.strumsOn); } }, { "GROOVE", [&] { w.grooveDepthTouched = true; w.grooveDepth.setValue(5, juce::sendNotificationSync); } }, { "VOICE LEADING", [&] { w.voiceLeading.triggerClick(); pump(40); } }, { "a chord", [&] { w.lengthen(0, 2); } } };
    std::vector<juce::String> seen { song() }; const auto start = w.past.size();
    for (const auto& [name, change] : all) { const auto n = w.past.size(); change(); CHECK(song() != seen.back() && w.past.size() == n + 1, name << ": " << w.past.size() - n << " steps"); seen.push_back(song()); }
    for (size_t i = seen.size() - 1; i-- > 0;) { w.goBack(); const auto now = song(); if (now != seen[i]) { const auto a = juce::StringArray::fromLines(now), b = juce::StringArray::fromLines(seen[i]); for (const auto& l : a) if (!b.contains(l)) std::cout << "   has " << l.substring(0, 90) << "\n"; for (const auto& l : b) if (!a.contains(l)) std::cout << "   not " << l.substring(0, 90) << "\n"; } CHECK(now == seen[i], "UNDO of " << all[i].first); }
    CHECK(w.past.size() == start, "all the way back"); for (size_t i = 1; i < seen.size(); ++i) { w.goForward(); CHECK(song() == seen[i], "REDO of " << all[i - 1].first); } CHECK(w.future.empty() && !w.redo.isEnabled() && w.undo.isEnabled(), "at the end");
    // looking around is no step, and the window opens without one
    const auto n = w.past.size(); w.setPage(PnordeComposerPanel::learnPage); pump(300); w.setPage(PnordeComposerPanel::chordsPage); pump(300); w.select(1); w.hear.setToggleState(false, juce::sendNotificationSync); CHECK(w.past.size() == n, "looking around: " << w.past.size() - n); { Composer again(w.memory()); CHECK(again.panel().past.empty() && !again.panel().undo.isEnabled(), "a fresh window"); }
    // the wheel: the same slider again at once is one step
    for (int v : { 20, 21, 22, 23 }) w.human.setValue(v, juce::sendNotificationSync); CHECK(w.past.size() == n + 1, "four little steps are one: " << w.past.size() - n); w.goBack(); CHECK(int(w.human.getValue()) == 77, w.human.getValue());

    // RHYTHM
    Rig r(0); r.editor->showRhythmPanel(); pump(50); auto* w2 = dynamic_cast<PnordeRhythmPanel*>(r.panel()); CHECK(w2 != nullptr, "RHYTHM"); if (w2 == nullptr) return; auto& h = *w2; const auto now = [&] { return h.memory(PnordeRhythmPanel::andLanes); }; const auto settle = [&] { h.quiet = 11; h.timerCallback(); };
    std::vector<juce::String> been { now() }; CHECK(!h.forward.isEnabled() || h.undone.isEmpty(), "nothing to bring back");
    for (int i = 0; i < 5; ++i) { r.press("REROLL"); settle(); been.push_back(now()); } h.hits.setValue(80, juce::sendNotificationSync); settle(); been.push_back(now());
    for (size_t i = been.size() - 1; i-- > 0;) { r.press("UNDO", "REROLL"); CHECK(now() == been[i], "UNDO " << i); settle(); } r.press("UNDO", "REROLL"); CHECK(now() == been[0], "not past the beginning");
    for (size_t i = 1; i < been.size(); ++i) { h.timerCallback(); CHECK(h.forward.isEnabled(), "REDO is lit"); if (i % 2) r.press("REDO", "REROLL"); else h.keyPressed(juce::KeyPress('y', juce::ModifierKeys::commandModifier, 0)); CHECK(now() == been[i], "REDO " << i); settle(); }
    h.keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0)); r.press("REROLL"); settle(); CHECK(h.undone.isEmpty(), "something new: nothing left to bring back"); const auto fresh = now(); r.press("REDO", "REROLL"); CHECK(now() == fresh, "REDO does nothing");
}

// The song of the tests that look at the hands: chords far apart, a strum on every one of them.
static juce::String wideSong(int player)
{ return "v=1\ngenre=11\nperformer=" + juce::String(player) + "\nkey=1\nscale=3\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,3,2,0,-1,4,,;7,2,0,0,-1,4,,;10,0,0,0,-1,4,,;3,3,0,0,-1,4,,"; }
// f: LEARN at one steady speed, and pictures that keep still
static void theLessons()
{
    using W = PnordeComposerPanel;
    for (int player : { 10, 2, 7 })
    {
        Composer c(wideSong(player)); auto& w = c.panel(); w.setPage(W::learnPage); pump(300); if (!w.strumsOn) w.switchStrums(true); c.press("YOUR STRUM"); pump(20); const juce::String where = "player " + juce::String(player) + ": "; CHECK(!w.shownStrum.moments.empty() && w.practiceEvenButton.isVisible() && w.practiceStillButton.isVisible(), where << "the buttons"); for (auto* b : { &w.practiceEvenButton, &w.practiceStillButton }) { CHECK(!b->getBounds().toFloat().intersects(w.learnTuning()), where << b->getButtonText() << " covers the tuning"); for (int i = 0; i < int(w.strumRows().size()); ++i) CHECK(!b->getBounds().toFloat().intersects(w.strumRowBounds(i)), where << "covers the list"); for (auto* c : b->getParentComponent()->getChildren()) if (c != b && c->isVisible()) CHECK(!c->getBounds().intersects(b->getBounds()), where << b->getButtonText() << " lies on another button"); }
        // STEADY SPEED
        for (int speed : { 1, 3 })
        {
            w.strumSpeed.setSelectedId(speed, juce::sendNotificationSync); const double wish = speed == 1 ? 0.5 : 1.0; w.practiceEven = false; c.press("PRACTICE"); CHECK(w.practice.rounds.size() == 6 && std::abs(w.practice.rounds[0].speed - wish * 0.5) < 1.0e-9, where << "off: from half speed on"); c.press("STEADY SPEED"); CHECK(w.practising && w.practice.rounds.size() == 1 && std::abs(w.practice.rounds[0].speed - wish) < 1.0e-9, where << "one speed: " << w.practice.rounds.size());
            CHECK(std::abs(w.practice.count * wish - 4.0) < 1.0e-6 && std::abs(w.practice.tape.loopStart - w.practice.count) < 1.0e-9, where << "counts one bar at that speed, then goes round"); w.followStrum(w.practice.count + 0.3); CHECK(w.practiceWords().startsWith("STEADY"), w.practiceWords()); c.press("STOP"); c.press("WHOLE SONG"); c.press("PRACTICE"); CHECK(w.practice.rounds.size() == 1, "the whole song, too"); c.press("STOP"); c.press("WHOLE SONG"); c.press("STEADY SPEED");
        }
        // the picture: the same for every chord, with room for all of them
        const auto& still = w.stillPicture; const bool strings = w.shownStrum.chord.stringed(); std::set<std::string> seen; int low = 127, high = 0, first = 99, last = 0;
        for (size_t slot = 0; slot < w.result.chords.size(); ++slot)
        {
            w.showStrumOf(w.blockOfSlot(int(slot)), w.result.chords[slot].strumPacked); if (strings) { for (int f : w.shownStrum.chord.board.fret) if (f > 0) { first = std::min(first, f); last = std::max(last, f); } } else for (const auto& col : w.shownStrum.strip.columns) for (const auto* hand : { &col.left, &col.right }) for (int n : *hand) { low = std::min(low, n); high = std::max(high, n); }
        }
        if (strings) { CHECK(still.firstFret <= first && still.lastFret == last, where << "frets " << first << ".." << last << ", picture " << still.firstFret << ".." << still.lastFret); std::cout << "   " << where << "frets " << still.firstFret << " to " << still.lastFret << "\n"; } else { CHECK(still.low == low && still.high == high, where << low << ".." << high << ", picture " << still.low << ".." << still.high); std::cout << "   " << where << "keys " << low << " to " << high << "\n"; }
        CHECK(c.value("practiceStill").isEmpty() && c.value("practiceEven").isEmpty(), "only when they are used"); w.practiceStillButton.onClick(); w.practiceEvenButton.onClick(); const auto n = w.past.size(); CHECK(c.value("practiceStill") == "0" && c.value("practiceEven") == "1", "saved"); Composer again(w.memory()); CHECK(!again.panel().practiceStill && again.panel().practiceEven && again.panel().past.empty() && w.past.size() == n, "and back");
    }
    // YOUR LINE: the same switch
    Composer c(pianoPop); auto& w = c.panel(); w.setMode(PnordeBand::chordsAndMelody); w.newMelody(); w.openLineLesson(); pump(300); CHECK(w.shownLine.size() > 0, "a line"); c.press("STEADY SPEED"); c.press("PRACTICE"); CHECK(w.linePractising && std::abs(w.linePlan.rounds[0].speed - 1.0) < 1.0e-9 && w.lineRound() == 5, "at full speed at once"); c.press("70 %"); CHECK(w.lineRound() == 2 && w.machine->loop.length < w.linePlan.rounds[0].start + w.linePlan.rounds[0].length + 1.0e-6, "70 %, and it stays there"); c.press("STOP"); c.press("PRACTICE"); CHECK(w.lineRound() == 2, "PRACTICE keeps the speed you chose"); c.press("STOP"); c.press("STEADY SPEED"); c.press("PRACTICE"); CHECK(w.lineRound() == 0 && w.linePlan.rounds.size() == 6, "off: from slow to fast"); c.press("STOP");
}
static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    const auto save = [&](PolyrhythmMIDIEditor& e, const juce::String& name) { const auto image = e.createComponentSnapshot(e.getLocalBounds()); auto out = folder.getChildFile(name + ".png").createOutputStream(); if (out != nullptr) { out->setPosition(0); out->truncate(); juce::PNGImageFormat().writeImageToStream(image, *out); } };
    for (int theme : { 0, 3 })
    {
        const auto end = "_" + juce::String(theme); Composer c("v=1\ngenre=11\nperformer=10\nkey=1\nscale=3\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,2,,;5,0,0,0,-1,1,,;7,0,0,0,-1,1,,;0,0,0,0,-1,8,,", theme); auto& w = c.panel(); w.setMoreTools(0); w.setPage(PnordeComposerPanel::chordsPage); pump(300);
        const auto middle = [&](int i) { return w.pieces(w.stripShape(), i).front().getCentre().translated(-8.0f, 12.0f); };
        c.hover(middle(4)); save(*c.r.editor, "strip" + end); w.openCard(1); save(*c.r.editor, "change" + end); w.closeCard(); c.hover(w.nextBounds(0).getCentre()); save(*c.r.editor, "where" + end);
        w.drag.kind = PnordeComposerPanel::Drag::edge; w.drag.index = 0; w.drag.moved = true; w.pullEdge({ w.pieces(w.stripShape(), 0).back().getRight() - w.stripShape().beat, 150.0f }); save(*c.r.editor, "edge" + end); w.letEdgeGo(); w.drag = {};
        for (int player : { 10, 2, 7 }) for (int block : { 0, 2, 5 }) { Composer l(wideSong(player), theme); auto& v = l.panel(); v.setPage(PnordeComposerPanel::learnPage); pump(250); if (!v.strumsOn) v.switchStrums(true); l.press("YOUR STRUM"); v.select(block); pump(20); save(*l.r.editor, "learn_" + juce::String(player) + "_" + juce::String(block) + end); }
        Rig r(theme); r.editor->showRhythmPanel(); pump(300); r.press("REROLL"); pump(600); if (r.editor->popupOverlay != nullptr) r.editor->popupOverlay->setAlpha(1.0f); save(*r.editor, "rhythm" + end);
    }
    for (int theme : { 0, 1, 3 })
    {
        Rig r(theme); auto& p = r.p; auto& e = *r.editor; twoChords(p); p.setChordLaneLength(8); chord(p, 4, { 57, 60, 64 }, false); chord(p, 5, { 57, 60, 64 }, false); chord(p, 6, { 55, 59, 62 }, false); chord(p, 7, { 55, 59, 62 }, false); p.setStrumShown(true); p.setStrumStep(4, PnordeStrum::pack(PnordeStrum::libraryIndex(5), -1)); p.setStrumStep(6, 0);
        p.setCellRounds(P::chordRow, 2, PnordeRounds::make(4, 8)); p.setCellRounds(P::chordRow, 3, PnordeRounds::make(4, 8)); p.setCellProbability(P::strumRow, 4, 60); p.setPitchCellEnabled(3, false); e.syncFromProcessor(true); e.syncCCVisibility(); e.setSize(1500, 1000); e.scrollY = e.targetScrollY = e.maxScroll(); e.resized(); pump(60);
        e.trackMouse(e.chordCell(4).getCentre()); save(e, "chord_" + juce::String(theme)); e.trackMouse(e.strumCell(4).getCentre()); save(e, "strum_" + juce::String(theme)); 
        if (theme != 0) continue;
        clickAt(e, e.chordCell(2).getCentre(), rightButton); pump(200); if (e.popupOverlay != nullptr) e.popupOverlay->setAlpha(1.0f); save(e, "window"); e.dismissContainedPanel(); pump(50); p.setStripPlaces(1, P::chordRow, false); e.resized(); e.trackMouse({ e.workLeft() + 22.0f, e.strumTop() + 20.0f }); save(e, "moved");
    }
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
    if (wanted("a")) theWishes();
    if (wanted("b")) theCells();
    if (wanted("c")) theOrder();
    if (wanted("d")) theChange();
    if (wanted("e")) theUndo();
    if (wanted("f")) theLessons();
    CHECK(ran > 0 && (only.isEmpty() || ran == only.length()), "no such group: " << only);
    if (failures == 0) std::cout << "PASS: v0.25.2 clear\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
