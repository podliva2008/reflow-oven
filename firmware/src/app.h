#ifndef _APP_H
#define _APP_H

#include <Arduino.h>
#include "setting.h"

// Profile list = 8 EEPROM presets (P1..P8) + 1 virtual dynamic PAINT/REFLOW
// profile, matching the reference simulator (which also shows 9 profile dots).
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

// Main-screen focus stops (rotary encoder navigation).
enum AppFocus : uint8_t {
  APP_FOCUS_PROFILE = 0,
  APP_FOCUS_TEMP = 1,
  APP_FOCUS_TIMER = 2,
  APP_FOCUS_HEATERS = 3,
  APP_FOCUS_ACTION = 4,
  APP_FOCUS_SETTINGS = 5
};
#define APP_FOCUS_COUNT 6

// Heating element configurations (three allowed states).
enum AppHeaterMode : uint8_t {
  APP_HEATERS_TOP = 0,     // only top element ("ВЕРХ")
  APP_HEATERS_BOTTOM = 1,  // only bottom element ("НИЗ")
  APP_HEATERS_BOTH = 2     // both elements ("ОБА")
};

enum AppScreen : uint8_t {
  APP_SCREEN_MAIN = 0,
  APP_SCREEN_SETTINGS,
  APP_SCREEN_HEATERS,
  APP_SCREEN_PID,
  APP_SCREEN_WIFI,
  APP_SCREEN_WIFI_NETS,
  APP_SCREEN_WIFI_PASS,
  APP_SCREEN_DISPLAY,
  APP_SCREEN_BUTTONS,   // sensor button pin assignment + live test
  APP_SCREEN_CALIB
};

#define APP_SETTINGS_ITEM_COUNT 7
#define APP_HEATERS_ITEM_COUNT  4
#define APP_PID_ITEM_COUNT      6
#define APP_DISPLAY_ITEM_COUNT  3
#define APP_WIFI_ITEM_COUNT     3
#define APP_BUTTONS_ITEM_COUNT  5   // 4 buttons + НАЗАД

// On-device WiFi screens.
#define APP_WIFI_NET_MAX      12
#define APP_WIFI_PASS_MAX     40
#define APP_WIFI_KEY_COLS     8
#define APP_WIFI_KEY_ROWS     7
#define APP_WIFI_KEY_COUNT    (APP_WIFI_KEY_COLS * APP_WIFI_KEY_ROWS) // 56
#define APP_WIFI_KEY_CASE     APP_WIFI_KEY_COUNT
#define APP_WIFI_KEY_DEL      (APP_WIFI_KEY_COUNT + 1)
#define APP_WIFI_KEY_CANCEL   (APP_WIFI_KEY_COUNT + 2)
#define APP_WIFI_KEY_CONNECT  (APP_WIFI_KEY_COUNT + 3)
#define APP_WIFI_KEY_TOTAL    (APP_WIFI_KEY_COUNT + 4)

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
void appPoll();                  // call continuously from loop() (WiFi scan results)

// Encoder-driven UI actions
void appRotate(int8_t d);        // edit value when editing, otherwise navigate
void appClick();                 // toggle edit / toggle heat / open settings
// Sensor buttons (button ids from buttons.h):
//   up/down  -> navigation (leaves edit mode)
//   plus/minus -> change the focused value directly (tap = 1 step, hold
//                 repeat = 5 steps), like the touch pads in the simulator
void appButton(uint8_t btn, uint8_t step = 1);
void appNav(int8_t d);
void appChange(int8_t d, uint8_t step = 1);
void appChangeProfile(int8_t d);

// Profile / heating control (shared with the web portal)
void appApplyProfile(uint8_t idx);
void appToggleHeat();
void appSetHeat(bool on);        // idempotent w.r.t. heat_onoff_old
void appTick1s();                // timer, reflow stages, completion
bool appFanActive();             // actual convection fan output state

// Heating element configuration
uint8_t appHeaterMode();         // AppHeaterMode of the active profile
void appSetHeaters(uint8_t mode);
const char* appHeaterModeName(uint8_t mode);

// State accessors for display / TM1637 / LEDs
AppFocus appFocus();
bool appEditing();
bool appIsReflow();
const char* appProfileName(uint8_t idx);

// Settings menu state
AppScreen appScreen();
uint8_t appSettingsFocus();      // focus index inside the current settings screen
bool appSettingsEditing();       // PID value edit mode

// WiFi screen state (results are copied from the async scan into a small list)
bool appWifiScanning();
bool appWifiScanFailed();
uint8_t appWifiNetworkCount();
const char* appWifiNetworkName(uint8_t i);
int8_t appWifiNetworkRssi(uint8_t i);
const char* appWifiSelectedSsid();
uint8_t appWifiPassLen();
uint8_t appWifiPassPage();
const char* appWifiPass();        // current password entry text
char appWifiKeyChar(uint8_t idx); // grid key character, 0 for action keys

// Reflow state
uint16_t appReflowPeak();
void appReflowSetPeak(uint16_t peak);
ReflowPhase appReflowPhase();
const char* appReflowPhaseName();
uint16_t appReflowElapsedSec();
uint16_t appReflowHistoryCount();
const AppReflowPoint* appReflowHistory();

#endif
