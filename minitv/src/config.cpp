#include "config.h"

#include <EEPROM.h>
#include <ctype.h>
#include <string.h>

#define CONFIG_MAGIC   0x4D545632UL   // "MTV2" (standalone layout)
#define CONFIG_VERSION 2
#define EEPROM_SIZE    512

struct StoredConfig {
  uint32_t magic;
  uint16_t version;
  uint16_t size;
  AppConfig cfg;
};

static bool isKnownTheme(const char *id) {
  static const char *const kThemes[] = { "mint", "aurora", "ember", "violet", "bambu", "mono" };
  for (size_t i = 0; i < sizeof(kThemes) / sizeof(kThemes[0]); i++) {
    if (strcmp(id, kThemes[i]) == 0) return true;
  }
  return false;
}

void configDefaults(AppConfig &cfg) {
  memset(&cfg, 0, sizeof(cfg));
  cfg.wifiSsid[0] = '\0';
  cfg.wifiPass[0] = '\0';
  strcpy(cfg.hostname, MINITV_HOSTNAME);
  cfg.printerHost[0] = '\0';
  cfg.printerSerial[0] = '\0';
  cfg.printerAccessCode[0] = '\0';
  strcpy(cfg.printerName, "Printer");
  strcpy(cfg.theme, "mint");
  cfg.accentOverride[0] = '\0';
  cfg.brightness = 85;
  cfg.rotation = 0;
  cfg.showClock = 1;
  cfg.use24h = 1;
  cfg.showTemps = 1;
  cfg.showJob = 1;
  cfg.utcOffsetMin = 60;
}

bool configParseAccent(const char *s, uint32_t &rgb) {
  if (!s || s[0] != '#' || strlen(s) != 7) return false;
  uint32_t v = 0;
  for (int i = 1; i < 7; i++) {
    char c = s[i];
    v <<= 4;
    if (c >= '0' && c <= '9') v |= (uint32_t)(c - '0');
    else if (c >= 'a' && c <= 'f') v |= (uint32_t)(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F') v |= (uint32_t)(c - 'A' + 10);
    else return false;
  }
  rgb = v;
  return true;
}

static void copyStr(char *dst, size_t dstLen, const char *src) {
  if (!dst || dstLen == 0) return;
  if (!src) src = "";
  strncpy(dst, src, dstLen - 1);
  dst[dstLen - 1] = '\0';
}

void configSanitize(AppConfig &cfg) {
  cfg.wifiSsid[sizeof(cfg.wifiSsid) - 1] = '\0';
  cfg.wifiPass[sizeof(cfg.wifiPass) - 1] = '\0';
  cfg.hostname[sizeof(cfg.hostname) - 1] = '\0';
  cfg.printerHost[sizeof(cfg.printerHost) - 1] = '\0';
  cfg.printerSerial[sizeof(cfg.printerSerial) - 1] = '\0';
  cfg.printerAccessCode[sizeof(cfg.printerAccessCode) - 1] = '\0';
  cfg.printerName[sizeof(cfg.printerName) - 1] = '\0';
  cfg.theme[sizeof(cfg.theme) - 1] = '\0';
  cfg.accentOverride[sizeof(cfg.accentOverride) - 1] = '\0';

  // Hostname: only a-z, 0-9 and '-' (no leading/trailing hyphen)
  if (cfg.hostname[0] == '\0') copyStr(cfg.hostname, sizeof(cfg.hostname), MINITV_HOSTNAME);
  char clean[33];
  size_t n = 0;
  for (size_t i = 0; cfg.hostname[i] && n + 1 < sizeof(clean); i++) {
    char c = (char)tolower((unsigned char)cfg.hostname[i]);
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') {
      if (c == '-' && n == 0) continue;
      clean[n++] = c;
    }
  }
  while (n > 0 && clean[n - 1] == '-') n--;
  clean[n] = '\0';
  if (n == 0) copyStr(cfg.hostname, sizeof(cfg.hostname), MINITV_HOSTNAME);
  else copyStr(cfg.hostname, sizeof(cfg.hostname), clean);

  if (cfg.printerName[0] == '\0') copyStr(cfg.printerName, sizeof(cfg.printerName), "Printer");

  if (!isKnownTheme(cfg.theme)) copyStr(cfg.theme, sizeof(cfg.theme), "mint");
  uint32_t rgb;
  if (!configParseAccent(cfg.accentOverride, rgb)) cfg.accentOverride[0] = '\0';

  if (cfg.brightness < 10) cfg.brightness = 10;
  if (cfg.brightness > 100) cfg.brightness = 100;
  if (cfg.rotation != 180) cfg.rotation = 0;
  cfg.showClock = cfg.showClock ? 1 : 0;
  cfg.use24h = cfg.use24h ? 1 : 0;
  cfg.showTemps = cfg.showTemps ? 1 : 0;
  cfg.showJob = cfg.showJob ? 1 : 0;
  if (cfg.utcOffsetMin < -720) cfg.utcOffsetMin = -720;
  if (cfg.utcOffsetMin > 840) cfg.utcOffsetMin = 840;
}

bool configLoad(AppConfig &cfg) {
  StoredConfig stored;
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(0, stored);
  EEPROM.end();
  if (stored.magic != CONFIG_MAGIC || stored.version != CONFIG_VERSION ||
      stored.size != sizeof(AppConfig)) {
    configDefaults(cfg);
    return false;
  }
  cfg = stored.cfg;
  configSanitize(cfg);
  return true;
}

bool configSave(const AppConfig &cfgIn) {
  AppConfig cfg = cfgIn;
  configSanitize(cfg);
  StoredConfig stored;
  stored.magic = CONFIG_MAGIC;
  stored.version = CONFIG_VERSION;
  stored.size = sizeof(AppConfig);
  stored.cfg = cfg;
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.put(0, stored);
  bool ok = EEPROM.commit();
  EEPROM.end();
  return ok;
}
