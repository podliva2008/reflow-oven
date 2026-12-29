#ifndef _BUTTONS_H
#define _BUTTONS_H

#include <Arduino.h>

// Software switch: the four sensor buttons are not wired yet, so polling and
// button actions are disabled to avoid spurious input from floating pins
// (especially GPIO36, which has no internal pull resistor). Set to 1 once the
// buttons are connected; the pin map, settings screen and EEPROM mapping are
// already in place.
#define BUTTONS_ENABLED 0

// -----------------------------------------------------------------------------
// 4 external sensor buttons: arrow up, arrow down, plus and minus.
//
// The buttons are simple digital outputs (active HIGH, 3.3 V, e.g. TTP223
// touch sensor modules). Pins are reassignable at runtime in
// НАСТРОЙКИ -> КНОПКИ and stored in EEPROM (see pp_eeprom.cpp). Using a pin
// that is already assigned to another button swaps the two assignments.
//
// Behaviour matches the reference simulator:
//   - arrow up / arrow down: move the focus (previous / next), leaving edit mode
//   - plus / minus:          change the focused value directly (no edit mode)
//   - tap: 1 step; holding a button for 420 ms starts repeating every 140 ms
//     with a 5x step for plus/minus
// -----------------------------------------------------------------------------

enum ButtonId : uint8_t {
  BTN_UP = 0,
  BTN_DOWN = 1,
  BTN_PLUS = 2,
  BTN_MINUS = 3,
  BTN_COUNT = 4
};

// Selectable GPIO inputs (defaults first, then spare free pins).
// GPIO36/37/38 are input-only and have no internal pull resistors.
#define BUTTON_PIN_OPTION_COUNT 7
extern const uint8_t BUTTON_PIN_OPTIONS[BUTTON_PIN_OPTION_COUNT];
extern const uint8_t BUTTON_PINS_DEFAULT[BTN_COUNT];

#define BUTTON_DEBOUNCE_MS    25
#define BUTTON_HOLD_DELAY_MS  420  // hold time before the first repeat (reference)
#define BUTTON_HOLD_REPEAT_MS 140  // repeat period while held (reference)
#define BUTTON_HOLD_STEP      5    // step used for hold repeats (+/-5)

// Load the stored pins from EEPROM (validated) or fall back to defaults.
// Safe to call before buttonsInit(): pins are configured immediately.
void buttonsSetPins(const uint8_t pins[BTN_COUNT]);
void buttonsResetDefaults();
bool buttonsPinsValid(const uint8_t pins[BTN_COUNT]);

// Configure inputs, clear debounce state and pending events.
void buttonsInit();

uint8_t buttonsGetPin(uint8_t id);
uint8_t buttonsPinIndex(uint8_t pin);            // 0..BUTTON_PIN_OPTION_COUNT-1 or 0xFF
uint8_t buttonsPinByIndex(uint8_t idx);
bool buttonsSetPin(uint8_t id, uint8_t pin);     // swaps with the other button if needed

bool buttonsIsPressed(uint8_t id);               // debounced live state (for the UI)
void buttonsPoll();                              // call every loop() iteration
bool buttonsTakeEvent(uint8_t& id, uint8_t& step, bool& first);

#endif
