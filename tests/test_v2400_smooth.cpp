// v0.24.0: the theme button on the main page, LEARN in GENERATE, hidden HPPD, smooth movement and the page in layers.
//   --only a … h (see main), --pictures <folder>, --wrong <folder> (group f: where to put pictures that are not the same),
//   --processor yes (everything painted as on Linux)
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
using Editor = PolyrhythmMIDIEditor;
using W = PnordeComposerPanel;

namespace
{
// Movement only runs when a test turns this clock.
struct Clock
{
    explicit Clock(double start = 1000.0) { PnordeMotion::testClock() = start; }
    ~Clock() { PnordeMotion::testClock() = -1.0; }
    void go(Editor& e, double ms, double step = 13.5) const { for (double left = ms; left > 0.0; left -= step) { PnordeMotion::testClock() += juce::jmin(step, left); e.moveOn(); } }
};
// JUCE uses the layers only when something else draws the editor, as the DAW's window does.
struct Holder final : juce::Component
{
    explicit Holder(Editor& e) { setSize(e.getWidth(), e.getHeight()); addAndMakeVisible(e); e.setTopLeftPosition(0, 0); }
    ~Holder() override { removeAllChildren(); }
   #if JUCE_MAC
    static inline bool always = true;                                    // its own painter makes other edges and letters than JUCE, so nothing could be compared
   #else
    static inline bool always = false;                                   // --processor yes: everything as on Linux
   #endif
    // byProcessor: JUCE's own painter makes it, as on Linux, and not the graphics card or the one of the Mac.
    juce::Image picture(bool byProcessor = always) { return byProcessor ? createComponentSnapshot(getLocalBounds(), true, 1.0f, juce::SoftwareImageType()) : createComponentSnapshot(getLocalBounds(), true, 1.0f); }
};
struct Differs { int most = 0, pixels = 0; juce::Point<int> where; };
Differs compare(const juce::Image& a, const juce::Image& b, int allowed = 6)
{
    Differs d; if (a.getBounds() != b.getBounds()) { d.pixels = -1; return d; }
    const juce::Image::BitmapData x(a, juce::Image::BitmapData::readOnly), y(b, juce::Image::BitmapData::readOnly);
    for (int r = 0; r < a.getHeight(); ++r) for (int c = 0; c < a.getWidth(); ++c)
    {
        const auto p = x.getPixelColour(c, r), q = y.getPixelColour(c, r);
        const int one = juce::jmax(std::abs(p.getRed() - q.getRed()), std::abs(p.getGreen() - q.getGreen()), std::abs(p.getBlue() - q.getBlue()));
        if (one > d.most) { d.most = one; d.where = { c, r }; }
        if (one > allowed) ++d.pixels;
    }
    return d;
}
std::ostream& operator<<(std::ostream& o, const Differs& d) { return o << d.pixels << " points differ, most " << d.most << " at " << d.where.x << "," << d.where.y; }
void save(const juce::Image& image, const juce::File& folder, const juce::String& name)
{ folder.createDirectory(); const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out); }
W* composition(const Editor& e) { return e.popupOverlay != nullptr ? dynamic_cast<W*>(e.popupOverlay->getContent()) : nullptr; }
void forget() { PolyrhythmMIDIEditor::settingsFileForTests.deleteFile(); PnordeSecrets::setHppd(false); PnordeAccess::set({}); }
// The song plays for a while, so there are lights and an HPPD picture.
void play(Rig& r, int blocks, double from = 0.0)
{
    juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; r.head.info.setBpm(120.0); r.head.info.setIsPlaying(true);
    for (int i = 0; i < blocks; ++i) { r.head.info.setPpqPosition(from + i * 0.02); midi.clear(); r.p.processBlock(audio, midi); }
}
}

// a: the theme on the main page, the default in SETTINGS
static void theThemes()
{
    forget();
    {
        Rig r(2); auto& e = *r.editor;
        CHECK(e.themeSelect.isVisible() && e.themeSelect.getParentComponent() == &e && !e.themeSelect.getBounds().isEmpty(), "the theme button is on the main page");
        CHECK(e.themeSelect.getSelectedId() == 3 && e.themeSelect.getText() == themes[2].name, "it shows the theme of the song: " << e.themeSelect.getText());
        CHECK(!e.hppdButton.isVisible() && e.themeSelect.getWidth() > 140, "without HPPD it has the whole place: " << e.themeSelect.getWidth());
        e.themeSelect.setSelectedId(6, juce::sendNotificationSync);
        CHECK(r.p.getThemeIndex() == 5 && e.themeIndex == 5, "it changes this song");
        CHECK(e.presetPreferences->getIntValue("defaultTheme", 1) == 1, "and nothing else");
        // SETTINGS: the theme of every new PNORDE
        bool switched = false; PnordeSettingsPanel panel(r.p, e.presetPreferences.get(), {}, [&](bool) { switched = true; });
        CHECK(panel.theme.getNumItems() == themeCount + 1 && panel.theme.getItemText(0) == "PNORDE default" && panel.theme.getSelectedId() == 1, "all themes and PNORDE's own");
        panel.theme.setSelectedId(9, juce::sendNotificationSync);
        CHECK(r.p.getThemeIndex() == 5, "the song keeps its theme");
        CHECK(e.presetPreferences->getIntValue("defaultTheme", 1) == 9, "the default is remembered");
        CHECK(!switched, "HPPD was not touched");
    }
    { PolyrhythmMIDIProcessor p; p.prepareToPlay(48000.0, 480); std::unique_ptr<Editor> e(dynamic_cast<Editor*>(p.createEditor())); CHECK(e->themeIndex == 7 && p.getThemeIndex() == 7, "a new PNORDE starts with it: " << e->themeIndex); }
    forget();
}

// b: LEARN in GENERATE
static void theLearnEntry()
{
    forget(); Rig r; auto& e = *r.editor;
    const auto before = r.all();
    e.showLearnPage(); auto* w = composition(e);
    CHECK(w != nullptr && w->page == W::learnPage, "COMPOSITION opens on LEARN");
    e.dismissContainedPanel(); CHECK(r.all() == before, "looking around changes nothing");
}

// c: HPPD is hidden until it is found
static void theSecret()
{
    forget();
    Rig r; auto& e = *r.editor; Rig other;
    CHECK(!e.hppdShown() && !e.hppdButton.isVisible(), "a new PNORDE does not show it");
    { PnordePreferencesPanel w(*e.presetPreferences, {}, false, [] {}, [](int, const juce::KeyPress&) {}); CHECK(!w.hppd.isVisible() && !w.fps.isVisible(), "PREFERENCES does not tell"); }
    const auto& f = PnordeFooterGeometry::compute(e.getWidth(), e.getHeight(), false); CHECK(e.themeSelect.getBounds() == juce::Rectangle<int>(f.theme.x, f.theme.y, f.theme.w, f.theme.h), "the theme is in its place");
    e.switchHppdMode(true);
    CHECK(e.askBox.open() && !PnordeSecrets::hppd() && !r.p.getPsychedelicEnabled(), "first it warns about light that moves");
    e.askBox.choose(1); CHECK(!PnordeSecrets::hppd() && !r.p.getPsychedelicEnabled() && !e.hppdButton.isVisible(), "LEAVE IT OFF changes nothing");
    e.switchHppdMode(true); e.askBox.choose(0);
    CHECK(PnordeSecrets::hppd() && r.p.getPsychedelicEnabled() && r.p.getPsychedelicIntensity() > 0 && e.hppdButton.isVisible(), "SWITCH IT ON");
    CHECK(e.presetPreferences->getBoolValue("hppdMode", false), "remembered on this computer");
    CHECK(e.themeSelect.getWidth() < 60 && e.hppdButton.getRight() < e.themeSelect.getX() && e.hppdButton.getY() == e.themeSelect.getY(), "the theme made room");
    { Clock c; other.editor->animationTick(); } CHECK(other.editor->hppdButton.isVisible() && !other.p.getPsychedelicEnabled(), "another open PNORDE shows the button, but stays as it is");
    { PnordePreferencesPanel w(*e.presetPreferences, {}, false, [] {}, [](int, const juce::KeyPress&) {}); CHECK(w.hppd.isVisible() && w.fps.isVisible(), "now PREFERENCES has its two lines"); }
    { Rig late; CHECK(late.editor->hppdButton.isVisible(), "a new window, too"); }
    e.switchHppdMode(false);
    CHECK(!PnordeSecrets::hppd() && !r.p.getPsychedelicEnabled() && !e.hppdButton.isVisible() && !e.presetPreferences->getBoolValue("hppdMode", true), "and off again");
    { Clock c; other.editor->animationTick(); } CHECK(!other.editor->hppdButton.isVisible(), "everywhere");
    // a song that uses HPPD keeps it and shows its button, also where it was never found
    juce::MemoryBlock song; { PolyrhythmMIDIProcessor p; p.setPsychedelicEnabled(true); p.setPsychedelicIntensity(24); p.getStateInformation(song); }
    {
        Rig s; s.p.setStateInformation(song.getData(), int(song.getSize())); Clock c; s.editor->animationTick();
        CHECK(s.p.getPsychedelicEnabled() && s.p.getPsychedelicIntensity() == 24 && s.editor->hppdButton.isVisible() && !PnordeSecrets::hppd(), "an older song with HPPD");
        s.p.setPsychedelicEnabled(false); s.editor->animationTick(); CHECK(s.editor->hppdButton.isVisible(), "switched off here, the button stays: it is the way back");
    }
    // the neon sign: dark at first, burning at the end
    CHECK(PnordeHppdButton::neonLight(0.0f) < 0.2f && PnordeHppdButton::neonLight(0.30f) > 0.9f && PnordeHppdButton::neonLight(0.40f) < 0.2f && PnordeHppdButton::neonLight(1.0f) >= 1.0f, "it flickers");
    forget();
}

// d: curves, easing, brackets
static void theMovement()
{
    for (const auto c : { PnordeCurve::arrive(), PnordeCurve::leave(), PnordeCurve::glide() })
    {
        CHECK(c.at(0.0f) == 0.0f && c.at(1.0f) == 1.0f && c.at(-1.0f) == 0.0f && c.at(2.0f) == 1.0f, "ends");
        float last = 0.0f; for (int i = 1; i <= 100; ++i) { const float v = c.at(float(i) / 100.0f); CHECK(v >= last - 0.0005f && v <= 1.0005f, "always forward " << i << " " << v); last = v; }
    }
    CHECK(PnordeCurve::arrive().at(0.3f) > 0.7f && PnordeCurve::leave().at(0.3f) < 0.25f && std::abs(PnordeCurve::glide().at(0.5f) - 0.5f) < 0.35f, "their shapes");
    Clock c; juce::TextButton b; PnordeMotion m;
    CHECK(m.ease(b, PnordeMotion::mouseOver, 1.0f) == 1.0f && !m.moving(), "off: at the goal at once");
    int calls = 0; m.run(b, 500, [&](float t) { ++calls; CHECK(t == 1.0f, "only the end"); }); CHECK(calls == 1, "once");
    m.on = true;
    CHECK(m.ease(b, PnordeMotion::mouseOver, 0.0f) == 0.0f && !m.moving(), "nothing to do");
    CHECK(m.ease(b, PnordeMotion::mouseOver, 1.0f) == 0.0f && m.moving(), "it starts dark");
    float last = 0.0f; for (int i = 0; i < 4; ++i) { PnordeMotion::testClock() += 15.0; m.beat(); const float v = m.ease(b, PnordeMotion::mouseOver, 1.0f); CHECK(v >= last, "brighter"); last = v; }
    PnordeMotion::testClock() += 60.0; m.beat(); CHECK(m.ease(b, PnordeMotion::mouseOver, 1.0f) == 1.0f && !m.moving(), "arrived");
    CHECK(m.ease(b, PnordeMotion::mouseOver, 0.0f) == 1.0f && m.moving(), "and back"); PnordeMotion::testClock() += 500.0; m.beat(); CHECK(m.ease(b, PnordeMotion::mouseOver, 0.0f) == 0.0f && m.eased.empty(), "nothing is remembered");
    CHECK(m.ease(b, PnordeMotion::switchedOn, 1.0f, true) == 1.0f && !m.moving(), "a switch that is on does not move when it is first drawn");
    { std::vector<float> seen; juce::Component owner; m.run(owner, 100, [&](float t) { seen.push_back(t); }); for (int i = 0; i < 6; ++i) { PnordeMotion::testClock() += 25.0; m.beat(); } CHECK(seen.size() == 5 && seen.front() == 0.0f && seen.back() == 1.0f, "0 ... 1, then nothing more: " << seen.size()); }
    { int n = 0; { juce::Component gone; m.run(gone, 100, [&](float) { ++n; }); } PnordeMotion::testClock() += 200.0; m.beat(); CHECK(n == 1 && !m.moving(), "its owner is gone: never called again"); }
    { float t = 0.0f; juce::Component owner; m.run(owner, 1000, [&](float v) { t = v; }); m.finish(); CHECK(t == 1.0f && m.on && !m.moving(), "finish()"); }
    // the brackets
    PnordeCursor k; double now = 5000.0; const juce::Rectangle<float> one(100, 100, 40, 30), two(500, 300, 80, 20);
    k.beat(now); CHECK(!k.visible() && k.area().isEmpty(), "nothing at first");
    k.aim(one, now); for (int i = 0; i < 20; ++i) k.beat(now += 14.0); CHECK(k.visible() && k.place() == one && !k.moving(), "around the first thing");
    k.aim(two, now); k.beat(now += 40.0); CHECK(k.place().getX() > one.getX() && k.place().getX() < two.getX() && k.place().getWidth() > two.getWidth(), "on the way they stretch " << k.place().toString());
    for (int i = 0; i < 20; ++i) k.beat(now += 14.0); CHECK(k.place() == two, "and arrive");
    k.aim({}, now); for (int i = 0; i < 20; ++i) k.beat(now += 14.0); CHECK(!k.visible() && !k.moving(), "gone");
    // a box that only knows whether a point belongs to it
    const juce::Rectangle<float> box(33.0f, 41.0f, 120.0f, 17.0f); const auto felt = PnordeSpots::boxAround({ 60.0f, 50.0f }, { 0, 0, 400, 400 }, [&](juce::Point<float> p) { return box.contains(p); });
    CHECK(std::abs(felt.getX() - box.getX()) <= 0.6f && std::abs(felt.getRight() - box.getRight()) <= 0.6f && std::abs(felt.getY() - box.getY()) <= 0.6f && std::abs(felt.getBottom() - box.getBottom()) <= 0.6f, "boxAround " << felt.toString());
}

// d, second part: the remembered pictures look like the gradients they replace
static void thePictures()
{
    PnordePictures::Shared pictures; const size_t before = pictures->remembered();
   #if JUCE_MAC
    constexpr int laserMay = 8;      // a Mac makes pictures bigger in its own way: 7 of 255 at most, nobody can see that
   #else
    constexpr int laserMay = 5;
   #endif
    const auto paint = [](const std::function<void(juce::Graphics&)>& f, juce::Colour ground) { juce::Image image(juce::Image::RGB, 220, 200, true); { juce::Graphics g(image); g.fillAll(ground); f(g); } return image; };
    for (const auto ground : { juce::Colour(0xff15181c), juce::Colour(0xfffbf3ec) }) for (const auto hue : { juce::Colour(0xffe0484f), juce::Colour(0xff40a0c0), juce::Colour(0xffe8c060) }) for (const float p : { 0.05f, 0.25f, 0.5f, 1.0f }) for (const float gain : { 0.3f, 1.0f }) for (const float dark : { 0.0f, 0.75f })
    {
        const juce::Rectangle<float> cell(83.3f, 80.6f, 52.0f, 41.0f);
        const auto now = paint([&](juce::Graphics& g) { PnordeLights::cellHalo(g, cell, hue, p, dark, gain); }, ground);
        const auto then = paint([&](juce::Graphics& g)
        {   // v0.23.1
            const auto lit = hue.withMultipliedSaturation(1.30f).interpolatedWith(juce::Colours::white, p * 0.30f); const float radius = juce::jmax(10.0f, cell.getWidth() * (0.95f + 0.46f * gain)); const auto centre = cell.getCentre();
            juce::ColourGradient halo(lit.withAlpha(juce::jlimit(0.0f, 0.80f, p * gain * (0.48f + dark * 0.32f))), centre.x, centre.y, lit.withAlpha(0.0f), centre.x + radius, centre.y, true); halo.addColour(0.33, lit.withAlpha(juce::jlimit(0.0f, 0.45f, p * gain * 0.20f)));
            g.setGradientFill(halo); g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);
        }, ground);
        const auto d = compare(now, then, 8); CHECK(d.pixels == 0, "halo " << p << " " << gain << " " << dark << ": " << d);
        for (const float phase : { 0.1f, 0.55f, 1.0f })
        {
            const auto a = paint([&](juce::Graphics& g) { PnordeStyle::laser(g, cell, phase, hue, p); }, ground);
            const auto b = paint([&](juce::Graphics& g)
            {
                const float x = cell.getX() + 1.0f + (cell.getWidth() - 2.0f) * phase, tail = juce::jmin(18.0f, x - cell.getX());
                if (p >= 0.02f && tail > 1.0f) { g.setGradientFill(juce::ColourGradient(hue.withAlpha(0.0f), x - tail, 0.0f, hue.withAlpha(0.34f * p), x, 0.0f, false)); g.fillRect(x - tail, cell.getY() + 1.0f, tail, cell.getHeight() - 2.0f); }
                if (p >= 0.02f) { g.setColour(hue.interpolatedWith(juce::Colours::white, 0.55f).withAlpha(0.92f * p)); g.fillRect(x - 0.75f, cell.getY() - 1.5f, 1.5f, cell.getHeight() + 3.0f); }
            }, ground);
            const auto e = compare(a, b, laserMay); CHECK(e.pixels == 0, "laser " << p << " " << phase << ": " << e);
        }
        const auto lane = [&](bool picture) { return paint([&](juce::Graphics& g)
        {
            const juce::Rectangle<float> area(10.4f, 20.7f, 190.0f, 107.3f); const auto top = ground.brighter(0.05f).withAlpha(0.66f), bottom = hue.withAlpha(0.56f);
            if (picture) g.setFillType(pictures->shade(area, top, bottom)); else g.setGradientFill(juce::ColourGradient(top, area.getX(), area.getY(), bottom, area.getX(), area.getBottom(), false));
            g.fillPath(PnordeStyle::chamfer(area, PnordeStyle::panelCut));
        }, juce::Colours::grey); };
        const auto s = compare(lane(true), lane(false), 3); CHECK(s.pixels == 0, "shade: " << s);
    }
    CHECK(pictures->remembered() > before && pictures->remembered() < 100, "few pictures are enough: " << pictures->remembered());
    for (int i = 0; i < 2000; ++i) pictures->light(juce::Colour(static_cast<juce::uint32>(0xff000000u + unsigned(i) * 77u)), 0.3f, 0.3f); CHECK(pictures->remembered() <= PnordePictures::most, "the list never grows without end");
}

// e: windows that open and close, pages that turn
static void theWindows(const juce::File& folder)
{
    forget(); Rig r; auto& e = *r.editor; Holder h(e); Clock c; e.moveOn();
    const bool always = PnordeGraphics::byProcessor();      // Mac, Linux: they stay
    CHECK(e.motion.on && (e.layers != nullptr) == always, "movement is on, no layers without need");
    { PnordeLayers::Old o; o.everything = false; o.add({ 0, 0, 10, 100 }); o.add({ 10, 0, 10, 100 }); CHECK(o.pieces.size() == 1 && o.pieces[0] == juce::Rectangle<int>(0, 0, 20, 100), "neighbours become one"); o.add({ 500, 0, 10, 100 }); CHECK(o.pieces.size() == 2, "far ones do not"); o.add({ 2, 2, 5, 5 }); CHECK(o.pieces.size() == 2, "already in it");
      juce::Random dice(5); juce::RectangleList<int> all; for (int i = 0; i < 300; ++i) { const juce::Rectangle<int> q(dice.nextInt(900), dice.nextInt(700), 1 + dice.nextInt(60), 1 + dice.nextInt(60)); o.add(q); all.add(q); } const auto got = o.take({ 0, 0, 1000, 800 }); bool whole = true; for (const auto& q : all) whole &= got.containsRectangle(q); CHECK(whole && o.pieces.empty() && o.take({ 0, 0, 1000, 800 }).isEmpty(), "nothing is forgotten"); }
    const auto lanes = r.all(); const auto empty = h.picture();
    e.showBandPanel(); auto* w = composition(e); CHECK(w != nullptr && e.windowGliding(), "it is there at once");
    CHECK(e.getComponentAt(w->tabs[1].getBounds().getCentre() + e.getLocalPoint(w, juce::Point<int>())) == &w->tabs[1], "and can be clicked while it glides");
    c.go(e, 14.0); CHECK(e.layers != nullptr && e.layers->opening(), "its picture glides"); c.go(e, 60.0); const auto middle = h.picture(); if (folder != juce::File()) save(middle, folder, "open_middle");
    CHECK(compare(middle, empty).pixels > 1000, "you can see it");
    c.go(e, 300.0); CHECK(!e.windowGliding() && !e.layers->anyGhost(), "landed");
    const auto landed = h.picture(); e.useLayers(false); const auto plain = h.picture(); const auto d = compare(landed, plain); CHECK(d.pixels == 0, "the same picture as without movement: " << d);
    if (folder != juce::File()) { save(landed, folder, "open_end"); save(plain, folder, "open_plain"); }
    // a page turns: the new page is there at once
    e.moveOn(); w->tabs[2].onClick(); CHECK(w->page == W::voicesPage, "changed at once");
    const auto turning = [&] { int n = 0; for (auto* child : w->getChildren()) if (dynamic_cast<PnordePageTurn*>(child) != nullptr) ++n; return n; };
    CHECK(turning() == 1, "the picture slides " << turning()); c.go(e, 50.0); if (folder != juce::File()) save(h.picture(), folder, "page_middle");
    w->setPage(W::learnPage); w->setPage(W::melodyPage); CHECK(turning() == 1 && w->page == W::melodyPage, "faster than the eye: only the last one slides");
    c.go(e, 300.0); CHECK(turning() == 0, "it takes itself away"); { const auto a = h.picture(); w->repaint(); const auto b = h.picture(); CHECK(compare(a, b).pixels == 0, "nothing is left of it"); }
    { auto* picture = &w->tabs[0]; juce::ignoreUnused(picture); w->setPage(W::chordsPage); e.dismissContainedPanel(); CHECK(e.popupOverlay == nullptr, "closed in the middle of a page"); }
    CHECK(e.layers != nullptr && e.layers->anyGhost(), "a picture of it glides out"); c.go(e, 60.0); if (folder != juce::File()) save(h.picture(), folder, "close_middle"); c.go(e, 200.0); CHECK(!e.layers->anyGhost(), "gone");
    const auto after = compare(h.picture(), empty); CHECK(after.pixels == 0, "the main page as before: " << after);
    c.go(e, 2500.0, 100.0); CHECK((e.layers != nullptr) == always, "and the layers are put away"); e.useLayers(true); CHECK(e.layers != nullptr, "layers again"); e.setCachedComponentImage(nullptr); CHECK(e.layers == nullptr, "taken away by somebody else: the window knows"); e.repaint(); c.go(e, 30.0); const auto direct = compare(h.picture(), empty); CHECK(direct.pixels == 0, "drawn directly: " << direct);
    CHECK(r.all() == lanes, "no lane was touched");
    // one window after the other, faster than they can glide
    for (int i = 0; i < 4; ++i) { e.showBandPanel(); c.go(e, 20.0); e.showRhythmPanel(0); c.go(e, 20.0); e.showHelpPanel(); c.go(e, 20.0); } e.dismissContainedPanel(); e.showBandPanel(); c.go(e, 20.0);
    CHECK(e.popupOverlay != nullptr, "the last one is open"); c.go(e, 400.0); CHECK(!e.windowGliding() && e.popupOverlay->getAlpha() == 1.0f, "and can be seen");
    // CALM in the middle of a movement
    e.dismissContainedPanel(); e.showBandPanel(); c.go(e, 30.0); PnordeAccess::Wishes calm; calm.calm = true; e.setAccess(calm); e.moveOn();
    CHECK(!e.windowGliding() && !e.motion.on && (e.layers == nullptr || !e.layers->anyGhost()), "CALM: there at once");
    e.dismissContainedPanel(); e.showBandPanel(); CHECK(!e.windowGliding(), "and stays so"); composition(e)->setPage(W::learnPage); CHECK(e.popupOverlay != nullptr && composition(e)->page == W::learnPage, "pages, too");
    e.dismissContainedPanel(); PnordeAccess::set({});
    // the switch ANIMATIONS of the song
    r.p.parameters.getParameter("pn_animations")->setValueNotifyingHost(0.0f); e.showBandPanel(); CHECK(!e.windowGliding(), "ANIMATIONS off"); e.dismissContainedPanel();
    r.p.parameters.getParameter("pn_animations")->setValueNotifyingHost(1.0f); e.moveOn(); e.showBandPanel(); CHECK(e.windowGliding(), "on again"); c.go(e, 400.0);
    // the screen stops calling (window hidden): the timer brings everything to its end
    e.dismissContainedPanel(); e.showBandPanel(); c.go(e, 20.0); CHECK(e.windowGliding(), "gliding"); PnordeMotion::testClock() = -1.0; e.timerCallback(); CHECK(!e.windowGliding(), "never stays invisible"); PnordeMotion::testClock() = 9000.0;
    e.dismissContainedPanel();
    // another theme fades in
    e.moveOn(); e.themeSelect.setSelectedId(6, juce::sendNotificationSync); CHECK(e.themeIndex == 5 && e.layers != nullptr && e.layers->anyGhost(), "the old colours fade"); c.go(e, 90.0); if (folder != juce::File()) save(h.picture(), folder, "theme_middle"); c.go(e, 400.0);
    { const auto a = h.picture(); e.useLayers(false); const auto b = h.picture(); const auto diff = compare(a, b); CHECK(diff.pixels == 0, "then only the new ones: " << diff); }
    // the arrows of a lane
    r.p.setLaneLength(1, 64); e.animationTick(); CHECK(e.slides[1].x == 0.0f, "nothing slides"); const auto still = e.cell(1, 3); e.lane[1].page = 1; e.animationTick(); CHECK(e.slides[1].x > 5.0f && e.cell(1, 3).getX() > still.getX(), "the next steps come from the right"); for (int i = 0; i < 40; ++i) e.animationTick(); CHECK(e.slides[1].x == 0.0f && e.cell(1, 3) == still, "and stand still");
}

// f: the page in layers looks the same as the page drawn directly. There are three ways to make the layers:
struct Way { const char* name; bool processor, quick; };
const Way ways[]
{
    { "as this computer does it", false, true },
    { "by the processor, painted by JUCE", true, false },
    { "by the processor, painted by PnordeQuickPainter.h", true, true },
};
static void theLayers(const juce::File& folder, const Way& way)
{
    std::cout << "  " << way.name << "\n";
    const juce::ScopedValueSetter<bool> painter(PnordeLayers::quickPainter(), way.quick);
    int looks = 0;
    for (const int theme : { 0, 3, 5 }) for (const int bleed : { 0, 30 }) for (const bool lights : { false, true })
    {
        forget(); Rig r(theme); auto& e = *r.editor; Holder h(e); Clock c; const auto picture = [&] { return h.picture(way.processor); }; auto& p = r.p;
        p.setChordLaneShown(true); p.addOptionalLane(int(PnordeLane::Type::ccMacro)); p.setExperimentalLightsEnabled(lights); p.setDarknessPercent(lights ? 45 : 0);
        p.setPsychedelicEnabled(true); p.setPsychedelicIntensity(30); p.setVibesBleed(bleed); e.syncFromProcessor(); e.resized();
        play(r, 60); for (int i = 0; i < 8; ++i) { PnordeMotion::testClock() += 14.0; play(r, 3, 1.2 + i * 0.06); e.moveOn(); e.animationTick(); }
        CHECK(e.layers != nullptr, "HPPD plays: the page is in layers"); CHECK(e.vibes.hasFrame(), "there is a picture");
        const auto same = [&](const char* what)
        {
            const auto in = picture(); const bool ownEdges = way.quick && PnordeGraphics::byProcessor();
            e.useLayers(false); const auto direct = h.picture(way.processor || PnordeGraphics::byProcessor()); e.useLayers(true); ++looks;
            // The quick painter works out its edges more exactly than JUCE, so a few points at a corner are different (test_beta2_graphics.cpp looks at those).
            const int faint = ownEdges ? 40 : 8, strongest = ownEdges ? 64 : 20; const auto d = compare(in, direct, faint);
            // The graphics card smooths a slanted edge a little differently when it draws only a part: a few faint points are no fault.
            CHECK(d.pixels >= 0 && d.pixels <= 40 && d.most <= strongest, what << " theme " << theme << " bleed " << bleed << " lights " << int(lights) << ": " << d);
            if (folder != juce::File() && (d.pixels > 40 || d.most > strongest || (theme != 3 && lights && bleed == 30 && what[0] == 't'))) { save(in, folder, juce::String(what).replaceCharacter(' ', '_') + "_" + juce::String(theme) + juce::String(bleed) + (lights ? "L" : "") + "_layers"); save(direct, folder, juce::String(what).replaceCharacter(' ', '_') + "_" + juce::String(theme) + juce::String(bleed) + (lights ? "L" : "") + "_direct"); }
        };
        same("the page");
        // a new HPPD picture: the lanes are not drawn again
        picture(); const int before = e.layers->timesDrawn(); for (int i = 0; i < 5; ++i) { e.vibes.update(e.getWidth(), e.getHeight(), p); e.layers->quietly([&] { e.repaint(); }); picture(); }
        CHECK(e.layers->timesDrawn() == before, "HPPD moves behind lanes that are kept: " << e.layers->timesDrawn() - before);
        // a light runs on: the background stays, and the lanes are drawn less often than their lights
        { const int ground = e.layers->timesDrawn(PnordeLayers::back), light = e.layers->timesDrawn(PnordeLayers::light), names = e.layers->timesDrawn(PnordeLayers::top); for (int i = 0; i < 12; ++i) { PnordeMotion::testClock() += 14.0; play(r, 1, 1.7 + i * 0.02); e.animationTick(); picture(); }
          CHECK(e.layers->timesDrawn(PnordeLayers::back) == ground, "the background is never drawn again"); CHECK(!lights || e.layers->timesDrawn(PnordeLayers::light) > light, "the lights are"); std::cout << "  lights " << e.layers->timesDrawn(PnordeLayers::light) - light << " names " << e.layers->timesDrawn(PnordeLayers::top) - names << " of 12\n"; }
        same("a light on its way");
        // parts that change are drawn again, and only they
        for (int i = 0; i < 6; ++i) { PnordeMotion::testClock() += 14.0; play(r, 4, 2.0 + i * 0.08); e.animationTick(); picture(); } same("playing on");
        p.setLaneValue(2, 3, 77); p.setStepEnabled(4, !p.getStepEnabled(4)); e.repaint(); same("a value"); e.targetScrollY = 60.0f; for (int i = 0; i < 30; ++i) { e.animationTick(); picture(); } same("scrolled");
        e.showBandPanel(); c.go(e, 500.0); same("with a window"); e.dismissContainedPanel(); c.go(e, 500.0); same("closed again");
    }
    std::cout << looks << " pictures compared\n";
}

// g: what gets the brackets
static void theBrackets(const juce::File& folder)
{
    forget(); Rig r(5); auto& e = *r.editor; Holder h(e); Clock c; r.p.setChordLaneShown(true); e.syncFromProcessor(); e.resized(); e.moveOn();
    const auto aim = [&](juce::Point<float> at) { e.testMouse = at.toInt(); c.go(e, 400.0); return e.cursor.visible() ? e.cursor.place() : juce::Rectangle<float>(); };
    CHECK(aim(e.cell(0, 2).getCentre()) == e.cell(0, 2), "a cell"); if (folder != juce::File()) save(h.picture(), folder, "brackets_cell");
    e.testMouse = e.randomiseButton.getBounds().getCentre(); c.go(e, 50.0); if (folder != juce::File()) save(h.picture(), folder, "brackets_way"); CHECK(aim(e.randomiseButton.getBounds().getCentre().toFloat()) == e.randomiseButton.getBounds().toFloat(), "a button"); if (folder != juce::File()) save(h.picture(), folder, "brackets_button");
    CHECK(aim(e.themeSelect.getBounds().getCentre().toFloat()) == e.themeSelect.getBounds().toFloat(), "a list"); CHECK(aim({ 1300.0f, h.getHeight() * 0.95f }).isEmpty() && e.chordCell(1).getY() > h.getHeight() * 0.918f, "nothing in an empty part of the footer, the chords are below it");
    e.targetScrollY = e.scrollY = e.maxScroll(); e.scrollContent.setTopLeftPosition(0, -juce::roundToInt(e.scrollY)); e.resized(); CHECK(aim(e.chordCell(1).getCentre()) == e.chordCell(1), "a chord"); e.targetScrollY = e.scrollY = 0.0f; e.scrollContent.setTopLeftPosition(0, 0); e.resized();
    CHECK(aim({ 300.0f, 3.0f }).isEmpty(), "nothing: they fade");
    e.showBandPanel(); c.go(e, 400.0); auto& w = *composition(e); const auto inWindow = [&](juce::Rectangle<float> r_) { return e.getLocalArea(&w, r_.getSmallestIntegerContainer()).toFloat(); };
    const auto chord = w.pieces(w.stripShape(), 0).front(); CHECK(aim(inWindow(chord).getCentre()) == inWindow(chord), "a chord of COMPOSITION"); CHECK(aim(e.getLocalArea(&w, w.tabs[3].getBounds()).toFloat().getCentre()) == e.getLocalArea(&w, w.tabs[3].getBounds()).toFloat(), "a tab"); if (folder != juce::File()) save(h.picture(), folder, "brackets_window");
    CHECK(aim(e.cell(0, 0).getCentre().withY(2.0f)).isEmpty(), "the page behind an open window is asleep");
    // every page: wherever the mouse is, the box contains the mouse
    for (int page = 0; page < W::pageCount; ++page) { w.setPage(page); c.go(e, 400.0); int found = 0; for (int y = 110; y < 640; y += 11) for (int x = 20; x < 900; x += 17) { const auto p = juce::Point<int>(x, y).toFloat(); const auto box = w.spotUnder(p); if (box.isEmpty()) continue; ++found; CHECK(box.expanded(1.0f).contains(p) && box.getWidth() < 900.0f, "page " << page << " at " << x << "," << y << " " << box.toString()); } CHECK(found > 20, "page " << page << " has things: " << found); }
    e.dismissContainedPanel(); e.showRhythmPanel(0); c.go(e, 400.0); auto& v = *dynamic_cast<PnordeRhythmPanel*>(e.popupOverlay->getContent());
    for (int tab : { 0, 1 }) { v.setTab(tab); c.go(e, 400.0); CHECK(v.tab == tab, "tab"); int found = 0; for (int y = 100; y < v.getHeight() - 10; y += 9) for (int x = 20; x < v.getWidth() - 20; x += 15) { const auto p = juce::Point<int>(x, y).toFloat(); const auto box = v.spotUnder(p); if (box.isEmpty()) continue; ++found; CHECK(box.expanded(1.5f).contains(p), "RHYTHM " << tab << " at " << x << "," << y << " " << box.toString()); } CHECK(found > 10, "RHYTHM " << tab << " " << found); }
    e.dismissContainedPanel();
}

// h: the screen sets the pace, but one second stays one second
static void thePace()
{
    forget(); Rig r; auto& e = *r.editor; Clock c;
    // the same light, faded by 30 pictures a second and by 74
    const auto after = [&](double hz) { e.lastScreenBeat = juce::Time::getMillisecondCounterHiRes(); e.screenMs = 1000.0 / hz; e.copyFlashIntensity = 1.0f; e.pace.at = 2; const int ticks = int(hz * 0.2); for (int i = 0; i < ticks; ++i) { e.lastScreenBeat = juce::Time::getMillisecondCounterHiRes(); e.pace.at = 2; e.animationTick(); } return e.copyFlashIntensity; };
    e.lastScreenBeat = -1.0e9; e.copyFlashIntensity = 1.0f; for (int i = 0; i < 5; ++i) e.animationTick(); const float slow = e.copyFlashIntensity; const float fast = after(74.0);
    CHECK(e.animationTimerHz >= 70 && e.beatsPerTick == 1, "every picture of the screen: " << e.animationTimerHz); CHECK(std::abs(slow - fast) < 0.06f, "the same speed: " << slow << " " << fast);
    e.pace.at = 0; e.lastScreenBeat = juce::Time::getMillisecondCounterHiRes(); CHECK(e.lanePace(24, true) == 30 && e.lanePace(24, false) == 24, "less when it gets tight"); e.lastScreenBeat = -1.0e9; CHECK(e.lanePace(24, true) == 24, "the timer goes on as before");
}

static void pictures(const juce::File& folder)
{
    theWindows(folder); theLayers(folder, ways[0]); theBrackets(folder); forget();
    for (int theme : { 0, 5, 3 }) { Rig r(theme); r.p.setChordLaneShown(true); r.editor->syncFromProcessor(); r.editor->resized(); save(r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f), folder, "main_" + juce::String(theme)); PnordeSecrets::setHppd(true); r.editor->placeHppdButton(); save(r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f), folder, "main_hppd_" + juce::String(theme)); PnordeSecrets::setHppd(false); r.editor->placeHppdButton();
        r.editor->showPerformanceSettingsPanel(); save(r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f), folder, "settings_" + juce::String(theme)); if (auto* view = dynamic_cast<PnordeSettingsViewport*>(r.editor->popupOverlay->getContent())) { view->viewport.setViewPosition(0, 420); save(r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f), folder, "settings2_" + juce::String(theme)); }
        r.editor->openPreferencesPanel(); save(r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f), folder, "preferences_" + juce::String(theme)); r.editor->switchHppdMode(true); save(r.editor->createComponentSnapshot(r.editor->getLocalBounds(), true, 1.0f), folder, "ask_" + juce::String(theme)); }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    std::cout << std::unitbuf; juce::String only; juce::File folder;
    PnordeLayers::quickPainter() = false;                         // layers are compared with JUCE's drawing here, point by point. Group f and test_beta2_graphics.cpp look at the edges it makes
    if (argc > 2 && juce::String(argv[1]) == "--pictures") { pictures(juce::File(juce::String::fromUTF8(argv[2]))); return 0; }
    for (int i = 1; i + 1 < argc; ++i) { if (juce::String(argv[i]) == "--only") only = argv[++i]; else if (juce::String(argv[i]) == "--processor") Holder::always = PnordeGraphics::byProcessor() = juce::String(argv[++i]) == "yes"; else if (juce::String(argv[i]) == "--wrong") folder = juce::File(juce::String::fromUTF8(argv[++i])); }
    const auto wanted = [&](const char* group) { return only.isEmpty() || only == group; };
    if (wanted("a")) theThemes();
    if (wanted("b")) theLearnEntry();
    if (wanted("c")) theSecret();
    if (wanted("d")) { theMovement(); thePictures(); }
    if (wanted("e")) theWindows({});
    if (wanted("f")) for (const auto& way : ways) theLayers(folder, way);
    if (wanted("g")) theBrackets({});
    if (wanted("h")) thePace();
    if (failures == 0) std::cout << "PASS: v0.24.0\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
