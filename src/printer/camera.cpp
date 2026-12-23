#include "camera.h"

#include <LovyanGFX.hpp>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "bambu_tls_client.h"
#include "config.h"
#include "display/display.h"
#include "logbuf.h"
#include "state.h"
#include "thumbnail.h"

namespace {

constexpr int CAM_SIZE = 200;
constexpr size_t CAM_IMG_BYTES = (size_t)CAM_SIZE * CAM_SIZE * 3;   // RGB565 + A8
constexpr float CAM_RADIUS = 93.0f;   // inner radius of the progress ring
constexpr uint8_t CAM_ALPHA = 192;    // ~75 % opacity inside the circle, 0 outside
constexpr uint16_t CAM_PORT = 6000;
constexpr size_t CAM_JPG_MAX = 200 * 1024;
constexpr size_t CAM_FRAME_MAX = 32 * 1024;   // max payload of one :6000 frame
constexpr uint32_t CAM_INTERVAL_MS = 600;     // pause between two camera stills
constexpr uint32_t CAM_IO_TIMEOUT_MS = 8000;

constexpr uint32_t MAGIC_LOGIN = 0x0101013Fu;
constexpr uint32_t MAGIC_LOGIN_ACK = 0x0001013Fu;
constexpr uint32_t MAGIC_CTRL = 0x0102013Fu;
constexpr uint32_t MAGIC_CTRL_ACK = 0x0002013Fu;

struct CamTarget {
  char host[40];
  char code[33];
  bool enabled;
  uint32_t key;
};

SemaphoreHandle_t s_mutex = nullptr;
TaskHandle_t s_task = nullptr;
CamTarget s_target = {};

uint8_t *s_img[2] = {nullptr, nullptr};        // 200x200 RGB565A8 (PSRAM)
lv_image_dsc_t s_dsc[2] = {};
uint8_t *s_jpg[2] = {nullptr, nullptr};        // latest camera JPEGs (PSRAM, double buffered)
uint32_t s_jpgLen[2] = {0, 0};
uint8_t *s_frame = nullptr;                    // scratch buffer for one :6000 frame payload (PSRAM)
uint8_t s_published = 0;
bool s_hasPublished = false;

void fillDsc(lv_image_dsc_t &d, uint8_t *buf) {
  memset(&d, 0, sizeof(d));
  d.header.magic = LV_IMAGE_HEADER_MAGIC;
  d.header.cf = LV_COLOR_FORMAT_RGB565A8;
  d.header.w = CAM_SIZE;
  d.header.h = CAM_SIZE;
  d.header.stride = CAM_SIZE * 2;
  d.data_size = CAM_IMG_BYTES;
  d.data = buf;
}

// ---------------------------------------------------------------- :6000 protocol

bool readExact(BambuTlsClient &c, uint8_t *buf, size_t n, uint32_t timeoutMs) {
  size_t got = 0;
  uint32_t t = millis();
  while (got < n) {
    if (millis() - t > timeoutMs) return false;
    if (c.available()) {
      int r = c.read(buf + got, n - got);
      if (r > 0) {
        got += (size_t)r;
        t = millis();
      } else {
        delay(1);
      }
    } else {
      if (!c.connected()) return false;
      delay(1);
    }
  }
  return true;
}

bool sendFrame(BambuTlsClient &c, uint32_t &frameSeq, uint32_t magic, const uint8_t *payload, size_t len) {
  uint32_t vals[4] = {(uint32_t)len, magic, frameSeq++, 0};
  uint8_t hdr[16];
  memcpy(hdr, vals, sizeof(hdr));
  if (c.write(hdr, sizeof(hdr)) != sizeof(hdr)) return false;
  if (len && c.write(payload, len) != len) return false;
  return true;
}

bool readFrame(BambuTlsClient &c, uint32_t &payloadLen, uint32_t &magic, uint32_t &seq) {
  uint8_t hdr[16];
  if (!readExact(c, hdr, sizeof(hdr), CAM_IO_TIMEOUT_MS)) return false;
  uint32_t vals[4];
  memcpy(vals, hdr, sizeof(vals));
  payloadLen = vals[0];
  magic = vals[1];
  seq = vals[2];
  if (payloadLen > CAM_FRAME_MAX) return false;
  if (payloadLen && !readExact(c, s_frame, payloadLen, CAM_IO_TIMEOUT_MS)) return false;
  s_frame[payloadLen] = 0;
  return true;
}

// Find `"key":<int>` in a NUL-terminated JSON snippet; returns fallback if absent.
int jsonInt(const char *json, const char *key, int fallback) {
  const char *p = strstr(json, key);
  if (!p) return fallback;
  p += strlen(key);
  while (*p == ' ' || *p == '\t') p++;
  return atoi(p);
}

struct CamStream {
  BambuTlsClient tls;
  bool open = false;
  char host[40] = {};
  char code[33] = {};
  uint32_t frameSeq = 1;
  uint32_t cmdSeq = 1;

  void close() {
    if (open) {
      tls.stop();
      open = false;
    }
  }
};

bool streamOpen(CamStream &s, const char *host, const char *code) {
  s.close();
  s.frameSeq = 1;
  s.cmdSeq = 1;
  LOG_I("Camera: connecting to %s:%u", host, (unsigned)CAM_PORT);
  if (!s.tls.connect(host, CAM_PORT, nullptr, 9000, true)) {
    LOG_W("Camera: TLS connect to %s:%u failed", host, (unsigned)CAM_PORT);
    return false;
  }

  // 1) login subchannel 0x01: 16-byte header + user[8] + access code[8]
  uint8_t login[16] = {};
  memcpy(login, "bblp", 4);
  for (int i = 0; i < 8 && code[i]; i++) login[8 + i] = (uint8_t)code[i];
  if (!sendFrame(s.tls, s.frameSeq, MAGIC_LOGIN, login, sizeof(login))) {
    s.close();
    return false;
  }
  uint32_t plen = 0, magic = 0, seq = 0;
  if (!readFrame(s.tls, plen, magic, seq) || magic != MAGIC_LOGIN_ACK) {
    LOG_W("Camera: login rejected (magic=0x%08x)", (unsigned)magic);
    s.close();
    return false;
  }

  // 2) CTRL setup (mtype 12291): t_av=1, inner mtype 12289
  char setup[224];
  uint32_t pid = esp_random();
  snprintf(setup, sizeof(setup),
           "{\"sequence\":0,\"mtype\":12291,\"req\":{\"t_av\":1,\"mtype\":12289,\"peer_t\":3,"
           "\"pid\":\"%08x\",\"ver\":\"02.03.00.00\"}}",
           (unsigned)pid);
  if (!sendFrame(s.tls, s.frameSeq, MAGIC_CTRL, (const uint8_t *)setup, strlen(setup))) {
    s.close();
    return false;
  }
  if (!readFrame(s.tls, plen, magic, seq) || magic != MAGIC_CTRL_ACK) {
    LOG_W("Camera: setup failed (magic=0x%08x)", (unsigned)magic);
    s.close();
    return false;
  }
  char js[256];
  size_t jl = plen < sizeof(js) - 1 ? plen : sizeof(js) - 1;
  memcpy(js, s_frame, jl);
  js[jl] = 0;
  if (jsonInt(js, "\"result\":", -1) != 0) {
    LOG_W("Camera: setup rejected: %.80s", js);
    s.close();
    return false;
  }
  s.open = true;
  strlcpy(s.host, host, sizeof(s.host));
  strlcpy(s.code, code, sizeof(s.code));
  LOG_I("Camera: :6000 session ready");
  return true;
}

// FILE_DOWNLOAD (cmdtype 4) of mem:/26 -> latest chamber-camera JPEG.
size_t camFetch(CamStream &s, uint8_t *out, size_t maxBytes) {
  char cmd[192];
  snprintf(cmd, sizeof(cmd),
           "{\"mtype\":12289,\"cmdtype\":4,\"sequence\":%u,\"req\":{\"path\":\"mem:/26\",\"offset\":0}}",
           (unsigned)s.cmdSeq++);
  if (!sendFrame(s.tls, s.frameSeq, MAGIC_CTRL, (const uint8_t *)cmd, strlen(cmd))) return 0;

  size_t got = 0;
  for (int guard = 0; guard < 80; guard++) {
    uint32_t plen = 0, magic = 0, seq = 0;
    if (!readFrame(s.tls, plen, magic, seq)) {
      LOG_W("Camera: frame read timeout");
      return 0;
    }
    if (magic != MAGIC_CTRL_ACK) continue;

    // JSON prefix = first balanced {...} object; binary payload follows \n\n
    const char *text = (const char *)s_frame;
    int depth = 0, jend = -1;
    bool inStr = false;
    for (uint32_t i = 0; i < plen; i++) {
      char ch = text[i];
      if (ch == '"' && (i == 0 || text[i - 1] != '\\')) inStr = !inStr;
      else if (!inStr) {
        if (ch == '{') depth++;
        else if (ch == '}') {
          if (--depth == 0) {
            jend = (int)i + 1;
            break;
          }
        }
      }
    }
    if (jend <= 0) {
      LOG_W("Camera: malformed reply frame (%u bytes)", (unsigned)plen);
      return 0;
    }
    char js[384];
    size_t jl = (size_t)jend < sizeof(js) - 1 ? (size_t)jend : sizeof(js) - 1;
    memcpy(js, s_frame, jl);
    js[jl] = 0;

    size_t binOff = (size_t)jend;
    if (binOff + 1 < plen && s_frame[binOff] == '\n' && s_frame[binOff + 1] == '\n') binOff += 2;
    else if (binOff + 3 < plen && s_frame[binOff] == '\r' && s_frame[binOff + 1] == '\n' &&
             s_frame[binOff + 2] == '\r' && s_frame[binOff + 3] == '\n') binOff += 4;
    size_t binLen = plen > binOff ? plen - binOff : 0;

    // The first reply carries a 12-byte JSON meta blob (mem_dl_param_size) that
    // is not part of the JPEG; all later frames are raw JPEG fragments.
    bool metaBlob = strstr(js, "mem_dl_param_size") != nullptr;
    if (binLen && !metaBlob) {
      if (got + binLen > maxBytes) {
        LOG_W("Camera: JPEG exceeds buffer (%u + %u)", (unsigned)got, (unsigned)binLen);
        return 0;
      }
      memcpy(out + got, s_frame + binOff, binLen);
      got += binLen;
    }

    int result = jsonInt(js, "\"result\":", -1);
    if (result == 1) continue;
    if (result == 0) {
      int total = jsonInt(js, "\"total\":", -1);
      if (total > 0 && (size_t)total != got) {
        LOG_W("Camera: size mismatch (got %u, want %d)", (unsigned)got, total);
        return 0;
      }
      return got;
    }
    LOG_W("Camera: download failed (result=%d)", result);
    return 0;
  }
  return 0;
}

// ---------------------------------------------------------------- JPEG decode

bool decodeJpeg(const uint8_t *jpg, size_t len, uint8_t *dst) {
  if (len < 4 || jpg[0] != 0xFF || jpg[1] != 0xD8) return false;

  // Read image size from the SOF marker.
  int w = 0, h = 0;
  size_t i = 2;
  while (i + 9 < len) {
    if (jpg[i] != 0xFF) {
      i++;
      continue;
    }
    uint8_t m = jpg[i + 1];
    if (m == 0xD8 || m == 0x01 || (m >= 0xD0 && m <= 0xD7)) {
      i += 2;
      continue;
    }
    if (m == 0xD9 || m == 0xDA) break;
    size_t seglen = ((size_t)jpg[i + 2] << 8) | jpg[i + 3];
    if (seglen < 2 || i + 2 + seglen > len) break;
    if (m == 0xC0 || m == 0xC1 || m == 0xC2) {
      h = (jpg[i + 5] << 8) | jpg[i + 6];
      w = (jpg[i + 7] << 8) | jpg[i + 8];
      break;
    }
    i += 2 + seglen;
  }
  if (w <= 0 || h <= 0) return false;

  lgfx::LGFX_Sprite sprite(&lcd);
  sprite.setColorDepth(16);
  sprite.setPsram(true);
  if (!sprite.createSprite(CAM_SIZE, CAM_SIZE)) return false;
  sprite.fillScreen(0x0000);
  // Scale so the shorter side fills the 200x200 square, crop the longer side
  // symmetrically (16:9 camera frame -> centred square) so the circle is filled.
  float zoom = (float)CAM_SIZE / (float)(w < h ? w : h);
  int offX = (int)lroundf((w * zoom - CAM_SIZE) * 0.5f);
  int offY = (int)lroundf((h * zoom - CAM_SIZE) * 0.5f);
  if (offX < 0) offX = 0;
  if (offY < 0) offY = 0;
  sprite.drawJpg(jpg, (uint32_t)len, 0, 0, CAM_SIZE, CAM_SIZE, offX, offY, zoom, zoom, lgfx::datum_t::top_left);
  sprite.readRect(0, 0, CAM_SIZE, CAM_SIZE, (lgfx::rgb565_t *)dst);
  sprite.deleteSprite();

  // Circular alpha mask: visible only inside the progress ring (~75 % opacity).
  uint8_t *alpha = dst + (size_t)CAM_SIZE * CAM_SIZE * 2;
  const float c = CAM_SIZE * 0.5f;
  for (int y = 0; y < CAM_SIZE; y++) {
    float dy = ((float)y + 0.5f) - c;
    for (int x = 0; x < CAM_SIZE; x++) {
      float dx = ((float)x + 0.5f) - c;
      float t = CAM_RADIUS - sqrtf(dx * dx + dy * dy) + 0.5f;
      uint8_t a;
      if (t <= 0.0f) a = 0;
      else if (t >= 1.0f) a = CAM_ALPHA;
      else a = (uint8_t)(CAM_ALPHA * t);
      alpha[y * CAM_SIZE + x] = a;
    }
  }
  return true;
}

// ---------------------------------------------------------------- task

void setCamError(bool err) {
  StateGuard g;
  RuntimeState &st = stateRaw();
  if (st.camError != err) st.camError = err;
  // Never keep alternating a stale cached camera frame while the live
  // camera is failing: the error notice and the preview would contradict
  // each other. A fresh frame restores camValid on the next success.
  if (err) st.camValid = false;
}

void camTask(void *) {
  CamStream stream;
  uint32_t frames = 0;
  bool errShown = false;
  for (;;) {
    // Do not compete with the thumbnail download (FTPS + ZIP scan on the same
    // core): the printer and the ESP32 handle the preview much faster alone.
    if (thumbnailDownloadActive()) {
      vTaskDelay(pdMS_TO_TICKS(120));
      continue;
    }
    CamTarget tgt;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    tgt = s_target;
    xSemaphoreGive(s_mutex);

    if (!tgt.enabled) {
      if (stream.open) {
        stream.close();
        LOG_I("Camera: stream closed");
      }
      if (errShown) {
        errShown = false;
        setCamError(false);
      }
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }

    if (!stream.open || strcmp(stream.host, tgt.host) != 0 || strcmp(stream.code, tgt.code) != 0) {
      if (!streamOpen(stream, tgt.host, tgt.code)) {
        stream.close();
        if (!errShown) {
          errShown = true;
          setCamError(true);
        }
        // Back off: the printer's :6000 service refuses TLS sessions while its
        // session table is full (e.g. after an unclean disconnect) - hammering
        // it every second does not help.  Retry gently in the background.
        vTaskDelay(pdMS_TO_TICKS(10000));
        continue;
      }
    }

    auto targetStillCurrent = [&]() -> bool {
      xSemaphoreTake(s_mutex, portMAX_DELAY);
      bool current = s_target.enabled && s_target.key == tgt.key;
      xSemaphoreGive(s_mutex);
      return current;
    };

    uint8_t writeIdx = s_hasPublished ? (uint8_t)(s_published ^ 1) : 0;
    uint32_t t0 = millis();
    size_t jpgLen = camFetch(stream, s_jpg[writeIdx], CAM_JPG_MAX);
    if (!targetStillCurrent()) {
      // New print job started while the frame was in flight: discard it so
      // the old print's camera image is never published for the new job.
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    if (jpgLen == 0) {
      stream.close();
      if (!errShown) {
        errShown = true;
        setCamError(true);
      }
      vTaskDelay(pdMS_TO_TICKS(3000));
      continue;
    }
    if (!decodeJpeg(s_jpg[writeIdx], jpgLen, s_img[writeIdx])) {
      if (!errShown) {
        errShown = true;
        setCamError(true);
      }
      LOG_W("Camera: JPEG decode failed (%u bytes)", (unsigned)jpgLen);
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    uint32_t rev = 0;
    bool published = false;
    {
      // Check the target generation again under the same locks used to
      // publish, so an in-flight frame of the previous print can never slip
      // through between the new-print cache reset and the StateGuard update.
      StateGuard g;
      xSemaphoreTake(s_mutex, portMAX_DELAY);
      if (s_target.enabled && s_target.key == tgt.key) {
        s_jpgLen[writeIdx] = (uint32_t)jpgLen;
        s_published = writeIdx;
        s_hasPublished = true;
        RuntimeState &s = stateRaw();
        s.camActive = writeIdx;
        s.camValid = true;
        rev = ++s.camRev;
        published = true;
      }
      xSemaphoreGive(s_mutex);
    }
    if (!published) {
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    if (errShown) {
      errShown = false;
      setCamError(false);
    }
    frames++;
    if (frames <= 3 || (frames % 20) == 1) {
      LOG_I("Camera: frame #%u ready (%u bytes JPEG, %u ms, rev %u)", (unsigned)frames, (unsigned)jpgLen,
            (unsigned)(millis() - t0), (unsigned)rev);
    }
    vTaskDelay(pdMS_TO_TICKS(CAM_INTERVAL_MS));
  }
}

}  // namespace

void cameraInit() {
  if (!s_mutex) s_mutex = xSemaphoreCreateMutex();
  if (!s_mutex) return;
  for (int i = 0; i < 2; i++) {
    s_img[i] = (uint8_t *)heap_caps_malloc(CAM_IMG_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_img[i]) fillDsc(s_dsc[i], s_img[i]);
    s_jpg[i] = (uint8_t *)heap_caps_malloc(CAM_JPG_MAX, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
  s_frame = (uint8_t *)heap_caps_malloc(CAM_FRAME_MAX + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!s_img[0] || !s_img[1] || !s_jpg[0] || !s_jpg[1] || !s_frame) {
    LOG_W("Camera: PSRAM allocation failed - live camera disabled");
    return;
  }
  xTaskCreatePinnedToCore(camTask, "knomi_cam", 22528, nullptr, 1, &s_task, 0);
  LOG_I("Camera: task started (%dx%d preview, JPEG buffer %u KB)", CAM_SIZE, CAM_SIZE, (unsigned)(CAM_JPG_MAX / 1024));
}

void cameraService(uint32_t now, bool connected, const PrinterConfig &cfg, const PrinterStatus &st) {
  (void)now;
  if (!s_mutex) return;
  const char *pvHost = cfg.previewHost[0] ? cfg.previewHost : cfg.host;
  bool running = strcmp(st.state, "RUNNING") == 0 || strcmp(st.state, "PAUSE") == 0;
  bool wants = connected && running && pvHost[0] && cfg.accessCode[0];

  // Give every print job its own camera generation. A new print (including a
  // reprint of the same job) or a job/plate change invalidates the last frame
  // immediately so the display never shows the previous print's camera image.
  uint32_t jobHash = 2166136261u;
  auto mix = [&](const char *s) {
    while (s && *s) {
      jobHash ^= (uint8_t)*s++;
      jobHash *= 16777619u;
    }
  };
  mix(pvHost);
  mix(cfg.accessCode);
  mix(st.job);
  mix(st.gcodeFile);
  char plate[16];
  snprintf(plate, sizeof(plate), "|%u", (unsigned)st.plateNum);
  mix(plate);

  static bool s_wasRunning = false;
  static bool s_wasConnected = false;
  static uint32_t s_lastJobHash = 0;
  static uint32_t s_camSession = 0;
  bool newSession = false;
  if (running) {
    if (!s_wasRunning || jobHash != s_lastJobHash) {
      s_camSession++;
      newSession = true;
    }
    s_lastJobHash = jobHash;
  } else {
    s_lastJobHash = 0;
  }
  s_wasRunning = running;
  bool invalidate = newSession || (!connected && s_wasConnected);
  s_wasConnected = connected;

  uint32_t key = jobHash ^ (s_camSession * 0x9E3779B9u);
  if (key == 0) key = 1;

  bool changed = false;
  {
    StateGuard g;
    RuntimeState &s = stateRaw();
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    if (invalidate) {
      // Clear both the visible camera state and the cached JPEG metadata for
      // the previous print; the display falls back to a valid thumbnail or
      // shows nothing until a fresh frame of this print has arrived.
      s.camValid = false;
      s.camActive = 0;
      s_hasPublished = false;
      s_jpgLen[0] = 0;
      s_jpgLen[1] = 0;
      s_published = 0;
    }
    if (wants) {
      if (!s_target.enabled || strcmp(s_target.host, pvHost) != 0 ||
          strcmp(s_target.code, cfg.accessCode) != 0 || s_target.key != key) {
        strlcpy(s_target.host, pvHost, sizeof(s_target.host));
        strlcpy(s_target.code, cfg.accessCode, sizeof(s_target.code));
        s_target.key = key;
        s_target.enabled = true;
        changed = true;
      }
    } else if (s_target.enabled) {
      s_target.enabled = false;
      s_target.key = 0;
      changed = true;
    }
    xSemaphoreGive(s_mutex);
  }

  if (changed) {
    if (wants) LOG_I("Camera: enabled for %s (session %u)", pvHost, (unsigned)s_camSession);
    else LOG_I("Camera: disabled");
  }
}

const lv_image_dsc_t *cameraDsc(uint8_t idx) {
  if (idx > 1 || !s_img[idx]) return nullptr;
  return &s_dsc[idx];
}

bool cameraLockJpeg(const uint8_t **data, uint32_t *len) {
  if (!s_mutex || !data || !len) return false;
  bool valid;
  {
    StateGuard g;
    valid = stateRaw().camValid;
  }
  if (!valid) return false;
  xSemaphoreTake(s_mutex, portMAX_DELAY);
  if (!s_hasPublished || s_jpgLen[s_published] == 0 || !s_jpg[s_published]) {
    xSemaphoreGive(s_mutex);
    return false;
  }
  *data = s_jpg[s_published];
  *len = s_jpgLen[s_published];
  return true;   // caller must call cameraUnlockJpeg()
}

void cameraUnlockJpeg() {
  if (s_mutex) xSemaphoreGive(s_mutex);
}
