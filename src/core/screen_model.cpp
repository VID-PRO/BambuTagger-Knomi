#include "screen_model.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <qrcode.h>
#include "hms_db.h"

static void setStr(char *dst, size_t dstLen, const char *src) {
  if (!dst || dstLen == 0) return;
  if (!src) src = "";
  strncpy(dst, src, dstLen - 1);
  dst[dstLen - 1] = '\0';
}

static void formatTemp(char *out, size_t len, float v) {
  if (!isfinite(v) || v <= -50.0f) {
    setStr(out, len, "–");
    return;
  }
  snprintf(out, len, "%d°", (int)lroundf(v));
}

static void formatEta(char *out, size_t len, int minutes) {
  if (minutes < 0) minutes = 0;
  if (minutes < 1) {
    setStr(out, len, "under 1m left");
  } else if (minutes < 60) {
    snprintf(out, len, "%dm left", minutes);
  } else {
    int h = minutes / 60, m = minutes % 60;
    if (m == 0) snprintf(out, len, "%dh left", h);
    else snprintf(out, len, "%dh %dm left", h, m);
  }
}

static void formatClock(char *clock, size_t clockLen, char *date, size_t dateLen, time_t epoch, int tzOffsetMin, bool use24h) {
  if (epoch < 1600000000) {
    setStr(clock, clockLen, "--:--");
    setStr(date, dateLen, "Syncing time");
    return;
  }
  time_t local = epoch + (time_t)tzOffsetMin * 60;
  struct tm tmv;
  gmtime_r(&local, &tmv);
  if (use24h) {
    snprintf(clock, clockLen, "%02d:%02d", tmv.tm_hour, tmv.tm_min);
  } else {
    int h12 = tmv.tm_hour % 12;
    if (h12 == 0) h12 = 12;
    snprintf(clock, clockLen, "%d:%02d %s", h12, tmv.tm_min, tmv.tm_hour < 12 ? "AM" : "PM");
  }
  static const char *days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  snprintf(date, dateLen, "%s, %d %s", days[tmv.tm_wday % 7], tmv.tm_mday, months[tmv.tm_mon % 12]);
}

static void upperCopy(char *dst, size_t dstLen, const char *src) {
  setStr(dst, dstLen, src);
  for (char *p = dst; *p; p++) {
    if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 'a' + 'A');
  }
}

const char *reactionIdFromIndex(int idx) {
  if (idx < 0 || (size_t)idx >= UI_REACTION_COUNT) return "idle";
  return UI_REACTIONS[idx].id;
}

int reactionIndexFromId(const char *id) {
  if (!id) return -1;
  for (size_t i = 0; i < UI_REACTION_COUNT; i++) {
    if (strcmp(UI_REACTIONS[i].id, id) == 0) return (int)i;
  }
  return -1;
}

const char *linkErrorName(LinkError e) {
  switch (e) {
    case LinkError::Auth: return "auth";
    case LinkError::Timeout: return "timeout";
    case LinkError::Refused: return "refused";
    case LinkError::Tls: return "tls";
    case LinkError::Network: return "network";
    case LinkError::Host: return "host";
    default: return "none";
  }
}

const char *linkStateName(LinkState s) {
  switch (s) {
    case LinkState::Connecting: return "connecting";
    case LinkState::Connected: return "connected";
    case LinkState::Error: return "error";
    default: return "disabled";
  }
}

bool screenIsReactionState(const ScreenModel &m) {
  return strcmp(m.state, "idle") == 0 || strcmp(m.state, "prepare") == 0 || strcmp(m.state, "printing") == 0 ||
         strcmp(m.state, "paused") == 0 || strcmp(m.state, "finished") == 0 || strcmp(m.state, "error") == 0;
}

/** Maps a Bambu print stage code to a reaction slot, or nullptr if the stage
 *  is not a dedicated preparation/action step (e.g. 0 = printing). */
static const char *stageReactionId(int stgCur) {
  switch (stgCur) {
    case 2:
    case 49:
    case 54:
      return "heating_bed";
    case 7:
    case 15:
      return "heating_nozzle";
    case 13:
    case 59:
      return "homing";
    case 1:
    case 40:
    case 47:
    case 48:
      return "bed_leveling";
    case 14:
      return "nozzle_cleaning";
    case 3:
    case 8:
    case 12:
    case 18:
    case 19:
    case 25:
    case 36:
    case 37:
    case 38:
    case 39:
    case 43:
    case 46:
    case 51:
    case 53:
    case 56:
    case 57:
    case 58:
    case 60:
    case 61:
      return "calibrating";
    case 9:
    case 73:
    case 74:
    case 75:
      return "bed_leveling";
    case 64:
      return "heating_nozzle";
    case 69:
      return "cooling_chamber";
    case 77:
      return "filament_change";
    case 11:
    case 52:
    case 55:
    case 70:
    case 76:
      return "prepare";
    case 4:
      return "filament_change";
    case 22:
      return "filament_unload";
    case 24:
      return "filament_load";
    case 29:
    case 50:
      return "cooling_chamber";
    default:
      return nullptr;
  }
}

/** Pause stage codes that represent an error/blocking condition rather than a
 *  normal user pause. They should surface the error reaction instead of
 *  "paused". */
static bool stageIsErrorPause(int stgCur) {
  switch (stgCur) {
    case 6:   // paused_filament_runout
    case 17:  // paused_front_cover_falling
    case 20:  // paused_nozzle_temperature_malfunction
    case 21:  // paused_heat_bed_temperature_malfunction
    case 23:  // paused_skipped_step
    case 26:  // paused_ams_lost
    case 27:  // paused_low_fan_speed_heat_break
    case 28:  // paused_chamber_temperature_control_error
    case 32:  // paused_nozzle_filament_covered_detected
    case 33:  // paused_cutter_error
    case 34:  // paused_first_layer_error
    case 35:  // paused_nozzle_clog
      return true;
    default:
      return false;
  }
}

const char *resolveReactionId(const PrinterStatus &p, uint32_t nowMs) {
  const bool running = strcmp(p.state, "RUNNING") == 0;
  const bool prepare = strcmp(p.state, "PREPARE") == 0;
  // FINISH/FAILED always win over a stage code; some printers keep the last
  // preparation stage around while finishing/failing.
  if (strcmp(p.state, "FINISH") == 0) {
    // Keep the "finished" reaction visible for 30 minutes, then fall back to idle (stock behaviour).
    if (p.finishSinceMs > 0 && nowMs > p.finishSinceMs && (nowMs - p.finishSinceMs) > 30UL * 60UL * 1000UL) return "idle";
    return "finished";
  }
  if (strcmp(p.state, "FAILED") == 0) return "failed";
  if (strcmp(p.state, "PAUSE") == 0) {
    // A pause caused by an active HMS/print error (e.g. build plate marker not
    // detected) is shown as an error, not as a regular user pause.
    if (p.hmsCount > 0 || p.printError != 0 || stageIsErrorPause(p.stgCur)) return "failed";
    return "paused";
  }
  if (running || prepare) {
    // Newer printers (e.g. P2S) keep gcode_state = RUNNING during the whole
    // preparation sequence and only vary stg_cur. Honor dedicated stage codes
    // in both states so heating/homing/leveling/cleaning/etc. are shown.
    // Active heating always wins over non-heating prep stages: printers often
    // report a calibration/generic stage while the nozzle or bed is still far
    // below its target temperature. Explicit heating stage codes stay as-is.
    const char *stage = stageReactionId(p.stgCur);
    const bool heatingStage = stage && (strcmp(stage, "heating_nozzle") == 0 || strcmp(stage, "heating_bed") == 0);
    if (!heatingStage) {
      if (p.nozzleTarget > 0.0f && p.nozzleTarget > p.nozzle + 5.0f) return "heating_nozzle";
      if (p.bedTarget > 0.0f && p.bedTarget > p.bed + 5.0f) return "heating_bed";
    }
    const bool prePrint = p.progress <= 0 && p.layerCur <= 0;
    if (stage && (strcmp(stage, "prepare") != 0 || prepare || prePrint)) return stage;
    if (running) return "printing";
    return "prepare";
  }
  if (p.hmsCount > 0) return "failed";
  return "idle";
}

PrinterStatus demoPrinterForReaction(const char *slot, const char *printerName) {
  PrinterStatus p;
  memset(&p, 0, sizeof(p));
  p.hasData = true;
  setStr(p.state, sizeof(p.state), "RUNNING");
  p.stgCur = 0;
  p.progress = 42;
  p.remainingMin = 84;
  p.layerCur = 126;
  p.layerTotal = 300;
  p.plateNum = 2;
  setStr(p.job, sizeof(p.job), "Aurora Benchy.3mf");
  p.nozzle = 219.6f;
  p.nozzleTarget = 220.0f;
  p.bed = 59.8f;
  p.bedTarget = 60.0f;
  p.chamber = 38.4f;
  p.speedPct = 100;
  p.wifiSignal = -52;
  p.msgCount = 412;
  (void)printerName;

  if (!slot) return p;

  if (strcmp(slot, "paused") == 0) {
    setStr(p.state, sizeof(p.state), "PAUSE");
  } else if (strcmp(slot, "finished") == 0) {
    setStr(p.state, sizeof(p.state), "FINISH");
    p.progress = 100;
    p.layerCur = 300;
    p.remainingMin = 0;
    p.nozzle = 212.4f;
    p.nozzleTarget = 0.0f;
    p.bed = 54.6f;
    p.bedTarget = 0.0f;
  } else if (strcmp(slot, "failed") == 0) {
    setStr(p.state, sizeof(p.state), "FAILED");
    p.hmsCount = 1;
    p.hmsAttr = 0x03000100u;
    p.hmsCodeNum = 0x00010002u;
    setStr(p.hmsCode, sizeof(p.hmsCode), "0300-0100-0001-0002");
    setStr(p.hmsMsg, sizeof(p.hmsMsg), "Heatbed temperature malfunction");
  } else if (strcmp(slot, "idle") == 0) {
    setStr(p.state, sizeof(p.state), "IDLE");
    p.progress = 0;
    p.plateNum = 0;
    p.job[0] = '\0';
    p.layerCur = 0;
    p.layerTotal = 0;
    p.remainingMin = 0;
    p.nozzle = 28.4f;
    p.nozzleTarget = 0.0f;
    p.bed = 26.1f;
    p.bedTarget = 0.0f;
    p.chamber = 27.0f;
  } else {
    struct Stage {
      const char *id;
      int stg;
      float nozzle, nozzleTarget, bed, bedTarget;
    };
    static const Stage stages[] = {
        {"prepare", 0, 219.6f, 220.0f, 59.8f, 60.0f},
        {"heating_nozzle", 7, 184.2f, 220.0f, 58.5f, 60.0f},
        {"heating_bed", 2, 92.0f, 220.0f, 41.3f, 60.0f},
        {"homing", 13, 219.8f, 220.0f, 59.9f, 60.0f},
        {"bed_leveling", 1, 219.5f, 220.0f, 59.7f, 60.0f},
        {"nozzle_cleaning", 14, 219.4f, 220.0f, 59.8f, 60.0f},
        {"calibrating", 8, 219.6f, 220.0f, 59.9f, 60.0f},
        {"filament_change", 4, 218.0f, 220.0f, 59.5f, 60.0f},
        {"filament_unload", 22, 219.0f, 220.0f, 59.5f, 60.0f},
        {"filament_load", 24, 219.0f, 220.0f, 59.5f, 60.0f},
        {"cooling_chamber", 29, 120.0f, 0.0f, 52.0f, 0.0f},
    };
    for (const Stage &s : stages) {
      if (strcmp(slot, s.id) == 0) {
        setStr(p.state, sizeof(p.state), "PREPARE");
        p.stgCur = s.stg;
        p.nozzle = s.nozzle;
        p.nozzleTarget = s.nozzleTarget;
        p.bed = s.bed;
        p.bedTarget = s.bedTarget;
        p.progress = 0;
        break;
      }
    }
  }
  return p;
}

bool buildWifiQrBits(const char *ssid, const char *pass, QrBits &out) {
  memset(&out, 0, sizeof(out));
  char payload[160];
  snprintf(payload, sizeof(payload), "WIFI:T:WPA;S:%s;P:%s;;", ssid ? ssid : "", pass ? pass : "");
  uint8_t version = strlen(payload) <= 70 ? 4 : 5;
  uint8_t modules[512];
  if (qrcode_getBufferSize(version) > sizeof(modules)) return false;
  QRCode qr;
  if (qrcode_initText(&qr, modules, version, ECC_LOW, payload) != 0) return false;
  if (qr.size > 41) return false;
  out.size = qr.size;
  for (uint8_t y = 0; y < qr.size; y++) {
    for (uint8_t x = 0; x < qr.size; x++) {
      if (qrcode_getModule(&qr, x, y)) out.rows[y][x >> 3] |= (uint8_t)(1u << (x & 7));
    }
  }
  return true;
}

static void fillPrepareCopy(const char *reaction, const PrinterStatus &p, char *title, size_t titleLen, char *subtitle, size_t subLen) {
  if (strcmp(reaction, "heating_nozzle") == 0) {
    setStr(title, titleLen, "Heating nozzle");
    char t[10];
    formatTemp(t, sizeof(t), p.nozzleTarget);
    snprintf(subtitle, subLen, "Target %s", t);
  } else if (strcmp(reaction, "heating_bed") == 0) {
    setStr(title, titleLen, "Heating bed");
    char t[10];
    formatTemp(t, sizeof(t), p.bedTarget);
    snprintf(subtitle, subLen, "Target %s", t);
  } else if (strcmp(reaction, "homing") == 0) {
    setStr(title, titleLen, "Homing");
    setStr(subtitle, subLen, "Finding the origin");
  } else if (strcmp(reaction, "bed_leveling") == 0) {
    setStr(title, titleLen, "Bed leveling");
    setStr(subtitle, subLen, "Probing the bed mesh");
  } else if (strcmp(reaction, "nozzle_cleaning") == 0) {
    setStr(title, titleLen, "Cleaning nozzle");
    setStr(subtitle, subLen, "Wiping the nozzle");
  } else if (strcmp(reaction, "calibrating") == 0) {
    setStr(title, titleLen, "Calibrating");
    setStr(subtitle, subLen, "Flow & vibration");
  } else if (strcmp(reaction, "filament_change") == 0) {
    setStr(title, titleLen, "Changing filament");
    setStr(subtitle, subLen, "Swapping filament");
  } else if (strcmp(reaction, "filament_unload") == 0) {
    setStr(title, titleLen, "Unloading filament");
    setStr(subtitle, subLen, "Retracting filament");
  } else if (strcmp(reaction, "filament_load") == 0) {
    setStr(title, titleLen, "Loading filament");
    setStr(subtitle, subLen, "Feeding new filament");
  } else if (strcmp(reaction, "cooling_chamber") == 0) {
    setStr(title, titleLen, "Cooling chamber");
    char t[10];
    formatTemp(t, sizeof(t), p.chamber);
    snprintf(subtitle, subLen, "Chamber %s", t);
  } else {
    setStr(title, titleLen, "Preparing print");
    setStr(subtitle, subLen, "Getting everything ready");
  }
}

static void applyTone(ScreenModel &m, const char *tone) { setStr(m.statusTone, sizeof(m.statusTone), tone); }

void screenModelInit(ScreenModel &out) {
  memset(&out, 0, sizeof(out));
  setStr(out.state, sizeof(out.state), "boot");
  setStr(out.reaction, sizeof(out.reaction), "idle");
  setStr(out.status, sizeof(out.status), "BOOTING");
  applyTone(out, "accent");
  setStr(out.title, sizeof(out.title), "BambuTagger");
  setStr(out.subtitle, sizeof(out.subtitle), "FACEBUDDY");
  out.busy = true;
  out.showTemps = true;
  out.showJob = true;
  out.showClock = true;
}

void screenModelBuild(const ScreenContext &ctx, ScreenModel &m) {
  memset(&m, 0, sizeof(m));
  const DisplayConfig &d = ctx.cfg->display;
  const NetInfo &net = *ctx.net;
  const PrinterStatus &pr = *ctx.printer;
  const char *forced = ctx.forced ? ctx.forced : "";

  formatClock(m.clock, sizeof(m.clock), m.date, sizeof(m.date), ctx.epoch, d.tzOffsetMin, d.use24h);
  upperCopy(m.printerName, sizeof(m.printerName), ctx.cfg->printer.name[0] ? ctx.cfg->printer.name : "Bambu Lab");
  formatTemp(m.nozzle, sizeof(m.nozzle), pr.nozzle);
  formatTemp(m.bed, sizeof(m.bed), pr.bed);
  formatTemp(m.chamber, sizeof(m.chamber), pr.chamber);
  m.showTemps = d.showTemps;
  m.showJob = d.showJob;
  m.showClock = d.showClock;
  setStr(m.forced, sizeof(m.forced), forced);
  setStr(m.status, sizeof(m.status), "READY");
  applyTone(m, "success");
  setStr(m.reaction, sizeof(m.reaction), "idle");
  m.gif = false;

  // ---------- forced previews -------------------------------------------
  if (forced[0] != '\0') {
    if (strcmp(forced, "setup") == 0) {
      setStr(m.state, sizeof(m.state), "setup");
      setStr(m.status, sizeof(m.status), "SETUP MODE");
      applyTone(m, "accent");
      buildWifiQrBits(net.apSsid[0] ? net.apSsid : "BambuTagger-FaceBuddy_A1B2C3", ctx.cfg->wifi.apPass, m.qr);
      setStr(m.subtitle, sizeof(m.subtitle), net.apSsid[0] ? net.apSsid : "BambuTagger-FaceBuddy_A1B2C3");
      setStr(m.footer, sizeof(m.footer), net.apIp[0] ? net.apIp : "192.168.254.1");
      return;
    }
    if (strcmp(forced, "wifi_connecting") == 0) {
      setStr(m.state, sizeof(m.state), "wifi_connecting");
      setStr(m.status, sizeof(m.status), "WI-FI");
      applyTone(m, "accent");
      m.busy = true;
      setStr(m.title, sizeof(m.title), "Connecting");
      setStr(m.subtitle, sizeof(m.subtitle), net.ssid[0] ? net.ssid : "HomeNetwork");
      setStr(m.footer, sizeof(m.footer), "Please wait");
      return;
    }
    if (strcmp(forced, "printer_connecting") == 0) {
      setStr(m.state, sizeof(m.state), "printer_connecting");
      setStr(m.status, sizeof(m.status), "PRINTER");
      applyTone(m, "accent");
      m.busy = true;
      setStr(m.title, sizeof(m.title), "Connecting");
      char sub[48];
      snprintf(sub, sizeof(sub), "to %s", ctx.cfg->printer.name[0] ? ctx.cfg->printer.name : "X1 Carbon");
      setStr(m.subtitle, sizeof(m.subtitle), sub);
      setStr(m.footer, sizeof(m.footer), ctx.cfg->printer.host[0] ? ctx.cfg->printer.host : "192.168.1.50");
      return;
    }
    if (strcmp(forced, "no_printer") == 0) {
      setStr(m.state, sizeof(m.state), "no_printer");
      setStr(m.status, sizeof(m.status), "SET UP PRINTER");
      applyTone(m, "accent");
      m.busy = false;
      setStr(m.title, sizeof(m.title), "No printer");
      setStr(m.subtitle, sizeof(m.subtitle), "Open the web UI");
      char f[44];
      snprintf(f, sizeof(f), "http://%s.local", net.hostname[0] ? net.hostname : "bambutagger-facebuddy");
      setStr(m.footer, sizeof(m.footer), f);
      return;
    }
    if (strcmp(forced, "ota") == 0) {
      setStr(m.state, sizeof(m.state), "ota");
      setStr(m.status, sizeof(m.status), "FIRMWARE UPDATE");
      applyTone(m, "accent");
      m.busy = true;
      m.otaProgress = 63;
      m.progress = 63;
      setStr(m.footer, sizeof(m.footer), "Do not power off");
      return;
    }
    if (strcmp(forced, "boot") == 0) {
      setStr(m.state, sizeof(m.state), "boot");
      setStr(m.status, sizeof(m.status), "BOOTING");
      applyTone(m, "accent");
      m.busy = true;
      setStr(m.title, sizeof(m.title), "BambuTagger");
      setStr(m.subtitle, sizeof(m.subtitle), "FACEBUDDY");
      char f[24];
      snprintf(f, sizeof(f), "v%s", ctx.version ? ctx.version : "1.0.0");
      setStr(m.footer, sizeof(m.footer), f);
      return;
    }
    if (strcmp(forced, "sleep") == 0) {
      setStr(m.state, sizeof(m.state), "sleep");
      m.status[0] = '\0';
      m.busy = false;
      return;
    }
  }

  // ---------- live system states -----------------------------------------
  if (forced[0] == '\0') {
    if (!net.staConnected) {
      if (net.ssid[0] == '\0') {
        setStr(m.state, sizeof(m.state), "setup");
        setStr(m.status, sizeof(m.status), "SETUP MODE");
        applyTone(m, "accent");
        buildWifiQrBits(net.apSsid, ctx.cfg->wifi.apPass, m.qr);
        setStr(m.subtitle, sizeof(m.subtitle), net.apSsid);
        setStr(m.footer, sizeof(m.footer), net.apIp);
        return;
      }
      setStr(m.state, sizeof(m.state), "wifi_connecting");
      setStr(m.status, sizeof(m.status), "WI-FI");
      applyTone(m, "accent");
      m.busy = true;
      setStr(m.title, sizeof(m.title), "Connecting");
      setStr(m.subtitle, sizeof(m.subtitle), net.ssid);
      setStr(m.footer, sizeof(m.footer), "Please wait");
      return;
    }
    if (!ctx.printerConfigured) {
      setStr(m.state, sizeof(m.state), "no_printer");
      setStr(m.status, sizeof(m.status), "SET UP PRINTER");
      applyTone(m, "accent");
      m.busy = false;
      setStr(m.title, sizeof(m.title), "No printer");
      setStr(m.subtitle, sizeof(m.subtitle), "Open the web UI");
      char f[44];
      snprintf(f, sizeof(f), "http://%s.local", net.hostname[0] ? net.hostname : "bambutagger-facebuddy");
      setStr(m.footer, sizeof(m.footer), f);
      return;
    }
    if (ctx.link == LinkState::Connecting || ctx.link == LinkState::Error || ctx.link == LinkState::Disabled) {
      setStr(m.state, sizeof(m.state), "printer_connecting");
      setStr(m.status, sizeof(m.status), "PRINTER");
      if (ctx.link == LinkState::Connecting) {
        applyTone(m, "accent");
        m.busy = true;
        setStr(m.title, sizeof(m.title), "Connecting");
        char sub[48];
        snprintf(sub, sizeof(sub), "to %s", ctx.cfg->printer.name[0] ? ctx.cfg->printer.name : "printer");
        setStr(m.subtitle, sizeof(m.subtitle), sub);
        setStr(m.footer, sizeof(m.footer), ctx.cfg->printer.host);
      } else {
        applyTone(m, "danger");
        m.busy = false;
        switch (ctx.linkError) {
          case LinkError::Auth:
            setStr(m.title, sizeof(m.title), "Access denied");
            setStr(m.subtitle, sizeof(m.subtitle), "Check access code");
            break;
          case LinkError::Host:
            setStr(m.title, sizeof(m.title), "Host not found");
            setStr(m.subtitle, sizeof(m.subtitle), "Check printer IP");
            break;
          case LinkError::Tls:
            setStr(m.title, sizeof(m.title), "Secure link failed");
            setStr(m.subtitle, sizeof(m.subtitle), "Check printer firmware");
            break;
          default:
            setStr(m.title, sizeof(m.title), "Printer unreachable");
            setStr(m.subtitle, sizeof(m.subtitle), "Check IP and network");
            break;
        }
        setStr(m.footer, sizeof(m.footer), ctx.cfg->printer.host);
      }
      return;
    }
  }

  // ---------- reaction pipeline ------------------------------------------
  const bool live = forced[0] == '\0';
  const PrinterStatus demo = live ? PrinterStatus{} : demoPrinterForReaction(forced, ctx.cfg->printer.name);
  const PrinterStatus &p = live ? pr : demo;
  const char *reaction = resolveReactionId(p, ctx.nowMs);
  setStr(m.reaction, sizeof(m.reaction), reaction);

  const char *nameSrc = live ? (ctx.cfg->printer.name[0] ? ctx.cfg->printer.name : "Bambu Lab")
                             : (ctx.cfg->printer.name[0] ? ctx.cfg->printer.name : "X1 Carbon");
  upperCopy(m.printerName, sizeof(m.printerName), nameSrc);
  formatTemp(m.nozzle, sizeof(m.nozzle), p.nozzle);
  formatTemp(m.bed, sizeof(m.bed), p.bed);
  formatTemp(m.chamber, sizeof(m.chamber), p.chamber);
  // Job name without the "_plate_N" suffix the printer appends for multi-plate
  // prints; the plate number gets its own line below the job name.
  {
    char clean[96];
    setStr(clean, sizeof(clean), d.showJob ? p.job : "");
    char *suf = strstr(clean, "_plate_");
    if (suf && suf > clean) {
      const char *dg = suf + 7;
      bool allDigits = (*dg != '\0');
      for (const char *q = dg; *q; q++) {
        if (*q < '0' || *q > '9') { allDigits = false; break; }
      }
      if (allDigits) *suf = '\0';
    }
    setStr(m.job, sizeof(m.job), clean);
  }
  if (p.plateNum > 0) snprintf(m.plate, sizeof(m.plate), "Plate %u", (unsigned)p.plateNum);
  if (p.layerTotal > 0) snprintf(m.layer, sizeof(m.layer), "Layer %d / %d", p.layerCur, p.layerTotal);

  if (strcmp(reaction, "printing") == 0 || strcmp(reaction, "paused") == 0 || strcmp(reaction, "finished") == 0) {
    const bool finished = strcmp(reaction, "finished") == 0;
    const bool paused = strcmp(reaction, "paused") == 0;
    setStr(m.state, sizeof(m.state), reaction);
    setStr(m.status, sizeof(m.status), finished ? "FINISHED" : paused ? "PAUSED" : "PRINTING");
    applyTone(m, paused ? "warning" : finished ? "success" : "accent");
    m.progress = finished ? 100 : (p.progress < 0 ? 0 : p.progress > 100 ? 100 : p.progress);
    if (finished) setStr(m.eta, sizeof(m.eta), "Print complete");
    else formatEta(m.eta, sizeof(m.eta), p.remainingMin);
    // FaceBuddy system error notices (camera/preview unreachable) are shown in
    // place of the job name line while the error persists.
    if (ctx.camError && ctx.thumbError) setStr(m.notice, sizeof(m.notice), "Kamera & Vorschau offline");
    else if (ctx.camError) setStr(m.notice, sizeof(m.notice), "Kamera nicht erreichbar");
    else if (ctx.thumbError) setStr(m.notice, sizeof(m.notice), "Vorschau nicht verfügbar");
    return;
  }

  if (strcmp(reaction, "failed") == 0) {
    setStr(m.state, sizeof(m.state), "error");
    setStr(m.status, sizeof(m.status), "ERROR");
    applyTone(m, "danger");
    // Clear German error text from the bundled HMS database; fall back to the
    // printer-provided message or the error code.
    char msg[128] = {};
    bool haveText = false;
    if (p.hmsAttr || p.hmsCodeNum) haveText = hmsLookupText(p.hmsAttr, p.hmsCodeNum, msg, sizeof(msg));
    if (!haveText && p.printError) haveText = hmsLookupError(p.printError, msg, sizeof(msg));
    if (!haveText && p.hmsMsg[0]) {
      setStr(msg, sizeof(msg), p.hmsMsg);
      haveText = true;
    }
    if (strcmp(p.state, "FAILED") == 0) setStr(m.title, sizeof(m.title), "Druck fehlgeschlagen");
    else setStr(m.title, sizeof(m.title), "Druckerfehler");
    if (haveText) {
      setStr(m.subtitle, sizeof(m.subtitle), msg);
    } else if (p.hmsCode[0]) {
      char t[48];
      snprintf(t, sizeof(t), "Code %s", p.hmsCode);
      setStr(m.subtitle, sizeof(m.subtitle), t);
    } else {
      setStr(m.subtitle, sizeof(m.subtitle), "Bitte Bambu Studio oder Handy prüfen");
    }
    return;
  }

  if (strcmp(reaction, "idle") == 0) {
    setStr(m.state, sizeof(m.state), "idle");
    setStr(m.status, sizeof(m.status), "READY");
    applyTone(m, "success");
    m.job[0] = '\0';
    return;
  }

  // prepare family
  setStr(m.state, sizeof(m.state), "prepare");
  setStr(m.status, sizeof(m.status), "PREPARING");
  applyTone(m, "accent");
  fillPrepareCopy(reaction, p, m.title, sizeof(m.title), m.subtitle, sizeof(m.subtitle));
}
