#include "ui.h"

#include <LittleFS.h>
#include <esp_heap_caps.h>
#include <lvgl.h>
#include <math.h>
#include <string.h>
#include <time.h>

#include "config.h"
#include "core/screen_model.h"
#include "display.h"
#include "logo_img.h"
#include "logbuf.h"
#include "printer/camera.h"
#include "printer/thumbnail.h"
#include "state.h"
#include "storage/storage.h"
#include "version.h"
#include "web_assets.h"

LV_FONT_DECLARE(poppins_10)
LV_FONT_DECLARE(poppins_12)
LV_FONT_DECLARE(poppins_14)
LV_FONT_DECLARE(poppins_16)
LV_FONT_DECLARE(poppins_18)
LV_FONT_DECLARE(poppins_28)
LV_FONT_DECLARE(poppins_44)

namespace {

constexpr int CX = 120;
constexpr int CY = 120;
constexpr int BOOT_PIN = 0;
constexpr uint32_t FACTORY_RESET_HOLD_MS = 5000;

struct Palette {
  lv_color_t bg0, bg1, accent, accent2, text, muted, track, success, warning, danger;
};

struct StatusRow {
  lv_obj_t *row = nullptr;
  lv_obj_t *dot = nullptr;
  lv_obj_t *label = nullptr;
};

struct ValueRow {
  lv_obj_t *row = nullptr;
  lv_obj_t *num = nullptr;
  lv_obj_t *pct = nullptr;
};

struct TempRow {
  lv_obj_t *row = nullptr;
  lv_obj_t *nLabel = nullptr;
  lv_obj_t *nVal = nullptr;
  lv_obj_t *bLabel = nullptr;
  lv_obj_t *bVal = nullptr;
};

// Screen + views
lv_obj_t *s_scr = nullptr;
lv_obj_t *s_vPrint = nullptr, *s_vPrepare = nullptr, *s_vError = nullptr, *s_vIdle = nullptr;
lv_obj_t *s_vConnect = nullptr, *s_vNoPrinter = nullptr, *s_vOta = nullptr, *s_vBoot = nullptr;
lv_obj_t *s_vSetup = nullptr, *s_vSleep = nullptr, *s_vGif = nullptr;
lv_obj_t *s_currentView = nullptr;

// Print view
lv_obj_t *p_thumb = nullptr;  // job preview image, semi-transparent behind the ring
lv_obj_t *p_glow = nullptr, *p_track = nullptr, *p_arc = nullptr, *p_dots[3] = {nullptr, nullptr, nullptr};
lv_obj_t *p_job = nullptr, *p_plate = nullptr, *p_eta = nullptr, *p_layer = nullptr;
StatusRow p_status;
ValueRow p_value;
TempRow p_temps;

// Prepare view
lv_obj_t *q_glow = nullptr, *q_inner = nullptr;
lv_obj_t *q_arcs[4] = {nullptr, nullptr, nullptr, nullptr};
lv_obj_t *q_dots[8] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
lv_obj_t *q_glyph = nullptr;  // custom-drawn animated reaction glyph (below the text)
lv_obj_t *q_track = nullptr;
lv_obj_t *q_job = nullptr, *q_title = nullptr, *q_subtitle = nullptr;
StatusRow q_status;
TempRow q_temps;

// Error view
lv_obj_t *e_glow = nullptr, *e_track = nullptr, *e_ring = nullptr, *e_bang = nullptr, *e_job = nullptr, *e_title = nullptr, *e_subtitle = nullptr;
StatusRow e_status;

// Idle view
lv_obj_t *i_track = nullptr, *i_arc = nullptr, *i_name = nullptr, *i_clock = nullptr, *i_date = nullptr, *i_title = nullptr, *i_subtitle = nullptr;
StatusRow i_status;
TempRow i_temps;

// Connect view (wifi_connecting + printer_connecting)
lv_obj_t *c_track = nullptr, *c_glow = nullptr, *c_arc = nullptr, *c_err = nullptr, *c_title = nullptr, *c_subtitle = nullptr, *c_footer = nullptr;
StatusRow c_status;

// No printer view
lv_obj_t *n_track = nullptr, *n_arc = nullptr, *n_title = nullptr, *n_subtitle = nullptr, *n_footer = nullptr;
StatusRow n_status;

// OTA view
lv_obj_t *o_track = nullptr, *o_glow = nullptr, *o_arc = nullptr, *o_footer = nullptr;
StatusRow o_status;
ValueRow o_value;

// Boot view
lv_obj_t *b_track = nullptr, *b_glow = nullptr, *b_arc = nullptr, *b_logo = nullptr, *b_title = nullptr, *b_sub = nullptr, *b_footer = nullptr;

// Setup view
lv_obj_t *s_plate = nullptr, *s_qr_canvas = nullptr, *s_setup_sub = nullptr, *s_setup_footer = nullptr;
StatusRow s_setup_status;
uint16_t *s_qr_buf = nullptr;  // 84x84 canvas buffer, allocated in PSRAM (14 KB)

// Sleep view
lv_obj_t *sl_clock = nullptr, *sl_date = nullptr;

// GIF view
lv_obj_t *s_gif = nullptr;
char s_gifKey[48] = "";
char s_gifPath[48] = "";

// Runtime
Palette s_pal{};
char s_themeKey[48] = "";
char s_lastSig[256] = "";
ScreenModel s_model{};
ScreenModel s_lastPublished{};
ScreenModel s_lastRendered{};
bool s_hasModel = false;
bool s_hasRendered = false;
uint32_t s_lastBuildMs = 0;
uint32_t s_bootUntil = 0;
char s_timelineKey[72] = "";
uint32_t s_slotSince = 0;
uint32_t s_lastActivityMs = 0;
bool s_dimmed = false;
uint32_t s_dimLockForced = 0;
uint16_t s_appliedRotation = 0xFFFF;
uint8_t s_appliedBrightness = 0xFF;
bool s_buttonDown = false;
uint32_t s_buttonDownAt = 0;
bool s_resetFired = false;
const char *s_renderedViewState = "";
uint32_t s_thumbRev = 0xFFFFFFFF;
// Background image of the printing view: alternate job preview / live camera.
constexpr uint32_t BG_PHASE_MS = 5000;   // 5 s preview, 5 s live camera
bool s_bgAlternate = false;
uint32_t s_bgPhaseStart = 0;
// Print view header: job name + plate number alternate with a FaceBuddy system
// error notice every 5 s while an error is active.
constexpr uint32_t NOTICE_PHASE_MS = 5000;
bool s_noticeAlt = false;
uint32_t s_noticeStart = 0;
bool s_headerShowNotice = false;

// Reaction animation state
constexpr uint32_t ANIM_TICK_MS = 50;  // 20 fps is plenty for the vector reactions
char s_animKey[48] = "";
uint32_t s_animLastMs = 0;
char s_fxReaction[20] = "";
uint32_t s_fxNow = 0;
char s_prepareReaction[20] = "";

// ---------------------------------------------------------------- helpers

const UiTheme *findTheme(const char *id) {
  for (size_t i = 0; i < UI_THEME_COUNT; i++) {
    if (strcmp(UI_THEMES[i].id, id) == 0) return &UI_THEMES[i];
  }
  return &UI_THEMES[0];
}

Palette paletteFor(const DisplayConfig &d) {
  const UiTheme *t = findTheme(d.theme);
  Palette p{lv_color_hex(t->bg0), lv_color_hex(t->bg1), lv_color_hex(t->accent), lv_color_hex(t->accent2),
            lv_color_hex(t->text), lv_color_hex(t->muted), lv_color_hex(t->track), lv_color_hex(t->success),
            lv_color_hex(t->warning), lv_color_hex(t->danger)};
  uint32_t ov = 0;
  if (d.accentOverride[0] && parseAccentHex(d.accentOverride, ov)) p.accent = lv_color_hex(ov);
  return p;
}

lv_obj_t *makeBase(lv_obj_t *parent, int w, int h) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_outline_width(o, 0, 0);
  lv_obj_set_style_shadow_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_set_style_pad_row(o, 0, 0);
  lv_obj_set_style_pad_column(o, 0, 0);
  lv_obj_set_style_radius(o, 0, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}

lv_obj_t *makeView(lv_obj_t *parent) {
  lv_obj_t *v = makeBase(parent, 240, 240);
  lv_obj_set_pos(v, 0, 0);
  lv_obj_add_flag(v, LV_OBJ_FLAG_HIDDEN);
  return v;
}

lv_obj_t *makeDot(lv_obj_t *parent, int size, lv_color_t color, lv_opa_t opa = LV_OPA_COVER) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, size, size);
  lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(o, color, 0);
  lv_obj_set_style_bg_opa(o, opa, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}

/** Plain ring using the object border (centerline radius = (diameter - borderWidth) / 2 ... outer = diameter / 2). */
lv_obj_t *makeCircle(lv_obj_t *parent, int diameter, int borderW, lv_color_t color, int yOff = 0, lv_opa_t opa = LV_OPA_COVER) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_set_size(o, diameter, diameter);
  lv_obj_align(o, LV_ALIGN_CENTER, 0, yOff);
  lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(o, borderW, 0);
  lv_obj_set_style_border_color(o, color, 0);
  lv_obj_set_style_border_opa(o, opa, 0);
  lv_obj_set_style_outline_width(o, 0, 0);
  lv_obj_set_style_shadow_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}

/** Arc whose CENTERLINE radius is diameter / 2 (same convention as the web
 *  preview).  LVGL 9 treats the arc radius as the OUTER radius and draws the
 *  stroke from (radius - width) to radius, so the widget is enlarged by
 *  `width`: radius = (diameter + width) / 2 -> stroke spans diameter/2 +/- width/2. */
lv_obj_t *makeArc(lv_obj_t *parent, int diameter, int width, lv_color_t color, lv_opa_t opa = LV_OPA_COVER, int yOff = 0) {
  lv_obj_t *a = lv_arc_create(parent);
  lv_obj_set_size(a, diameter + width, diameter + width);
  lv_obj_align(a, LV_ALIGN_CENTER, 0, yOff);
  lv_obj_set_style_bg_opa(a, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(a, 0, LV_PART_MAIN);
  lv_obj_set_style_outline_width(a, 0, 0);
  lv_obj_set_style_pad_all(a, 0, LV_PART_MAIN);
  // Without this the indicator radius is reduced by any theme padding and no
  // longer sits exactly on the track ring.
  lv_obj_set_style_pad_all(a, 0, LV_PART_INDICATOR);
  lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_arc_width(a, width, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(a, color, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
  lv_obj_set_style_arc_opa(a, opa, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(a, LV_OPA_TRANSP, LV_PART_KNOB);
  lv_obj_set_style_border_width(a, 0, LV_PART_KNOB);
  lv_obj_set_style_pad_all(a, 0, LV_PART_KNOB);
  lv_obj_set_style_opa(a, LV_OPA_TRANSP, LV_PART_KNOB);
  lv_obj_remove_style(a, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(a, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(a, LV_OBJ_FLAG_ADV_HITTEST);
  lv_arc_set_bg_angles(a, 0, 360);
  lv_arc_set_angles(a, 0, 0);
  lv_arc_set_range(a, 0, 100);
  lv_arc_set_value(a, 0);
  return a;
}

lv_obj_t *makeLabel(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, int width, lv_text_align_t align = LV_TEXT_ALIGN_CENTER) {
  lv_obj_t *l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_obj_set_style_text_align(l, align, 0);
  lv_obj_set_style_text_letter_space(l, 0, 0);
  lv_obj_set_width(l, width);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
  lv_label_set_text(l, "");
  return l;
}

lv_obj_t *makeAutoLabel(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *text) {
  lv_obj_t *l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_label_set_text(l, text);
  return l;
}

/** Vertically centers a label's line box around centerY (matches canvas textBaseline='middle'). */
void labelCenterAt(lv_obj_t *label, int centerY, int xOff = 0) {
  const lv_font_t *f = lv_obj_get_style_text_font(label, LV_PART_MAIN);
  int lh = f ? f->line_height : 14;
  lv_obj_align(label, LV_ALIGN_TOP_MID, xOff, centerY - lh / 2);
}

StatusRow makeStatusRow(lv_obj_t *parent, int centerY, const Palette &pal, int letterSpace = 1) {
  StatusRow r;
  r.row = makeBase(parent, 224, 18);
  lv_obj_align(r.row, LV_ALIGN_TOP_MID, 0, centerY - 9);
  lv_obj_set_flex_flow(r.row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r.row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(r.row, 6, 0);
  r.dot = makeDot(r.row, 6, pal.accent);
  r.label = lv_label_create(r.row);
  lv_obj_set_style_text_font(r.label, &poppins_10, 0);
  lv_obj_set_style_text_color(r.label, pal.accent, 0);
  lv_obj_set_style_text_letter_space(r.label, letterSpace, 0);
  lv_label_set_text(r.label, "");
  return r;
}

void setStatusRow(StatusRow &r, const char *text, lv_color_t color, lv_opa_t dotOpa = LV_OPA_COVER) {
  lv_label_set_text(r.label, text ? text : "");
  lv_obj_set_style_text_color(r.label, color, 0);
  lv_obj_set_style_bg_color(r.dot, color, 0);
  lv_obj_set_style_bg_opa(r.dot, dotOpa, 0);
}

ValueRow makeValueRow(lv_obj_t *parent, int centerY, const lv_font_t *numFont, const lv_font_t *pctFont, lv_color_t color, int pctDrop) {
  ValueRow v;
  v.row = makeBase(parent, 224, 70);
  lv_obj_align(v.row, LV_ALIGN_TOP_MID, 0, centerY - 35);
  lv_obj_set_flex_flow(v.row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(v.row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(v.row, 1, 0);
  v.num = lv_label_create(v.row);
  lv_obj_set_style_text_font(v.num, numFont, 0);
  lv_obj_set_style_text_color(v.num, color, 0);
  lv_label_set_text(v.num, "0");
  v.pct = lv_label_create(v.row);
  lv_obj_set_style_text_font(v.pct, pctFont, 0);
  lv_obj_set_style_text_color(v.pct, color, 0);
  lv_obj_set_style_text_opa(v.pct, LV_OPA_80, 0);
  lv_obj_set_style_translate_y(v.pct, pctDrop, 0);
  lv_label_set_text(v.pct, "%");
  return v;
}

void setValueRow(ValueRow &v, const char *num, lv_color_t color) {
  lv_label_set_text(v.num, num);
  lv_label_set_text(v.pct, "%");
  lv_obj_set_style_text_color(v.num, color, 0);
  lv_obj_set_style_text_color(v.pct, color, 0);
}

TempRow makeTempRow(lv_obj_t *parent, int centerY, const Palette &pal) {
  TempRow t;
  t.row = makeBase(parent, 224, 20);
  lv_obj_align(t.row, LV_ALIGN_TOP_MID, 0, centerY - 10);
  lv_obj_set_flex_flow(t.row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(t.row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(t.row, 3, 0);
  t.nLabel = makeAutoLabel(t.row, &poppins_10, pal.muted, "Nozzle");
  t.nVal = makeAutoLabel(t.row, &poppins_12, pal.text, "");
  makeBase(t.row, 6, 4);
  t.bLabel = makeAutoLabel(t.row, &poppins_10, pal.muted, "Bed");
  t.bVal = makeAutoLabel(t.row, &poppins_12, pal.text, "");
  return t;
}

void setTempRow(TempRow &t, const char *nozzle, const char *bed, bool show) {
  if (show) {
    lv_obj_remove_flag(t.row, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(t.nVal, nozzle);
    lv_label_set_text(t.bVal, bed);
  } else {
    lv_obj_add_flag(t.row, LV_OBJ_FLAG_HIDDEN);
  }
}

void setLabelVisible(lv_obj_t *label, bool visible) {
  if (visible) lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
}

// ---------------------------------------------------------------- reaction FX helpers

constexpr float FX_TWO_PI = 6.28318530718f;

float fxOpa(float v) {
  if (v < 0.0f) v = 0.0f;
  if (v > 255.0f) v = 255.0f;
  return v;
}

lv_opa_t fxOpa8(float v) { return (lv_opa_t)lroundf(fxOpa(v)); }

int fxRound(float v) { return (int)lroundf(v); }

float fxSmooth(float u) {
  if (u <= 0.0f) return 0.0f;
  if (u >= 1.0f) return 1.0f;
  return u * u * (3.0f - 2.0f * u);
}

/** Draws a line in absolute screen coordinates (used by the custom-drawn reaction glyphs). */
void fxLine(lv_layer_t *layer, float x1, float y1, float x2, float y2, int width, lv_color_t color, float opa,
            bool roundCaps = true) {
  if (opa <= 0.5f || width <= 0) return;
  lv_draw_line_dsc_t d;
  lv_draw_line_dsc_init(&d);
  d.base.layer = layer;
  d.p1.x = (lv_value_precise_t)fxRound(x1);
  d.p1.y = (lv_value_precise_t)fxRound(y1);
  d.p2.x = (lv_value_precise_t)fxRound(x2);
  d.p2.y = (lv_value_precise_t)fxRound(y2);
  d.width = width;
  d.color = color;
  d.opa = fxOpa8(opa);
  d.round_start = roundCaps ? 1 : 0;
  d.round_end = roundCaps ? 1 : 0;
  lv_draw_line(layer, &d);
}

/** Draws an arc around `r` (centerline) from startDeg for spanDeg degrees clockwise. */
void fxArc(lv_layer_t *layer, float cx, float cy, float r, float startDeg, float spanDeg, int width, lv_color_t color,
           float opa, bool roundCaps = true) {
  if (opa <= 0.5f || width <= 0 || spanDeg <= 0.1f) return;
  if (spanDeg > 360.0f) spanDeg = 360.0f;
  lv_draw_arc_dsc_t d;
  lv_draw_arc_dsc_init(&d);
  d.base.layer = layer;
  d.center.x = (lv_value_precise_t)fxRound(cx);
  d.center.y = (lv_value_precise_t)fxRound(cy);
  d.radius = (uint16_t)fxRound(r + width * 0.5f);
  d.width = width;
  d.start_angle = (lv_value_precise_t)fxRound(startDeg);
  d.end_angle = (lv_value_precise_t)fxRound(startDeg + spanDeg);
  d.color = color;
  d.opa = fxOpa8(opa);
  d.rounded = roundCaps ? 1 : 0;
  lv_draw_arc(layer, &d);
}

void fxDot(lv_layer_t *layer, float cx, float cy, float r, lv_color_t color, float opa) {
  if (opa <= 0.5f || r <= 0.0f) return;
  lv_draw_rect_dsc_t d;
  lv_draw_rect_dsc_init(&d);
  d.base.layer = layer;
  d.radius = LV_RADIUS_CIRCLE;
  d.bg_color = color;
  d.bg_opa = fxOpa8(opa);
  d.border_width = 0;
  d.outline_width = 0;
  d.shadow_width = 0;
  lv_area_t area;
  area.x1 = fxRound(cx - r);
  area.y1 = fxRound(cy - r);
  area.x2 = fxRound(cx + r);
  area.y2 = fxRound(cy + r);
  lv_draw_rect(layer, &d, &area);
}

void fxTri(lv_layer_t *layer, float x1, float y1, float x2, float y2, float x3, float y3, lv_color_t color, float opa) {
  if (opa <= 0.5f) return;
  lv_draw_triangle_dsc_t d;
  lv_draw_triangle_dsc_init(&d);
  d.base.layer = layer;
  d.p[0].x = (lv_value_precise_t)fxRound(x1);
  d.p[0].y = (lv_value_precise_t)fxRound(y1);
  d.p[1].x = (lv_value_precise_t)fxRound(x2);
  d.p[1].y = (lv_value_precise_t)fxRound(y2);
  d.p[2].x = (lv_value_precise_t)fxRound(x3);
  d.p[2].y = (lv_value_precise_t)fxRound(y3);
  d.color = color;
  d.opa = fxOpa8(opa);
  lv_draw_triangle(layer, &d);
}

/** Rising wavy heat line: a sine curve moving upward as time advances. */
void fxWave(lv_layer_t *layer, float x0, float yTop, float yBottom, float amp, float wavelength, float timePhase,
            int width, lv_color_t color, float opaBottom, float opaTop) {
  const float k = FX_TWO_PI / wavelength;
  const float span = yBottom - yTop;
  float xPrev = x0 + amp * sinf(k * yBottom + timePhase);
  float yPrev = yBottom;
  for (float y = yBottom - 2.0f; y >= yTop - 0.01f; y -= 2.0f) {
    float x = x0 + amp * sinf(k * y + timePhase);
    float u = span > 0.0f ? (yBottom - y) / span : 0.0f;
    fxLine(layer, xPrev, yPrev, x, y, width, color, opaBottom + (opaTop - opaBottom) * u, true);
    xPrev = x;
    yPrev = y;
  }
}

/** Draws the reaction-specific animated glyph in the free strip below the prepare text. */
void drawReactionGlyph(lv_layer_t *layer, const char *reaction, uint32_t now, const Palette &pal) {
  if (!layer || !reaction || !reaction[0]) return;
  const float s = (float)now / 1000.0f;

  if (strcmp(reaction, "prepare") == 0) {
    const float xs[3] = {106.0f, 120.0f, 134.0f};
    for (int i = 0; i < 3; i++) {
      float ph = 0.5f + 0.5f * sinf(FX_TWO_PI * (s * 1.4f - i * 0.18f));
      fxDot(layer, xs[i], 158.0f, 3.0f, pal.accent, 55.0f + 200.0f * ph);
    }
    return;
  }

  if (strcmp(reaction, "heating_nozzle") == 0) {
    // Thermometer with a gently rising mercury column and rising heat waves.
    fxLine(layer, 101.0f, 151.0f, 101.0f, 162.0f, 7, pal.muted, 70.0f);
    fxDot(layer, 101.0f, 162.5f, 5.8f, pal.muted, 70.0f);
    float fill = 0.35f + 0.45f * (0.5f + 0.5f * sinf(FX_TWO_PI * (s / 2.0f - 0.25f)));
    float topY = 161.5f - 11.0f * fill;
    fxLine(layer, 101.0f, topY, 101.0f, 162.0f, 3.4f, pal.warning, 255.0f);
    fxDot(layer, 101.0f, 162.5f, 3.6f, pal.warning, 255.0f);
    fxDot(layer, 101.0f, topY, 2.0f, pal.warning, 255.0f);
    for (int i = 0; i < 3; i++) {
      fxWave(layer, 121.0f + i * 10.0f, 149.0f, 165.0f, 2.0f, 11.0f, s * 5.0f + i * 0.9f, 2, pal.warning, 215.0f,
             70.0f);
    }
    return;
  }

  if (strcmp(reaction, "heating_bed") == 0) {
    // Heated bed plate with rising heat waves.
    fxLine(layer, 92.0f, 164.0f, 148.0f, 164.0f, 3, pal.warning, 255.0f);
    fxLine(layer, 100.0f, 164.0f, 100.0f, 168.0f, 2, pal.warning, 140.0f);
    fxLine(layer, 140.0f, 164.0f, 140.0f, 168.0f, 2, pal.warning, 140.0f);
    for (int i = 0; i < 3; i++) {
      fxWave(layer, 106.0f + i * 14.0f, 148.0f, 161.0f, 2.0f, 11.0f, s * 4.5f + i * 0.8f, 2, pal.warning, 215.0f,
             65.0f);
    }
    return;
  }

  if (strcmp(reaction, "homing") == 0) {
    // Crosshair with X/Y position dots converging on the origin.
    fxLine(layer, 94.0f, 158.0f, 146.0f, 158.0f, 2, pal.muted, 75.0f);
    fxLine(layer, 120.0f, 147.0f, 120.0f, 169.0f, 2, pal.muted, 75.0f);
    fxDot(layer, 94.0f, 158.0f, 1.5f, pal.muted, 120.0f);
    fxDot(layer, 146.0f, 158.0f, 1.5f, pal.muted, 120.0f);
    fxDot(layer, 120.0f, 147.0f, 1.5f, pal.muted, 120.0f);
    fxDot(layer, 120.0f, 169.0f, 1.5f, pal.muted, 120.0f);
    float pulse = 0.5f + 0.5f * sinf(FX_TWO_PI * s / 0.8f);
    fxArc(layer, 120.0f, 158.0f, 6.0f, 0.0f, 360.0f, 2, pal.accent2, 80.0f + 110.0f * pulse);
    float u = fmodf(s / 1.8f, 1.0f);
    bool dwell = u > 0.72f;
    float k = dwell ? 1.0f : fxSmooth(u / 0.72f);
    fxDot(layer, 102.0f + 18.0f * k, 158.0f, 3.0f, pal.accent, 255.0f);
    fxDot(layer, 120.0f, 168.0f - 10.0f * k, 3.0f, pal.accent2, 255.0f);
    return;
  }

  if (strcmp(reaction, "bed_leveling") == 0) {
    // 3x3 probe mesh with a scanning highlight wave.
    const float xs[3] = {106.0f, 120.0f, 134.0f};
    const float ys[3] = {151.5f, 158.0f, 164.5f};
    float phase = fmodf(s / 1.8f, 1.0f);
    int k = 0;
    for (int r = 0; r < 3; r++) {
      for (int c = 0; c < 3; c++, k++) {
        float w = 0.5f + 0.5f * cosf(FX_TWO_PI * (phase - (float)k / 9.0f));
        float hi = w * w * w;
        fxDot(layer, xs[c], ys[r], 2.0f + 1.0f * hi, hi > 0.55f ? pal.accent2 : pal.accent, 45.0f + 210.0f * hi);
      }
    }
    return;
  }

  if (strcmp(reaction, "nozzle_cleaning") == 0) {
    // Wiper sliding back and forth along a rail with tiny droplets trailing.
    fxLine(layer, 93.0f, 165.0f, 147.0f, 165.0f, 2, pal.muted, 80.0f);
    float ph = FX_TWO_PI * s / 1.7f;
    float x = 120.0f + 22.0f * sinf(ph);
    float dir = cosf(ph);
    fxLine(layer, x, 149.0f, x, 165.0f, 4, pal.accent, 255.0f);
    fxDot(layer, x, 165.0f, 2.2f, pal.accent, 255.0f);
    fxDot(layer, x - dir * 6.0f, 154.0f, 1.4f, pal.accent2, 140.0f);
    fxDot(layer, x - dir * 11.0f, 159.0f, 1.1f, pal.accent2, 80.0f);
    return;
  }

  if (strcmp(reaction, "calibrating") == 0) {
    // Gauge with a sweeping needle.
    const float cx = 120.0f, cy = 161.0f;
    fxArc(layer, cx, cy, 13.0f, 180.0f, 180.0f, 2, pal.muted, 85.0f);
    float needle = 270.0f + 65.0f * sinf(FX_TWO_PI * s / 1.4f);
    fxArc(layer, cx, cy, 13.0f, 180.0f, needle - 180.0f, 3, pal.accent, 230.0f);
    float rad = needle * (PI / 180.0f);
    fxLine(layer, cx, cy, cx + cosf(rad) * 11.0f, cy + sinf(rad) * 11.0f, 2, pal.accent, 255.0f);
    fxDot(layer, cx, cy, 2.8f, pal.accent2, 255.0f);
    return;
  }

  if (strcmp(reaction, "filament_change") == 0) {
    // Two opposing swap arrows rotating slowly around each other.
    const float cx = 120.0f, cy = 158.0f, r = 8.6f;
    float base = s * 70.0f;
    for (int i = 0; i < 2; i++) {
      float start = base + i * 180.0f;
      float end = start + 100.0f;
      lv_color_t col = i == 0 ? pal.accent : pal.accent2;
      fxArc(layer, cx, cy, r, start, 100.0f, 2, col, 240.0f);
      float aEnd = end * (PI / 180.0f);
      float aTip = (end + 26.0f) * (PI / 180.0f);
      fxTri(layer, cx + cosf(aTip) * r, cy + sinf(aTip) * r, cx + cosf(aEnd) * (r - 3.0f),
            cy + sinf(aEnd) * (r - 3.0f), cx + cosf(aEnd) * (r + 3.0f), cy + sinf(aEnd) * (r + 3.0f), col, 250.0f);
    }
    return;
  }

  if (strcmp(reaction, "filament_load") == 0 || strcmp(reaction, "filament_unload") == 0) {
    // Filament dashes travelling down into (load) or up out of (unload) the extruder.
    bool load = strcmp(reaction, "filament_load") == 0;
    lv_color_t col = load ? pal.accent : pal.accent2;
    fxLine(layer, 120.0f, 151.0f, 120.0f, 165.0f, 1, pal.muted, 55.0f);
    float phase = fmodf(s * 20.0f, 21.0f);
    for (int k = 0; k < 3; k++) {
      if (load) {
        float y0 = 147.0f + fmodf(phase + k * 7.0f, 21.0f);
        if (y0 <= 160.0f) fxLine(layer, 120.0f, y0, 120.0f, y0 + 4.0f, 4, col, 250.0f);
      } else {
        float y0 = 152.0f + fmodf(-phase + k * 7.0f + 42.0f, 21.0f);
        if (y0 >= 152.0f && y0 <= 165.0f) fxLine(layer, 120.0f, y0, 120.0f, y0 + 4.0f, 4, col, 250.0f);
      }
    }
    if (load) {
      fxTri(layer, 120.0f, 168.5f, 115.0f, 163.0f, 125.0f, 163.0f, col, 255.0f);
    } else {
      fxTri(layer, 120.0f, 147.5f, 115.0f, 153.0f, 125.0f, 153.0f, col, 255.0f);
    }
    return;
  }

  if (strcmp(reaction, "cooling_chamber") == 0) {
    // Three-blade fan spinning in the glyph strip.
    const float cx = 120.0f, cy = 158.0f;
    float base = s * 240.0f;
    for (int i = 0; i < 3; i++) {
      float rad = (base + i * 120.0f) * (PI / 180.0f);
      fxLine(layer, cx + cosf(rad) * 3.0f, cy + sinf(rad) * 3.0f, cx + cosf(rad) * 10.0f, cy + sinf(rad) * 10.0f,
             3, pal.accent2, 235.0f);
    }
    fxDot(layer, cx, cy, 2.6f, pal.accent, 255.0f);
    return;
  }
}

void glyphDrawCb(lv_event_t *e) {
  lv_layer_t *layer = lv_event_get_layer(e);
  drawReactionGlyph(layer, s_fxReaction, s_fxNow, s_pal);
}

// ---------------------------------------------------------------- prepare reaction FX

void showFx(lv_obj_t *o) {
  if (o) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
}

void hideFx(lv_obj_t *o) {
  if (o) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

void styleFxArc(lv_obj_t *a, lv_color_t color, lv_opa_t opa) {
  if (!a) return;
  lv_obj_set_style_arc_color(a, color, LV_PART_INDICATOR);
  lv_obj_set_style_arc_opa(a, opa, LV_PART_INDICATOR);
}

void setArcDeg(lv_obj_t *a, float startDeg, float spanDeg) {
  if (!a) return;
  if (spanDeg <= 0.5f) {
    lv_arc_set_angles(a, 0, 0);
    return;
  }
  if (spanDeg >= 359.5f) {
    lv_arc_set_angles(a, 0, 360);
    return;
  }
  int32_t spanI = (int32_t)lroundf(spanDeg);
  if (spanI < 1) spanI = 1;
  if (spanI > 359) spanI = 359;
  float s = fmodf(startDeg, 360.0f);
  if (s < 0.0f) s += 360.0f;
  int32_t startI = (int32_t)floorf(s);
  if (startI >= 360) startI -= 360;
  lv_arc_set_angles(a, startI, startI + spanI);
}

void styleFxDot(lv_obj_t *dot, lv_color_t color, lv_opa_t opa) {
  if (!dot) return;
  lv_obj_set_style_bg_color(dot, color, 0);
  lv_obj_set_style_bg_opa(dot, opa, 0);
}

void setupPrepareReaction(const char *reaction) {
  hideFx(q_glow);
  hideFx(q_inner);
  for (int i = 0; i < 4; i++) hideFx(q_arcs[i]);
  for (int i = 0; i < 8; i++) hideFx(q_dots[i]);
  lv_arc_set_angles(q_glow, 0, 0);
  lv_arc_set_angles(q_inner, 0, 0);
  for (int i = 0; i < 4; i++) lv_arc_set_angles(q_arcs[i], 0, 0);

  const Palette &pal = s_pal;
  if (strcmp(reaction, "heating_nozzle") == 0) {
    styleFxArc(q_arcs[0], pal.warning, 235);
    styleFxArc(q_arcs[1], pal.warning, 180);
    styleFxArc(q_arcs[2], pal.warning, 125);
    showFx(q_arcs[0]);
    showFx(q_arcs[1]);
    showFx(q_arcs[2]);
    styleFxArc(q_glow, pal.warning, 18);
    lv_arc_set_angles(q_glow, 0, 360);
    showFx(q_glow);
  } else if (strcmp(reaction, "heating_bed") == 0) {
    styleFxArc(q_arcs[0], pal.warning, 235);
    showFx(q_arcs[0]);
    styleFxArc(q_inner, pal.warning, 165);
    showFx(q_inner);
    styleFxArc(q_glow, pal.warning, 20);
    showFx(q_glow);
  } else if (strcmp(reaction, "homing") == 0) {
    styleFxArc(q_arcs[0], pal.accent, 255);
    styleFxArc(q_arcs[1], pal.accent2, 105);
    showFx(q_arcs[0]);
    showFx(q_arcs[1]);
  } else if (strcmp(reaction, "bed_leveling") == 0) {
    for (int j = 0; j < 8; j++) {
      float a = (-90.0f + j * 45.0f) * (PI / 180.0f);
      int x = fxRound(CX + cosf(a) * 98.0f - 4.0f);
      int y = fxRound(CY + sinf(a) * 98.0f - 4.0f);
      lv_obj_set_pos(q_dots[j], x, y);
      styleFxDot(q_dots[j], pal.accent, 110);
      showFx(q_dots[j]);
    }
  } else if (strcmp(reaction, "nozzle_cleaning") == 0) {
    styleFxArc(q_arcs[0], pal.accent2, 85);
    styleFxArc(q_arcs[1], pal.accent, 255);
    showFx(q_arcs[0]);
    showFx(q_arcs[1]);
    styleFxArc(q_glow, pal.accent, 22);
    showFx(q_glow);
  } else if (strcmp(reaction, "calibrating") == 0) {
    styleFxArc(q_arcs[0], pal.accent, 240);
    styleFxArc(q_arcs[1], pal.accent2, 205);
    styleFxArc(q_inner, pal.accent2, 130);
    showFx(q_arcs[0]);
    showFx(q_arcs[1]);
    showFx(q_inner);
  } else if (strcmp(reaction, "filament_change") == 0) {
    styleFxArc(q_arcs[0], pal.accent, 245);
    styleFxArc(q_arcs[1], pal.accent2, 225);
    showFx(q_arcs[0]);
    showFx(q_arcs[1]);
  } else if (strcmp(reaction, "filament_load") == 0 || strcmp(reaction, "filament_unload") == 0) {
    lv_color_t c = strcmp(reaction, "filament_load") == 0 ? pal.accent : pal.accent2;
    styleFxArc(q_arcs[0], c, 245);
    styleFxArc(q_arcs[1], c, 245);
    styleFxArc(q_arcs[2], c, 85);
    styleFxArc(q_arcs[3], c, 85);
    for (int i = 0; i < 4; i++) showFx(q_arcs[i]);
  } else if (strcmp(reaction, "cooling_chamber") == 0) {
    for (int i = 0; i < 4; i++) {
      styleFxArc(q_arcs[i], pal.accent2, 215);
      showFx(q_arcs[i]);
    }
    styleFxArc(q_glow, pal.accent2, 14);
    lv_arc_set_angles(q_glow, 0, 360);
    showFx(q_glow);
    styleFxArc(q_inner, pal.accent2, 120);
    showFx(q_inner);
  } else {
    // Generic "prepare" spinner.
    styleFxArc(q_arcs[0], pal.accent, 255);
    showFx(q_arcs[0]);
    styleFxArc(q_glow, pal.accent, 24);
    showFx(q_glow);
  }
}

void updatePrepareReaction(const char *reaction, uint32_t now) {
  const float s = (float)now / 1000.0f;
  const Palette &pal = s_pal;

  if (strcmp(reaction, "heating_nozzle") == 0) {
    float base = s * 60.0f;
    for (int i = 0; i < 3; i++) {
      float center = base + i * 120.0f;
      float span = 44.0f + 10.0f * sinf(FX_TWO_PI * (s / 1.2f - i * 0.12f));
      setArcDeg(q_arcs[i], center - span * 0.5f, span);
    }
  } else if (strcmp(reaction, "heating_bed") == 0) {
    float theta = 55.0f + 25.0f * sinf(FX_TWO_PI * s / 2.0f);
    setArcDeg(q_arcs[0], 90.0f - theta, theta * 2.0f);
    setArcDeg(q_glow, 90.0f - theta, theta * 2.0f);
    float theta2 = theta * 0.62f;
    setArcDeg(q_inner, 90.0f - theta2, theta2 * 2.0f);
  } else if (strcmp(reaction, "homing") == 0) {
    float headEnd = s * (360.0f / 1.2f);
    setArcDeg(q_arcs[0], headEnd - 38.0f, 38.0f);
    setArcDeg(q_arcs[1], headEnd - 84.0f, 46.0f);
  } else if (strcmp(reaction, "bed_leveling") == 0) {
    float phase = fmodf(s / 1.9f, 1.0f);
    for (int j = 0; j < 8; j++) {
      float w = 0.5f + 0.5f * cosf(FX_TWO_PI * (phase - (float)j / 8.0f));
      float hi = w * w * w;
      lv_opa_t opa = fxOpa8(55.0f + 200.0f * hi);
      lv_obj_set_style_bg_color(q_dots[j], hi > 0.55f ? pal.accent2 : pal.accent, 0);
      lv_obj_set_style_bg_opa(q_dots[j], opa, 0);
    }
  } else if (strcmp(reaction, "nozzle_cleaning") == 0) {
    float center = 270.0f + 75.0f * sinf(FX_TWO_PI * s / 1.7f);
    setArcDeg(q_arcs[1], center - 28.0f, 56.0f);
    setArcDeg(q_glow, center - 28.0f, 56.0f);
    setArcDeg(q_arcs[0], center - 48.0f, 96.0f);
  } else if (strcmp(reaction, "calibrating") == 0) {
    setArcDeg(q_arcs[0], s * 150.0f, 74.0f);
    setArcDeg(q_arcs[1], -s * 225.0f - 19.0f, 38.0f);
    setArcDeg(q_inner, -s * 112.5f, 90.0f);
  } else if (strcmp(reaction, "filament_change") == 0) {
    float base = s * 90.0f;
    float sw = 0.5f + 0.5f * sinf(FX_TWO_PI * s / 1.8f);
    float spanA = 45.0f + 35.0f * sw;
    float spanB = 45.0f + 35.0f * (1.0f - sw);
    setArcDeg(q_arcs[0], base, spanA);
    setArcDeg(q_arcs[1], base + 180.0f, spanB);
  } else if (strcmp(reaction, "filament_load") == 0 || strcmp(reaction, "filament_unload") == 0) {
    bool load = strcmp(reaction, "filament_load") == 0;
    float b = (load ? 1.0f : -1.0f) * s * 160.0f;
    setArcDeg(q_arcs[0], b, 28.0f);
    setArcDeg(q_arcs[1], b + 180.0f, 28.0f);
    float trailStart = load ? (b - 16.0f) : (b + 28.0f);
    setArcDeg(q_arcs[2], trailStart, 16.0f);
    setArcDeg(q_arcs[3], trailStart + 180.0f, 16.0f);
  } else if (strcmp(reaction, "cooling_chamber") == 0) {
    float base = s * 112.5f;
    for (int i = 0; i < 4; i++) {
      float center = base + i * 90.0f;
      setArcDeg(q_arcs[i], center - 27.0f, 54.0f);
    }
    setArcDeg(q_inner, -s * 90.0f, 100.0f);
  } else {
    float start = s * (360.0f / 1.4f);
    setArcDeg(q_arcs[0], start, 64.0f);
    setArcDeg(q_glow, start, 64.0f);
  }

  strlcpy(s_fxReaction, reaction, sizeof(s_fxReaction));
  s_fxNow = now;
  if (q_glyph) lv_obj_invalidate(q_glyph);
}

// ---------------------------------------------------------------- build views

void buildPrintView(const Palette &pal) {
  s_vPrint = makeView(s_scr);
  // Print-job preview thumbnail: sits behind the progress ring.  The circular
  // mask and the ~75 % opacity come from the RGB565A8 image's alpha plane, so
  // nothing is drawn outside the ring and the object itself is fully opaque.
  p_thumb = lv_image_create(s_vPrint);
  lv_obj_set_size(p_thumb, 200, 200);
  lv_obj_center(p_thumb);
  lv_obj_set_style_opa(p_thumb, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_opa(p_thumb, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(p_thumb, 0, 0);
  lv_obj_remove_flag(p_thumb, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(p_thumb, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(p_thumb, LV_OBJ_FLAG_HIDDEN);
  p_glow = makeArc(s_vPrint, 196, 24, pal.accent, 28);
  lv_arc_set_rotation(p_glow, 270);
  p_track = makeCircle(s_vPrint, 206, 10, pal.track);
  p_arc = makeArc(s_vPrint, 196, 10, pal.accent);
  lv_arc_set_rotation(p_arc, 270);
  for (int i = 0; i < 3; i++) {
    p_dots[i] = makeDot(s_vPrint, i == 0 ? 6 : i == 1 ? 4 : 3, pal.accent2, i == 0 ? LV_OPA_COVER : i == 1 ? 140 : 70);
  }
  p_job = makeLabel(s_vPrint, &poppins_10, pal.muted, 156);
  labelCenterAt(p_job, 56);
  p_plate = makeLabel(s_vPrint, &poppins_10, pal.accent, 140);
  labelCenterAt(p_plate, 70);
  p_status = makeStatusRow(s_vPrint, 84, pal);
  p_value = makeValueRow(s_vPrint, 116, &poppins_44, &poppins_18, pal.text, 8);
  p_eta = makeLabel(s_vPrint, &poppins_14, pal.text, 190);
  labelCenterAt(p_eta, 148);
  p_layer = makeLabel(s_vPrint, &poppins_10, pal.muted, 176);
  labelCenterAt(p_layer, 164);
  // Close to the ring's bottom the inner chord is narrower - keep the row compact
  // and slightly higher (y=181) so it never touches the progress ring.
  p_temps = makeTempRow(s_vPrint, 181, pal);
}

void buildPrepareView(const Palette &pal) {
  s_vPrepare = makeView(s_scr);
  q_glow = makeArc(s_vPrepare, 196, 24, pal.accent, 28);
  q_track = makeCircle(s_vPrepare, 206, 10, pal.track);
  q_inner = makeArc(s_vPrepare, 168, 3, pal.accent2);
  for (int i = 0; i < 4; i++) {
    q_arcs[i] = makeArc(s_vPrepare, 196, 10, pal.accent);
    lv_obj_add_flag(q_arcs[i], LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_add_flag(q_inner, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(q_glow, LV_OBJ_FLAG_HIDDEN);
  for (int i = 0; i < 8; i++) {
    q_dots[i] = makeDot(s_vPrepare, 8, pal.accent);
    lv_obj_add_flag(q_dots[i], LV_OBJ_FLAG_HIDDEN);
  }
  q_glyph = makeBase(s_vPrepare, 160, 24);
  lv_obj_set_pos(q_glyph, 40, 146);
  lv_obj_add_event_cb(q_glyph, glyphDrawCb, LV_EVENT_DRAW_MAIN, nullptr);
  q_job = makeLabel(s_vPrepare, &poppins_10, pal.muted, 168);
  labelCenterAt(q_job, 63);
  q_status = makeStatusRow(s_vPrepare, 84, pal);
  q_title = makeLabel(s_vPrepare, &poppins_18, pal.text, 178);
  labelCenterAt(q_title, 115);
  q_subtitle = makeLabel(s_vPrepare, &poppins_10, pal.muted, 178);
  labelCenterAt(q_subtitle, 136);
  q_temps = makeTempRow(s_vPrepare, 181, pal);
}

void buildErrorView(const Palette &pal) {
  s_vError = makeView(s_scr);
  e_glow = makeArc(s_vError, 196, 24, pal.danger, 18);
  e_track = makeCircle(s_vError, 206, 10, pal.track);
  e_ring = makeArc(s_vError, 196, 5, pal.danger, 200);
  lv_arc_set_angles(e_glow, 0, 360);
  lv_arc_set_angles(e_ring, 0, 360);
  e_job = makeLabel(s_vError, &poppins_10, pal.muted, 168);
  labelCenterAt(e_job, 63);
  e_status = makeStatusRow(s_vError, 84, pal);
  // Full error message layout: heading + wrapped message text (up to 3 lines),
  // e.g. German HMS error descriptions.  No big "!" so the text has room.
  e_title = makeLabel(s_vError, &poppins_16, pal.text, 182);
  labelCenterAt(e_title, 110);
  e_subtitle = makeLabel(s_vError, &poppins_10, pal.muted, 150);
  lv_label_set_long_mode(e_subtitle, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_style_text_align(e_subtitle, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_size(e_subtitle, 150, 44);
  lv_obj_align(e_subtitle, LV_ALIGN_TOP_MID, 0, 126);
}

void buildIdleView(const Palette &pal) {
  s_vIdle = makeView(s_scr);
  i_track = makeCircle(s_vIdle, 210, 2, pal.track);
  i_arc = makeArc(s_vIdle, 208, 3, pal.accent, LV_OPA_COVER);
  lv_arc_set_angles(i_arc, 238, 302);
  i_name = makeLabel(s_vIdle, &poppins_10, pal.muted, 180);
  lv_obj_set_style_text_letter_space(i_name, 1, 0);
  labelCenterAt(i_name, 56);
  i_clock = makeLabel(s_vIdle, &poppins_44, pal.text, 208);
  labelCenterAt(i_clock, 103);
  i_date = makeLabel(s_vIdle, &poppins_12, pal.muted, 180);
  labelCenterAt(i_date, 140);
  i_title = makeLabel(s_vIdle, &poppins_28, pal.text, 200);
  labelCenterAt(i_title, 102);
  lv_label_set_text(i_title, "Ready");
  i_subtitle = makeLabel(s_vIdle, &poppins_12, pal.muted, 200);
  labelCenterAt(i_subtitle, 136);
  lv_label_set_text(i_subtitle, "Waiting for a print");
  i_status = makeStatusRow(s_vIdle, 165, pal);
  i_temps = makeTempRow(s_vIdle, 187, pal);
}

void buildConnectView(const Palette &pal) {
  s_vConnect = makeView(s_scr);
  const int yOff = -4;
  c_track = makeCircle(s_vConnect, 135, 7, pal.track, yOff);
  c_glow = makeArc(s_vConnect, 128, 22, pal.accent, 26, yOff);
  c_arc = makeArc(s_vConnect, 128, 7, pal.accent, LV_OPA_COVER, yOff);
  lv_arc_set_angles(c_arc, 0, 92);
  c_err = makeArc(s_vConnect, 128, 7, pal.danger, 200, yOff);
  lv_arc_set_angles(c_err, 232, 308);
  lv_obj_add_flag(c_err, LV_OBJ_FLAG_HIDDEN);
  c_status = makeStatusRow(s_vConnect, 38, pal);
  c_title = makeLabel(s_vConnect, &poppins_16, pal.text, 118);
  labelCenterAt(c_title, 110);
  c_subtitle = makeLabel(s_vConnect, &poppins_10, pal.muted, 118);
  labelCenterAt(c_subtitle, 130);
  c_footer = makeLabel(s_vConnect, &poppins_10, pal.muted, 168);
  labelCenterAt(c_footer, 198);
}

void buildNoPrinterView(const Palette &pal) {
  s_vNoPrinter = makeView(s_scr);
  n_track = makeCircle(s_vNoPrinter, 142, 2, pal.track, -6);
  n_arc = makeArc(s_vNoPrinter, 140, 3, pal.accent, LV_OPA_COVER, -6);
  lv_arc_set_angles(n_arc, 238, 302);
  n_status = makeStatusRow(s_vNoPrinter, 38, pal);
  n_title = makeLabel(s_vNoPrinter, &poppins_18, pal.text, 160);
  labelCenterAt(n_title, 108);
  n_subtitle = makeLabel(s_vNoPrinter, &poppins_10, pal.muted, 176);
  labelCenterAt(n_subtitle, 128);
  n_footer = makeLabel(s_vNoPrinter, &poppins_14, pal.accent, 168);
  labelCenterAt(n_footer, 189);
}

void buildOtaView(const Palette &pal) {
  s_vOta = makeView(s_scr);
  o_track = makeCircle(s_vOta, 136, 8, pal.track);
  o_glow = makeArc(s_vOta, 128, 22, pal.accent, 26);
  o_arc = makeArc(s_vOta, 128, 8, pal.accent);
  lv_arc_set_rotation(o_arc, 270);
  o_status = makeStatusRow(s_vOta, 38, pal);
  o_value = makeValueRow(s_vOta, 116, &poppins_28, &poppins_12, pal.text, 5);
  o_footer = makeLabel(s_vOta, &poppins_10, pal.warning, 168);
  labelCenterAt(o_footer, 198);
}

void buildBootView(const Palette &pal) {
  s_vBoot = makeView(s_scr);
  const int yOff = -24;
  b_track = makeCircle(s_vBoot, 90, 4, pal.track, yOff);
  b_glow = makeArc(s_vBoot, 88, 16, pal.accent, 24, yOff);
  b_arc = makeArc(s_vBoot, 88, 4, pal.accent, LV_OPA_COVER, yOff);
  lv_arc_set_angles(b_arc, 0, 92);
  b_logo = lv_image_create(s_vBoot);
  lv_image_set_src(b_logo, &knomi_logo_img);
  lv_obj_align(b_logo, LV_ALIGN_CENTER, 0, yOff);
  b_title = makeLabel(s_vBoot, &poppins_16, pal.text, 200);
  labelCenterAt(b_title, 158);
  b_sub = makeLabel(s_vBoot, &poppins_10, pal.accent, 200);
  lv_obj_set_style_text_letter_space(b_sub, 2, 0);
  labelCenterAt(b_sub, 175);
  b_footer = makeLabel(s_vBoot, &poppins_10, pal.muted, 180);
  labelCenterAt(b_footer, 199);
}

void buildSetupView(const Palette &pal) {
  s_vSetup = makeView(s_scr);
  s_setup_status = makeStatusRow(s_vSetup, 36, pal);
  s_plate = makeBase(s_vSetup, 108, 108);
  lv_obj_set_pos(s_plate, 66, 56);
  lv_obj_set_style_radius(s_plate, 14, 0);
  lv_obj_set_style_bg_color(s_plate, lv_color_hex(0xF5F8F7), 0);
  lv_obj_set_style_bg_opa(s_plate, LV_OPA_COVER, 0);
  if (!s_qr_buf) {
    s_qr_buf = (uint16_t *)heap_caps_malloc(84 * 84 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_qr_buf) s_qr_buf = (uint16_t *)malloc(84 * 84 * sizeof(uint16_t));
  }
  s_qr_canvas = lv_canvas_create(s_vSetup);
  if (s_qr_buf) lv_canvas_set_buffer(s_qr_canvas, s_qr_buf, 84, 84, LV_COLOR_FORMAT_RGB565);
  lv_obj_set_pos(s_qr_canvas, 78, 68);
  lv_obj_set_style_border_width(s_qr_canvas, 0, 0);
  lv_obj_set_style_pad_all(s_qr_canvas, 0, 0);
  lv_obj_set_style_bg_opa(s_qr_canvas, LV_OPA_TRANSP, 0);
  s_setup_sub = makeLabel(s_vSetup, &poppins_10, pal.muted, 180);
  labelCenterAt(s_setup_sub, 176);
  s_setup_footer = makeLabel(s_vSetup, &poppins_14, pal.accent, 160);
  labelCenterAt(s_setup_footer, 192);
}

void buildSleepView(const Palette &pal) {
  s_vSleep = makeView(s_scr);
  sl_clock = makeLabel(s_vSleep, &poppins_44, pal.text, 208);
  lv_obj_set_style_text_opa(sl_clock, 200, 0);
  labelCenterAt(sl_clock, 111);
  sl_date = makeLabel(s_vSleep, &poppins_12, pal.muted, 200);
  lv_obj_set_style_text_opa(sl_date, 200, 0);
  labelCenterAt(sl_date, 144);
}

void buildGifView() {
  s_vGif = makeView(s_scr);
  lv_obj_set_style_bg_color(s_vGif, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_opa(s_vGif, LV_OPA_COVER, 0);
  s_gif = lv_gif_create(s_vGif);
  lv_gif_set_color_format(s_gif, LV_COLOR_FORMAT_RGB565);
  lv_gif_set_auto_pause_invisible(s_gif, true);
  lv_obj_set_style_bg_opa(s_gif, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(s_gif, 0, 0);
  lv_obj_set_style_pad_all(s_gif, 0, 0);
  lv_obj_center(s_gif);
  s_gifKey[0] = '\0';
  s_gifPath[0] = '\0';
}

void buildUi(const Palette &pal) {
  if (s_scr) {
    lv_obj_delete(s_scr);
    s_scr = nullptr;
    s_currentView = nullptr;
    s_hasRendered = false;
    s_animKey[0] = '\0';
    s_prepareReaction[0] = '\0';
    s_animLastMs = 0;
    s_fxReaction[0] = '\0';
  }
  s_pal = pal;
  s_scr = lv_obj_create(nullptr);
  lv_obj_remove_style_all(s_scr);
  // Solid backdrop: no vertical gradient - on the 16-bit RGB565 panel the
  // subtle bg0->bg1 ramp showed up as visible horizontal bands.
  lv_obj_set_style_bg_color(s_scr, pal.bg0, 0);
  lv_obj_set_style_bg_grad_dir(s_scr, LV_GRAD_DIR_NONE, 0);
  lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_all(s_scr, 0, 0);
  lv_obj_set_style_border_width(s_scr, 0, 0);
  lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);

  buildPrintView(pal);
  buildPrepareView(pal);
  buildErrorView(pal);
  buildIdleView(pal);
  buildConnectView(pal);
  buildNoPrinterView(pal);
  buildOtaView(pal);
  buildBootView(pal);
  buildSetupView(pal);
  buildSleepView(pal);
  buildGifView();

  lv_screen_load(s_scr);
}

// ---------------------------------------------------------------- refresh views

// Header of the printing view: either the job name with "Plate N" below it,
// or - while a FaceBuddy system error is active - the amber notice line.
void applyPrintHeader(const ScreenModel &m, bool showNotice) {
  if (!p_job || !p_plate) return;
  const Palette &pal = s_pal;
  if (showNotice && m.notice[0]) {
    lv_label_set_text(p_job, m.notice);
    lv_obj_set_style_text_color(p_job, pal.warning, 0);
    labelCenterAt(p_job, 63);
    setLabelVisible(p_job, true);
    lv_label_set_text(p_plate, "");
    setLabelVisible(p_plate, false);
    return;
  }
  bool showJob = m.showJob && m.job[0];
  lv_label_set_text(p_job, showJob ? m.job : "");
  lv_obj_set_style_text_color(p_job, pal.muted, 0);
  labelCenterAt(p_job, 56);
  setLabelVisible(p_job, showJob);
  bool showPlate = showJob && m.plate[0];
  lv_label_set_text(p_plate, showPlate ? m.plate : "");
  lv_obj_set_style_text_color(p_plate, pal.accent, 0);
  setLabelVisible(p_plate, showPlate);
}

void refreshPrint(const ScreenModel &m) {
  const Palette &pal = s_pal;
  bool finished = strcmp(m.state, "finished") == 0;
  bool paused = strcmp(m.state, "paused") == 0;
  lv_color_t ring = paused ? pal.warning : finished ? pal.success : pal.accent;
  lv_color_t valueCol = finished ? pal.success : pal.text;

  lv_obj_set_style_arc_color(p_arc, ring, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(p_glow, ring, LV_PART_INDICATOR);
  lv_obj_set_style_arc_opa(p_glow, finished ? 44 : 26, LV_PART_INDICATOR);
  if (m.progress <= 0) {
    lv_obj_add_flag(p_arc, LV_OBJ_FLAG_HIDDEN);
    lv_arc_set_angles(p_glow, 0, 0);
  } else {
    lv_obj_remove_flag(p_arc, LV_OBJ_FLAG_HIDDEN);
    float endAngle = m.progress >= 100 ? 360 : (float)m.progress * 3.6f;
    lv_arc_set_angles(p_arc, 0, endAngle);
    lv_arc_set_angles(p_glow, 0, endAngle);
  }
  applyPrintHeader(m, s_headerShowNotice);
  setStatusRow(p_status, m.status, ring);
  char num[8];
  snprintf(num, sizeof(num), "%d", m.progress);
  setValueRow(p_value, num, valueCol);
  lv_label_set_text(p_eta, m.eta);
  lv_obj_set_style_text_color(p_eta, finished ? pal.success : pal.text, 0);
  lv_label_set_text(p_layer, m.layer);
  setLabelVisible(p_layer, m.layer[0] != '\0');
  setTempRow(p_temps, m.nozzle, m.bed, m.showTemps);
  bool showDots = strcmp(m.state, "printing") == 0 || finished;
  for (int i = 0; i < 3; i++) {
    lv_obj_set_style_bg_color(p_dots[i], finished ? pal.success : pal.accent2, 0);
    setLabelVisible(p_dots[i], showDots);
  }
}

void refreshPrepare(const ScreenModel &m) {
  const Palette &pal = s_pal;
  bool showJob = m.showJob && m.job[0];
  lv_label_set_text(q_job, showJob ? m.job : "");
  setLabelVisible(q_job, showJob);
  setStatusRow(q_status, m.status, pal.accent);
  lv_label_set_text(q_title, m.title);
  lv_label_set_text(q_subtitle, m.subtitle);
  setTempRow(q_temps, m.nozzle, m.bed, m.showTemps);
}

void refreshError(const ScreenModel &m) {
  const Palette &pal = s_pal;
  bool showJob = m.showJob && m.job[0];
  lv_label_set_text(e_job, showJob ? m.job : "");
  setLabelVisible(e_job, showJob);
  setStatusRow(e_status, m.status, pal.danger);
  lv_label_set_text(e_title, m.title);
  lv_label_set_text(e_subtitle, m.subtitle);
}

void refreshIdle(const ScreenModel &m) {
  const Palette &pal = s_pal;
  lv_obj_set_style_arc_color(i_arc, pal.accent, LV_PART_INDICATOR);
  lv_label_set_text(i_name, m.printerName);
  bool clock = m.showClock && m.clock[0];
  lv_label_set_text(i_clock, m.clock);
  lv_label_set_text(i_date, m.date);
  setLabelVisible(i_clock, clock);
  setLabelVisible(i_date, clock);
  setLabelVisible(i_title, !clock);
  setLabelVisible(i_subtitle, !clock);
  setStatusRow(i_status, m.status, pal.success);
  setTempRow(i_temps, m.nozzle, m.bed, m.showTemps);
}

void refreshConnect(const ScreenModel &m) {
  const Palette &pal = s_pal;
  bool busy = m.busy;
  lv_color_t tone = strcmp(m.statusTone, "danger") == 0 ? pal.danger : pal.accent;
  setLabelVisible(c_glow, busy);
  setLabelVisible(c_arc, busy);
  setLabelVisible(c_err, !busy);
  if (busy) {
    lv_obj_set_style_arc_color(c_arc, pal.accent, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(c_glow, pal.accent, LV_PART_INDICATOR);
  }
  setStatusRow(c_status, m.status, tone);
  lv_label_set_text(c_title, m.title);
  lv_label_set_text(c_subtitle, m.subtitle);
  lv_label_set_text(c_footer, m.footer);
  lv_obj_set_style_text_color(c_footer, pal.muted, 0);
}

void refreshNoPrinter(const ScreenModel &m) {
  const Palette &pal = s_pal;
  lv_obj_set_style_arc_color(n_arc, pal.accent, LV_PART_INDICATOR);
  setStatusRow(n_status, m.status, pal.accent);
  lv_label_set_text(n_title, m.title);
  lv_label_set_text(n_subtitle, m.subtitle);
  lv_label_set_text(n_footer, m.footer);
}

void refreshOta(const ScreenModel &m) {
  const Palette &pal = s_pal;
  lv_obj_set_style_arc_color(o_arc, pal.accent, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(o_glow, pal.accent, LV_PART_INDICATOR);
  int pct = m.otaProgress < 0 ? 0 : m.otaProgress > 100 ? 100 : m.otaProgress;
  if (pct <= 0) {
    lv_obj_add_flag(o_arc, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_remove_flag(o_arc, LV_OBJ_FLAG_HIDDEN);
    lv_arc_set_angles(o_arc, 0, pct >= 100 ? 360 : (float)pct * 3.6f);
  }
  setStatusRow(o_status, m.status, pal.accent);
  char num[8];
  snprintf(num, sizeof(num), "%d", pct);
  setValueRow(o_value, num, pal.text);
  lv_label_set_text(o_footer, m.footer);
}

void refreshBoot(const ScreenModel &m) {
  const Palette &pal = s_pal;
  lv_obj_set_style_arc_color(b_arc, pal.accent, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(b_glow, pal.accent, LV_PART_INDICATOR);
  lv_label_set_text(b_title, m.title);
  lv_label_set_text(b_sub, m.subtitle);
  lv_label_set_text(b_footer, m.footer);
}

void drawQr(const QrBits &qr) {
  if (!s_qr_canvas || !s_qr_buf) return;
  lv_canvas_fill_bg(s_qr_canvas, lv_color_hex(0xF5F8F7), LV_OPA_COVER);
  int n = qr.size;
  if (n <= 0) return;
  int mod = 84 / n;
  if (mod < 1) mod = 1;
  int byteSize = n * mod;
  int ox = (84 - byteSize) / 2;
  int oy = (84 - byteSize) / 2;
  lv_color_t dark = lv_color_hex(0x0B1411);
  for (int row = 0; row < n; row++) {
    for (int col = 0; col < n; col++) {
      if (!(qr.rows[row][col >> 3] & (1u << (col & 7)))) continue;
      for (int dy = 0; dy < mod; dy++) {
        for (int dx = 0; dx < mod; dx++) {
          lv_canvas_set_px(s_qr_canvas, ox + col * mod + dx, oy + row * mod + dy, dark, LV_OPA_COVER);
        }
      }
    }
  }
  lv_obj_invalidate(s_qr_canvas);
}

void refreshSetup(const ScreenModel &m) {
  const Palette &pal = s_pal;
  setStatusRow(s_setup_status, m.status, pal.accent);
  drawQr(m.qr);
  lv_label_set_text(s_setup_sub, m.subtitle);
  lv_label_set_text(s_setup_footer, m.footer);
}

void refreshSleep(const ScreenModel &m) {
  lv_label_set_text(sl_clock, m.clock);
  lv_label_set_text(sl_date, m.date);
}

lv_obj_t *viewForState(const ScreenModel &m) {
  if (strcmp(m.state, "printing") == 0 || strcmp(m.state, "paused") == 0 || strcmp(m.state, "finished") == 0) return s_vPrint;
  if (strcmp(m.state, "prepare") == 0) return s_vPrepare;
  if (strcmp(m.state, "error") == 0) return s_vError;
  if (strcmp(m.state, "idle") == 0) return s_vIdle;
  if (strcmp(m.state, "setup") == 0) return s_vSetup;
  if (strcmp(m.state, "wifi_connecting") == 0 || strcmp(m.state, "printer_connecting") == 0) return s_vConnect;
  if (strcmp(m.state, "no_printer") == 0) return s_vNoPrinter;
  if (strcmp(m.state, "ota") == 0) return s_vOta;
  if (strcmp(m.state, "boot") == 0) return s_vBoot;
  if (strcmp(m.state, "sleep") == 0) return s_vSleep;
  return s_vIdle;
}

void refreshVectorView(const ScreenModel &m) {
  lv_obj_t *view = viewForState(m);
  if (s_currentView != view) {
    if (s_currentView) lv_obj_add_flag(s_currentView, LV_OBJ_FLAG_HIDDEN);
    s_currentView = view;
    lv_obj_remove_flag(view, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(view);
  }
  if (s_vGif && !lv_obj_has_flag(s_vGif, LV_OBJ_FLAG_HIDDEN)) lv_obj_add_flag(s_vGif, LV_OBJ_FLAG_HIDDEN);

  if (view == s_vPrint) refreshPrint(m);
  else if (view == s_vPrepare) refreshPrepare(m);
  else if (view == s_vError) refreshError(m);
  else if (view == s_vIdle) refreshIdle(m);
  else if (view == s_vSetup) refreshSetup(m);
  else if (view == s_vConnect) refreshConnect(m);
  else if (view == s_vNoPrinter) refreshNoPrinter(m);
  else if (view == s_vOta) refreshOta(m);
  else if (view == s_vBoot) refreshBoot(m);
  else if (view == s_vSleep) refreshSleep(m);
}

// ---------------------------------------------------------------- GIF playback

char s_gifLvPath[56] = "";  // lv_gif keeps this pointer, so it must stay valid

void showGif(int reactionIdx, const ReactionOverride &ov) {
  if (!s_vGif || !s_gif) return;
  char key[48];
  snprintf(key, sizeof(key), "%s:%u", reactionIdFromIndex(reactionIdx), (unsigned)ov.rev);
  if (strcmp(key, s_gifKey) != 0) {
    storageSlotPath(reactionIdx, s_gifPath, sizeof(s_gifPath));
    snprintf(s_gifLvPath, sizeof(s_gifLvPath), "A:%s", s_gifPath);
    lv_gif_set_src(s_gif, s_gifLvPath);
    lv_obj_center(s_gif);
    strlcpy(s_gifKey, key, sizeof(s_gifKey));
    LOG_I("GIF reaction -> %s", s_gifPath);
  } else {
    lv_gif_restart(s_gif);
  }
  if (s_currentView && s_currentView != s_vGif) lv_obj_add_flag(s_currentView, LV_OBJ_FLAG_HIDDEN);
  s_currentView = s_vGif;
  lv_obj_remove_flag(s_vGif, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(s_vGif);
}

void hideGif() {
  if (s_vGif && !lv_obj_has_flag(s_vGif, LV_OBJ_FLAG_HIDDEN)) {
    lv_obj_add_flag(s_vGif, LV_OBJ_FLAG_HIDDEN);
    if (s_gif) lv_gif_pause(s_gif);
  }
}

// ---------------------------------------------------------------- animations

void updateAnimations(const ScreenModel &m, uint32_t now) {
  lv_obj_t *view = s_currentView;
  if (!view || view == s_vGif) return;

  char key[48];
  snprintf(key, sizeof(key), "%s|%s", m.state, m.reaction);
  bool stateChanged = strcmp(key, s_animKey) != 0;
  if (!stateChanged && (uint32_t)(now - s_animLastMs) < ANIM_TICK_MS) return;
  s_animLastMs = now;
  if (stateChanged) strlcpy(s_animKey, key, sizeof(s_animKey));

  float t = (float)now;

  if (view == s_vPrint) {
    if (strcmp(m.state, "printing") == 0) {
      for (int i = 0; i < 3; i++) {
        float base = -PI / 2.0f + (t / 2400.0f) * 2.0f * PI + (i == 0 ? 0.0f : i == 1 ? -0.11f : -0.22f);
        int size = i == 0 ? 6 : i == 1 ? 4 : 3;
        float r = 110.5f + size / 2.0f;
        int x = (int)lroundf(CX + cosf(base) * r - size / 2.0f);
        int y = (int)lroundf(CY + sinf(base) * r - size / 2.0f);
        lv_obj_set_pos(p_dots[i], x, y);
        lv_obj_set_style_bg_opa(p_dots[i], i == 0 ? LV_OPA_COVER : i == 1 ? 140 : 70, 0);
      }
      lv_opa_t dotOpa = (lv_opa_t)(185 + 70 * (0.5f + 0.5f * sinf(t / 380.0f)));
      lv_obj_set_style_bg_opa(p_status.dot, dotOpa, 0);
    } else if (strcmp(m.state, "finished") == 0) {
      // Slow celebratory orbit plus gentle glow/dot breathing around the full ring.
      for (int i = 0; i < 3; i++) {
        float base = -PI / 2.0f + (t / 7000.0f) * 2.0f * PI + (i == 0 ? 0.0f : i == 1 ? -0.15f : -0.30f);
        int size = i == 0 ? 6 : i == 1 ? 4 : 3;
        float r = 110.5f + size / 2.0f;
        int x = (int)lroundf(CX + cosf(base) * r - size / 2.0f);
        int y = (int)lroundf(CY + sinf(base) * r - size / 2.0f);
        lv_obj_set_pos(p_dots[i], x, y);
        float tw = 0.55f + 0.45f * (0.5f + 0.5f * sinf(t / 600.0f + i * 1.7f));
        int baseOpa = i == 0 ? 255 : i == 1 ? 150 : 85;
        lv_obj_set_style_bg_opa(p_dots[i], (lv_opa_t)lroundf(baseOpa * tw), 0);
      }
      lv_opa_t dotOpa = (lv_opa_t)(205 + 50 * (0.5f + 0.5f * sinf(t / 650.0f)));
      lv_obj_set_style_bg_opa(p_status.dot, dotOpa, 0);
      lv_opa_t glowOpa = (lv_opa_t)(40 + 16 * (0.5f + 0.5f * sinf(t / 650.0f)));
      lv_obj_set_style_arc_opa(p_glow, glowOpa, LV_PART_INDICATOR);
    } else if (strcmp(m.state, "paused") == 0) {
      float pulse = 0.5f + 0.5f * sinf(t / 700.0f);
      lv_obj_set_style_arc_opa(p_glow, (lv_opa_t)lroundf(24.0f + 30.0f * pulse), LV_PART_INDICATOR);
      lv_obj_set_style_bg_opa(p_status.dot, (lv_opa_t)lroundf(185.0f + 60.0f * pulse), 0);
    }
  } else if (view == s_vPrepare) {
    if (strcmp(m.reaction, s_prepareReaction) != 0) {
      strlcpy(s_prepareReaction, m.reaction, sizeof(s_prepareReaction));
      setupPrepareReaction(m.reaction);
    }
    updatePrepareReaction(m.reaction, now);
    lv_obj_set_style_bg_opa(q_status.dot, (lv_opa_t)(185 + 70 * (0.5f + 0.5f * sinf(t / 380.0f))), 0);
  } else if (view == s_vError) {
    // Double-beat "heartbeat" warning pulse.
    float phase = fmodf(t / 1600.0f, 1.0f);
    float d1 = (phase - 0.12f) / 0.055f;
    float d2 = (phase - 0.30f) / 0.070f;
    float beat = expf(-d1 * d1) + 0.65f * expf(-d2 * d2);
    if (beat > 1.0f) beat = 1.0f;
    lv_opa_t ringOpa = (lv_opa_t)lroundf(95.0f + 160.0f * beat);
    lv_opa_t glowOpa = (lv_opa_t)lroundf(4.0f + 24.0f * beat);
    lv_obj_set_style_arc_opa(e_ring, ringOpa, LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(e_glow, glowOpa, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(e_status.dot, ringOpa, 0);
  } else if (view == s_vIdle) {
    lv_opa_t arcOpa = (lv_opa_t)(165 + 90 * (0.5f + 0.5f * sinf(t / 900.0f)));
    lv_obj_set_style_arc_opa(i_arc, arcOpa, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(i_status.dot, (lv_opa_t)(205 + 50 * (0.5f + 0.5f * sinf(t / 900.0f))), 0);
  } else if (view == s_vConnect) {
    if (m.busy) {
      int rot = (int)((now / 1400.0f) * 360.0f) % 360;
      lv_arc_set_rotation(c_arc, rot);
      lv_obj_set_style_bg_opa(c_status.dot, (lv_opa_t)(190 + 65 * (0.5f + 0.5f * sinf(t / 380.0f))), 0);
    } else {
      lv_opa_t a = (lv_opa_t)(140 + 75 * (0.5f + 0.5f * sinf(t / 360.0f)));
      lv_obj_set_style_arc_opa(c_err, a, LV_PART_INDICATOR);
      lv_obj_set_style_bg_opa(c_status.dot, a, 0);
    }
  } else if (view == s_vNoPrinter) {
    lv_obj_set_style_arc_opa(n_arc, (lv_opa_t)(165 + 90 * (0.5f + 0.5f * sinf(t / 900.0f))), LV_PART_INDICATOR);
  } else if (view == s_vOta) {
    lv_obj_set_style_bg_opa(o_status.dot, (lv_opa_t)(190 + 65 * (0.5f + 0.5f * sinf(t / 380.0f))), 0);
  } else if (view == s_vBoot) {
    int rot = (int)((now / 1400.0f) * 360.0f) % 360;
    lv_arc_set_rotation(b_arc, rot);
  }
}

// ---------------------------------------------------------------- LittleFS FS driver for LVGL ('A:')

bool fsReady(lv_fs_drv_t *) { return true; }

void *fsOpen(lv_fs_drv_t *, const char *path, lv_fs_mode_t mode) {
  if (mode != LV_FS_MODE_RD) return nullptr;
  File f = LittleFS.open(path, "r");
  if (!f || f.isDirectory()) {
    if (f) f.close();
    return nullptr;
  }
  File *heapFile = new File(f);
  if (!heapFile) {
    f.close();
    return nullptr;
  }
  return heapFile;
}

lv_fs_res_t fsClose(lv_fs_drv_t *, void *fileP) {
  File *f = (File *)fileP;
  if (f) {
    f->close();
    delete f;
  }
  return LV_FS_RES_OK;
}

lv_fs_res_t fsRead(lv_fs_drv_t *, void *fileP, void *buf, uint32_t btr, uint32_t *br) {
  File *f = (File *)fileP;
  if (!f) {
    *br = 0;
    return LV_FS_RES_UNKNOWN;
  }
  int n = f->read((uint8_t *)buf, btr);
  *br = n > 0 ? (uint32_t)n : 0;
  return LV_FS_RES_OK;
}

lv_fs_res_t fsSeek(lv_fs_drv_t *, void *fileP, uint32_t pos, lv_fs_whence_t whence) {
  File *f = (File *)fileP;
  if (!f) return LV_FS_RES_UNKNOWN;
  bool ok;
  if (whence == LV_FS_SEEK_SET) ok = f->seek(pos, SeekSet);
  else if (whence == LV_FS_SEEK_CUR) ok = f->seek(pos, SeekCur);
  else ok = f->seek(0, SeekEnd);
  return ok ? LV_FS_RES_OK : LV_FS_RES_UNKNOWN;
}

lv_fs_res_t fsTell(lv_fs_drv_t *, void *fileP, uint32_t *pos) {
  File *f = (File *)fileP;
  if (!f) return LV_FS_RES_UNKNOWN;
  *pos = (uint32_t)f->position();
  return LV_FS_RES_OK;
}

void registerFsDriver() {
  static lv_fs_drv_t drv;
  lv_fs_drv_init(&drv);
  drv.letter = 'A';
  drv.ready_cb = fsReady;
  drv.open_cb = fsOpen;
  drv.close_cb = fsClose;
  drv.read_cb = fsRead;
  drv.seek_cb = fsSeek;
  drv.tell_cb = fsTell;
  lv_fs_drv_register(&drv);
}

// ---------------------------------------------------------------- activity / dim helpers

void activitySignature(const ScreenModel &m, char *out, size_t len) {
  snprintf(out, len, "%s|%s|%s|%s|%s|%d|%s|%s|%s|%s|%s|%s|%s|%s|%d|%u|%s", m.state, m.reaction, m.status, m.printerName, m.job,
           m.progress, m.eta, m.layer, m.nozzle, m.bed, m.chamber, m.title, m.subtitle, m.footer, m.otaProgress, (unsigned)m.qr.size, m.forced);
}

}  // namespace

// ---------------------------------------------------------------- public API

void uiInit() {
  logInit();
  registerFsDriver();
  pinMode(BOOT_PIN, INPUT_PULLUP);

  AppConfig cfg;
  stateCopyConfig(cfg);
  Palette pal = paletteFor(cfg.display);
  buildUi(pal);
  snprintf(s_themeKey, sizeof(s_themeKey), "%s|%s", cfg.display.theme, cfg.display.accentOverride);
  displaySetBrightness(cfg.display.brightness);
  s_appliedBrightness = cfg.display.brightness;
  displaySetRotation(cfg.display.rotation);
  s_appliedRotation = cfg.display.rotation;
  s_lastActivityMs = millis();
  s_lastBuildMs = 0;
  s_bootUntil = millis() + KNOMI_BOOT_SPLASH_MS;
  s_thumbRev = 0xFFFFFFFF;
  s_lastSig[0] = '\0';
  s_timelineKey[0] = '\0';
  screenModelInit(s_model);
  s_hasModel = false;
  s_hasRendered = false;
  s_lastPublished = s_model;
}

void uiLoop() {
  uint32_t now = millis();

  // --- BOOT button: hold 5 s for factory reset, short press wakes the display
  bool pressed = digitalRead(BOOT_PIN) == LOW;
  if (pressed && !s_buttonDown) {
    s_buttonDown = true;
    s_buttonDownAt = now;
    s_resetFired = false;
  }
  if (pressed && s_buttonDown && !s_resetFired && (now - s_buttonDownAt) >= FACTORY_RESET_HOLD_MS) {
    s_resetFired = true;
    LOG_W("Factory reset via BOOT button");
    configReset();
    storageClearAll();
    delay(150);
    ESP.restart();
  }
  if (!pressed && s_buttonDown) {
    s_buttonDown = false;
    if (!s_resetFired) {
      s_lastActivityMs = now;
      if (s_dimmed) {
        s_dimmed = false;
        displaySetBrightness(s_appliedBrightness);
      }
    }
  }

  // --- snapshot shared state
  AppConfig cfg;
  NetInfo net;
  PrinterStatus pr;
  LinkState link;
  LinkError lerr;
  char forced[24];
  bool otaActive = false;
  uint8_t otaPct = 0;
  uint32_t thumbRev = 0;
  uint8_t thumbActive = 0;
  uint32_t camRev = 0;
  uint8_t camActive = 0;
  bool thumbValid = false;
  bool camValid = false;
  bool thumbError = false;
  bool camError = false;
  {
    StateGuard g;
    RuntimeState &s = stateRaw();
    cfg = s.cfg;
    net = s.net;
    pr = s.printer;
    link = s.link;
    lerr = s.linkError;
    strlcpy(forced, s.forced, sizeof(forced));
    otaActive = s.otaActive;
    otaPct = s.otaProgress;
    thumbRev = s.thumbRev;
    thumbActive = s.thumbActive;
    camRev = s.camRev;
    camActive = s.camActive;
    thumbValid = s.thumbValid;
    camValid = s.camValid;
    thumbError = s.thumbError;
    camError = s.camError;
  }

  // --- rebuild UI when theme or accent changed
  char key[48];
  snprintf(key, sizeof(key), "%s|%s", cfg.display.theme, cfg.display.accentOverride);
  if (strcmp(key, s_themeKey) != 0) {
    Palette pal = paletteFor(cfg.display);
    buildUi(pal);
    strlcpy(s_themeKey, key, sizeof(s_themeKey));
    s_lastBuildMs = 0;
    s_lastActivityMs = now;
    s_thumbRev = 0xFFFFFFFF;  // new image widget: re-apply the current job preview
    LOG_I("Theme applied: %s %s", cfg.display.theme, cfg.display.accentOverride);
  }

  // --- brightness & rotation live updates
  if (cfg.display.rotation != s_appliedRotation) {
    displaySetRotation(cfg.display.rotation);
    s_appliedRotation = cfg.display.rotation;
    s_lastActivityMs = now;
  }
  if (cfg.display.brightness != s_appliedBrightness) {
    s_appliedBrightness = cfg.display.brightness;
    s_lastActivityMs = now;
    if (s_dimmed) {
      s_dimmed = false;
    }
    displaySetBrightness(s_appliedBrightness);
  }

  // --- rebuild the screen model at ~10 Hz
  if (!s_hasModel || (now - s_lastBuildMs) >= 100) {
    s_lastBuildMs = now;
    ScreenContext ctx{};
    ctx.cfg = &cfg;
    ctx.net = &net;
    ctx.printer = &pr;
    ctx.printerConfigured = cfg.printer.host[0] && cfg.printer.serial[0];
    ctx.link = link;
    ctx.linkError = lerr;
    ctx.linkDetail = "";
    ctx.forced = forced;
    ctx.nowMs = now;
    ctx.epoch = net.timeSynced ? time(nullptr) : 0;
    ctx.version = KNOMI_BUILD_VERSION;
    ctx.camError = camError;
    ctx.thumbError = thumbError;

    ScreenModel model;
    screenModelBuild(ctx, model);

    // Keep the branded boot splash visible for a moment after power-on.
    if ((int32_t)(now - s_bootUntil) < 0) {
      screenModelInit(model);
      strlcpy(model.footer, "v" KNOMI_BUILD_VERSION, sizeof(model.footer));
      model.forced[0] = '\0';
      model.busy = true;
    }

    // Live OTA replaces whatever the printer state would show.
    if ((int32_t)(now - s_bootUntil) >= 0 && forced[0] == '\0' && otaActive) {
      memset(&model, 0, sizeof(model));
      strlcpy(model.state, "ota", sizeof(model.state));
      strlcpy(model.reaction, "idle", sizeof(model.reaction));
      strlcpy(model.status, "FIRMWARE UPDATE", sizeof(model.status));
      strlcpy(model.statusTone, "accent", sizeof(model.statusTone));
      model.busy = true;
      model.otaProgress = otaPct > 100 ? 100 : otaPct;
      model.progress = model.otaProgress;
      strlcpy(model.footer, "Do not power off", sizeof(model.footer));
      model.showTemps = cfg.display.showTemps;
      model.showJob = cfg.display.showJob;
      model.showClock = cfg.display.showClock;
    }

    // Decide whether the custom GIF reaction should be on screen.
    int ridx = reactionIndexFromId(model.reaction);
    ReactionOverride ov{};
    bool hasOv = ridx >= 0 && storageGetOverride(ridx, ov);
    bool reactionState = screenIsReactionState(model);
    bool gifVisible = false;
    if (hasOv && reactionState && cfg.display.reactionMode != REACTION_STATUS) {
      if (model.forced[0] != '\0' || cfg.display.reactionMode == REACTION_GIF) {
        gifVisible = true;
      } else {
        char tk[64];
        snprintf(tk, sizeof(tk), "%s|%c|%u|%u|%s", model.reaction, model.forced[0] ? 'F' : 'L', cfg.display.reactionSeconds,
                 (unsigned)ov.rev, model.forced);
        if (strcmp(tk, s_timelineKey) != 0) {
          strlcpy(s_timelineKey, tk, sizeof(s_timelineKey));
          s_slotSince = now;
        }
        uint32_t phaseMs = (uint32_t)cfg.display.reactionSeconds * 1000UL;
        uint32_t phase = phaseMs ? ((now - s_slotSince) / phaseMs) % 2UL : 0;
        gifVisible = phase == 0;
      }
    } else {
      s_timelineKey[0] = '\0';
    }
    model.gif = gifVisible;

    // Activity = visible state change (clock ticks intentionally do not count).
    char sig[256];
    activitySignature(model, sig, sizeof(sig));
    if (strcmp(sig, s_lastSig) != 0) {
      strlcpy(s_lastSig, sig, sizeof(s_lastSig));
      s_lastActivityMs = now;
    }

    // Dim / sleep clock after inactivity in calm states.
    bool calmState = strcmp(model.state, "idle") == 0 || strcmp(model.state, "finished") == 0 ||
                     strcmp(model.state, "error") == 0 || strcmp(model.state, "no_printer") == 0;
    bool allowDim = cfg.display.dimAfterSec > 0 && forced[0] == '\0' && !otaActive && calmState;
    bool wantDim = allowDim && (now - s_lastActivityMs) > (uint32_t)cfg.display.dimAfterSec * 1000UL;
    if (s_dimmed != wantDim) {
      s_dimmed = wantDim;
      displaySetBrightness(s_dimmed ? 8 : s_appliedBrightness);
    }
    s_model = model;
    if (s_dimmed) {
      memset(&s_model, 0, sizeof(s_model));
      strlcpy(s_model.state, "sleep", sizeof(s_model.state));
      strlcpy(s_model.reaction, "idle", sizeof(s_model.reaction));
      strlcpy(s_model.clock, model.clock, sizeof(s_model.clock));
      strlcpy(s_model.date, model.date, sizeof(s_model.date));
      s_model.showTemps = cfg.display.showTemps;
      s_model.showJob = cfg.display.showJob;
      s_model.showClock = cfg.display.showClock;
      s_model.gif = false;
    }
    s_hasModel = true;

    if (memcmp(&s_model, &s_lastPublished, sizeof(ScreenModel)) != 0) {
      StateGuard g;
      stateRaw().screen = s_model;
      stateRaw().screenValid = true;
      s_lastPublished = s_model;
    }
  }

  // --- render when the model changed
  if (!s_hasRendered || memcmp(&s_model, &s_lastRendered, sizeof(ScreenModel)) != 0) {
    s_lastRendered = s_model;
    s_hasRendered = true;
    if (s_model.gif) {
      int ridx = reactionIndexFromId(s_model.reaction);
      ReactionOverride ov{};
      if (ridx >= 0 && storageGetOverride(ridx, ov)) showGif(ridx, ov);
      else refreshVectorView(s_model);
    } else {
      hideGif();
      refreshVectorView(s_model);
    }
  }

  // --- background of the printing view: alternate job preview thumbnail and
  //     live camera stills (5 s each) inside the progress ring.  Without a
  //     valid preview for the current job, stay on the camera continuously;
  //     never fall back to a stale preview from an earlier job.
  bool printLike = strcmp(s_model.state, "printing") == 0 || strcmp(s_model.state, "paused") == 0 ||
                   strcmp(s_model.state, "finished") == 0;
  bool thumbAvail = thumbValid && thumbRev > 0;
  bool camAvail = camValid && camRev > 0;
  bool showCam = false;
  if (printLike && camAvail) {
    if (!thumbAvail) {
      s_bgAlternate = false;
      showCam = true;
    } else {
      if (!s_bgAlternate) {
        s_bgAlternate = true;
        s_bgPhaseStart = now;
      }
      uint32_t phase = now - s_bgPhaseStart;
      if (phase >= 2 * BG_PHASE_MS) {
        s_bgPhaseStart = now;
        phase = 0;
      }
      showCam = phase >= BG_PHASE_MS;
    }
  } else {
    s_bgAlternate = false;
  }
  uint32_t bgKey = 0x20000000u;
  const lv_image_dsc_t *bgDsc = nullptr;
  if (showCam && camAvail) {
    bgKey = 0x80000000u | (camRev << 1) | (camActive & 1u);
    bgDsc = cameraDsc(camActive);
  } else if (!showCam && thumbAvail) {
    bgKey = 0x40000000u | (thumbRev << 1) | (thumbActive & 1u);
    bgDsc = thumbnailDsc(thumbActive);
  }
  if (bgKey != s_thumbRev) {
    s_thumbRev = bgKey;
    if (p_thumb) {
      if (bgDsc) {
        lv_image_set_src(p_thumb, bgDsc);
        lv_obj_center(p_thumb);
        lv_obj_remove_flag(p_thumb, LV_OBJ_FLAG_HIDDEN);
      } else {
        lv_obj_add_flag(p_thumb, LV_OBJ_FLAG_HIDDEN);
      }
    }
  }

  // --- print view header: job name + plate number alternate with a FaceBuddy
  //     system error notice every 5 s while an error is active
  bool hasNotice = printLike && s_model.notice[0] != '\0';
  bool showNotice = false;
  if (hasNotice) {
    if (!s_noticeAlt) {
      s_noticeAlt = true;
      s_noticeStart = now;
    }
    showNotice = (((now - s_noticeStart) / NOTICE_PHASE_MS) & 1u) != 0;
  } else {
    s_noticeAlt = false;
  }
  if (showNotice != s_headerShowNotice) {
    s_headerShowNotice = showNotice;
    applyPrintHeader(s_model, showNotice);
  }

  updateAnimations(s_model, now);
}
