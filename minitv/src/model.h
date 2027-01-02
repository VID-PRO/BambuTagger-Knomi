#pragma once
#include <Arduino.h>
#include "config.h"
#include "printer.h"

// FaceBuddy-compatible screen model. Zero-initialised before filling so two
// models can be compared with memcmp().
struct ScreenModel {
  char state[24];        // boot, setup, wifi_connecting, printer_connecting, no_printer,
                         // idle, prepare, printing, paused, finished, error
  char status[20];       // upper-case status line (PRINTING, PAUSED, ...)
  char statusTone[10];   // accent, success, warning, danger
  char job[64];
  char plate[16];
  char eta[24];
  char layer[32];
  int progress;
  char nozzle[10];
  char bed[10];
  char chamber[10];
  char title[40];
  char subtitle[96];
  char footer[48];
  char clock[12];
  char date[24];
  char printerName[28];
  bool busy;
  bool showTemps;
  bool showJob;
  bool showClock;
};

void modelInit(ScreenModel &m);
void modelBuild(ScreenModel &m, const AppConfig &cfg, const PrinterStatus &st,
                const LinkInfo &link, bool apMode, bool wifiConnected, const char *ip,
                const char *preview, uint32_t nowMs);

// Returns true when `id` is a supported forced preview id ("" clears preview).
bool modelPreviewValid(const char *id);
const char *modelPreviewLabel(const char *id);
