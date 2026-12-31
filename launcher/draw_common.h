// DeadToRightsLauncher - utilitarios de desenho compartilhados entre draw.cpp e pages.cpp.
#pragma once
#include "common.h"

enum TextAlign { AlLeft = 0, AlCenter = 1, AlRight = 2 };
enum BtnStyle { BtnPrimary = 0, BtnSecondary = 1, BtnOutline = 2 };

gd::Color col(int r, int g, int b, int a = 255);
gd::Color colA(gd::Color c, int a);
const gd::Font& uiFont(float px, bool semibold = false, bool bold = false);
void clearFontCache();
void text(gd::Graphics& g, const std::wstring& s, float x, float y, float w, float h, float px,
          gd::Color c, TextAlign align = AlLeft, bool semibold = false, bool wrap = false,
          bool ellipsis = false, bool bold = false);
float textWidth(gd::Graphics& g, const std::wstring& s, float px, bool semibold = false);
void fillRound(gd::Graphics& g, float x, float y, float w, float h, float r, gd::Color c);
void strokeRound(gd::Graphics& g, float x, float y, float w, float h, float r, gd::Color c,
                 float width = 1.0f);
void fillRect(gd::Graphics& g, float x, float y, float w, float h, gd::Color c);
void hline(gd::Graphics& g, float x0, float x1, float y, gd::Color c, float width = 1.0f);
void drawHeader(gd::Graphics& g, const std::wstring& title, const std::wstring& subtitle);
void drawCard(gd::Graphics& g, float x, float y, float w, float h, const std::wstring& title);
void drawButton(gd::Graphics& g, float x, float y, float w, float h, const std::wstring& label,
                BtnStyle style, int action, bool enabled = true);
void toggleRow(gd::Graphics& g, float x, float y, float w, const std::wstring& label, SId id);
void cycleRow(gd::Graphics& g, float x, float y, float w, const std::wstring& label, SId id);
void stepperRow(gd::Graphics& g, float x, float y, float w, const std::wstring& label, SId id);
void drawCheckLine(gd::Graphics& g, float x, float y, float w, const std::wstring& label);
bool isHover(int id, int param);

void drawGraphicsPage(gd::Graphics& g);
void drawControlsPage(gd::Graphics& g);
void drawTrophiesPage(gd::Graphics& g);
void drawTranslationPage(gd::Graphics& g);
