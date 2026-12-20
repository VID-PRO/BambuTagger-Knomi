#include "webserver.h"

#include <ArduinoJson.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <Updater.h>
#include <string.h>

#include "app.h"
#include "display.h"
#include "model.h"
#include "web_ui.h"

static ESP8266WebServer s_server(80);

static void copyStr(char *dst, size_t dstLen, const char *src) {
  if (!dst || dstLen == 0) return;
  if (!src) src = "";
  strncpy(dst, src, dstLen - 1);
  dst[dstLen - 1] = '\0';
}

static void sendJson(int code, JsonDocument &doc) {
  String out;
  serializeJson(doc, out);
  s_server.send(code, "application/json; charset=utf-8", out);
}

static void sendError(int code, const char *msg) {
  JsonDocument doc;
  doc["ok"] = false;
  doc["error"] = msg;
  sendJson(code, doc);
}

static const char *linkStateName(LinkState s) {
  switch (s) {
    case LINK_CONNECTING: return "connecting";
    case LINK_CONNECTED: return "connected";
    case LINK_ERROR: return "error";
    default: return "disabled";
  }
}

static void handleRoot() {
  s_server.sendHeader("Content-Encoding", "gzip");
  s_server.sendHeader("Cache-Control", "no-cache");
  s_server.send_P(200, "text/html; charset=utf-8",
                  reinterpret_cast<const char *>(WEB_UI_GZ), WEB_UI_GZ_LEN);
}

static void handleApiStatus() {
  ScreenModel m;
  uint32_t now = millis();
  char ip[16];
  if (g_apMode) copyStr(ip, sizeof(ip), "192.168.4.1");
  else if (g_wifiConnected) copyStr(ip, sizeof(ip), WiFi.localIP().toString().c_str());
  else ip[0] = '\0';
  modelBuild(m, g_cfg, g_client.status(), g_client.link(), g_apMode, g_wifiConnected, ip, g_preview, now);

  JsonDocument doc;
  JsonObject dev = doc["device"].to<JsonObject>();
  dev["name"] = MINITV_NAME;
  dev["version"] = MINITV_VERSION;
  dev["hostname"] = g_cfg.hostname;
  dev["ip"] = ip;
  dev["wifi"] = g_wifiConnected;
  dev["ap"] = g_apMode;
  dev["rssi"] = g_wifiConnected ? WiFi.RSSI() : 0;
  dev["heap"] = ESP.getFreeHeap();
  dev["uptime"] = now / 1000UL;

  const LinkInfo &lk = g_client.link();
  JsonObject link = doc["link"].to<JsonObject>();
  link["state"] = linkStateName(lk.state);
  link["detail"] = lk.detail;

  doc["preview"] = g_preview;

  JsonObject mo = doc["model"].to<JsonObject>();
  mo["state"] = m.state;
  mo["status"] = m.status;
  mo["statusTone"] = m.statusTone;
  mo["job"] = m.job;
  mo["plate"] = m.plate;
  mo["eta"] = m.eta;
  mo["layer"] = m.layer;
  mo["progress"] = m.progress;
  mo["nozzle"] = m.nozzle;
  mo["bed"] = m.bed;
  mo["chamber"] = m.chamber;
  mo["title"] = m.title;
  mo["subtitle"] = m.subtitle;
  mo["footer"] = m.footer;
  mo["clock"] = m.clock;
  mo["date"] = m.date;
  mo["printerName"] = m.printerName;
  mo["busy"] = m.busy;
  mo["showTemps"] = m.showTemps;
  mo["showJob"] = m.showJob;
  mo["showClock"] = m.showClock;

  sendJson(200, doc);
}

static void handleApiConfigGet() {
  JsonDocument doc;
  doc["wifiSsid"] = g_cfg.wifiSsid;
  doc["wifiPassSet"] = g_cfg.wifiPass[0] != '\0';
  doc["hostname"] = g_cfg.hostname;
  doc["printerHost"] = g_cfg.printerHost;
  doc["printerSerial"] = g_cfg.printerSerial;
  doc["printerAccessCode"] = g_cfg.printerAccessCode;
  doc["printerName"] = g_cfg.printerName;
  doc["theme"] = g_cfg.theme;
  doc["accentOverride"] = g_cfg.accentOverride;
  doc["brightness"] = g_cfg.brightness;
  doc["rotation"] = g_cfg.rotation;
  doc["showClock"] = g_cfg.showClock != 0;
  doc["use24h"] = g_cfg.use24h != 0;
  doc["showTemps"] = g_cfg.showTemps != 0;
  doc["showJob"] = g_cfg.showJob != 0;
  doc["utcOffsetMin"] = g_cfg.utcOffsetMin;
  sendJson(200, doc);
}

static void readStr(JsonDocument &doc, const char *key, char *dst, size_t dstLen) {
  if (!doc[key].isNull()) copyStr(dst, dstLen, doc[key].as<const char *>());
}

static void handleApiConfigPost() {
  JsonDocument doc;
  if (deserializeJson(doc, s_server.arg("plain"))) {
    sendError(400, "Ungültige Anfrage.");
    return;
  }
  AppConfig nc = g_cfg;
  readStr(doc, "wifiSsid", nc.wifiSsid, sizeof(nc.wifiSsid));
  if (!doc["wifiPass"].isNull()) {
    const char *p = doc["wifiPass"].as<const char *>();
    if (p && p[0]) copyStr(nc.wifiPass, sizeof(nc.wifiPass), p);
  }
  readStr(doc, "hostname", nc.hostname, sizeof(nc.hostname));
  readStr(doc, "printerHost", nc.printerHost, sizeof(nc.printerHost));
  readStr(doc, "printerSerial", nc.printerSerial, sizeof(nc.printerSerial));
  readStr(doc, "printerAccessCode", nc.printerAccessCode, sizeof(nc.printerAccessCode));
  readStr(doc, "printerName", nc.printerName, sizeof(nc.printerName));
  readStr(doc, "theme", nc.theme, sizeof(nc.theme));
  readStr(doc, "accentOverride", nc.accentOverride, sizeof(nc.accentOverride));
  if (!doc["brightness"].isNull()) nc.brightness = (uint8_t)doc["brightness"].as<int>();
  if (!doc["rotation"].isNull()) nc.rotation = (uint16_t)doc["rotation"].as<int>();
  if (!doc["showClock"].isNull()) nc.showClock = doc["showClock"].as<bool>() ? 1 : 0;
  if (!doc["use24h"].isNull()) nc.use24h = doc["use24h"].as<bool>() ? 1 : 0;
  if (!doc["showTemps"].isNull()) nc.showTemps = doc["showTemps"].as<bool>() ? 1 : 0;
  if (!doc["showJob"].isNull()) nc.showJob = doc["showJob"].as<bool>() ? 1 : 0;
  if (!doc["utcOffsetMin"].isNull()) nc.utcOffsetMin = (int16_t)doc["utcOffsetMin"].as<int>();
  configSanitize(nc);

  // Network or printer credentials changed? -> reboot so WiFi/MQTT apply cleanly.
  bool needReboot =
      strcmp(nc.wifiSsid, g_cfg.wifiSsid) != 0 ||
      strcmp(nc.wifiPass, g_cfg.wifiPass) != 0 ||
      strcmp(nc.hostname, g_cfg.hostname) != 0 ||
      strcmp(nc.printerHost, g_cfg.printerHost) != 0 ||
      strcmp(nc.printerSerial, g_cfg.printerSerial) != 0 ||
      strcmp(nc.printerAccessCode, g_cfg.printerAccessCode) != 0;

  if (!configSave(nc)) {
    sendError(500, "Speichern fehlgeschlagen.");
    return;
  }
  g_cfg = nc;
  if (needReboot) {
    g_rebootAt = millis() + 900;
  } else {
    displaySetConfig(g_cfg);
  }

  JsonDocument resp;
  resp["ok"] = true;
  resp["reboot"] = needReboot;
  sendJson(200, resp);
}

static void handleApiPreview() {
  JsonDocument doc;
  if (deserializeJson(doc, s_server.arg("plain"))) {
    sendError(400, "Ungültige Anfrage.");
    return;
  }
  const char *state = doc["state"] | "";
  if (!modelPreviewValid(state)) {
    sendError(400, "Unbekannter Vorschaustatus.");
    return;
  }
  copyStr(g_preview, sizeof(g_preview), state);
  JsonDocument resp;
  resp["ok"] = true;
  sendJson(200, resp);
}

static void handleApiReboot() {
  JsonDocument resp;
  resp["ok"] = true;
  sendJson(200, resp);
  g_rebootAt = millis() + 800;
}

static void handleApiReset() {
  AppConfig defaults;
  configDefaults(defaults);
  configSave(defaults);
  g_cfg = defaults;
  JsonDocument resp;
  resp["ok"] = true;
  sendJson(200, resp);
  g_rebootAt = millis() + 900;
}

static void handleNotFound() {
  if (s_server.method() == HTTP_GET && !s_server.uri().startsWith("/api/")) {
    handleRoot();
    return;
  }
  sendError(404, "Nicht gefunden.");
}

// ─────────────────────────── OTA firmware update ───────────────────────────
// The running firmware is streamed straight into flash via the ESP8266
// Updater. The current sketch is replaced on the next boot by eboot.
static bool s_otaUploadOk = false;
static uint32_t s_otaSize = 0;
static char s_otaError[96] = "";

static void setOtaError() {
  String err = Update.getErrorString();
  err.trim();
  if (!err.length()) err = "Update fehlgeschlagen.";
  copyStr(s_otaError, sizeof(s_otaError), err.c_str());
  Serial.printf("[OTA] error: %s\n", s_otaError);
}

static void handleOtaUpload() {
  HTTPUpload &upload = s_server.upload();

  if (upload.status == UPLOAD_FILE_START) {
    s_otaUploadOk = false;
    s_otaSize = 0;
    s_otaError[0] = '\0';
    g_otaActive = true;
    g_client.stop();  // free TLS/MQTT buffers during the update
    Serial.printf("[OTA] HTTP upload start: %s\n", upload.filename.c_str());
    uint32_t maxSketchSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
    if (!Update.begin(maxSketchSpace, U_FLASH)) setOtaError();
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!s_otaError[0]) {
      if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) setOtaError();
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (!s_otaError[0]) {
      if (Update.end(true)) {
        s_otaUploadOk = true;
        s_otaSize = upload.totalSize;
        Serial.printf("[OTA] HTTP upload ok: %u bytes\n", (unsigned)upload.totalSize);
      } else {
        setOtaError();
      }
    }
    if (!s_otaUploadOk) {
      Update.end();
      g_otaActive = false;
      if (g_wifiConnected) g_client.configure(g_cfg);
    }
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    Update.end();
    s_otaError[0] = '\0';
    copyStr(s_otaError, sizeof(s_otaError), "Upload abgebrochen.");
    Serial.println("[OTA] HTTP upload aborted");
    g_otaActive = false;
    if (g_wifiConnected) g_client.configure(g_cfg);
  }
  esp_yield();
}

static void handleOtaPost() {
  JsonDocument resp;
  if (s_otaUploadOk) {
    resp["ok"] = true;
    resp["reboot"] = true;
    resp["size"] = s_otaSize;
    sendJson(200, resp);
    g_otaActive = true;
    g_rebootAt = millis() + 1500;
    Serial.println("[OTA] restarting into new firmware...");
  } else {
    sendError(400, s_otaError[0] ? s_otaError : "Keine Firmware-Datei empfangen.");
  }
}

void webServerBegin() {
  s_server.on("/", HTTP_GET, handleRoot);
  s_server.on("/index.html", HTTP_GET, handleRoot);
  s_server.on("/favicon.ico", HTTP_GET, []() { s_server.send(204, "text/plain", ""); });
  s_server.on("/api/status", HTTP_GET, handleApiStatus);
  s_server.on("/api/config", HTTP_GET, handleApiConfigGet);
  s_server.on("/api/config", HTTP_POST, handleApiConfigPost);
  s_server.on("/api/preview", HTTP_POST, handleApiPreview);
  s_server.on("/api/reboot", HTTP_POST, handleApiReboot);
  s_server.on("/api/reset", HTTP_POST, handleApiReset);
  s_server.on("/api/ota", HTTP_POST, handleOtaPost, handleOtaUpload);
  s_server.onNotFound(handleNotFound);
  s_server.begin();
}

void webServerLoop() {
  s_server.handleClient();
}
