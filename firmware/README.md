# Reflow oven firmware (ESP32 / PlatformIO)

ESP32 firmware for the DEXP VN-3400 BL reflow oven conversion: MAX6675
thermocouple, PID heater control with SSR outputs, convection fan, web portal,
Russian ILI9488 TFT UI, rotary encoder, four external sensor buttons, TM1637
7-segment display, WS2812B status LEDs and an active buzzer.

No touchscreen and no external libraries beyond the existing PlatformIO
dependencies (`GyverPortal@^3.6.6`, `TFT_eSPI@^2.5.43`, ESP32 Arduino core).
Cyrillic TFT text uses generated GFX free fonts in `src/fonts_ru.h` (no
library dependency).

## Controls

The 5-pin rotary encoder plus four external sensor buttons (up / down / plus /
minus) replace the touchscreen. The sensor buttons are not wired yet, so they
are disabled in software with `BUTTONS_ENABLED 0` in `src/buttons.h`; the
firmware, pin mapping menu and EEPROM data are already in place. Set
`BUTTONS_ENABLED` to `1` once the buttons are connected. Button behaviour
mirrors the pads of the reference simulator:

| Input | Action |
|-------|--------|
| Encoder rotate | Navigate focus, or change the focused value while editing |
| Encoder click | Enter/leave edit, toggle heat/start, open settings, activate a menu item |
| Up / Down buttons | Move focus to the previous / next item (leaves edit mode) |
| Plus / Minus buttons | Change the focused value directly: tap = 1 step, hold = 5 steps |
| Hold (any button) | First repeat after 420 ms, then every 140 ms (silent repeats) |

While heating, navigation and edit buttons are ignored (the encoder click still
stops heating). Every initial button press and encoder step gives a short
buzzer tick, suppressed while heating or while an alarm sequence is playing.
On the `НАСТРОЙКИ -> КНОПКИ` screen button presses trigger no actions (only a
live pressed-button indicator), so the physical pads can be identified safely.

### Main screen focus stops

| Focus | Rotate / Plus-Minus | Click |
|-------|---------------------|-------|
| `ПРОФИЛЬ` | Select `P1..P8` or `ПАЙКА` (virtual reflow profile) | Enter/leave edit |
| `ЦЕЛЬ` | Change target temperature 50..320 °C (in `ПАЙКА` edits the reflow peak) | Enter/leave edit |
| `ТАЙМЕР` | Change timer in 1-second steps, 60 s .. 3 h (fixed at 240 s in `ПАЙКА`) | Enter/leave edit |
| `ТЭНЫ` | Cycle heater configuration `ВЕРХ` / `НИЗ` / `ОБА` | Enter/leave edit |
| `СТАРТ` / `СТОП` | — | Start / stop heating |
| `НАСТРОЙКИ` | — | Open the settings menu |

The main screen has no hint line: header with title and `НАСТРОЙКИ` button,
three status cards (`ВЕРХ`, `НИЗ`, `КОНВЕКЦИЯ` — heater enable state and the
actual fan drive state `appFanActive()`), live temperature, phase badge
(`ОЖИДАНИЕ`, `ГОТОВ`, `ПРОГРЕВ`, `ВЫДЕРЖКА`, `ПИК`, `ОХЛАЖДЕНИЕ`, `ГОТОВО`,
`ОСТАНОВ`), `МОЩНОСТЬ` percent + bar, the 4-row panel (replaced by the reflow
graph while `ПАЙКА` is running), the large action button and the IP line.

### Settings menu (`НАСТРОЙКИ`)

| Item | Contents |
|------|----------|
| `ТЭНЫ` | `ВЕРХ`, `НИЗ`, `ОБА` (stored per profile, disables the other SSR channel LOW) |
| `PID` | `Kp`, `Ki`, `Kd`, `ПЕРИОД`, `ИНТЕГРАЛ`, `НАЗАД`; editable per profile, values persist in EEPROM |
| `WiFi` | Connection status, `ВЫБРАТЬ СЕТЬ` (on-device scan), `ЗАБЫТЬ СЕТЬ`, `НАЗАД`; password entry with an on-screen keyboard |
| `ДИСПЛЕЙ` | `ИНВЕРСИЯ`, `ПОВОРОТ 180°`, `НАЗАД` (saved in EEPROM) |
| `КНОПКИ` | Live pressed-button test card and pin reassignment for `ВВЕРХ`, `ВНИЗ`, `ПЛЮС`, `МИНУС` (`GPIO16/21/22/32/36/37/38`, swaps pins on conflict, saved in EEPROM) |
| `КАЛИБРОВКА` | Live temperature readout and placeholder for future calibration |
| `НАЗАД` | Return to the main screen |

`ПАЙКА` is a virtual reflow profile: preheat 150 °C 60 s, soak 180 °C 60 s,
peak at the edited reflow peak (default 245 °C) 60 s, cool 60 °C 60 s (240 s
total). Its PID values, heater configuration and peak temperature are stored
in EEPROM just like the static profiles.

- The web portal keeps working alongside the encoder/buttons and calls
  `tftInvalidate()` when it changes the profile/target from the browser.
- On-device WiFi scan tolerates scans already started by the WiFi task; the
  selected SSID/password is stored in EEPROM and triggers a reconnect.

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
| Convection fan | 14 | on with heat, runs while actual temperature > 45 °C |
| Electronics cooling fan | — | **not firmware controlled**; now constantly powered on, former GPIO21 relay output removed |
| Buzzer (active) | 27 | LEDC channel 10, duty controls loudness only |
| Encoder CLK (A) | 34 | input-only, no internal pull-up; **3.3 V only**, external 10k pull-up |
| Encoder DT (B) | 35 | input-only, no internal pull-up; **3.3 V only**, external 10k pull-up |
| Encoder SW | 39 (VN) | input-only, no internal pull-up; **3.3 V only**, external 10k pull-up |
| TM1637 DIO | 17 | also UART2 TX (UART2 unused) |
| TM1637 CLK | 15 | **strapping pin** MTDO: idles HIGH at boot (internal pull-up is compatible) |
| WS2812B data | 12 | **strapping pin** MTDI: must be LOW at reset; do **not** add a pull-up (a 10k pull-down to GND is safe) |
| Button UP default | 21 | sensor output, active HIGH, 3.3 V; reassignable |
| Button DOWN default | 22 | sensor output, active HIGH, 3.3 V; reassignable |
| Button PLUS default | 32 | sensor output, active HIGH, 3.3 V; reassignable |
| Button MINUS default | 36 (VP) | **input-only**, no internal pull resistors; reassignable |

Reassignable button options in `НАСТРОЙКИ -> КНОПКИ`: GPIO21, 22, 32, 36
(defaults, in that order up/down/plus/minus) plus free pins GPIO16 (former
`TOUCH_CS`), 37 and 38. GPIO34/35/39 are used by the encoder and GPIO37/38 are
input-only with no internal pulls. Button pins are stored at EEPROM bytes
194..197 with magic `0x5A` at 198; invalid/duplicate stored pins fall back to
the defaults.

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

### Sensor button wiring assumptions

- The four sensor buttons are expected to output **active HIGH 3.3 V** when
  pressed (e.g. TTP223 modules with default active-high configuration). Pull
  down is enabled internally on GPIO21/22/32; GPIO36 has no internal pull, so
  it relies on the sensor module driving the line (when unwired it floats HIGH,
  which is why polling is disabled by default).
- They are **currently unconnected**, so `BUTTONS_ENABLED` is `0`: the pins
  are not polled and button actions are ignored, while the `КНОПКИ` settings
  page and EEPROM mapping remain available for later use.
- Defaults match the physical order in which the pins were connected:
  UP=21, DOWN=22, PLUS=32, MINUS=36 (VP). If the actual order differs, remap
  them in `НАСТРОЙКИ -> КНОПКИ` using the live press indicator.
- Boot log `[BTN] init UP=... DOWN=... PLUS=... MINUS=... (active HIGH)`
  shows the loaded mapping.

### Peripheral behaviour

- **TFT (ILI9488 320x480)**: Russian UI (see layout above). Rendering is
  region-diffed via `outTFT_Screen()` and refreshed immediately after input
  events (plus a 10 Hz state poll) instead of waiting for the 250 ms
  temperature tick; `tftInvalidate()` no longer double-fills the screen.
  SPI clock is 40 MHz (was 27 MHz). Main-screen updates redraw only changed
  regions; settings pages still use a full-screen redraw on change (the
  calibration page only redraws the temperature). Only GFX free fonts are
  compiled in (`LOAD_GFXFF=1`, no `LOAD_GLCD`), so
  built-in font 1 must never be used. Russian glyphs come from `fonts_ru.h`
  (`RuSans18`, `RuSansBold18`, `RuSansBold22`, `RuSansBold32`; ASCII + Cyrillic
  + `° · « »`); stock GFX fonts are used for digits, timer, IP and graph axes.
  The dark palette keeps orange/cyan accents with brighter secondary grays and
  thicker strokes/dots/bars for readability at an angle.
  While a static profile is running, the Timer row shows the remaining time
  counting down (with a blinking colon), and the timer is edited in 1-second
  steps (the web portal still edits whole minutes and rounds down on save).
- **TM1637**: current temperature while heating; while idle it shows the
  active profile (`P1..P8`, `ПАЙКА`), the target temperature (also when `ТЭНЫ`
  or `НАСТРОЙКИ` is focused), or the timer `MM:SS` (with colon; `H:MM` + `F`
  above 99 min) depending on the focused row. Bus is only driven when the
  shown value changes; brightness defaults to 7 (max). Init logs
  `[TM1637] init DIO=17 CLK=15 ACK=OK|FAIL`. The driver is an in-tree,
  library-free port of the archived GyverSegment `Driver1637` sequence
  (`0x40` data, `0xC0` address, `0x80|0x08|brightness` control, 32 µs
  half-bit delay, ACK sampled while CLK is low); no GyverSegment dependency is
  added. Both 5 µs and 32 µs timing got ACK=OK when wired; 32 µs is kept as
  the proven archived setting.
- **WS2812B (2 LEDs)**: driven with the core RMT HAL (`esp32-hal-rmt.h`),
  100 ns tick, 300 µs latch; dirty-checked, rate-limited (100 ms) push.
  LED 0 = status colour (orange for static heating / reflow PEAK, cyan for
  PREHEAT / SOAK / COOL, off when not heating); LED 1 = heater power scaled by
  `percentIn`. Init logs `[WS2812B] init pin=12 leds=2 tick=100.0ns`.
- **Buzzer**: active (self-oscillating), so the tone is fixed by the buzzer
  and cannot be changed by software. LEDC is used only as a duty-controlled
  driver: feedback beeps (rotation/click/button) run at ~68 % duty
  (700/1023), alarm beeps at 100 % duty (1023/1023).

## EEPROM layout

| Bytes | Content |
|-------|---------|
| 0..147 | WiFi / AP SSID and password strings |
| 190..191 | TFT invert / rotate 180° flags |
| 192..193 | reserved (former touchscreen calibration) |
| 194..198 | sensor button pins + magic `0x5A` |
| 200..391 | 8 static presets (24 bytes each) |
| 392..415 | dynamic `ПАЙКА` reflow preset (24 bytes) |
| 416 | reflow preset magic `0xA5` |

Each preset stores `t_Set`, `timeSet`, `heat__up`, `heat__dw`, `conv`, `Kp`,
`Ki`, `Kd`, `period`, `errSum`. Heater pairs are normalized so "both off"
never occurs; corrupted values fall back to safe defaults.

## Build, flash, monitor

```powershell
# Build
& "C:\.platformio\penv\Scripts\pio.exe" run

# Flash (adjust the port)
& "C:\.platformio\penv\Scripts\pio.exe" run -t upload --upload-port COM7
```

Latest build: RAM 16.4 % (53,724 / 327,680 bytes), Flash 83.8 %
(1,098,605 / 1,310,720 bytes).

Serial monitor: 115200 baud, DTR/RTS must not hold the board in reset
(set `DTR=False, RTS=True`, wait ~0.15 s, then `RTS=False`). PlatformIO
`monitor_dtr`/`monitor_rts` defaults can leave the CH340 board in download
mode.

Expected boot lines:

```
[ENC] idle CLK=1 DT=1 SW=1 (expected 1/1/1 with external pull-ups)
[BTN] init UP=21 DOWN=22 PLUS=32 MINUS=36 (active HIGH, DISABLED)
Ok_FS
[TM1637] init DIO=17 CLK=15 ACK=OK      (or ACK=FAIL if not wired/powered)
[WS2812B] init pin=12 leds=2 tick=100.0ns
WIFI_MODE_STA / WIFI_MODE_AP
```

The board scans WiFi, tries the stored SSID for up to 15 s and falls back to
AP mode (`192.168.4.1`) if the network is not present.

## Verification status

Verified earlier on the bench device (serial logs and tests through temporary
serial key injection, removed before committing):

- Boot log: encoder idle levels, LittleFS, TM1637 init line, WS2812B init
  line, WiFi fallback.
- Encoder state machine: nav, edit toggle, profile rotation P1..P8 -> REFLOW,
  target/timer changes, heat ON/OFF.
- Timer: 1-second edit steps and static-run countdown verified.

Verified on the connected board after the latest build (flashed over COM7):

- Build succeeds (see sizes above) and the firmware boots without panics.
- Boot log shows `[ENC] idle CLK=1 DT=1 SW=1`, `[BTN] init ... (active HIGH,
  DISABLED)`, LittleFS, `[TM1637] init DIO=17 CLK=15 ACK=OK`, WS2812B init
  line and WiFi AP fallback.
- TM1637 module lit up as soon as GPIO17 (DIO) was connected; ACK=OK with
  both 5 µs and 32 µs timing. The earlier ACK=FAIL was due to the unconnected
  DIO line (and ACK was previously sampled on the wrong clock phase; fixed).
- With buttons disabled, no spurious profile changes occur (previously the
  floating GPIO36 read as a held MINUS button because the pads are unwired).
- TFT refresh changes (event-driven redraws, 10 Hz poll, 40 MHz SPI) flashed
  cleanly; boot log shows no panics or SPI errors.

Not yet verified on physical hardware:

- Visual Russian TFT layout (main screen, all settings pages, on-device WiFi
  scan/keyboard, button remap page) and subjective refresh-speed improvement
  on the actual ILI9488.
- Sensor buttons: active-HIGH polarity, default pin order, tap/hold repeat and
  pin reassignment on the physical pads (wire them, then set
  `BUTTONS_ENABLED` to `1`).
- That the electronics cooling fan stays powered from its constant supply and
  GPIO21 no longer toggles the removed relay (logic is removed and it boots
  cleanly, physical fan supply not measured).
- WS2812B colours and physical encoder/buzzer feel.
- On-device WiFi scan/connect flow and PID/display settings persistence across
  a real reboot.

## Reflow crash fix notes

`build_flags` sets `USER_SETUP_LOADED=1` and only `LOAD_GFXFF=1`, so TFT_eSPI's
built-in GLCD font 1 is not compiled in; only GFX free fonts exist in this
build. `drawSmallRight()` used `setTextFont(1)`, which left `gfxFont` NULL and
caused a `LoadProhibited` panic (`EXCVADDR 0x8`) in `TFT_eSPI::drawChar` when
the reflow graph was drawn. All drawing now uses GFX free fonts from
`TFT_eSPI/Fonts/GFXFF` (`FreeSans9/12/18/24pt7b`, `FreeSansBold9/18/24pt7b`,
`FreeMono9/18pt7b`) and `src/fonts_ru.h`, never `setTextFont(1)`.
