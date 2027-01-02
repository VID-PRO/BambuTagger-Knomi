#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "config.h"
#include "core/screen_model.h"

struct ReactionOverride {
  bool present;
  char file[48];
  uint32_t size;
  uint16_t width;
  uint16_t height;
  uint32_t rev;
};

/** Everything shared between the UI task, network task and web task. Guard with StateGuard. */
struct RuntimeState {
  AppConfig cfg;
  uint32_t wifiGen;     // bumped when WiFi/AP settings changed
  uint32_t wifiApplyAt; // millis() timestamp before which the net task must not apply wifiGen
  uint32_t printerGen;  // bumped when printer credentials changed
  uint32_t displayGen;  // bumped when display settings changed
  NetInfo net;
  PrinterStatus printer;
  LinkState link;
  LinkError linkError;
  char linkDetail[64];
  bool otaActive;
  uint8_t otaProgress;
  char otaError[96];
  char forced[24];  // "" = live, else forced preview id
  char pendingCmd[12];
  uint32_t pendingCmdSeq;
  ScreenModel screen;
  bool screenValid;
  // Print-job preview thumbnail (RGB565 buffers owned by printer/thumbnail.cpp)
  uint32_t thumbRev;      // incremented after each decoded preview
  uint8_t thumbActive;    // active buffer index 0/1
  uint32_t thumbKeyHash;  // hash of host/job/gcode_file/plate the preview belongs to
  bool thumbValid;        // published preview belongs to the current request and is usable
  // Live camera stills (RGB565A8 buffers + JPEGs owned by printer/camera.cpp)
  uint32_t camRev;        // incremented after each decoded camera frame
  uint8_t camActive;      // active buffer index 0/1
  bool camValid;          // published camera frame belongs to the current print job
  // FaceBuddy system error flags (shown as a notice line on the display)
  bool thumbError;        // preview download failing
  bool camError;          // camera unreachable / frame fetch failing
};

void stateInit();
void stateLock();
void stateUnlock();
RuntimeState &stateRaw();

struct StateGuard {
  StateGuard() { stateLock(); }
  ~StateGuard() { stateUnlock(); }
  StateGuard(const StateGuard &) = delete;
  StateGuard &operator=(const StateGuard &) = delete;
};

void stateCopyConfig(AppConfig &out);
void stateCopyNet(NetInfo &out);
void stateCopyPrinter(PrinterStatus &out);
void stateCopyScreen(ScreenModel &out);
