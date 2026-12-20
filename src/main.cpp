#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>

#include "config.h"
#include "display/display.h"
#include "display/ui.h"
#include "logbuf.h"
#include "net/net_manager.h"
#include "net/web_server.h"
#include "printer/camera.h"
#include "printer/thumbnail.h"
#include "state.h"
#include "storage/storage.h"
#include "version.h"
#include "web_assets.h"

void setup() {
  Serial.begin(115200);
  delay(150);
  Serial.printf("\n=== %s %s (web %s) ===\n", KNOMI_NAME, KNOMI_BUILD_VERSION, WEB_BUILD_ID);

  logInit();
  stateInit();
  LOG_I("%s %s starting", KNOMI_NAME, KNOMI_BUILD_VERSION);

  if (!storageBegin()) {
    LOG_E("Asset storage init failed - GIF reactions unavailable");
  }

  if (!displayInit()) {
    LOG_E("Display init failed");
  }

  // Initialise the WiFi driver, lwIP/TCPIP stack and netifs from the Arduino
  // setup context BEFORE the network and web tasks start using sockets.
  // WiFi.mode(WIFI_OFF) would be a no-op here (already off), so switch to STA
  // once - the network task then applies the configured AP/STA mode.
  // (Calling lwip_socket() before the TCPIP thread exists asserts with
  // "tcpip_send_msg_wait_sem ... Invalid mbox".)
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);

  uiInit();
  thumbnailInit();
  cameraInit();
  netTaskStart();
  webServerStart();

  LOG_I("Boot complete: heap free %u, PSRAM free %u, largest internal block %u", (unsigned)ESP.getFreeHeap(),
        (unsigned)ESP.getFreePsram(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
}

void loop() {
  // Core 1: UI model, LVGL rendering, animations, BOOT button handling.
  uiLoop();
  lv_timer_handler();
  delay(4);
}
