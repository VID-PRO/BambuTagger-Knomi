#include "logbuf.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static const size_t LOG_CAPACITY = 160;
static LogRecord s_logs[LOG_CAPACITY];
static size_t s_head = 0;
static size_t s_count = 0;
static SemaphoreHandle_t s_mutex = nullptr;

void logInit() {
  if (!s_mutex) s_mutex = xSemaphoreCreateMutex();
}

void logAdd(char level, const char *fmt, ...) {
  if (!s_mutex) logInit();
  LogRecord rec{};
  rec.ms = millis();
  rec.level = level;
  va_list args;
  va_start(args, fmt);
  vsnprintf(rec.msg, sizeof(rec.msg), fmt, args);
  va_end(args);

  if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    s_logs[s_head] = rec;
    s_head = (s_head + 1) % LOG_CAPACITY;
    if (s_count < LOG_CAPACITY) s_count++;
    xSemaphoreGive(s_mutex);
  }
  // Mirror to USB serial (primary debugging channel via `pio device monitor`).
  Serial.printf("[%c] %s\n", level, rec.msg);
}

size_t logSnapshot(LogRecord *out, size_t max) {
  if (!s_mutex) logInit();
  if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return 0;
  size_t n = s_count < max ? s_count : max;
  size_t start = (s_head + LOG_CAPACITY - n) % LOG_CAPACITY;
  for (size_t i = 0; i < n; i++) out[i] = s_logs[(start + i) % LOG_CAPACITY];
  xSemaphoreGive(s_mutex);
  return n;
}
