#ifndef _TM1637_H
#define _TM1637_H

#include <Arduino.h>
#include "pins.h"

// Bit-banged TM1637 4-digit 7-segment display (DIO=GPIO17, CLK=GPIO15).
// No external library; idle state is CLK=HIGH, DIO=HIGH (GPIO15 has an
// internal pull-up, which matches the TM1637 idle level).
//
// What is shown:
//   - heating:            current temperature ("25°C" / " 5°C" / "245°")
//   - idle, focus PROFILE: active profile ("P1".."P8", "rEF" for REFLOW)
//   - idle, focus TEMP:    target temperature
//   - idle, focus ACTION:  target temperature
//   - idle, focus TIMER:   timer as "MM:SS" (colon lit); above 99 min the
//                          remaining minutes are shown as "H:MM" + "F"
//                          (e.g. "2:00F" for 120 minutes)
//   - editing a row does not change the value above; the number updates live.
//
// Update is dirty-checked: the bus is only touched when the displayed
// digits/colon/brightness change.

void tm1637Init();
void tm1637Update();                 // refresh from current app/temperature state
void tm1637SetBrightness(uint8_t lvl); // 0..7
uint8_t tm1637Brightness();

#endif
