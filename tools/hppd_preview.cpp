// Offline HPPD preview (developer tool, OFF in normal builds).
// Drives the real PnordeVibes renderer with a simulated 120 BPM polyrhythm
// and writes one PNG per mode, so visuals can be checked without a host.
//   cmake -DPNORDE_BUILD_HPPD_PREVIEW=ON ... ; PnordeHppdPreview <outDir>
#include <JuceHeader.h>
#include "PnordeVibes.h"
#include <cstdio>
#include <functional>
#include <vector>

struct FakeProcessor
{
    double ppq = 0.0;
    static constexpr int lens[21] { 16, 7, 5, 3, 16, 12, 9, 16, 16, 6, 16, 16, 16, 16, 16, 16, 16, 11, 16, 16, 16 };
    static constexpr int divs[21] { 2, 2, 2, 3, 1, 2, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 2, 2, 2 };
    static double beats(int d) { static constexpr double b[] { 0.125, 0.25, 0.5, 1.0, 2.0 }; return b[juce::jlimit(0, 4, d)]; }
    bool isHostPlaying() const { return true; }
    double getHostPpq() const { return ppq; }
    bool isOptionalLaneEnabled(int r) const { return r == 9 || r == 17; }
    int getLaneLength(int r) const { return lens[r]; }
    int getLaneCurrentStep(int r) const { return static_cast<int>(std::floor(ppq / beats(divs[r]))) % lens[r]; }
    int getLaneDivision(int r) const { return divs[r]; }
    int getLaneValue(int r, int s) const
    {
        const int h = (s * 7919 + r * 104729) % 101;
        if (r == 1) return h * 2 - 100;
        if (r == 4) return (h % 9) - 4;
        return juce::jmax(1, h);
    }
    int getGlobalClockIndex() const { return 2; }
    int getLaneTiming(int) const { return 0; }
    double getLanePhaseOrigin(int) const { return 0.0; }
    bool getStepEnabled(int s) const { return s % 2 == 0 || s % 3 == 0; }
    int getOptionalLaneType(int r) const { return r == 17 ? 3 : 0; }
    int getOptionalGlide(int, int s) const { return (s * 37) % 100; }
    int getChordLaneLength() const { return 8; }
    int getChordLaneCurrentStep() const { return static_cast<int>(std::floor(ppq / 2.0)) % 8; }
    int getChordNoteCount(int s) const { return s % 2 ? 4 : 3; }
    float getChordLaneProgress() const { return static_cast<float>(ppq / 2.0 - std::floor(ppq / 2.0)); }
    bool getPitchCellEnabled(int) const { return true; }
    double getDisplayedPitchOffsetSemitones(int tenths) const { return std::round(tenths / 10.0); }
};

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    // --bench: time how long one HPPD frame takes to build and draw, for every
    // shape, at default settings and with SYMMETRY / GLOW turned up. This is
    // the work the plug-in does on the host's UI thread for each frame.
    if (argc > 1 && juce::String(argv[1]) == "--bench")
    {
        std::array<juce::Colour, PnordeVibes::lightCount> benchLanes {};
        for (auto& c : benchLanes) c = juce::Colour(0xff7fbf8f);
        std::printf("%-15s %9s %9s %9s %9s\n", "shape", "default", "glow", "sym 12", "sym+glow");
        for (int m = 0; m < PnordeHppd::modeCount; ++m)
        {
            std::printf("%-15s", PnordeHppd::modeName(m));
            for (int variant = 0; variant < 4; ++variant)
            {
                PnordeVibesRenderer r;
                r.setMode(m + 1);
                r.setLaneColours(benchLanes);
                r.setGlow(variant == 1 || variant == 3);
                PnordeHppd::Config cfg;
                if (variant >= 2) cfg.base[PnordeHppd::symmetry] = 1.0f;
                r.setConfig(cfg);
                FakeProcessor p;
                double total = 0.0; int timed = 0;
                for (int f = 0; f < 90; ++f)
                {
                    p.ppq += 2.0 / 30.0;
                    const double t0 = juce::Time::getMillisecondCounterHiRes();
                    r.update(1400, 900, p);
                    const double t1 = juce::Time::getMillisecondCounterHiRes();
                    if (f >= 30) { total += t1 - t0; ++timed; }
                }
                std::printf(" %7.2fms", total / timed);
            }
            std::printf("\n");
        }
        return 0;
    }
    const juce::File out(argc > 1 ? juce::String(argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    out.createDirectory();
    const int W = 1400, H = 900;
    std::array<juce::Colour, PnordeVibes::lightCount> lanes {};
    const juce::Colour base[] { juce::Colour(0xffe8707f), juce::Colour(0xff6f8fd6), juce::Colour(0xff7fbf8f),
                                juce::Colour(0xffa98be0), juce::Colour(0xffd9a85a), juce::Colour(0xff5cc1bb),
                                juce::Colour(0xffe58fb4) };
    for (int i = 0; i < PnordeVibes::lightCount; ++i) lanes[static_cast<size_t>(i)] = base[i % 7].withRotatedHue(0.03f * (i / 7));
    lanes[21] = juce::Colour(0xff3fe0f0);
    // One render per job: every shape held still, one mid-morph, a few of the
    // 20 variations and a few camera moves. Optional 2nd argument: only jobs
    // whose name contains that text (handy while tuning one shape).
    struct Job { juce::String name; int mode; std::function<void(PnordeHppd::Config&)> setup; int frames = 75; };
    std::vector<Job> jobs;
    for (int m = 0; m < PnordeHppd::modeCount; ++m)
        jobs.push_back({ PnordeHppd::modeName(m), m + 1, [m](PnordeHppd::Config& c)
        {
            if (m == 2) c.base[PnordeHppd::symmetry] = 0.0f;
            if (m == 3) c.base[PnordeHppd::feedback] = 0.65f;
        } });
    jobs.push_back({ "morph fold", 8, [](PnordeHppd::Config& c)
        { c.base[PnordeHppd::morph] = 0.13f; c.base[PnordeHppd::morphRate] = 1.0f; }, 82 });
    for (int v : { 9, 11, 13 })
        jobs.push_back({ PnordeHppd::variationName(v), PnordeHppd::variationShape(v) + 1,
                         [v](PnordeHppd::Config& c) { c = PnordeHppd::makeVariation(v, c); } });
    const auto withMove = [](int move) { return [move](PnordeHppd::Config& c)
        { c.base[PnordeHppd::camMove] = static_cast<float>(move) / (PnordeHppd::cameraMoveCount - 1); c.base[PnordeHppd::camera] = 0.9f; }; };
    jobs.push_back({ "fungal fly through", PnordeHppd::shapeGarden + 1, withMove(PnordeHppd::moveFly) });
    jobs.push_back({ "fleet orbit", PnordeHppd::shapeFleet + 1, withMove(PnordeHppd::moveOrbit) });
    jobs.push_back({ "tesseract vertigo", 2, withMove(PnordeHppd::moveVertigo) });
    // v0.8.2: the cached-layer paths (many folds; slowed shapes; LIGHT quality)
    jobs.push_back({ "sym12 metatron", 4, [](PnordeHppd::Config& c) { c.base[PnordeHppd::symmetry] = 1.0f; } });
    jobs.push_back({ "sym12 mosque prism", 6, [](PnordeHppd::Config& c)
        { c.base[PnordeHppd::symmetry] = 1.0f; c.base[PnordeHppd::prism] = 0.8f; } });
    jobs.push_back({ "slow shapes machine", PnordeHppd::shapeMachine + 1, [](PnordeHppd::Config& c) { c.shapeEvery = 3; } });
    jobs.push_back({ "light quality knot", 5, [](PnordeHppd::Config& c) { c.quality = 3; c.base[PnordeHppd::symmetry] = 0.5f; } });
    const juce::String only = argc > 2 ? juce::String(argv[2]).toLowerCase() : juce::String();
    int index = 0;
    for (const auto& job : jobs)
    {
        ++index;
        if (only.isNotEmpty() && !job.name.toLowerCase().contains(only)) continue;
        PnordeVibesRenderer r;
        r.setMode(job.mode);
        r.setLaneColours(lanes);
        PnordeHppd::Config cfg;
        job.setup(cfg);
        r.setConfig(cfg);
        FakeProcessor p;
        for (int f = 0; f < job.frames; ++f)
        {
            p.ppq += 2.0 / 30.0;           // 120 BPM at 30 fps
            r.update(W, H, p);
            juce::Thread::sleep(33);
        }
        juce::Image img(juce::Image::RGB, W, H, true, juce::SoftwareImageType());
        {
            juce::Graphics g(img);
            g.fillAll(juce::Colour(0xff120d18));
            r.paintBackground(g, img.getBounds(), 40);
        }
        const auto file = out.getChildFile("hppd_" + juce::String(index).paddedLeft('0', 2) + "_" +
            job.name.replaceCharacter(' ', '_').toLowerCase() + ".png");
        file.deleteFile();
        juce::FileOutputStream stream(file);
        juce::PNGImageFormat().writeImageToStream(img, stream);
        std::cout << "wrote " << file.getFullPathName() << "\n";
    }
    return 0;
}
