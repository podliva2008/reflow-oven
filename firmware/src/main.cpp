#include <Arduino.h>
#include <Ticker.h>
#include "setting.h"
#include "tft.h"
#include "in_out_task.h"
#include <DNSServer.h>
#include "web_portal.h"
#include "pp_eeprom.h"

DNSServer dnsServer;
Ticker tickerSetPower;

const IPAddress localIP(192, 168, 4, 1);

static void IRAM_ATTR setPOWER() {
  static bool cnt = true;
  if (heat_onoff) {
    // сам алгоритм Брезенхема, 2 канала по очереди
    if (cnt) {
      brezenhemError1 -= percentIn;
      if (brezenhemError1 < 0) {
        brezenhemError1 += 100;
        if (heat_up) digitalWrite(PIN_OUT_1, 1);
      } else {
        digitalWrite(PIN_OUT_1, 0);
      }
    } else {
      brezenhemError2 -= percentIn;
      if (brezenhemError2 < 0) {
        brezenhemError2 += 100;
        if (heat_dw) digitalWrite(PIN_OUT_2, 1);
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
  pinMode(PIN_OUT_4, OUTPUT);
  digitalWrite(PIN_OUT_4, LOW);
  pinMode(PIN_SOUND, OUTPUT);
  digitalWrite(PIN_SOUND, LOW);
  pinMode(PIN_MAX_CS, OUTPUT);
  digitalWrite(PIN_MAX_CS, HIGH);
  pinMode(PIN_MAX_SCK, OUTPUT);
  digitalWrite(PIN_MAX_SCK, LOW);
  pinMode(PIN_MAX_SO, INPUT);

  Serial.flush();
  if (!LittleFS.begin()) {
    Serial.println("Err_FS");
  } else Serial.println("Ok_FS");

  initEEPROM();
  readSystemEEprom();
  initTFT();
  readDataEEprom();
  maintainedTemperature = preset[count_t_set].t_Set;
  timeSetPowerOn = preset[count_t_set].timeSet;
  heat_up = preset[count_t_set].heat__up;
  heat_dw = preset[count_t_set].heat__dw;
  convection = preset[count_t_set].conv;
  Kp = preset[count_t_set].Kp;
  Ki = preset[count_t_set].Ki;
  Kd = preset[count_t_set].Kd;
  periodPID = preset[count_t_set].period;
  errSumMax = preset[count_t_set].errSum;
  
  tickerSetPower.attach_ms(50, setPOWER); // управления твердотелками по алгоритму Брезенхема

  ledcSetup(sound, 2000, 10); ledcAttachPin(PIN_SOUND, sound); ledcWrite(sound, 0); // пищалка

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
  dnsServer.processNextRequest();
  ui.tick();
  touchLoop();
  if (millis() - periodGetTemp > 250) {
    periodGetTemp = millis();
    get_temp();
    outTFT_Screen();
  }
  if (millis() - period_pid > periodPID) {
    period_pid = millis();
    PID_compute((float)tempetature/4);
    if (heat_onoff) percentIn = (uint8_t)Output;
    else percentIn = 0;
  }
  if (millis() - period_1S > 1000) {
    period_1S = millis();
    if (tempSetComplite && heat_onoff) {
      if (timeSetPowerOn > 0) timeSetPowerOn--;
      else {
        heat_onoff = false;
        onoff_outTFT = true;
        reStart = true;
        settingAlarm = true;
        initBuzzer(500, 5);
        tempSetComplite = false;
      }
    } else if (heat_onoff) {
      // если температура достигла заданной с погрешностью 1% - ставим признак начала отсчета таймера
      if (((float)tempetature/4) >= (maintainedTemperature - (float)maintainedTemperature/100)) {
        tempSetComplite = true;
        settingAlarm = true;
        initBuzzer(500, 1);
      }
    }
  }
  // конвекция
  if (!convection) digitalWrite(PIN_OUT_3, LOW);
  else {
    if (heat_onoff) digitalWrite(PIN_OUT_3, HIGH);
    else if ((float)tempetature/4 <= 45.0) digitalWrite(PIN_OUT_3, LOW);
  }
  // сохранение в EEPROM
  if (write_eep_system) {
    if (WiFi_ssid != "") chekWiFiNew = true; 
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
