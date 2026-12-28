#include "app.h"
#include "tft.h"
#include <math.h>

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

static uint16_t s_reflowPeak = 245;
static ReflowPhase s_reflowPhase = REFLOW_IDLE;
static float s_reflowElapsed = 0.0f;
static AppReflowPoint s_history[APP_REFLOW_HISTORY_MAX];
static uint16_t s_historyCount = 0;

static const char* const PROFILE_NAMES[APP_PROFILE_COUNT] = {
  "P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8", "REFLOW"
};

static const char* const PHASE_NAMES[] = {
  "IDLE", "READY", "PREHEAT", "SOAK", "PEAK", "COOL", "DONE", "ABORT"
};

static uint8_t wrapProfile(int v) {
  int n = APP_PROFILE_COUNT;
  v %= n;
  if (v < 0) v += n;
  return (uint8_t)v;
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

  if (idx == APP_REFLOW_PROFILE) {
    // Virtual dynamic reflow profile (not stored in EEPROM / web presets)
    heat_up = true;
    heat_dw = true;
    convection = true;
    Kp = 8.8f;
    Ki = 0.1f;
    Kd = 4.4f;
    periodPID = 1000;
    errSumMax = 50;
    maintainedTemperature = 150;
    timeSetPowerOn = APP_REFLOW_TOTAL_SEC;
    timeSet = timeSetPowerOn;
    s_reflowPhase = REFLOW_READY;
  } else {
    const PR_t& p = preset[idx];
    maintainedTemperature = p.t_Set;
    timeSetPowerOn = p.timeSet;
    heat_up = p.heat__up;
    heat_dw = p.heat__dw;
    convection = p.conv;
    Kp = p.Kp;
    Ki = p.Ki;
    Kd = p.Kd;
    periodPID = p.period;
    errSumMax = p.errSum;
    timeSet = timeSetPowerOn;
    s_reflowPhase = REFLOW_IDLE;
  }
}

void appInit() {
  s_focus = APP_FOCUS_PROFILE;
  s_editing = false;
  s_reflowPeak = 245;
  s_reflowPhase = REFLOW_IDLE;
  s_reflowElapsed = 0.0f;
  s_historyCount = 0;
  appApplyProfile(count_t_set);
}

void appNav(int8_t d) {
  if (heat_onoff) return;
  s_editing = false;
  int f = ((int)s_focus + (int)d) % 4;
  if (f < 0) f += 4;
  s_focus = (AppFocus)f;
  Serial.printf("[APP] nav focus=%u\n", (unsigned)s_focus);
}

void appChangeProfile(int8_t d) {
  if (heat_onoff || d == 0) return;
  appApplyProfile(wrapProfile((int)count_t_set + (int)d));
  Serial.printf("[APP] prof %s\n", appProfileName(count_t_set));
}

void appChange(int8_t d, uint8_t step) {
  if (heat_onoff || d == 0) return;
  int delta = (int)d * (int)step;
  switch (s_focus) {
    case APP_FOCUS_PROFILE:
      appChangeProfile((int8_t)delta);
      break;
    case APP_FOCUS_TEMP: {
      long v = (long)maintainedTemperature + delta;
      if (v < APP_TEMP_MIN) v = APP_TEMP_MIN;
      if (v > APP_TEMP_MAX) v = APP_TEMP_MAX;
      if (appIsReflow()) s_reflowPeak = (uint16_t)v;
      else preset[count_t_set].t_Set = (uint16_t)v;
      maintainedTemperature = (uint16_t)v;
      tempSetComplite = false;
      Serial.printf("[APP] set %uC\n", maintainedTemperature);
      break;
    }
    case APP_FOCUS_TIMER: {
      // Edit in 1-second steps (delta is already in seconds).
      long s = (long)timeSetPowerOn + delta;
      if (s < APP_TIME_MIN_S) s = APP_TIME_MIN_S;
      if (s > APP_TIME_MAX_S) s = APP_TIME_MAX_S;
      if (!appIsReflow()) preset[count_t_set].timeSet = (uint16_t)s;
      timeSetPowerOn = (uint16_t)s;
      timeSet = timeSetPowerOn;
      Serial.printf("[APP] tmr %ld:%02ld (%lds)\n", s / 60, s % 60, s);
      break;
    }
    default:
      break;
  }
}

void appRotate(int8_t d) {
  if (d == 0) return;
  Serial.printf("[APP] enc %s\n", d > 0 ? "R" : "L");
  if (s_editing) appChange(d, 1);
  else appNav(d);
}

void appClick() {
  if (s_focus == APP_FOCUS_ACTION) {
    appToggleHeat();
    return;
  }
  s_editing = !s_editing;
  Serial.printf("[APP] edit %s (focus %u)\n", s_editing ? "ON" : "OFF", (unsigned)s_focus);
}

void appSetHeat(bool on) {
  if (on == heat_onoff_old) {
    heat_onoff = on; // keep in sync (e.g. web switch state)
    return;
  }
  s_editing = false;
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

AppFocus appFocus() { return s_focus; }
bool appEditing() { return s_editing; }
bool appIsReflow() { return count_t_set == APP_REFLOW_PROFILE; }
const char* appProfileName(uint8_t idx) { return PROFILE_NAMES[wrapProfile(idx)]; }

uint16_t appReflowPeak() { return s_reflowPeak; }
void appReflowSetPeak(uint16_t peak) {
  if (peak < APP_TEMP_MIN) peak = APP_TEMP_MIN;
  if (peak > APP_TEMP_MAX) peak = APP_TEMP_MAX;
  s_reflowPeak = peak;
}
ReflowPhase appReflowPhase() { return s_reflowPhase; }
const char* appReflowPhaseName() { return PHASE_NAMES[(uint8_t)s_reflowPhase % (sizeof(PHASE_NAMES) / sizeof(PHASE_NAMES[0]))]; }
uint16_t appReflowElapsedSec() { return (uint16_t)s_reflowElapsed; }
uint16_t appReflowHistoryCount() { return s_historyCount; }
const AppReflowPoint* appReflowHistory() { return s_history; }
