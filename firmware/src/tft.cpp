#include "tft.h"

void initTFT() {
  tft.init();
  tft.invertDisplay(invert_tft); // Для IPS дисплея
  
  if (rotate_tft) tft.setRotation(2); 
  else tft.setRotation(0);

  // Очистка экрана под разрешение ILI9488 (320x480)
  tft.fillRect(0, 0, 320, 480, TFT_BLACK);
  tft.setTextFont(1);

  // Калибровка тачскрина (массив из 5 значений)
  uint16_t ir = 0;
  if (rotate_touch) {
    if (invert_x_touch) ir = 0;
    else ir = 2;
  } else {
    if (invert_x_touch) ir = 6;
    else ir = 4;
  }
  uint16_t par[5] = {435, 3340, 365, 3270, ir};
  tft.setTouch(par);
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
    ledcWrite(sound, 0);
    settingAlarm = false;
    countBeep = 0;
    return;
  }
  durationBeep = duration / 10;
  durationBeepSave = durationBeep;
  if (count > 0) countBeep = count;
}

void touchLoop() {
  // Контроль нажатия
  static bool tch = true;
  static uint32_t timeTouch = 0;

  // 1. Порог Z снижен до 300 (для ILI9488 это более надежно)
  uint16_t z_raw = tft.getTouchRawZ();

  if (z_raw >= 300 && timeTouch < millis()) {
    if (tch) { 
      tft.getTouchRaw(&touch_X, &touch_Y);
      tft.convertRawXY(&touch_X, &touch_Y);
      tch = false;
      touch_Beep = true;

      // Дебаг: печать сырых и конвертированных координат
      Serial.printf("[TOUCH ILI9488] Нажатие зафиксировано! X: %d, Y: %d (Z-raw: %d)\n", touch_X, touch_Y, z_raw);
    }
    timeTouch = millis() + 250;
    touch_Press = true;
  }
  else if (z_raw < 300) {
    tch = true;
  }

  // Если нажатие зафиксировано, обрабатываем
  if (touch_Press && touch_Beep) {

    // --- ЗОНА 1: Выбор нагрева UP, DW, UP+DW (Верхняя область Y < 120) ---
    /*
    if (touch_Y < 120 && !heat_onoff) { 
      initBuzzer();
      if (head_up && !head_dw) { head_up = 0; head_dw = 1; }
      else if (!head_up && head_dw) { head_up = 1; head_dw = 1; }
      else  { head_up = 1; head_dw = 0; }
    }
    */

    // --- ЗОНА 2: Температура поддержания / Профили ---
    // Раньше на ILI9341 было: Y от 100 до 220, X разделялся по 118
    // Масштабируем для ILI9488: Y от 150 до 330, X разделяется по 160
    if (touch_Y >= 150 && touch_Y <= 330 && !heat_onoff) { 
      initBuzzer();
      
      if (touch_X > 160) { // Правая часть экрана (Вперед)
        if (count_t_set < 7) count_t_set++;
        else count_t_set = 0;
        Serial.printf("[TOUCH] Профиль переключен ВПЕРЕД: %d\n", count_t_set);
      } else {             // Левая часть экрана (Назад)
        if (count_t_set > 0) count_t_set--;
        else count_t_set = 7;
        Serial.printf("[TOUCH] Профиль переключен НАЗАД: %d\n", count_t_set);
      }

      maintainedTemperature = preset[count_t_set].t_Set;
      timeSetPowerOn        = preset[count_t_set].timeSet;
      heat_up               = preset[count_t_set].heat__up;
      heat_dw               = preset[count_t_set].heat__dw;
      convection            = preset[count_t_set].conv;
      Kp                    = preset[count_t_set].Kp;
      Ki                    = preset[count_t_set].Ki;
      Kd                    = preset[count_t_set].Kd;
      periodPID             = preset[count_t_set].period;
      errSumMax             = preset[count_t_set].errSum;

      tempSetComplite = false;
      timeSet = timeSetPowerOn;
    }

    // --- ЗОНА 3: Кнопка Старт / Стоп (ON - OFF) ---
    // Раньше на ILI9341 было: Y > 230
    // Масштабируем для ILI9488: Y > 345
    if (touch_Y > 345) { 
      initBuzzer();
      onoff_outTFT = true;
      
      if (heat_onoff) {
        heat_onoff = false;
        Serial.println("[TOUCH] Нагрев ВЫКЛЮЧЕН");
      } else {
        heat_onoff = true;
        Serial.println("[TOUCH] Нагрев ВКЛЮЧЕН");
        if (timeSetPowerOn == 0) { // перезаведем таймер при повторном запуске
          timeSetPowerOn = preset[count_t_set].timeSet;
          timeSet = timeSetPowerOn;
        }
      }
    }

    // Сбрасываем триггер обработки
    touch_Press = false;
  }
}
