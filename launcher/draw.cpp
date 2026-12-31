// DeadToRightsLauncher - desenho base: fontes, formas, controles, sidebar, inicio, modal e drawAll.
#include "draw_common.h"

// -------------------------------------------------------------------------------------------------
// Cores e fontes
// -------------------------------------------------------------------------------------------------
gd::Color col(int r, int g, int b, int a) { return gd::Color((BYTE)a, (BYTE)r, (BYTE)g, (BYTE)b); }
gd::Color colA(gd::Color c, int a) { return gd::Color((BYTE)a, c.GetR(), c.GetG(), c.GetB()); }

static const gd::Color kText = gd::Color(255, 236, 240, 244);
static const gd::Color kTextSoft = gd::Color(255, 208, 215, 222);
static const gd::Color kTextDim = gd::Color(255, 148, 158, 169);
static const gd::Color kAccent = gd::Color(255, 226, 76, 71);
static const gd::Color kCardFill = gd::Color(255, 25, 29, 35);
static const gd::Color kCardBorder = gd::Color(255, 45, 51, 59);

namespace {
std::map<int, std::unique_ptr<gd::Font>>& fontCache() {
  static std::map<int, std::unique_ptr<gd::Font>> cache;
  return cache;
}
}  // namespace

const gd::Font& uiFont(float px, bool semibold, bool bold) {
  auto& cache = fontCache();
  int key = (int)lround(px * 10.0f) * 10 + (semibold ? 1 : 0) + (bold ? 2 : 0);
  auto it = cache.find(key);
  if (it == cache.end()) {
    const gd::FontFamily* fam = (semibold && g_semiOk) ? g_famSemi : g_famUi;
    INT style = bold ? gd::FontStyleBold : gd::FontStyleRegular;
    auto f = std::make_unique<gd::Font>(fam, px, style, gd::UnitPixel);
    it = cache.emplace(key, std::move(f)).first;
  }
  return *it->second;
}

void clearFontCache() { fontCache().clear(); }

// -------------------------------------------------------------------------------------------------
// Formas e texto
// -------------------------------------------------------------------------------------------------
static void makeRound(gd::GraphicsPath& p, float x, float y, float w, float h, float r) {
  p.Reset();
  if (r > w * 0.5f) r = w * 0.5f;
  if (r > h * 0.5f) r = h * 0.5f;
  if (r < 0.1f) {
    p.AddRectangle(gd::RectF(x, y, w, h));
    return;
  }
  float d = r * 2.0f;
  p.AddArc(x, y, d, d, 180.0f, 90.0f);
  p.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
  p.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
  p.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
  p.CloseFigure();
}

void fillRound(gd::Graphics& g, float x, float y, float w, float h, float r, gd::Color c) {
  gd::GraphicsPath p;
  makeRound(p, x, y, w, h, r);
  gd::SolidBrush b(c);
  g.FillPath(&b, &p);
}

void strokeRound(gd::Graphics& g, float x, float y, float w, float h, float r, gd::Color c,
                 float width) {
  gd::GraphicsPath p;
  makeRound(p, x + width * 0.5f, y + width * 0.5f, w - width, h - width,
            std::max(0.5f, r - width * 0.5f));
  gd::Pen pen(c, width);
  g.DrawPath(&pen, &p);
}

void fillRect(gd::Graphics& g, float x, float y, float w, float h, gd::Color c) {
  gd::SolidBrush b(c);
  g.FillRectangle(&b, gd::RectF(x, y, w, h));
}

void hline(gd::Graphics& g, float x0, float x1, float y, gd::Color c, float width) {
  gd::Pen p(c, width);
  g.DrawLine(&p, x0, y, x1, y);
}

void text(gd::Graphics& g, const std::wstring& s, float x, float y, float w, float h, float px,
          gd::Color c, TextAlign align, bool semibold, bool wrap, bool ellipsis, bool bold) {
  if (s.empty() || w <= 1.0f || h <= 1.0f) return;
  const gd::Font& f = uiFont(px, semibold, bold);
  gd::StringFormat fmt;
  fmt.SetAlignment(align == AlLeft ? gd::StringAlignmentNear
                                   : (align == AlCenter ? gd::StringAlignmentCenter
                                                        : gd::StringAlignmentFar));
  fmt.SetLineAlignment(gd::StringAlignmentCenter);
  fmt.SetTrimming(ellipsis ? gd::StringTrimmingEllipsisCharacter : gd::StringTrimmingNone);
  fmt.SetFormatFlags(wrap ? 0 : (INT)gd::StringFormatFlagsNoWrap);
  gd::SolidBrush b(c);
  gd::RectF r(x, y, w, h);
  g.DrawString(s.c_str(), (INT)s.size(), &f, r, &fmt, &b);
}

float textWidth(gd::Graphics& g, const std::wstring& s, float px, bool semibold) {
  const gd::Font& f = uiFont(px, semibold);
  gd::RectF rc;
  g.MeasureString(s.c_str(), (INT)s.size(), &f, gd::PointF(0, 0), &rc);
  return rc.Width;
}

bool isHover(int id, int param) { return g_hoverId == id && g_hoverParam == param; }

void addHit(int id, int param, float x, float y, float w, float h) {
  Hit hit;
  hit.x0 = x;
  hit.y0 = y;
  hit.x1 = x + w;
  hit.y1 = y + h;
  hit.id = id;
  hit.param = param;
  g_hits.push_back(hit);
}

// -------------------------------------------------------------------------------------------------
// Cabecalho, cartoes, botoes e linhas de controle
// -------------------------------------------------------------------------------------------------
void drawHeader(gd::Graphics& g, const std::wstring& title, const std::wstring& subtitle) {
  text(g, title, 316, 86, 700, 40, 27.0f, kText, AlLeft, true);
  text(g, subtitle, 316, 127, 760, 22, 13.0f, kTextDim, AlLeft, false);
  hline(g, 316, 1243, 159, gd::Color(34, 255, 255, 255));
}

void drawCard(gd::Graphics& g, float x, float y, float w, float h, const std::wstring& title) {
  fillRound(g, x, y, w, h, 12.0f, kCardFill);
  strokeRound(g, x, y, w, h, 12.0f, kCardBorder, 1.0f);
  if (!title.empty()) text(g, title, x + 22, y + 12, w - 44, 28, 14.5f, kText, AlLeft, true);
}

void drawButton(gd::Graphics& g, float x, float y, float w, float h, const std::wstring& label,
                BtnStyle style, int action, bool enabled) {
  bool hov = enabled && isHover(H_Action, action);
  const float r = 8.0f;
  if (!enabled) {
    fillRound(g, x, y, w, h, r, gd::Color(255, 28, 32, 38));
    strokeRound(g, x, y, w, h, r, gd::Color(255, 48, 54, 62), 1.0f);
    text(g, label, x + 8, y, w - 16, h, 12.5f, gd::Color(255, 108, 118, 128), AlCenter, true, false,
         true);
    return;
  }
  if (style == BtnPrimary) {
    fillRound(g, x, y, w, h, r, hov ? col(240, 88, 81) : col(223, 71, 66));
    strokeRound(g, x, y, w, h, r, hov ? col(255, 176, 160, 150) : col(255, 255, 150, 120), 1.0f);
    text(g, label, x + 8, y, w - 16, h, 13.0f, col(255, 255, 255), AlCenter, true, false, true);
  } else if (style == BtnSecondary) {
    fillRound(g, x, y, w, h, r, hov ? col(46, 52, 61) : col(35, 40, 47));
    strokeRound(g, x, y, w, h, r, hov ? col(98, 108, 120) : col(62, 69, 78), 1.0f);
    text(g, label, x + 8, y, w - 16, h, 12.5f, col(232, 236, 240), AlCenter, true, false, true);
  } else {
    fillRound(g, x, y, w, h, r, hov ? col(48, 38, 40) : col(31, 33, 38));
    strokeRound(g, x, y, w, h, r, hov ? col(240, 96, 90) : col(124, 78, 76), 1.0f);
    text(g, label, x + 8, y, w - 16, h, 12.5f, hov ? col(255, 230, 226) : col(236, 202, 198),
         AlCenter, true, false, true);
  }
  addHit(H_Action, action, x, y, w, h);
}

static void drawChevron(gd::Graphics& g, float cx, float cy, bool right, gd::Color c) {
  gd::Pen p(c, 1.6f);
  p.SetStartCap(gd::LineCapRound);
  p.SetEndCap(gd::LineCapRound);
  if (right) {
    g.DrawLine(&p, cx - 2.0f, cy - 5.0f, cx + 3.0f, cy);
    g.DrawLine(&p, cx + 3.0f, cy, cx - 2.0f, cy + 5.0f);
  } else {
    g.DrawLine(&p, cx + 2.0f, cy - 5.0f, cx - 3.0f, cy);
    g.DrawLine(&p, cx - 3.0f, cy, cx + 2.0f, cy + 5.0f);
  }
}

void toggleRow(gd::Graphics& g, float x, float y, float w, const std::wstring& label, SId id) {
  bool hov = isHover(H_Toggle, (int)id);
  if (hov) fillRound(g, x + 4, y + 3, w - 8, 34, 8.0f, gd::Color(12, 255, 255, 255));
  text(g, label, x + 14, y, w - 84, 40, 13.5f, hov ? gd::Color(255, 246, 248, 250) : kTextSoft,
       AlLeft, false);
  bool on = settingBool(id);
  float tx = x + w - 56.0f, ty = y + 10.0f, tw = 42.0f, th = 21.0f;
  fillRound(g, tx, ty, tw, th, th * 0.5f, on ? col(224, 72, 68) : col(62, 70, 80));
  float kx = on ? tx + tw - 11.0f : tx + 11.0f;
  gd::SolidBrush kb(on ? col(250, 251, 252) : col(170, 180, 190));
  g.FillEllipse(&kb, gd::RectF(kx - 7.5f, ty + th * 0.5f - 7.5f, 15.0f, 15.0f));
  addHit(H_Toggle, (int)id, x + 4, y + 3, w - 8, 36);
}

void cycleRow(gd::Graphics& g, float x, float y, float w, const std::wstring& label, SId id) {
  bool hov = isHover(H_Cycle, (int)id);
  if (hov) fillRound(g, x + 4, y + 3, w - 8, 34, 8.0f, gd::Color(12, 255, 255, 255));
  text(g, label, x + 14, y, 160, 40, 13.5f, hov ? gd::Color(255, 246, 248, 250) : kTextSoft,
       AlLeft, false, false, true);
  text(g, settingValueText(id), x + w - 310, y, 278, 40, 12.5f,
       hov ? col(245, 248, 250) : col(190, 200, 210), AlRight, true, false, true);
  drawChevron(g, x + w - 14.0f, y + 20.0f, true, hov ? col(230, 236, 242) : col(140, 150, 160));
  addHit(H_Cycle, (int)id, x + 4, y + 3, w - 8, 36);
}

static void drawStepCircle(gd::Graphics& g, float cx, float cy, bool plus, bool hov) {
  if (hov) {
    gd::SolidBrush hb(gd::Color(22, 255, 255, 255));
    g.FillEllipse(&hb, gd::RectF(cx - 13.0f, cy - 13.0f, 26.0f, 26.0f));
  }
  gd::Pen p(hov ? col(246, 248, 250) : col(166, 176, 186), 1.5f);
  p.SetStartCap(gd::LineCapRound);
  p.SetEndCap(gd::LineCapRound);
  g.DrawLine(&p, cx - 5.0f, cy, cx + 5.0f, cy);
  if (plus) g.DrawLine(&p, cx, cy - 5.0f, cx, cy + 5.0f);
}

void stepperRow(gd::Graphics& g, float x, float y, float w, const std::wstring& label, SId id) {
  text(g, label, x + 14, y, w - 180, 40, 13.5f, kTextSoft, AlLeft, false, false, true);
  float cxm = x + w - 146.0f, cxp = x + w - 22.0f, cy = y + 20.0f;
  drawStepCircle(g, cxm, cy, false, isHover(H_StepMinus, (int)id));
  drawStepCircle(g, cxp, cy, true, isHover(H_StepPlus, (int)id));
  text(g, settingValueText(id), x + w - 122, y, 76, 40, 13.0f, col(240, 243, 246), AlCenter, true);
  addHit(H_StepMinus, (int)id, cxm - 16.0f, y + 4.0f, 32.0f, 32.0f);
  addHit(H_StepPlus, (int)id, cxp - 16.0f, y + 4.0f, 32.0f, 32.0f);
}

void drawCheckLine(gd::Graphics& g, float x, float y, float w, const std::wstring& label) {
  float cy = y + 16.0f;
  gd::SolidBrush cb(col(224, 72, 68));
  g.FillEllipse(&cb, gd::RectF(x, cy - 8.0f, 16.0f, 16.0f));
  gd::Pen cp(col(255, 255, 255), 1.8f);
  cp.SetStartCap(gd::LineCapRound);
  cp.SetEndCap(gd::LineCapRound);
  g.DrawLine(&cp, x + 4.2f, cy + 0.2f, x + 7.0f, cy + 3.2f);
  g.DrawLine(&cp, x + 7.0f, cy + 3.2f, x + 11.8f, cy - 3.0f);
  text(g, label, x + 28.0f, y, w - 28.0f, 32.0f, 13.0f, kTextSoft, AlLeft, false, false, true);
}

// -------------------------------------------------------------------------------------------------
// Icones vetoriais da sidebar
// -------------------------------------------------------------------------------------------------
static void iconHome(gd::Graphics& g, float cx, float cy, const gd::Pen& p) {
  gd::GraphicsPath roof;
  roof.AddLine(cx - 12.0f, cy - 1.0f, cx, cy - 11.0f);
  roof.AddLine(cx, cy - 11.0f, cx + 12.0f, cy - 1.0f);
  g.DrawPath(&p, &roof);
  gd::GraphicsPath body;
  body.AddLine(cx - 9.0f, cy - 2.0f, cx - 9.0f, cy + 9.0f);
  body.AddLine(cx - 9.0f, cy + 9.0f, cx + 9.0f, cy + 9.0f);
  body.AddLine(cx + 9.0f, cy + 9.0f, cx + 9.0f, cy - 2.0f);
  g.DrawPath(&p, &body);
  g.DrawRectangle(&p, cx - 3.0f, cy + 2.0f, 6.0f, 7.0f);
}

static void iconMonitor(gd::Graphics& g, float cx, float cy, const gd::Pen& p) {
  gd::GraphicsPath r;
  makeRound(r, cx - 12.0f, cy - 9.0f, 24.0f, 15.5f, 2.5f);
  g.DrawPath(&p, &r);
  g.DrawLine(&p, cx, cy + 6.5f, cx, cy + 10.0f);
  g.DrawLine(&p, cx - 6.0f, cy + 10.0f, cx + 6.0f, cy + 10.0f);
}

static void iconGamepad(gd::Graphics& g, float cx, float cy, const gd::Pen& p) {
  gd::GraphicsPath r;
  makeRound(r, cx - 13.0f, cy - 7.0f, 26.0f, 14.0f, 6.5f);
  g.DrawPath(&p, &r);
  g.DrawLine(&p, cx - 8.0f, cy, cx - 3.2f, cy);
  g.DrawLine(&p, cx - 5.6f, cy - 2.6f, cx - 5.6f, cy + 2.6f);
  gd::Color pc;
  p.GetColor(&pc);
  gd::SolidBrush b(pc);
  g.FillEllipse(&b, gd::RectF(cx + 3.8f, cy - 3.4f, 3.4f, 3.4f));
  g.FillEllipse(&b, gd::RectF(cx + 7.4f, cy + 0.4f, 3.4f, 3.4f));
}

static void iconTrophy(gd::Graphics& g, float cx, float cy, const gd::Pen& p) {
  gd::GraphicsPath bowl;
  bowl.AddLine(cx - 9.0f, cy - 10.0f, cx + 9.0f, cy - 10.0f);
  bowl.AddLine(cx + 9.0f, cy - 10.0f, cx + 8.0f, cy - 3.5f);
  bowl.AddBezier(cx + 8.0f, cy - 3.5f, cx + 7.0f, cy + 1.0f, cx + 3.0f, cy + 2.5f, cx, cy + 2.5f);
  bowl.AddBezier(cx, cy + 2.5f, cx - 3.0f, cy + 2.5f, cx - 7.0f, cy + 1.0f, cx - 8.0f, cy - 3.5f);
  bowl.CloseFigure();
  g.DrawPath(&p, &bowl);
  gd::GraphicsPath hl;
  hl.AddBezier(cx - 9.0f, cy - 8.0f, cx - 15.0f, cy - 8.0f, cx - 14.0f, cy - 1.0f, cx - 7.5f, cy - 1.5f);
  g.DrawPath(&p, &hl);
  gd::GraphicsPath hr;
  hr.AddBezier(cx + 9.0f, cy - 8.0f, cx + 15.0f, cy - 8.0f, cx + 14.0f, cy - 1.0f, cx + 7.5f, cy - 1.5f);
  g.DrawPath(&p, &hr);
  g.DrawLine(&p, cx, cy + 2.5f, cx, cy + 8.0f);
  g.DrawLine(&p, cx - 7.0f, cy + 9.5f, cx + 7.0f, cy + 9.5f);
  g.DrawLine(&p, cx - 3.5f, cy + 6.0f, cx + 3.5f, cy + 6.0f);
}

static void iconGlobe(gd::Graphics& g, float cx, float cy, const gd::Pen& p) {
  g.DrawEllipse(&p, cx - 10.0f, cy - 10.0f, 20.0f, 20.0f);
  g.DrawEllipse(&p, cx - 4.5f, cy - 10.0f, 9.0f, 20.0f);
  g.DrawLine(&p, cx - 10.0f, cy, cx + 10.0f, cy);
  g.DrawArc(&p, cx - 8.5f, cy - 6.0f, 17.0f, 12.0f, 200.0f, 140.0f);
  g.DrawArc(&p, cx - 8.5f, cy - 6.0f, 17.0f, 12.0f, 20.0f, 140.0f);
}

static void drawSidebar(gd::Graphics& g, bool interactive) {
  static const wchar_t* labels[5] = {L"Início", L"Gráficos", L"Controles", L"Trofeus", L"Tradução PT-BR"};
  static const float cy[5] = {295.0f, 340.0f, 385.0f, 430.0f, 476.0f};
  for (int i = 0; i < 5; ++i) {
    float top = cy[i] - 21.5f, h = 43.0f;
    bool active = (g_tab == i);
    bool hov = interactive && !active && isHover(H_Tab, i);
    if (active) {
      fillRect(g, PANEL_L, top, 214.5f, h, col(43, 48, 54));
      hline(g, PANEL_L, PANEL_L + 214.5f, top + 0.5f, col(58, 64, 71), 1.0f);
      hline(g, PANEL_L, PANEL_L + 214.5f, top + h - 0.5f, col(34, 39, 45), 1.0f);
      fillRect(g, PANEL_L, top, 4.0f, h, col(231, 77, 72));
      fillRect(g, PANEL_L + 4.0f, top, 1.0f, h, col(255, 128, 116, 90));
    } else if (hov) {
      fillRect(g, PANEL_L, top, 214.5f, h, col(34, 39, 45));
    }
    gd::Color c = active ? col(242, 244, 246) : (hov ? col(226, 231, 236) : col(196, 203, 210));
    gd::Pen pen(c, 1.7f);
    pen.SetLineJoin(gd::LineJoinRound);
    pen.SetStartCap(gd::LineCapRound);
    pen.SetEndCap(gd::LineCapRound);
    float ix = 99.0f, iy = cy[i];
    switch (i) {
      case 0: iconHome(g, ix, iy, pen); break;
      case 1: iconMonitor(g, ix, iy, pen); break;
      case 2: iconGamepad(g, ix, iy, pen); break;
      case 3: iconTrophy(g, ix, iy, pen); break;
      default: iconGlobe(g, ix, iy, pen); break;
    }
    std::wstring label = (i == 3) ? std::wstring(L"Trof\u00e9us") : std::wstring(labels[i]);
    text(g, label, 121.0f, cy[i] - 16.0f, 160.0f, 32.0f, 16.0f, c, AlLeft, active);
    if (interactive) addHit(H_Tab, i, PANEL_L, top, 214.5f, h);
  }
}

// -------------------------------------------------------------------------------------------------
// Barra de titulo, rodape, modal e inicio
// -------------------------------------------------------------------------------------------------
static void drawTitleBar(gd::Graphics& g, bool interactive) {
  struct Btn { int id; float cx; };
  static const Btn btns[3] = {{H_Min, 1161.0f}, {H_Max, 1206.0f}, {H_Close, 1252.0f}};
  for (const Btn& b : btns) {
    bool hov = interactive && isHover(b.id, 0);
    if (hov) {
      fillRound(g, b.cx - 16.0f, 41.0f, 32.0f, 26.0f, 6.0f,
                b.id == H_Close ? col(196, 52, 48) : gd::Color(26, 255, 255, 255));
    }
    gd::Pen p(hov && b.id == H_Close ? col(255, 255, 255) : col(206, 212, 218), 1.5f);
    p.SetStartCap(gd::LineCapRound);
    p.SetEndCap(gd::LineCapRound);
    float cy = 54.0f;
    if (b.id == H_Min) {
      g.DrawLine(&p, b.cx - 5.0f, cy, b.cx + 5.0f, cy);
    } else if (b.id == H_Max) {
      gd::Pen rp((hov && b.id == H_Close) ? col(255, 255, 255) : col(206, 212, 218), 1.4f);
      g.DrawRectangle(&rp, b.cx - 5.0f, cy - 5.0f, 10.0f, 10.0f);
    } else {
      g.DrawLine(&p, b.cx - 4.5f, cy - 4.5f, b.cx + 4.5f, cy + 4.5f);
      g.DrawLine(&p, b.cx + 4.5f, cy - 4.5f, b.cx - 4.5f, cy + 4.5f);
    }
    if (interactive) addHit(b.id, 0, b.cx - 17.0f, 41.0f, 34.0f, 26.0f);
  }
}

static void drawFooter(gd::Graphics& g, bool interactive) {
  if (!g_status.empty()) {
    text(g, g_status, 840.0f, 680.0f, 380.0f, 34.0f, 12.5f, col(168, 176, 184), AlRight, false,
         false, true);
  }
  if (interactive) {
    bool hov = isHover(H_Gear, 0);
    if (hov) fillRound(g, 1226.0f, 679.0f, 36.0f, 36.0f, 8.0f, gd::Color(22, 255, 255, 255));
    addHit(H_Gear, 0, 1222.0f, 676.0f, 44.0f, 42.0f);
  }
}

static void drawHome(gd::Graphics& g) {
  // Botao JOGAR ja esta na arte base; o hover/realce e desenhado por cima.
  if (isHover(H_Play, 0)) {
    fillRound(g, 1030.0f, 543.0f, 223.0f, 65.0f, 10.0f, gd::Color(36, 255, 232, 222));
    strokeRound(g, 1030.0f, 543.0f, 223.0f, 65.0f, 10.0f, col(255, 172, 150, 210), 1.6f);
  }
  addHit(H_Play, 0, 1030.0f, 543.0f, 223.0f, 65.0f);
  // Selecao da pasta do jogo, ao lado do selo de versao.
  drawButton(g, 852.0f, 611.0f, 164.0f, 36.0f, L"Selecionar jogo", BtnSecondary, A_SelectGame);
}

static void drawModal(gd::Graphics& g) {
  fillRect(g, PANEL_L, PANEL_T, PANEL_R - PANEL_L, PANEL_B - PANEL_T, gd::Color(170, 5, 7, 10));
  addHit(H_ModalDim, 0, PANEL_L, PANEL_T, PANEL_R - PANEL_L, PANEL_B - PANEL_T);
  float dx = 452.0f, dy = 180.0f, dw = 440.0f, dh = 384.0f;
  fillRound(g, dx, dy, dw, dh, 14.0f, col(22, 26, 32));
  strokeRound(g, dx, dy, dw, dh, 14.0f, col(72, 80, 90), 1.2f);
  addHit(H_Action, A_DialogSink, dx, dy, dw, dh);

  text(g, L"Sobre", dx + 28.0f, dy + 16.0f, 260.0f, 34.0f, 22.0f, kText, AlLeft, true);
  // Botao X do modal
  bool xhov = isHover(H_ModalClose, 0);
  if (xhov) fillRound(g, dx + dw - 46.0f, dy + 19.0f, 28.0f, 28.0f, 6.0f, gd::Color(24, 255, 255, 255));
  {
    gd::Pen xp(xhov ? col(255, 255, 255) : col(170, 180, 190), 1.6f);
    xp.SetStartCap(gd::LineCapRound);
    xp.SetEndCap(gd::LineCapRound);
    float cx = dx + dw - 32.0f, cy = dy + 33.0f;
    g.DrawLine(&xp, cx - 5.0f, cy - 5.0f, cx + 5.0f, cy + 5.0f);
    g.DrawLine(&xp, cx + 5.0f, cy - 5.0f, cx - 5.0f, cy + 5.0f);
  }
  addHit(H_ModalClose, 0, dx + dw - 48.0f, dy + 17.0f, 32.0f, 32.0f);
  hline(g, dx + 28.0f, dx + dw - 28.0f, dy + 62.0f, gd::Color(28, 255, 255, 255));

  float tx = dx + 28.0f, tw = dw - 56.0f;
  text(g, L"Dead to Rights: Retribution \u2014 Launcher", tx, dy + 74.0f, tw, 26.0f, 15.5f, kText,
       AlLeft, true, false, true);
  text(g, L"Vers\u00e3o 1.0.0 \u2022 Native PC Build", tx, dy + 100.0f, tw, 22.0f, 12.5f,
       col(238, 92, 86), AlLeft, true, false, true);
  text(g,
       L"Launcher nativo Win32 em C++20 + GDI+, com repintura apenas em eventos e sem "
       L"Electron, WebView ou Direct3D.",
       tx, dy + 128.0f, tw, 38.0f, 12.0f, col(182, 191, 200), AlLeft, false, true);
  text(g,
       L"Jogo recompilado com ReXGlue 0.15.0, perfil de baixo consumo e sem exig\u00eancia de AVX2.",
       tx, dy + 168.0f, tw, 38.0f, 12.0f, col(182, 191, 200), AlLeft, false, true);
  text(g,
       L"Atalhos: F10 abre o overlay de gr\u00e1ficos no jogo \u2022 Esc fecha esta janela \u2022 "
       L"duplo clique na barra de t\u00edtulo maximiza.",
       tx, dy + 208.0f, tw, 38.0f, 12.0f, col(150, 160, 170), AlLeft, false, true);
  text(g,
       L"Trof\u00e9us: 50 conquistas originais (1000 G) com nomes e descri\u00e7\u00f5es em PT-BR e "
       L"som de desbloqueio.",
       tx, dy + 246.0f, tw, 38.0f, 12.0f, col(150, 160, 170), AlLeft, false, true);

  float by = dy + dh - 54.0f;
  drawButton(g, tx, by, 150.0f, 36.0f, L"Abrir pasta do jogo", BtnSecondary, A_OpenGame);
  drawButton(g, tx + 160.0f, by, 126.0f, 36.0f, L"Abrir README", BtnSecondary, A_OpenReadme);
  drawButton(g, tx + 296.0f, by, 88.0f, 36.0f, L"Fechar", BtnPrimary, A_CloseModal);
}

// -------------------------------------------------------------------------------------------------
// drawAll
// -------------------------------------------------------------------------------------------------
void drawAll(gd::Graphics& g) {
  g.SetCompositingMode(gd::CompositingModeSourceCopy);
  if (g_baseImg) g.DrawImage(g_baseImg, gd::RectF(0, 0, CW, CH));
  g.SetCompositingMode(gd::CompositingModeSourceOver);

  bool interactive = !g_modalAbout;
  drawSidebar(g, interactive);
  drawTitleBar(g, interactive);

  if (g_tab == 0) {
    drawHome(g);
  } else {
    // O logo assado na arte termina em x~485; cobre o resto visivel na sidebar para nao
    // deixar o logo cortado ao meio pelo painel de conteudo.
    gd::LinearGradientBrush cover(gd::PointF(0.0f, 72.0f), gd::PointF(0.0f, 262.0f),
                                  col(24, 31, 37), col(21, 28, 34));
    g.FillRectangle(&cover, gd::RectF(PANEL_L, 72.0f, 216.5f, 190.0f));
    // Painel de conteudo sobre a area do heroi
    gd::LinearGradientBrush bg(gd::PointF(282.0f, 71.0f), gd::PointF(1277.0f, 670.0f),
                               gd::Color(251, 14, 17, 21), gd::Color(252, 22, 26, 32));
    g.FillRectangle(&bg, gd::RectF(HERO_L, HERO_T, HERO_R - HERO_L, HERO_B - HERO_T));
    hline(g, HERO_L, HERO_R, HERO_T + 0.5f, gd::Color(18, 255, 255, 255));
    switch (g_tab) {
      case 1: drawGraphicsPage(g); break;
      case 2: drawControlsPage(g); break;
      case 3: drawTrophiesPage(g); break;
      case 4: drawTranslationPage(g); break;
      default: break;
    }
  }
  drawFooter(g, interactive);

  if (g_modalAbout) {
    g_hits.clear();
    drawModal(g);
  }
}
