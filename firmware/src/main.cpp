#include <Arduino.h>
#include <Ticker.h>
#include "setting.h"
#include "tft.h"
#include "in_out_task.h"
#include <DNSServer.h>
#include "web_portal.h"
#include "pp_eeprom.h"
#include "app.h"
#include "encoder.h"
#include "buttons.h"
#include "tm1637.h"
#include "ws2812.h"

DNSServer dnsServer;
Ticker tickerSetPower;

const IPAddress localIP(192, 168, 4, 1);

static void IRAM_ATTR setPOWER() {
  static bool cnt = true;
  if (heat_onoff) {
    // сам алгоритм Брезенхема, 2 канала по очереди.
    // Disabled elements are actively held LOW, so selecting top-only or
    // bottom-only never pulses the other SSR.
    if (cnt) {
      if (heat_up) {
        brezenhemError1 -= percentIn;
        if (brezenhemError1 < 0) {
          brezenhemError1 += 100;
          digitalWrite(PIN_OUT_1, 1);
        } else {
          digitalWrite(PIN_OUT_1, 0);
        }
      } else {
        digitalWrite(PIN_OUT_1, 0);
      }
    } else {
      if (heat_dw) {
        brezenhemError2 -= percentIn;
        if (brezenhemError2 < 0) {
          brezenhemError2 += 100;
          digitalWrite(PIN_OUT_2, 1);
        } else {
          digitalWrite(PIN_OUT_2, 0);
        }
      } else {
        digitalWrite(PIN_OUT_2, 0);
      }
    }
  } else {
    digitalWrite(PIN_OUT_1, 0);
    digitalWrite(PIN_OUT_2, 0);
  }
  if (cnt) cnt = false;
  else cnt = true;
}

void get_temp() {
  uint16_t tmp_temp = 25;
  
  digitalWrite(PIN_MAX_CS, LOW);
  delayMicroseconds(1);
  for (int i=0; i<16; i++) {
    tmp_temp = tmp_temp << 1;
    digitalWrite(PIN_MAX_SCK, HIGH);
    delayMicroseconds(1);
    if (digitalRead(PIN_MAX_SO)) tmp_temp++;
    delayMicroseconds(1);
    digitalWrite(PIN_MAX_SCK, LOW);
    delayMicroseconds(1);
  }

  digitalWrite(PIN_MAX_CS, HIGH);

  tmp_temp >>= 3;
  if (tmp_temp > 2800) tempetature = 100;
  else tempetature = ((tempetature * 3) + (tmp_temp * 1)) / 4;
}

void PID_compute(float temp) {
  static float integral = 0, prevErr = 0;

  float err = maintainedTemperature - temp;

  if (!heat_onoff) integral = 0;

  integral += (float)err * Ki * (periodPID/250);
  if (integral > errSumMax) integral = errSumMax;
  else if (integral < 0) integral = 0;
  //else if (integral < ((int8_t)-1 * errSumMax)) integral = (int8_t)-1 * errSumMax;

  float DT = (err - prevErr) * 25000 / periodPID;
  prevErr = err;

  KpOut = err * Kp;
  KiOut = integral;
  KdOut = DT * Kd;
  Output = KpOut + KiOut + KdOut;
  if (Output > 100) Output = 100;
  else if (Output < 0) Output = 0;
  if (err < 0 && Output > 0) Output = 0;
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_OUT_1, OUTPUT);
  digitalWrite(PIN_OUT_1, LOW);
  pinMode(PIN_OUT_2, OUTPUT);
  digitalWrite(PIN_OUT_2, LOW);
  pinMode(PIN_OUT_3, OUTPUT);
  digitalWrite(PIN_OUT_3, LOW);
  // GPIO21 (former cooling output PIN_OUT_4) is now a sensor button input;
  // the electronics cooling fan is constantly powered on.
  pinMode(PIN_SOUND, OUTPUT);
  digitalWrite(PIN_SOUND, LOW);
  pinMode(PIN_MAX_CS, OUTPUT);
  digitalWrite(PIN_MAX_CS, HIGH);
  pinMode(PIN_MAX_SCK, OUTPUT);
  digitalWrite(PIN_MAX_SCK, LOW);
  pinMode(PIN_MAX_SO, INPUT);

  encoderInit();

  Serial.flush();
  if (!LittleFS.begin()) {
    Serial.println("Err_FS");
  } else Serial.println("Ok_FS");

  initEEPROM();
  readSystemEEprom();   // also loads the sensor button pin assignment
  buttonsInit();
  initTFT();
  readDataEEprom();
  appInit();
  tm1637Init();
  ws2812Init();
  
  tickerSetPower.attach_ms(50, setPOWER); // управления твердотелками по алгоритму Брезенхема

  // Active buzzer: tone is generated inside the buzzer, so LEDC frequency does
  // not set the pitch; LEDC is only used as a duty-controlled driver (loudness).
  ledcSetup(PIN_SOUND_CHANNEL, 2000, 10); ledcAttachPin(PIN_SOUND, PIN_SOUND_CHANNEL); ledcWrite(PIN_SOUND_CHANNEL, 0); // пищалка

  xTaskCreatePinnedToCore(
    setSOUND,         // Функция, содержащая код задачи
    "Task_SOUND",     // Название задачи
    2048,             // Размер стека в словах
    NULL,             // Параметр создаваемой задачи
    3,                // Приоритет задачи
    &Task_SOUND,      // Идентификатор задачи
    1);               // Ядро, на котором будет выполняться задача

  xTaskCreatePinnedToCore(
    connectWiFi,      // Функция, содержащая код задачи
    "Task_WiFi",      // Название задачи
    8192,             // Размер стека в словах
    NULL,             // Параметр создаваемой задачи
    2,                // Приоритет задачи
    &Task_WiFi,       // Идентификатор задачи
    1);               // Ядро, на котором будет выполняться задача

  dnsServer.setTTL(3600);
  dnsServer.start(53, "*", localIP);
  initPortal();
}

void loop() {
  static uint32_t periodUI = 0;
  bool uiDirty = false;

  dnsServer.processNextRequest();
  ui.tick();
  appPoll();

  // Rotary encoder: rotation events + debounced click
  encoderPoll();
  int steps = encoderTakeSteps();
  if (steps != 0) {
    int stepCount = steps < 0 ? -steps : steps;
    for (int i = 0; i < stepCount; i++) {
      appRotate(steps > 0 ? 1 : -1);
    }
    // Short beep per rotation event. Rotation is ignored while heating, and
    // an alarm sequence in progress must not be cut short, so only beep when
    // the buzzer is idle and the rotation actually changed something.
    if (!heat_onoff && countBeep == 0) {
      initBuzzer(BUZZER_STEP_MS);
    }
    uiDirty = true;
  }
  if (encoderTakeClick()) {
    if (countBeep == 0) initBuzzer(BUZZER_CLICK_MS);
    appClick();
    uiDirty = true;
  }

  // External sensor buttons (up / down / plus / minus).
  buttonsPoll();
  uint8_t btnId = 0, btnStep = 0;
  bool btnFirst = false;
  while (buttonsTakeEvent(btnId, btnStep, btnFirst)) {
    // Short beep on the initial press only (hold repeats stay silent), and
    // never interrupt an alarm sequence or beep while heating.
    if (btnFirst && !heat_onoff && countBeep == 0) initBuzzer(BUZZER_STEP_MS);
    appButton(btnId, btnStep);
    uiDirty = true;
  }

  if (millis() - periodGetTemp > 250) {
    periodGetTemp = millis();
    get_temp();
    uiDirty = true;
  }

  // Redraw the cached TFT regions immediately after any input/temperature
  // change (instead of waiting for the 250 ms temperature tick), and poll
  // the UI state at ~10 Hz so async updates (WiFi scan/status, timer colon
  // blink, web portal changes) appear promptly. outTFT_Screen() is region-
  // diffed, so unchanged frames cost almost nothing.
  if (uiDirty || (millis() - periodUI > 100)) {
    periodUI = millis();
    outTFT_Screen();
  }
  tm1637Update(); // dirty-checked; only touches the TM1637 bus on change
  ws2812UpdateStatus(); // buffer status LEDs (dirty-checked)
  ws2812Update();       // rate-limited RMT push when the buffer changed
  if (millis() - period_pid > periodPID) {
    period_pid = millis();
    PID_compute((float)tempetature/4);
    if (heat_onoff) percentIn = (uint8_t)Output;
    else percentIn = 0;
  }
  if (millis() - period_1S > 1000) {
    period_1S = millis();
    appTick1s();
  }
  // конвекция (same helper drives the top "КОНВЕКЦИЯ" gauge)
  digitalWrite(PIN_OUT_3, appFanActive() ? HIGH : LOW);
  // сохранение в EEPROM
  if (write_eep_system) {
    writeSystemEEprom();
    EEPROM.commit();
    delay(150);
  }
  if (write_eep_data) {
    writeDataEEprom();
    EEPROM.commit();
    delay(150);
  }
}