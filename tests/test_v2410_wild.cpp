// v0.24.1: the cog inside a ratchet cell, ratchet hits above the dimmer, and wild rolls after DIGITAL HARDCORE.
//   --only a … h (see main), --pictures <folder>
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <chrono>
#include <set>
using Editor = PolyrhythmMIDIEditor;
using P = PolyrhythmMIDIProcessor;
namespace Q = PnordeRatchet;
constexpr int rollType = int(PnordeLane::Type::noteRepeat);

namespace
{
struct Clock
{
    explicit Clock(double start = 1000.0) { PnordeMotion::testClock() = start; }
    ~Clock() { PnordeMotion::testClock() = -1.0; }
    void go(Editor& e, double ms, double step = 13.5) const { for (double left = ms; left > 0.0; left -= step) { PnordeMotion::testClock() += juce::jmin(step, left); e.moveOn(); } }
};
juce::MemoryBlock songOf(P& p) { juce::MemoryBlock m; p.writeSong(m); return m; }
juce::String xmlOf(const juce::MemoryBlock& m) { const auto x = juce::AudioProcessor::getXmlFromBinary(m.getData(), int(m.getSize())); return x != nullptr ? x->toString() : juce::String(); }
bool alike(P& p, const juce::MemoryBlock& before)
{
    // PNORDE counts how often its sequence was started again, and remembers how you left the RHYTHM window: no part of the music
    const auto now = songOf(p); const auto x = juce::AudioProcessor::getXmlFromBinary(before.getData(), int(before.getSize())), y = juce::AudioProcessor::getXmlFromBinary(now.getData(), int(now.getSize())); if (x == nullptr || y == nullptr) return false;
    for (auto* z : { x.get(), y.get() }) { z->removeAttribute("PnordeRhythmMemory"); for (const char* id : { "pn_reset_counter", "pn_program_slot" }) if (auto* c = z->getChildByAttribute("id", id)) z->removeChildElement(c, true); z->removeAttribute("PnordeProgramSlot0"); z->removeAttribute("pn_program_slot"); }
    juce::String s; for (int i = 0; i < x->getNumAttributes(); ++i) if (const auto n = x->getAttributeName(i); y->getStringAttribute(n) != x->getAttributeValue(i)) s << n << ": " << x->getAttributeValue(i).substring(0, 60) << " / " << y->getStringAttribute(n).substring(0, 60) << "; ";
    for (int i = 0; i < y->getNumAttributes(); ++i) if (!x->hasAttribute(y->getAttributeName(i))) s << "+" << y->getAttributeName(i) << "; ";
    for (auto* c : x->getChildIterator()) if (auto* d = y->getChildByAttribute("id", c->getStringAttribute("id")); d == nullptr || !d->isEquivalentTo(c, true)) s << c->getStringAttribute("id") << " " << c->getStringAttribute("value") << " / " << (d == nullptr ? juce::String("-") : d->getStringAttribute("value")) << "; ";
    if (s.isNotEmpty()) std::cout << "   different: " << s.substring(0, 400) << "\n"; return s.isEmpty();
}
juce::MouseEvent at(juce::Component& e, juce::Point<float> where, juce::Point<float> from, int buttons = juce::ModifierKeys::leftButtonModifier)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), where, juce::ModifierKeys(buttons), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &e, &e, now, from, now, 1, where != from };
}
juce::MouseEvent at0(juce::Component& c, juce::Point<float> where) { return at(c, where, where); }
void showRow(Editor& e, int row)
{
    e.syncFromProcessor(true); e.syncCCVisibility(); e.resized();
    e.scrollY = e.targetScrollY = juce::jlimit(0.0f, e.maxScroll(), e.scrollY + e.rowTop(row) - e.getHeight() * 0.5f); e.resized();
}
int ratchet(Rig& r, int cells = 16) { const int row = r.p.addOptionalLane(rollType); r.editor->startRatchetLane(row); r.p.setLaneLength(row, cells); showRow(*r.editor, row); return row; }
PnordeRhythmPanel& rhythm(Rig& r) { r.editor->showRhythmPanel(0); pump(5); auto* w = dynamic_cast<PnordeRhythmPanel*>(r.panelWith("REROLL")); CHECK(w != nullptr, "the RHYTHM window"); return *w; }
int hardcoreStyle() { for (int i = 0; i < PnordeRhythm::styleCount(); ++i) if (juce::String(PnordeRhythm::style(i).name) == "DIGITAL HARDCORE") return i; return -1; }
void choose(PnordeRhythmPanel& w, int style) { w.styleBox.setSelectedId(style + 1, juce::sendNotificationSync); }
int lastRatchet(P& p) { for (int row = 7; row < 21; ++row) if (p.isOptionalLaneEnabled(row) && p.getOptionalLaneType(row) == rollType) return row; return -1; }
int rollsIn(P& p, int row) { int n = 0; for (int i = 0; i < p.getLaneLength(row); ++i) n += p.getLaneValue(row, i) > 1; return n; }
void save(const juce::Image& image, const juce::File& folder, const juce::String& name)
{ folder.createDirectory(); const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out); }
juce::Image picture(Editor& e) { return e.createComponentSnapshot(e.getLocalBounds(), true, 1.0f, juce::SoftwareImageType()); }
// How bright a part of a picture is, 0..255.
double light(const juce::Image& im, juce::Rectangle<float> area)
{
    const auto r = area.toNearestInt().getIntersection(im.getBounds()); double sum = 0.0; int n = 0;
    for (int y = r.getY(); y < r.getBottom(); ++y) for (int x = r.getX(); x < r.getRight(); ++x) { const auto c = im.getPixelAt(x, y); sum += 0.299 * c.getRed() + 0.587 * c.getGreen() + 0.114 * c.getBlue(); ++n; }
    return n > 0 ? sum / n : 0.0;
}
int differing(const juce::Image& a, const juce::Image& b, juce::Rectangle<int> area)
{
    int n = 0; area = area.getIntersection(a.getBounds());
    for (int y = area.getY(); y < area.getBottom(); ++y) for (int x = area.getX(); x < area.getRight(); ++x)
    { const auto p = a.getPixelAt(x, y), q = b.getPixelAt(x, y); n += std::abs(p.getRed() - q.getRed()) + std::abs(p.getGreen() - q.getGreen()) + std::abs(p.getBlue() - q.getBlue()) > 12; }
    return n;
}
void forget() { PolyrhythmMIDIEditor::settingsFileForTests.deleteFile(); PnordeAccess::set({}); }
void play(Rig& r, int blocks, double from = 0.0)
{
    juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; r.head.info.setBpm(120.0); r.head.info.setIsPlaying(true);
    for (int i = 0; i < blocks; ++i) { r.head.info.setPpqPosition(from + i * 0.02); midi.clear(); r.p.processBlock(audio, midi); r.editor->timerCallback(); }
}
}

// a: the cog is a tiny one in the corner of the cell (v0.25.0), there while the mouse is, and leaves everything else alone
static void theCog()
{
    for (int theme : { 0, 1, 5 }) for (int size : { 0, 1, 2 }) for (int columns : { 8, 16, 32 })
    {
        static constexpr int wide[] { 1500, 1080, 1900 }, high[] { 900, 660, 1150 }; forget(); Rig r(theme); auto& e = *r.editor; e.setSize(wide[size], high[size]); e.setVisibleSteps(columns); const int row = ratchet(r, 24);
        for (int i = 0; i < juce::jmin(columns, 24); ++i)
        {
            const auto b = e.cell(row, i), cog = e.ratchetCog(b);
            CHECK(b.contains(cog.expanded(1.0f)), "inside the cell"); CHECK(cog.getX() - b.getX() <= 3.0f && cog.getY() - b.getY() <= 3.0f, "in its top left corner"); CHECK(cog.getWidth() <= 9.0f && cog.getWidth() >= 6.5f, "tiny, " << cog.getWidth());
            // the number of hits begins behind the multiplication sign: the cog and its dark rim must end there
            const float digit = juce::jmin(900.0f, float(e.getHeight())) * 0.0145f * 0.64f, begins = b.getX() + (digit * 2.0f + 5.0f - 0.61f * juce::jmin(900.0f, float(e.getHeight())) * 0.0145f * 2.0f) * 0.5f + 0.61f * juce::jmin(900.0f, float(e.getHeight())) * 0.0145f; if (b.getWidth() > 40.0f) CHECK(cog.getCentreX() + cog.getWidth() * 0.55f <= begins + 0.8f, "it does not touch the number: " << cog.getRight() - b.getX() << " / " << begins - b.getX());
            const auto corner = e.ratchetCorner(b); CHECK(b.contains(corner) && corner.contains(cog.getCentre()) && corner.getWidth() * corner.getHeight() < b.getWidth() * b.getHeight() * 0.25f, "a click meets only the corner"); CHECK(e.ratchetCellAt(cog.getCentre(), true) == std::make_pair(row, i), "it can be hit");
            for (float x : { 0.5f, 0.7f, 0.95f }) for (float y : { 0.05f, 0.3f, 0.5f, 0.95f }) CHECK(e.ratchetCellAt({ b.getX() + b.getWidth() * x, b.getY() + b.getHeight() * y }, true).first < 0, "the rest of the cell is free"); CHECK(e.ratchetCellAt({ b.getX() + 2.0f, b.getY() + b.getHeight() * 0.6f }, true).first < 0, "also below the cog");
            CHECK(e.ratchetCellAt({ b.getCentreX(), b.getY() - 4.0f }, false).first < 0, "above the cell there is none");
        }
    }
    for (int theme : { 0, 5 })
    {
        forget(); Rig r(theme); auto& e = *r.editor; auto& p = r.p; const int row = ratchet(r, 12); for (int i = 0; i < 12; i += 2) p.setLaneValue(row, i, 4); e.syncFromProcessor(true); for (int i = 0; i < 12; ++i) e.timerCallback();
        // the step number and the END marker right above the cells work again
        const auto number = [&](int i) { const auto b = e.cell(row, i); return juce::Point<float>(b.getCentreX(), e.rowTop(row) + e.getHeight() * 0.035f); };
        for (int i = 0; i < 12; ++i) { const auto n = number(i); e.mouseMove(at(e, n, n, 0)); CHECK(e.cogHover.first < 0, "no cog over a number"); }
        e.mouseDown(at(e, number(7), number(7))); e.mouseUp(at(e, number(7), number(7))); CHECK(p.getLaneLength(row) == 8 && e.ratchetCell == nullptr, "a click on a number: the lane ends there, " << p.getLaneLength(row));
        for (int i = 0; i < 60; ++i) e.timerCallback(); const juce::Point<float> marker(e.markerX(row), e.markerBox(row).getCentreY()), to(e.markerXFor(row, 12), marker.y); e.mouseMove(at(e, marker, marker, 0)); CHECK(e.cogHover.first < 0, "no cog over the END marker");
        e.mouseDown(at(e, marker, marker)); for (int k = 1; k <= 5; ++k) e.mouseDrag(at(e, marker + (to - marker) * (k / 5.0f), marker)); e.mouseUp(at(e, to, marker)); CHECK(p.getLaneLength(row) == 12 && e.ratchetCell == nullptr, "the END marker can be dragged over the ratchet cells: " << p.getLaneLength(row));
        // only while the mouse is over the cell
        e.scrollY = e.targetScrollY; for (int i = 0; i < 60; ++i) e.timerCallback(); e.motion.on = false; const auto b = e.cell(row, 4); const auto area = b.expanded(20.0f).toNearestInt(); const auto calm = picture(e);
        e.mouseMove(at(e, b.getTopLeft() + juce::Point<float>(4.0f, b.getHeight() * 0.7f), {}, 0)); CHECK(e.cogHover == std::make_pair(row, 4), "it appears anywhere in the cell"); const auto with = picture(e); CHECK(differing(calm, with, e.ratchetCog(b).toNearestInt()) > 25, "there is a cog: " << differing(calm, with, e.ratchetCog(b).toNearestInt()));
        e.mouseExit(at(e, {}, {}, 0)); CHECK(e.cogHover.first < 0, "the mouse is gone"); const auto after = picture(e); CHECK(differing(calm, after, area) == 0, "and the cog with it: " << differing(calm, after, area));
        // v0.25.0: a click in the middle opens nothing and changes nothing
        for (const auto& m : { b.getCentre(), b.getTopLeft() + juce::Point<float>(b.getWidth() * 0.6f, 4.0f), b.getBottomLeft() + juce::Point<float>(4.0f, -4.0f) })
        { const auto held = p.getLaneValue(row, e.storedStepAt(row, 4)); const auto undos = e.undoStates.size(); e.mouseMove(at(e, m, m, 0)); CHECK(!e.cogTouched, "the mouse is not on the cog"); e.mouseDown(at(e, m, m)); e.mouseUp(at(e, m, m)); CHECK(e.ratchetCell == nullptr && p.getLaneValue(row, e.storedStepAt(row, 4)) == held && e.undoStates.size() == undos, "a click in the middle does nothing"); }
        // a click on the cog opens the window, a drag from the same place changes the number of hits
        const auto c = e.ratchetCog(b).getCentre(); const int stored = e.storedStepAt(row, 4); const auto before = p.getLaneValue(row, stored); e.mouseMove(at(e, c, c, 0)); e.mouseDown(at(e, c, c)); CHECK(e.ratchetCell == nullptr, "not yet"); e.mouseUp(at(e, c, c));
        CHECK(e.ratchetCell != nullptr && e.ratchetCell->storedStep() == stored && p.getLaneValue(row, stored) == before && e.undoStates.size() == 2, "a click opens it and changes nothing, " << e.undoStates.size()); e.ratchetCell.reset();
        e.mouseDown(at(e, c, c)); for (int k = 1; k <= 6; ++k) e.mouseDrag(at(e, c.translated(0.0f, -6.0f * float(k)), c)); e.mouseUp(at(e, c.translated(0.0f, -36.0f), c)); CHECK(e.ratchetCell == nullptr && p.getLaneValue(row, stored) > before, "a drag changes the hits: " << p.getLaneValue(row, stored));
        e.mouseDown(at(e, c, c)); e.mouseDrag(at(e, c.translated(1.0f, 1.0f), c)); e.mouseUp(at(e, c.translated(1.0f, 1.0f), c)); CHECK(e.ratchetCell != nullptr, "a hand that shakes a little still clicks"); e.ratchetCell.reset();
        for (int mods : { int(juce::ModifierKeys::rightButtonModifier), int(juce::ModifierKeys::leftButtonModifier) | int(juce::ModifierKeys::commandModifier) }) { e.mouseDown(at(e, c, c, mods)); e.mouseUp(at(e, c, c, mods)); CHECK(e.ratchetCell == nullptr, "not with the right button or CTRL"); e.dismissContainedPanel(); }
        juce::PopupMenu::dismissAllActiveMenus();
    }
    // it spins, softly in and out, and only where it is
    {
        forget(); Clock clock; Rig r(0); auto& e = *r.editor; const int row = ratchet(r); clock.go(e, 40.0); CHECK(e.motion.on, "movement is allowed"); const auto b = e.cell(row, 3), other = e.cell(row, 9); const auto edge = b.getTopLeft() + juce::Point<float>(3.0f, b.getHeight() * 0.7f);
        e.testMouse = edge.toInt(); e.mouseMove(at(e, edge, edge, 0)); CHECK(e.cogShown < 0.01f, "it starts dark"); clock.go(e, 40.0); const float some = e.cogShown, turn = e.cogTurn; CHECK(some > 0.05f && some < 1.0f && turn > 0.0f, "then it comes: " << some); clock.go(e, 300.0); CHECK(e.cogShown > 0.99f, "and is there"); const float slow = e.cogTurn - turn;
        const auto one = picture(e); clock.go(e, 60.0); const auto two = picture(e); CHECK(differing(one, two, e.ratchetCog(b).expanded(4.0f).toNearestInt()) > 10, "it turns"); CHECK(differing(one, two, e.cell(row, 6).toNearestInt()) == 0, "nothing else moves");
        const float from = e.cogTurn; const auto on = e.ratchetCog(b).getCentre(); e.mouseMove(at(e, on, on, 0)); clock.go(e, 300.0); CHECK(e.cogTouched && e.cogTurn - from > slow * 1.5f, "faster when you touch it: " << (e.cogTurn - from) << " / " << slow);
        e.mouseMove(at(e, other.getCentre(), other.getCentre(), 0)); CHECK(e.cogLeaves == std::make_pair(row, 3), "the old one fades"); clock.go(e, 220.0); CHECK(e.cogLeaves.first < 0 && e.cogHover == std::make_pair(row, 9), "and is gone"); e.mouseExit(at(e, {}, {}, 0)); clock.go(e, 220.0); const float still = e.cogTurn; clock.go(e, 200.0); CHECK(e.cogTurn == still, "no mouse, no work");
        // CALM: it stands still
        auto calm = PnordeAccess::now(); calm.calm = true; PnordeAccess::set(calm); e.mouseMove(at(e, edge, edge, 0)); clock.go(e, 100.0); CHECK(!e.motion.on && e.cogTurn == still, "CALM: it does not spin"); const auto shown = picture(e); e.mouseExit(at(e, {}, {}, 0)); const auto none = picture(e); CHECK(differing(shown, none, e.ratchetCog(b).toNearestInt()) > 25, "but it is there"); forget();
    }
    // v0.25.0: it stays on a cell that has settings of its own, and while the window is open on all of them
    for (int theme : { 0, 1, 5 })
    {
        forget(); Rig r(theme); auto& e = *r.editor; auto& p = r.p; const int row = ratchet(r, 12); e.motion.on = false; for (int i = 0; i < 12; ++i) p.setLaneValue(row, i, i % 2 ? 4 : 0); e.syncFromProcessor(true); for (int i = 0; i < 30; ++i) e.timerCallback(); const auto calm = picture(e); const auto corner = [&](int i) { return e.ratchetCorner(e.cell(row, i)).toNearestInt(); };
        PnordeRatchet::Own own; own.gate = 25; p.setRatchetCell(e.storedStepAt(row, 3), own); const auto one = picture(e); CHECK(differing(calm, one, corner(3)) > 25, "the cog stays: " << differing(calm, one, corner(3))); for (int i = 0; i < 12; ++i) if (i != 3) CHECK(differing(calm, one, corner(i)) == 0, "and only there");
        const auto c = e.ratchetCog(e.cell(row, 5)).getCentre(); e.mouseDown(at(e, c, c)); e.mouseUp(at(e, c, c)); CHECK(e.ratchetCell != nullptr, "open"); const auto open = picture(e); int seen = 0; for (int i = 0; i < 12; ++i) if (!e.ratchetCellBox().intersects(corner(i))) { ++seen; CHECK(i == 5 || differing(calm, open, corner(i)) > 15, "every cell shows its cog now, " << i << ": " << differing(calm, open, corner(i))); } CHECK(seen > 3, "some can be seen"); e.ratchetCell.reset(); p.setRatchetCell(e.storedStepAt(row, 3), {}); e.repaint(); for (int i = 0; i < 30; ++i) e.timerCallback(); const auto last = picture(e); juce::Rectangle<int> where; for (int y = 0; y < e.getHeight(); y += 10) for (int x = 0; x < e.getWidth(); x += 10) if (differing(calm, last, { x, y, 10, 10 }) > 0 && !e.cell(row, 5).expanded(55.0f).contains(float(x + 5), float(y + 5))) where = where.isEmpty() ? juce::Rectangle<int>(x, y, 10, 10) : where.getUnion({ x, y, 10, 10 }); CHECK(where.isEmpty(), "clean again (the cell that was clicked still glows), but not at " << where.toString()); CHECK(differing(calm, last, corner(3)) == 0, "and the cog is gone");
    }
    // the lane goes away while the mouse is on it
    { forget(); Clock clock; Rig r(0); auto& e = *r.editor; const int row = ratchet(r); const auto c = e.ratchetCog(e.cell(row, 2)).getCentre(); e.mouseMove(at(e, c, c, 0)); e.mouseDown(at(e, c, c)); r.p.removeOptionalLane(row); clock.go(e, 50.0); e.timerCallback(); e.mouseUp(at(e, c, c)); CHECK(e.ratchetCell == nullptr, "no window for a lane that is gone"); picture(e); }
}

// b: how bright the cells are
static void theLight()
{
    for (int theme = 0; theme < themeCount; ++theme) for (int dark : { 0, 5, 15, 25, 40, 55, 75 })
    {
        forget(); Rig r(theme); auto& e = *r.editor; auto& p = r.p; const int row = ratchet(r), channel = p.addOptionalLane(int(PnordeLane::Type::midiChannel)), other = p.addOptionalLane(int(PnordeLane::Type::modWheel)); p.setExperimentalLightsEnabled(true); p.setDarknessPercent(dark);
        for (int i = 0; i < 16; ++i) { p.setLaneValue(row, i, i % 2 == 0 ? 8 : 0); p.setLaneValue(channel, i, i % 2 == 0 ? 12 : 1); p.setLaneValue(other, i, i % 2 == 0 ? 75 : 0); p.setOptionalGlide(other, i, 0); }
        e.setSize(1500, 1100); showRow(e, row); for (int i = 0; i < 40; ++i) e.timerCallback();
        const auto im = picture(e); const auto low = [&](int lane, int i) { const auto b = e.cell(lane, i).reduced(3.0f); return b.withTop(b.getY() + b.getHeight() * 0.5f); };
        const double rolls = light(im, low(row, 4)), empty = light(im, low(row, 5)), usual = light(im, low(other, 4)), chan = light(im, low(channel, 4)), noUsual = light(im, low(other, 5)), noChan = light(im, low(channel, 5));
        const auto lum = [](juce::Colour c) { return 0.299 * c.getRed() + 0.587 * c.getGreen() + 0.114 * c.getBlue(); }; const auto colours = pnordeNormalLaneColours(themes[theme]);
        juce::ignoreUnused(colours); const double a = rolls - empty, b = usual - noUsual, c = chan - noChan;      // how much a filled cell stands out from an empty one
        if (dark == 75) { CHECK(a > 30.0, themes[theme].name << ": a roll stands out by " << a << ", a filled MOD WHEEL cell by " << b); CHECK(c > 30.0, themes[theme].name << ": MIDI CHANNEL " << c << " / " << b); CHECK(b > 30.0, themes[theme].name << ": a filled cell stands out by " << b); }
        // the numbers: light on dark, dark on a bright bar, with an edge where the bar cuts through them
        for (int i = 0; i < 16; ++i) p.setLaneValue(other, i, i * 6); for (int i = 0; i < 80; ++i) e.syncFromProcessor(true); for (int i = 0; i < 16; ++i) e.lane[size_t(other)].visualFill[size_t(i)] = float(i * 6) / 100.0f; const auto numbers = picture(e);
        const auto contrast = [&](juce::Rectangle<float> area) { const juce::Image::BitmapData d(numbers, juce::Image::BitmapData::readOnly); const auto in = area.toNearestInt(); double low0 = 255.0, high = 0.0; for (int y = in.getY(); y < in.getBottom(); ++y) for (int x = in.getX(); x < in.getRight(); ++x) { const auto v = lum(d.getPixelColour(x, y)); low0 = juce::jmin(low0, v); high = juce::jmax(high, v); } return high - low0; };
        if (dark > 0) for (int lane : { other, channel, row, 0, 1 }) if (e.rowVisible(lane) && e.cell(lane, 0).getY() > 150.0f && e.cell(lane, 0).getBottom() < 980.0f) for (int i = 0; i < 16; ++i)
        {
            const auto b0 = e.cell(lane, i); auto word = b0.withSizeKeepingCentre(b0.getWidth() * 0.5f, 12.0f); if (lane == row && i % 2 == 0) word = b0.withHeight(b0.getHeight() * 0.42f).reduced(4.0f, 2.0f);
            CHECK(contrast(word) > 58.0, themes[theme].name << " " << dark << "%: the value in lane " << lane << " cell " << i + 1 << " can be read, " << contrast(word));
            CHECK(contrast({ b0.getX() + 8.0f, e.rowTop(lane) + 1100.0f * 0.029f, b0.getWidth() - 16.0f, 1100.0f * 0.017f }) > 45.0, themes[theme].name << " " << dark << "%: the number of step " << i + 1 << " in lane " << lane << ", " << contrast({ b0.getX() + 8.0f, e.rowTop(lane) + 1100.0f * 0.029f, b0.getWidth() - 16.0f, 1100.0f * 0.017f }));
        }
        if (dark == 75) std::cout << themes[theme].name << ", dimmed 75%: roll " << a << "  filled cell " << b << "  channel " << c << "\n";
    }
    // the playhead: the cell flashes, and the hit that sounds is the brightest
    for (int theme : { 0, 5 })
    {
        forget(); Clock clock; Rig r(theme); auto& e = *r.editor; auto& p = r.p; const int row = ratchet(r); p.setExperimentalLightsEnabled(true); p.setDarknessPercent(75); p.setLaneDivision(row, 3); for (int i = 0; i < 16; ++i) p.setLaneValue(row, i, 4); showRow(e, row); play(r, 25); const auto now = p.getLaneCurrentStep(row); CHECK(now == 0, "cell " << now); auto& l = e.lane[size_t(row)];
        const auto b = e.cell(row, 0), rest = e.cell(row, 8); const auto hit = [&](const juce::Image& im, int i) { const auto in = b.reduced(3.0f, 2.0f); return light(im, { in.getX() + in.getWidth() * 0.25f * float(i) + 1.0f, in.getCentreY() + 4.0f, in.getWidth() * 0.12f, in.getHeight() * 0.3f }); };
        l.stepPhase = 0.52f; l.stepLed = 0.0f; const auto third = picture(e); l.stepPhase = 0.02f; const auto first = picture(e);
        CHECK(hit(third, 2) > hit(third, 1) + 12.0 && hit(third, 2) > hit(third, 3) + 12.0, "hit 3 flashes: " << hit(third, 0) << " " << hit(third, 1) << " " << hit(third, 2) << " " << hit(third, 3)); CHECK(hit(first, 0) > hit(first, 2) + 12.0, "hit 1 flashes: " << hit(first, 0) << " / " << hit(first, 2));
        CHECK(light(third, b) > light(third, rest) + 6.0, "the cell that plays is brighter: " << light(third, b) << " / " << light(third, rest));
    }
}

// c: the question
static void theQuestion()
{
    const int wildStyle = hardcoreStyle(); CHECK(wildStyle >= 0, "the style is there");
    {   // no RATCHET lane: a new one
        forget(); Rig r; auto& p = r.p; auto& e = *r.editor; const auto before = songOf(p); auto& w = rhythm(r); const auto lanesBefore = w.lanes.size();
        choose(w, 3); CHECK(!w.askBox.open(), "no question for another style"); choose(w, wildStyle); CHECK(w.askBox.open() && w.askBox.title == "ADD A WILD RATCHET LANE?" && w.askBox.answers.size() == 2, "it asks: " << w.askBox.title); CHECK(w.askBox.words.length() < 200, "in few words");
        w.write(); CHECK(lastRatchet(p) < 0, "nothing is added before you answer"); w.askBox.choose(1); CHECK(!w.askBox.open() && w.wild == 0 && lastRatchet(p) < 0, "no: nothing happens");
        w.messUp.onClick(); CHECK(!w.askBox.open(), "and it does not ask again and again"); choose(w, 3); choose(w, wildStyle); CHECK(w.askBox.open(), "until you choose the style again"); w.askBox.choose(0); w.write(); const int row = lastRatchet(p);
        CHECK(row >= 7 && p.getRatchet().on && p.getRatchet().open, "yes: an unlocked lane"); CHECK(w.lanes.size() == lanesBefore + 1 && w.basis.size() == w.lanes.size() && w.output.size() == w.lanes.size() && w.originals.size() == w.lanes.size() && w.rings.size() == w.lanes.size() && w.ringPlaying.size() == w.lanes.size(), "the window knows it");
        for (size_t i = 0; i < w.lanes.size(); ++i) CHECK(w.lanes[i].lane.row == w.basis[i].row && w.lanes[i].lane.row == w.output[i].row, "in the same order"); CHECK(p.getLaneLength(row) == p.getLaneLength(0) && p.getLaneDivision(row) == p.getLaneDivision(0) && p.getLaneTiming(row) == p.getLaneTiming(0), "it runs with SEQ: " << p.getLaneLength(row) << " / " << p.getLaneLength(0)); CHECK(rollsIn(p, row) >= 3, rollsIn(p, row) << " rolls");
        w.createComponentSnapshot(w.getLocalBounds());
        e.dismissContainedPanel(); pump(5); CHECK(lastRatchet(p) == row && rollsIn(p, row) >= 3, "it stays"); e.undoEdit(); CHECK(alike(p, before), "one UNDO takes all of it away"); e.redoEdit(); CHECK(lastRatchet(p) == row && p.getRatchet().open, "REDO brings it back");
    }
    for (bool live : { true, false })
    {   // CANCEL takes the lane away again
        forget(); Rig r; auto& p = r.p; auto& e = *r.editor; for (int i = 0; i < 16; ++i) p.setLaneValue(2, i, 40 + i); e.syncFromProcessor(true); const auto before = songOf(p); const auto undos = e.undoStates.size(); auto& w = rhythm(r); if (!live) w.live.setToggleState(false, juce::sendNotificationSync); choose(w, wildStyle); w.askBox.choose(0); if (live) w.write(); CHECK(lastRatchet(p) >= 7, "added"); CHECK(live || rollsIn(p, lastRatchet(p)) == 0, "LIVE off: silent until DONE"); w.cancel.onClick(); pump(20);
        CHECK(dynamic_cast<PnordeRhythmPanel*>(r.panelWith("REROLL")) == nullptr, "closed");      // (the MUTATE lane has a REROLL, too)
        CHECK(alike(p, before), "the song as it was"); CHECK(e.undoStates.size() == undos, "nothing left for UNDO"); CHECK(!e.editInProgress, "no change goes on"); p.setLaneValue(2, 3, 77); e.beginEdit(); p.setLaneValue(2, 4, 78); e.finishEdit(); e.undoEdit(); CHECK(p.getLaneValue(2, 4) == 44 && p.getLaneValue(2, 3) == 77, "and UNDO still works");
    }
    {   // LIVE off, then DONE
        forget(); Rig r; auto& p = r.p; auto& w = rhythm(r); w.live.setToggleState(false, juce::sendNotificationSync); choose(w, wildStyle); w.askBox.choose(0); w.done.onClick(); pump(20); CHECK(lastRatchet(p) >= 7 && rollsIn(p, lastRatchet(p)) >= 3 && p.getRatchet().open, "DONE writes it");
    }
    {   // a locked lane with rolls of your own
        forget(); Rig r; auto& p = r.p; auto& e = *r.editor; const int row = ratchet(r); for (int i = 0; i < 16; i += 4) p.setLaneValue(row, i, 3); Q::Own own; own.pitch = Q::climb; p.setRatchetCell(4, own); e.syncFromProcessor(true); const auto before = songOf(p); auto& w = rhythm(r); for (auto& l : w.lanes) if (l.lane.row == row) CHECK(!l.ticked, "a lane with rolls is not ticked by itself");
        choose(w, wildStyle); CHECK(w.askBox.title.startsWith("UNLOCK YOUR RATCHET LANE") && w.askBox.words.contains("take the place"), "it says what happens: " << w.askBox.title); w.askBox.choose(1); w.write(); CHECK(!p.getRatchet().open && p.getLaneValue(row, 4) == 3 && p.getRatchetCell(4) == own, "no: your rolls stay");
        choose(w, wildStyle); w.askBox.choose(0); w.write(); CHECK(p.getRatchet().open && rollsIn(p, row) >= 3, "yes: unlocked and wild"); w.reset.onClick(); CHECK(w.wild == 0 && !w.askBox.open(), "RESET tidies up without a question"); w.write(); CHECK(!p.getRatchet().open, "and locks it again"); for (int i = 0; i < 16; ++i) CHECK(p.getLaneValue(row, i) <= 16, "no more than 16 hits");
        w.messUp.onClick(); CHECK(w.askBox.open(), "FCK MY SH*T UP asks, too"); w.askBox.choose(0); CHECK(w.wild != 0 && w.mess != 0, "both"); w.write(); w.cancel.onClick(); pump(20); CHECK(alike(p, before), "CANCEL: everything as it was");
        auto& v = rhythm(r); choose(v, wildStyle); v.askBox.choose(0); v.write(); e.dismissContainedPanel(); pump(5); e.undoEdit(); CHECK(alike(p, before), "UNDO: your rolls are back, and the lock");
    }
    {   // an unlocked, empty lane; ticking the lane asks as well; other styles let go of it
        forget(); Rig r; auto& p = r.p; const int row = ratchet(r); auto s = p.getRatchet(); s.open = true; s.chords = true; p.setRatchet(s); auto& w = rhythm(r); size_t at = 0; for (size_t i = 0; i < w.lanes.size(); ++i) if (w.lanes[i].lane.row == row) at = i;
        choose(w, wildStyle); CHECK(w.askBox.title == "LET YOUR RATCHET LANE GO WILD?" && !w.askBox.words.contains("take the place"), "already unlocked: " << w.askBox.title); w.askBox.choose(1); const auto chip = w.chip(int(at)).getCentre().toFloat(); if (w.lanes[at].ticked) w.mouseDown(at0(w, chip)); CHECK(!w.askBox.open() && !w.lanes[at].ticked, "off"); w.mouseDown(at0(w, chip)); CHECK(w.askBox.open(), "on: it asks"); w.askBox.choose(0); w.write(); CHECK(rollsIn(p, row) >= 3 && p.getRatchet().chords, "wild, your other choices of the lane stay");
        const auto heard = w.heard(); w.reroll.onClick(); CHECK(w.heard() != heard && w.wild != 0, "REROLL rolls them again"); const auto two = w.heard(); w.varyIt.onClick(); CHECK(w.heard() != two, "VARY varies them"); w.mouseDown(at0(w, chip)); w.write(); CHECK(rollsIn(p, row) == 0, "not ticked: the lane is left alone"); w.mouseDown(at0(w, chip)); CHECK(!w.askBox.open(), "and it need not ask a second time"); w.write(); CHECK(rollsIn(p, row) >= 3, "back");
        choose(w, 0); CHECK(w.wild == 0 && !w.askBox.open(), "another style: no more wild rolls"); w.write(); for (int i = 0; i < 16; ++i) CHECK(p.getLaneValue(row, i) <= 16 && p.getRatchetCell(i).plain(), "tidy");
    }
    {   // the old NOTE REPEAT of a song from before v0.22.0
        forget(); Rig r; auto& p = r.p; const int row = ratchet(r); p.setRatchet({}); for (int i = 0; i < 16; i += 3) p.setLaneValue(row, i, 2); r.editor->syncFromProcessor(true); CHECK(!r.editor->isRatchet(row), "an old lane"); const auto before = songOf(p); auto& w = rhythm(r);
        choose(w, wildStyle); CHECK(w.askBox.open(), "asks"); w.askBox.choose(1); w.write(); CHECK(!p.getRatchet().on && p.getLaneValue(row, 3) == 2, "no: it stays NOTE REPEAT"); choose(w, wildStyle); w.askBox.choose(0); w.write(); CHECK(p.getRatchet().on && p.getRatchet().open && r.editor->isRatchet(row), "yes: now it is a RATCHET"); w.cancel.onClick(); pump(20); CHECK(alike(p, before), "CANCEL: NOTE REPEAT again");
    }
    {   // every place is taken: no question that cannot be kept
        forget(); Rig r; auto& p = r.p; for (int type : { 1, 2, 3, 4, 5, 6 }) p.addOptionalLane(type); for (int i = 0; i < 8; ++i) p.addOptionalLane(0); r.editor->syncFromProcessor(true); int free = 0; for (int row = 7; row < 21; ++row) free += !p.isOptionalLaneEnabled(row); auto& w = rhythm(r); choose(w, wildStyle); CHECK(w.askBox.open() == (free > 0), free << " free places"); if (free == 0) std::cout << "all places taken: no question\n"; else { w.askBox.choose(0); CHECK(lastRatchet(p) >= 7, "it found the place"); }
    }
}

// d: what is remembered
static void theMemory()
{
    const int wildStyle = hardcoreStyle(); forget(); Rig r; auto& p = r.p; auto& e = *r.editor;
    { auto& w = rhythm(r); choose(w, 2); CHECK(!w.memory().contains("wild="), "only when it is used"); choose(w, wildStyle); w.askBox.choose(0); w.write(); const auto text = w.memory(); const auto heard = w.heard(); CHECK(text.contains("wild=") && !w.memory(PnordeRhythmPanel::rhythmOnly).contains("wild="), "in the song and in BACK, not in a favourite"); w.reroll.onClick(); w.restore(text); CHECK(w.heard() == heard, "BACK brings the same rolls back"); w.write(); e.dismissContainedPanel(); pump(5); }
    const int row = lastRatchet(p); const auto lane = r.lane(row); const auto song = songOf(p); std::vector<std::int64_t> cells; for (int i = 0; i < 128; ++i) cells.push_back(Q::packOwn(p.getRatchetCell(i)));
    { Rig q; q.p.setStateInformation(song.getData(), int(song.getSize())); CHECK(q.lane(row) == lane && q.p.getRatchet().open, "a saved song has them"); for (int i = 0; i < 128; ++i) CHECK(Q::packOwn(q.p.getRatchetCell(i)) == cells[size_t(i)], "cell " << i); auto& w = rhythm(q); CHECK(w.wild != 0 && !w.askBox.open(), "RHYTHM opens as you left it"); CHECK(q.lane(row) == lane, "opening writes nothing"); w.accents.setValue(w.accents.getValue() - 10.0, juce::sendNotificationSync); w.write(); CHECK(rollsIn(q.p, row) >= 3, "and goes on"); q.editor->dismissContainedPanel(); }
    { Rig q; q.p.setStateInformation(song.getData(), int(song.getSize())); auto s = q.p.getRatchet(); s.open = false; q.p.setRatchet(s); auto& w = rhythm(q); CHECK(w.wild == 0, "you locked the lane: it stays locked"); w.accents.setValue(w.accents.getValue() - 10.0, juce::sendNotificationSync); w.write(); CHECK(!q.p.getRatchet().open, "really"); q.editor->dismissContainedPanel(); }
    { Rig q; q.p.setStateInformation(song.getData(), int(song.getSize())); q.p.removeOptionalLane(row); q.editor->syncFromProcessor(true); auto& w = rhythm(q); CHECK(w.wild == 0, "you removed the lane"); w.accents.setValue(30.0, juce::sendNotificationSync); w.write(); CHECK(lastRatchet(q.p) < 0, "it does not come back by itself"); q.editor->dismissContainedPanel(); }
}

// e: the rolls themselves
static void theRolls()
{
    using namespace PnordeRhythm; std::set<int> speeds; std::set<std::string> ways; int cells = 0, rolls = 0, changes = 0, neighbours = 0, onOff = 0, chances = 0, extreme = 0, rounds = 0;
    for (std::uint32_t seed = 1; seed <= 3000; ++seed)
    {
        Rng dice(seed); Options o; o.style = hardcoreStyle(); o.seed = seed; static constexpr int lengths[] { 16, 32, 64, 7, 128, 1 }; o.length = lengths[seed % 6]; const auto made = generate(o);
        Lane l; l.role = roleRepeat; l.ratchet = true; l.setting = Q::pack({ true, int(seed % 4), int(seed % 5), int(seed % 4), seed % 2 == 0, false }); l.length = seed % 7 == 0 ? 1 + dice.below(128) : made.length; l.stepBeats = seed % 5 == 0 ? made.stepBeats * 4.0 : seed % 5 == 1 ? made.stepBeats * 0.5 : made.stepBeats;
        auto a = l, b = l; for (auto& v : b.values) v = 77; PnordeWildRolls::fill(a, made, seed); PnordeWildRolls::fill(b, made, seed); bool same = true; for (int i = 0; i < a.length; ++i) same = same && a.values[size_t(i)] == b.values[size_t(i)] && a.rolls[size_t(i)] == b.rolls[size_t(i)] && a.chance[size_t(i)] == b.chance[size_t(i)]; CHECK(same, "seed " << seed << ": what stood there before does not matter");
        const auto s = Q::unpack(a.setting), was = Q::unpack(l.setting); CHECK(s.open && s.on && s.hits == was.hits && s.loud == was.loud && s.chords == was.chords, "unlocked, the rest stays"); int here = 0, before = -1; bool any = false; for (const auto& h : made.steps) any = any || h.on;
        for (int i = 0; i < a.length; ++i)
        {
            const int v = a.values[size_t(i)]; const auto own = Q::unpackOwn(a.rolls[size_t(i)]); CHECK(v == 0 || (v >= 8 && v <= Q::most), "hits " << v); CHECK(v == 0 || own.open, "unlocked"); CHECK((own.mutes & 1) == 0, "the first hit always plays"); CHECK(a.chance[size_t(i)] >= 40 && a.chance[size_t(i)] <= 100, "chance"); CHECK(Q::packOwn(own) == a.rolls[size_t(i)], "can be saved");
            if (v == 0) CHECK(a.rolls[size_t(i)] == 0 && a.chance[size_t(i)] == 100, "an empty cell is plain"); if (a.length == made.length && a.stepBeats == made.stepBeats) { CHECK(v == 0 || made.steps[size_t(i)].on, "only where a note is"); if (made.steps[size_t(i)].on) { ++cells; rolls += v > 0; chances += a.chance[size_t(i)] < 100; extreme += v >= 32; if (before >= 0) { ++neighbours; changes += v != before; onOff += (v > 0) != (before > 0); } before = v; } }
            if (v > 0) { ++here; speeds.insert(v); ways.insert(std::to_string(own.pitch) + "/" + std::to_string(own.part) + "/" + std::to_string(own.loud) + "/" + std::to_string(own.speed) + "/" + std::to_string(own.mutes)); }
        }
        if (made.length == a.length && any) { CHECK(here > 0, "seed " << seed << ": at least one roll"); ++rounds; }
    }
    std::cout << speeds.size() << " speeds, " << ways.size() << " ways, " << 100 * rolls / cells << "% of the notes roll, " << 100 * extreme / rolls << "% of the rolls have 32 hits or more, " << 100 * changes / neighbours << "% of the neighbours differ, " << 100 * onOff / neighbours << "% switch on or off, " << 100 * chances / rolls << "% come by chance\n";
    CHECK(speeds.size() == 9 && ways.size() > 60, "many kinds"); CHECK(rolls * 100 / cells >= 45 && rolls * 100 / cells <= 80, "neither all nor few"); CHECK(changes * 100 / neighbours >= 60, "another speed in most steps"); CHECK(onOff * 100 / neighbours >= 25, "on and off"); CHECK(extreme * 100 / rolls >= 45, "extremely fast"); CHECK(rounds > 1000, "enough of them");
}

// f: how it plays
static void theSound()
{
    const int wildStyle = hardcoreStyle(); int most = 0; double closest = 1.0e9;
    for (int round = 0; round < 12; ++round)
    {
        forget(); Rig r; auto& w = rhythm(r); choose(w, wildStyle); w.write(); if (w.askBox.open()) w.askBox.choose(1); int plain = 0; for (const auto& [t, m] : r.listen(8.0)) plain += m.isNoteOn();
        choose(w, wildStyle); w.askBox.choose(0); if (round % 2 == 1) w.messUp.onClick(); w.write(); r.editor->dismissContainedPanel(); const auto begin = std::chrono::steady_clock::now(); const auto heard = r.listen(8.0); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
        int notes = 0, open = 0, highest = 0; std::map<std::pair<int, int>, int> on; double last = -1.0; std::map<int, int> perEighth;
        for (const auto& [t, m] : heard) { const auto key = std::make_pair(m.getChannel(), m.getNoteNumber()); if (m.isNoteOn()) { ++notes; ++on[key]; ++open; if (last >= 0.0 && t > last + 1.0e-9) closest = std::min(closest, (t - last) * 500.0); last = t; ++perEighth[int(t * 4.0)]; } else if (m.isNoteOff() && on[key] > 0) { --on[key]; --open; } highest = std::max(highest, open); }
        CHECK(open == 0, "round " << round << ": " << open << " notes never end"); CHECK(notes > plain * 4, "round " << round << ": " << notes << " notes instead of " << plain); most = std::max(most, notes); int quiet = 0, fast = 0; for (int k = 0; k < 32; ++k) { quiet += perEighth[k] <= 1; fast += perEighth[k] >= 16; } CHECK(quiet >= 3 && fast >= 3, "round " << round << ": " << fast << " steps at full speed, " << quiet << " without a roll"); CHECK(ms < 4000.0 * 0.5, "it keeps up: " << ms << " ms for 4 s of music");
    }
    std::cout << "up to " << most << " notes in two bars, the closest two " << closest << " ms apart\n"; CHECK(closest >= 0.9, "never closer than a millisecond");
    // twice the same: a song sounds the same every time you start it
    { forget(); Rig r; auto& w = rhythm(r); choose(w, wildStyle); w.askBox.choose(0); w.write(); r.editor->dismissContainedPanel(); const auto text = [&] { std::string s; r.p.requestSequenceReset(); for (const auto& [t, m] : r.listen(8.0)) if (m.isNoteOn()) s += std::to_string(int(t * 9600.0)) + ":" + std::to_string(m.getNoteNumber()) + " "; return s; }; const auto a = text(), b = text(); CHECK(a == b && a.size() > 200, "the same every time"); }
}

// g: a bass line never makes the chords go silent
// ---------------------------------------------------------------------------------------------------------------
// What a synth holds down: one key per channel and note. Whoever ends it, ends it.
struct Held { int note; double at, end; int channel; };
static std::vector<Held> heldKeys(const std::vector<std::pair<double, juce::MidiMessage>>& heard, double beats)
{
    std::vector<Held> out; std::map<std::pair<int, int>, double> down;
    const auto up = [&](std::pair<int, int> key, double t) { if (const auto it = down.find(key); it != down.end()) { if (t > it->second) out.push_back({ key.second, it->second, t, key.first }); down.erase(it); } };
    for (const auto& [t, m] : heard)
    {
        if (m.isController() && (m.getControllerNumber() == 120 || m.getControllerNumber() == 123)) { const auto all = down; for (const auto& d : all) if (d.first.first == m.getChannel()) up(d.first, t); }
        if (!m.isNoteOnOrOff()) continue;
        const auto key = std::make_pair(m.getChannel(), m.getNoteNumber()); up(key, t); if (m.isNoteOn()) down[key] = t;
    }
    const auto all = down; for (const auto& d : all) up(d.first, beats);
    return out;
}
static bool holds(const std::vector<Held>& keys, int channel, int note, double t) { return std::any_of(keys.begin(), keys.end(), [&](const Held& k) { return k.note == note && k.channel == channel && k.at <= t && k.end > t; }); }
// How much of `wanted` is missing in `real`, in beats.
static double missingBeats(const std::vector<Held>& wanted, const std::vector<Held>& real, int* cut = nullptr)
{
    double lost = 0.0; constexpr double grid = 1.0 / 32.0;
    for (const auto& w : wanted) { double here = 0.0; for (double t = w.at + grid * 0.5; t < w.end - grid * 0.5; t += grid) if (!holds(real, w.channel, w.note, t)) here += grid; lost += here; if (cut != nullptr && here > 0.12) ++*cut; }
    return lost;
}
static double lengthOf(const std::vector<Held>& keys) { double sum = 0.0; for (const auto& k : keys) sum += k.end - k.at; return sum; }
static std::vector<Held> alone(const juce::MemoryBlock& song, bool chords, double beats)
{
    Rig q; q.p.setStateInformation(song.getData(), int(song.getSize()));
    if (chords) { q.p.setChordPlayMode(1); for (int i = 0; i < 128; ++i) q.p.setStepEnabled(i, false); } else { q.p.setChordPlayMode(0); q.p.setChordPriority(false); }
    q.p.requestSequenceReset(); return heldKeys(q.listen(beats), beats);
}
static juce::String songMemory(int genre, bool strums, int seed) { return "v=1\nseed=" + juce::String(seed) + "\ngenre=" + juce::String(genre + 1) + "\nperformer=1\nkey=" + juce::String(1 + genre * 5 % 12) + "\nscale=" + juce::String(2 + genre % 2) + "\nstrums=" + juce::String(strums ? 1 : 0) + "\nbassNote=1\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,"; }
static void theBassline()
{
    double chordTime = 0.0, chordLost = 0.0, lineTime = 0.0, lineLost = 0.0; int songs = 0, cut = 0, quiet = 0, worst = 0; juce::String where;
    for (int way = 0; way < 4; ++way) for (int genre : { 0, 3, 7, 11, 16, 21 }) for (bool strums : { false, true })
    {   // 0 = RHYTHM: BASS LINE, 1 = COMPOSITION: BOTH, 2 = COMPOSITION: MY CHORD LANE, 3 = COMPOSITION: BASS ONLY, for the chords that are in the lane already
        forget(); Composer c(songMemory(genre, strums, genre + 3)); auto& p = c.r.p; auto& e = *c.r.editor; c.press("APPLY"); pump(5); CHECK(p.getChordLaneShown(), "chords are written"); const juce::String name = "way " + juce::String(way) + ", genre " + juce::String(genre) + (strums ? ", strums: " : ", blocks: ");
        p.requestSequenceReset(); const auto first = heldKeys(c.r.listen(16.0), 16.0); CHECK(lengthOf(first) > 16.0, name << "the chords are heard");
        if (way == 0)
        {
            e.dismissContainedPanel(); pump(5); auto& w = rhythm(c.r); w.stopTimer(); for (auto& l : w.lanes) if (l.lane.row == 1 || l.lane.row == 4) l.ticked = true; w.changed(); c.r.press("BASS LINE", "REROLL"); CHECK(w.writesLine(), name << "a line"); w.write(); e.dismissContainedPanel(); pump(5);
        }
        else
        {
            c.press("4  MELODY"); c.panel().setMoreTools(0); c.press("BASS LINE"); if (way == 1) c.press("BOTH"); else { c.press("BASS ONLY"); c.panel().follow(way == 2); CHECK(c.panel().overLaneNow() == (way == 2), name << "it follows the right chords"); }
            c.press("APPLY"); pump(5); if (c.panel().askBox.open()) { c.panel().askBox.choose(0); pump(5); } CHECK(e.lanesHoldLine(c.panel().result), name << "the line is written"); e.dismissContainedPanel(); pump(5);
        }
        CHECK(!e.chordsRest() && p.getChordPlayMode() == 1, name << "chords and bass play together"); const auto song = songOf(p); p.requestSequenceReset(); const auto real = heldKeys(c.r.listen(16.0), 16.0); const auto chords = alone(song, true, 16.0), line = alone(song, false, 16.0); ++songs; CHECK(!line.empty(), name << "there is a line");
        int here = 0; const double lost = missingBeats(chords, real, &here), lostLine = missingBeats(line, real); chordTime += lengthOf(chords); chordLost += lost; lineTime += lengthOf(line); lineLost += lostLine; cut += here; if (lost > lengthOf(chords) * 0.9) ++quiet; if (here > worst) { worst = here; where = name; }
        CHECK(lost < 0.02 * lengthOf(chords), name << "chords are silent for " << lost << " of " << lengthOf(chords) << " beats, " << here << " notes cut off"); CHECK(lostLine < 0.02 * lengthOf(line), name << "the line is silent for " << lostLine << " of " << lengthOf(line) << " beats");
    }
    std::cout << songs << " bass lines: chords silent " << 100.0 * chordLost / chordTime << "% of their time (" << cut << " notes cut off, " << quiet << " songs without any chord; worst: " << where << worst << "), the line " << 100.0 * lineLost / lineTime << "%\n";
    {   // other chords in the lane: only the bass plays, as BASS ONLY says, and the window tells you so
        forget(); Composer c(songMemory(0, false, 3)); auto& p = c.r.p; auto& e = *c.r.editor; c.press("APPLY"); pump(5); c.press("4  MELODY"); c.panel().setMoreTools(0); c.press("BASS LINE"); c.press("BASS ONLY"); c.panel().follow(false);
        std::array<int, P::maxChordNotes> n {}; n.fill(-1); n[0] = 54; n[1] = 58; n[2] = 61; for (int s = 0; s < p.getChordLaneLength(); ++s) p.setChordNotes(s, n, 3); c.press("APPLY"); pump(5); if (c.panel().askBox.open()) { c.panel().askBox.choose(0); pump(5); }
        CHECK(e.chordsRest() && p.getChordPlayMode() == 0 && !p.getChordPriority(), "other chords rest"); CHECK(c.panel().message.contains("CHORD lane rests"), "and it says so: " << c.panel().message); CHECK(p.getChordNoteCount(0) == 3 && p.getChordNote(0, 0) == 54, "they are still there"); e.setChordMode(2); CHECK(!e.chordsRest() && p.getChordPlayMode() == 1, "BOTH brings them back");
        c.press("MELODY"); c.press("MELODY ONLY"); c.press("APPLY"); pump(5); if (c.panel().askBox.open()) { c.panel().askBox.choose(0); pump(5); } CHECK(e.chordsRest(), "a melody: as before");
    }
    // while the song plays: how long is it quiet after you write the line?
    for (int way : { 0, 1 }) for (bool strums : { false, true })
    {
        forget(); Composer c(songMemory(3, strums, 5)); auto& p = c.r.p; auto& e = *c.r.editor; c.press("APPLY"); pump(5); if (way == 0) { e.dismissContainedPanel(); pump(5); }
        std::vector<std::pair<double, juce::MidiMessage>> heard; juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; c.r.head.info.setBpm(120.0); c.r.head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); c.r.head.info.setIsPlaying(true); p.requestSequenceReset();
        for (int b = 0; b < 800; ++b)
        {
            if (b == 265) { if (way == 0) { auto& w = rhythm(c.r); w.stopTimer(); for (auto& l : w.lanes) if (l.lane.row == 1 || l.lane.row == 4) l.ticked = true; w.changed(); c.r.press("BASS LINE", "REROLL"); w.write(); } else { c.press("4  MELODY"); c.panel().setMoreTools(0); c.press("BASS LINE"); c.press("BOTH"); c.press("APPLY"); pump(5); } }
            c.r.head.info.setPpqPosition(b * 0.02); midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) heard.push_back({ b * 0.02 + m.samplePosition / 24000.0, m.getMessage() });
        }
        const auto real = heldKeys(heard, 16.0), chords = alone(songOf(p), true, 16.0); double quietFor = 0.0; for (double t = 5.35; t < 8.0; t += 0.02) { bool wanted = false, any = false; for (const auto& k : chords) if (k.at + 0.05 < t && k.end - 0.05 > t) { wanted = true; any = any || holds(real, k.channel, k.note, t); } if (wanted && !any) quietFor += 0.02; }
        std::cout << (way == 0 ? "RHYTHM" : "COMPOSITION") << (strums ? ", strums" : ", blocks") << ": written while it plays, the chords are quiet for " << quietFor << " beats\n"; CHECK(quietFor < 0.15, "the chord goes on: " << quietFor);
    }
}

// h: random songs in which chords, line, strum, rolls and the old bass meet on the same keys. No note may hang, start twice, or end before it began.
static void theKeys()
{
    int songs = 0, notes = 0, shared = 0; juce::Random dice(2410);
    for (int round = 0; round < 260; ++round)
    {
        P p; FakePlayHead head; p.setPlayHead(&head); p.prepareToPlay(48000.0, 4096); p.setChordLaneShown(true); p.setChordPlayMode(dice.nextInt(4) == 0 ? 0 : 1); p.setChordPriority(dice.nextBool()); p.setStrumShown(true); p.setStrumLinked(dice.nextBool());
        p.setOutputMode(dice.nextInt(5) == 0 ? dice.nextInt(4) : 0); p.setChordLaneLength(1 + dice.nextInt(6)); p.setChordLaneDivision(1 + dice.nextInt(5)); p.setLaneDivision(0, dice.nextInt(4)); p.setStrumHumanise(dice.nextInt(101));
        const int low = 40 + dice.nextInt(8);
        for (int s = 0; s < 6; ++s) { std::array<int, P::maxChordNotes> n {}; n.fill(-1); const int count = dice.nextInt(5); for (int v = 0; v < count; ++v) n[size_t(v)] = low + dice.nextInt(14); std::sort(n.begin(), n.begin() + count); p.markChordRecordedInCurrentKey(s); p.setChordNotes(s, n, int(std::unique(n.begin(), n.begin() + count) - n.begin())); p.setStrumStep(s, dice.nextInt(3) == 0 ? 0 : dice.nextInt(40)); }
        for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, dice.nextInt(3) > 0); p.setLaneValue(1, i, dice.nextInt(14) * 10); p.setLaneValue(4, i, -1 + dice.nextInt(2)); p.setLaneValue(3, i, dice.nextInt(5) == 0 ? 100 : 5 + dice.nextInt(95)); p.setPitchCellEnabled(i, dice.nextInt(6) > 0); }
        if (dice.nextInt(3) == 0) { const int row = p.addOptionalLane(rollType); p.setRatchet({ true, dice.nextInt(4), dice.nextInt(5), dice.nextInt(4), dice.nextBool(), dice.nextBool() }); for (int i = 0; i < 16; ++i) p.setLaneValue(row, i, dice.nextInt(3) == 0 ? dice.nextInt(17) : 0); }
        if (dice.nextInt(4) == 0) { PnordeBassLines::Wish w; w.idea = dice.nextInt(PnordeBassLines::ideaCount); PnordeBassLines::Song song; const auto lane = PnordeBassLines::write(song, w).lane; for (int i = 0; i < 128; ++i) p.setBassCell(i, lane.cells[size_t(i)]); p.setBassLowest(low - 4); p.setBassOn(true); }
        head.info.setBpm(60.0 + dice.nextInt(140)); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); const double perSample = *head.info.getBpm() / 60.0 / 48000.0; static constexpr int sizes[] { 64, 128, 480, 512, 1024, 2048, 4096 }; const int fixed = sizes[dice.nextInt(7)]; const bool wobbly = dice.nextInt(4) == 0;
        std::map<int, int> down; std::set<int> mine; const bool keys = dice.nextInt(3) == 0; p.setKeysThru(keys); juce::String wrong; double beat = 0.0; int last = 0; juce::MidiBuffer midi; juce::AudioBuffer<float> audio(2, 4096);
        const auto take = [&] { last = 0; for (const auto m : midi) { const auto msg = m.getMessage(); if (m.samplePosition < last && wrong.isEmpty()) wrong = "not in order"; last = m.samplePosition; if (!msg.isNoteOnOrOff()) continue; /* a synth that does not listen to "all notes off" */ auto& d = down[msg.getChannel() * 128 + msg.getNoteNumber()]; if (msg.isNoteOn()) { ++notes; if (d > 0 && wrong.isEmpty()) wrong = "key " + juce::String(msg.getNoteNumber()) + " goes down twice at beat " + juce::String(beat, 3); d = 1; } else d = 0; } };
        while (beat < 12.0)
        {
            const int n = wobbly ? 16 + dice.nextInt(2000) : fixed; head.info.setIsPlaying(true); head.info.setPpqPosition(beat); midi.clear(); audio.setSize(2, n, false, false, true); if (keys && dice.nextInt(6) == 0) { const int k = low + dice.nextInt(12); if (mine.erase(k) > 0) midi.addEvent(juce::MidiMessage::noteOff(1, k), n / 2); else { mine.insert(k); midi.addEvent(juce::MidiMessage::noteOn(1, k, juce::uint8(90)), n / 3); } } p.processBlock(audio, midi); take(); beat += n * perSample;
            if (dice.nextInt(400) == 0) p.requestFreshNotes(); if (dice.nextInt(500) == 0) p.requestMidiPanic(); if (dice.nextInt(500) == 0) p.setChordPlayMode(1 - p.getChordPlayMode()); if (dice.nextInt(900) == 0) p.setOutputMode(dice.nextInt(4)); if (dice.nextInt(500) == 0) beat = double(dice.nextInt(12));
            int held = 0; for (const auto& d : down) held += d.second; shared += held;
        }
        head.info.setIsPlaying(false); for (int i = 0; i < 4; ++i) { midi.clear(); if (i == 1) for (int k : mine) midi.addEvent(juce::MidiMessage::noteOff(1, k), 0); p.processBlock(audio, midi); take(); } int hang = 0; for (const auto& d : down) hang += d.second;
        CHECK(hang == 0, "round " << round << ": " << hang << " keys hang"); CHECK(wrong.isEmpty(), "round " << round << ": " << wrong); ++songs;
    }
    std::cout << songs << " random songs, " << notes << " notes: none hangs, none starts twice\n"; CHECK(shared > 0, "keys were held");
    // PANIC, a new line, another song: every key that is down gets its own note-off
    for (int way = 0; way < 3; ++way) for (int mode = 0; mode < 2; ++mode)
    {
        P p; FakePlayHead head; p.setPlayHead(&head); p.prepareToPlay(48000.0, 480); p.setChordLaneShown(true); p.setChordPlayMode(mode); p.setChordLaneLength(1); p.setChordLaneDivision(6); std::array<int, P::maxChordNotes> n {}; n.fill(-1); n[0] = 49; n[1] = 56; n[2] = 61; p.markChordRecordedInCurrentKey(0); p.setChordNotes(0, n, 3);
        for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, i == 0); p.setLaneValue(3, i, 100); } p.setLaneDivision(0, 5); P other; const auto song = songOf(other);
        std::set<int> down; juce::MidiBuffer midi; juce::AudioBuffer<float> audio(2, 480); head.info.setBpm(120.0); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); double beat = 0.0;
        const auto go = [&](int blocks) { for (int i = 0; i < blocks; ++i) { head.info.setIsPlaying(true); head.info.setPpqPosition(beat); midi.clear(); p.processBlock(audio, midi); beat += 0.02; for (const auto m : midi) { const auto msg = m.getMessage(); if (msg.isNoteOn()) { CHECK(down.insert(msg.getNoteNumber()).second, "way " << way << ": key " << msg.getNoteNumber() << " goes down twice"); } else if (msg.isNoteOff()) down.erase(msg.getNoteNumber()); } } };
        go(10); const auto before = down.size(); CHECK(before >= 3, "way " << way << " mode " << mode << ": the chord sounds, " << before); if (way == 0) p.requestMidiPanic(); else if (way == 1) p.requestFreshNotes(); else p.setStateInformation(song.getData(), int(song.getSize()));
        go(2); if (way == 2) CHECK(down.count(49) == 0 && down.count(56) == 0 && down.count(61) == 0, "mode " << mode << ": the chord of the old song is still down"); if (way == 1 && mode == 1) CHECK(down.count(49) + down.count(56) + down.count(61) == 3, "the chord goes on: " << down.size());
        head.info.setIsPlaying(false); midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) if (m.getMessage().isNoteOff()) down.erase(m.getMessage().getNoteNumber()); CHECK(down.empty(), "way " << way << " mode " << mode << ": " << down.size() << " keys hang after STOP");
    }
}

static void pictures(const juce::File& folder)
{
    const int wildStyle = hardcoreStyle();
    for (int theme : { 0, 1, 2, 5 }) for (int dark : { 0, 75 })
    {
        forget(); Rig r(theme); auto& e = *r.editor; auto& p = r.p; const int row = ratchet(r), channel = p.addOptionalLane(int(PnordeLane::Type::midiChannel)), macro = p.addOptionalLane(0), pan = p.addOptionalLane(int(PnordeLane::Type::pan)), pedal = p.addOptionalLane(int(PnordeLane::Type::sustain)); p.setChordLaneShown(true); p.setProgramLaneEnabled(true); p.setExperimentalLightsEnabled(true); p.setDarknessPercent(dark);
        static constexpr int some[] { 4, 0, 8, 3, 32, 0, 128, 6, 16, 2, 0, 64, 24, 0, 12, 5 }; auto s = p.getRatchet(); s.open = true; p.setRatchet(s); for (int i = 0; i < 16; ++i) { p.setLaneValue(row, i, some[i]); p.setLaneValue(channel, i, 1 + i); p.setLaneValue(macro, i, 6 * i); p.setLaneValue(pan, i, 8 * i); p.setLaneValue(pedal, i, i % 3 == 0 ? 100 : 0); p.setLaneValue(2, i, 100 - 5 * i); p.setProgramLaneValue(i, i % 4 == 0 ? 1 + i / 4 : 0); }
        Q::Own o; o.loud = Q::buildUp + 1; o.pitch = Q::climb; p.setRatchetCell(8, o); o.mutes = 0xcccc; p.setRatchetCell(12, o); e.setSize(1500, 1150); showRow(e, row); p.setLaneDivision(row, 2); play(r, 37); const auto c = e.cell(row, 2); e.motion.on = false; e.mouseMove(at(e, c.getCentre().translated(12.0f, 14.0f), {}, 0)); e.lane[size_t(row)].stepPhase = 0.4f; save(picture(e), folder, "lanes_" + juce::String(theme) + "_" + juce::String(dark));
        e.scrollY = e.targetScrollY = e.maxScroll(); e.resized(); save(picture(e), folder, "lower_" + juce::String(theme) + "_" + juce::String(dark));
    }
    for (int theme : { 0, 1, 5 })
    {
        forget(); Rig r(theme); auto& w = rhythm(r); choose(w, wildStyle); save(w.createComponentSnapshot(w.getLocalBounds()), folder, "ask_new_" + juce::String(theme)); w.askBox.choose(0); w.write(); save(w.createComponentSnapshot(w.getLocalBounds()), folder, "wild_" + juce::String(theme)); r.editor->dismissContainedPanel(); r.p.setExperimentalLightsEnabled(true); r.p.setDarknessPercent(75); showRow(*r.editor, lastRatchet(r.p)); play(r, 23); save(picture(*r.editor), folder, "after_" + juce::String(theme));
        Rig q(theme); ratchet(q); auto& v = rhythm(q); choose(v, wildStyle); save(v.createComponentSnapshot(v.getLocalBounds()), folder, "ask_unlock_" + juce::String(theme));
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
    if (wanted("a")) theCog();
    if (wanted("b")) theLight();
    if (wanted("c")) theQuestion();
    if (wanted("d")) theMemory();
    if (wanted("e")) theRolls();
    if (wanted("f")) theSound();
    if (wanted("g")) theBassline();
    if (wanted("h")) theKeys();
    if (failures == 0) std::cout << "PASS: v0.24.1 wild ratchet\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
