// DeadToRightsLauncher - paginas internas: Graficos, Controles, Trofeus e Traducao PT-BR.
#include "draw_common.h"

namespace {

const gd::Color pText = gd::Color(255, 236, 240, 244);
const gd::Color pSoft = gd::Color(255, 208, 215, 222);
const gd::Color pDim = gd::Color(255, 148, 158, 169);
const gd::Color pAccent = gd::Color(255, 226, 76, 71);

// Interruptor generico que dispara uma acao (H_Action) em vez de alternar um SId.
void actionToggle(gd::Graphics& g, float x, float y, float w, float h, const std::wstring& label,
                  bool on, int action, bool enabled) {
  bool hov = enabled && isHover(H_Action, action);
  if (hov) fillRound(g, x + 4, y + 2, w - 8, h - 4, 8.0f, gd::Color(10, 255, 255, 255));
  text(g, label, x + 14, y, w - 82, h, 13.5f,
       enabled ? (hov ? gd::Color(255, 246, 248, 250) : pSoft) : pDim, AlLeft, false, false, true);
  float tw = 42.0f, th = 21.0f, tx = x + w - 56.0f, ty = y + (h - th) * 0.5f;
  if (enabled) {
    fillRound(g, tx, ty, tw, th, th * 0.5f, on ? gd::Color(255, 224, 72, 68) : gd::Color(255, 62, 70, 80));
    gd::SolidBrush kb(on ? gd::Color(255, 250, 251, 252) : gd::Color(255, 170, 180, 190));
    float kx = on ? tx + tw - 11.0f : tx + 11.0f;
    g.FillEllipse(&kb, gd::RectF(kx - 7.5f, ty + th * 0.5f - 7.5f, 15.0f, 15.0f));
  } else {
    fillRound(g, tx, ty, tw, th, th * 0.5f, gd::Color(255, 40, 46, 53));
    gd::SolidBrush kb(gd::Color(255, 92, 100, 110));
    g.FillEllipse(&kb, gd::RectF(tx + 11.0f - 7.5f, ty + th * 0.5f - 7.5f, 15.0f, 15.0f));
  }
  if (enabled) addHit(H_Action, action, x, y, w, h);
}

void langButton(gd::Graphics& g, float x, float y, float w, float h, const std::wstring& label,
                int lang) {
  bool active = (g_set.user_language == lang);
  bool hov = isHover(H_Lang, lang);
  if (active) {
    fillRound(g, x, y, w, h, 8.0f, gd::Color(255, 52, 30, 32));
    strokeRound(g, x, y, w, h, 8.0f, pAccent, 1.5f);
  } else {
    fillRound(g, x, y, w, h, 8.0f, hov ? gd::Color(255, 46, 52, 61) : gd::Color(255, 35, 40, 47));
    strokeRound(g, x, y, w, h, 8.0f, hov ? gd::Color(255, 98, 108, 120) : gd::Color(255, 62, 69, 78), 1.0f);
  }
  float cy = y + h * 0.5f;
  if (active) {
    gd::SolidBrush b(pAccent);
    g.FillEllipse(&b, gd::RectF(x + 14.0f, cy - 8.0f, 16.0f, 16.0f));
    gd::Pen cp(gd::Color(255, 255, 255, 255), 1.8f);
    cp.SetStartCap(gd::LineCapRound);
    cp.SetEndCap(gd::LineCapRound);
    g.DrawLine(&cp, x + 18.2f, cy + 0.2f, x + 21.0f, cy + 3.2f);
    g.DrawLine(&cp, x + 21.0f, cy + 3.2f, x + 25.8f, cy - 3.0f);
  } else {
    gd::Pen rp(hov ? gd::Color(255, 200, 208, 216) : gd::Color(255, 108, 118, 128), 1.5f);
    g.DrawEllipse(&rp, x + 14.0f, cy - 8.0f, 16.0f, 16.0f);
  }
  text(g, label, x + 40.0f, y, w - 52.0f, h, 13.0f,
       active ? pText : (hov ? pText : pSoft), AlLeft, active, false, true);
  addHit(H_Lang, lang, x, y, w, h);
}

// Icone do sprite sheet 10x5 (a ordem do sheet e a mesma da lista g_trophies).
void drawSheetIcon(gd::Graphics& g, float x, float y, float size, int index) {
  if (!g_sheetImg || index < 0 || index >= 50) return;
  float sx = (float)(index % 10) * 64.0f;
  float sy = (float)(index / 10) * 64.0f;
  g.DrawImage(g_sheetImg, gd::RectF(x, y, size, size), sx, sy, 64.0f, 64.0f, gd::UnitPixel);
}

void bulletLine(gd::Graphics& g, float x, float y, float w, const std::wstring& label) {
  float cy = y + 15.0f;
  gd::SolidBrush b(gd::Color(255, 226, 76, 71));
  g.FillEllipse(&b, gd::RectF(x, cy - 3.0f, 6.0f, 6.0f));
  text(g, label, x + 18.0f, y, w - 18.0f, 30.0f, 12.5f, pSoft, AlLeft, false, false, true);
}

}  // namespace

// -------------------------------------------------------------------------------------------------
// Graficos
// -------------------------------------------------------------------------------------------------
void drawGraphicsPage(gd::Graphics& g) {
  drawHeader(g, L"Gr\u00e1ficos",
             L"V\u00eddeo at\u00e9 4K, qualidade e otimiza\u00e7\u00e3o autom\u00e1tica gravados em "
             L"DeadToRightsRecomp.toml");
  const float lx = 316.0f, lw = 450.0f, rx = 786.0f, rw = 457.0f;

  float y = 172.0f;
  drawCard(g, lx, y, lw, 214.0f, L"Tela e resolu\u00e7\u00e3o (at\u00e9 4K)");
  toggleRow(g, lx + 12.0f, y + 42.0f, lw - 24.0f, L"Tela cheia (ui.fullscreen)", S_Fullscreen);
  toggleRow(g, lx + 12.0f, y + 82.0f, lw - 24.0f, L"Tela cheia exclusiva", S_Exclusive);
  cycleRow(g, lx + 12.0f, y + 122.0f, lw - 24.0f, L"Resolu\u00e7\u00e3o", S_Resolution);
  cycleRow(g, lx + 12.0f, y + 162.0f, lw - 24.0f, L"Propor\u00e7\u00e3o", S_Aspect);

  y = 398.0f;
  drawCard(g, lx, y, lw, 214.0f, L"Renderiza\u00e7\u00e3o");
  cycleRow(g, lx + 12.0f, y + 42.0f, lw - 24.0f, L"Driver gr\u00e1fico", S_Driver);
  toggleRow(g, lx + 12.0f, y + 82.0f, lw - 24.0f, L"VSync (gpu.vsync)", S_VSync);
  cycleRow(g, lx + 12.0f, y + 122.0f, lw - 24.0f, L"Limite de quadros", S_Fps);
  cycleRow(g, lx + 12.0f, y + 162.0f, lw - 24.0f, L"Escala de resolu\u00e7\u00e3o", S_Scale);

  int cw = 0, ch = 0;
  currentResolution(cw, ch);
  int sc = std::clamp(g_set.res_scale_x, 1, maxScaleFor(cw, ch));
  int iw = cw * sc, ih = ch * sc;
  std::wstring resLine = L"Resolu\u00e7\u00e3o do jogo: " + fmtInt(cw) + L"x" + fmtInt(ch) + L" a " +
                         fmtDouble(g_set.video_hz, 0) + L" Hz";
  std::wstring intLine = L"Desenho interno: " + fmtInt(iw) + L"x" + fmtInt(ih) + L" (" +
                         fmtInt(sc) + L"x)";
  if (iw == 3840 && ih == 2160) intLine += L" \u2014 4K";
  y = 624.0f;
  drawCard(g, lx, y, lw, 92.0f, L"");
  text(g, resLine, lx + 18.0f, y + 8.0f, lw - 36.0f, 20.0f, 12.5f, pText, AlLeft, true, false, true);
  text(g, intLine, lx + 18.0f, y + 29.0f, lw - 36.0f, 20.0f, 12.5f, pSoft, AlLeft, false, false,
       true);
  text(g,
       L"A escala multiplica a resolu\u00e7\u00e3o de desenho, limitada a 4K: 1080p 2x = 4K, "
       L"720p 3x = 4K.",
       lx + 18.0f, y + 52.0f, lw - 36.0f, 34.0f, 10.5f, pDim, AlLeft, false, true);

  y = 172.0f;
  drawCard(g, rx, y, rw, 254.0f, L"Qualidade e efeitos");
  cycleRow(g, rx + 12.0f, y + 42.0f, rw - 24.0f, L"Filtro anisotr\u00f3pico", S_Aniso);
  toggleRow(g, rx + 12.0f, y + 82.0f, rw - 24.0f, L"MSAA 2x nativo", S_Msaa);
  toggleRow(g, rx + 12.0f, y + 122.0f, rw - 24.0f, L"Compila\u00e7\u00e3o ass\u00edncrona de shaders", S_Async);
  toggleRow(g, rx + 12.0f, y + 162.0f, rw - 24.0f, L"Half-pixel offset", S_HalfPixel);
  toggleRow(g, rx + 12.0f, y + 202.0f, rw - 24.0f, L"Permitir tearing (D3D12)", S_Tearing);

  y = 438.0f;
  drawCard(g, rx, y, rw, 278.0f, L"Otimiza\u00e7\u00e3o para qualquer PC");
  text(g, hardwareSummary(), rx + 18.0f, y + 38.0f, rw - 36.0f, 36.0f, 10.5f, pDim, AlLeft, false,
       true);
  drawButton(g, rx + 14.0f, y + 78.0f, rw - 28.0f, 38.0f, L"Otimizar para este PC", BtnPrimary,
             A_OptimizePC);
  drawButton(g, rx + 14.0f, y + 124.0f, rw - 28.0f, 36.0f,
             L"Aplicar perfil de baixo consumo (720p)", BtnSecondary, A_ApplyLow);
  drawButton(g, rx + 14.0f, y + 170.0f, 209.0f, 34.0f, L"Recarregar do TOML", BtnSecondary, A_Reload);
  drawButton(g, rx + 233.0f, y + 170.0f, 210.0f, 34.0f, L"Salvar agora", BtnSecondary, A_Save);
  text(g,
       L"Recomendado para este PC: " + recommendedPresetSummary() +
           L". As mudan\u00e7as s\u00e3o gravadas na hora no TOML; reinicie o jogo para aplicar.",
       rx + 18.0f, y + 212.0f, rw - 36.0f, 58.0f, 11.0f, pSoft, AlLeft, false, true);
}

// -------------------------------------------------------------------------------------------------
// Controles
// -------------------------------------------------------------------------------------------------
void drawControlsPage(gd::Graphics& g) {
  drawHeader(g, L"Controles",
             L"Teclado e mouse, vibra\u00e7\u00e3o e zonas mortas dos anal\u00f3gicos (se\u00e7\u00e3o [hid])");
  const float lx = 316.0f, lw = 450.0f, rx = 786.0f, rw = 457.0f;

  float y = 172.0f;
  drawCard(g, lx, y, lw, 214.0f, L"Teclado e mouse");
  toggleRow(g, lx + 12.0f, y + 42.0f, lw - 24.0f, L"Modo teclado e mouse (vira um controle)",
            S_MnkMode);
  toggleRow(g, lx + 12.0f, y + 82.0f, lw - 24.0f, L"Mouse controla o anal\u00f3gico direito", S_MnkMouse);
  toggleRow(g, lx + 12.0f, y + 122.0f, lw - 24.0f, L"Teclas passam como digita\u00e7\u00e3o ao jogo",
            S_MnkPassthrough);
  stepperRow(g, lx + 12.0f, y + 162.0f, lw - 24.0f, L"Sensibilidade do mouse", S_Sensitivity);

  y = 396.0f;
  drawCard(g, lx, y, lw, 174.0f, L"Gamepad");
  toggleRow(g, lx + 12.0f, y + 42.0f, lw - 24.0f, L"Vibra\u00e7\u00e3o", S_Vibration);
  stepperRow(g, lx + 12.0f, y + 82.0f, lw - 24.0f, L"Zona morta \u2014 anal\u00f3gico esquerdo", S_DeadL);
  stepperRow(g, lx + 12.0f, y + 122.0f, lw - 24.0f, L"Zona morta \u2014 anal\u00f3gico direito", S_DeadR);

  drawButton(g, lx, 586.0f, lw, 40.0f, L"Restaurar padr\u00f5es de controle", BtnSecondary,
             A_ResetInputs);

  y = 172.0f;
  drawCard(g, rx, y, rw, 252.0f, L"Como funciona");
  bulletLine(g, rx + 20.0f, y + 44.0f, rw - 40.0f,
             L"Modo teclado e mouse: teclas e bot\u00f5es viram um controle virtual.");
  bulletLine(g, rx + 20.0f, y + 78.0f, rw - 40.0f,
             L"Mouse: o movimento controla o anal\u00f3gico direito (0,05 a 5,00).");
  bulletLine(g, rx + 20.0f, y + 112.0f, rw - 40.0f,
             L"Passagem: repassa as teclas ao jogo como digita\u00e7\u00e3o.");
  bulletLine(g, rx + 20.0f, y + 146.0f, rw - 40.0f,
             L"Zonas mortas: ignoram pequenos desvios do anal\u00f3gico (0,00 a 0,50).");
  bulletLine(g, rx + 20.0f, y + 180.0f, rw - 40.0f,
             L"Tudo \u00e9 gravado no TOML e aplicado ao iniciar o jogo.");

  y = 436.0f;
  drawCard(g, rx, y, rw, 188.0f, L"No jogo");
  bulletLine(g, rx + 20.0f, y + 44.0f, rw - 40.0f,
             L"F10 abre o overlay de gr\u00e1ficos (V\u00eddeo, Renderiza\u00e7\u00e3o e Avan\u00e7ado).");
  bulletLine(g, rx + 20.0f, y + 78.0f, rw - 40.0f,
             L"O overlay grava no mesmo TOML e usa as mesmas chaves.");
  bulletLine(g, rx + 20.0f, y + 112.0f, rw - 40.0f,
             L"Escala de resolu\u00e7\u00e3o e driver s\u00f3 valem depois de reiniciar o jogo.");
  bulletLine(g, rx + 20.0f, y + 146.0f, rw - 40.0f,
             L"Salvar ou recarregar aqui n\u00e3o altera um jogo j\u00e1 aberto.");
}

// -------------------------------------------------------------------------------------------------
// Trofeus
// -------------------------------------------------------------------------------------------------
void drawTrophiesPage(gd::Graphics& g) {
  const int total = (int)g_trophies.size();
  const int unc = unlockedCount();
  const int pts = unlockedPoints();
  const int tpts = totalPoints();

  drawHeader(g, L"Trof\u00e9us", L"50 conquistas originais do jogo \u2022 1000 G no total");
  std::wstring prog = fmtInt(unc) + L" / " + fmtInt(total) + L" trof\u00e9us  \u2022  " +
                      fmtInt(pts) + L" / " + fmtInt(tpts) + L" G";
  text(g, prog, 880.0f, 96.0f, 363.0f, 26.0f, 13.5f, gd::Color(255, 226, 232, 238), AlRight, true);

  // Grade 10x5
  const float gx = 316.0f, gy = 172.0f, gw = 567.0f, gh = 296.0f;
  drawCard(g, gx, gy, gw, gh, L"");
  for (int i = 0; i < total && i < 50; ++i) {
    const int col = i % 10, row = i / 10;
    const float cx = gx + 12.0f + (float)col * 55.0f;
    const float cy = gy + 14.0f + (float)row * 56.0f;
    const bool sel = (i == g_selectedTrophy);
    const bool hov = isHover(H_Trophy, i);
    const bool un = g_unlocked.count(g_trophies[(size_t)i].id) != 0;
    if (sel || hov) {
      fillRound(g, cx - 3.0f, cy - 3.0f, 54.0f, 54.0f, 8.0f,
                sel ? gd::Color(255, 54, 34, 36) : gd::Color(16, 255, 255, 255));
    }
    drawSheetIcon(g, cx, cy, 48.0f, i);
    if (!un) {
      fillRound(g, cx - 3.0f, cy - 3.0f, 54.0f, 54.0f, 8.0f, gd::Color(170, 10, 12, 16));
    }
    if (sel) {
      strokeRound(g, cx - 3.0f, cy - 3.0f, 54.0f, 54.0f, 8.0f, pAccent, 1.6f);
    } else if (hov) {
      strokeRound(g, cx - 3.0f, cy - 3.0f, 54.0f, 54.0f, 8.0f, gd::Color(60, 255, 255, 255), 1.0f);
    }
    addHit(H_Trophy, i, cx - 3.0f, cy - 3.0f, 54.0f, 54.0f);
  }

  // Progresso
  const float px = 316.0f, py = 480.0f, pw = 567.0f, ph = 132.0f;
  drawCard(g, px, py, pw, ph, L"Progresso");
  const float bx = px + 22.0f, bw = pw - 44.0f;
  text(g,
       fmtInt(unc) + L" de " + fmtInt(total) + L" trof\u00e9us  \u2022  " + fmtInt(pts) + L" de " +
           fmtInt(tpts) + L" G",
       bx, py + 40.0f, bw, 22.0f, 13.0f, gd::Color(255, 226, 232, 238), AlLeft, true, false, true);
  fillRound(g, bx, py + 68.0f, bw, 8.0f, 4.0f, gd::Color(255, 48, 54, 62));
  if (total > 0 && unc > 0) {
    float frac = std::clamp((float)unc / (float)total, 0.0f, 1.0f);
    fillRound(g, bx, py + 68.0f, std::max(8.0f, bw * frac), 8.0f, 4.0f, pAccent);
  }
  actionToggle(g, px + 14.0f, py + 86.0f, pw - 28.0f, 34.0f, L"Som ao desbloquear trof\u00e9us",
               g_soundOn, A_Sound, true);

  // Detalhe
  const float dx = 903.0f, dy = 172.0f, dw = 340.0f, dh = 440.0f;
  drawCard(g, dx, dy, dw, dh, L"");
  if (g_selectedTrophy >= 0 && g_selectedTrophy < total) {
    const Trophy& t = g_trophies[(size_t)g_selectedTrophy];
    const bool un = g_unlocked.count(t.id) != 0;
    drawSheetIcon(g, dx + (dw - 96.0f) * 0.5f, dy + 22.0f, 96.0f, g_selectedTrophy);
    text(g, t.name, dx + 18.0f, dy + 126.0f, dw - 36.0f, 48.0f, 15.5f, pText, AlCenter, true, true,
         false);
    text(g, un ? L"Desbloqueado" : L"Bloqueado", dx + 18.0f, dy + 178.0f, dw - 36.0f, 22.0f, 12.5f,
         un ? gd::Color(255, 126, 220, 152) : pDim, AlCenter, true);
    text(g, fmtInt(t.pts) + L" G", dx + 18.0f, dy + 200.0f, dw - 36.0f, 24.0f, 14.0f,
         gd::Color(255, 240, 118, 104), AlCenter, true);
    text(g, t.desc, dx + 22.0f, dy + 232.0f, dw - 44.0f, 90.0f, 12.5f, gd::Color(255, 198, 206, 214),
         AlCenter, false, true);
    drawButton(g, dx + 20.0f, dy + 330.0f, dw - 40.0f, 40.0f,
               un ? L"Bloquear trof\u00e9u" : L"Desbloquear trof\u00e9u",
               un ? BtnSecondary : BtnPrimary, A_TrophyToggle);
    drawButton(g, dx + 20.0f, dy + 382.0f, 190.0f, 36.0f, L"Desbloquear todos", BtnSecondary,
               A_UnlockAll);
    drawButton(g, dx + 216.0f, dy + 382.0f, 104.0f, 36.0f, L"Zerar", BtnOutline, A_LockAll);
  }
}

// -------------------------------------------------------------------------------------------------
// Traducao PT-BR
// -------------------------------------------------------------------------------------------------
void drawTranslationPage(gd::Graphics& g) {
  drawHeader(g, L"Tradu\u00e7\u00e3o PT-BR",
             L"Idioma base, textos das conquistas e overlay de tradu\u00e7\u00e3o");
  const float lx = 316.0f, lw = 450.0f, rx = 786.0f, rw = 457.0f;

  float y = 172.0f;
  drawCard(g, lx, y, lw, 228.0f, L"Idioma base do jogo (runtime.kernel.user_language)");
  text(g, L"O jogo n\u00e3o tem pacote nativo pt-BR: o valor 9 aponta para Packages\\pg, "
          L"que n\u00e3o existe. O launcher usa English (1) \u2014 pacote us \u2014 e aplica "
          L"o texto PT-BR pelo overlay.",
       lx + 18.0f, y + 40.0f, lw - 36.0f, 52.0f, 11.5f, pDim, AlLeft, false, true);
  langButton(g, lx + 18.0f, y + 98.0f, lw - 36.0f, 38.0f,
             L"English (1) \u2014 pacote us (base do overlay PT-BR)", 1);
  text(g, L"O valor 1 \u00e9 gravado automaticamente no TOML ao iniciar o launcher.",
       lx + 18.0f, y + 148.0f, lw - 36.0f, 22.0f, 11.0f, pDim, AlLeft, false, false, true);
  text(g, L"Conquistas do XEX ficam em ingl\u00eas; o launcher mostra os 50 trof\u00e9us em PT-BR.",
       lx + 18.0f, y + 190.0f, lw - 36.0f, 30.0f, 11.0f, pDim, AlLeft, false, false, true);

  y = 410.0f;
  drawCard(g, lx, y, lw, 202.0f, L"Overlay de tradu\u00e7\u00e3o (title.game_vfs_overlay)");
  text(g, L"Pasta: " + g_overlayDir, lx + 18.0f, y + 40.0f, lw - 36.0f, 20.0f, 11.5f, pDim, AlLeft,
       false, false, true);
  text(g,
       g_overlayFiles > 0
           ? fmtInt(g_overlayFiles) + L" arquivo(s) .xen em traducao_ptbr\\Packages\\us"
           : L"Nenhum arquivo .xen em traducao_ptbr\\Packages\\us",
       lx + 18.0f, y + 60.0f, lw - 36.0f, 20.0f, 12.0f,
       g_overlayFiles > 0 ? gd::Color(255, 126, 220, 152) : gd::Color(255, 196, 174, 140), AlLeft,
       true, false, true);
  actionToggle(g, lx + 14.0f, y + 88.0f, lw - 28.0f, 36.0f, L"Ativar overlay ao iniciar o jogo",
               g_overlayActive, A_OverlayToggle, g_overlayFiles > 0 || g_overlayActive);
  drawButton(g, lx + 18.0f, y + 146.0f, 190.0f, 36.0f, L"Abrir pasta traducao_ptbr", BtnSecondary,
             A_OpenOverlay);
  text(g, L"O overlay n\u00e3o altera game\\Packages: os arquivos de traducao_ptbr t\u00eam prioridade "
          L"na leitura.",
       lx + 222.0f, y + 140.0f, lw - 240.0f, 48.0f, 10.5f, pDim, AlLeft, false, true);

  y = 172.0f;
  drawCard(g, rx, y, rw, 300.0f, L"Status da tradu\u00e7\u00e3o");
  bulletLine(g, rx + 20.0f, y + 42.0f, rw - 40.0f, L"Launcher: 100% em Portugu\u00eas (Brasil).");
  bulletLine(g, rx + 20.0f, y + 74.0f, rw - 40.0f, L"50 trof\u00e9us: nomes e descri\u00e7\u00f5es em PT-BR.");
  bulletLine(g, rx + 20.0f, y + 106.0f, rw - 40.0f,
             g_overlayFiles > 0
                 ? fmtInt(g_overlayFiles) + L" arquivo(s) .xen no overlay: textos do jogo em PT-BR."
                 : L"Textos do jogo: overlay ainda n\u00e3o gerado.");
  bulletLine(g, rx + 20.0f, y + 138.0f, rw - 40.0f,
             L"Conquistas do XEX ficam em ingl\u00eas; aqui aparecem em PT-BR.");
  text(g,
       L"O overlay embutido \u00e9 extra\u00eddo para traducao_ptbr e ativado no TOML; ele s\u00f3 "
       L"\u00e9 lido com user_language = 1 (pacote us). O modo total realoca os textos traduzidos "
       L"(menus, HUD, objetivos, tutoriais e legendas) para um novo pool UTF-16BE. A dublagem e o "
       L"\u00e1udio continuam em ingl\u00eas. Tradu\u00e7\u00e3o revisada, ainda n\u00e3o validada "
       L"em gameplay.",
       rx + 20.0f, y + 182.0f, rw - 40.0f, 112.0f, 11.5f, pDim, AlLeft, false, true);

  y = 482.0f;
  drawCard(g, rx, y, rw, 130.0f, L"Gerar o overlay");
  fillRound(g, rx + 18.0f, y + 46.0f, rw - 36.0f, 34.0f, 6.0f, gd::Color(255, 15, 18, 22));
  strokeRound(g, rx + 18.0f, y + 46.0f, rw - 36.0f, 34.0f, 6.0f, gd::Color(255, 46, 52, 60), 1.0f);
  text(g, L"python tools\\traduzir_ptbr.py --out traducao_ptbr", rx + 30.0f, y + 46.0f, rw - 60.0f,
       34.0f, 12.0f, gd::Color(255, 220, 226, 232), AlLeft, true, false, true);
  text(g, L"Requer Python 3 (somente biblioteca padr\u00e3o) e internet "
          L"(Google Translate ou Bing, com --backend bing).",
       rx + 20.0f, y + 88.0f, rw - 40.0f, 32.0f, 11.0f, pDim, AlLeft, false, true);
}
