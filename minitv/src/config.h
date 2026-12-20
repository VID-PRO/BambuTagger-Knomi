#pragma once
#include <Arduino.h>

#define MINITV_NAME      "BambuTagger-MiniTV"
#define MINITV_VERSION   "1.0.0"
#define MINITV_HOSTNAME  "bambutagger-minitv"
#define MINITV_AP_SSID   "BambuTagger-MiniTV"
#define MINITV_AP_PASS   "987654321"

struct AppConfig {
  // WiFi
  char wifiSsid[33];
  char wifiPass[65];
  char hostname[33];

  // Printer (standalone Bambu Lab MQTT/TLS)
  char printerHost[40];
  char printerSerial[32];
  char printerAccessCode[33];
  char printerName[24];

  // Display
  char theme[16];
  char accentOverride[8];   // "" or "#RRGGBB"
  uint8_t brightness;       // 10..100
  uint16_t rotation;        // 0 or 180
  uint8_t showClock;
  uint8_t use24h;
  uint8_t showTemps;
  uint8_t showJob;
  int16_t utcOffsetMin;
};

void configDefaults(AppConfig &cfg);
bool configLoad(AppConfig &cfg);
bool configSave(const AppConfig &cfg);
void configSanitize(AppConfig &cfg);
bool configParseAccent(const char *s, uint32_t &rgb);
