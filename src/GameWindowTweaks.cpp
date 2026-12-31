#include "GameWindowTweaks.h"

#include <utility>

#include <imgui.h>

#include <rex/logging/log_category.h>
#include <rex/setting.h>
#include <rex/ui/ui_system.h>

#ifdef _WIN32
#include <windows.h>
#endif

namespace dtr {
namespace {

#ifdef _WIN32
constexpr UINT_PTR kCursorTimerId = 0x44545243;  // 'DTRC'
constexpr UINT kCursorTimerMs = 100;

HWND g_window = nullptr;
WNDPROC g_original_wndproc = nullptr;
rex::ui::IUISystem* g_ui = nullptr;

bool UiNeedsCursor(const rex::ui::IUISystem* ui) {
  if (!ui) {
    return true;
  }
  return ui->IsAnyOverlayVisible() || ui->HasDialogs() || ui->IsExclusiveInputActive();
}

bool GameWindowIsActive(HWND hwnd) {
  if (GetForegroundWindow() == hwnd) {
    return true;
  }
  return g_ui != nullptr && g_ui->IsFocused();
}

bool CursorInClientArea(HWND hwnd) {
  POINT point;
  if (!GetCursorPos(&point) || !ScreenToClient(hwnd, &point)) {
    return false;
  }
  RECT client;
  if (!GetClientRect(hwnd, &client)) {
    return false;
  }
  return PtInRect(&client, point) != FALSE;
}

void HideGameCursorNow() {
  if (!g_window || !g_ui) {
    return;
  }
  if (UiNeedsCursor(g_ui) || !GameWindowIsActive(g_window) || !CursorInClientArea(g_window)) {
    return;
  }
  SetCursor(nullptr);
}

LRESULT CALLBACK GameWindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
  const WNDPROC original = g_original_wndproc;
  if (!original) {
    return DefWindowProcW(hwnd, msg, wparam, lparam);
  }

  if (msg == WM_NCDESTROY) {
    const LRESULT result = CallWindowProcW(original, hwnd, msg, wparam, lparam);
    if (g_window == hwnd) {
      g_window = nullptr;
      g_original_wndproc = nullptr;
      g_ui = nullptr;
    }
    return result;
  }

  if (hwnd == g_window) {
    switch (msg) {
      case WM_SETCURSOR:
        if (LOWORD(lparam) == HTCLIENT && g_ui && !UiNeedsCursor(g_ui) &&
            GameWindowIsActive(hwnd)) {
          // The game screen has no pointer; F10 and dialogs fall through to SDL/ImGui.
          SetCursor(nullptr);
          return TRUE;
        }
        break;
      case WM_MOUSEMOVE:
        HideGameCursorNow();
        break;
      case WM_TIMER:
        if (wparam == kCursorTimerId) {
          HideGameCursorNow();
          return 0;
        }
        break;
      case WM_ACTIVATE:
        if (LOWORD(wparam) != WA_INACTIVE) {
          const LRESULT result = CallWindowProcW(original, hwnd, msg, wparam, lparam);
          HideGameCursorNow();
          return result;
        }
        break;
      case WM_SETFOCUS: {
        const LRESULT result = CallWindowProcW(original, hwnd, msg, wparam, lparam);
        HideGameCursorNow();
        return result;
      }
      default:
        break;
    }
  }
  return CallWindowProcW(original, hwnd, msg, wparam, lparam);
}
#endif  // _WIN32

void HideCursorIfGameActive() {
#ifdef _WIN32
  HideGameCursorNow();
#endif
}

class FullscreenHotkeyDialog final : public rex::ui::DialogBase {
 public:
  explicit FullscreenHotkeyDialog(rex::ui::IUISystem& ui) : ui_(ui) {}

  // The dialog never draws a window; it only exists so the SDK registers ui.bind.fullscreen.
  bool Draw(ImGuiIO&) override { return true; }
  bool NeedsContinuousPaint() const override { return false; }

  bool OnToggle() override {
    auto& fullscreen = ui_.GetSettings().fullscreen;
    const bool enable = !fullscreen.Get();
    auto result = fullscreen.Set(rex::SettingLayer::kRuntime, enable);
    if (!result) {
      REXLOG_WARN("F11: failed to toggle ui.fullscreen: {}", result.error().GetDescription());
    } else {
      REXLOG_INFO("F11: fullscreen {}", enable ? "on" : "off");
      HideCursorIfGameActive();
    }
    return true;  // Handled: stay hidden and do not open an overlay window.
  }

 private:
  rex::ui::IUISystem& ui_;
};

}  // namespace

std::unique_ptr<rex::ui::IDialog> CreateFullscreenHotkeyDialog(rex::ui::IUISystem& ui) {
  return std::make_unique<FullscreenHotkeyDialog>(ui);
}

bool InstallGameWindowCursorHook(rex::ui::IUISystem& ui) {
#ifdef _WIN32
  if (g_window) {
    return true;
  }
  auto native = ui.GetNativeWindow();
  if (!native || native->type != rex::NativeWindow::Type::kWin32 || !native->window) {
    REXLOG_WARN("Cursor: Win32 window unavailable; pointer will not be hidden.");
    return false;
  }
  HWND hwnd = static_cast<HWND>(native->window);
  const LONG_PTR current = GetWindowLongPtrW(hwnd, GWLP_WNDPROC);
  if (current == 0) {
    REXLOG_WARN("Cursor: could not read the window procedure (error {}).", GetLastError());
    return false;
  }
  g_ui = &ui;
  g_original_wndproc = reinterpret_cast<WNDPROC>(current);
  g_window = hwnd;
  SetLastError(0);
  const LONG_PTR previous =
      SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&GameWindowProc));
  if (previous == 0 && GetLastError() != 0) {
    REXLOG_WARN("Cursor: failed to install the window hook (error {}).", GetLastError());
    g_window = nullptr;
    g_original_wndproc = nullptr;
    g_ui = nullptr;
    return false;
  }
  if (previous != current) {
    // Another hook was installed between the read and the write; chain to it.
    g_original_wndproc = reinterpret_cast<WNDPROC>(previous);
  }
  SetTimer(hwnd, kCursorTimerId, kCursorTimerMs, nullptr);
  REXLOG_INFO("Cursor: pointer hidden during gameplay (visible on F10 and dialogs).");
  HideGameCursorNow();
  return true;
#else
  (void)ui;
  return false;
#endif
}

void UninstallGameWindowCursorHook() {
#ifdef _WIN32
  HWND hwnd = g_window;
  WNDPROC original = g_original_wndproc;
  g_window = nullptr;
  g_original_wndproc = nullptr;
  g_ui = nullptr;
  if (hwnd && original && IsWindow(hwnd)) {
    KillTimer(hwnd, kCursorTimerId);
    const LONG_PTR current = GetWindowLongPtrW(hwnd, GWLP_WNDPROC);
    if (current == reinterpret_cast<LONG_PTR>(&GameWindowProc)) {
      SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(original));
    }
  }
#endif
}

}  // namespace dtr
