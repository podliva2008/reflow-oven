#ifndef _ENCODER_H
#define _ENCODER_H

#include <Arduino.h>
#include "pins.h"

// Polling + pin-change interrupt rotary encoder driver for the 5-pin module
// (CLK/DT/SW on input-only GPIO34/35/39, external pull-ups required).
void encoderInit();
void encoderPoll();        // call frequently from loop(): debounces push button
int8_t encoderTakeSteps(); // returns accumulated detents since last call (+1/-1 per step)
bool encoderTakeClick();   // true once per debounced button press
bool encoderButtonDown();  // current debounced button state (true = pressed)

#endif
