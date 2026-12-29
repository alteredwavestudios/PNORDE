// ============================================================================
// PnordeUserPreferences.h - the settings of this computer
// ============================================================================
// WHAT IT DOES
//   Opens the file PNORDE.settings: theme, size of the window, shortcuts, favourites. What belongs to a song is saved in the song, not here.
//     Windows: %APPDATA%/Altered Wave Studios/PNORDE     Mac: ~/Library/Application Support/Altered Wave Studios/PNORDE
//     Linux: ~/.config/Altered Wave Studios/PNORDE
// WHO USES IT
//   PluginEditor.cpp. The program without a DAW has one more file beside it (PnordeStandaloneApp.cpp).
// HOW TO CHANGE IT
//   A new setting: read it with the value everybody should start with, and save it with saveUserPreference().
// BE CAREFUL
//   Never rename a setting: everybody would lose it. Never write beside the plug-in: that folder belongs to the whole computer.
//   Tests must set settingsFileForTests first.
// ============================================================================
#pragma once
#include <JuceHeader.h>
#include <array>

namespace PnordeUserPreferences
{
    constexpr int shortcutCount = 10; // narrower, wider, Quick Programs 1..8
    inline juce::String actionName(int action)
    {
        if (action == 0) return "Fewer visible steps";
        if (action == 1) return "More visible steps";
        return "Quick Program " + juce::String(action - 1) +
               (action > 5 ? " (reserved for future expansion)" : "");
    }
    inline juce::KeyPress defaultKey(int action)
    {
        if (action == 0) return juce::KeyPress(juce::KeyPress::leftKey);
        if (action == 1) return juce::KeyPress(juce::KeyPress::rightKey);
        return juce::KeyPress('1' + action - 2);
    }
    inline juce::String keyProperty(int action)
    { return "shortcut." + juce::String(action); }
    inline juce::KeyPress readKey(const juce::PropertiesFile& file, int action)
    {
        const auto stored = file.getValue(keyProperty(action));
        if (stored.isEmpty()) return defaultKey(action);
        const auto parsed = juce::KeyPress::createFromDescription(stored);
        return parsed.isValid() ? parsed : defaultKey(action);
    }
    inline bool sameShortcut(const juce::KeyPress& a, const juce::KeyPress& b)
    {
        return a.getKeyCode() == b.getKeyCode() &&
               a.getModifiers().getRawFlags() == b.getModifiers().getRawFlags();
    }
    // These keys belong to the computer or to the DAW: PNORDE never takes them.
    inline bool reservedShortcut(const juce::KeyPress& key)
    {
        const auto code = key.getKeyCode();
        if (code == 0 || code == juce::KeyPress::escapeKey ||
            code == juce::KeyPress::returnKey || code == juce::KeyPress::tabKey ||
            code == juce::KeyPress::spaceKey) return true;
        // OS/task switching and standard file/edit shortcuts are not repurposed.
        const auto mods = key.getModifiers();
        if (mods.isCommandDown())
        {
            const auto letter = juce::CharacterFunctions::toLowerCase((juce_wchar) code);
            // Protect standard editing, application/window, and host-project keys.
            if (juce::String("asxcvzqwtpnofrb").containsChar(letter)) return true;
        }
        // Common Linux workspace and OS window commands remain reserved.
        if (mods.isCtrlDown() && mods.isAltDown() &&
            (code == juce::KeyPress::leftKey ||
             code == juce::KeyPress::rightKey ||
             code == juce::KeyPress::upKey ||
             code == juce::KeyPress::downKey)) return true;
#if JUCE_MAC
        // Control + arrows belong to Mission Control / Spaces on macOS.
        if (mods.isCtrlDown() && !mods.isCommandDown() &&
            (code == juce::KeyPress::leftKey ||
             code == juce::KeyPress::rightKey ||
             code == juce::KeyPress::upKey ||
             code == juce::KeyPress::downKey)) return true;
#endif
        // Alt-F4 closes windows on Windows; Option-Tab may be intercepted.
        if (mods.isAltDown() && (code == juce::KeyPress::F4Key ||
                                 code == juce::KeyPress::tabKey)) return true;
        return false;
    }
}
