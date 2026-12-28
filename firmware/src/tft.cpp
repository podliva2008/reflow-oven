#include "tft.h"
#include "app.h"

// -----------------------------------------------------------------------------
// UI ported from reference/tft_simulator.py (320x480 main canvas).
// Layout coordinates, focus/edit states, reflow graph and hints follow the
// simulator. The base palette stays dark (orange/cyan accent identity); the
// secondary gray tones are brightened and thin strokes/dots/bars are made
// thicker so elements that were barely visible read better at an angle.
// Fonts are the vendored TFT_eSPI GFX fonts (largest available is
// FreeSans24pt7b, so the big temperature is smaller than the 76 px simulator
// font). Non-ASCII glyphs (degree sign, middle dot, +/-) are drawn manually or
// replaced with ASCII equivalents because GFX fonts cover 0x20..0x7E only.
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
static const int16_t TEMP_BASE = 114; // baseline shifted up 4 px vs sim to clear badge
static const int16_t TEMP_TOP  = 82;  // top of the "C" block (TEMP_BASE - 32)
static const int16_t PANEL_X = 16, PANEL_Y = 162, PANEL_W = 288, PANEL_H = 158;
// Reflow badge sits between the temperature (bottom ~116) and the PWR bar (y 148):
// moved 5 px down vs the simulator so it is vertically centered in that gap.
static const int16_t BADGE_X = 88, BADGE_Y = 123, BADGE_W = 144, BADGE_H = 18;
// Dot strip in the Profile row: 9 dots spaced 8 px from x=100 to x=164 so the
// widest value ("RFLW", starts ~x=177 in FreeSansBold18pt7b) never touches it.
static const int16_t DOTS_X0 = 100, DOTS_DX = 8;

static const char* const LABEL_PROFILE = "Profile";
static const char* const LABEL_TARGET  = "Target";
static const char* const LABEL_TIMER   = "Timer";

struct UiCache {
  bool valid;
  bool up, dw, conv;
  int tempData;
  bool on, dyn, graph, endState;
  uint8_t phase, percent, focus, profile;
  bool editing;
  uint16_t target, timerSec;
  char timerText[12];
  uint16_t graphElapsed, graphTarget, graphCount, graphPeak;
  uint8_t hint;
  char ip[20];
};

static UiCache s_cache = {};
static uint8_t s_blinkPhase = 0; // advances once per UI refresh (~250 ms)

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

// Small right-aligned label (reflow graph axis values).
// NOTE: only GFX free fonts are compiled in (LOAD_GFXFF=1 without LOAD_GLCD),
// so the built-in font 1 must never be used for drawing.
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

// Right-aligned "<temp>°C" using the supplied font; degree sign drawn as a dot
// (filled so it stays visible at an angle).
static void drawTempRight(uint16_t tempC, int rightX, int cy, const GFXfont* font, uint16_t color) {
  char buf[8];
  snprintf(buf, sizeof(buf), "%u", tempC);
  tft.setFreeFont(font);
  tft.setTextColor(color);
  int wC = tft.textWidth("C");
  int xC = rightX - wC;
  tft.setTextDatum(MR_DATUM);
  tft.drawString("C", rightX, cy);
  tft.fillCircle(xC - 6, cy - 8, 2, color);
  tft.setTextDatum(MR_DATUM);
  tft.drawString(buf, xC - 12, cy);
}

static int drawTempCLeft(int x, int cy, uint16_t tempC, const GFXfont* font, uint16_t color) {
  char buf[8];
  snprintf(buf, sizeof(buf), "%u", tempC);
  tft.setFreeFont(font);
  tft.setTextColor(color);
  int wNum = tft.textWidth(buf);
  int wC = tft.textWidth("C");
  tft.setTextDatum(ML_DATUM);
  tft.drawString(buf, x, cy);
  tft.setTextDatum(ML_DATUM);
  tft.drawString("C", x + wNum + 10, cy);
  tft.drawCircle(x + wNum + 5, cy - 4, 1, color);
  return wNum + 10 + wC;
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
  } else {
    snprintf(out, outSize, "192.168.4.1");
  }
}

static int tempDataNow() {
  // Same integer math as simulator: int(100 * (tempetature / 4)) = tempetature * 25
  return (int)tempetature * 25;
}

// ---------------------------------------------------------------------------
// Region renderers (coordinates from reference tft_simulator.py)
// ---------------------------------------------------------------------------

static void drawStatus(bool up, bool dw, bool conv) {
  tft.fillRect(0, 0, SCREEN_W, 30, UI_BG);
  const char* names[3] = { "UP", "DW", "FAN" };
  bool active[3] = { up, dw, conv };
  for (int i = 0; i < 3; i++) {
    int cx = 70 + i * 90;
    uint16_t c = active[i] ? UI_ACCENT : UI_DIM;
    tft.fillCircle(cx - 16, 16, 4, c);
    drawTextLeft(names[i], cx - 8, 16, &FreeSansBold9pt7b, active[i] ? UI_TEXT : UI_DIM);
  }
}

static void drawTemp(int data) {
  // Region y 52..117; badge starts at y=118 so it is not disturbed.
  tft.fillRect(0, 52, SCREEN_W, 66, UI_BG);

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

static void drawPwr(bool on, bool dyn, uint8_t percent) {
  uint8_t pw = on ? percent : 0;
  // Clear without touching the badge area (x 88..231, y 123..140).
  tft.fillRect(0, BADGE_Y, BADGE_X, 28, UI_BG);
  tft.fillRect(BADGE_X + BADGE_W, BADGE_Y, SCREEN_W - (BADGE_X + BADGE_W), 28, UI_BG);
  tft.fillRect(0, BADGE_Y + BADGE_H, SCREEN_W, 152 - (BADGE_Y + BADGE_H), UI_BG);

  drawTextLeft("PWR", 24, 134, &FreeSans9pt7b, UI_MUTED);
  char pct[8];
  snprintf(pct, sizeof(pct), "%u%%", (unsigned)pw);
  drawTextRight(pct, 296, 134, &FreeSansBold9pt7b, on ? UI_TEXT : UI_MUTED);

  // Thicker 5 px bar so the fill level reads at an angle.
  tft.fillRoundRect(24, 147, 272, 5, 2, UI_LINE);
  if (pw > 0) {
    int w = (272 * (int)pw) / 100;
    if (w < 5) w = 5;
    tft.fillRoundRect(24, 147, w, 5, 2, dyn ? UI_CYAN : UI_ACCENT);
  }
}

static void drawBadge(bool dyn, uint8_t phase) {
  // Badge region x 88..231, y 123..140
  tft.fillRect(BADGE_X, BADGE_Y, BADGE_W, BADGE_H, UI_BG);
  if (!dyn) return;
  ReflowPhase p = (ReflowPhase)phase;
  bool cyanPhase = (p == REFLOW_PREHEAT || p == REFLOW_SOAK || p == REFLOW_COOL);
  uint16_t badgeCol = cyanPhase ? UI_CYAN : UI_ACCENT;
  tft.fillRoundRect(BADGE_X, BADGE_Y, BADGE_W, BADGE_H, 9, UI_RAISED);
  drawRoundRectThick(BADGE_X, BADGE_Y, BADGE_W, BADGE_H, 9, badgeCol, 2);
  // Phase name only: "REFLOW READY/PREHEAT" with the available GFX fonts is
  // 142..164 px wide and does not fit inside the 144 px badge. The active
  // profile (RFLW) is already shown in the Profile row / graph.
  const char* txt = appReflowPhaseName();
  drawTextCenter(txt, 160, BADGE_Y + BADGE_H / 2, &FreeSansBold9pt7b, badgeCol);
}

static void drawReflowGraph(uint8_t phase, uint16_t target, uint16_t peak,
                            uint16_t elapsed, const char* timerUnused) {
  (void)timerUnused;
  tft.fillRect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, UI_BG);
  tft.fillRoundRect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, 18, UI_SURFACE);
  drawRoundRectThick(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, 18, UI_CYAN, 2);

  const int px0 = PANEL_X + 44;        // 60 (6 px wider left gutter for axis labels)
  const int py0 = PANEL_Y + 26;        // 188
  const int pw  = PANEL_W - 60;        // 228 (same right edge x=288)
  const int ph  = PANEL_H - 46;        // 112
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

  // Header: phase + target on the left, elapsed/total on the right
  char left[32];
  snprintf(left, sizeof(left), "%s TGT %uC", appReflowPhaseName(), (unsigned)target);
  drawTextLeft(left, PANEL_X + 14, PANEL_Y + 14, &FreeSans9pt7b, UI_CYAN);
  char right[20];
  unsigned em = elapsed / 60;
  unsigned es = elapsed % 60;
  snprintf(right, sizeof(right), "%u:%02u/%u:00", em, es, (unsigned)(totalDur / 60));
  drawTextRight(right, PANEL_X + PANEL_W - 14, PANEL_Y + 14, &FreeSans9pt7b, UI_MUTED);
}

static void drawPanelRows(bool on, bool dyn, uint8_t focus, bool editing,
                          uint8_t profile, uint16_t target, const char* timerText) {
  tft.fillRect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, UI_BG);
  tft.fillRoundRect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, 18, UI_SURFACE);
  uint16_t outline = on ? (dyn ? UI_CYAN : UI_ACCENT) : UI_LINE;
  drawRoundRectThick(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, 18, outline, 2);

  const char* labels[3] = { LABEL_PROFILE, LABEL_TARGET, LABEL_TIMER };
  for (int i = 0; i < 3; i++) {
    int top = 166 + i * 50;
    int cy = top + 24;
    bool focused = ((int)focus == i) && !on;
    bool editingRow = focused && editing;
    if (focused) {
      tft.fillRoundRect(22, top, 276, 48, 12, UI_RAISED);
      if (editingRow) drawRoundRectThick(22, top, 276, 48, 12, UI_ACCENT, 2);
      tft.fillRoundRect(27, top + 14, 5, 20, 2, UI_ACCENT);
    }
    drawTextLeft(labels[i], 40, cy, &FreeSans9pt7b, focused ? UI_TEXT : UI_MUTED);
    uint16_t vcol = editingRow ? UI_ACCENT : (on ? UI_MUTED : UI_TEXT);

    if (i == 0) {
      for (int k = 0; k < APP_PROFILE_COUNT; k++) {
        bool selected = (k == profile);
        uint16_t dotCol = selected ? ((k == APP_REFLOW_PROFILE) ? UI_CYAN : UI_ACCENT) : UI_DIM;
        tft.fillCircle(DOTS_X0 + k * DOTS_DX, cy, selected ? 4 : 3, dotCol);
      }
      char val[12];
      if (dyn) snprintf(val, sizeof(val), "RFLW");
      else snprintf(val, sizeof(val), "%u/%u", (unsigned)(profile + 1), (unsigned)APP_PROFILE_COUNT);
      drawTextRight(val, 280, cy, &FreeSansBold18pt7b, vcol);
    } else if (i == 1) {
      drawTempRight(target, 280, cy, &FreeSansBold18pt7b, vcol);
    } else {
      drawTextRight(timerText, 280, cy, &FreeMono18pt7b, vcol);
    }
  }
}

// Partial redraw of only the Timer row value when heating (no focus highlight).
static void drawTimerRowOnly(bool on, uint8_t focus, bool editing, const char* timerText) {
  bool focused = ((int)focus == APP_FOCUS_TIMER) && !on;
  bool editingRow = focused && editing;
  tft.fillRect(24, 268, 272, 44, UI_SURFACE);
  if (focused) {
    // If the timer row is focused, redraw its highlight background/outline
    tft.fillRoundRect(22, 266, 276, 48, 12, UI_RAISED);
    if (editingRow) drawRoundRectThick(22, 266, 276, 48, 12, UI_ACCENT, 2);
    tft.fillRoundRect(27, 280, 5, 20, 2, UI_ACCENT);
  }
  drawTextLeft(LABEL_TIMER, 40, 290, &FreeSans9pt7b, focused ? UI_TEXT : UI_MUTED);
  uint16_t vcol = editingRow ? UI_ACCENT : (on ? UI_MUTED : UI_TEXT);
  drawTextRight(timerText, 280, 290, &FreeMono18pt7b, vcol);
}

static void drawAction(bool on, bool dyn, bool endState, uint8_t focus) {
  tft.fillRect(0, 326, SCREEN_W, 88, UI_BG);
  if (on) {
    tft.fillRoundRect(16, 338, 288, 70, 35, dyn ? UI_CYAN : UI_ACCENT);
    drawTextCenter("ON", 160, 373, &FreeSansBold24pt7b, UI_BG);
  } else {
    tft.fillRoundRect(16, 338, 288, 70, 35, UI_SURFACE);
    drawRoundRectThick(16, 338, 288, 70, 35, endState ? UI_ACCENT : UI_LINE, endState ? 3 : 2);
    drawTextCenter(endState ? "END" : "OFF", 160, 373, &FreeSansBold24pt7b,
                   endState ? UI_ACCENT : UI_TEXT);
    if ((int)focus == APP_FOCUS_ACTION) {
      drawRoundRectThick(11, 333, 298, 80, 40, UI_ACCENT, 3);
    }
  }
}

static void drawHint(uint8_t hint) {
  static const char* const hints[3] = {
    "RUN - click to stop",
    "Edit - rotate - click ok",
    "Nav - rotate - click edit"
  };
  tft.fillRect(0, 420, SCREEN_W, 30, UI_BG);
  drawTextCenter(hints[hint % 3], 160, 434, &FreeSans9pt7b, UI_MUTED);
}

static void drawIp(const char* ip) {
  tft.fillRect(0, 448, SCREEN_W, 28, UI_BG);
  drawTextCenter(ip, 160, 462, &FreeMono9pt7b, UI_DIM);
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
  tft.setFreeFont(&FreeSans9pt7b);
  s_cache.valid = false;
}

void tftInvalidate() {
  tft.fillScreen(UI_BG);
  s_cache.valid = false;
}

void outTFT_Screen() {
  // Snapshot current state
  bool on = heat_onoff;
  bool dyn = appIsReflow();
  uint8_t phase = (uint8_t)appReflowPhase();
  uint8_t focus = (uint8_t)appFocus();
  bool editing = appEditing();
  uint8_t profile = count_t_set;
  uint16_t target = maintainedTemperature;
  uint16_t timerSec = timeSetPowerOn;
  int tempData = tempDataNow();
  bool graph = dyn && on;
  bool endState = (timerSec == 0);
  uint16_t elapsed = appReflowElapsedSec();
  uint16_t histCount = appReflowHistoryCount();
  uint16_t peak = appReflowPeak();

  s_blinkPhase = (uint8_t)((s_blinkPhase + 1) & 0x03);
  bool blinkSpace = on && (timerSec < timeSet) && (s_blinkPhase >= 2);
  char timerText[12];
  formatTimer(timerText, sizeof(timerText), timerSec, blinkSpace);

  uint8_t hint = on ? 0 : (editing ? 1 : 2);
  char ip[20];
  readIpString(ip, sizeof(ip));

  if (!s_cache.valid) {
    tft.fillScreen(UI_BG);
    drawStatus(heat_up, heat_dw, convection);
    drawTemp(tempData);
    drawPwr(on, dyn, percentIn);
    drawBadge(dyn, phase);
    if (graph) drawReflowGraph(phase, target, peak, elapsed, timerText);
    else drawPanelRows(on, dyn, focus, editing, profile, target, timerText);
    drawAction(on, dyn, endState, focus);
    drawHint(hint);
    drawIp(ip);

    s_cache.valid = true;
    s_cache.up = heat_up; s_cache.dw = heat_dw; s_cache.conv = convection;
    s_cache.tempData = tempData;
    s_cache.on = on; s_cache.dyn = dyn; s_cache.graph = graph; s_cache.endState = endState;
    s_cache.phase = phase; s_cache.percent = percentIn; s_cache.focus = focus; s_cache.profile = profile;
    s_cache.editing = editing; s_cache.target = target; s_cache.timerSec = timerSec;
    snprintf(s_cache.timerText, sizeof(s_cache.timerText), "%s", timerText);
    s_cache.graphElapsed = elapsed; s_cache.graphTarget = target;
    s_cache.graphCount = histCount; s_cache.graphPeak = peak;
    s_cache.hint = hint;
    snprintf(s_cache.ip, sizeof(s_cache.ip), "%s", ip);
    return;
  }

  // Status row
  if (heat_up != s_cache.up || heat_dw != s_cache.dw || convection != s_cache.conv) {
    drawStatus(heat_up, heat_dw, convection);
    s_cache.up = heat_up; s_cache.dw = heat_dw; s_cache.conv = convection;
  }

  // Temperature
  if (tempData != s_cache.tempData) {
    drawTemp(tempData);
    s_cache.tempData = tempData;
  }

  // PWR row + badge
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
      drawReflowGraph(phase, target, peak, elapsed, timerText);
    }
  } else {
    bool rowsChanged = (focus != s_cache.focus) || (editing != s_cache.editing) ||
                       (profile != s_cache.profile) || (target != s_cache.target);
    bool timerChanged = (strcmp(timerText, s_cache.timerText) != 0);
    if (modeChanged || rowsChanged) {
      drawPanelRows(on, dyn, focus, editing, profile, target, timerText);
    } else if (timerChanged) {
      if (on) drawTimerRowOnly(on, focus, editing, timerText);
      else drawPanelRows(on, dyn, focus, editing, profile, target, timerText);
    }
  }

  // Action button
  if (on != s_cache.on || dyn != s_cache.dyn || endState != s_cache.endState ||
      focus != s_cache.focus || graph != s_cache.graph) {
    drawAction(on, dyn, endState, focus);
  }

  // Hint
  if (hint != s_cache.hint) {
    drawHint(hint);
  }

  // IP
  if (strcmp(ip, s_cache.ip) != 0) {
    drawIp(ip);
    snprintf(s_cache.ip, sizeof(s_cache.ip), "%s", ip);
  }

  // Update scalar cache
  s_cache.on = on; s_cache.dyn = dyn; s_cache.graph = graph; s_cache.endState = endState;
  s_cache.phase = phase; s_cache.percent = percentIn; s_cache.focus = focus;
  s_cache.profile = profile; s_cache.editing = editing; s_cache.target = target;
  s_cache.timerSec = timerSec;
  snprintf(s_cache.timerText, sizeof(s_cache.timerText), "%s", timerText);
  s_cache.graphElapsed = elapsed; s_cache.graphTarget = target;
  s_cache.graphCount = histCount; s_cache.graphPeak = peak;
  s_cache.hint = hint;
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
