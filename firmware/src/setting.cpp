#include "setting.h"

TaskHandle_t Task_SOUND;
TaskHandle_t Task_WiFi;
TFT_eSPI tft = TFT_eSPI();
GyverPortal ui(&LittleFS);

String _ver = "Текущая версия: 1.02";

int n_network = 0;
int myNetworkNum = 0;
bool ssid_present = false;
String WiFi_ssidAP = "TermoPod";
String WiFi_passwordAP = "12345678";
String WiFi_ssid = "";
String WiFi_password = "";
bool chekWiFiNew = false;

int countBeep;
uint16_t durationBeep;
uint16_t durationBeepSave;
bool settingAlarm = false;
uint8_t volumeAlarm = 50;
uint16_t touch_X;
uint16_t touch_Y;
bool touch_Beep;
bool touch_Press;
bool invert_tft;
bool rotate_tft;
bool rotate_touch;
bool invert_x_touch;
bool invert_tft_old;
bool rotate_tft_old;
bool rotate_touch_old;
bool invert_x_touch_old;
uint16_t maintainedTemperature = 75;
uint16_t timeSetPowerOn = 2700; // 45 * 60
uint16_t timeSet = 2700;
uint8_t tDot = 0;
uint16_t tempetature;
bool tempSetComplite = false;
bool invert_relay = 0;
bool heat_onoff = 0;
bool heat_onoff_old = 0;
bool onoff_outTFT = true;
bool reStart = false;
bool heat_up = 1;
bool heat_dw = 1;
bool convection = 1;
uint32_t periodPID;
uint8_t errSumMax;
uint32_t period_1S = 0;
uint32_t periodGetTemp = 0;
uint32_t period_pid = 0;
uint8_t percentIn = 0;
int16_t brezenhemError1 = 0;
int16_t brezenhemError2 = 0;
float Output;
float Kp;
float Ki;
float Kd;
float KpOut;
float KiOut;
float KdOut;

uint8_t  count_t_set = 1;
PR_t preset[8];

bool write_eep_data = false;
bool write_eep_system = false;
