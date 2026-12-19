#pragma once
#include <stdint.h>
#include <lvgl.h>
#include "core/screen_model.h"

/**
 * Live camera stills ("mem:/26" JPEG frames from the printer's TLS :6000
 * service, as used by Bambu Studio's "Printer Preview") shown alternately with
 * the print-job preview thumbnail inside the progress ring of the printing
 * view.
 *
 * The net task calls cameraService() whenever the printer status is updated;
 * a dedicated task keeps a :6000 session open while a job is running/paused,
 * downloads the latest camera JPEG, decodes it with LovyanGFX into a 200x200
 * RGB565A8 buffer (PSRAM, circular alpha mask, ~75 % opacity) and publishes it
 * through RuntimeState.camRev / camActive.  The latest JPEG is kept in PSRAM
 * so the web UI can mirror the same image via /api/camera.jpg.
 */
void cameraInit();
void cameraService(uint32_t now, bool connected, const PrinterConfig &cfg, const PrinterStatus &st);
/** Returns the LVGL image descriptor of camera buffer 0/1, or nullptr if unavailable. */
const lv_image_dsc_t *cameraDsc(uint8_t idx);
/** Locks the active camera JPEG for streaming; returns false if none is available yet. */
bool cameraLockJpeg(const uint8_t **data, uint32_t *len);
void cameraUnlockJpeg();
