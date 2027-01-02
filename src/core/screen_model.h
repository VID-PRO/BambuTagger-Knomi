#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <time.h>
#include "../config.h"
#include "ui_spec.h"

enum class LinkState : uint8_t { Disabled, Connecting, Connected, Error };
enum class LinkError : uint8_t { None, Auth, Timeout, Refused, Tls, Network, Host };

struct NetInfo {
  bool staConnected;
  bool apActive;
  char ssid[33];
  char ip[16];
  int rssi;
  int apClients;
  char hostname[33];
  char apSsid[33];
  char apIp[16];
  bool timeSynced;
};

struct AmsSlotInfo {
  bool present;
  char type[12];
  char color[8];
  int8_t remain;
};

struct PrinterStatus {
  uint32_t msgCount;
  uint32_t lastUpdateMs;
  bool hasData;
  char state[12];
  int stgCur;
  int progress;
  int remainingMin;
  int layerCur;
  int layerTotal;
  char job[96];
  char gcodeFile[128];
  uint16_t plateNum;
  float nozzle, nozzleTarget, bed, bedTarget, chamber;
  int speedPct;
  int wifiSignal;
  int hmsCount;
  uint32_t hmsAttr;     // first HMS attr   (XXXX-XXXX)
  uint32_t hmsCodeNum;  // first HMS code   (XXXX-XXXX)
  uint32_t printError;  // MQTT print_error (XXXX-XXXX)
  char hmsCode[24];     // formatted HMS/print error code for the API
  char hmsMsg[96];
  AmsSlotInfo ams[4];
  uint32_t finishSinceMs;
};

struct QrBits {
  uint8_t size;
  uint8_t rows[41][6];
};

/** Authoritative description of what the round display currently shows. */
struct ScreenModel {
  char state[24];  // "printer_connecting" is 18 chars + NUL
  char reaction[20];
  bool gif;
  bool busy;
  char status[20];
  char statusTone[10];
  char clock[12];
  char date[24];
  char printerName[28];
  char job[96];
  char plate[16];    // "Plate N" (empty when unknown)
  int progress;
  char eta[24];
  char layer[32];
  char nozzle[10];
  char bed[10];
  char chamber[10];
  char title[32];
  char subtitle[128];
  char footer[44];
  char notice[48];   // FaceBuddy system notice (camera/preview errors) shown in the printing view
  QrBits qr;
  int otaProgress;
  bool showTemps;
  bool showJob;
  bool showClock;
  char forced[24];
};

struct ScreenContext {
  const AppConfig *cfg;
  const NetInfo *net;
  const PrinterStatus *printer;
  bool printerConfigured;
  LinkState link;
  LinkError linkError;
  const char *linkDetail;
  const char *forced;  // "" or forced preview id
  uint32_t nowMs;      // millis()
  time_t epoch;        // 0 when SNTP is not synced
  const char *version;
  bool camError;       // live camera unreachable / frames failing
  bool thumbError;     // print-job preview download failing
};

/** Fills `out.state = "boot"` so the display has a sane model before the first update. */
void screenModelInit(ScreenModel &out);

/** Mirrors web/src/lib/screen.ts. `out.gif` is left false; the UI decides GIF playback. */
void screenModelBuild(const ScreenContext &ctx, ScreenModel &out);

/** Returns the reaction id (e.g. "printing", "heating_nozzle") for the given printer status. */
const char *resolveReactionId(const PrinterStatus &p, uint32_t nowMs);

int reactionIndexFromId(const char *id);
const char *reactionIdFromIndex(int idx);
const char *linkErrorName(LinkError e);
const char *linkStateName(LinkState s);
bool screenIsReactionState(const ScreenModel &m);

/** Demo data used for forced previews (mirrors demoPrinterFor() in the web app). */
PrinterStatus demoPrinterForReaction(const char *slot, const char *printerName);

/** Builds a WiFi QR payload matrix (version 4 or 5, ECC low). */
bool buildWifiQrBits(const char *ssid, const char *pass, QrBits &out);
