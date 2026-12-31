#pragma once

#include <memory>

namespace rex::ui {
class IDialog;
class IUISystem;
}  // namespace rex::ui

namespace dtr {

/**
 * Creates the in-game graphics options overlay (hotkey: ui.bind.graphics, F10 by default).
 * The dialog edits the SDK settings through the settings registry, so every value it writes is
 * the same value the TOML config file and the command line use.
 */
std::unique_ptr<rex::ui::IDialog> CreateGraphicsOverlay(rex::ui::IUISystem& ui);

}  // namespace dtr
