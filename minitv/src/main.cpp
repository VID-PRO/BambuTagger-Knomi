#include <Arduino.h>
#include <ArduinoOTA.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <time.h>

#include "app.h"
#include "config.h"
#include "display.h"
#include "model.h"
#include "printer.h"
#include "webserver.h"

AppConfig g_cfg;
PrinterClient g_client;
char g_preview[20] = "";
bool g_apMode = false;
bool g_wifiConnected = false;
bool g_otaActive = false;
uint32_t g_rebootAt = 0;

static uint32_t s_lastWifiRetry = 0;

static void showConnectingModel() {
  ScreenModel m;
  memset(&m, 0, sizeof(m));
  if (g_apMode) {
    PrinterStatus empty;
    memset(&empty, 0, sizeof(empty));
    LinkInfo lk{LINK_DISABLED, ""};
    modelBuild(m, g_cfg, empty, lk, true, false, "", "", millis());
  } else {
    strcpy(m.state, "wifi_connecting");
    strcpy(m.status, "WI-FI");
    strcpy(m.statusTone, "accent");
    m.busy = true;
    strcpy(m.title, "Connecting");
    strncpy(m.subtitle, g_cfg.wifiSsid, sizeof(m.subtitle) - 1);
    strcpy(m.footer, "Please wait");
  }
  displayShowModel(m, millis());
}

static void startSetupAp() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(MINITV_AP_SSID, MINITV_AP_PASS);
  g_apMode = true;
  g_wifiConnected = false;
  Serial.printf("[WiFi] hotspot '%s' (WPA2, password %s) at http://192.168.4.1\n", MINITV_AP_SSID, MINITV_AP_PASS);
}

static void startWifi() {
  WiFi.persistent(false);
  WiFi.setAutoConnect(false);
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_STA);
  WiFi.hostname(g_cfg.hostname);
  if (g_cfg.wifiSsid[0] == '\0') {
    startSetupAp();
    return;
  }
  WiFi.begin(g_cfg.wifiSsid, g_cfg.wifiPass);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - t0) < 9000UL) {
    showConnectingModel();
    delay(40);
  }
  if (WiFi.status() == WL_CONNECTED) {
    g_wifiConnected = true;
    g_apMode = false;
    Serial.printf("[WiFi] connected to '%s', IP %s\n", g_cfg.wifiSsid, WiFi.localIP().toString().c_str());
  } else {
    Serial.println("[WiFi] connection failed - starting setup hotspot");
    startSetupAp();
  }
}

// Network OTA (ArduinoOTA, TCP port 8266). The web UI offers HTTP OTA upload
// via /api/ota on port 80; both use the ESP8266 Updater and reboot into the
// new firmware.
static void startArduinoOta() {
  ArduinoOTA.setHostname(g_cfg.hostname);
  ArduinoOTA.setPort(8266);
  ArduinoOTA.onStart([]() {
    Serial.println("[OTA] network update start");
    g_otaActive = true;
    g_client.stop();
  });
  ArduinoOTA.onEnd([]() {
    Serial.println("\n[OTA] network update finished");
  });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    static uint32_t lastPct = 0;
    uint32_t pct = total ? (progress * 100U) / total : 0;
    if (pct >= lastPct + 10 && pct <= 100) {
      lastPct = pct;
      Serial.printf("[OTA] progress %u%%\n", (unsigned)pct);
    }
  });
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("[OTA] network update error %u\n", (unsigned)error);
    g_otaActive = false;
    if (g_wifiConnected) g_client.configure(g_cfg);
  });
  ArduinoOTA.begin();
  Serial.printf("[OTA] ArduinoOTA ready on port 8266 (%s)\n", g_cfg.hostname);
}

void setup() {
  Serial.begin(115200);
  delay(120);
  Serial.printf("\n=== %s %s ===\n", MINITV_NAME, MINITV_VERSION);

  configLoad(g_cfg);

  displayInit();
  displaySetConfig(g_cfg);
  ScreenModel boot;
  modelInit(boot);
  displayShowModel(boot, millis());

  startWifi();

  if (g_wifiConnected) {
    MDNS.begin(g_cfg.hostname);
    MDNS.addService("http", "tcp", 80);
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    g_client.configure(g_cfg);
    startArduinoOta();
  }

  webServerBegin();
  Serial.printf("[System] heap free %u, sketch %u\n", ESP.getFreeHeap(), ESP.getSketchSize());
}

void loop() {
  webServerLoop();
  MDNS.update();

  uint32_t now = millis();
  if (g_rebootAt && (int32_t)(now - g_rebootAt) >= 0) {
    Serial.println("[System] rebooting...");
    delay(80);
    ESP.restart();
  }

  if (g_otaActive) {
    // An OTA update is running: keep the OTA handler alive and pause printer
    // polling and display rendering so flash writes are not disturbed.
    if (g_wifiConnected) ArduinoOTA.handle();
    delay(1);
    return;
  }
  if (g_wifiConnected) ArduinoOTA.handle();

  if (!g_apMode) {
    g_wifiConnected = (WiFi.status() == WL_CONNECTED);
    if (!g_wifiConnected && (now - s_lastWifiRetry) > 10000UL && g_cfg.wifiSsid[0]) {
      s_lastWifiRetry = now;
      WiFi.disconnect();
      WiFi.begin(g_cfg.wifiSsid, g_cfg.wifiPass);
    }
    g_client.loop(g_wifiConnected, now);
  } else {
    g_wifiConnected = false;
    g_client.loop(false, now);
  }

  char ip[16] = "";
  if (g_wifiConnected) {
    strncpy(ip, WiFi.localIP().toString().c_str(), sizeof(ip) - 1);
  } else if (g_apMode) {
    strcpy(ip, "192.168.4.1");
  }

  ScreenModel m;
  modelBuild(m, g_cfg, g_client.status(), g_client.link(), g_apMode, g_wifiConnected, ip, g_preview, now);
  displayShowModel(m, now);
  delay(4);
}
