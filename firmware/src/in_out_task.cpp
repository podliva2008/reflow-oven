#include "in_out_task.h"

// обработка звука
void setSOUND(void * pvParameters) {
  (void) pvParameters;
  uint8_t pauseBeep = 0;
  while(1) {
    if (countBeep > 0) {
      // одиночный писк
      if (durationBeep > 0) {
        if (durationBeep == durationBeepSave) { // первый проход для запуска пищалки
          uint16_t volume = 50; // громкость тачскрина
          touch_Beep = false;
          if (settingAlarm) {
            volume = (uint16_t)volumeAlarm * 10; // громкость события
            if (volume > 511) volume = 511;
          } 
          ledcWrite(sound, volume);
  
          pauseBeep = durationBeep;
        }
        durationBeep--;
      }
      // пауза
      else {
        if (pauseBeep == durationBeepSave) { // первый проход для паузы пищалки
          ledcWrite(sound, 0); // PIN, громкость
          countBeep--;
          if (countBeep == 0) settingAlarm = false; // убираем признак максимальной громкости
        }
        if (pauseBeep > 0) {
          pauseBeep--;
        }
        else durationBeep = durationBeepSave;
      }
    }
    vTaskDelay(10);
  }
}

void scanNetworkNew() {
  WiFi.mode(WIFI_MODE_STA);
  n_network = WiFi.scanNetworks(); // запрос количества доступных сетей
  Serial.println("");
  Serial.println("Найденые WiFi сети:");
  for (int i = 0; i < n_network; ++i) {
    Serial.print(i + 1);
    Serial.print(" -> ");
    Serial.print(WiFi.SSID(i));
    Serial.print(" (");
    Serial.print(WiFi.RSSI(i));
    Serial.println(")  ");
    if (WiFi.SSID(i) == WiFi_ssid.c_str()) { // наша сеть присутствует
      ssid_present = true;
      myNetworkNum = i;
    }
    addWiFiList(i);
  }
}
void networkConnect() {
  uint8_t countDelayConnect = 30;
  if (ssid_present) {
    Serial.print("SSID: "); Serial.println(WiFi_ssid);
    Serial.print("Pass: "); Serial.println(WiFi_password);
    WiFi.begin(WiFi_ssid.c_str(), WiFi_password.c_str());
    while (WiFi.status() != WL_CONNECTED && countDelayConnect > 0) {
      vTaskDelay(500);
      Serial.print(".");
      countDelayConnect--;
    }
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.softAP(WiFi_ssidAP.c_str(), WiFi_passwordAP.c_str());
      Serial.println("WIFI_MODE_AP");
      ssid_present = false;
    }
    else {
      Serial.println("WIFI_MODE_STA");
      Serial.println(WiFi.localIP());
    }
  } else {
      WiFi.softAP(WiFi_ssidAP.c_str(), WiFi_passwordAP.c_str());
      Serial.println("WIFI_MODE_AP");
  }
}

void connectWiFi(void * pvParameters) {
  (void) pvParameters;
  scanNetworkNew();
  networkConnect();
  while (1) {
    if (ssid_present || WiFi.status() != WL_CONNECTED) {
      uint8_t countDelayConnect = 30;
      while (WiFi.status() != WL_CONNECTED && countDelayConnect != 0) {
        vTaskDelay(500);
        countDelayConnect--;
      }
    }
    if (chekWiFiNew && WiFi.status() != WL_CONNECTED) {
      chekWiFiNew = false;
      Serial.println("WIFI_ReConnect");
      scanNetworkNew();
      networkConnect();
    }
    vTaskDelay(10000);
  }
}
