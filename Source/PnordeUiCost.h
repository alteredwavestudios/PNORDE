// ============================================================================
// PnordeUiCost.h - how busy PNORDE keeps the window of the DAW (v0.8.2)
// ============================================================================
// WHAT IT DOES
// PNORDE UI cost meter (v0.8.2).
//
// Plain English: a plug-in window does all its drawing on the HOST's main UI
// thread - the same thread Ableton uses for its own buttons, menus and for
// switching or closing sets. If PNORDE spends most of that thread's time
// drawing, Ableton feels frozen. This little meter adds up how long PNORDE
// spends (a) building HPPD frames and (b) repainting its window, and turns
// that into a "share of the UI thread" every half second.
//
// The HPPD renderer reads the share to pick its quality automatically, and if
// the environment variable PNORDE_PERF_LOG is set, a summary line is written
// to %TEMP%\PNORDE_perf.log every two seconds (for testing; off normally).
// Message thread only. No locks, no allocation in the hot path.
//
// WHO USES IT
//   PnordeVibes.h (HPPD draws less when the computer is busy), PnordeGraphics.h (AUTO) and paint() in PluginEditor.cpp.
//
// v1.0.0: PICTURES THAT COME LATE
//   A slow graphics chip does not make the drawing itself longer. It makes the window wait until the picture is shown,
//   and so the next one starts late. So tick() also counts how many pictures came, of those that were wanted.
// ============================================================================
#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <cmath>

class PnordeUiCost
{
public:
    static double nowMs() noexcept { return juce::Time::getMillisecondCounterHiRes(); }

    // Call at the very start of the editor's paint() ...
    void paintStarted() noexcept { paintStart = nowMs(); }
    // Split marks: end of the editor's own paint(), start of paintOverChildren().
    void ownPaintDone() noexcept { if (paintStart > 0.0) { ownMark = nowMs(); windowOwnMs += ownMark - paintStart; } }
    void childrenDone() noexcept { if (ownMark > 0.0) { childMark = nowMs(); windowChildMs += childMark - ownMark; ownMark = 0.0; } }
    // ... and when paintOverChildren() finishes (the whole window is done).
    void paintFinished() noexcept
    {
        if (paintStart <= 0.0) return;
        const double ms = nowMs() - paintStart;
        paintStart = 0.0;
        windowPaintMs += ms; ++windowPaints;
        if (childMark > 0.0) { windowOverMs += nowMs() - childMark; childMark = 0.0; }
        lastPaintMs = static_cast<float>(ms);
    }
    // Time spent building one HPPD frame (scene + drawing into its image).
    void addHppdFrame(double ms) noexcept { windowHppdMs += ms; ++windowFrames; }
    void addWork(double ms) noexcept { windowPaintMs += ms; }                  // other work for the picture: the glow of the CRT screen

    // Call once per timer tick. Every 500 ms the window's totals become the
    // new averages; returns true when fresh numbers are ready.
    // wanted: how many ticks a second there should be. 0 = nobody counts now (hidden, stopped, or the slow timer works).
    bool tick(double wanted = 0.0) noexcept
    {
        const double now = nowMs();
        if (std::abs(wanted - wantedNow) > 0.5) { wantedNow = wanted; countedSince = now; ticks = 0; } else ++ticks;
        if (windowStart <= 0.0) { windowStart = now; return false; }
        const double span = now - windowStart;
        if (span < 500.0) return false;
        share = static_cast<float>(std::clamp((windowPaintMs + windowHppdMs) / span, 0.0, 1.0));
        const double counted = now - countedSince;
        smooth = wantedNow <= 0.0 || counted < 300.0 ? 1.0f : static_cast<float>(std::clamp(ticks * 1000.0 / (counted * wantedNow), 0.0, 1.0));
        countedSince = now; ticks = 0;
        avgPaintMs = windowPaints > 0 ? static_cast<float>(windowPaintMs / windowPaints) : 0.0f;
        avgHppdMs = windowFrames > 0 ? static_cast<float>(windowHppdMs / windowFrames) : 0.0f;
        hppdFps = static_cast<float>(windowFrames * 1000.0 / span);
        paintsPerSecond = static_cast<float>(windowPaints * 1000.0 / span);
        splitOwn = windowPaints > 0 ? static_cast<float>(windowOwnMs / windowPaints) : 0.0f;
        splitChild = windowPaints > 0 ? static_cast<float>(windowChildMs / windowPaints) : 0.0f;
        splitOver = windowPaints > 0 ? static_cast<float>(windowOverMs / windowPaints) : 0.0f;
        logIfAsked(now);
        windowStart = now;
        windowPaintMs = windowHppdMs = windowOwnMs = windowChildMs = windowOverMs = 0.0;
        windowPaints = windowFrames = 0;
        return true;
    }

    float uiThreadShare() const noexcept { return share; }     // 0..1
    float smoothness() const noexcept { return smooth; }       // 0..1: 1 = every picture came in time
    float averagePaintMs() const noexcept { return avgPaintMs; }
    float averageHppdMs() const noexcept { return avgHppdMs; }
    float framesPerSecond() const noexcept { return hppdFps; }
    juce::String quality;   // what the HPPD renderer chose; shown in the log

private:
    void logIfAsked(double now)
    {
        static const bool wanted = juce::SystemStats::getEnvironmentVariable("PNORDE_PERF_LOG", {}).isNotEmpty();
        if (!wanted || now - lastLogMs < 2000.0) return;
        lastLogMs = now;
        const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("PNORDE_perf.log");
        file.appendText(juce::String::formatted("ui-share %3d%%  in time %3d%%  paint %5.2f ms x %4.1f/s (own %4.2f, controls %4.2f, overlay %4.2f)  hppd %5.2f ms x %4.1f/s  ",
                                                juce::roundToInt(share * 100.0f), juce::roundToInt(smooth * 100.0f), avgPaintMs, paintsPerSecond,
                                                splitOwn, splitChild, splitOver, avgHppdMs, hppdFps)
                        + quality + "\n");   // added outside formatted(): its %s wants wide text on Windows
    }

    double paintStart = 0.0, windowStart = 0.0, lastLogMs = 0.0, ownMark = 0.0, childMark = 0.0;
    double windowOwnMs = 0.0, windowChildMs = 0.0, windowOverMs = 0.0;
    float paintsPerSecond = 0.0f, splitOwn = 0.0f, splitChild = 0.0f, splitOver = 0.0f;
    double windowPaintMs = 0.0, windowHppdMs = 0.0;
    int windowPaints = 0, windowFrames = 0, ticks = 0;
    double wantedNow = 0.0, countedSince = 0.0;
    float smooth = 1.0f;
    float share = 0.0f, avgPaintMs = 0.0f, avgHppdMs = 0.0f, hppdFps = 0.0f, lastPaintMs = 0.0f;
};
