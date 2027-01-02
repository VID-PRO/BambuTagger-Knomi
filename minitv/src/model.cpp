#include "model.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static void setStr(char *dst, size_t dstLen, const char *src) {
  if (!dst || dstLen == 0) return;
  if (!src) src = "";
  strncpy(dst, src, dstLen - 1);
  dst[dstLen - 1] = '\0';
}

static void upperCopy(char *dst, size_t dstLen, const char *src) {
  setStr(dst, dstLen, src);
  for (char *p = dst; *p; p++) {
    if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 'a' + 'A');
  }
}

static void formatTemp(char *out, size_t len, float v) {
  if (!isfinite(v) || v <= -50.0f) {
    setStr(out, len, "--");
    return;
  }
  snprintf(out, len, "%dC", (int)lroundf(v));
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

static void formatClock(char *clock, size_t clockLen, char *date, size_t dateLen,
                        time_t epoch, int tzOffsetMin, bool use24h) {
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
  static const char *days[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
  static const char *months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                  "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
  snprintf(date, dateLen, "%s, %d %s", days[tmv.tm_wday % 7], tmv.tm_mday, months[tmv.tm_mon % 12]);
}

static const char *resolveReactionId(const PrinterStatus &p, uint32_t nowMs) {
  char st[16];
  setStr(st, sizeof(st), p.state);
  for (char *q = st; *q; q++) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 'a' + 'A');
  if (strcmp(st, "RUNNING") == 0) return "printing";
  if (strcmp(st, "PAUSE") == 0 || strcmp(st, "PAUSED") == 0) return "paused";
  if (strcmp(st, "FINISH") == 0 || strcmp(st, "FINISHED") == 0) {
    if (p.finishSinceMs > 0 && nowMs > p.finishSinceMs &&
        (nowMs - p.finishSinceMs) > 30UL * 60UL * 1000UL) return "idle";
    return "finished";
  }
  if (strcmp(st, "FAILED") == 0) return "failed";
  if (strcmp(st, "PREPARE") == 0 || strcmp(st, "PREPARING") == 0) {
    switch (p.stgCur) {
      case 2: case 49: case 54: return "heating_bed";
      case 7: case 15: return "heating_nozzle";
      case 13: case 59: return "homing";
      case 1: case 40: case 47: case 48: return "bed_leveling";
      case 14: return "nozzle_cleaning";
      case 3: case 8: case 12: case 18: case 19: case 25: case 36: case 37:
      case 38: case 39: case 43: case 46: case 56: case 57: case 58: case 60:
      case 61:
        return "calibrating";
      case 4: return "filament_change";
      case 22: return "filament_unload";
      case 24: return "filament_load";
      case 29: case 50: return "cooling_chamber";
      default:
        if (p.nozzleTarget > p.nozzle + 3.0f) return "heating_nozzle";
        if (p.bedTarget > p.bed + 3.0f) return "heating_bed";
        return "prepare";
    }
  }
  if (p.errorCode[0]) return "failed";
  return "idle";
}

static void fillPrepareCopy(const char *reaction, const PrinterStatus &p,
                            char *title, size_t titleLen, char *subtitle, size_t subLen) {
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

static void demoPrinterForReaction(const char *slot, PrinterStatus &p) {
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
  p.msgCount = 412;
  if (!slot || !slot[0]) return;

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
    setStr(p.errorCode, sizeof(p.errorCode), "0300-0100-0001-0002");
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
      { "prepare", 0, 218.6f, 220.0f, 58.8f, 60.0f },
      { "heating_nozzle", 7, 184.2f, 220.0f, 58.5f, 60.0f },
      { "heating_bed", 2, 92.0f, 220.0f, 41.3f, 60.0f },
      { "homing", 13, 219.8f, 220.0f, 59.9f, 60.0f },
      { "bed_leveling", 1, 219.5f, 220.0f, 59.7f, 60.0f },
      { "nozzle_cleaning", 14, 219.4f, 220.0f, 59.8f, 60.0f },
      { "calibrating", 8, 219.6f, 220.0f, 59.9f, 60.0f },
      { "filament_change", 4, 218.0f, 220.0f, 59.5f, 60.0f },
      { "filament_unload", 22, 219.0f, 220.0f, 59.5f, 60.0f },
      { "filament_load", 24, 219.0f, 220.0f, 59.5f, 60.0f },
      { "cooling_chamber", 29, 120.0f, 0.0f, 52.0f, 0.0f },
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
}

static void applyTone(ScreenModel &m, const char *tone) {
  setStr(m.statusTone, sizeof(m.statusTone), tone);
}

void modelInit(ScreenModel &m) {
  memset(&m, 0, sizeof(m));
  setStr(m.state, sizeof(m.state), "boot");
  setStr(m.status, sizeof(m.status), "BOOTING");
  applyTone(m, "accent");
  setStr(m.title, sizeof(m.title), "BambuTagger");
  setStr(m.subtitle, sizeof(m.subtitle), "MiniTV");
  m.busy = true;
  m.showTemps = true;
  m.showJob = true;
  m.showClock = true;
}

bool modelPreviewValid(const char *id) {
  if (!id || !id[0]) return true;
  static const char *const ids[] = {
    "idle", "prepare", "heating_nozzle", "heating_bed", "homing", "bed_leveling",
    "nozzle_cleaning", "calibrating", "filament_change", "filament_unload",
    "filament_load", "cooling_chamber", "printing", "paused", "finished", "failed",
  };
  for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
    if (strcmp(id, ids[i]) == 0) return true;
  }
  return false;
}

const char *modelPreviewLabel(const char *id) {
  if (!id || !id[0]) return "Live";
  if (strcmp(id, "printing") == 0) return "Printing";
  if (strcmp(id, "paused") == 0) return "Paused";
  if (strcmp(id, "finished") == 0) return "Finished";
  if (strcmp(id, "failed") == 0) return "Failed";
  if (strcmp(id, "idle") == 0) return "Idle";
  if (strcmp(id, "heating_nozzle") == 0) return "Heating nozzle";
  if (strcmp(id, "heating_bed") == 0) return "Heating bed";
  return "Prepare";
}

void modelBuild(ScreenModel &m, const AppConfig &cfg, const PrinterStatus &liveStatus,
                const LinkInfo &link, bool apMode, bool wifiConnected, const char *ip,
                const char *preview, uint32_t nowMs) {
  memset(&m, 0, sizeof(m));
  const char *forced = preview ? preview : "";

  time_t epoch = time(nullptr);
  formatClock(m.clock, sizeof(m.clock), m.date, sizeof(m.date), epoch, cfg.utcOffsetMin, cfg.use24h);
  upperCopy(m.printerName, sizeof(m.printerName), cfg.printerName[0] ? cfg.printerName : "Bambu Lab");
  formatTemp(m.nozzle, sizeof(m.nozzle), liveStatus.nozzle);
  formatTemp(m.bed, sizeof(m.bed), liveStatus.bed);
  formatTemp(m.chamber, sizeof(m.chamber), liveStatus.chamber);
  m.showTemps = cfg.showTemps != 0;
  m.showJob = cfg.showJob != 0;
  m.showClock = cfg.showClock != 0;
  setStr(m.status, sizeof(m.status), "READY");
  applyTone(m, "success");

  // ---------- live system states ----------
  if (!forced[0]) {
    if (apMode) {
      setStr(m.state, sizeof(m.state), "setup");
      setStr(m.status, sizeof(m.status), "SETUP MODE");
      applyTone(m, "accent");
      setStr(m.subtitle, sizeof(m.subtitle), MINITV_AP_SSID);
      setStr(m.footer, sizeof(m.footer), "http://192.168.4.1");
      m.busy = false;
      return;
    }
    if (!wifiConnected) {
      setStr(m.state, sizeof(m.state), "wifi_connecting");
      setStr(m.status, sizeof(m.status), "WI-FI");
      applyTone(m, "accent");
      m.busy = true;
      setStr(m.title, sizeof(m.title), "Connecting");
      setStr(m.subtitle, sizeof(m.subtitle), cfg.wifiSsid);
      setStr(m.footer, sizeof(m.footer), "Please wait");
      return;
    }
    const bool printerConfigured = (cfg.printerHost[0] != '\0' && cfg.printerSerial[0] != '\0');
    if (!printerConfigured) {
      setStr(m.state, sizeof(m.state), "no_printer");
      setStr(m.status, sizeof(m.status), "SET UP PRINTER");
      applyTone(m, "accent");
      m.busy = false;
      setStr(m.title, sizeof(m.title), "No printer");
      setStr(m.subtitle, sizeof(m.subtitle), "Open the web UI");
      char f[48];
      snprintf(f, sizeof(f), "http://%s.local", cfg.hostname);
      setStr(m.footer, sizeof(m.footer), f);
      return;
    }
    if (link.state == LINK_DISABLED) {
      setStr(m.state, sizeof(m.state), "printer_connecting");
      setStr(m.status, sizeof(m.status), "PRINTER");
      applyTone(m, "accent");
      m.busy = true;
      setStr(m.title, sizeof(m.title), "Connecting");
      char sub[48];
      snprintf(sub, sizeof(sub), "to %s", cfg.printerName[0] ? cfg.printerName : "printer");
      setStr(m.subtitle, sizeof(m.subtitle), sub);
      setStr(m.footer, sizeof(m.footer), cfg.printerHost);
      return;
    }
    if (link.state == LINK_CONNECTING || link.state == LINK_ERROR) {
      setStr(m.state, sizeof(m.state), "printer_connecting");
      setStr(m.status, sizeof(m.status), "PRINTER");
      if (link.state == LINK_CONNECTING) {
        applyTone(m, "accent");
        m.busy = true;
        setStr(m.title, sizeof(m.title), "Connecting");
        char sub[48];
        snprintf(sub, sizeof(sub), "to %s", cfg.printerName[0] ? cfg.printerName : "printer");
        setStr(m.subtitle, sizeof(m.subtitle), sub);
        setStr(m.footer, sizeof(m.footer), cfg.printerHost);
      } else {
        applyTone(m, "danger");
        m.busy = false;
        // Translate the client's compact error detail into FaceBuddy-style copy.
        if (strstr(link.detail, "rc=4") || strstr(link.detail, "rc=5") ||
            strstr(link.detail, "uthorized") || strstr(link.detail, "credentials")) {
          setStr(m.title, sizeof(m.title), "Access denied");
          setStr(m.subtitle, sizeof(m.subtitle), "Check access code");
        } else if (strstr(link.detail, "imeout")) {
          setStr(m.title, sizeof(m.title), "Connection timeout");
          setStr(m.subtitle, sizeof(m.subtitle), "Check printer IP");
        } else if (strstr(link.detail, "memory")) {
          setStr(m.title, sizeof(m.title), "Out of memory");
          setStr(m.subtitle, sizeof(m.subtitle), "Restart the device");
        } else {
          setStr(m.title, sizeof(m.title), "Printer unreachable");
          setStr(m.subtitle, sizeof(m.subtitle), "Check IP and network");
        }
        setStr(m.footer, sizeof(m.footer), cfg.printerHost);
      }
      return;
    }
    // LINK_CONNECTED but no status data yet: show a short waiting state
    // (the first push_status arrives every second after subscribing).
    if (!liveStatus.hasData) {
      setStr(m.state, sizeof(m.state), "printer_connecting");
      setStr(m.status, sizeof(m.status), "PRINTER");
      applyTone(m, "accent");
      m.busy = true;
      setStr(m.title, sizeof(m.title), "Waiting");
      setStr(m.subtitle, sizeof(m.subtitle), "for printer data");
      setStr(m.footer, sizeof(m.footer), cfg.printerHost);
      return;
    }
  }

  // ---------- reaction pipeline (live or forced demo) ----------
  PrinterStatus demo;
  if (forced[0]) demoPrinterForReaction(forced, demo);
  const PrinterStatus &p = forced[0] ? demo : liveStatus;
  const char *reaction = resolveReactionId(p, nowMs);

  formatTemp(m.nozzle, sizeof(m.nozzle), p.nozzle);
  formatTemp(m.bed, sizeof(m.bed), p.bed);
  formatTemp(m.chamber, sizeof(m.chamber), p.chamber);

  // Job name without the "_plate_N" suffix the printer appends for multi-plate prints.
  {
    char clean[96];
    setStr(clean, sizeof(clean), cfg.showJob ? p.job : "");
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

  if (strcmp(reaction, "printing") == 0 || strcmp(reaction, "paused") == 0 ||
      strcmp(reaction, "finished") == 0) {
    const bool finished = strcmp(reaction, "finished") == 0;
    const bool paused = strcmp(reaction, "paused") == 0;
    setStr(m.state, sizeof(m.state), reaction);
    setStr(m.status, sizeof(m.status), finished ? "FINISHED" : paused ? "PAUSED" : "PRINTING");
    applyTone(m, paused ? "warning" : finished ? "success" : "accent");
    m.progress = finished ? 100 : (p.progress < 0 ? 0 : p.progress > 100 ? 100 : p.progress);
    if (finished) setStr(m.eta, sizeof(m.eta), "Print complete");
    else formatEta(m.eta, sizeof(m.eta), p.remainingMin);
    return;
  }

  if (strcmp(reaction, "failed") == 0) {
    setStr(m.state, sizeof(m.state), "error");
    setStr(m.status, sizeof(m.status), "ERROR");
    applyTone(m, "danger");
    char stUp[16];
    setStr(stUp, sizeof(stUp), p.state);
    for (char *q = stUp; *q; q++) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 'a' + 'A');
    if (strcmp(stUp, "FAILED") == 0) setStr(m.title, sizeof(m.title), "Print failed");
    else setStr(m.title, sizeof(m.title), "Printer error");
    if (p.errorCode[0]) {
      char t[40];
      snprintf(t, sizeof(t), "Code %s", p.errorCode);
      setStr(m.subtitle, sizeof(m.subtitle), t);
    } else {
      setStr(m.subtitle, sizeof(m.subtitle), "Check printer");
    }
    return;
  }

  if (strcmp(reaction, "idle") == 0) {
    setStr(m.state, sizeof(m.state), "idle");
    setStr(m.status, sizeof(m.status), "READY");
    applyTone(m, "success");
    return;
  }

  // prepare family
  setStr(m.state, sizeof(m.state), "prepare");
  setStr(m.status, sizeof(m.status), "PREPARING");
  applyTone(m, "accent");
  fillPrepareCopy(reaction, p, m.title, sizeof(m.title), m.subtitle, sizeof(m.subtitle));
}
