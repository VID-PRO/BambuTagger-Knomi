#include "storage.h"

#include <LittleFS.h>
#include <Preferences.h>
#include <string.h>
#include "logbuf.h"

static ReactionOverride s_overrides[UI_REACTION_COUNT];
static SemaphoreHandle_t s_mtx = nullptr;

static void lock() {
  if (!s_mtx) s_mtx = xSemaphoreCreateMutex();
  xSemaphoreTake(s_mtx, portMAX_DELAY);
}
static void unlock() { xSemaphoreGive(s_mtx); }

static void persistMeta() {
  JsonDocument doc;
  for (size_t i = 0; i < UI_REACTION_COUNT; i++) {
    const ReactionOverride &o = s_overrides[i];
    if (!o.present) continue;
    JsonObject j = doc[UI_REACTIONS[i].id].to<JsonObject>();
    j["file"] = o.file;
    j["size"] = o.size;
    j["width"] = o.width;
    j["height"] = o.height;
    j["rev"] = o.rev;
  }
  String out;
  serializeJson(doc, out);
  Preferences prefs;
  if (prefs.begin("knomi", false)) {
    prefs.putString("reactions", out);
    prefs.end();
  }
}

bool storageBegin() {
  if (!s_mtx) s_mtx = xSemaphoreCreateMutex();
  memset(s_overrides, 0, sizeof(s_overrides));

  // The asset partition is labelled "spiffs" (stock partition table) but is
  // formatted and used as LittleFS by this firmware. First boot formats it.
  if (!LittleFS.begin(false, "/littlefs", 10, "spiffs")) {
    LOG_W("LittleFS mount failed, formatting asset partition (stock GIFs are discarded)");
    if (!LittleFS.begin(true, "/littlefs", 10, "spiffs")) {
      LOG_E("LittleFS format failed");
      return false;
    }
  }
  if (!LittleFS.exists("/reactions")) LittleFS.mkdir("/reactions");

  // Clean up leftovers from interrupted uploads.
  File dir = LittleFS.open("/reactions");
  if (dir && dir.isDirectory()) {
    File f = dir.openNextFile();
    while (f) {
      const char *full = f.name();
      const char *base = strrchr(full, '/');
      base = base ? base + 1 : full;
      if (strstr(base, "tmp_") != nullptr) {
        String path = String("/reactions/") + base;
        f.close();
        LittleFS.remove(path);
      } else {
        f.close();
      }
      f = dir.openNextFile();
    }
    dir.close();
  }

  Preferences prefs;
  if (prefs.begin("knomi", true)) {
    String raw = prefs.getString("reactions", "");
    prefs.end();
    if (raw.length() > 0) {
      JsonDocument doc;
      if (!deserializeJson(doc, raw)) {
        for (size_t i = 0; i < UI_REACTION_COUNT; i++) {
          JsonObject j = doc[UI_REACTIONS[i].id];
          if (j.isNull()) continue;
          ReactionOverride o{};
          o.present = true;
          strlcpy(o.file, j["file"] | UI_REACTIONS[i].id, sizeof(o.file));
          o.size = j["size"] | 0;
          o.width = j["width"] | 0;
          o.height = j["height"] | 0;
          o.rev = j["rev"] | 1;
          char path[48];
          snprintf(path, sizeof(path), "/reactions/%s.gif", UI_REACTIONS[i].id);
          if (!LittleFS.exists(path) || o.size == 0 || o.width > UI_GIF_MAX_WIDTH || o.height > UI_GIF_MAX_HEIGHT) {
            continue;  // file vanished or invalid metadata -> fall back to built-in reaction
          }
          s_overrides[i] = o;
        }
      }
    }
  }
  if (storageUsedBytes() > 0) {
    LOG_I("Stored GIF reactions: %u bytes used", (unsigned)storageUsedBytes());
  }
  return true;
}

uint32_t storageUsedBytes() {
  lock();
  uint32_t sum = 0;
  for (size_t i = 0; i < UI_REACTION_COUNT; i++) {
    if (s_overrides[i].present) sum += s_overrides[i].size;
  }
  unlock();
  return sum;
}

uint32_t storageOtherBytes(int reactionIdx) {
  lock();
  uint32_t sum = 0;
  for (size_t i = 0; i < UI_REACTION_COUNT; i++) {
    if ((int)i != reactionIdx && s_overrides[i].present) sum += s_overrides[i].size;
  }
  unlock();
  return sum;
}

bool storageGetOverride(int reactionIdx, ReactionOverride &out) {
  if (reactionIdx < 0 || (size_t)reactionIdx >= UI_REACTION_COUNT) return false;
  lock();
  out = s_overrides[reactionIdx];
  bool present = out.present;
  unlock();
  return present;
}

void storageSlotPath(int reactionIdx, char *out, size_t outLen) {
  const char *id = (reactionIdx >= 0 && (size_t)reactionIdx < UI_REACTION_COUNT) ? UI_REACTIONS[reactionIdx].id : "invalid";
  snprintf(out, outLen, "/reactions/%s.gif", id);
}

void storageSlotTmpPath(int reactionIdx, char *out, size_t outLen) {
  const char *id = (reactionIdx >= 0 && (size_t)reactionIdx < UI_REACTION_COUNT) ? UI_REACTIONS[reactionIdx].id : "invalid";
  snprintf(out, outLen, "/reactions/tmp_%s.gif", id);
}

const char *storageSlotFilename(int reactionIdx) {
  static char buf[48];
  storageSlotPath(reactionIdx, buf, sizeof(buf));
  return buf;
}

bool storageSetOverride(int reactionIdx, const char *displayName, uint32_t size, uint16_t width, uint16_t height) {
  if (reactionIdx < 0 || (size_t)reactionIdx >= UI_REACTION_COUNT) return false;
  lock();
  ReactionOverride &o = s_overrides[reactionIdx];
  uint32_t nextRev = o.rev + 1;
  memset(&o, 0, sizeof(o));
  o.present = true;
  strlcpy(o.file, (displayName && displayName[0]) ? displayName : UI_REACTIONS[reactionIdx].id, sizeof(o.file));
  o.size = size;
  o.width = width;
  o.height = height;
  o.rev = nextRev ? nextRev : 1;
  persistMeta();
  unlock();
  return true;
}

bool storageDeleteOverride(int reactionIdx) {
  if (reactionIdx < 0 || (size_t)reactionIdx >= UI_REACTION_COUNT) return false;
  char path[48];
  storageSlotPath(reactionIdx, path, sizeof(path));
  lock();
  bool had = s_overrides[reactionIdx].present;
  memset(&s_overrides[reactionIdx], 0, sizeof(s_overrides[reactionIdx]));
  persistMeta();
  unlock();
  if (LittleFS.exists(path)) LittleFS.remove(path);
  return had;
}

void storageClearAll() {
  lock();
  memset(s_overrides, 0, sizeof(s_overrides));
  Preferences prefs;
  if (prefs.begin("knomi", false)) {
    prefs.remove("reactions");
    prefs.end();
  }
  unlock();
  for (size_t i = 0; i < UI_REACTION_COUNT; i++) {
    char path[48];
    storageSlotPath((int)i, path, sizeof(path));
    if (LittleFS.exists(path)) LittleFS.remove(path);
    storageSlotTmpPath((int)i, path, sizeof(path));
    if (LittleFS.exists(path)) LittleFS.remove(path);
  }
}

void storageOverridesToJson(JsonObject obj) {
  lock();
  for (size_t i = 0; i < UI_REACTION_COUNT; i++) {
    const ReactionOverride &o = s_overrides[i];
    if (!o.present) continue;
    JsonObject j = obj[UI_REACTIONS[i].id].to<JsonObject>();
    j["slot"] = UI_REACTIONS[i].id;
    j["file"] = o.file;
    j["size"] = o.size;
    j["width"] = o.width;
    j["height"] = o.height;
    j["rev"] = o.rev;
  }
  unlock();
}

bool storageValidateGifHeader(const uint8_t *data, size_t len, int reactionIdx, size_t *outWidth, size_t *outHeight, const char **err) {
  if (len < 10) {
    *err = "GIF header too short";
    return false;
  }
  if (memcmp(data, "GIF87a", 6) != 0 && memcmp(data, "GIF89a", 6) != 0) {
    *err = "Not a GIF file (GIF87a/GIF89a expected)";
    return false;
  }
  size_t w = (size_t)data[6] | ((size_t)data[7] << 8);
  size_t h = (size_t)data[8] | ((size_t)data[9] << 8);
  if (w == 0 || h == 0 || w > UI_GIF_MAX_WIDTH || h > UI_GIF_MAX_HEIGHT) {
    *err = "GIF dimensions exceed 240 x 240";
    return false;
  }
  *outWidth = w;
  *outHeight = h;
  (void)reactionIdx;
  return true;
}
