#ifndef _IN_OUT_TASK_H
#define _IN_OUT_TASK_H

#include <Arduino.h>
#include "setting.h"
#include "web_portal.h"

extern void setSOUND(void * pvParameters);
void scanNetworkNew();
void networkConnect();
extern void connectWiFi(void * pvParameters);

#endif