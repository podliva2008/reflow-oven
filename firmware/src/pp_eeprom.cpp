#include "pp_eeprom.h"
#include "buttons.h"

/*
мои настройки:        kP    kI    kD
50  - 15   1000   6   2,5   0,1   2,00
75  - 45   1000   8   4,0   0,1   2,50
100 - 15   1000   10  5,0   0,1   2,60
125 - 10   1000   16  6,5   0,1   2,80
150 - 10   1000   20  7,2   0,1   3,25
175 - 60   1000   28  7,5   0,1   3,75
225 - 10   1000   40  1,0   0,0   0,00
265 - 10   1000   50  1,0   0,0   0,00
*/

// EEPROM layout:
//   0..147   WiFi/AP strings
//   190..191 TFT invert / rotate 180 flags
//   192..193 reserved (former touchscreen calibration, left untouched)
//   194..197 sensor button pins (up / down / plus / minus), 198 = magic 0x5A
//   200..391 8 static presets, 24 bytes each (legacy layout preserved)
//   392..415 dynamic reflow ("ПАЙКА") preset, 24 bytes
//   416      reflow preset magic byte (0xA5)
static const int PRESET_BASE = 200;
static const int PRESET_STRIDE = 24;
static const int REFLOW_BASE = 392;
static const int REFLOW_MAGIC_ADDR = 416;
static const uint8_t REFLOW_MAGIC = 0xA5;
static const int BUTTONS_ADDR = 194;
static const int BUTTONS_MAGIC_ADDR = 198;
static const uint8_t BUTTONS_MAGIC = 0x5A;

static void reflowPresetDefaults(PR_t& p) {
  p.timeSet = 240;
  p.t_Set = 245;
  p.heat__up = true;
  p.heat__dw = true;
  p.conv = true;
  p.Kp = 8.8f;
  p.Ki = 0.1f;
  p.Kd = 4.4f;
  p.period = 1000;
  p.errSum = 50;
}

// Only three heater configurations are supported: top, bottom or both.
// Normalize corrupted/legacy "neither" values to both.
static void normalizeHeaters(bool& up, bool& dw) {
  if (!up && !dw) {
    up = true;
    dw = true;
  }
}

static void readPresetAt(PR_t& p, int base) {
  p.t_Set = EEPROM.readUShort(base + 0);
  if (p.t_Set < 50 || p.t_Set > 320) p.t_Set = 50;
  p.timeSet = EEPROM.readUShort(base + 2);
  if (p.timeSet < 60 || p.timeSet > 10800) p.timeSet = 60;
  p.heat__up = EEPROM.readBool(base + 4);
  p.heat__dw = EEPROM.readBool(base + 5);
  normalizeHeaters(p.heat__up, p.heat__dw);
  p.conv = EEPROM.readBool(base + 6);
  p.Kp = EEPROM.readFloat(base + 7);
  if (p.Kp < 0.1f || p.Kp > 100.0f) p.Kp = 1.0f;
  p.Ki = EEPROM.readFloat(base + 11);
  if (p.Ki < 0.0f || p.Ki > 50.0f) p.Ki = 0.0f;
  p.Kd = EEPROM.readFloat(base + 15);
  if (p.Kd < 0.0f || p.Kd > 50.0f) p.Kd = 0.0f;
  p.period = EEPROM.readULong(base + 19);
  if (p.period < 250 || p.period > 10000) p.period = 1000;
  p.errSum = EEPROM.read(base + 23);
  if (p.errSum < 1 || p.errSum > 100) p.errSum = 100;
}

static void writePresetAt(const PR_t& p, int base) {
  EEPROM.writeUShort(base + 0, p.t_Set);
  EEPROM.writeUShort(base + 2, p.timeSet);
  EEPROM.writeBool(base + 4, p.heat__up);
  EEPROM.writeBool(base + 5, p.heat__dw);
  EEPROM.writeBool(base + 6, p.conv);
  EEPROM.writeFloat(base + 7, p.Kp);
  EEPROM.writeFloat(base + 11, p.Ki);
  EEPROM.writeFloat(base + 15, p.Kd);
  EEPROM.writeULong(base + 19, p.period);
  EEPROM.write(base + 23, p.errSum);
}

void initEEPROM() {
  EEPROM.begin(1024);
  uint8_t d1 = EEPROM.read(0);
  if (d1 < 0x20 || d1 > 0x7f) {
    WiFi_ssidAP = "TermoPod";
    WiFi_ssid = "";
    WiFi_password = "";
    writeSystemEEprom();
    preset[0].t_Set = 50; preset[0].timeSet = 20 * 60;
    preset[1].t_Set = 75; preset[1].timeSet = 45 * 60;
    preset[2].t_Set = 100; preset[2].timeSet = 30 * 60;
    preset[3].t_Set = 125; preset[3].timeSet = 15 * 60;
    preset[4].t_Set = 150; preset[4].timeSet = 10 * 60;
    preset[5].t_Set = 175; preset[5].timeSet = 60 * 60;
    preset[6].t_Set = 225; preset[6].timeSet = 10 * 60;
    preset[7].t_Set = 245; preset[7].timeSet = 10 * 60;
    preset[0].Kp = 2.5; preset[0].Ki = 0.1; preset[0].Kd = 2.0;
    preset[1].Kp = 4.0; preset[1].Ki = 0.1; preset[1].Kd = 2.5;
    preset[2].Kp = 5.0; preset[2].Ki = 0.1; preset[2].Kd = 2.6;
    preset[3].Kp = 6.5; preset[3].Ki = 0.1; preset[3].Kd = 2.8;
    preset[4].Kp = 7.2; preset[4].Ki = 0.1; preset[4].Kd = 3.25;
    preset[5].Kp = 7.5; preset[5].Ki = 0.1; preset[5].Kd = 3.75;
    preset[6].Kp = 8.5; preset[6].Ki = 0.1; preset[6].Kd = 4.2;
    preset[7].Kp = 9.0; preset[7].Ki = 0.1; preset[7].Kd = 4.5;
    preset[0].period = 1000; preset[0].errSum = 6;
    preset[1].period = 1000; preset[1].errSum = 8;
    preset[2].period = 1000; preset[2].errSum = 10;
    preset[3].period = 1000; preset[3].errSum = 16;
    preset[4].period = 1000; preset[4].errSum = 20;
    preset[5].period = 1000; preset[5].errSum = 28;
    preset[6].period = 1000; preset[6].errSum = 40;
    preset[7].period = 1000; preset[7].errSum = 50;
    for (int i = 0; i < 8; i++) {
      preset[i].heat__up = true;
      preset[i].heat__dw = true;
      preset[i].conv = true;
    }
    reflowPresetDefaults(reflowPreset);
    invert_tft = 0;
    rotate_tft = 0;
    writeDataEEprom();
    EEPROM.commit();
  }
}

void readSystemEEprom() {
  WiFi_ssidAP = readString_m(0);
  WiFi_ssid = readString_m(50);
  WiFi_password = readString_m(100);
  invert_tft = EEPROM.readBool(190); invert_tft_old = invert_tft;
  rotate_tft = EEPROM.readBool(191); rotate_tft_old = rotate_tft;
  // EEPROM bytes 192/193 were used by the removed touchscreen calibration;
  // they are intentionally left untouched for backward compatibility.

  // Sensor button pin assignment (validated; falls back to the defaults when
  // the magic is missing/corrupted or the pins are invalid/duplicated).
  uint8_t btnPins[BTN_COUNT];
  for (int i = 0; i < BTN_COUNT; i++) btnPins[i] = EEPROM.read(BUTTONS_ADDR + i);
  if (EEPROM.read(BUTTONS_MAGIC_ADDR) == BUTTONS_MAGIC && buttonsPinsValid(btnPins)) {
    buttonsSetPins(btnPins);
  } else {
    // Existing EEPROM without the magic: use factory defaults and persist
    // them on the next loop so the mapping survives the next reboot.
    buttonsResetDefaults();
    write_eep_system = true;
  }
}
void writeSystemEEprom() {
  writeString_m(0, WiFi_ssidAP);
  writeString_m(50, WiFi_ssid);
  writeString_m(100, WiFi_password);
  EEPROM.writeBool(190, invert_tft);
  EEPROM.writeBool(191, rotate_tft);
  for (int i = 0; i < BTN_COUNT; i++) EEPROM.write(BUTTONS_ADDR + i, buttonsGetPin((uint8_t)i));
  EEPROM.write(BUTTONS_MAGIC_ADDR, BUTTONS_MAGIC);
  write_eep_system = false;
}
void readDataEEprom() {
  for (int i = 0; i < 8; i++) {
    readPresetAt(preset[i], PRESET_BASE + i * PRESET_STRIDE);
  }
  if (EEPROM.read(REFLOW_MAGIC_ADDR) == REFLOW_MAGIC) {
    readPresetAt(reflowPreset, REFLOW_BASE);
  } else {
    // Existing installation upgraded from older firmware: start from the
    // original dynamic reflow defaults and persist them on the next loop.
    reflowPresetDefaults(reflowPreset);
    write_eep_data = true;
  }
}
void writeDataEEprom() {
  for (int i = 0; i < 8; i++) {
    writePresetAt(preset[i], PRESET_BASE + i * PRESET_STRIDE);
  }
  normalizeHeaters(reflowPreset.heat__up, reflowPreset.heat__dw);
  writePresetAt(reflowPreset, REFLOW_BASE);
  EEPROM.write(REFLOW_MAGIC_ADDR, REFLOW_MAGIC);
  write_eep_data = false;
}

String readString_m(int address) {
  int addr = address;
  int i = 0;
  uint8_t data;
  String str = "";
  while (i < 48) {
    data = EEPROM.read(addr);
    if (data != 0 && data != 0xFF) { str += " "; str[i] = data; }
    else break;
    addr++;
    i++;
  }
  return str;
}
void writeString_m(int address, String data) {
  int lenght = data.length();
  if (lenght < 48) {
    for (int i = 0; i < lenght; i++) {
      EEPROM.write(address + i, data[i]);
    }
    EEPROM.write(address + lenght, 0);
  }
  else if (lenght == 0 || lenght > 30) EEPROM.write(address, 0);
  else {
    for (int i = 0; i < lenght; i++) {
      EEPROM.write(address + i, data[i]);
    }
    EEPROM.write(address + lenght, 0);
  }
}
