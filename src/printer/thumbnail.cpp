#include "thumbnail.h"

#include <LittleFS.h>
#include <LovyanGFX.hpp>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "display/display.h"
#include "ftps_client.h"
#include "logbuf.h"
#include "state.h"

namespace {

constexpr int THUMB_SIZE = 200;                // preview buffer (square, filled circle of radius THUMB_RADIUS)
constexpr size_t THUMB_BYTES = (size_t)THUMB_SIZE * THUMB_SIZE * 3;  // RGB565 colour plane + A8 alpha plane
constexpr float THUMB_RADIUS = 93.0f;          // inner radius of the progress ring (outer 103 - width 10)
constexpr uint8_t THUMB_ALPHA = 192;           // ~75 % opacity inside the circle, 0 outside
constexpr size_t PNG_MAX = 300 * 1024;         // max thumbnail PNG size
constexpr uint32_t RETRY_MS = 30000;

struct ThumbRequest {
  char host[40];
  char code[33];
  char job[96];
  char gcodeFile[128];
  uint16_t plate;
  uint32_t keyHash;
};

QueueHandle_t s_queue = nullptr;
TaskHandle_t s_task = nullptr;
uint8_t *s_png = nullptr;                       // PNG download buffer (PSRAM)
uint8_t *s_buf[2] = {nullptr, nullptr};         // double-buffered RGB565A8 previews (PSRAM)
lv_image_dsc_t s_dsc[2] = {};
uint8_t s_published = 0;
bool s_hasPublished = false;
uint32_t s_lastAttemptMs = 0;
uint32_t s_lastAttemptHash = 0;
volatile uint32_t s_desiredKey = 0;   // latest job key requested by thumbnailService
volatile bool s_downloading = false;   // true while the FTPS/HTTP download + decode is running

uint32_t fnv1a(const char *s, uint32_t h) {
  while (s && *s) {
    h ^= (uint8_t)*s++;
    h *= 16777619u;
  }
  return h;
}

const char *previewHostFor(const PrinterConfig &cfg) {
  return cfg.previewHost[0] ? cfg.previewHost : cfg.host;
}

uint32_t requestHash(const PrinterConfig &cfg, const PrinterStatus &st) {
  uint32_t h = 2166136261u;
  h = fnv1a(previewHostFor(cfg), h);
  h = fnv1a("|", h);
  h = fnv1a(st.job, h);
  h = fnv1a("|", h);
  h = fnv1a(st.gcodeFile, h);
  char pb[12];
  snprintf(pb, sizeof(pb), "|%u", (unsigned)st.plateNum);
  h = fnv1a(pb, h);
  return h;
}

void fillDsc(lv_image_dsc_t &d, uint8_t *buf) {
  memset(&d, 0, sizeof(d));
  d.header.magic = LV_IMAGE_HEADER_MAGIC;
  // RGB565A8: RGB565 colour plane followed by an A8 alpha plane.  The alpha
  // plane keeps the corners outside the ring fully transparent and applies the
  // opacity only inside the circle (no dark square around the ring).
  d.header.cf = LV_COLOR_FORMAT_RGB565A8;
  d.header.w = THUMB_SIZE;
  d.header.h = THUMB_SIZE;
  d.header.stride = THUMB_SIZE * 2;
  d.data_size = THUMB_BYTES;
  d.data = buf;
}

bool decodePng(const uint8_t *png, size_t len, uint8_t *dst) {
  if (len < 24 || png[0] != 0x89 || png[1] != 'P' || png[2] != 'N' || png[3] != 'G') return false;
  uint32_t pw = ((uint32_t)png[16] << 24) | ((uint32_t)png[17] << 16) | ((uint32_t)png[18] << 8) | png[19];
  uint32_t ph = ((uint32_t)png[20] << 24) | ((uint32_t)png[21] << 16) | ((uint32_t)png[22] << 8) | png[23];
  float scale = 1.0f;
  if (pw > 0 && ph > 0) {
    float sx = (float)THUMB_SIZE / (float)pw;
    float sy = (float)THUMB_SIZE / (float)ph;
    scale = sx < sy ? sx : sy;
  }

  lgfx::LGFX_Sprite sprite(&lcd);
  sprite.setColorDepth(16);
  sprite.setPsram(true);
  if (!sprite.createSprite(THUMB_SIZE, THUMB_SIZE)) return false;
  sprite.fillScreen(0x0000);  // black backdrop: transparent PNG areas blend into the dark display
  sprite.drawPng((uint8_t *)png, len, 0, 0, THUMB_SIZE, THUMB_SIZE, 0, 0, scale, scale, lgfx::datum_t::middle_center);
  sprite.readRect(0, 0, THUMB_SIZE, THUMB_SIZE, (lgfx::rgb565_t *)dst);
  sprite.deleteSprite();

  // Circular alpha mask: the preview is only visible inside the progress ring
  // (radius = inner edge of the ring), with a soft 1 px edge and ~75 % opacity.
  uint8_t *alpha = (uint8_t *)dst + (size_t)THUMB_SIZE * THUMB_SIZE * 2;
  const float c = THUMB_SIZE * 0.5f;
  for (int y = 0; y < THUMB_SIZE; y++) {
    float dy = ((float)y + 0.5f) - c;
    for (int x = 0; x < THUMB_SIZE; x++) {
      float dx = ((float)x + 0.5f) - c;
      float t = THUMB_RADIUS - sqrtf(dx * dx + dy * dy) + 0.5f;
      uint8_t a;
      if (t <= 0.0f) a = 0;
      else if (t >= 1.0f) a = THUMB_ALPHA;
      else a = (uint8_t)(THUMB_ALPHA * t);
      alpha[y * THUMB_SIZE + x] = a;
    }
  }
  return true;
}

// Fast path for printers that serve the current plate preview over LAN HTTP:
// GET http://<printer>/i1/get_preview.png (X1/P1 series). Returns PNG size or 0.
size_t fetchHttpPreview(const char *host, uint8_t *out, size_t maxBytes) {
  WiFiClient client;
  if (!client.connect(host, 80)) return 0;
  char req[224];
  snprintf(req, sizeof(req),
           "GET /i1/get_preview.png HTTP/1.1\r\nHost: %s\r\nUser-Agent: BambuTagger-FaceBuddy/1.0\r\n"
           "Accept: image/png,image/*\r\nConnection: close\r\n\r\n",
           host);
  client.write((const uint8_t *)req, strlen(req));

  char header[512];
  size_t hl = 0;
  uint32_t t0 = millis();
  while (hl < sizeof(header) - 1 && (millis() - t0) < 2500) {
    if (client.available()) {
      header[hl++] = (char)client.read();
      if (hl >= 4 && memcmp(header + hl - 4, "\r\n\r\n", 4) == 0) break;
    } else if (!client.connected()) {
      break;
    } else {
      delay(2);
    }
  }
  header[hl] = '\0';
  if (!strstr(header, " 200 ")) {
    client.stop();
    return 0;
  }
  // Content-Length is optional in our simple reader; bail out on obviously huge bodies.
  const char *cl = strstr(header, "Content-Length:");
  if (!cl) cl = strstr(header, "content-length:");
  if (cl) {
    long len = atol(cl + 15);
    if (len <= 0 || (size_t)len > maxBytes) {
      client.stop();
      return 0;
    }
  }
  size_t got = 0;
  t0 = millis();
  while (got < maxBytes && (millis() - t0) < 5000) {
    int avail = client.available();
    if (avail > 0) {
      size_t want = (size_t)avail < (maxBytes - got) ? (size_t)avail : (maxBytes - got);
      int n = client.read(out + got, want);
      if (n > 0) {
        got += (size_t)n;
        t0 = millis();
      }
    } else if (!client.connected()) {
      break;
    } else {
      delay(2);
    }
  }
  client.stop();
  if (got >= 8 && out[0] == 0x89 && out[1] == 'P' && out[2] == 'N' && out[3] == 'G') return got;
  return 0;
}

void setThumbError(bool err) {
  StateGuard g;
  stateRaw().thumbError = err;
}

// Drops the currently published preview and its persisted PNG.  Called when a
// new job starts or a download/decode fails: a stale preview from an earlier
// job must never be shown (the display stays on the live camera instead).
bool invalidateThumbnail() {
  bool hadValid = false;
  {
    StateGuard g;
    RuntimeState &s = stateRaw();
    hadValid = s.thumbValid;
    s.thumbValid = false;
    s.thumbActive = 0;
    s.thumbKeyHash = 0;
  }
  if (LittleFS.exists("/thumb.png")) LittleFS.remove("/thumb.png");
  return hadValid;
}

// Full cache reset when a new print starts: hide and delete the persisted
// preview and drop any in-flight/invalidated download from the previous job.
void resetThumbCache() {
  {
    StateGuard g;
    RuntimeState &s = stateRaw();
    s.thumbValid = false;
    s.thumbActive = 0;
    s.thumbKeyHash = 0;
  }
  if (LittleFS.exists("/thumb.png")) LittleFS.remove("/thumb.png");
  if (LittleFS.exists("/thumb.tmp")) LittleFS.remove("/thumb.tmp");
  s_desiredKey = 0;
  s_lastAttemptHash = 0;
  s_lastAttemptMs = 0;
}

void failThumb(uint32_t key) {
  bool drop = false;
  {
    StateGuard g;
    RuntimeState &s = stateRaw();
    if (key == s_desiredKey) {
      s.thumbError = true;
      if (s.thumbValid || s.thumbKeyHash == key) {
        s.thumbValid = false;
        s.thumbKeyHash = 0;
        drop = true;
      }
    } else if (s.thumbKeyHash == key) {
      s.thumbValid = false;
      s.thumbKeyHash = 0;
      drop = true;
    }
  }
  if (drop && LittleFS.exists("/thumb.png")) LittleFS.remove("/thumb.png");
}

void thumbTask(void *) {
  ThumbRequest req;
  for (;;) {
    if (xQueueReceive(s_queue, &req, portMAX_DELAY) != pdTRUE) continue;
    s_downloading = true;
    uint32_t t0 = millis();
    LOG_I("Thumbnail: fetching preview from %s for '%s' (plate %u)", req.host, req.job, (unsigned)req.plate);
    size_t pngSize = fetchHttpPreview(req.host, s_png, PNG_MAX);
    if (pngSize == 0) {
      FtpsClient ftp;
      ftp.begin(req.host, req.code);
      pngSize = ftp.downloadThumbnail(req.job, req.gcodeFile, req.plate, s_png, PNG_MAX);
    }
    if (req.keyHash != s_desiredKey) {
      s_downloading = false;
      LOG_I("Thumbnail: stale request for '%s' dropped", req.job);
      continue;
    }
    if (pngSize == 0) {
      s_downloading = false;
      failThumb(req.keyHash);
      LOG_W("Thumbnail: download failed from %s for '%s' (will retry)", req.host, req.job);
      continue;
    }
    uint8_t writeIdx = s_hasPublished ? (uint8_t)(s_published ^ 1) : 0;
    if (!decodePng(s_png, pngSize, s_buf[writeIdx])) {
      s_downloading = false;
      failThumb(req.keyHash);
      LOG_W("Thumbnail: PNG decode failed (%u bytes)", (unsigned)pngSize);
      continue;
    }
    if (req.keyHash != s_desiredKey) {
      s_downloading = false;
      LOG_I("Thumbnail: stale decode for '%s' dropped", req.job);
      continue;
    }
    // Persist the PNG so the web UI preview can mirror the same background image.
    bool saved = false;
    {
      File tf = LittleFS.open("/thumb.tmp", "w");
      if (tf) {
        saved = tf.write(s_png, pngSize) == pngSize;
        tf.close();
      }
    }
    bool stale = false;
    {
      StateGuard g;
      RuntimeState &s = stateRaw();
      if (req.keyHash != s_desiredKey) {
        stale = true;
      } else {
        if (saved) {
          if (LittleFS.exists("/thumb.png")) LittleFS.remove("/thumb.png");
          LittleFS.rename("/thumb.tmp", "/thumb.png");
        }
        s.thumbActive = writeIdx;
        s.thumbKeyHash = req.keyHash;
        s.thumbValid = true;
        s.thumbRev++;
        s.thumbError = false;
      }
    }
    if (stale) {
      LittleFS.remove("/thumb.tmp");
      s_downloading = false;
      LOG_I("Thumbnail: stale result for '%s' dropped", req.job);
      continue;
    }
    s_published = writeIdx;
    s_hasPublished = true;
    s_downloading = false;
    LOG_I("Thumbnail: preview ready (%u bytes PNG, %u ms)", (unsigned)pngSize, (unsigned)(millis() - t0));
  }
}

}  // namespace

void thumbnailInit() {
  // Drop any preview persisted by an earlier boot: it cannot belong to the
  // current print job and must never be shown as a stale thumbnail.
  if (LittleFS.exists("/thumb.png")) LittleFS.remove("/thumb.png");
  if (LittleFS.exists("/thumb.tmp")) LittleFS.remove("/thumb.tmp");
  s_png = (uint8_t *)heap_caps_malloc(PNG_MAX, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  for (int i = 0; i < 2; i++) {
    s_buf[i] = (uint8_t *)heap_caps_malloc(THUMB_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_buf[i]) fillDsc(s_dsc[i], s_buf[i]);
  }
  if (!s_png || !s_buf[0] || !s_buf[1]) {
    LOG_W("Thumbnail: PSRAM allocation failed - background preview disabled");
    return;
  }
  // The Arduino framework builds mbedTLS with internal-SRAM allocation only, so
  // a second TLS session (FTPS data channel next to the ctrl channel and the
  // MQTT link) fails with MBEDTLS_ERR_SSL_ALLOC_FAILED.  Route all mbedTLS
  // allocations to PSRAM (the allocator falls back to internal RAM when PSRAM
  // is full, and heap_caps_free handles both kinds of pointers).  The platform
  // allocator is global, so this also gives the MQTT/WiFi TLS stack more room.
  int rc = mbedtls_platform_set_calloc_free(ps_mbedtls_calloc, ps_mbedtls_free);
  if (rc != 0) LOG_W("Thumbnail: PSRAM mbedTLS allocator unavailable (%d)", rc);
  s_queue = xQueueCreate(1, sizeof(ThumbRequest));
  if (!s_queue) return;
  xTaskCreatePinnedToCore(thumbTask, "knomi_thumb", 24576, nullptr, 1, &s_task, 0);
  LOG_I("Thumbnail: task started (preview %dx%d, PNG buffer %u KB, mbedTLS alloc -> PSRAM)",
        THUMB_SIZE, THUMB_SIZE, (unsigned)(PNG_MAX / 1024));
}

void thumbnailService(uint32_t now, bool connected, const PrinterConfig &cfg, const PrinterStatus &st) {
  if (!s_queue) return;
  const char *pvHost = previewHostFor(cfg);
  uint32_t baseKey = requestHash(cfg, st);
  bool active = strcmp(st.state, "RUNNING") == 0 || strcmp(st.state, "PAUSE") == 0;
  static bool s_wasActive = false;
  static uint32_t s_lastActiveHash = 0;
  static uint32_t s_thumbSession = 0;
  if (active) {
    if (!s_wasActive || baseKey != s_lastActiveHash) {
      s_thumbSession++;
      resetThumbCache();
      LOG_I("Thumbnail: new print detected (session %u) - cache cleared",
            (unsigned)s_thumbSession);
      s_lastActiveHash = baseKey;
    }
  } else {
    s_lastActiveHash = 0;
  }
  s_wasActive = active;

  if (!connected) return;
  if (strcmp(st.state, "RUNNING") != 0 && strcmp(st.state, "PAUSE") != 0 && strcmp(st.state, "FINISH") != 0) return;
  if (!st.job[0] || !pvHost[0] || !cfg.accessCode[0]) return;

  uint32_t key = baseKey ^ (s_thumbSession * 0x9E3779B9u);
  if (key == 0) key = 1;
  uint32_t haveKey = 0;
  {
    StateGuard g;
    haveKey = stateRaw().thumbKeyHash;
  }
  if (haveKey == key && haveKey != 0) return;

  if (key == s_lastAttemptHash && (now - s_lastAttemptMs) < RETRY_MS) return;
  if (key == s_lastAttemptHash && s_downloading) return;

  ThumbRequest req{};
  strlcpy(req.host, pvHost, sizeof(req.host));
  strlcpy(req.code, cfg.accessCode, sizeof(req.code));
  strlcpy(req.job, st.job, sizeof(req.job));
  strlcpy(req.gcodeFile, st.gcodeFile, sizeof(req.gcodeFile));
  req.plate = st.plateNum;
  req.keyHash = key;
  // Any previously published preview belongs to an older key (or failed
  // retry): drop it before fetching so the display stays on the camera until
  // the new thumbnail is actually ready.
  s_desiredKey = key;
  invalidateThumbnail();
  if (key != s_lastAttemptHash) setThumbError(false);
  if (xQueueOverwrite(s_queue, &req) == pdTRUE) {
    s_lastAttemptMs = now;
    s_lastAttemptHash = key;
    LOG_I("Thumbnail: queued for '%s' (plate %u)", req.job, (unsigned)req.plate);
  }
}

const lv_image_dsc_t *thumbnailDsc(uint8_t idx) {
  if (idx > 1 || !s_buf[idx]) return nullptr;
  return &s_dsc[idx];
}

bool thumbnailDownloadActive() { return s_downloading; }
