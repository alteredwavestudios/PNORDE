// v0.14.0: CHORD and STRUM in every direction, arrows that move one chord, a strum for every chord,
// and a NEW PERFORMANCE you can hear.
//   (no arguments)        every check, one after the other
//   --only a|b|c|d|e      one group; the test script runs the groups side by side
//                         a direction, b patterns backwards, c arrows of the CHORD lane,
//                         d arrows of COMPOSITION, e strums, takes, locks, favourites
//   --pictures <folder>   draws the new windows
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <algorithm>
#include <map>
#include <set>
#include <vector>

using P = PolyrhythmMIDIProcessor;
namespace A = PnordeChordArrows;
using Voicing = PnordeVoiceLeading::Voicing;

static void put(P& p, int step, std::vector<int> notes)
{
    std::array<int, P::maxChordNotes> all {}; all.fill(-1);
    for (size_t i = 0; i < notes.size(); ++i) all[i] = notes[i];
    p.setChordNotes(step, all, int(notes.size()));
}
// Four chords, one beat each. Chord k begins with note 40 + k, so every chord can be told by its lowest note.
static void fourChords(P& p, bool ownClock)
{
    p.setChordLaneShown(true); p.setChordPlayMode(ownClock ? 1 : 0); p.setChordLaneLength(4); p.setChordLaneDivision(3);
    for (int k = 0; k < 4; ++k) put(p, k, { 40 + k, 60 + k, 70 + k });
    for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, !ownClock); p.setPitchCellEnabled(i, ownClock); }
    p.setLaneDivision(0, 3); p.setLaneDivision(1, 3);
}
// Which chord starts on every beat: "0123".
static std::string order(const std::vector<std::pair<double, juce::MidiMessage>>& heard, int beats)
{
    std::string s;
    for (int b = 0; b < beats; ++b)
    {
        int low = 127;
        for (const auto& [at, m] : heard) if (m.isNoteOn() && std::abs(at - b) < 0.05) low = std::min(low, m.getNoteNumber());
        s += low >= 40 && low < 44 ? char('0' + low - 40) : '-';
    }
    return s;
}
static std::string expected(int direction, bool reversed, int start, int length, int beats, int row = PnordeGlobalReverse::Phase::maxLanes)
{
    std::string s;
    for (int b = 0; b < beats; ++b) s += char('0' + PnordePlayback::indexWithStart(reversed ? -b : b, length, direction, start, row));
    return s;
}
// With a clock of its own a chord that comes twice in a row is held, not struck again.
static std::string held(std::string s) { for (size_t i = s.size(); i-- > 1;) if (s[i] == s[i - 1]) s[i] = '-'; return s; }
// The lanes keep their place when the host stops. RESET starts them from the top.
static void fromTheTop(P& p) { p.requestSequenceReset(); }
// Plays on from where it is, `flip` is called before the block at `when`.
struct Player
{
    Rig& r; double at = 0.0; juce::AudioBuffer<float> audio { 2, 480 }; juce::MidiBuffer midi;
    std::vector<std::pair<double, juce::MidiMessage>> heard;
    explicit Player(Rig& rig) : r(rig) { r.head.info.setBpm(120.0); r.head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); stop(); }
    void stop() { r.head.info.setIsPlaying(false); midi.clear(); r.p.processBlock(audio, midi); for (const auto m : midi) heard.push_back({ at, m.getMessage() }); }
    void run(double beats, const std::function<void()>& each = {})
    {
        for (int k = juce::roundToInt(beats / 0.02); k > 0; --k)
        {
            r.head.info.setIsPlaying(true); r.head.info.setPpqPosition(at); midi.clear(); r.p.processBlock(audio, midi);
            for (const auto m : midi) heard.push_back({ at + m.samplePosition / 480.0 * 0.02, m.getMessage() });
            at += 0.02; if (each) each();
        }
    }
    int ringing() const { std::map<int, int> n; for (const auto& [t, m] : heard) { if (m.isNoteOn()) ++n[m.getNoteNumber()]; else if (m.isNoteOff()) n[m.getNoteNumber()] = 0; } int all = 0; for (auto [k, v] : n) all += v > 0; return all; }
};

// ---- a: direction ---------------------------------------------------------------------------------------
static void direction()
{
    CHECK(P().getChordReverse() == P::withReverse && P().getChordDirection() == 0 && P().getStrumBackwards() == 0, "a new song follows REVERSE, its strums are played as written");
    for (bool ownClock : { true, false })
    {
        const char* how = ownClock ? "own clock: " : "with SEQ: ";
        for (int way = 0; way < 4; ++way)
            for (bool reversed : { false, true })
                for (int start : { 0, 2 })
                {
                    Rig r; fourChords(r.p, ownClock);
                    r.p.setChordDirection(way); r.p.setGlobalReverse(reversed); r.p.setChordLaneStart(start);
                    const auto now = order(r.listen(12.0), 12);
                    const auto wanted = ownClock ? held(expected(way, reversed, start, 4, 12)) : expected(way, reversed, start, 4, 12);
                    CHECK(now == wanted, how << "direction " << way << (reversed ? " reversed" : "") << " from " << start << ": " << now << ", not " << wanted);
                }
        Rig r; fourChords(r.p, ownClock); CHECK(order(r.listen(8.0), 8) == "01230123", how << "forwards");
        r.p.setGlobalReverse(true); CHECK(order(r.listen(8.0), 8) == "03210321", how << "REVERSE: " << order(r.listen(8.0), 8));
        r.p.setChordReverse(P::neverReverse); CHECK(order(r.listen(8.0), 8) == "01230123", how << "the chords stay forwards when you want that");
        r.p.setChordReverse(P::undecided); CHECK(order(r.listen(8.0), 8) == "01230123", how << "and in a song from before");
        // turned round while it plays: from the chord it is on, back the way it came
        r.p.setChordReverse(P::withReverse); r.p.setGlobalReverse(false);
        Player play(r); play.run(2.5); r.p.setGlobalReverse(true); play.run(4.0); r.p.setGlobalReverse(false); play.run(4.0);
        const auto turned = order(play.heard, 10);
        CHECK(turned == "0121032301", how << "turned round twice: " << turned);
        play.stop(); CHECK(play.ringing() == 0, how << "nothing hangs"); fromTheTop(r.p);
        CHECK(order(r.listen(4.0), 4) == "0123", how << "RESET: from the top again");
    }
    {   // STRUM: linked = the same cell as the chord, always. FREE = its own way.
        for (int way = 0; way < 4; ++way)
        {
            Rig r; fourChords(r.p, true); r.p.setChordDirection(way); r.p.setStrumDirection((way + 1) % 4); r.p.setStrumShown(true);
            for (int k = 0; k < 4; ++k) r.p.setStrumStep(k, PnordeStrum::pack(1 + k, -1));
            Player play(r); int apart = 0;
            play.run(3.3, [&] { apart += r.p.getStrumCurrentStep() != r.p.getChordLaneCurrentStep(); });
            r.p.setGlobalReverse(true); play.run(5.0, [&] { apart += r.p.getStrumCurrentStep() != r.p.getChordLaneCurrentStep(); });
            CHECK(apart == 0, "linked, direction " << way << ": " << apart << " blocks apart");
            r.p.setGlobalReverse(false); r.p.setStrumLinked(false); r.p.setStrumLength(4); r.p.setStrumDivision(3); play.stop(); play.at = 0.0; fromTheTop(r.p);
            std::string cells; play.run(8.0, [&] { if (std::abs(play.at - std::floor(play.at) - 0.5) < 0.011) cells += char('0' + r.p.getStrumCurrentStep()); });
            const auto wanted = expected((way + 1) % 4, false, 0, 4, 8, PnordeGlobalReverse::Phase::maxLanes + 1);
            CHECK(cells == wanted, "free, direction " << (way + 1) % 4 << ": " << cells << ", not " << wanted);
            play.stop(); CHECK(play.ringing() == 0, "nothing hangs");
        }
    }
    {   // a chord over several cells is one long chord, backwards too
        Rig r; fourChords(r.p, true); r.p.setChordLaneLength(8);
        for (int k = 0; k < 8; ++k) put(r.p, k, { 40 + k / 2, 60 + k / 2, 70 + k / 2 });
        r.p.setGlobalReverse(true);
        const auto heard = r.listen(8.0); int starts = 0; for (const auto& [at, m] : heard) starts += m.isNoteOn() && m.getNoteNumber() < 44;
        CHECK(order(heard, 8) == "03-2-1-0", "long chords backwards: " << order(heard, 8)); CHECK(starts == 5, starts);
    }
    {   // ropes: backwards they slide the other way
        Rig r; fourChords(r.p, true); r.p.setOutputMode(PnordeTuningOutput::mpe);
        std::array<int, 12> rope {}; rope[0] = -1; r.p.setChordSlides(1, PnordeChordMemory::packSlides(rope));     // the low note of chord 1 comes from chord 0
        const auto bends = [&] { std::vector<double> v; for (const auto& [at, m] : r.listen(4.0)) if (m.isPitchWheel() && m.getPitchWheelValue() != 8192) v.push_back(m.getPitchWheelValue() < 8192 ? -at : at); return v; };
        const auto forth = bends(); r.p.setGlobalReverse(true); const auto back = bends();
        CHECK(!forth.empty() && forth[0] < 0.0 && std::abs(-forth[0] - 1.0) < 0.1, "forwards: up into chord 1 on beat 1, " << (forth.empty() ? 0.0 : forth[0]));
        CHECK(back.empty(), "backwards from the top: chord 0 comes first, nothing slides into it");
        r.p.setChordLaneStart(1); const auto down = bends();                // 1 0 3 2
        CHECK(!down.empty() && down[0] > 0.0 && std::abs(down[0] - 1.0) < 0.1, "backwards: down into chord 0 on beat 1, " << (down.empty() ? 0.0 : down[0]));
    }
    {   // saved, and songs from before
        Rig r; fourChords(r.p, true); r.p.setChordDirection(2); r.p.setStrumDirection(3); r.p.setChordReverse(P::neverReverse); r.p.setStrumBackwards(P::strumsAlwaysBack);
        juce::MemoryBlock song; r.p.getStateInformation(song); P other; other.setStateInformation(song.getData(), int(song.getSize()));
        CHECK(other.getChordDirection() == 2 && other.getStrumDirection() == 3 && other.getChordReverse() == P::neverReverse && other.getStrumBackwards() == P::strumsAlwaysBack, "saved with the song");
        // everything back to normal in the reopened song: that is saved, too
        other.setChordDirection(0); other.setStrumDirection(0); other.setChordReverse(P::undecided); other.setStrumBackwards(0);
        juce::MemoryBlock normal; other.getStateInformation(normal); P third; third.setStateInformation(normal.getData(), int(normal.getSize()));
        CHECK(third.getChordDirection() == 0 && third.getStrumDirection() == 0 && third.getChordReverse() == P::undecided && third.getStrumBackwards() == 0, "forwards again stays forwards");
        r.p.setChordDirection(0); r.p.setStrumDirection(0); r.p.setChordReverse(P::undecided); r.p.setStrumBackwards(0); r.p.setGlobalReverse(true);
        juce::MemoryBlock old; r.p.getStateInformation(old);
        for (const char* name : { "PnordeChordDirection", "PnordeStrumDirection", "PnordeChordReverse", "PnordeStrumBackwards" }) CHECK(!juce::String::fromUTF8(static_cast<const char*>(old.getData()), int(old.getSize())).contains(name), name << " is not in it");
        Rig b; b.p.setStateInformation(old.getData(), int(old.getSize()));
        CHECK(b.p.getChordReverse() == P::undecided && b.p.getGlobalReverse() && order(b.listen(8.0), 8) == "01230123", "an old song with REVERSE on: its chords go forwards as always");
        auto& button = b.editor->globalReverseButton;
        button.onClick(); CHECK(!b.p.getGlobalReverse() && b.p.getChordReverse() == P::withReverse, "you click REVERSE yourself");
        button.onClick(); CHECK(order(b.listen(8.0), 8) == "03210321", "now the chords go along");
        b.editor->undoEdit(); b.editor->undoEdit(); CHECK(b.p.getChordReverse() == P::undecided && b.p.getGlobalReverse(), "UNDO");
        b.p.setChordReverse(P::neverReverse); button.onClick(); CHECK(b.p.getChordReverse() == P::neverReverse, "forwards for good stays");
        // copy the lane to another PNORDE
        r.p.setChordDirection(1); P c; CHECK(c.pasteChordLane(r.p.copyChordLane()) && c.getChordDirection() == 1, "copied with the lane");
    }
    {   // DRAG SEQUENCE writes what you hear
        Rig r; fourChords(r.p, true); r.p.setGlobalReverse(true);
        const auto clip = r.p.renderSequence(2, 0); std::string s = "--------";
        for (const auto& e : clip.events) if (e.size == 3 && (e.data[0] & 0xf0) == 0x90 && e.data[2] > 0 && e.data[1] < 44 && e.data[1] >= 40) s[size_t(juce::jlimit(0, 7, juce::roundToInt(e.beat)))] = char('0' + e.data[1] - 40);
        CHECK(s == "03210321", "the MIDI clip: " << s);
    }
    {   // the menus: their numbers do not collide
        CHECK(5000 + PnordeStrum::libraryIndex(PnordeStrum::libraryCount() - 1) < 6000 && 100 + PnordeStrum::libraryIndex(PnordeStrum::libraryCount() - 1) < 2000, "strums in the menus");
    }
}

// ---- b: patterns backwards --------------------------------------------------------------------------------
struct Stroke { double at; int notes; };
static std::vector<Stroke> strokes(int pattern, bool back, int length, double beats, std::vector<std::pair<double, double>>* lengths = nullptr)
{
    static const int chord[6] { 48, 55, 60, 64, 67, 72 };
    PnordeStrum::Performer performer; PnordeStrum::Performer::Setup s;
    s.notes = chord; s.count = 6; s.velocity = 96; s.patternIndex = pattern; s.end = s.stepEnd = beats; s.strumBeatsPerMs = 0.0; s.swing = 0.5;
    s.grid = PnordeStrum::gridBeats(PnordeStrum::pattern(pattern).grid); s.noteLength = length; s.backwards = back;
    std::map<int, int> at; std::map<int, double> open;
    const auto emit = [&](double t, bool on, int code, int value)
    {
        if (code > 127) return;
        if (on && value > 0) { ++at[juce::roundToInt(t * 960.0)]; open[code] = t; }
        else if (lengths != nullptr && open.count(code)) { lengths->push_back({ open[code], t - open[code] }); open.erase(code); }
    };
    performer.begin(s); performer.fire(0.0, emit);
    for (int guard = 0; guard < 100000 && performer.nextTime() < s.end; ++guard) performer.fire(performer.nextTime(), emit);
    std::vector<Stroke> out; for (auto [t, n] : at) out.push_back({ t / 960.0, n });
    return out;
}
static void backwards()
{
    using namespace PnordeStrum;
    CHECK(slotsBack("D . . U . . . .", 0, 4) == 5 && slotsBack("D . . U . . . .", 3, 4) == 3 && slotsBack("D . . U . . . .", -5, 4) == 3 && slotsBack("D", 0, 4) == 1 && slotsBack("@up", 3, 4) == 1, "the stroke before");
    int looked = 0;
    for (int k = 0; k < libraryCount(); ++k)
    {
        const int i = libraryIndex(k); const auto& p = pattern(i);
        if (p.oneShot) { CHECK(strokes(i, true, 0, 4.0).size() == strokes(i, false, 0, 4.0).size(), p.name << ": one stroke is one stroke"); continue; }
        const double round = gridBeats(p.grid) * double(scoreLength(p.score, 6));
        const auto forth = strokes(i, false, 0, round - 1.0e-6), back = strokes(i, true, 0, round - 1.0e-6);
        ++looked;
        // a stroke at t is a stroke at (round - t): the first one stays first, the strong beat stays strong
        std::map<int, int> mirrored, now; bool own = false;
        for (const auto& s : forth) mirrored[juce::roundToInt(std::fmod(round - s.at, round) * 960.0)] += s.notes;
        for (const auto& s : back) now[juce::roundToInt(s.at * 960.0)] += s.notes;
        own = std::string(p.score).find('~') != std::string::npos || std::string(p.score).find('>') != std::string::npos || std::string(p.score).find('<') != std::string::npos;      // hands a little early or late keep their own offset
        if (own) continue;
        CHECK(now == mirrored, p.name << ": backwards " << back.size() << " strokes, forwards " << forth.size());
        std::vector<std::pair<double, double>> joined; const auto all = strokes(i, true, 100, round * 2.0, &joined);
        for (const auto& [at, long_] : joined) CHECK(long_ > 0.0 && long_ < round + 1.0e-6 + 4.0, p.name << " length " << long_);
    }
    CHECK(looked > 300, looked);
    {   // in the song: always, or on the way back only
        const auto play = [](int wish, int way, bool reversed)
        {
            Rig r; fourChords(r.p, true); r.p.setChordLaneLength(1); r.p.setChordLaneDivision(5); r.p.setStrumShown(true);
            for (int k = 0; k < libraryCount(); ++k) if (const auto& p = pattern(libraryIndex(k)); p.family == guitar && std::string(p.score).rfind("D . D U . U D U", 0) == 0) { r.p.setStrumStep(0, pack(libraryIndex(k), -1)); break; }
            r.p.setStrumBackwards(wish); r.p.setChordDirection(way); r.p.setGlobalReverse(reversed); r.p.setStrumSwing(50);
            std::set<int> at; for (const auto& [t, m] : r.listen(4.0)) if (m.isNoteOn()) at.insert(juce::roundToInt(t * 2.0));
            std::string s; for (int i = 0; i < 8; ++i) s += at.count(i) ? 'x' : '.';
            return s;
        };
        const auto asWritten = play(0, 0, false), always = play(2, 0, false);
        CHECK(asWritten == "x.xx.xxx" && always == "xxxx.xx.", "as written " << asWritten << ", backwards " << always);
        CHECK(play(0, 1, false) == asWritten && play(0, 0, true) == asWritten, "the chords go back, every strum plays as written");
        // one cell only has no way back: use two cells of the same chord for `with the chords`
        const auto withChords = [&](int way, bool reversed)
        {
            Rig r; fourChords(r.p, true); r.p.setChordLaneLength(2); r.p.setChordLaneDivision(4); put(r.p, 1, { 40, 60, 70 }); r.p.setStrumShown(true);
            for (int k = 0; k < libraryCount(); ++k) if (const auto& p = pattern(libraryIndex(k)); p.family == guitar && std::string(p.score).rfind("D . D U . U D U", 0) == 0) { for (int s = 0; s < 2; ++s) r.p.setStrumStep(s, pack(libraryIndex(k), -1)); break; }
            r.p.setStrumBackwards(P::strumsWithChords); r.p.setChordDirection(way); r.p.setGlobalReverse(reversed); r.p.setStrumSwing(50);
            std::set<int> at; for (const auto& [t, m] : r.listen(4.0)) if (m.isNoteOn()) at.insert(juce::roundToInt(t * 2.0));
            std::string s; for (int i = 0; i < 8; ++i) s += at.count(i) ? 'x' : '.';
            return s;
        };
        CHECK(withChords(0, false) == asWritten && withChords(1, true) == asWritten, "forwards: as written " << withChords(1, true));
        CHECK(withChords(1, false) == always && withChords(0, true) == always, "backwards: the strums too " << withChords(1, false));
        CHECK(withChords(3, true) == asWritten, "random has no way back");
    }
    using namespace PnordePlayback;
    CHECK(!goesBack(1, 4, pingPong, false) && goesBack(3, 4, pingPong, false) && goesBack(5, 4, pingPong, false) && !goesBack(6, 4, pingPong, false) && goesBack(2, 4, pingPong, true) && !goesBack(4, 4, pingPong, true), "ping pong turns at both ends");
}

// ---- c: the arrows of the CHORD lane ------------------------------------------------------------------------
static const char* guitarSong = "v=1\nseed=5\ngenre=11\nperformer=2\nkey=1\nscale=3\ncomplexity=60\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,";
static std::string lanes(const P& p) { std::string s; for (int i = 0; i < 128; ++i) { s += std::to_string(p.getChordNoteCount(i)) + ":"; for (int v = 0; v < p.getChordNoteCount(i); ++v) s += std::to_string(p.getChordNote(i, v)) + " "; s += "/" + std::to_string(p.getChordSemitones(i)) + "/" + std::to_string(p.getChordOctaves(i)) + "/" + std::to_string(p.getChordBuilderRecipe(i)) + "/" + std::to_string(p.getStrumStep(i)) + ";"; } return s; }
static void moveMouse(juce::Component& w, juce::Point<float> at)
{
    const auto now = juce::Time::getCurrentTime();
    w.mouseMove(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(), 0.0f, juce::MouseInputSource::defaultOrientation,
                                 juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &w, &w, now, at, now, 0, false));
}
static void press(PnordeChordStrip& strip, int button)
{
    const auto at = PnordeChordStrip::boxOf(button).getCentre().toFloat(); const auto now = juce::Time::getCurrentTime();
    const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 1.0f, juce::MouseInputSource::defaultOrientation,
                             juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &strip, &strip, now, at, now, 1, false);
    strip.mouseEnter(e); strip.mouseMove(e); strip.mouseDown(e); strip.mouseUp(e);
}
// Scrolls down to the CHORD lane.
static void showChordLane(Rig& r)
{
    auto& e = *r.editor; e.syncCCVisibility(); e.resized(); e.targetScrollY = e.scrollY = e.maxScroll(); e.resized(); pump(30);
}
static void laneArrows()
{
    {   // the strip: only when the mouse rests, over a chord, and it stays while you use it
        Rig r; fourChords(r.p, true); r.p.setKey(0); r.p.setScale(1);
        put(r.p, 0, { 48, 52, 55, 60 }); put(r.p, 1, { 45, 52, 57, 60 }); put(r.p, 2, {}); put(r.p, 3, { 43, 50, 55, 59 });
        showChordLane(r);
        auto& e = *r.editor;
        const auto cell = e.chordCell(0);
        CHECK(cell.getHeight() > 10.0f && e.getLocalBounds().toFloat().contains(cell), "the CHORD lane is on screen: " << cell.toString());
        moveMouse(e, cell.getCentre()); CHECK(e.chordStrip == nullptr || !e.chordStrip->isVisible(), "not at once");
        pump(420); CHECK(e.chordStrip != nullptr && e.chordStrip->isVisible() && e.chordStrip->place() == 0, "the mouse rests: here are the arrows");
        if (e.chordStrip == nullptr) return;
        auto& strip = *e.chordStrip;
        CHECK(e.getLocalBounds().contains(strip.getBounds()) && !strip.getBounds().toFloat().reduced(2.0f).intersects(cell), "beside the chord, inside the window");
        CHECK(strip.getBounds().expanded(1).toFloat().intersects(cell), "and touching it");
        std::vector<juce::Rectangle<int>> boxes; for (int b = 0; b < PnordeChordStrip::buttonCount; ++b) boxes.push_back(PnordeChordStrip::boxOf(b));
        for (size_t a = 0; a < boxes.size(); ++a) { CHECK(strip.getLocalBounds().contains(boxes[a]), "inside"); for (size_t b = 0; b < a; ++b) CHECK(!boxes[a].intersects(boxes[b]), "buttons apart"); }
        const auto before = lanes(r.p);
        press(strip, PnordeChordStrip::scaleUp);
        CHECK(e.chordLabelForStep(0).rfind("Dm", 0) == 0, "C one step up in C major is D minor: " << e.chordLabelForStep(0));
        CHECK(strip.isVisible(), "the strip stays for the next click");
        press(strip, PnordeChordStrip::scaleUp); CHECK(e.chordLabelForStep(0).rfind("Em", 0) == 0, e.chordLabelForStep(0));
        press(strip, PnordeChordStrip::scaleDown); press(strip, PnordeChordStrip::scaleDown);
        CHECK(e.chordLabelForStep(0) == "C" || e.chordLabelForStep(0).rfind("C", 0) == 0, "and back: " << e.chordLabelForStep(0));
        press(strip, PnordeChordStrip::semitoneUp); CHECK(e.chordLabelForStep(0).rfind("C#", 0) == 0 || e.chordLabelForStep(0).rfind("Db", 0) == 0 || juce::String::fromUTF8(e.chordLabelForStep(0).c_str()).startsWith(juce::String::fromUTF8("D\xe2\x99\xad")), "a half step up: " << e.chordLabelForStep(0));
        for (int i = 0; i < 5; ++i) e.undoEdit();
        CHECK(lanes(r.p) == before, "five clicks, five times UNDO");
        // what closes it
        CHECK(e.chordStrip->isVisible(), "still open"); e.mouseExit(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), {}, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &e, &e, {}, {}, {}, 0, false));
        e.chordStrip->inside = false; e.chordStrip->leave(); pump(560); CHECK(!e.chordStrip->isVisible(), "the mouse has gone");
        moveMouse(e, e.chordCell(2).getCentre()); pump(400); CHECK(!e.chordStrip->isVisible(), "no arrows on an empty cell");
        moveMouse(e, e.chordCell(3).getCentre()); pump(400); CHECK(e.chordStrip->place() == 3, "another chord");
        e.showBandPanel(); pump(20); CHECK(!e.chordStrip->isVisible(), "a window closes it"); moveMouse(e, e.chordCell(0).getCentre()); pump(400); CHECK(!e.chordStrip->isVisible(), "and none opens behind it");
        e.dismissContainedPanel(); pump(30);
        moveMouse(e, e.chordCell(0).getCentre()); pump(400); e.themeIndex = 1; moveMouse(e, e.chordCell(3).getCentre()); pump(400); CHECK(e.chordStripTheme == 1 && e.chordStrip->isVisible(), "another theme, another strip");
        press(*e.chordStrip, PnordeChordStrip::shape); CHECK(e.chordStrip->sameShape() && e.presetPreferences->getBoolValue("arrowsSameShape", false), "SAME SHAPE is remembered");
        CHECK(e.chordStrip->isVisible(), "open");
        {
            const auto at = e.chordCell(3).getCentre(); const auto now = juce::Time::getCurrentTime(); juce::MouseWheelDetails wheel; wheel.deltaX = 0.0f; wheel.deltaY = 0.2f; wheel.isReversed = wheel.isSmooth = wheel.isInertial = false;
            e.mouseWheelMove(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &e, &e, now, at, now, 0, false), wheel);
            CHECK(!e.chordStrip->isVisible(), "scrolling closes it");
        }
        r.editor.reset(); pump(400);                             // closing PNORDE while a timer waits
    }
    int moves = 0;
    for (int player : { 1, 2, 3, 6, 9, 10 })
        for (int scale : { 1, 2, 0, 6 })
        {
            Rig r; r.p.setKey(player % 12); r.p.setScale(scale);
            r.p.setCompositionMemory(juce::String(guitarSong).replace("performer=2", "performer=" + juce::String(player + 1)).replace("scale=3", "scale=" + juce::String(scale + 2)));
            r.editor->showBandPanel(); pump(20); r.press("APPLY", "APPLY"); r.editor->dismissContainedPanel(); pump(20);
            auto& e = *r.editor;
            const int step = 1 % r.p.getChordLaneLength();
            const auto start = lanes(r.p); int done = 0;
            for (int kind : { int(A::semitone), int(A::scaleStep), int(A::octave) })
                for (int by : { 1, 1, -1, -1, -1, 1 })
                {
                    Voicing was, now, other; PnordeTheory::Chord a, b, c; bool ka = false, kb = false, kc = false;
                    e.laneChordAt(step, was, a, ka);
                    const auto before = lanes(r.p); const int asked = r.p.hearRequest.load();
                    e.moveLaneChord(step, kind, by);
                    const auto after = lanes(r.p);
                    if (after == before) continue;                    // the end of the neck
                    ++done; ++moves;
                    e.laneChordAt(step, now, b, kb);
                    CHECK(r.p.hearRequest.load() == asked + 1, "you hear it");
                    CHECK(now.count >= 2 && now.low() >= 0 && now.top() <= 127, "real notes");
                    if (ka) CHECK(kb && A::detail::belongs(now, b), "it is still a chord");
                    if (ka && kind == A::semitone) CHECK(b.root == PnordeTheory::pc(a.root + by) && b.quality == a.quality, "the same kind, half a step on: player " << player);
                    if (ka && kind == A::octave) CHECK(b.root == a.root && b.quality == a.quality, "the same chord");
                    // only this one cell changed
                    const auto cut = [&](const std::string& s) { auto parts = juce::StringArray::fromTokens(juce::String(s), ";", ""); parts.remove(step); return parts.joinIntoString(";"); };
                    CHECK(cut(before) == cut(after), "the other chords stay");
                    CHECK(r.p.getStrumStep(step) == PnordeStrum::pack(PnordeStrum::patternOf(r.p.getStrumStep(step)), PnordeStrum::hasOwnGrid(r.p.getStrumStep(step)) ? PnordeStrum::gridOf(r.p.getStrumStep(step)) : -1), "its strum stays");
                }
            for (int i = 0; i < done; ++i) e.undoEdit();
            CHECK(done >= 12 && lanes(r.p) == start, "UNDO, player " << player << " scale " << scale << ": " << done << " moves");
        }
    std::cout << "  " << moves << " moves in the CHORD lane\n";
    {   // FOLLOW KEY + SCALE: a half step out of the scale is what you hear
        Rig r; fourChords(r.p, true); r.p.setKey(0); r.p.setScale(1); put(r.p, 0, { 60, 64, 67 }); r.p.markChordRecordedInCurrentKey(0); r.p.setChordFollowScale(0, true);
        r.editor->moveLaneChord(0, A::semitone, 1);
        Voicing v; PnordeTheory::Chord c; bool known = false; r.editor->laneChordAt(0, v, c, known);
        CHECK(known && c.root == 1, "C sharp major, not pulled back to C: " << c.root); CHECK(!r.p.getChordFollowScale(0), "FOLLOW is off for this chord now");
        r.editor->moveLaneChord(0, A::semitone, -1); r.p.setChordFollowScale(0, true);
        r.editor->moveLaneChord(0, A::scaleStep, 1); CHECK(r.p.getChordFollowScale(0), "inside the scale it stays on");
        // transposed cells: what you hear is what moves
        put(r.p, 1, { 60, 64, 67 }); r.p.setChordSemitones(1, 2); r.p.setChordOctaves(1, -1); r.editor->moveLaneChord(1, A::semitone, 1); r.editor->laneChordAt(1, v, c, known);
        CHECK(known && c.root == 3 && r.p.getChordSemitones(1) == 0 && r.p.getChordOctaves(1) == 0, "D an octave lower, half a step up = Eb: " << c.root);
        CHECK(std::abs(A::height(v) - (63.0 + 3.0 - 12.0 + 0.6)) < 7.0, "in its place: " << A::height(v));
    }
    {   // notes without a name: they just move
        Rig r; fourChords(r.p, true); r.p.setKey(0); r.p.setScale(1); put(r.p, 0, { 48, 49, 50, 51, 52 });
        r.editor->moveLaneChord(0, A::semitone, 1); CHECK(r.p.getChordNote(0, 0) == 49 && r.p.getChordNote(0, 4) == 53, "a cluster slides");
        r.editor->moveLaneChord(0, A::octave, -1); CHECK(r.p.getChordNote(0, 0) == 37, "an octave down");
        put(r.p, 1, { 0, 4, 7 }); r.editor->moveLaneChord(1, A::octave, -1); CHECK(r.p.getChordNote(1, 0) == 0, "nothing below");
        r.editor->moveLaneChord(2000, A::semitone, 1); r.editor->moveLaneChord(-1, A::semitone, 1); r.editor->moveLaneChord(100, A::semitone, 1);
    }
}

// ---- d: the arrows of COMPOSITION --------------------------------------------------------------------------
static void composerArrows()
{
    for (const char* song : { guitarSong, pianoPop })
    {
        Composer c(song); auto& w = c.panel();
        const auto voices = [&] { std::vector<std::vector<int>> all; for (const auto& v : w.voices) all.push_back(std::vector<int>(v.notes.begin(), v.notes.begin() + v.count)); return all; };
        const auto before = voices(); const auto names = c.names(); const auto memory = c.r.p.getCompositionMemory();
        c.hover(c.block(1).getCentre()); CHECK(!w.arrows.isVisible(), "not at once"); pump(420);
        CHECK(w.arrows.isVisible() && w.arrows.place() == 1, "the arrows of the second chord");
        CHECK(w.getLocalBounds().contains(w.arrows.getBounds()) && !w.arrows.getBounds().toFloat().reduced(2.0f).intersects(c.block(1)), "beside it");
        press(w.arrows, PnordeChordStrip::scaleUp);
        CHECK(c.names() == "C | Bdim | F | G" || c.names() == juce::String::fromUTF8("C | B\xc2\xb0 | F | G").toStdString(), "Am one step up in C major: " << c.names());
        auto after = voices();
        for (size_t i = 0; i < before.size(); ++i) CHECK((i == 1) == (after[i] != before[i]), "only the second chord has other notes: " << i);
        CHECK(w.sounding == PnordeComposerPanel::nothing || w.sounding != PnordeComposerPanel::theSong, "it is heard alone");
        press(w.arrows, PnordeChordStrip::scaleDown); CHECK(c.names() == names, "back: " << c.names());
        press(w.arrows, PnordeChordStrip::semitoneDown); CHECK(c.names() == "C | G#m | F | G" || c.names() == "C | Abm | F | G" || c.chords().blocks[1].chord.root == 8, c.names());
        press(w.arrows, PnordeChordStrip::semitoneUp); press(w.arrows, PnordeChordStrip::octaveUp); after = voices();
        CHECK(c.names() == names && A::height(w.voices[1]) > 0.0 && after[1] != before[1], "an octave up");
        CHECK(!w.keptFor.isEmpty() && w.prog.blocks[1].hand && !w.prog.blocks[0].hand, "NEXT WAY leaves the octave you chose alone");
        for (int i = 0; i < 5; ++i) c.press("UNDO");
        CHECK(voices() == before && c.names() == names && w.keptFor.isEmpty() && !w.mine, "five times UNDO");
        // saved and opened again: the same
        w.moveChord(2, A::scaleStep, -1); after = voices(); const auto movedNames = c.names();
        c.r.editor->dismissContainedPanel(); pump(20); c.r.editor->showBandPanel(); pump(20);
        { auto& again = c.panel(); std::vector<std::vector<int>> all; for (const auto& v : again.voices) all.push_back(std::vector<int>(v.notes.begin(), v.notes.begin() + v.count)); CHECK(all == after && c.names() == movedNames && again.keptFor.isNotEmpty(), "the same after closing the window"); }
        // another player: he voices everything anew, the chord you moved stays that chord
        auto* player = c.control<juce::ComboBox>("Who plays");
        player->setSelectedId((song == guitarSong ? PnordeBand::piano : PnordeBand::guitar) + 1, juce::sendNotificationSync);
        CHECK(c.names() == movedNames && c.panel().keptFor.isEmpty() && !c.panel().mine, "another player, his own shapes");
        for (const auto& v : c.panel().voices) CHECK(v.count >= 2, "all playable");
        // APPLY writes it
        c.press("APPLY"); CHECK(c.r.p.getChordNoteCount(0) >= 2, "into the lane");
    }
    {   // your own notes (dragged on the VOICES page) stay yours, whoever plays
        Composer c(pianoPop); auto& w = c.panel(); w.edit([&] { w.keepNotes(); w.mine = true; }); CHECK(w.mine && w.keptFor.isEmpty(), "notes of your own");
        w.moveChord(0, A::semitone, 1); CHECK(w.mine && w.keptFor.isEmpty(), "an arrow does not make them the arrows'");
    }
    {   // no arrows while something is dragged, on an empty window, or for a melody over the lane
        Composer c(guitarSong); auto& w = c.panel(); c.hover(c.block(0).getCentre()); pump(420); CHECK(w.arrows.isVisible(), "open");
        c.drag(c.block(0).getCentre(), { c.block(3).getRight() + 4.0f, 160.0f }); CHECK(!w.arrows.isVisible(), "a drag closes them");
        c.hover(c.block(1).getCentre()); pump(420); c.press("CLEAR"); pump(20); c.hover({ 100.0f, 160.0f }); pump(500); CHECK(!w.arrows.isVisible(), "no chords, no arrows");
        w.moveChord(0, A::semitone, 1); w.moveChord(-1, A::semitone, 1); w.moveChord(7, A::octave, 1);
        c.press("UNDO"); c.hover(c.block(1).getCentre()); pump(100); c.r.editor->dismissContainedPanel(); pump(450);       // closed while the strip was about to open
        CHECK(c.window() == nullptr, "closed");
    }
    {   // SAME SHAPE: the grip slides
        Composer c(guitarSong); auto& w = c.panel(); w.arrows.setSameShape(true); const auto was = w.voices[1];
        w.moveChord(1, A::semitone, 1); const auto& now = w.voices[1]; bool slid = now.count == was.count;
        for (int i = 0; slid && i < now.count; ++i) slid = now.notes[size_t(i)] == was.notes[size_t(i)] + 1;
        CHECK(slid, "every note half a step up");
    }
}

// ---- e: strums, takes, locks, favourites -----------------------------------------------------------------------
static void strums()
{
    std::set<int> names; for (int k = 0; k < PnordeStrum::libraryCount(); ++k) { const auto key = PnordeComposerPanel::strumKey(PnordeStrum::libraryIndex(k)); CHECK(names.insert(key.hashCode()).second, "two strums share the favourite name " << key); }
    // NEW PERFORMANCE: every click is something you can hear, for every genre
    int silent = 0, all = 0;
    for (int genre = 0; genre < PnordeBand::genreCount; genre += 3)
    {
        Composer c("v=1\nseed=5\ngenre=" + juce::String(genre + 1) + "\nkey=1\nscale=3\ncomplexity=60\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,;0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,");
        auto& w = c.panel(); c.press("3  STRUM");
        const auto heard = [&] { std::vector<int> v; for (const auto& s : w.result.chords) v.push_back(PnordeStrum::patternOf(s.strumPacked)); return v; };
        std::set<std::vector<int>> different; auto last = heard();
        for (int k = 0; k < 8; ++k)
        {
            c.press("NEW PERFORMANCE"); ++all; const auto now = heard();
            if (now == last) ++silent;
            CHECK(w.message.isNotEmpty(), "it says what is new");
            for (int p : now) CHECK(PnordeFlow::usable(p, w.result.performer, w.meterNow), "a strum of this player: " << PnordeStrum::pattern(p).name);
            different.insert(now); last = now;
        }
        CHECK(different.size() >= 5, PnordeBand::genreName(genre) << ": 8 clicks, " << different.size() << " different");
        // takes
        const auto newest = heard(); const int takes = int(w.takes.size()); CHECK(takes == 9 && w.takeNow == 8, "9 takes: " << takes);
        c.press("<"); const auto older = heard(); CHECK(older != newest || silent > 0, "the take before"); c.press(">"); CHECK(heard() == newest, "and the newest again");
        c.press("<"); c.press("<"); const auto third = heard(); const auto saved = c.r.p.getCompositionMemory();
        c.r.editor->dismissContainedPanel(); pump(20); c.r.editor->showBandPanel(); pump(20);
        { auto& a = c.panel(); std::vector<int> v; for (const auto& s : a.result.chords) v.push_back(PnordeStrum::patternOf(s.strumPacked)); CHECK(v == third && a.takeNow == 6 && int(a.takes.size()) == takes, "the takes are saved with the song"); }
    }
    CHECK(silent == 0, silent << " of " << all << " clicks changed nothing you can hear");
    {   // lock, drag to copy, use for all
        Composer c(guitarSong); auto& w = c.panel(); c.press("3  STRUM");
        const auto of = [&](int block) { return w.strumOf(block); };
        CHECK(!w.isLocked(1), "free"); const int kept = of(1);
        const auto card = [&](int i) { return PnordeComposerPanel::cardStrumBox(w.songCardBounds(i)).getCentre(); };
        c.click(PnordeComposerPanel::cardLockBox(w.songCardBounds(1)).getCentre()); CHECK(w.isLocked(1) && of(1) == kept, "locked with the strum it had");
        for (int k = 0; k < 6; ++k) { c.press("NEW PERFORMANCE"); CHECK(of(1) == kept, "a locked chord keeps its strum"); }
        c.click(PnordeComposerPanel::cardLockBox(w.songCardBounds(1)).getCentre()); CHECK(!w.isLocked(1), "and open again");
        // drag chord 2 onto chord 4
        const int target = of(1); c.drag(card(1), card(3));
        CHECK(of(3) == target && w.isLocked(3) && !w.picker.isVisible(), "copied by dragging"); c.press("UNDO"); CHECK(!w.isLocked(3), "UNDO");
        c.drag(card(1), { 450.0f, 500.0f }); CHECK(!w.isLocked(3) && !w.isLocked(0), "dropped beside it: nothing");
        c.click(card(2)); CHECK(w.picker.isVisible() && w.pickBlock == 2 && w.picker.asked().target == PnordeRhythmPicker::thisChord, "a click opens the list for this chord");
        CHECK(w.selected == 2, "and selects it");
        // the best ones first, and they are for this genre
        CHECK(w.picker.shown() >= 6 && w.picker.all[size_t(w.picker.rows[0])].stars >= 2, "good ones first: " << w.picker.shown());
        int fallen = 9; for (int row : w.picker.rows) { const int s = w.picker.all[size_t(row)].stars; if (w.picker.all[size_t(row)].pattern != w.picker.wish.now) { CHECK(s <= fallen, "sorted"); fallen = s; } }
        // filters
        auto& pick = w.picker; const int recommended = pick.shown(); pick.showAll.onClick(); const int everything = pick.shown(); CHECK(everything > recommended && everything == int(pick.all.size()), "SHOW ALL: " << recommended << " -> " << everything);
        for (int tag = 0; tag < 3; ++tag) { pick.showAll.onClick(); pick.tagButtons[size_t(tag)].onClick(); CHECK(pick.shown() > 0 && pick.shown() < everything, "tag " << tag); for (int row : pick.rows) { const auto& e = pick.all[size_t(row)]; CHECK((e.tags & (1 << tag)) || e.pattern == pick.wish.now || PnordeStrum::isUser(e.pattern), "only this tag"); } }
        for (int m = 0; m < 3; ++m) { pick.showAll.onClick(); pick.moveButtons[size_t(m)].onClick(); for (int row : pick.rows) { const auto& e = pick.all[size_t(row)]; CHECK(e.move == (1 << m) || e.pattern == pick.wish.now, "only this movement"); } }
        pick.showAll.onClick(); pick.genreBox.setSelectedId(PnordeBand::Jazz + 2, juce::sendNotificationSync); CHECK(pick.shown() > 0 && pick.shown() < everything, "for another genre: " << pick.shown());
        pick.showAll.onClick(); CHECK(pick.genreBox.getSelectedId() == 1 && pick.shown() == everything, "SHOW ALL takes the genre away too");
        // a strum from another instrument, for one chord only
        pick.instrumentBox.setSelectedId(PnordeBand::piano, juce::sendNotificationSync);
        int borrowed = -1; for (int row : pick.rows) if (const int p = pick.all[size_t(row)].pattern; PnordeStrum::pattern(p).family == PnordeStrum::piano) { borrowed = p; break; }
        CHECK(borrowed >= 0, "piano rhythms"); w.pickRhythm(borrowed); CHECK(of(2) == borrowed && of(0) != borrowed, "the guitar borrows a piano rhythm for one chord");
        pick.instrumentBox.setSelectedId(w.result.performer, juce::sendNotificationSync);
        // favourites
        w.stopPlaying(); pick.showAll.onClick(); const int loved = pick.all[3].pattern; pick.onHeart(loved); CHECK(pick.isFavourite(loved), "a heart");
        pick.hearts.onClick(); CHECK(pick.shown() == 1 && pick.all[size_t(pick.rows[0])].pattern == loved, "only the favourites: " << pick.shown()); pick.hearts.onClick();
        CHECK(c.r.editor->presetPreferences->getValue("favouriteStrums").contains(PnordeComposerPanel::strumKey(loved)), "remembered for every song");
        c.r.editor->dismissContainedPanel(); pump(20); c.r.editor->showBandPanel(); pump(20);
        { auto& a = c.panel(); c.press("3  STRUM"); a.openPicker(0); CHECK(a.picker.isFavourite(loved), "still there"); a.picker.onHeart(loved); CHECK(!a.picker.isFavourite(loved), "and gone again");
          // the other targets
          const auto group = a.sameStrum(0); a.picker.targets[PnordeRhythmPicker::sameStrum].onClick(); CHECK(a.pickSame && a.pickedBlocks() == group && a.picker.asked().same == int(group.size()) && a.picker.forAll.isVisible(), "FOR every chord with this strum");
          a.picker.targets[PnordeRhythmPicker::thisChord].onClick(); CHECK(!a.pickSame && a.pickedBlocks() == std::vector<int> { 0 } && a.picker.forAll.isVisible(), "FOR this chord");
          // another chord while the list is open
          c.click(c.block(1).getCentre()); CHECK(a.picker.isVisible() && a.pickBlock == 1 && a.picker.asked().title.contains(a.nameOf(a.chordAt(1))), "a chord in the strip: the list goes on with it");
          a.picker.forAll.onClick(); for (int b = 0; b < 4; ++b) CHECK(a.isLocked(b) && a.strumOf(b) == a.strumOf(1), "USE FOR ALL CHORDS");
          c.press("UNDO"); CHECK(!a.isLocked(0), "UNDO");
          a.strumItem(PnordeComposerPanel::strumItems + 7, 0); for (int b = 0; b < 4; ++b) CHECK(!a.isLocked(b), "PNORDE decides for all");
          CHECK(a.picker.keyPressed(juce::KeyPress(juce::KeyPress::rightKey)), "arrow keys"); a.picker.onDone(); CHECK(!a.picker.isVisible(), "DONE"); }
    }
    {   // a strum you chose stays, the rest is new
        Composer c(guitarSong); auto& w = c.panel(); c.press("3  STRUM"); w.openPicker(0); w.picker.clearFilters();
        int other = -1; for (int row : w.picker.rows) if (const int p = w.picker.all[size_t(row)].pattern; p != w.strumOf(0) && !PnordeStrum::isEditable(p)) other = p;
        w.pickRhythm(other); w.closePicker(); for (int k = 0; k < 5; ++k) { c.press("NEW PERFORMANCE"); CHECK(w.strumOf(0) == other, "yours stays"); }
        {   // a song from before v0.18.0, where MAIN itself was chosen: it stays, too, and its chords show a closed padlock
            Composer o(juce::String(guitarSong) + "\nrhythm0=" + juce::String(other)); auto& x = o.panel(); o.press("3  STRUM"); CHECK(x.result.mainPattern == other && x.isLocked(0), "MAIN of an older song");
            for (int k = 0; k < 5; ++k) { o.press("NEW PERFORMANCE"); CHECK(x.result.mainPattern == other && x.strumOf(0) == other, "MAIN of an older song stays"); }
        }
        // another genre forgets the takes
        CHECK(!w.takes.empty(), "takes"); c.control<juce::ComboBox>("The style")->setSelectedId(PnordeBand::Jazz + 1, juce::sendNotificationSync);
        CHECK((w.takes.empty() && w.taken == PnordeFlow::Trio { -1, -1, -1 }), "another genre, no old takes");
    }
    for (const char* broken : { "takes=1:2:3", "takes=99999:-5:x:1;1:2:3:4;;;:::", "takes=0:0:0:0", "taken0=9999\ntaken1=-7\ntake=99", "take=-3\ntakes=1:1:1:1", "kept=xyz" })
    { Composer c(juce::String(guitarSong) + "\n" + broken); auto& w = c.panel(); c.press("3  STRUM"); CHECK(w.result.valid && PnordeFlow::usable(w.result.mainPattern, w.result.performer, w.meterNow), broken); c.press("NEW PERFORMANCE"); if (w.takeNow > 0) c.press("<"); }
}

// ---- pictures ---------------------------------------------------------------------------------------------
static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    const auto save = [&](Rig& r, const juce::String& name)
    {
        const auto image = r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f);
        const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out);
    };
    for (int theme : { 0, 5, 11 })
    {
        const auto end = "_" + juce::String(theme);
        {
            Composer c(guitarSong, theme); auto& w = c.panel();
            c.hover(c.block(1).getCentre()); pump(420); save(c.r, "arrows_composition" + end);
            c.press("3  STRUM"); c.press("NEW PERFORMANCE"); c.press("NEW PERFORMANCE"); c.click(PnordeComposerPanel::cardLockBox(w.songCardBounds(1)).getCentre()); pump(20); save(c.r, "strum" + end);
            c.click(PnordeComposerPanel::cardStrumBox(w.songCardBounds(2)).getCentre()); pump(20); w.picker.onHeart(w.picker.all[1].pattern); save(c.r, "list" + end);
            w.picker.clearFilters(); save(c.r, "list_all" + end); w.openPicker(1, true); save(c.r, "list_group" + end); w.closePicker();
        }
        {
            Rig r(theme); r.p.setCompositionMemory(guitarSong); r.editor->showBandPanel(); pump(20); r.press("APPLY", "APPLY"); r.editor->dismissContainedPanel(); pump(40);
            showChordLane(r); moveMouse(*r.editor, r.editor->chordCell(1).getCentre()); pump(420); save(r, "arrows_lane" + end);
        }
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
    if (wanted("a")) direction();
    if (wanted("b")) backwards();
    if (wanted("c")) laneArrows();
    if (wanted("d")) composerArrows();
    if (wanted("e")) strums();
    if (failures == 0) std::cout << "PASS: v0.14.0 chords, strums and directions\n";
    else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
