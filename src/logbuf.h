#pragma once
#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>

struct LogRecord {
  uint32_t ms;
  char level;
  char msg[128];
};

void logInit();
void logAdd(char level, const char *fmt, ...);
/** Copies up to `max` records (oldest first) and returns the number copied. */
size_t logSnapshot(LogRecord *out, size_t max);

#define LOG_I(fmt, ...) logAdd('I', fmt, ##__VA_ARGS__)
#define LOG_W(fmt, ...) logAdd('W', fmt, ##__VA_ARGS__)
#define LOG_E(fmt, ...) logAdd('E', fmt, ##__VA_ARGS__)
