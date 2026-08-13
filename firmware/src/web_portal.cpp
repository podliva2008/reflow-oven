#include "web_portal.h"

GP_SELECT sel_wifi("wifi_list");
GP_PASS pas("pas");
GP_TEXT sel_ap("sel_ap");

uint8_t plot_graph = 0;
uint16_t timeM[8];

void build() {
  GP.BUILD_BEGIN(GP_DARK);
  GP.PAGE_TITLE("TermoPod");

  for (int i=0; i<8; i++) {
    GP.RELOAD_CLICK("up" + String(i + 1));
    GP.RELOAD_CLICK("dw" + String(i + 1));
    GP.RELOAD_CLICK("conv" + String(i + 1));
  }
  GP.CONFIRM("cfmT", "Перезагрузить контроллер?");
  GP.UPDATE_CLICK("cfmT", "reset");
  GP.RELOAD_CLICK("spdOnGrahp");

  // создать окно панели управления с кастомным контентом
  GP.UI_MENU("МЕНЮ", GP_GREEN);   // начать меню

  // ссылки меню
  GP.UI_LINK("/", "Термостат");
  GP.UI_LINK("/sensors", "Профили");
  GP.UI_LINK("/set_wifi", "WiFi");
  GP.UI_LINK("/set_tft", "Дисплей");
  GP.UI_LINK("/update", "Обновление");

  // начать основное окно
  GP.UI_BODY();

  // далее рандомный интерфейс для теста
  // позволяет "отключить" таблицу при ширине экрана меньше 700px
  GP.GRID_RESPONSIVE(720);

  GP.UPDATE("t_set,s_set,onoff,t,h,kP,kI,kD,wifi_pass");

  if (ui.uri("/") || ui.uri("/redirect")) {
    M_GRID(
      M_BLOCK_TAB(
        "Выбранный профиль",
        "",
        GP_GRAY,
        M_BOX(GP.LABEL("Температура (°C):");
          GP.NUMBER("t_set", "", maintainedTemperature, "", true););
        GP.HR();
        M_BOX(GP.LABEL("Время:");
          GP.TIME("s_set", GPtime(timeSetPowerOn), true););
      );
    );
    M_BOX(GP.BUTTON("btn_dw", "Назад", "", GP_GRAY);
    GP.BUTTON("btn_up", "Вперед", "", GP_GRAY););
    M_GRID(
      M_BLOCK_TAB(
        "Термостат",
        "",
        GP_ORANGE,
        M_BOX(GP.LABEL("Включить");
          GP.SWITCH("onoff", heat_onoff, GP_RED););
        GP.HR();
        M_BOX(GP.LABEL("Температура (°C):");
          GP.NUMBER_F("t", "", (float)tempetature/4, 2, "", true););
        GP.HR();
        M_BOX(GP.LABEL("Мощность (%):");
          GP.NUMBER("h", "", percentIn, "", true););
        GP.HR();
        M_BOX(GP.LABEL("PID:");
          GP.NUMBER_F("kP", "", KpOut, 2, "", true); GP.LABEL("+");
          GP.NUMBER_F("kI", "", KiOut, 2, "", true); GP.LABEL("+");
          GP.NUMBER_F("kD", "", KdOut, 2, "", true););
      );
    );
    if (plot_graph) {
      M_BLOCK(
        GP.AJAX_PLOT_DARK("plot1", 1, 6000, 1000, 400, true);
      );
    }
    GP.LABEL("Вывод графика");
    GP.SWITCH("spdOnGrahp", plot_graph);
  } else if (ui.uri("/sensors")) {
    for (int i = 0; i < 8; i++) {
      M_GRID(
        M_BLOCK_TAB(
          "Профиль " + String(i+1),
          "",
          GP_GRAY,
          M_BOX(
            GP.LABEL("Верхний нагрев");
            GP.SWITCH("up" + String(i + 1), preset[i].heat__up, GP_RED);
            GP.LABEL("Нижний нагрев");
            GP.SWITCH("dw" + String(i + 1), preset[i].heat__dw, GP_RED);
            GP.LABEL("Конвекция");
            GP.SWITCH("conv" + String(i + 1), preset[i].conv, GP_CYAN););
          GP.HR();
          M_BOX(GP.LABEL("Температура (°C):");
            GP.SPINNER("ts" + String(i + 1), preset[i].t_Set, 50, 320, 1, 0, GP_ORANGE);
            GP.LABEL("Время (минут):");
            GP.SPINNER("ss" + String(i + 1), timeM[i], 1, 180, 1, 0, GP_ORANGE););
          GP.HR();
          M_BOX(GP.LABEL("Период PID (мСек.):");
            GP.SPINNER("period" + String(i + 1), preset[i].period, 250, 10000, 250, 0, GP_GRAY);
            GP.LABEL("Ограничение kI:");
            GP.SPINNER("errSum" + String(i + 1), preset[i].errSum, 1, 100, 1, 0, GP_GRAY););
          GP.HR();
          M_BOX(GP.LABEL("kP:");
            GP.SPINNER("kp" + String(i + 1), preset[i].Kp, 0.1, 100, 0.01, 2, GP_GRAY);
            GP.LABEL("kI:");
            GP.SPINNER("ki" + String(i + 1), preset[i].Ki, 0, 50, 0.01, 4, GP_GRAY);
            GP.LABEL("kD:");
            GP.SPINNER("kd" + String(i + 1), preset[i].Kd, 0, 50, 0.01, 2, GP_GRAY););
        );
      );
    }
    GP.BUTTON("btn_save_preset", "Сохранить");
  } else if (ui.uri("/set_wifi")) {
    M_BLOCK_TAB(
      "Настройки WiFi",
      "",
      GP_GRAY,
      M_BOX(GP.LABEL("SSID AP:");
        GP.TEXT(sel_ap););
      GP.HR();
      M_BOX(GP.LABEL("SSID:");
        GP.SELECT(sel_wifi););
      M_BOX(GP.LABEL("Password:");
        GP.PASS(pas););
      GP.HR();
      GP.BREAK();
      GP.BREAK();
      M_BOX(GP.BUTTON("reset", "Restart", "", GP_GRAY);
        GP.BUTTON("btn_save", "Сохранить"););
    );
  } else if (ui.uri("/set_tft")) {
    M_BLOCK_TAB(
      "Настройки дисплея",
      "",
      GP_GRAY,
      M_BOX(
        GP.LABEL("Инверсия цветов");
        GP.SWITCH("invert__tft", invert_tft, GP_RED);
      );
      M_BOX(
        GP.LABEL("Разворот экрана на 180°");
        GP.SWITCH("rotate__tft", rotate_tft, GP_RED);
      );
      M_BOX(
        GP.LABEL("Разворот тачскрина на 180°");
        GP.SWITCH("rotate__touch", rotate_touch, GP_RED);
      );
      M_BOX(
        GP.LABEL("Инверсия оси X тачскрина");
        GP.SWITCH("invert__x__touch", invert_x_touch, GP_RED);
      );
      GP.HR();
      GP.BREAK();
      GP.BREAK();
      GP.BUTTON("btn_save_tft", "Сохранить");
    );
  } else if (ui.uri("/update")) {
    M_BLOCK(
      GP.LABEL(_ver);
      GP.BREAK();
      GP.HR();
      GP.BREAK();
      GP.OTA_FIRMWARE("Обновление ПО", GP_GRAY);
      GP.BREAK();
      GP.OTA_FILESYSTEM("Обновление FS", GP_GRAY);
      GP.BREAK();
    );
  }

  GP.UI_END();    // завершить окно панели управления <<<<-------------
  GP.BUILD_END();
}

void action() {
  if (ui.update("onoff")) {
    ui.answer(heat_onoff);
    if (heat_onoff != heat_onoff_old) {
      heat_onoff_old = heat_onoff;
      onoff_outTFT = true;
      if (!heat_onoff && timeSetPowerOn == 0) {
        timeSetPowerOn = preset[count_t_set].timeSet;
        timeSet = timeSetPowerOn;
      }
    }
  }
  if (ui.update("t_set")) ui.answer(maintainedTemperature);
  if (ui.update("s_set")) {
    GPtime time(timeSetPowerOn);
   ui.answer(time);
  }
  if (ui.update("plot1")) ui.answer((float)(tempetature/4));
  if (ui.update("t")) ui.answer(String((float)tempetature/4));
  if (ui.update("h")) ui.answer(String(percentIn));
  if (ui.update("kP")) ui.answer(String(KpOut));
  if (ui.update("kI")) ui.answer(String(KiOut));
  if (ui.update("kD")) ui.answer(String(KdOut));

  if (ui.click()) {
    // по клику переписать пришедшие данные в переменные
    ui.clickBool("onoff", heat_onoff);
    if (heat_onoff != heat_onoff_old) {
      if (heat_onoff && timeSetPowerOn == 0) {
        timeSetPowerOn = preset[count_t_set].timeSet;
        timeSet = timeSetPowerOn;
      }
      heat_onoff_old = heat_onoff;
      onoff_outTFT = true;
    }
    if (ui.clickSub("btn_dw") && !heat_onoff) {
      if (count_t_set > 0) count_t_set--;
      else count_t_set = 7;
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
      tempSetComplite = false;
      timeSet = timeSetPowerOn;
    }
    if (ui.clickSub("btn_up") && !heat_onoff) {
      if (count_t_set < 7) count_t_set++;
      else count_t_set = 0;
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
      tempSetComplite = false;
      timeSet = timeSetPowerOn;
    }
    for (int i = 0; i < 8; i++) {
      ui.clickInt("ts" + String(i + 1), preset[i].t_Set);
      ui.clickInt("ss" + String(i + 1), timeM[i]);
      preset[i].timeSet = timeM[i] * 60;
      ui.clickBool("up" + String(i + 1), preset[i].heat__up);
      ui.clickBool("dw" + String(i + 1), preset[i].heat__dw);
      ui.clickBool("conv" + String(i + 1), preset[i].conv);
      ui.clickFloat("kp" + String(i + 1), preset[i].Kp);
      ui.clickFloat("ki" + String(i + 1), preset[i].Ki);
      ui.clickFloat("kd" + String(i + 1), preset[i].Kd);
      ui.clickInt("period" + String(i + 1), preset[i].period);
      ui.clickInt("errSum" + String(i + 1), preset[i].errSum);
      if (i == count_t_set && !heat_onoff) {
        maintainedTemperature = preset[i].t_Set;
        timeSetPowerOn = preset[i].timeSet;
        heat_up = preset[i].heat__up;
        heat_dw = preset[i].heat__dw;
        convection = preset[i].conv;
        Kp = preset[i].Kp;
        Ki = preset[i].Ki;
        Kd = preset[i].Kd;
        periodPID = preset[i].period;
        errSumMax = preset[i].errSum;
      }
    }

    ui.clickBool("invert__tft", invert_tft);
    if (invert_tft_old != invert_tft) {
      invert_tft_old = invert_tft;
      tft.invertDisplay(invert_tft);
    }
    ui.clickBool("rotate__tft", rotate_tft);
    if (rotate_tft_old != rotate_tft) {
      rotate_tft_old = rotate_tft;
      if (rotate_tft) tft.setRotation(2); else tft.setRotation(0);
      onoff_outTFT = true;
      tft.fillRect(0, 0, 240, 320, TFT_BLACK);
    }
    ui.clickBool("rotate__touch", rotate_touch);
    ui.clickBool("invert__x__touch", invert_x_touch);
    if (invert_x_touch_old != invert_x_touch || rotate_touch_old != rotate_touch) {
      invert_x_touch_old = invert_x_touch;
      rotate_touch_old = rotate_touch;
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

    if (ui.click("spdOnGrahp")) ui.clickBool("spdOnGrahp", plot_graph);

    if (ui.click(sel_wifi) || ui.click(pas) || ui.click(sel_ap)) {
      WiFi_ssidAP = sel_ap.text;
      if (WiFi_ssidAP == "") WiFi_ssidAP = "TermoPod";
      WiFi_ssid = sel_wifi.getValue();
      if (WiFi_ssid == "" && n_network > 0) WiFi_ssid = String(WiFi.SSID(0));
      WiFi_password = pas.text;
    }

    if (ui.click("cfmT")) {
      if (ui.getBool()) ESP.restart();
    }

    if (ui.clickSub("btn_save") || ui.clickSub("btn_save_tft")) write_eep_system = true;
    if (ui.clickSub("btn_save_preset")) { write_eep_system = false; write_eep_data = true; }
 }

  // вызов с кнопки
  if (ui.update("cfmT")) ui.answer(1);
}

void addWiFiList(int i) {
  sel_wifi.list += String(WiFi.SSID(i));
  if (i < n_network - 1) sel_wifi.list += ",";
  sel_wifi.selected++;
}

void initPortal() {
  ui.attachBuild(build);
  ui.attach(action);
  ui.start();
  ui.downloadAuto(true);

  for (int i=0; i<8; i++) { timeM[i] = preset[i].timeSet / 60; }
  sel_wifi.list = "";
  sel_ap.text = WiFi_ssidAP;
  sel_wifi.selected = 0; // myNetworkNum
  pas.eye = true;
  pas.placeholder = "password";
  pas.text = WiFi_password.c_str();
  ui.enableOTA();
}
