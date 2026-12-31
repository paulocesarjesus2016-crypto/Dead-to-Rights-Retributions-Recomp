// DeadToRightsLauncher - nucleo: utilitarios, TOML, configuracoes, trofeus, som e INI.
#include "common.h"

// -------------------------------------------------------------------------------------------------
// Estado global
// -------------------------------------------------------------------------------------------------
HINSTANCE g_inst = nullptr;
HWND g_hwnd = nullptr;
std::wstring g_exeDir;
std::wstring g_rootDir;
std::wstring g_gameDir;
std::wstring g_gameExe;
std::wstring g_tomlPath;
std::wstring g_iniPath;
std::wstring g_overlayDir;
std::wstring g_overlayToml;
std::wstring g_iniRoot;
int g_tab = 0;
bool g_modalAbout = false;
Settings g_set;
std::vector<Trophy> g_trophies;
std::set<int> g_unlocked;
int g_selectedTrophy = 0;
bool g_soundOn = true;
std::vector<uint8_t> g_unlockWav;
int g_hoverId = H_None;
int g_hoverParam = 0;
std::vector<Hit> g_hits;
double g_dpiScale = 1.0;
double g_scale = 1.0;
double g_offX = 0.0, g_offY = 0.0;
int g_curW = 1344, g_curH = 756;
gd::Bitmap* g_baseImg = nullptr;
gd::Bitmap* g_sheetImg = nullptr;
gd::FontFamily* g_famUi = nullptr;
gd::FontFamily* g_famSemi = nullptr;
bool g_semiOk = false;
std::wstring g_status;
int g_overlayFiles = 0;
bool g_overlayActive = false;
int g_overlayPref = -1;
bool g_maximized = false;
RECT g_savedRect{};

// -------------------------------------------------------------------------------------------------
// Utilitarios
// -------------------------------------------------------------------------------------------------
std::wstring trimWs(const std::wstring& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n')) ++a;
  while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n')) --b;
  return s.substr(a, b - a);
}

std::wstring lowerWs(std::wstring s) {
  for (auto& c : s) c = (wchar_t)towlower(c);
  return s;
}

std::wstring fromUtf8(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  if (n <= 0) return std::wstring();
  std::wstring w((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

std::string toUtf8(const std::wstring& s) {
  if (s.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
  if (n <= 0) return std::string();
  std::string o((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), o.data(), n, nullptr, nullptr);
  return o;
}

std::wstring fmtInt(long long v) {
  wchar_t buf[32];
  swprintf(buf, 32, L"%lld", v);
  return buf;
}

std::wstring fmtDouble(double v, int decimals) {
  wchar_t buf[64];
  if (decimals <= 0) swprintf(buf, 64, L"%.0f", v);
  else if (decimals == 1) swprintf(buf, 64, L"%.1f", v);
  else swprintf(buf, 64, L"%.2f", v);
  return buf;
}

bool readFileBytes(const std::wstring& path, std::string& out) {
  HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER sz{};
  if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || sz.QuadPart > (LONGLONG)256 * 1024 * 1024) {
    CloseHandle(h);
    return false;
  }
  out.resize((size_t)sz.QuadPart);
  size_t total = 0;
  bool ok = true;
  while (total < out.size()) {
    DWORD chunk = (DWORD)std::min<size_t>(out.size() - total, 1u << 20);
    DWORD rd = 0;
    if (!ReadFile(h, out.data() + total, chunk, &rd, nullptr) || rd == 0) {
      ok = false;
      break;
    }
    total += rd;
  }
  CloseHandle(h);
  return ok;
}

bool writeFileBytes(const std::wstring& path, const std::string& data) {
  HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  size_t total = 0;
  bool ok = true;
  while (total < data.size()) {
    DWORD chunk = (DWORD)std::min<size_t>(data.size() - total, 1u << 20);
    DWORD wr = 0;
    if (!WriteFile(h, data.data() + total, chunk, &wr, nullptr) || wr == 0) {
      ok = false;
      break;
    }
    total += wr;
  }
  CloseHandle(h);
  return ok;
}

bool fileExists(const std::wstring& path) {
  DWORD a = GetFileAttributesW(path.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::vector<uint8_t> loadResourceBytes(int id) {
  std::vector<uint8_t> out;
  HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(id), RT_RCDATA);
  if (!r) return out;
  DWORD sz = SizeofResource(g_inst, r);
  HGLOBAL h = LoadResource(g_inst, r);
  const void* p = h ? LockResource(h) : nullptr;
  if (!p || sz == 0) return out;
  out.assign((const uint8_t*)p, (const uint8_t*)p + sz);
  return out;
}

bool hasEmbeddedRuntime() {
  return FindResourceW(g_inst, MAKEINTRESOURCEW(kResRuntimeManifest), RT_RCDATA) != nullptr;
}

std::wstring embeddedRuntimeDir() {
  wchar_t buf[MAX_PATH] = {};
  DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
  std::wstring base;
  if (n > 0 && n < MAX_PATH) {
    base.assign(buf, n);
  } else {
    wchar_t folder[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, nullptr, 0,
                                   folder)))
      base = folder;
  }
  if (base.empty()) {
    wchar_t tmp[MAX_PATH] = {};
    DWORD m = GetTempPathW(MAX_PATH, tmp);
    if (m > 0 && m < MAX_PATH) base.assign(tmp, m);
  }
  while (!base.empty() && (base.back() == L'\\' || base.back() == L'/')) base.pop_back();
  return base + L"\\DeadToRightsRecomp\\runtime";
}

static bool writeResourceFile(int id, const std::wstring& path) {
  HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(id), RT_RCDATA);
  if (!r) return false;
  DWORD sz = SizeofResource(g_inst, r);
  HGLOBAL h = LoadResource(g_inst, r);
  const uint8_t* p = h ? (const uint8_t*)LockResource(h) : nullptr;
  if (!p) return false;
  std::wstring tmp = path + L".tmp";
  HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                         nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  size_t total = 0;
  bool ok = true;
  while (total < sz) {
    DWORD chunk = (DWORD)std::min<size_t>(sz - total, 4u << 20);
    DWORD wr = 0;
    if (!WriteFile(f, p + total, chunk, &wr, nullptr) || wr == 0) {
      ok = false;
      break;
    }
    total += wr;
  }
  CloseHandle(f);
  if (!ok) {
    DeleteFileW(tmp.c_str());
    return false;
  }
  if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    DeleteFileW(tmp.c_str());
    return false;
  }
  return true;
}

bool ensureEmbeddedRuntime(const std::wstring& dir, std::wstring* errPath) {
  if (!hasEmbeddedRuntime()) return true;
  int rc = SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
  DWORD attr = GetFileAttributesW(dir.c_str());
  if ((rc != ERROR_SUCCESS && rc != ERROR_ALREADY_EXISTS && rc != ERROR_FILE_EXISTS) ||
      attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
    if (errPath) *errPath = dir;
    return false;
  }
  std::vector<uint8_t> raw = loadResourceBytes(kResRuntimeManifest);
  if (raw.empty()) {
    if (errPath) *errPath = L"manifesto";
    return false;
  }
  std::wstring text = fromUtf8(std::string(raw.begin(), raw.end()));
  size_t start = 0;
  while (start < text.size()) {
    size_t pos = text.find(L'\n', start);
    std::wstring line = text.substr(start, pos == std::wstring::npos ? std::wstring::npos : pos - start);
    if (pos == std::wstring::npos) start = text.size();
    else start = pos + 1;
    line = trimWs(line);
    if (line.empty() || line[0] == L'#') continue;
    size_t bar = line.find(L'|');
    if (bar == std::wstring::npos) continue;
    int id = _wtoi(trimWs(line.substr(0, bar)).c_str());
    std::wstring name = trimWs(line.substr(bar + 1));
    if (id <= 0 || name.empty() || name == L"." || name == L".." ||
        name.find_first_of(L"\\/:") != std::wstring::npos) {
      if (errPath) *errPath = name;
      return false;
    }
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!r) {
      if (errPath) *errPath = name;
      return false;
    }
    DWORD sz = SizeofResource(g_inst, r);
    std::wstring path = dir + L"\\" + name;
    if (fileExists(path)) {
      // O TOML guarda as configuracoes do jogador: nunca sobrescrever.
      if (_wcsicmp(name.c_str(), L"DeadToRightsRecomp.toml") == 0) continue;
      WIN32_FILE_ATTRIBUTE_DATA fad{};
      if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad) &&
          fad.nFileSizeHigh == 0 && fad.nFileSizeLow == sz)
        continue;
    }
    if (!writeResourceFile(id, path)) {
      if (errPath) *errPath = path;
      return false;
    }
  }
  return true;
}

bool hasEmbeddedOverlay() {
  return FindResourceW(g_inst, MAKEINTRESOURCEW(kResOverlayManifest), RT_RCDATA) != nullptr;
}

static bool resourceEqualsFile(int id, const std::wstring& path) {
  std::vector<uint8_t> res = loadResourceBytes(id);
  if (res.empty()) return false;
  std::string cur;
  if (!readFileBytes(path, cur)) return false;
  return cur.size() == res.size() && memcmp(cur.data(), res.data(), res.size()) == 0;
}

// Extrai o overlay PT-BR embutido para <raiz>\traducao_ptbr\Packages\us.
// Compara o conteudo: arquivo ausente, antigo ou alterado e regravado com seguranca
// (.tmp + MoveFileEx); arquivo identico nao e tocado.
bool ensureEmbeddedOverlay(const std::wstring& overlayDir, std::wstring* errPath) {
  if (!hasEmbeddedOverlay()) return true;
  std::vector<uint8_t> raw = loadResourceBytes(kResOverlayManifest);
  if (raw.empty()) {
    if (errPath) *errPath = L"manifesto do overlay";
    return false;
  }
  std::wstring sub = overlayDir + L"\\Packages\\us";
  int rc = SHCreateDirectoryExW(nullptr, sub.c_str(), nullptr);
  DWORD attr = GetFileAttributesW(sub.c_str());
  if ((rc != ERROR_SUCCESS && rc != ERROR_ALREADY_EXISTS && rc != ERROR_FILE_EXISTS) ||
      attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
    if (errPath) *errPath = sub;
    return false;
  }
  std::wstring text = fromUtf8(std::string(raw.begin(), raw.end()));
  size_t start = 0;
  while (start < text.size()) {
    size_t pos = text.find(L'\n', start);
    std::wstring line = text.substr(start, pos == std::wstring::npos ? std::wstring::npos : pos - start);
    if (pos == std::wstring::npos) start = text.size();
    else start = pos + 1;
    line = trimWs(line);
    if (line.empty() || line[0] == L'#') continue;
    size_t bar = line.find(L'|');
    if (bar == std::wstring::npos) continue;
    int id = _wtoi(trimWs(line.substr(0, bar)).c_str());
    std::wstring name = trimWs(line.substr(bar + 1));
    if (id <= 0 || name.empty() || name == L"." || name == L".." ||
        name.find_first_of(L"\\/:") != std::wstring::npos) {
      if (errPath) *errPath = name;
      return false;
    }
    if (!FindResourceW(g_inst, MAKEINTRESOURCEW(id), RT_RCDATA)) {
      if (errPath) *errPath = name;
      return false;
    }
    std::wstring path = sub + L"\\" + name;
    if (fileExists(path) && resourceEqualsFile(id, path)) continue;
    if (!writeResourceFile(id, path)) {
      if (errPath) *errPath = path;
      return false;
    }
  }
  return true;
}

bool openWithShell(const std::wstring& path, const std::wstring& params) {
  HINSTANCE r = ShellExecuteW(nullptr, L"open", path.c_str(), params.empty() ? nullptr : params.c_str(),
                              nullptr, SW_SHOWNORMAL);
  return (INT_PTR)r > 32;
}

std::wstring exePathOfSelf() {
  std::wstring buf(1024, L'\0');
  for (;;) {
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), (DWORD)buf.size());
    if (n == 0) return std::wstring();
    if (n < buf.size() - 1) {
      buf.resize(n);
      return buf;
    }
    buf.resize(buf.size() * 2);
  }
}

static std::wstring parentDirOf(const std::wstring& path) {
  size_t p = path.find_last_of(L"\\/");
  return p == std::wstring::npos ? std::wstring() : path.substr(0, p);
}

// -------------------------------------------------------------------------------------------------
// TOML simples com preservacao de linhas
// -------------------------------------------------------------------------------------------------
static std::wstring stripTomlComment(const std::wstring& v) {
  bool inD = false, inS = false;
  for (size_t i = 0; i < v.size(); ++i) {
    wchar_t c = v[i];
    if (c == L'"' && !inS) {
      inD = !inD;
    } else if (c == L'\'' && !inD) {
      inS = !inS;
    } else if (c == L'\\' && inD && i + 1 < v.size()) {
      ++i;
    } else if (c == L'#' && !inD && !inS) {
      return v.substr(0, i);
    }
  }
  return v;
}

static std::wstring unquoteToml(const std::wstring& raw) {
  if (raw.size() >= 2 && ((raw.front() == L'"' && raw.back() == L'"') ||
                          (raw.front() == L'\'' && raw.back() == L'\''))) {
    wchar_t q = raw.front();
    std::wstring s = raw.substr(1, raw.size() - 2);
    if (q == L'\'') return s;
    std::wstring o;
    for (size_t i = 0; i < s.size(); ++i) {
      if (s[i] == L'\\' && i + 1 < s.size()) {
        wchar_t n = s[++i];
        if (n == L'n') o += L'\n';
        else if (n == L't') o += L'\t';
        else if (n == L'r') o += L'\r';
        else o += n;
      } else {
        o += s[i];
      }
    }
    return o;
  }
  return raw;
}

static std::wstring quoteToml(const std::wstring& s) {
  std::wstring o = L"\"";
  for (wchar_t c : s) {
    if (c == L'\\') o += L"\\\\";
    else if (c == L'"') o += L"\\\"";
    else if (c == L'\n') o += L"\\n";
    else if (c == L'\r') o += L"\\r";
    else o += c;
  }
  o += L"\"";
  return o;
}

bool TomlFile::load(const std::wstring& p) {
  path = p;
  lines.clear();
  std::string bytes;
  if (!readFileBytes(p, bytes)) return false;
  if (bytes.size() >= 3 && (unsigned char)bytes[0] == 0xEF && (unsigned char)bytes[1] == 0xBB &&
      (unsigned char)bytes[2] == 0xBF) {
    bytes.erase(0, 3);
  }
  std::wstring w = fromUtf8(bytes);
  size_t start = 0;
  while (start <= w.size()) {
    size_t pos = w.find(L'\n', start);
    std::wstring ln = (pos == std::wstring::npos) ? w.substr(start) : w.substr(start, pos - start);
    if (!ln.empty() && ln.back() == L'\r') ln.pop_back();
    lines.push_back(ln);
    if (pos == std::wstring::npos) break;
    start = pos + 1;
  }
  if (!lines.empty() && lines.back().empty()) lines.pop_back();
  return true;
}

bool TomlFile::save() {
  std::wstring parent = parentDirOf(path);
  if (!parent.empty()) SHCreateDirectoryExW(nullptr, parent.c_str(), nullptr);
  std::wstring w;
  for (size_t i = 0; i < lines.size(); ++i) {
    w += lines[i];
    w += L"\r\n";
  }
  std::string bytes = toUtf8(w);
  std::wstring tmp = path + L".tmp";
  if (writeFileBytes(tmp, bytes)) {
    if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
      return true;
    DeleteFileW(tmp.c_str());
  }
  return writeFileBytes(path, bytes);
}

int TomlFile::findValueLine(const std::wstring& section, const std::wstring& key,
                            size_t* valPos) const {
  std::wstring cur;
  for (size_t i = 0; i < lines.size(); ++i) {
    std::wstring t = trimWs(lines[i]);
    if (t.empty() || t[0] == L'#') continue;
    if (t[0] == L'[') {
      size_t close = t.find(L']');
      if (close != std::wstring::npos) cur = trimWs(t.substr(1, close - 1));
      continue;
    }
    if (cur != section) continue;
    size_t eq = t.find(L'=');
    if (eq == std::wstring::npos) continue;
    if (trimWs(t.substr(0, eq)) != key) continue;
    if (valPos) {
      size_t rawEq = lines[i].find(L'=');
      *valPos = rawEq == std::wstring::npos ? 0 : rawEq + 1;
    }
    return (int)i;
  }
  return -1;
}

bool TomlFile::getRaw(const std::wstring& section, const std::wstring& key, std::wstring& out) const {
  size_t vp = 0;
  int idx = findValueLine(section, key, &vp);
  if (idx < 0) return false;
  std::wstring val = lines[(size_t)idx].substr(vp);
  out = trimWs(stripTomlComment(val));
  return true;
}

void TomlFile::setValue(const std::wstring& section, const std::wstring& key,
                        const std::wstring& formatted) {
  size_t vp = 0;
  int idx = findValueLine(section, key, &vp);
  if (idx >= 0) {
    lines[(size_t)idx] = lines[(size_t)idx].substr(0, vp) + L" " + formatted;
    return;
  }
  // Encontra a secao e insere depois da ultima linha nao vazia dela.
  std::wstring hdr = L"[" + section + L"]";
  for (size_t i = 0; i < lines.size(); ++i) {
    if (trimWs(lines[i]) == hdr) {
      size_t insertAt = i + 1;
      for (size_t j = i + 1; j < lines.size(); ++j) {
        std::wstring t = trimWs(lines[j]);
        if (!t.empty() && t[0] == L'[') break;
        if (!t.empty()) insertAt = j + 1;
      }
      lines.insert(lines.begin() + (ptrdiff_t)insertAt, key + L" = " + formatted);
      return;
    }
  }
  if (!lines.empty() && !trimWs(lines.back()).empty()) lines.push_back(L"");
  lines.push_back(hdr);
  lines.push_back(key + L" = " + formatted);
}

bool TomlFile::getBool(const std::wstring& section, const std::wstring& key, bool def) const {
  std::wstring raw;
  if (!getRaw(section, key, raw)) return def;
  std::wstring v = lowerWs(raw);
  if (v == L"true") return true;
  if (v == L"false") return false;
  return def;
}

double TomlFile::getDouble(const std::wstring& section, const std::wstring& key, double def) const {
  std::wstring raw;
  if (!getRaw(section, key, raw)) return def;
  wchar_t* end = nullptr;
  double v = wcstod(raw.c_str(), &end);
  if (end == raw.c_str()) return def;
  return v;
}

int TomlFile::getInt(const std::wstring& section, const std::wstring& key, int def) const {
  std::wstring raw;
  if (!getRaw(section, key, raw)) return def;
  wchar_t* end = nullptr;
  long v = wcstol(raw.c_str(), &end, 10);
  if (end == raw.c_str()) return def;
  return (int)v;
}

std::wstring TomlFile::getString(const std::wstring& section, const std::wstring& key,
                                 const std::wstring& def) const {
  std::wstring raw;
  if (!getRaw(section, key, raw)) return def;
  return unquoteToml(raw);
}

// -------------------------------------------------------------------------------------------------
// Configuracoes
// -------------------------------------------------------------------------------------------------
static const std::vector<std::wstring> kResOpts = {L"960x540",  L"1280x720",  L"1366x768",
                                                   L"1600x900", L"1920x1080", L"2560x1440",
                                                   L"3840x2160"};
static const std::vector<std::wstring> kAspectOpts = {L"16:9", L"16:10", L"21:9", L"32:9",
                                                      L"4:3",  L"5:4",   L"3:2",  L"stretch"};
static const std::vector<std::wstring> kDriverOpts = {L"any", L"d3d12", L"vulkan", L"null"};
static const std::vector<int> kFpsOpts = {0, 30, 60, 75, 90, 120, 144, 165, 240, 360};
static const std::vector<int> kAnisoOpts = {-1, 0, 1, 2, 3, 4, 5};

// -------------------------------------------------------------------------------------------------
// Resolucao (ate 4K) e limite de escala interna (nunca passa de 3840x2160)
// -------------------------------------------------------------------------------------------------
static bool parseWxH(const std::wstring& s, int& w, int& h) {
  std::wstring t = lowerWs(trimWs(s));
  size_t x = t.find(L'x');
  if (x == std::wstring::npos || x == 0 || x + 1 >= t.size()) return false;
  wchar_t* endA = nullptr;
  wchar_t* endB = nullptr;
  long a = wcstol(t.substr(0, x).c_str(), &endA, 10);
  long b = wcstol(t.substr(x + 1).c_str(), &endB, 10);
  if (!endA || *endA != 0 || !endB || *endB != 0) return false;
  if (a < 640 || b < 480 || a > 4095 || b > 4095) return false;
  w = (int)a;
  h = (int)b;
  return true;
}

void currentResolution(int& w, int& h) {
  if (!trimWs(g_set.resolution).empty() && parseWxH(g_set.resolution, w, h)) return;
  w = std::clamp(g_set.video_w, 640, 4095);
  h = std::clamp(g_set.video_h, 480, 4095);
}

int maxScaleFor(int w, int h) {
  if (w <= 0 || h <= 0) return 1;
  int m = std::min(3840 / w, 2160 / h);
  return std::clamp(m, 1, 4);
}

void setResolution(int w, int h) {
  w = std::clamp(w, 640, 4095);
  h = std::clamp(h, 480, 4095);
  g_set.resolution = fmtInt(w) + L"x" + fmtInt(h);
  g_set.video_w = w;
  g_set.video_h = h;
  int ms = maxScaleFor(w, h);
  g_set.res_scale_x = std::clamp(g_set.res_scale_x, 1, ms);
  g_set.res_scale_y = g_set.res_scale_x;
}

// -------------------------------------------------------------------------------------------------
// Deteccao de hardware (Win32 puro, sem WMI): CPU, RAM, GPU/VRAM e modos da tela
// -------------------------------------------------------------------------------------------------
static HardwareInfo g_hw;
static bool g_hwReady = false;

static std::wstring regString(HKEY root, const wchar_t* sub, const wchar_t* name) {
  wchar_t buf[512] = {};
  DWORD sz = sizeof(buf);
  DWORD type = 0;
  if (RegGetValueW(root, sub, name, RRF_RT_REG_SZ, &type, buf, &sz) == ERROR_SUCCESS) {
    buf[511] = 0;
    return trimWs(buf);
  }
  return L"";
}

static bool nameHas(const std::wstring& lower, const wchar_t* key) {
  return lower.find(key) != std::wstring::npos;
}

void refreshHardwareInfo() {
  HardwareInfo hw;
  SYSTEM_INFO si{};
  GetNativeSystemInfo(&si);
  hw.cpuCores = (int)si.dwNumberOfProcessors;
  hw.cpuName = regString(HKEY_LOCAL_MACHINE,
                         L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                         L"ProcessorNameString");
  MEMORYSTATUSEX ms{};
  ms.dwLength = sizeof(ms);
  if (GlobalMemoryStatusEx(&ms)) hw.ramMB = ms.ullTotalPhys / (1024ull * 1024ull);

  // Adaptadores de video da classe Display no registro; prefere o de maior VRAM dedicada.
  const wchar_t* kDisplayClass =
      L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}";
  HKEY hClass = nullptr;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kDisplayClass, 0, KEY_READ, &hClass) == ERROR_SUCCESS) {
    for (DWORD idx = 0; idx < 16; ++idx) {
      wchar_t sub[24];
      swprintf(sub, 24, L"%04u", idx);
      HKEY hSub = nullptr;
      if (RegOpenKeyExW(hClass, sub, 0, KEY_READ, &hSub) != ERROR_SUCCESS) continue;
      std::wstring desc;
      wchar_t buf[512] = {};
      DWORD sz = sizeof(buf);
      DWORD type = 0;
      if (RegQueryValueExW(hSub, L"DriverDesc", nullptr, &type, (LPBYTE)buf, &sz) == ERROR_SUCCESS &&
          type == REG_SZ) {
        buf[511] = 0;
        desc = trimWs(buf);
      }
      unsigned long long vram = 0;
      sz = 0;
      if (RegQueryValueExW(hSub, L"HardwareInformation.qwMemorySize", nullptr, &type, nullptr,
                           &sz) == ERROR_SUCCESS &&
          (type == REG_QWORD || type == REG_BINARY) && sz >= 4 && sz <= 8) {
        uint8_t raw[8] = {};
        DWORD got = sz;
        if (RegQueryValueExW(hSub, L"HardwareInformation.qwMemorySize", nullptr, &type, raw,
                             &got) == ERROR_SUCCESS) {
          for (DWORD b = 0; b < got && b < 8; ++b) vram |= (unsigned long long)raw[b] << (8 * b);
        }
      }
      RegCloseKey(hSub);
      if (desc.empty()) continue;
      std::wstring low = lowerWs(desc);
      if (nameHas(low, L"microsoft basic") || nameHas(low, L"remote display") ||
          nameHas(low, L"virtual") || nameHas(low, L"mirror"))
        continue;
      bool curIntegrated = (nameHas(low, L"intel") && !nameHas(low, L"arc")) ||
                           nameHas(low, L"uhd graphics") || nameHas(low, L"hd graphics") ||
                           nameHas(low, L"iris") || nameHas(low, L"radeon(tm) graphics") ||
                           nameHas(low, L"radeon graphics") || nameHas(low, L"vega");
      if (nameHas(low, L"geforce") || nameHas(low, L"rtx") || nameHas(low, L"gtx") ||
          nameHas(low, L"radeon rx") || nameHas(low, L"radeon pro") || nameHas(low, L"arc"))
        curIntegrated = false;
      unsigned long long curVramMB = vram / (1024ull * 1024ull);
      unsigned long long bestScore = hw.gpuName.empty() || hw.gpuIntegrated ? 0 : hw.vramMB;
      unsigned long long curScore = curIntegrated ? 0 : curVramMB;
      if (hw.gpuName.empty() || curScore > bestScore ||
          (hw.gpuIntegrated && !curIntegrated)) {
        hw.gpuName = desc;
        hw.vramMB = curVramMB;
        hw.gpuIntegrated = curIntegrated;
      }
    }
    RegCloseKey(hClass);
  }
  if (hw.gpuName.empty()) {
    DISPLAY_DEVICEW dd{};
    dd.cb = sizeof(dd);
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dd, 0); ++i) {
      if ((dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) &&
          !(dd.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER)) {
        hw.gpuName = trimWs(dd.DeviceString);
        break;
      }
    }
  }

  DEVMODEW dm{};
  dm.dmSize = sizeof(dm);
  if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm)) {
    hw.screenW = (int)dm.dmPelsWidth;
    hw.screenH = (int)dm.dmPelsHeight;
    hw.screenHz = (int)dm.dmDisplayFrequency;
    if (hw.screenHz < 24) hw.screenHz = 60;
  }
  if (hw.screenW <= 0 || hw.screenH <= 0) {
    hw.screenW = GetSystemMetrics(SM_CXSCREEN);
    hw.screenH = GetSystemMetrics(SM_CYSCREEN);
    hw.screenHz = 60;
  }
  hw.maxW = hw.screenW;
  hw.maxH = hw.screenH;
  for (DWORD i = 0; i < 4096; ++i) {
    DEVMODEW m{};
    m.dmSize = sizeof(m);
    if (!EnumDisplaySettingsW(nullptr, i, &m)) break;
    int w = (int)m.dmPelsWidth, h = (int)m.dmPelsHeight;
    if (w < 640 || h < 480 || w > 3840 || h > 2160) continue;
    if ((long long)w * h > (long long)hw.maxW * hw.maxH) {
      hw.maxW = w;
      hw.maxH = h;
    }
  }
  hw.maxW = std::clamp(hw.maxW, 640, 3840);
  hw.maxH = std::clamp(hw.maxH, 480, 2160);
  g_hw = hw;
  g_hwReady = true;
}

const HardwareInfo& hardwareInfo() {
  if (!g_hwReady) refreshHardwareInfo();
  return g_hw;
}

std::wstring hardwareSummary() {
  const HardwareInfo& hw = hardwareInfo();
  std::wstring s = fmtInt(hw.cpuCores) + L" n\u00facleos \u2022 ";
  if (hw.ramMB > 0) {
    unsigned long long gb = (hw.ramMB + 512) / 1024;
    s += fmtInt((long long)gb) + L" GB RAM \u2022 ";
  }
  s += hw.gpuName.empty() ? L"GPU n\u00e3o identificada" : hw.gpuName;
  if (hw.vramMB > 0 && !hw.gpuIntegrated) {
    unsigned long long gb = (hw.vramMB + 512) / 1024;
    s += L" (" + fmtInt((long long)gb) + L" GB)";
  } else if (hw.gpuIntegrated) {
    s += L" (integrada)";
  }
  s += L" \u2022 Tela " + fmtInt(hw.screenW) + L"x" + fmtInt(hw.screenH) + L" @ " +
       fmtInt(hw.screenHz) + L" Hz";
  return s;
}

int recommendedTier() {
  const HardwareInfo& hw = hardwareInfo();
  if (hw.gpuName.empty()) return (hw.ramMB >= 16384 && hw.cpuCores >= 8) ? 1 : 0;
  std::wstring low = lowerWs(hw.gpuName);
  int tier = 0;
  if (hw.gpuIntegrated) {
    bool strongI = nameHas(low, L"iris xe") || nameHas(low, L"arc") || nameHas(low, L"780m") ||
                   nameHas(low, L"680m") || nameHas(low, L"vega 8") || nameHas(low, L"vega 7");
    tier = (strongI && hw.ramMB >= 8192 && hw.cpuCores >= 4) ? 1 : 0;
  } else {
    if (hw.vramMB >= 6000) tier = 3;
    else if (hw.vramMB >= 3000) tier = 2;
    else if (hw.vramMB >= 1500) tier = 1;
    else if (nameHas(low, L"geforce") || nameHas(low, L"rtx") || nameHas(low, L"gtx") ||
             nameHas(low, L"radeon rx") || nameHas(low, L"arc"))
      tier = 1;
    if (tier > 0 && (hw.ramMB < 8192 || hw.cpuCores <= 2)) --tier;
  }
  return tier;
}

std::wstring presetDisplayName(int tier) {
  switch (std::clamp(tier, 0, 3)) {
    case 0: return L"Desempenho";
    case 1: return L"Equilibrado";
    case 2: return L"Qualidade";
    default: return L"Ultra";
  }
}

static void pickTierResolution(int tier, int& w, int& h) {
  const HardwareInfo& hw = hardwareInfo();
  int capW = 1280, capH = 720;
  if (tier == 1) { capW = 1920; capH = 1080; }
  else if (tier == 2) { capW = 2560; capH = 1440; }
  else if (tier >= 3) { capW = 3840; capH = 2160; }
  int limW = hw.maxW > 0 ? std::min(hw.maxW, capW) : capW;
  int limH = hw.maxH > 0 ? std::min(hw.maxH, capH) : capH;
  static const int kStd[][2] = {{3840, 2160}, {2560, 1440}, {1920, 1080}, {1600, 900},
                                {1366, 768},  {1280, 720},  {960, 540}};
  for (const auto& s : kStd) {
    if (s[0] <= limW && s[1] <= limH) {
      w = s[0];
      h = s[1];
      return;
    }
  }
  w = limW >= 640 ? limW : 1280;
  h = limH >= 480 ? limH : 720;
}

std::wstring recommendedPresetSummary() {
  int tier = recommendedTier();
  int w = 1280, h = 720;
  pickTierResolution(tier, w, h);
  std::wstring s = presetDisplayName(tier) + L" \u2022 " + fmtInt(w) + L"x" + fmtInt(h);
  if (w == 3840 && h == 2160) s += L" (4K)";
  if (tier == 0) s += L" \u2022 sem AA";
  else if (tier == 1) s += L" \u2022 aniso 4x";
  else if (tier == 2) s += L" \u2022 aniso 8x";
  else s += L" \u2022 aniso 16x";
  return s;
}

void applyPreset(int tier, bool save) {
  tier = std::clamp(tier, 0, 3);
  int w = 1280, h = 720;
  pickTierResolution(tier, w, h);
  g_set.fullscreen = true;
  g_set.fullscreen_exclusive = false;
  setResolution(w, h);
  g_set.video_hz = 60.0;
  g_set.vsync = true;
  g_set.frame_limit = 60.0;
  g_set.vblank_rate = 0.0;
  g_set.res_scale_x = 1;
  g_set.res_scale_y = 1;
  g_set.anisotropic = tier == 0 ? 0 : (tier == 1 ? 3 : (tier == 2 ? 4 : 5));
  g_set.msaa2x = false;
  g_set.async_shaders = tier > 0;
  g_set.half_pixel = tier > 0;
  g_set.allow_tearing = false;
  if (save) saveSettings();
}

void applyRecommendedProfile() {
  int tier = recommendedTier();
  applyPreset(tier, true);
  int w = 0, h = 0;
  currentResolution(w, h);
  g_status = L"Otimizado para este PC: " + presetDisplayName(tier) + L" \u2022 " + fmtInt(w) +
             L"x" + fmtInt(h) + L" (reinicie o jogo).";
}

// O jogo so traz os pacotes de idioma e/f/it/uk/us. Com user_language = 9 (ou 0
// em Windows pt-BR, que resolve para 9) o titulo procura Packages\pg, que nao
// existe, e o overlay PT-BR (Packages\us) nunca e lido. Fixa 1 (English/US) e
// grava de volta no TOML quando o valor antigo era outro.
void ensureBaseLanguage() {
  if (g_set.user_language == 1) return;
  g_set.user_language = 1;
  TomlFile tf;
  if (tf.load(g_tomlPath)) {
    tf.setValue(L"runtime.kernel", L"user_language", L"1");
    tf.save();
  }
}

void loadSettings() {
  g_set = Settings();
  TomlFile tf;
  if (!tf.load(g_tomlPath)) {
    refreshOverlayInfo();
    return;
  }
  g_set.fullscreen = tf.getBool(L"ui", L"fullscreen", g_set.fullscreen);
  g_set.fullscreen_exclusive =
      tf.getBool(L"ui", L"fullscreen_exclusive", g_set.fullscreen_exclusive);
  g_set.resolution = tf.getString(L"ui", L"resolution", g_set.resolution);
  g_set.video_w = tf.getInt(L"ui", L"video_mode_width", g_set.video_w);
  g_set.video_h = tf.getInt(L"ui", L"video_mode_height", g_set.video_h);
  g_set.video_hz = tf.getDouble(L"ui", L"video_mode_refresh_rate", g_set.video_hz);
  if (g_set.video_w < 640 || g_set.video_w > 4095) g_set.video_w = 1280;
  if (g_set.video_h < 480 || g_set.video_h > 4095) g_set.video_h = 720;
  if (g_set.video_hz < 24.0 || g_set.video_hz > 240.0) g_set.video_hz = 60.0;
  {
    int rw = 0, rh = 0;
    if (parseWxH(g_set.resolution, rw, rh)) {
      g_set.video_w = rw;
      g_set.video_h = rh;
    }
    int ms = maxScaleFor(g_set.video_w, g_set.video_h);
    if (g_set.res_scale_x < 1) g_set.res_scale_x = 1;
    if (g_set.res_scale_y < 1) g_set.res_scale_y = 1;
    if (g_set.res_scale_x > ms) g_set.res_scale_x = ms;
    if (g_set.res_scale_y > ms) g_set.res_scale_y = ms;
  }
  g_set.aspect = tf.getString(L"ui", L"aspect_ratio", g_set.aspect);
  g_set.driver = tf.getString(L"gpu", L"driver", g_set.driver);
  g_set.vsync = tf.getBool(L"gpu", L"vsync", g_set.vsync);
  g_set.frame_limit = tf.getDouble(L"gpu", L"frame_limit", g_set.frame_limit);
  g_set.vblank_rate = tf.getDouble(L"gpu", L"vblank_rate", g_set.vblank_rate);
  g_set.res_scale_x = tf.getInt(L"gpu", L"resolution_scale_x", g_set.res_scale_x);
  g_set.res_scale_y = tf.getInt(L"gpu", L"resolution_scale_y", g_set.res_scale_y);
  g_set.anisotropic = tf.getInt(L"gpu", L"anisotropic_override", g_set.anisotropic);
  g_set.msaa2x = tf.getBool(L"gpu.xenos", L"native_2x_msaa", g_set.msaa2x);
  g_set.async_shaders =
      tf.getBool(L"gpu.xenos", L"async_shader_compilation", g_set.async_shaders);
  g_set.half_pixel = tf.getBool(L"gpu.xenos", L"half_pixel_offset", g_set.half_pixel);
  g_set.allow_tearing = tf.getBool(L"gpu.d3d12", L"allow_tearing", g_set.allow_tearing);
  g_set.mnk_mode = tf.getBool(L"hid", L"mnk_mode", g_set.mnk_mode);
  g_set.mnk_mouse = tf.getBool(L"hid", L"mnk_mouse", g_set.mnk_mouse);
  g_set.mnk_passthrough = tf.getBool(L"hid", L"mnk_passthrough", g_set.mnk_passthrough);
  g_set.vibration = tf.getBool(L"hid", L"vibration", g_set.vibration);
  g_set.sensitivity = tf.getDouble(L"hid", L"mnk_sensitivity", g_set.sensitivity);
  g_set.deadzone_l = tf.getDouble(L"hid", L"left_stick_deadzone", g_set.deadzone_l);
  g_set.deadzone_r = tf.getDouble(L"hid", L"right_stick_deadzone", g_set.deadzone_r);
  g_set.user_language = tf.getInt(L"runtime.kernel", L"user_language", g_set.user_language);
  g_set.overlay = tf.getString(L"title", L"game_vfs_overlay", g_set.overlay);
  if (g_set.sensitivity < 0.01) g_set.sensitivity = 0.05;
  if (g_set.sensitivity > 5.0) g_set.sensitivity = 5.0;
  g_set.deadzone_l = std::clamp(g_set.deadzone_l, 0.0, 0.50);
  g_set.deadzone_r = std::clamp(g_set.deadzone_r, 0.0, 0.50);
  ensureBaseLanguage();
  refreshOverlayInfo();
}

bool saveSettings() {
  TomlFile tf;
  tf.load(g_tomlPath);
  auto b = [](bool v) { return v ? std::wstring(L"true") : std::wstring(L"false"); };
  {
    int rw = 0, rh = 0;
    if (parseWxH(g_set.resolution, rw, rh)) {
      g_set.video_w = rw;
      g_set.video_h = rh;
    }
    int ms = maxScaleFor(g_set.video_w, g_set.video_h);
    g_set.res_scale_x = std::clamp(g_set.res_scale_x, 1, ms);
    g_set.res_scale_y = std::clamp(g_set.res_scale_y, 1, ms);
  }
  tf.setValue(L"ui", L"fullscreen", b(g_set.fullscreen));
  tf.setValue(L"ui", L"fullscreen_exclusive", b(g_set.fullscreen_exclusive));
  tf.setValue(L"ui", L"resolution", quoteToml(g_set.resolution));
  tf.setValue(L"ui", L"video_mode_width", fmtInt(g_set.video_w));
  tf.setValue(L"ui", L"video_mode_height", fmtInt(g_set.video_h));
  tf.setValue(L"ui", L"video_mode_refresh_rate", fmtDouble(g_set.video_hz, 1));
  tf.setValue(L"ui", L"aspect_ratio", quoteToml(g_set.aspect));
  tf.setValue(L"gpu", L"driver", quoteToml(g_set.driver));
  tf.setValue(L"gpu", L"vsync", b(g_set.vsync));
  tf.setValue(L"gpu", L"frame_limit", fmtDouble(g_set.frame_limit, 1));
  tf.setValue(L"gpu", L"vblank_rate", fmtDouble(g_set.vblank_rate, 1));
  tf.setValue(L"gpu", L"resolution_scale_x", fmtInt(g_set.res_scale_x));
  tf.setValue(L"gpu", L"resolution_scale_y", fmtInt(g_set.res_scale_y));
  tf.setValue(L"gpu", L"anisotropic_override", fmtInt(g_set.anisotropic));
  tf.setValue(L"gpu.xenos", L"native_2x_msaa", b(g_set.msaa2x));
  tf.setValue(L"gpu.xenos", L"async_shader_compilation", b(g_set.async_shaders));
  tf.setValue(L"gpu.xenos", L"half_pixel_offset", b(g_set.half_pixel));
  tf.setValue(L"gpu.d3d12", L"allow_tearing", b(g_set.allow_tearing));
  tf.setValue(L"hid", L"mnk_mode", b(g_set.mnk_mode));
  tf.setValue(L"hid", L"mnk_mouse", b(g_set.mnk_mouse));
  tf.setValue(L"hid", L"mnk_passthrough", b(g_set.mnk_passthrough));
  tf.setValue(L"hid", L"mnk_sensitivity", fmtDouble(g_set.sensitivity, 2));
  tf.setValue(L"hid", L"vibration", b(g_set.vibration));
  tf.setValue(L"hid", L"left_stick_deadzone", fmtDouble(g_set.deadzone_l, 2));
  tf.setValue(L"hid", L"right_stick_deadzone", fmtDouble(g_set.deadzone_r, 2));
  tf.setValue(L"runtime.kernel", L"user_language", fmtInt(g_set.user_language));
  tf.setValue(L"title", L"game_vfs_overlay", quoteToml(g_set.overlay));
  bool ok = tf.save();
  g_status = ok ? L"Configurações salvas em DeadToRightsRecomp.toml"
                : L"Falha ao salvar DeadToRightsRecomp.toml";
  return ok;
}

void applyLowProfile() {
  g_set.fullscreen = true;
  g_set.fullscreen_exclusive = false;
  g_set.video_hz = 60.0;
  setResolution(1280, 720);
  g_set.vsync = true;
  g_set.frame_limit = 60.0;
  g_set.vblank_rate = 0.0;
  g_set.res_scale_x = 1;
  g_set.res_scale_y = 1;
  g_set.anisotropic = 0;
  g_set.msaa2x = false;
  g_set.async_shaders = false;
  g_set.half_pixel = false;
  g_set.allow_tearing = false;
  saveSettings();
  g_status = L"Perfil de baixo consumo (720p) aplicado e salvo.";
}

void resetInputDefaults() {
  g_set.mnk_mode = false;
  g_set.mnk_mouse = false;
  g_set.mnk_passthrough = false;
  g_set.vibration = true;
  g_set.sensitivity = 1.0;
  g_set.deadzone_l = 0.0;
  g_set.deadzone_r = 0.0;
  saveSettings();
  g_status = L"Controles restaurados para os padrões.";
}

bool settingIsToggle(SId id) {
  switch (id) {
    case S_Fullscreen:
    case S_Exclusive:
    case S_VSync:
    case S_Msaa:
    case S_Async:
    case S_HalfPixel:
    case S_Tearing:
    case S_MnkMode:
    case S_MnkMouse:
    case S_MnkPassthrough:
    case S_Vibration:
      return true;
    default:
      return false;
  }
}

bool settingBool(SId id) {
  switch (id) {
    case S_Fullscreen: return g_set.fullscreen;
    case S_Exclusive: return g_set.fullscreen_exclusive;
    case S_VSync: return g_set.vsync;
    case S_Msaa: return g_set.msaa2x;
    case S_Async: return g_set.async_shaders;
    case S_HalfPixel: return g_set.half_pixel;
    case S_Tearing: return g_set.allow_tearing;
    case S_MnkMode: return g_set.mnk_mode;
    case S_MnkMouse: return g_set.mnk_mouse;
    case S_MnkPassthrough: return g_set.mnk_passthrough;
    case S_Vibration: return g_set.vibration;
    default: return false;
  }
}

void toggleSetting(SId id) {
  switch (id) {
    case S_Fullscreen: g_set.fullscreen = !g_set.fullscreen; break;
    case S_Exclusive: g_set.fullscreen_exclusive = !g_set.fullscreen_exclusive; break;
    case S_VSync: g_set.vsync = !g_set.vsync; break;
    case S_Msaa: g_set.msaa2x = !g_set.msaa2x; break;
    case S_Async: g_set.async_shaders = !g_set.async_shaders; break;
    case S_HalfPixel: g_set.half_pixel = !g_set.half_pixel; break;
    case S_Tearing: g_set.allow_tearing = !g_set.allow_tearing; break;
    case S_MnkMode: g_set.mnk_mode = !g_set.mnk_mode; break;
    case S_MnkMouse: g_set.mnk_mouse = !g_set.mnk_mouse; break;
    case S_MnkPassthrough: g_set.mnk_passthrough = !g_set.mnk_passthrough; break;
    case S_Vibration: g_set.vibration = !g_set.vibration; break;
    default: return;
  }
  saveSettings();
}

static void cycleStringOpt(std::wstring& v, const std::vector<std::wstring>& opts, int dir) {
  int n = (int)opts.size();
  int idx = -1;
  for (int i = 0; i < n; ++i) {
    if (lowerWs(opts[(size_t)i]) == lowerWs(v)) {
      idx = i;
      break;
    }
  }
  if (idx < 0) idx = 0;
  else idx = (idx + (dir >= 0 ? 1 : n - 1)) % n;
  v = opts[(size_t)idx];
}

static void cycleIntOpt(int& v, const std::vector<int>& opts, int dir) {
  int n = (int)opts.size();
  int idx = -1;
  for (int i = 0; i < n; ++i) {
    if (opts[(size_t)i] == v) {
      idx = i;
      break;
    }
  }
  if (idx < 0) {
    idx = 0;
    for (int i = 0; i < n; ++i) {
      if (opts[(size_t)i] >= v) {
        idx = i;
        break;
      }
      idx = i;
    }
  } else {
    idx = std::clamp(idx + (dir >= 0 ? 1 : -1), 0, n - 1);
  }
  v = opts[(size_t)idx];
}

void cycleSetting(SId id, int dir) {
  switch (id) {
    case S_Resolution: {
      int cw = 0, ch = 0;
      currentResolution(cw, ch);
      std::wstring cur = fmtInt(cw) + L"x" + fmtInt(ch);
      int n = (int)kResOpts.size();
      int idx = -1;
      for (int i = 0; i < n; ++i) {
        if (lowerWs(kResOpts[(size_t)i]) == lowerWs(cur)) {
          idx = i;
          break;
        }
      }
      if (idx < 0) idx = dir >= 0 ? 0 : n - 1;
      else idx = (idx + (dir >= 0 ? 1 : n - 1)) % n;
      int nw = 0, nh = 0;
      if (parseWxH(kResOpts[(size_t)idx], nw, nh)) setResolution(nw, nh);
      break;
    }
    case S_Aspect: cycleStringOpt(g_set.aspect, kAspectOpts, dir); break;
    case S_Driver: cycleStringOpt(g_set.driver, kDriverOpts, dir); break;
    case S_Fps: {
      int v = (int)llround(g_set.frame_limit);
      cycleIntOpt(v, kFpsOpts, dir);
      g_set.frame_limit = (double)v;
      break;
    }
    case S_Scale: {
      int cw = 0, ch = 0;
      currentResolution(cw, ch);
      int ms = maxScaleFor(cw, ch);
      int v = std::clamp(g_set.res_scale_x, 1, ms);
      v += dir >= 0 ? 1 : -1;
      if (v > ms) v = 1;
      if (v < 1) v = ms;
      g_set.res_scale_x = v;
      g_set.res_scale_y = v;
      break;
    }
    case S_Aniso: cycleIntOpt(g_set.anisotropic, kAnisoOpts, dir); break;
    default: return;
  }
  saveSettings();
}

void stepSetting(SId id, int dir) {
  double d = dir >= 0 ? 1.0 : -1.0;
  switch (id) {
    case S_Fps: {
      int v = (int)llround(g_set.frame_limit);
      cycleIntOpt(v, kFpsOpts, dir);
      g_set.frame_limit = (double)v;
      break;
    }
    case S_Scale: {
      int cw = 0, ch = 0;
      currentResolution(cw, ch);
      int ms = maxScaleFor(cw, ch);
      int v = std::clamp(g_set.res_scale_x + dir, 1, ms);
      g_set.res_scale_x = v;
      g_set.res_scale_y = v;
      break;
    }
    case S_Aniso: {
      int v = std::clamp(g_set.anisotropic + dir, -1, 5);
      g_set.anisotropic = v;
      break;
    }
    case S_Sensitivity:
      g_set.sensitivity = std::clamp(std::round((g_set.sensitivity + 0.05 * d) * 100.0) / 100.0, 0.05, 5.0);
      break;
    case S_DeadL:
      g_set.deadzone_l = std::clamp(std::round((g_set.deadzone_l + 0.05 * d) * 100.0) / 100.0, 0.0, 0.50);
      break;
    case S_DeadR:
      g_set.deadzone_r = std::clamp(std::round((g_set.deadzone_r + 0.05 * d) * 100.0) / 100.0, 0.0, 0.50);
      break;
    default: return;
  }
  saveSettings();
}

std::wstring settingValueText(SId id) {
  switch (id) {
    case S_Resolution: {
      int w = 0, h = 0;
      currentResolution(w, h);
      std::wstring base = fmtInt(w) + L"x" + fmtInt(h);
      if (w == 3840 && h == 2160) return base + L" (4K)";
      if (w == 2560 && h == 1440) return base + L" (QHD)";
      if (w == 1920 && h == 1080) return base + L" (Full HD)";
      if (w == 1280 && h == 720) return base + L" (HD)";
      if (w == 960 && h == 540) return base + L" (qHD)";
      return base;
    }
    case S_Aspect:
      return g_set.aspect == L"stretch" ? L"Esticar (stretch)" : g_set.aspect;
    case S_Driver:
      if (g_set.driver == L"any") return L"Automático";
      if (g_set.driver == L"d3d12") return L"Direct3D 12";
      if (g_set.driver == L"vulkan") return L"Vulkan";
      if (g_set.driver == L"null") return L"Nulo (sem janela)";
      return g_set.driver;
    case S_Fps:
      return g_set.frame_limit <= 0.5 ? L"Ilimitado"
                                      : fmtInt((long long)llround(g_set.frame_limit)) + L" fps";
    case S_Scale: {
      int w = 0, h = 0;
      currentResolution(w, h);
      int s = std::clamp(g_set.res_scale_x, 1, maxScaleFor(w, h));
      return fmtInt(s) + L"x (" + fmtInt(w * s) + L"x" + fmtInt(h * s) + L")";
    }
    case S_Aniso:
      switch (g_set.anisotropic) {
        case -1: return L"Automático";
        case 0: return L"Desligado";
        case 1: return L"1x";
        case 2: return L"2x";
        case 3: return L"4x";
        case 4: return L"8x";
        case 5: return L"16x";
        default: return fmtInt(g_set.anisotropic);
      }
    case S_Sensitivity: return fmtDouble(g_set.sensitivity, 2);
    case S_DeadL: return fmtDouble(g_set.deadzone_l, 2);
    case S_DeadR: return fmtDouble(g_set.deadzone_r, 2);
    default: return L"";
  }
}

void setUserLanguage(int lang) {
  (void)lang;
  g_set.user_language = 1;
  saveSettings();
  g_status = L"Idioma base do jogo: English (1, pacote us). O texto PT-BR vem do overlay.";
}

// -------------------------------------------------------------------------------------------------
// INI do launcher (trofeus e preferencias)
// -------------------------------------------------------------------------------------------------
void loadIni() {
  g_soundOn = true;
  g_unlocked.clear();
  g_selectedTrophy = 0;
  g_iniRoot.clear();
  g_overlayPref = -1;
  std::string bytes;
  if (!readFileBytes(g_iniPath, bytes)) return;
  std::wstring w = fromUtf8(bytes);
  std::wstring cur;
  size_t start = 0;
  while (start <= w.size()) {
    size_t pos = w.find(L'\n', start);
    std::wstring ln = (pos == std::wstring::npos) ? w.substr(start) : w.substr(start, pos - start);
    if (!ln.empty() && ln.back() == L'\r') ln.pop_back();
    std::wstring t = trimWs(ln);
    if (!t.empty() && t[0] != L';' && t[0] != L'#') {
      if (t.front() == L'[') {
        size_t close = t.find(L']');
        if (close != std::wstring::npos) cur = lowerWs(trimWs(t.substr(1, close - 1)));
      } else {
        size_t eq = t.find(L'=');
        if (eq != std::wstring::npos) {
          std::wstring k = lowerWs(trimWs(t.substr(0, eq)));
          std::wstring v = trimWs(t.substr(eq + 1));
          if (cur == L"prefs") {
            if (k == L"som") g_soundOn = !(v == L"0" || lowerWs(v) == L"false");
            else if (k == L"selecionado") {
              g_selectedTrophy = std::clamp(_wtoi(v.c_str()), 0, 49);
            } else if (k == L"overlay") {
              std::wstring lv = lowerWs(v);
              if (lv == L"0" || lv == L"false") g_overlayPref = 0;
              else if (lv == L"1" || lv == L"true") g_overlayPref = 1;
            }
          } else if (cur == L"trofeus") {
            if (v == L"1" || lowerWs(v) == L"true") {
              int id = _wtoi(k.c_str());
              if (id > 0) g_unlocked.insert(id);
            }
          } else if (cur == L"jogo") {
            if (k == L"root_dir") g_iniRoot = v;
          }
        }
      }
    }
    if (pos == std::wstring::npos) break;
    start = pos + 1;
  }
  // descarta ids que nao existem na lista real de trofeus
  std::set<int> valid;
  for (const auto& t : g_trophies) {
    if (g_unlocked.count(t.id)) valid.insert(t.id);
  }
  g_unlocked.swap(valid);
  if (g_trophies.empty()) g_selectedTrophy = 0;
  else g_selectedTrophy = std::clamp(g_selectedTrophy, 0, (int)g_trophies.size() - 1);
}

bool saveIni() {
  std::wstring s = L"[prefs]\r\nsom=";
  s += g_soundOn ? L"1" : L"0";
  s += L"\r\nselecionado=";
  s += fmtInt(g_selectedTrophy);
  if (g_overlayPref == 0 || g_overlayPref == 1) {
    s += L"\r\noverlay=";
    s += g_overlayPref == 1 ? L"1" : L"0";
  }
  s += L"\r\n\r\n[trofeus]\r\n";
  for (int id : g_unlocked) {
    s += fmtInt(id);
    s += L"=1\r\n";
  }
  if (!g_iniRoot.empty()) {
    s += L"\r\n[jogo]\r\nroot_dir=";
    s += g_iniRoot;
    s += L"\r\n";
  }
  return writeFileBytes(g_iniPath, toUtf8(s));
}

// -------------------------------------------------------------------------------------------------
// Trofeus (TSV embutido: id|pontos|icone|nome|descricao)
// -------------------------------------------------------------------------------------------------
void parseTrophies() {
  g_trophies.clear();
  std::vector<uint8_t> bytes = loadResourceBytes(kResTrophiesTsv);
  if (bytes.empty()) return;
  std::wstring w = fromUtf8(std::string(bytes.begin(), bytes.end()));
  size_t start = 0;
  while (start < w.size()) {
    size_t pos = w.find(L'\n', start);
    std::wstring ln = (pos == std::wstring::npos) ? w.substr(start) : w.substr(start, pos - start);
    if (!ln.empty() && ln.back() == L'\r') ln.pop_back();
    ln = trimWs(ln);
    if (!ln.empty()) {
      std::vector<std::wstring> f;
      size_t p = 0;
      while (p <= ln.size()) {
        size_t bar = ln.find(L'|', p);
        if (bar == std::wstring::npos) {
          f.push_back(ln.substr(p));
          break;
        }
        f.push_back(ln.substr(p, bar - p));
        p = bar + 1;
      }
      if (f.size() >= 5) {
        Trophy t;
        t.id = _wtoi(f[0].c_str());
        t.pts = _wtoi(f[1].c_str());
        t.icon = _wtoi(f[2].c_str());
        t.name = f[3];
        t.desc = f[4];
        if (t.id > 0) g_trophies.push_back(t);
      }
    }
    if (pos == std::wstring::npos) break;
    start = pos + 1;
  }
}

int unlockedCount() {
  int n = 0;
  for (const auto& t : g_trophies) {
    if (g_unlocked.count(t.id)) ++n;
  }
  return n;
}

int unlockedPoints() {
  int n = 0;
  for (const auto& t : g_trophies) {
    if (g_unlocked.count(t.id)) n += t.pts;
  }
  return n;
}

int totalPoints() {
  int n = 0;
  for (const auto& t : g_trophies) n += t.pts;
  return n;
}

// -------------------------------------------------------------------------------------------------
// Som de trofeu desbloqueado (WAV PCM 16 bits mono 44,1 kHz sintetizado em memoria)
// -------------------------------------------------------------------------------------------------
static void pushLE16(std::vector<uint8_t>& v, uint16_t x) {
  v.push_back((uint8_t)(x & 0xFF));
  v.push_back((uint8_t)((x >> 8) & 0xFF));
}
static void pushLE32(std::vector<uint8_t>& v, uint32_t x) {
  v.push_back((uint8_t)(x & 0xFF));
  v.push_back((uint8_t)((x >> 8) & 0xFF));
  v.push_back((uint8_t)((x >> 16) & 0xFF));
  v.push_back((uint8_t)((x >> 24) & 0xFF));
}

void buildUnlockWav() {
  const double PI = 3.14159265358979323846;
  const int sr = 44100;
  const double dur = 0.70;
  const int n = (int)(sr * dur);
  std::vector<double> mix((size_t)n, 0.0);

  auto tone = [&](double f, double start, double len, double amp, double decay) {
    int s0 = (int)(start * sr);
    int cnt = (int)(len * sr);
    for (int i = 0; i < cnt && s0 + i < n; ++i) {
      double t = (double)i / sr;
      double env = std::min(1.0, t / 0.004) * std::exp(-decay * t);
      double s = std::sin(2 * PI * f * t) +
                 0.32 * std::sin(2 * PI * 2.0 * f * t) * std::exp(-decay * 2.0 * t) +
                 0.12 * std::sin(2 * PI * 3.0 * f * t) * std::exp(-decay * 3.2 * t);
      mix[(size_t)(s0 + i)] += amp * env * s;
    }
  };
  tone(1046.502, 0.0, 0.55, 0.35, 6.0);    // C6
  tone(1567.982, 0.105, 0.58, 0.36, 5.0);  // G6

  // Fade final para evitar clique
  int fade = (int)(0.04 * sr);
  for (int i = 0; i < fade && i < n; ++i) {
    mix[(size_t)(n - 1 - i)] *= (double)i / (double)fade;
  }

  std::vector<int16_t> pcm((size_t)n);
  for (int i = 0; i < n; ++i) {
    double v = std::clamp(mix[(size_t)i] * 0.92, -1.0, 1.0);
    if (i < 64) v *= (double)i / 64.0;
    pcm[(size_t)i] = (int16_t)llround(v * 32767.0);
  }

  std::vector<uint8_t> wav;
  uint32_t dataBytes = (uint32_t)(n * 2);
  wav.reserve(44 + dataBytes);
  const char* riff = "RIFF";
  wav.insert(wav.end(), riff, riff + 4);
  pushLE32(wav, 36 + dataBytes);
  const char* wave = "WAVEfmt ";
  wav.insert(wav.end(), wave, wave + 8);
  pushLE32(wav, 16);
  pushLE16(wav, 1);
  pushLE16(wav, 1);
  pushLE32(wav, (uint32_t)sr);
  pushLE32(wav, (uint32_t)(sr * 2));
  pushLE16(wav, 2);
  pushLE16(wav, 16);
  const char* data = "data";
  wav.insert(wav.end(), data, data + 4);
  pushLE32(wav, dataBytes);
  for (int i = 0; i < n; ++i) pushLE16(wav, (uint16_t)pcm[(size_t)i]);
  g_unlockWav.swap(wav);
}

void playUnlockSound() {
  if (!g_soundOn || g_unlockWav.size() <= 44) return;
  PlaySoundW(reinterpret_cast<LPCWSTR>(g_unlockWav.data()), nullptr,
             SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

// -------------------------------------------------------------------------------------------------
// Overlay de traducao
// -------------------------------------------------------------------------------------------------
void refreshOverlayInfo() {
  g_overlayFiles = 0;
  std::wstring dir = g_overlayDir + L"\\Packages\\us";
  WIN32_FIND_DATAW fd{};
  HANDLE h = FindFirstFileW((dir + L"\\*.xen").c_str(), &fd);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fileExists(dir + L"\\" + fd.cFileName))
        ++g_overlayFiles;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  auto norm = [](std::wstring s) {
    for (auto& c : s) {
      if (c == L'/') c = L'\\';
      c = (wchar_t)towlower(c);
    }
    while (!s.empty() && s.back() == L'\\') s.pop_back();
    return s;
  };
  g_overlayActive = !g_set.overlay.empty() && norm(g_set.overlay) == norm(g_overlayDir);
}

// Ativacao padrao do overlay: com os .xen presentes e sem o jogador ter desligado
// no botao (INI [prefs] overlay=0), grava title.game_vfs_overlay = <raiz>\traducao_ptbr.
void syncOverlayPreference() {
  refreshOverlayInfo();
  if (g_overlayFiles == 0) return;
  if (g_overlayPref == 0) return;
  auto norm = [](std::wstring s) {
    for (auto& c : s) {
      if (c == L'/') c = L'\\';
      c = (wchar_t)towlower(c);
    }
    while (!s.empty() && s.back() == L'\\') s.pop_back();
    return s;
  };
  if (!g_set.overlay.empty() && norm(g_set.overlay) == norm(g_overlayDir)) return;
  g_set.overlay = g_overlayDir;
  saveSettings();
  refreshOverlayInfo();
  g_status = L"Overlay de tradu\u00e7\u00e3o ativado por padr\u00e3o (title.game_vfs_overlay).";
}
