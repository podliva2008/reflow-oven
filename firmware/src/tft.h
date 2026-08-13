#ifndef _TFT_H
#define _TFT_H

#include <Arduino.h>
#include "setting.h"
#include "fontNum.h"

extern void initTFT();
void drawScreenBigNumS(uint16_t x, uint16_t y, uint8_t num, uint16_t color, uint16_t bgcolor);
void drawScreenBigNum(uint16_t x, uint16_t y, uint8_t num, uint16_t color, uint16_t bgcolor);
void drawBigTemp(uint16_t x, uint16_t y, int data, uint16_t color, uint16_t bgcolor);
extern void outTFT_Screen();
extern void initBuzzer(uint16_t duration = 20, int count = 1);
extern void touchLoop();

#endif