#include "encoder.h"

// Quadrature state table: index = (prevAB << 2) | curAB, value = +/-1 step.
// Invalid transitions (bounce) map to 0, so mechanical bounce cancels out.
static const int8_t QUAD_TABLE[16] = {
   0, -1,  1,  0,
   1,  0,  0, -1,
  -1,  0,  0,  1,
   0,  1, -1,  0
};

static volatile int32_t s_quadAccum = 0;
static volatile uint8_t s_prevAB = 0;

static int32_t s_stepRemainder = 0;

static bool s_btnLastRaw = false;
static bool s_btnStable = false;
static uint32_t s_btnLastChangeMs = 0;
static bool s_clickPending = false;

static inline uint8_t readAB() {
  return (uint8_t)((digitalRead(PIN_ENC_CLK) << 1) | digitalRead(PIN_ENC_DT));
}

static void IRAM_ATTR encoderIsr() {
  uint8_t cur = readAB();
  uint8_t idx = (uint8_t)((s_prevAB << 2) | cur);
  s_quadAccum += QUAD_TABLE[idx & 0x0F];
  s_prevAB = cur;
}

void encoderInit() {
  // Input-only pins: INPUT only, never INPUT_PULLUP (no internal pull-ups).
  pinMode(PIN_ENC_CLK, INPUT);
  pinMode(PIN_ENC_DT, INPUT);
  pinMode(PIN_ENC_SW, INPUT);

  uint8_t ab = readAB();
  int swLevel = digitalRead(PIN_ENC_SW);
  Serial.printf("[ENC] idle CLK=%d DT=%d SW=%d (expected 1/1/1 with external pull-ups)\n",
                (ab >> 1) & 1, ab & 1, swLevel);
  if (ab != 3 || swLevel == LOW) {
    Serial.println("[ENC] WARN: input idle LOW — check 3.3V supply and external 10k pull-ups on CLK/DT/SW");
  }

  s_prevAB = ab;
  noInterrupts();
  s_quadAccum = 0;
  interrupts();
  s_stepRemainder = 0;
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_CLK), encoderIsr, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_DT), encoderIsr, CHANGE);

  // Button state (active LOW); do not synthesize a click if held during boot.
  s_btnLastRaw = (swLevel == LOW);
  s_btnStable = s_btnLastRaw;
  s_btnLastChangeMs = millis();
  s_clickPending = false;
}

void encoderPoll() {
  bool raw = (digitalRead(PIN_ENC_SW) == LOW);
  uint32_t now = millis();
  if (raw != s_btnLastRaw) {
    s_btnLastRaw = raw;
    s_btnLastChangeMs = now;
    return;
  }
  if ((now - s_btnLastChangeMs) >= ENCODER_BUTTON_DEBOUNCE_MS && raw != s_btnStable) {
    s_btnStable = raw;
    if (s_btnStable) s_clickPending = true;
  }
}

int8_t encoderTakeSteps() {
  noInterrupts();
  int32_t delta = s_quadAccum;
  s_quadAccum = 0;
  interrupts();

  s_stepRemainder += delta;
  int32_t steps = s_stepRemainder / ENCODER_STEPS_PER_DETENT;
  s_stepRemainder -= steps * ENCODER_STEPS_PER_DETENT;

  // Avoid stale accumulation if interrupts were blocked for a long time.
  if (s_stepRemainder > 1000) s_stepRemainder = 1000;
  if (s_stepRemainder < -1000) s_stepRemainder = -1000;

  if (steps > 127) steps = 127;
  if (steps < -127) steps = -127;
#if ENCODER_INVERT_DIR
  steps = -steps;
#endif
  return (int8_t)steps;
}

bool encoderTakeClick() {
  bool click = s_clickPending;
  s_clickPending = false;
  return click;
}

bool encoderButtonDown() {
  return s_btnStable;
}
