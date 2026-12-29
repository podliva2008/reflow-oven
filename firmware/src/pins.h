#ifndef _PINS_H
#define _PINS_H

// -----------------------------------------------------------------------------
// Centralized pin map — ESP32 DevKit (esp32dev, 320x480 ILI9488 + peripherals)
//
// Display (ILI9488) pins live in platformio.ini build_flags because TFT_eSPI
// is compiled as a separate library and needs them at library compile time:
//   TFT_MOSI=23, TFT_SCLK=18, TFT_MISO=19, TFT_CS=5, TFT_DC=4, TFT_RST=-1
// Touch was removed, so GPIO16 (former TOUCH_CS) is now free.
//
// No pin below conflicts with the display, MAX6675, SSR/heater outputs,
// convection/fan, buzzer, encoder, TM1637, WS2812B or the TFT_eSPI SPI bus.
// -----------------------------------------------------------------------------

// MAX6675 thermocouple (bit-banged SPI)
#define PIN_MAX_CS          25  // SPI CS
#define PIN_MAX_SCK         26  // SPI SCK
#define PIN_MAX_SO          33  // SPI MISO

// Power outputs
#define PIN_OUT_1           13  // top heaters (SSR / driver)
#define PIN_OUT_2           2   // bottom heaters (SSR / driver)
#define PIN_OUT_3           14  // convection fan
// NOTE: the former PIN_OUT_4 (GPIO21, electronics chamber cooling) was
// removed: the cooling fan is now constantly powered on (not firmware
// controlled) and GPIO21 is used as an input for a sensor button.

// 4 external sensor buttons (digital outputs, active HIGH, 3.3 V).
// Pins are reassignable at runtime in НАСТРОЙКИ -> КНОПКИ and stored in EEPROM
// (bytes 194..197, magic at 198); these are the factory defaults:
#define PIN_BTN_UP_DEFAULT     21
#define PIN_BTN_DOWN_DEFAULT   22
#define PIN_BTN_PLUS_DEFAULT   32
#define PIN_BTN_MINUS_DEFAULT  36  // VP, input-only (no internal pull resistors)

// Buzzer (LEDC PWM)
#define PIN_SOUND           27  // buzzer
#define PIN_SOUND_CHANNEL   10  // LEDC channel used for the buzzer

// 5-pin rotary encoder module (CLK=A, DT=B, SW=push button)
// GPIO34/35/39 are INPUT-ONLY pins with NO internal pull-up/pull-down.
// They MUST NOT be configured with INPUT_PULLUP (it has no effect on them).
// Assumptions:
//   - The encoder module is powered from 3.3 V (ESP32 GPIOs are NOT 5 V tolerant).
//   - The module provides external 10k pull-ups on CLK, DT and SW to 3.3 V.
//     If SW (GPIO39 / VN) has no pull-up on the module, add an external 10k
//     resistor from SW to 3.3 V; otherwise the button input floats.
#define PIN_ENC_CLK         34  // encoder A (CLK), input-only, external pull-up
#define PIN_ENC_DT          35  // encoder B (DT),  input-only, external pull-up
#define PIN_ENC_SW          39  // encoder push button (VN), active LOW, external pull-up

// Encoder configuration
#define ENCODER_STEPS_PER_DETENT 4  // 4 quadrature transitions per mechanical detent
#define ENCODER_BUTTON_DEBOUNCE_MS 30
#define ENCODER_INVERT_DIR   0      // set to 1 to swap rotation direction

// TM1637 4-digit 7-segment display (bit-banged, no external library)
// Assumption: module powered from 3.3 V; CLK idles HIGH (GPIO15 is a boot
// strapping pin MTDO and has an internal pull-up, which is compatible).
#define PIN_TM1637_DIO      17  // DIO, also UART2 TX (UART2 is not used)
#define PIN_TM1637_CLK      15  // CLK, strapping pin MTDO (keep idle HIGH at boot)

// WS2812B LEDs (2 LEDs in series, RMT-driven, no external library)
// GPIO12 is strapping pin MTDI (selects flash voltage at boot; must be LOW).
// Do NOT add a pull-up on the data line; many LED modules already have a
// pull-down. If the data input can float HIGH at reset, add a 10k pull-down
// from GPIO12 to GND (flash voltage must stay 3.3 V).
#define PIN_WS2812B         12  // data out (D12)
#define WS2812B_LED_COUNT   2   // number of LEDs in the chain

#endif
