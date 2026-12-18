/**
 * lv_conf.h - LVGL 9.5 configuration for the Panda Knomi (240x240, ESP32-WROVER)
 */
#if 1

#ifndef LV_CONF_H
#define LV_CONF_H

#if !defined(__ASSEMBLY__)
#include <stdint.h>
#endif

/* ---------- Color format (LVGL 9.6: replaces LV_COLOR_DEPTH) ------------ */
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565

/* ---------- OS (manual tick + timer handler in loop()) ------------------ */
#define LV_USE_OS LV_OS_NONE

/* ---------- Memory / stdlib (large blocks in PSRAM) --------------------- */
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CUSTOM
#if LV_USE_STDLIB_MALLOC == LV_STDLIB_CUSTOM
  #define LV_STDLIB_MALLOC_CUSTOM_INCLUDE <stdlib.h>
  #define LV_STDLIB_MALLOC_CUSTOM_ALLOC   ps_malloc
  #define LV_STDLIB_MALLOC_CUSTOM_FREE    free
  #define LV_STDLIB_MALLOC_CUSTOM_REALLOC ps_realloc
#endif

#define LV_USE_STDLIB_STRING  LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

#define LV_STDINT_INCLUDE       <stdint.h>
#define LV_STDDEF_INCLUDE       <stddef.h>
#define LV_STDBOOL_INCLUDE      <stdbool.h>
#define LV_INTTYPES_INCLUDE     <inttypes.h>
#define LV_LIMITS_INCLUDE       <limits.h>
#define LV_STDARG_INCLUDE       <stdarg.h>

/* ---------- Logging ----------------------------------------------------- */
#define LV_USE_LOG 1
#if LV_USE_LOG
  #define LV_LOG_LEVEL LV_LOG_LEVEL_ERROR
  #define LV_LOG_PRINTF 1
#endif

/* ---------- HAL: refresh period, DPI ------------------------------------ */
#define LV_DEF_REFR_PERIOD 33
#define LV_DPI_DEF 130

/* ---------- Rendering: SW only, partial buffers -------------------------- */
#define LV_USE_DRAW_SW 1
#define LV_DRAW_SW_DRAW_UNIT_CNT 1
#define LV_DRAW_SW_SUPPORT_RGB565       1
#define LV_DRAW_SW_SUPPORT_RGB565A8     1
#define LV_USE_NATIVE_HELIUM_ASM        0

/* ---------- Fonts ------------------------------------------------------- */
/* The generated Poppins fonts (src/fonts) use RLE-compressed glyph bitmaps. */
#define LV_USE_FONT_COMPRESSED 1
#define LV_FONT_MONTSERRAT_10 1
#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_18 1
#define LV_FONT_MONTSERRAT_22 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_44 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

/* ---------- Theme ------------------------------------------------------- */
#define LV_USE_THEME_DEFAULT 1
#if LV_USE_THEME_DEFAULT
  #define LV_THEME_DEFAULT_DARK 1
  #define LV_THEME_DEFAULT_GROW 1
  #define LV_THEME_DEFAULT_TRANSITION_TIME 80
#endif
#define LV_USE_THEME_SIMPLE 0
#define LV_USE_THEME_MONO   0

/* ---------- Widgets (keep the flash footprint small) -------------------- */
#define LV_USE_ANIMIMG     0
#define LV_USE_ARC         1
#define LV_USE_BAR         0
#define LV_USE_BUTTON      0
#define LV_USE_BUTTONMATRIX 0
#define LV_USE_CANVAS      1
#define LV_USE_CHECKBOX    0
#define LV_USE_DROPDOWN    0
#define LV_USE_IMAGE       1
#define LV_USE_KEYBOARD    0
#define LV_USE_LABEL       1
#define LV_USE_LINE        1
#define LV_USE_LIST        0
#define LV_USE_MSGBOX      0
#define LV_USE_ROLLER      0
#define LV_USE_SLIDER      0
#define LV_USE_SPAN        0
#define LV_USE_SPINBOX     0
#define LV_USE_SWITCH      0
#define LV_USE_TABLE       0
#define LV_USE_TABVIEW     0
#define LV_USE_TEXTAREA    0
#define LV_USE_TILEVIEW    0
#define LV_USE_WIN         0
#define LV_USE_ARCLABEL    0
#define LV_USE_CALENDAR    0
#define LV_USE_CALENDAR_HEADER_ARROW 0
#define LV_USE_CALENDAR_HEADER_DROPDOWN 0
#define LV_USE_CHART       0
#define LV_USE_IMAGEBUTTON 0
#define LV_USE_LED         0
#define LV_USE_MENU        0
#define LV_USE_SCALE       0
#define LV_USE_SPINNER     0

/* ---------- GIF decoder (custom GIF reactions) --------------------------- */
#define LV_USE_GIF 1
#define LV_GIF_CACHE_DECODE_DATA 0
#define LV_GIF_MAX_WIDTH 240
#define LV_GIF_MAX_HEIGHT 240

/* ---------- Layouts ----------------------------------------------------- */
#define LV_USE_FLEX 1
#define LV_USE_GRID 0

/* ---------- Misc -------------------------------------------------------- */
#define LV_USE_OBSERVER 0
#define LV_USE_SYSMON   0

/* ---------- Assertions -------------------------------------------------- */
#define LV_USE_ASSERT_NULL          1
#define LV_USE_ASSERT_MALLOC        1
#define LV_USE_ASSERT_STYLE         0
#define LV_USE_ASSERT_MEM_INTEGRITY 0
#define LV_USE_ASSERT_OBJ           0

#define LV_ASSERT_HANDLER_INCLUDE <stdint.h>
#define LV_ASSERT_HANDLER while(1);

#endif
#endif
