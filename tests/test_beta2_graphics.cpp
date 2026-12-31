// v1.0.0: GRAPHICS QUALITY (AUTO, HIGH ... TOASTER) and the CRT SCREEN.
//   --only a … h (see main), --pictures <folder>
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <atomic>
#include <set>
#include <thread>
using Editor = PolyrhythmMIDIEditor;
namespace G = PnordeGraphics;

namespace
{
void save(const juce::Image& image, const juce::File& folder, const juce::String& name)
{ folder.createDirectory(); const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out); }

// ---- pretend computers for AUTO ----
struct Computer { std::array<float, 4> share, smooth; };                 // for HIGH, NORMAL, LOW (number 0 is not used)
struct Life
{
    std::vector<std::pair<double, int>> steps; std::array<double, G::modeCount> spent {};
    int at() const { return G::state().found; }
    double part(int level) const { double all = 0.0; for (const double s : spent) all += s; return spent[static_cast<size_t>(level)] / all; }
};
Life live(G::Judge& judge, const Computer& c, double minutes, double from = 0.0)
{
    Life life;
    for (double t = from; t < from + minutes * 60000.0; t += 500.0)
    {
        const auto now = static_cast<size_t>(G::state().found);
        const int next = judge.report(c.share[now], c.smooth[now], t);
        life.spent[now] += 500.0;
        if (next != G::state().found) { G::state().found = next; life.steps.push_back({ t, next }); }
    }
    return life;
}
void start(int level) { G::state() = { G::automatic, level, false }; }

// ---- a playing song in a window ----
struct Page
{
    Rig r; Editor& e; PolyrhythmMIDIProcessor& p;
    struct Holder final : juce::Component
    {
        explicit Holder(Editor& in) { setSize(in.getWidth(), in.getHeight()); addAndMakeVisible(in); in.setTopLeftPosition(0, 0); }
        ~Holder() override { removeAllChildren(); }
    };
    std::unique_ptr<Holder> holder;
    explicit Page(int theme) : r(theme), e(*r.editor), p(r.p)
    {
        PnordeMotion::testClock() = 1000.0; e.setSize(1280, 768);
        for (int row = 0; row < 7; ++row) { p.setLaneLength(row, 16); p.setLaneDivision(row, row % 3); }
        for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, i % 3 != 1); for (int row = 1; row < 6; ++row) p.setLaneValue(row, i, 20 + (i * 37 + row * 23) % 80); }
        e.syncFromProcessor(); e.resized(); holder = std::make_unique<Holder>(e);
        play(60); for (int i = 0; i < 8; ++i) { play(3); go(14.0); e.animationTick(); }
    }
    ~Page() { holder = nullptr; PnordeMotion::testClock() = -1.0; }
    void play(int blocks)
    {
        juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; r.head.info.setBpm(120.0); r.head.info.setIsPlaying(true);
        for (int i = 0; i < blocks; ++i) { r.head.info.setPpqPosition(beat += 0.02); midi.clear(); p.processBlock(audio, midi); }
    }
    void stop() { juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; r.head.info.setIsPlaying(false); p.processBlock(audio, midi); }
    void go(double ms) { for (double left = ms; left > 0.0; left -= 13.5) { PnordeMotion::testClock() += juce::jmin(13.5, left); e.moveOn(); } }
    juce::Image picture(float sharp = 1.0f, bool processorPaints = false)
    {
        return processorPaints ? holder->createComponentSnapshot(holder->getLocalBounds(), true, sharp, juce::SoftwareImageType()) : holder->createComponentSnapshot(holder->getLocalBounds(), true, sharp);
    }
    void choose(int mode, bool tube) { e.setGraphics(mode); e.setCrt(tube); e.applyAccess(); go(30.0); }
    // The CRT screen needs some moments: draw the page, make the small copy, read it.
    juce::Image tube(float sharp = 1.0f, bool processorPaints = false)
    {
        for (int i = 0; i < 4; ++i) { picture(sharp, processorPaints); go(200.0); if (e.layers != nullptr) e.layers->followGlow(PnordeMotion::clock(), false); }
        return picture(sharp, processorPaints);
    }
    double beat = 0.0;
};
struct Differs { int most = 0, points = 0; double average = 0.0; };
Differs compare(const juce::Image& a, const juce::Image& b, int allowed)
{
    Differs d; if (a.getBounds() != b.getBounds()) { d.points = -1; return d; }
    const juce::Image::BitmapData x(a, juce::Image::BitmapData::readOnly), y(b, juce::Image::BitmapData::readOnly);
    for (int r = 0; r < a.getHeight(); ++r) for (int c = 0; c < a.getWidth(); ++c)
    {
        const auto p = x.getPixelColour(c, r), q = y.getPixelColour(c, r);
        const int one = juce::jmax(std::abs(p.getRed() - q.getRed()), std::abs(p.getGreen() - q.getGreen()), std::abs(p.getBlue() - q.getBlue()));
        d.most = juce::jmax(d.most, one); d.average += one; if (one > allowed) ++d.points;
    }
    d.average /= static_cast<double>(a.getWidth()) * a.getHeight();
    return d;
}
std::ostream& operator<<(std::ostream& o, const Differs& d) { return o << d.points << " points differ, most " << d.most << ", average " << d.average; }
double brightness(const juce::Image& image, juce::Rectangle<int> area, int row = -1, int every = 1)
{
    const juce::Image::BitmapData data(image, juce::Image::BitmapData::readOnly); double sum = 0.0; int n = 0;
    for (int y = area.getY(); y < area.getBottom(); ++y) { if (row >= 0 && y % every != row) continue; for (int x = area.getX(); x < area.getRight(); ++x) { const auto c = data.getPixelColour(x, y); sum += (c.getRed() + c.getGreen() + c.getBlue()) / 3.0; ++n; } }
    return sum / juce::jmax(1, n);
}
}

// a: AUTO
static void theComputer()
{
    CHECK(G::beginOn(2, 16000) == G::low && G::beginOn(8, 2000) == G::low && G::beginOn(4, 16000) == G::normal && G::beginOn(8, 4096) == G::normal && G::beginOn(10, 16000) == G::high && G::beginOn(0, 0) == G::high, "where it begins");
    const auto show = [](const Life& l) { std::string s; for (const auto& [t, level] : l.steps) s += std::to_string(static_cast<int>(t / 1000.0)) + "s " + G::name(level) + ", "; return s.substr(0, 400); };
    { G::Judge j; start(G::high); const auto l = live(j, { { 0, .08f, .06f, .04f }, { 0, 1, 1, 1 } }, 60); CHECK(l.steps.empty(), "a fast computer stays at HIGH: " << show(l)); }
    { G::Judge j; start(G::high); const auto l = live(j, { { 0, .40f, .30f, .20f }, { 0, .7f, .7f, .7f } }, 60); CHECK(l.steps.empty(), "in between nothing changes: " << show(l)); }
    { G::Judge j; start(G::normal); const auto l = live(j, { { 0, .05f, .05f, .05f }, { 0, 1, 1, 1 } }, 10); CHECK(l.steps.size() == 1 && l.at() == G::high && l.steps[0].first < 25000.0, "four fast cores rise to HIGH: " << show(l)); }
    { G::Judge j; start(G::high); const auto l = live(j, { { 0, .70f, .55f, .30f }, { 0, 1, 1, 1 } }, 60); CHECK(l.steps.size() == 2 && l.at() == G::low && l.steps[1].first < 10000.0, "a slow processor: LOW, and it stays there: " << show(l)); }
    { G::Judge j; start(G::high); const auto l = live(j, { { 0, .05f, .05f, .05f }, { 0, .40f, .95f, 1 } }, 60); CHECK(l.at() == G::normal && l.part(G::normal) > 0.95 && l.steps.size() < 12 && l.steps[0].first < 5000.0, "a weak graphics chip: NORMAL: " << show(l) << l.part(G::normal)); }
    { G::Judge j; start(G::high); const auto l = live(j, { { 0, .05f, .05f, .05f }, { 0, .20f, .35f, .90f } }, 60); CHECK(l.at() == G::low && l.part(G::low) > 0.93, "a very weak one: LOW: " << show(l) << l.part(G::low)); }
    { G::Judge j; start(G::high); const auto l = live(j, { { 0, .05f, .05f, .05f }, { 0, .40f, .40f, .40f } }, 60);
      CHECK(l.at() == G::high && l.part(G::high) > 0.95 && l.steps.size() >= 3 && l.steps[2].second == G::high && l.steps[2].first < 15000.0, "the DAW itself is slow: it looks whether LOW helps, and then it is HIGH again: " << show(l) << l.part(G::high)); }
    { G::Judge j; j.floor = G::beginOn(0, 4096); start(G::normal); const auto l = live(j, { { 0, .01f, .01f, .01f }, { 0, 1, 1, 1 } }, 30); CHECK(l.steps.empty() && l.at() == G::normal, "little memory: never HIGH"); }
    {   // a song is loading: the window waits twice for some seconds
        G::Judge j; start(G::high); double t = 0.0; for (int i = 0; i < 20; ++i) j.report(.05f, 1.0f, t += 500.0);
        CHECK(j.report(.05f, .05f, t += 6000.0) == G::high && j.report(.05f, .05f, t += 5000.0) == G::high && j.report(.05f, 1.0f, t += 500.0) == G::high, "one hiccup changes nothing");
    }
    for (int seed = 0; seed < 200; ++seed)
    {   // whatever a computer does: AUTO is always HIGH, NORMAL or LOW
        juce::Random random(seed); G::Judge j; start(G::high); double t = 0.0;
        for (int i = 0; i < 400; ++i) { const int l = j.report(random.nextFloat(), random.nextFloat(), t += random.nextInt(4000)); CHECK(l >= G::high && l <= G::low, "level " << l); if (l < G::high || l > G::low) return; G::state().found = l; }
    }
    {   // how often the lanes are drawn
        const juce::ScopedValueSetter<bool> painter(G::byProcessor(), false); G::Pace pace; double t = 0.0; const auto times = [&](int n, float share, float smooth) { for (int i = 0; i < n; ++i) pace.report(share, smooth, t += 500.0); return pace.at; };
        CHECK(pace.at == 1 && times(1, .05f, 1.0f) == 2 && times(5, .05f, 1.0f) == 2 && times(1, .40f, 1.0f) == 1 && times(3, .40f, 1.0f) == 0 && times(1, .20f, 1.0f) == 0 && times(2, .05f, 1.0f) == 2, "as before: with the time it needs");
        CHECK(times(1, .05f, .3f) == 1 && times(4, .05f, .3f) == 0 && times(18, .05f, 1.0f) == 0 && times(3, .05f, 1.0f) >= 1, "late pictures: fewer of them, and not at once more again");
        G::byProcessor() = true; pace = {}; CHECK(times(1, .18f, 1.0f) == 2 && times(5, .38f, 1.0f) == 2 && times(2, .45f, 1.0f) == 0 && times(3, .22f, 1.0f) == 0 && times(2, .18f, 1.0f) == 2, "a Mac and Linux may use a little more of the time");
    }
    {   // counting the pictures that came. This one needs real time, and a very busy computer sometimes hesitates for half a second. Then it begins anew.
        double longest = 1000.0; float slow = 0.0f, good = 0.0f, nobody = 0.0f;
        for (int attempt = 0; attempt < 12 && longest > 60.0; ++attempt)
        {
            PnordeUiCost cost; longest = 0.0;
            const auto run = [&](double wanted)
            {
                const double end = PnordeUiCost::nowMs() + 1150.0; double last = PnordeUiCost::nowMs();
                while (last < end) { cost.tick(wanted); juce::Thread::sleep(20); const double now = PnordeUiCost::nowMs(); longest = juce::jmax(longest, now - last); last = now; }
                return cost.smoothness();
            };
            slow = run(100.0); good = run(10.0); nobody = run(0.0);
        }
        if (longest > 60.0) std::cout << "  this computer is too busy to count pictures in real time\n";
        else { CHECK(slow > 0.08f && slow < 0.62f, "20 ms and more between two pictures, 100 a second wanted: " << slow); CHECK(good > 0.99f && nobody > 0.99f, "10 wanted: " << good << ", nobody counts: " << nobody); }
    }
    start(G::high);
}

// b: the colours and the shapes of an old screen
static void theOldScreen()
{
    juce::Random random(7); using Data = juce::Image::BitmapData;
    std::set<juce::uint32> colours; bool near16 = true;
    for (int i = 0; i < 4000; ++i)
    {
        const juce::Colour c(juce::uint8(random.nextInt(256)), juce::uint8(random.nextInt(256)), juce::uint8(random.nextInt(256))), o = G::oldColour(c);
        near16 = near16 && o.getRed() % 17 == 0 && o.getGreen() % 17 == 0 && o.getBlue() % 17 == 0 && std::abs(o.getRed() - c.getRed()) <= 8 && std::abs(o.getGreen() - c.getGreen()) <= 8 && std::abs(o.getBlue() - c.getBlue()) <= 8 && G::oldColour(o) == o;
    }
    CHECK(near16, "4096 colours, always the nearest one"); CHECK(G::oldColour(juce::Colours::red.withAlpha(0.3f)).getAlpha() == juce::Colours::red.withAlpha(0.3f).getAlpha(), "see-through stays see-through");
    // the quick ways against the plain ones
    const int w = 61, h = 23; std::array<juce::Image, 4> layers;
    for (size_t i = 0; i < 4; ++i)
    {
        layers[i] = juce::Image(juce::Image::ARGB, w, h, true, juce::SoftwareImageType()); Data d(layers[i], Data::readWrite);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) d.setPixelColour(x, y, juce::Colour(juce::uint32(random.nextInt())).withAlpha(i == 0 ? 1.0f : random.nextInt(3) == 0 ? 0.0f : random.nextInt(3) == 0 ? 1.0f : random.nextFloat()));
    }
    juce::Image mixed(juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
    { Data to(mixed, Data::readWrite); std::array<std::unique_ptr<Data>, 4> from; for (size_t i = 0; i < 4; ++i) from[i] = std::make_unique<Data>(layers[i], Data::readOnly);
      for (int y = 0; y < h; ++y) G::join(to.getLinePointer(y), { from[0]->getLinePointer(y), from[1]->getLinePointer(y), from[2]->getLinePointer(y), from[3]->getLinePointer(y) }, w); }
    int worst = 0; for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
    {
        float c[3] {}; for (const auto& l : layers) { const auto p = l.getPixelAt(x, y); const float a = p.getFloatAlpha(); c[0] = c[0] * (1 - a) + p.getFloatRed() * a; c[1] = c[1] * (1 - a) + p.getFloatGreen() * a; c[2] = c[2] * (1 - a) + p.getFloatBlue() * a; }
        const auto q = mixed.getPixelAt(x, y); worst = juce::jmax(worst, std::abs(q.getRed() - juce::roundToInt(c[0] * 255)), std::abs(q.getGreen() - juce::roundToInt(c[1] * 255)), std::abs(q.getBlue() - juce::roundToInt(c[2] * 255))); if (q.getAlpha() < 254) worst = 255;
    }
    CHECK(worst <= 5, "four layers mixed at once: " << worst);
    for (const auto shift : { juce::Point<int>(0, 0), juce::Point<int>(1, 2), juce::Point<int>(255, 7) })
    {
        auto old = mixed.createCopy(); { Data d(old, Data::readWrite); G::oldScreen(d, shift.x, shift.y); }
        static constexpr int dots[16] { 2, 8, 4, 10, 11, 5, 13, 7, 5, 11, 3, 9, 14, 8, 12, 6 }; int wrong = 0;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
        {
            const auto a = mixed.getPixelAt(x, y), b = old.getPixelAt(x, y); const int dot = dots[((y + shift.y) & 3) * 4 + ((x + shift.x) & 3)]; const auto step = [dot](int v) { return juce::jmin(255, (v + dot) / 17 * 17); };
            if (b.getRed() != step(a.getRed()) || b.getGreen() != step(a.getGreen()) || b.getBlue() != step(a.getBlue())) ++wrong;
        }
        CHECK(wrong == 0, "dots, two points at once: " << wrong << " wrong");
    }
    // the painter: whole points only, and the same places as JUCE's own painter
    const auto draw = [](auto&& painter) { juce::Graphics g(painter); g.addTransform(juce::AffineTransform::scale(1.25f)); g.setColour(juce::Colours::orange); g.fillRect(8, 8, 40, 20); g.setOrigin(60, 0); g.setColour(juce::Colours::green.withAlpha(0.5f)); g.fillRect(4.0f, 4.0f, 8.0f, 60.0f);
        { const juce::Graphics::ScopedSaveState s(g); g.reduceClipRegion(20, 20, 20, 20); g.fillAll(juce::Colours::blue); } g.fillEllipse(48.0f, 20.0f, 30.0f, 30.0f); g.drawRect(4, 72, 90, 12, 1); };
    juce::Image a(juce::Image::ARGB, 200, 120, true, juce::SoftwareImageType()), b = a.createCopy(); { PnordeToaster::Painter p(a); draw(p); } { juce::LowLevelGraphicsSoftwareRenderer p(b); draw(p); }
    int soft = 0, moved = 0; for (int y = 1; y < 119; ++y) for (int x = 1; x < 199; ++x)
    {
        const auto p = a.getPixelAt(x, y), q = b.getPixelAt(x, y); const int alpha = p.getAlpha(); if (alpha != 0 && alpha != 255 && std::abs(alpha - 128) > 2) ++soft;
        if (q.getAlpha() == 255 && b.getPixelAt(x - 1, y) == q && b.getPixelAt(x + 1, y) == q && b.getPixelAt(x, y - 1) == q && b.getPixelAt(x, y + 1) == q && p.getAlpha() != 255) ++moved;      // the inside of a shape
    }
    CHECK(soft == 0, "no soft edges: " << soft); CHECK(moved == 0, "nothing has moved: " << moved);
    // a glow is a sprite: whole fat points, few strengths, stronger in the middle, weaker when it fades
    const auto bright = PnordeToaster::glow(juce::Colours::cyan, 21, PnordeToaster::frames, 0.35f, 0.4f), weak = PnordeToaster::glow(juce::Colours::cyan, 21, 1, 0.35f, 0.4f); std::set<int> strengths; bool square = true;
    for (int y = 0; y < bright.getHeight(); ++y) for (int x = 0; x < bright.getWidth(); ++x) { strengths.insert(bright.getPixelAt(x, y).getAlpha()); square = square && bright.getPixelAt(x, y) == bright.getPixelAt(x / 3 * 3, y / 3 * 3); }
    const auto sum = [](const juce::Image& i) { double s = 0.0; for (int y = 0; y < i.getHeight(); ++y) for (int x = 0; x < i.getWidth(); ++x) s += i.getPixelAt(x, y).getAlpha(); return s; };
    CHECK(square && strengths.size() <= 6 && strengths.size() >= 4 && bright.getPixelAt(31, 31).getAlpha() == 255 && bright.getPixelAt(1, 1).getAlpha() == 0 && sum(weak) < sum(bright) * 0.6, "sprites: " << strengths.size() << " strengths");
}

// c: the modes in the window
static void theModes(const juce::File& pictures)
{
    std::array<std::array<juce::Colour, 21>, G::modeCount> lanes {};
    for (const int theme : { 0, 3, 5 })
    {
        start(G::high); G::state().wish = G::high; Page page(theme); auto& e = page.e; juce::MemoryBlock before, after; page.p.getStateInformation(before);
        page.choose(G::high, false); const auto usual = page.picture();
        for (int mode = G::high; mode < G::modeCount; ++mode)
        {
            page.choose(mode, false);
            CHECK(G::level() == mode && e.presetPreferences->getIntValue("graphicsQuality", -1) == mode, G::name(mode) << " is remembered");
            CHECK(e.animationsOn() == (mode != G::toaster) && e.glowOn() == (mode != G::low), G::name(mode) << ": movement and glow");
            const auto c = pnordeNormalLaneColours(themes[theme]); int away = 0; if (mode == G::high) for (size_t i = 0; i < c.size() && i < 21; ++i) lanes[0][i] = c[i];
            for (size_t i = 0; i < c.size() && i < 21; ++i) away = juce::jmax(away, std::abs(c[i].getRed() - lanes[0][i].getRed()), std::abs(c[i].getGreen() - lanes[0][i].getGreen()), std::abs(c[i].getBlue() - lanes[0][i].getBlue()));
            CHECK(away <= (mode == G::toaster ? 9 : 0), G::name(mode) << ": every lane keeps its colour in theme " << theme << ", " << away);
            const auto shown = page.picture(); if (pictures != juce::File()) save(shown, pictures, juce::String("mode") + juce::String(theme) + "_" + G::name(mode));
            if (mode != G::toaster) continue;
            int wrong = 0; { const juce::Image::BitmapData d(shown, juce::Image::BitmapData::readOnly); for (int y = 0; y < shown.getHeight(); ++y) for (int x = 0; x < shown.getWidth(); ++x) { const auto q = d.getPixelColour(x, y); if (q.getRed() % 17 != 0 || q.getGreen() % 17 != 0 || q.getBlue() % 17 != 0) ++wrong; } }
            CHECK(wrong == 0, "TOASTER only has the 4096 colours: " << wrong << " points have another one"); CHECK(e.layers != nullptr, "and it always has its layers");
            const auto d = compare(shown, usual, 90); CHECK(d.points < 1280 * 768 / 12 && d.average > 1.0 && d.average < 22.0, "it is still the same page: " << d);
            // a light that moves on: only its own place changes
            const auto drawn = e.layers->timesDrawn(PnordeLayers::back); page.play(6); page.go(80.0); e.animationTick(); const auto next = page.picture(); CHECK(e.layers->timesDrawn(PnordeLayers::back) == drawn, "the background is not drawn again"); CHECK(compare(shown, next, 20).points < 1280 * 768 / 5, "most of the page stays");
            e.repaint(); const auto whole = page.picture(); const auto same = compare(next, whole, 0); CHECK(same.points == 0, "drawn in pieces = drawn at once: " << same);
        }
        page.choose(G::high, false); page.play(1); const auto again = page.picture(); e.repaint();
        page.p.getStateInformation(after); CHECK(before == after, "the song knows nothing of it");
        // HIGH after all this: draw the same moment in HIGH and in HIGH again after TOASTER
        const auto one = page.picture(); page.choose(G::toaster, false); page.picture(); page.choose(G::high, false); const auto d = compare(one, page.picture(), 0); CHECK(d.points == 0, "back in HIGH everything is as before: " << d);
    }
    {   // HPPD is not drawn in TOASTER
        start(G::high); Page page(5); page.p.setPsychedelicEnabled(true); page.p.setPsychedelicIntensity(10); page.choose(G::toaster, false); page.e.animationTick(); page.picture(); page.go(40.0); const auto little = page.picture();
        page.p.setPsychedelicIntensity(60); page.e.repaint(); CHECK(compare(little, page.picture(), 0).points == 0, "no HPPD in TOASTER");
        // the gear menu
        std::vector<std::pair<int, juce::String>> items; std::set<int> ticks; std::function<void(const juce::PopupMenu&)> in = [&](const juce::PopupMenu& m) { juce::PopupMenu::MenuItemIterator i(m); while (i.next()) { auto& item = i.getItem(); items.push_back({ item.itemID, item.text }); if (item.isTicked) ticks.insert(item.itemID); if (item.subMenu != nullptr) in(*item.subMenu); } };
        std::function<void(int)> chosen; Editor::menuForTests = [&](juce::PopupMenu& m, const std::function<void(int)>& f) { items.clear(); ticks.clear(); in(m); chosen = f; };
        const auto text = [&](int id) { for (const auto& i : items) if (i.first == id) return i.second; return juce::String(); };
        page.e.showSettingsMenu(); CHECK(text(500).startsWith("AUTO") && text(501).startsWith("HIGH") && text(502).startsWith("NORMAL") && text(503).startsWith("LOW") && text(504).startsWith("TOASTER") && text(16).startsWith("CRT screen"), "all of them are in the gear menu");
        CHECK(ticks.count(504) == 1 && ticks.count(500) == 0 && ticks.count(16) == 0, "TOASTER has the tick"); chosen(503); CHECK(G::level() == G::low, "LOW from the menu"); chosen(16); CHECK(G::crt(), "the CRT screen from the menu"); page.e.showSettingsMenu(); CHECK(ticks.count(503) == 1 && ticks.count(16) == 1, "both have their tick");
        chosen(16); chosen(500); CHECK(!G::crt() && G::wish() == G::automatic && G::level() == G::high, "and back to AUTO"); Editor::menuForTests = nullptr;
        // the next PNORDE opens with the same choice
        page.e.setGraphics(G::toaster); page.e.setCrt(true); G::state() = {}; { Rig second(0); CHECK(G::level() == G::toaster && G::crt(), "a new window knows it"); second.editor->setGraphics(G::automatic); second.editor->setCrt(false); }
        CHECK(!G::crt() && page.e.accessSeen != PnordeAccess::revision(), "the first window notices it, too"); page.e.applyAccess(); page.e.saveUserPreference("graphicsQuality", 77); { Rig third(0); CHECK(G::level() >= G::high && G::level() < G::modeCount, "a strange number does no harm"); third.editor->setGraphics(G::automatic); }
    }
}

// d: the CRT screen by itself: glass and glow
static void theGlass()
{
    using Data = juce::Image::BitmapData; const juce::SoftwareImageType plain; const juce::NativeImageType card; const juce::Rectangle<int> bounds(0, 0, 640, 400);
    for (const float sharp : { 1.0f, 1.25f, 2.0f })
    {
        const int w = juce::roundToInt(640 * sharp), h = juce::roundToInt(400 * sharp), line = PnordeCrt::rowsPerLine(sharp); const auto glass = PnordeCrt::makeGlass(w, h, sharp, plain);
        const auto dark = [&](int x, int y) { return glass.getPixelAt(x, y).getAlpha(); }; const int mx = w / 2 / 3 * 3, my = h / 2 / line * line;
        CHECK(dark(0, 0) == 255 && dark(w - 1, h - 1) == 255, "round corners"); CHECK(dark(mx, my + line - 1) > dark(mx, my + line - 2) + 25, "dark rows"); CHECK(dark(2, my + 1) > dark(mx, my + 1) + 40, "darker towards the edge");
        CHECK(glass.getPixelAt(mx, my).getRed() > 0 && glass.getPixelAt(mx, my).getGreen() == 0 && glass.getPixelAt(mx + 1, my).getGreen() > 0 && glass.getPixelAt(mx + 2, my).getBlue() > 0, "red, green, blue");
        double sum = 0.0; for (int x = 0; x < 60; ++x) for (int y = 0; y < 60; ++y) sum += dark(mx + x, my + y); CHECK(sum / 3600.0 / 255.0 < 0.24, "it does not take too much light: " << sum / 3600.0 / 255.0);
        // a page with one bright block and one bright area
        const auto page = [&](const juce::ImageType& type) { std::array<juce::Image, 4> l; for (size_t i = 0; i < 4; ++i) l[i] = juce::Image(juce::Image::ARGB, w, h, true, type);
            { juce::Graphics g(l[0]); g.fillAll(juce::Colour(0xff101418)); } { juce::Graphics g(l[1]); g.addTransform(juce::AffineTransform::scale(sharp)); g.setColour(juce::Colour(0xffff6050)); g.fillRect(200, 200, 64, 40); g.setColour(juce::Colour(0xffd8d8d0)); g.fillRect(400, 40, 200, 300); } return l; };
        std::array<juce::Image, 2> screens; std::array<std::vector<std::uint32_t>, 2> glows;
        for (const int way : { 0, 1 })
        {
            const auto layers = page(way == 0 ? static_cast<const juce::ImageType&>(card) : plain); PnordeCrt crt; const PnordeCrt::Painter by { way == 1, way == 1, way == 0 ? static_cast<const juce::ImageType&>(card) : plain };
            const auto layer = [&](int i) -> const juce::Image& { return layers[static_cast<size_t>(i)]; }; const auto nothing = [](juce::Graphics&, int) {}; auto& screen = screens[static_cast<size_t>(way)]; screen = juce::Image(juce::Image::ARGB, w, h, true, by.type);
            const auto show = [&] { juce::Graphics g(screen); g.addTransform(juce::AffineTransform::scale(sharp)); for (int i = 0; i < 4; ++i) g.drawImageTransformed(layers[static_cast<size_t>(i)], juce::AffineTransform::scale(1.0f / sharp)); crt.paint(g, bounds, sharp, by); };
            show(); double now = 1000.0; juce::Rectangle<int> asked; for (int i = 0; i < 3; ++i) for (const auto& r : crt.follow(now += 100.0, 50.0, bounds, by, layer, nothing)) asked = asked.getUnion(r); show();
            CHECK(asked == bounds, "the first glow is new everywhere"); glows[static_cast<size_t>(way)] = crt.shown; CHECK(crt.shown.size() == 80 * 50, "the small picture");
            const auto alpha = [&](int x, int y) { return static_cast<int>(crt.shown[static_cast<size_t>(y / 8 * 80 + x / 8)] >> 24); };
            CHECK(alpha(190, 220) > 12 && alpha(230, 250) > 12, "light falls next to the block: " << alpha(190, 220) << " " << alpha(230, 250)); CHECK(alpha(40, 40) == 0 && alpha(60, 360) == 0, "and not far away"); CHECK(alpha(500, 180) == 0, "nor on what is bright: " << alpha(500, 180));
            CHECK(crt.follow(now += 100.0, 50.0, bounds, by, layer, nothing).empty() && crt.follow(now += 100.0, 50.0, bounds, by, layer, nothing).empty(), "nothing new: no work");
            // the block goes out: the glow goes with it, and a piece of it asks for a piece of the window only
            { auto& l = const_cast<juce::Image&>(layers[1]); l.clear({ juce::roundToInt(190 * sharp), juce::roundToInt(190 * sharp), juce::roundToInt(90 * sharp), juce::roundToInt(60 * sharp) }); }
            crt.changed(1, juce::Rectangle<int>(196, 196, 72, 48)); juce::Rectangle<int> piece; for (int i = 0; i < 2; ++i) for (const auto& r : crt.follow(now += 100.0, 50.0, bounds, by, layer, nothing)) piece = piece.getUnion(r);
            CHECK(!piece.isEmpty() && piece.getWidth() < 330 && piece.contains(200, 200), "only there: " << piece.toString()); CHECK(alpha(190, 220) == 0, "the glow is out"); const auto inPieces = crt.shown;
            { const double worked = crt.last; crt.changed(1, juce::Rectangle<int>(196, 196, 72, 48)); crt.follow(worked + 49.0, 50.0, bounds, by, layer, nothing); CHECK(crt.fresh && crt.last == worked, "not so often"); }
            const auto tiles = crt.mixed; crt.clear(); show(); for (int i = 0; i < 3; ++i) crt.follow(now += 100.0, 50.0, bounds, by, layer, nothing);
            int most = 0; for (size_t i = 0; i < inPieces.size() && i < crt.shown.size(); ++i) for (int k = 0; k < 32; k += 8) most = juce::jmax(most, std::abs(static_cast<int>(inPieces[i] >> k & 255) - static_cast<int>(crt.shown[i] >> k & 255))); CHECK(most <= 3, "worked out in pieces = worked out at once: " << most);
            if (way == 1) { bool same = tiles.size() == crt.mixed.size() && !tiles.empty(); int far = 0; for (size_t i = 0; same && i < tiles.size(); ++i) far = juce::jmax(far, compare(tiles[i], crt.mixed[i], 3).most); CHECK(same && far <= 4, "and the ready picture, too: " << far); }
        }
        int most = 0; for (size_t i = 0; i < glows[0].size(); ++i) for (int k = 0; k < 32; k += 8) most = juce::jmax(most, std::abs(static_cast<int>(glows[0][i] >> k & 255) - static_cast<int>(glows[1][i] >> k & 255)));
        CHECK(most < 32, "graphics card and processor find the same glow: " << most); const auto d = compare(screens[0], screens[1], 24); CHECK(d.points < w * h / 100 && d.average < 2.5, "and show the same screen (" << sharp << "): " << d);
    }
}

// e: the CRT screen in the window
static void theTube(const juce::File& pictures)
{
    for (const int mode : { static_cast<int>(G::high), static_cast<int>(G::toaster) }) for (const bool processorPaints : { false, true })
    {
        start(G::high); Page page(5); auto& e = page.e; juce::MemoryBlock before, after; page.p.getStateInformation(before); const juce::String name = juce::String(G::name(mode)) + (processorPaints ? " (processor)" : " (card)");
        page.choose(mode, false); page.picture(1.0f, processorPaints); const auto without = page.picture(1.0f, processorPaints); page.choose(mode, true); const auto with = page.tube(1.0f, processorPaints);
        if (pictures != juce::File()) save(with, pictures, "tube_" + name);
        CHECK(e.presetPreferences->getBoolValue("crtScreen", false) && e.layers != nullptr, name << ": it is remembered"); CHECK(with.getPixelAt(0, 0).getPerceivedBrightness() < 0.02f && with.getPixelAt(1279, 767).getPerceivedBrightness() < 0.02f, "round corners");
        const juce::Rectangle<int> middle(100, 100, 1080, 570); const double a = brightness(without, middle), b = brightness(with, middle); CHECK(b < a * 1.02 && b > a * 0.74, name << ": not much darker: " << a << " -> " << b);
        CHECK(brightness(with, middle, 1, 3) > brightness(with, middle, 2, 3) * 1.12, name << ": rows of light");
        // it goes on: another cell lights up. Drawn in pieces = drawn at once
        page.play(12); page.go(120.0); e.animationTick(); page.tube(1.0f, processorPaints); const auto pieces = page.tube(1.0f, processorPaints); e.layers->releaseResources(); e.repaint(); const auto whole = page.tube(1.0f, processorPaints); const auto same = compare(pieces, whole, 5); CHECK(same.points < 400, name << ": pieces = all at once: " << same);
        // the music stops: the glass stays. Without the CRT screen the layers go, and nothing is left of it
        page.stop(); page.go(3000.0); CHECK(e.layers != nullptr, name << ": it stays when nothing plays"); page.choose(mode, false); const auto off = page.picture(1.0f, processorPaints); page.choose(mode, true); page.tube(1.0f, processorPaints); page.choose(mode, false); const auto back = compare(off, page.picture(1.0f, processorPaints), 0); CHECK(back.points == 0, name << ": nothing is left of it: " << back);
        page.go(3000.0); CHECK((e.layers != nullptr) == (mode == G::toaster || G::byProcessor()), name << ": the layers go when nobody needs them"); page.p.getStateInformation(after); CHECK(before == after, "the song knows nothing of it");
    }
    {   // another size, a fine screen, a window over the page, and the window goes away in the middle of it
        start(G::high); Page page(0); page.choose(G::high, true); page.tube(2.0f); page.e.setSize(1500, 900); page.holder->setSize(1500, 900); const auto big = page.tube(1.0f); CHECK(big.getWidth() == 1500 && big.getPixelAt(1499, 899).getPerceivedBrightness() < 0.02f, "a new size gets a new glass");
        page.e.showBandPanel(); page.go(600.0); const auto open = page.tube(1.0f); if (pictures != juce::File()) save(open, pictures, "tube_window"); CHECK(compare(big, open, 30).points > 100000, "COMPOSITION is open under the glass"); page.e.dismissContainedPanel(); page.go(600.0); page.tube(1.0f); page.e.setCrt(false);
    }
    start(G::high);
}

// f: the page put together in one go (PnordeOnePass.h), the way a Mac and Linux do it
static void inOneGo(const juce::File& pictures)
{
    static const char* names[] { "without HPPD", "HPPD", "HPPD with BLEED", "BLEED around an open window" };
    for (const float sharp : { 1.0f, 1.25f, 1.5f, 2.0f })
    {
        start(G::high); Page page(5); auto& e = page.e; auto& p = page.p; page.choose(G::high, false); p.setExperimentalLightsEnabled(true); p.setDarknessPercent(45);
        for (int look = 0; look < 4; ++look)
        {   // the same moment, both ways
            if (look == 1) { p.setPsychedelicEnabled(true); p.setPsychedelicIntensity(36); p.setVibesBleed(0); }
            if (look == 2) p.setVibesBleed(40);
            if (look == 3) { e.showBandPanel(); page.go(600.0); }
            for (int i = 0; i < 6; ++i) { page.play(3); page.go(40.0); e.animationTick(); }
            const auto one = page.picture(sharp, true);
            PnordeLayers::quickPainter() = false; e.layers->releaseResources(); const auto mixed = page.picture(sharp, true);
            PnordeLayers::inOnePass() = false; const auto usual = page.picture(sharp, true); PnordeLayers::inOnePass() = PnordeLayers::quickPainter() = true;
            const int all = one.getWidth() * one.getHeight(); const juce::String name = juce::String(sharp) + ", " + names[look];
            const auto d = compare(mixed, usual, sharp < 1.75f ? 8 : 20);      // from 1.75 on HPPD is a little coarser
            CHECK(e.layers != nullptr && d.points >= 0 && d.points < all / 5000 && d.average < 1.5, name << ", put together: " << d);
            const auto q = compare(one, mixed, 24); CHECK(q.points >= 0 && q.points < all / 20000 && q.average < 0.8, name << ", painted by PnordeQuickPainter.h: " << q);      // group g: its edges are a little more exact than JUCE's
            std::cout << "  " << name << ": put together: " << d << " | painted: " << q << "\n";
            if (pictures != juce::File()) { save(one, pictures, "one_" + name); save(mixed, pictures, "mixed_" + name); save(usual, pictures, "usual_" + name); }
            if (look > 0) CHECK(e.vibes.picture().isValid() && e.sheetBetween().behind > 0.5f && (look < 2) == (e.sheetBetween().over == 0.0f), name << ": HPPD is there");
        }
        // Only what is new is mixed again, and sometimes only a part of the window is asked for. It must look as if all of it was mixed.
        juce::Random dice(static_cast<juce::int64>(sharp * 100.0f)); bool open = true;
        for (int i = 0; i < 14; ++i)
        {
            const int what = i % 7;
            if (what == 0) { page.play(4); page.go(40.0); e.animationTick(); }
            else if (what == 1) { p.setLaneValue(2, dice.nextInt(16), dice.nextInt(100)); e.repaint(e.cell(2, dice.nextInt(16)).toNearestInt().expanded(4)); }
            else if (what == 2) p.setVibesBleed(dice.nextInt(50));
            else if (what == 3) { if (open) e.dismissContainedPanel(); else e.showBandPanel(); open = !open; page.go(600.0); }
            else if (what == 4) { p.setPsychedelicIntensity(10 + dice.nextInt(30)); page.play(2); e.animationTick(); }
            else if (what == 5) { page.play(3); page.go(27.0); e.animationTick(); e.repaint(100, 100, 300, 200); }
            else { p.setPsychedelicEnabled(!p.getPsychedelicEnabled()); page.play(2); page.go(30.0); e.animationTick(); }
            for (int k = dice.nextInt(3); --k >= 0;) page.holder->createComponentSnapshot({ dice.nextInt(900), dice.nextInt(500), 60 + dice.nextInt(300), 40 + dice.nextInt(200) }, true, sharp, juce::SoftwareImageType());
            const auto pieces = page.picture(sharp, true); if (e.layers != nullptr) e.layers->onePass.clear(); const auto whole = page.picture(sharp, true); const auto d = compare(pieces, whole, 0);
            if (d.points != 0 && pictures != juce::File()) { save(pieces, pictures, "step" + juce::String(i) + "_" + juce::String(sharp) + "_pieces"); save(whole, pictures, "step" + juce::String(i) + "_" + juce::String(sharp) + "_whole"); }
            CHECK(d.points == 0, sharp << ", step " << i << ": in pieces = at once: " << d);
        }
    }
    start(G::high);
}

// g: the quick painter (PnordeQuickPainter.h) paints cells and frames like JUCE's own one
struct Order { int kind = 0; juce::Rectangle<float> r; float a = 0.0f, b = 0.0f; juce::Colour colour; };
static void carryOut(juce::Graphics& g, const std::vector<Order>& orders)
{
    std::vector<bool> open;                                              // what has been begun: true = a see-through layer
    static const auto dots = [] { juce::Image one(juce::Image::ARGB, 9, 5, true, juce::SoftwareImageType()); one.setPixelAt(1, 1, juce::Colours::white); one.setPixelAt(2, 1, juce::Colours::orange); one.setPixelAt(6, 4, juce::Colours::red.withAlpha(0.5f)); return one; }();
    const auto end = [&] { if (open.empty()) return; if (open.back()) g.endTransparencyLayer(); else g.restoreState(); open.pop_back(); };
    const auto begin = [&] { g.saveState(); open.push_back(false); };
    for (const auto& o : orders)
    {
        const auto whole = o.r.toNearestInt(); g.setColour(o.colour);
        switch (o.kind)
        {
            case 0: g.fillRoundedRectangle(o.r, o.a); break;
            case 1: g.drawRoundedRectangle(o.r, o.a, o.b); break;
            case 2: g.fillRect(o.r); break;
            case 3: g.fillRect(whole); break;
            case 4: begin(); g.reduceClipRegion(whole); break;
            case 5: end(); break;
            case 6: begin(); g.excludeClipRegion(whole.reduced(whole.getWidth() / 4, whole.getHeight() / 4)); break;
            case 7: begin(); g.setOrigin(whole.getX() / 8, whole.getY() / 8); break;
            case 8: begin(); g.addTransform(juce::AffineTransform::scale(0.7f + o.a * 0.1f)); break;
            case 9: begin(); g.addTransform(juce::AffineTransform::translation(o.a, o.b)); break;
            case 10: g.setOpacity(0.3f + o.b * 0.1f); g.fillRoundedRectangle(o.r, o.a); break;
            case 11: { begin(); juce::RectangleList<int> list; list.add(whole); list.add(whole.translated(40, 30)); g.reduceClipRegion(list); break; }
            case 12: g.setGradientFill({ o.colour, 0.0f, o.r.getY(), o.colour.withAlpha(0.1f), 0.0f, o.r.getBottom(), false }); g.fillRoundedRectangle(o.r, o.a); break;
            case 13: begin(); g.addTransform(juce::AffineTransform::rotation(o.a * 0.05f, 150.0f, 100.0f)); break;
            case 14: { begin(); juce::Path round; round.addEllipse(o.r.expanded(20.0f)); g.reduceClipRegion(round); break; }
            case 15: g.beginTransparencyLayer(0.7f); open.push_back(true); break;
            case 18: g.fillPath(PnordeStyle::chamfer(o.r, o.a)); break;
            case 19: { juce::Path three; three.addTriangle(o.r.getTopLeft(), o.r.getBottomRight(), { o.r.getX() + o.a, o.r.getBottom() }); g.fillPath(three); break; }
            case 20: g.setGradientFill({ o.colour, 0.0f, o.r.getY(), o.colour.withAlpha(0.1f), 0.0f, o.r.getBottom(), false }); g.fillPath(PnordeStyle::chamfer(o.r, o.a, true, true, false, true)); g.fillRect(o.r.translated(9.0f, 70.0f)); break;
            case 21: { juce::Path star; star.addStar(o.r.getCentre(), 5, o.a, o.a * 2.0f + 6.0f); g.fillPath(star, juce::AffineTransform::translation(3.0f, 2.0f)); break; }
            case 16: g.setFont(o.b < 1.5f ? PnordeFonts::mono(8.0f + o.a, true) : PnordeFonts::ui(8.0f + o.a)); g.drawText("7.0 PLAY", o.r, juce::Justification::centred, false); break;
            case 22: g.strokePath(PnordeStyle::chamfer(o.r, o.a), juce::PathStrokeType(o.b)); break;
            case 23: { juce::Path open; open.startNewSubPath(o.r.getTopLeft()); open.lineTo(o.r.getBottomRight()); open.lineTo(o.r.getBottomLeft()); g.strokePath(open, juce::PathStrokeType(o.b)); g.strokePath(PnordeStyle::chamfer(o.r, o.a, true, true, true, true), juce::PathStrokeType(o.b, juce::PathStrokeType::curved)); break; }
            case 24: g.setTiledImageFill(dots, 0, 0, 0.2f + o.a * 0.05f); g.fillRect(whole); break;
            case 25: { juce::ColourGradient three(o.colour, o.r.getTopLeft(), o.colour.withAlpha(0.2f), o.r.getBottomRight(), false); three.addColour(0.4, o.colour.contrasting(0.5f)); g.setGradientFill(three); g.fillRect(whole); break; }
            default: g.fillAll(o.colour.withAlpha(0.15f)); break;
        }
    }
    while (!open.empty()) end();
}
static void quickShapes(const juce::File& pictures)
{
    const juce::SoftwareImageType plain; juce::Random dice(1990); PnordeLetters letters;
    const auto some = [&](float from, float to) { return from + dice.nextFloat() * (to - from); };
    const auto order = [&](int kind) { const float w = some(3.0f, 90.0f), h = some(3.0f, 60.0f); return Order { kind, { some(-20.0f, 280.0f), some(-20.0f, 180.0f), w, h }, some(1.0f, 12.0f), some(0.6f, 3.0f), juce::Colour(static_cast<juce::uint32>(dice.nextInt())).withAlpha(some(0.1f, 1.0f)) }; };
    struct Result { int off = 0; double average = 0.0; };                // off: points that are clearly different
    const auto both = [&](float scale, const std::vector<Order>& orders, const juce::String& name)
    {
        juce::Image quick(juce::Image::ARGB, 400, 300, true, plain), usual(juce::Image::ARGB, 400, 300, true, plain);
        { PnordeQuickPainter painter(quick, &letters); juce::Graphics g(painter); g.addTransform(juce::AffineTransform::scale(scale)); carryOut(g, orders); }
        { juce::Graphics g(usual); g.addTransform(juce::AffineTransform::scale(scale)); carryOut(g, orders); }
        Result r; const juce::Image::BitmapData x(quick, juce::Image::BitmapData::readOnly), y(usual, juce::Image::BitmapData::readOnly);
        for (int v = 0; v < 300; ++v) for (int u = 0; u < 400 * 4; u += 4)
        {
            int one = 0; for (int k = 0; k < 4; ++k) one = juce::jmax(one, std::abs(x.getLinePointer(v)[u + k] - y.getLinePointer(v)[u + k]));
            r.average += one; if (one > 60) ++r.off;
        }
        r.average /= 120000.0;
        if (pictures != juce::File() && name.isNotEmpty()) { save(quick, pictures, name + "_quick"); save(usual, pictures, name + "_usual"); }
        return r;
    };
    // every letter, beginning at each of the eight places within a point: exactly as JUCE writes it
    int different = 0; juce::String which;
    for (const auto& font : { PnordeFonts::ui(13.0f), PnordeFonts::ui(17.5f, true), PnordeFonts::mono(11.0f, true), PnordeFonts::mono(22.0f, false), juce::Font(juce::FontOptions(19.0f)) })
        for (int code = 33; code < 256; ++code)
            for (int step = 0; step < PnordeLetters::steps; ++step)
            {
                if (code > 126 && code < 161) continue;
                juce::Image quick(juce::Image::ARGB, 60, 50, true, plain), usual(juce::Image::ARGB, 60, 50, true, plain);
                juce::GlyphArrangement letter; letter.addLineOfText(font, juce::String::charToString(static_cast<juce::juce_wchar>(code)), 15.0f + static_cast<float>(step) / 8.0f, 30.0f);
                { PnordeQuickPainter painter(quick, &letters); juce::Graphics g(painter); g.setColour(juce::Colours::orange); letter.draw(g); }
                { juce::Graphics g(usual); g.setColour(juce::Colours::orange); letter.draw(g); }
                const juce::Image::BitmapData x(quick, juce::Image::BitmapData::readOnly), y(usual, juce::Image::BitmapData::readOnly); int most = 0;
                for (int v = 0; v < 50; ++v) for (int u = 0; u < 240; ++u) most = juce::jmax(most, std::abs(x.getLinePointer(v)[u] - y.getLinePointer(v)[u]));
                if (most > 2) { ++different; if (which.length() < 200) which << juce::String::charToString(static_cast<juce::juce_wchar>(code)) << step << " (" << most << ") "; }
            }
    CHECK(different == 0, different << " letters are not as JUCE writes them: " << which);
    // the background: a gradient across everything, and a pattern on it
    for (const float scale : { 0.75f, 1.0f, 1.1f, 1.25f, 1.5f, 1.875f, 2.0f, 2.3f })
    {
        const juce::Rectangle<float> all(0.0f, 0.0f, 400.0f, 300.0f), most(0.0f, 31.0f, 400.0f, 269.0f);
        const auto r = both(scale, { { 25, all, 0.0f, 0.0f, juce::Colours::darkblue }, { 24, most, 9.0f, 0.0f, {} } }, "background_" + juce::String(scale));
        CHECK(r.off == 0 && r.average < 0.5, "the background at " << scale << ": " << r.off << " points are off, average " << r.average);
    }
    for (const float scale : { 1.0f, 1.25f, 1.5f, 2.0f })
    {
        static const char* names[] { "filled", "frame", "rectangle", "whole rectangle", "plate", "triangle", "words", "line of a plate" };
        for (int number = 0; number < 8; ++number)
        {   // One shape at a time. Which of the two painters is nearer to a picture that is eight times as sharp?
            const int kind = number < 4 ? number : number == 6 ? 16 : number == 7 ? 22 : number + 14;
            static constexpr int W = 240, H = 180, more = 8; double ours = 0.0, juces = 0.0, worst = 0.0;      // worst: how much less exact than JUCE one of the shapes is
            for (int i = 0; i < 60; ++i)
            {
                auto o = order(kind); o.r.setPosition(some(3.0f, 15.0f), some(3.0f, 15.0f)); o.colour = juce::Colours::white; const std::vector<Order> one { o };
                juce::Image quick(juce::Image::ARGB, W, H, true, plain), usual(juce::Image::ARGB, W, H, true, plain), sharp(juce::Image::ARGB, W * more, H * more, true, plain);
                { PnordeQuickPainter painter(quick, &letters); juce::Graphics g(painter); g.addTransform(juce::AffineTransform::scale(scale)); carryOut(g, one); }
                { juce::Graphics g(usual); g.addTransform(juce::AffineTransform::scale(scale)); carryOut(g, one); }
                { juce::Graphics g(sharp); g.addTransform(juce::AffineTransform::scale(scale * more)); carryOut(g, one); }
                const juce::Image::BitmapData x(quick, juce::Image::BitmapData::readOnly), y(usual, juce::Image::BitmapData::readOnly), z(sharp, juce::Image::BitmapData::readOnly); double mine = 0.0, theirs = 0.0;
                for (int v = 0; v < H; ++v) for (int u = 0; u < W; ++u)
                {
                    int sum = 0; for (int k = 0; k < more; ++k) for (int l = 0; l < more; ++l) sum += z.getLinePointer(v * more + k)[(u * more + l) * 4 + 3];
                    const double truth = sum / static_cast<double>(more * more); mine += std::abs(x.getLinePointer(v)[u * 4 + 3] - truth); theirs += std::abs(y.getLinePointer(v)[u * 4 + 3] - truth);
                }
                ours += mine; juces += theirs; worst = juce::jmax(worst, mine - theirs);
            }
            std::cout << "  " << names[number] << " at " << scale << ": wrong by " << ours / 60.0 << " (JUCE " << juces / 60.0 << "), one shape at most " << worst << " more than JUCE\n";
            CHECK(ours <= juces * (number == 6 ? 1.5 : 1.0) && worst < (number == 6 ? 4000.0 : 1000.0), names[number] << " at " << scale << ": the quick painter is less exact than JUCE: " << ours / 60.0 << " and " << juces / 60.0 << ", worst " << worst);
        }
        // anything after anything: places that are cut off, moved, turned, see-through
        static constexpr int kinds[] { 0, 0, 0, 0, 1, 1, 1, 1, 2, 3, 4, 4, 5, 5, 5, 5, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 18, 19, 20, 20, 21, 16, 22, 22, 23, 24, 24, 25, 25 };
        Result all; int worst = 0;
        for (int i = 0; i < 250; ++i)
        {
            std::vector<Order> orders; for (int k = 0; k < 40; ++k) orders.push_back(order(kinds[dice.nextInt(static_cast<int>(std::size(kinds)))]));
            const auto r = both(scale, orders, i < 2 ? "shapes_" + juce::String(scale) + "_" + juce::String(i) : juce::String()); worst = juce::jmax(worst, r.off); all.off += r.off; all.average += r.average / 250.0;
        }
        std::cout << "  anything at " << scale << ": clearly different points: " << all.off << " (one picture: " << worst << "), average " << all.average << "\n";
        CHECK(worst < 30 && all.average < 0.3, "anything after anything at " << scale << ": " << worst << " points of one picture are off, average " << all.average);
    }
}

// h: the helper threads (PnordeHelpers.h) do every part of a job, and each only once
static void helping()
{
    for (const int threads : { 0, 1, 3 })
    {
        PnordeHelpers helpers(threads); juce::Random dice(3); int wrong = 0, atOnce = 0; std::array<std::atomic<int>, PnordeHelpers::most + 1> used {}, working {};
        for (int round = 0; round < 3000; ++round)
        {
            const int size = dice.nextInt(60); std::vector<int> done(static_cast<size_t>(size), 0);
            helpers.share(size, [&](int number, int who)
            {
                const auto w = static_cast<size_t>(who); if (++working[w] != 1) ++wrong; ++used[w];
                volatile int work = 0; for (int i = 0; i < 300; ++i) work = work + i;
                ++done[static_cast<size_t>(number)]; --working[w];
            });
            for (const int d : done) wrong += d != 1;
        }
        for (const auto& u : used) atOnce += u > 0;
        CHECK(wrong == 0 && helpers.count() == threads && (threads == 0 ? atOnce == 1 : atOnce > 1), threads << " helpers: " << wrong << " mistakes, " << atOnce << " worked");
        // two windows at the same time (Linux may give each its own thread): one of them does it alone
        std::atomic<int> sum { 0 }; const auto many = [&] { for (int i = 0; i < 400; ++i) helpers.share(20, [&](int number, int) { sum += number; }); }; std::thread other(many); many(); other.join();
        CHECK(sum == 2 * 400 * 190, "two at once: " << sum);
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; const juce::TemporaryFile testSettings(".settings"); PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    const juce::StringArray args(argv + 1, argc - 1); const auto only = args.contains("--only") ? args[args.indexOf("--only") + 1] : juce::String("abcdefgh"); const juce::File pictures = args.contains("--pictures") ? juce::File(args[args.indexOf("--pictures") + 1]) : juce::File();
    if (only.containsChar('a')) theComputer();
    if (only.containsChar('b')) theOldScreen();
    if (only.containsChar('c')) theModes(pictures);
    if (only.containsChar('d')) theGlass();
    if (only.containsChar('e')) theTube(pictures);
    if (only.containsChar('f')) inOneGo(pictures);
    if (only.containsChar('g')) quickShapes(pictures);
    if (only.containsChar('h')) helping();
    std::cout << (failures == 0 ? "graphics quality and CRT screen: all good\n" : "graphics quality and CRT screen: " + std::to_string(failures) + " failures\n");
    return failures == 0 ? 0 : 1;
}
