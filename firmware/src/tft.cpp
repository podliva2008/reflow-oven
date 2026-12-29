#include "tft.h"
#include "app.h"
#include "buttons.h"
#include "fonts_ru.h"
#include <math.h>
#include <string.h>

// -----------------------------------------------------------------------------
// Russian TFT UI (320x480 ILI9488, encoder-driven, no touchscreen).
//
// Layout (main screen):
//   y   0.. 40  header: "ТЕРМОПОД" + "НАСТРОЙКИ" button
//   y  42.. 80  three status cards: ВЕРХ / НИЗ / КОНВЕКЦИЯ (actual fan state)
//   y  82..147  live temperature
//   y 150..170  reflow ("ПАЙКА") phase badge
//   y 172..203  "МОЩНОСТЬ" label + percent + heater power bar
//   y 206..357  4-row panel: ПРОФИЛЬ / ЦЕЛЬ / ТАЙМЕР / ТЭНЫ
//               (replaced by the reflow graph while "ПАЙКА" is heating)
//   y 360..429  action button: СТАРТ / СТОП / ГОТОВО
//   y 444..477  IP address (no instruction/hint line)
//
// Settings screens are full-screen pages with their own focus/value cache.
// Palette stays dark (orange/cyan accents), secondary grays are brightened and
// strokes/dots/bars are thicker for readability at an angle.
//
// Fonts: ASCII digits use the stock TFT_eSPI GFX fonts, all Russian text uses
// the custom GFX free fonts from fonts_ru.h (UTF-8, Cyrillic + ASCII). Only GFX
// free fonts are compiled in (LOAD_GFXFF=1, no LOAD_GLCD), so font 1 must never
// be used for drawing.
// -----------------------------------------------------------------------------

static constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static constexpr uint16_t UI_BG      = rgb565(0x0D, 0x0E, 0x10);
static constexpr uint16_t UI_SURFACE = rgb565(0x16, 0x18, 0x1B);
static constexpr uint16_t UI_RAISED  = rgb565(0x24, 0x27, 0x2C);
static constexpr uint16_t UI_LINE    = rgb565(0x5A, 0x63, 0x70);
static constexpr uint16_t UI_TEXT    = rgb565(0xED, 0xEE, 0xF0);
static constexpr uint16_t UI_MUTED   = rgb565(0xA7, 0xAE, 0xBA);
static constexpr uint16_t UI_DIM     = rgb565(0x7C, 0x84, 0x90);
static constexpr uint16_t UI_ACCENT  = rgb565(0xFF, 0x7A, 0x45);
static constexpr uint16_t UI_CYAN    = rgb565(0x5C, 0xC8, 0xFF);

static const int16_t SCREEN_W = 320;
static const int16_t SCREEN_H = 480;

// Main screen geometry
static const int16_t TEMP_BASE = 146;
static const int16_t TEMP_TOP  = 114;
static const int16_t BADGE_X = 88, BADGE_Y = 150, BADGE_W = 144, BADGE_H = 20;
static const int16_t PANEL_X = 16, PANEL_Y = 206, PANEL_W = 288, PANEL_H = 152;
static const int16_t ROW_TOP0 = 211, ROW_H = 34, ROW_STEP = 36;
// Dot strip in the Profile row: 9 dots spaced 8 px, clear of the 90 px label
// and of the widest value ("ПАЙКА").
static const int16_t DOTS_X0 = 142, DOTS_DX = 8;
static const int16_t ACTION_X = 16, ACTION_Y = 365, ACTION_W = 288, ACTION_H = 60;

// Settings list geometry
static const int16_t LIST_ROW_H = 48;
static const int16_t LIST_ROW_GAP = 6;
static const int16_t NETS_VISIBLE = 10;
static const int16_t NETS_TOP = 48, NETS_ROW_H = 36, NETS_ROW_STEP = 39;
static const int16_t KEY_X0 = 9, KEY_Y0 = 88, KEY_W = 36, KEY_H = 38;
static const int16_t KEY_STEP_X = 38, KEY_STEP_Y = 41;

// ---------------------------------------------------------------------------
// Main screen cache
// ---------------------------------------------------------------------------

struct UiCache {
  bool valid;
  bool up, dw, fan;
  bool settingsFocus;
  int tempData;
  bool on, dyn, graph, endState;
  uint8_t phase, percent, focus, profile, heaterMode;
  bool editing;
  uint16_t target, timerSec;
  char timerText[12];
  uint16_t graphElapsed, graphTarget, graphCount, graphPeak;
  char ip[20];
};

static UiCache s_cache = {};

// ---------------------------------------------------------------------------
// Settings screen snapshot/cache
// ---------------------------------------------------------------------------

struct SettingsSnap {
  uint8_t screen;
  uint8_t focus;
  bool editing;
  uint8_t heaterMode;
  uint8_t wifiState;    // 0 none, 1 connected, 2 AP, 3 connecting
  bool scanRunning;
  bool scanFailed;
  uint8_t netCount;
  uint8_t passLen;
  uint8_t passPage;
  uint8_t errSum;
  uint8_t profile;
  bool invert;
  bool rotate;
  bool savedWifi;
  uint8_t btnMask;              // live pressed buttons (only on the КНОПКИ screen)
  uint8_t btnPins[BTN_COUNT];   // current sensor button pin assignment
  int tempData;
  uint32_t pidPeriod;
  float kp, ki, kd;
  int8_t netRssi[APP_WIFI_NET_MAX];
  char netName[APP_WIFI_NET_MAX][33];
  char wifiSsid[33];
  char savedSsid[33];
  char wifiIp[20];
  char selSsid[33];
  char pass[APP_WIFI_PASS_MAX + 1];
};

static SettingsSnap s_setSnap = {};
static bool s_setValid = false;
static AppScreen s_prevScreen = APP_SCREEN_MAIN;

// ---------------------------------------------------------------------------
// Small drawing helpers
// ---------------------------------------------------------------------------

static void drawTextLeft(const char* str, int x, int y, const GFXfont* font, uint16_t color) {
  tft.setFreeFont(font);
  tft.setTextColor(color);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(str, x, y);
}

static void drawTextRight(const char* str, int x, int y, const GFXfont* font, uint16_t color) {
  tft.setFreeFont(font);
  tft.setTextColor(color);
  tft.setTextDatum(MR_DATUM);
  tft.drawString(str, x, y);
}

static void drawTextCenter(const char* str, int x, int y, const GFXfont* font, uint16_t color) {
  tft.setFreeFont(font);
  tft.setTextColor(color);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(str, x, y);
}

// Small right-aligned label (reflow graph axis values, ASCII digits only).
// NOTE: only GFX free fonts are compiled in, never use setTextFont(1).
static void drawSmallRight(const char* str, int x, int y, uint16_t color) {
  tft.setFreeFont(&FreeSans9pt7b);
  tft.setTextColor(color);
  tft.setTextDatum(MR_DATUM);
  tft.drawString(str, x, y);
}

static void drawRoundRectThick(int x, int y, int w, int h, int r, uint16_t color, int thickness) {
  for (int i = 0; i < thickness; i++) {
    tft.drawRoundRect(x + i, y + i, w - 2 * i, h - 2 * i, r > i ? r - i : 0, color);
  }
}

// UTF-8 safe truncation with a trailing ".." so text never overflows its slot.
static void fitText(char* out, size_t outSize, const char* in, int maxW, const GFXfont* font) {
  tft.setFreeFont(font);
  strncpy(out, in, outSize - 1);
  out[outSize - 1] = '\0';
  if (tft.textWidth(out) <= maxW) return;

  char cand[76];
  while (true) {
    snprintf(cand, sizeof(cand), "%s..", out);
    if (tft.textWidth(cand) <= maxW || out[0] == '\0') {
      snprintf(out, outSize, "%s", cand);
      return;
    }
    size_t len = strlen(out);
    if (len == 0) return;
    size_t i = len - 1;
    while (i > 0 && ((uint8_t)out[i] & 0xC0) == 0x80) i--;
    out[i] = '\0';
  }
}

static void drawTextFitLeft(const char* s, int x, int y, int maxW, const GFXfont* font, uint16_t color) {
  char buf[72];
  fitText(buf, sizeof(buf), s, maxW, font);
  drawTextLeft(buf, x, y, font, color);
}

static void drawTextFitRight(const char* s, int x, int y, int maxW, const GFXfont* font, uint16_t color) {
  char buf[72];
  fitText(buf, sizeof(buf), s, maxW, font);
  drawTextRight(buf, x, y, font, color);
}

// Keep the tail of the string (used for long passwords in the entry box).
static void fitTailText(char* out, size_t outSize, const char* in, int maxW, const GFXfont* font) {
  tft.setFreeFont(font);
  snprintf(out, outSize, "%s", in);
  if (tft.textWidth(out) <= maxW) return;
  const char* p = in;
  while (*p) {
    uint8_t c = (uint8_t)*p;
    size_t step = 1;
    if ((c & 0xE0) == 0xC0) step = 2;
    else if ((c & 0xF0) == 0xE0) step = 3;
    else if ((c & 0xF8) == 0xF0) step = 4;
    size_t rem = strlen(p);
    if (step > rem) step = rem;
    p += step;
    if (tft.textWidth(p) <= maxW) {
      snprintf(out, outSize, "%s", p);
      return;
    }
  }
  out[0] = '\0';
}

// Right-aligned "<temp>°C"; the custom Cyrillic fonts include the degree sign.
static void drawTempRight(uint16_t tempC, int rightX, int cy, const GFXfont* font, uint16_t color) {
  char buf[12];
  snprintf(buf, sizeof(buf), "%u°C", (unsigned)tempC);
  drawTextRight(buf, rightX, cy, font, color);
}

static void formatTimer(char* out, size_t outSize, uint16_t sec, bool blinkSpace) {
  unsigned mm = sec / 60;
  unsigned ss = sec % 60;
  snprintf(out, outSize, "%u%c%02u", mm, blinkSpace ? ' ' : ':', ss);
}

static void readIpString(char* out, size_t outSize) {
  if (WiFi.status() == WL_CONNECTED) {
    IPAddress ipa = WiFi.localIP();
    snprintf(out, outSize, "%u.%u.%u.%u", ipa[0], ipa[1], ipa[2], ipa[3]);
    return;
  }
  wifi_mode_t m = WiFi.getMode();
  if (m == WIFI_MODE_AP || m == WIFI_MODE_APSTA) {
    IPAddress ipa = WiFi.softAPIP();
    snprintf(out, outSize, "%u.%u.%u.%u", ipa[0], ipa[1], ipa[2], ipa[3]);
    return;
  }
  snprintf(out, outSize, "192.168.4.1");
}

static int tempDataNow() {
  // Same integer math as the simulator: int(100 * (tempetature / 4)) = tempetature * 25
  return (int)tempetature * 25;
}

static void formatCalibTemp(char* buf, size_t n, int tempData) {
  if (tempData > 0 && tempData <= 35000) {
    int whole = tempData / 100;
    int frac = (tempData / 10) % 10;
    snprintf(buf, n, "%d.%d°C", whole, frac);
  } else {
    snprintf(buf, n, "--°C");
  }
}

// ---------------------------------------------------------------------------
// Main screen renderers
// ---------------------------------------------------------------------------

static void drawHeader(bool settingsFocused, bool on) {
  tft.fillRect(0, 0, SCREEN_W, 41, UI_BG);
  drawTextLeft("ТЕРМОПОД", 16, 18, &RuSansBold22, UI_TEXT);

  const int bx = 184, by = 6, bw = 128, bh = 28;
  bool active = settingsFocused && !on;
  if (active) {
    tft.fillRoundRect(bx, by, bw, bh, 14, UI_RAISED);
    drawRoundRectThick(bx, by, bw, bh, 14, UI_ACCENT, 2);
  } else {
    tft.fillRoundRect(bx, by, bw, bh, 14, UI_SURFACE);
    tft.drawRoundRect(bx, by, bw, bh, 14, UI_LINE);
  }
  drawTextCenter("НАСТРОЙКИ", bx + bw / 2, by + bh / 2 - 1, &RuSansBold18,
                 active ? UI_ACCENT : (on ? UI_DIM : UI_TEXT));
  tft.fillRect(0, 40, SCREEN_W, 1, UI_RAISED);
}

static void drawDotState(int cx, int cy, const char* text, bool active, uint16_t activeCol) {
  tft.setFreeFont(&RuSans18);
  int tw = tft.textWidth(text);
  const int r = 3, gap = 5;
  int total = 2 * r + gap + tw;
  int x0 = cx - total / 2;
  tft.fillCircle(x0 + r, cy + 1, r, active ? activeCol : UI_DIM);
  drawTextLeft(text, x0 + 2 * r + gap, cy, &RuSans18, active ? UI_TEXT : UI_DIM);
}

static void drawStatusCard(int x, int w, const char* label, bool active,
                           const char* stateText, uint16_t activeCol) {
  const int y = 42, h = 38;
  tft.fillRoundRect(x, y, w, h, 9, UI_SURFACE);
  drawRoundRectThick(x, y, w, h, 9, active ? activeCol : UI_LINE, 2);
  drawTextCenter(label, x + w / 2, y + 8, &RuSans18, active ? UI_TEXT : UI_MUTED);
  drawDotState(x + w / 2, y + 24, stateText, active, activeCol);
}

static void drawStatus(bool up, bool dw, bool fan) {
  tft.fillRect(0, 42, SCREEN_W, 38, UI_BG);
  drawStatusCard(10, 76, "ВЕРХ", up, up ? "ВКЛ" : "ВЫКЛ", UI_ACCENT);
  drawStatusCard(92, 70, "НИЗ", dw, dw ? "ВКЛ" : "ВЫКЛ", UI_ACCENT);
  drawStatusCard(168, 144, "КОНВЕКЦИЯ", fan, fan ? "ВКЛ" : "ВЫКЛ", UI_CYAN);
}

static void drawTemp(int data) {
  // Region y 82..147; badge starts at y=150.
  tft.fillRect(0, 82, SCREEN_W, 66, UI_BG);

  char whole[8];
  char frac[8];
  if (data > 0 && data <= 35000) {
    int w = data / 100;
    int f = data % 100;
    snprintf(whole, sizeof(whole), "%d", w);
    if (data >= 10000) snprintf(frac, sizeof(frac), ".%d", f / 10);
    else snprintf(frac, sizeof(frac), ".%02d", f);
  } else {
    snprintf(whole, sizeof(whole), "--");
    frac[0] = '\0';
  }

  tft.setFreeFont(&FreeSans24pt7b);
  tft.setTextColor(UI_TEXT);
  int mw = tft.textWidth(whole);
  tft.setFreeFont(&FreeSans18pt7b);
  int mf = frac[0] ? tft.textWidth(frac) : 0;
  tft.setFreeFont(&FreeSans12pt7b);
  int mu = 8 + tft.textWidth("C");

  int total = mw + mf + 6 + mu;
  int x0 = 160 - total / 2;

  tft.setFreeFont(&FreeSans24pt7b);
  tft.setTextColor(UI_TEXT);
  tft.setTextDatum(L_BASELINE);
  tft.drawString(whole, x0, TEMP_BASE);

  if (frac[0]) {
    tft.setFreeFont(&FreeSans18pt7b);
    tft.setTextColor(UI_MUTED);
    tft.setTextDatum(L_BASELINE);
    tft.drawString(frac, x0 + mw, TEMP_BASE);
  }

  int xDeg = x0 + mw + mf + 6;
  tft.setFreeFont(&FreeSans12pt7b);
  tft.setTextColor(UI_MUTED);
  tft.setTextDatum(TL_DATUM);
  tft.drawString("C", xDeg + 8, TEMP_TOP);
  tft.fillCircle(xDeg + 3, TEMP_TOP + 4, 2, UI_MUTED);
}

static void drawBadge(bool dyn, uint8_t phase) {
  tft.fillRect(BADGE_X, BADGE_Y, BADGE_W, BADGE_H, UI_BG);
  if (!dyn) return;
  ReflowPhase p = (ReflowPhase)phase;
  bool cyanPhase = (p == REFLOW_PREHEAT || p == REFLOW_SOAK || p == REFLOW_COOL);
  uint16_t badgeCol = cyanPhase ? UI_CYAN : UI_ACCENT;
  tft.fillRoundRect(BADGE_X, BADGE_Y, BADGE_W, BADGE_H, 10, UI_RAISED);
  drawRoundRectThick(BADGE_X, BADGE_Y, BADGE_W, BADGE_H, 10, badgeCol, 2);
  drawTextCenter(appReflowPhaseName(), 160, BADGE_Y + BADGE_H / 2 - 1,
                 &RuSansBold18, badgeCol);
}

static void drawPwr(bool on, bool dyn, uint8_t percent) {
  uint8_t pw = on ? percent : 0;
  tft.fillRect(0, 172, SCREEN_W, 32, UI_BG);

  drawTextLeft("МОЩНОСТЬ", 24, 180, &RuSans18, UI_MUTED);
  char pct[8];
  snprintf(pct, sizeof(pct), "%u%%", (unsigned)pw);
  drawTextRight(pct, 296, 180, &RuSansBold18, on ? UI_TEXT : UI_MUTED);

  // Thicker 6 px bar so the fill level reads at an angle.
  tft.fillRoundRect(24, 194, 272, 6, 3, UI_LINE);
  if (pw > 0) {
    int w = (272 * (int)pw) / 100;
    if (w < 6) w = 6;
    tft.fillRoundRect(24, 194, w, 6, 3, dyn ? UI_CYAN : UI_ACCENT);
  }
}

static void drawReflowGraph(uint8_t phase, uint16_t target, uint16_t peak,
                            uint16_t elapsed) {
  (void)phase;
  (void)target;
  tft.fillRect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, UI_BG);
  tft.fillRoundRect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, 16, UI_SURFACE);
  drawRoundRectThick(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, 16, UI_CYAN, 2);

  const int px0 = PANEL_X + 44;        // 60
  const int py0 = PANEL_Y + 32;        // 238
  const int pw  = PANEL_W - 60;        // 228
  const int ph  = PANEL_H - 50;        // 102
  const int totalDur = APP_REFLOW_TOTAL_SEC;
  const int maxT = (peak + 15 > 260) ? (peak + 15) : 260;

  auto toXY = [&](float tSec, float tempC, int& x, int& y) {
    float fx = tSec / (float)totalDur;
    if (fx < 0) fx = 0;
    if (fx > 1) fx = 1;
    float fy = tempC / (float)maxT;
    if (fy < 0) fy = 0;
    if (fy > 1) fy = 1;
    x = px0 + (int)(fx * pw + 0.5f);
    y = py0 + ph - (int)(fy * ph + 0.5f);
  };

  // Grid lines + temperature labels
  int levels[3] = { 0, 150, (int)peak };
  for (int i = 0; i < 3; i++) {
    int gx, gy;
    toXY(0, (float)levels[i], gx, gy);
    tft.fillRect(px0, gy, pw, 2, UI_LINE);
    char lbl[8];
    snprintf(lbl, sizeof(lbl), "%d", levels[i]);
    drawSmallRight(lbl, px0 - 5, gy, UI_MUTED);
  }

  // Target profile (dashed cyan): (0,25) -> stages
  struct Pt { float t; float temp; };
  Pt pts[5];
  pts[0] = { 0.0f, 25.0f };
  pts[1] = { 60.0f, 150.0f };
  pts[2] = { 120.0f, 180.0f };
  pts[3] = { 180.0f, (float)peak };
  pts[4] = { 240.0f, 60.0f };
  for (int i = 0; i < 4; i++) {
    int x1, y1, x2, y2;
    toXY(pts[i].t, pts[i].temp, x1, y1);
    toXY(pts[i + 1].t, pts[i + 1].temp, x2, y2);
    int dx = x2 - x1, dy = y2 - y1;
    int len = (int)(sqrtf((float)(dx * dx + dy * dy)) + 0.5f);
    if (len <= 0) continue;
    for (int p = 0; p < len; p += 7) {
      int p2 = p + 4;
      if (p2 > len) p2 = len;
      int xa = x1 + dx * p / len, ya = y1 + dy * p / len;
      int xb = x1 + dx * p2 / len, yb = y1 + dy * p2 / len;
      tft.drawLine(xa, ya, xb, yb, UI_CYAN);
      tft.drawLine(xa, ya + 1, xb, yb + 1, UI_CYAN);
    }
  }

  // Actual temperature history (orange, 3 px)
  uint16_t n = appReflowHistoryCount();
  const AppReflowPoint* hist = appReflowHistory();
  if (n >= 2) {
    int prevX = 0, prevY = 0;
    for (uint16_t i = 0; i < n; i++) {
      int x, y;
      toXY((float)hist[i].tSec, hist[i].tempC, x, y);
      if (i > 0) {
        tft.drawLine(prevX, prevY, x, y, UI_ACCENT);
        tft.drawLine(prevX, prevY + 1, x, y + 1, UI_ACCENT);
        tft.drawLine(prevX, prevY + 2, x, y + 2, UI_ACCENT);
      }
      prevX = x;
      prevY = y;
    }
    tft.fillCircle(prevX, prevY, 4, UI_ACCENT);
  }

  // Header: Russian phase name on the left, elapsed/total on the right.
  drawTextLeft(appReflowPhaseName(), PANEL_X + 14, PANEL_Y + 15, &RuSansBold18, UI_CYAN);
  char right[20];
  unsigned em = elapsed / 60;
  unsigned es = elapsed % 60;
  snprintf(right, sizeof(right), "%u:%02u/%u:00", em, es, (unsigned)(totalDur / 60));
  drawTextRight(right, PANEL_X + PANEL_W - 14, PANEL_Y + 15, &RuSans18, UI_MUTED);
}

static void drawRowBg(int top, int h, bool focused) {
  if (!focused) return;
  tft.fillRoundRect(16, top, 288, h, 12, UI_RAISED);
  drawRoundRectThick(16, top, 288, h, 12, UI_ACCENT, 2);
  tft.fillRoundRect(22, top + (h - 20) / 2, 5, 20, 2, UI_ACCENT);
}

static void drawPanelRows(bool on, bool dyn, uint8_t focus, bool editing,
                          uint8_t profile, uint16_t target, const char* timerText,
                          uint8_t heaterMode) {
  static const char* const labels[4] = { "ПРОФИЛЬ", "ЦЕЛЬ", "ТАЙМЕР", "ТЭНЫ" };
  tft.fillRect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, UI_BG);
  tft.fillRoundRect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, 16, UI_SURFACE);
  uint16_t outline = on ? (dyn ? UI_CYAN : UI_ACCENT) : UI_LINE;
  drawRoundRectThick(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, 16, outline, 2);

  for (int i = 0; i < 4; i++) {
    int top = ROW_TOP0 + i * ROW_STEP;
    int cy = top + 16;
    bool focused = ((int)focus == i) && !on;
    bool editingRow = focused && editing;
    if (focused) {
      tft.fillRoundRect(16, top, 288, ROW_H, 12, UI_RAISED);
      if (editingRow) drawRoundRectThick(16, top, 288, ROW_H, 12, UI_ACCENT, 2);
      tft.fillRoundRect(22, top + 7, 5, 20, 2, UI_ACCENT);
    }
    drawTextLeft(labels[i], 36, cy, &RuSans18, focused ? UI_TEXT : UI_MUTED);
    uint16_t vcol = editingRow ? UI_ACCENT : (on ? UI_MUTED : UI_TEXT);

    if (i == 0) {
      for (int k = 0; k < APP_PROFILE_COUNT; k++) {
        bool selected = (k == profile);
        uint16_t dotCol = selected ? ((k == APP_REFLOW_PROFILE) ? UI_CYAN : UI_ACCENT) : UI_DIM;
        tft.fillCircle(DOTS_X0 + k * DOTS_DX, cy + 1, selected ? 4 : 3, dotCol);
      }
      drawTextRight(appProfileName(profile), 280, cy, &RuSansBold18, vcol);
    } else if (i == 1) {
      drawTempRight(target, 280, cy, &RuSansBold18, vcol);
    } else if (i == 2) {
      drawTextRight(timerText, 280, cy, &FreeMono18pt7b, vcol);
    } else {
      drawTextRight(appHeaterModeName(heaterMode), 280, cy, &RuSansBold18, vcol);
    }
  }
}

// Partial redraw of only the Timer row value when heating (no focus highlight).
static void drawTimerRowOnly(bool on, uint8_t focus, bool editing, const char* timerText) {
  static const char* const label = "ТАЙМЕР";
  const int rowIndex = 2;
  int top = ROW_TOP0 + rowIndex * ROW_STEP;
  int cy = top + 16;
  bool focused = ((int)focus == rowIndex) && !on;
  bool editingRow = focused && editing;

  tft.fillRect(22, top + 1, 276, ROW_H - 2, UI_SURFACE);
  if (focused) {
    tft.fillRoundRect(16, top, 288, ROW_H, 12, UI_RAISED);
    if (editingRow) drawRoundRectThick(16, top, 288, ROW_H, 12, UI_ACCENT, 2);
    tft.fillRoundRect(22, top + 7, 5, 20, 2, UI_ACCENT);
  }
  drawTextLeft(label, 36, cy, &RuSans18, focused ? UI_TEXT : UI_MUTED);
  uint16_t vcol = editingRow ? UI_ACCENT : (on ? UI_MUTED : UI_TEXT);
  drawTextRight(timerText, 280, cy, &FreeMono18pt7b, vcol);
}

static void drawAction(bool on, bool dyn, bool endState, uint8_t focus) {
  tft.fillRect(0, 360, SCREEN_W, 70, UI_BG);
  if (on) {
    tft.fillRoundRect(ACTION_X, ACTION_Y, ACTION_W, ACTION_H, 30, dyn ? UI_CYAN : UI_ACCENT);
    drawTextCenter("СТОП", 160, ACTION_Y + ACTION_H / 2 - 2, &RuSansBold22, UI_BG);
  } else {
    tft.fillRoundRect(ACTION_X, ACTION_Y, ACTION_W, ACTION_H, 30, UI_SURFACE);
    drawRoundRectThick(ACTION_X, ACTION_Y, ACTION_W, ACTION_H, 30,
                       endState ? UI_ACCENT : UI_LINE, endState ? 3 : 2);
    drawTextCenter(endState ? "ГОТОВО" : "СТАРТ", 160, ACTION_Y + ACTION_H / 2 - 2,
                   &RuSansBold22, endState ? UI_ACCENT : UI_TEXT);
    if ((int)focus == APP_FOCUS_ACTION) {
      drawRoundRectThick(ACTION_X - 5, ACTION_Y - 5, ACTION_W + 10, ACTION_H + 10,
                         35, UI_ACCENT, 3);
    }
  }
}

static void drawIp(const char* ip) {
  tft.fillRect(0, 444, SCREEN_W, 34, UI_BG);
  drawTextCenter(ip, 160, 460, &FreeMono9pt7b, UI_DIM);
}

// ---------------------------------------------------------------------------
// Settings screen helpers
// ---------------------------------------------------------------------------

static int listTopForCount(int n) {
  int total = n * LIST_ROW_H + (n - 1) * LIST_ROW_GAP;
  int top = 48 + (422 - total) / 2;
  if (top < 48) top = 48;
  return top;
}

static void drawScreenHeader(const char* title, const char* subtitle) {
  drawTextLeft(title, 16, 18, &RuSansBold22, UI_TEXT);
  if (subtitle && subtitle[0]) {
    drawTextFitRight(subtitle, 304, 19, 170, &RuSans18, UI_MUTED);
  }
  tft.fillRect(0, 40, SCREEN_W, 1, UI_RAISED);
}

static const char* wifiStateText(uint8_t st) {
  switch (st) {
    case 1: return "ПОДКЛЮЧЕНО";
    case 2: return "ТОЧКА ДОСТУПА";
    case 3: return "ПОДКЛЮЧЕНИЕ";
    default: return "НЕ ПОДКЛЮЧЕНО";
  }
}

static const char* wifiStateShort(uint8_t st) {
  switch (st) {
    case 1: return "ПОДКЛЮЧЕНО";
    case 2: return "ТОЧКА ДОСТУПА";
    case 3: return "ПОДКЛЮЧЕНИЕ";
    default: return "НЕТ СЕТИ";
  }
}

// Returns status: 0 none, 1 station connected, 2 AP mode, 3 connecting.
static uint8_t wifiStatusNow(char* ipOut, size_t ipSize, char* ssidOut, size_t ssidSize) {
  wifi_mode_t mode = WiFi.getMode();
  bool ap = (mode == WIFI_MODE_AP || mode == WIFI_MODE_APSTA);

  if (wifiConnecting) {
    snprintf(ssidOut, ssidSize, "%s", WiFi_ssid.c_str());
    if (ap) {
      IPAddress a = WiFi.softAPIP();
      snprintf(ipOut, ipSize, "IP: %u.%u.%u.%u", a[0], a[1], a[2], a[3]);
    } else {
      snprintf(ipOut, ipSize, "IP: --");
    }
    return 3;
  }
  if (WiFi.status() == WL_CONNECTED) {
    IPAddress a = WiFi.localIP();
    snprintf(ipOut, ipSize, "IP: %u.%u.%u.%u", a[0], a[1], a[2], a[3]);
    String s = WiFi.SSID();
    if (s.length() == 0) s = WiFi_ssid;
    snprintf(ssidOut, ssidSize, "%s", s.c_str());
    return 1;
  }
  if (ap) {
    IPAddress a = WiFi.softAPIP();
    snprintf(ipOut, ipSize, "IP: %u.%u.%u.%u", a[0], a[1], a[2], a[3]);
    snprintf(ssidOut, ssidSize, "%s", WiFi_ssidAP.c_str());
    return 2;
  }
  snprintf(ssidOut, ssidSize, "%s", WiFi_ssid.c_str());
  snprintf(ipOut, ipSize, "IP: --");
  return 0;
}

static void buildSettingsSnap(SettingsSnap& s, AppScreen scr) {
  memset(&s, 0, sizeof(s));
  s.screen = (uint8_t)scr;
  s.focus = appSettingsFocus();
  s.editing = appSettingsEditing();
  s.heaterMode = appHeaterMode();
  s.profile = count_t_set;
  s.kp = Kp;
  s.ki = Ki;
  s.kd = Kd;
  s.pidPeriod = periodPID;
  s.errSum = errSumMax;
  s.invert = invert_tft;
  s.rotate = rotate_tft;
  for (uint8_t i = 0; i < BTN_COUNT; i++) {
    s.btnPins[i] = buttonsGetPin(i);
    if (scr == APP_SCREEN_BUTTONS && buttonsIsPressed(i)) s.btnMask |= (uint8_t)(1u << i);
  }
  snprintf(s.savedSsid, sizeof(s.savedSsid), "%s", WiFi_ssid.c_str());
  s.savedWifi = (WiFi_ssid.length() > 0);
  s.scanRunning = appWifiScanning();
  s.scanFailed = appWifiScanFailed();
  s.netCount = appWifiNetworkCount();
  if (s.netCount > APP_WIFI_NET_MAX) s.netCount = APP_WIFI_NET_MAX;
  for (uint8_t i = 0; i < s.netCount; i++) {
    snprintf(s.netName[i], sizeof(s.netName[i]), "%s", appWifiNetworkName(i));
    s.netRssi[i] = appWifiNetworkRssi(i);
  }
  s.passLen = appWifiPassLen();
  s.passPage = appWifiPassPage();
  snprintf(s.pass, sizeof(s.pass), "%s", appWifiPass());
  snprintf(s.selSsid, sizeof(s.selSsid), "%s", appWifiSelectedSsid());
  s.wifiState = wifiStatusNow(s.wifiIp, sizeof(s.wifiIp), s.wifiSsid, sizeof(s.wifiSsid));
  // Only the calibration screen displays the live temperature, so do not let
  // temperature updates force redraws of the other settings pages.
  s.tempData = (scr == APP_SCREEN_CALIB) ? tempDataNow() : 0;
}

static void drawSettingsRoot(const SettingsSnap& s) {
  static const char* const items[APP_SETTINGS_ITEM_COUNT] = {
    "ТЭНЫ", "PID", "WiFi", "ДИСПЛЕЙ", "КНОПКИ", "КАЛИБРОВКА", "НАЗАД"
  };
  drawScreenHeader("НАСТРОЙКИ", nullptr);
  int top0 = listTopForCount(APP_SETTINGS_ITEM_COUNT);
  for (int i = 0; i < APP_SETTINGS_ITEM_COUNT; i++) {
    int top = top0 + i * (LIST_ROW_H + LIST_ROW_GAP);
    int cy = top + LIST_ROW_H / 2 - 1;
    bool focused = (s.focus == i);
    bool isBack = (i == APP_SETTINGS_ITEM_COUNT - 1);
    drawRowBg(top, LIST_ROW_H, focused);
    drawTextLeft(items[i], 36, cy, &RuSansBold18,
                 isBack ? (focused ? UI_TEXT : UI_MUTED) : UI_TEXT);

    char val[40] = "";
    uint16_t vcol = UI_MUTED;
    if (i == 0) {
      snprintf(val, sizeof(val), "%s", appHeaterModeName(s.heaterMode));
    } else if (i == 1) {
      snprintf(val, sizeof(val), "Kp %.2f", s.kp);
    } else if (i == 2) {
      snprintf(val, sizeof(val), "%s", wifiStateShort(s.wifiState));
    } else if (i == 5) {
      snprintf(val, sizeof(val), "СКОРО");
      vcol = UI_DIM;
    }
    if (val[0]) drawTextRight(val, 288, cy, &RuSans18, vcol);
  }
}

static void drawSettingsHeaters(const SettingsSnap& s) {
  static const char* const items[APP_HEATERS_ITEM_COUNT] = {
    "ВЕРХ", "НИЗ", "ОБА", "НАЗАД"
  };
  drawScreenHeader("ТЭНЫ", "ВЕРХ · НИЗ · ОБА");
  int top0 = listTopForCount(APP_HEATERS_ITEM_COUNT);
  for (int i = 0; i < APP_HEATERS_ITEM_COUNT; i++) {
    int top = top0 + i * (LIST_ROW_H + LIST_ROW_GAP);
    int cy = top + LIST_ROW_H / 2 - 1;
    bool focused = (s.focus == i);
    bool isBack = (i == APP_HEATERS_ITEM_COUNT - 1);
    drawRowBg(top, LIST_ROW_H, focused);
    if (!isBack) {
      bool selected = ((uint8_t)i == s.heaterMode);
      drawTextLeft(items[i], 36, cy, &RuSansBold18,
                   selected ? UI_TEXT : (focused ? UI_TEXT : UI_MUTED));
      drawTextRight(selected ? "ВКЛ" : "ВЫКЛ", 288, cy, &RuSans18,
                    selected ? UI_ACCENT : UI_DIM);
    } else {
      drawTextLeft(items[i], 36, cy, &RuSansBold18, focused ? UI_TEXT : UI_MUTED);
    }
  }
}

static void drawSettingsPid(const SettingsSnap& s) {
  static const char* const labels[APP_PID_ITEM_COUNT] = {
    "Kp", "Ki", "Kd", "ПЕРИОД, МС", "ИНТЕГРАЛ", "НАЗАД"
  };
  drawScreenHeader("PID", appProfileName(s.profile));
  int top0 = listTopForCount(APP_PID_ITEM_COUNT);
  for (int i = 0; i < APP_PID_ITEM_COUNT; i++) {
    int top = top0 + i * (LIST_ROW_H + LIST_ROW_GAP);
    int cy = top + LIST_ROW_H / 2 - 1;
    bool focused = (s.focus == i);
    bool isBack = (i == APP_PID_ITEM_COUNT - 1);
    bool editingRow = focused && s.editing && !isBack;
    drawRowBg(top, LIST_ROW_H, focused);
    drawTextLeft(labels[i], 36, cy, &RuSansBold18,
                 isBack ? (focused ? UI_TEXT : UI_MUTED) : UI_TEXT);
    if (isBack) continue;

    char val[16];
    if (i == 0) snprintf(val, sizeof(val), "%.2f", s.kp);
    else if (i == 1) snprintf(val, sizeof(val), "%.2f", s.ki);
    else if (i == 2) snprintf(val, sizeof(val), "%.2f", s.kd);
    else if (i == 3) snprintf(val, sizeof(val), "%lu", (unsigned long)s.pidPeriod);
    else snprintf(val, sizeof(val), "%u", (unsigned)s.errSum);
    drawTextRight(val, 288, cy, &RuSansBold18, editingRow ? UI_ACCENT : UI_TEXT);
    if (editingRow) {
      tft.setFreeFont(&RuSansBold18);
      int vw = tft.textWidth(val);
      tft.fillRect(288 - vw, top + 35, vw, 2, UI_ACCENT);
    }
  }
}

static void drawSettingsDisplay(const SettingsSnap& s) {
  static const char* const items[APP_DISPLAY_ITEM_COUNT] = {
    "ИНВЕРСИЯ", "ПОВОРОТ 180°", "НАЗАД"
  };
  drawScreenHeader("ДИСПЛЕЙ", nullptr);
  int top0 = listTopForCount(APP_DISPLAY_ITEM_COUNT);
  for (int i = 0; i < APP_DISPLAY_ITEM_COUNT; i++) {
    int top = top0 + i * (LIST_ROW_H + LIST_ROW_GAP);
    int cy = top + LIST_ROW_H / 2 - 1;
    bool focused = (s.focus == i);
    bool isBack = (i == APP_DISPLAY_ITEM_COUNT - 1);
    drawRowBg(top, LIST_ROW_H, focused);
    drawTextLeft(items[i], 36, cy, &RuSansBold18,
                 isBack ? (focused ? UI_TEXT : UI_MUTED) : UI_TEXT);
    if (!isBack) {
      bool on = (i == 0) ? s.invert : s.rotate;
      drawTextRight(on ? "ВКЛ" : "ВЫКЛ", 288, cy, &RuSans18, on ? UI_ACCENT : UI_DIM);
    }
  }
}

static void drawSettingsWifi(const SettingsSnap& s) {
  static const char* const items[APP_WIFI_ITEM_COUNT] = {
    "ВЫБРАТЬ СЕТЬ", "ЗАБЫТЬ СЕТЬ", "НАЗАД"
  };
  drawScreenHeader("WiFi", nullptr);

  // Connection status card
  tft.fillRoundRect(16, 48, 288, 72, 12, UI_SURFACE);
  tft.drawRoundRect(16, 48, 288, 72, 12, UI_LINE);
  uint16_t dotCol, txtCol;
  switch (s.wifiState) {
    case 1: dotCol = UI_CYAN; txtCol = UI_TEXT; break;
    case 2: dotCol = UI_ACCENT; txtCol = UI_TEXT; break;
    case 3: dotCol = UI_ACCENT; txtCol = UI_MUTED; break;
    default: dotCol = UI_DIM; txtCol = UI_DIM; break;
  }
  tft.fillCircle(30, 64, 4, dotCol);
  drawTextLeft(wifiStateText(s.wifiState), 42, 63, &RuSansBold18, txtCol);
  if (s.wifiSsid[0]) {
    drawTextFitLeft(s.wifiSsid, 24, 83, 272, &RuSans18, UI_MUTED);
  } else {
    drawTextLeft("СЕТЬ НЕ ВЫБРАНА", 24, 83, &RuSans18, UI_DIM);
  }
  drawTextLeft(s.wifiIp, 24, 101, &RuSans18, UI_MUTED);

  const int top0 = 134;
  for (int i = 0; i < APP_WIFI_ITEM_COUNT; i++) {
    int top = top0 + i * (LIST_ROW_H + LIST_ROW_GAP);
    int cy = top + LIST_ROW_H / 2 - 1;
    bool focused = (s.focus == i);
    drawRowBg(top, LIST_ROW_H, focused);
    uint16_t col = UI_TEXT;
    if (i == 1 && !s.savedWifi) col = focused ? UI_MUTED : UI_DIM;
    else if (i == 2) col = focused ? UI_TEXT : UI_MUTED;
    drawTextLeft(items[i], 36, cy, &RuSansBold18, col);
  }
}

static void drawSettingsWifiNets(const SettingsSnap& s) {
  drawScreenHeader("ВЫБОР СЕТИ", nullptr);

  if (s.scanRunning) {
    drawTextCenter("ПОИСК СЕТЕЙ...", 160, 225, &RuSansBold18, UI_TEXT);
    drawTextCenter("НАЖАТЬ - ОТМЕНА", 160, 259, &RuSans18, UI_MUTED);
    return;
  }

  int total = (int)s.netCount + 2;
  int focus = (int)s.focus;
  if (focus >= total) focus = total - 1;
  if (focus < 0) focus = 0;

  int maxOffset = total > NETS_VISIBLE ? total - (int)NETS_VISIBLE : 0;
  int offset = focus - (int)NETS_VISIBLE + 1;
  if (offset < 0) offset = 0;
  if (offset > maxOffset) offset = maxOffset;

  int shown = total - offset;
  if (shown > NETS_VISIBLE) shown = (int)NETS_VISIBLE;

  for (int r = 0; r < shown; r++) {
    int idx = offset + r;
    int top = NETS_TOP + r * NETS_ROW_STEP;
    int cy = top + NETS_ROW_H / 2 - 1;
    bool focused = (idx == focus);
    drawRowBg(top, NETS_ROW_H, focused);

    if (idx < (int)s.netCount) {
      const char* name = s.netName[idx];
      bool saved = (s.savedSsid[0] && strcmp(s.savedSsid, name) == 0);
      drawTextFitLeft(name, 36, cy, 200, &RuSans18, saved ? UI_CYAN : UI_TEXT);
      char rssi[8];
      snprintf(rssi, sizeof(rssi), "%d", (int)s.netRssi[idx]);
      drawTextRight(rssi, 288, cy, &RuSans18, focused ? UI_TEXT : UI_MUTED);
    } else if (idx == (int)s.netCount) {
      drawTextLeft("ОБНОВИТЬ", 36, cy, &RuSansBold18, UI_TEXT);
    } else {
      drawTextLeft("НАЗАД", 36, cy, &RuSansBold18, focused ? UI_TEXT : UI_MUTED);
    }
  }

  char foot[56];
  if (s.scanFailed) {
    snprintf(foot, sizeof(foot), "ОШИБКА ПОИСКА");
  } else if (s.netCount == 0) {
    snprintf(foot, sizeof(foot), "СЕТИ НЕ НАЙДЕНЫ");
  } else {
    int pages = (total + (int)NETS_VISIBLE - 1) / (int)NETS_VISIBLE;
    int page = offset / (int)NETS_VISIBLE + 1;
    snprintf(foot, sizeof(foot), "НАЙДЕНО: %u   СТР %d/%d",
             (unsigned)s.netCount, page, pages);
  }
  drawTextCenter(foot, 160, 456, &RuSans18, UI_MUTED);
}

static void drawKeyBox(int x, int y, int w, int h, bool focused, bool primary,
                       const char* label) {
  if (focused) {
    tft.fillRoundRect(x, y, w, h, 8, UI_ACCENT);
  } else {
    tft.fillRoundRect(x, y, w, h, 8, UI_SURFACE);
    tft.drawRoundRect(x, y, w, h, 8, primary ? UI_CYAN : UI_LINE);
  }
  drawTextCenter(label, x + w / 2, y + h / 2 - 1, &RuSansBold18,
                 focused ? UI_BG : (primary ? UI_CYAN : UI_TEXT));
}

static void drawSettingsWifiPass(const SettingsSnap& s) {
  drawScreenHeader("ПАРОЛЬ", s.selSsid);

  // Password entry box
  tft.fillRoundRect(9, 46, 302, 36, 10, UI_SURFACE);
  tft.drawRoundRect(9, 46, 302, 36, 10, UI_LINE);
  if (s.passLen == 0) {
    drawTextLeft("ВВЕДИТЕ ПАРОЛЬ", 22, 63, &RuSans18, UI_DIM);
  } else {
    char shown[72];
    fitTailText(shown, sizeof(shown), s.pass, 270, &RuSansBold18);
    drawTextLeft(shown, 22, 63, &RuSansBold18, UI_TEXT);
    tft.setFreeFont(&RuSansBold18);
    int w = tft.textWidth(shown);
    int curX = 22 + w + 3;
    if (curX < 300) tft.fillRect(curX, 54, 2, 18, UI_ACCENT);
  }

  // 8x7 character grid
  for (int i = 0; i < APP_WIFI_KEY_COUNT; i++) {
    int col = i % APP_WIFI_KEY_COLS;
    int row = i / APP_WIFI_KEY_COLS;
    int x = KEY_X0 + col * KEY_STEP_X;
    int y = KEY_Y0 + row * KEY_STEP_Y;
    char ch[2] = { appWifiKeyChar((uint8_t)i), 0 };
    if (ch[0] == 0) ch[0] = ' ';
    drawKeyBox(x, y, KEY_W, KEY_H, (int)s.focus == i, false, ch);
  }

  // Action keys (2x2): Aa / УДАЛИТЬ, ОТМЕНА / ПОДКЛЮЧИТЬ
  struct ActionKey { int idx; int x; int y; const char* label; bool primary; };
  static const ActionKey acts[4] = {
    { APP_WIFI_KEY_CASE,     9, 378, "Aa",          false },
    { APP_WIFI_KEY_DEL,    161, 378, "УДАЛИТЬ",     false },
    { APP_WIFI_KEY_CANCEL,   9, 416, "ОТМЕНА",      false },
    { APP_WIFI_KEY_CONNECT, 161, 416, "ПОДКЛЮЧИТЬ", true  }
  };
  for (int i = 0; i < 4; i++) {
    drawKeyBox(acts[i].x, acts[i].y, 150, 34, (int)s.focus == acts[i].idx,
               acts[i].primary, acts[i].label);
  }
}

// НАСТРОЙКИ -> КНОПКИ: pin assignment for the 4 sensor buttons plus a live
// input test card. Physical button presses do not trigger any action on this
// screen (see appButton), so each pad can be identified safely.
static void drawSettingsButtons(const SettingsSnap& s) {
  static const char* const items[APP_BUTTONS_ITEM_COUNT] = {
    "ВВЕРХ", "ВНИЗ", "ПЛЮС", "МИНУС", "НАЗАД"
  };
  static const char* const pressNames[BTN_COUNT] = {
    "ВВЕРХ", "ВНИЗ", "ПЛЮС", "МИНУС"
  };
  drawScreenHeader("КНОПКИ", nullptr);

  // Live test card
  tft.fillRoundRect(16, 48, 288, 72, 12, UI_SURFACE);
  tft.drawRoundRect(16, 48, 288, 72, 12, UI_LINE);
  drawTextCenter("НАЖМИТЕ КНОПКУ", 160, 66, &RuSans18, UI_MUTED);
  int pressed = -1;
  for (uint8_t i = 0; i < BTN_COUNT; i++) {
    if (s.btnMask & (uint8_t)(1u << i)) {
      pressed = (int)i;
      break;
    }
  }
  if (pressed >= 0) {
    char line[40];
    snprintf(line, sizeof(line), "НАЖАТО: %s", pressNames[pressed]);
    drawTextCenter(line, 160, 94, &RuSansBold18, UI_CYAN);
  } else {
    drawTextCenter("НЕТ НАЖАТИЯ", 160, 94, &RuSansBold18, UI_DIM);
  }

  const int top0 = 130;
  for (int i = 0; i < APP_BUTTONS_ITEM_COUNT; i++) {
    int top = top0 + i * (LIST_ROW_H + LIST_ROW_GAP);
    int cy = top + LIST_ROW_H / 2 - 1;
    bool focused = (s.focus == i);
    bool isBack = (i == APP_BUTTONS_ITEM_COUNT - 1);
    drawRowBg(top, LIST_ROW_H, focused);
    if (isBack) {
      drawTextLeft(items[i], 36, cy, &RuSansBold18, focused ? UI_TEXT : UI_MUTED);
      continue;
    }
    bool live = (s.btnMask & (uint8_t)(1u << i)) != 0;
    bool editingRow = focused && s.editing;
    drawTextLeft(items[i], 36, cy, &RuSansBold18,
                 live ? UI_CYAN : (focused ? UI_TEXT : UI_MUTED));
    char pinText[12];
    snprintf(pinText, sizeof(pinText), "GPIO%u", (unsigned)s.btnPins[i]);
    uint16_t vcol = editingRow ? UI_ACCENT : (live ? UI_CYAN : UI_TEXT);
    drawTextRight(pinText, 288, cy, &RuSansBold18, vcol);
    if (editingRow) {
      tft.setFreeFont(&RuSansBold18);
      int vw = tft.textWidth(pinText);
      tft.fillRect(288 - vw, top + 35, vw, 2, UI_ACCENT);
    }
  }
}

static void drawCalibTemp(int tempData) {
  char buf[16];
  formatCalibTemp(buf, sizeof(buf), tempData);
  drawTextCenter(buf, 160, 117, &RuSansBold32, UI_TEXT);
}

static void drawSettingsCalib(const SettingsSnap& s) {
  drawScreenHeader("КАЛИБРОВКА", nullptr);
  tft.fillRoundRect(16, 54, 288, 104, 14, UI_SURFACE);
  tft.drawRoundRect(16, 54, 288, 104, 14, UI_LINE);
  drawTextCenter("ТЕКУЩАЯ ТЕМПЕРАТУРА", 160, 75, &RuSans18, UI_MUTED);
  drawCalibTemp(s.tempData);
  drawTextCenter("КАЛИБРОВКА ТЕРМОПАРЫ", 160, 190, &RuSans18, UI_MUTED);
  drawTextCenter("ФУНКЦИЯ В РАЗРАБОТКЕ", 160, 214, &RuSans18, UI_DIM);

  int top = 396;
  drawRowBg(top, LIST_ROW_H, true);
  drawTextLeft("НАЗАД", 36, top + LIST_ROW_H / 2 - 1, &RuSansBold18, UI_TEXT);
}

static void drawSettingsFull(const SettingsSnap& s) {
  switch ((AppScreen)s.screen) {
    case APP_SCREEN_SETTINGS:  drawSettingsRoot(s); break;
    case APP_SCREEN_HEATERS:   drawSettingsHeaters(s); break;
    case APP_SCREEN_PID:       drawSettingsPid(s); break;
    case APP_SCREEN_WIFI:      drawSettingsWifi(s); break;
    case APP_SCREEN_WIFI_NETS: drawSettingsWifiNets(s); break;
    case APP_SCREEN_WIFI_PASS: drawSettingsWifiPass(s); break;
    case APP_SCREEN_DISPLAY:   drawSettingsDisplay(s); break;
    case APP_SCREEN_BUTTONS:   drawSettingsButtons(s); break;
    case APP_SCREEN_CALIB:     drawSettingsCalib(s); break;
    default: break;
  }
}

static void outSettings(AppScreen scr) {
  SettingsSnap cur;
  buildSettingsSnap(cur, scr);

  if (!s_setValid || s_setSnap.screen != cur.screen) {
    tft.fillScreen(UI_BG);
    drawSettingsFull(cur);
    memcpy(&s_setSnap, &cur, sizeof(cur));
    s_setValid = true;
    return;
  }
  if (memcmp(&cur, &s_setSnap, sizeof(cur)) == 0) return;

  // Calibration screen: refresh only the live temperature when that is the
  // only changed value (avoid flicker while the sensor updates 4x per second).
  if (scr == APP_SCREEN_CALIB) {
    int newTemp = cur.tempData;
    cur.tempData = s_setSnap.tempData;
    if (memcmp(&cur, &s_setSnap, sizeof(cur)) == 0) {
      tft.fillRect(20, 96, 280, 56, UI_SURFACE);
      drawCalibTemp(newTemp);
      cur.tempData = newTemp;
      memcpy(&s_setSnap, &cur, sizeof(cur));
      return;
    }
    cur.tempData = newTemp;
  }

  tft.fillScreen(UI_BG);
  drawSettingsFull(cur);
  memcpy(&s_setSnap, &cur, sizeof(cur));
  s_setValid = true;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void initTFT() {
  tft.init();
  tft.invertDisplay(invert_tft); // Для IPS дисплея
  if (rotate_tft) tft.setRotation(2);
  else tft.setRotation(0);

  tft.fillScreen(UI_BG);
  tft.setFreeFont(&RuSans18);
  s_cache.valid = false;
  s_setValid = false;
  s_prevScreen = APP_SCREEN_MAIN;
}

void tftInvalidate() {
  // Do not fill the screen here: the next outTFT_Screen() performs a full
  // cached redraw, and filling twice would only add a visible delay.
  s_cache.valid = false;
  s_setValid = false;
}

void outTFT_Screen() {
  AppScreen scr = appScreen();
  if (scr != APP_SCREEN_MAIN) {
    // Settings screens use their own cache; invalidate main so returning to
    // the main screen performs a full redraw.
    s_cache.valid = false;
    s_prevScreen = scr;
    outSettings(scr);
    return;
  }
  if (s_prevScreen != APP_SCREEN_MAIN) {
    s_cache.valid = false;
    s_setValid = false;
    s_prevScreen = APP_SCREEN_MAIN;
  }

  // Snapshot current state
  bool on = heat_onoff;
  bool dyn = appIsReflow();
  uint8_t phase = (uint8_t)appReflowPhase();
  uint8_t focus = (uint8_t)appFocus();
  bool editing = appEditing();
  uint8_t profile = count_t_set;
  uint8_t heaterMode = appHeaterMode();
  // In the "ПАЙКА" profile the ЦЕЛЬ row edits the reflow peak, not the
  // per-second PID stage target (maintainedTemperature).
  uint16_t target = dyn ? appReflowPeak() : maintainedTemperature;
  uint16_t timerSec = timeSetPowerOn;
  int tempData = tempDataNow();
  bool fanNow = appFanActive();
  bool graph = dyn && on;
  bool endState = (timerSec == 0);
  uint16_t elapsed = appReflowElapsedSec();
  uint16_t histCount = appReflowHistoryCount();
  uint16_t peak = appReflowPeak();
  bool settingsFocus = (focus == APP_FOCUS_SETTINGS);

  // Time-based blinking colon (500 ms on/off) independent of UI poll rate.
  bool blinkSpace = on && (timerSec < timeSet) && ((millis() / 500) & 1);
  char timerText[12];
  formatTimer(timerText, sizeof(timerText), timerSec, blinkSpace);

  char ip[20];
  readIpString(ip, sizeof(ip));

  if (!s_cache.valid) {
    tft.fillScreen(UI_BG);
    drawHeader(settingsFocus, on);
    drawStatus(heat_up, heat_dw, fanNow);
    drawTemp(tempData);
    drawBadge(dyn, phase);
    drawPwr(on, dyn, percentIn);
    if (graph) drawReflowGraph(phase, target, peak, elapsed);
    else drawPanelRows(on, dyn, focus, editing, profile, target, timerText, heaterMode);
    drawAction(on, dyn, endState, focus);
    drawIp(ip);

    s_cache.valid = true;
    s_cache.up = heat_up; s_cache.dw = heat_dw; s_cache.fan = fanNow;
    s_cache.settingsFocus = settingsFocus;
    s_cache.tempData = tempData;
    s_cache.on = on; s_cache.dyn = dyn; s_cache.graph = graph; s_cache.endState = endState;
    s_cache.phase = phase; s_cache.percent = percentIn; s_cache.focus = focus;
    s_cache.profile = profile; s_cache.heaterMode = heaterMode;
    s_cache.editing = editing; s_cache.target = target; s_cache.timerSec = timerSec;
    snprintf(s_cache.timerText, sizeof(s_cache.timerText), "%s", timerText);
    s_cache.graphElapsed = elapsed; s_cache.graphTarget = target;
    s_cache.graphCount = histCount; s_cache.graphPeak = peak;
    snprintf(s_cache.ip, sizeof(s_cache.ip), "%s", ip);
    return;
  }

  // Header (settings button focus/dim state)
  if (settingsFocus != s_cache.settingsFocus || on != s_cache.on) {
    drawHeader(settingsFocus, on);
  }

  // Status cards: enabled heaters + actual convection fan state
  if (heat_up != s_cache.up || heat_dw != s_cache.dw || fanNow != s_cache.fan) {
    drawStatus(heat_up, heat_dw, fanNow);
    s_cache.up = heat_up; s_cache.dw = heat_dw; s_cache.fan = fanNow;
  }

  // Temperature
  if (tempData != s_cache.tempData) {
    drawTemp(tempData);
    s_cache.tempData = tempData;
  }

  // Power row + reflow phase badge
  bool pwrChanged = (percentIn != s_cache.percent) || (on != s_cache.on) || (dyn != s_cache.dyn);
  if (pwrChanged) {
    drawPwr(on, dyn, percentIn);
  }
  bool badgeChanged = (dyn != s_cache.dyn) || (dyn && phase != s_cache.phase);
  if (badgeChanged) {
    drawBadge(dyn, phase);
  }

  // Panel / reflow graph
  bool modeChanged = (on != s_cache.on) || (dyn != s_cache.dyn) || (graph != s_cache.graph);
  if (graph) {
    bool graphChanged = (elapsed != s_cache.graphElapsed) ||
                        (target != s_cache.graphTarget) ||
                        (histCount != s_cache.graphCount) ||
                        (peak != s_cache.graphPeak) ||
                        (phase != s_cache.phase);
    if (graphChanged || modeChanged) {
      drawReflowGraph(phase, target, peak, elapsed);
    }
  } else {
    bool rowsChanged = (focus != s_cache.focus) || (editing != s_cache.editing) ||
                       (profile != s_cache.profile) || (target != s_cache.target) ||
                       (heaterMode != s_cache.heaterMode);
    bool timerChanged = (strcmp(timerText, s_cache.timerText) != 0);
    if (modeChanged || rowsChanged) {
      drawPanelRows(on, dyn, focus, editing, profile, target, timerText, heaterMode);
    } else if (timerChanged) {
      if (on) drawTimerRowOnly(on, focus, editing, timerText);
      else drawPanelRows(on, dyn, focus, editing, profile, target, timerText, heaterMode);
    }
  }

  // Action button
  if (on != s_cache.on || dyn != s_cache.dyn || endState != s_cache.endState ||
      focus != s_cache.focus || graph != s_cache.graph) {
    drawAction(on, dyn, endState, focus);
  }

  // IP line
  if (strcmp(ip, s_cache.ip) != 0) {
    drawIp(ip);
    snprintf(s_cache.ip, sizeof(s_cache.ip), "%s", ip);
  }

  // Update scalar cache
  s_cache.settingsFocus = settingsFocus;
  s_cache.on = on; s_cache.dyn = dyn; s_cache.graph = graph; s_cache.endState = endState;
  s_cache.phase = phase; s_cache.percent = percentIn; s_cache.focus = focus;
  s_cache.profile = profile; s_cache.heaterMode = heaterMode; s_cache.editing = editing;
  s_cache.target = target; s_cache.timerSec = timerSec;
  snprintf(s_cache.timerText, sizeof(s_cache.timerText), "%s", timerText);
  s_cache.graphElapsed = elapsed; s_cache.graphTarget = target;
  s_cache.graphCount = histCount; s_cache.graphPeak = peak;
}

void initBuzzer(uint16_t duration, int count) {
  if (duration == 0) {
    ledcWrite(PIN_SOUND_CHANNEL, 0);
    settingAlarm = false;
    countBeep = 0;
    return;
  }
  durationBeep = duration / 10;
  durationBeepSave = durationBeep;
  if (count > 0) countBeep = count;
}
