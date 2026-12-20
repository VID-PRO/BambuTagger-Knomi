#pragma once
#include <Arduino.h>
#include "config.h"
#include "model.h"

bool displayInit();
void displaySetConfig(const AppConfig &cfg);
void displayShowModel(const ScreenModel &m, uint32_t nowMs);
void displaySetBrightness(uint8_t pct);
uint8_t displayGetBrightness();
