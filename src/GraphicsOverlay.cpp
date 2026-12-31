#include "GraphicsOverlay.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

#include <imgui.h>

#include <rex/app/app.h>
#include <rex/gpu/graphics_system.h>
#include <rex/settings_registry.h>
#include <rex/setting.h>
#include <rex/ui/ui_system.h>

namespace dtr {
namespace {

using rex::SettingBase;
using rex::SettingLayer;
using rex::SettingType;

constexpr ImVec4 kWarningColor(1.00f, 0.80f, 0.20f, 1.00f);
constexpr ImVec4 kOkColor(0.40f, 1.00f, 0.40f, 1.00f);
constexpr ImVec4 kErrorColor(1.00f, 0.40f, 0.40f, 1.00f);

// Every setting this overlay can change. Used by "Restaurar padrões".
// Names follow the SDK registry (gpu.*, ui.*); the two names on the present_* entries cover the
// alias table of ReXGlue 0.15.0.
constexpr const char* kCuratedSettings[] = {
    "ui.fullscreen",
    "ui.fullscreen_exclusive",
    "ui.resolution",
    "ui.aspect_ratio",
    "ui.monitor",
    "ui.cursor_timeout",
    "ui.bind.graphics",
    "ui.bind.fullscreen",
    "ui.video_mode_width",
    "ui.video_mode_height",
    "ui.video_mode_refresh_rate",
    "gpu.vsync",
    "gpu.frame_limit",
    "gpu.vblank_rate",
    "gpu.resolution_scale_x",
    "gpu.resolution_scale_y",
    "gpu.anisotropic_override",
    "gpu.xenos.native_2x_msaa",
    "gpu.xenos.async_shader_compilation",
    "gpu.xenos.half_pixel_offset",
    "gpu.xenos.resolve_resolution_scale_fill_half_pixel_offset",
    "gpu.xenos.depth_float24_convert_in_pixel_shader",
    "gpu.xenos.swap_post_effect",
    "gpu.xenos.present_letterbox",
    "gpu.present_letterbox",
    "gpu.xenos.present_dither",
    "gpu.present_dither",
    "gpu.xenos.present_allow_overscan_cutoff",
    "gpu.present_allow_overscan_cutoff",
    "gpu.d3d12.allow_tearing",
};

bool ParseBoolText(std::string_view text) {
  return text == "true" || text == "1";
}

double ParseDoubleText(std::string_view text) {
  const std::string copy(text);
  return std::strtod(copy.c_str(), nullptr);
}

int ParseIntText(std::string_view text) {
  return static_cast<int>(std::lround(ParseDoubleText(text)));
}

SettingBase* FindSetting(std::initializer_list<const char*> names) {
  for (const char* name : names) {
    auto found = rex::GetSettingsRegistry().Find(name);
    if (found) {
      return *found;
    }
  }
  return nullptr;
}

class GraphicsOverlay final : public rex::ui::DialogBase {
 public:
  explicit GraphicsOverlay(rex::ui::IUISystem&) {}

  bool Draw(ImGuiIO& io) override;

  // The overlay owns keyboard and pad input while it is open, so the title does not react to the
  // keys and buttons used to navigate the options.
  bool WantsExclusiveInput() const override { return true; }

 private:
  bool Write(SettingBase* setting, std::string_view text);
  void Tooltip(SettingBase* setting, const char* description) const;

  void DrawHeader();
  void DrawDisplayTab();
  void DrawRenderingTab();
  void DrawAdvancedTab();
  void DrawFooter();
  void ApplyPreset(int tier);
  int CurrentMaxScale() const;
  void ClampScaleTo4K();

  void CheckboxRow(SettingBase* setting, const char* label, const char* description);
  void ComboIntRow(SettingBase* setting, const char* label,
                   std::initializer_list<std::pair<int, const char*>> items,
                   const char* description);
  void SliderIntRow(SettingBase* setting, const char* label, int min, int max,
                    const char* description);
  void SliderDoubleRow(SettingBase* setting, const char* label, double min, double max,
                       const char* format, const char* description);
  void RestartBadge(SettingBase* setting);

  bool dirty_ = false;
  bool close_requested_ = false;
  bool status_ok_ = true;
  std::string status_;
};

bool GraphicsOverlay::Write(SettingBase* setting, std::string_view text) {
  if (!setting) {
    return false;
  }
  auto result = setting->SetText(SettingLayer::kRuntime, text);
  if (!result) {
    status_ = "Falha ao alterar " + setting->GetName() + ": " + result.error().GetDescription();
    status_ok_ = false;
    return false;
  }
  dirty_ = true;
  status_.clear();
  return true;
}

void GraphicsOverlay::Tooltip(SettingBase* setting, const char* description) const {
  if (!ImGui::IsItemHovered()) {
    return;
  }
  ImGui::BeginTooltip();
  if (description && *description) {
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
    ImGui::TextUnformatted(description);
    ImGui::PopTextWrapPos();
  }
  if (setting) {
    if (!setting->GetHelp().empty()) {
      ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
      ImGui::TextDisabled("%s", setting->GetHelp().c_str());
      ImGui::PopTextWrapPos();
    }
    ImGui::TextDisabled("%s = %s (padrão: %s)", setting->GetName().c_str(),
                        setting->GetText().c_str(), setting->GetDefaultText().c_str());
    if (setting->IsRestartPending()) {
      ImGui::TextColored(kWarningColor, "Requer reinício para aplicar.");
    }
  }
  ImGui::EndTooltip();
}

void GraphicsOverlay::RestartBadge(SettingBase* setting) {
  if (setting && setting->IsRestartPending()) {
    ImGui::SameLine();
    ImGui::TextColored(kWarningColor, "(requer reinício)");
  }
}

void GraphicsOverlay::CheckboxRow(SettingBase* setting, const char* label,
                                  const char* description) {
  if (!setting || setting->GetType() != SettingType::kBool) {
    return;
  }
  bool value = ParseBoolText(setting->GetText());
  ImGui::BeginDisabled(setting->IsFrozen());
  if (ImGui::Checkbox(label, &value)) {
    Write(setting, value ? "true" : "false");
  }
  ImGui::EndDisabled();
  Tooltip(setting, description);
  RestartBadge(setting);
}

void GraphicsOverlay::ComboIntRow(SettingBase* setting, const char* label,
                                  std::initializer_list<std::pair<int, const char*>> items,
                                  const char* description) {
  if (!setting) {
    return;
  }
  const int current = ParseIntText(setting->GetText());
  const char* preview = nullptr;
  for (const auto& item : items) {
    if (item.first == current) {
      preview = item.second;
    }
  }
  const std::string fallback = std::to_string(current);
  if (!preview) {
    preview = fallback.c_str();
  }
  ImGui::BeginDisabled(setting->IsFrozen());
  if (ImGui::BeginCombo(label, preview)) {
    for (const auto& item : items) {
      const bool selected = item.first == current;
      if (ImGui::Selectable(item.second, selected)) {
        Write(setting, std::to_string(item.first));
      }
      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }
    ImGui::EndCombo();
  }
  ImGui::EndDisabled();
  Tooltip(setting, description);
  RestartBadge(setting);
}

void GraphicsOverlay::SliderIntRow(SettingBase* setting, const char* label, int min, int max,
                                   const char* description) {
  if (!setting) {
    return;
  }
  int value = ParseIntText(setting->GetText());
  ImGui::BeginDisabled(setting->IsFrozen());
  if (ImGui::SliderInt(label, &value, min, max, "%d", ImGuiSliderFlags_AlwaysClamp)) {
    Write(setting, std::to_string(value));
  }
  ImGui::EndDisabled();
  Tooltip(setting, description);
  RestartBadge(setting);
}

void GraphicsOverlay::SliderDoubleRow(SettingBase* setting, const char* label, double min,
                                      double max, const char* format, const char* description) {
  if (!setting) {
    return;
  }
  float value = static_cast<float>(ParseDoubleText(setting->GetText()));
  ImGui::BeginDisabled(setting->IsFrozen());
  if (ImGui::SliderFloat(label, &value, static_cast<float>(min), static_cast<float>(max), format,
                         ImGuiSliderFlags_AlwaysClamp)) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.10g", static_cast<double>(value));
    Write(setting, buffer);
  }
  ImGui::EndDisabled();
  Tooltip(setting, description);
  RestartBadge(setting);
}

void GraphicsOverlay::DrawHeader() {
  ImGui::TextUnformatted("Dead to Rights: Retribution — Recompilação nativa em C++");
  if (auto* graphics = REX_GRAPHICS()) {
    const auto stats = graphics->GetFrameStats();
    const std::string driver = graphics->GetDriverName();
    ImGui::TextDisabled("Driver gráfico: %s   |   FPS: %.1f   |   Quadros: %llu", driver.c_str(),
                        stats.fps, static_cast<unsigned long long>(stats.frame_count));
  }
  std::string open_key = "F10";
  std::string full_key = "F11";
  if (SettingBase* binding = FindSetting({"ui.bind.graphics"})) {
    open_key = binding->GetText();
  }
  if (SettingBase* binding = FindSetting({"ui.bind.fullscreen"})) {
    full_key = binding->GetText();
  }
  ImGui::TextDisabled(
      "Atalhos: %s abre/fecha esta janela (ui.bind.graphics) | %s alterna tela cheia "
      "(ui.bind.fullscreen).",
      open_key.c_str(), full_key.c_str());
  ImGui::TextDisabled("Durante o jogo o ponteiro do mouse fica oculto; reaparece aqui e em dialogos.");
  ImGui::Separator();
}

// Limite de escala para o desenho interno nao passar de 4K (3840x2160).
int GraphicsOverlay::CurrentMaxScale() const {
  int w = 1280, h = 720;
  if (SettingBase* sw = FindSetting({"ui.video_mode_width"})) w = ParseIntText(sw->GetText());
  if (SettingBase* sh = FindSetting({"ui.video_mode_height"})) h = ParseIntText(sh->GetText());
  if (w < 640) w = 640;
  if (h < 480) h = 480;
  int m = std::min(3840 / w, 2160 / h);
  return std::clamp(m, 1, 4);
}

// Depois de mudar a resolucao, rebaixa a escala interna se ela passaria de 4K.
void GraphicsOverlay::ClampScaleTo4K() {
  const int max_scale = CurrentMaxScale();
  for (const char* name : {"gpu.resolution_scale_x", "gpu.resolution_scale_y"}) {
    if (SettingBase* s = FindSetting({name})) {
      const int v = ParseIntText(s->GetText());
      if (v > max_scale) {
        Write(s, std::to_string(std::max(max_scale, 1)));
      }
    }
  }
}

// Perfis prontos ate 4K: gravam resolucao, modo de video, escala 1x, anisotropico,
// VSync/60 fps, MSAA/tearing desligados e compilacao assincrona.
void GraphicsOverlay::ApplyPreset(int tier) {
  struct Preset {
    int w, h, aniso;
    bool async_compile, half_pixel;
    const char* label;
  };
  static constexpr Preset kPresets[4] = {
      {1280, 720, 0, false, false, "Desempenho 720p"},
      {1920, 1080, 3, true, true, "Equilibrado 1080p"},
      {2560, 1440, 4, true, true, "Qualidade 1440p"},
      {3840, 2160, 5, true, true, "Ultra 4K (2160p)"},
  };
  const Preset& p = kPresets[std::clamp(tier, 0, 3)];
  auto set = [&](std::initializer_list<const char*> names, std::string_view value) {
    if (SettingBase* s = FindSetting(names)) Write(s, value);
  };
  set({"ui.fullscreen"}, "true");
  set({"ui.fullscreen_exclusive"}, "false");
  set({"ui.resolution"}, std::to_string(p.w) + "x" + std::to_string(p.h));
  set({"ui.aspect_ratio"}, "16:9");
  set({"ui.video_mode_width"}, std::to_string(p.w));
  set({"ui.video_mode_height"}, std::to_string(p.h));
  set({"ui.video_mode_refresh_rate"}, "60");
  set({"gpu.vsync"}, "true");
  set({"gpu.frame_limit"}, "60");
  set({"gpu.vblank_rate"}, "0");
  set({"gpu.resolution_scale_x"}, "1");
  set({"gpu.resolution_scale_y"}, "1");
  set({"gpu.anisotropic_override"}, std::to_string(p.aniso));
  set({"gpu.xenos.native_2x_msaa"}, "false");
  set({"gpu.xenos.async_shader_compilation"}, p.async_compile ? "true" : "false");
  set({"gpu.xenos.half_pixel_offset"}, p.half_pixel ? "true" : "false");
  set({"gpu.d3d12.allow_tearing"}, "false");
  status_ = std::string("Perfil ") + p.label +
            " aplicado. Salve (e reinicie, se pedido) para valer.";
  status_ok_ = true;
}

void GraphicsOverlay::DrawDisplayTab() {
  SettingBase* fullscreen = FindSetting({"ui.fullscreen"});
  SettingBase* exclusive = FindSetting({"ui.fullscreen_exclusive"});
  if (fullscreen && exclusive) {
    const bool is_fullscreen = ParseBoolText(fullscreen->GetText());
    const bool is_exclusive = ParseBoolText(exclusive->GetText());
    const int mode = !is_fullscreen ? 0 : (is_exclusive ? 2 : 1);
    static constexpr const char* kModes[] = {"Janela", "Tela cheia (sem borda)",
                                             "Tela cheia exclusiva"};
    ImGui::BeginDisabled(fullscreen->IsFrozen() || exclusive->IsFrozen());
    if (ImGui::BeginCombo("Modo de tela", kModes[mode])) {
      for (int i = 0; i < static_cast<int>(std::size(kModes)); ++i) {
        if (ImGui::Selectable(kModes[i], i == mode)) {
          if (i == 0) {
            Write(fullscreen, "false");
            Write(exclusive, "false");
          } else if (i == 1) {
            Write(fullscreen, "true");
            Write(exclusive, "false");
          } else {
            Write(fullscreen, "true");
            Write(exclusive, "true");
          }
        }
        if (i == mode) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    Tooltip(fullscreen,
            "Tela cheia sem borda usa a resolução da janela; a exclusiva toma o monitor para si.");
  }

  if (SettingBase* resolution = FindSetting({"ui.resolution"})) {
    struct ResOption {
      const char* label;
      const char* value;
      int w, h;
    };
    static constexpr ResOption kOptions[] = {
        {"Padrão (modo de vídeo do jogo)", "", 0, 0},
        {"960x540", "960x540", 960, 540},
        {"1280x720", "1280x720", 1280, 720},
        {"1366x768", "1366x768", 1366, 768},
        {"1600x900", "1600x900", 1600, 900},
        {"1920x1080", "1920x1080", 1920, 1080},
        {"2560x1440", "2560x1440", 2560, 1440},
        {"3840x2160 (4K)", "3840x2160", 3840, 2160},
    };
    const std::string current = resolution->GetText();
    int selected_index = 0;
    for (int i = 1; i < static_cast<int>(std::size(kOptions)); ++i) {
      if (current == kOptions[i].value) {
        selected_index = i;
      }
    }
    const bool custom = selected_index == 0 && !current.empty();
    const char* preview = custom ? current.c_str() : kOptions[selected_index].label;
    ImGui::BeginDisabled(resolution->IsFrozen());
    if (ImGui::BeginCombo("Resolução (janela e jogo)", preview)) {
      for (int i = 0; i < static_cast<int>(std::size(kOptions)); ++i) {
        const bool selected = !custom && i == selected_index;
        if (ImGui::Selectable(kOptions[i].label, selected)) {
          if (i == 0) {
            if (auto reset = resolution->Reset(); reset) {
              dirty_ = true;
              status_.clear();
            } else {
              status_ = "Falha ao restaurar ui.resolution: " + reset.error().GetDescription();
              status_ok_ = false;
            }
          } else {
            Write(resolution, kOptions[i].value);
            if (SettingBase* vw = FindSetting({"ui.video_mode_width"})) {
              Write(vw, std::to_string(kOptions[i].w));
            }
            if (SettingBase* vh = FindSetting({"ui.video_mode_height"})) {
              Write(vh, std::to_string(kOptions[i].h));
            }
            ClampScaleTo4K();
          }
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    Tooltip(resolution,
            "Resolução da janela e do modo de vídeo que o jogo enxerga, até 4K (3840x2160). Para "
            "supersampling use a escala de resolução interna (limitada a 4K).");
  }

  if (SettingBase* aspect = FindSetting({"ui.aspect_ratio"})) {
    const std::string current = aspect->GetText();
    auto display = [](const std::string& value) {
      return value == "stretch" ? std::string("Esticar (padrão)") : value;
    };
    const std::string preview = display(current);
    ImGui::BeginDisabled(aspect->IsFrozen());
    if (ImGui::BeginCombo("Proporção da janela", preview.c_str())) {
      for (const std::string& option : aspect->GetConstraints().allowed) {
        const bool selected = option == current;
        const std::string label = display(option);
        if (ImGui::Selectable(label.c_str(), selected)) {
          Write(aspect, option);
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    Tooltip(aspect,
            "Formato da janela. \"Esticar\" ocupa toda a área; as proporções fixas adicionam "
            "tarjas quando necessário.");
  }

  SliderIntRow(FindSetting({"ui.monitor"}), "Monitor (índice)", 0, 16, "0 = monitor principal.");
  SliderDoubleRow(FindSetting({"ui.cursor_timeout"}), "Ocultar cursor após (s) [SDK]", 0.0, 60.0,
                  "%.0f s",
                  "Tempo de inatividade do SDK (0 = nunca). No jogo o ponteiro fica sempre oculto; "
                  "reaparece com F10 ou em diálogos.");

  SettingBase* width = FindSetting({"ui.video_mode_width"});
  SettingBase* height = FindSetting({"ui.video_mode_height"});
  SettingBase* refresh = FindSetting({"ui.video_mode_refresh_rate"});
  if (width && height && refresh) {
    ImGui::SeparatorText("Modo de vídeo informado ao jogo");
    ImGui::Text("O título enxerga %d x %d a %.0f Hz.", ParseIntText(width->GetText()),
                ParseIntText(height->GetText()), ParseDoubleText(refresh->GetText()));
    ImGui::TextDisabled("Editável na aba \"Avançado\" (requer reinício).");
  }
}

void GraphicsOverlay::DrawRenderingTab() {
  ImGui::SeparatorText("Perfis rápidos (até 4K)");
  if (ImGui::Button("Desempenho 720p")) ApplyPreset(0);
  ImGui::SameLine();
  if (ImGui::Button("Equilibrado 1080p")) ApplyPreset(1);
  ImGui::SameLine();
  if (ImGui::Button("Qualidade 1440p")) ApplyPreset(2);
  ImGui::SameLine();
  if (ImGui::Button("Ultra 4K (2160p)")) ApplyPreset(3);
  ImGui::TextDisabled(
      "Cada perfil grava resolução, modo de vídeo do jogo, escala 1x, anisotrópico, VSync/60 fps, "
      "shaders assíncronos e desliga MSAA/tearing.");

  SettingBase* scale_x = FindSetting({"gpu.resolution_scale_x"});
  SettingBase* scale_y = FindSetting({"gpu.resolution_scale_y"});
  SettingBase* video_w = FindSetting({"ui.video_mode_width"});
  SettingBase* video_h = FindSetting({"ui.video_mode_height"});
  if (scale_x && scale_y) {
    int vw = video_w ? ParseIntText(video_w->GetText()) : 1280;
    int vh = video_h ? ParseIntText(video_h->GetText()) : 720;
    if (vw < 640) vw = 640;
    if (vh < 480) vh = 480;
    const int max_scale = CurrentMaxScale();
    const int sx = ParseIntText(scale_x->GetText());
    const int sy = ParseIntText(scale_y->GetText());
    const bool uniform = sx == sy && sx >= 1 && sx <= max_scale;
    std::string labels[4];
    for (int i = 0; i < max_scale; ++i) {
      const int s = i + 1;
      if (s == 1) {
        labels[i] = "1x — nativo";
      } else {
        labels[i] = std::to_string(s) + "x — " + std::to_string(vw * s) + "x" +
                    std::to_string(vh * s);
      }
    }
    const bool known = uniform && sx <= max_scale;
    const std::string custom =
        "Personalizado (X " + std::to_string(sx) + " / Y " + std::to_string(sy) + ")";
    const char* preview = known ? labels[sx - 1].c_str() : custom.c_str();
    ImGui::BeginDisabled(scale_x->IsFrozen() || scale_y->IsFrozen());
    if (ImGui::BeginCombo("Escala de resolução interna", preview)) {
      for (int i = 0; i < max_scale; ++i) {
        const int s = i + 1;
        const bool selected = known && s == sx;
        if (ImGui::Selectable(labels[i].c_str(), selected)) {
          Write(scale_x, std::to_string(s));
          Write(scale_y, std::to_string(s));
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    Tooltip(scale_x,
            "Multiplica a resolução de desenho (supersampling) sem passar de 4K: 1080p 2x = 3840x2160, "
            "720p 3x = 3840x2160. Requer reinício.");
    RestartBadge(scale_x);
    if (video_w && video_h) {
      const int iw = vw * sx, ih = vh * sy;
      ImGui::TextDisabled("Resolução interna: %d x %d%s", iw, ih,
                          (iw == 3840 && ih == 2160) ? " (4K)" : "");
      if (max_scale < 4) {
        ImGui::TextDisabled("Limite de 4K para %dx%d: escala até %dx.", vw, vh, max_scale);
      }
    }
  }

  ComboIntRow(FindSetting({"gpu.anisotropic_override"}), "Filtro anisotrópico",
              {{-1, "Escolha do jogo (automático)"},
               {0, "Desligado"},
               {1, "1x"},
               {2, "2x"},
               {3, "4x (padrão)"},
               {4, "8x"},
               {5, "16x"}},
              "Qualidade das texturas vistas em ângulo. 16x é o valor mais alto.");

  CheckboxRow(FindSetting({"gpu.vsync"}), "Sincronização vertical (VSync)",
              "Alinha a apresentação ao monitor; desligue para não limitar os FPS ao refresh.");
  SliderIntRow(FindSetting({"gpu.frame_limit"}), "Limite de FPS (0 = sem limite)", 0, 1000,
               "Teto de apresentações por segundo. Ctrl+Clique para digitar um valor exato.");
  SliderDoubleRow(FindSetting({"gpu.vblank_rate"}), "Taxa de vblank do guest (Hz, 0 = automático)",
                  0.0, 240.0, "%.0f Hz",
                  "Frequência de vblank informada ao título. 0 usa a taxa do modo de vídeo; "
                  "ignorada quando o VSync está desligado.");
}

void GraphicsOverlay::DrawAdvancedTab() {
  ImGui::SeparatorText("Modo de vídeo informado ao jogo (requer reinício)");
  ImGui::TextWrapped(
      "Resolução e taxa que o título enxerga, até 4K (3840x2160). A escala de resolução interna "
      "multiplica estes valores sem passar de 4K.");
  if (ImGui::Button("960x540")) {
    if (SettingBase* w = FindSetting({"ui.video_mode_width"})) Write(w, "960");
    if (SettingBase* h = FindSetting({"ui.video_mode_height"})) Write(h, "540");
    if (SettingBase* r = FindSetting({"ui.resolution"})) Write(r, "960x540");
  }
  ImGui::SameLine();
  if (ImGui::Button("1280x720")) {
    if (SettingBase* w = FindSetting({"ui.video_mode_width"})) Write(w, "1280");
    if (SettingBase* h = FindSetting({"ui.video_mode_height"})) Write(h, "720");
    if (SettingBase* r = FindSetting({"ui.resolution"})) Write(r, "1280x720");
  }
  ImGui::SameLine();
  if (ImGui::Button("1920x1080")) {
    if (SettingBase* w = FindSetting({"ui.video_mode_width"})) Write(w, "1920");
    if (SettingBase* h = FindSetting({"ui.video_mode_height"})) Write(h, "1080");
    if (SettingBase* r = FindSetting({"ui.resolution"})) Write(r, "1920x1080");
  }
  ImGui::SameLine();
  if (ImGui::Button("2560x1440")) {
    if (SettingBase* w = FindSetting({"ui.video_mode_width"})) Write(w, "2560");
    if (SettingBase* h = FindSetting({"ui.video_mode_height"})) Write(h, "1440");
    if (SettingBase* r = FindSetting({"ui.resolution"})) Write(r, "2560x1440");
  }
  ImGui::SameLine();
  if (ImGui::Button("3840x2160 (4K)")) {
    if (SettingBase* w = FindSetting({"ui.video_mode_width"})) Write(w, "3840");
    if (SettingBase* h = FindSetting({"ui.video_mode_height"})) Write(h, "2160");
    if (SettingBase* r = FindSetting({"ui.resolution"})) Write(r, "3840x2160");
  }
  SettingBase* adv_w = FindSetting({"ui.video_mode_width"});
  SettingBase* adv_h = FindSetting({"ui.video_mode_height"});
  const std::string before_w = adv_w ? adv_w->GetText() : std::string();
  const std::string before_h = adv_h ? adv_h->GetText() : std::string();
  SliderIntRow(adv_w, "Largura", 640, 3840,
               "Largura do modo de vídeo do título (até 3840 = 4K).");
  SliderIntRow(adv_h, "Altura", 480, 2160,
               "Altura do modo de vídeo do título (até 2160 = 4K).");
  if (adv_w && adv_h &&
      (adv_w->GetText() != before_w || adv_h->GetText() != before_h)) {
    if (SettingBase* r = FindSetting({"ui.resolution"})) {
      Write(r, adv_w->GetText() + "x" + adv_h->GetText());
    }
    ClampScaleTo4K();
  }
  SliderDoubleRow(FindSetting({"ui.video_mode_refresh_rate"}), "Taxa de atualização", 24.0, 240.0,
                  "%.0f Hz", "Taxa de atualização informada ao título.");

  ImGui::SeparatorText("Driver Xenos / apresentação");
  CheckboxRow(FindSetting({"gpu.xenos.native_2x_msaa"}), "MSAA 2x nativo",
              "Usa MSAA 2x nativo do host em vez de emular pelos cantos do 4x.");
  CheckboxRow(FindSetting({"gpu.xenos.async_shader_compilation"}),
              "Compilação assíncrona de shaders",
              "Compila shaders em threads de fundo; reduz engasgos quando efeitos aparecem pela "
              "primeira vez.");
  CheckboxRow(FindSetting({"gpu.xenos.present_letterbox", "gpu.present_letterbox"}),
              "Letterbox (manter proporção do título)",
              "Mantém a proporção do título ao apresentar em janelas de outra proporção.");
  CheckboxRow(FindSetting({"gpu.xenos.present_dither", "gpu.present_dither"}),
              "Dither na apresentação (8 bits)",
              "Aplica dither ao apresentar em uma swap chain de 8 bits.");
  CheckboxRow(FindSetting({"gpu.xenos.present_allow_overscan_cutoff",
                           "gpu.present_allow_overscan_cutoff"}),
              "Permitir corte de overscan", "Permite cortar a área de overscan ao apresentar.");
  CheckboxRow(FindSetting({"gpu.xenos.half_pixel_offset"}), "Half-pixel offset",
              "Habilita o deslocamento de meio pixel dos render targets.");
  CheckboxRow(FindSetting({"gpu.xenos.resolve_resolution_scale_fill_half_pixel_offset"}),
              "Half-pixel offset no resolve com escala",
              "Preenche o half-pixel offset durante o resolve da escala de resolução.");
  CheckboxRow(FindSetting({"gpu.xenos.depth_float24_convert_in_pixel_shader"}),
              "Converter profundidade float24 no pixel shader",
              "Converte a profundidade float24 no pixel shader.");
  CheckboxRow(FindSetting({"gpu.xenos.swap_post_effect"}), "Swap post effect",
              "Troca o efeito de pós-processamento (comportamento alternativo do driver).");
  CheckboxRow(FindSetting({"gpu.d3d12.allow_tearing"}), "Permitir VRR / tearing",
              "Permite apresentação com tearing e taxa variável (útil com VSync desligado).");

  ImGui::SeparatorText("Driver gráfico");
  if (SettingBase* driver = FindSetting({"gpu.driver"})) {
    ImGui::Text("Driver configurado: %s", driver->GetText().c_str());
    ImGui::TextDisabled(
        "Para trocar para Vulkan, edite gpu.driver = \"vulkan\" no TOML antes de iniciar.");
  }
}

void GraphicsOverlay::DrawFooter() {
  ImGui::Separator();
  const std::vector<std::string> pending = rex::GetSettingsRegistry().GetRestartPending();
  const bool has_pending = !pending.empty();
  if (has_pending) {
    ImGui::TextColored(kWarningColor, "Alterações pendentes que só valem após reiniciar: %zu.",
                       pending.size());
  }

  if (ImGui::Button("Salvar")) {
    if (auto saved = rex::app::SaveSettings(); saved) {
      dirty_ = false;
      status_ = "Configurações salvas em DeadToRightsRecomp.toml.";
      status_ok_ = true;
    } else {
      status_ = "Falha ao salvar: " + saved.error().GetDescription();
      status_ok_ = false;
    }
  }
  if (has_pending) {
    ImGui::SameLine();
    if (ImGui::Button("Salvar e reiniciar")) {
      if (auto saved = rex::app::SaveSettings(); saved) {
        dirty_ = false;
        status_ = "Reiniciando para aplicar...";
        status_ok_ = true;
        rex::app::RequestRestart();
      } else {
        status_ = "Falha ao salvar: " + saved.error().GetDescription();
        status_ok_ = false;
      }
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Restaurar padrões")) {
    int restored = 0;
    for (const char* name : kCuratedSettings) {
      if (SettingBase* setting = FindSetting({name})) {
        if (auto reset = setting->Reset(); reset) {
          ++restored;
        }
      }
    }
    dirty_ = dirty_ || restored > 0;
    status_ = "Padrões restaurados (" + std::to_string(restored) + " opções). Salve para gravar.";
    status_ok_ = true;
  }
  ImGui::SameLine();
  if (ImGui::Button("Fechar")) {
    close_requested_ = true;
  }

  if (!status_.empty()) {
    ImGui::TextColored(status_ok_ ? kOkColor : kErrorColor, "%s", status_.c_str());
  } else if (dirty_) {
    ImGui::TextColored(kWarningColor, "Alterações ainda não salvas.");
  }
  ImGui::TextDisabled("Arquivo de configuração: DeadToRightsRecomp.toml (ao lado do executável).");
}

bool GraphicsOverlay::Draw(ImGuiIO& io) {
  (void)io;
  close_requested_ = false;
  // Largura fixa (820 px) e altura automática em todas as abas: a janela cresce e encolhe junto
  // com o conteúdo, sem cortar opções nem depender da resolução do monitor.
  ImGui::SetNextWindowSizeConstraints(ImVec2(820.0f, 0.0f), ImVec2(820.0f, FLT_MAX));
  ImGui::SetNextWindowPos(ImVec2(60.0f, 40.0f), ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Gráficos — Dead to Rights: Retribution", nullptr,
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::End();
    return true;
  }

  DrawHeader();
  if (ImGui::BeginTabBar("##graphics_tabs")) {
    ImGui::PushItemWidth(300.0f);
    if (ImGui::BeginTabItem("Vídeo")) {
      DrawDisplayTab();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Renderização")) {
      DrawRenderingTab();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Avançado")) {
      DrawAdvancedTab();
      ImGui::EndTabItem();
    }
    ImGui::PopItemWidth();
    ImGui::EndTabBar();
  }
  DrawFooter();

  ImGui::End();
  return !close_requested_;
}

}  // namespace

std::unique_ptr<rex::ui::IDialog> CreateGraphicsOverlay(rex::ui::IUISystem& ui) {
  return std::make_unique<GraphicsOverlay>(ui);
}

}  // namespace dtr
