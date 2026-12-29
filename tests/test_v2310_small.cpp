// v0.23.1: chord names follow the notes you move on VOICES, NOTE LENGTH and movable notes in RHYTHM.
//   --only a   THE NAME of a chord after one of its notes moved (PnordeChordArrows::reread)
//   --only b   VOICES: the mouse, UNDO, APPLY
//   --only c   NOTE LENGTH: every style, every setting
//   --only d   MOVED NOTES: nothing gets lost
//   --only e   RHYTHM: the slider and the mouse, memory, old songs
//   --only f   ACCESSIBILITY: the colours, measured for every kind of colour vision; bigger text
//   --only g   ACCESSIBILITY: the window, the preferences, two PNORDEs, everything off again
//   --only h   CC NUMBERS: a new PNORDE starts at 102, every song keeps its own
//   --pictures <folder>
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <set>
namespace Y = PnordeRhythm;
namespace T = PnordeTheory;
using W = PnordeComposerPanel;
using P = PolyrhythmMIDIProcessor;

static juce::MemoryBlock songOf(P& p) { juce::MemoryBlock m; p.writeSong(m); return m; }
static int setOf(const std::vector<int>& n) { int s = 0; for (int x : n) s |= 1 << T::pc(x); return s; }

// ---- a ---------------------------------------------------------------------------------------------------------
static void theName()
{
    using Q = PnordeChordBuilder::Quality;
    const auto symbol = [](const T::Chord& c) { return T::symbol(c); };
    const auto becomes = [&](T::Chord was, std::vector<int> before, std::vector<int> now, T::Chord want, const char* what)
    { bool exact = false; const auto got = PnordeChordArrows::reread(was, before.data(), int(before.size()), now.data(), int(now.size()), &exact); CHECK(got == want && exact, what << ": " << symbol(got) << " instead of " << symbol(want)); };
    const T::Chord C { 0, int(Q::Major), 0, false, -1 }, C7 { 0, int(Q::Dominant7), 0, false, -1 }, Cmaj7 { 0, int(Q::Major7), 0, false, -1 }, Cm { 0, int(Q::Minor), 0, false, -1 }, Csus4 { 0, int(Q::Sus4), 0, false, -1 };
    becomes(C, { 48, 60, 64, 67 }, { 48, 60, 65, 67 }, Csus4, "the third goes up"); becomes(Csus4, { 48, 60, 65, 67 }, { 48, 60, 64, 67 }, C, "and back");
    becomes(C, { 48, 60, 64, 67 }, { 48, 60, 63, 67 }, Cm, "the third goes down"); becomes(C, { 48, 60, 64, 67 }, { 48, 59, 64, 67 }, Cmaj7, "the upper root goes down"); becomes(C, { 48, 60, 64, 67 }, { 48, 58, 64, 67 }, C7, "further");
    becomes(Cmaj7, { 48, 52, 59 }, { 48, 52, 58 }, C7, "a shell without a fifth"); becomes(Cmaj7, { 48, 55, 59, 64 }, { 48, 55, 60, 64 }, C, "the seventh is gone");
    becomes(C, { 48, 52, 55 }, { 48, 52, 57 }, { 9, int(Q::Minor), 0, false, 0 }, "the fifth goes up: Am/C"); becomes(C, { 48, 52, 55, 60 }, { 47, 52, 55, 60 }, { 0, int(Q::Major7), 0, false, 11 }, "a new bass");
    becomes(C, { 48, 52, 55, 60 }, { 48, 52, 60 }, C, "a fifth may be missing"); becomes(C, { 52, 55, 60 }, { 52, 55, 60, 67 }, C, "a note of the chord, twice"); becomes(C, { 52, 55, 60 }, { 52, 55, 59, 60 }, Cmaj7, "an inversion nobody touched stays unwritten");
    // every kind of chord in every key, in several positions, every voice up to five half steps up or down
    int moved = 0, exactly = 0, same = 0; juce::Random dice(3);
    for (int root = 0; root < 12; ++root) for (const auto& kind : T::kinds()) for (int turn = 0; turn < 4; ++turn)
    {
        const auto was = T::chordOf(kind, root); std::vector<int> notes; int at = 40 + dice.nextInt(12);
        for (int n : T::listNotes(T::notesOf(was), turn == 0 ? root : dice.nextInt(12))) { while (T::pc(at) != n) ++at; notes.push_back(at); } if (notes.size() < 2) continue;
        for (size_t v = 0; v < notes.size(); ++v) for (int by = -5; by <= 5; ++by)
        {
            auto now = notes; now[v] += by; std::sort(now.begin(), now.end()); if (by == 0 || std::adjacent_find(now.begin(), now.end()) != now.end()) continue;
            bool exact = false; const auto got = PnordeChordArrows::reread(was, notes.data(), int(notes.size()), now.data(), int(now.size()), &exact); ++moved; exactly += exact; same += got == was;
            CHECK(T::valid(got), "a chord PNORDE can play"); const int own = T::notesOf(got), in = setOf(now);
            if (exact) { CHECK((in & ~own) == 0, symbol(was) << " to " << symbol(got) << ": a note is not in it"); CHECK(((own & ~in) & ~(1 << got.root | 1 << T::pc(got.root + 7))) == 0, symbol(got) << ": it has notes nobody plays"); }
            bool again = false; const auto twice = PnordeChordArrows::reread(got, now.data(), int(now.size()), now.data(), int(now.size()), &again); CHECK(twice == got, "stays the same when nothing moves");
            // back home: at least a name with exactly these notes
            const auto home = PnordeChordArrows::reread(got, now.data(), int(now.size()), notes.data(), int(notes.size()), &again); CHECK(!again || (setOf(notes) & ~T::notesOf(home)) == 0, "home again");
        }
    }
    std::cout << moved << " moves, " << exactly * 100 / std::max(1, moved) << " % have an exact name, " << same * 100 / std::max(1, moved) << " % keep the old one\n"; CHECK(exactly * 100 > moved * 75, "most moves have a name");
}
// ---- b ---------------------------------------------------------------------------------------------------------
static juce::Point<float> dotOf(W& w, int column, int voice) { return w.dotAt(column, voice); }
static void theVoices()
{
    Composer c(pianoPop); auto& w = c.panel(); w.setPage(W::voicesPage); pump(5);
    const auto before = w.nameOf(w.chordAt(0)); const auto others = w.nameOf(w.chordAt(1)) + w.nameOf(w.chordAt(2)) + w.nameOf(w.chordAt(3)); CHECK(before == "C" && w.romanOf(w.chordAt(0)) == "I", before);
    const auto v = w.voices[0]; int third = -1; for (int i = 0; i < v.count; ++i) if (T::pc(v.notes[size_t(i)]) == 4) third = i; CHECK(third >= 0, "it has a third");
    const auto from = dotOf(w, 0, third); const auto mouse = [&](juce::Point<float> at, bool moved) { const auto now = juce::Time::getCurrentTime(); return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 1.0f, juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &w, &w, now, from, now, 1, moved); };
    // while it is dragged
    const auto up = from.translated(0.0f, -w.semitoneH()); w.mouseDown(mouse(from, false)); w.mouseDrag(mouse(from.translated(0.0f, -4.0f), true)); w.mouseDrag(mouse(up, true));
    CHECK(w.nameOf(w.chordAt(0)) == "Csus4" && w.prog.blocks[0].chord == T::Chord(), "the timeline says it while you drag: " << w.nameOf(w.chordAt(0))); w.mouseUp(mouse(up, true)); pump(5);
    CHECK(w.liveBlock < 0 && w.nameOf(w.prog.blocks[0].chord) == "Csus4" && w.romanOf(w.chordAt(0)).startsWith("I"), "dropped: " << w.nameOf(w.chordAt(0)) << " " << w.romanOf(w.chordAt(0))); CHECK(w.message.contains("Csus4 now"), w.message);
    CHECK(w.voices[0].notes[size_t(third)] == v.notes[size_t(third)] + 1, "it sounds like that"); CHECK(w.nameOf(w.chordAt(1)) + w.nameOf(w.chordAt(2)) + w.nameOf(w.chordAt(3)) == others, "the others stay");
    const auto text = w.memory(); { Composer again(text); CHECK(again.panel().nameOf(again.panel().chordAt(0)) == "Csus4", "saved"); }
    c.press("APPLY"); pump(5); if (w.askBox.open()) { w.askBox.choose(0); pump(5); } CHECK(c.r.p.getChordPlayed(0) == (1 | 1 << 5 | 1 << 7), "in the CHORD lane: " << c.r.p.getChordPlayed(0));
    c.press("UNDO"); CHECK(w.nameOf(w.chordAt(0)) == "C", "UNDO"); c.press("REDO"); CHECK(w.nameOf(w.chordAt(0)) == "Csus4", "REDO"); c.press("UNDO");
    // inside the chord: nothing changes; a rope is no change either
    { int top = w.voices[0].count - 1; const int note = w.voices[0].notes[size_t(top)]; int step = 1; while ((T::notesOf(w.chordAt(0)) >> T::pc(note + step) & 1) == 0) ++step; const auto at = dotOf(w, 0, top); c.drag(at, at.translated(0.0f, -w.semitoneH() * float(step))); CHECK(w.voices[0].notes[size_t(w.voices[0].count - 1)] == note + step && w.nameOf(w.chordAt(0)) == "C", "another note of the chord keeps the name: " << w.nameOf(w.chordAt(0))); }
    { const auto a = dotOf(w, 0, 1), b = dotOf(w, 1, 1); c.drag(a, b); CHECK(w.nameOf(w.chordAt(0)) == "C" && w.liveBlock < 0, "a rope"); }
    // wild: hundreds of moves, never a chord PNORDE cannot read again
    juce::Random dice(8); for (int i = 0; i < 160; ++i)
    {
        const int b = dice.nextInt(4), k = dice.nextInt(w.voices[size_t(b)].count); const auto at = dotOf(w, b, k); c.drag(at, at.translated(0.0f, w.semitoneH() * float(dice.nextInt(9) - 4)));
        const auto& block = w.prog.blocks[size_t(b)]; CHECK(T::valid(block.chord), "valid"); if (i % 40 == 39) { Composer again(w.memory()); for (int n = 0; n < 4; ++n) CHECK(again.panel().chordAt(n) == w.chordAt(n) && again.panel().voices[size_t(n)].notes == w.voices[size_t(n)].notes, "opened again"); }
    }
}
// ---- c ---------------------------------------------------------------------------------------------------------
static void noteLength()
{
    for (int style = 0; style < Y::styleCount(); ++style) for (std::uint32_t seed : { 0u, 7u, 99u })
    {
        Y::Options o; o.style = style; o.stepBeats = 1.0 / Y::style(style).stepsPerBeat; o.length = 8 * Y::style(style).stepsPerBeat; o.hits = Y::naturalHits(style); o.ghosts = 60; o.seed = seed; const auto usual = Y::generate(o);
        for (int i = 0; i < usual.length; ++i) CHECK(usual.steps[size_t(i)].sounds == usual.steps[size_t(i)].length, "0 = as before");
        const auto mean = [](const Y::Result& r, bool ghosts) { double sum = 0; int n = 0; for (int i = 0; i < r.length; ++i) if (const auto& h = r.steps[size_t(i)]; h.on && h.ghost == ghosts) { sum += h.sounds; ++n; } return n > 0 ? sum / n : 0.0; };
        double last = 0.0; for (int hold : { -100, -60, -25, 0, 25, 60, 100 })
        {
            o.hold = hold; const auto r = Y::generate(o); const double now = mean(r, false); CHECK(now > last || now > 0.99, Y::style(style).name << ": more is longer, " << hold << ": " << now); last = now;
            for (int i = 0; i < r.length; ++i)
            {
                const auto& a = usual.steps[size_t(i)]; const auto& b = r.steps[size_t(i)]; CHECK(a.on == b.on && a.level == b.level && a.ghost == b.ghost && a.repeat == b.repeat && a.chance == b.chance && a.length == b.length, "only the length changes"); if (!b.on) continue;
                CHECK(b.sounds >= 0.04f && b.sounds <= 1.0f, "in the step"); if (b.ghost) CHECK(b.sounds < std::max(0.46f, a.length + 0.01f) && std::abs(b.sounds - a.length) < std::max(0.13f, a.length * 0.26f), "a ghost note stays small: " << a.length << " to " << b.sounds);
                if (hold > 0 && !b.ghost) CHECK(b.sounds > a.length - 0.06f, "never shorter: " << a.length << " to " << b.sounds); if (hold < 0) CHECK(b.sounds < a.length + 0.03f, "never longer");
            }
            if (hold == 100 && mean(r, true) > 0.0) CHECK(mean(r, true) < now * 0.75, Y::style(style).name << ": ghosts stay ghosts");
        }
        CHECK(last > mean(usual, false) * 1.15 || last > 0.88, Y::style(style).name << ": you can hear it, " << mean(usual, false) << " to " << last);
    }
}
// ---- d ---------------------------------------------------------------------------------------------------------
static void movedNotes()
{
    juce::Random dice(5);
    for (int round = 0; round < 3000; ++round)
    {
        Y::Plan plan; plan.options.style = dice.nextInt(Y::styleCount()); plan.options.seed = std::uint32_t(dice.nextInt(1000)); plan.options.hits = 20 + dice.nextInt(70); plan.options.repeats = 60; plan.options.alive = dice.nextInt(100); plan.options.meter = dice.nextInt(3); plan.speed = Y::speedKeep; std::vector<Y::Lane> from;
        for (int role : { int(Y::roleGate), int(Y::rolePitch), int(Y::roleVelocity), int(Y::roleLength), int(Y::roleOctave), int(Y::roleControl), int(Y::roleRepeat) }) { Y::Lane l; l.row = int(from.size()); l.role = role; l.low = role == Y::rolePitch ? -120 : 0; l.high = 100; l.selected = role == Y::roleGate || dice.nextInt(3) > 0; l.length = role == Y::roleGate ? 8 + dice.nextInt(60) : dice.nextBool() ? from[0].length : 3 + dice.nextInt(20); l.division = role != Y::roleGate && dice.nextInt(5) == 0 ? 2 : 1; l.stepBeats = Y::stepBeatsOf(l.division, 0); for (int i = 0; i < 128; ++i) l.values[size_t(i)] = dice.nextInt(100); from.push_back(l); }
        auto a = Y::arrange(plan, from); const auto r = a.rhythm; const auto lanes = a.lanes; Y::Moves moves; for (int k = dice.nextInt(12); k > 0; --k) moves.push_back({ dice.nextInt(r.length + 3), dice.nextInt(r.length + 3) });
        std::set<int> all; for (int i = 0; i < r.length; ++i) all.insert(Y::sourceOf(moves, r.length, i)); CHECK(int(all.size()) == r.length && *all.begin() == 0 && *all.rbegin() == r.length - 1, "every note is somewhere, none twice");
        Y::moveNotes(a.rhythm, a.lanes, moves); int hits = 0; bool any = false; for (int i = 0; i < r.length; ++i) { hits += a.rhythm.steps[size_t(i)].on; any = any || Y::sourceOf(moves, r.length, i) != i; } CHECK(hits == r.hits, "as many notes as before");
        for (size_t n = 0; n < lanes.size(); ++n)
        {
            const auto& was = lanes[n]; const auto& is = a.lanes[n]; if (!any || !was.selected || was.role == Y::roleControl) { CHECK(is.values == was.values && is.gates == was.gates && is.length == was.length && is.division == was.division, "left alone"); continue; }
            if (was.role == Y::roleRepeat && was.stepBeats != lanes[0].stepBeats) continue; CHECK(is.length == r.length && is.stepBeats == lanes[0].stepBeats, "as long as SEQ");
            for (int i = 0; i < r.length; ++i) { const int s = Y::sourceOf(moves, r.length, i); const int k = int(std::floor(s * r.stepBeats / was.stepBeats + 1.0e-6)) % was.length; CHECK(is.values[size_t(i)] == was.values[size_t(k)], "its own value goes along"); if (n == 0) CHECK(is.gates[size_t(i)] == was.gates[size_t(s)] && is.chance[size_t(i)] == was.chance[size_t(s)], "on or off, and the chance"); }
        }
        CHECK(a.rhythm.syncopation >= 0.0f && a.rhythm.syncopation <= 100.0f, "measured"); if (!any) CHECK(a.rhythm.syncopation == r.syncopation, "nothing moved");
    }
}
// ---- e ---------------------------------------------------------------------------------------------------------
static void theRhythm()
{
    Rig r; auto& p = r.p; for (int row : { 0, 1, 2 }) p.setLaneLength(row, 16); const auto song = songOf(p); r.editor->showRhythmPanel(0); pump(5); auto& w = *dynamic_cast<PnordeRhythmPanel*>(r.panelWith("REROLL"));
    const auto bounds = [&w](int i) { return w.stepBounds(i).getCentre(); }; const auto drag = [&](int a, int b) { r.drag(bounds(a), bounds(b), "REROLL"); }; const auto gate = [&p](int i) { return p.getLaneValue(3, i % p.getLaneLength(3)); };
    CHECK(w.hold.isVisible() && !w.noteLength.isVisible() && songOf(p) == song, "there, and nothing is written"); for (auto* a : w.getChildren()) for (auto* b : w.getChildren()) if (a != b && a->isVisible() && b->isVisible() && a == &w.hold) CHECK(!a->getBounds().intersects(b->getBounds()), "NOTE LENGTH lies on " << b->getBounds().toString());
    w.setAdvanced(true); for (auto* b : w.getChildren()) if (b != &w.hold && b->isVisible()) CHECK(!w.hold.getBounds().intersects(b->getBounds()), "ADVANCED: NOTE LENGTH lies on " << b->getBounds().toString()); w.setAdvanced(false);
    CHECK(!w.memory().contains("hold=") && !w.memory().contains("moves="), "nothing new in the memory of a rhythm that does not use it");
    // the slider
    w.fitBox.setSelectedId(PnordeBand::Funk + 1, juce::sendNotificationSync); w.write(); const auto plain = w.heard(); for (auto& l : w.lanes) if (l.lane.row == 3) l.ticked = false; w.hold.setValue(60, juce::sendNotificationSync); bool ticked = false; for (auto& l : w.lanes) ticked = ticked || (l.lane.row == 3 && l.ticked); CHECK(ticked, "it switches GATE LENGTH on"); w.write();
    CHECK(p.getLaneLength(3) == p.getLaneLength(0), "one length for every note"); int longer = 0, notes = 0; for (int i = 0; i < 16; ++i) if (w.result.steps[size_t(i)].on) { ++notes; const auto& h = w.result.steps[size_t(i)]; CHECK(std::abs(gate(i) - 100.0f * h.sounds) < 1.1f, "written"); longer += h.sounds > h.length + 0.02f; } CHECK(longer * 3 > notes * 2, longer << " of " << notes << " longer");
    CHECK(w.memory().contains("hold=60"), "remembered"); const auto text = w.memory(); w.hold.setValue(0, juce::sendNotificationSync); CHECK(w.heard() == plain, "the middle = the style"); w.restore(text); CHECK(w.value(w.hold) == 60, "opened again"); w.fitBox.setSelectedId(PnordeBand::Reggae + 1, juce::sendNotificationSync); CHECK(w.value(w.hold) == 60, "another genre keeps your wish"); w.reset.onClick(); CHECK(w.value(w.hold) == 0, "RESET");
    // the mouse
    int a = -1, b = -1, on2 = -1; const auto find = [&] { a = b = on2 = -1; for (int i = 1; i < 16; ++i) if (w.result.steps[size_t(i)].on) { if (a < 0) a = i; else if (on2 < 0) on2 = i; } else if (b < 0) b = i; }; for (auto& l : w.lanes) if (l.lane.row == 1) l.ticked = true; w.changed(); w.write(); find(); CHECK(a >= 0 && b >= 0 && on2 >= 0, "two notes and a rest");
    const auto steps = w.result.steps; const auto pitch = p.getLaneValue(1, a), loud = p.getLaneValue(2, a), other = p.getLaneValue(1, on2); const auto still = w.heard(); drag(a, b); w.write();
    CHECK(p.getStepEnabled(b) && !p.getStepEnabled(a) && p.getLaneValue(1, b) == pitch && p.getLaneValue(2, b) == loud, "the note is there now, with its pitch and loudness"); CHECK(w.result.steps[size_t(b)].level == steps[size_t(a)].level && w.options.pins == decltype(w.options.pins) {}, "a drag is no click"); CHECK(w.result.hits == int(std::count_if(steps.begin(), steps.begin() + w.result.length, [](const auto& h) { return h.on; })), "as many");
    const auto moved = w.memory(), now = juce::String(w.heard()); CHECK(moved.contains("moves=16:" + juce::String(a) + "-" + juce::String(b)), moved); w.restore(moved); CHECK(juce::String(w.heard()) == now, "opened again"); drag(b, a); CHECK(w.moves.empty() && w.heard() == still, "dragged back: as it was");
    drag(a, on2); w.write(); CHECK(p.getLaneValue(1, a) == other && p.getLaneValue(1, on2) == pitch && p.getStepEnabled(a) && p.getStepEnabled(on2), "two notes change places"); drag(b, a); CHECK(w.moves.size() == 1, "an empty step cannot be dragged");
    r.drag(bounds(a), { bounds(a).x, 60.0f }, "REROLL"); CHECK(w.moves.size() == 1 && w.grabbed < 0, "let go outside: nothing");
    { const auto at = bounds(b); r.click(at.x, at.y, false, "REROLL"); CHECK(w.result.steps[size_t(b)].on, "a click still switches a step on"); r.click(at.x, at.y, false, "REROLL"); const auto x = bounds(on2); r.click(x.x, x.y, false, "REROLL"); CHECK(!w.result.steps[size_t(on2)].on, "and off, also where a moved note stands"); r.click(x.x, x.y, false, "REROLL"); CHECK(w.result.steps[size_t(on2)].on, "free again"); r.click(x.x, x.y, true, "REROLL"); CHECK(w.moves.empty() && w.heard() == still, "a right-click puts everything back"); }
    drag(a, b); w.hold.setValue(40, juce::sendNotificationSync); CHECK(!w.result.steps[size_t(a)].on && w.result.steps[size_t(b)].on, "sliders keep it"); w.accents.setValue(90, juce::sendNotificationSync); CHECK(w.result.steps[size_t(b)].on, "sliders keep it"); w.reroll.onClick(); CHECK(w.moves.empty(), "REROLL: a new rhythm"); find(); drag(a, b); w.reset.onClick(); CHECK(w.moves.empty() && w.value(w.hold) == 0, "RESET");
    // everything back with one UNDO
    w.hold.setValue(70, juce::sendNotificationSync); find(); drag(a, b); w.write(); r.editor->dismissContainedPanel(); pump(5); CHECK(songOf(p) != song, "written"); r.editor->undoEdit(); for (int row = 0; row < 4; ++row) { P q; q.setStateInformation(song.getData(), int(song.getSize())); CHECK(p.getLaneLength(row) == q.getLaneLength(row) && p.getLaneValue(3, 1) == q.getLaneValue(3, 1) && p.getStepEnabled(b) == q.getStepEnabled(b), "UNDO"); }
    // garbage in the memory
    { Rig one; one.editor->showRhythmPanel(0); pump(2); auto& v = *dynamic_cast<PnordeRhythmPanel*>(one.panelWith("REROLL")); v.restore("v=1\nstyle=6\nseed=9\nrows=0,2,3\nhold=99999\nmoves=16:3-4,-1-5,200-2,7,x-y,5-5,6-9"); CHECK(v.value(v.hold) == 100 && v.moves == Y::Moves({ { 3, 4 }, { 6, 9 } }), "only what makes sense: " << v.moves.size()); v.restore("v=1\nstyle=6\nseed=9\nrows=0,2,3"); CHECK(v.value(v.hold) == 0 && v.moves.empty(), "an older rhythm"); }
}
// ---- f ---------------------------------------------------------------------------------------------------------
namespace A = PnordeAccess;
// How different two colours look to somebody without the red, green or blue receptors (matrices of Machado, Oliveira, Fernandes 2009).
static double apart(juce::Colour a, juce::Colour b)
{
    static const double see[4][9] { { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, { 0.152286, 1.052583, -0.204868, 0.114503, 0.786281, 0.099216, -0.003882, -0.048116, 1.051998 },
        { 0.367322, 0.860646, -0.227968, 0.280085, 0.672501, 0.047413, -0.011820, 0.042940, 0.968881 }, { 1.255528, -0.076749, -0.178779, -0.078411, 0.930809, 0.147602, 0.004733, 0.691367, 0.303900 } };
    double least = 9.0;
    for (const auto& m : see)
    {
        const auto seen = [&m](juce::Colour c)
        {
            const double v[3] { PnordeChordColour::toLinear(c.getFloatRed()), PnordeChordColour::toLinear(c.getFloatGreen()), PnordeChordColour::toLinear(c.getFloatBlue()) }; double o[3];
            for (int i = 0; i < 3; ++i) o[i] = PnordeChordColour::fromLinear(juce::jlimit(0.0, 1.0, m[i * 3] * v[0] + m[i * 3 + 1] * v[1] + m[i * 3 + 2] * v[2]));
            return PnordeChordColour::lchOf(juce::Colour::fromFloatRGBA(float(o[0]), float(o[1]), float(o[2]), 1.0f));
        };
        const auto x = seen(a), y = seen(b); const double k = 3.14159265358979 / 180.0, dl = x.light - y.light, da = x.colour * std::cos(x.hue * k) - y.colour * std::cos(y.hue * k), db = x.colour * std::sin(x.hue * k) - y.colour * std::sin(y.hue * k);
        least = std::min(least, std::sqrt(dl * dl + da * da + db * db));
    }
    return least;
}
static std::vector<juce::Colour> signsOf(const ThemeDefinition& t) { return { t.coral, t.blue, t.sage, t.lavender, t.amber, t.teal, t.pink, t.cyan }; }
static juce::Rectangle<int> inked(const juce::String& text, juce::Rectangle<int> box, float size, bool fitted, int lines = 1)
{
    juce::Image image(juce::Image::ARGB, 400, 120, true, juce::SoftwareImageType()); { juce::Graphics g(image); g.setColour(juce::Colours::white); g.setFont(PnordeFonts::ui(size, true)); if (fitted) PnordeText::fitted(g, text, box, juce::Justification::centred, lines); else PnordeText::draw(g, text, box, juce::Justification::centredLeft); }
    int x0 = 999, y0 = 999, x1 = -1, y1 = -1; const juce::Image::BitmapData look(image, juce::Image::BitmapData::readOnly); for (int y = 0; y < 120; ++y) for (int x = 0; x < 400; ++x) if (look.getPixelColour(x, y).getAlpha() > 90) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    return x1 < 0 ? juce::Rectangle<int>() : juce::Rectangle<int>(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}
static void theColours()
{
    const auto t0 = juce::Time::getMillisecondCounter(); const auto clock = [t0](const char* what) { std::cout << what << " after " << (juce::Time::getMillisecondCounter() - t0) << " ms\n"; };
    PnordeFonts::Lifetime fonts; const auto off = A::Wishes {}; A::set(off);
    const auto same = [](const ThemeDefinition& a, const ThemeDefinition& b) { return signsOf(a) == signsOf(b) && a.paper == b.paper && a.cream == b.cream && a.middle == b.middle && a.ink == b.ink && a.name == b.name; };
    std::vector<std::array<juce::Colour, 21>> lanesBefore; for (int i = 0; i < themeCount; ++i) { CHECK(same(themes[i], themeTable[i]), "off = the theme from the table"); lanesBefore.push_back(pnordeNormalLaneColours(themes[i])); }
    double usual = 9.0; for (int i = 0; i < themeCount; ++i) { const auto c = signsOf(themes[i]); for (size_t a = 0; a < 8; ++a) for (size_t b = 0; b < a; ++b) usual = std::min(usual, apart(c[a], c[b])); }
    for (bool dark : { false, true })
    {
        double letters = 9.0, safe = 9.0; for (int a = 0; a < 8; ++a) for (int b = 0; b < a; ++b) { safe = std::min(safe, apart(A::safe(a, dark), A::safe(b, dark))); if (a < 7) letters = std::min(letters, apart(A::letterColour(a, dark), A::letterColour(b, dark))); }
        std::cout << (dark ? "dark" : "light") << " paper: the two closest of the eight colours are " << safe << " apart (themes: " << usual << "), of the letters " << letters << "\n"; CHECK(safe > 0.08 && safe > usual, "they stay apart"); CHECK(letters > 0.08, "the letters, too");
    }
    clock("eight colours"); CHECK(A::nameColour("F#", true) == A::letterColour(38, true) && A::nameColour("Bb", true) == A::letterColour(41, true) && A::nameColour("C", false) == A::letterColour(35, false) && A::letterColour(0, false) == A::letterColour(35, false), "a name and its place on the staff");
    for (bool safe : { false, true }) for (bool strong : { false, true })
    {
        auto w = off; w.safeColours = safe; w.contrast = strong; A::set(w);
        for (int i = 0; i < themeCount; ++i)
        {
            const auto& t = themes[i]; const auto& was = themeTable[i]; const bool dark = was.paper.getPerceivedBrightness() < 0.5f; CHECK((t.paper.getPerceivedBrightness() < 0.5f) == dark && t.name == was.name, "a dark theme stays dark");
            const float ink = PnordeStyle::contrast(t.ink, t.paper); CHECK(ink >= PnordeStyle::contrast(was.ink, was.paper) - 0.01f && (!strong || ink > 14.0f), t.name << ": ink " << ink);
            for (auto c : signsOf(t)) CHECK(PnordeStyle::contrast(c, t.paper) >= (strong ? 4.45f : safe ? 2.4f : 0.0f), t.name << ": a colour on the paper, " << PnordeStyle::contrast(c, t.paper));
            const auto lanesNow = pnordeNormalLaneColours(t); if (safe) for (size_t k = 1; k < 21; ++k) CHECK(apart(lanesNow[k], lanesNow[k - 1]) > 0.05, t.name << ": lanes beside each other, " << apart(lanesNow[k], lanesNow[k - 1]));
            for (auto c : lanesNow) CHECK(PnordeStyle::contrast(PnordeStyle::readableOn(c, t.ink), PnordeStyle::solidOn(c)) >= (strong ? 4.6f : 4.4f), "words on a lane");
        }
    }
    A::set(off); for (int i = 0; i < themeCount; ++i) CHECK(same(themes[i], themeTable[i]) && pnordeNormalLaneColours(themes[i]) == lanesBefore[size_t(i)], "off again: as before");
    clock("themes");
    // bigger text: bigger where there is room, never outside its place, never cut
    int grew = 0, count = 0; juce::Random dice(4); const juce::StringArray texts { "VOLUME", "SEQ", "Csus4", "GATE LENGTH", "A longer line of small words", "Two lines of words in one box, they may break", "1", "maj7" };
    for (int round = 0; round < 500; ++round)
    {
        const auto text = texts[dice.nextInt(texts.size())]; const float size = 8.0f + float(dice.nextInt(10)); const bool fitted = dice.nextBool(); const int lines = fitted ? 1 + dice.nextInt(3) : 1; const juce::Rectangle<int> box(20, 20, 20 + dice.nextInt(300), int(size) + dice.nextInt(40));
        const auto a = inked(text, box, size, fitted, lines); A::set([&] { auto w = off; w.bigText = true; return w; }()); const auto b = inked(text, box, size, fitted, lines); A::set(off); if (a.isEmpty()) continue; ++count; grew += b.getHeight() > a.getHeight() || b.getWidth() > a.getWidth();
        CHECK(b.getX() >= box.getX() - 1 && b.getRight() <= box.getRight() + 1, text << " " << size << " in " << box.toString() << ": " << b.toString()); CHECK(b.getY() >= std::min(a.getY(), box.getY()) - 2 && b.getBottom() <= std::max(a.getBottom(), box.getBottom()) + 2, text << " " << size << " in " << box.toString() << ": " << a.toString() << " to " << b.toString());
        CHECK(b.getHeight() >= a.getHeight() - 1 || lines > 1, text << " " << size << " in " << box.toString() << ": smaller"); CHECK(inked(text, box, size, fitted, lines) == a, "off again");
    }
    // what 400 new texts cost, usual and bigger: a window has about this many, and each is worked out only once
    clock("bigger text"); double cost[2] {}; for (int big = 0; big < 2; ++big)
    {
        A::Wishes w; w.bigText = big == 1; A::set(w); juce::Image image(juce::Image::ARGB, 400, 120, true, juce::SoftwareImageType()); juce::Graphics g(image); g.setFont(PnordeFonts::ui(11.0f, true)); const auto start = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 400; ++i) PnordeText::fitted(g, "TEXT " + juce::String(i * 7 + big), { 5, 5, 60 + i % 90, 30 }, juce::Justification::centred, 2); cost[big] = juce::Time::getMillisecondCounterHiRes() - start;
    }
    A::set(off); std::cout << "400 new texts: " << cost[0] << " ms, bigger " << cost[1] << " ms\n"; CHECK(cost[1] < 1500.0, "bigger text is quick enough");
    std::cout << grew * 100 / std::max(1, count) << " % of the texts grew\n"; CHECK(grew * 2 > count, "most texts grow");
}
// ---- g ---------------------------------------------------------------------------------------------------------
static bool alike(const juce::Image& a, const juce::Image& b, bool tell = false)
{
    const juce::Image::BitmapData p(a, juce::Image::BitmapData::readOnly), q(b, juce::Image::BitmapData::readOnly); int n = 0; juce::Rectangle<int> where; if (a.getBounds() != b.getBounds()) return false;
    for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) if (p.getPixelColour(x, y) != q.getPixelColour(x, y)) { const juce::Rectangle<int> dot(x, y, 1, 1); where = n++ == 0 ? dot : where.getUnion(dot); }
    if (tell && n > 0) std::cout << n << " dots differ in " << where.toString() << "\n"; return n == 0;
}
static void theWindow()
{
    A::set({}); Rig r(5); auto& p = r.p; p.setChordLaneShown(true); pump(900); const auto song = songOf(p); const auto look = [&r] { pump(10); return r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 0.6f); }; const auto before = look(); CHECK(alike(before, look()), "a quiet window looks the same twice");
    Rig other(0); pump(5); r.editor->showAccessPanel(); pump(5); auto* w = dynamic_cast<PnordeAccessPanel*>(r.panelWith("ALL OFF")); CHECK(w != nullptr, "the window opens"); if (w == nullptr) return;
    for (auto* a : w->getChildren()) { CHECK(w->getLocalBounds().contains(a->getBounds()), "inside"); for (auto* b : w->getChildren()) if (a != b) CHECK(!a->getBounds().intersects(b->getBounds()), "nothing lies on something else"); }
    for (size_t i = 0; i < A::keys.size(); ++i)
    {
        w->cards[i]->onClick(); pump(90); CHECK(A::now().*A::keys[i].wish && w->cards[i]->getToggleState(), "on"); r.editor->presetPreferences->reload(); CHECK(r.editor->presetPreferences->getBoolValue(A::keys[i].name, false), "remembered on this computer");
        for (int wait = 0; wait < 30 && other.editor->accessSeen != A::revision(); ++wait) pump(100);      // a hidden window looks four times a second
        CHECK(other.editor->accessSeen == A::revision(), "another PNORDE sees it"); CHECK(songOf(p) == song, "never part of the song"); { Rig third; CHECK(A::now().*A::keys[i].wish, "a new PNORDE has it, too"); }
        w->cards[i]->onClick(); CHECK(A::now() == A::Wishes {}, "and off");
    }
    for (auto& c : w->cards) c->onClick(); CHECK(themes[5].ink == juce::Colours::white, "everything on"); CHECK(!r.editor->animationsOn() && !r.editor->glowOn() && p.getAnimationsEnabled() == P().getAnimationsEnabled(), "CALM only changes the window"); CHECK(!alike(before, look()), "you can see it");
    w->none.onClick(); CHECK(A::now() == A::Wishes {}, "ALL OFF"); r.editor->dismissContainedPanel(); pump(900); { const auto after = look(); if (!alike(before, after)) for (const auto& it : { std::pair<const char*, juce::Image>("before", before), std::pair<const char*, juce::Image>("after", after) }) { const auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("pnorde_" + juce::String(it.first) + ".png"); f.deleteFile(); juce::FileOutputStream o(f); juce::PNGImageFormat().writeImageToStream(it.second, o); } CHECK(alike(before, after, true), "everything as it was"); } CHECK(songOf(p) == song, "the song never changed");
    // the letters on the pages of COMPOSITION, and every page can be drawn with everything on
    { Composer c(pianoPop); auto& m = c.panel(); const auto job = m.noteColour(m.chordAt(0), 64); CHECK(job == m.partColour(1), "off: the job of the note"); A::Wishes on; on.letters = true; A::set(on); CHECK(m.noteColour(m.chordAt(0), 64) == A::nameColour("E", m.palette.paper.getPerceivedBrightness() < 0.5f), "on: its letter"); on = { true, true, true, true, true }; A::set(on); for (bool sheet : { false, true }) { PnordeSheetMusic::on() = sheet; for (int page = 0; page < 6; ++page) { m.setPage(page); pump(2); m.createComponentSnapshot(m.getLocalBounds()); } } PnordeSheetMusic::on() = false; A::set({}); }
}
// ---- h ---------------------------------------------------------------------------------------------------------
static void theNumbers()
{
    const auto macro = int(PnordeLane::Type::ccMacro); const auto numbers = [](P& p) { std::vector<int> n; for (int i = 0; i < 8; ++i) n.push_back(p.getCustomCCNumber(i)); return n; };
    const std::vector<int> fresh { 102, 103, 104, 105, 106, 107, 108, 109 }, old { 20, 21, 22, 23, 24, 25, 26, 27 };
    P a; CHECK(numbers(a) == fresh, "a new PNORDE"); for (int i = 0; i < 8; ++i) CHECK(a.addOptionalLane(macro) == 7 + i, "eight lanes"); CHECK(numbers(a) == fresh, "the lanes, too");
    { const auto song = songOf(a); P b; b.setStateInformation(song.getData(), int(song.getSize())); CHECK(numbers(b) == fresh, "saved and opened"); }
    // an older song: its numbers stay, also for the lanes that are added to it later, and in all four quick programs
    for (int lanes = 0; lanes <= 8; ++lanes)
    {
        P was; for (int i = 0; i < 8; ++i) was.setCustomCCNumber(i, 20 + i); for (int i = 0; i < lanes; ++i) was.addOptionalLane(macro); const auto song = songOf(was);
        P now; now.setStateInformation(song.getData(), int(song.getSize())); CHECK(numbers(now) == old && now.getCustomCCCount() == lanes, "an older song"); if (lanes < 8) { now.addOptionalLane(macro); CHECK(now.getCustomCCNumber(lanes) == 20 + lanes, "a lane added to it goes on counting"); }
        const auto again = songOf(now); P then; then.setStateInformation(again.getData(), int(again.getSize())); CHECK(numbers(then) == old, "saved once more");
        // from before the numbers were saved
        if (const auto xml = juce::AudioProcessor::getXmlFromBinary(song.getData(), int(song.getSize()))) { for (int i = 0; i < 14; ++i) xml->removeAttribute("NovaCustomCC" + juce::String(i)); juce::MemoryBlock bare; juce::AudioProcessor::copyXmlToBinary(*xml, bare); P very; very.setStateInformation(bare.getData(), int(bare.getSize())); CHECK(numbers(very) == old, "a very old song"); P other; for (int i = 0; i < 8; ++i) other.setCustomCCNumber(i, 85); other.setStateInformation(bare.getData(), int(bare.getSize())); CHECK(numbers(other) == old, "and nothing is left of the song before"); } else CHECK(false, "readable");
    }
    // own numbers, all of them
    for (int n : PnordeSafeCC::numbers) { P p; p.addOptionalLane(macro); p.setCustomCCNumber(0, n); const auto song = songOf(p); P q; q.setStateInformation(song.getData(), int(song.getSize())); CHECK(q.getCustomCCNumber(0) == n, "CC " << n); }
    std::set<int> all(std::begin(PnordeSafeCC::numbers), std::end(PnordeSafeCC::numbers)); CHECK(all.size() == 39 && std::size(PnordeSafeCC::numbers) == 39 && all.count(20) && all.count(31) && all.count(102) && all.count(119) && all.count(3), "no number got lost");
    // the menu, and what the lane really plays
    { Rig r; const int row = r.p.addOptionalLane(macro); r.editor->syncCCVisibility(); auto& list = r.editor->ccSelect[size_t(row - 7)]; CHECK(list.getNumItems() == 39 && list.getItemText(0) == "CC 102", list.getNumItems() << " " << list.getItemText(0)); list.setSelectedId(21, juce::sendNotificationSync); CHECK(r.p.getCustomCCNumber(row - 7) == 20, "20 can still be chosen"); r.editor->undoEdit(); CHECK(r.p.getCustomCCNumber(row - 7) == 102, "UNDO"); }
    { FakePlayHead head; P p; p.setPlayHead(&head); p.prepareToPlay(48000.0, 480); for (int i = 0; i < 2; ++i) p.addOptionalLane(macro); for (int i = 0; i < 128; ++i) { p.setLaneValue(7, i, i * 7 % 100); p.setLaneValue(8, i, i * 13 % 100); } std::set<int> heard; juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; head.info.setBpm(120.0); head.info.setIsPlaying(true); double beat = 0.0; for (int i = 0; i < 300; ++i) { head.info.setPpqPosition(beat); midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) if (m.getMessage().isController()) heard.insert(m.getMessage().getControllerNumber()); beat += 0.02; } CHECK(heard.count(102) && heard.count(103) && !heard.count(20) && !heard.count(21), "it plays on 102 and 103"); }
}
static void save(juce::Component& c, const juce::File& folder, const juce::String& name) { const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 1.0f); const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out); }
static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    for (int theme : { 0, 5, 3 }) for (int all : { 0, 1, 2 })
    {
        A::set({}); Rig r(theme); r.p.setChordLaneShown(true); r.editor->showAccessPanel(); pump(5); auto& w = *dynamic_cast<PnordeAccessPanel*>(r.panelWith("ALL OFF")); const auto end = "_" + juce::String(theme) + "_" + juce::String(all);
        A::Wishes on; if (all == 1) on = { true, true, false, false, false }; if (all == 2) on = { true, true, true, true, true }; r.editor->setAccess(on); w.refresh(); save(w, folder, "access" + end); r.editor->dismissContainedPanel(); pump(5); save(*r.editor, folder, "main" + end);
        if (theme == 3) continue;
        Composer c(pianoPop, theme); A::set(on); auto& m = c.panel(); PnordeSheetMusic::on() = true; for (int page : { 1, 2, 4 }) { m.setPage(page); pump(5); save(m, folder, "page" + juce::String(page) + end); } PnordeSheetMusic::on() = false;
    }
    A::set({});
    for (int theme : { 0, 5 })
    {
        { Rig r(theme); for (int row : { 0, 1, 2 }) r.p.setLaneLength(row, 16); r.editor->showRhythmPanel(0); pump(5); auto& w = *dynamic_cast<PnordeRhythmPanel*>(r.panelWith("REROLL")); w.fitBox.setSelectedId(PnordeBand::Funk + 1, juce::sendNotificationSync); const auto end = "_" + juce::String(theme); save(w, folder, "length_0" + end); w.hold.setValue(70, juce::sendNotificationSync); save(w, folder, "length_long" + end); w.hold.setValue(-70, juce::sendNotificationSync); save(w, folder, "length_short" + end); w.setAdvanced(true); save(w, folder, "length_adv" + end); }
        { Composer c(pianoPop, theme); auto& w = c.panel(); w.setMoreTools(0); w.setPage(W::voicesPage); pump(5); for (int i = 0; i < w.voices[0].count; ++i) if (T::pc(w.voices[0].notes[size_t(i)]) == 4) { const auto at = dotOf(w, 0, i); c.drag(at, at.translated(0.0f, -w.semitoneH())); break; } save(w, folder, "voices_" + juce::String(theme)); }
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
    const auto wanted = [&](const char* group) { return only.isEmpty() || only == group; };
    if (wanted("a")) theName();
    if (wanted("b")) theVoices();
    if (wanted("c")) noteLength();
    if (wanted("d")) movedNotes();
    if (wanted("e")) theRhythm();
    if (wanted("f")) theColours();
    if (wanted("g")) theWindow();
    if (wanted("h")) theNumbers();
    if (failures == 0) std::cout << "PASS: v0.23.1\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
