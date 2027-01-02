#include "web_server.h"

#include <ArduinoJson.h>
#include <DNSServer.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "config.h"
#include "core/screen_model.h"
#include "logbuf.h"
#include "printer/camera.h"
#include "printer/discovery.h"
#include "state.h"
#include "storage/storage.h"
#include "version.h"
#include "web_assets.h"

namespace {

WebServer server(80);
DNSServer s_dns;
TaskHandle_t s_task = nullptr;
volatile uint32_t s_rebootAt = 0;
bool s_dnsStarted = false;
IPAddress s_dnsIp;

// ---- upload state (single web task -> no locking needed) --------------------

struct GifUpload {
  int slot = -1;
  char displayName[48] = "";
  File file;
  bool fileOpen = false;
  bool headerDone = false;
  uint8_t headerBuf[10] = {0};
  size_t headerLen = 0;
  size_t size = 0;
  size_t width = 0;
  size_t height = 0;
  char error[96] = "";
  bool completed = false;
  bool ok = false;
} s_gifUp;

struct OtaUpload {
  bool active = false;
  bool completed = false;
  bool ok = false;
  bool failed = false;
  char error[96] = "";
  size_t written = 0;
  size_t total = 0;
} s_otaUp;

// ---- helpers ---------------------------------------------------------------

void scheduleReboot(uint32_t delayMs) {
  s_rebootAt = millis() + delayMs;
  if (s_rebootAt == 0) s_rebootAt = 1;
}

void addCommonHeaders() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

void sendJson(int code, const JsonDocument &doc) {
  String out;
  serializeJson(doc, out);
  addCommonHeaders();
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json; charset=utf-8", out);
}

void sendError(int code, const char *msg) {
  JsonDocument doc;
  doc["error"] = msg ? msg : "Fehler";
  sendJson(code, doc);
}

bool readJsonBody(JsonDocument &doc, String &err) {
  if (!server.hasArg("plain")) {
    err = "Leerer Request-Body";
    return false;
  }
  DeserializationError e = deserializeJson(doc, server.arg("plain"));
  if (e) {
    err = "Ungültiges JSON";
    return false;
  }
  return true;
}

void fillConfigJson(const AppConfig &cfg, JsonDocument &doc) {
  JsonObject root = doc.to<JsonObject>();
  JsonObject d = root["display"].to<JsonObject>();
  d["theme"] = cfg.display.theme;
  d["accentOverride"] = cfg.display.accentOverride;
  d["brightness"] = cfg.display.brightness;
  d["dimAfterSec"] = cfg.display.dimAfterSec;
  d["rotation"] = cfg.display.rotation;
  d["showClock"] = cfg.display.showClock;
  d["use24h"] = cfg.display.use24h;
  d["showTemps"] = cfg.display.showTemps;
  d["showJob"] = cfg.display.showJob;
  d["tzOffsetMin"] = cfg.display.tzOffsetMin;
  d["reactionMode"] = reactionModeName(cfg.display.reactionMode);
  d["reactionSeconds"] = cfg.display.reactionSeconds;

  JsonObject p = root["printer"].to<JsonObject>();
  p["host"] = cfg.printer.host;
  p["serial"] = cfg.printer.serial;
  p["name"] = cfg.printer.name;
  p["previewHost"] = cfg.printer.previewHost;
  p["accessCodeSet"] = cfg.printer.accessCode[0] != '\0';

  JsonObject w = root["wifi"].to<JsonObject>();
  w["ssid"] = cfg.wifi.ssid;
  w["passSet"] = cfg.wifi.pass[0] != '\0';
  w["hostname"] = cfg.wifi.hostname;
  w["apAlwaysOn"] = cfg.wifi.apAlwaysOn;
  w["apSsid"] = cfg.wifi.apSsid;
  w["apPassSet"] = cfg.wifi.apPass[0] != '\0';
  w["apIp"] = cfg.wifi.apIp;
}

void addMetaJson(JsonObject o) {
  o["name"] = "BambuTagger-FaceBuddy";
  o["version"] = KNOMI_BUILD_VERSION;
  o["build"] = String(__DATE__) + " " + __TIME__;
  char chip[56];
  snprintf(chip, sizeof(chip), "%s rev %d", ESP.getChipModel(), (int)ESP.getChipRevision());
  o["chip"] = String(chip);  // String(...) copies into the JSON document pool
  uint64_t mac = ESP.getEfuseMac();
  char macStr[18];
  snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X", (unsigned)((mac >> 40) & 0xFF), (unsigned)((mac >> 32) & 0xFF),
           (unsigned)((mac >> 24) & 0xFF), (unsigned)((mac >> 16) & 0xFF), (unsigned)((mac >> 8) & 0xFF), (unsigned)(mac & 0xFF));
  o["mac"] = String(macStr);
  o["uptimeSec"] = millis() / 1000UL;
  o["heapFree"] = ESP.getFreeHeap();
  o["heapTotal"] = ESP.getHeapSize();
  o["psramFree"] = ESP.getFreePsram();
  o["psramTotal"] = ESP.getPsramSize();
  uint32_t sketch = ESP.getSketchSize();
  o["flashUsed"] = sketch;
  o["flashTotal"] = sketch + ESP.getFreeSketchSpace();
}

const char *networkModeName(const NetInfo &net) {
  if (net.staConnected) return net.apActive ? "ap_sta" : "sta";
  return net.apActive ? "ap" : "offline";
}

// NOTE: All structs below are locals of this function and ArduinoJson stores
// `const char*` values by reference (zero-copy). Therefore the document MUST be
// serialised and sent from within this function while the locals are alive.
void fillStatusJson(JsonDocument &doc) {
  AppConfig cfg;
  NetInfo net;
  PrinterStatus pr;
  LinkState link;
  LinkError lerr;
  char detail[64];
  bool otaActive;
  uint8_t otaPct;
  char otaErr[96];
  char forced[24];
  ScreenModel screen;
  uint32_t thumbRev;
  bool thumbValid;
  uint32_t camRev;
  bool camValid;
  {
    StateGuard g;
    RuntimeState &s = stateRaw();
    cfg = s.cfg;
    net = s.net;
    pr = s.printer;
    link = s.link;
    lerr = s.linkError;
    strlcpy(detail, s.linkDetail, sizeof(detail));
    otaActive = s.otaActive;
    otaPct = s.otaProgress;
    strlcpy(otaErr, s.otaError, sizeof(otaErr));
    strlcpy(forced, s.forced, sizeof(forced));
    screen = s.screen;
    thumbRev = s.thumbRev;
    thumbValid = s.thumbValid;
    camRev = s.camRev;
    camValid = s.camValid;
  }

  JsonObject root = doc.to<JsonObject>();
  addMetaJson(root["meta"].to<JsonObject>());

  JsonObject n = root["network"].to<JsonObject>();
  n["mode"] = networkModeName(net);
  n["staConnected"] = net.staConnected;
  n["ssid"] = net.ssid;
  n["ip"] = net.ip;
  n["rssi"] = net.rssi;
  n["hostname"] = net.hostname;
  n["apActive"] = net.apActive;
  n["apSsid"] = net.apSsid;
  n["apIp"] = net.apIp;
  n["apClients"] = net.apClients;

  JsonObject p = root["printer"].to<JsonObject>();
  p["configured"] = cfg.printer.host[0] && cfg.printer.serial[0];
  p["link"] = linkStateName(link);
  p["error"] = linkErrorName(lerr);
  p["errorDetail"] = detail;
  p["host"] = cfg.printer.host;
  p["serial"] = cfg.printer.serial;
  p["name"] = cfg.printer.name;
  p["state"] = pr.state;
  p["stgCur"] = pr.stgCur;
  p["progress"] = pr.progress;
  p["remainingMin"] = pr.remainingMin;
  p["layerCur"] = pr.layerCur;
  p["layerTotal"] = pr.layerTotal;
  p["job"] = pr.job;
  p["nozzle"] = pr.nozzle;
  p["nozzleTarget"] = pr.nozzleTarget;
  p["bed"] = pr.bed;
  p["bedTarget"] = pr.bedTarget;
  p["chamber"] = pr.chamber;
  p["speedPct"] = pr.speedPct;
  p["wifiSignal"] = pr.wifiSignal;
  p["hmsCount"] = pr.hmsCount;
  p["hmsCode"] = pr.hmsCode;
  p["hmsMsg"] = pr.hmsMsg;
  JsonArray ams = p["ams"].to<JsonArray>();
  for (int i = 0; i < 4; i++) {
    JsonObject a = ams.add<JsonObject>();
    a["id"] = i;
    a["present"] = pr.ams[i].present;
    a["type"] = pr.ams[i].type[0] ? pr.ams[i].type : "—";
    a["color"] = pr.ams[i].color[0] ? pr.ams[i].color : "#3A3F3D";
    a["remain"] = (int)pr.ams[i].remain;
  }
  p["updatedAgoSec"] = pr.hasData ? (millis() - pr.lastUpdateMs) / 1000UL : 0;
  p["msgCount"] = pr.msgCount;

  JsonObject sc = root["screen"].to<JsonObject>();
  sc["state"] = screen.state;
  sc["reaction"] = screen.reaction;
  sc["gif"] = screen.gif;
  sc["busy"] = screen.busy;
  sc["status"] = screen.status;
  sc["statusTone"] = screen.statusTone;
  sc["clock"] = screen.clock;
  sc["date"] = screen.date;
  sc["printerName"] = screen.printerName;
  sc["job"] = screen.job;
  sc["plate"] = screen.plate;
  sc["progress"] = screen.progress;
  sc["eta"] = screen.eta;
  sc["layer"] = screen.layer;
  sc["nozzle"] = screen.nozzle;
  sc["bed"] = screen.bed;
  sc["chamber"] = screen.chamber;
  sc["title"] = screen.title;
  sc["subtitle"] = screen.subtitle;
  sc["footer"] = screen.footer;
  sc["notice"] = screen.notice;
  if (screen.qr.size > 0 && screen.qr.size <= 41) {
    JsonArray qr = sc["qr"].to<JsonArray>();
    const int n = screen.qr.size;
    for (int r = 0; r < n; r++) {
      char row[42];
      for (int c = 0; c < n; c++) row[c] = (screen.qr.rows[r][c >> 3] & (1u << (c & 7))) ? '1' : '0';
      row[n] = '\0';
      qr.add(String(row));  // copy into the pool - local buffer would dangle
    }
  } else {
    sc["qr"] = nullptr;
  }
  sc["otaProgress"] = screen.otaProgress;
  sc["showTemps"] = screen.showTemps;
  sc["showJob"] = screen.showJob;
  sc["showClock"] = screen.showClock;
  sc["forced"] = screen.forced[0] ? screen.forced : nullptr;

  JsonObject r = root["reactions"].to<JsonObject>();
  r["mode"] = reactionModeName(cfg.display.reactionMode);
  r["seconds"] = cfg.display.reactionSeconds;
  r["activeSlot"] = screen.reaction;
  r["usedBytes"] = storageUsedBytes();
  r["budgetBytes"] = UI_GIF_TOTAL_BYTES;
  r["maxFileBytes"] = UI_GIF_MAX_FILE_BYTES;
  storageOverridesToJson(r["overrides"].to<JsonObject>());

  JsonObject ota = root["ota"].to<JsonObject>();
  ota["active"] = otaActive;
  ota["progress"] = otaPct;
  ota["error"] = otaErr;

  root["preview"] = forced[0] ? forced : nullptr;
  root["nowMs"] = millis();
  root["thumbRev"] = thumbRev;
  root["thumbValid"] = thumbValid;
  root["camRev"] = camRev;
  root["camValid"] = camValid;

  sendJson(200, doc);
}

// ---- asset serving ---------------------------------------------------------

void serveAsset(const WebAsset *asset) {
  addCommonHeaders();
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Vary", "Accept-Encoding");
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, asset->content_type, (const char *)asset->data, asset->length);
}

bool isCaptiveProbe(const String &uri) {
  static const char *probes[] = {"/generate_204", "/gen_204", "/hotspot-detect.html", "/library/test/success.html",
                                 "/connecttest.txt", "/ncsi.txt", "/fwlink", "/redirect", "/canonical.html",
                                 "/success.txt", "/mobile/status.php"};
  for (const char *p : probes) {
    if (uri == p) return true;
  }
  return false;
}

// ---- API: meta / status / config / logs -------------------------------------

void handleMeta() {
  JsonDocument doc;
  JsonObject o = doc.to<JsonObject>();
  addMetaJson(o);
  sendJson(200, doc);
}

void handleStatus() {
  JsonDocument doc;
  fillStatusJson(doc);  // serialises and sends while local copies are alive
}

void handleGetConfig() {
  AppConfig cfg;
  stateCopyConfig(cfg);
  JsonDocument doc;
  fillConfigJson(cfg, doc);
  sendJson(200, doc);
}

void handleLogs() {
  const size_t maxRecs = 160;
  // Heap-allocated in PSRAM (21 KB) instead of a static internal-DRAM array.
  LogRecord *recs = (LogRecord *)heap_caps_malloc(sizeof(LogRecord) * maxRecs, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!recs) recs = (LogRecord *)malloc(sizeof(LogRecord) * maxRecs);
  if (!recs) return sendError(500, "Nicht genügend Speicher für das Protokoll.");
  size_t n = logSnapshot(recs, maxRecs);
  JsonDocument doc;
  JsonArray lines = doc["lines"].to<JsonArray>();
  for (size_t i = 0; i < n; i++) {
    JsonObject l = lines.add<JsonObject>();
    l["t"] = (double)recs[i].ms / 1000.0;
    char lvl[2] = {recs[i].level, 0};
    l["level"] = lvl;
    l["msg"] = String(recs[i].msg);  // copy into the JSON pool before freeing recs
  }
  free(recs);
  sendJson(200, doc);
}

void handlePutDisplay() {
  JsonDocument body;
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  if (!body.is<JsonObject>()) return sendError(400, "Ungültiger Request");

  AppConfig cfg;
  stateCopyConfig(cfg);
  DisplayConfig &d = cfg.display;
  JsonObject o = body.as<JsonObject>();

  if (o["theme"].is<const char *>()) {
    const char *theme = o["theme"];
    bool found = false;
    for (size_t i = 0; i < UI_THEME_COUNT; i++) {
      if (strcmp(UI_THEMES[i].id, theme) == 0) {
        found = true;
        break;
      }
    }
    if (!found) return sendError(400, "Unbekanntes Design");
    strlcpy(d.theme, theme, sizeof(d.theme));
  }
  if (o["accentOverride"].is<const char *>()) {
    const char *acc = o["accentOverride"];
    if (acc[0] == '\0') {
      d.accentOverride[0] = '\0';
    } else {
      uint32_t rgb = 0;
      if (!parseAccentHex(acc, rgb)) return sendError(400, "Ungültige Akzentfarbe (erwartet #RRGGBB)");
      strlcpy(d.accentOverride, acc, sizeof(d.accentOverride));
      for (char *p = d.accentOverride; *p; p++) {
        if (*p >= 'a' && *p <= 'f') *p = (char)(*p - 'a' + 'A');
      }
    }
  }
  if (o["brightness"].is<int>()) d.brightness = (uint8_t)o["brightness"].as<int>();
  if (o["dimAfterSec"].is<int>()) d.dimAfterSec = (uint16_t)o["dimAfterSec"].as<int>();
  if (o["rotation"].is<int>()) d.rotation = (uint16_t)o["rotation"].as<int>();
  if (o["showClock"].is<bool>()) d.showClock = o["showClock"].as<bool>();
  if (o["use24h"].is<bool>()) d.use24h = o["use24h"].as<bool>();
  if (o["showTemps"].is<bool>()) d.showTemps = o["showTemps"].as<bool>();
  if (o["showJob"].is<bool>()) d.showJob = o["showJob"].as<bool>();
  if (o["tzOffsetMin"].is<int>()) d.tzOffsetMin = (int16_t)o["tzOffsetMin"].as<int>();
  if (o["reactionMode"].is<const char *>()) d.reactionMode = reactionModeFromName(o["reactionMode"]);
  if (o["reactionSeconds"].is<int>()) d.reactionSeconds = (uint8_t)o["reactionSeconds"].as<int>();

  configSanitize(cfg);
  configSave(cfg);
  {
    StateGuard g;
    stateRaw().cfg.display = cfg.display;
    stateRaw().displayGen++;
  }
  LOG_I("Display config updated (theme=%s, brightness=%u)", cfg.display.theme, cfg.display.brightness);
  JsonDocument resp;
  fillConfigJson(cfg, resp);
  sendJson(200, resp);
}

void handlePutPrinter() {
  JsonDocument body;
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  if (!body.is<JsonObject>()) return sendError(400, "Ungültiger Request");

  const char *host = body["host"] | "";
  const char *serial = body["serial"] | "";
  const char *name = body["name"] | "";
  const char *code = body["accessCode"] | "";
  const char *previewHost = body["previewHost"] | "";

  if (host[0] == '\0') return sendError(400, "Bitte IP-Adresse oder Hostname angeben.");
  if (strlen(host) >= 40 || strchr(host, ' ') != nullptr) return sendError(400, "Ungültiger Hostname / ungültige IP-Adresse.");
  if (strlen(previewHost) >= 40 || strchr(previewHost, ' ') != nullptr) return sendError(400, "Ungültige Vorschau-IP-Adresse.");
  if (serial[0] == '\0') return sendError(400, "Bitte die Seriennummer des Druckers angeben.");
  if (strlen(serial) >= 32) return sendError(400, "Seriennummer ist zu lang.");
  if (strlen(name) >= 24) return sendError(400, "Anzeigename ist zu lang (max. 23 Zeichen).");
  if (code[0] != '\0' && (strlen(code) > 32 || strlen(code) < 4)) return sendError(400, "Ungültiger Zugangscode.");

  AppConfig cfg;
  stateCopyConfig(cfg);
  strlcpy(cfg.printer.host, host, sizeof(cfg.printer.host));
  strlcpy(cfg.printer.serial, serial, sizeof(cfg.printer.serial));
  for (char *p = cfg.printer.serial; *p; p++) {
    if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 'a' + 'A');
  }
  strlcpy(cfg.printer.name, name, sizeof(cfg.printer.name));
  if (body["previewHost"].is<const char *>()) strlcpy(cfg.printer.previewHost, previewHost, sizeof(cfg.printer.previewHost));
  if (code[0] != '\0') strlcpy(cfg.printer.accessCode, code, sizeof(cfg.printer.accessCode));
  configSanitize(cfg);
  configSave(cfg);
  {
    StateGuard g;
    stateRaw().cfg.printer = cfg.printer;
    stateRaw().printerGen++;
  }
  LOG_I("Printer config updated: %s (%s)", cfg.printer.host, cfg.printer.serial);
  JsonDocument resp, cfgDoc;
  fillConfigJson(cfg, cfgDoc);
  resp["config"] = cfgDoc;
  resp["rebootRequired"] = false;
  sendJson(200, resp);
}

void handlePutWifi() {
  JsonDocument body;
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  if (!body.is<JsonObject>()) return sendError(400, "Ungültiger Request");

  AppConfig cfg;
  stateCopyConfig(cfg);
  bool wifiChanged = false;
  bool rebootRequired = false;

  if (body["ssid"].is<const char *>()) {
    const char *ssid = body["ssid"];
    if (ssid[0] == '\0') return sendError(400, "Bitte ein WLAN auswählen oder den Namen eingeben.");
    if (strlen(ssid) > 32) return sendError(400, "Der WLAN-Name darf maximal 32 Zeichen lang sein.");
    if (strcmp(cfg.wifi.ssid, ssid) != 0) {
      strlcpy(cfg.wifi.ssid, ssid, sizeof(cfg.wifi.ssid));
      wifiChanged = true;
    }
  }
  if (body["pass"].is<const char *>()) {
    const char *pass = body["pass"];
    if (pass[0] != '\0') {
      if (strlen(pass) > 64) return sendError(400, "Das WLAN-Passwort ist zu lang.");
      if (strcmp(cfg.wifi.pass, pass) != 0) {
        strlcpy(cfg.wifi.pass, pass, sizeof(cfg.wifi.pass));
        wifiChanged = true;
      }
    }
  }
  if (body["hostname"].is<const char *>()) {
    const char *hn = body["hostname"];
    if (hn[0] != '\0' && strcmp(cfg.wifi.hostname, hn) != 0) {
      if (!validHostname(hn)) {
        return sendError(400, "Ungültiger Hostname: 3–32 Zeichen, nur Buchstaben, Ziffern und Bindestriche, Beginn mit einem Buchstaben.");
      }
      strlcpy(cfg.wifi.hostname, hn, sizeof(cfg.wifi.hostname));
      for (char *p = cfg.wifi.hostname; *p; p++) {
        if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
      }
      rebootRequired = true;
    }
  }
  if (cfg.wifi.ssid[0] == '\0') return sendError(400, "Bitte ein WLAN auswählen.");

  configSanitize(cfg);
  configSave(cfg);
  {
    StateGuard g;
    stateRaw().cfg.wifi = cfg.wifi;
    if (wifiChanged) {
      stateRaw().wifiGen++;
      stateRaw().wifiApplyAt = millis() + 500;
    }
  }
  LOG_I("WiFi config updated (ssid=%s, reboot=%d)", cfg.wifi.ssid, rebootRequired ? 1 : 0);
  if (rebootRequired) scheduleReboot(900);

  JsonDocument resp, cfgDoc;
  fillConfigJson(cfg, cfgDoc);
  resp["config"] = cfgDoc;
  resp["rebootRequired"] = rebootRequired;
  sendJson(200, resp);
}

void handlePutAp() {
  JsonDocument body;
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  if (!body.is<JsonObject>()) return sendError(400, "Ungültiger Request");

  AppConfig cfg;
  stateCopyConfig(cfg);

  if (body["apAlwaysOn"].is<bool>()) cfg.wifi.apAlwaysOn = body["apAlwaysOn"].as<bool>();
  if (body["apSsid"].is<const char *>()) {
    const char *apSsid = body["apSsid"];
    size_t len = strlen(apSsid);
    if (len < 8 || len > 32) return sendError(400, "Der Hotspot-Name muss 8–32 Zeichen lang sein.");
    strlcpy(cfg.wifi.apSsid, apSsid, sizeof(cfg.wifi.apSsid));
  }
  if (body["apPass"].is<const char *>()) {
    const char *apPass = body["apPass"];
    if (apPass[0] != '\0') {
      size_t len = strlen(apPass);
      if (len < 8 || len > 64) return sendError(400, "Das Hotspot-Passwort muss 8–64 Zeichen lang sein.");
      strlcpy(cfg.wifi.apPass, apPass, sizeof(cfg.wifi.apPass));
    }
  }
  if (body["apIp"].is<const char *>()) {
    const char *apIp = body["apIp"];
    if (!validIpv4(apIp)) return sendError(400, "Bitte eine gültige IPv4-Adresse für den Hotspot angeben.");
    strlcpy(cfg.wifi.apIp, apIp, sizeof(cfg.wifi.apIp));
  }
  configSanitize(cfg);
  configSave(cfg);
  {
    StateGuard g;
    stateRaw().cfg.wifi = cfg.wifi;
    stateRaw().wifiGen++;
    stateRaw().wifiApplyAt = millis() + 700;
  }
  LOG_I("Hotspot config updated (ssid=%s, ip=%s, alwaysOn=%d) - rebooting", cfg.wifi.apSsid, cfg.wifi.apIp, cfg.wifi.apAlwaysOn ? 1 : 0);
  scheduleReboot(1100);

  JsonDocument resp, cfgDoc;
  fillConfigJson(cfg, cfgDoc);
  resp["config"] = cfgDoc;
  resp["rebootRequired"] = true;
  sendJson(200, resp);
}

// ---- API: scanning / printer commands / preview -----------------------------

struct WifiScanItem {
  char ssid[33];
  int rssi;
  int auth;
  int channel;
};

void handleWifiScan() {
  JsonDocument doc;
  JsonArray arr = doc["networks"].to<JsonArray>();
  // Scanning while connected works in STA and AP+STA mode.
  int n = WiFi.scanNetworks(false, true);
  WifiScanItem items[32];
  size_t count = 0;
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.length() == 0 || ssid.length() > 32) continue;
    int rssi = WiFi.RSSI(i);
    int found = -1;
    for (size_t k = 0; k < count; k++) {
      if (strcmp(items[k].ssid, ssid.c_str()) == 0) {
        found = (int)k;
        break;
      }
    }
    if (found >= 0) {
      if (rssi > items[found].rssi) items[found].rssi = rssi;
      continue;
    }
    if (count >= 32) continue;
    WifiScanItem &it = items[count++];
    memset(&it, 0, sizeof(it));
    strlcpy(it.ssid, ssid.c_str(), sizeof(it.ssid));
    it.rssi = rssi;
    it.auth = (int)WiFi.encryptionType(i);
    it.channel = WiFi.channel(i);
  }
  WiFi.scanDelete();
  // sort by signal strength (simple insertion sort, count <= 32)
  for (size_t i = 1; i < count; i++) {
    WifiScanItem key = items[i];
    int j = (int)i - 1;
    while (j >= 0 && items[j].rssi < key.rssi) {
      items[j + 1] = items[j];
      j--;
    }
    items[j + 1] = key;
  }
  for (size_t i = 0; i < count; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = items[i].ssid;
    o["rssi"] = items[i].rssi;
    o["auth"] = items[i].auth;
    o["channel"] = items[i].channel;
  }
  LOG_I("WiFi scan: %d networks (%u unique)", n, (unsigned)count);
  sendJson(200, doc);
}

void handlePrinterScan() {
  NetInfo net;
  stateCopyNet(net);
  if (!net.staConnected) return sendError(409, "Das FaceBuddy ist nicht mit einem WLAN verbunden.");
  DiscoveredPrinter found[8];
  size_t n = discoveryScan(found, 8, 3200);
  JsonDocument doc;
  JsonArray arr = doc["printers"].to<JsonArray>();
  for (size_t i = 0; i < n; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["host"] = found[i].host;
    o["serial"] = found[i].serial;
    o["model"] = found[i].model;
    o["name"] = found[i].name;
  }
  sendJson(200, doc);
}

void handlePrinterCommand() {
  JsonDocument body;
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  const char *cmd = body["cmd"] | "";
  if (strcmp(cmd, "pause") != 0 && strcmp(cmd, "resume") != 0 && strcmp(cmd, "stop") != 0) {
    return sendError(400, "Unbekannter Befehl");
  }
  bool connected = false;
  {
    StateGuard g;
    connected = stateRaw().link == LinkState::Connected;
    if (connected) {
      strlcpy(stateRaw().pendingCmd, cmd, sizeof(stateRaw().pendingCmd));
      stateRaw().pendingCmdSeq++;
    }
  }
  if (!connected) return sendError(409, "Drucker ist nicht verbunden.");
  LOG_I("Web command queued: %s", cmd);
  JsonDocument doc;
  doc["ok"] = true;
  sendJson(200, doc);
}

const char *SYSTEM_PREVIEW_STATES[] = {"setup", "wifi_connecting", "printer_connecting", "no_printer", "ota", "boot", "sleep"};

void handlePreview() {
  JsonDocument body;
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  const char *state = body["state"] | "";
  char next[24] = "";
  if (state[0] != '\0' && strcmp(state, "null") != 0) {
    bool valid = reactionIndexFromId(state) >= 0;
    for (const char *s : SYSTEM_PREVIEW_STATES) {
      if (strcmp(state, s) == 0) valid = true;
    }
    if (!valid) return sendError(400, "Unbekannter Vorschauzustand");
    if (strlen(state) >= sizeof(next)) return sendError(400, "Ungültiger Vorschauzustand");
    strlcpy(next, state, sizeof(next));
  }
  {
    StateGuard g;
    strlcpy(stateRaw().forced, next, sizeof(stateRaw().forced));
  }
  LOG_I("Preview state: %s", next[0] ? next : "(live)");
  JsonDocument doc;
  doc["ok"] = true;
  sendJson(200, doc);
}

// ---- Reactions: GIF download / upload / delete ------------------------------

void handleGifGet(int idx) {
  ReactionOverride ov;
  if (!storageGetOverride(idx, ov)) return sendError(404, "Keine eigene Reaktion vorhanden.");
  char path[48];
  storageSlotPath(idx, path, sizeof(path));
  File f = LittleFS.open(path, "r");
  if (!f) {
    sendError(404, "GIF-Datei nicht gefunden.");
    return;
  }
  addCommonHeaders();
  server.sendHeader("Cache-Control", "no-store");
  server.streamFile(f, "image/gif");
  f.close();
}

// Print-job preview PNG (last thumbnail downloaded via FTPS by the thumbnail task)
void handleThumbGet() {
  bool valid;
  {
    StateGuard g;
    valid = stateRaw().thumbValid;
  }
  if (!valid || !LittleFS.exists("/thumb.png")) return sendError(404, "Keine Vorschau vorhanden.");
  File f = LittleFS.open("/thumb.png", "r");
  if (!f) return sendError(404, "Keine Vorschau vorhanden.");
  addCommonHeaders();
  server.sendHeader("Cache-Control", "no-store");
  server.streamFile(f, "image/png");
  f.close();
}

// Latest live-camera still (mem:/26 JPEG from the printer, kept in PSRAM by camera.cpp)
void handleCameraGet() {
  const uint8_t *jpg = nullptr;
  uint32_t len = 0;
  if (!cameraLockJpeg(&jpg, &len)) return sendError(404, "Kein Kamerabild vorhanden.");
  addCommonHeaders();
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "image/jpeg", (const char *)jpg, len);
  cameraUnlockJpeg();
}

void handleGifDelete(int idx) {
  storageDeleteOverride(idx);
  LOG_I("Reaction '%s' reset to built-in", UI_REACTIONS[idx].id);
  JsonDocument doc;
  doc["ok"] = true;
  sendJson(200, doc);
}

void handleGifPost(int idx) {
  if (!s_gifUp.completed) return sendError(400, "Keine GIF-Datei empfangen.");
  bool ok = s_gifUp.ok;
  char err[96];
  strlcpy(err, s_gifUp.error, sizeof(err));
  s_gifUp.completed = false;
  if (!ok) return sendError(400, err[0] ? err : "GIF konnte nicht gespeichert werden.");

  ReactionOverride ov;
  if (!storageGetOverride(idx, ov)) return sendError(500, "Reaktion konnte nicht gespeichert werden.");
  JsonDocument doc;
  doc["ok"] = true;
  JsonObject o = doc["override"].to<JsonObject>();
  o["slot"] = UI_REACTIONS[idx].id;
  o["file"] = ov.file;
  o["size"] = ov.size;
  o["width"] = ov.width;
  o["height"] = ov.height;
  o["rev"] = ov.rev;
  sendJson(200, doc);
}

void sanitizeDisplayName(const String &in, const char *fallback, char *out, size_t outLen) {
  // keep basename only
  int slash = in.lastIndexOf('/');
  int bslash = in.lastIndexOf('\\');
  int start = slash > bslash ? slash : bslash;
  String base = start >= 0 ? in.substring(start + 1) : in;
  base.trim();
  if (base.length() == 0) base = fallback;
  size_t oi = 0;
  for (size_t i = 0; i < base.length() && oi + 1 < outLen; i++) {
    unsigned char c = (unsigned char)base[i];
    if (c < 0x20 || c == 0x7F || c == '"' || c == '\\') continue;
    out[oi++] = (char)c;
  }
  out[oi] = '\0';
  if (oi == 0) strlcpy(out, fallback, outLen);
}

void failGif(const char *msg) {
  if (s_gifUp.error[0] == '\0') strlcpy(s_gifUp.error, msg, sizeof(s_gifUp.error));
}

void removeGifTmp(int idx) {
  char tmp[48];
  storageSlotTmpPath(idx, tmp, sizeof(tmp));
  if (LittleFS.exists(tmp)) LittleFS.remove(tmp);
}

void handleGifUpload(int idx) {
  HTTPUpload &up = server.upload();
  switch (up.status) {
    case UPLOAD_FILE_START: {
      memset(&s_gifUp, 0, sizeof(s_gifUp));
      s_gifUp.slot = idx;
      char fallback[32];
      snprintf(fallback, sizeof(fallback), "%s.gif", UI_REACTIONS[idx].id);
      sanitizeDisplayName(up.filename, fallback, s_gifUp.displayName, sizeof(s_gifUp.displayName));
      char tmp[48];
      storageSlotTmpPath(idx, tmp, sizeof(tmp));
      if (LittleFS.exists(tmp)) LittleFS.remove(tmp);
      s_gifUp.file = LittleFS.open(tmp, "w");
      if (!s_gifUp.file) {
        failGif("Temporäre Datei konnte nicht angelegt werden.");
        return;
      }
      s_gifUp.fileOpen = true;
      break;
    }
    case UPLOAD_FILE_WRITE: {
      if (!s_gifUp.fileOpen || s_gifUp.error[0]) return;
      const uint8_t *data = up.buf;
      size_t len = up.currentSize;
      size_t offset = 0;
      if (!s_gifUp.headerDone) {
        size_t need = 10 - s_gifUp.headerLen;
        size_t take = len < need ? len : need;
        memcpy(s_gifUp.headerBuf + s_gifUp.headerLen, data, take);
        s_gifUp.headerLen += take;
        offset = take;
        if (s_gifUp.headerLen < 10) return;
        const char *err = nullptr;
        size_t w = 0, h = 0;
        if (!storageValidateGifHeader(s_gifUp.headerBuf, 10, idx, &w, &h, &err)) {
          failGif("Ungültige GIF-Datei (GIF87a/GIF89a, max. 240 × 240 px).");
          return;
        }
        if (s_gifUp.size + len > UI_GIF_MAX_FILE_BYTES) {
          failGif("Das GIF ist größer als 1,5 MB.");
          return;
        }
        if (storageOtherBytes(idx) + s_gifUp.size + len > UI_GIF_TOTAL_BYTES) {
          failGif("Der GIF-Speicher (3 MB gesamt) ist nicht ausreichend.");
          return;
        }
        s_gifUp.width = w;
        s_gifUp.height = h;
        s_gifUp.file.write(s_gifUp.headerBuf, 10);
        s_gifUp.size += 10;
        s_gifUp.headerDone = true;
      } else {
        if (s_gifUp.size + len > UI_GIF_MAX_FILE_BYTES) {
          failGif("Das GIF ist größer als 1,5 MB.");
          return;
        }
        if (storageOtherBytes(idx) + s_gifUp.size + len > UI_GIF_TOTAL_BYTES) {
          failGif("Der GIF-Speicher (3 MB gesamt) ist nicht ausreichend.");
          return;
        }
      }
      if (offset < len) {
        s_gifUp.file.write(data + offset, len - offset);
        s_gifUp.size += len - offset;
      }
      break;
    }
    case UPLOAD_FILE_END: {
      if (s_gifUp.fileOpen) {
        s_gifUp.file.close();
        s_gifUp.fileOpen = false;
      }
      s_gifUp.completed = true;
      if (s_gifUp.error[0]) {
        removeGifTmp(idx);
        return;
      }
      if (!s_gifUp.headerDone) {
        failGif("Ungültige GIF-Datei.");
        removeGifTmp(idx);
        return;
      }
      if (storageOtherBytes(idx) + s_gifUp.size > UI_GIF_TOTAL_BYTES) {
        failGif("Der GIF-Speicher (3 MB gesamt) ist nicht ausreichend.");
        removeGifTmp(idx);
        return;
      }
      char tmp[48], finalPath[48];
      storageSlotTmpPath(idx, tmp, sizeof(tmp));
      storageSlotPath(idx, finalPath, sizeof(finalPath));
      if (LittleFS.exists(finalPath)) LittleFS.remove(finalPath);
      if (!LittleFS.rename(tmp, finalPath)) {
        failGif("GIF konnte nicht gespeichert werden.");
        removeGifTmp(idx);
        return;
      }
      storageSetOverride(idx, s_gifUp.displayName, (uint32_t)s_gifUp.size, (uint16_t)s_gifUp.width, (uint16_t)s_gifUp.height);
      s_gifUp.ok = true;
      LOG_I("Reaction '%s' saved: %s (%u bytes, %ux%u)", UI_REACTIONS[idx].id, s_gifUp.displayName, (unsigned)s_gifUp.size,
            (unsigned)s_gifUp.width, (unsigned)s_gifUp.height);
      break;
    }
    case UPLOAD_FILE_ABORTED: {
      if (s_gifUp.fileOpen) {
        s_gifUp.file.close();
        s_gifUp.fileOpen = false;
      }
      s_gifUp.completed = true;
      if (!s_gifUp.error[0]) failGif("Upload wurde abgebrochen.");
      removeGifTmp(idx);
      break;
    }
    default:
      break;
  }
}

// ---- OTA --------------------------------------------------------------------

void failOta(const char *msg) {
  if (msg && msg[0]) strlcpy(s_otaUp.error, msg, sizeof(s_otaUp.error));
  else strlcpy(s_otaUp.error, "Update fehlgeschlagen", sizeof(s_otaUp.error));
  s_otaUp.failed = true;
  s_otaUp.ok = false;
  s_otaUp.active = false;
  {
    StateGuard g;
    stateRaw().otaActive = false;
    strlcpy(stateRaw().otaError, s_otaUp.error, sizeof(stateRaw().otaError));
  }
  LOG_E("OTA failed: %s", s_otaUp.error);
}

void handleOtaUpload() {
  HTTPUpload &up = server.upload();
  switch (up.status) {
    case UPLOAD_FILE_START: {
      memset(&s_otaUp, 0, sizeof(s_otaUp));
      s_otaUp.active = true;
      int contentLen = server.clientContentLength();
      s_otaUp.total = contentLen > 600 ? (size_t)contentLen - 400 : 0;
      if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
        failOta(Update.errorString());
        return;
      }
      {
        StateGuard g;
        stateRaw().otaActive = true;
        stateRaw().otaProgress = 0;
        stateRaw().otaError[0] = '\0';
      }
      LOG_I("OTA upload started (HTTP body %d bytes)", contentLen);
      break;
    }
    case UPLOAD_FILE_WRITE: {
      if (!s_otaUp.active || s_otaUp.failed) return;
      size_t written = Update.write(up.buf, up.currentSize);
      if (written != up.currentSize) {
        Update.abort();
        failOta(Update.errorString());
        return;
      }
      s_otaUp.written += written;
      uint8_t pct = 0;
      if (s_otaUp.total > 0) {
        size_t p = s_otaUp.written * 100 / s_otaUp.total;
        pct = (uint8_t)(p > 99 ? 99 : p);
      }
      {
        StateGuard g;
        stateRaw().otaProgress = pct;
      }
      // Yield once per upload buffer so the idle task on core 0 can feed the
      // task watchdog during a fast OTA upload.  _parseRequest stays inside
      // WebServer's byte loop for the whole body and would otherwise starve
      // IDLE0 on continuous input, resetting the board mid-upload.
      vTaskDelay(1);
      break;
    }
    case UPLOAD_FILE_END: {
      s_otaUp.completed = true;
      if (s_otaUp.failed) {
        Update.abort();
        s_otaUp.active = false;
        return;
      }
      if (s_otaUp.written == 0) {
        Update.abort();
        failOta("Die Firmware-Datei ist leer.");
        return;
      }
      if (!Update.end(true)) {
        failOta(Update.errorString());
        return;
      }
      s_otaUp.active = false;
      s_otaUp.ok = true;
      {
        StateGuard g;
        stateRaw().otaActive = false;
        stateRaw().otaProgress = 100;
        stateRaw().otaError[0] = '\0';
      }
      LOG_I("OTA image verified and written (%u bytes)", (unsigned)s_otaUp.written);
      break;
    }
    case UPLOAD_FILE_ABORTED: {
      s_otaUp.completed = true;
      Update.abort();
      if (!s_otaUp.failed) failOta("Upload wurde abgebrochen.");
      break;
    }
    default:
      break;
  }
}

void handleOtaPost() {
  if (!s_otaUp.completed) return sendError(400, "Keine Firmware-Datei empfangen.");
  bool ok = s_otaUp.ok;
  char err[96];
  strlcpy(err, s_otaUp.error, sizeof(err));
  s_otaUp.completed = false;
  if (!ok) {
    if (err[0] == '\0') strlcpy(err, "Update fehlgeschlagen", sizeof(err));
    return sendError(400, err);
  }
  JsonDocument doc;
  doc["ok"] = true;
  sendJson(200, doc);
  LOG_I("OTA successful - rebooting in 1.2 s");
  scheduleReboot(1200);
}

// ---- GitHub release OTA -----------------------------------------------------

struct GhReleaseInfo {
  bool ok = false;
  String tag;
  String url;
  int size = 0;
  bool update = false;
  String error;
};

static bool releaseVerNewer(const String &a, const String &b) {
  auto parse = [](const String &s, int out[3]) {
    out[0] = out[1] = out[2] = 0;
    int comp = 0;
    for (size_t i = 0; i < s.length() && comp < 3; i++) {
      char c = s[i];
      if (c == '.') comp++;
      else if (c >= '0' && c <= '9') out[comp] = out[comp] * 10 + (c - '0');
    }
  };
  int va[3], vb[3];
  parse(a, va);
  parse(b, vb);
  for (int i = 0; i < 3; i++) {
    if (va[i] != vb[i]) return va[i] > vb[i];
  }
  return false;
}

static GhReleaseInfo ghFetchLatestRelease() {
  GhReleaseInfo r;
  if (WiFi.status() != WL_CONNECTED) {
    r.error = "Keine WLAN-Verbindung.";
    return r;
  }
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(12000);
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  if (!http.begin(client, "https://api.github.com/repos/VID-PRO/BambuTagger-FaceBuddy/releases/latest")) {
    r.error = "GitHub-Verbindung fehlgeschlagen.";
    return r;
  }
  http.addHeader("User-Agent", "BambuTagger-FaceBuddy");
  http.addHeader("Accept", "application/vnd.github+json");
  int code = http.GET();
  if (code != 200) {
    r.error = String("GitHub API HTTP ") + code;
    http.end();
    return r;
  }
  JsonDocument filter;
  filter["tag_name"] = true;
  JsonObject fa = filter["assets"][0].to<JsonObject>();
  fa["name"] = true;
  fa["browser_download_url"] = true;
  fa["size"] = true;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) {
    r.error = String("JSON: ") + err.c_str();
    return r;
  }
  String tag = doc["tag_name"] | "";
  if (tag.startsWith("v") || tag.startsWith("V")) tag = tag.substring(1);
  if (!tag.length()) {
    r.error = "Kein Release-Tag gefunden.";
    return r;
  }
  for (JsonObject asset : doc["assets"].as<JsonArray>()) {
    String name = asset["name"] | "";
    if (name == "firmware.bin") {
      r.url = asset["browser_download_url"] | "";
      r.size = asset["size"] | 0;
      break;
    }
  }
  if (!r.url.length()) {
    r.error = "Release enthält keine firmware.bin.";
    return r;
  }
  String cur = KNOMI_BUILD_VERSION;
  if (cur.startsWith("v") || cur.startsWith("V")) cur = cur.substring(1);
  r.tag = tag;
  r.ok = true;
  r.update = releaseVerNewer(tag, cur);
  return r;
}

void handleOtaCheck() {
  GhReleaseInfo info = ghFetchLatestRelease();
  JsonDocument doc;
  doc["current"] = String("v") + KNOMI_BUILD_VERSION;
  if (!info.ok) {
    doc["ok"] = false;
    doc["error"] = info.error;
    return sendJson(200, doc);
  }
  doc["ok"] = true;
  doc["latest"] = info.tag;
  doc["update"] = info.update;
  doc["size"] = info.size;
  sendJson(200, doc);
}

void handleOtaGithub() {
  GhReleaseInfo info = ghFetchLatestRelease();
  if (!info.ok) return sendError(502, info.error.c_str());
  if (!info.update) return sendError(409, "Bereits aktuell.");

  memset(&s_otaUp, 0, sizeof(s_otaUp));
  s_otaUp.active = true;
  s_otaUp.total = info.size > 0 ? (size_t)info.size : 0;
  {
    StateGuard g;
    stateRaw().otaActive = true;
    stateRaw().otaProgress = 0;
    stateRaw().otaError[0] = '\0';
  }
  LOG_I("OTA GitHub update started: %s (%d bytes)", info.tag.c_str(), info.size);

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(20000);
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  if (!http.begin(client, info.url)) {
    failOta("Download-Verbindung fehlgeschlagen");
    return sendError(502, s_otaUp.error);
  }
  http.addHeader("User-Agent", "BambuTagger-FaceBuddy");
  int code = http.GET();
  if (code != 200) {
    http.end();
    char msg[64];
    snprintf(msg, sizeof(msg), "Download-Fehler (HTTP %d)", code);
    failOta(msg);
    return sendError(502, s_otaUp.error);
  }
  int contentSize = http.getSize();
  if (s_otaUp.total == 0 && contentSize > 0) s_otaUp.total = (size_t)contentSize;
  if (!Update.begin(s_otaUp.total > 0 ? s_otaUp.total : UPDATE_SIZE_UNKNOWN)) {
    http.end();
    failOta(Update.errorString());
    return sendError(500, s_otaUp.error);
  }

  WiFiClient *stream = http.getStreamPtr();
  uint8_t *buf = (uint8_t *)malloc(1024);
  if (!buf) {
    http.end();
    Update.abort();
    failOta("Speicherreservierung fehlgeschlagen");
    return sendError(500, s_otaUp.error);
  }
  bool writeOk = true;
  const uint32_t t0 = millis();
  while (http.connected() && (contentSize <= 4 || s_otaUp.written < (size_t)contentSize)) {
    if (millis() - t0 > 120000UL) { writeOk = false; break; }
    int avail = stream->available();
    if (avail > 0) {
      int toRead = avail > 1024 ? 1024 : avail;
      int n = stream->readBytes(buf, toRead);
      if (n <= 0) break;
      if (Update.write(buf, n) != (size_t)n) {
        writeOk = false;
        failOta(Update.errorString());
        break;
      }
      s_otaUp.written += (size_t)n;
      if (s_otaUp.total > 0) {
        size_t p = s_otaUp.written * 100 / s_otaUp.total;
        uint8_t pct = (uint8_t)(p > 99 ? 99 : p);
        StateGuard g;
        stateRaw().otaProgress = pct;
      }
    } else {
      delay(2);
    }
    if (contentSize <= 4 && !http.connected()) break;
  }
  free(buf);
  http.end();

  if (!writeOk || s_otaUp.written == 0) {
    Update.abort();
    if (!s_otaUp.failed) failOta("Download abgebrochen");
    return sendError(500, s_otaUp.error);
  }
  if (!Update.end(true)) {
    failOta(Update.errorString());
    return sendError(500, s_otaUp.error);
  }
  s_otaUp.active = false;
  s_otaUp.ok = true;
  {
    StateGuard g;
    stateRaw().otaActive = false;
    stateRaw().otaProgress = 100;
    stateRaw().otaError[0] = '\0';
  }
  JsonDocument doc;
  doc["ok"] = true;
  doc["tag"] = info.tag;
  sendJson(200, doc);
  LOG_I("OTA GitHub update successful (%s) - rebooting in 1.2 s", info.tag.c_str());
  scheduleReboot(1200);
}

// ---- System -----------------------------------------------------------------

void handleReboot() {
  JsonDocument doc;
  doc["ok"] = true;
  sendJson(200, doc);
  LOG_I("Reboot requested via web UI");
  scheduleReboot(700);
}

void handleReset() {
  JsonDocument body;
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  const char *confirm = body["confirm"] | "";
  if (strcmp(confirm, "RESET") != 0) return sendError(400, "Bitte mit RESET bestätigen.");
  LOG_W("Factory reset requested via web UI");
  configReset();
  storageClearAll();
  {
    StateGuard g;
    stateRaw().forced[0] = '\0';
  }
  JsonDocument doc;
  doc["ok"] = true;
  sendJson(200, doc);
  scheduleReboot(900);
}

// ---- 404 / SPA fallback / captive portal ------------------------------------

void handleNotFound() {
  String uri = server.uri();
  if (server.method() == HTTP_OPTIONS) {
    addCommonHeaders();
    server.send(204, "text/plain", "");
    return;
  }
  if (uri.startsWith("/api/")) {
    sendError(404, "Unbekannter API-Endpunkt");
    return;
  }
  if (server.method() != HTTP_GET && server.method() != HTTP_HEAD) {
    addCommonHeaders();
    server.send(405, "text/plain", "Method Not Allowed");
    return;
  }
  if (isCaptiveProbe(uri)) {
    NetInfo net;
    stateCopyNet(net);
    if (net.apActive) {
      server.sendHeader("Location", String("http://") + net.apIp + "/");
      server.send(302, "text/plain", "");
    } else {
      server.send(204, "text/plain", "");
    }
    return;
  }
  const WebAsset *asset = webAssetFind(uri.c_str());
  if (asset) {
    serveAsset(asset);
    return;
  }
  int slash = uri.lastIndexOf('/');
  String last = slash >= 0 ? uri.substring(slash + 1) : uri;
  if (last.indexOf('.') >= 0) {
    addCommonHeaders();
    server.send(404, "text/plain", "Not found");
    return;
  }
  const WebAsset *index = webAssetFind("/");
  if (index) {
    serveAsset(index);
    return;
  }
  addCommonHeaders();
  server.send(404, "text/plain", "Not found");
}

// ---- setup + task -----------------------------------------------------------

void setupRoutes() {
  server.on("/api/meta", HTTP_GET, handleMeta);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/config", HTTP_GET, handleGetConfig);
  server.on("/api/logs", HTTP_GET, handleLogs);

  server.on("/api/config/display", HTTP_PUT, handlePutDisplay);
  server.on("/api/config/printer", HTTP_PUT, handlePutPrinter);
  server.on("/api/config/wifi", HTTP_PUT, handlePutWifi);
  server.on("/api/config/ap", HTTP_PUT, handlePutAp);

  server.on("/api/wifi/scan", HTTP_POST, handleWifiScan);
  server.on("/api/printer/scan", HTTP_POST, handlePrinterScan);
  server.on("/api/printer/command", HTTP_POST, handlePrinterCommand);
  server.on("/api/preview", HTTP_POST, handlePreview);
  server.on("/api/thumbnail.png", HTTP_GET, handleThumbGet);
  server.on("/api/camera.jpg", HTTP_GET, handleCameraGet);

  server.on("/api/system/reboot", HTTP_POST, handleReboot);
  server.on("/api/system/reset", HTTP_POST, handleReset);

  server.on("/api/ota", HTTP_POST, handleOtaPost, handleOtaUpload);
  server.on("/api/ota/check", HTTP_GET, handleOtaCheck);
  server.on("/api/ota/github", HTTP_POST, handleOtaGithub);

  for (int i = 0; i < (int)UI_REACTION_COUNT; i++) {
    char path[48], gifPath[52];
    snprintf(path, sizeof(path), "/api/reactions/%s", UI_REACTIONS[i].id);
    snprintf(gifPath, sizeof(gifPath), "/api/reactions/%s.gif", UI_REACTIONS[i].id);
    int idx = i;
    server.on(path, HTTP_POST, [idx]() { handleGifPost(idx); }, [idx]() { handleGifUpload(idx); });
    server.on(path, HTTP_DELETE, [idx]() { handleGifDelete(idx); });
    server.on(gifPath, HTTP_GET, [idx]() { handleGifGet(idx); });
  }

  server.onNotFound(handleNotFound);
}

void webTask(void *) {
  vTaskDelay(pdMS_TO_TICKS(150));  // let the network task bring up interfaces first
  server.begin();
  LOG_I("Web server started on port 80, web build %s", WEB_BUILD_ID);

  for (;;) {
    server.handleClient();

    // Captive portal DNS follows the current hotspot state.
    NetInfo net;
    stateCopyNet(net);
    IPAddress apIp;
    if (apIp.fromString(net.apIp)) {
      // parsed
    }
    bool ipOk = apIp != IPAddress(0, 0, 0, 0);
    if (net.apActive && ipOk) {
      if (!s_dnsStarted || s_dnsIp != apIp) {
        if (s_dnsStarted) s_dns.stop();
        s_dns.start(53, "*", apIp);
        s_dnsIp = apIp;
        s_dnsStarted = true;
        LOG_I("Captive portal DNS started on %s:53", net.apIp);
      }
      s_dns.processNextRequest();
    } else if (s_dnsStarted) {
      s_dns.stop();
      s_dnsStarted = false;
    }

    if (s_rebootAt != 0 && (int32_t)(millis() - s_rebootAt) >= 0) {
      s_rebootAt = 0;
      delay(60);
      ESP.restart();
    }
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

}  // namespace

void webServerStart() {
  setupRoutes();
  xTaskCreatePinnedToCore(webTask, "knomi_web", 12288, nullptr, 1, &s_task, 0);
}
