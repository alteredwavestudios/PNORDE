// ============================================================================
// PnordeVibes.h — HPPD v3 renderer (v0.8.1)
// ============================================================================
// WHAT IT DOES
// In plain English: this draws the HPPD visuals. Several times a second it
// reads what the sequencer is doing (which lanes fired, the melody, the song
// position), builds a 3D scene, films it with a moving camera and paints it
// into a small picture that the editor stretches behind the sequencer.
// It only ever runs on the UI thread, never on the audio thread, so it cannot
// disturb MIDI timing. The rules and numbers it uses live in PnordeHppdModel.h.
//
// One effect, nine shapes. Each frame:
//   1. signals: lanes, CHORD, clocks, four LFOs and the melody (NOTE FEEL);
//   2. the shape tour picks shape A, shape B and a fold amount t;
//   3. both shapes are built in 3D and filmed by ONE cinematic camera
//      (tempo-timed shots: dolly, orbit, crane, roll, rack focus);
//   4. the two node sets are interpolated vertex-by-vertex (A folds into B);
//   5. faces (low-poly solids, mosque tiles) are painted far-to-near, then
//      lines are batched by light x brightness x weight and stroked.
//
// Rendering budget:
//   * Two bounded ARGB frames (ping-pong) at ~1/3 of the editor size, max
//     640 x 416 each (about 1 MiB apiece). Off = both released.
//   * JUCE 9 draws through Direct2D on Windows: frames live on the GPU and
//     feedback is one transformed image draw. Pixels are never read back.
//   * Lines go into <= 368 bucket paths (23 lights x 4 brightness x 4
//     weights), so a frame is a few dozen strokes however complex the scene.
//   * Scene buffers and the 128-spark pool are reused: no per-frame growth.
//
// WHO USES IT
//   PluginEditor.cpp paints the picture behind the lanes, and only when HPPD is unlocked and on.
// HOW TO CHANGE IT
//   A new shape: its number at the END of the list in PnordeHppdModel.h, and its lines and faces here, beside the other shapes.
// BE CAREFUL
//   Never keep anything outside of the class: every open PNORDE has its own.
// ============================================================================
#pragma once
#include <JuceHeader.h>
#include "PnordeHppdModel.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <vector>

namespace PnordeVibes
{
constexpr int maxLanes = 21;
constexpr int lightCount = PnordeHppd::laneSources;   // 21 lanes + CHORD
using PnordeHppd::Config;
using PnordeHppd::Signals;
using PnordeHppd::V3;

inline float wrap01(float v) noexcept { return v - std::floor(v); }
inline float lerpf(float a, float b, float t) noexcept { return a + (b - a) * t; }
inline float hueToward(float from, float to, float k) noexcept
{
    float d = wrap01(to - from);
    if (d > 0.5f) d -= 1.0f;
    return wrap01(from + d * k);
}

class Renderer
{
public:
    Renderer() : tesseract(PnordeHppd::tesseract()), cell(PnordeHppd::cell24())
    {
        smoothBase = config.base;
        for (int k = 0; k < PnordeHppd::shipKindCount; ++k)
            ships[static_cast<size_t>(k)] = PnordeHppd::shipMesh(k);
    }

    // 0 = off (releases every buffer), 1..9 = home shape 0..8.
    void setMode(int next)
    {
        next = juce::jlimit(0, PnordeHppd::modeCount, next);
        if (next == mode) return;
        const int previous = mode;
        mode = next;
        if (mode == 0)
        {
            frames[0] = frames[1] = {};
            solidLayer = lineLayer = {};
            width = height = 0;
            dirty = true;
            for (auto& s : sparksPool) s.life = 0.0f;
            return;
        }
        if (previous == 0) { dirty = true; transitionT = 1.0f; displayedShape = mode - 1; return; }
        // Shape chip while running: fold from what is on screen into the new shape.
        transitionFrom = displayedShape;
        transitionT = 0.0f;
        tourOffset = 0;
    }
    int getMode() const noexcept { return mode; }

    // ---- Quality (v0.8.2) ---------------------------------------------------
    // HPPD draws on the host's UI thread, so it must stay light. Three levels:
    //   HIGH     - full resolution, shapes redrawn every frame, soft glow
    //   BALANCED - 80% resolution, shapes redrawn every 2nd frame
    //   LIGHT    - 60% resolution, every 3rd frame, no glow, at most 6 folds
    // AUTO starts at HIGH and steps down when PNORDE uses too much of the UI
    // thread (reported by the editor's cost meter), and back up when it's calm.
    // "Shape updates" lets you slow the geometry on purpose: feedback, bloom,
    // sparks and colour still move every frame; only the shapes update less.
    enum Quality { qualityAuto = 0, qualityHigh, qualityBalanced, qualityLight, qualityCount };
    static const char* qualityName(int q) noexcept
    {
        static const char* names[] { "AUTO", "HIGH", "BALANCED", "LIGHT" };
        return names[juce::jlimit(0, qualityCount - 1, q)];
    }
    void setQuality(int quality, int shapeEvery) noexcept
    {
        userQuality = juce::jlimit(0, qualityCount - 1, quality);
        userShapeEvery = juce::jlimit(1, 4, shapeEvery);
    }
    // Called twice a second with the share (0..1) of the UI thread PNORDE used.
    void reportUiShare(float share) noexcept
    {
        overBudget = share > 0.40f ? overBudget + 0.5f : 0.0f;
        underBudget = share < 0.22f ? underBudget + 0.5f : 0.0f;
        if (userQuality != qualityAuto) { autoLevel = 0; return; }
        if (overBudget >= 1.0f && autoLevel < 2) { ++autoLevel; overBudget = underBudget = 0.0f; }
        else if (underBudget >= 6.0f && autoLevel > 0) { --autoLevel; overBudget = underBudget = 0.0f; }
    }
    // v1.0.0: GRAPHICS QUALITY (PnordeGraphics.h) allows no more than this. 0 = HIGH, 1 = BALANCED, 2 = LIGHT.
    void setLightestAllowed(int level) noexcept { atLeast = juce::jlimit(0, 2, level); }
    int activeLevel() const noexcept { return juce::jmax(atLeast, userQuality == qualityAuto ? autoLevel : userQuality - 1); }
    juce::String qualityText() const
    {
        static const char* levels[] { "HIGH", "BALANCED", "LIGHT" };
        return juce::String(qualityName(userQuality)) + (userQuality == qualityAuto ? juce::String(" -> ") + levels[activeLevel()] : juce::String())
             + ", shapes every " + juce::String(shapeEvery()) + ", " + juce::String(width) + "x" + juce::String(height);
    }

    int getDisplayedShape() const noexcept { return displayedShape; }
    const char* getNoteFeelName() const noexcept { return hasNote ? PnordeHppd::noteFeelFor(noteDegree).name : "-"; }

    void setPalette(const std::array<juce::Colour, 8>& next) { palette = next; }
    void setLaneColours(const std::array<juce::Colour, lightCount>& next) { laneColours = next; }
    // glide = true eases base values to the new patch (variations, starter patch).
    void setConfig(const Config& next, bool glide = false)
    {
        config = next;
        setQuality(next.quality, next.shapeEvery);
        if (!glide) smoothBase = next.base;
    }
    const Config& getConfig() const noexcept { return config; }
    void setGlow(bool enabled) noexcept { glowPass = enabled; }

    void resize(int editorWidth, int editorHeight)
    {
        if (mode == 0) return;
        static constexpr float scales[] { 0.325f, 0.26f, 0.2f };   // HIGH, BALANCED, LIGHT
        const float scale = scales[activeLevel()];
        const int newW = juce::jlimit(1, 640, juce::roundToInt(editorWidth * scale));
        const int newH = juce::jlimit(1, 416, juce::roundToInt(editorHeight * scale));
        if (newW == width && newH == height) return;
        width = newW; height = newH;
        for (auto& f : frames) f = juce::Image(juce::Image::ARGB, width, height, true);
        solidLayer = juce::Image(juce::Image::ARGB, width, height, true);
        lineLayer = juce::Image(juce::Image::ARGB, width, height, true);
        // v0.24.0: these pictures live on the graphics card only. A copy in the computer's memory after every step was
        // the slowest part of a frame, and nothing ever read it.
        for (auto* picture : { &frames[0], &frames[1], &solidLayer, &lineLayer }) picture->setBackupEnabled(false);
        dirty = true;
    }
    // true when the graphics card was taken away together with this picture (driver update, another card).
    static bool lost(const juce::Image& picture)
    {
        if (auto data = picture.getPixelData()) if (auto* copy = data->getBackupExtensions()) return copy->needsBackup() && !copy->canBackup();
        return false;
    }

    // ---- live state for the HPPD panel ------------------------------------
    const Signals& getSignals() const noexcept { return signals; }
    float liveValue(int p) const noexcept
    { return live[static_cast<size_t>(juce::jlimit(0, PnordeHppd::paramCount - 1, p))]; }
    juce::Point<float> xyPosition(int slot) const noexcept
    { return xyPos[static_cast<size_t>(juce::jlimit(0, PnordeHppd::xySlots - 1, slot))]; }
    const std::array<juce::Point<float>, 48>& xyTrail(int slot) const noexcept
    { return trails[static_cast<size_t>(juce::jlimit(0, PnordeHppd::xySlots - 1, slot))]; }
    int xyTrailHead() const noexcept { return trailHead; }

    template <typename Processor>
    void updateSignalsOnly(const Processor& p) { readSignals(p); evaluate(); }

    template <typename Processor>
    void update(int editorWidth, int editorHeight, const Processor& p)
    {
        if (mode == 0) return;
        resize(editorWidth, editorHeight);
        if (!frames[0].isValid() || !frames[1].isValid()) return;
        if (lost(frames[0]) || lost(frames[1]) || lost(solidLayer) || lost(lineLayer)) dirty = true;      // draw all of it again
        readSignals(p);
        evaluate();
        // The expensive part - building the 3D scene and drawing its lines -
        // only runs every Nth frame. In between, the finished layers are
        // reused and only the moving effects are redrawn.
        // With no symmetry and shapes on every frame, layers would only add
        // work, so the frame is drawn directly (the classic, cheapest path).
        const bool geometry = dirty || ++framesSinceShape >= shapeEvery();
        if (geometry)
        {
            framesSinceShape = 0;
            buildScene();
            buildBuckets();
            folds = juce::jmin(maxFolds(), PnordeHppd::symmetryFolds(live[PnordeHppd::symmetry]));
            // Few folds: re-drawing the lines per fold is cheapest. Many folds
            // or slowed shapes: draw them once and stamp rotated copies.
            direct = shapeEvery() == 1 && folds <= 3;
            if (!direct) drawGeometryLayers();
        }
        render();
        dirty = false;
    }

    // The finished picture, which one it is (it counts up), and how strong it lies behind the lanes and above them (BLEED).
    const juce::Image& picture() const noexcept { return frames[static_cast<size_t>(1 - current)]; }
    int pictureNumber() const noexcept { return made; }
    static float strengthBehind(int intensity) noexcept { return juce::jlimit(0.0f, 1.0f, 0.85f * intensity / 40.0f); }
    static float strengthOver(int bleed, int intensity) noexcept { return juce::jlimit(0.0f, 0.82f, 0.82f * bleed / 50.0f * intensity / 40.0f); }
    void paintBackground(juce::Graphics& g, juce::Rectangle<int> area, int intensity) const
    {
        const auto& f = picture();
        if (!f.isValid() || intensity <= 0) return;
        g.setOpacity(strengthBehind(intensity));
        g.drawImageWithin(f, area.getX(), area.getY(), area.getWidth(), area.getHeight(),
                          juce::RectanglePlacement::stretchToFit);
        g.setOpacity(1.0f);
    }

    void paintOverlay(juce::Graphics& g, juce::Rectangle<int> area, int bleed, int intensity) const
    {
        const auto& f = picture();
        if (!f.isValid() || bleed <= 0 || intensity <= 0) return;
        g.setOpacity(strengthOver(bleed, intensity));
        g.drawImageWithin(f, area.getX(), area.getY(), area.getWidth(), area.getHeight(),
                          juce::RectanglePlacement::stretchToFit);
        g.setOpacity(1.0f);
    }

    bool hasFrame() const { return frames[0].isValid() && !dirty && !lost(frames[static_cast<size_t>(1 - current)]); }

private:
    // ------------------------------------------------------------------------
    // Signals
    // ------------------------------------------------------------------------
    template <typename Processor>
    void readSignals(const Processor& p)
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        dt = lastMs > 0.0 ? static_cast<float>(juce::jlimit(0.0, 0.25, (now - lastMs) / 1000.0)) : 0.0f;
        lastMs = now;
        running = p.isHostPlaying();
        ppq = p.getHostPpq();
        const float decay = std::exp(-6.5f * dt);
        frameHits.fill(false);
        static constexpr double divisionBeats[] { 0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0, 128.0 };
        static constexpr double globalFactors[] { 4.0, 2.0, 1.0, 0.5, 0.25 };
        static constexpr double timingFactors[] { 1.0, 2.0 / 3.0, 1.5 };
        for (int row = 0; row < maxLanes; ++row)
        {
            const auto r = static_cast<size_t>(row);
            const bool on = row < 7 || p.isOptionalLaneEnabled(row);
            signals.active[r] = on;
            signals.hit[r] *= decay;
            if (!on) { signals.value[r] = signals.phase[r] = signals.glide[r] = 0.0f; lastStep[r] = -1; continue; }
            const int len = juce::jmax(1, p.getLaneLength(row));
            const int step = juce::jlimit(0, len - 1, p.getLaneCurrentStep(row));
            lengths[r] = len;
            steps[r] = step;
            const int type = row >= 7 ? p.getOptionalLaneType(row) : -1;
            signals.value[r] = row == 0 ? (p.getStepEnabled(step) ? 1.0f : 0.0f)
                : PnordeHppd::normaliseLaneValue(row, type, p.getLaneValue(row, step));
            signals.glide[r] = row >= 7 ? juce::jlimit(0.0f, 1.0f, p.getOptionalGlide(row, step) / 100.0f)
                             : row == 5 ? signals.value[r] : 0.0f;
            const double beats = divisionBeats[juce::jlimit(0, 10, p.getLaneDivision(row))]
                * globalFactors[juce::jlimit(0, 4, p.getGlobalClockIndex())]
                * timingFactors[juce::jlimit(0, 2, p.getLaneTiming(row))];
            const double rel = (ppq - p.getLanePhaseOrigin(row)) / juce::jmax(0.00001, beats);
            signals.phase[r] = static_cast<float>(rel - std::floor(rel));
            if (running && step != lastStep[r] && lastStep[r] >= 0
                && (row != 0 || signals.value[r] > 0.5f))
            { signals.hit[r] = 1.0f; frameHits[r] = true; }
            lastStep[r] = running ? step : -1;
        }
        {   // CHORD lane
            const size_t r = 21;
            const int len = juce::jmax(1, p.getChordLaneLength());
            const int step = juce::jlimit(0, len - 1, p.getChordLaneCurrentStep());
            const int notes = p.getChordNoteCount(step);
            lengths[r] = len; steps[r] = step;
            signals.active[r] = true;
            signals.hit[r] *= decay;
            signals.value[r] = juce::jlimit(0.0f, 1.0f, static_cast<float>(notes) / 6.0f);
            signals.phase[r] = juce::jlimit(0.0f, 1.0f, p.getChordLaneProgress());
            signals.glide[r] = 0.0f;
            if (running && step != lastStep[r] && lastStep[r] >= 0 && notes > 0)
            { signals.hit[r] = 1.0f; frameHits[r] = true; }
            lastStep[r] = running ? step : -1;
        }
        // Clocks: BEAT, BAR and a beat-held RANDOM.
        const float beatPhase = static_cast<float>(ppq - std::floor(ppq));
        const float barPhase = static_cast<float>(ppq / 4.0 - std::floor(ppq / 4.0));
        const auto beatIndex = static_cast<long long>(std::floor(ppq));
        const auto set = [this](int s, float v, float h, float ph)
        {
            const auto i = static_cast<size_t>(s);
            signals.value[i] = v; signals.hit[i] = h; signals.phase[i] = ph; signals.glide[i] = v;
            signals.active[i] = true;
        };
        set(PnordeHppd::sourceBeat, 0.5f + 0.5f * std::sin(PnordeHppd::tau * beatPhase),
            running ? std::exp(-6.0f * beatPhase) : 0.0f, beatPhase);
        set(PnordeHppd::sourceBar, 0.5f + 0.5f * std::sin(PnordeHppd::tau * barPhase),
            running ? std::exp(-4.0f * barPhase) : 0.0f, barPhase);
        set(PnordeHppd::sourceRandom, PnordeHppd::hash01(beatIndex),
            running ? std::exp(-6.0f * beatPhase) : 0.0f, beatPhase);
        beatHit = signals.hit[PnordeHppd::sourceBeat];

        // LFOs: synced ones follow the song position, free ones run on time.
        for (int i = 0; i < PnordeHppd::lfoCount; ++i)
        {
            const auto& l = config.lfos[static_cast<size_t>(i)];
            const auto li = static_cast<size_t>(i);
            if (!l.sync) lfoFree[li] += static_cast<double>(dt) * PnordeHppd::lfoFreeHz(l.rate);
            const double cycles = (l.sync ? ppq / PnordeHppd::lfoSyncBeats(l.rate) : lfoFree[li]) + l.offset;
            const auto s = static_cast<size_t>(PnordeHppd::sourceLfo + i);
            const float v = PnordeHppd::lfoValue(l.wave, cycles);
            const auto cycle = static_cast<long long>(std::floor(cycles));
            signals.hit[s] *= decay;
            if (cycle != lfoCycle[li]) { if (lfoCycle[li] != std::numeric_limits<long long>::min()) signals.hit[s] = 1.0f; lfoCycle[li] = cycle; }
            signals.value[s] = v;
            signals.phase[s] = static_cast<float>(cycles - std::floor(cycles));
            signals.glide[s] += (v - signals.glide[s]) * (1.0f - std::exp(-8.0f * dt));
            signals.active[s] = true;
        }

        // Melody: every SEQ note reads PITCH (+ OCTAVE) and gets a feeling.
        if (frameHits[0] && p.getPitchCellEnabled(steps[1]))
        {
            const double semis = p.getDisplayedPitchOffsetSemitones(p.getLaneValue(1, steps[1]))
                               + 12.0 * p.getLaneValue(4, steps[4]);
            triggerNote(semis);
        }
        if (frameHits[0] || frameHits[21])
            dollyKick = juce::jmin(0.8f, dollyKick + live[PnordeHppd::camPunch] * 0.16f);
        // MACHINE CORE: every SEQ note ratchets the main cog on by one tooth.
        if (frameHits[0]) machineTicks = std::fmod(machineTicks + 1.0, 4096.0);
        {
            double d = machineTicks - tickEase;
            if (d < -2048.0) d += 4096.0;   // wrapped: take the short way
            tickEase = std::fmod(tickEase + d * (1.0 - std::exp(-12.0 * dt)) + 4096.0, 4096.0);
        }
        rollKick *= std::exp(-1.5f * dt);
        dollyKick *= std::exp(-3.0f * dt);
        flipKick *= std::exp(-1.1f * dt);
        liftKick *= std::exp(-2.0f * dt);
        noteImpulse *= std::exp(-2.5f * dt);
        noteHue = hueToward(noteHue, noteHueTarget, 1.0f - std::exp(-3.0f * dt));
        noteTension += (noteTensionTarget - noteTension) * (1.0f - std::exp(-3.0f * dt));
        {
            const auto s = static_cast<size_t>(PnordeHppd::sourceNote);
            signals.hit[s] *= decay;
            signals.value[s] = noteTension;
            signals.active[s] = true;
        }

        // Pairs of lanes that fire in the same frame light a coincidence link.
        for (auto& row : coincidence) for (auto& c : row) c *= decay;
        for (int a = 0; a < lightCount; ++a)
            if (frameHits[static_cast<size_t>(a)])
                for (int b = a + 1; b < lightCount; ++b)
                    if (frameHits[static_cast<size_t>(b)])
                        coincidence[static_cast<size_t>(a)][static_cast<size_t>(b)] = 1.0f;
    }

    // The melody played a note: the picture gets a push that fits it.
    void triggerNote(double semis)
    {
        const int degree = PnordeHppd::pitchClass(semis);
        const float leap = hasNote ? PnordeHppd::leapSize(lastNoteSemis, semis) : 0.3f;
        lastNoteSemis = semis;
        hasNote = true;
        noteDegree = degree;
        const auto& f = PnordeHppd::noteFeelFor(degree);
        const float nf = live[PnordeHppd::noteFeel];
        const float impulse = nf * (0.25f + 0.75f * leap);
        noteHueTarget = f.hue;
        noteTensionTarget = f.tension;
        noteImpulse = juce::jmax(noteImpulse, impulse);
        rollKick = juce::jlimit(-1.2f, 1.2f, rollKick + f.spin * impulse * 0.55f);
        liftKick = juce::jlimit(-1.0f, 1.0f, liftKick + f.lift * impulse);
        flipKick += f.tension > 0.8f ? impulse * 1.4f : f.tension * impulse * 0.4f;
        dollyKick = juce::jmin(0.8f, dollyKick + impulse * 0.25f * (0.5f + live[PnordeHppd::camPunch]));
        const auto s = static_cast<size_t>(PnordeHppd::sourceNote);
        signals.hit[s] = 1.0f;
        signals.phase[s] = static_cast<float>(degree) / 12.0f;
        signals.glide[s] = leap;
        // A big leap (a fifth or more) moves on to the next shape - but only
        // when the user ticked "melody changes shape" (off by default).
        if (config.melodyShapes && leap >= 7.0f / 12.0f && nf > 0.35f && transitionT >= 1.0f)
        {
            transitionFrom = displayedShape;
            transitionT = 0.0f;
            ++tourOffset;
        }
    }

    void evaluate()
    {
        // Variations glide in rather than jump.
        const float k = 1.0f - std::exp(-4.0f * dt);
        for (int p = 0; p < PnordeHppd::paramCount; ++p)
        {
            auto& b = smoothBase[static_cast<size_t>(p)];
            const float target = config.base[static_cast<size_t>(p)];
            b = PnordeHppd::isHue(p) ? hueToward(b, target, k) : b + (target - b) * k;
            if (std::abs(b - target) < 1.0e-4f) b = target;
        }
        for (int p = 0; p < PnordeHppd::paramCount; ++p)
            live[static_cast<size_t>(p)] = PnordeHppd::modulatedFrom(config, smoothBase, signals, p);
        for (int i = 0; i < PnordeHppd::xySlots; ++i)
        {
            const auto& slot = config.xy[static_cast<size_t>(i)];
            const auto raw = PnordeHppd::xyRaw(slot, signals);
            const float keep = std::pow(juce::jlimit(0.0f, 0.985f, slot.smooth * 0.985f),
                                        juce::jmax(0.0f, dt) * 30.0f);
            auto& pos = xyPos[static_cast<size_t>(i)];
            pos.x = raw.first + (pos.x - raw.first) * keep;
            pos.y = raw.second + (pos.y - raw.second) * keep;
            trails[static_cast<size_t>(i)][static_cast<size_t>(trailHead)] = pos;
        }
        trailHead = (trailHead + 1) % 48;
        if (running)
        {
            clock += dt * (0.12f + 1.7f * live[PnordeHppd::speed]);
            hallTravel += static_cast<double>(dt * (0.35f + 2.0f * live[PnordeHppd::speed]) * (1.0f + dollyKick * 2.0f)
                                              * (1.0f + 2.0f * shotNow.surge * live[PnordeHppd::camera]));
        }
        if (transitionT < 1.0f) transitionT = juce::jmin(1.0f, transitionT + dt / 1.4f);
    }

    juce::Point<float> xyFor(int target) const noexcept
    {
        juce::Point<float> sum;
        for (int i = 0; i < PnordeHppd::xySlots; ++i)
            if (config.xy[static_cast<size_t>(i)].target == target)
                sum += xyPos[static_cast<size_t>(i)];
        return sum;
    }

    // ------------------------------------------------------------------------
    // Colour
    // ------------------------------------------------------------------------
    juce::Colour hueColour(int p, int themeSlot) const
    {
        const float sat = live[PnordeHppd::saturation];
        juce::Colour c;
        if (config.themeColours)
        {
            const auto t = palette[static_cast<size_t>(themeSlot)];
            const float shift = live[static_cast<size_t>(p)] - PnordeHppd::info(p).def;
            c = juce::Colour::fromHSV(wrap01(t.getHue() + shift),
                juce::jlimit(0.0f, 1.0f, t.getSaturation() * (0.4f + sat)), 1.0f, 1.0f);
        }
        else c = juce::Colour::fromHSV(wrap01(live[static_cast<size_t>(p)]), sat, 1.0f, 1.0f);
        return hasNote ? c.interpolatedWith(noteColour(), live[PnordeHppd::noteFeel] * 0.4f) : c;
    }
    juce::Colour noteColour() const
    { return juce::Colour::fromHSV(noteHue, juce::jlimit(0.0f, 1.0f, 0.3f + live[PnordeHppd::saturation] * 0.7f), 1.0f, 1.0f); }
    juce::Colour laneLight(int lane) const
    {
        if (!config.laneLights || lane < 0) return nodeColour;
        const auto c = laneColours[static_cast<size_t>(juce::jlimit(0, lightCount - 1, lane))];
        return juce::Colour::fromHSV(c.getHue(),
            juce::jlimit(0.0f, 1.0f, c.getSaturation() * (0.5f + live[PnordeHppd::saturation])), 1.0f, 1.0f);
    }

    // ------------------------------------------------------------------------
    // Camera
    // ------------------------------------------------------------------------
    struct Node
    {
        float x = 0, y = 0, z = 0;   // screen position, camera-space depth
        float persp = 1;             // perspective size (1 = reference distance)
        float rad = 1.5f;            // base dot radius
        float alpha = 1, blur = 0;
        int lane = -1;
        bool drawn = true, valid = true;
    };
    struct Camera
    {
        float yaw = 0, pitch = 0, roll = 0, dist = 3.2f, focal = 3.2f, ref = 1.0f;
        float focusZ = 3.2f, aperture = 0, cx = 0, cy = 0, scale = 1;
        Node project(V3 p) const noexcept
        {
            const float cyw = std::cos(yaw), syw = std::sin(yaw);
            const float x1 = p.x * cyw + p.z * syw;
            const float z1 = -p.x * syw + p.z * cyw;
            const float cp = std::cos(pitch), sp = std::sin(pitch);
            const float y2 = p.y * cp - z1 * sp;
            const float z2 = p.y * sp + z1 * cp;
            const float cr = std::cos(roll), sr = std::sin(roll);
            const float x3 = x1 * cr - y2 * sr;
            const float y3 = x1 * sr + y2 * cr;
            const float z3 = z2 + dist;
            Node n;
            n.z = z3;
            if (z3 < 0.12f) { n.valid = false; n.drawn = false; n.x = cx; n.y = cy; return n; }
            const float k = focal / z3;
            n.x = cx + x3 * k * scale;
            n.y = cy + y3 * k * scale;
            n.persp = k / ref;
            n.blur = juce::jlimit(0.0f, 1.0f, std::abs(z3 - focusZ) * aperture);
            return n;
        }
    };
    PnordeHppd::Shot shotNow;
    // Where the camera stands for this shape at this moment.
    Camera cameraFor(int shape) const noexcept
    {
        const float cam = live[PnordeHppd::camera];
        const auto aim = xyFor(PnordeHppd::xyCamera);
        Camera c;
        c.cx = cx + cam * shotNow.yaw * R * 0.05f;
        c.cy = cy + cam * shotNow.crane * R * 0.18f - liftKick * R * 0.15f;
        c.roll = cam * shotNow.roll * 0.3f + rollKick;
        const float lens = 1.0f + (shotNow.zoom - 1.0f) * cam;   // VERTIGO's zoom
        if (PnordeHppd::isHallShape(shape))
        {   // inside a hall: the camera looks around; ORBIT / SPIRAL roll the
            // whole corridor around you instead of circling outside it.
            c.yaw = (cam * shotNow.yaw * 0.9f + aim.x * 0.9f) * 0.22f;
            c.pitch = (cam * shotNow.pitch * 0.45f + aim.y * 0.6f) * 0.3f;
            c.roll += camOrbit * 0.5f;
            c.dist = 0.0f; c.focal = lens; c.ref = 1.0f;
            c.scale = R * 1.25f;
            c.focusZ = 1.2f + shotNow.focus * 6.0f;
            c.aperture = live[PnordeHppd::focus] * 0.35f;
        }
        else
        {
            c.yaw = cam * shotNow.yaw * 0.9f + camOrbit + aim.x * 0.9f + clock * 0.06f * cam;
            c.pitch = cam * shotNow.pitch * 0.45f + aim.y * 0.6f;
            c.dist = juce::jmax(1.6f, 3.2f * (1.0f + 0.35f * cam * shotNow.dolly) - dollyKick * 1.2f
                                      - shotNow.surge * cam * 0.7f);
            c.focal = 3.2f * lens; c.ref = 1.0f;
            c.scale = R;
            c.focusZ = c.dist + (shotNow.focus - 0.5f) * 1.6f;
            c.aperture = live[PnordeHppd::focus] * 1.6f;
        }
        return c;
    }

    // ------------------------------------------------------------------------
    // Scenes
    // ------------------------------------------------------------------------
    struct Link { int a = 0, b = 0; float boost = 0, fade = 1; bool wavy = true; };
    struct Face
    {
        std::array<int, 4> v { 0, 0, 0, -1 };
        int lane = -1, pattern = -1;
        float alpha = 1, depth = 0;
        juce::Colour colour;
    };
    struct Scene
    {
        std::vector<Node> nodes;
        std::vector<Link> links;
        std::vector<Face> faces;
        juce::Path guides;
        void clear() { nodes.clear(); links.clear(); faces.clear(); guides.clear(); }
        int add(const Node& n) { nodes.push_back(n); return static_cast<int>(nodes.size()) - 1; }
        void link(int a, int b, float boost = 0.0f, float fade = 1.0f, bool wavy = true)
        { links.push_back({ a, b, boost, fade, wavy }); }
    };
    Scene sceneA, sceneB;
    std::vector<Node> nodes;
    std::vector<Link> links;
    std::vector<Face> faces;
    std::vector<int> faceOrder;
    float guideAlphaA = 1.0f, guideAlphaB = 0.0f;
    std::array<juce::Point<float>, lightCount> lightPos {};
    std::array<float, lightCount> lightEnergy {};
    std::vector<int> activeLanes;

    float energyOf(int lane) const noexcept
    {
        if (lane < 0) return 0.0f;
        const auto i = static_cast<size_t>(lane);
        return juce::jlimit(0.0f, 1.0f, signals.hit[i] * 0.85f + signals.value[i] * 0.18f);
    }
    int laneForIndex(int i) const noexcept
    {
        return activeLanes.empty() ? -1
            : activeLanes[static_cast<size_t>(i % static_cast<int>(activeLanes.size()))];
    }
    juce::Colour glassColour(int lane) const
    {
        return (lane >= 0 && config.laneLights ? laneLight(lane) : linkColour).interpolatedWith(linkColour, 0.35f);
    }

    // One picture, from the beginning: lights, camera, shapes.
    void buildScene()
    {
        activeLanes.clear();
        for (int l = 0; l < lightCount; ++l)
            if (signals.active[static_cast<size_t>(l)]) activeLanes.push_back(l);
        lightEnergy.fill(0.0f);
        const float w = static_cast<float>(width), h = static_cast<float>(height);
        R = juce::jmin(w, h) * 0.40f;
        const auto orbit = xyFor(PnordeHppd::xyOrbit);
        cx = w * 0.5f + orbit.x * R * 0.55f;
        cy = h * 0.5f + orbit.y * R * 0.55f;
        nodeColour = hueColour(PnordeHppd::hueNodes, 0);
        linkColour = hueColour(PnordeHppd::hueLinks, 5);
        shotNow = PnordeHppd::cameraAt(running ? ppq : static_cast<double>(clock) * 1.6, live[PnordeHppd::cameraRate],
                                       PnordeHppd::cameraMoveIndex(live[PnordeHppd::camMove]));
        // ORBIT-type moves give an angle; we add up only how much it changed,
        // scaled by CAMERA, so turning the knob never makes the view jump.
        camOrbit = PnordeHppd::wrapAngle(camOrbit + PnordeHppd::wrapAngle(shotNow.orbit - lastShotOrbit)
                                                    * live[PnordeHppd::camera]);
        lastShotOrbit = shotNow.orbit;
        PnordeHppd::veinPattern(clock * 0.8f, veins);   // the fungal hall's living tiles

        auto ms = PnordeHppd::morphAt(ppq, mode - 1, live[PnordeHppd::morph], live[PnordeHppd::morphRate], tourOffset);
        int a = ms.a, b = ms.b;
        float t = ms.t;
        if (transitionT < 1.0f) { b = a; a = transitionFrom; t = PnordeHppd::smootherstep(transitionT); }
        if (a == b) t = 0.0f;
        displayedShape = t < 0.5f ? a : b;

        buildShape(sceneA, a);
        if (t > 0.001f) buildShape(sceneB, b);
        combine(t);

        // Each lane's light sits at the alpha-weighted centroid of its nodes.
        std::array<float, lightCount> weights {};
        lightPos.fill({});
        for (const auto& n : nodes)
            if (n.lane >= 0 && n.valid && n.alpha > 0.02f)
            {
                lightPos[static_cast<size_t>(n.lane)] += { n.x * n.alpha, n.y * n.alpha };
                weights[static_cast<size_t>(n.lane)] += n.alpha;
            }
        for (int l = 0; l < lightCount; ++l)
            if (weights[static_cast<size_t>(l)] > 0.0f)
            {
                lightPos[static_cast<size_t>(l)] /= weights[static_cast<size_t>(l)];
                lightEnergy[static_cast<size_t>(l)] = energyOf(l);
            }
    }

    // Vertex-by-vertex fold from A to B: node k travels from A[k % nA] to B[k % nB].
    void combine(float t)
    {
        nodes.clear(); links.clear(); faces.clear();
        const auto& A = sceneA.nodes;
        const auto& B = sceneB.nodes;
        const size_t nA = A.size(), nB = t > 0.0f ? B.size() : 0;
        if (nA == 0 && nB == 0) return;
        if (nB == 0 || nA == 0) t = nA == 0 ? 1.0f : 0.0f;
        const size_t n = std::max(nA, nB);
        for (size_t k = 0; k < n; ++k)
        {
            if (t <= 0.0f) { nodes.push_back(A[k]); continue; }
            if (t >= 1.0f)
            {
                auto m = B[k % nB];
                if (k >= nB) { m.drawn = false; m.alpha = 0.0f; }   // no doubled dots
                nodes.push_back(m);
                continue;
            }
            const auto& p = A[k % nA];
            const auto& q = B[k % nB];
            Node m;
            m.x = lerpf(p.x, q.x, t); m.y = lerpf(p.y, q.y, t); m.z = lerpf(p.z, q.z, t);
            m.persp = lerpf(p.persp, q.persp, t); m.rad = lerpf(p.rad, q.rad, t);
            m.blur = lerpf(p.blur, q.blur, t);
            m.lane = t < 0.5f ? p.lane : q.lane;
            m.valid = p.valid && q.valid;
            m.alpha = (k < nA && p.drawn ? (1.0f - t) * p.alpha : 0.0f)
                    + (k < nB && q.drawn ? t * q.alpha : 0.0f);
            m.drawn = m.alpha > 0.02f;
            nodes.push_back(m);
        }
        if (t < 1.0f)
        {
            for (auto l : sceneA.links) { l.fade *= 1.0f - t; links.push_back(l); }
            for (auto f : sceneA.faces) { f.alpha *= 1.0f - t; faces.push_back(f); }
        }
        if (t > 0.0f)
        {
            for (auto l : sceneB.links) { l.fade *= t; links.push_back(l); }
            for (auto f : sceneB.faces) { f.alpha *= t; faces.push_back(f); }
        }
        guideAlphaA = 1.0f - t;
        guideAlphaB = t;
    }

    // Slow vortex: TWIST bends every shape (the mosque twists its own halls).
    void applyVortex(Scene& s) const
    {
        const float angle = live[PnordeHppd::twist] * 1.6f * std::sin(clock * 0.21f + 0.7f);
        if (std::abs(angle) < 0.01f) return;
        for (auto& n : s.nodes)
        {
            const float dx = n.x - cx, dy = n.y - cy;
            const float d = std::sqrt(dx * dx + dy * dy) / juce::jmax(1.0f, R);
            const float a = angle * std::pow(juce::jmin(d, 1.6f), 1.3f);
            const float c = std::cos(a), sn = std::sin(a);
            n.x = cx + dx * c - dy * sn;
            n.y = cy + dx * sn + dy * c;
        }
    }

    // One of the nine shapes, as points, lines and faces.
    void buildShape(Scene& s, int shape)
    {
        s.clear();
        const auto cam = cameraFor(shape);
        if (shape == 0) buildNodal(s, cam);
        else if (shape == 1) buildPolytope(s, cam, tesseract, 0.71f, 0.43f, 0.29f, 0.11f, 1.05f);
        else if (shape == 2) buildPolytope(s, cam, cell, 0.37f, 0.53f, 0.23f, 0.17f, 1.10f);
        else if (shape == 3) buildMetatron(s, cam);
        else if (shape == 4) buildKnot(s, cam);
        else if (shape == PnordeHppd::shapeMosque) buildMosque(s, cam);
        else if (shape == PnordeHppd::shapeGarden) buildGarden(s, cam);
        else if (shape == PnordeHppd::shapeFleet) buildFleet(s, cam);
        else buildMachine(s, cam);
        if (!PnordeHppd::isHallShape(shape)) applyVortex(s);
    }

    // NODAL WEB: each lane orbits at its own polyrhythmic rate, layered in depth.
    void buildNodal(Scene& s, const Camera& cam)
    {
        const float t = clock;
        const float depth = live[PnordeHppd::depth4d];
        const auto tilt = xyFor(PnordeHppd::xyLens);
        const int n = static_cast<int>(activeLanes.size());
        auto hub = cam.project({ 0, 0, 0 });
        hub.rad = 2.4f;
        s.add(hub);
        for (int k = 0; k < n; ++k)
        {
            const int lane = activeLanes[static_cast<size_t>(k)];
            const auto li = static_cast<size_t>(lane);
            const float radius = 0.28f + 0.72f * static_cast<float>(k + 1) / static_cast<float>(n + 1);
            const float layer = (n > 1 ? static_cast<float>(k) / static_cast<float>(n - 1) - 0.5f : 0.0f)
                              * 0.9f * (0.3f + depth);
            const float pos = (static_cast<float>(steps[li]) + signals.phase[li])
                            / static_cast<float>(juce::jmax(1, lengths[li]));
            const float a = PnordeHppd::tau * pos + static_cast<float>(k) * 0.9f
                          + t * 0.15f * ((k & 1) ? -1.0f : 1.0f) + tilt.x;
            const float squash = 1.0f - 0.25f * depth * std::sin(t * 0.3f + static_cast<float>(k) + tilt.y);
            auto node = cam.project({ std::cos(a) * radius, std::sin(a) * radius * squash, layer });
            node.lane = lane; node.rad = 1.6f + signals.value[li];
            s.add(node);
            s.link(0, static_cast<int>(s.nodes.size()) - 1, signals.hit[li] * 0.6f);
            constexpr int ringSteps = 40;   // the orbit itself, filmed by the camera
            for (int i = 0; i <= ringSteps; ++i)
            {
                const float u = PnordeHppd::tau * static_cast<float>(i) / ringSteps;
                const auto p = cam.project({ std::cos(u) * radius, std::sin(u) * radius * squash, layer });
                if (i == 0) s.guides.startNewSubPath(p.x, p.y); else s.guides.lineTo(p.x, p.y);
            }
        }
        for (int a = 0; a < n; ++a)
            for (int b = a + 1; b < n; ++b)
            {
                const float c = coincidence[static_cast<size_t>(activeLanes[static_cast<size_t>(a)])]
                                           [static_cast<size_t>(activeLanes[static_cast<size_t>(b)])];
                if (c > 0.03f || b == a + 1) s.link(a + 1, b + 1, c);
            }
        for (int k = 0; k + 1 < n; ++k)   // glassy wedges between neighbouring orbits
        {
            Face f; f.v = { 0, k + 1, k + 2, -1 };
            f.lane = activeLanes[static_cast<size_t>(k)];
            f.colour = glassColour(f.lane);
            f.alpha = 0.10f + 0.25f * energyOf(f.lane);
            f.depth = (s.nodes[static_cast<size_t>(k + 1)].z + s.nodes[static_cast<size_t>(k + 2)].z) * 0.5f;
            s.faces.push_back(f);
        }
    }

    // A shape with four dimensions, turned and seen from ours.
    void buildPolytope(Scene& s, const Camera& cam, const PnordeHppd::Polytope& poly,
                       float sXW, float sYW, float sZW, float sXY, float scale)
    {
        const float t = clock;
        const auto tilt = xyFor(PnordeHppd::xyLens);
        const float depth = live[PnordeHppd::depth4d];
        for (size_t i = 0; i < poly.vertices.size(); ++i)
        {
            auto v = poly.vertices[i];
            v = PnordeHppd::rotate(v, 0, 3, t * sXW + tilt.x * 1.2f + flipKick);
            v = PnordeHppd::rotate(v, 1, 3, t * sYW + tilt.y * 1.2f);
            v = PnordeHppd::rotate(v, 2, 3, t * sZW);
            v = PnordeHppd::rotate(v, 0, 1, t * sXY);
            const auto p3 = PnordeHppd::project4to3(v, depth);
            auto n = cam.project({ p3.x * scale, p3.y * scale, p3.z * scale });
            n.lane = laneForIndex(static_cast<int>(i));
            n.rad = 1.4f;
            s.add(n);
        }
        for (const auto& e : poly.edges) s.link(e.first, e.second);
        addFaces(s, poly.faces, 0.16f);
    }

    // Faces between points that are there already.
    void addFaces(Scene& s, const std::vector<std::array<int, 4>>& list, float baseAlpha)
    {
        for (const auto& fv : list)
        {
            Face f; f.v = fv;
            const auto& n0 = s.nodes[static_cast<size_t>(fv[0])];
            const auto& n1 = s.nodes[static_cast<size_t>(fv[1])];
            const auto& n2 = s.nodes[static_cast<size_t>(fv[2])];
            const int count = fv[3] >= 0 ? 4 : 3;
            float z = n0.z + n1.z + n2.z;
            if (count == 4) z += s.nodes[static_cast<size_t>(fv[3])].z;
            f.depth = z / static_cast<float>(count);
            // Facing: signed screen area -> front faces brighter than back faces.
            const float area = (n1.x - n0.x) * (n2.y - n0.y) - (n1.y - n0.y) * (n2.x - n0.x);
            f.lane = n0.lane;
            f.colour = glassColour(f.lane).withMultipliedBrightness(area > 0.0f ? 1.0f : 0.55f);
            f.alpha = baseAlpha * (0.6f + 0.8f * energyOf(f.lane));
            s.faces.push_back(f);
        }
    }

    // METATRON: flower of life + Metatron's cube, breathing in W.
    void buildMetatron(Scene& s, const Camera& cam)
    {
        const float t = clock;
        const auto tilt = xyFor(PnordeHppd::xyLens);
        const float depth = live[PnordeHppd::depth4d];
        std::array<PnordeHppd::V4, 13> pts {};
        int count = 1;
        for (int ring = 1; ring <= 2; ++ring)
            for (int k = 0; k < 6; ++k)
            {
                const float a = PnordeHppd::tau * static_cast<float>(k) / 6.0f;
                const float r = 0.34f * static_cast<float>(ring);
                pts[static_cast<size_t>(count++)] = { std::cos(a) * r, std::sin(a) * r, 0.0f,
                    0.22f * std::sin(t * 0.9f + static_cast<float>(k + ring * 3)) };
            }
        for (size_t i = 0; i < pts.size(); ++i)
        {
            auto v = PnordeHppd::rotate(pts[i], 0, 3, t * 0.31f + tilt.x + flipKick);
            v = PnordeHppd::rotate(v, 1, 2, std::sin(t * 0.21f) * 0.5f + tilt.y);
            v = PnordeHppd::rotate(v, 0, 1, t * 0.07f);
            const auto p3 = PnordeHppd::project4to3(v, depth);
            auto n = cam.project({ p3.x * 1.3f, p3.y * 1.3f, p3.z * 1.3f });
            n.lane = laneForIndex(static_cast<int>(i));
            n.rad = 1.4f;
            s.add(n);
        }
        for (int a = 0; a < 13; ++a)
            for (int b = a + 1; b < 13; ++b) s.link(a, b);
        for (int i = 0; i < 7; ++i)   // flower-of-life circles on the inner seven
        {
            const auto& n = s.nodes[static_cast<size_t>(i)];
            const float rr = R * 1.3f * 0.34f * n.persp;
            s.guides.addEllipse(n.x - rr, n.y - rr, rr * 2.0f, rr * 2.0f);
        }
        std::vector<std::array<int, 4>> tri;
        for (int i = 1; i <= 6; ++i) tri.push_back({ 0, i, i % 6 + 1, -1 });
        tri.push_back({ 7, 9, 11, -1 });
        tri.push_back({ 8, 10, 12, -1 });
        addFaces(s, tri, 0.12f);
    }

    // CLIFFORD KNOT: winding from the first two lane lengths that differ.
    void buildKnot(Scene& s, const Camera& cam)
    {
        const float t = clock;
        const auto tilt = xyFor(PnordeHppd::xyLens);
        const float depth = live[PnordeHppd::depth4d];
        int la = 16, lb = 12;
        if (activeLanes.size() >= 2)
        {
            la = lengths[static_cast<size_t>(activeLanes[0])];
            lb = lengths[static_cast<size_t>(activeLanes[1])];
            for (size_t i = 2; i < activeLanes.size() && la == lb; ++i)
                lb = lengths[static_cast<size_t>(activeLanes[i])];
        }
        const auto wind = PnordeHppd::knotWinding(la, lb);
        constexpr int samples = 180;
        constexpr float knotScale = 0.95f;
        const auto knotPoint = [&](float u)
        {
            auto v = PnordeHppd::cliffordKnot(wind.first, wind.second, u * PnordeHppd::tau);
            v = PnordeHppd::rotate(v, 0, 3, t * 0.37f + tilt.x + flipKick);
            v = PnordeHppd::rotate(v, 1, 2, t * 0.23f + tilt.y);
            v = PnordeHppd::rotate(v, 1, 3, t * 0.13f);
            const auto p3 = PnordeHppd::project4to3(v, depth);
            return cam.project({ p3.x * knotScale, p3.y * knotScale, p3.z * knotScale });
        };
        for (int i = 0; i < samples; ++i)
        {
            auto n = knotPoint(static_cast<float>(i) / samples);
            n.drawn = false;
            s.add(n);
            s.link(i, (i + 1) % samples, 0.0f, 1.0f, false);
        }
        // WRIGGLE bends the curve itself: one smooth wave travelling along it.
        const float amp = wriggleAmplitude();
        if (amp > 0.15f)
        {
            const float travel = static_cast<float>(ppq / PnordeHppd::wriggleBeats(live[PnordeHppd::wriggleRate]));
            bent.assign(s.nodes.begin(), s.nodes.begin() + samples);
            for (int i = 0; i < samples; ++i)
            {
                const auto& a = s.nodes[static_cast<size_t>((i + samples - 1) % samples)];
                const auto& b = s.nodes[static_cast<size_t>((i + 1) % samples)];
                const float tx = b.x - a.x, ty = b.y - a.y;
                const float len = std::sqrt(tx * tx + ty * ty) + 1.0e-4f;
                const float u = static_cast<float>(i) / samples;
                const float off = amp * std::sin(PnordeHppd::tau * (u * 6.0f - travel));
                bent[static_cast<size_t>(i)].x += -ty / len * off;
                bent[static_cast<size_t>(i)].y += tx / len * off;
            }
            std::copy(bent.begin(), bent.end(), s.nodes.begin());
        }
        for (int lane : activeLanes)   // beads travel the knot at each lane's own rate
        {
            const auto li = static_cast<size_t>(lane);
            const float u = (static_cast<float>(steps[li]) + signals.phase[li])
                          / static_cast<float>(juce::jmax(1, lengths[li]));
            auto n = knotPoint(u);
            n.lane = lane; n.rad = 1.5f + signals.value[li];
            s.add(n);
        }
    }
    std::vector<Node> bent;

    // MOSQUE HALLS: an endless iwan corridor of glazed tiles, muqarnas vaults,
    // dark side doorways and lanterns (one per lane), always walking towards a
    // girih star dome that is never reached. TWIST spirals and bends the hall;
    // over time the hall rolls until floor becomes ceiling (Escher).
    void buildMosque(Scene& s, const Camera& cam)
    {
        constexpr int K = 12;
        constexpr int P = PnordeHppd::archPoints;
        const auto& profile = PnordeHppd::archProfile();
        const float tw = live[PnordeHppd::twist];
        const double baseRing = std::floor(hallTravel);
        const float frac = static_cast<float>(hallTravel - baseRing);
        const float escher = tw * 0.6f * PnordeHppd::pi * std::sin(clock * 0.045f) + flipKick * 0.5f;
        const auto rollAt = [&](float z) { return escher + tw * 0.16f * z; };
        const auto bendAt = [&](float z)
        {
            const float k = tw * 2.0f * z / static_cast<float>(K);
            return juce::Point<float>(std::sin(z * 0.32f + clock * 0.17f) * 0.45f * k,
                                      std::cos(z * 0.27f + clock * 0.13f) * 0.30f * k);
        };
        const float breath = R > 1.0f ? wriggleAmplitude() / R * 1.6f : 0.0f;
        const float breathTravel = static_cast<float>(ppq / PnordeHppd::wriggleBeats(live[PnordeHppd::wriggleRate]));
        const auto world = [&](float px, float py, float z)
        {
            const float swell = 1.0f + breath * std::sin(z * 1.3f - breathTravel * PnordeHppd::tau);
            px *= swell; py *= swell;
            const float r = rollAt(z);
            const float c = std::cos(r), sn = std::sin(r);
            const auto b = bendAt(z);
            return V3 { b.x + px * c - py * sn, b.y + (px * sn + py * c) * 0.95f, z };
        };
        // Tile palette: turquoise, cobalt, lapis, terracotta, sand, gold.
        const float shift = live[PnordeHppd::hueLinks] - PnordeHppd::info(PnordeHppd::hueLinks).def;
        const auto tile = [&](juce::uint32 argb)
        {
            const juce::Colour c(argb);
            return juce::Colour::fromHSV(wrap01(c.getHue() + shift),
                juce::jlimit(0.0f, 1.0f, c.getSaturation() * (0.45f + live[PnordeHppd::saturation] * 0.75f)),
                c.getBrightness(), 1.0f);
        };
        const juce::Colour turquoise = tile(0xff1b9aa0), cobalt = tile(0xff1d47a0), lapis = tile(0xff16306a),
                           terracotta = tile(0xff9a5534), sand = tile(0xffc49a6c);
        const float la = clock * 0.15f + 1.0f;
        const float lx = std::cos(la), ly = std::sin(la);

        // Rings of arch points.
        for (int k = 0; k < K; ++k)
        {
            const float z = static_cast<float>(k) + 1.6f - frac;
            for (int j = 0; j < P; ++j)
            {
                auto n = cam.project(world(profile[static_cast<size_t>(j)].first,
                                           profile[static_cast<size_t>(j)].second, z));
                n.drawn = false;
                s.add(n);
            }
        }
        const auto idx = [P](int k, int j) { return k * P + ((j % P) + P) % P; };
        const auto fog = [K](float z)
        {
            const float far = juce::jlimit(0.0f, 1.0f, 1.0f - (z - 1.0f) / static_cast<float>(K + 1));
            const float near = juce::jlimit(0.0f, 1.0f, (z - 1.1f) / 1.6f);
            return std::pow(far, 1.2f) * near;
        };
        // Lines: every ring (iwan portals glow on the beat) + the main ridges.
        for (int k = 0; k < K; ++k)
        {
            const float z = static_cast<float>(k) + 1.6f - frac;
            const auto ringId = static_cast<long long>(baseRing) + k;
            const bool portal = ringId % 4 == 0;
            const float f = fog(z);
            for (int j = 0; j < P; ++j)
                s.link(idx(k, j), idx(k, j + 1), portal ? 0.35f + beatHit * 0.4f : 0.0f, f * (portal ? 1.0f : 0.7f), false);
            if (portal)
            {   // inner arch of the portal frame
                const int first = static_cast<int>(s.nodes.size());
                for (int j = 1; j <= 9; ++j)
                {
                    const auto& pp = profile[static_cast<size_t>(j)];
                    auto n = cam.project(world(pp.first * 0.8f, pp.second * 0.85f + 0.08f, z - 0.04f));
                    n.drawn = false;
                    s.add(n);
                }
                for (int j = 0; j < 8; ++j) s.link(first + j, first + j + 1, 0.3f + beatHit * 0.4f, f, false);
                s.link(idx(k, 1), first, 0.2f, f, false);
                s.link(idx(k, 9), first + 8, 0.2f, f, false);
            }
            if (k + 1 < K)
                for (int j : { 0, 1, 3, 5, 7, 9, 10 })
                    s.link(idx(k, j), idx(k + 1, j), 0.0f, f * 0.8f, false);
        }
        // Faces: glazed tiles, shaded flat by a slow sweeping light.
        for (int k = 0; k + 1 < K; ++k)
        {
            const float z = static_cast<float>(k) + 2.1f - frac;
            const auto ringId = static_cast<long long>(baseRing) + k;
            const float f = fog(z);
            if (f < 0.02f) continue;
            for (int j = 0; j < P; ++j)
            {
                const int surface = PnordeHppd::archSurface(j);
                const auto& p0 = profile[static_cast<size_t>(j)];
                const auto& p1 = profile[static_cast<size_t>((j + 1) % P)];
                float nx = -(p1.second - p0.second), ny = p1.first - p0.first;
                const float nl = std::sqrt(nx * nx + ny * ny) + 1.0e-5f;
                nx /= nl; ny /= nl;
                const float mx = 0.5f * (p0.first + p1.first), my = 0.5f * (p0.second + p1.second);
                if (nx * mx + ny * my > 0.0f) { nx = -nx; ny = -ny; }   // inward normal
                const float shade = 0.42f + 0.58f * juce::jmax(0.0f, -(nx * lx + ny * ly));
                Face face;
                face.v = { idx(k, j), idx(k, j + 1), idx(k + 1, j + 1), idx(k + 1, j) };
                face.depth = z;
                face.lane = -1;
                const bool checker = ((ringId + j) & 1) != 0;
                const bool doorway = surface == PnordeHppd::wallSurface && ringId % 5 == 2;
                if (doorway)
                {   // a dark side passage: liminal, never explained
                    face.colour = juce::Colour(0xff05060a);
                    face.alpha = 0.92f * f;
                }
                else
                {
                    const auto base = surface == PnordeHppd::wallSurface ? (checker ? turquoise : cobalt)
                                    : surface == PnordeHppd::vaultSurface ? lapis
                                    : (checker ? terracotta : sand);
                    face.colour = base.withMultipliedBrightness(shade);
                    face.alpha = 0.85f * f;
                    if (z < 5.5f) face.pattern = surface;
                }
                s.faces.push_back(face);
            }
        }
        // Lanterns: one per lane, gliding down the hall at the lane's own rate.
        for (size_t i = 0; i < activeLanes.size(); ++i)
        {
            const int lane = activeLanes[i];
            const auto li = static_cast<size_t>(lane);
            const float u = (static_cast<float>(steps[li]) + signals.phase[li])
                          / static_cast<float>(juce::jmax(1, lengths[li]));
            const float z = 1.5f + 8.5f * u;
            const float x = (static_cast<float>(static_cast<int>(i) % 5) - 2.0f) * 0.3f;
            const float y = -0.45f + 0.08f * std::sin(clock * 0.7f + static_cast<float>(i));
            auto lamp = cam.project(world(x, y, z));
            lamp.lane = lane; lamp.rad = 2.0f + 1.5f * signals.value[li];
            const int lampIndex = s.add(lamp);
            auto hook = cam.project(world(x, -1.1f, z));
            hook.drawn = false;
            const int hookIndex = s.add(hook);
            s.link(hookIndex, lampIndex, signals.hit[li] * 0.5f, fog(z) * 0.8f, false);
        }
        // The dome at the end of the hall: a 12-point girih star, always ahead.
        {
            const float z = 6.0f;
            const float spin = clock * 0.1f + rollKick;
            const int first = static_cast<int>(s.nodes.size());
            for (int i = 0; i < 12; ++i)
            {
                const float a = PnordeHppd::tau * static_cast<float>(i) / 12.0f + spin;
                auto tip = cam.project(world(std::cos(a) * 0.95f, std::sin(a) * 0.95f - 0.2f, z));
                tip.lane = laneForIndex(i); tip.rad = 1.2f;
                s.add(tip);
            }
            for (int i = 0; i < 12; ++i)
            {
                const float a = PnordeHppd::tau * (static_cast<float>(i) + 0.5f) / 12.0f + spin;
                auto v = cam.project(world(std::cos(a) * 0.45f, std::sin(a) * 0.45f - 0.2f, z));
                v.drawn = false;
                s.add(v);
            }
            for (int i = 0; i < 12; ++i)
            {
                s.link(first + i, first + (i + 5) % 12, beatHit * 0.5f, 1.0f);   // {12/5} star
                s.link(first + i, first + 12 + i, 0.1f, 1.0f);
                s.link(first + i, first + 12 + (i + 11) % 12, 0.1f, 1.0f);
                s.link(first + 12 + i, first + 12 + (i + 1) % 12, 0.0f, 0.8f);
            }
        }
    }

    // ------------------------------------------------------------------------
    // v0.8.1 helpers for the new shapes
    // ------------------------------------------------------------------------
    static V3 add3(V3 a, V3 b) noexcept { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
    static V3 sub3(V3 a, V3 b) noexcept { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    static V3 mul3(V3 a, float k) noexcept { return { a.x * k, a.y * k, a.z * k }; }
    static V3 cross3(V3 a, V3 b) noexcept
    { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    static V3 norm3(V3 a) noexcept
    {
        const float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
        return l > 1.0e-5f ? mul3(a, 1.0f / l) : V3 { 0.0f, 0.0f, 1.0f };
    }
    // Recolour a fixed palette colour by the LINK HUE knob and SATURATION.
    juce::Colour tint(juce::uint32 argb) const
    {
        const float shift = live[PnordeHppd::hueLinks] - PnordeHppd::info(PnordeHppd::hueLinks).def;
        const juce::Colour c(argb);
        return juce::Colour::fromHSV(wrap01(c.getHue() + shift),
            juce::jlimit(0.0f, 1.0f, c.getSaturation() * (0.45f + live[PnordeHppd::saturation] * 0.75f)),
            c.getBrightness(), 1.0f);
    }
    // Adds a flat face to the scene, shaded brighter when it faces the camera.
    void addFace(Scene& s, std::array<int, 4> v, int lane, juce::Colour colour, float alpha, int pattern = -1)
    {
        Face f; f.v = v; f.lane = lane; f.pattern = pattern;
        const auto& n0 = s.nodes[static_cast<size_t>(v[0])];
        const auto& n1 = s.nodes[static_cast<size_t>(v[1])];
        const auto& n2 = s.nodes[static_cast<size_t>(v[2])];
        const int count = v[3] >= 0 ? 4 : 3;
        float z = n0.z + n1.z + n2.z;
        if (count == 4) z += s.nodes[static_cast<size_t>(v[3])].z;
        f.depth = z / static_cast<float>(count);
        const float area = (n1.x - n0.x) * (n2.y - n0.y) - (n1.y - n0.y) * (n2.x - n0.x);
        f.colour = colour.withMultipliedBrightness(area > 0.0f ? 1.0f : 0.62f);
        f.alpha = alpha;
        s.faces.push_back(f);
    }

    // FUNGAL HALL: an endless, breathing cave corridor. As you walk, plots on
    // the floor and ceiling sprout life - fractal mushrooms (mushrooms growing
    // out of mushrooms), unfurling ferns and golden-angle spiral flowers. Each
    // plant belongs to a lane and glows when it plays. The walls carry living
    // vein tiles that wind and unwind. Far ahead, a rosette of ferns turns.
    void buildGarden(Scene& s, const Camera& cam)
    {
        static constexpr int K = 11;
        static constexpr int P = PnordeHppd::archPoints;
        const auto& profile = PnordeHppd::caveProfile();
        const float tw = live[PnordeHppd::twist];
        const float dens = live[PnordeHppd::density];
        const double baseRing = std::floor(hallTravel);
        const float frac = static_cast<float>(hallTravel - baseRing);
        const float rollBase = tw * 0.35f * std::sin(clock * 0.05f) + flipKick * 0.4f;
        const float breath = R > 1.0f ? wriggleAmplitude() / R * 1.6f : 0.0f;
        const float breathTravel = static_cast<float>(ppq / PnordeHppd::wriggleBeats(live[PnordeHppd::wriggleRate]));
        // Profile space (x across, y down, z ahead) -> the bent, breathing hall.
        const auto world = [&](float px, float py, float z)
        {
            const float swell = 1.0f + 0.05f * std::sin(z * 0.9f + clock * 0.6f + px * 1.3f)
                              + breath * std::sin(z * 1.3f - breathTravel * PnordeHppd::tau);
            px *= swell; py *= swell;
            const float r = rollBase + tw * 0.1f * z;
            const float c = std::cos(r), sn = std::sin(r);
            const float k = tw * 1.6f * z / static_cast<float>(K);
            const float bx = std::sin(z * 0.29f + clock * 0.15f) * 0.5f * k;
            const float by = std::cos(z * 0.23f + clock * 0.11f) * 0.35f * k;
            return V3 { bx + px * c - py * sn, by + px * sn + py * c, z };
        };
        const auto fog = [](float z)
        {
            const float far = juce::jlimit(0.0f, 1.0f, 1.0f - (z - 1.0f) / static_cast<float>(K + 1));
            const float near = juce::jlimit(0.0f, 1.0f, (z - 1.0f) / 1.5f);
            return std::pow(far, 1.1f) * near;
        };
        const juce::Colour moss = tint(0xff2a5236), teal = tint(0xff1d5e5c), violet = tint(0xff3e2a5c),
                           loam = tint(0xff3b2b1d);
        const juce::Colour capGlow[3] { tint(0xffd77bff), tint(0xff6bffd8), tint(0xffffc66b) };
        const float la = clock * 0.12f + 2.0f;
        const float lx = std::cos(la), ly = std::sin(la);

        // The corridor: rings of cave-arch points.
        for (int k = 0; k < K; ++k)
        {
            const float z = static_cast<float>(k) + 1.4f - frac;
            for (int j = 0; j < P; ++j)
            {
                auto n = cam.project(world(profile[static_cast<size_t>(j)].first, profile[static_cast<size_t>(j)].second, z));
                n.drawn = false;
                s.add(n);
            }
        }
        const auto idx = [](int k, int j) { return k * P + ((j % P) + P) % P; };
        for (int k = 0; k < K; ++k)
        {
            const float z = static_cast<float>(k) + 1.4f - frac;
            const float f = fog(z);
            for (int j = 0; j < P; ++j) s.link(idx(k, j), idx(k, j + 1), beatHit * 0.3f, f * 0.6f, false);
            if (k + 1 < K)
                for (int j : { 0, 2, 5, 8, 10 }) s.link(idx(k, j), idx(k + 1, j), 0.0f, f * 0.5f, false);
        }
        // Wall tiles: moss, teal and violet, with living veins near the camera.
        for (int k = 0; k + 1 < K; ++k)
        {
            const float z = static_cast<float>(k) + 1.9f - frac;
            const auto ringId = static_cast<long long>(baseRing) + k;
            const float f = fog(z);
            if (f < 0.02f) continue;
            for (int j = 0; j < P; ++j)
            {
                const int surface = PnordeHppd::archSurface(j);
                const auto& p0 = profile[static_cast<size_t>(j)];
                const auto& p1 = profile[static_cast<size_t>((j + 1) % P)];
                float nx = -(p1.second - p0.second), ny = p1.first - p0.first;
                const float nl = std::sqrt(nx * nx + ny * ny) + 1.0e-5f;
                nx /= nl; ny /= nl;
                if (nx * (p0.first + p1.first) + ny * (p0.second + p1.second) > 0.0f) { nx = -nx; ny = -ny; }
                const float shade = 0.40f + 0.60f * juce::jmax(0.0f, -(nx * lx + ny * ly));
                const float h = PnordeHppd::hash01(ringId * 13 + j);
                const auto base = surface == PnordeHppd::floorSurface ? (h < 0.5f ? loam : moss)
                                : surface == PnordeHppd::vaultSurface ? (h < 0.6f ? violet : teal)
                                : (h < 0.5f ? moss : teal);
                Face face;
                face.v = { idx(k, j), idx(k, j + 1), idx(k + 1, j + 1), idx(k + 1, j) };
                face.depth = z; face.lane = -1;
                face.colour = base.withMultipliedBrightness(shade);
                face.alpha = 0.8f * f;
                if (z < 6.0f && surface != PnordeHppd::floorSurface) face.pattern = 3;
                s.faces.push_back(face);
            }
        }

        // Plants live in "profile space" too, so they bend with the hall.
        struct PP { float x, y, z; };
        float plantFade = 1.0f;   // set per plant, so its glowing tips fade with it
        const auto node = [&](PP q, bool drawn, int lane, float rad)
        {
            auto n = cam.project(world(q.x, q.y, q.z));
            n.drawn = drawn; n.lane = lane; n.rad = rad; n.alpha = plantFade;
            return s.add(n);
        };
        // A mushroom; depth > 0 grows two smaller mushrooms out of its stem.
        std::function<void(PP, float, float, float, float, int, int, float, float)> mushroom;
        mushroom = [&](PP base, float dx, float dy, float h, float capR, int depth, int lane, float f, float seed)
        {
            const float e = energyOf(lane);
            const float sway = std::sin(clock * 0.9f + seed * 6.0f) * 0.12f * h;
            const float px = -dy, py = dx;   // across the stem, in the hall's plane
            const PP mid { base.x + dx * h * 0.5f + px * sway * 0.4f, base.y + dy * h * 0.5f + py * sway * 0.4f, base.z };
            const PP top { base.x + dx * h + px * sway, base.y + dy * h + py * sway, base.z };
            const int b0 = node(base, false, lane, 1.0f), b1 = node(mid, false, lane, 1.0f), b2 = node(top, false, lane, 1.0f);
            s.link(b0, b1, e * 0.3f, f, false);
            s.link(b1, b2, e * 0.3f, f, false);
            const int apex = node({ top.x + dx * capR * 0.45f, top.y + dy * capR * 0.45f, top.z }, true, lane, 1.1f + e);
            const int rim0 = static_cast<int>(s.nodes.size());
            const float spin = clock * 0.3f + seed;
            for (int i = 0; i < 6; ++i)
            {
                const float a = PnordeHppd::tau * static_cast<float>(i) / 6.0f + spin;
                node({ top.x - dx * capR * 0.15f + px * std::cos(a) * capR,
                       top.y - dy * capR * 0.15f + py * std::cos(a) * capR,
                       top.z + std::sin(a) * capR }, false, lane, 1.0f);
            }
            const auto glow = capGlow[static_cast<size_t>(static_cast<int>(seed * 3.0f) % 3)];
            const auto colour = (lane >= 0 && config.laneLights ? laneLight(lane) : glow).interpolatedWith(glow, 0.5f);
            for (int i = 0; i < 6; ++i)
            {
                const int r0 = rim0 + i, r1 = rim0 + (i + 1) % 6;
                s.link(r0, r1, e * 0.5f, f, false);
                if ((i & 1) == 0) s.link(b2, r0, 0.0f, f * 0.4f, false);   // gills
                addFace(s, { apex, r0, r1, -1 }, lane, colour, (0.32f + 0.45f * e) * f);
            }
            if (depth > 0)
                for (float side : { -1.0f, 1.0f })
                {
                    const float cdx = dx * 0.75f + px * side * 0.65f, cdy = dy * 0.75f + py * side * 0.65f;
                    const float l = std::sqrt(cdx * cdx + cdy * cdy) + 1.0e-5f;
                    mushroom({ base.x + dx * h * 0.4f, base.y + dy * h * 0.4f, base.z + side * 0.04f },
                             cdx / l, cdy / l, h * 0.55f, capR * 0.55f, depth - 1, lane, f, seed + side * 0.37f);
                }
        };
        // A fern: each branch splits in two; it unfurls as it grows.
        std::function<void(int, PP, float, float, int, int, int, float, float, float)> fern;
        fern = [&](int from, PP start, float angle, float len, int level, int maxLevel, int lane, float f, float spread, float seed)
        {
            const float bend = std::sin(clock * 0.5f + seed + static_cast<float>(level)) * 0.18f;
            const float a = angle + bend;
            const PP end { start.x + std::cos(a) * len, start.y + std::sin(a) * len,
                           start.z + 0.04f * std::sin(seed * 3.0f + static_cast<float>(level)) };
            const bool tip = level >= maxLevel;
            const int to = node(end, tip, lane, 0.8f + energyOf(lane));
            s.link(from, to, energyOf(lane) * 0.4f, f * (tip ? 0.8f : 1.0f), false);
            if (tip) return;
            fern(to, end, a - spread, len * 0.68f, level + 1, maxLevel, lane, f, spread, seed + 0.7f);
            fern(to, end, a + spread, len * 0.68f, level + 1, maxLevel, lane, f, spread, seed + 1.3f);
        };
        // A spiral flower: seeds on the golden angle, like a sunflower head.
        const auto flower = [&](PP base, float dx, float dy, float h, float grow, int lane, float f, float seed)
        {
            const PP head { base.x + dx * h, base.y + dy * h, base.z };
            const int b0 = node(base, false, lane, 1.0f), b1 = node(head, true, lane, 1.4f + energyOf(lane));
            s.link(b0, b1, energyOf(lane) * 0.3f, f, false);
            const int n = 8 + static_cast<int>(13.0f * grow);
            const int first = static_cast<int>(s.nodes.size());
            const float px = -dy, py = dx;
            for (int i = 0; i < n; ++i)
            {
                const float r = h * 0.42f * std::sqrt(static_cast<float>(i + 1) / static_cast<float>(n));
                const float a = static_cast<float>(i) * 2.39996f + clock * 0.4f + seed;
                node({ head.x + px * std::cos(a) * r, head.y + py * std::cos(a) * r, head.z + std::sin(a) * r },
                     false, lane, 0.7f);   // seeds are joined by spiral lines, not dots
            }
            for (int i = 0; i < n; ++i)
            {
                if (i + 8 < n) s.link(first + i, first + i + 8, energyOf(lane) * 0.3f, f * 0.7f, false);
                if (i + 5 < n) s.link(first + i, first + i + 5, 0.0f, f * 0.5f, false);
            }
        };

        // Plots: three per ring (left floor, right floor, ceiling). DENSITY
        // decides how many sprout; each sprouts as it comes towards you.
        for (int k = 0; k + 1 < K; ++k)
        {
            const float z = static_cast<float>(k) + 1.9f - frac;
            const auto ringId = static_cast<long long>(baseRing) + k;
            // Plants fade out well before the vanishing point so it stays calm.
            const float f = fog(z) * (1.0f - PnordeHppd::smootherstep((z - 5.5f) / 3.0f));
            if (f < 0.03f) continue;
            plantFade = f;
            const float grow = PnordeHppd::smootherstep((static_cast<float>(K) * 0.85f - z) / (static_cast<float>(K) * 0.55f));
            for (int side = 0; side < 3; ++side)
            {
                if (PnordeHppd::hash01(ringId * 31 + side * 7 + 5) > 0.2f + 0.75f * dens) continue;
                const float kind = PnordeHppd::hash01(ringId * 17 + side * 3 + 11);
                const float size = PnordeHppd::hash01(ringId * 5 + side * 13 + 2);
                const int lane = laneForIndex(static_cast<int>(ringId % 1000) * 3 + side);
                const float pulse = 1.0f + 0.25f * energyOf(lane);
                const float seed = static_cast<float>(ringId % 97) * 0.31f + static_cast<float>(side);
                PP root; float dx, dy;
                if (side == 2) { root = { (size - 0.5f) * 0.7f, -1.12f, z }; dx = 0.0f; dy = 1.0f; }   // hangs from the vault
                else
                {
                    root = { side == 0 ? -0.74f : 0.74f, 0.98f, z };
                    const float lean = side == 0 ? 0.28f : -0.28f;
                    const float l = std::sqrt(lean * lean + 1.0f);
                    dx = lean / l; dy = -1.0f / l;
                }
                const float h = (0.36f + 0.34f * size) * grow * pulse;
                if (h < 0.02f) continue;
                if (kind < 0.45f)
                    mushroom(root, dx, dy, h, h * 0.55f, z < 4.0f ? 2 : z < 6.5f ? 1 : 0, lane, f, seed);
                else if (kind < 0.8f)
                {
                    const int from = node(root, false, lane, 1.0f);
                    fern(from, root, std::atan2(dy, dx), h * 0.55f, 0, 1 + static_cast<int>(grow * 3.99f), lane, f,
                         0.35f + 0.35f * grow, seed);
                }
                else flower(root, dx, dy, h, grow, lane, f, seed);
            }
        }
        // Spores drifting up through the hall.
        for (int i = 0; i < 14; ++i)
        {
            const float h1 = PnordeHppd::hash01(i * 3 + 101), h2 = PnordeHppd::hash01(i * 7 + 202);
            const float z = 1.6f + std::fmod(h1 * 8.0f - static_cast<float>(std::fmod(hallTravel * 0.5, 8.0)) + 16.0f, 8.0f);
            const float y = 0.9f - std::fmod(clock * 0.05f * (1.0f + h2) + h2, 1.0f) * 2.0f;
            const float x = std::sin(static_cast<float>(i) * 1.7f + clock * 0.13f) * 0.85f;
            auto n = cam.project(world(x, y, z));
            n.lane = laneForIndex(i); n.rad = 0.7f; n.alpha = 0.6f * fog(z);
            s.add(n);
        }
        // Far ahead: a slowly turning rosette of six ferns - life generating life.
        {
            const PP centre { 0.0f, -0.2f, 7.2f };
            plantFade = 0.6f;
            const int hub = node(centre, true, laneForIndex(0), 1.6f + beatHit);
            for (int i = 0; i < 6; ++i)
                fern(hub, centre, PnordeHppd::tau * static_cast<float>(i) / 6.0f + clock * 0.08f + rollKick,
                     0.26f, 0, 3, laneForIndex(i + 1), 0.6f, 0.42f + 0.1f * std::sin(clock * 0.3f), static_cast<float>(i));
        }
    }

    // Places a low-poly mesh in the world: 'fwd' is where its nose points.
    // Returns the index of its first node (the nose for ships).
    int placeMesh(Scene& s, const Camera& cam, const PnordeHppd::Mesh& m, V3 pos, V3 fwd, V3 up,
                  float scale, int lane, juce::Colour colour, float faceAlpha, float fade)
    {
        fwd = norm3(fwd);
        const V3 right = norm3(cross3(up, fwd));
        const V3 up2 = cross3(fwd, right);
        const int first = static_cast<int>(s.nodes.size());
        for (const auto& v : m.v)
        {
            const V3 w = add3(pos, add3(mul3(right, v.x * scale), add3(mul3(up2, v.y * scale), mul3(fwd, v.z * scale))));
            auto n = cam.project(w);
            n.drawn = false; n.lane = lane;
            s.add(n);
        }
        const float e = energyOf(lane);
        for (const auto& edge : m.e) s.link(first + edge.first, first + edge.second, e * 0.4f, fade, false);
        for (const auto& f : m.f)
            addFace(s, { first + f[0], first + f[1], first + f[2], f[3] >= 0 ? first + f[3] : -1 },
                    lane, colour, faceAlpha * (0.6f + 0.8f * e));
        return first;
    }

    // STAR FLEET: a low-poly space battle. Every lane is a ship flying its own
    // loop at its own rhythm (two teams: even lanes and odd lanes). When a
    // lane plays, its ship fires a laser at the nearest enemy and a shockwave
    // ring bursts around the target. A planet turns below, a dreadnought
    // drifts past, and the stars sit far away for parallax.
    void buildFleet(Scene& s, const Camera& cam)
    {
        const float dens = live[PnordeHppd::density];
        const V3 worldUp { 0.0f, -1.0f, 0.0f };
        // Stars on a far sphere.
        for (int i = 0; i < 70; ++i)
        {
            const float u = PnordeHppd::hash01(i * 11 + 1) * 2.0f - 1.0f;
            const float a = PnordeHppd::hash01(i * 11 + 2) * PnordeHppd::tau;
            const float r = std::sqrt(1.0f - u * u);
            auto n = cam.project({ std::cos(a) * r * 6.0f, u * 6.0f, std::sin(a) * r * 6.0f });
            n.rad = 0.5f + 0.6f * PnordeHppd::hash01(i * 11 + 3);
            n.alpha = 0.35f + 0.4f * PnordeHppd::hash01(i * 11 + 4);
            s.add(n);
        }
        // A big low-poly planet hangs in the backdrop, far enough out that the
        // camera can circle the battle without flying into it.
        {
            static constexpr int lat = 7, lon = 12;
            const V3 c { -3.2f, 1.9f, 4.0f };
            const float rad = 1.5f, spin = clock * 0.04f;
            const int pole0 = static_cast<int>(s.nodes.size());
            const auto at = [&](float th, float ph)
            {
                return add3(c, { std::sin(th) * std::cos(ph + spin) * rad, -std::cos(th) * rad, std::sin(th) * std::sin(ph + spin) * rad });
            };
            auto top = cam.project(at(0.0f, 0.0f)); top.drawn = false; s.add(top);
            for (int i = 1; i < lat; ++i)
                for (int j = 0; j < lon; ++j)
                {
                    auto n = cam.project(at(PnordeHppd::pi * static_cast<float>(i) / lat, PnordeHppd::tau * static_cast<float>(j) / lon));
                    n.drawn = false; s.add(n);
                }
            auto bottom = cam.project(at(PnordeHppd::pi, 0.0f)); bottom.drawn = false; s.add(bottom);
            const int last = static_cast<int>(s.nodes.size()) - 1;
            const auto ring = [pole0](int i, int j) { return pole0 + 1 + (i - 1) * lon + ((j % lon) + lon) % lon; };
            const auto ocean = tint(0xff2a4f86), land = tint(0xff3f7a5a);
            for (int i = 1; i < lat; ++i)
                for (int j = 0; j < lon; ++j)
                {
                    s.link(ring(i, j), ring(i, j + 1), 0.0f, 0.3f, false);
                    const float light = 0.4f + 0.6f * std::max(0.0f, std::cos(PnordeHppd::tau * static_cast<float>(j) / lon + spin - 0.6f));
                    const auto col = (PnordeHppd::hash01(i * 37 + j) < 0.35f ? land : ocean).withMultipliedBrightness(light);
                    if (i == 1) addFace(s, { pole0, ring(1, j), ring(1, j + 1), -1 }, -1, col, 0.6f);
                    if (i + 1 < lat) addFace(s, { ring(i, j), ring(i, j + 1), ring(i + 1, j + 1), ring(i + 1, j) }, -1, col, 0.6f);
                    else addFace(s, { ring(i, j), ring(i, j + 1), last, -1 }, -1, col, 0.6f);
                }
            // its ring, drawn as a faint guide line (skipping any part behind us)
            bool pen = false;
            for (int j = 0; j <= 60; ++j)
            {
                const float a = PnordeHppd::tau * static_cast<float>(j) / 60.0f;
                const auto q = cam.project(add3(c, { std::cos(a) * 2.3f, std::sin(a) * 0.35f, std::sin(a) * 2.3f }));
                if (!q.valid) { pen = false; continue; }
                if (!pen) s.guides.startNewSubPath(q.x, q.y); else s.guides.lineTo(q.x, q.y);
                pen = true;
            }
        }
        // The dreadnought.
        {
            const V3 pos { 0.45f + std::sin(clock * 0.05f) * 0.12f, -0.62f, 0.35f };
            placeMesh(s, cam, ships[PnordeHppd::shipCapital], pos, { -0.85f, 0.1f, -0.5f }, worldUp, 0.42f,
                      laneForIndex(1), tint(0xff59677d), 0.55f, 0.8f);
        }
        // The fleets.
        const int count = juce::jmin(static_cast<int>(activeLanes.size()), 3 + static_cast<int>(dens * 10.0f));
        struct Ship { int nose = 0, centre = 0, team = 0, lane = -1; V3 pos; };
        std::array<Ship, lightCount> fleet {};
        const auto path = [](float u, int i, int team)
        {
            const float th = PnordeHppd::tau * u, sa = static_cast<float>(i) * 1.3f;
            // Each ship flies a figure-eight-ish loop; the two teams sit a
            // little apart so their loops cross in the middle (the dogfight).
            return V3 { std::sin(th + sa) * 0.8f,
                        std::sin(2.0f * th + sa * 0.7f) * 0.28f + (team != 0 ? 0.16f : -0.16f),
                        std::cos(th + sa * 1.7f) * 0.5f + (team != 0 ? 0.28f : -0.28f) };
        };
        const juce::Colour teamColour[2] { tint(0xff5fd6ff), tint(0xffff8a4c) };
        for (int i = 0; i < count; ++i)
        {
            const int lane = activeLanes[static_cast<size_t>(i)];
            const auto li = static_cast<size_t>(lane);
            const int team = i & 1;
            const float u = (static_cast<float>(steps[li]) + signals.phase[li]) / static_cast<float>(juce::jmax(1, lengths[li]));
            const V3 pos = path(u, i, team);
            const V3 fwd = norm3(sub3(path(u + 0.004f, i, team), pos));
            const float bank = std::sin(PnordeHppd::tau * u * 2.0f + static_cast<float>(i)) * 0.6f;
            const V3 side = norm3(cross3(worldUp, fwd));
            const V3 up = norm3(add3(mul3(worldUp, std::cos(bank)), mul3(side, std::sin(bank))));
            const bool big = lane == 0 || lane == PnordeHppd::laneSources - 1;
            const int kind = big ? PnordeHppd::shipCruiser : (i % 3 == 0 ? PnordeHppd::shipInterceptor : PnordeHppd::shipFighter);
            const float scale = big ? 0.2f : 0.125f;
            const auto colour = (config.laneLights ? laneLight(lane) : teamColour[team]).interpolatedWith(teamColour[team], 0.45f);
            auto& sh = fleet[static_cast<size_t>(i)];
            sh.nose = placeMesh(s, cam, ships[static_cast<size_t>(kind)], pos, fwd, up, scale, lane, colour, 0.6f, 0.95f);
            auto centre = cam.project(pos);
            centre.lane = lane; centre.rad = 1.3f + signals.value[li];
            sh.centre = s.add(centre);
            sh.team = team; sh.lane = lane; sh.pos = pos;
            // engine trail
            auto tail = cam.project(sub3(pos, mul3(fwd, scale * 3.2f)));
            tail.drawn = false;
            s.link(sh.centre, s.add(tail), energyOf(lane) * 0.6f, 0.55f, false);
        }
        // Lasers and shockwaves.
        for (int i = 0; i < count; ++i)
        {
            const auto& sh = fleet[static_cast<size_t>(i)];
            const float hit = signals.hit[static_cast<size_t>(sh.lane)];
            if (hit < 0.05f) continue;
            int target = -1; float best = 1.0e9f;
            for (int j = 0; j < count; ++j)
            {
                const auto& o = fleet[static_cast<size_t>(j)];
                if (o.team == sh.team) continue;
                const V3 d = sub3(o.pos, sh.pos);
                const float dist = d.x * d.x + d.y * d.y + d.z * d.z;
                if (dist < best) { best = dist; target = j; }
            }
            if (target < 0) continue;
            const auto& tg = fleet[static_cast<size_t>(target)];
            s.link(sh.nose, tg.centre, 0.6f + hit, juce::jmin(1.0f, hit * 1.4f), false);
            const auto centre = s.nodes[static_cast<size_t>(tg.centre)];
            if (!centre.valid) continue;
            const float r = (1.0f - hit) * R * 0.2f * juce::jlimit(0.4f, 2.0f, centre.persp) + 2.0f;
            const int first = static_cast<int>(s.nodes.size());
            for (int k = 0; k < 8; ++k)
            {
                auto b = centre;
                const float a = PnordeHppd::tau * static_cast<float>(k) / 8.0f + static_cast<float>(i);
                b.x += std::cos(a) * r; b.y += std::sin(a) * r;
                b.drawn = false; b.lane = sh.lane;
                s.add(b);
            }
            for (int k = 0; k < 8; ++k) s.link(first + k, first + (k + 1) % 8, hit, hit * 0.9f, false);
        }
    }

    // MACHINE CORE: clockwork over a circuit board. The main cog ratchets on
    // one tooth with every SEQ note and the rest mesh with it like real gears
    // (smaller gears spin faster, neighbours turn the other way). Each cog and
    // each copper trace belongs to a lane; when a lane plays, a data pulse runs
    // along its traces and its cog lights up. DENSITY adds cogs and traces.
    void buildMachine(Scene& s, const Camera& cam)
    {
        const float dens = live[PnordeHppd::density];
        const float tilt = 0.45f + 0.12f * std::sin(clock * 0.07f);   // board leans back a little
        // Board space (bx, by in -1..1) -> world. by = -1 is the far edge.
        const V3 ex { 1.0f, 0.0f, 0.0f }, ey { 0.0f, std::cos(tilt), -std::sin(tilt) };
        const V3 toCamera { 0.0f, -std::sin(tilt), -std::cos(tilt) };
        const V3 origin { 0.0f, 0.1f, 0.0f };
        const auto board = [&](float bx, float by, float lift)
        { return add3(origin, add3(mul3(ex, bx), add3(mul3(ey, by), mul3(toCamera, lift)))); };

        // The board: 4 x 4 tiles with a printed circuit pattern.
        const int grid0 = static_cast<int>(s.nodes.size());
        for (int j = 0; j <= 4; ++j)
            for (int i = 0; i <= 4; ++i)
            {
                auto n = cam.project(board(-1.0f + 0.5f * static_cast<float>(i), -1.0f + 0.5f * static_cast<float>(j), 0.0f));
                n.drawn = false; s.add(n);
            }
        const auto pcb = tint(0xff163a33);
        for (int j = 0; j < 4; ++j)
            for (int i = 0; i < 4; ++i)
            {
                const int a = grid0 + j * 5 + i;
                addFace(s, { a, a + 1, a + 6, a + 5 }, -1, pcb, 0.7f, 4);
            }
        for (int i = 0; i < 4; ++i)
        {
            s.link(grid0 + i, grid0 + i + 1, 0.0f, 0.4f, false);
            s.link(grid0 + 20 + i, grid0 + 21 + i, 0.0f, 0.4f, false);
            s.link(grid0 + i * 5, grid0 + (i + 1) * 5, 0.0f, 0.4f, false);
            s.link(grid0 + i * 5 + 4, grid0 + (i + 1) * 5 + 4, 0.0f, 0.4f, false);
        }
        // Copper traces with data pulses.
        const int traceCount = 6 + static_cast<int>(dens * 16.0f);
        if (traceCount != cachedTraceCount) { traces = PnordeHppd::circuitTraces(traceCount, 2024u); cachedTraceCount = traceCount; }
        for (size_t t = 0; t < traces.size(); ++t)
        {
            const auto& tr = traces[t];
            const int lane = laneForIndex(static_cast<int>(t));
            const float e = energyOf(lane);
            const int first = static_cast<int>(s.nodes.size());
            for (size_t k = 0; k < tr.size(); ++k)
            {
                auto n = cam.project(board(tr[k].first, tr[k].second, 0.01f));
                n.drawn = k == 0;                 // a round pad where the trace starts
                n.lane = k == 0 ? lane : -1; n.rad = 0.9f;
                s.add(n);
                if (k > 0) s.link(first + static_cast<int>(k) - 1, first + static_cast<int>(k), e * 0.6f, 0.42f, false);
            }
            const float hit = lane >= 0 ? signals.hit[static_cast<size_t>(lane)] : 0.0f;
            if (hit > 0.05f && tr.size() > 1)
            {   // the pulse: how far it has run = how long ago the lane fired
                float total = 0.0f;
                for (size_t k = 1; k < tr.size(); ++k)
                    total += std::hypot(tr[k].first - tr[k - 1].first, tr[k].second - tr[k - 1].second);
                float want = (1.0f - hit) * total;
                for (size_t k = 1; k < tr.size(); ++k)
                {
                    const float seg = std::hypot(tr[k].first - tr[k - 1].first, tr[k].second - tr[k - 1].second);
                    if (want <= seg || k + 1 == tr.size())
                    {
                        const float u = seg > 1.0e-5f ? juce::jlimit(0.0f, 1.0f, want / seg) : 1.0f;
                        auto n = cam.project(board(lerpf(tr[k - 1].first, tr[k].first, u), lerpf(tr[k - 1].second, tr[k].second, u), 0.02f));
                        n.lane = lane; n.rad = 1.8f; n.alpha = juce::jmin(1.0f, hit * 1.5f);
                        s.add(n);
                        break;
                    }
                    want -= seg;
                }
            }
        }
        // Three chips with pins.
        static constexpr float chips[3][4] { { -0.55f, -0.35f, 0.32f, 0.22f }, { 0.45f, 0.4f, 0.26f, 0.26f }, { 0.1f, -0.7f, 0.4f, 0.14f } };
        const auto chipColour = tint(0xff1d2026);
        for (int c = 0; c < 3; ++c)
        {
            const float x = chips[c][0], y = chips[c][1], hw = chips[c][2] * 0.5f, hh = chips[c][3] * 0.5f;
            const int b = static_cast<int>(s.nodes.size());
            const float corners[4][2] { { x - hw, y - hh }, { x + hw, y - hh }, { x + hw, y + hh }, { x - hw, y + hh } };
            for (int lift = 0; lift < 2; ++lift)
                for (const auto& q : corners)
                {
                    auto n = cam.project(board(q[0], q[1], lift ? 0.07f : 0.0f));
                    n.drawn = false; s.add(n);
                }
            addFace(s, { b + 4, b + 5, b + 6, b + 7 }, -1, chipColour, 0.92f);
            for (int k = 0; k < 4; ++k)
            {
                addFace(s, { b + k, b + (k + 1) % 4, b + 4 + (k + 1) % 4, b + 4 + k }, -1, chipColour.darker(0.4f), 0.92f);
                s.link(b + 4 + k, b + 4 + (k + 1) % 4, beatHit * 0.3f, 0.7f, false);
            }
            for (int pin = 0; pin < 4; ++pin)   // legs along the long sides
                for (float sideY : { -1.0f, 1.0f })
                {
                    const float px = x - hw + (static_cast<float>(pin) + 0.5f) * hw * 0.5f;
                    auto a = cam.project(board(px, y + sideY * hh, 0.02f));
                    auto z = cam.project(board(px, y + sideY * (hh + 0.05f), 0.0f));
                    a.drawn = z.drawn = false;
                    const int ia = s.add(a);
                    s.link(ia, s.add(z), 0.0f, 0.7f, false);
                }
        }
        // The cogs: a meshing chain floating above the board.
        static constexpr int teethList[8] { 12, 8, 16, 9, 6, 14, 10, 11 };
        const int gearCount = 2 + static_cast<int>(dens * 5.0f);   // DENSITY 0.55 -> 4 cogs
        float gx = -0.15f, gy = 0.0f, angle = static_cast<float>(clock * 0.35 + tickEase * (PnordeHppd::tau / 16.0));
        float prevPitch = 0.0f;
        const juce::Colour metals[3] { tint(0xffb08d3c), tint(0xffb4643a), tint(0xff8c97a6) };
        for (int k = 0; k < gearCount; ++k)
        {
            const int teeth = teethList[k % 8];
            const float pitchR = static_cast<float>(teeth) * 0.026f;   // bigger gear = more teeth
            if (k > 0)
            {   // sit against the previous gear and mesh with it
                // the chain curls around the middle of the board
                const float dir = k == 1 ? 0.5f : std::atan2(-gy, -gx) + ((k & 1) != 0 ? 1.45f : -1.2f);
                const int prevTeeth = teethList[(k - 1) % 8];
                gx += std::cos(dir) * (prevPitch + pitchR);
                gy += std::sin(dir) * (prevPitch + pitchR);
                angle = -(static_cast<float>(prevTeeth) / static_cast<float>(teeth)) * (angle - dir) + dir
                      + PnordeHppd::pi / static_cast<float>(teeth) + PnordeHppd::pi;
            }
            prevPitch = pitchR;
            const int lane = laneForIndex(k);
            const float e = energyOf(lane);
            const float lift = 0.32f + 0.05f * static_cast<float>(k & 1);
            const float outer = pitchR * 1.12f;
            PnordeHppd::gearOutline(teeth, 0.8f, gearPts);
            const float ca = std::cos(angle), sa = std::sin(angle);
            const auto place = [&](float x, float y)
            {
                const float rx = x * ca - y * sa, ry = x * sa + y * ca;
                return cam.project(board(gx + rx * outer, gy + ry * outer, lift));
            };
            const int o0 = static_cast<int>(s.nodes.size());
            const int nOutline = static_cast<int>(gearPts.size());
            for (const auto& q : gearPts) { auto n = place(q.first, q.second); n.drawn = false; n.lane = lane; s.add(n); }
            const int r0 = static_cast<int>(s.nodes.size());
            for (int t = 0; t < teeth; ++t)
            {
                const auto& q = gearPts[static_cast<size_t>(t * 4)];
                auto n = place(q.first * 0.72f, q.second * 0.72f); n.drawn = false; n.lane = lane; s.add(n);
            }
            const int h0 = static_cast<int>(s.nodes.size());
            for (int i = 0; i < 6; ++i)
            {
                const float a = PnordeHppd::tau * static_cast<float>(i) / 6.0f;
                auto n = place(std::cos(a) * 0.24f, std::sin(a) * 0.24f); n.drawn = false; n.lane = lane; s.add(n);
            }
            auto hub = place(0.0f, 0.0f); hub.lane = lane; hub.rad = 1.6f + e;
            const int centre = s.add(hub);
            const auto metal = metals[k % 3].interpolatedWith(config.laneLights ? laneLight(lane) : linkColour, 0.25f + 0.5f * e);
            for (int i = 0; i < nOutline; ++i) s.link(o0 + i, o0 + (i + 1) % nOutline, e * 0.5f, 0.7f, false);
            for (int i = 0; i < 6; ++i) s.link(h0 + i, h0 + (i + 1) % 6, 0.0f, 0.7f, false);
            for (int t = 0; t < teeth; ++t)
            {
                addFace(s, { o0 + t * 4, o0 + t * 4 + 1, o0 + t * 4 + 2, o0 + t * 4 + 3 }, lane, metal, 0.78f);
                const int next = (t + 1) % teeth;
                if ((t % 4) != 1)   // leave windows between the spokes
                    addFace(s, { o0 + t * 4, o0 + next * 4, r0 + next, r0 + t }, lane, metal.darker(0.15f), 0.78f);
            }
            for (int i = 0; i < 6; ++i)
            {
                addFace(s, { centre, h0 + i, h0 + (i + 1) % 6, -1 }, lane, metal.brighter(0.2f), 0.85f);
                s.link(h0 + i, r0 + (i * teeth) / 6, e * 0.3f, 0.8f, false);   // spokes
            }
        }
    }

    // ------------------------------------------------------------------------
    // Render
    // ------------------------------------------------------------------------
    void render()
    {
        auto& frame = frames[static_cast<size_t>(current)];
        const auto& previous = frames[static_cast<size_t>(1 - current)];
        frame.clear(frame.getBounds(), juce::Colours::transparentBlack);
        juce::Graphics g(frame);
        const float w = static_cast<float>(width), h = static_cast<float>(height);

        auto feedbackColour = hueColour(PnordeHppd::hueFeedback, 3);
        if (hasNote) feedbackColour = feedbackColour.interpolatedWith(noteColour(), live[PnordeHppd::noteFeel] * 0.3f);
        sparkColour = hueColour(PnordeHppd::hueSparks, 4);

        // 1) FEEDBACK: last frame, zoomed / spun / drifted, tinted, faded.
        const float fb = live[PnordeHppd::feedback];
        if (fb > 0.01f && previous.isValid())
        {
            const auto drift = xyFor(PnordeHppd::xyDrift);
            const float zoom = 1.0f + (live[PnordeHppd::feedbackZoom] - 0.5f) * 0.14f;
            const float spin = (live[PnordeHppd::feedbackSpin] - 0.5f) * 0.18f;
            const auto tr = juce::AffineTransform::translation(-w * 0.5f, -h * 0.5f)
                .scaled(zoom).rotated(spin)
                .translated(w * 0.5f + drift.x * w * 0.035f, h * 0.5f + drift.y * h * 0.035f);
            const float a = juce::jlimit(0.0f, 0.95f, fb * 0.95f);
            g.setOpacity(a * 0.55f);
            g.drawImageTransformed(previous, tr, false);
            g.setColour(feedbackColour.withAlpha(a * 0.42f));
            g.drawImageTransformed(previous, tr, true);
            g.setOpacity(1.0f);
        }

        // 2) BLOOM: beat light + the colour of the current note (both capped).
        const float bloom = live[PnordeHppd::bloom] * beatHit;
        if (bloom > 0.01f || noteImpulse > 0.02f)
        {
            const auto c = noteImpulse > bloom ? noteColour() : nodeColour;
            const float a = juce::jmin(0.22f, juce::jmax(bloom * 0.24f, noteImpulse * 0.2f));
            juce::ColourGradient glow(c.withAlpha(a), cx, cy, c.withAlpha(0.0f), cx + R * 1.4f, cy, true);
            g.setGradientFill(glow);
            g.fillEllipse(cx - R * 1.4f, cy - R * 1.4f, R * 2.8f, R * 2.8f);
        }

        // 3) + 4) SOLIDS then LINES. PRISM splits the lines into red / cyan
        //    copies nudged apart.
        const auto prismDir = xyFor(PnordeHppd::xyPrism);
        const float prismAngle = std::atan2(prismDir.y, prismDir.x + 1.0e-4f) + clock * 0.2f;
        const float prism = (live[PnordeHppd::prism] + live[PnordeHppd::noteFeel] * noteTension * noteImpulse * 0.8f) * 2.2f;
        const juce::Point<float> prismOffset(std::cos(prismAngle) * prism, std::sin(prismAngle) * prism);
        if (shapeEvery() == 1) drawFaces(g);            // fresh every frame
        else if (solidReady) g.drawImageAt(solidLayer, 0, 0);   // cached faces
        for (int f = 0; f < folds; ++f)
        {
            const float fade = f == 0 ? 1.0f : 0.72f;
            const auto turn = juce::AffineTransform::rotation(
                PnordeHppd::tau * static_cast<float>(f) / static_cast<float>(folds), cx, cy);
            if (direct)
            {
                juce::Graphics::ScopedSaveState save(g);
                g.addTransform(turn);
                drawLinesAndPoints(g, glowPass, prism > 0.05f ? prismOffset : juce::Point<float>(), fade);
                continue;
            }
            // the cached line layer: tinted and nudged for PRISM, then itself
            if (prism > 0.05f)
            {
                g.setColour(juce::Colour(0xffff3b5c).withAlpha(0.45f * fade));
                g.drawImageTransformed(lineLayer, juce::AffineTransform::translation(prismOffset.x, prismOffset.y).followedBy(turn), true);
                g.setColour(juce::Colour(0xff32e6ff).withAlpha(0.45f * fade));
                g.drawImageTransformed(lineLayer, juce::AffineTransform::translation(-prismOffset.x, -prismOffset.y).followedBy(turn), true);
            }
            g.setOpacity(fade);
            g.drawImageTransformed(lineLayer, turn, false);
            g.setOpacity(1.0f);
        }

        // 5) SPARKS from lanes that fired this frame.
        updateSparks();
        for (const auto& s : sparksPool)
        {
            if (s.life <= 0.0f) continue;
            g.setColour(s.colour.withAlpha(juce::jlimit(0.0f, 1.0f, s.life)));
            g.drawLine(s.x, s.y, s.x - s.vx * 0.05f, s.y - s.vy * 0.05f, 1.0f);
        }
        current = 1 - current; ++made;
    }

    // Draws the shapes into cached layers. Runs only on "shape" frames, and
    // only when layers help (many symmetry folds, or slowed shape updates).
    //   lineLayer  - every line and glowing point, drawn ONCE; each symmetry
    //                fold is then a rotated stamp of this finished image, far
    //                cheaper than re-drawing every line per fold (12 folds
    //                used to cost 12x)
    //   solidLayer - the faces, kept only when shapes update less often
    void drawGeometryLayers()
    {
        solidReady = shapeEvery() > 1 && live[PnordeHppd::solids] >= 0.01f && !faces.empty();
        if (solidReady)
        {
            solidLayer.clear(solidLayer.getBounds(), juce::Colours::transparentBlack);
            juce::Graphics gs(solidLayer);
            drawFaces(gs);
        }
        lineLayer.clear(lineLayer.getBounds(), juce::Colours::transparentBlack);
        juce::Graphics gl(lineLayer);
        drawLinesAndPoints(gl, glowPass && activeLevel() < 2, {}, 1.0f);
    }
    int maxFolds() const noexcept { static constexpr int m[] { 12, 12, 6 }; return m[activeLevel()]; }

    // Every line (batched by colour, brightness and weight) and glowing point.
    // glow: a wider, faint stroke under the bright lines. prism: when not
    // zero, red / cyan copies of the lines offset by this much.
    void drawLinesAndPoints(juce::Graphics& g, bool glow, juce::Point<float> prism, float fade)
    {
        static constexpr float levelAlpha[4] { 0.16f, 0.32f, 0.52f, 0.78f };
        static constexpr float weightWidth[4] { 0.6f, 1.1f, 1.9f, 3.0f };
        if (!sceneA.guides.isEmpty() && guideAlphaA > 0.01f)
        {
            g.setColour(linkColour.withAlpha(0.13f * fade * guideAlphaA));
            g.strokePath(sceneA.guides, juce::PathStrokeType(0.7f));
        }
        if (!sceneB.guides.isEmpty() && guideAlphaB > 0.01f)
        {
            g.setColour(linkColour.withAlpha(0.13f * fade * guideAlphaB));
            g.strokePath(sceneB.guides, juce::PathStrokeType(0.7f));
        }
        const bool split = prism.x != 0.0f || prism.y != 0.0f;
        for (size_t b = 0; b < buckets.size(); ++b)
        {
            const auto& path = buckets[b];
            if (path.isEmpty()) continue;
            const int weight = static_cast<int>(b % 4);
            const int level = static_cast<int>((b / 4) % 4);
            const int light = static_cast<int>(b / 16);
            const auto base = light < lightCount
                ? linkColour.interpolatedWith(laneLight(light), 0.35f + 0.2f * static_cast<float>(level))
                : linkColour;
            const float alpha = levelAlpha[level] * fade;
            const float strokeW = weightWidth[weight];
            // Bevelled joins and flat ends: cheaper than rounded ones, and
            // invisible at these line widths.
            const juce::PathStrokeType stroke(strokeW, juce::PathStrokeType::beveled, juce::PathStrokeType::butt);
            if (glow && level >= 1)
            {
                g.setColour(base.withAlpha(alpha * 0.20f));
                g.strokePath(path, juce::PathStrokeType(strokeW * 3.4f, juce::PathStrokeType::beveled,
                                                        juce::PathStrokeType::butt));
            }
            if (split && level >= 1)
            {
                g.setColour(juce::Colour(0xffff3b5c).withAlpha(alpha * 0.45f));
                g.strokePath(path, stroke, juce::AffineTransform::translation(prism.x, prism.y));
                g.setColour(juce::Colour(0xff32e6ff).withAlpha(alpha * 0.45f));
                g.strokePath(path, stroke, juce::AffineTransform::translation(-prism.x, -prism.y));
            }
            g.setColour(base.withAlpha(alpha));
            g.strokePath(path, stroke);
        }
        for (const auto& n : nodes)
        {
            if (!n.drawn || !n.valid || n.alpha <= 0.02f) continue;
            const float e = n.lane >= 0 ? lightEnergy[static_cast<size_t>(n.lane)] : beatHit * 0.6f;
            const auto c = n.lane >= 0 ? laneLight(n.lane) : nodeColour;
            const float bokeh = 1.0f + n.blur * 1.5f;     // out of focus: bigger, softer
            const float r = juce::jmin(R * 0.05f, n.rad * juce::jlimit(0.4f, 2.2f, n.persp) * (1.0f + 1.4f * e) * bokeh);
            const float a = n.alpha * fade / (1.0f + n.blur * 2.5f);
            if (glow && e > 0.15f)
            {
                g.setColour(c.withAlpha(0.16f * e * a));
                g.fillEllipse(n.x - r * 2.2f, n.y - r * 2.2f, r * 4.4f, r * 4.4f);
            }
            g.setColour(c.withAlpha((0.45f + 0.55f * e) * a));
            g.fillEllipse(n.x - r, n.y - r, r * 2.0f, r * 2.0f);
        }
    }

    // Tile patterns: 0 girih, 1 muqarnas, 2 floor, 3 living veins, 4 circuit.
    std::array<juce::Path, 5> patternPaths;
    std::vector<PnordeHppd::Seg> veins;
    static const std::vector<PnordeHppd::Seg>& circuitPattern()
    {
        static const std::vector<PnordeHppd::Seg> segs {
            { 0.0f, 0.5f, 0.35f, 0.5f }, { 0.35f, 0.5f, 0.5f, 0.35f }, { 0.5f, 0.35f, 1.0f, 0.35f },
            { 0.5f, 0.0f, 0.5f, 0.2f }, { 0.5f, 0.2f, 0.65f, 0.35f }, { 0.2f, 1.0f, 0.2f, 0.7f },
            { 0.2f, 0.7f, 0.35f, 0.5f }, { 0.7f, 0.65f, 0.9f, 0.65f }, { 0.9f, 0.65f, 0.9f, 0.85f },
            { 0.9f, 0.85f, 0.7f, 0.85f }, { 0.7f, 0.85f, 0.7f, 0.65f } };
        return segs;
    }
    // Paints the faces, the ones far away first.
    void drawFaces(juce::Graphics& g)
    {
        const float solid = live[PnordeHppd::solids];
        if (solid < 0.01f || faces.empty()) return;
        faceOrder.resize(faces.size());
        for (size_t i = 0; i < faces.size(); ++i) faceOrder[i] = static_cast<int>(i);
        std::sort(faceOrder.begin(), faceOrder.end(), [this](int a, int b)
        { return faces[static_cast<size_t>(a)].depth > faces[static_cast<size_t>(b)].depth; });
        for (auto& p : patternPaths) p.clear();
        juce::Path quad;
        const std::vector<PnordeHppd::Seg>* patterns[5] {
            &PnordeHppd::girihPattern(), &PnordeHppd::muqarnasPattern(), &PnordeHppd::floorPattern(),
            &veins, &circuitPattern() };
        for (const int i : faceOrder)
        {
            const auto& f = faces[static_cast<size_t>(i)];
            const float a = f.alpha * solid;
            if (a < 0.01f) continue;
            const int count = f.v[3] >= 0 ? 4 : 3;
            bool ok = true;
            for (int k = 0; k < count; ++k)
                ok = ok && f.v[static_cast<size_t>(k)] < static_cast<int>(nodes.size())
                        && nodes[static_cast<size_t>(f.v[static_cast<size_t>(k)])].valid;
            if (!ok) continue;
            const auto& q0 = nodes[static_cast<size_t>(f.v[0])];
            const auto& q1 = nodes[static_cast<size_t>(f.v[1])];
            const auto& q2 = nodes[static_cast<size_t>(f.v[2])];
            quad.clear();
            quad.startNewSubPath(q0.x, q0.y);
            quad.lineTo(q1.x, q1.y);
            quad.lineTo(q2.x, q2.y);
            if (count == 4) { const auto& q3 = nodes[static_cast<size_t>(f.v[3])]; quad.lineTo(q3.x, q3.y); }
            quad.closeSubPath();
            g.setColour(f.colour.withAlpha(juce::jlimit(0.0f, 1.0f, a)));
            g.fillPath(quad);
            if (f.pattern >= 0 && count == 4 && a > 0.12f)
            {
                const auto& q3 = nodes[static_cast<size_t>(f.v[3])];
                auto& path = patternPaths[static_cast<size_t>(f.pattern)];
                for (const auto& sgm : *patterns[juce::jlimit(0, 4, f.pattern)])
                {
                    const auto at = [&](float u, float v)
                    {
                        const float ax = lerpf(q0.x, q1.x, u), ay = lerpf(q0.y, q1.y, u);
                        const float bx = lerpf(q3.x, q2.x, u), by = lerpf(q3.y, q2.y, u);
                        return juce::Point<float>(lerpf(ax, bx, v), lerpf(ay, by, v));
                    };
                    const auto p0 = at(sgm.u0, sgm.v0), p1 = at(sgm.u1, sgm.v1);
                    path.startNewSubPath(p0);
                    path.lineTo(p1);
                }
            }
        }
        const juce::Colour ink[5] { juce::Colour(0xffe6b85c), juce::Colour(0xffefe3c8), juce::Colour(0xffe8c590),
                                    juce::Colour(0xff9dffcf).interpolatedWith(linkColour, 0.35f), juce::Colour(0xffd8b45a) };
        for (size_t p = 0; p < patternPaths.size(); ++p)
            if (!patternPaths[p].isEmpty())
            {
                g.setColour(ink[p].withAlpha(0.55f * solid));
                g.strokePath(patternPaths[p], juce::PathStrokeType(0.7f));
            }
    }

    float wriggleAmplitude() const noexcept
    {
        const float rate = live[PnordeHppd::wriggleRate];
        const float burst = PnordeHppd::wriggleBurst(ppq, rate);
        return live[PnordeHppd::wriggle] * (0.25f + 0.75f * (running ? burst : 0.3f)) * R * 0.09f;
    }

    // Lines batched into light x brightness x weight buckets. Each line's
    // weight comes from its own content: lane energy at both ends, lanes firing
    // together, nearness to the camera, and focus (soft lines spread).
    std::array<juce::Path, (lightCount + 1) * 16> buckets;
    // Sorts the lines by light and thickness. Then each group is painted at once, which is much faster.
    void buildBuckets()
    {
        for (auto& b : buckets) b.clear();
        const float radius = R * (0.15f + 0.65f * live[PnordeHppd::lightRadius]);
        const float r2 = juce::jmax(1.0f, radius * radius);
        const float rate = live[PnordeHppd::wriggleRate];
        const float travel = static_cast<float>(ppq / PnordeHppd::wriggleBeats(rate));
        const float amp = wriggleAmplitude() * (links.size() > 60 ? 0.6f : 1.0f);
        const float weightBase = 0.35f + 2.2f * live[PnordeHppd::lineWeight];
        const float response = live[PnordeHppd::weightResponse];
        for (size_t i = 0; i < links.size(); ++i)
        {
            const auto& L = links[i];
            if (L.fade < 0.03f) continue;
            if (L.a >= static_cast<int>(nodes.size()) || L.b >= static_cast<int>(nodes.size())) continue;
            const auto& A = nodes[static_cast<size_t>(L.a)];
            const auto& B = nodes[static_cast<size_t>(L.b)];
            if (!A.valid || !B.valid) continue;
            const float mx = (A.x + B.x) * 0.5f, my = (A.y + B.y) * 0.5f;
            int best = lightCount; float bestC = 0.0f, total = L.boost;
            if (config.laneLights)
                for (int l = 0; l < lightCount; ++l)
                {
                    const float e = lightEnergy[static_cast<size_t>(l)];
                    if (e <= 0.01f) continue;
                    const float dx = mx - lightPos[static_cast<size_t>(l)].x;
                    const float dy = my - lightPos[static_cast<size_t>(l)].y;
                    const float c = e / (1.0f + (dx * dx + dy * dy) / r2);
                    total += c;
                    if (c > bestC) { bestC = c; best = l; }
                }
            if (bestC < 0.08f) best = lightCount;
            const float blur = (A.blur + B.blur) * 0.5f;
            const float persp = juce::jlimit(0.35f, 2.4f, (A.persp + B.persp) * 0.5f);
            const float own = juce::jmin(1.5f, energyOf(A.lane) + energyOf(B.lane) + L.boost);
            const float weightPx = weightBase * persp * (1.0f + response * 1.8f * own) * (1.0f + blur * 1.6f);
            const int weight = weightPx < 0.8f ? 0 : weightPx < 1.4f ? 1 : weightPx < 2.4f ? 2 : 3;
            const float bright = (0.35f + total * 1.3f) * L.fade / (1.0f + blur * 2.2f);
            if (bright < 0.05f) continue;
            const int level = juce::jlimit(0, 3, static_cast<int>(bright * 3.2f));
            auto& path = buckets[static_cast<size_t>((best * 4 + level) * 4 + weight)];
            if (!(L.wavy && amp > 0.15f)) { path.startNewSubPath(A.x, A.y); path.lineTo(B.x, B.y); continue; }
            const float dx = B.x - A.x, dy = B.y - A.y;
            const float len = std::sqrt(dx * dx + dy * dy) + 1.0e-4f;
            const float nx = -dy / len, ny = dx / len;
            constexpr int segs = 8;
            path.startNewSubPath(A.x, A.y);
            for (int s = 1; s <= segs; ++s)
            {
                const float u = static_cast<float>(s) / segs;
                const float off = amp * std::sin(PnordeHppd::tau * (u * 1.5f + travel + static_cast<float>(i) * 0.13f))
                                      * std::sin(PnordeHppd::pi * u);
                path.lineTo(A.x + dx * u + nx * off, A.y + dy * u + ny * off);
            }
        }
    }

    struct Spark { float x = 0, y = 0, vx = 0, vy = 0, life = 0; juce::Colour colour; };
    std::array<Spark, 128> sparksPool {};
    int nextSpark = 0;
    // Moves the sparks, and lets the old ones go.
    void updateSparks()
    {
        const float amount = live[PnordeHppd::sparks];
        for (auto& s : sparksPool)
        {
            if (s.life <= 0.0f) continue;
            s.x += s.vx * dt; s.y += s.vy * dt;
            s.vx *= 0.96f; s.vy *= 0.96f;
            s.life -= dt * 1.6f;
        }
        if (amount < 0.02f) return;
        const int perHit = juce::jlimit(1, 10, juce::roundToInt(amount * 10.0f));
        for (int l = 0; l < lightCount; ++l)
        {
            if (!frameHits[static_cast<size_t>(l)]) continue;
            const auto origin = lightPos[static_cast<size_t>(l)];
            if (origin.x == 0.0f && origin.y == 0.0f) continue;
            for (int k = 0; k < perHit; ++k)
            {
                auto& s = sparksPool[static_cast<size_t>(nextSpark)];
                nextSpark = (nextSpark + 1) % static_cast<int>(sparksPool.size());
                const float a = random.nextFloat() * PnordeHppd::tau;
                const float v = R * (0.6f + random.nextFloat() * 1.4f);
                s = { origin.x, origin.y, std::cos(a) * v, std::sin(a) * v, 1.0f,
                      config.laneLights ? laneLight(l).interpolatedWith(sparkColour, 0.4f) : sparkColour };
            }
        }
    }

    int mode = 0, width = 0, height = 0, current = 0, made = 0;           // made: how many pictures so far
    bool dirty = true, running = false, glowPass = true;
    double ppq = 0.0, lastMs = 0.0, hallTravel = 0.0;
    float dt = 0.0f, clock = 0.0f, beatHit = 0.0f, R = 1.0f, cx = 0.0f, cy = 0.0f;
    // shape tour
    int displayedShape = 0, transitionFrom = 0, tourOffset = 0;
    float transitionT = 1.0f;
    // melody + camera kicks
    bool hasNote = false;
    double lastNoteSemis = 0.0;
    int noteDegree = 0;
    float noteHue = 0.12f, noteHueTarget = 0.12f, noteTension = 0.0f, noteTensionTarget = 0.0f;
    float noteImpulse = 0.0f, rollKick = 0.0f, dollyKick = 0.0f, flipKick = 0.0f, liftKick = 0.0f;
    float camOrbit = 0.0f, lastShotOrbit = 0.0f;
    double machineTicks = 0.0, tickEase = 0.0;
    std::array<PnordeHppd::Mesh, PnordeHppd::shipKindCount> ships;
    std::vector<std::vector<std::pair<float, float>>> traces;
    int cachedTraceCount = -1;
    std::vector<std::pair<float, float>> gearPts;
    std::array<double, PnordeHppd::lfoCount> lfoFree {};
    std::array<long long, PnordeHppd::lfoCount> lfoCycle { std::numeric_limits<long long>::min(), std::numeric_limits<long long>::min(),
                                                           std::numeric_limits<long long>::min(), std::numeric_limits<long long>::min() };
    std::array<juce::Image, 2> frames;
    juce::Image solidLayer, lineLayer;   // see drawGeometryLayers()
    bool solidReady = false, direct = true;
    int folds = 1;
    int userQuality = qualityAuto, userShapeEvery = 1, autoLevel = 0, atLeast = 0, framesSinceShape = 0;
    float overBudget = 0.0f, underBudget = 0.0f;
    int shapeEvery() const noexcept
    {
        static constexpr int levelEvery[] { 1, 2, 3 };
        return juce::jmax(userShapeEvery, levelEvery[activeLevel()]);
    }
    Config config;
    std::array<float, PnordeHppd::paramCount> smoothBase {};
    Signals signals;
    std::array<float, PnordeHppd::paramCount> live {};
    std::array<int, lightCount> lastStep {}, steps {}, lengths {};
    std::array<bool, lightCount> frameHits {};
    std::array<std::array<float, lightCount>, lightCount> coincidence {};
    std::array<juce::Point<float>, PnordeHppd::xySlots> xyPos {};
    std::array<std::array<juce::Point<float>, 48>, PnordeHppd::xySlots> trails {};
    int trailHead = 0;
    PnordeHppd::Polytope tesseract, cell;
    juce::Random random;
    juce::Colour nodeColour, linkColour, sparkColour;
    std::array<juce::Colour, lightCount> laneColours {};
    std::array<juce::Colour, 8> palette {
        juce::Colour(0xffff6b86), juce::Colour(0xff8ca9ee),
        juce::Colour(0xff8bd0a7), juce::Colour(0xffc9a2f1),
        juce::Colour(0xffffc577), juce::Colour(0xff65d5ce),
        juce::Colour(0xffff91c7), juce::Colour(0xff6ce6fa) };
};
} // namespace PnordeVibes

using PnordeVibesRenderer = PnordeVibes::Renderer;
