#include "pp_eeprom.h"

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
    preset[0].heat__up = 1; preset[0].heat__dw = 1; preset[0].conv = 1;
    preset[1].heat__up = 1; preset[1].heat__dw = 1; preset[1].conv = 1;
    preset[2].heat__up = 1; preset[2].heat__dw = 1; preset[2].conv = 1;
    preset[3].heat__up = 1; preset[3].heat__dw = 1; preset[3].conv = 1;
    preset[4].heat__up = 1; preset[4].heat__dw = 1; preset[4].conv = 1;
    preset[5].heat__up = 1; preset[5].heat__dw = 1; preset[5].conv = 1;
    preset[6].heat__up = 1; preset[6].heat__dw = 1; preset[6].conv = 1;
    preset[7].heat__up = 1; preset[7].heat__dw = 1; preset[7].conv = 1;
    invert_tft = 0;
    rotate_tft = 0;
    rotate_touch = 0;
    invert_x_touch = 0;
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
  rotate_touch = EEPROM.readBool(192); rotate_touch_old = rotate_touch;
  invert_x_touch = EEPROM.readBool(193); invert_x_touch_old = invert_x_touch;
}
void writeSystemEEprom() {
  writeString_m(0, WiFi_ssidAP);
  writeString_m(50, WiFi_ssid);
  writeString_m(100, WiFi_password);
  EEPROM.writeBool(190, invert_tft);
  EEPROM.writeBool(191, rotate_tft);
  EEPROM.writeBool(192, rotate_touch);
  EEPROM.writeBool(193, invert_x_touch);
  write_eep_system = false;
}
void readDataEEprom() {
  for (int i=0; i<8; i++) {
    preset[i].t_Set = EEPROM.readUShort(i*24 + 200);
    if (preset[i].t_Set < 50 || preset[i].t_Set > 320) preset[i].t_Set = 50;
    preset[i].timeSet = EEPROM.readUShort(i*24 + 202);
    if (preset[i].timeSet < 60 || preset[i].timeSet > 10800) preset[i].timeSet = 60;
    preset[i].heat__up = EEPROM.readBool(i*24 + 204);
    preset[i].heat__dw = EEPROM.readBool(i*24 + 205);
    preset[i].conv = EEPROM.readBool(i*24 + 206);
    preset[i].Kp = EEPROM.readFloat(i*24 + 207);
    if (preset[i].Kp < 0.1 || preset[i].Kp > 100) preset[i].Kp = 1;
    preset[i].Ki = EEPROM.readFloat(i*24 + 211);
    if (preset[i].Ki < 0 || preset[i].Ki > 50) preset[i].Ki = 0;
    preset[i].Kd = EEPROM.readFloat(i*24 + 215);
    if (preset[i].Kd < 0 || preset[i].Kd > 50) preset[i].Kd = 0;
    preset[i].period = EEPROM.readULong(i*24 + 219);
    if (preset[i].period < 250 || preset[i].period > 10000) preset[i].period = 1000;
    preset[i].errSum = EEPROM.read(i*24 + 223);
    if (preset[i].errSum < 1 || preset[i].errSum > 100) preset[i].errSum = 100;
  }
}
void writeDataEEprom() {
  for (int i=0; i<8; i++) {
    EEPROM.writeUShort(i*24 + 200, preset[i].t_Set);
    EEPROM.writeUShort(i*24 + 202, preset[i].timeSet);
    EEPROM.writeBool(i*24 + 204, preset[i].heat__up);
    EEPROM.writeBool(i*24 + 205, preset[i].heat__dw);
    EEPROM.writeBool(i*24 + 206, preset[i].conv);
    EEPROM.writeFloat(i*24 + 207, preset[i].Kp);
    EEPROM.writeFloat(i*24 + 211, preset[i].Ki);
    EEPROM.writeFloat(i*24 + 215, preset[i].Kd);
    EEPROM.writeULong(i*24 + 219, preset[i].period);
    EEPROM.write(i*24 + 223, preset[i].errSum);
  }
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
    for (int i=0; i<lenght; i++) {
      EEPROM.write(address+i, data[i]);
    }
    EEPROM.write(address+lenght, 0);
  }
  else if (lenght == 0 || lenght > 30) EEPROM.write(address, 0);
  else {
    for (int i=0; i<lenght; i++) {
      EEPROM.write(address+i, data[i]);
    }
    EEPROM.write(address+lenght, 0);
  }
}
