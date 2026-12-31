// DeadToRightsLauncher - cabecalho comum (estado, tipos e utilitarios).
#pragma once

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <gdiplus.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace gd = Gdiplus;

// Recursos embutidos (resources.rc + runtime_embed.rc gerado no build)
enum : int {
  kResIcon = 101,
  kResBase = 102,
  kResTrophies = 103,
  kResTrophiesTsv = 104,
  kResRuntimeManifest = 105,
  kResOverlayManifest = 106
};

// Geometria logica (mockup 1344x756)
static const float CW = 1344.0f;
static const float CH = 756.0f;
static const float PANEL_L = 67.0f, PANEL_T = 38.0f, PANEL_R = 1277.0f, PANEL_B = 716.0f;
static const float HERO_L = 282.0f, HERO_T = 71.0f, HERO_R = 1277.0f, HERO_B = 677.0f;

// Identificadores de areas clicaveis
enum HitId {
  H_None = 0,
  H_Tab,
  H_Play,
  H_Gear,
  H_Min,
  H_Max,
  H_Close,
  H_Toggle,
  H_Cycle,
  H_StepMinus,
  H_StepPlus,
  H_Action,
  H_Trophy,
  H_Lang,
  H_ModalClose,
  H_ModalDim
};

// Acoes de botoes (parametro de H_Action)
enum Act {
  A_None = 0,
  A_ApplyLow = 1,
  A_Save,
  A_Reload,
  A_ResetInputs,
  A_UnlockAll,
  A_LockAll,
  A_Sound,
  A_TrophyToggle,
  A_OverlayToggle,
  A_OpenProject,
  A_OpenGame,
  A_OpenReadme,
  A_OpenOverlay,
  A_SelectGame,
  A_CloseModal,
  A_DialogSink,
  A_OptimizePC
};

// Configuracoes editaveis (parametro de H_Toggle/H_Cycle/H_StepMinus/H_StepPlus)
enum SId {
  S_Fullscreen = 1,
  S_Exclusive,
  S_Resolution,
  S_Aspect,
  S_Driver,
  S_VSync,
  S_Fps,
  S_Scale,
  S_Aniso,
  S_Msaa,
  S_Async,
  S_HalfPixel,
  S_Tearing,
  S_MnkMode,
  S_MnkMouse,
  S_Sensitivity,
  S_MnkPassthrough,
  S_Vibration,
  S_DeadL,
  S_DeadR
};

struct Hit {
  float x0, y0, x1, y1;
  int id;
  int param;
};

struct Settings {
  bool fullscreen = true;
  bool fullscreen_exclusive = false;
  std::wstring resolution = L"";
  int video_w = 1280, video_h = 720;
  double video_hz = 60.0;
  std::wstring aspect = L"16:9";
  std::wstring driver = L"any";
  bool vsync = true;
  double frame_limit = 60.0;
  double vblank_rate = 0.0;
  int res_scale_x = 1, res_scale_y = 1;
  int anisotropic = 3;
  bool msaa2x = false;
  bool async_shaders = true;
  bool half_pixel = true;
  bool allow_tearing = false;
  bool mnk_mode = false;
  bool mnk_mouse = false;
  bool mnk_passthrough = false;
  bool vibration = true;
  double sensitivity = 1.0;
  double deadzone_l = 0.0, deadzone_r = 0.0;
  int user_language = 1;
  std::wstring overlay = L"";
};

// Hardware detectado para o botao "Otimizar para este PC" (deteccao Win32 pura).
struct HardwareInfo {
  int cpuCores = 0;
  std::wstring cpuName;
  unsigned long long ramMB = 0;
  std::wstring gpuName;
  unsigned long long vramMB = 0;
  bool gpuIntegrated = false;
  int screenW = 0, screenH = 0, screenHz = 0;
  int maxW = 0, maxH = 0;
};

struct Trophy {
  int id = 0;
  int pts = 0;
  int icon = 0;
  std::wstring name;
  std::wstring desc;
};

// Estado global
extern HINSTANCE g_inst;
extern HWND g_hwnd;
extern std::wstring g_exeDir;
extern std::wstring g_rootDir;
extern std::wstring g_gameDir;
extern std::wstring g_gameExe;
extern std::wstring g_tomlPath;
extern std::wstring g_iniPath;
extern std::wstring g_overlayDir;
extern std::wstring g_overlayToml;
extern std::wstring g_iniRoot;
extern int g_tab;
extern bool g_modalAbout;
extern Settings g_set;
extern std::vector<Trophy> g_trophies;
extern std::set<int> g_unlocked;
extern int g_selectedTrophy;
extern bool g_soundOn;
extern std::vector<uint8_t> g_unlockWav;
extern int g_hoverId;
extern int g_hoverParam;
extern std::vector<Hit> g_hits;
extern double g_dpiScale;
extern double g_scale;
extern double g_offX, g_offY;
extern int g_curW, g_curH;
extern gd::Bitmap* g_baseImg;
extern gd::Bitmap* g_sheetImg;
extern gd::FontFamily* g_famUi;
extern gd::FontFamily* g_famSemi;
extern bool g_semiOk;
extern std::wstring g_status;
extern int g_overlayFiles;
extern bool g_overlayActive;
extern int g_overlayPref;  // -1 = padrao (liga se houver overlay), 0 = desligado, 1 = ligado
extern bool g_maximized;
extern RECT g_savedRect;

// Utilitarios (core.cpp)
std::wstring trimWs(const std::wstring& s);
std::wstring lowerWs(std::wstring s);
std::wstring fromUtf8(const std::string& s);
std::string toUtf8(const std::wstring& s);
std::wstring fmtDouble(double v, int decimals);
std::wstring fmtInt(long long v);
bool readFileBytes(const std::wstring& path, std::string& out);
bool writeFileBytes(const std::wstring& path, const std::string& data);
bool fileExists(const std::wstring& path);
std::vector<uint8_t> loadResourceBytes(int id);
bool openWithShell(const std::wstring& path, const std::wstring& params = L"");
std::wstring exePathOfSelf();
bool hasEmbeddedRuntime();
std::wstring embeddedRuntimeDir();
bool ensureEmbeddedRuntime(const std::wstring& dir, std::wstring* errPath = nullptr);
bool hasEmbeddedOverlay();
bool ensureEmbeddedOverlay(const std::wstring& overlayDir, std::wstring* errPath = nullptr);
void syncOverlayPreference();
void ensureBaseLanguage();

// TOML (core.cpp)
struct TomlFile {
  std::wstring path;
  std::vector<std::wstring> lines;
  bool load(const std::wstring& p);
  bool save();
  int findValueLine(const std::wstring& section, const std::wstring& key, size_t* valPos = nullptr) const;
  bool getRaw(const std::wstring& section, const std::wstring& key, std::wstring& out) const;
  void setValue(const std::wstring& section, const std::wstring& key, const std::wstring& formatted);
  bool getBool(const std::wstring& section, const std::wstring& key, bool def) const;
  double getDouble(const std::wstring& section, const std::wstring& key, double def) const;
  int getInt(const std::wstring& section, const std::wstring& key, int def) const;
  std::wstring getString(const std::wstring& section, const std::wstring& key, const std::wstring& def) const;
};

// Configuracoes / estado (core.cpp)
void loadSettings();
bool saveSettings();
void applyLowProfile();
void resetInputDefaults();
void refreshHardwareInfo();
const HardwareInfo& hardwareInfo();
std::wstring hardwareSummary();
int recommendedTier();
std::wstring presetDisplayName(int tier);
std::wstring recommendedPresetSummary();
void applyPreset(int tier, bool save);
void applyRecommendedProfile();
void currentResolution(int& w, int& h);
void setResolution(int w, int h);
int maxScaleFor(int w, int h);
void toggleSetting(SId id);
void cycleSetting(SId id, int dir);
void stepSetting(SId id, int dir);
bool settingBool(SId id);
std::wstring settingValueText(SId id);
bool settingIsToggle(SId id);
void setUserLanguage(int lang);
void loadIni();
bool saveIni();
void parseTrophies();
void buildUnlockWav();
void playUnlockSound();
int unlockedCount();
int unlockedPoints();
int totalPoints();
void refreshOverlayInfo();

// Desenho (draw.cpp)
void addHit(int id, int param, float x, float y, float w, float h);
void drawAll(gd::Graphics& g);
