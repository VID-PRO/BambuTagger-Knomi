#include "discovery.h"

#include <WiFi.h>
#include <WiFiUdp.h>
#include <string.h>
#include "logbuf.h"

namespace {

const IPAddress SSDP_MULTICAST(239, 255, 255, 250);
const uint16_t SSDP_PORT = 2021;

const char *M_SEARCH =
    "M-SEARCH * HTTP/1.1\r\n"
    "HOST: 239.255.255.250:2021\r\n"
    "MAN: \"ssdp:discover\"\r\n"
    "MX: 2\r\n"
    "ST: urn:bambulab-com:device:3dprinter:1\r\n"
    "\r\n";

void extractHeader(const char *packet, const char *key, char *out, size_t outLen) {
  out[0] = '\0';
  const char *p = strstr(packet, key);
  if (!p) return;
  p += strlen(key);
  while (*p == ' ' || *p == '\t') p++;
  size_t i = 0;
  while (*p && *p != '\r' && *p != '\n' && i + 1 < outLen) out[i++] = *p++;
  out[i] = '\0';
  // trim trailing spaces
  while (i > 0 && (out[i - 1] == ' ' || out[i - 1] == '\t')) out[--i] = '\0';
}

size_t addOrMerge(DiscoveredPrinter *out, size_t count, size_t maxOut, const DiscoveredPrinter &cand) {
  if (cand.host[0] == '\0') return count;
  for (size_t i = 0; i < count; i++) {
    bool sameSerial = cand.serial[0] && strcmp(out[i].serial, cand.serial) == 0;
    bool sameHost = strcmp(out[i].host, cand.host) == 0;
    if (sameSerial || sameHost) {
      if (out[i].serial[0] == '\0' && cand.serial[0]) strlcpy(out[i].serial, cand.serial, sizeof(out[i].serial));
      if (out[i].model[0] == '\0' && cand.model[0]) strlcpy(out[i].model, cand.model, sizeof(out[i].model));
      if (out[i].name[0] == '\0' && cand.name[0]) strlcpy(out[i].name, cand.name, sizeof(out[i].name));
      return count;
    }
  }
  if (count < maxOut) out[count++] = cand;
  return count;
}

}  // namespace

size_t discoveryScan(DiscoveredPrinter *out, size_t maxOut, uint32_t timeoutMs) {
  if (!out || maxOut == 0) return 0;
  memset(out, 0, sizeof(DiscoveredPrinter) * maxOut);
  if (WiFi.status() != WL_CONNECTED) return 0;

  WiFiUDP udp;
  bool joined = udp.beginMulticast(SSDP_MULTICAST, SSDP_PORT);
  if (!joined) {
    if (!udp.begin(SSDP_PORT)) {
      LOG_W("SSDP: could not bind UDP port %u", SSDP_PORT);
      return 0;
    }
  }

  uint32_t start = millis();
  uint32_t lastSearch = 0;
  size_t count = 0;
  char packet[1200];

  while (millis() - start < timeoutMs) {
    uint32_t now = millis();
    if (lastSearch == 0 || now - lastSearch >= 1000) {
      lastSearch = now;
      udp.beginPacket(SSDP_MULTICAST, SSDP_PORT);
      udp.write((const uint8_t *)M_SEARCH, strlen(M_SEARCH));
      udp.endPacket();
    }
    int size = udp.parsePacket();
    if (size > 0) {
      int len = udp.read(packet, sizeof(packet) - 1);
      if (len > 0) {
        packet[len] = '\0';
        // Accept only responses that mention Bambu (NOTIFY or M-SEARCH replies).
        if (strstr(packet, "bambulab") || strstr(packet, "Bambu") || strstr(packet, "DevModel")) {
          DiscoveredPrinter cand{};
          IPAddress ip = udp.remoteIP();
          snprintf(cand.host, sizeof(cand.host), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
          char buf[80];
          extractHeader(packet, "DevModel.bambu.com:", buf, sizeof(buf));
          if (buf[0]) strlcpy(cand.model, buf, sizeof(cand.model));
          extractHeader(packet, "DevName.bambu.com:", buf, sizeof(buf));
          if (buf[0]) strlcpy(cand.name, buf, sizeof(cand.name));
          extractHeader(packet, "USN:", buf, sizeof(buf));
          const char *usn = buf;
          if (strncmp(usn, "uuid:", 5) == 0) usn += 5;
          // USN can be "serial::urn:..." – keep the first token only.
          char serial[32];
          size_t si = 0;
          for (const char *p = usn; *p && *p != ':' && *p != ' ' && *p != '\r' && si + 1 < sizeof(serial); p++) serial[si++] = *p;
          serial[si] = '\0';
          if (si >= 6) strlcpy(cand.serial, serial, sizeof(cand.serial));
          count = addOrMerge(out, count, maxOut, cand);
        }
      }
    }
    delay(8);
  }
  udp.stop();
  LOG_I("SSDP scan finished: %u printer(s)", (unsigned)count);
  return count;
}
