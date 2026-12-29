#include "app.h"
#include "buttons.h"
#include "tft.h"
#include <math.h>
#include <string.h>

#define APP_REFLOW_STAGE_COUNT 4

struct ReflowStageDef {
  ReflowPhase phase;
  uint16_t target;   // 0 = use dynamic reflow peak
  uint16_t durSec;
};

// Reference simulator stages: PREHEAT 150/60s, SOAK 180/60s, PEAK peak/60s, COOL 60/60s
static const ReflowStageDef REFLOW_STAGES[APP_REFLOW_STAGE_COUNT] = {
  { REFLOW_PREHEAT, 150, 60 },
  { REFLOW_SOAK,    180, 60 },
  { REFLOW_PEAK,      0, 60 },
  { REFLOW_COOL,     60, 60 }
};

static AppFocus s_focus = APP_FOCUS_PROFILE;
static bool s_editing = false;

static AppScreen s_screen = APP_SCREEN_MAIN;
static uint8_t s_rootFocus = 0;   // settings root list focus
static uint8_t s_setFocus = 0;    // focus inside the current settings sub-screen
static bool s_setEditing = false; // PID value editing

static uint16_t s_reflowPeak = 245;
static ReflowPhase s_reflowPhase = REFLOW_IDLE;
static float s_reflowElapsed = 0.0f;
static AppReflowPoint s_history[APP_REFLOW_HISTORY_MAX];
static uint16_t s_historyCount = 0;

static const char* const PROFILE_NAMES[APP_PROFILE_COUNT] = {
  "P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8", "ПАЙКА"
};

static const char* const PHASE_NAMES[] = {
  "ОЖИДАНИЕ", "ГОТОВ", "ПРОГРЕВ", "ВЫДЕРЖКА", "ПИК", "ОХЛАЖДЕНИЕ", "ГОТОВО", "ОСТАНОВ"
};

// ---------------------------------------------------------------------------
// On-device WiFi selection / password entry state
// ---------------------------------------------------------------------------

struct WifiNet {
  char ssid[33];
  int8_t rssi;
};

static WifiNet s_wifiNets[APP_WIFI_NET_MAX];
static uint8_t s_wifiNetCount = 0;
static bool s_wifiScanning = false;
static bool s_wifiScanFailed = false;
static bool s_wifiScanWaiting = false; // waiting for Task_WiFi to finish

static char s_wifiSelSsid[33] = "";
static char s_wifiPass[APP_WIFI_PASS_MAX + 1] = "";
static uint8_t s_wifiPassLen = 0;
static uint8_t s_wifiPassPage = 0;

static const char WIFI_KEYS_LOWER[] =
  "abcdefghijklmnopqrstuvwxyz0123456789.-_@!#$%&*+=?/:;()[]";
static const char WIFI_KEYS_UPPER[] =
  "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_@!#$%&*+=?/:;()[]";
static_assert(sizeof(WIFI_KEYS_LOWER) - 1 == APP_WIFI_KEY_COUNT, "WiFi key layout mismatch");
static_assert(sizeof(WIFI_KEYS_UPPER) - 1 == APP_WIFI_KEY_COUNT, "WiFi key layout mismatch");

static uint8_t wrapIndex(int v, int n) {
  v %= n;
  if (v < 0) v += n;
  return (uint8_t)v;
}

static void normalizeHeaterPair(bool& up, bool& dw) {
  if (!up && !dw) {
    up = true;
    dw = true;
  }
}

static PR_t& activePresetStorage() {
  return (count_t_set == APP_REFLOW_PROFILE) ? reflowPreset : preset[count_t_set];
}

static uint8_t wrapProfile(int v) {
  return wrapIndex(v, APP_PROFILE_COUNT);
}

static void historyAppend(float tSec, float tempC) {
  if (s_historyCount >= APP_REFLOW_HISTORY_MAX) return; // cap graph history
  s_history[s_historyCount].tSec = (uint16_t)lroundf(tSec);
  s_history[s_historyCount].tempC = tempC;
  s_historyCount++;
}

void appApplyProfile(uint8_t idx) {
  idx = wrapProfile(idx);
  count_t_set = idx;
  tempSetComplite = false;
  s_reflowElapsed = 0.0f;
  s_historyCount = 0;

  PR_t* p = (idx == APP_REFLOW_PROFILE) ? &reflowPreset : &preset[idx];
  normalizeHeaterPair(p->heat__up, p->heat__dw);
  heat_up = p->heat__up;
  heat_dw = p->heat__dw;
  convection = p->conv;
  Kp = p->Kp;
  Ki = p->Ki;
  Kd = p->Kd;
  periodPID = p->period;
  errSumMax = p->errSum;

  if (idx == APP_REFLOW_PROFILE) {
    // Virtual dynamic reflow profile. PID / heaters come from reflowPreset,
    // the peak temperature is edited via the TEMP row.
    s_reflowPeak = reflowPreset.t_Set;
    if (s_reflowPeak < APP_TEMP_MIN) s_reflowPeak = APP_TEMP_MIN;
    if (s_reflowPeak > APP_TEMP_MAX) s_reflowPeak = APP_TEMP_MAX;
    maintainedTemperature = 150;
    timeSetPowerOn = APP_REFLOW_TOTAL_SEC;
    timeSet = timeSetPowerOn;
    s_reflowPhase = REFLOW_READY;
  } else {
    maintainedTemperature = p->t_Set;
    timeSetPowerOn = p->timeSet;
    timeSet = timeSetPowerOn;
    s_reflowPhase = REFLOW_IDLE;
  }
}

void appInit() {
  s_focus = APP_FOCUS_PROFILE;
  s_editing = false;
  s_screen = APP_SCREEN_MAIN;
  s_rootFocus = 0;
  s_setFocus = 0;
  s_setEditing = false;
  s_reflowPeak = 245;
  s_reflowPhase = REFLOW_IDLE;
  s_reflowElapsed = 0.0f;
  s_historyCount = 0;
  s_wifiNetCount = 0;
  s_wifiScanning = false;
  s_wifiScanFailed = false;
  s_wifiScanWaiting = false;
  s_wifiSelSsid[0] = '\0';
  s_wifiPass[0] = '\0';
  s_wifiPassLen = 0;
  s_wifiPassPage = 0;
  appApplyProfile(count_t_set);
}

bool appFanActive() {
  if (!convection) return false;
  if (heat_onoff) return true;
  return ((float)tempetature / 4.0f) > 45.0f;
}

// ---------------------------------------------------------------------------
// Main screen navigation / editing
// ---------------------------------------------------------------------------

void appNav(int8_t d) {
  if (heat_onoff) return;
  s_editing = false;
  s_focus = (AppFocus)wrapIndex((int)s_focus + (int)d, APP_FOCUS_COUNT);
  Serial.printf("[APP] nav focus=%u\n", (unsigned)s_focus);
}

void appChangeProfile(int8_t d) {
  if (heat_onoff || d == 0) return;
  appApplyProfile(wrapProfile((int)count_t_set + (int)d));
  // A profile change triggered from the web portal must leave the settings
  // screen so the main UI reflects the new active profile.
  if (s_screen != APP_SCREEN_MAIN) {
    s_screen = APP_SCREEN_MAIN;
    s_editing = false;
    s_setEditing = false;
  }
  Serial.printf("[APP] prof %s\n", appProfileName(count_t_set));
}

uint8_t appHeaterMode() {
  if (heat_up && !heat_dw) return APP_HEATERS_TOP;
  if (!heat_up && heat_dw) return APP_HEATERS_BOTTOM;
  return APP_HEATERS_BOTH;
}

const char* appHeaterModeName(uint8_t mode) {
  switch (mode) {
    case APP_HEATERS_TOP: return "ВЕРХ";
    case APP_HEATERS_BOTTOM: return "НИЗ";
    default: return "ОБА";
  }
}

void appSetHeaters(uint8_t mode) {
  if (heat_onoff) return;
  if (mode > APP_HEATERS_BOTH) mode = APP_HEATERS_BOTH;
  bool up = (mode == APP_HEATERS_TOP || mode == APP_HEATERS_BOTH);
  bool dw = (mode == APP_HEATERS_BOTTOM || mode == APP_HEATERS_BOTH);
  PR_t& p = activePresetStorage();
  p.heat__up = up;
  p.heat__dw = dw;
  heat_up = up;
  heat_dw = dw;
  write_eep_data = true;
  Serial.printf("[APP] heaters %s\n", appHeaterModeName(mode));
}

void appChange(int8_t d, uint8_t step) {
  if (heat_onoff || d == 0) return;
  int delta = (int)d * (int)step;
  switch (s_focus) {
    case APP_FOCUS_PROFILE:
      // One profile per step/direction (hold repeats advance the same way).
      appChangeProfile((int8_t)d);
      break;
    case APP_FOCUS_TEMP: {
      // The "ПАЙКА" profile edits its peak temperature; the PID target stays
      // at the first reflow stage (150 C) until heating starts and appTick1s()
      // advances the profile.
      const bool dyn = appIsReflow();
      long v = (long)(dyn ? s_reflowPeak : maintainedTemperature) + delta;
      if (v < APP_TEMP_MIN) v = APP_TEMP_MIN;
      if (v > APP_TEMP_MAX) v = APP_TEMP_MAX;
      if (dyn) {
        s_reflowPeak = (uint16_t)v;
        reflowPreset.t_Set = (uint16_t)v;
      } else {
        preset[count_t_set].t_Set = (uint16_t)v;
        maintainedTemperature = (uint16_t)v;
      }
      write_eep_data = true;
      tempSetComplite = false;
      Serial.printf("[APP] set %uC\n", (unsigned)v);
      break;
    }
    case APP_FOCUS_TIMER: {
      // The "ПАЙКА" profile has a fixed 240 s stage schedule; its timer only
      // counts down, so do not let it drift out of sync with the stages.
      if (appIsReflow()) break;
      // Edit in 1-second steps (delta is already in seconds).
      long s = (long)timeSetPowerOn + delta;
      if (s < APP_TIME_MIN_S) s = APP_TIME_MIN_S;
      if (s > APP_TIME_MAX_S) s = APP_TIME_MAX_S;
      preset[count_t_set].timeSet = (uint16_t)s;
      write_eep_data = true;
      timeSetPowerOn = (uint16_t)s;
      timeSet = timeSetPowerOn;
      Serial.printf("[APP] tmr %ld:%02ld (%lds)\n", s / 60, s % 60, s);
      break;
    }
    case APP_FOCUS_HEATERS: {
      uint8_t mode = appHeaterMode();
      int m = (int)mode + (delta > 0 ? 1 : -1);
      appSetHeaters((uint8_t)wrapIndex(m, 3));
      break;
    }
    default:
      break;
  }
}

// d = -1/+1, step = 1 for tap/encoder and 5 for pad hold repeats.
static void adjustPidField(uint8_t field, int8_t d, uint8_t step = 1) {
  const float k = (float)d * (float)step;
  switch (field) {
    case 0: {
      float v = Kp + 0.1f * k;
      if (v < 0.1f) v = 0.1f;
      if (v > 100.0f) v = 100.0f;
      Kp = roundf(v * 100.0f) / 100.0f;
      break;
    }
    case 1: {
      float v = Ki + 0.01f * k;
      if (v < 0.0f) v = 0.0f;
      if (v > 50.0f) v = 50.0f;
      Ki = roundf(v * 100.0f) / 100.0f;
      break;
    }
    case 2: {
      float v = Kd + 0.1f * k;
      if (v < 0.0f) v = 0.0f;
      if (v > 50.0f) v = 50.0f;
      Kd = roundf(v * 100.0f) / 100.0f;
      break;
    }
    case 3: {
      long v = (long)periodPID + 50L * (long)d * (long)step;
      if (v < 250) v = 250;
      if (v > 10000) v = 10000;
      periodPID = (uint32_t)v;
      break;
    }
    case 4: {
      int v = (int)errSumMax + (int)d * (int)step;
      if (v < 1) v = 1;
      if (v > 100) v = 100;
      errSumMax = (uint8_t)v;
      break;
    }
    default:
      return;
  }

  PR_t& p = activePresetStorage();
  p.Kp = Kp;
  p.Ki = Ki;
  p.Kd = Kd;
  p.period = periodPID;
  p.errSum = errSumMax;
  write_eep_data = true;
  Serial.printf("[APP] pid f=%u Kp=%.2f Ki=%.2f Kd=%.2f per=%lu err=%u\n",
                (unsigned)field, Kp, Ki, Kd, (unsigned long)periodPID, (unsigned)errSumMax);
}

// ---------------------------------------------------------------------------
// On-device WiFi list handling
// ---------------------------------------------------------------------------

static void wifiCollectNets(int16_t n) {
  s_wifiNetCount = 0;
  for (int i = 0; i < n; i++) {
    String ss = WiFi.SSID(i);
    if (ss.length() == 0) continue;

    bool dup = false;
    for (uint8_t k = 0; k < s_wifiNetCount; k++) {
      if (strcmp(s_wifiNets[k].ssid, ss.c_str()) == 0) {
        dup = true;
        break;
      }
    }
    if (dup) continue;

    WifiNet nn;
    memset(&nn, 0, sizeof(nn));
    strncpy(nn.ssid, ss.c_str(), sizeof(nn.ssid) - 1);
    nn.rssi = (int8_t)WiFi.RSSI(i);

    if (s_wifiNetCount >= APP_WIFI_NET_MAX) {
      // List is full: keep the strongest networks only.
      if (nn.rssi <= s_wifiNets[s_wifiNetCount - 1].rssi) continue;
      s_wifiNetCount--;
    }
    uint8_t pos = s_wifiNetCount;
    while (pos > 0 && s_wifiNets[pos - 1].rssi < nn.rssi) {
      s_wifiNets[pos] = s_wifiNets[pos - 1];
      pos--;
    }
    s_wifiNets[pos] = nn;
    s_wifiNetCount++;
  }
}

static void wifiStartScanNow() {
  s_wifiScanWaiting = false;
  WiFi.scanDelete(); // drop any stale results before starting a fresh scan
  int16_t r = WiFi.scanNetworks(true, false);
  if (r == WIFI_SCAN_FAILED) {
    s_wifiScanning = false;
    s_wifiScanFailed = true;
    Serial.println("[APP] wifi scan failed");
  }
}

static void wifiStartScan() {
  s_wifiScanning = true;
  s_wifiScanFailed = false;
  s_wifiNetCount = 0;
  s_setFocus = 0;
  Serial.println("[APP] wifi scan start");
  if (wifiConnecting || chekWiFiNew) {
    // Task_WiFi is scanning/connecting; scan after it finishes to avoid
    // touching the shared ESP32 WiFi scan state from two tasks.
    s_wifiScanWaiting = true;
    return;
  }
  wifiStartScanNow();
}

void appPoll() {
  // Keep polling even if the user briefly leaves the list screen: otherwise a
  // finished scan would never be collected and could block the next one.
  if (!s_wifiScanning) return;

  if (s_wifiScanWaiting) {
    if (!wifiConnecting && !chekWiFiNew) wifiStartScanNow();
    return;
  }

  int16_t r = WiFi.scanComplete();
  if (r == WIFI_SCAN_RUNNING) return;
  s_wifiScanning = false;
  if (r < 0) {
    s_wifiScanFailed = true;
    s_wifiNetCount = 0;
    Serial.println("[APP] wifi scan failed");
  } else {
    s_wifiScanFailed = false;
    wifiCollectNets(r);
    Serial.printf("[APP] wifi scan done n=%u\n", (unsigned)s_wifiNetCount);
  }
  if (s_screen == APP_SCREEN_WIFI_NETS) s_setFocus = 0;
}

// ---------------------------------------------------------------------------
// Settings menu state machine
// ---------------------------------------------------------------------------

static void settingsGoRoot() {
  s_screen = APP_SCREEN_SETTINGS;
  s_setEditing = false;
  Serial.println("[APP] settings");
}

// Cycles the focused button through BUTTON_PIN_OPTIONS. buttonsSetPin() swaps
// the pins if the new one is already assigned to another button.
static void adjustButtonPin(uint8_t btn, int8_t d) {
  if (btn >= BTN_COUNT) return;
  uint8_t idx = buttonsPinIndex(buttonsGetPin(btn));
  if (idx >= BUTTON_PIN_OPTION_COUNT) return;
  idx = wrapIndex((int)idx + (int)d, BUTTON_PIN_OPTION_COUNT);
  uint8_t pin = buttonsPinByIndex(idx);
  if (buttonsSetPin(btn, pin)) {
    write_eep_system = true;
    Serial.printf("[APP] btn %u pin GPIO%u\n", (unsigned)btn, (unsigned)pin);
  }
}

static void settingsRotate(int8_t d) {
  switch (s_screen) {
    case APP_SCREEN_SETTINGS:
      s_rootFocus = wrapIndex((int)s_rootFocus + (int)d, APP_SETTINGS_ITEM_COUNT);
      break;
    case APP_SCREEN_HEATERS:
      s_setFocus = wrapIndex((int)s_setFocus + (int)d, APP_HEATERS_ITEM_COUNT);
      break;
    case APP_SCREEN_PID:
      if (s_setEditing) adjustPidField(s_setFocus, d);
      else s_setFocus = wrapIndex((int)s_setFocus + (int)d, APP_PID_ITEM_COUNT);
      break;
    case APP_SCREEN_DISPLAY:
      s_setFocus = wrapIndex((int)s_setFocus + (int)d, APP_DISPLAY_ITEM_COUNT);
      break;
    case APP_SCREEN_BUTTONS:
      if (s_setEditing) {
        if (s_setFocus < BTN_COUNT) adjustButtonPin(s_setFocus, d);
      } else {
        s_setFocus = wrapIndex((int)s_setFocus + (int)d, APP_BUTTONS_ITEM_COUNT);
      }
      break;
    case APP_SCREEN_CALIB:
      s_setFocus = 0;
      break;
    case APP_SCREEN_WIFI:
      s_setFocus = wrapIndex((int)s_setFocus + (int)d, APP_WIFI_ITEM_COUNT);
      break;
    case APP_SCREEN_WIFI_NETS:
      if (!s_wifiScanning) {
        s_setFocus = wrapIndex((int)s_setFocus + (int)d, (int)s_wifiNetCount + 2);
      }
      break;
    case APP_SCREEN_WIFI_PASS:
      s_setFocus = wrapIndex((int)s_setFocus + (int)d, APP_WIFI_KEY_TOTAL);
      break;
    default:
      break;
  }
}

static void settingsClick() {
  switch (s_screen) {
    case APP_SCREEN_SETTINGS:
      switch (s_rootFocus) {
        case 0:
          s_screen = APP_SCREEN_HEATERS;
          s_setFocus = appHeaterMode();
          s_setEditing = false;
          Serial.println("[APP] settings heaters");
          break;
        case 1:
          s_screen = APP_SCREEN_PID;
          s_setFocus = 0;
          s_setEditing = false;
          Serial.println("[APP] settings pid");
          break;
        case 2:
          s_screen = APP_SCREEN_WIFI;
          s_setFocus = 0;
          s_setEditing = false;
          Serial.println("[APP] settings wifi");
          break;
        case 3:
          s_screen = APP_SCREEN_DISPLAY;
          s_setFocus = 0;
          s_setEditing = false;
          Serial.println("[APP] settings display");
          break;
        case 4:
          s_screen = APP_SCREEN_BUTTONS;
          s_setFocus = 0;
          s_setEditing = false;
          Serial.println("[APP] settings buttons");
          break;
        case 5:
          s_screen = APP_SCREEN_CALIB;
          s_setFocus = 0;
          s_setEditing = false;
          Serial.println("[APP] settings calib");
          break;
        default:
          s_screen = APP_SCREEN_MAIN;
          s_focus = APP_FOCUS_SETTINGS;
          s_editing = false;
          Serial.println("[APP] settings close");
          break;
      }
      break;

    case APP_SCREEN_HEATERS:
      if (s_setFocus >= APP_HEATERS_ITEM_COUNT - 1) {
        settingsGoRoot();
      } else {
        appSetHeaters(s_setFocus);
      }
      break;

    case APP_SCREEN_PID:
      if (s_setEditing) {
        s_setEditing = false;
        Serial.printf("[APP] pid edit OFF f=%u\n", (unsigned)s_setFocus);
      } else if (s_setFocus >= APP_PID_ITEM_COUNT - 1) {
        settingsGoRoot();
      } else {
        s_setEditing = true;
        Serial.printf("[APP] pid edit ON f=%u\n", (unsigned)s_setFocus);
      }
      break;

    case APP_SCREEN_DISPLAY:
      if (s_setFocus == 0) {
        invert_tft = !invert_tft;
        invert_tft_old = invert_tft;
        tft.invertDisplay(invert_tft);
        write_eep_system = true;
        Serial.printf("[APP] display invert=%d\n", invert_tft ? 1 : 0);
      } else if (s_setFocus == 1) {
        rotate_tft = !rotate_tft;
        rotate_tft_old = rotate_tft;
        tft.setRotation(rotate_tft ? 2 : 0);
        onoff_outTFT = true;
        tftInvalidate();
        write_eep_system = true;
        Serial.printf("[APP] display rotate=%d\n", rotate_tft ? 1 : 0);
      } else {
        settingsGoRoot();
      }
      break;

    case APP_SCREEN_BUTTONS:
      if (s_setEditing) {
        s_setEditing = false;
        Serial.printf("[APP] btn pin edit OFF f=%u\n", (unsigned)s_setFocus);
      } else if (s_setFocus >= APP_BUTTONS_ITEM_COUNT - 1) {
        settingsGoRoot();
      } else {
        s_setEditing = true;
        Serial.printf("[APP] btn pin edit ON f=%u\n", (unsigned)s_setFocus);
      }
      break;

    case APP_SCREEN_CALIB:
      settingsGoRoot();
      break;

    case APP_SCREEN_WIFI:
      if (s_setFocus == 0) {
        s_screen = APP_SCREEN_WIFI_NETS;
        s_setEditing = false;
        wifiStartScan();
      } else if (s_setFocus == 1) {
        if (WiFi_ssid.length() > 0) {
          WiFi_ssid = "";
          WiFi_password = "";
          write_eep_system = true;
          chekWiFiNew = true;
          Serial.println("[APP] wifi forget");
        } else {
          Serial.println("[APP] wifi forget ignored (no saved network)");
        }
      } else {
        settingsGoRoot();
      }
      break;

    case APP_SCREEN_WIFI_NETS:
      if (s_wifiScanning) {
        s_screen = APP_SCREEN_WIFI;
        s_setFocus = 0;
        break;
      }
      if (s_setFocus < s_wifiNetCount) {
        const char* ssid = s_wifiNets[s_setFocus].ssid;
        strncpy(s_wifiSelSsid, ssid, sizeof(s_wifiSelSsid) - 1);
        s_wifiSelSsid[sizeof(s_wifiSelSsid) - 1] = '\0';
        if (WiFi_ssid == s_wifiSelSsid) {
          strncpy(s_wifiPass, WiFi_password.c_str(), APP_WIFI_PASS_MAX);
          s_wifiPass[APP_WIFI_PASS_MAX] = '\0';
        } else {
          s_wifiPass[0] = '\0';
        }
        s_wifiPassLen = (uint8_t)strlen(s_wifiPass);
        s_wifiPassPage = 0;
        s_screen = APP_SCREEN_WIFI_PASS;
        s_setFocus = (s_wifiPassLen > 0) ? APP_WIFI_KEY_CONNECT : 0;
        Serial.printf("[APP] wifi select %s\n", s_wifiSelSsid);
      } else if (s_setFocus == s_wifiNetCount) {
        wifiStartScan();
      } else {
        s_screen = APP_SCREEN_WIFI;
        s_setFocus = 0;
      }
      break;

    case APP_SCREEN_WIFI_PASS:
      if (s_setFocus < APP_WIFI_KEY_COUNT) {
        if (s_wifiPassLen < APP_WIFI_PASS_MAX) {
          char ch = appWifiKeyChar(s_setFocus);
          if (ch != 0) {
            s_wifiPass[s_wifiPassLen++] = ch;
            s_wifiPass[s_wifiPassLen] = '\0';
          }
        }
      } else if (s_setFocus == APP_WIFI_KEY_CASE) {
        s_wifiPassPage ^= 1;
      } else if (s_setFocus == APP_WIFI_KEY_DEL) {
        if (s_wifiPassLen > 0) {
          s_wifiPassLen--;
          s_wifiPass[s_wifiPassLen] = '\0';
        }
      } else if (s_setFocus == APP_WIFI_KEY_CANCEL) {
        s_screen = APP_SCREEN_WIFI_NETS;
        s_setFocus = 0;
        Serial.println("[APP] wifi pass cancel");
      } else if (s_setFocus == APP_WIFI_KEY_CONNECT) {
        WiFi_ssid = String(s_wifiSelSsid);
        WiFi_password = String(s_wifiPass);
        write_eep_system = true;
        chekWiFiNew = true;
        Serial.printf("[APP] wifi connect %s len=%u\n", s_wifiSelSsid, (unsigned)s_wifiPassLen);
        s_screen = APP_SCREEN_WIFI;
        s_setFocus = 0;
      }
      break;

    default:
      break;
  }
}

void appRotate(int8_t d) {
  if (d == 0) return;
  Serial.printf("[APP] enc %s\n", d > 0 ? "R" : "L");
  if (heat_onoff) return;
  if (s_screen == APP_SCREEN_MAIN) {
    if (s_editing) appChange(d, 1);
    else appNav(d);
    return;
  }
  settingsRotate(d);
}

void appClick() {
  if (heat_onoff && s_screen != APP_SCREEN_MAIN) {
    s_screen = APP_SCREEN_MAIN;
    s_setEditing = false;
  }
  if (s_screen != APP_SCREEN_MAIN) {
    if (!heat_onoff) settingsClick();
    return;
  }
  if (s_focus == APP_FOCUS_ACTION) {
    appToggleHeat();
    return;
  }
  if (s_focus == APP_FOCUS_SETTINGS) {
    if (heat_onoff) return;
    s_editing = false;
    s_screen = APP_SCREEN_SETTINGS;
    s_rootFocus = 0;
    s_setFocus = 0;
    s_setEditing = false;
    Serial.println("[APP] settings open");
    return;
  }
  // Reflow timer is a fixed 240 s schedule and cannot be edited.
  if (appIsReflow() && s_focus == APP_FOCUS_TIMER) {
    s_editing = false;
    return;
  }
  s_editing = !s_editing;
  Serial.printf("[APP] edit %s (focus %u)\n", s_editing ? "ON" : "OFF", (unsigned)s_focus);
}

// External sensor buttons. Mirrors the touch pads of the reference simulator:
//   arrows: navigate (leave edit mode), like nav(-1/+1)
//   +/-:    change the focused value directly, tap = 1 step, hold = 5 steps
// Pads are ignored while heating (nav/change return early in the simulator)
// and on the КНОПКИ settings screen, which is used to test the pin mapping
// without triggering actions.
void appButton(uint8_t btn, uint8_t step) {
  if (!BUTTONS_ENABLED) return;
  if (btn >= BTN_COUNT || step == 0) return;
  if (heat_onoff) return;
  if (s_screen == APP_SCREEN_BUTTONS) return;

  const int8_t d = (btn == BTN_UP || btn == BTN_MINUS) ? -1 : 1;

  if (s_screen == APP_SCREEN_MAIN) {
    if (btn == BTN_UP || btn == BTN_DOWN) {
      appNav(d);
    } else {
      appChange(d, step);
    }
    return;
  }

  // Settings screens: arrows move the focus and leave edit mode; +/- adjust
  // the focused numeric value on the PID screen.
  if (btn == BTN_UP || btn == BTN_DOWN) {
    s_setEditing = false;
    settingsRotate(d);
    return;
  }
  if (s_screen == APP_SCREEN_PID && s_setFocus < APP_PID_ITEM_COUNT - 1) {
    adjustPidField(s_setFocus, d, step);
  }
}

void appSetHeat(bool on) {
  if (on == heat_onoff_old) {
    heat_onoff = on; // keep in sync (e.g. web switch state)
    return;
  }
  s_editing = false;
  s_setEditing = false;
  s_screen = APP_SCREEN_MAIN;
  if (on) {
    if (timeSetPowerOn == 0) appApplyProfile(count_t_set);
    heat_onoff = true;
    heat_onoff_old = true;
    onoff_outTFT = true;
    s_focus = APP_FOCUS_ACTION;
    if (appIsReflow()) {
      s_reflowElapsed = 0.0f;
      s_reflowPhase = REFLOW_PREHEAT;
      s_historyCount = 0;
      historyAppend(0.0f, (float)tempetature / 4.0f);
    }
    Serial.println("[APP] heat ON");
  } else {
    heat_onoff = false;
    heat_onoff_old = false;
    onoff_outTFT = true;
    percentIn = 0;
    if (appIsReflow() && s_reflowPhase != REFLOW_DONE) s_reflowPhase = REFLOW_ABORT;
    Serial.println("[APP] heat OFF");
  }
}

void appToggleHeat() {
  appSetHeat(!heat_onoff);
}

static void updateReflowTarget(float dt) {
  s_reflowElapsed += dt;
  float t = s_reflowElapsed;
  float startT = (float)tempetature / 4.0f;
  float acc = 0.0f;
  for (uint8_t i = 0; i < APP_REFLOW_STAGE_COUNT; i++) {
    const ReflowStageDef& st = REFLOW_STAGES[i];
    float stageTarget = (st.phase == REFLOW_PEAK) ? (float)s_reflowPeak : (float)st.target;
    if (t <= acc + (float)st.durSec) {
      s_reflowPhase = st.phase;
      float dur = st.durSec > 0 ? (float)st.durSec : 1.0f;
      float frac = (t - acc) / dur;
      if (frac > 1.0f) frac = 1.0f;
      long v = lroundf(startT + (stageTarget - startT) * frac);
      if (v < 0) v = 0;
      maintainedTemperature = (uint16_t)v;
      return;
    }
    acc += (float)st.durSec;
  }
  s_reflowPhase = REFLOW_DONE;
  maintainedTemperature = 60;
}

void appTick1s() {
  if (!heat_onoff) return;
  const bool dyn = appIsReflow();

  if (dyn) {
    updateReflowTarget(1.0f);
    historyAppend(s_reflowElapsed, (float)tempetature / 4.0f);
  }

  if (!tempSetComplite) {
    float tempC = (float)tempetature / 4.0f;
    if (tempC >= (float)maintainedTemperature - (float)maintainedTemperature / 100.0f) {
      tempSetComplite = true;
      settingAlarm = true;
      initBuzzer(500, 1);
    }
  }

  if ((tempSetComplite || dyn) && timeSetPowerOn > 0) {
    timeSetPowerOn--;
    if (timeSetPowerOn == 0) {
      heat_onoff = false;
      heat_onoff_old = false;
      percentIn = 0;
      onoff_outTFT = true;
      reStart = true;
      settingAlarm = true;
      initBuzzer(500, 5);
      tempSetComplite = false;
      s_focus = APP_FOCUS_ACTION;
      s_editing = false;
      if (dyn) s_reflowPhase = REFLOW_DONE;
      Serial.println("[APP] done -> END");
    }
  }
}

// ---------------------------------------------------------------------------
// Accessors
// ---------------------------------------------------------------------------

AppFocus appFocus() { return s_focus; }
bool appEditing() { return s_editing; }
bool appIsReflow() { return count_t_set == APP_REFLOW_PROFILE; }
const char* appProfileName(uint8_t idx) { return PROFILE_NAMES[wrapProfile(idx)]; }

AppScreen appScreen() { return s_screen; }
uint8_t appSettingsFocus() {
  return (s_screen == APP_SCREEN_SETTINGS) ? s_rootFocus : s_setFocus;
}
bool appSettingsEditing() { return s_setEditing; }

bool appWifiScanning() { return s_wifiScanning; }
bool appWifiScanFailed() { return s_wifiScanFailed; }
uint8_t appWifiNetworkCount() { return s_wifiNetCount; }
const char* appWifiNetworkName(uint8_t i) {
  return (i < s_wifiNetCount) ? s_wifiNets[i].ssid : "";
}
int8_t appWifiNetworkRssi(uint8_t i) {
  return (i < s_wifiNetCount) ? s_wifiNets[i].rssi : 0;
}
const char* appWifiSelectedSsid() { return s_wifiSelSsid; }
uint8_t appWifiPassLen() { return s_wifiPassLen; }
uint8_t appWifiPassPage() { return s_wifiPassPage; }
const char* appWifiPass() { return s_wifiPass; }
char appWifiKeyChar(uint8_t idx) {
  if (idx >= APP_WIFI_KEY_COUNT) return 0;
  return (s_wifiPassPage ? WIFI_KEYS_UPPER : WIFI_KEYS_LOWER)[idx];
}

uint16_t appReflowPeak() { return s_reflowPeak; }
void appReflowSetPeak(uint16_t peak) {
  if (peak < APP_TEMP_MIN) peak = APP_TEMP_MIN;
  if (peak > APP_TEMP_MAX) peak = APP_TEMP_MAX;
  s_reflowPeak = peak;
}
ReflowPhase appReflowPhase() { return s_reflowPhase; }
const char* appReflowPhaseName() {
  return PHASE_NAMES[(uint8_t)s_reflowPhase % (sizeof(PHASE_NAMES) / sizeof(PHASE_NAMES[0]))];
}
uint16_t appReflowElapsedSec() { return (uint16_t)s_reflowElapsed; }
uint16_t appReflowHistoryCount() { return s_historyCount; }
const AppReflowPoint* appReflowHistory() { return s_history; }
