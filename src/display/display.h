#pragma once
#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <lvgl.h>

/**
 * Panda Knomi hardware (ESP32-WROVER, 16 MB flash, 8 MB PSRAM):
 *   GC9A01 240x240 round IPS, SPI2 (HSPI):
 *     MOSI/SDA = GPIO23, SCLK = GPIO18, CS = GPIO5, DC = GPIO19, RST = GPIO4, BL = GPIO2
 *   BOOT button = GPIO0 (active low)
 */
class FaceBuddyLcd : public lgfx::LGFX_Device {
  lgfx::Panel_GC9A01 _panel_instance;
  lgfx::Bus_SPI _bus_instance;
  lgfx::Light_PWM _light_instance;

 public:
  FaceBuddyLcd() {
    {
      auto cfg = _bus_instance.config();
      cfg.spi_host = HSPI_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = 18;
      cfg.pin_mosi = 23;
      cfg.pin_miso = -1;
      cfg.pin_dc = 19;
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }
    {
      auto cfg = _panel_instance.config();
      cfg.pin_cs = 5;
      cfg.pin_rst = 4;
      cfg.pin_busy = -1;
      cfg.panel_width = 240;
      cfg.panel_height = 240;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 0;
      cfg.dummy_read_bits = 0;
      cfg.readable = false;
      cfg.invert = true;
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      _panel_instance.config(cfg);
    }
    {
      auto cfg = _light_instance.config();
      cfg.pin_bl = 2;
      cfg.invert = false;
      cfg.freq = 5000;
      cfg.pwm_channel = 7;
      _light_instance.config(cfg);
      _panel_instance.setLight(&_light_instance);
    }
    setPanel(&_panel_instance);
  }
};

extern FaceBuddyLcd lcd;

/** Initialises the GC9A01 panel and LVGL (display + partial draw buffer). */
bool displayInit();
/** Sets backlight brightness in percent (0..100). */
void displaySetBrightness(uint8_t percent);
/** Rotates the panel (0 or 180 degrees). */
void displaySetRotation(uint16_t degrees);
uint8_t displayGetBrightness();
