// ============================================================================
// PNORDE developer tool: performance audit (v0.13.0)
// ============================================================================
// Times the three places a plug-in can be slow, without a host:
//   AUDIO  processBlock at 48 kHz / 128 samples: average, slowest 1 %, slowest,
//          and how many times it asked Windows for memory (must be 0: memory
//          requests can stall the audio thread and cause crackles).
//   DRAW   one full repaint and one lane-only repaint of the editor.
//   OPEN   building the editor, its windows, menus, and COMPOSITION's maths.
//   PLAY   what is redrawn 30 times a second, compared with a complete repaint:
//          a difference is a drawing bug. Also with PLAY and HEAR IT running.
// Usage: PnordePerfAudit          everything (about a minute)
//        PnordePerfAudit --windows only PLAY in COMPOSITION and HEAR IT in EXPRESS
// ============================================================================
#include <JuceHeader.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <new>
#include <string>
#include <vector>
#define _ALLOW_KEYWORD_MACROS
#define private public      // developer tool only
#include "../Source/PluginEditor.h"
#include "../Source/PnordeLights.h"
#include "../Source/PnordeBand.h"
#include "../Source/PnordeStrum.h"
#undef private
#define NOMINMAX
#include <windows.h>        // last: it defines words like "small"

// Count heap requests made by THIS thread while 'counting' is on.
static thread_local bool counting = false;
static std::atomic<long> heapCalls { 0 };
void* operator new(std::size_t n)
{
    if (counting) heapCalls.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(n > 0 ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

namespace
{
double now() { return juce::Time::getMillisecondCounterHiRes(); }
class FakePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return info; }
    PositionInfo info;
};
struct Rig
{
    FakePlayHead head;
    PolyrhythmMIDIProcessor p;
    double ppq = 0.0; juce::int64 samples = 0;
    Rig() { p.setPlayHead(&head); p.setRateAndBufferSizeDetails(48000.0, 128); p.prepareToPlay(48000.0, 128); }
    void block(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi, bool playing)
    {
        head.info.setIsPlaying(playing);
        head.info.setBpm(140.0);
        head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
        head.info.setPpqPosition(ppq);
        head.info.setTimeInSamples(samples);
        midi.clear();
        p.processBlock(audio, midi);
        if (playing) { ppq += 128.0 * 140.0 / (60.0 * 48000.0); samples += 128; }
    }
};
void audio(const char* name, Rig& r, bool playing)
{
    juce::AudioBuffer<float> buffer(2, 128);
    juce::MidiBuffer midi; midi.ensureSize(65536);
    for (int i = 0; i < 2000; ++i) r.block(buffer, midi, playing);   // warm up
    std::vector<double> us; us.reserve(24000);
    long events = 0;
    heapCalls = 0;
    for (int i = 0; i < 24000; ++i)    // 64 seconds of music
    {
        const double a = now();
        counting = true;
        r.block(buffer, midi, playing);
        counting = false;
        us.push_back((now() - a) * 1000.0);
        events += midi.getNumEvents();
    }
    double sum = 0; for (double v : us) sum += v;
    std::sort(us.begin(), us.end());
    const double budget = 128.0 / 48000.0 * 1.0e6;
    std::printf("AUDIO %-34s avg %7.2f us (%.3f %% of a core)  p99 %7.2f  max %7.2f  events %6ld  heap calls %ld\n",
                name, sum / us.size(), 100.0 * sum / us.size() / budget, us[us.size() * 99 / 100], us.back(), events, heapCalls.load());
    std::fflush(stdout);
}
void addAllLanes(PolyrhythmMIDIProcessor& p)
{
    using T = PnordeLane::Type;
    for (int type = 0; type < 32; ++type)
    {
        juce::ignoreUnused(T::pan);
        if (p.addOptionalLane(type) < 0) continue;
    }
    for (int row = 0; row < 21; ++row)
    {
        if (row >= 7 && !p.isOptionalLaneEnabled(row)) continue;
        p.setLaneTiming(row, 0); p.setLaneDivision(row, 0); p.setLaneLength(row, 16 + row);
        for (int s = 0; s < 64; ++s) p.setLaneValue(row, s, row == 1 ? (s * 7 % 24) * 10 - 120 : (s * 37) % 101);
    }
}
void addChords(PolyrhythmMIDIProcessor& p)
{
    p.setChordLaneShown(true); p.setChordLaneLength(4); p.setChordLaneDivision(5); p.setChordPlayMode(1);
    const int roots[] { 45, 41, 48, 43 };
    for (int s = 0; s < 4; ++s)
    {
        std::array<int, PnordeChordMemory::maxNotes> n {}; n.fill(-1);
        const int shape[] { 0, 7, 12, 15, 19, 24 };
        for (int v = 0; v < 6; ++v) n[size_t(v)] = roots[s] + shape[v];
        p.setChordNotes(s, n, 6);
        p.setStrumStep(s, PnordeStrum::pack(PnordeStrum::findPattern("FOLK", PnordeStrum::guitar), -1));
    }
    p.setStrumHumanise(40);
}
double best(int n, const std::function<void()>& f)
{
    double b = 1.0e9;
    for (int i = 0; i < n; ++i) { const double a = now(); f(); b = std::min(b, now() - a); }
    return b;
}
void draw(const char* name, PolyrhythmMIDIEditor& e)
{
    juce::Image image(juce::Image::ARGB, e.getWidth(), e.getHeight(), true);
    const auto paint = [&](juce::Rectangle<int> area)
    {
        juce::Graphics g(image);
        g.reduceClipRegion(area);
        e.paintEntireComponent(g, true);
    };
    for (int i = 0; i < 3; ++i) e.timerCallback();
    const auto lane = juce::Rectangle<int>(0, juce::roundToInt(e.getHeight() * 0.265f) - 10, e.getWidth(), juce::roundToInt(e.getHeight() * 0.12f));
    std::printf("DRAW  %-34s full %6.2f ms   one lane %6.2f ms\n", name,
                best(12, [&] { paint(e.getLocalBounds()); }), best(12, [&] { paint(lane); }));
    std::fflush(stdout);
}

// Records every area the editor asks to redraw, like a window would.
struct Recorder final : juce::CachedComponentImage
{
    juce::RectangleList<int>& dirty; juce::Component& owner;
    Recorder(juce::RectangleList<int>& d, juce::Component& c) : dirty(d), owner(c) {}
    void paint(juce::Graphics& g) override { owner.paintEntireComponent(g, true); }
    bool invalidateAll() override { dirty.clear(); dirty.add(owner.getLocalBounds()); return false; }
    bool invalidate(const juce::Rectangle<int>& area) override { dirty.add(area.getIntersection(owner.getLocalBounds())); return false; }
    void releaseResources() override {}
};
// Plays music and keeps one picture up to date ONLY through those areas, then
// compares it with a complete redraw. Any visible difference is a drawing bug.
// With --pictures FOLDER the worst moment is saved: "_kept" is what the screen would show,
// "_right" what it should show.
juce::File pictures;
int redrawCheck(const char* name, Rig& r, PolyrhythmMIDIEditor& e, int ticks, bool mouse = false, const std::function<void()>& letTimePass = {})
{
    juce::RectangleList<int> dirty;
    e.setCachedComponentImage(new Recorder(dirty, e));
    juce::Image kept(juce::Image::RGB, e.getWidth(), e.getHeight(), true, juce::SoftwareImageType()), whole(juce::Image::RGB, e.getWidth(), e.getHeight(), true, juce::SoftwareImageType());
    juce::AudioBuffer<float> buffer(2, 128); juce::MidiBuffer midi; midi.ensureSize(65536);
    double partial = 0, full = 0, area = 0; int counted = 0, bad = 0, worst = 0; juce::Point<int> where;
    juce::Image keptThen, wholeThen;
    dirty.add(e.getLocalBounds());
    for (int t = 0; t < ticks; ++t)
    {
        for (int b = 0; b < 12; ++b) r.block(buffer, midi, true);      // 1/30 second
        if (letTimePass) letTimePass(); else e.timerCallback();
        if (mouse)      // wander over everything: cells, numbers, headers, page buttons, the strip
        {
            const auto when = juce::Time::getCurrentTime();
            const juce::Point<float> at(e.getWidth() * (0.03f + 0.95f * std::fmod(float(t) * 0.0371f, 1.0f)), e.getHeight() * (0.12f + 0.79f * std::fmod(float(t) * 0.0713f, 1.0f)));
            e.mouseMove(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &e, &e, when, at, when, 0, false));
        }
        dirty.consolidate();
        double a = now();
        { juce::Graphics g(kept); if (g.reduceClipRegion(dirty)) e.paintEntireComponent(g, true); }
        const double took = now() - a;
        a = now();
        { juce::Graphics g(whole); e.paintEntireComponent(g, true); }
        const double wholeTook = now() - a;
        juce::int64 pixels = 0; for (const auto& d : dirty) pixels += juce::int64(d.getWidth()) * d.getHeight();
        if (t >= 10)
        {
            partial += took; full += wholeTook; area += double(pixels) / (double(e.getWidth()) * e.getHeight()); ++counted;
            juce::Image::BitmapData x(kept, juce::Image::BitmapData::readOnly), y(whole, juce::Image::BitmapData::readOnly);
            int wrong = 0;
            for (int row = 0; row < e.getHeight(); ++row)
            {
                const auto* p = x.getLinePointer(row); const auto* q = y.getLinePointer(row);
                for (int c = 0; c < e.getWidth(); ++c, p += x.pixelStride, q += y.pixelStride)
                {
                    const int d = juce::jmax(std::abs(p[0] - q[0]), std::abs(p[1] - q[1]), std::abs(p[2] - q[2]));
                    if (d > 20) { ++wrong; if (wrong > worst) where = { c, row }; }
                }
            }
            if (wrong > 0) ++bad;
            if (wrong > worst && pictures != juce::File()) { keptThen = kept.createCopy(); wholeThen = whole.createCopy(); }
            worst = juce::jmax(worst, wrong);
        }
        dirty.clear();
    }
    e.setCachedComponentImage(nullptr);
    for (const auto& [ending, image] : { std::pair<const char*, juce::Image*> { "_kept.png", &keptThen }, { "_right.png", &wholeThen } })
        if (image->isValid())
        {
            juce::FileOutputStream file(pictures.getChildFile(juce::String(name).replaceCharacters(" ,", "__") + ending));
            if (file.openedOk()) { file.setPosition(0); file.truncate(); juce::PNGImageFormat().writeImageToStream(*image, file); }
        }
    std::printf("PLAY  %-34s redraw %6.2f ms (whole window %6.2f)  area %4.1f %%  frames with a visible difference %d of %d (worst %d pixels near %d,%d)\n",
                name, partial / counted, full / counted, 100.0 * area / counted, bad, counted, worst, where.x, where.y);
    std::fflush(stdout);
    return bad;
}
// Timers only run while Windows hands out messages.
void letTimersRun(int ms)
{
    for (const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(ms); juce::Time::getMillisecondCounter() < end; Sleep(2))
    { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } }
}
// v0.24.0  --layers: what one new HPPD picture costs, drawn directly and in layers, and one picture of a window that glides.
struct Holder final : juce::Component { explicit Holder(PolyrhythmMIDIEditor& e) { setSize(e.getWidth(), e.getHeight()); addAndMakeVisible(e); e.setTopLeftPosition(0, 0); } ~Holder() override { removeAllChildren(); } };
// What one drawing command costs (thousandths of a millisecond).
void commands()
{
    juce::Image image(juce::Image::ARGB, 1720, 1080, true); image.setBackupEnabled(false);
    const auto t = [&](const char* name, int many, const std::function<void(juce::Graphics&, int)>& f)
    { double best_ = 1e9; for (int r = 0; r < 12; ++r) { const double a = now(); { juce::Graphics g(image); juce::RectangleList<int> clip; for (int k = 0; k < 24; ++k) clip.add(20 + (k % 8) * 180, 100 + (k / 8) * 200, 90, 120); g.reduceClipRegion(clip); for (int i = 0; i < many; ++i) f(g, i); } best_ = juce::jmin(best_, now() - a); } std::printf("  %-46s %7.2f\n", name, 1000.0 * best_ / many); std::fflush(stdout); };
    const auto box = [](int i) { return juce::Rectangle<float>(30.0f + float(i % 8) * 180.0f, 110.0f + float((i / 8) % 3) * 200.0f, 53.0f, 36.0f); };
    const auto hue = [](int i) { return juce::Colour(0xff40a0c0).withAlpha(0.3f + float(i % 60) * 0.01f); };
    t("fillRect", 400, [&](juce::Graphics& g, int i) { g.setColour(hue(i)); g.fillRect(box(i)); });
    t("fillRoundedRectangle", 400, [&](juce::Graphics& g, int i) { g.setColour(hue(i)); g.fillRoundedRectangle(box(i), 3.0f); });
    t("drawRoundedRectangle", 400, [&](juce::Graphics& g, int i) { g.setColour(hue(i)); g.drawRoundedRectangle(box(i), 3.0f, 1.0f); });
    t("fillPath, a triangle", 400, [&](juce::Graphics& g, int i) { juce::Path p; const auto b = box(i); p.addTriangle(b.getX(), b.getY(), b.getRight(), b.getY(), b.getCentreX(), b.getBottom()); g.setColour(hue(i)); g.fillPath(p); });
    t("strokePath, chamfer", 400, [&](juce::Graphics& g, int i) { g.setColour(hue(i)); g.strokePath(PnordeStyle::chamfer(box(i), 6.0f), juce::PathStrokeType(1.2f)); });
    t("brackets", 400, [&](juce::Graphics& g, int i) { PnordeStyle::brackets(g, box(i), hue(i), 7.0f, 1.5f); });
    t("laser", 400, [&](juce::Graphics& g, int i) { PnordeStyle::laser(g, box(i), 0.01f * float(i % 100), hue(i), 0.8f); });
    t("cellHalo", 400, [&](juce::Graphics& g, int i) { PnordeLights::cellHalo(g, box(i), hue(i), 0.2f + 0.007f * float(i % 100), 0.4f, 0.8f); });
    t("one gradient, 53 x 36", 400, [&](juce::Graphics& g, int i) { juce::ColourGradient c(juce::Colours::red.withAlpha(0.5f), 0.0f, 0.0f, juce::Colours::red.withAlpha(0.0f), 1.0f, 0.0f, true); juce::FillType f(c); const auto b = box(i); f.setOpacity(0.5f); g.setFillType(f.transformed(juce::AffineTransform::scale(30.0f).translated(b.getCentreX(), b.getCentreY()))); g.fillRect(b); });
    t("fillEllipse, 150 wide", 400, [&](juce::Graphics& g, int i) { g.setColour(hue(i)); g.fillEllipse(box(i).withSizeKeepingCentre(150.0f, 150.0f)); });
    t("cellBackdrop", 400, [&](juce::Graphics& g, int i) { PnordeLights::cellBackdrop(g, box(i), hue(i), 0.4f, 0.5f, true); });
    t("PnordeText::draw, 2 letters", 400, [&](juce::Graphics& g, int i) { g.setFont(PnordeFonts::mono(12.0f, true)); g.setColour(hue(i)); PnordeText::draw(g, juce::String(10 + i % 16), box(i).toNearestInt(), juce::Justification::centred, false); });
    t("setFont only", 400, [&](juce::Graphics& g, int) { g.setFont(PnordeFonts::mono(12.0f, true)); });
    t("vertical gradient, fillRect", 400, [&](juce::Graphics& g, int i) { const auto b = box(i); g.setGradientFill(juce::ColourGradient(hue(i), 0.0f, b.getY(), juce::Colours::black, 0.0f, b.getBottom(), false)); g.fillRect(b); });
    t("save, clip, restore", 400, [&](juce::Graphics& g, int i) { const juce::Graphics::ScopedSaveState s(g); g.reduceClipRegion(box(i).toNearestInt()); });
    t("save, exclude, restore", 400, [&](juce::Graphics& g, int i) { const juce::Graphics::ScopedSaveState s(g); g.excludeClipRegion(box(i).toNearestInt()); });
}
// one call for each picture, and seven: what is slow only the first time?
void pieces()
{
    juce::Image image(juce::Image::ARGB, 1720, 1080, true); image.setBackupEnabled(false);
    const auto t = [&](const char* name, const std::function<void(juce::Graphics&, int)>& f)
    {
        double one = 1e9, seven = 1e9;
        for (int r = 0; r < 60; ++r) for (const int many : { 1, 7 }) { const double a = now(); { juce::Graphics g(image); g.reduceClipRegion(300, 100, 60, 900); for (int i = 0; i < many; ++i) f(g, i); } (many == 1 ? one : seven) = juce::jmin(many == 1 ? one : seven, now() - a); }
        std::printf("  %-46s once %6.3f   7 times %6.3f ms\n", name, one, seven); std::fflush(stdout);
    };
    const auto lane = [](int i) { return juce::Rectangle<float>(40.0f, 110.0f + float(i) * 119.0f, 1620.0f, 107.0f); };
    const juce::Colour paper(0xff202428), hue(0xff40a0c0);
    const auto down = [&](int i) { return juce::ColourGradient(paper.brighter(0.05f).withAlpha(0.66f), 40.0f, lane(i).getY(), paper.darker(0.05f).withAlpha(0.56f), 40.0f, lane(i).getBottom(), false); };
    t("nothing", [](juce::Graphics&, int) {});
    t("fillRect", [&](juce::Graphics& g, int i) { g.setColour(hue); g.fillRect(lane(i)); });
    t("fillRect with gradient", [&](juce::Graphics& g, int i) { g.setGradientFill(down(i)); g.fillRect(lane(i)); });
    t("chamfer only", [&](juce::Graphics&, int i) { const auto p = PnordeStyle::chamfer(lane(i), PnordeStyle::panelCut); juce::ignoreUnused(p); });
    t("fillPath chamfer", [&](juce::Graphics& g, int i) { g.setColour(hue); g.fillPath(PnordeStyle::chamfer(lane(i), PnordeStyle::panelCut)); });
    t("fillPath chamfer with gradient", [&](juce::Graphics& g, int i) { g.setGradientFill(down(i)); g.fillPath(PnordeStyle::chamfer(lane(i), PnordeStyle::panelCut)); });
    t("strokePath chamfer", [&](juce::Graphics& g, int i) { g.setColour(hue); g.strokePath(PnordeStyle::chamfer(lane(i), PnordeStyle::panelCut), juce::PathStrokeType(1.0f)); });
    t("cellHalo", [&](juce::Graphics& g, int i) { PnordeLights::cellHalo(g, { 305.0f, 130.0f + float(i) * 119.0f, 53.0f, 36.0f }, hue, 0.5f + 0.02f * float(i), 0.4f, 0.8f); });
    t("cellHalo, all in one strength", [&](juce::Graphics& g, int i) { PnordeLights::cellHalo(g, { 305.0f, 130.0f + float(i) * 119.0f, 53.0f, 36.0f }, hue, 0.5f, 0.4f, 0.8f); });
    t("laser", [&](juce::Graphics& g, int i) { PnordeStyle::laser(g, { 305.0f, 130.0f + float(i) * 119.0f, 53.0f, 36.0f }, 0.6f, hue, 0.8f); });
    t("fillRoundedRectangle", [&](juce::Graphics& g, int i) { g.setColour(hue); g.fillRoundedRectangle({ 305.0f, 130.0f + float(i) * 119.0f, 53.0f, 36.0f }, 3.0f); });
    t("text", [&](juce::Graphics& g, int i) { g.setColour(hue); g.setFont(PnordeFonts::mono(12.0f, true)); PnordeText::draw(g, juce::String(i + 1), 305, 130 + i * 119, 53, 36, juce::Justification::centred, false); });
    t("clip to 3 pieces", [&](juce::Graphics& g, int i) { const juce::Graphics::ScopedSaveState s(g); juce::RectangleList<int> three; for (int k = 0; k < 3; ++k) three.add(305 + k * 20, 130 + i * 119, 10, 36); g.reduceClipRegion(three); g.setColour(hue); g.fillRect(305, 130 + i * 119, 53, 36); });
    juce::Image dot(juce::Image::ARGB, 64, 64, true); { juce::Graphics g(dot); g.setColour(hue); g.fillEllipse(0, 0, 64, 64); }
    t("a picture, 64 to 140 wide", [&](juce::Graphics& g, int i) { g.setOpacity(0.5f); g.drawImage(dot, juce::Rectangle<float>(260.0f, 78.0f + float(i) * 119.0f, 140.0f, 140.0f)); });
    t("fillPath chamfer with a picture", [&](juce::Graphics& g, int i) { g.setTiledImageFill(dot, 0, int(lane(i).getY()), 1.0f); g.fillPath(PnordeStyle::chamfer(lane(i), PnordeStyle::panelCut)); });
}
// --where: what the lanes and the lights cost when only a small piece is drawn.
void where()
{
    auto r = std::make_unique<Rig>();
    std::unique_ptr<PolyrhythmMIDIEditor> e(dynamic_cast<PolyrhythmMIDIEditor*>(r->p.createEditor())); e->setSize(1720, 1080); Holder h(*e);
    r->p.setExperimentalLightsEnabled(true); r->p.setDarknessPercent(45); PnordeMotion::testClock() = 1000.0;
    juce::AudioBuffer<float> buffer(2, 128); juce::MidiBuffer midi; midi.ensureSize(65536); for (int b = 0; b < 300; ++b) { r->block(buffer, midi, true); if (b % 6 == 0) e->animationTick(); }
    juce::Image image(juce::Image::ARGB, 1720, 1080, true); image.setBackupEnabled(false);
    const auto cellAt = [](int row, int step) { return juce::Rectangle<int>(330 + step * 69, 217 + row * 119, 60, 45); }; const auto cell = cellAt(0, 3); juce::RectangleList<int> five; for (int i = 0; i < 5; ++i) five.add(cellAt(i, 2 + i).expanded(15, 20));
    const struct { const char* name; juce::RectangleList<int> clip; } clips[] { { "2 x 2 points in the header", juce::Rectangle<int>(2, 2, 2, 2) }, { "2 x 2 points in a cell", cell.withSize(2, 2) }, { "one cell", cell }, { "one cell and its light", cell.expanded(60, 60) }, { "five cells in five lanes", five }, { "one lane", juce::Rectangle<int>(0, 167, 1720, 100) }, { "everything", e->getLocalBounds() } };
    for (const auto& c : clips)
    {
        const auto t = [&](int which, const std::function<void(juce::Graphics&)>& f) { const juce::ScopedValueSetter<int> only(e->paintPart, which); double best_ = 1e9, sum = 0; for (int i = 0; i < 40; ++i) { const double a = now(); { juce::Graphics g(image); g.reduceClipRegion(c.clip); f(g); } const double d = now() - a; best_ = juce::jmin(best_, d); sum += d; } juce::ignoreUnused(sum); return best_; };
        std::printf("  %-30s nothing %6.3f   lanes %6.3f   with controls %6.3f   lights %6.3f   names %6.3f ms\n", c.name, t(PnordeLayers::top, [](juce::Graphics& g) { g.fillAll(juce::Colours::black); }), t(PnordeLayers::front, [&](juce::Graphics& g) { e->paint(g); }), t(PnordeLayers::front, [&](juce::Graphics& g) { e->paintEntireComponent(g, true); }), t(PnordeLayers::light, [&](juce::Graphics& g) { e->paintLights(g); }), t(PnordeLayers::top, [&](juce::Graphics& g) { e->paintOverChildren(g); }));
        std::fflush(stdout);
    }
    PnordeMotion::testClock() = -1.0;
}
void layersAgainstDirect()
{
    for (const bool full : { false, true }) for (const int bleed : { 0, 30 })
    {
        auto r = std::make_unique<Rig>(); if (full) { addAllLanes(r->p); addChords(r->p); }
        std::unique_ptr<PolyrhythmMIDIEditor> e(dynamic_cast<PolyrhythmMIDIEditor*>(r->p.createEditor())); e->setSize(1720, 1080); Holder h(*e);
        auto& p = r->p; p.setExperimentalLightsEnabled(true); p.setDarknessPercent(45); p.setPsychedelicEnabled(true); p.setPsychedelicIntensity(30); p.setVibesBleed(bleed); p.setHppdFps(60);
        juce::AudioBuffer<float> buffer(2, 128); juce::MidiBuffer midi; midi.ensureSize(65536);
        PnordeMotion::testClock() = 1000.0;
        juce::Image screen_(juce::Image::RGB, e->getWidth(), e->getHeight(), true); screen_.setBackupEnabled(false);      // as in a real window: no copy
        juce::Image scratch(juce::Image::ARGB, e->getWidth(), e->getHeight(), true); scratch.setBackupEnabled(false);
        std::array<double, 4> parts {}; double pieces[2] {}, area[2] {}; int counted = 0;
        const auto split = [&]                                   // what the changed places cost, part by part
        {
            if (e->layers == nullptr) return;
            const auto regionOf = [&](int layer) { auto copy = e->layers->old[size_t(layer)]; return copy.take(e->getLocalBounds()); };
            const juce::RectangleList<int> region[] { regionOf(PnordeLayers::front), regionOf(PnordeLayers::light), regionOf(PnordeLayers::top) };
            for (int k = 0; k < 2; ++k) { pieces[k] += region[k].getNumRectangles(); for (const auto& q : region[k]) area[k] += double(q.getWidth()) * q.getHeight(); }
            const auto part = [&](int which, const std::function<void(juce::Graphics&)>& f) { const auto& old = region[which < 2 ? 0 : which == 2 ? 1 : 2]; if (old.isEmpty()) return; const double a = now(); { juce::Graphics g(scratch); g.reduceClipRegion(old); f(g); } parts[size_t(which)] += now() - a; };
            { const juce::ScopedValueSetter<int> only(e->paintPart, int(PnordeLayers::front)); part(0, [&](juce::Graphics& g) { e->paint(g); }); part(1, [&](juce::Graphics& g) { e->paintEntireComponent(g, true); }); }
            part(2, [&](juce::Graphics& g) { e->paintLights(g); });
            { const juce::ScopedValueSetter<int> only(e->paintPart, int(PnordeLayers::top)); part(3, [&](juce::Graphics& g) { e->paintOverChildren(g); }); }
            ++counted;
        };
        const auto run = [&](bool layered, double& own, double& hppd)
        {
            double sum = 0; int n = 0; own = hppd = 0; juce::Image one(juce::Image::RGB, 1, 1, true);
            for (int f = 0; f < 150; ++f)
            {
                const double start = now(); PnordeMotion::testClock() += 16.7;
                for (int b = 0; b < 6; ++b) r->block(buffer, midi, true);
                e->uiCost.windowHppdMs = 0; const double a = now(); e->moveOn(); e->animationTick(); const double b = now(); if (!layered) e->useLayers(false); else if (f >= 30 && f % 4 == 0) split();
                const double b2 = now();
                { juce::Graphics g(screen_); h.paintEntireComponent(g, true); }
                const double c = now(); if (f >= 30) { sum += c - b2; own += b - a - e->uiCost.windowHppdMs; hppd += e->uiCost.windowHppdMs; ++n; }
                const double left = 16.7 - (now() - start); if (left > 1.0) juce::Thread::sleep(int(left));
            }
            own /= n; hppd /= n; return sum / n;
        };
        double l1, h1, l2, h2; const double direct = run(false, l1, h1), layered = run(true, l2, h2);
        std::printf("HPPD + lights, %s, bleed %d:  directly %.2f ms (logic %.2f, HPPD %.2f)   in layers %.2f ms (logic %.2f, HPPD %.2f)\n", full ? "every lane" : "new PNORDE", bleed, direct, l1, h1, layered, l2, h2);
        std::printf("   one step: lanes %.0f pieces, %.1f %% of the window, %.2f ms, with controls %.2f ms.  lights %.0f pieces, %.1f %%, %.2f ms.  names %.2f ms\n", pieces[0] / counted, 100.0 * area[0] / counted / (double(e->getWidth()) * e->getHeight()), parts[0] / counted, parts[1] / counted, pieces[1] / counted, 100.0 * area[1] / counted / (double(e->getWidth()) * e->getHeight()), parts[2] / counted, parts[3] / counted);
        p.setPsychedelicEnabled(false); e->useLayers(false); e->showBandPanel(); double worst = 0, all = 0; int n = 0;
        for (int f = 0; f < 14; ++f) { PnordeMotion::testClock() += 13.5; const double a = now(); e->moveOn(); { juce::Graphics g(screen_); h.paintEntireComponent(g, true); } const double t = now() - a; worst = juce::jmax(worst, t); if (f > 0) { all += t; ++n; } }
        std::printf("COMPOSITION glides in:  first picture %.2f ms, then %.2f ms each\n", worst, all / n); std::fflush(stdout);
        e->dismissContainedPanel(); PnordeMotion::testClock() = -1.0;
    }
}
// Presses a button of the window that is open inside the editor (the front one that covers it).
bool press(PolyrhythmMIDIEditor& e, const juce::String& text)
{
    const std::function<bool(juce::Component&)> look = [&](juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* b = dynamic_cast<juce::Button*>(child); b != nullptr && b->isVisible() && b->getButtonText() == text && b->onClick) { b->onClick(); return true; }
            if (look(*child)) return true;
        }
        return false;
    };
    for (int i = e.getNumChildComponents(); --i >= 0;)
        if (auto* c = e.getChildComponent(i); c->isVisible() && c->getBounds() == e.getLocalBounds() && look(*c)) return true;
    std::printf("NO BUTTON %s\n", text.toRawUTF8());
    return false;
}
// PLAY in COMPOSITION, HEAR IT in EXPRESS and in BASS, and the bass strip: what they cost the audio thread, and what the running line costs the window.
void windowsThatPlay()
{
    auto r = std::make_unique<Rig>(); addChords(r->p);
    std::unique_ptr<PolyrhythmMIDIEditor> e(dynamic_cast<PolyrhythmMIDIEditor*>(r->p.createEditor())); e->setSize(1500, 900);
    e->setTopLeftPosition(-9000, 0); e->addToDesktop(juce::ComponentPeer::windowIsTemporary); e->setVisible(true);      // off screen
    e->showBandPanel(); letTimersRun(60);
    press(*e, "STRUM");                                  // v0.16.0: a new song starts with BLOCK chords; the strums draw more
    if (press(*e, "PLAY"))
    {
        audio("PLAY in COMPOSITION, DAW stopped", *r, false);
        redrawCheck("COMPOSITION while it plays", *r, *e, 70, false, [] { letTimersRun(34); });
        // v0.15.0: and every other page
        for (const char* page : { "3  STRUM", "2  VOICES", "4  MELODY", "CHORDS + MELODY", "5  LEARN", "YOUR STRUM" })
            if (press(*e, page)) { letTimersRun(60); redrawCheck((juce::String("... page ") + page).toRawUTF8(), *r, *e, 70, false, [] { letTimersRun(34); }); }
        press(*e, "STOP");
    }
    e->dismissContainedPanel(); letTimersRun(60);
    // v0.18.0: the cards of the STRUM page with each of their pictures, in a song that is wider than the row, so it scrolls while it plays
    r->p.setCompositionMemory("v=1\nseed=5\ngenre=4\nperformer=2\nkey=10\nscale=4\nblocks=9,1,0,0,-1,1,,;5,0,0,0,-1,1,,;0,0,0,0,-1,1,,;7,0,0,0,-1,1,,;9,1,0,0,-1,1,,;5,0,0,0,-1,1,,;0,0,0,0,-1,1,,;7,0,0,0,-1,1,,");
    e->showBandPanel(); letTimersRun(60); press(*e, "3  STRUM");
    if (press(*e, "PLAY"))
    {
        for (const char* view : { "TAB", "SHAPES", "STROKES" })
            if (press(*e, view)) { letTimersRun(60); redrawCheck((juce::String("... cards that scroll, ") + view).toRawUTF8(), *r, *e, 110, false, [] { letTimersRun(34); }); }
        press(*e, "STOP");
    }
    e->dismissContainedPanel(); letTimersRun(60);
    r->p.setExpressValue(PolyrhythmMIDIProcessor::exDepth, 70); r->p.setExpressValue(PolyrhythmMIDIProcessor::exMotion, 2);
    e->showExpressPanel(); letTimersRun(60);
    if (press(*e, "HEAR IT"))
    {
        audio("HEAR IT in EXPRESS, DAW stopped", *r, false);
        redrawCheck("EXPRESS while it plays", *r, *e, 70, false, [] { letTimersRun(34); });
        press(*e, "STOP");
    }
    // v0.17.0: the BASS tab with its running line, then the strip under the CHORD lane
    e->dismissContainedPanel(); letTimersRun(60);
    const double opens = now(); e->showRhythmPanel(2); std::printf("OPEN  the BASS tab %.1f ms\n", now() - opens); letTimersRun(60);
    press(*e, "REROLL"); letTimersRun(60);
    if (press(*e, "HEAR IT"))
    {
        audio("HEAR IT in the BASS tab, DAW stopped", *r, false);
        redrawCheck("BASS tab while it plays", *r, *e, 70, false, [] { letTimersRun(34); });
    }
    press(*e, "DONE"); letTimersRun(60);
    e->targetScrollY = e->scrollY = e->maxScroll(); e->resized();
    redrawCheck("the bass strip", *r, *e, 70, false, [] { letTimersRun(34); });
    redrawCheck("the bass strip with a moving mouse", *r, *e, 70, true, [] { letTimersRun(34); });
    e->removeFromDesktop();
}
}

int main(int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;
    // Its own settings file: never the one the installed PNORDE uses.
    const juce::TemporaryFile testSettings(".settings");
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    // When it crashes: say where (names need a program linked with /DEBUG, otherwise only places are printed).
    juce::SystemStats::setApplicationCrashHandler([](void*) { std::printf("CRASH\n%s\n", juce::SystemStats::getStackBacktrace().toRawUTF8()); std::fflush(stdout); std::_Exit(3); });
    std::printf("PNORDE performance audit\n");
    bool windowsOnly = false;
    for (int i = 1; i < argc; ++i)
    {
        if (std::string(argv[i]) == "--windows") windowsOnly = true;                        // only the two windows that play
        if (std::string(argv[i]) == "--pictures" && i + 1 < argc) pictures = juce::File(argv[i + 1]);
    }
    if (argc > 1 && std::string(argv[1]) == "--commands") { commands(); return 0; }
    if (argc > 1 && std::string(argv[1]) == "--pieces") { pieces(); return 0; }
    if (argc > 1 && std::string(argv[1]) == "--where") { where(); return 0; }
    if (argc > 1 && std::string(argv[1]) == "--layers") { layersAgainstDirect(); return 0; }
    PolyrhythmMIDIEditor::noMovementForTests = true;                                      // the checks below compare still pictures
    windowsThatPlay();
    if (windowsOnly) return 0;
    { auto r = std::make_unique<Rig>(); audio("new instance, stopped", *r, false); audio("new instance, playing", *r, true); }
    { auto r = std::make_unique<Rig>(); addAllLanes(r->p); audio("every lane, 1/32 steps", *r, true); }
    { auto r = std::make_unique<Rig>(); addChords(r->p); audio("chords + strum", *r, true); }
    {
        auto r = std::make_unique<Rig>(); addChords(r->p); r->p.setBassLength(16); r->p.setBassDivision(1); r->p.setBassOn(true);
        for (int i = 0; i < 16; ++i) { PnordeBass::Cell c; c.role = 1 + (i * 5) % (PnordeBass::roleCount - 1); r->p.setBassCell(i, PnordeBass::pack(c)); }
        audio("chords + strum + bass", *r, true);
    }
    {
        auto r = std::make_unique<Rig>(); addAllLanes(r->p); addChords(r->p);
        r->p.setOutputMode(PnordeTuningOutput::mpe);
        r->p.setExpressValue(PolyrhythmMIDIProcessor::exDepth, 70); r->p.setExpressValue(PolyrhythmMIDIProcessor::exMotion, 2);
        audio("everything + MPE expression", *r, true);
        juce::MemoryBlock state;
        const double save = best(8, [&] { state.reset(); r->p.getStateInformation(state); });
        std::printf("STATE save %.2f ms, %.0f KB, load %.2f ms\n", save, state.getSize() / 1024.0,
                    best(8, [&] { r->p.setStateInformation(state.getData(), int(state.getSize())); }));
        std::unique_ptr<PolyrhythmMIDIEditor> e;
        std::printf("OPEN  editor %.1f ms\n", best(3, [&] { e.reset(); e.reset(dynamic_cast<PolyrhythmMIDIEditor*>(r->p.createEditor())); e->setSize(1500, 900); }));
        draw("every lane, top", *e);
        e->setTopLeftPosition(-9000, 0); e->addToDesktop(juce::ComponentPeer::windowIsTemporary); e->setVisible(true); e->stopTimer();   // off screen
        r->p.setExperimentalLightsEnabled(false); redrawCheck("every lane, lights off", *r, *e, 130);
        r->p.setExperimentalLightsEnabled(true);  redrawCheck("every lane, lights on", *r, *e, 130);
        r->p.setProgramLaneEnabled(true); e->targetScrollY = 900.0f * (0.155f + 23 * 0.110f + 0.105f - 0.918f + 0.064f);
        redrawCheck("chord, strum and program lanes", *r, *e, 130);
        redrawCheck("the same with a moving mouse", *r, *e, 130, true);
        e->targetScrollY = 0.0f; redrawCheck("scrolling back up", *r, *e, 60);
        redrawCheck("top lanes with a moving mouse", *r, *e, 130, true);
        e->removeFromDesktop();
        e->targetScrollY = e->scrollY = 900.0f * (0.155f + 22 * 0.110f + 0.105f - 0.918f + 0.064f); e->scrollContent.setTopLeftPosition(0, -juce::roundToInt(e->scrollY)); e->resized();
        draw("every lane, bottom", *e);
        std::printf("TICK  resized %.2f ms\n", best(8, [&] { e->resized(); }));
        const auto open = [&](const char* n, const std::function<void()>& f)
        { std::printf("OPEN  %-34s %6.1f ms\n", n, best(3, [&] { f(); })); draw(n, *e); };
        open("COMPOSITION", [&] { e->showBandPanel(); });
        open("CHORD window", [&] { e->showChordRecorder(0); });
        open("STRUM EDITOR", [&] { e->showStrumEditor(PnordeStrum::findPattern("FOLK", PnordeStrum::guitar), 0); });
        e.reset();
    }
    {
        PnordeBand::Options o; o.bars = 8; double worst = 0; std::string slow;
        double total = 0;
        for (int g = 0; g < PnordeBand::genreCount; ++g)
        {
            o.genre = g; o.seed = 77u + unsigned(g);
            const double t = best(2, [&] { const auto r = PnordeBand::generate(o); juce::ignoreUnused(r); });
            total += t; if (t > worst) { worst = t; slow = std::to_string(g); }
        }
        std::printf("MATHS COMPOSITION reroll: average %.2f ms, slowest %.2f ms (genre %s)\n", total / PnordeBand::genreCount, worst, slow.c_str());
    }
    return 0;
}
