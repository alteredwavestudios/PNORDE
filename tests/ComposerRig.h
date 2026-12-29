// ComposerRig.h - test helper (v0.13.0, before that inside test_v1200_window.cpp): the COMPOSITION
// window in the real editor, with names for the places a test wants to click.
#pragma once
#include "WindowRig.h"
#ifdef PNORDE_TEST_LOOKS_INSIDE      // the test wants to see the windows themselves, not only their buttons
 #undef small                         // <windows.h> takes these names for itself
 #undef near
 #undef far
 #define private public
 #include "../Source/PluginEditor.cpp"
 #undef private
#endif
#include "../Source/PnordeMidiExport.h"
#include "../Source/PnordeVoiceLeading.h"

using Progression = PnordeProgression::Progression;
struct Composer
{
    Rig r;
    explicit Composer(const juce::String& memory = {}, int theme = 0) : r(theme)
    {
        if (memory.isNotEmpty()) r.p.setCompositionMemory(memory);
        r.editor->showBandPanel(); pump(20);
        r.press("BASIC", "APPLY", true);                 // most tests click in the table (v0.13.0: CHORDS opens with MY KEY)
#ifdef PNORDE_TEST_LOOKS_INSIDE                          // v0.15.0: and use every tool
        panel().setMoreTools(-1);
#else
        for (const char* tab : { "3  STRUM", "2  VOICES", "4  MELODY", "1  CHORDS" }) { r.press(tab, "APPLY"); moreTools(); }
#endif
    }
    // Opens MORE TOOLS on this page, or closes it.
    void moreTools(bool open = true)
    {
        for (auto* child : window()->getChildren())
            if (auto* b = dynamic_cast<juce::TextButton*>(child); b != nullptr && b->isVisible() && (b->getButtonText().contains(open ? "MORE TOOLS" : "FEWER TOOLS") || b->getButtonText() == (open ? "ADVANCED" : "LESS"))) { b->onClick(); pump(5); return; }
    }
    juce::String value(const juce::String& key) const
    {
        for (const auto& line : juce::StringArray::fromLines(r.p.getCompositionMemory())) if (line.startsWith(key + "=")) return line.substring(key.length() + 1);
        return {};
    }
    Progression chords() const { return Progression::decode(value("blocks").toStdString()); }
    std::string names() const { return chords().names(4); }
    void press(const char* text) { r.press(text, "APPLY"); }
    void click(juce::Point<float> at, bool right = false) { r.click(at.x, at.y, right, "APPLY"); }
    void drag(juce::Point<float> a, juce::Point<float> b) { r.drag(a, b, "APPLY"); }
    // The mouse rests here, no button pressed.
    void hover(juce::Point<float> at) const
    {
        auto* w = window(); const auto now = juce::Time::getCurrentTime();
        w->mouseMove(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(), 0.0f, juce::MouseInputSource::defaultOrientation,
                                      juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, w, w, now, at, now, 0, false));
    }
    // the table: kind (row of the BASIC page) and steps above the key
    static juce::Point<float> cell(int kind, int up) { return { 90.0f + 39.0f * float(up) + 18.0f, 254.0f + 358.0f / 11.0f * float(kind) + 14.0f }; }
    juce::Rectangle<float> block(int i) const
    {
        const auto p = chords();
        const int bars = (p.beats() + 3) / 4, shown = std::max(4, bars + (bars < 8 ? 1 : 0));
        const float beat = 866.0f / float(shown * 4);
        return { 28.0f + beat * float(p.startOf(i)), 125.0f, beat * float(p.blocks[size_t(i)].beats), 73.0f };
    }
    juce::Component* window() const { return r.panelWith("APPLY"); }
#ifdef PNORDE_TEST_LOOKS_INSIDE
    PnordeComposerPanel& panel() const { return *dynamic_cast<PnordeComposerPanel*>(window()); }
#endif
    template <typename Kind> Kind* control(const juce::String& start) const
    {
        for (auto* child : window()->getChildren()) if (auto* k = dynamic_cast<Kind*>(child); k != nullptr && k->getTooltip().startsWith(start)) return k;
        CHECK(false, "no control: " << start);
        return nullptr;
    }
    // a dot of the VOICES page (keyboard players; the blocks must hold their own notes)
    juce::Point<float> dot(int column, int voice) const
    {
        const auto p = chords();
        int low = 127, high = 0;
        for (const auto& b : p.blocks) { low = std::min(low, b.notes[0]); high = std::max(high, b.notes[size_t(b.count - 1)]); }
        low -= 2; high += 2;
        while (high - low < 24) { ++high; if (high - low < 24) --low; }
        const float w = (632.0f - 26.0f) / float(std::max(2, p.size() + 1)), h = (268.0f - 26.0f) / float(high - low + 1);
        const auto& b = p.blocks[size_t(column % p.size())];
        return { 262.0f + 26.0f + w * (float(column) + 0.5f), 230.0f + 268.0f - 4.0f - h * (float(b.notes[size_t(voice)] - low) + 0.5f) };
    }
};
static const char* pianoPop = "v=1\ngenre=11\nperformer=10\nkey=1\nscale=3\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,";
