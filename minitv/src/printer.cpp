#include "printer.h"

#include <ArduinoJson.h>
#include <stdlib.h>
#include <string.h>

static void copyStr(char *dst, size_t dstLen, const char *src) {
  if (!dst || dstLen == 0) return;
  if (!src) src = "";
  strncpy(dst, src, dstLen - 1);
  dst[dstLen - 1] = '\0';
}

static void urlDecode(const char *src, char *dst, size_t dstLen) {
  size_t i = 0;
  while (src && *src && i + 1 < dstLen) {
    if (*src == '%' && src[1] && src[2]) {
      char hex[3] = { src[1], src[2], 0 };
      dst[i++] = (char)strtol(hex, nullptr, 16);
      src += 3;
    } else if (*src == '+') {
      dst[i++] = ' ';
      src++;
    } else {
      dst[i++] = *src++;
    }
  }
  if (dstLen) dst[i] = '\0';
}

// Plate number fallback from ".../Metadata/plate_4.gcode" or "MyJob_plate_4".
static uint16_t parsePlateFrom(const char *s) {
  if (!s) return 0;
  const char *best = nullptr;
  for (const char *p = s; *p; p++) {
    if ((*p == 'p' || *p == 'P') && (p[1] == 'l' || p[1] == 'L') &&
        (p[2] == 'a' || p[2] == 'A') && (p[3] == 't' || p[3] == 'T') &&
        (p[4] == 'e' || p[4] == 'E') && p[5] == '_') {
      best = p + 6;
    }
  }
  if (!best) return 0;
  uint32_t n = 0;
  while (*best >= '0' && *best <= '9') {
    n = n * 10 + (uint32_t)(*best - '0');
    if (n > 65535) break;
    best++;
  }
  return (n > 0 && n <= 65535) ? (uint16_t)n : 0;
}

PrinterClient::PrinterClient() {
  _mqtt.setCallback([this](char *topic, uint8_t *payload, unsigned int len) {
    this->onMqttMessage(topic, payload, len);
  });
}

void PrinterClient::clearStatus() {
  memset(&_status, 0, sizeof(_status));
}

bool PrinterClient::configured() const {
  return _cfg.printerHost[0] != '\0' && _cfg.printerSerial[0] != '\0';
}

void PrinterClient::setLink(LinkState state, const char *detail) {
  _link.state = state;
  copyStr(_link.detail, sizeof(_link.detail), detail ? detail : "");
  if (state != _lastLinkState) {
    _lastLinkState = state;
    Serial.printf("[Link] state=%u detail=%s\n", (unsigned)state, _link.detail);
  }
}

void PrinterClient::stop() {
  if (_mqtt.connected()) _mqtt.disconnect();
  if (_tls) {
    _tls->stop();
    delete _tls;
    _tls = nullptr;
  }
  _lastLinkState = LINK_DISABLED;
  _link.state = LINK_DISABLED;
  _link.detail[0] = '\0';
}

void PrinterClient::configure(const AppConfig &cfg) {
  stop();
  _cfg = cfg;
  _configured = configured();
  clearStatus();
  _nextAttemptMs = 0;
  _lastMqttLoopMs = 0;

  snprintf(_clientId, sizeof(_clientId), "minitv_%06lX", (unsigned long)(ESP.getChipId() & 0xFFFFFF));
  snprintf(_subTopic, sizeof(_subTopic), "device/%.32s/report", _cfg.printerSerial);
  snprintf(_pubTopic, sizeof(_pubTopic), "device/%.32s/request", _cfg.printerSerial);

  if (_configured) {
    setLink(LINK_CONNECTING, "Printer MQTT");
    Serial.printf("[Link] printer configured host=%s serial=%s\n", _cfg.printerHost, _cfg.printerSerial);
  } else {
    setLink(LINK_DISABLED, "");
  }
}

void PrinterClient::loop(bool wifiConnected, uint32_t now) {
  if (!_configured) {
    if (_link.state != LINK_DISABLED) setLink(LINK_DISABLED, "");
    return;
  }
  if (!wifiConnected) {
    if (_tls || _link.state == LINK_CONNECTED) {
      if (_mqtt.connected()) _mqtt.disconnect();
      if (_tls) {
        _tls->stop();
        delete _tls;
        _tls = nullptr;
      }
      setLink(LINK_CONNECTING, "WiFi lost");
      _nextAttemptMs = now + 2000;
    }
    return;
  }

  if (_tls && _mqtt.connected()) {
    if (_tls->available() || (now - _lastMqttLoopMs) >= 20) {
      _lastMqttLoopMs = now;
      _mqtt.loop();
    }
    if (_mqtt.connected()) {
      if (_link.state != LINK_CONNECTED) setLink(LINK_CONNECTED, "");
      return;
    }
    // Connection dropped: clean up and retry.
    _mqtt.disconnect();
    _tls->stop();
    delete _tls;
    _tls = nullptr;
    setLink(LINK_CONNECTING, "Reconnecting");
    _nextAttemptMs = now + 2500;
    return;
  }

  if ((int32_t)(now - _nextAttemptMs) < 0) return;
  connectMqtt();
  _nextAttemptMs = now + ((_link.state == LINK_CONNECTED) ? 4000 : 8000);
}

void PrinterClient::publishRequestFull() {
  static const char kReq[] = "{\"pushing\":{\"sequence_id\":\"0\",\"command\":\"pushall\"}}";
  if (_mqtt.connected()) _mqtt.publish(_pubTopic, kReq);
}

void PrinterClient::connectMqtt() {
  if (_tls) {
    _tls->stop();
    delete _tls;
    _tls = nullptr;
  }
  _tls = new WiFiClientSecure();
  if (!_tls) {
    setLink(LINK_ERROR, "Out of memory");
    return;
  }
  _tls->setInsecure();        // Bambu printers use self-signed certificates
  _tls->setTimeout(4000);
  // Keep TLS buffers small: the ESP8266 only has ~80 KB DRAM in total.
  _tls->setBufferSizes(512, 512);

  if (!_bufferConfigured) {
    if (_mqtt.setBufferSize(4096)) _bufferConfigured = true;
    else {
      _tls->stop();
      delete _tls;
      _tls = nullptr;
      setLink(LINK_ERROR, "Out of memory");
      return;
    }
  }
  _mqtt.setServer(_cfg.printerHost, 8883);
  _mqtt.setClient(*_tls);

  setLink(LINK_CONNECTING, "MQTT / TLS");
  bool ok = _mqtt.connect(_clientId, "bblp", _cfg.printerAccessCode);
  if (ok) {
    _lastMqttLoopMs = millis();
    setLink(LINK_CONNECTED, "");
    _mqtt.subscribe(_subTopic);
    publishRequestFull();
    return;
  }

  int rc = _mqtt.state();
  const char *detail = "connect failed";
  char rcBuf[32];
  switch (rc) {
    case 4: detail = "Bad credentials (rc=4)"; break;
    case 5: detail = "Not authorized (rc=5)"; break;
    case -4: detail = "Timeout (rc=-4)"; break;
    case -3: detail = "Connection lost (rc=-3)"; break;
    case -2: detail = "TCP/TLS connect failed"; break;
    default:
      snprintf(rcBuf, sizeof(rcBuf), "connect failed (rc=%d)", rc);
      detail = rcBuf;
      break;
  }
  _tls->stop();
  delete _tls;
  _tls = nullptr;
  setLink(LINK_ERROR, detail);
}

void PrinterClient::onMqttMessage(char *topic, uint8_t *payload, unsigned int len) {
  (void)topic;
  handleMqttPayload(payload, len);
}

void PrinterClient::handleMqttPayload(const uint8_t *payload, size_t len) {
  JsonDocument filter;
  JsonObject fp = filter["print"].to<JsonObject>();
  fp["command"] = true;
  fp["gcode_state"] = true;
  fp["stg_cur"] = true;
  fp["mc_percent"] = true;
  fp["mc_remaining_time"] = true;
  fp["layer_num"] = true;
  fp["total_layer_num"] = true;
  fp["subtask_name"] = true;
  fp["gcode_file"] = true;
  fp["plate_num"] = true;
  fp["nozzle_temper"] = true;
  fp["nozzle_target_temper"] = true;
  fp["bed_temper"] = true;
  fp["bed_target_temper"] = true;
  fp["chamber_temper"] = true;
  fp["spd_mag"] = true;
  fp["print_error"] = true;
  JsonObject fh = fp["hms"][0].to<JsonObject>();
  fh["attr"] = true;
  fh["code"] = true;

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload, len, DeserializationOption::Filter(filter));
  if (err) {
    Serial.printf("[MQTT] JSON error: %s (len=%u)\n", err.c_str(), (unsigned)len);
    return;
  }
  JsonObject print = doc["print"].as<JsonObject>();
  if (print.isNull()) return;

  const char *cmd = print["command"] | "";
  if (cmd[0] && strcmp(cmd, "push_status") != 0 && strcmp(cmd, "pushall") != 0 &&
      strcmp(cmd, "project_file") != 0 && strcmp(cmd, "gcode_line") != 0) {
    return;
  }

  PrinterStatus &st = _status;
  char prevState[16];
  copyStr(prevState, sizeof(prevState), st.state);

  if (!print["gcode_state"].isNull()) {
    const char *gs = print["gcode_state"] | "";
    if (gs[0]) copyStr(st.state, sizeof(st.state), gs);
  }
  if (!print["stg_cur"].isNull()) st.stgCur = print["stg_cur"].as<int>();
  if (!print["mc_percent"].isNull()) {
    int p = print["mc_percent"].as<int>();
    st.progress = p < 0 ? 0 : (p > 100 ? 100 : p);
  }
  if (!print["mc_remaining_time"].isNull()) {
    int m = print["mc_remaining_time"].as<int>();
    st.remainingMin = m < 0 ? 0 : m;
  }
  if (!print["layer_num"].isNull()) st.layerCur = print["layer_num"].as<int>();
  if (!print["total_layer_num"].isNull()) st.layerTotal = print["total_layer_num"].as<int>();

  if (!print["subtask_name"].isNull()) {
    const char *jn = print["subtask_name"] | "";
    if (jn[0]) urlDecode(jn, st.job, sizeof(st.job));
  }
  if (!print["gcode_file"].isNull()) {
    const char *gf = print["gcode_file"] | "";
    if (gf[0]) {
      char tmp[96];
      urlDecode(gf, tmp, sizeof(tmp));
      copyStr(st.gcodeFile, sizeof(st.gcodeFile), tmp);
      const char *base = strrchr(tmp, '/');
      base = base ? base + 1 : tmp;
      if (st.job[0] == '\0') copyStr(st.job, sizeof(st.job), base);
    }
  }
  if (!print["plate_num"].isNull()) {
    int v = print["plate_num"].as<int>();
    if (v > 0 && v <= 65535) st.plateNum = (uint16_t)v;
  }
  if (st.plateNum == 0) {
    uint16_t pn = parsePlateFrom(st.gcodeFile);
    if (pn == 0) pn = parsePlateFrom(st.job);
    if (pn > 0) st.plateNum = pn;
  }

  if (!print["nozzle_temper"].isNull()) st.nozzle = print["nozzle_temper"].as<float>();
  if (!print["nozzle_target_temper"].isNull()) st.nozzleTarget = print["nozzle_target_temper"].as<float>();
  if (!print["bed_temper"].isNull()) st.bed = print["bed_temper"].as<float>();
  if (!print["bed_target_temper"].isNull()) st.bedTarget = print["bed_target_temper"].as<float>();
  if (!print["chamber_temper"].isNull()) st.chamber = print["chamber_temper"].as<float>();
  if (!print["spd_mag"].isNull()) st.speedPct = print["spd_mag"].as<int>();

  bool hmsNonEmpty = false;
  if (!print["hms"].isNull() && print["hms"].is<JsonArray>()) {
    JsonArray hms = print["hms"].as<JsonArray>();
    if (hms.size() > 0) {
      JsonObject h = hms[0];
      uint32_t attr = h["attr"] | 0u;
      uint32_t code = h["code"] | 0u;
      if (attr != 0 || code != 0) {
        snprintf(st.errorCode, sizeof(st.errorCode), "%04X-%04X-%04X-%04X",
                 (unsigned)((attr >> 16) & 0xFFFF), (unsigned)(attr & 0xFFFF),
                 (unsigned)((code >> 16) & 0xFFFF), (unsigned)(code & 0xFFFF));
        hmsNonEmpty = true;
      }
    }
  }
  if (!print["print_error"].isNull()) {
    int pe = print["print_error"].as<int>();
    if (pe > 0 && !hmsNonEmpty) snprintf(st.errorCode, sizeof(st.errorCode), "%08X", (unsigned)pe);
    else if (pe == 0 && !hmsNonEmpty) st.errorCode[0] = '\0';
  }

  uint32_t nowMs = millis();
  if (strcmp(st.state, "FINISH") == 0 && strcmp(prevState, "FINISH") != 0) st.finishSinceMs = nowMs ? nowMs : 1;
  if (strcmp(st.state, "IDLE") == 0) st.finishSinceMs = 0;
  st.lastUpdateMs = nowMs;
  st.msgCount++;
  st.hasData = true;
}
