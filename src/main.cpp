// DeadToRightsRecomp - Dead to Rights: Retribution (Xbox 360) recompilado para PC nativo.
// Recompilação estática: ReXGlue 0.15.0. O código do título vem de generated/default.

#include <span>

#include <rex/app/title_app.h>
#include <rex/input_keys.h>
#include <rex/result.h>
#include <rex/setting.h>
#include <rex/settings_registry.h>
#include <rex/ui/ui_system.h>

#include "GameWindowTweaks.h"
#include "GraphicsOverlay.h"
#include "generated/default/DeadToRightsRecomp_init.h"

namespace {

class DeadToRightsRecompApp final : public rex::app::TitleApp {
 public:
  DeadToRightsRecompApp() : TitleApp("DeadToRightsRecomp", GetRecompiledModule()) {}

 protected:
  [[nodiscard]] rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    // Camada título: o TOML do jogador, o ambiente e a linha de comando continuam vencendo.
    (void)settings.SetText(rex::SettingLayer::kTitle, "ui.title",
                           "Dead to Rights: Retribution — Recompilação Nativa");
    return rex::Ok();
  }

  [[nodiscard]] rex::Result<void> OnInit() override {
    rex::ui::IUISystem* ui = REX_UI();
    if (!ui) {
      return rex::Ok();
    }
    const rex::ui::OverlayConfig overlays[] = {
        {"graphics", rex::KeyChord{rex::VirtualKey::kF10, rex::KeyModifiers::kNone},
         &dtr::CreateGraphicsOverlay},
        {"fullscreen", rex::KeyChord{rex::VirtualKey::kF11, rex::KeyModifiers::kNone},
         &dtr::CreateFullscreenHotkeyDialog},
    };
    REX_TRY_VOID(ui->AddOverlays(std::span<const rex::ui::OverlayConfig>(overlays)));
    dtr::InstallGameWindowCursorHook(*ui);
    return rex::Ok();
  }

  void OnStop() override {
    TitleApp::OnStop();
    dtr::UninstallGameWindowCursorHook();
  }

  void OnRelease() override {
    dtr::UninstallGameWindowCursorHook();
    TitleApp::OnRelease();
  }
};

}  // namespace

REX_TITLE_APP(DeadToRightsRecompApp);
