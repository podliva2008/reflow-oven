#include "tft.h"

void initTFT() {
  tft.init();
  tft.invertDisplay(invert_tft); // Для IPS дисплея
  
  if (rotate_tft) tft.setRotation(2); 
  else tft.setRotation(0);

  // Очистка экрана под разрешение ILI9488 (320x480)
  tft.fillScreen(TFT_BLACK);
  tft.setTextFont(1);
}

void drawScreenBigNumS(uint16_t x, uint16_t y, uint8_t num, uint16_t color, uint16_t bgcolor) {
  uint8_t simbol;
  uint8_t i;
  tft.setAddrWindow(x, y, 16, 20);
  uint16_t ptr = num * 40;
  uint8_t b = 40;
  while (b) {
    simbol = image_data_Font_Num_s[ptr];
    for (i = 0; i < 8; i++) {
      if (simbol & 0x80) tft.pushColor(bgcolor);
      else tft.pushColor(color);
      simbol <<= 1;
    }
    b--;
    ptr++;
  }
}

void drawScreenBigNum(uint16_t x, uint16_t y, uint8_t num, uint16_t color, uint16_t bgcolor) {
  uint8_t simbol;
  uint8_t i;
  tft.setAddrWindow(x, y, 32, 40);
  uint16_t ptr = num * 160;
  uint8_t b = 160;
  while (b) {
    simbol = image_data_Font_Num[ptr];
    for (i = 0; i < 8; i++) {
      if (simbol & 0x80) tft.pushColor(bgcolor);
      else tft.pushColor(color);
      simbol <<= 1;
    }
    b--;
    ptr++;
  }
}

void drawBigTemp(uint16_t x, uint16_t y, int data, uint16_t color, uint16_t bgcolor) {
  uint8_t t100Up = 0;
  uint8_t r1, r2, r3, r4;
  if (data <= 35000 && data > 0) {
    if (data >= 10000) {
      t100Up = 1;
      r1 = (uint8_t)(data / 10000);
      data -= r1 * 10000;
      r2 = (uint8_t)(data / 1000);
      data -= r2 * 1000;
      r3 = (uint8_t)(data / 100);
      data -= r3 * 100;
      r4 = (uint8_t)(data / 10);
    } else {
      r1 = (uint8_t)(data / 1000);
      data -= r1 * 1000;
      r2 = (uint8_t)(data / 100);
      data -= r2 * 100;
      r3 = (uint8_t)(data / 10);
      r4 = (uint8_t)(data - r3 * 10);
    }
  } else {
    r1 = 10;
    r2 = 10;
    r3 = 10;
    r4 = 10;
  }

  if (r1 == 0) tft.fillRect(x, y, 32, 40, bgcolor);
  else drawScreenBigNum(x, y, r1, color, bgcolor);

  drawScreenBigNum(x + 32, y, r2, color, bgcolor);

  if (t100Up == 0) {
    tft.fillRect(x + 64, y, 10, 40, TFT_BLACK);
    tft.fillCircle(x + 67, y + 35, 3, color);
    drawScreenBigNum(x + 72, y, r3, color, bgcolor);
  } else {
    drawScreenBigNum(x + 64, y, r3, color, bgcolor);
    tft.fillRect(x + 96, y, 10, 40, TFT_BLACK);
    tft.fillCircle(x + 99, y + 35, 3, color);
  }

  drawScreenBigNumS(x + 106, y + 18, r4, color, bgcolor);
  tft.drawCircle(x + 116, y + 4, 4, color);
  tft.drawCircle(x + 116, y + 4, 3, color);
}

void outTFT_Screen() {
  tft.setTextSize(1);
  tft.setTextColor(TFT_ORANGE, TFT_BLACK);

  // Индикаторы нагрева по бокам (адаптировано под ширину 320)
  uint16_t iX = 0;
  for (int i = 0; i < 2; i++) {  
    tft.setCursor(iX, 10);
    if (heat_up) tft.print("~UP~");
    else tft.print("    ");
    tft.setCursor(iX, 36);
    if (heat_dw) tft.print("~DW~");
    else tft.print("    ");
    tft.setCursor(iX + 9, 23);
    if (convection) tft.print("*");
    else tft.print(" ");
    iX = 319 - 28; // Правый край для ширины 320px
  }

  // Отрисовка крупной температуры (центрирование по X=96)
  drawBigTemp(96, 15, (int)100 * ((float)tempetature / 4), TFT_YELLOW, TFT_BLACK);

  tft.setTextSize(2);
  tft.setCursor(50, 75);
  if (heat_onoff) {
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.printf("Мощность: %d%%  ", percentIn);
  } else {
    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.printf("Мощность: 0%%   ");
  }

  tft.setTextSize(1);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.setCursor(80, 105);
  if (WiFi.status() == WL_CONNECTED) { 
    tft.print("IP: "); tft.print(WiFi.localIP()); tft.print("    "); 
  } else { 
    tft.print("IP: 192.168.4.1    "); 
  }
  
  tft.setTextSize(2);

  // Окно управления параметрами (ширина 280, отступ 20)
  tft.drawRoundRect(20, 130, 280, 140, 10, TFT_ORANGE);
  tft.drawRoundRect(21, 131, 278, 138, 9, TFT_ORANGE);

  // Боковые стрелки управления
  uint32_t colorArrows = heat_onoff ? TFT_BLACK : TFT_ORANGE;
  
  // Левая стрелка
  uint16_t Y1 = 199, Y2 = 201;
  tft.drawPixel(2, 200, colorArrows);
  for (int i = 0; i < 12; i++) {
    tft.drawLine(i + 3, Y1 - i, i + 3, Y2 + i, colorArrows);
  }
  tft.drawLine(16, 194, 16, 206, colorArrows);

  // Правая стрелка
  tft.drawPixel(317, 200, colorArrows);
  for (int i = 0; i < 12; i++) {
    tft.drawLine(316 - i, Y1 - i, 316 - i, Y2 + i, colorArrows);
  }
  tft.drawLine(303, 194, 303, 206, colorArrows);

  // Текст уставки температуры и таймера
  tft.setCursor(50, 165);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  if (maintainedTemperature < 100) tft.printf("t%s Set =  %d%sC", "°", maintainedTemperature, "°");
  else tft.printf("t%s Set = %d%sC", "°", maintainedTemperature, "°");

  tft.setCursor(50, 210);
  String name = (timeSetPowerOn < 600) ? "Таймер =  " : "Таймер = ";
  if (timeSetPowerOn < timeSet && heat_onoff) {
    if (tDot < 2) {
      if (timeSetPowerOn % 60 >= 10) tft.printf("%s%d:%d", name.c_str(), timeSetPowerOn / 60, timeSetPowerOn % 60);
      else tft.printf("%s%d:0%d", name.c_str(), timeSetPowerOn / 60, timeSetPowerOn % 60);
    } else {
      if (timeSetPowerOn % 60 >= 10) tft.printf("%s%d %d", name.c_str(), timeSetPowerOn / 60, timeSetPowerOn % 60);
      else tft.printf("%s%d 0%d", name.c_str(), timeSetPowerOn / 60, timeSetPowerOn % 60);
    }
    if (tDot < 3) tDot++;
    else tDot = 0;
  } else {
    if (timeSetPowerOn % 60 >= 10) tft.printf("%s%d:%d", name.c_str(), timeSetPowerOn / 60, timeSetPowerOn % 60);
    else tft.printf("%s%d:0%d", name.c_str(), timeSetPowerOn / 60, timeSetPowerOn % 60);
  }

  // Кнопка ON / OFF / END внизу (адаптирована под высоту 480)
  if (onoff_outTFT) {
    onoff_outTFT = false;
    tft.setTextSize(1);
    tft.setFreeFont(&FreeSerifBold24pt7b);

    uint16_t btnColor = heat_onoff ? TFT_GREEN : TFT_RED;
    tft.drawRoundRect(20, 300, 280, 150, 10, btnColor);
    tft.drawRoundRect(21, 301, 278, 148, 9, btnColor);

    if (heat_onoff) {
      tft.setTextColor(TFT_BLACK);
      tft.setCursor(115, 390);
      tft.print(reStart ? "END" : "OFF");
      
      tft.setTextColor(TFT_WHITE);
      tft.setCursor(125, 390);
      tft.printf("ON");
    } else {
      tft.setTextColor(TFT_BLACK);
      tft.setCursor(125, 390);
      tft.print("ON");

      tft.setTextColor(TFT_WHITE);
      tft.setCursor(115, 390);
      tft.printf(timeSetPowerOn == 0 ? "END" : "OFF");
    }
    tft.setFreeFont(NULL);
  }
}

void initBuzzer(uint16_t duration, int count) {
  if (duration == 0) {
    ledcWrite(PIN_SOUND_CHANNEL, 0);
    settingAlarm = false;
    countBeep = 0;
    return;
  }
  durationBeep = duration / 10;
  durationBeepSave = durationBeep;
  if (count > 0) countBeep = count;
}
