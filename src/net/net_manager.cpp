#include "net_manager.h"

#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_netif.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "logbuf.h"
#include "printer/bambu_client.h"
#include "printer/camera.h"
#include "printer/thumbnail.h"
#include "state.h"

namespace {

BambuClient s_bambu;
TaskHandle_t s_task = nullptr;

// Network state machine (owned by the net task).
uint32_t s_appliedWifiGen = 0xFFFFFFFF;
uint32_t s_appliedPrinterGen = 0xFFFFFFFF;
uint32_t s_handledCmdSeq = 0;
bool s_apActive = false;
bool s_apFallback = false;
bool s_staTrying = false;
bool s_staConnected = false;
uint32_t s_staStartedAt = 0;
uint32_t s_nextStaAttempt = 0;
bool s_mdnsStarted = false;
bool s_sntpStarted = false;
uint32_t s_lastPublish = 0;
uint32_t s_lastMdnsTry = 0;
volatile bool s_staDiscEvent = false;
PrinterStatus s_curStatus{};

// Arduino's WiFi.status() can keep reporting WL_CONNECTED for a short while
// after the AP kicked us (e.g. AUTH_EXPIRE on weak signal). The disconnect
// event is reliable, so remember it and treat the link as lost.
void onWifiEvent(arduino_event_id_t event) {
  if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) s_staDiscEvent = true;
}

const uint32_t STA_CONNECT_TIMEOUT_MS = 15000;
const uint32_t STA_RETRY_INTERVAL_MS = 15000;

bool parseIp(const char *s, IPAddress &ip) {
  unsigned a, b, c, d;
  if (!s || sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4) return false;
  if (a > 255 || b > 255 || c > 255 || d > 255) return false;
  ip = IPAddress(a, b, c, d);
  return true;
}

bool startAp(const WifiConfig &w) {
  IPAddress ip;
  if (!parseIp(w.apIp, ip)) ip = IPAddress(192, 168, 254, 1);
  WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0));
  const char *pass = (w.apPass[0] && strlen(w.apPass) >= 8) ? w.apPass : nullptr;
  bool ok = WiFi.softAP(w.apSsid, pass, 1, false, 4);
  return ok;
}

void ensureApFallback(const WifiConfig &w, const char *reason) {
  if (s_apActive) return;
  WiFi.mode(WIFI_AP_STA);
  s_apActive = startAp(w);
  s_apFallback = true;
  if (s_apActive) LOG_W("Hotspot fallback enabled (%s): %s @ %s", reason, w.apSsid, w.apIp);
  else LOG_E("Hotspot fallback could not be started");
}

void applyWifiConfig(const AppConfig &cfg, uint32_t now) {
  const WifiConfig &w = cfg.wifi;
  s_staTrying = false;
  s_staConnected = false;
  s_apFallback = false;
  s_mdnsStarted = false;
  s_sntpStarted = false;
  s_staDiscEvent = false;

  WiFi.disconnect(false, false);
  if (s_apActive) {
    WiFi.softAPdisconnect(true);
    s_apActive = false;
  }
  delay(60);
  if (w.hostname[0] != '\0') {
    // WiFi.setHostname() only stores NetworkManager's default; the STA netif
    // (whose hostname is sent in the DHCP request) is copied from it inside
    // WiFi.mode(WIFI_STA) only when STA transitions off -> on. Since setup()
    // already enabled STA and applyWifiConfig() may run while STA is already
    // active (e.g. hostname changed in the web UI), set the netif hostname
    // directly so DHCP always announces "bambutagger-facebuddy" instead of the
    // framework default "esp32-XXXX".
    WiFi.setHostname(w.hostname);
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (sta) {
      esp_err_t herr = esp_netif_set_hostname(sta, w.hostname);
      if (herr != ESP_OK) LOG_W("Could not set DHCP hostname '%s': %s", w.hostname, esp_err_to_name(herr));
    } else {
      LOG_W("STA netif not found - DHCP hostname not applied");
    }
  }

  bool wantAp = w.apAlwaysOn || w.ssid[0] == '\0';
  if (wantAp) {
    WiFi.mode(w.ssid[0] ? WIFI_AP_STA : WIFI_AP);
    s_apActive = startAp(w);
    if (s_apActive) LOG_I("Hotspot started: %s @ %s", w.apSsid, w.apIp);
    else LOG_E("Hotspot could not be started");
  } else {
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    s_apActive = false;
  }

  if (w.ssid[0] != '\0') {
    WiFi.begin(w.ssid, w.pass);
    s_staTrying = true;
    s_staStartedAt = now;
    s_nextStaAttempt = 0;
    LOG_I("WiFi connecting to '%s'", w.ssid);
  } else {
    LOG_I("No WiFi configured - setup hotspot active at %s", w.apIp);
  }
}

void netTask(void *) {
  // NOTE: setup() already initialised the WiFi driver and TCPIP stack via
  // WiFi.mode(WIFI_STA). Do not call WiFi.mode(WIFI_OFF) here - that would
  // tear the low-level stack down again and invalidate sockets.
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.setSleep(false);
  WiFi.onEvent(onWifiEvent, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  vTaskDelay(pdMS_TO_TICKS(60));

  for (;;) {
    uint32_t now = millis();
    AppConfig cfg;
    uint32_t wifiGen, printerGen, applyAt, cmdSeq;
    char cmd[12];
    {
      StateGuard g;
      RuntimeState &s = stateRaw();
      cfg = s.cfg;
      wifiGen = s.wifiGen;
      printerGen = s.printerGen;
      applyAt = s.wifiApplyAt;
      cmdSeq = s.pendingCmdSeq;
      strlcpy(cmd, s.pendingCmd, sizeof(cmd));
    }

    if (printerGen != s_appliedPrinterGen) {
      s_appliedPrinterGen = printerGen;
      s_bambu.configure(cfg.printer, cfg.wifi.hostname);
      const BambuLinkInfo &li = s_bambu.link();
      PrinterStatus fresh{};
      StateGuard g;
      RuntimeState &s = stateRaw();
      s.printer = fresh;
      s.link = li.state;
      s.linkError = li.error;
      strlcpy(s.linkDetail, li.detail, sizeof(s.linkDetail));
    }

    if (wifiGen != s_appliedWifiGen && (int32_t)(now - applyAt) >= 0) {
      s_appliedWifiGen = wifiGen;
      applyWifiConfig(cfg, now);
      // Hostname/config changes also change the MQTT client id.
      s_bambu.configure(cfg.printer, cfg.wifi.hostname);
    }

    // ---- station state machine
    if (s_staTrying && !s_staConnected) {
      // Wait for association AND a DHCP lease - right after WL_CONNECTED the IP
      // can still be 0.0.0.0 for a moment, which would break mDNS/socket setup.
      if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
        s_staConnected = true;
        s_staTrying = false;
        s_staDiscEvent = false;
        IPAddress ip = WiFi.localIP();
        LOG_I("WiFi connected: %s (IP %u.%u.%u.%u, %d dBm)", cfg.wifi.ssid, ip[0], ip[1], ip[2], ip[3], (int)WiFi.RSSI());
        if (!s_sntpStarted) {
          configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
          s_sntpStarted = true;
        }
        if (s_apActive && !cfg.wifi.apAlwaysOn && !s_apFallback) {
          WiFi.softAPdisconnect(true);
          WiFi.mode(WIFI_STA);
          s_apActive = false;
          LOG_I("Hotspot closed (station connected)");
        }
      } else if ((now - s_staStartedAt) > STA_CONNECT_TIMEOUT_MS) {
        LOG_W("WiFi connect to '%s' timed out (status %d)", cfg.wifi.ssid, (int)WiFi.status());
        WiFi.disconnect(false, false);
        s_staTrying = false;
        s_staDiscEvent = false;
        s_nextStaAttempt = now + STA_RETRY_INTERVAL_MS;
        ensureApFallback(cfg.wifi, "WiFi timeout");
      }
    }

    if (s_staConnected && (WiFi.status() != WL_CONNECTED || s_staDiscEvent || WiFi.localIP() == IPAddress(0, 0, 0, 0))) {
      LOG_W("WiFi connection lost (event=%d, status=%d) - retrying and enabling hotspot fallback", s_staDiscEvent ? 1 : 0, (int)WiFi.status());
      s_staConnected = false;
      s_staTrying = false;
      s_staDiscEvent = false;
      s_mdnsStarted = false;
      s_nextStaAttempt = now + 3000;
      WiFi.disconnect(false, false);
      ensureApFallback(cfg.wifi, "connection lost");
    }

    if (!s_staConnected && !s_staTrying && cfg.wifi.ssid[0] != '\0' && (int32_t)(now - s_nextStaAttempt) >= 0) {
      s_staDiscEvent = false;
      WiFi.begin(cfg.wifi.ssid, cfg.wifi.pass);
      s_staTrying = true;
      s_staStartedAt = now;
      LOG_I("WiFi retry '%s'", cfg.wifi.ssid);
    }

    // ---- mDNS (retries every few seconds until host name and HTTP service are registered)
    if (s_staConnected && !s_mdnsStarted && (now - s_lastMdnsTry) > 3000) {
      s_lastMdnsTry = now;
      if (MDNS.begin(cfg.wifi.hostname)) {
        if (MDNS.addService("http", "tcp", 80)) {
          s_mdnsStarted = true;
          LOG_I("mDNS started: http://%s.local", cfg.wifi.hostname);
        } else {
          MDNS.end();
          LOG_W("mDNS service registration failed - will retry");
        }
      }
    }

    // ---- Bambu MQTT client
    s_bambu.loop(s_staConnected, now);
    PrinterStatus newStatus;
    bool statusChanged = s_bambu.takeStatus(newStatus);
    if (statusChanged) s_curStatus = newStatus;

    // ---- print-job preview thumbnail (semi-transparent background on the display)
    thumbnailService(now, s_staConnected && s_bambu.connected(), cfg.printer, s_curStatus);
    // ---- live camera stills (alternated with the preview in the printing view)
    cameraService(now, s_staConnected && s_bambu.connected(), cfg.printer, s_curStatus);

    // ---- queued printer commands from the web UI
    if (cmdSeq != s_handledCmdSeq) {
      s_handledCmdSeq = cmdSeq;
      if (cmd[0]) {
        const char *json = nullptr;
        if (strcmp(cmd, "pause") == 0) json = "{\"print\":{\"sequence_id\":\"0\",\"command\":\"pause\"}}";
        else if (strcmp(cmd, "resume") == 0) json = "{\"print\":{\"sequence_id\":\"0\",\"command\":\"resume\"}}";
        else if (strcmp(cmd, "stop") == 0) json = "{\"print\":{\"sequence_id\":\"0\",\"command\":\"stop\"}}";
        if (json) {
          bool ok = s_bambu.sendCommand(json);
          LOG_I("Printer command '%s' %s", cmd, ok ? "sent" : "failed (not connected)");
        }
      }
    }

    // ---- publish network + link + status to shared state (~4 Hz or on status change)
    if (statusChanged || (now - s_lastPublish) >= 250) {
      s_lastPublish = now;
      NetInfo ni{};
      ni.staConnected = s_staConnected;
      ni.apActive = s_apActive;
      strlcpy(ni.ssid, cfg.wifi.ssid, sizeof(ni.ssid));
      IPAddress ip = WiFi.localIP();
      snprintf(ni.ip, sizeof(ni.ip), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
      ni.rssi = s_staConnected ? (int)WiFi.RSSI() : 0;
      ni.apClients = s_apActive ? (int)WiFi.softAPgetStationNum() : 0;
      strlcpy(ni.hostname, cfg.wifi.hostname, sizeof(ni.hostname));
      strlcpy(ni.apSsid, cfg.wifi.apSsid, sizeof(ni.apSsid));
      strlcpy(ni.apIp, cfg.wifi.apIp, sizeof(ni.apIp));
      ni.timeSynced = s_sntpStarted && time(nullptr) > 1600000000;
      const BambuLinkInfo &li = s_bambu.link();
      StateGuard g;
      RuntimeState &s = stateRaw();
      s.net = ni;
      if (statusChanged) s.printer = newStatus;
      s.link = li.state;
      s.linkError = li.error;
      strlcpy(s.linkDetail, li.detail, sizeof(s.linkDetail));
    }

    vTaskDelay(pdMS_TO_TICKS(12));
  }
}

}  // namespace

void netTaskStart() {
  xTaskCreatePinnedToCore(netTask, "knomi_net", 14336, nullptr, 1, &s_task, 0);
}
