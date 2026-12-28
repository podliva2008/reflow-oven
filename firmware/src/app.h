#ifndef _APP_H
#define _APP_H

#include <Arduino.h>
#include "setting.h"

// Profile list = 8 EEPROM presets (P1..P8) + 1 virtual dynamic REFLOW profile,
// matching the reference simulator (which also shows 9 profile dots).
#define APP_PRESET_COUNT    8
#define APP_REFLOW_PROFILE  8
#define APP_PROFILE_COUNT   (APP_PRESET_COUNT + 1)

#define APP_TEMP_MIN        50
#define APP_TEMP_MAX        320
// Timer is edited in 1-second steps; limits stay 1 min .. 180 min so all
// existing EEPROM presets and the web portal (minutes) remain compatible.
#define APP_TIME_MIN_S      60
#define APP_TIME_MAX_S      10800

#define APP_REFLOW_TOTAL_SEC 240
#define APP_REFLOW_HISTORY_MAX 256

enum AppFocus : uint8_t {
  APP_FOCUS_PROFILE = 0,
  APP_FOCUS_TEMP = 1,
  APP_FOCUS_TIMER = 2,
  APP_FOCUS_ACTION = 3
};

enum ReflowPhase : uint8_t {
  REFLOW_IDLE = 0,
  REFLOW_READY,
  REFLOW_PREHEAT,
  REFLOW_SOAK,
  REFLOW_PEAK,
  REFLOW_COOL,
  REFLOW_DONE,
  REFLOW_ABORT
};

struct AppReflowPoint {
  uint16_t tSec;
  float tempC;
};

void appInit();

// Encoder-driven UI actions (same semantics as reference simulator)
void appRotate(int8_t d);        // edit value when editing, otherwise navigate
void appClick();                 // toggle edit / toggle heat when ACTION focused
void appNav(int8_t d);
void appChange(int8_t d, uint8_t step = 1);
void appChangeProfile(int8_t d);

// Profile / heating control (shared with the web portal)
void appApplyProfile(uint8_t idx);
void appToggleHeat();
void appSetHeat(bool on);        // idempotent w.r.t. heat_onoff_old
void appTick1s();                // timer, reflow stages, completion

// State accessors for display / TM1637 / LEDs
AppFocus appFocus();
bool appEditing();
bool appIsReflow();
const char* appProfileName(uint8_t idx);

uint16_t appReflowPeak();
void appReflowSetPeak(uint16_t peak);
ReflowPhase appReflowPhase();
const char* appReflowPhaseName();
uint16_t appReflowElapsedSec();
uint16_t appReflowHistoryCount();
const AppReflowPoint* appReflowHistory();

#endif
