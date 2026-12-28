#ifndef _TFT_H
#define _TFT_H

#include <Arduino.h>
#include "setting.h"

extern void initTFT();
extern void outTFT_Screen();   // partial/full redraw driven by state diff
extern void tftInvalidate();   // force full redraw (e.g. after rotation change)

// Active buzzer (built-in oscillator): the tone/pitch is fixed by the buzzer
// itself and cannot be changed in software; only duration, repeat count and
// loudness (drive duty, see in_out_task.cpp) are controlled.
#define BUZZER_STEP_MS  10  // short feedback tick per encoder detent
#define BUZZER_CLICK_MS 20  // encoder push click (and default)
extern void initBuzzer(uint16_t duration = BUZZER_CLICK_MS, int count = 1);

#endif
