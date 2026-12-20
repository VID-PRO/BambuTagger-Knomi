#pragma once
#include <Arduino.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include "config.h"

enum LinkState : uint8_t {
  LINK_DISABLED = 0,
  LINK_CONNECTING,
  LINK_CONNECTED,
  LINK_ERROR,
};

struct LinkInfo {
  LinkState state;
  char detail[48];
};

struct PrinterStatus {
  bool hasData;
  uint32_t lastUpdateMs;
  uint32_t msgCount;

  char state[16];          // Bambu gcode_state: IDLE / PREPARE / RUNNING / PAUSE / FINISH / FAILED
  int stgCur;
  int progress;            // 0..100
  int remainingMin;
  int layerCur;
  int layerTotal;
  char job[64];
  char gcodeFile[96];
  uint16_t plateNum;
  float nozzle, nozzleTarget;
  float bed, bedTarget;
  float chamber;
  int speedPct;
  char errorCode[24];      // HMS / print_error code, empty when no error
  uint32_t finishSinceMs;  // millis() when state became FINISH (0 = not finished)
};

class PrinterClient {
 public:
  PrinterClient();

  void configure(const AppConfig &cfg);
  void stop();
  void loop(bool wifiConnected, uint32_t now);
  const LinkInfo &link() const { return _link; }
  const PrinterStatus &status() const { return _status; }

 private:
  void connectMqtt();
  void publishRequestFull();
  void onMqttMessage(char *topic, uint8_t *payload, unsigned int len);
  void handleMqttPayload(const uint8_t *payload, size_t len);
  void setLink(LinkState state, const char *detail);
  void clearStatus();
  bool configured() const;

  AppConfig _cfg{};
  bool _configured = false;
  LinkState _lastLinkState = LINK_DISABLED;

  WiFiClientSecure *_tls = nullptr;
  PubSubClient _mqtt;
  bool _bufferConfigured = false;
  char _subTopic[56] = "";
  char _pubTopic[64] = "";
  char _clientId[32] = "";

  PrinterStatus _status{};
  LinkInfo _link{LINK_DISABLED, ""};

  uint32_t _nextAttemptMs = 0;
  uint32_t _lastMqttLoopMs = 0;
};
