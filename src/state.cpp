#include "state.h"
#include <string.h>

static RuntimeState s_state;
static SemaphoreHandle_t s_mutex = nullptr;

void stateInit() {
  if (!s_mutex) s_mutex = xSemaphoreCreateMutex();
  memset(&s_state, 0, sizeof(s_state));
  configLoad(s_state.cfg);
  strcpy(s_state.net.hostname, s_state.cfg.wifi.hostname);
  strcpy(s_state.net.apSsid, s_state.cfg.wifi.apSsid);
  strcpy(s_state.net.apIp, s_state.cfg.wifi.apIp);
  s_state.link = LinkState::Disabled;
  s_state.linkError = LinkError::None;
  screenModelInit(s_state.screen);
}

void stateLock() {
  if (!s_mutex) s_mutex = xSemaphoreCreateMutex();
  xSemaphoreTake(s_mutex, portMAX_DELAY);
}

void stateUnlock() { xSemaphoreGive(s_mutex); }

RuntimeState &stateRaw() { return s_state; }

void stateCopyConfig(AppConfig &out) {
  StateGuard g;
  out = s_state.cfg;
}

void stateCopyNet(NetInfo &out) {
  StateGuard g;
  out = s_state.net;
}

void stateCopyPrinter(PrinterStatus &out) {
  StateGuard g;
  out = s_state.printer;
}

void stateCopyScreen(ScreenModel &out) {
  StateGuard g;
  out = s_state.screen;
}
