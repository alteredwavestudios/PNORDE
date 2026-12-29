// ============================================================================
// PnordeAccess.h - v0.23.1 ACCESSIBILITY: five wishes about how PNORDE looks
// ============================================================================
// WHAT IT DOES
//   Keeps five switches, and the colours that belong to them:
//     letters      every line, space and note of the sheet music has the colour of its letter. Keys and strings, too.
//     safeColours  the colours of a theme are swapped for eight that stay apart for every kind of colour vision
//     contrast     letters and lines stand out more from what is behind them
//     bigText      every text grows as far as its place allows. Nothing is cut off for it.
//     calm         nothing flashes, pulses or moves by itself. You still see which step plays.
// WHO USES IT
//   PnordeAccessPanel.inl   the window with the switches (gear > Accessibility)
//   PluginEditor.cpp        ThemeShelf (colours of a theme), animationsOn(), glowOn(), applyAccess()
//   PnordeSheetMusic.h      coloured lines, spaces, notes and their letters
//   PnordeFonts.cpp         bigger text
//   PnordeStyle.h           readableOn(): how strong a contrast has to be. PnordeLights: calm
// HOW IT WORKS
//   The switches belong to you, not to a song: they are kept in the preferences of this computer, and every PNORDE
//   of the program shares them. revision() goes up with every change, so each open window sees that it has to redraw.
//   The colours were searched by a small program: it simulates red, green and blue blindness and keeps the set whose
//   two most similar colours are still as far apart as possible.
// HOW TO CHANGE IT
//   Another colour: letterColours or safe. Run the test "PnordeV2310SmallTests --only f" afterwards; it measures them.
//   One more switch: a bool in Wishes, its name in keys, a card in PnordeAccessPanel.inl.
// BE CAREFUL
//   Everything off = exactly the PNORDE from before. Message thread only. Never put these into a song.
// ============================================================================
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <array>

namespace PnordeAccess
{
struct Wishes
{
    bool letters = false, safeColours = false, contrast = false, bigText = false, calm = false;
    bool operator==(const Wishes& o) const noexcept
    { return letters == o.letters && safeColours == o.safeColours && contrast == o.contrast && bigText == o.bigText && calm == o.calm; }
    bool operator!=(const Wishes& o) const noexcept { return !(*this == o); }
};
// The names in the preferences, in the order of the window.
struct Key { const char* name; bool Wishes::* wish; };
inline constexpr std::array<Key, 5> keys { { { "accessLetters", &Wishes::letters }, { "accessSafeColours", &Wishes::safeColours }, { "accessContrast", &Wishes::contrast },
                                             { "accessBigText", &Wishes::bigText }, { "accessCalm", &Wishes::calm } } };

inline Wishes& stored() noexcept { static Wishes w; return w; }
inline int& revision() noexcept { static int count = 1; return count; }
inline const Wishes& now() noexcept { return stored(); }
inline void set(const Wishes& w) noexcept { if (stored() != w) { stored() = w; ++revision(); } }

// ---- a colour for every letter: C D E F G A B -------------------------------------------------------
// Neighbours on the staff (E and G, E and F ...) are far apart in the row of hues. step: C4 = 35, D4 = 36 ... or 0 = C.
inline juce::Colour letterColour(int step, bool darkPaper) noexcept
{
    static constexpr std::uint32_t onDark[7]  { 0xffEB8182, 0xffDEFFBF, 0xff5470F2, 0xffD23384, 0xffEDC812, 0xff80DBEB, 0xffA495F0 };
    static constexpr std::uint32_t onLight[7] { 0xff72101F, 0xff6E8B50, 0xff242BB6, 0xffD44DBD, 0xff755914, 0xff007974, 0xff52226F };
    const auto i = static_cast<size_t>(((step % 7) + 7) % 7);
    return juce::Colour(darkPaper ? onDark[i] : onLight[i]);
}
// The colour of a written name: "F#" is an F.
inline juce::Colour nameColour(const juce::String& name, bool darkPaper) noexcept
{
    static constexpr int stepOf[7] { 5, 6, 0, 1, 2, 3, 4 };              // A B C D E F G
    const auto first = name.isEmpty() ? juce::juce_wchar('C') : name[0];
    return letterColour(first >= 'A' && first <= 'G' ? stepOf[first - 'A'] : 0, darkPaper);
}

// ---- eight theme colours that stay apart: coral, blue, sage, lavender, amber, teal, pink, cyan --------
inline juce::Colour safe(int which, bool darkPaper) noexcept
{
    static constexpr std::uint32_t onDark[8]  { 0xffC2460D, 0xff2778FA, 0xffD4F729, 0xff886499, 0xffD1BF53, 0xff53F2F2, 0xffE8809A, 0xff4EBDF7 };
    static constexpr std::uint32_t onLight[8] { 0xff642629, 0xff243480, 0xff778B20, 0xffA13FC6, 0xff6A5E16, 0xff2C8671, 0xffC85EB4, 0xff09597D };
    return juce::Colour((darkPaper ? onDark : onLight)[static_cast<size_t>(which & 7)]);
}
}
