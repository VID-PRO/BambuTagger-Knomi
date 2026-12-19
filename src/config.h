#pragma once
#include <Arduino.h>
#include <stdint.h>

// Bambu Lab local protocol constants (also used by the FTPS thumbnail client)
#define BAMBU_FTP_PORT 990
#define BAMBU_MQTT_USER "bblp"

enum ReactionMode : uint8_t {
  REACTION_ALTERNATE = 0,
  REACTION_GIF = 1,
  REACTION_STATUS = 2,
};

struct DisplayConfig {
  char theme[24];
  char accentOverride[8];  // "" or "#RRGGBB"
  uint8_t brightness;      // 10..100
  uint16_t dimAfterSec;    // 0 = off
  uint16_t rotation;       // 0 or 180
  bool showClock;
  bool use24h;
  bool showTemps;
  bool showJob;
  int16_t tzOffsetMin;
  uint8_t reactionMode;    // ReactionMode
  uint8_t reactionSeconds; // 4..30
};

struct WifiConfig {
  char ssid[33];
  char pass[65];
  char hostname[33];
  bool apAlwaysOn;
  char apSsid[33];
  char apPass[65];
  char apIp[16];
};

struct PrinterConfig {
  char host[40];         // MQTT host (printer IP or a gateway/bridge such as Panda Bifrost)
  char serial[32];
  char accessCode[33];
  char name[24];
  char previewHost[40];  // optional direct printer IP for the print preview thumbnail (empty = same as host)
};

struct AppConfig {
  DisplayConfig display;
  WifiConfig wifi;
  PrinterConfig printer;
};

/** Generic factory defaults (no WiFi, no printer). Generates the AP SSID from the MAC. */
void configDefaults(AppConfig &cfg);
/** Load config from NVS, applying defaults for missing/invalid fields. */
void configLoad(AppConfig &cfg);
bool configSave(const AppConfig &cfg);
bool configReset();
/** Clamps and fixes invalid config values (called before saving and after loading). */
void configSanitize(AppConfig &cfg);

const char *reactionModeName(uint8_t mode);
uint8_t reactionModeFromName(const char *name);
/** Parses "#RRGGBB" into 0xRRGGBB. Returns false when invalid. */
bool parseAccentHex(const char *s, uint32_t &outRgb);
void formatDefaultApSsid(char *out, size_t outLen);
bool validHostname(const char *s);
bool validIpv4(const char *s);
