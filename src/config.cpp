#include "config.h"
#include "ui_spec.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <string.h>
#include <stdlib.h>

static const char *NVS_NS = "knomi";
static const char *NVS_KEY = "cfg";

static void copyStr(char *dst, size_t dstLen, const char *src) {
  if (!dst || dstLen == 0) return;
  if (!src) src = "";
  strncpy(dst, src, dstLen - 1);
  dst[dstLen - 1] = '\0';
}

static char *trimInPlace(char *s) {
  if (!s) return s;
  while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
  size_t n = strlen(s);
  while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = '\0';
  return s;
}

void formatDefaultApSsid(char *out, size_t outLen) {
  uint64_t mac = ESP.getEfuseMac();
  snprintf(out, outLen, "BambuTagger-FaceBuddy_%02X%02X%02X",
           (unsigned)((mac >> 16) & 0xFF), (unsigned)((mac >> 8) & 0xFF), (unsigned)(mac & 0xFF));
}

const char *reactionModeName(uint8_t mode) {
  switch (mode) {
    case REACTION_GIF: return "gif";
    case REACTION_STATUS: return "status";
    default: return "alternate";
  }
}

uint8_t reactionModeFromName(const char *name) {
  if (!name) return REACTION_ALTERNATE;
  if (strcmp(name, "gif") == 0) return REACTION_GIF;
  if (strcmp(name, "status") == 0) return REACTION_STATUS;
  return REACTION_ALTERNATE;
}

bool parseAccentHex(const char *s, uint32_t &outRgb) {
  if (!s) return false;
  if (s[0] != '#' || strlen(s) != 7) return false;
  for (int i = 1; i < 7; i++) {
    char c = s[i];
    bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    if (!ok) return false;
  }
  outRgb = (uint32_t)strtoul(s + 1, nullptr, 16);
  return true;
}

bool validHostname(const char *s) {
  if (!s) return false;
  size_t n = strlen(s);
  if (n < 3 || n > 32) return false;
  if (!((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z'))) return false;
  for (size_t i = 0; i < n; i++) {
    char c = s[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
    if (!ok) return false;
  }
  return true;
}

bool validIpv4(const char *s) {
  if (!s) return false;
  int parts = 0, val = 0, digits = 0;
  for (const char *p = s; ; p++) {
    if (*p >= '0' && *p <= '9') {
      val = val * 10 + (*p - '0');
      digits++;
      if (digits > 3 || val > 255) return false;
    } else if (*p == '.' || *p == '\0') {
      if (digits == 0) return false;
      parts++;
      if (*p == '\0') break;
      val = 0;
      digits = 0;
    } else {
      return false;
    }
  }
  return parts == 4;
}

static void sanitizeConfig(AppConfig &cfg) {
  DisplayConfig &d = cfg.display;
  if (d.theme[0] == '\0') copyStr(d.theme, sizeof(d.theme), UI_DEFAULT_THEME);
  if (d.accentOverride[0] != '\0') {
    uint32_t rgb = 0;
    if (!parseAccentHex(d.accentOverride, rgb)) d.accentOverride[0] = '\0';
  }
  if (d.brightness < 10) d.brightness = 10;
  if (d.brightness > 100) d.brightness = 100;
  if (d.dimAfterSec != 0 && d.dimAfterSec < 10) d.dimAfterSec = 10;
  if (d.dimAfterSec > 3600) d.dimAfterSec = 3600;
  if (d.rotation != 0 && d.rotation != 180) d.rotation = 0;
  if (d.tzOffsetMin < -720) d.tzOffsetMin = -720;
  if (d.tzOffsetMin > 840) d.tzOffsetMin = 840;
  if (d.reactionMode > REACTION_STATUS) d.reactionMode = REACTION_ALTERNATE;
  if (d.reactionSeconds < 4) d.reactionSeconds = 4;
  if (d.reactionSeconds > 30) d.reactionSeconds = 30;

  WifiConfig &w = cfg.wifi;
  w.ssid[sizeof(w.ssid) - 1] = '\0';
  w.pass[sizeof(w.pass) - 1] = '\0';
  if (!validHostname(w.hostname)) copyStr(w.hostname, sizeof(w.hostname), "bambutagger-facebuddy");
  for (char *p = w.hostname; *p; p++) {
    if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
  }
  if (w.apSsid[0] == '\0') formatDefaultApSsid(w.apSsid, sizeof(w.apSsid));
  else if (strncmp(w.apSsid, "Panda_Knomi_", 12) == 0) formatDefaultApSsid(w.apSsid, sizeof(w.apSsid));
  if (w.apPass[0] == '\0') copyStr(w.apPass, sizeof(w.apPass), "987654321");
  if (!validIpv4(w.apIp)) copyStr(w.apIp, sizeof(w.apIp), "192.168.254.1");

  PrinterConfig &p = cfg.printer;
  p.host[sizeof(p.host) - 1] = '\0';
  p.serial[sizeof(p.serial) - 1] = '\0';
  p.accessCode[sizeof(p.accessCode) - 1] = '\0';
  p.name[sizeof(p.name) - 1] = '\0';
  p.previewHost[sizeof(p.previewHost) - 1] = '\0';
  char *h = trimInPlace(p.host);
  if (h != p.host) memmove(p.host, h, strlen(h) + 1);
  char *ph = trimInPlace(p.previewHost);
  if (ph != p.previewHost) memmove(p.previewHost, ph, strlen(ph) + 1);
}

void configDefaults(AppConfig &cfg) {
  memset(&cfg, 0, sizeof(cfg));
  DisplayConfig &d = cfg.display;
  copyStr(d.theme, sizeof(d.theme), UI_DEFAULT_THEME);
  d.brightness = UI_DEFAULT_BRIGHTNESS;
  d.dimAfterSec = UI_DEFAULT_DIM_AFTER_SEC;
  d.rotation = UI_DEFAULT_ROTATION;
  d.showClock = UI_DEFAULT_SHOW_CLOCK;
  d.use24h = UI_DEFAULT_USE_24H;
  d.showTemps = UI_DEFAULT_SHOW_TEMPS;
  d.showJob = UI_DEFAULT_SHOW_JOB;
  d.tzOffsetMin = UI_DEFAULT_TZ_OFFSET_MIN;
  d.reactionMode = reactionModeFromName(UI_DEFAULT_REACTION_MODE);
  d.reactionSeconds = UI_DEFAULT_REACTION_SECONDS;

  WifiConfig &w = cfg.wifi;
  copyStr(w.hostname, sizeof(w.hostname), "bambutagger-facebuddy");
  w.apAlwaysOn = false;
  formatDefaultApSsid(w.apSsid, sizeof(w.apSsid));
  copyStr(w.apPass, sizeof(w.apPass), "987654321");
  copyStr(w.apIp, sizeof(w.apIp), "192.168.254.1");
  sanitizeConfig(cfg);
}

bool configSave(const AppConfig &cfg) {
  JsonDocument doc;
  doc["v"] = 1;
  JsonObject d = doc["display"].to<JsonObject>();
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

  JsonObject w = doc["wifi"].to<JsonObject>();
  w["ssid"] = cfg.wifi.ssid;
  w["pass"] = cfg.wifi.pass;
  w["hostname"] = cfg.wifi.hostname;
  w["apAlwaysOn"] = cfg.wifi.apAlwaysOn;
  w["apSsid"] = cfg.wifi.apSsid;
  w["apPass"] = cfg.wifi.apPass;
  w["apIp"] = cfg.wifi.apIp;

  JsonObject p = doc["printer"].to<JsonObject>();
  p["host"] = cfg.printer.host;
  p["serial"] = cfg.printer.serial;
  p["accessCode"] = cfg.printer.accessCode;
  p["name"] = cfg.printer.name;
  p["previewHost"] = cfg.printer.previewHost;

  String out;
  serializeJson(doc, out);
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) return false;
  bool ok = prefs.putString(NVS_KEY, out) == out.length();
  prefs.end();
  return ok;
}

void configLoad(AppConfig &cfg) {
  configDefaults(cfg);
  Preferences prefs;
  if (!prefs.begin(NVS_NS, true)) return;
  String raw = prefs.getString(NVS_KEY, "");
  prefs.end();
  if (raw.length() == 0) return;

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, raw);
  if (err) return;
  JsonObject d = doc["display"];
  if (!d.isNull()) {
    DisplayConfig &c = cfg.display;
    if (d["theme"].is<const char *>()) copyStr(c.theme, sizeof(c.theme), d["theme"]);
    if (d["accentOverride"].is<const char *>()) copyStr(c.accentOverride, sizeof(c.accentOverride), d["accentOverride"]);
    if (d["brightness"].is<int>()) c.brightness = (uint8_t)d["brightness"].as<int>();
    if (d["dimAfterSec"].is<int>()) c.dimAfterSec = (uint16_t)d["dimAfterSec"].as<int>();
    if (d["rotation"].is<int>()) c.rotation = (uint16_t)d["rotation"].as<int>();
    if (d["showClock"].is<bool>()) c.showClock = d["showClock"].as<bool>();
    if (d["use24h"].is<bool>()) c.use24h = d["use24h"].as<bool>();
    if (d["showTemps"].is<bool>()) c.showTemps = d["showTemps"].as<bool>();
    if (d["showJob"].is<bool>()) c.showJob = d["showJob"].as<bool>();
    if (d["tzOffsetMin"].is<int>()) c.tzOffsetMin = (int16_t)d["tzOffsetMin"].as<int>();
    if (d["reactionMode"].is<const char *>()) c.reactionMode = reactionModeFromName(d["reactionMode"]);
    if (d["reactionSeconds"].is<int>()) c.reactionSeconds = (uint8_t)d["reactionSeconds"].as<int>();
  }
  JsonObject w = doc["wifi"];
  if (!w.isNull()) {
    WifiConfig &c = cfg.wifi;
    if (w["ssid"].is<const char *>()) copyStr(c.ssid, sizeof(c.ssid), w["ssid"]);
    if (w["pass"].is<const char *>()) copyStr(c.pass, sizeof(c.pass), w["pass"]);
    if (w["hostname"].is<const char *>()) copyStr(c.hostname, sizeof(c.hostname), w["hostname"]);
    if (w["apAlwaysOn"].is<bool>()) c.apAlwaysOn = w["apAlwaysOn"].as<bool>();
    if (w["apSsid"].is<const char *>()) copyStr(c.apSsid, sizeof(c.apSsid), w["apSsid"]);
    if (w["apPass"].is<const char *>()) copyStr(c.apPass, sizeof(c.apPass), w["apPass"]);
    if (w["apIp"].is<const char *>()) copyStr(c.apIp, sizeof(c.apIp), w["apIp"]);
  }
  JsonObject p = doc["printer"];
  if (!p.isNull()) {
    PrinterConfig &c = cfg.printer;
    if (p["host"].is<const char *>()) copyStr(c.host, sizeof(c.host), p["host"]);
    if (p["serial"].is<const char *>()) copyStr(c.serial, sizeof(c.serial), p["serial"]);
    if (p["accessCode"].is<const char *>()) copyStr(c.accessCode, sizeof(c.accessCode), p["accessCode"]);
    if (p["name"].is<const char *>()) copyStr(c.name, sizeof(c.name), p["name"]);
    if (p["previewHost"].is<const char *>()) copyStr(c.previewHost, sizeof(c.previewHost), p["previewHost"]);
  }
  sanitizeConfig(cfg);
  // Migrate the old default network name from earlier builds.
  if (strcmp(cfg.wifi.hostname, "knomi") == 0 ||
      strcmp(cfg.wifi.hostname, "bambutagger-knomi") == 0) {
    copyStr(cfg.wifi.hostname, sizeof(cfg.wifi.hostname), "bambutagger-facebuddy");
    configSave(cfg);
  }
}

bool configReset() {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) return false;
  bool ok = prefs.clear();
  prefs.end();
  return ok;
}

void configSanitize(AppConfig &cfg) { sanitizeConfig(cfg); }
