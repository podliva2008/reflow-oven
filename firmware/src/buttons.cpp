#include "buttons.h"
#include "pins.h"

const uint8_t BUTTON_PINS_DEFAULT[BTN_COUNT] = {
  PIN_BTN_UP_DEFAULT, PIN_BTN_DOWN_DEFAULT, PIN_BTN_PLUS_DEFAULT, PIN_BTN_MINUS_DEFAULT
};

// Defaults first, then spare free GPIO inputs (GPIO16 = former TOUCH_CS;
// GPIO37/38 are input-only and may not be exposed on every DevKit board).
const uint8_t BUTTON_PIN_OPTIONS[BUTTON_PIN_OPTION_COUNT] = {
  PIN_BTN_UP_DEFAULT, PIN_BTN_DOWN_DEFAULT, PIN_BTN_PLUS_DEFAULT, PIN_BTN_MINUS_DEFAULT,
  16, 37, 38
};

struct ButtonEvent {
  uint8_t id;
  uint8_t step;
  bool first;   // true for the initial press event, false for hold repeats
};

struct ButtonState {
  uint8_t pin;
  bool stable;               // debounced pressed state
  bool lastRaw;              // last raw sample
  uint32_t lastRawChangeMs;  // time of the last raw edge (debounce)
  uint32_t pressStartMs;     // time the debounced press started
  uint32_t lastRepeatMs;     // time of the last hold repeat
  bool holdActive;           // hold repeat phase started
};

// Statically initialised with the defaults so EEPROM blank-init (which runs
// before readSystemEEprom) already writes valid pin numbers.
static ButtonState s_btn[BTN_COUNT] = {
  { PIN_BTN_UP_DEFAULT }, { PIN_BTN_DOWN_DEFAULT },
  { PIN_BTN_PLUS_DEFAULT }, { PIN_BTN_MINUS_DEFAULT }
};

static const uint8_t EVENT_QUEUE_SIZE = 8;
static ButtonEvent s_events[EVENT_QUEUE_SIZE];
static uint8_t s_evHead = 0;
static uint8_t s_evTail = 0;
static uint8_t s_evCount = 0;

static void applyPinMode(uint8_t pin) {
  // Active-HIGH sensor output: internal pull-down keeps unconnected pins LOW.
  // GPIO34..39 are input-only and have no internal pull resistors.
  if (pin >= 34) pinMode(pin, INPUT);
  else pinMode(pin, INPUT_PULLDOWN);
}

static void resetState(uint8_t id) {
  ButtonState& b = s_btn[id];
  b.stable = false;
  b.lastRaw = false;
  b.lastRawChangeMs = 0;
  b.pressStartMs = 0;
  b.lastRepeatMs = 0;
  b.holdActive = false;
}

static void pushEvent(uint8_t id, uint8_t step, bool first) {
  if (s_evCount >= EVENT_QUEUE_SIZE) return; // consumer stalled: drop newest
  s_events[s_evTail].id = id;
  s_events[s_evTail].step = step;
  s_events[s_evTail].first = first;
  s_evTail = (uint8_t)((s_evTail + 1) % EVENT_QUEUE_SIZE);
  s_evCount++;
}

void buttonsSetPins(const uint8_t pins[BTN_COUNT]) {
  for (uint8_t i = 0; i < BTN_COUNT; i++) {
    s_btn[i].pin = pins[i];
    applyPinMode(pins[i]);
    resetState(i);
  }
  s_evHead = s_evTail = s_evCount = 0;
}

void buttonsResetDefaults() {
  buttonsSetPins(BUTTON_PINS_DEFAULT);
}

uint8_t buttonsPinIndex(uint8_t pin) {
  for (uint8_t i = 0; i < BUTTON_PIN_OPTION_COUNT; i++) {
    if (BUTTON_PIN_OPTIONS[i] == pin) return i;
  }
  return 0xFF;
}

uint8_t buttonsPinByIndex(uint8_t idx) {
  return (idx < BUTTON_PIN_OPTION_COUNT) ? BUTTON_PIN_OPTIONS[idx] : BUTTON_PINS_DEFAULT[0];
}

bool buttonsPinsValid(const uint8_t pins[BTN_COUNT]) {
  for (uint8_t i = 0; i < BTN_COUNT; i++) {
    if (buttonsPinIndex(pins[i]) >= BUTTON_PIN_OPTION_COUNT) return false;
    for (uint8_t j = 0; j < i; j++) {
      if (pins[j] == pins[i]) return false;
    }
  }
  return true;
}

void buttonsInit() {
  for (uint8_t i = 0; i < BTN_COUNT; i++) {
    applyPinMode(s_btn[i].pin);
    resetState(i);
  }
  s_evHead = s_evTail = s_evCount = 0;
  Serial.printf("[BTN] init UP=%u DOWN=%u PLUS=%u MINUS=%u (active HIGH, %s)\n",
                (unsigned)s_btn[BTN_UP].pin, (unsigned)s_btn[BTN_DOWN].pin,
                (unsigned)s_btn[BTN_PLUS].pin, (unsigned)s_btn[BTN_MINUS].pin,
                BUTTONS_ENABLED ? "enabled" : "DISABLED");
}

uint8_t buttonsGetPin(uint8_t id) {
  return (id < BTN_COUNT) ? s_btn[id].pin : 0;
}

bool buttonsSetPin(uint8_t id, uint8_t pin) {
  if (id >= BTN_COUNT) return false;
  if (buttonsPinIndex(pin) >= BUTTON_PIN_OPTION_COUNT) return false;
  uint8_t old = s_btn[id].pin;
  if (old == pin) return false;

  // Keep all four inputs distinct: if the requested pin is already used by
  // another button, swap the two assignments.
  for (uint8_t j = 0; j < BTN_COUNT; j++) {
    if (j != id && s_btn[j].pin == pin) {
      s_btn[j].pin = old;
      applyPinMode(old);
      resetState(j);
      break;
    }
  }
  s_btn[id].pin = pin;
  applyPinMode(pin);
  resetState(id);
  return true;
}

bool buttonsIsPressed(uint8_t id) {
  return (id < BTN_COUNT) && s_btn[id].stable;
}

void buttonsPoll() {
  if (!BUTTONS_ENABLED) return;
  const uint32_t now = millis();
  for (uint8_t i = 0; i < BTN_COUNT; i++) {
    ButtonState& b = s_btn[i];
    const bool raw = (digitalRead(b.pin) == HIGH); // active-HIGH sensor output

    if (raw != b.lastRaw) {
      b.lastRaw = raw;
      b.lastRawChangeMs = now;
    }

    // Debounced edge: emit the tap on release->press, release ends holding.
    if (b.stable != b.lastRaw &&
        (uint32_t)(now - b.lastRawChangeMs) >= BUTTON_DEBOUNCE_MS) {
      b.stable = b.lastRaw;
      if (b.stable) {
        pushEvent(i, 1, true);
        b.pressStartMs = now;
        b.holdActive = false;
      } else {
        b.holdActive = false;
      }
    }

    if (!b.stable) continue;
    if (!b.holdActive) {
      if ((uint32_t)(now - b.pressStartMs) >= BUTTON_HOLD_DELAY_MS) {
        b.holdActive = true;
        b.lastRepeatMs = now;
        pushEvent(i, BUTTON_HOLD_STEP, false);
      }
    } else if ((uint32_t)(now - b.lastRepeatMs) >= BUTTON_HOLD_REPEAT_MS) {
      b.lastRepeatMs = now;
      pushEvent(i, BUTTON_HOLD_STEP, false);
    }
  }
}

bool buttonsTakeEvent(uint8_t& id, uint8_t& step, bool& first) {
  if (s_evCount == 0) return false;
  id = s_events[s_evHead].id;
  step = s_events[s_evHead].step;
  first = s_events[s_evHead].first;
  s_evHead = (uint8_t)((s_evHead + 1) % EVENT_QUEUE_SIZE);
  s_evCount--;
  return true;
}
