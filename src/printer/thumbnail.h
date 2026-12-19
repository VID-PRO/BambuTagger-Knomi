#pragma once
#include <stdint.h>
#include <lvgl.h>
#include "core/screen_model.h"

/**
 * Print-job preview ("thumbnail") shown semi-transparent behind the printing
 * view on the round display.
 *
 * The net task calls thumbnailService() whenever the printer status is updated;
 * a dedicated task downloads the plate preview PNG (LAN HTTP /i1/get_preview.png
 * first, then implicit FTPS on port 990 as used by Bambu Studio and
 * BambuTagger-Console) from PrinterConfig.previewHost (or host when empty),
 * decodes it with LovyanGFX into a 200x200 RGB565A8 buffer (PSRAM, colour +
 * alpha plane) that is only visible inside the progress ring (circular alpha
 * mask, ~75 % opacity) and publishes it through RuntimeState.thumbRev /
 * thumbActive.
 */
void thumbnailInit();
void thumbnailService(uint32_t now, bool connected, const PrinterConfig &cfg, const PrinterStatus &st);
/** Returns the LVGL image descriptor of buffer 0/1, or nullptr if unavailable. */
const lv_image_dsc_t *thumbnailDsc(uint8_t idx);
/** True while the thumbnail task is fetching/decoding (camera task pauses then). */
bool thumbnailDownloadActive();
