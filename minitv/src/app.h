#pragma once
#include <Arduino.h>
#include "config.h"
#include "printer.h"

extern AppConfig g_cfg;
extern PrinterClient g_client;
extern char g_preview[20];
extern bool g_apMode;
extern bool g_wifiConnected;
extern bool g_otaActive;
extern uint32_t g_rebootAt;
