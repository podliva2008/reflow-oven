# Reflow oven firmware (ESP32 / PlatformIO)

ESP32 firmware for the DEXP VN-3400 BL reflow oven conversion: MAX6675
thermocouple, PID heater control with SSR outputs, convection fan, web portal,
ILI9488 TFT UI, rotary encoder, TM1637 7-segment display, WS2812B status LEDs
and an active buzzer.

No touchscreen and no external libraries beyond the existing PlatformIO
dependencies (`GyverPortal@^3.6.6`, `TFT_eSPI@^2.5.43`, ESP32 Arduino core).

## Controls

The 5-pin rotary encoder replaces the touchscreen:

| Focus row | Rotate | Click |
|-----------|--------|-------|
| PROFILE   | Select `P1..P8` or `REFLOW` (virtual profile, not stored in EEPROM) | Enter edit (profiles) / start-stop (ACTION) |
| TEMP      | Change target temperature (while editing) | Enter editing |
| TIMER     | Change timer in 1-second steps, 60 s .. 3 h (while editing) | Enter editing |
| ACTION    | Toggle heat / start reflow | Toggle heat / start reflow |

- Click in edit mode confirms and leaves edit mode for that row; rotating in
  `REFLOW` profile browses the 8 stored profiles and `REFLOW`.
- Every encoder rotation event and click gives a short buzzer beep; rotation
  beeps are suppressed while heating and while an alarm sequence is playing.
- The web portal keeps working alongside the encoder and calls
  `tftInvalidate()` when it changes the profile/target from the browser.

## Pin map

All application pins are centralized in `src/pins.h`. The display pins remain
in `platformio.ini` because `TFT_eSPI` needs them at library compile time.

| Function | GPIO | Notes |
|----------|------|-------|
| TFT MOSI / SCLK / MISO | 23 / 18 / 19 | ILI9488 SPI |
| TFT CS / DC / RST | 5 / 4 / -1 | RST tied to board reset |
| MAX6675 CS / SCK / SO | 25 / 26 / 33 | bit-banged SPI |
| Heater 1 (top SSR) | 13 | Bresenham time-proportional drive |
| Heater 2 (bottom SSR) | 2 | **strapping pin**: must be LOW at boot (10k pull-down recommended) |
| Convection fan | 14 | on with heat, runs until &lt;= 45 °C |
| Electronics cooling | 21 | |
| Buzzer (active) | 27 | LEDC channel 10, duty controls loudness only |
| Encoder CLK (A) | 34 | input-only, no internal pull-up; **3.3 V only**, external 10k pull-up |
| Encoder DT (B) | 35 | input-only, no internal pull-up; **3.3 V only**, external 10k pull-up |
| Encoder SW | 39 (VN) | input-only, no internal pull-up; **3.3 V only**, external 10k pull-up |
| TM1637 DIO | 17 | also UART2 TX (UART2 unused) |
| TM1637 CLK | 15 | **strapping pin** MTDO: idles HIGH at boot (internal pull-up is compatible) |
| WS2812B data | 12 | **strapping pin** MTDI: must be LOW at reset; do **not** add a pull-up (a 10k pull-down to GND is safe) |

Former touch pins are free (GPIO16 = former TOUCH_CS, plus the former touch
I2C pins); EEPROM bytes 192/193 that held touch calibration are unused.

### Encoder wiring assumptions

- The encoder module is powered from **3.3 V** (ESP32 GPIOs are not 5 V
  tolerant).
- GPIO34/35/39 are input-only and have **no internal pull-ups**, so the encoder
  module must provide external 10k pull-ups on CLK, DT and SW to 3.3 V (if SW
  has none, add a 10k from SW to 3.3 V).
- Boot log `[ENC] idle CLK=1 DT=1 SW=1` should show all three lines high;
  if a line reads 0, the pull-up/wiring is missing.
- Rotation direction can be flipped with `ENCODER_INVERT_DIR` in `pins.h`.

### Peripheral behaviour

- **TFT (ILI9488 320x480)**: UI ported from `reference/tft_simulator.py`
  (not part of the firmware build): 9 profiles (P1..P8 + REFLOW), focus rows
  PROFILE / TEMP / TIMER / ACTION, reflow stages PREHEAT 150 °C 60 s,
  SOAK 180 °C 60 s, PEAK at profile peak 60 s, COOL 60 °C 60 s (240 s total),
  reflow graph with history, IP line and encoder hints. The dark palette
  keeps orange/cyan accents; secondary gray tones (labels, hints, grid,
  inactive dots, borders) are brightened and outlines, bars, dots and graph
  strokes are thicker (2-5 px) so previously faint elements read better at
  an angle.
  While a static profile is running, the Timer row shows the remaining time
  counting down (with a blinking colon), and the timer is edited in 1-second
  steps (the web portal still edits whole minutes and rounds down on save).
  Rendering is region-diffed via `outTFT_Screen()` and only uses GFX free
  fonts (the built-in font 1 is not compiled in; never call `setTextFont(1)`).
- **TM1637**: current temperature while heating; while idle it shows the
  active profile (`P1..P8`, `rEF`), the target temperature, or the timer
  `MM:SS` (with colon; `H:MM` + `F` above 99 min) depending on the focused
  row. Bus is only driven when the shown value changes. Init logs
  `[TM1637] init DIO=17 CLK=15 ACK=OK|FAIL`.
- **WS2812B (2 LEDs)**: driven with the core RMT HAL (`esp32-hal-rmt.h`),
  100 ns tick, 300 µs latch; dirty-checked, rate-limited (100 ms) push.
  LED 0 = status colour (orange for static heating / reflow PEAK, cyan for
  PREHEAT / SOAK / COOL, off when not heating); LED 1 = heater power scaled by
  `percentIn`. Init logs `[WS2812B] init pin=12 leds=2 tick=100.0ns`.
- **Buzzer**: active (self-oscillating), so the tone is fixed by the buzzer
  and cannot be changed by software. LEDC is used only as a duty-controlled
  driver: feedback beeps (rotation/click) run at ~68 % duty (700/1023), alarm
  beeps at 100 % duty (1023/1023).

## Build, flash, monitor

```powershell
# Build
& "C:\.platformio\penv\Scripts\pio.exe" run

# Flash (adjust the port)
& "C:\.platformio\penv\Scripts\pio.exe" run -t upload --upload-port COM7
```

Serial monitor: 115200 baud, DTR/RTS must not hold the board in reset
(set `DTR=False, RTS=True`, wait ~0.15 s, then `RTS=False`). PlatformIO
`monitor_dtr`/`monitor_rts` defaults can leave the CH340 board in download
mode.

Expected boot lines:

```
[ENC] idle CLK=1 DT=1 SW=1 (expected 1/1/1 with external pull-ups)
Ok_FS
[TM1637] init DIO=17 CLK=15 ACK=OK      (or ACK=FAIL if not wired/powered)
[WS2812B] init pin=12 leds=2 tick=100.0ns
WIFI_MODE_STA / WIFI_MODE_AP
```

The board scans WiFi, tries the stored SSID for up to 15 s and falls back to
AP mode (`192.168.4.1`) if the network is not present.

## Verification status

Verified on the bench device (serial logs and tests through temporary serial
key injection, removed before committing):

- Clean build (last: RAM 16.0 %, Flash 78.7 %).
- Boot log: encoder idle levels, LittleFS, TM1637 init line, WS2812B init
  line, WiFi fallback.
- Encoder state machine: nav cycle across all 4 focus rows, edit toggle,
  profile rotation P1..P8 -> REFLOW, target/timer changes, heat ON/OFF.
- Timer: 1-second edit steps (`45:00` -> `45:01` -> `44:59`) and static-run
  countdown of `timeSetPowerOn` (remaining seconds shown in the Timer field)
  verified via temporary serial injection.
- Reflow fix: selecting `REFLOW` and enabling heat no longer reboots; the
  earlier reset was the reflow graph drawing with the uncompiled built-in
  TFT_eSPI font 1.

Not verified on physical hardware yet:

- TM1637 module did not ACK on the bench unit (`ACK=FAIL`): check 3.3 V, GND
  and DIO=GPIO17 / CLK=GPIO15 wiring and pull-ups; the displayed values could
  not be checked visually.
- WS2812B colours/brightness and the RMT waveform on a scope.
- Physical encoder rotation/click (direction, detents per step) and the
  encoder pull-ups on GPIO34/35/39.
- Buzzer loudness/tone with the real active buzzer (duty change is in
  firmware, audible result not checked).
- Visual TFT layout on the physical ILI9488: badge position, graph labels,
  profile dot strip vs `RFLW`, brighter secondary colors and stroke widths at
  an angle, and the countdown timer field during a static run.
- No automated test for the reflow profile timing on real hardware.

## Reflow crash fix notes

`build_flags` sets `USER_SETUP_LOADED=1` and only `LOAD_GFXFF=1`, so TFT_eSPI's
built-in GLCD font 1 is not compiled in; only GFX free fonts exist in this
build. `drawSmallRight()` used `setTextFont(1)`, which left `gfxFont` NULL and
caused a `LoadProhibited` panic (`EXCVADDR 0x8`) in `TFT_eSPI::drawChar` when
the reflow graph was drawn. All drawing now uses GFX free fonts from
`TFT_eSPI/Fonts/GFXFF` (`FreeSans9/12/18/24pt7b`, `FreeSansBold9/18/24pt7b`,
`FreeMono9/18pt7b`), never `setTextFont(1)`.
