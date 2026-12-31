#pragma once

#include <memory>

namespace rex::ui {
class IDialog;
class IUISystem;
}  // namespace rex::ui

namespace dtr {

/**
 * Hotkey-only overlay for F11 (ui.bind.fullscreen): toggles ui.fullscreen at runtime and stays
 * hidden, so F11 switches between windowed and fullscreen without opening a window.
 */
std::unique_ptr<rex::ui::IDialog> CreateFullscreenHotkeyDialog(rex::ui::IUISystem& ui);

/**
 * Hides the mouse pointer over the game window while no overlay, dialog or prompt needs it
 * (F10 and UI prompts keep the pointer visible). Returns false when the window is not Win32.
 */
bool InstallGameWindowCursorHook(rex::ui::IUISystem& ui);

/** Restores the original window procedure and releases the cursor hook. Safe to call twice. */
void UninstallGameWindowCursorHook();

}  // namespace dtr
