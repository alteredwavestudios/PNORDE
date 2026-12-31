// ============================================================================
// speed_drawing.cpp - v1.0.0 how fast is PNORDE drawn on this computer?
// ============================================================================
// WHAT IT DOES
//   Opens PNORDE in a real window, lets a full song play, and says for a few looks of the page (lights, HPPD, TOASTER ...):
//   how many pictures a second really came, how long one of them took, and how busy the processor was.
// WHO USES IT
//   Whoever changes PnordeLayers.h, PnordeGraphics.h or the painting. It is no test: it cannot fail, it only measures.
//   Mac: bash scripts/build-mac.sh --speed      Windows and Linux: -DPNORDE_BUILD_SPEED_TEST=ON, then PnordeSpeed --window yes
// HOW IT WORKS
//   The song is played by a thread of its own, in real time, as a DAW does it. Every look gets a moment to settle and is then
//   measured for some seconds. On a Mac and on Linux this happens in three ways: as JUCE does it by itself, with the page put
//   together by PNORDE, and as PNORDE really does it. On a Mac it is built twice, too: PnordeSpeedOldMac is what 1.0 beta 1 did.
//     --seconds <n>   how long each look is measured
//     --sharp <n>     points of the screen for each point of the window (2 = like the screen of a MacBook)
//     --only <n>      only the look with this number
//     --kinds yes     at the end: which kind of drawing costs how much, in the layer of the lanes and in the one of the lights,
//                     how long it takes to put the finished layers together, and how long one point takes (PnordePoints.h)
//     --shots <folder>   a picture of the real screen after each look (Mac)
// BE CAREFUL
//   The numbers of two computers cannot be compared, only two ways of drawing on the same one.
//   It opens a window in front of everything, for about a minute. That is why it wants to hear --window yes.
// ============================================================================
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <atomic>
#include <chrono>
#include <iomanip>
#include <map>
#include <thread>
#if ! JUCE_WINDOWS
 #include <sys/resource.h>
 #include <time.h>
#endif
using Editor = PolyrhythmMIDIEditor;

namespace
{
double now() { return juce::Time::getMillisecondCounterHiRes(); }
// How long the processor has worked: for the whole program, and for this thread only (it draws the window). In ms.
double workOfProgram()
{
   #if JUCE_WINDOWS
    FILETIME a, b, kernel, user; GetProcessTimes(GetCurrentProcess(), &a, &b, &kernel, &user);
    const auto ms = [](FILETIME t) { return static_cast<double>((static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime) / 10000.0; };
    return ms(kernel) + ms(user);
   #else
    rusage r {}; getrusage(RUSAGE_SELF, &r);
    const auto ms = [](const timeval& t) { return static_cast<double>(t.tv_sec) * 1000.0 + static_cast<double>(t.tv_usec) / 1000.0; };
    return ms(r.ru_utime) + ms(r.ru_stime);
   #endif
}
double workOfThread()
{
   #if JUCE_WINDOWS
    FILETIME a, b, kernel, user; GetThreadTimes(GetCurrentThread(), &a, &b, &kernel, &user);
    const auto ms = [](FILETIME t) { return static_cast<double>((static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime) / 10000.0; };
    return ms(kernel) + ms(user);
   #else
    timespec t {}; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return static_cast<double>(t.tv_sec) * 1000.0 + static_cast<double>(t.tv_nsec) / 1.0e6;
   #endif
}
// Stands between PNORDE and the painter, passes everything on, and writes down how long each kind of drawing takes.
struct Watch final : juce::LowLevelGraphicsContext
{
    struct Kind { int times = 0; double ms = 0.0; };
    using List = std::map<juce::String, Kind>;
    Watch(juce::LowLevelGraphicsContext& painter, List& listToFill) : to(painter), list(listToFill) {}
    // Counts from here to the end of the block it stands in.
    struct Clock { Kind& kind; double from = now(); ~Clock() { ++kind.times; kind.ms += now() - from; } };
    Clock clock(const juce::String& name) const { return { list[name] }; }
    bool isVectorDevice() const override { return to.isVectorDevice(); }
    void setOrigin(juce::Point<int> o) override { const auto c = clock("state"); to.setOrigin(o); }
    void addTransform(const juce::AffineTransform& t) override { const auto c = clock("state"); to.addTransform(t); }
    float getPhysicalPixelScaleFactor() const override { return to.getPhysicalPixelScaleFactor(); }
    bool clipToRectangle(const juce::Rectangle<int>& r) override { const auto c = clock("clip"); return to.clipToRectangle(r); }
    bool clipToRectangleList(const juce::RectangleList<int>& r) override { const auto c = clock("clip"); return to.clipToRectangleList(r); }
    void excludeClipRectangle(const juce::Rectangle<int>& r) override { const auto c = clock("clip"); to.excludeClipRectangle(r); }
    void clipToPath(const juce::Path& p, const juce::AffineTransform& t) override { const auto c = clock("clip to a shape"); to.clipToPath(p, t); }
    void clipToImageAlpha(const juce::Image& i, const juce::AffineTransform& t) override { const auto c = clock("clip to a picture"); to.clipToImageAlpha(i, t); }
    bool clipRegionIntersects(const juce::Rectangle<int>& r) override { const auto c = clock("clip asked"); return to.clipRegionIntersects(r); }
    juce::Rectangle<int> getClipBounds() const override { const auto c = clock("clip asked"); return to.getClipBounds(); }
    bool isClipEmpty() const override { return to.isClipEmpty(); }
    void saveState() override { const auto c = clock("state"); to.saveState(); }
    void restoreState() override { const auto c = clock("state"); to.restoreState(); }
    void beginTransparencyLayer(float o) override { const auto c = clock("see-through layer"); to.beginTransparencyLayer(o); }
    void endTransparencyLayer() override { const auto c = clock("see-through layer"); to.endTransparencyLayer(); }
    void setFill(const juce::FillType& f) override { const auto c = clock("state"); with = f.isGradient() ? " with a gradient" : f.isTiledImage() ? " with a pattern" : ""; to.setFill(f); }
    void setOpacity(float o) override { to.setOpacity(o); }
    void setImageBlendMode(juce::BlendMode b) override { to.setImageBlendMode(b); }
    void setInterpolationQuality(juce::Graphics::ResamplingQuality q) override { to.setInterpolationQuality(q); }
    void fillRect(const juce::Rectangle<int>& r, bool replace) override { const auto c = clock((r.getWidth() * r.getHeight() > 60000 ? "big rectangle" : "rectangle") + with); to.fillRect(r, replace); }
    void fillRect(const juce::Rectangle<float>& r) override { const auto c = clock("rectangle" + with); to.fillRect(r); }
    void fillRectList(const juce::RectangleList<float>& r) override { const auto c = clock("rectangles" + with); to.fillRectList(r); }
    void fillPath(const juce::Path& p, const juce::AffineTransform& t) override { const auto c = clock("shape" + with); to.fillPath(p, t); }
    void drawRect(const juce::Rectangle<float>& r, float t) override { const auto c = clock("frame"); to.drawRect(r, t); }
    void strokePath(const juce::Path& p, const juce::PathStrokeType& s, const juce::AffineTransform& t) override { const auto c = clock("line of a shape"); to.strokePath(p, s, t); }
    void drawImage(const juce::Image& i, const juce::AffineTransform& t) override { const auto c = clock("picture " + juce::String(i.getWidth()) + "x" + juce::String(i.getHeight())); to.drawImage(i, t); }
    void drawLine(const juce::Line<float>& l) override { const auto c = clock("line"); to.drawLine(l); }
    void drawLineWithThickness(const juce::Line<float>& l, float t) override { const auto c = clock("line"); to.drawLineWithThickness(l, t); }
    void setFont(const juce::Font& f) override { const auto c = clock("font"); to.setFont(f); }
    const juce::Font& getFont() override { return to.getFont(); }
    void drawGlyphs(juce::Span<const uint16_t> g, juce::Span<const juce::Point<float>> p, const juce::AffineTransform& t) override { const auto c = clock("words"); to.drawGlyphs(g, p, t); }
    std::unique_ptr<juce::ImageType> getPreferredImageTypeForTemporaryImages() const override { return to.getPreferredImageTypeForTemporaryImages(); }
    void drawRoundedRectangle(const juce::Rectangle<float>& r, float corner, float t) override { const auto c = clock("round frame"); to.drawRoundedRectangle(r, corner, t); }
    void fillRoundedRectangle(const juce::Rectangle<float>& r, float corner) override { const auto c = clock("round rectangle" + with); to.fillRoundedRectangle(r, corner); }
    void drawEllipse(const juce::Rectangle<float>& r, float t) override { const auto c = clock("circle line"); to.drawEllipse(r, t); }
    void fillEllipse(const juce::Rectangle<float>& r) override { const auto c = clock("circle" + with); to.fillEllipse(r); }
    uint64_t getFrameId() const override { return to.getFrameId(); }
    juce::LowLevelGraphicsContext& to; List& list; juce::String with;
};
struct Look { const char* name; int hppd, bleed, quality; bool tube = false; };      // tube: with the CRT screen
const Look looks[]
{
    { "lanes and lights",       0,  0,  PnordeGraphics::high },
    { "HPPD behind the lanes",  30, 0,  PnordeGraphics::high },
    { "HPPD with BLEED",        30, 30, PnordeGraphics::high },
    { "the same, NORMAL",       30, 30, PnordeGraphics::normal },
    { "the same, LOW",          30, 30, PnordeGraphics::low },
    { "TOASTER",                30, 30, PnordeGraphics::toaster },
    { "lanes, lights, CRT",     0,  0,  PnordeGraphics::high, true },
    { "HPPD, BLEED, CRT",       30, 30, PnordeGraphics::high, true },
    { "TOASTER, CRT",           30, 30, PnordeGraphics::toaster, true },
};
constexpr int lookCount = static_cast<int>(std::size(looks));

struct Holder final : juce::Component
{
    explicit Holder(Editor& e) { setOpaque(true); setSize(e.getWidth(), e.getHeight()); addAndMakeVisible(e); e.setTopLeftPosition(0, 0); }
    ~Holder() override { removeAllChildren(); }
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colours::black); }
};

// How the page is drawn: by JUCE alone, put together by PNORDE (PnordeOnePass.h), or painted by PNORDE, too (PnordeQuickPainter.h).
enum Way { layers = 0, onePass, ownPainter };
// How long one point takes, in each kind of row. Much more than 1 ns: the compiler did not manage to do several at once.
void sayPoints()
{
    namespace Points = PnordePoints; using Row = std::vector<Points::Point>;
    constexpr int count = 4096; juce::Random random(1); Row below(count, 0xff203040u), above(count), narrow(count + 1);
    std::vector<std::uint8_t> strength(count); std::vector<Points::Spot> spots(count);
    const auto any = [&] { return static_cast<juce::uint8>(random.nextInt(256)); };
    for (size_t i = 0; i < count; ++i)
    {
        above[i] = juce::Colour(any(), any(), any(), any()).getPixelARGB().getNativeARGB(); narrow[i] = juce::Colour(any(), any(), any()).getPixelARGB().getNativeARGB();
        strength[i] = any(); spots[i] = { static_cast<int>(i / 4), static_cast<Points::Point>(i % 4 * 64) };
    }
    const auto say = [&](const char* what, auto&& work)
    {
        double best = 1.0e9; for (int t = 0; t < 40; ++t) { const double from = now(); for (int i = 0; i < 50; ++i) work(); best = juce::jmin(best, now() - from); }
        std::cout << what << std::fixed << std::setprecision(2) << best * 1.0e6 / (50.0 * count) << " ns";
    };
    std::cout << "    one point: ";
    say("laid on another ", [&] { Points::lay(below.data(), above.data(), count); }); say(", see-through ", [&] { Points::lay(below.data(), above.data(), 77u, count); });
    say(", through a mask ", [&] { Points::shine(below.data(), strength.data(), 0xff40c0a0u, count); }); say(", between two rows ", [&] { Points::mix(below.data(), above.data(), narrow.data(), 99u, count); });
    say(", stretched ", [&] { Points::stretch(below.data(), narrow.data(), spots.data(), count); }); std::cout << ((below[7] & 1u) != 0 ? " \n" : "\n");      // somebody has to need the result
}

// Shows one look after the other and writes down what it sees.
class Director final : private juce::Timer
{
public:
    Director(Rig& rigToUse, double seconds, int only, std::vector<int> waysToTry, bool kinds, juce::File folder) : r(rigToUse), e(*rigToUse.editor), measureMs(seconds * 1000.0), shots(std::move(folder)), beats(&e, [this](double) { ++beat; })
    {
        for (int way : waysToTry) for (int i = 0; i < lookCount; ++i) if (only < 0 || only == i) plan.push_back({ way, i, pace });
        if (kinds) { plan.push_back({ waysToTry.back(), 0, eachKind }); if (waysToTry.back() != layers) plan.push_back({ waysToTry.back(), 2, together }); }
        begin(); startTimer(20);
    }
private:
    enum What { pace = 0, eachKind, together };
    struct Part { int way, look; What what; };
    void begin()
    {
        const auto& part = plan[at]; const auto& look = looks[part.look];
        PnordeLayers::inOnePass() = part.way != layers; PnordeLayers::quickPainter() = part.way == ownPainter; if (e.layers != nullptr) e.layers->releaseResources();
        for (auto& l : lists) l.clear();
        r.p.setPsychedelicEnabled(look.hppd > 0); r.p.setPsychedelicIntensity(look.hppd); r.p.setVibesBleed(look.bleed);
        PnordeGraphics::state().crt = look.tube; e.useGraphics(look.quality, PnordeGraphics::high); e.applyAccess(); e.repaint();
        since = now(); measuring = false;
    }
    // The page in layers tells when a picture begins and ends. It can be a new one after every change, so look again and again.
    void listen()
    {
        if (e.layers == heard || e.layers == nullptr) return;
        heard = e.layers;
        heard->onStart = [this, before = heard->onStart](float sharp) { sharpness = sharp; started = now(); if (started - ended > 3.0) { ++pictures; longest = juce::jmax(longest, started - lastPicture); lastPicture = started; } ++pieces; if (before) before(sharp); };
        heard->onEnd = [this, before = heard->onEnd] { if (before) before(); ended = now(); drawing += ended - started; };
        heard->drawLayer = [this, before = heard->drawLayer](juce::Graphics& g, int which)
        {
            const double t = now();
            if (plan[at].what == eachKind) { Watch watch(g.getInternalContext(), lists[static_cast<size_t>(which)]); juce::Graphics watched(watch); before(watched, which); } else before(g, which);
            each[static_cast<size_t>(which)] += now() - t; fresh += now() - t;
        };
        heard->drawBetween = [this, before = heard->drawBetween](juce::Graphics& g, int which) { const double t = now(); before(g, which); hppd += now() - t; };
    }
    void timerCallback() override
    {
        listen();
        const double t = now();
        if (!measuring && t - since > 900.0)
        {
            if (plan[at].what == together) { sayTogether(); sayPoints(); next(); return; }
            measuring = true; since = t; pictures = pieces = beat = 0; drawing = fresh = hppd = longest = 0.0; each.fill(0.0); for (auto& l : lists) l.clear(); lastPicture = t; program = workOfProgram(); thread = workOfThread();
        }
        else if (measuring && t - since > measureMs)
        {
            const double ms = t - since, all = workOfProgram() - program, own = workOfThread() - thread, count = juce::jmax(1, pictures);
            if (plan[at].what == eachKind) sayKinds(count); else
            std::cout << std::fixed << std::setprecision(1) << "  " << std::left << std::setw(24) << looks[plan[at].look].name << std::right
                      << std::setw(6) << pictures * 1000.0 / ms << " pictures/s" << std::setw(7) << drawing / count << " ms each (lanes " << each[PnordeLayers::front] / count << ", lights " << each[PnordeLayers::light] / count << ", rest " << (fresh - each[PnordeLayers::front] - each[PnordeLayers::light]) / count << ", HPPD " << hppd / count << ", " << static_cast<double>(pieces) / count << " pieces)"
                      << std::setw(7) << longest << " ms longest gap" << std::setw(6) << own * 100.0 / ms << " % window" << std::setw(6) << all * 100.0 / ms << " % program" << std::setw(5) << beat * 1000.0 / ms << " beats/s\n";
            if (shots != juce::File() && plan[at].what == pace)
            {
                shots.createDirectory(); juce::ChildProcess camera;
                if (camera.start({ "/usr/sbin/screencapture", "-x", shots.getChildFile(juce::String(looks[plan[at].look].name).replaceCharacters(" ,", "__") + "_" + juce::String(plan[at].way) + ".png").getFullPathName() })) camera.waitForProcessToFinish(5000);
            }
            next();
        }
    }
    void next()
    {
        if (++at >= plan.size()) { stopTimer(); juce::MessageManager::getInstance()->stopDispatchLoop(); return; }
        if (plan[at].way != plan[at - 1].way) title();
        begin();
    }
public:
    void title() const { static const char* names[] { "JUCE by itself", "put together by PNORDE", "put together and painted by PNORDE" }; std::cout << names[plan[at].way] << "\n"; }
private:
    // How long the finished layers need until they are one page. It goes into a picture, so nobody waits for the screen.
    void sayTogether() const
    {
        auto& l = *e.layers; auto between = e.sheetBetween(); const float sharp = sharpness; const juce::NativeImageType type;
        juce::Image page(juce::Image::ARGB, juce::roundToInt(static_cast<float>(e.getWidth()) * sharp), juce::roundToInt(static_cast<float>(e.getHeight()) * sharp), true, type);
        std::array<PnordeOnePass::Places, PnordeOnePass::layerCount> nothing, everything; everything.fill(e.getLocalBounds());
        const auto say = [&](const char* what, bool newHppd, const auto& changed)
        {
            double all = 0.0, best = 1.0e9; constexpr int times = 24;
            for (int i = 0; i < times; ++i)
            {
                const double t = now();
                { juce::Graphics g(page); g.addTransform(juce::AffineTransform::scale(sharp)); if (newHppd) ++between.number; l.onePass.show(g, l.pictures, changed, &between, sharp, type); }
                all += now() - t; best = juce::jmin(best, now() - t);
            }
            std::cout << "    " << what << std::fixed << std::setprecision(2) << all / times << " ms, the fastest " << best << " ms\n";
        };
        say("only shown again: ", false, nothing); say("HPPD is new: ", true, nothing); say("everything is new: ", true, everything);
        between.picture = {}; say("everything is new, without HPPD: ", true, everything);
    }
    // The most expensive kinds of drawing, for one picture.
    void sayKinds(double count) const
    {
        for (const int which : { PnordeLayers::front, PnordeLayers::light })
        {
            std::vector<std::pair<double, juce::String>> best; double all = 0.0;
            for (const auto& [name, kind] : lists[static_cast<size_t>(which)]) { all += kind.ms; best.push_back({ kind.ms, name + " x " + juce::String(kind.times / count, 1) }); }
            std::sort(best.begin(), best.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            std::cout << (which == PnordeLayers::front ? "    the lanes: " : "    the lights: ") << std::fixed << std::setprecision(2) << each[static_cast<size_t>(which)] / count << " ms, " << all / count << " of it in the painter\n";
            for (size_t i = 0; i < juce::jmin<size_t>(14, best.size()); ++i) std::cout << "      " << std::setw(8) << best[i].first / count << " ms  " << best[i].second << "\n";
        }
    }
    Rig& r; Editor& e; double measureMs; juce::File shots; juce::VBlankAttachment beats;
    std::array<Watch::List, PnordeLayers::count> lists; std::array<double, PnordeLayers::count> each {};
    std::vector<Part> plan; size_t at = 0; PnordeLayers* heard = nullptr;
    bool measuring = false; float sharpness = 1.0f; int pictures = 0, pieces = 0, beat = 0;
    double since = 0.0, started = 0.0, ended = 0.0, lastPicture = 0.0, drawing = 0.0, fresh = 0.0, hppd = 0.0, longest = 0.0, program = 0.0, thread = 0.0;
};
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    std::cout << std::unitbuf;
    double seconds = 3.0, sharp = 2.0; int only = -1; bool mayOpen = false, kinds = false; juce::File shots;
    for (int i = 1; i + 1 < argc; ++i)
    {
        const juce::String word(argv[i]), value(argv[i + 1]);
        if (word == "--seconds") seconds = value.getDoubleValue(); else if (word == "--sharp") sharp = value.getDoubleValue(); else if (word == "--only") only = value.getIntValue();
        else if (word == "--window") mayOpen = value == "yes"; else if (word == "--kinds") kinds = value == "yes"; else if (word == "--shots") shots = juce::File::getCurrentWorkingDirectory().getChildFile(value);
    }
    if (!mayOpen) { std::cout << "This opens a window in front of everything, for about a minute. If that is fine: --window yes\n"; return 0; }
    Rig r(5);
    auto& p = r.p; auto& e = *r.editor;
    // a full page: every lane has something to do, and each runs at its own speed
    p.setPlayEnabled(true); p.setChordLaneShown(true); p.setExperimentalLightsEnabled(true); p.setDarknessPercent(45);
    for (int row = 0; row < 7; ++row) { p.setLaneLength(row, 16); p.setLaneDivision(row, row % 3); }
    for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, true); for (int row = 1; row < 6; ++row) p.setLaneValue(row, i, 20 + (i * 37 + row * 23) % 80); }
    e.setSize(1280, 768); e.syncFromProcessor(); e.resized();
    Holder window(e);
   #if JUCE_MAC
    juce::Process::setDockIconVisible(true);
   #elif JUCE_LINUX
    // On a screen without a desktop (xvfb) some questions of a window have no answer, and Linux would end the program because of that.
    juce::DynamicLibrary x11("libX11.so.6"); using Answer = int (*)(void*, void*);
    if (auto* listen = reinterpret_cast<Answer (*)(Answer)>(x11.getFunction("XSetErrorHandler"))) listen([](void*, void*) { return 0; });
   #endif
    const auto* screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    if (screen != nullptr) juce::Desktop::getInstance().setGlobalScaleFactor(static_cast<float>(sharp / juce::jmax(0.5, screen->scale)));
    window.addToDesktop(0); window.setVisible(true); window.toFront(true);
    std::cout << "PNORDE " << e.getWidth() << " x " << e.getHeight() << ", " << sharp << " points of the screen for each point. "
              << juce::SystemStats::getOperatingSystemName() << ", " << juce::SystemStats::getCpuModel() << ", " << juce::SystemStats::getNumPhysicalCpus() << " cores, " << juce::SystemStats::getMemorySizeInMegabytes() << " MB\n";
   #if JUCE_MAC
    std::cout << (JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS ? "The new way: only what has changed\n" : "The old way: everything between two changes\n");
   #endif
    std::atomic<bool> playing { true };
    std::thread band([&]
    {
        juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; auto next = std::chrono::steady_clock::now();
        r.head.info.setBpm(120.0); r.head.info.setIsPlaying(true);
        for (double beat = 0.0; playing; beat += 0.02) { r.head.info.setPpqPosition(beat); midi.clear(); p.processBlock(audio, midi); next += std::chrono::milliseconds(10); std::this_thread::sleep_until(next); }
    });
    {
       #if JUCE_WINDOWS
        std::vector<int> ways { layers };                                 // the graphics card does both
       #elif JUCE_MAC
        std::vector<int> ways; if (!JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS) ways = { layers }; else ways = { layers, onePass, ownPainter };
       #else
        std::vector<int> ways { layers, onePass, ownPainter };
       #endif
        Director director(r, seconds, only, ways, kinds, shots);
        director.title();
        juce::MessageManager::getInstance()->runDispatchLoop();
    }
    playing = false; band.join();
    window.removeFromDesktop();
    return 0;
}
