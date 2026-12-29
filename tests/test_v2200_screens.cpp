// ============================================================================
// test_v2200_screens.cpp - v0.22.0: shapes for lanes, the new styles, and how the RATCHET lane looks
// ============================================================================
//   a SHAPES     every shape at every speed, meter and swing stays inside 0..1, repeats, and does what its name says
//   b THE PAGE   the little wave under WRITE TO: pick, set, save, BACK, CANCEL, UNDO; nothing changes when nobody asks
//   c STYLES     the five new ones roll where they like to, and move the controllers
//   d RATCHET    its name, its words, its hits in the cells, its choices; an old NOTE REPEAT stays one
//   --pictures <folder>   draws the windows
// ============================================================================
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <set>
namespace L = PnordeLaneShape;
namespace Y = PnordeRhythm;
using P = PolyrhythmMIDIProcessor;

static void shapes()
{
    int tried = 0;
    for (int kind = 1; kind < L::kindCount; ++kind) for (int speed = 0; speed < L::speedCount; ++speed) for (double bar : { 2.0, 3.0, 3.5, 4.0, 5.0, 6.0 }) for (int swing : { 50, 58, 75 }) for (int start : { 0, 25, 99 })
    {
        const L::Wish w { kind, speed, 75, start };
        const double round = L::roundBeats(speed, bar); std::set<int> seen;
        for (int i = 0; i < 48; ++i)
        {
            const double a = PnordeSwing::boundaryAt(i, 0.0, 0.25, swing), b = PnordeSwing::boundaryAt(i + 1, 0.0, 0.25, swing), v = L::valueAt(w, a, b, bar, swing, 0u); ++tried; seen.insert(int(v * 50));
            CHECK(std::isfinite(v) && v >= -1.0e-9 && v <= 1.0 + 1.0e-9, L::kindName(kind) << " " << L::speedName(speed) << " step " << i << ": " << v);
            if (kind != L::random && kind != L::wobble && kind != L::kickSnare) CHECK(std::abs(v - L::valueAt(w, a + round * 4, b + round * 4, bar, swing, 0u)) < 1.0e-3, L::kindName(kind) << " does not repeat");
        }
        if (L::fits(w, 0.25, bar) && round <= 6.0 && start == 0) CHECK(seen.size() >= 2, L::kindName(kind) << " " << L::speedName(speed) << " never moves");
    }
    const auto at = [](int kind, int speed, double beat, int swing = 50) { return L::valueAt({ kind, speed, 100, 0 }, beat, beat + 0.25, 4.0, swing, 0u); };
    CHECK(at(L::sine, L::oneBar, 0.0) < 0.01 && at(L::sine, L::oneBar, 2.0) > 0.99, "sine"); CHECK(at(L::sawUp, L::oneBar, 0.0) < 0.01 && at(L::sawUp, L::oneBar, 3.75) > 0.99, "saw up"); CHECK(at(L::sawDown, L::oneBar, 0.0) > 0.99 && at(L::sawDown, L::oneBar, 3.75) < 0.01, "saw down");
    for (int i = 0; i < 16; ++i) { CHECK(at(L::square, L::quarter, i * 0.25) == (i % 4 < 2 ? 1.0 : 0.0), "square, step " << i); CHECK(std::abs(at(L::stairs, L::oneBar, i * 0.25) - (i / 4) / 3.0) < 1.0e-9, "stairs, step " << i); CHECK((at(L::pump, L::quarter, i * 0.25) < 0.01) == (i % 4 == 0), "pump, step " << i); }
    for (int i : { 0, 4, 10, 12 }) CHECK(at(L::kickSnare, L::oneBar, i * 0.25) > 0.75, "a hit on step " << i << ": " << at(L::kickSnare, L::oneBar, i * 0.25)); for (int i : { 2, 3, 6, 15 }) CHECK(at(L::kickSnare, L::oneBar, i * 0.25) < 0.5, "fading on step " << i);
    const double soft = PnordeSwing::boundaryAt(7, 0.0, 0.25, 66); CHECK(std::abs(L::valueAt({ L::kickSnare, L::oneBar, 100, 0 }, soft, soft + 0.1, 4.0, 66, 0u) - 0.42) < 0.02, "the soft note comes exactly when a swung step plays");
    CHECK(L::kindCount == 11 && L::speedCount == 10 && L::random == 7 && L::fourBars == 9, "saved by number"); CHECK(L::clean({ 99, -4, 900, -3 }) == (L::Wish { 0, 0, 100, 0 }), "strange numbers");
    // every kind of lane takes every shape and stays inside its own range
    for (int role = Y::roleGate; role <= Y::roleRepeat; ++role) for (int kind = 1; kind < L::kindCount; ++kind) for (int depth : { 0, 40, 75, 100 }) for (int amount : { 0, 50, 100 })
    {
        Y::Plan plan; plan.options.style = 11; plan.options.seed = 5u * unsigned(depth); plan.swing = 60; plan.amount = amount;
        Y::Lane seq; Y::Lane lane; lane.row = 7; lane.role = role; lane.low = role == Y::rolePitch ? -120 : role == Y::roleOctave ? -4 : role == Y::roleVelocity || role == Y::roleLength ? 1 : 0; lane.high = role == Y::rolePitch ? 120 : role == Y::roleOctave ? 4 : role == Y::rolePan ? 127 : role == Y::roleRepeat ? 16 : 100;
        lane.length = 32; lane.values.fill(juce::jlimit(lane.low, lane.high, 3)); seq.chance.fill(100); lane.chance.fill(100); lane.move = { kind, L::usual(kind).speed, depth, 0 }; if (role == Y::roleGate) continue;
        const auto out = Y::arrange(plan, { seq, lane }).lanes[1]; int low = 9999, high = -9999; for (int i = 0; i < out.length; ++i) { const int v = out.values[size_t(i)]; low = juce::jmin(low, v); high = juce::jmax(high, v); CHECK(v >= lane.low && v <= lane.high && !(role == Y::roleRepeat && v == 1 && amount == 100), "role " << role << " value " << v); }
        if (role == Y::rolePitch) { auto plain = lane; plain.move = {}; CHECK(Y::arrange(plan, { seq, plain }).lanes[1].values == out.values, "PITCH has no shape"); continue; }
        if (amount == 0) CHECK(low == high, "AMOUNT 0 changes nothing"); if (amount == 100 && depth == 0) CHECK(low == high, "role " << role << ": DEPTH 0 is a flat line, " << low << ".." << high); if (amount == 100 && depth == 100) CHECK(high > low, "role " << role << " " << L::kindName(kind) << " does not move");
    }
    std::cout << tried << " moments of " << L::kindCount - 1 << " shapes\n";
}

using R = PnordeRhythmPanel;
static R& open(Rig& r) { r.editor->showRhythmPanel(); pump(10); auto* w = dynamic_cast<R*>(r.panelWith("REROLL")); return *w; }
static void tick(R& w, int row, bool on = true) { for (auto& l : w.lanes) if (l.lane.row == row) l.ticked = on; w.changed(); }
static int indexOf(R& w, int row) { for (size_t i = 0; i < w.lanes.size(); ++i) if (w.lanes[i].lane.row == row) return int(i); return -1; }
static void clickWave(Rig& r, R& w, int row) { const auto at = w.waveOf(indexOf(w, row)).getCentre().toFloat(); r.click(at.x, at.y, false, "REROLL"); }
static void clickTile(Rig& r, R& w, int kind) { const auto at = w.shapeTile(kind).getCentre().toFloat(); r.click(at.x, at.y, false, "REROLL"); }

static void page()
{
    for (int theme : { 0, 3 }) for (int more : { 0, 1 })
    {
        Rig r(theme); const int macro = r.p.addOptionalLane(int(PnordeLane::Type::ccMacro)), rolls = r.p.addOptionalLane(int(PnordeLane::Type::noteRepeat)); r.editor->startRatchetLane(rolls); const auto before = r.all();
        auto& w = open(r); w.setAdvanced(more != 0); CHECK(!w.memory().contains("shapes") && !w.anyShape() && !w.shapesOpen(), "nothing chosen: nothing new is saved"); CHECK(w.waveAt(w.waveOf(indexOf(w, 0)).getCentre()) < 0, "SEQ has no shape");
        tick(w, macro); const auto style = w.output; clickWave(r, w, macro); CHECK(w.shapesOpen() && w.shapeBack.isVisible() && !w.hits.isVisible() && !w.method.isVisible() && !w.more.isVisible() && !w.shapeSpeed.isVisible(), "the page is open, the style decides"); CHECK(w.output[size_t(indexOf(w, macro))].values == style[size_t(indexOf(w, macro))].values, "opening it changes nothing");
        clickTile(r, w, L::square); CHECK(w.shapeSpeed.isVisible() && w.shapeDepth.isVisible() && w.shapeNow().kind == L::square && w.shapeNow().speed == L::quarter, "SQUARE");
        w.shapeDepth.setValue(100, juce::sendNotificationSync); w.write(); pump(5); for (int i = 0; i < 16; ++i) CHECK(r.p.getLaneValue(macro, i) == (i % 4 < 2 ? 100 : 0), "step " << i << " of the lane: " << r.p.getLaneValue(macro, i));
        w.shapeSpeed.setSelectedId(L::half + 1, juce::sendNotificationSync); w.write(); pump(5); for (int i = 0; i < 16; ++i) CHECK(r.p.getLaneValue(macro, i) == (i % 8 < 4 ? 100 : 0), "half as fast"); w.shapeStart.setValue(50, juce::sendNotificationSync); w.write(); pump(5); CHECK(r.p.getLaneValue(macro, 0) == 0 && r.p.getLaneValue(macro, 4) == 100, "START");
        for (size_t i = 0; i < style.size(); ++i) if (style[i].row != macro) CHECK(style[i].values == w.output[i].values && style[i].gates == w.output[i].gates, "the other lanes stay as they are");
        clickTile(r, w, L::sine); CHECK(w.shapeNow().depth == 100 && w.shapeNow().start == 50, "DEPTH and START stay from one shape to the next");
        for (auto* c : w.shapeControls()) CHECK(w.getLocalBounds().contains(c->getBounds()) && !c->getBounds().intersects(w.reroll.getBounds()), "inside"); for (int k = 0; k < L::kindCount; ++k) CHECK(w.shapeTip(w.shapeTile(k).getCentre()).isNotEmpty() && !w.shapeTile(k).intersects(w.shapePicture()) && w.shapeTile(k).getRight() <= 672, "tile " << k);
        // saved, loaded, and a favourite leaves your lanes alone
        const auto memory = w.memory(); CHECK(memory.contains("shapes=" + juce::String(macro) + ":1.6.100.50") || memory.contains("shapes=" + juce::String(macro) + ":1.7.100.50"), memory);
        { Rig other; other.p.addOptionalLane(int(PnordeLane::Type::ccMacro)); other.p.setRhythmMemory(memory); auto& o = open(other); CHECK(o.anyShape() && o.lanes[size_t(indexOf(o, macro))].lane.move == w.lanes[size_t(indexOf(w, macro))].lane.move, "remembered"); o.restore(o.memory(R::rhythmOnly)); CHECK(o.anyShape() && !o.memory(R::rhythmOnly).contains("shapes"), "a favourite"); for (const char* bad : { "shapes=7:1", "shapes=7:99.99.999.999", "shapes=;;;:::...", "shapes=1:1.1.1.1", "shapes=0:2.2.2.2" }) { o.restore("v=1\nrows=0,7\n" + juce::String(bad)); CHECK(!o.anyShape(), bad); } }
        clickTile(r, w, L::likeStyle); CHECK(!w.memory().contains("shapes") && w.output[size_t(indexOf(w, macro))].values == style[size_t(indexOf(w, macro))].values, "LIKE THE STYLE is what it always was"); clickTile(r, w, L::stairs);
        tick(w, macro, false); CHECK(!w.shapesOpen() && w.hits.isVisible() && w.method.isVisible() == (more != 0), "unticked: back to the rhythm"); tick(w, macro);
        for (int row : { 2, 3, rolls }) { tick(w, row); clickWave(r, w, row); for (int k = L::kindCount - 1; k >= 0; --k) { clickTile(r, w, k); w.createComponentSnapshot(w.getLocalBounds()); } clickTile(r, w, L::kickSnare); r.press("BACK TO THE RHYTHM", "REROLL"); CHECK(!w.shapesOpen() && w.shapeLane < 0, "BACK TO THE RHYTHM"); }
        w.setTab(1); CHECK(!w.shapeBack.isVisible() && !w.shapesOpen(), "not in EUCLIDEAN"); w.setTab(0); w.write(); pump(5); CHECK(r.all() != before, "written");
        if (more == 0) { r.press("CANCEL", "REROLL"); pump(20); CHECK(r.all() == before, "CANCEL"); } else { r.editor->dismissContainedPanel(); pump(20); CHECK(r.all() != before, "kept"); r.editor->undoEdit(); CHECK(r.all() == before, "one UNDO"); }
    }
}

static void styles()
{
    CHECK(Y::styleCount() == 48 && juce::String(Y::style(41).name) == "ODD CELLS" && juce::String(Y::style(42).name) == "NEURO ROLLING" && juce::String(Y::style(46).name) == "HALFTIME", "new ones are last");
    for (int s = 42; s < 47; ++s)
    {
        const auto& style = Y::style(s); std::array<int, 32> d {}; CHECK(style.rolls != nullptr && Y::detail::digits(style.rolls, d) == 16 && style.moves > 0, style.name); int rolled = 0, liked = 0; std::set<std::string> moves;
        for (unsigned seed = 0; seed < 60; ++seed)
        {
            Y::Plan plan; plan.options.style = s; plan.options.hits = Y::naturalHits(s); plan.options.syncopation = Y::naturalSyncopation(s); plan.options.seed = seed; plan.swing = style.swing; plan.bars = 4;
            Y::Lane seq, roll, a, b; roll.row = 9; roll.role = Y::roleRepeat; roll.high = 16; roll.ratchet = true; a.row = 7; b.row = 8; a.role = b.role = Y::roleControl;
            const auto all = Y::arrange(plan, { seq, roll, a, b }); for (int i = 0; i < all.rhythm.length; ++i) { const int n = all.lanes[1].values[size_t(i)]; CHECK(n == all.rhythm.steps[size_t(i)].repeat && n <= 8, "rolls are written"); if (n > 1) { ++rolled; liked += d[size_t(i % 16)] > 1; } }
            CHECK(all.lanes[2].values != all.lanes[3].values, style.name << ": two controllers do the same"); std::string text; for (int v : all.lanes[2].values) text += std::to_string(v) + ","; moves.insert(text);
            // MOTION chosen by hand wins, and a shape wins over both
            auto by = plan; by.options.motion = Y::motionRise; CHECK(Y::arrange(by, { seq, a }).lanes[1].values != all.lanes[2].values, "MOTION");
        }
        CHECK(rolled > 20 && liked * 2 > rolled, style.name << ": " << liked << " of " << rolled << " rolls where the style likes them"); std::cout << style.name << ": " << rolled << " rolls in 240 bars, " << liked << " in its own places, " << int(moves.size()) << " movements\n";
    }
    // a slower RATCHET lane still gets rolls as fast as they were meant
    Y::Plan plan; plan.options.style = 44; plan.options.hits = 60; plan.options.repeats = 100; plan.speed = Y::speedKeep; Y::Lane seq, slow; slow.row = 9; slow.role = Y::roleRepeat; slow.high = 16; slow.ratchet = true; slow.division = 2; slow.stepBeats = 0.5; slow.length = 8; const auto all = Y::arrange(plan, { seq, slow }); int some = 0; for (int i = 0; i < 8; ++i) { const int v = all.lanes[1].values[size_t(i)]; some += v > 0; CHECK(v % 2 == 0 && v != 2, "a cell of two steps: " << v); } CHECK(some > 0, "no rolls at all");
}

static void ratchet()
{
    Rig r; auto& p = r.p; auto& e = *r.editor; p.setLaneLength(0, 12); p.setLaneDivision(0, 2); p.setLaneSwing(0, 60);
    const int row = p.addOptionalLane(int(PnordeLane::Type::noteRepeat)); e.startRatchetLane(row); pump(5);
    CHECK(e.isRatchet(row) && e.laneDisplayName(row) == "RATCHET", e.laneDisplayName(row)); CHECK(p.getLaneLength(row) == 12 && p.getLaneDivision(row) == 2, "one cell for each step of SEQ"); for (int i = 0; i < 128; ++i) CHECK(p.getLaneValue(row, i) == 0, "empty");
    CHECK(p.ratchetClock(row).follows(), "it swings with SEQ"); p.setLaneValue(row, 0, 3); CHECK(e.ratchetWords(row, 0) == "3 hits" || e.ratchetWords(row, 0).startsWith("3 hits, each"), e.ratchetWords(row, 0)); p.setLaneSwing(0, 50);
    CHECK(e.ratchetWords(row, 0) == "3 hits, each 1/16 triplet", e.ratchetWords(row, 0)); p.setLaneValue(row, 1, 4); CHECK(e.ratchetWords(row, 1) == "4 hits, each 1/32", e.ratchetWords(row, 1)); p.setLaneDivision(row, 3); CHECK(e.ratchetWords(row, 0) == "3 hits, each 1/8 triplet", e.ratchetWords(row, 0)); CHECK(e.ratchetWords(row, 2) == "no roll", "empty cell"); p.setLaneDivision(row, 2);
    std::set<juce::uint64> pictures; const auto look = [&] { juce::Image image(juce::Image::ARGB, 90, 40, true); { juce::Graphics g(image); e.paintRatchetHits(g, { 0, 0, 90, 40 }, e.ratchetSplit(row, 1), PnordeRatchet::Own {}, juce::Colours::white); } juce::uint64 h = 7; for (int y = 0; y < 40; ++y) for (int x = 0; x < 90; ++x) h = h * 31 + image.getPixelAt(x, y).getARGB(); pictures.insert(h); };
    look(); for (int k = 1; k < PnordeRatchet::loudCount; ++k) { auto s = p.getRatchet(); s.loud = k; const auto undo = e.undoStates.size(); e.setRatchet(s); look(); CHECK(e.undoStates.size() == undo + 1, "one UNDO step"); } for (int k = 1; k < PnordeRatchet::speedCount; ++k) { auto s = p.getRatchet(); s.loud = 0; s.speed = k; e.setRatchet(s); look(); } CHECK(pictures.size() >= 6, "every choice looks different: " << int(pictures.size()));
    e.undoEdit(); e.undoEdit(); CHECK(e.isRatchet(row), "UNDO leaves the lane"); e.createComponentSnapshot(e.getLocalBounds());
    p.setRatchet({}); e.syncFromProcessor(); CHECK(e.laneDisplayName(row) == "NOTE REPEAT" && !e.isRatchet(row), "an old one keeps its name"); const int length = p.getLaneLength(row); e.startRatchetLane(row); CHECK(p.getLaneValue(row, 0) == 3 && p.getLaneLength(row) == length, "and its cells"); e.setRatchet(PnordeRatchet::unpack(PnordeRatchet::usual)); CHECK(e.isRatchet(row) && p.getLaneValue(row, 0) == 3, "turned into a RATCHET, cells stay"); e.undoEdit(); CHECK(!e.isRatchet(row), "UNDO");
    p.removeOptionalLane(row); const int again = p.addOptionalLane(int(PnordeLane::Type::noteRepeat)); CHECK(again >= 7 && e.isRatchet(again), "a new lane is always a RATCHET");
}

static void save(juce::Component& c, const juce::File& folder, const juce::String& name, float scale = 1.0f)
{ const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, scale); const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out); }
static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    for (int theme : { 0, 1, 4 })
    {
        const juce::String end = "_" + juce::String(theme); Rig r(theme); auto& p = r.p; auto& e = *r.editor;
        const int macro = p.addOptionalLane(int(PnordeLane::Type::ccMacro)), rolls = p.addOptionalLane(int(PnordeLane::Type::noteRepeat)); e.startRatchetLane(rolls);
        auto s = p.getRatchet(); s.loud = PnordeRatchet::buildUp; p.setRatchet(s); const int cells[] { 0, 3, 0, 4, 0, 0, 2, 8, 0, 6, 0, 0, 5, 0, 16, 3 }; for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, i % 3 != 2); p.setLaneValue(rolls, i, cells[i]); }
        const auto down = [&](const char* name) { e.syncFromProcessor(true); e.syncCCVisibility(); e.resized(); e.targetScrollY = e.maxScroll(); for (int i = 0; i < 80; ++i) e.timerCallback(); e.scrollY = e.targetScrollY = e.maxScroll(); e.scrollContent.setTopLeftPosition(0, -juce::roundToInt(e.scrollY)); save(e, folder, name + end); };
        down("editor"); e.setSize(2300, 1100); down("editor_big"); e.setSize(1500, 900); e.targetScrollY = 0.0f;
        auto& w = open(r); w.stopTimer(); w.chooseStyle(43); tick(w, macro); tick(w, rolls); save(w, folder, "styles" + end); clickWave(r, w, macro); save(w, folder, "shape_style" + end); clickTile(r, w, L::sine); save(w, folder, "shape_sine" + end); clickTile(r, w, L::kickSnare); save(w, folder, "shape_drums" + end); w.shapeSpeed.setSelectedId(1, juce::sendNotificationSync); save(w, folder, "shape_tight" + end);
        r.press("BACK TO THE RHYTHM", "REROLL"); w.chooseStyle(45); w.setAdvanced(true); save(w, folder, "advanced" + end);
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
    if (wanted("a")) shapes();
    if (wanted("b")) page();
    if (wanted("c")) styles();
    if (wanted("d")) ratchet();
    if (failures == 0) std::cout << "PASS: v0.22.0 screens\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
