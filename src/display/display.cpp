#include "display.h"
#include "logbuf.h"
#include <esp_heap_caps.h>

FaceBuddyLcd lcd;

static uint8_t s_brightness = 0;
static lv_display_t *s_disp = nullptr;
static uint8_t *s_draw_buf = nullptr;
// 40 lines (19.2 KB) keeps the DMA buffer small so mbedTLS has enough internal RAM for TLS handshakes.
static const uint32_t DRAW_BUF_LINES = 40;

static void flushCb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
  uint32_t w = (uint32_t)(area->x2 - area->x1 + 1);
  uint32_t h = (uint32_t)(area->y2 - area->y1 + 1);
  lcd.startWrite();
  lcd.setAddrWindow(area->x1, area->y1, w, h);
  lcd.writePixels(reinterpret_cast<lgfx::rgb565_t *>(px_map), w * h);
  lcd.endWrite();
  lv_display_flush_ready(disp);
}

bool displayInit() {
  lcd.init();
  lcd.setColorDepth(16);
  lcd.setRotation(0);

  lv_init();
  lv_tick_set_cb([]() -> uint32_t { return (uint32_t)millis(); });

  const uint32_t bufBytes = 240 * DRAW_BUF_LINES * 2;
  s_draw_buf = (uint8_t *)heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  if (!s_draw_buf) {
    LOG_E("LVGL draw buffer allocation failed");
    return false;
  }
  s_disp = lv_display_create(240, 240);
  lv_display_set_flush_cb(s_disp, flushCb);
  lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_buffers(s_disp, s_draw_buf, nullptr, bufBytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
  LOG_I("Display GC9A01 initialised (240x240, SPI 40 MHz)");
  return true;
}

void displaySetBrightness(uint8_t percent) {
  if (percent > 100) percent = 100;
  s_brightness = percent;
  lcd.setBrightness((uint8_t)((uint16_t)percent * 255 / 100));
}

uint8_t displayGetBrightness() { return s_brightness; }

void displaySetRotation(uint16_t degrees) {
  lcd.setRotation(degrees == 180 ? 2 : 0);
}
