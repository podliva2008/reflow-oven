#include "ws2812.h"
#include "app.h"
#include "esp32-hal-rmt.h"

// 24 bits per LED, one RMT item per bit (level0/duration0 = high pulse,
// level1/duration1 = low pulse). 2 LEDs = 48 items, fits in one 64-word block.
static rmt_data_t s_items[WS2812B_LED_COUNT * 24];
static rmt_obj_t* s_rmt = nullptr;

static uint8_t s_pixels[WS2812B_LED_COUNT][3]; // R, G, B (wire order handled in ws2812Show)
static bool s_dirty = true;
static bool s_initialised = false;
static uint32_t s_lastShowMs = 0;
static uint16_t s_minIntervalMs = 100;

static void pushBit(uint16_t& idx, bool one, bool last) {
  s_items[idx].level0 = 1;
  s_items[idx].duration0 = one ? WS2812_T1H_TICKS : WS2812_T0H_TICKS;
  s_items[idx].level1 = 0;
  s_items[idx].duration1 = last ? WS2812_RESET_TICKS
                                : (one ? WS2812_T1L_TICKS : WS2812_T0L_TICKS);
  idx++;
}

static void pushByte(uint16_t& idx, uint8_t value, bool lastByte) {
  for (int8_t bit = 7; bit >= 0; bit--) {
    bool one = (value >> bit) & 0x01;
    bool last = lastByte && (bit == 0);
    pushBit(idx, one, last);
  }
}

void ws2812Init() {
  memset(s_pixels, 0, sizeof(s_pixels));
  s_dirty = true;
  s_initialised = false;

  s_rmt = rmtInit(PIN_WS2812B, RMT_TX_MODE, RMT_MEM_64);
  if (!s_rmt) {
    Serial.printf("[WS2812B] init pin=%d FAILED (no RMT channel)\n", PIN_WS2812B);
    return;
  }
  float tick = rmtSetTick(s_rmt, WS2812_RMT_TICK_NS);
  s_initialised = true;
  Serial.printf("[WS2812B] init pin=%d leds=%d tick=%.1fns\n",
                PIN_WS2812B, WS2812B_LED_COUNT, tick);

  ws2812Show(); // latch a defined all-off state
}

void ws2812SetPixel(uint8_t index, uint8_t r, uint8_t g, uint8_t b) {
  if (index >= WS2812B_LED_COUNT) return;
  if (s_pixels[index][0] == r && s_pixels[index][1] == g && s_pixels[index][2] == b) return;
  s_pixels[index][0] = r;
  s_pixels[index][1] = g;
  s_pixels[index][2] = b;
  s_dirty = true;
}

void ws2812SetAll(uint8_t r, uint8_t g, uint8_t b) {
  for (uint8_t i = 0; i < WS2812B_LED_COUNT; i++) ws2812SetPixel(i, r, g, b);
}

void ws2812Clear() {
  ws2812SetAll(0, 0, 0);
}

bool ws2812IsDirty() {
  return s_dirty;
}

void ws2812Show() {
  s_lastShowMs = millis();
  s_dirty = false;
  if (!s_initialised || !s_rmt) return;

  uint16_t idx = 0;
  for (uint8_t i = 0; i < WS2812B_LED_COUNT; i++) {
    bool lastLed = (i == WS2812B_LED_COUNT - 1);
    // WS2812B wire order is GRB, most significant bit first.
    pushByte(idx, s_pixels[i][1], false);
    pushByte(idx, s_pixels[i][0], false);
    pushByte(idx, s_pixels[i][2], lastLed);
  }
  rmtWriteBlocking(s_rmt, s_items, idx);
}

void ws2812Update() {
  if (!s_dirty) return;
  uint32_t now = millis();
  if ((uint32_t)(now - s_lastShowMs) < s_minIntervalMs) return;
  ws2812Show();
}

void ws2812SetMinInterval(uint16_t ms) {
  s_minIntervalMs = ms;
}

uint16_t ws2812MinInterval() {
  return s_minIntervalMs;
}

void ws2812UpdateStatus() {
  if (!heat_onoff) {
    ws2812Clear();
    return;
  }
  bool cyanPhase = false;
  if (appIsReflow()) {
    ReflowPhase p = appReflowPhase();
    cyanPhase = (p == REFLOW_PREHEAT || p == REFLOW_SOAK || p == REFLOW_COOL);
  }
  uint8_t r = cyanPhase ? 0x5C : 0xFF;
  uint8_t g = cyanPhase ? 0xC8 : 0x7A;
  uint8_t b = cyanPhase ? 0xFF : 0x45;

  ws2812SetPixel(0, r, g, b);

  uint16_t pwr = percentIn > 100 ? 100 : percentIn;
  ws2812SetPixel(1, (uint8_t)((uint16_t)r * pwr / 100),
                    (uint8_t)((uint16_t)g * pwr / 100),
                    (uint8_t)((uint16_t)b * pwr / 100));
}
