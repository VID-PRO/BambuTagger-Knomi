#pragma once
#include <Arduino.h>
#include <stddef.h>

struct DiscoveredPrinter {
  char host[40];
  char serial[32];
  char model[24];
  char name[40];
};

/**
 * Bambu Lab SSDP discovery (UDP port 2021, multicast 239.255.255.250).
 * Blocks for up to `timeoutMs` while collecting responses. Returns number of printers found.
 */
size_t discoveryScan(DiscoveredPrinter *out, size_t maxOut, uint32_t timeoutMs = 3200);
