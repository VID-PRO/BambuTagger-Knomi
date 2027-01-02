#include "bambu_client.h"

#include <ArduinoJson.h>
#include <string.h>
#include <stdlib.h>
#include "config.h"
#include "logbuf.h"

static void urlDecode(const char *src, char *dst, size_t dstLen) {
  size_t i = 0;
  while (src && *src && i + 1 < dstLen) {
    if (*src == '%' && src[1] && src[2]) {
      char hex[3] = {src[1], src[2], 0};
      dst[i++] = (char)strtol(hex, nullptr, 16);
      src += 3;
    } else if (*src == '+') {
      dst[i++] = ' ';
      src++;
    } else {
      dst[i++] = *src++;
    }
  }
  dst[i] = '\0';
}

// Plate number fallback: the on-printer gcode path or job name often contains
// "plate_<N>" (e.g. ".../Metadata/plate_4.gcode" or "MyJob_plate_4").
static uint16_t parsePlateFrom(const char *s) {
  if (!s) return 0;
  const char *best = nullptr;
  for (const char *p = s; *p; p++) {
    if ((*p == 'p' || *p == 'P') && (p[1] == 'l' || p[1] == 'L') && (p[2] == 'a' || p[2] == 'A') &&
        (p[3] == 't' || p[3] == 'T') && (p[4] == 'e' || p[4] == 'E') && p[5] == '_') {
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

BambuClient::BambuClient() {
  _mqtt.setCallback([this](char *topic, uint8_t *payload, unsigned int len) { this->onMessage(topic, payload, len); });
}

void BambuClient::stop() {
  if (_mqtt.connected()) _mqtt.disconnect();
  if (_tls) {
    _tls->stop();
    delete _tls;
    _tls = nullptr;
  }
  _link.state = LinkState::Disabled;
  _link.error = LinkError::None;
  _link.detail[0] = '\0';
}

void BambuClient::configure(const PrinterConfig &cfg, const char *clientName) {
  stop();
  _cfg = cfg;
  _configured = cfg.host[0] != '\0' && cfg.serial[0] != '\0';
  memset(&_status, 0, sizeof(_status));
  _statusDirty = true;
  _nextAttemptMs = 0;
  _everTried = false;

  snprintf(_subTopic, sizeof(_subTopic), "device/%s/report", cfg.serial);
  snprintf(_pubTopic, sizeof(_pubTopic), "device/%s/request", cfg.serial);
  snprintf(_clientId, sizeof(_clientId), "%s",
           (clientName && clientName[0] != '\0') ? clientName : "bambutagger-facebuddy");

  if (!_bufferConfigured) {
    // Large pushall frames (X1C with 4 AMS ~26 KB, H2D up to ~50 KB) need a big RX buffer.
    // NOTE: PubSubClient::setBufferSize() takes a uint16_t, so 65536 would overflow to 0.
    // Allocations above 4 KB are served from PSRAM by the ESP32 malloc configuration.
    if (_mqtt.setBufferSize(60000)) {
      _bufferConfigured = true;
    } else if (_mqtt.setBufferSize(32768)) {
      _bufferConfigured = true;
      LOG_W("MQTT buffer limited to 32 KB (large PSRAM allocation failed)");
    } else {
      LOG_E("MQTT buffer allocation failed");
    }
  }
  _mqtt.setServer(cfg.host, 8883);
  if (_configured) {
    setLink(LinkState::Connecting, LinkError::None, "");
    LOG_I("Printer configured: %s (%s)", cfg.host, cfg.serial);
  } else {
    setLink(LinkState::Disabled, LinkError::None, "");
  }
}

void BambuClient::setLink(LinkState state, LinkError error, const char *detail) {
  _link.state = state;
  _link.error = error;
  strlcpy(_link.detail, detail ? detail : "", sizeof(_link.detail));
}

bool BambuClient::takeStatus(PrinterStatus &out) {
  if (!_statusDirty) return false;
  out = _status;
  _statusDirty = false;
  return true;
}

bool BambuClient::sendCommand(const char *json) {
  if (!_mqtt.connected() || !json) return false;
  return _mqtt.publish(_pubTopic, json);
}

void BambuClient::requestFullUpdate() {
  static const char *req = "{\"pushing\":{\"sequence_id\":\"0\",\"command\":\"pushall\"}}";
  if (_mqtt.connected()) _mqtt.publish(_pubTopic, req);
}

void BambuClient::loop(bool wifiConnected, uint32_t now) {
  if (!_configured) {
    if (_link.state != LinkState::Disabled) setLink(LinkState::Disabled, LinkError::None, "");
    return;
  }
  if (!wifiConnected) {
    if (_link.state == LinkState::Connected || _tls) {
      stop();
      setLink(LinkState::Connecting, LinkError::None, "");
      _nextAttemptMs = now + 2000;
    }
    return;
  }

  // Service an existing connection.
  if (_tls && _mqtt.connected()) {
    bool hasData = _tls->available() > 0;
    if (hasData || (now - _lastLoopMs) >= 20) {
      _lastLoopMs = now;
      _mqtt.loop();
    }
    if (_mqtt.connected()) {
      if (_link.state != LinkState::Connected) {
        setLink(LinkState::Connected, LinkError::None, "");
        _everTried = false;
      }
      return;
    }
    // Connection dropped: clean up and try again shortly.
    LOG_W("MQTT connection lost");
    if (_tls) {
      _tls->stop();
      delete _tls;
      _tls = nullptr;
    }
    setLink(LinkState::Connecting, LinkError::None, "");
    _nextAttemptMs = now + 1500;
    return;
  }

  // (Re)connect.
  if ((int32_t)(now - _nextAttemptMs) < 0) return;
  connect();
  if (_link.state == LinkState::Connected) {
    _nextAttemptMs = now + 4000;
  } else {
    _nextAttemptMs = now + 5000;
  }
}

void BambuClient::connect() {
  if (_tls) {
    _tls->stop();
    delete _tls;
    _tls = nullptr;
  }
  _tls = new WiFiClientSecure();
  if (!_tls) {
    setLink(LinkState::Error, LinkError::Network, "out of memory");
    return;
  }
  _tls->setInsecure();  // Bambu printers use self-signed certificates
  _tls->setTimeout(6);  // seconds
  _mqtt.setClient(*_tls);

  // Hostname resolution failures should be distinguishable from refused connections.
  if (!validIpv4(_cfg.host)) {
    IPAddress resolved;
    if (!WiFi.hostByName(_cfg.host, resolved)) {
      setLink(LinkState::Error, LinkError::Host, "DNS lookup failed");
      if (!_everTried || millis() - _lastLogMs > 10000) {
        _lastLogMs = millis();
        LOG_W("Printer host not found: %s", _cfg.host);
      }
      return;
    }
  }

  _everTried = true;
  setLink(LinkState::Connecting, LinkError::None, "");
  bool ok = _mqtt.connect(_clientId, "bblp", _cfg.accessCode);
  if (ok) {
    _lastLoopMs = millis();
    setLink(LinkState::Connected, LinkError::None, "");
    LOG_I("MQTT connected to %s (client %s)", _cfg.host, _clientId);
    _mqtt.subscribe(_subTopic);
    requestFullUpdate();
    return;
  }

  int rc = _mqtt.state();
  LinkError err = LinkError::Refused;
  const char *detail = "connect failed";
  char rcBuf[40];
  switch (rc) {
    case 4:
    case 5:
      err = LinkError::Auth;
      detail = rc == 5 ? "not authorized (rc=5)" : "bad credentials (rc=4)";
      break;
    case -4:
      err = LinkError::Timeout;
      detail = "timeout (rc=-4)";
      break;
    case -3:
      err = LinkError::Network;
      detail = "connection lost (rc=-3)";
      break;
    case -2:
      err = LinkError::Refused;
      detail = "TCP/TLS connect failed (rc=-2)";
      break;
    default:
      err = LinkError::Refused;
      snprintf(rcBuf, sizeof(rcBuf), "connect failed (rc=%d)", rc);
      detail = rcBuf;
      break;
  }
  setLink(LinkState::Error, err, detail);
  if (!_everTried || millis() - _lastLogMs > 15000) {
    _lastLogMs = millis();
    LOG_W("MQTT connect to %s failed: %s", _cfg.host, detail);
  }
}

void BambuClient::onMessage(char *topic, uint8_t *payload, unsigned int len) {
  (void)topic;
  handlePayload(payload, len);
}

void BambuClient::handlePayload(const uint8_t *payload, size_t len) {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload, len);
  if (err) {
    LOG_W("MQTT JSON parse error: %s (len=%u)", err.c_str(), (unsigned)len);
    return;
  }
  JsonObject print = doc["print"].as<JsonObject>();
  if (print.isNull()) return;

  const char *cmd = print["command"] | "";
  if (cmd[0] && strcmp(cmd, "push_status") != 0 && strcmp(cmd, "pushall") != 0 && strcmp(cmd, "project_file") != 0 &&
      strcmp(cmd, "gcode_line") != 0) {
    return;
  }

  PrinterStatus &st = _status;
  uint32_t now = millis();
  char prevState[12];
  strlcpy(prevState, st.state, sizeof(prevState));

  if (print["gcode_state"].is<const char *>()) {
    const char *gs = print["gcode_state"];
    if (gs && gs[0]) strlcpy(st.state, gs, sizeof(st.state));
  }
  if (print["stg_cur"].is<int>()) st.stgCur = print["stg_cur"].as<int>();
  if (print["mc_percent"].is<int>()) {
    int p = print["mc_percent"].as<int>();
    st.progress = p < 0 ? 0 : p > 100 ? 100 : p;
  }
  if (print["mc_remaining_time"].is<int>()) {
    int m = print["mc_remaining_time"].as<int>();
    st.remainingMin = m < 0 ? 0 : m;
  }
  if (print["layer_num"].is<int>()) st.layerCur = print["layer_num"].as<int>();
  if (print["total_layer_num"].is<int>()) st.layerTotal = print["total_layer_num"].as<int>();

  if (print["subtask_name"].is<const char *>()) {
    const char *jn = print["subtask_name"];
    if (jn && jn[0]) urlDecode(jn, st.job, sizeof(st.job));
  }
  if (print["gcode_file"].is<const char *>()) {
    const char *gf = print["gcode_file"];
    if (gf && gf[0]) urlDecode(gf, st.gcodeFile, sizeof(st.gcodeFile));
  }
  {
    uint16_t pn = 0;
    if (print["plate_num"].is<int>()) {
      int v = print["plate_num"].as<int>();
      if (v > 0 && v <= 65535) pn = (uint16_t)v;
    }
    if (pn == 0) pn = parsePlateFrom(st.gcodeFile);
    if (pn == 0) pn = parsePlateFrom(st.job);
    if (pn > 0) st.plateNum = pn;
  }

  if (print["nozzle_temper"].is<float>()) st.nozzle = print["nozzle_temper"].as<float>();
  if (print["nozzle_target_temper"].is<float>()) st.nozzleTarget = print["nozzle_target_temper"].as<float>();
  if (print["bed_temper"].is<float>()) st.bed = print["bed_temper"].as<float>();
  if (print["bed_target_temper"].is<float>()) st.bedTarget = print["bed_target_temper"].as<float>();
  if (print["chamber_temper"].is<float>()) st.chamber = print["chamber_temper"].as<float>();
  if (print["spd_mag"].is<int>()) st.speedPct = print["spd_mag"].as<int>();

  if (print["wifi_signal"].is<const char *>()) {
    const char *sig = print["wifi_signal"];
    if (sig && sig[0]) st.wifiSignal = atoi(sig);
  }

  // HMS error list -> count + first code.  Bambu reports {"attr": <u32>, "code": <u32>};
  // the human-readable HMS code is attr as XXXX-XXXX followed by code as XXXX-XXXX.
  bool haveHms = print["hms"].is<JsonArray>();
  if (haveHms) {
    JsonArray hms = print["hms"].as<JsonArray>();
    int count = 0;
    for (JsonObject h : hms) {
      if (count == 0) {
        uint32_t attr = h["attr"] | 0u;
        uint32_t code = h["code"] | 0u;
        st.hmsAttr = attr;
        st.hmsCodeNum = code;
        snprintf(st.hmsCode, sizeof(st.hmsCode), "%04X-%04X-%04X-%04X",
                 (unsigned)((attr >> 16) & 0xFFFF), (unsigned)(attr & 0xFFFF),
                 (unsigned)((code >> 16) & 0xFFFF), (unsigned)(code & 0xFFFF));
        const char *msg = h["msg"] | "";
        strlcpy(st.hmsMsg, msg ? msg : "", sizeof(st.hmsMsg));
      }
      count++;
      if (count >= 99) break;
    }
    if (count == 0) {
      st.hmsAttr = 0;
      st.hmsCodeNum = 0;
      st.hmsCode[0] = '\0';
      st.hmsMsg[0] = '\0';
    }
    st.hmsCount = count;
  }
  if (print["print_error"].is<int>()) {
    int pe = print["print_error"].as<int>();
    uint32_t pev = pe > 0 ? (uint32_t)pe : 0u;
    st.printError = pev;
    if (pev != 0 && st.hmsCount == 0) {
      st.hmsCount = 1;
      st.hmsAttr = 0;
      st.hmsCodeNum = 0;
      snprintf(st.hmsCode, sizeof(st.hmsCode), "%08X", (unsigned)pev);
      st.hmsMsg[0] = '\0';
    } else if (pev == 0 && st.hmsCount == 1 && st.hmsAttr == 0 && st.hmsCodeNum == 0) {
      // print_error was the only error source and has been cleared
      st.hmsCount = 0;
      st.hmsCode[0] = '\0';
      st.hmsMsg[0] = '\0';
    }
  }

  // AMS trays (first AMS unit -> 4 slots).
  if (print["ams"].is<JsonObject>()) {
    JsonObject ams = print["ams"].as<JsonObject>();
    if (ams["ams"].is<JsonArray>()) {
      JsonArray units = ams["ams"].as<JsonArray>();
      int unitIdx = 0;
      for (JsonObject unit : units) {
        if (unitIdx == 0 && unit["tray"].is<JsonArray>()) {
          JsonArray trays = unit["tray"].as<JsonArray>();
          int ti = 0;
          for (JsonObject tray : trays) {
            if (ti < 4) {
              AmsSlotInfo &slot = st.ams[ti];
              const char *type = tray["tray_type"] | "";
              const char *col = tray["tray_color"] | "";
              bool present = type && type[0] && strcmp(type, "null") != 0;
              slot.present = present;
              strlcpy(slot.type, present ? type : "—", sizeof(slot.type));
              if (col && strlen(col) >= 6) snprintf(slot.color, sizeof(slot.color), "#%.6s", col);
              else strlcpy(slot.color, "#3A3F3D", sizeof(slot.color));
              slot.remain = (int8_t)(tray["remain"] | 0);
            }
            ti++;
          }
        }
        unitIdx++;
      }
    }
  }

  if (strcmp(st.state, "FINISH") == 0 && strcmp(prevState, "FINISH") != 0) st.finishSinceMs = now;
  if (strcmp(st.state, "IDLE") == 0) st.finishSinceMs = 0;

  st.lastUpdateMs = now;
  st.msgCount++;
  st.hasData = true;
  _statusDirty = true;
}
