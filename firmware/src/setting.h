#ifndef _SETTING_h
#define _SETTING_h

#include <Arduino.h>
#include <EEPROM.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <LittleFS.h>
//#include <SPIFFS.h>
#include <GyverPortal.h>

extern TaskHandle_t Task_SOUND;
extern TaskHandle_t Task_WiFi;
extern TFT_eSPI tft;
extern GyverPortal ui;

#define PIN_MAX_CS    25  // SPI CS
#define PIN_MAX_SCK   26  // SPI SCK
#define PIN_MAX_SO    33  // SPI MISO
#define PIN_OUT_1     13  // верхние ТЭНы
#define PIN_OUT_2     17  // нижние ТЭНы
#define PIN_OUT_3     14  // конвекция
#define PIN_OUT_4     21  // охлаждение камеры электроники
#define PIN_SOUND     27  // пищалка
#define sound         10  // эквивалентный канал управления пищалкой (для выбора таймера)

extern String _ver;

extern int n_network;
extern int myNetworkNum;
extern bool ssid_present;
extern String WiFi_ssidAP;
extern String WiFi_passwordAP;
extern String WiFi_ssid;
extern String WiFi_password;
extern bool chekWiFiNew;

extern int countBeep;
extern uint16_t durationBeep;
extern uint16_t durationBeepSave;
extern bool settingAlarm;
extern uint8_t volumeAlarm;
extern uint16_t touch_X;
extern uint16_t touch_Y;
extern bool touch_Beep;
extern bool touch_Press;
extern bool invert_tft;
extern bool rotate_tft;
extern bool rotate_touch;
extern bool invert_x_touch;
extern bool invert_tft_old;
extern bool rotate_tft_old;
extern bool rotate_touch_old;
extern bool invert_x_touch_old;
extern uint16_t maintainedTemperature;
extern uint16_t timeSetPowerOn;
extern uint16_t timeSet;
extern uint8_t tDot;
extern uint16_t tempetature;
extern bool tempSetComplite;
extern bool invert_relay;
extern bool heat_onoff;
extern bool heat_onoff_old;
extern bool onoff_outTFT;
extern bool reStart;
extern bool heat_up;
extern bool heat_dw;
extern bool convection;
extern uint32_t periodPID;
extern uint32_t period_1S;
extern uint32_t periodGetTemp;
extern uint32_t period_pid;
extern uint8_t errSumMax;
extern uint8_t percentIn;
extern int16_t brezenhemError1;
extern int16_t brezenhemError2;
extern float Output;
extern float Kp;
extern float Ki;
extern float Kd;
extern float KpOut;
extern float KiOut;
extern float KdOut;

extern uint8_t  count_t_set;
struct PR_t {
  uint16_t timeSet;
  uint16_t t_Set;
  bool heat__up;
  bool heat__dw;
  bool conv;
  float Kp;
  float Ki;
  float Kd;
  uint32_t period;
  uint8_t errSum;
};
extern PR_t preset[8];

extern bool write_eep_data;
extern bool write_eep_system;

#endif
