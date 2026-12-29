// ============================================================================
// PnordeMotion.h - v0.24.0 smooth movement
// ============================================================================
// WHAT IT DOES
//   Everything that glides or fades in PNORDE goes through here:
//     PnordeCurve      how a movement starts and lands (a Bezier curve, as in CSS: cubic-bezier(x1, y1, x2, y2))
//     PnordeMotion     the movements that are running now, one of these per window
//     PnordeCursor     four corner brackets that glide to whatever the mouse is over
//     PnordePageTurn   the old page of a window slides out while the new one slides in
//
// WHO USES IT
//   PluginEditor.cpp: beatOfScreen() moves everything on, once for each picture the screen shows.
//   PnordeThemeLookAndFeel: buttons, lists and check boxes light up and fade (ease()).
//   PnordeComposerPanel.inl and PnordeRhythmPanel.inl: setPage() turns the page.
//   PnordeLayers.h: windows that open and close.
//
// HOW IT WORKS
//   A movement has a goal. ease() is asked while something is drawn and answers how far it is; as long as the goal is
//   not reached, beat() asks for a new picture of that part, and only of that part.
//   run() calls a function with 0 ... 1 until the time is over.
//
// HOW TO CHANGE IT
//   How fast: the times (milliseconds) below. How it feels: the curves.
//
// BE CAREFUL
//   When `on` is false (CALM, animations off, no window on the screen, every test) nothing moves: ease() answers the
//   goal and run() calls its function once with 1. So a movement must never do anything but move: what a click
//   changes has to happen at once.
//   Message thread only. Nothing here touches the notes.
// ============================================================================
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PnordeStyle.h"
#include <cmath>
#include <functional>
#include <optional>
#include <vector>

// A Bezier curve from (0, 0) to (1, 1). at(t): how far the movement is after the part t of its time.
struct PnordeCurve
{
    float x1, y1, x2, y2;
    float at(float t) const noexcept
    {
        if (t <= 0.0f) return 0.0f;
        if (t >= 1.0f) return 1.0f;
        const auto along = [](float a, float b, float s) { const float r = 1.0f - s; return 3.0f * r * r * s * a + 3.0f * r * s * s * b + s * s * s; };
        float low = 0.0f, high = 1.0f, s = t;
        for (int i = 0; i < 14; ++i) { const float x = along(x1, x2, s); if (x < t) low = s; else high = s; s = (low + high) * 0.5f; }
        return along(y1, y2, s);
    }
    static constexpr PnordeCurve arrive() noexcept { return { 0.16f, 1.0f, 0.30f, 1.0f }; }      // starts fast, lands softly
    static constexpr PnordeCurve leave() noexcept { return { 0.45f, 0.0f, 0.90f, 0.55f }; }      // starts softly, gone fast
    static constexpr PnordeCurve glide() noexcept { return { 0.40f, 0.0f, 0.20f, 1.0f }; }       // soft at both ends
};

class PnordeMotion
{
public:
    // milliseconds
    static constexpr int windowOpens = 190, windowCloses = 130, pageTurns = 210, lightsUp = 80, fadesOut = 190, colours = 280, neon = 1100;
    enum What { mouseOver = 0, pressed, switchedOn };

    bool on = false;                                                     // set by the window: may things move?
    bool hold = false;                                                   // a window is still opening: its page does not turn as well
    float sharpness = 1.0f;                                              // points of the screen for each point of the window; set while it is drawn
    static double clock() noexcept { return testClock() >= 0.0 ? testClock() : juce::Time::getMillisecondCounterHiRes(); }
    static double& testClock() noexcept { static double ms = -1.0; return ms; }      // tests: a clock they can turn by hand

    // How far this part is on its way to `goal`. Asked while it is drawn.
    // fromGoal: a part that is drawn for the first time does not move (a switch that is already on).
    float ease(juce::Component& who, What what, float goal, bool fromGoal = false)
    {
        if (!on) return goal;
        for (auto& e : eased)
            if (e.who == &who && e.what == what)
            {
                if (!juce::approximatelyEqual(e.goal, goal)) { e.from = e.now; e.goal = goal; e.since = clock(); e.ms = goal > e.from ? lightsUp : fadesOut; }
                return e.now;
            }
        if (!fromGoal && goal <= 0.0f) return 0.0f;                      // nothing to do, nothing to remember
        Eased e; e.who = &who; e.what = what; e.goal = goal; e.now = e.from = fromGoal ? goal : 0.0f; e.since = clock(); e.ms = lightsUp;
        eased.push_back(std::move(e));
        return eased.back().now;
    }
    // Calls step(0 ... 1) at every picture of the screen. The last call is always step(1), also when nothing may move.
    void run(juce::Component& owner, int ms, std::function<void(float)> step)
    {
        if (!on || ms <= 0) { step(1.0f); return; }
        step(0.0f);
        runs.push_back({ &owner, std::move(step), clock(), static_cast<double>(ms) });
    }
    // One picture further. true while something still moves.
    bool beat()
    {
        const double now = clock();
        for (auto& e : eased)
        {
            if (e.who == nullptr || juce::approximatelyEqual(e.now, e.goal)) continue;
            const float t = on ? static_cast<float>((now - e.since) / e.ms) : 1.0f;
            e.now = t >= 1.0f ? e.goal : e.from + (e.goal - e.from) * PnordeCurve::glide().at(t);
            e.who->repaint();
        }
        eased.erase(std::remove_if(eased.begin(), eased.end(), [](const Eased& e)
            { return e.who == nullptr || (e.what != switchedOn && e.goal <= 0.0f && e.now <= 0.0f); }), eased.end());
        // a step may start or end other movements: work on a copy
        auto working = std::move(runs); runs.clear();
        for (auto& r : working)
        {
            if (r.owner == nullptr) continue;
            const float t = on ? juce::jlimit(0.0f, 1.0f, static_cast<float>((now - r.since) / r.ms)) : 1.0f;
            r.step(t);
            if (t < 1.0f && r.owner != nullptr) runs.push_back(std::move(r));
        }
        return moving();
    }
    bool moving() const noexcept
    {
        if (!runs.empty()) return true;
        for (auto& e : eased) if (!juce::approximatelyEqual(e.now, e.goal)) return true;
        return false;
    }
    // Everything to its end, now: the window was hidden, or CALM was switched on.
    void finish() { const bool was = on; on = false; for (int i = 0; i < 8 && moving(); ++i) beat(); on = was; }

private:
    struct Eased { juce::Component::SafePointer<juce::Component> who; What what = mouseOver; float from = 0.0f, goal = 0.0f, now = 0.0f; double since = 0.0; int ms = 1; };
    struct Run { juce::Component::SafePointer<juce::Component> owner; std::function<void(float)> step; double since = 0.0, ms = 1.0; };
    std::vector<Eased> eased;
    std::vector<Run> runs;
};

// The window that owns the movements (PolyrhythmMIDIEditor). Anything inside it finds it with of().
struct PnordeMoves
{
    virtual ~PnordeMoves() = default;
    virtual PnordeMotion& movement() = 0;
    static PnordeMotion* of(juce::Component& inside)
    {
        for (auto* c = &inside; c != nullptr; c = c->getParentComponent())
            if (auto* window = dynamic_cast<PnordeMoves*>(c)) return &window->movement();
        return nullptr;
    }
};

// A window that draws its cards itself says here which one is under the mouse. Empty: none.
struct PnordeSpots
{
    virtual ~PnordeSpots() = default;
    virtual juce::Rectangle<float> spotUnder(juce::Point<float> place) const = 0;
    // For a thing that only knows whether a point belongs to it: feels the way from this point to its four sides.
    template <typename Same> static juce::Rectangle<float> boxAround(juce::Point<float> p, juce::Rectangle<float> limits, Same&& same)
    {
        const auto side = [&](float dx, float dy, float most)
        {
            float far = 0.0f;
            for (const float step : { 8.0f, 2.0f, 0.5f })
                while (far + step <= most && same(juce::Point<float>(p.x + dx * (far + step), p.y + dy * (far + step)))) far += step;
            return far;
        };
        return juce::Rectangle<float>::leftTopRightBottom(p.x - side(-1.0f, 0.0f, p.x - limits.getX()), p.y - side(0.0f, -1.0f, p.y - limits.getY()),
                                                          p.x + side(1.0f, 0.0f, limits.getRight() - p.x), p.y + side(0.0f, 1.0f, limits.getBottom() - p.y));
    }
};

// Four corner brackets around whatever the mouse is over. They glide from one thing to the next; the side that goes
// ahead is a little faster than the side that follows, so they stretch on the way.
class PnordeCursor
{
public:
    static constexpr double ahead = 95.0, behind = 165.0, appears = 110.0, fades = 160.0;       // milliseconds
    // Where to go. Nothing: the brackets fade where they are.
    void aim(std::optional<juce::Rectangle<float>> place, double now)
    {
        if (place.has_value())
        {
            if (goalAlpha > 0.0f && goal == *place) return;
            if (alpha <= 0.02f)                                          // from nowhere: they close in on it
            { start = here = place->expanded(9.0f); goal = *place; since = now; }
            else if (goal != *place) { start = here; goal = *place; since = now; }
            if (goalAlpha <= 0.0f) { goalAlpha = 1.0f; alphaFrom = alpha; alphaSince = now; }
        }
        else if (goalAlpha > 0.0f) { goalAlpha = 0.0f; alphaFrom = alpha; alphaSince = now; }
    }
    // One picture further. true when it has to be drawn again.
    bool beat(double now)
    {
        const auto before = here; const float alphaBefore = alpha;
        const auto edge = [&](float from, float to, bool forward)
        {
            const double ms = (to > from) == forward ? ahead : behind;
            return from + (to - from) * PnordeCurve::arrive().at(static_cast<float>((now - since) / ms));
        };
        here = juce::Rectangle<float>::leftTopRightBottom(edge(start.getX(), goal.getX(), false), edge(start.getY(), goal.getY(), false),
                                                          edge(start.getRight(), goal.getRight(), true), edge(start.getBottom(), goal.getBottom(), true));
        const float t = static_cast<float>((now - alphaSince) / (goalAlpha > alphaFrom ? appears : fades));
        alpha = t >= 1.0f ? goalAlpha : alphaFrom + (goalAlpha - alphaFrom) * juce::jmax(0.0f, t);
        return here != before || !juce::approximatelyEqual(alpha, alphaBefore);
    }
    void hide() noexcept { alpha = goalAlpha = alphaFrom = 0.0f; }
    bool visible() const noexcept { return alpha > 0.004f; }
    bool moving() const noexcept { return here != goal || !juce::approximatelyEqual(alpha, goalAlpha); }
    juce::Rectangle<int> area() const { return visible() ? here.expanded(5.0f).getSmallestIntegerContainer() : juce::Rectangle<int>(); }
    juce::Rectangle<float> place() const noexcept { return here; }
    void paint(juce::Graphics& g, juce::Colour colour) const
    {
        if (!visible()) return;
        const auto r = here.expanded(2.0f);
        const float arm = juce::jlimit(4.0f, 11.0f, juce::jmin(r.getWidth(), r.getHeight()) * 0.26f);
        PnordeStyle::brackets(g, r.expanded(1.0f), colour.withAlpha(0.22f * alpha), arm + 1.0f, 3.4f);       // a soft glow under it
        PnordeStyle::brackets(g, r, colour.withAlpha(0.95f * alpha), arm, 1.6f);
    }
private:
    juce::Rectangle<float> start, here, goal;
    double since = 0.0, alphaSince = 0.0;
    float alpha = 0.0f, goalAlpha = 0.0f, alphaFrom = 0.0f;
};

// Turns a page: change() happens at once, but the eye sees the old page go and the new one come.
class PnordePageTurn final : public juce::Component
{
public:
    // window: what turns its page. area: the part that changes. direction: 1 = the new page comes from the right.
    static void turn(juce::Component& window, juce::Rectangle<int> area, int direction, const std::function<void()>& change)
    {
        auto* motion = PnordeMoves::of(window);
        area = area.getIntersection(window.getLocalBounds());
        if (motion == nullptr || !motion->on || motion->hold || area.isEmpty()) { change(); return; }
        for (int i = window.getNumChildComponents(); --i >= 0;)          // two clicks fast after each other
            if (auto* old = dynamic_cast<PnordePageTurn*>(window.getChildComponent(i))) delete old;
        auto page = std::make_unique<PnordePageTurn>();
        page->before = pictureOf(window, area, motion->sharpness, false);
        change();
        page->after = pictureOf(window, area, motion->sharpness, false);
        page->way = direction < 0 ? -1.0f : 1.0f;
        page->setBounds(area);
        auto* raw = page.release();                                      // it takes itself away at the end
        window.addAndMakeVisible(raw);
        juce::Component::SafePointer<PnordePageTurn> safe(raw);
        motion->run(*raw, PnordeMotion::pageTurns, [safe](float t)
        {
            if (safe == nullptr) return;
            if (t >= 1.0f) { delete safe.getComponent(); return; }
            safe->done = PnordeCurve::arrive().at(t); safe->repaint();
        });
    }
    // A picture of one part of a window, as sharp as the screen. seeThrough: with its shadow, nothing behind it.
    static juce::Image pictureOf(juce::Component& window, juce::Rectangle<int> area, float scale, bool seeThrough)
    {
        juce::Image picture(seeThrough ? juce::Image::ARGB : juce::Image::RGB, juce::jmax(1, juce::roundToInt(static_cast<float>(area.getWidth()) * scale)), juce::jmax(1, juce::roundToInt(static_cast<float>(area.getHeight()) * scale)), true);
        picture.setBackupEnabled(false);                                 // it lives for a moment: no copy outside the graphics card
        juce::Graphics g(picture);
        g.addTransform(juce::AffineTransform::translation(static_cast<float>(-area.getX()), static_cast<float>(-area.getY())).scaled(scale));
        g.reduceClipRegion(area);
        window.paintEntireComponent(g, true);
        return picture;
    }
    PnordePageTurn() { setInterceptsMouseClicks(false, false); setOpaque(true); }      // a click during the movement reaches the new page
    void paint(juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const float far = juce::jmin(120.0f, r.getWidth() * 0.12f);
        const auto put = [&](const juce::Image& picture, float x, float alpha)
        {
            if (!picture.isValid() || alpha <= 0.0f) return;
            g.setOpacity(juce::jlimit(0.0f, 1.0f, alpha));
            g.drawImage(picture, r.translated(x, 0.0f));
        };
        g.fillAll(juce::Colours::black);
        put(before, 0.0f, 1.0f);                                         // stays under it, so nothing dark shows between the two
        put(before, -way * far * 0.5f * done, 1.0f - done);
        put(after, way * far * (1.0f - done), juce::jmin(1.0f, done * 1.35f));
    }
private:
    juce::Image before, after;
    float way = 1.0f, done = 0.0f;
};
