#ifndef _TFT_H
#define _TFT_H

#include <Arduino.h>
#include "setting.h"

extern void initTFT();
extern void outTFT_Screen();   // partial/full redraw driven by state diff
extern void tftInvalidate();   // force full redraw (e.g. after rotation change)
extern void initBuzzer(uint16_t duration = 20, int count = 1);

#endif
