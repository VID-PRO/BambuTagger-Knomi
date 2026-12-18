#pragma once
#include <Arduino.h>

/** Initialises LVGL, registers the LittleFS FS driver and builds the UI. */
void uiInit();
/** Main UI tick, call from loop() on core 1. Handles model updates, rendering, button and GIF playback. */
void uiLoop();
