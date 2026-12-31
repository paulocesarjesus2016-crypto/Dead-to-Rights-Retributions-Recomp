// DeadToRightsLauncher - janela em camadas (UpdateLayeredWindow), entrada e acoes.
// Renderizacao sob demanda: nada de timer, animacoes ou repintura continua.
#include "draw_common.h"

namespace {

const wchar_t* kClass = L"DeadToRightsLauncherWnd";

HDC g_memDC = nullptr;
HBITMAP g_dib = nullptr;
HGDIOBJ g_oldBmp = nullptr;
int g_surfW = 0, g_surfH = 0;
std::unique_ptr<gd::Bitmap> g_surface;
std::unique_ptr<gd::Graphics> g_surfaceGfx;

int g_winX = 0, g_winY = 0;
bool g_dragging = false;
POINT g_dragStart{};
int g_dragWinX = 0, g_dragWinY = 0;
DWORD g_lastTitleClick = 0;
POINT g_lastTitleClickPt{};
bool g_trackingLeave = false;
bool g_projectFound = false;

std::wstring parentDirOf(const std::wstring& path) {
  size_t p = path.find_last_of(L"\\/");
  return p == std::wstring::npos ? std::wstring() : path.substr(0, p);
}

// TOML antigo (anterior ao suporte a video_mode/fullscreen_exclusive): recebe as chaves novas
// uma unica vez, preservando resolucao e qualidade escolhidas pelo jogador.
bool tomlNeedsGraphicsMigration(const std::wstring& path) {
  if (!fileExists(path)) return false;
  TomlFile tf;
  if (!tf.load(path)) return false;
  return tf.findValueLine(L"ui", L"video_mode_width") < 0 ||
         tf.findValueLine(L"ui", L"video_mode_height") < 0;
}

// Dados originais do jogo: aceita <raiz>\game\Default.xex (layout do projeto),
// Default.xex na propria raiz ou uma subpasta imediata com Default.xex
// (ex.: <raiz>\Dead to Rights Retribution\Default.xex).
std::wstring gameDataRootFor(const std::wstring& root) {
  if (root.empty()) return L"";
  if (fileExists(root + L"\\game\\Default.xex")) return root + L"\\game";
  if (fileExists(root + L"\\Default.xex")) return root;
  std::wstring preferred = root + L"\\Dead to Rights Retribution";
  if (fileExists(preferred + L"\\Default.xex")) return preferred;
  WIN32_FIND_DATAW fd{};
  HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
  if (h != INVALID_HANDLE_VALUE) {
    std::wstring found;
    do {
      if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
      std::wstring name = fd.cFileName;
      if (name == L"." || name == L"..") continue;
      std::wstring cand = root + L"\\" + name;
      if (fileExists(cand + L"\\Default.xex")) {
        found = cand;
        break;
      }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (!found.empty()) return found;
  }
  return L"";
}

std::wstring findRoot(const std::wstring& exeDir, bool& found) {
  std::vector<std::wstring> cands;
  cands.push_back(exeDir);
  std::wstring cur = exeDir;
  for (int i = 0; i < 6; ++i) {
    std::wstring up = parentDirOf(cur);
    if (up.empty() || up == cur) break;
    cands.push_back(up);
    cur = up;
  }
  for (const auto& c : cands) {
    if (fileExists(c + L"\\out\\build\\win-amd64\\Release\\DeadToRightsRecomp.exe")) {
      found = true;
      return c;
    }
  }
  for (const auto& c : cands) {
    if (!gameDataRootFor(c).empty()) {
      found = true;
      return c;
    }
  }
  for (const auto& c : cands) {
    if (fileExists(c + L"\\CMakeLists.txt")) {
      found = true;
      return c;
    }
  }
  found = false;
  return cands.size() > 1 ? cands[1] : exeDir;
}

RECT workArea() {
  RECT r{};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
  if (r.right - r.left < 320 || r.bottom - r.top < 240) {
    r.left = 0;
    r.top = 0;
    r.right = GetSystemMetrics(SM_CXSCREEN);
    r.bottom = GetSystemMetrics(SM_CYSCREEN);
  }
  return r;
}

double currentDpiScale() {
  HDC dc = GetDC(nullptr);
  int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
  if (dc) ReleaseDC(nullptr, dc);
  if (dpi < 72) dpi = 96;
  return (double)dpi / 96.0;
}

double normalScale() {
  RECT wa = workArea();
  double fit = std::min((double)(wa.right - wa.left) / (double)CW,
                        (double)(wa.bottom - wa.top) / (double)CH);
  double sc = std::min(currentDpiScale(), fit * 0.96);
  return std::max(0.4, sc);
}

// -------------------------------------------------------------------------------------------------
// Superficie (DIB section 32bpp top-down vista por um gd::Bitmap PARGB)
// -------------------------------------------------------------------------------------------------
bool ensureSurface(int w, int h) {
  if (w <= 0 || h <= 0) return false;
  if (g_surface && g_surfW == w && g_surfH == h) return true;
  g_surfaceGfx.reset();
  g_surface.reset();
  if (g_memDC) {
    if (g_oldBmp) SelectObject(g_memDC, g_oldBmp);
    DeleteDC(g_memDC);
    g_memDC = nullptr;
    g_oldBmp = nullptr;
  }
  if (g_dib) {
    DeleteObject(g_dib);
    g_dib = nullptr;
  }
  g_memDC = CreateCompatibleDC(nullptr);
  if (!g_memDC) return false;
  BITMAPINFO bi{};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = w;
  bi.bmiHeader.biHeight = -h;
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;
  void* bits = nullptr;
  g_dib = CreateDIBSection(g_memDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
  if (!g_dib || !bits) return false;
  g_oldBmp = SelectObject(g_memDC, g_dib);
  g_surface = std::make_unique<gd::Bitmap>(w, h, w * 4, PixelFormat32bppPARGB,
                                           reinterpret_cast<BYTE*>(bits));
  if (g_surface->GetLastStatus() != gd::Ok) return false;
  g_surfaceGfx = std::make_unique<gd::Graphics>(g_surface.get());
  g_surfW = w;
  g_surfH = h;
  return true;
}

gd::Bitmap* bitmapFromResource(int id) {
  std::vector<uint8_t> bytes = loadResourceBytes(id);
  if (bytes.empty()) return nullptr;
  HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes.size());
  if (!mem) return nullptr;
  void* p = GlobalLock(mem);
  if (!p) {
    GlobalFree(mem);
    return nullptr;
  }
  memcpy(p, bytes.data(), bytes.size());
  GlobalUnlock(mem);
  IStream* st = nullptr;
  if (CreateStreamOnHGlobal(mem, TRUE, &st) != S_OK) {
    GlobalFree(mem);
    return nullptr;
  }
  gd::Bitmap* raw = gd::Bitmap::FromStream(st);
  st->Release();
  if (!raw || raw->GetLastStatus() != gd::Ok) {
    delete raw;
    return nullptr;
  }
  // Converte para PARGB (desenho direto em SourceCopy sobre a superficie PARGB).
  gd::Bitmap* conv = new gd::Bitmap(raw->GetWidth(), raw->GetHeight(), PixelFormat32bppPARGB);
  if (conv->GetLastStatus() != gd::Ok) {
    delete conv;
    delete raw;
    return nullptr;
  }
  {
    gd::Graphics cg(conv);
    cg.SetCompositingMode(gd::CompositingModeSourceCopy);
    cg.DrawImage(raw, 0, 0);
  }
  delete raw;
  return conv;
}

bool loadAssets() {
  g_baseImg = bitmapFromResource(kResBase);
  g_sheetImg = bitmapFromResource(kResTrophies);
  g_famUi = new gd::FontFamily(L"Segoe UI");
  if (g_famUi->GetLastStatus() != gd::Ok) {
    delete g_famUi;
    g_famUi = new gd::FontFamily(L"Tahoma");
  }
  g_famSemi = new gd::FontFamily(L"Segoe UI Semibold");
  g_semiOk = (g_famSemi->GetLastStatus() == gd::Ok);
  if (!g_semiOk) {
    delete g_famSemi;
    g_famSemi = g_famUi;
  }
  return g_baseImg != nullptr && g_sheetImg != nullptr;
}

// -------------------------------------------------------------------------------------------------
// Renderizacao sob demanda
// -------------------------------------------------------------------------------------------------
Hit hitTestLogical(float lx, float ly) {
  for (auto it = g_hits.rbegin(); it != g_hits.rend(); ++it) {
    if (lx >= it->x0 && lx < it->x1 && ly >= it->y0 && ly < it->y1) return *it;
  }
  Hit none{};
  none.id = H_None;
  return none;
}

bool inTitleBar(float lx, float ly) {
  return lx >= PANEL_L && lx < PANEL_R && ly >= PANEL_T && ly < HERO_T;
}

void renderNow() {
  if (!g_hwnd) return;
  if (g_scale < 0.05) g_scale = normalScale();
  const int cw = std::max(16, (int)lround(CW * g_scale));
  const int ch = std::max(16, (int)lround(CH * g_scale));
  if (!ensureSurface(cw, ch)) return;
  gd::Graphics& g = *g_surfaceGfx;
  g.ResetTransform();
  g.ResetClip();
  g.SetCompositingMode(gd::CompositingModeSourceCopy);
  g.SetTextRenderingHint(gd::TextRenderingHintAntiAliasGridFit);
  g.SetSmoothingMode(gd::SmoothingModeAntiAlias);
  g.SetInterpolationMode(gd::InterpolationModeHighQualityBicubic);
  g.SetPixelOffsetMode(gd::PixelOffsetModeHighQuality);
  g.SetCompositingQuality(gd::CompositingQualityHighSpeed);
  {
    gd::SolidBrush clear(gd::Color(0, 0, 0, 0));
    g.FillRectangle(&clear, 0, 0, cw, ch);
  }
  g.ScaleTransform((gd::REAL)g_scale, (gd::REAL)g_scale);
  g_hits.clear();
  drawAll(g);
  g.Flush(gd::FlushIntentionSync);
  GdiFlush();

  POINT ptDst{g_winX, g_winY};
  SIZE sz{cw, ch};
  POINT ptSrc{0, 0};
  BLENDFUNCTION bf{};
  bf.BlendOp = AC_SRC_OVER;
  bf.SourceConstantAlpha = 255;
  bf.AlphaFormat = AC_SRC_ALPHA;
  UpdateLayeredWindow(g_hwnd, nullptr, &ptDst, &sz, g_memDC, &ptSrc, 0, &bf, ULW_ALPHA);
}

void toggleMaximize() {
  RECT wa = workArea();
  double fit = std::min((double)(wa.right - wa.left) / (double)CW,
                        (double)(wa.bottom - wa.top) / (double)CH);
  if (!g_maximized) {
    g_savedRect.left = g_winX;
    g_savedRect.top = g_winY;
    g_savedRect.right = g_winX + (int)lround(CW * g_scale);
    g_savedRect.bottom = g_winY + (int)lround(CH * g_scale);
    g_maximized = true;
    g_scale = std::max(0.4, fit * 0.985);
    int cw = (int)lround(CW * g_scale), ch = (int)lround(CH * g_scale);
    g_winX = wa.left + ((wa.right - wa.left) - cw) / 2;
    g_winY = wa.top + ((wa.bottom - wa.top) - ch) / 2;
  } else {
    g_maximized = false;
    g_scale = normalScale();
    g_winX = g_savedRect.left;
    g_winY = g_savedRect.top;
  }
  g_hoverId = H_None;
  g_hoverParam = 0;
  renderNow();
}

// -------------------------------------------------------------------------------------------------
// Acoes
// -------------------------------------------------------------------------------------------------
void toggleTrophy(int idx) {
  if (idx < 0 || idx >= (int)g_trophies.size()) return;
  const Trophy& t = g_trophies[(size_t)idx];
  auto it = g_unlocked.find(t.id);
  if (it != g_unlocked.end()) {
    g_unlocked.erase(it);
    g_status = L"Trof\u00e9u bloqueado: " + t.name;
  } else {
    g_unlocked.insert(t.id);
    playUnlockSound();
    g_status = L"Trof\u00e9u desbloqueado: " + t.name + L" (+" + fmtInt(t.pts) + L" G)";
  }
  saveIni();
}

void applyRootPaths(const std::wstring& root) {
  g_rootDir = root;
  g_gameDir = g_rootDir + L"\\out\\build\\win-amd64\\Release";
  g_gameExe = g_gameDir + L"\\DeadToRightsRecomp.exe";
  g_tomlPath = g_gameDir + L"\\DeadToRightsRecomp.toml";
  if (!root.empty() && !fileExists(g_gameExe) && hasEmbeddedRuntime()) {
    g_gameDir = embeddedRuntimeDir();
    g_gameExe = g_gameDir + L"\\DeadToRightsRecomp.exe";
    g_tomlPath = g_gameDir + L"\\DeadToRightsRecomp.toml";
  }
  g_overlayDir = g_rootDir + L"\\traducao_ptbr";
  g_overlayToml = g_tomlPath;
}

// Extrai o runtime embutido para %LOCALAPPDATA%\DeadToRightsRecomp\runtime
// quando nao existe o runtime externo em out\build\win-amd64\Release.
bool prepareEmbeddedRuntimeIfNeeded() {
  if (!hasEmbeddedRuntime()) return true;
  if (g_gameDir != embeddedRuntimeDir()) return true;
  return ensureEmbeddedRuntime(g_gameDir, nullptr);
}

// Aceita a pasta do projeto, a pasta Release, a pasta do jogo ou uma pasta vizinha:
// sobe procurando primeiro out\build\win-amd64\Release\DeadToRightsRecomp.exe e,
// se nao houver, game\Default.xex (ou Default.xex na raiz).
std::wstring normalizeRoot(const std::wstring& picked) {
  std::wstring cur = picked;
  while (!cur.empty()) {
    if (fileExists(cur + L"\\out\\build\\win-amd64\\Release\\DeadToRightsRecomp.exe")) return cur;
    std::wstring up = parentDirOf(cur);
    if (up.empty() || up == cur) break;
    cur = up;
  }
  cur = picked;
  while (!cur.empty()) {
    if (!gameDataRootFor(cur).empty()) {
      std::wstring up = parentDirOf(cur);
      // Se a pessoa escolheu <raiz>\game, identifica <raiz>.
      if (!up.empty() && gameDataRootFor(up) == cur) return up;
      return cur;
    }
    std::wstring up = parentDirOf(cur);
    if (up.empty() || up == cur) break;
    cur = up;
  }
  return L"";
}

// Procura o projeto na raiz dos discos fixos (ex.: E:\DeadToRightsRecomp).
std::wstring findProjectOnDrives() {
  wchar_t drives[512] = {};
  DWORD n = GetLogicalDriveStringsW(511, drives);
  if (n == 0 || n > 511) return L"";
  for (const wchar_t* d = drives; *d; d += wcslen(d) + 1) {
    if (GetDriveTypeW(d) != DRIVE_FIXED) continue;
    std::wstring root = std::wstring(d) + L"DeadToRightsRecomp";
    if (fileExists(root + L"\\out\\build\\win-amd64\\Release\\DeadToRightsRecomp.exe") ||
        !gameDataRootFor(root).empty())
      return root;
  }
  return L"";
}

std::wstring pickRootFolder() {
  HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  BROWSEINFOW bi{};
  bi.hwndOwner = g_hwnd;
  bi.lpszTitle = L"Selecione a pasta do jogo (com Default.xex, em game\\ ou subpasta) "
                 L"ou do projeto DeadToRightsRecomp (com out\\build\\win-amd64\\Release)";
  bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
  PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
  std::wstring out;
  if (pidl) {
    wchar_t buf[MAX_PATH] = {};
    if (SHGetPathFromIDListW(pidl, buf)) out = buf;
    CoTaskMemFree(pidl);
  }
  if (SUCCEEDED(hr)) CoUninitialize();
  return out;
}

bool locateProjectInteractive() {
  for (int attempt = 0; attempt < 3; ++attempt) {
    std::wstring picked = pickRootFolder();
    if (picked.empty()) return false;  // cancelou
    std::wstring root = normalizeRoot(picked);
    if (!root.empty()) {
      applyRootPaths(root);
      prepareEmbeddedRuntimeIfNeeded();
      ensureEmbeddedOverlay(g_overlayDir, nullptr);
      g_iniRoot = root;
      g_projectFound = true;
      saveIni();
      loadSettings();  // le o TOML e o overlay da pasta encontrada
      syncOverlayPreference();
      return true;
    }
    MessageBoxW(g_hwnd,
                (L"A pasta escolhida n\u00e3o cont\u00e9m o jogo:\n" + picked + L"\n\n"
                 L"Escolha a pasta que tem Default.xex (arquivos originais do jogo) "
                 L"ou out\\build\\win-amd64\\Release\\DeadToRightsRecomp.exe.").c_str(),
                L"Dead to Rights: Retribution \u2014 Recomp PC", MB_OK | MB_ICONWARNING);
  }
  return false;
}

void launchGame() {
  if (!g_projectFound) {
    std::wstring found = findProjectOnDrives();
    if (!found.empty()) {
      applyRootPaths(found);
      g_iniRoot = found;
      g_projectFound = true;
      saveIni();
      loadSettings();
    } else if (!locateProjectInteractive()) {
      g_status = L"Jogo n\u00e3o encontrado. Use Selecionar jogo para escolher a pasta.";
      MessageBeep(MB_ICONWARNING);
      return;
    }
  }
  if (!fileExists(g_gameExe) && hasEmbeddedRuntime()) {
    applyRootPaths(g_rootDir);
    if (!prepareEmbeddedRuntimeIfNeeded()) {
      g_status = L"Falha ao extrair o jogo embutido.";
      MessageBeep(MB_ICONWARNING);
      return;
    }
  }
  if (!fileExists(g_gameExe)) {
    g_status = !gameDataRootFor(g_rootDir).empty()
                   ? L"Jogo identificado, mas falta o execut\u00e1vel compilado."
                   : L"Jogo n\u00e3o encontrado em out\\build\\win-amd64\\Release.";
    MessageBeep(MB_ICONWARNING);
    return;
  }
  std::wstring dataRoot = gameDataRootFor(g_rootDir);
  if (dataRoot.empty()) {
    g_status = L"Coloque os arquivos do jogo em game\\ (falta Default.xex).";
    MessageBeep(MB_ICONWARNING);
    return;
  }
  // Garante o overlay extraido e ativo no TOML imediatamente antes de iniciar o jogo.
  ensureEmbeddedOverlay(g_overlayDir, nullptr);
  ensureBaseLanguage();
  refreshOverlayInfo();
  syncOverlayPreference();
  std::wstring cmd = L"\"" + g_gameExe + L"\" --game_data_root=\"" + dataRoot + L"\"";
  std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
  cmdBuf.push_back(L'\0');
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (CreateProcessW(g_gameExe.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE, 0, nullptr,
                     g_gameDir.c_str(), &si, &pi)) {
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    g_status = L"Jogo iniciado. Bom jogo!";
  } else {
    g_status = L"Falha ao iniciar o jogo (c\u00f3digo " + fmtInt((long long)GetLastError()) + L").";
    MessageBeep(MB_ICONWARNING);
  }
}

void doAction(int action) {
  switch (action) {
    case A_ApplyLow:
      applyLowProfile();
      break;
    case A_OptimizePC:
      applyRecommendedProfile();
      break;
    case A_Save:
      saveSettings();
      break;
    case A_Reload:
      loadSettings();
      g_status = L"Configura\u00e7\u00f5es recarregadas do TOML.";
      break;
    case A_ResetInputs:
      resetInputDefaults();
      break;
    case A_UnlockAll:
      for (const auto& t : g_trophies) g_unlocked.insert(t.id);
      saveIni();
      playUnlockSound();
      g_status = L"Todos os 50 trof\u00e9us desbloqueados.";
      break;
    case A_LockAll:
      g_unlocked.clear();
      saveIni();
      PlaySoundW(nullptr, nullptr, 0);
      g_status = L"Trof\u00e9us zerados.";
      break;
    case A_Sound:
      g_soundOn = !g_soundOn;
      saveIni();
      if (g_soundOn) {
        playUnlockSound();
        g_status = L"Som de trof\u00e9u ativado.";
      } else {
        PlaySoundW(nullptr, nullptr, 0);
        g_status = L"Som de trof\u00e9u desativado.";
      }
      break;
    case A_TrophyToggle:
      toggleTrophy(g_selectedTrophy);
      break;
    case A_OverlayToggle:
      if (g_overlayFiles == 0 && !g_overlayActive) {
        g_status = L"Nenhum arquivo .xen em traducao_ptbr\\Packages\\us.";
        break;
      }
      g_set.overlay = g_overlayActive ? std::wstring() : g_overlayDir;
      saveSettings();
      refreshOverlayInfo();
      g_overlayPref = g_overlayActive ? 1 : 0;
      saveIni();
      g_status = g_overlayActive ? L"Overlay de tradu\u00e7\u00e3o ativado (title.game_vfs_overlay)."
                                 : L"Overlay de tradu\u00e7\u00e3o desativado.";
      break;
    case A_OpenProject:
      if (!openWithShell(g_rootDir)) g_status = L"N\u00e3o consegui abrir a pasta do projeto.";
      break;
    case A_OpenGame:
      if (!openWithShell(g_gameDir)) g_status = L"N\u00e3o encontrei a pasta do jogo.";
      break;
    case A_OpenReadme: {
      std::wstring rd = g_rootDir + L"\\README.md";
      if (fileExists(rd)) openWithShell(rd);
      else g_status = L"README.md n\u00e3o encontrado.";
      break;
    }
    case A_OpenOverlay: {
      ensureEmbeddedOverlay(g_overlayDir, nullptr);
      refreshOverlayInfo();
      std::wstring sub = g_overlayDir + L"\\Packages\\us";
      SHCreateDirectoryExW(nullptr, sub.c_str(), nullptr);
      if (!openWithShell(g_overlayDir)) g_status = L"N\u00e3o consegui abrir traducao_ptbr.";
      break;
    }
    case A_SelectGame:
      if (locateProjectInteractive()) {
        if (!fileExists(g_gameExe) && hasEmbeddedRuntime() &&
            g_gameDir == embeddedRuntimeDir()) {
          g_status = L"Falha ao extrair o jogo embutido.";
        } else if (!fileExists(g_gameExe)) {
          g_status = L"Jogo identificado, mas falta o execut\u00e1vel compilado.";
        } else if (gameDataRootFor(g_rootDir).empty()) {
          g_status = L"Coloque os arquivos do jogo em game\\ (falta Default.xex).";
        } else {
          g_status = L"Pasta do jogo: " + g_rootDir;
        }
      } else {
        g_status = L"Sele\u00e7\u00e3o de pasta cancelada.";
      }
      break;
    case A_CloseModal:
      g_modalAbout = false;
      break;
    default:
      break;
  }
  renderNow();
}

void dispatchHit(const Hit& hit, bool rightButton) {
  switch (hit.id) {
    case H_Tab:
      if (g_tab != hit.param) {
        g_tab = hit.param;
        g_hoverId = H_None;
        g_hoverParam = 0;
      }
      break;
    case H_Trophy:
      g_selectedTrophy = hit.param;
      if (rightButton) toggleTrophy(hit.param);
      break;
    case H_Lang:
      setUserLanguage(hit.param);
      break;
    case H_Toggle:
      toggleSetting((SId)hit.param);
      break;
    case H_Cycle:
      cycleSetting((SId)hit.param, rightButton ? -1 : 1);
      break;
    case H_StepMinus:
      stepSetting((SId)hit.param, -1);
      break;
    case H_StepPlus:
      stepSetting((SId)hit.param, 1);
      break;
    case H_Action:
      doAction(hit.param);
      return;
    case H_Play:
      launchGame();
      break;
    case H_Gear:
      g_modalAbout = true;
      break;
    case H_Min:
      ShowWindow(g_hwnd, SW_MINIMIZE);
      return;
    case H_Max:
      toggleMaximize();
      return;
    case H_Close:
      PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
      return;
    case H_ModalClose:
    case H_ModalDim:
      g_modalAbout = false;
      break;
    default:
      break;
  }
  renderNow();
}

void toLogical(LPARAM lp, float& lx, float& ly) {
  double sc = g_scale > 0.05 ? g_scale : 1.0;
  lx = (float)((short)GET_X_LPARAM(lp) / sc);
  ly = (float)((short)GET_Y_LPARAM(lp) / sc);
}

void updateHover(int mx, int my) {
  if (g_dragging) return;
  float lx = 0, ly = 0;
  double sc = g_scale > 0.05 ? g_scale : 1.0;
  lx = (float)(mx / sc);
  ly = (float)(my / sc);
  Hit h = hitTestLogical(lx, ly);
  int newId = h.id;
  int newParam = h.id == H_None ? 0 : h.param;
  bool clickable = newId != H_None && newId != H_ModalDim;
  HCURSOR cur = LoadCursorW(nullptr, clickable ? IDC_HAND : IDC_ARROW);
  SetCursor(cur);
  if (newId != g_hoverId || newParam != g_hoverParam) {
    g_hoverId = newId;
    g_hoverParam = newParam;
    renderNow();
  }
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_ERASEBKGND:
      return 1;
    case WM_MOUSEMOVE: {
      if (!g_trackingLeave) {
        TRACKMOUSEEVENT tme{};
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd;
        TrackMouseEvent(&tme);
        g_trackingLeave = true;
      }
      const int mx = (short)GET_X_LPARAM(lp), my = (short)GET_Y_LPARAM(lp);
      if (g_dragging) {
        g_winX = g_dragWinX + (mx - g_dragStart.x);
        g_winY = g_dragWinY + (my - g_dragStart.y);
        SetWindowPos(hwnd, nullptr, g_winX, g_winY, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
      }
      updateHover(mx, my);
      return 0;
    }
    case WM_MOUSELEAVE:
      g_trackingLeave = false;
      if (g_hoverId != H_None) {
        g_hoverId = H_None;
        g_hoverParam = 0;
        renderNow();
      }
      return 0;
    case WM_LBUTTONDOWN: {
      float lx = 0, ly = 0;
      toLogical(lp, lx, ly);
      Hit hit = hitTestLogical(lx, ly);
      if (hit.id != H_None) {
        dispatchHit(hit, false);
        return 0;
      }
      if (!g_modalAbout && !g_maximized && inTitleBar(lx, ly)) {
        DWORD now = GetTickCount();
        if (now - g_lastTitleClick <= GetDoubleClickTime() &&
            std::abs(lx - g_lastTitleClickPt.x) < 6 && std::abs(ly - g_lastTitleClickPt.y) < 6) {
          g_lastTitleClick = 0;
          toggleMaximize();
          return 0;
        }
        g_lastTitleClick = now;
        g_lastTitleClickPt.x = (LONG)lx;
        g_lastTitleClickPt.y = (LONG)ly;
        POINT pt{};
        GetCursorPos(&pt);
        g_dragStart = pt;
        g_dragWinX = g_winX;
        g_dragWinY = g_winY;
        g_dragging = true;
        SetCapture(hwnd);
        return 0;
      }
      return 0;
    }
    case WM_LBUTTONUP:
      if (g_dragging) {
        g_dragging = false;
        ReleaseCapture();
      }
      return 0;
    case WM_RBUTTONUP: {
      float lx = 0, ly = 0;
      toLogical(lp, lx, ly);
      Hit hit = hitTestLogical(lx, ly);
      if (hit.id == H_Cycle || hit.id == H_Trophy || hit.id == H_Toggle) dispatchHit(hit, true);
      else if (hit.id == H_ModalClose || hit.id == H_ModalDim) dispatchHit(hit, true);
      return 0;
    }
    case WM_CAPTURECHANGED:
      g_dragging = false;
      return 0;
    case WM_ACTIVATE:
      if (LOWORD(wp) == WA_INACTIVE) {
        if (g_hoverId != H_None) {
          g_hoverId = H_None;
          g_hoverParam = 0;
          renderNow();
        }
      }
      return 0;
    case WM_KEYDOWN:
      if (wp == VK_ESCAPE) {
        if (g_modalAbout) {
          g_modalAbout = false;
          renderNow();
          return 0;
        }
        if (g_tab != 0) {
          g_tab = 0;
          g_hoverId = H_None;
          renderNow();
          return 0;
        }
      } else if (wp >= '1' && wp <= '5' && !g_modalAbout) {
        g_tab = (int)(wp - '1');
        g_hoverId = H_None;
        renderNow();
        return 0;
      }
      break;
    case WM_CLOSE:
      DestroyWindow(hwnd);
      return 0;
    case WM_DESTROY:
      PlaySoundW(nullptr, nullptr, 0);
      PostQuitMessage(0);
      return 0;
    case WM_PAINT: {
      PAINTSTRUCT ps{};
      BeginPaint(hwnd, &ps);
      EndPaint(hwnd, &ps);
      return 0;
    }
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
  g_inst = inst;
  SetProcessDPIAware();
  g_exeDir = parentDirOf(exePathOfSelf());
  g_iniPath = g_exeDir + L"\\DeadToRightsLauncher.ini";
  bool localFound = false;
  std::wstring localRoot = findRoot(g_exeDir, localFound);
  g_projectFound = localFound;
  g_rootDir = localRoot;
  applyRootPaths(g_rootDir);
  g_status = L"Pronto para jogar";

  gd::GdiplusStartupInput gsi;
  ULONG_PTR token = 0;
  if (gd::GdiplusStartup(&token, &gsi, nullptr) != gd::Ok) return 1;

  parseTrophies();
  loadIni();
  // Prioridade: pasta local com jogo + executavel (portatil) > pasta salva no INI >
  // pasta local encontrada > busca nos discos fixos.
  bool localReady = localFound &&
                    (fileExists(localRoot + L"\\out\\build\\win-amd64\\Release\\DeadToRightsRecomp.exe") ||
                     hasEmbeddedRuntime()) &&
                    !gameDataRootFor(localRoot).empty();
  if (localReady) {
    applyRootPaths(localRoot);
    g_iniRoot = localRoot;
    g_projectFound = true;
    saveIni();
  } else {
    bool savedOk = false;
    if (!g_iniRoot.empty()) {
      std::wstring saved = normalizeRoot(g_iniRoot);
      if (!saved.empty()) {
        applyRootPaths(saved);
        g_projectFound = true;
        savedOk = true;
      }
    }
    if (!savedOk && localFound) {
      applyRootPaths(localRoot);
      g_projectFound = true;
    }
    if (!g_projectFound) {
      std::wstring found = findProjectOnDrives();
      if (!found.empty()) {
        applyRootPaths(found);
        g_iniRoot = found;
        g_projectFound = true;
        saveIni();
      }
    }
  }
  applyRootPaths(g_rootDir);
  bool freshToml = g_projectFound && !fileExists(g_tomlPath);
  bool migrateToml = g_projectFound && !freshToml && tomlNeedsGraphicsMigration(g_tomlPath);
  // So extrai o runtime/overlay embutidos quando ha um projeto/jogo identificado.
  bool embeddedOk = !g_projectFound || prepareEmbeddedRuntimeIfNeeded();
  if (freshToml && fileExists(g_tomlPath)) {
    // Primeira execucao: aplica o perfil recomendado para o hardware deste PC.
    loadSettings();
    applyRecommendedProfile();
  } else if (migrateToml && fileExists(g_tomlPath)) {
    // Atualizacao: acrescenta ui.video_mode_*/fullscreen_exclusive sem trocar o perfil atual.
    loadSettings();
    saveSettings();
  }
  bool overlayOk = !g_projectFound || ensureEmbeddedOverlay(g_overlayDir, nullptr);
  loadSettings();
  if (g_projectFound && overlayOk) syncOverlayPreference();
  buildUnlockWav();
  loadAssets();
  if (!g_projectFound) {
    g_status = L"Jogo n\u00e3o encontrado. Use Selecionar jogo para escolher a pasta.";
  } else if (!embeddedOk) {
    g_status = L"Falha ao extrair o jogo embutido.";
  } else if (!overlayOk) {
    g_status = L"Falha ao extrair o overlay de tradu\u00e7\u00e3o.";
  } else if (!fileExists(g_gameExe)) {
    g_status = !gameDataRootFor(g_rootDir).empty()
                   ? L"Jogo identificado, mas falta o execut\u00e1vel compilado."
                   : L"Execut\u00e1vel do jogo n\u00e3o encontrado em out\\build\\win-amd64\\Release.";
  } else if (gameDataRootFor(g_rootDir).empty()) {
    g_status = L"Coloque os arquivos do jogo em game\\ (falta Default.xex).";
  } else {
    g_status = L"Pronto para jogar \u2022 " + g_rootDir;
  }

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = wndProc;
  wc.hInstance = inst;
  wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(kResIcon));
  wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(kResIcon), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kClass;
  RegisterClassExW(&wc);

  DWORD exStyle = WS_EX_LAYERED | WS_EX_APPWINDOW;
  DWORD style = WS_POPUP;
  RECT wa = workArea();
  g_scale = normalScale();
  int cw = (int)lround(CW * g_scale), ch = (int)lround(CH * g_scale);
  g_winX = wa.left + ((wa.right - wa.left) - cw) / 2;
  g_winY = wa.top + ((wa.bottom - wa.top) - ch) / 2;

  g_hwnd = CreateWindowExW(exStyle, kClass, L"Dead to Rights: Retribution \u2014 Recomp PC",
                           style, g_winX, g_winY, cw, ch, nullptr, nullptr, inst, nullptr);
  if (!g_hwnd) {
    clearFontCache();
    gd::GdiplusShutdown(token);
    return 1;
  }
  ShowWindow(g_hwnd, SW_SHOW);
  UpdateWindow(g_hwnd);
  renderNow();

  MSG msg{};
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  g_surfaceGfx.reset();
  g_surface.reset();
  if (g_memDC) {
    if (g_oldBmp) SelectObject(g_memDC, g_oldBmp);
    DeleteDC(g_memDC);
    g_memDC = nullptr;
  }
  if (g_dib) {
    DeleteObject(g_dib);
    g_dib = nullptr;
  }
  // Fontes do cache sao objetos GDI+ e precisam ser liberadas antes de GdiplusShutdown;
  // caso contrario o destrutor estatico roda depois do desligamento do GDI+ e quebra ao sair.
  clearFontCache();
  delete g_baseImg;
  delete g_sheetImg;
  if (g_famSemi && g_famSemi != g_famUi) delete g_famSemi;
  delete g_famUi;
  gd::GdiplusShutdown(token);
  return 0;
}
