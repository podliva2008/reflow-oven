#include "tm1637.h"
#include "app.h"

// Segment bits (standard TM1637/common-cathode layout):
// bit0=a, bit1=b, bit2=c, bit3=d, bit4=e, bit5=f, bit6=g, bit7=dp/colon
static const uint8_t SEG_DIGIT[10] = {
  0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};
static const uint8_t SEG_BLANK = 0x00;
static const uint8_t SEG_DEG   = 0x63; // small ring: a,b,f,g
static const uint8_t SEG_C     = 0x39; // a,d,e,f
static const uint8_t SEG_P     = 0x73; // a,b,e,f,g
static const uint8_t SEG_r     = 0x50; // e,g
static const uint8_t SEG_E     = 0x79; // a,d,e,f,g
static const uint8_t SEG_F     = 0x71; // a,e,f,g

// TM1637 commands
static const uint8_t CMD_DATA_AUTO = 0x40; // write display registers, auto-increment
static const uint8_t CMD_ADDR       = 0xC0; // start address 0
static const uint8_t CMD_CTRL       = 0x80; // display control; bit3 = on, bits2..0 = brightness

static const uint8_t TM_BIT_DELAY_US = 5; // ~100 kHz bit clock (well within TM1637 spec)

static uint8_t s_brightness = 3; // 0..7, reset value
static uint8_t s_shown[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
static bool s_shownOn = false;
static uint8_t s_shownBrightness = 0xFF;

static inline void tmDelay() { delayMicroseconds(TM_BIT_DELAY_US); }

static void tmStart() {
  digitalWrite(PIN_TM1637_DIO, HIGH);
  digitalWrite(PIN_TM1637_CLK, HIGH);
  tmDelay();
  digitalWrite(PIN_TM1637_DIO, LOW); // DIO falls while CLK is HIGH
  tmDelay();
  digitalWrite(PIN_TM1637_CLK, LOW);
  tmDelay();
}

static void tmStop() {
  digitalWrite(PIN_TM1637_CLK, LOW);
  tmDelay();
  digitalWrite(PIN_TM1637_DIO, LOW);
  tmDelay();
  digitalWrite(PIN_TM1637_CLK, HIGH);
  tmDelay();
  digitalWrite(PIN_TM1637_DIO, HIGH);
  tmDelay();
}

// Returns true if the slave pulled DIO low during the ACK slot.
static bool tmWriteByte(uint8_t b) {
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(PIN_TM1637_DIO, (b & 0x01) ? HIGH : LOW);
    tmDelay();
    digitalWrite(PIN_TM1637_CLK, HIGH);
    tmDelay();
    digitalWrite(PIN_TM1637_CLK, LOW);
    tmDelay();
    b >>= 1;
  }
  // ACK slot: release DIO, clock once, sample DIO.
  pinMode(PIN_TM1637_DIO, INPUT_PULLUP);
  tmDelay();
  digitalWrite(PIN_TM1637_CLK, HIGH);
  tmDelay();
  bool ack = (digitalRead(PIN_TM1637_DIO) == LOW);
  tmDelay();
  digitalWrite(PIN_TM1637_CLK, LOW);
  tmDelay();
  digitalWrite(PIN_TM1637_DIO, LOW);
  pinMode(PIN_TM1637_DIO, OUTPUT);
  return ack;
}

static bool tmSendCommand(uint8_t cmd) {
  tmStart();
  bool ack = tmWriteByte(cmd);
  tmStop();
  return ack;
}

static bool tmWriteRegisters(const uint8_t digits[4]) {
  bool ack = true;
  ack &= tmSendCommand(CMD_DATA_AUTO);
  tmStart();
  ack &= tmWriteByte(CMD_ADDR);
  for (uint8_t i = 0; i < 4; i++) ack &= tmWriteByte(digits[i]);
  tmStop();
  ack &= tmSendCommand((uint8_t)(CMD_CTRL | 0x08 | (s_brightness & 0x07)));
  return ack;
}

// ---------------------------------------------------------------------------
// Value formatting
// ---------------------------------------------------------------------------

// Formats a temperature into 4 digits with a manually drawn degree ring:
//   100..999 -> "245°"
//   0..99    -> "25°C" / " 5°C"
static void fmtTemp(uint8_t d[4], int tempC) {
  if (tempC < 0) tempC = 0;
  if (tempC > 999) tempC = 999;
  if (tempC >= 100) {
    d[0] = SEG_DIGIT[(tempC / 100) % 10];
    d[1] = SEG_DIGIT[(tempC / 10) % 10];
    d[2] = SEG_DIGIT[tempC % 10];
    d[3] = SEG_DEG;
  } else {
    d[0] = (tempC >= 10) ? SEG_DIGIT[(tempC / 10) % 10] : SEG_BLANK;
    d[1] = SEG_DIGIT[tempC % 10];
    d[2] = SEG_DEG;
    d[3] = SEG_C;
  }
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void tm1637Init() {
  // CLK idles HIGH (GPIO15 strapping pin has an internal pull-up too).
  digitalWrite(PIN_TM1637_CLK, HIGH);
  digitalWrite(PIN_TM1637_DIO, HIGH);
  pinMode(PIN_TM1637_CLK, OUTPUT);
  pinMode(PIN_TM1637_DIO, OUTPUT);
  digitalWrite(PIN_TM1637_CLK, HIGH);
  digitalWrite(PIN_TM1637_DIO, HIGH);

  s_shown[0] = s_shown[1] = s_shown[2] = s_shown[3] = 0xFF; // force first write
  s_shownBrightness = 0xFF;

  const uint8_t blank[4] = { SEG_BLANK, SEG_BLANK, SEG_BLANK, SEG_BLANK };
  bool ackOk = tmWriteRegisters(blank);
  for (uint8_t i = 0; i < 4; i++) s_shown[i] = blank[i];
  s_shownOn = true;
  s_shownBrightness = s_brightness;
  // A missing module leaves DIO pulled up, so ACK reads HIGH.
  Serial.printf("[TM1637] init DIO=%d CLK=%d ACK=%s\n",
                PIN_TM1637_DIO, PIN_TM1637_CLK, ackOk ? "OK" : "FAIL");
}

void tm1637SetBrightness(uint8_t lvl) {
  if (lvl > 7) lvl = 7;
  s_brightness = lvl;
}

uint8_t tm1637Brightness() {
  return s_brightness;
}

void tm1637Update() {
  uint8_t d[4] = { SEG_BLANK, SEG_BLANK, SEG_BLANK, SEG_BLANK };
  bool colon = false;
  bool on = true;

  if (heat_onoff) {
    // Heating: live measured temperature (round to nearest degree).
    int tempC = (int)((tempetature + 2) / 4);
    fmtTemp(d, tempC);
  } else {
    switch (appFocus()) {
      case APP_FOCUS_PROFILE:
        if (appIsReflow()) {
          d[0] = SEG_r; d[1] = SEG_E; d[2] = SEG_F;
        } else {
          uint8_t p = (uint8_t)(count_t_set + 1);
          d[0] = SEG_P;
          d[1] = (p <= 9) ? SEG_DIGIT[p] : SEG_BLANK;
        }
        break;

      case APP_FOCUS_TEMP:
      case APP_FOCUS_ACTION:
        fmtTemp(d, (int)maintainedTemperature);
        break;

      case APP_FOCUS_TIMER: {
        uint32_t totalMin = timeSetPowerOn / 60;
        uint32_t sec = timeSetPowerOn % 60;
        if (totalMin <= 99) {
          d[0] = SEG_DIGIT[(totalMin / 10) % 10];
          d[1] = SEG_DIGIT[totalMin % 10];
          d[2] = SEG_DIGIT[(sec / 10) % 10];
          d[3] = SEG_DIGIT[sec % 10];
        } else {
          uint32_t hrs = totalMin / 60;
          uint32_t mins = totalMin % 60;
          d[0] = (hrs <= 9) ? SEG_DIGIT[hrs] : SEG_BLANK;
          d[1] = SEG_DIGIT[(mins / 10) % 10];
          d[2] = SEG_DIGIT[mins % 10];
          d[3] = SEG_F; // trailing F marks an hours:minutes value
        }
        colon = true;
        break;
      }
    }
  }

  uint8_t buf[4] = { d[0], d[1], d[2], d[3] };
  if (colon) buf[1] |= 0x80; // colon is bit7 of the second digit

  bool changed = (on != s_shownOn) || (s_brightness != s_shownBrightness) ||
                 (buf[0] != s_shown[0]) || (buf[1] != s_shown[1]) ||
                 (buf[2] != s_shown[2]) || (buf[3] != s_shown[3]);
  if (!changed) return;

  tmWriteRegisters(buf);
  for (uint8_t i = 0; i < 4; i++) s_shown[i] = buf[i];
  s_shownOn = on;
  s_shownBrightness = s_brightness;
}
