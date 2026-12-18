#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "state.h"
#include "ui_spec.h"

/** Mounts LittleFS on the asset partition and loads reaction metadata. Formats on first use. */
bool storageBegin();

/** Sum of all stored reaction GIF sizes (for the 3 MB budget). */
uint32_t storageUsedBytes();
/** Bytes used by all reactions except `reactionIdx` (for validating a replacement). */
uint32_t storageOtherBytes(int reactionIdx);
/** Thread-safe copy of a slot's override metadata. */
bool storageGetOverride(int reactionIdx, ReactionOverride &out);

const char *storageSlotFilename(int reactionIdx);   // "/reactions/printing.gif"
void storageSlotTmpPath(int reactionIdx, char *out, size_t outLen); // "/reactions/tmp_printing.gif"
void storageSlotPath(int reactionIdx, char *out, size_t outLen);

/** Updates metadata after a GIF file was moved into place. Persists to NVS. */
bool storageSetOverride(int reactionIdx, const char *displayName, uint32_t size, uint16_t width, uint16_t height);
/** Removes metadata and the GIF file. */
bool storageDeleteOverride(int reactionIdx);
/** Removes all reaction files and metadata (factory reset). */
void storageClearAll();
/** Serialises overrides as {"printing":{"file":...,"size":...,"width":...,"height":...,"rev":...}, ...} */
void storageOverridesToJson(JsonObject obj);

/** Validates a GIF header chunk. Returns false and sets *err on failure. */
bool storageValidateGifHeader(const uint8_t *data, size_t len, int reactionIdx, size_t *outWidth, size_t *outHeight, const char **err);
