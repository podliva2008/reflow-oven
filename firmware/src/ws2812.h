#ifndef _WS2812_H
#define _WS2812_H

#include <Arduino.h>
#include "pins.h"

// WS2812B LED chain on PIN_WS2812B (GPIO12), WS2812B_LED_COUNT LEDs (default 2).
// Uses the ESP32 Arduino core RMT HAL (esp32-hal-rmt.h) directly because the
// core's neopixelWrite() only drives a single LED. No external libraries.
//
// The pixel buffer is updated freely (ws2812SetPixel/ws2812SetAll/ws2812Clear);
// the actual RMT transmission only happens in ws2812Show() or, rate-limited
// and non-blocking for the caller, in ws2812Update().
//
// Boot strapping note: GPIO12 is MTDI. It must be LOW at reset (the LED data
// line idles LOW, so do not add a pull-up; a 10k pull-down to GND is safe).

#define WS2812_RMT_TICK_NS     100.0f
// Pulse lengths in RMT ticks (1 tick = 100 ns):
//   T0H 0.4 us, T0L 0.9 us, T1H 0.8 us, T1L 0.5 us, reset/latch 300 us
// (WS2812B: T0H 0.4+-0.15, T0L 0.85+-0.15, T1H 0.8+-0.15, T1L 0.45+-0.15,
//  reset >50 us; 300 us also satisfies newer WS2812B-V5 which needs >280 us.)
#define WS2812_T0H_TICKS       4
#define WS2812_T0L_TICKS       9
#define WS2812_T1H_TICKS       8
#define WS2812_T1L_TICKS       5
#define WS2812_RESET_TICKS     3000

#if (WS2812B_LED_COUNT < 1) || (WS2812B_LED_COUNT > 2)
#error "WS2812 RMT buffer is sized for 1-2 LEDs"
#endif

void ws2812Init();
void ws2812SetPixel(uint8_t index, uint8_t r, uint8_t g, uint8_t b); // buffers only
void ws2812SetAll(uint8_t r, uint8_t g, uint8_t b);
void ws2812Clear();
void ws2812Show();       // force immediate RMT transfer (~0.4 ms blocking)
void ws2812Update();     // push buffered pixels when dirty and interval elapsed
bool ws2812IsDirty();

void ws2812SetMinInterval(uint16_t ms); // rate limit for ws2812Update(), default 100 ms
uint16_t ws2812MinInterval();

// Maps the oven state to the LEDs (call after state changes, then ws2812Update()):
//   LED 0 = status colour: orange (ACCENT) for static heating / reflow PEAK,
//           cyan for reflow PREHEAT / SOAK / COOL; off when not heating
//   LED 1 = heater power meter: same colour scaled by percentIn (off at 0 %)
void ws2812UpdateStatus();

#endif
