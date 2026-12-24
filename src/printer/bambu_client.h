#pragma once
#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFiClientSecure.h>
#include "config.h"
#include "core/screen_model.h"

struct BambuLinkInfo {
  LinkState state;
  LinkError error;
  char detail[64];
};

/**
 * Local MQTT (TLS 8883, user "bblp", access code) client for Bambu Lab printers.
 * Runs entirely in the network task; never call from other tasks.
 */
class BambuClient {
 public:
  BambuClient();

  /** Applies new credentials and schedules an immediate reconnect.
   *  @param clientName MQTT client id (the device hostname when non-empty). */
  void configure(const PrinterConfig &cfg, const char *clientName);
  /** Tears the connection down (e.g. WiFi lost). */
  void stop();

  /** Non-blocking service routine. Call frequently while WiFi is connected. */
  void loop(bool wifiConnected, uint32_t now);

  const BambuLinkInfo &link() const { return _link; }
  bool connected() const { return _link.state == LinkState::Connected; }
  /** Copies the latest parsed status if it changed since the last call. */
  bool takeStatus(PrinterStatus &out);
  bool sendCommand(const char *json);
  void requestFullUpdate();

 private:
  void onMessage(char *topic, uint8_t *payload, unsigned int len);
  void connect();
  void setLink(LinkState state, LinkError error, const char *detail);
  void handlePayload(const uint8_t *payload, size_t len);

  PrinterConfig _cfg{};
  bool _configured = false;

  WiFiClientSecure *_tls = nullptr;
  PubSubClient _mqtt;
  bool _bufferConfigured = false;

  char _subTopic[56] = "";
  char _pubTopic[64] = "";
  char _clientId[40] = "";

  BambuLinkInfo _link{LinkState::Disabled, LinkError::None, ""};
  PrinterStatus _status{};
  bool _statusDirty = false;

  uint32_t _nextAttemptMs = 0;
  uint32_t _lastLoopMs = 0;
  uint32_t _lastLogMs = 0;
  bool _everTried = false;
};
