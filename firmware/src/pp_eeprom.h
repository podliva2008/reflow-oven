#ifndef PP_EEPROM_h
#define PP_EEPROM_h

#include <Arduino.h>
#include "setting.h"

extern void initEEPROM();
extern void readSystemEEprom();
extern void writeSystemEEprom();
extern void readDataEEprom();
extern void writeDataEEprom();
String readString_m(int address);
void writeString_m(int address, String data);

#endif