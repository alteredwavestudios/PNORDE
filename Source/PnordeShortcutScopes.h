// ============================================================================
// PnordeShortcutScopes.h - may a keyboard shortcut work right now?
// ============================================================================
// WHAT IT DOES
//   Shortcuts work whenever the main window has the keyboard. Not while you type into a box, and not while a shortcut is being recorded.
// WHO USES IT
//   keyPressed() in PluginEditor.cpp.
// ============================================================================
#pragma once
namespace PnordeShortcutScopes
{
    enum class Scope { outsideEditor, editor, textEntryOrPopup };

    constexpr bool permits(Scope scope, int action, bool programKeysEnabled) noexcept
    {
        // Action indices: 0/1 visible columns, 2..5 Quick Programs 1..4.
        // Indices 6..9 are configurable but reserved for the future 8-bank UI.
        if (scope != Scope::editor || action < 0 || action >= 10)
            return false;
        if (action < 2) return true;
        return programKeysEnabled && action < 6;
    }
}
