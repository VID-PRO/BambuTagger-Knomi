#include "display.h"

#include <TFT_eSPI.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

TFT_eSPI tft = TFT_eSPI();

static const int SCR_W = 240;
static const int SCR_H = 240;

struct Palette {
  uint16_t bg, accent, accent2, text, muted, track;
  uint16_t success, warning, danger;
};

struct ThemeDef {
  const char *id;
  const char *name;
  uint32_t bg, accent, accent2, text, muted, track, success, warning, danger;
};

// Same palettes as BambuTagger-FaceBuddy (include/ui_spec.h).
static const ThemeDef kThemes[] = {
  { "mint",   "Mint",        0x05100C, 0x2BD1A7, 0x8EF5DC, 0xF4F7F6, 0x8FA8A0, 0x17332B, 0x2BD1A7, 0xF5B955, 0xFF6B7A },
  { "aurora", "Aurora",      0x050816, 0x22D3EE, 0x818CF8, 0xF8FAFC, 0x8FA3C4, 0x1B2942, 0x34D399, 0xFBBF24, 0xFB7185 },
  { "ember",  "Ember",       0x140A06, 0xFB923C, 0xF43F5E, 0xFFF7ED, 0xC2A393, 0x3A2016, 0x4ADE80, 0xFBBF24, 0xF87171 },
  { "violet", "Violet",      0x0C0719, 0xA78BFA, 0xF472B6, 0xFAF5FF, 0xAB9EC7, 0x291E48, 0x34D399, 0xFBBF24, 0xFB7185 },
  { "bambu",  "Bambu Green", 0x04110B, 0x34D399, 0xA3E635, 0xF0FDF4, 0x8AAD9A, 0x163326, 0x4ADE80, 0xFACC15, 0xFB7185 },
  { "mono",   "Mono",        0x070707, 0xF4F4F5, 0x94A3B8, 0xFAFAFA, 0xA1A1AA, 0x27272A, 0x34D399, 0xFBBF24, 0xF87171 },
};
static const uint8_t kThemeCount = sizeof(kThemes) / sizeof(kThemes[0]);

static Palette g_pal;
static uint8_t g_themeIdx = 0;
static uint8_t g_brightness = 85;
static uint16_t g_rotation = 0;
static bool g_ready = false;
static bool g_hasLast = false;
static ScreenModel g_last;
static uint32_t g_lastAnimMs = 0;

static uint16_t to565(uint32_t rgb) {
  uint8_t r = (uint8_t)((rgb >> 16) & 0xFF);
  uint8_t g = (uint8_t)((rgb >> 8) & 0xFF);
  uint8_t b = (uint8_t)(rgb & 0xFF);
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static uint16_t blend565(uint16_t fg, uint16_t bg, uint8_t alpha) {
  int fr = (fg >> 11) & 0x1F, fg6 = (fg >> 5) & 0x3F, fb = fg & 0x1F;
  int br = (bg >> 11) & 0x1F, bg6 = (bg >> 5) & 0x3F, bb = bg & 0x1F;
  int r = (fr * alpha + br * (255 - alpha)) / 255;
  int g = (fg6 * alpha + bg6 * (255 - alpha)) / 255;
  int b = (fb * alpha + bb * (255 - alpha)) / 255;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

static void setBacklightPwm(uint8_t pct) {
  if (pct > 100) pct = 100;
  uint16_t dutyHigh = (uint16_t)((100 - pct) * 255 / 100);
#if defined(TFT_BACKLIGHT_ON) && (TFT_BACKLIGHT_ON == HIGH)
  analogWrite(TFT_BL, 255 - dutyHigh);
#else
  analogWrite(TFT_BL, dutyHigh);  // active LOW backlight (Mini TV / SmallTV)
#endif
}

static void applyPalette(const char *themeId, const char *accentOverride) {
  uint8_t idx = 0;
  for (uint8_t i = 0; i < kThemeCount; i++) {
    if (themeId && strcmp(themeId, kThemes[i].id) == 0) { idx = i; break; }
  }
  g_themeIdx = idx;
  const ThemeDef &t = kThemes[idx];
  g_pal.bg = to565(t.bg);
  g_pal.accent = to565(t.accent);
  g_pal.accent2 = to565(t.accent2);
  g_pal.text = to565(t.text);
  g_pal.muted = to565(t.muted);
  g_pal.track = to565(t.track);
  g_pal.success = to565(t.success);
  g_pal.warning = to565(t.warning);
  g_pal.danger = to565(t.danger);

  uint32_t ov;
  if (configParseAccent(accentOverride, ov)) g_pal.accent = to565(ov);
}

bool displayInit() {
  tft.init();
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);
  tft.setTextWrap(false);
  pinMode(TFT_BL, OUTPUT);
  analogWriteRange(255);
  g_ready = true;
  return true;
}

void displaySetBrightness(uint8_t pct) {
  if (pct < 10) pct = 10;
  if (pct > 100) pct = 100;
  g_brightness = pct;
  setBacklightPwm(pct);
}

uint8_t displayGetBrightness() { return g_brightness; }

void displaySetConfig(const AppConfig &cfg) {
  applyPalette(cfg.theme, cfg.accentOverride);
  g_rotation = cfg.rotation;
  tft.setRotation(g_rotation == 180 ? 2 : 0);
  setBacklightPwm(cfg.brightness);
  g_hasLast = false;  // force full redraw
}

// ─────────────────────────── text helpers ───────────────────────────
static void asciiCopy(char *out, size_t outLen, const char *src, size_t maxChars) {
  if (!out || outLen == 0) return;
  size_t o = 0;
  if (!src) src = "";
  for (const unsigned char *p = (const unsigned char *)src; *p && o + 1 < outLen; p++) {
    unsigned char c = *p;
    if (c < 0x80) {
      out[o++] = (char)c;
    } else if (c == 0xC3 && p[1]) {
      unsigned char c2 = p[1];
      const char *rep = "?";
      if (c2 == 0xA4) rep = "ae";
      else if (c2 == 0xB6) rep = "oe";
      else if (c2 == 0xBC) rep = "ue";
      else if (c2 == 0x84) rep = "Ae";
      else if (c2 == 0x96) rep = "Oe";
      else if (c2 == 0x9C) rep = "Ue";
      else if (c2 == 0x9F) rep = "ss";
      for (const char *r = rep; *r && o + 1 < outLen; r++) out[o++] = *r;
      p++;
    } else if (c == 0xC2 && p[1]) {
      p++;  // skip 2-byte symbol (e.g. degree sign)
      if (o + 1 < outLen) out[o++] = ' ';
    }
  }
  out[o] = '\0';
  if (strlen(out) > maxChars) {
    if (maxChars >= 2) {
      out[maxChars - 2] = '.';
      out[maxChars - 1] = '.';
      out[maxChars] = '\0';
    } else {
      out[maxChars] = '\0';
    }
  }
}

static uint16_t toneColor(const char *tone) {
  if (!tone) return g_pal.accent;
  if (strcmp(tone, "success") == 0) return g_pal.success;
  if (strcmp(tone, "warning") == 0) return g_pal.warning;
  if (strcmp(tone, "danger") == 0) return g_pal.danger;
  return g_pal.accent;
}

static void drawCentered(const char *text, int y, uint8_t font, uint16_t color, size_t maxChars) {
  if (!text || !text[0]) return;
  char buf[112];
  asciiCopy(buf, sizeof(buf), text, maxChars);
  if (!buf[0]) return;
  tft.setTextFont(font);
  tft.setTextSize(1);
  if (font == 4 && tft.textWidth(buf) > 212) tft.setTextFont(2);  // long titles shrink to font 2
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(color);
  tft.drawString(buf, 120, y);
}

static void drawWrappedCentered(const char *text, int yStart, int lineHeight, uint8_t font,
                                uint16_t color, size_t maxChars, int maxLines) {
  if (!text || !text[0]) return;
  char clean[128];
  asciiCopy(clean, sizeof(clean), text, sizeof(clean) - 1);
  tft.setTextFont(font);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(color);

  const char *p = clean;
  int line = 0;
  while (*p && line < maxLines) {
    while (*p == ' ') p++;
    if (!*p) break;
    char buf[64];
    size_t len = 0;
    const char *next = p;
    while (*next && *next != ' ' && len + 1 < sizeof(buf)) buf[len++] = *next++;
    buf[len] = '\0';
    while (*next == ' ') next++;
    while (*next) {
      const char *w = next;
      size_t wl = 0;
      while (w[wl] && w[wl] != ' ') wl++;
      if (len + 1 + wl > maxChars || len + 1 + wl >= sizeof(buf)) break;
      buf[len++] = ' ';
      for (size_t k = 0; k < wl; k++) buf[len++] = w[k];
      buf[len] = '\0';
      while (*next && *next != ' ') next++;
      while (*next == ' ') next++;
    }
    tft.drawString(buf, 120, yStart + line * lineHeight);
    line++;
    p = next;
  }
}

static void drawStatusRow(const char *status, uint16_t color, int y) {
  if (!status || !status[0]) return;
  char buf[24];
  asciiCopy(buf, sizeof(buf), status, 15);
  tft.setTextFont(4);
  tft.setTextSize(1);
  if (tft.textWidth(buf) > 200) tft.setTextFont(2);  // very long status falls back
  int w = tft.textWidth(buf);
  const int r = 4, gap = 8;
  int total = r * 2 + gap + w;
  int x0 = 120 - total / 2;
  tft.fillCircle(x0 + r, y, r, color);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(color);
  tft.drawString(buf, x0 + r * 2 + gap, y);
}

static void drawValueRow(int value, int cx, int cy, uint16_t color) {
  char num[8];
  snprintf(num, sizeof(num), "%d", value);
  tft.setTextFont(6);
  tft.setTextSize(1);
  int nw = tft.textWidth(num);
  tft.setTextFont(2);
  int pw = tft.textWidth("%");
  int total = nw + 2 + pw;
  int x0 = cx - total / 2;
  tft.setTextFont(6);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(color);
  tft.drawString(num, x0 + nw / 2, cy);
  tft.setTextFont(2);
  tft.drawString("%", x0 + nw + 2 + pw / 2, cy + 15);
}

static void drawTempRow(const ScreenModel &m, int y) {
  if (!m.showTemps) return;
  char noz[12], bed[12];
  asciiCopy(noz, sizeof(noz), m.nozzle, sizeof(noz) - 1);
  asciiCopy(bed, sizeof(bed), m.bed, sizeof(bed) - 1);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(ML_DATUM);
  const char *l1 = "Nozzle ";
  const char *l2 = "  Bed ";
  int w1 = tft.textWidth(l1), w2 = tft.textWidth(noz), w3 = tft.textWidth(l2), w4 = tft.textWidth(bed);
  int total = w1 + w2 + w3 + w4;
  int x = 120 - total / 2;
  tft.setTextColor(g_pal.muted);
  tft.drawString(l1, x, y); x += w1;
  tft.setTextColor(g_pal.text);
  tft.drawString(noz, x, y); x += w2;
  tft.setTextColor(g_pal.muted);
  tft.drawString(l2, x, y); x += w3;
  tft.setTextColor(g_pal.text);
  tft.drawString(bed, x, y);
}

// ─────────────────────────── outer frame progress ───────────────────────────
// A rounded progress bar runs clockwise around the outer edge of the 240x240
// screen, starting at 12 o'clock. The band is rendered scanline by scanline
// from a single rounded-rectangle signed-distance definition, so straight
// sides and corners share exactly the same geometry (no seams) and the
// corners are anti-aliased.
//
// Continuous screen coordinates ([0,240) x [0,240)):
//   outer rounded rect [2,238) radius 16, inner hole [10,230) radius 8,
//   corner centres (18,18) / (222,18) / (222,222) / (18,222).
//   A pixel centre is on the band when its distance to the core square
//   [18,222] x [18,222] lies between 8 and 16.
//
// Centerline path (radius 12), clockwise from top centre:
//   102 (top-right half) + Q + 204 (right) + Q + 204 (bottom) + Q + 204 (left)
//   + Q + 102 (top-left half) = 4 * 204 + 4 * Q = 891.4 px.
static const float FRAME_Q = 1.5707963f * 12.0f;                         // quarter corner arc
static const float FRAME_STRAIGHT = 204.0f;                              // one full side
static const float FRAME_TOTAL = 4.0f * FRAME_STRAIGHT + 4.0f * FRAME_Q; // 891.4 px

static const float S_TR  = 102.0f;                       // top-right straight start
static const float S_R   = S_TR + FRAME_Q;               // right straight start
static const float S_BR  = S_R + FRAME_STRAIGHT;         // bottom-right corner start
static const float S_BOT = S_BR + FRAME_Q;               // bottom straight start
static const float S_BL  = S_BOT + FRAME_STRAIGHT;       // bottom-left corner start
static const float S_L   = S_BL + FRAME_Q;               // left straight start
static const float S_TL  = S_L + FRAME_STRAIGHT;         // top-left corner start
static const float S_TLS = S_TL + FRAME_Q;               // top-left straight start

// Path distance (0..FRAME_TOTAL) of a pixel centre (px, py) on the band.
static float framePathPos(float px, float py) {
  if (py < 18.0f) {
    if (px > 222.0f) {  // top-right corner
      float th = atan2f(-(px - 222.0f), py - 18.0f);
      if (th < 0.0f) th += 6.2831853f;
      return S_TR + (th - 3.14159265f) * 12.0f;
    }
    if (px < 18.0f) {   // top-left corner
      float th = atan2f(-(px - 18.0f), py - 18.0f);
      if (th < 0.0f) th += 6.2831853f;
      return S_TL + (th - 1.57079633f) * 12.0f;
    }
    float s = px - 120.0f;  // top straight, wrap at 12 o'clock
    return s < 0.0f ? s + FRAME_TOTAL : s;
  }
  if (py > 222.0f) {
    if (px > 222.0f) {  // bottom-right corner
      float th = atan2f(-(px - 222.0f), py - 222.0f);
      if (th < 0.0f) th += 6.2831853f;
      return S_BR + (th - 4.71238898f) * 12.0f;
    }
    if (px < 18.0f) {   // bottom-left corner
      float th = atan2f(-(px - 18.0f), py - 222.0f);
      if (th < 0.0f) th += 6.2831853f;
      return S_BL + th * 12.0f;
    }
    return S_BOT + (222.0f - px);  // bottom straight, right -> left
  }
  if (px > 222.0f) return S_R + (py - 18.0f);      // right straight, top -> bottom
  if (px < 18.0f) return S_L + (222.0f - py);      // left straight, bottom -> top
  return -1.0f;                                    // inside the hole
}

enum FrameKind : uint8_t { FRAME_TRACK, FRAME_PROGRESS, FRAME_INDETERMINATE, FRAME_SOLID };
struct FrameSpec {
  FrameKind kind;
  int pct;
  uint16_t color;
};

static FrameSpec frameSpecFor(const ScreenModel &m) {
  FrameSpec fs{FRAME_TRACK, 0, g_pal.track};
  if (strcmp(m.state, "printing") == 0 || strcmp(m.state, "paused") == 0 ||
      strcmp(m.state, "finished") == 0) {
    fs.kind = FRAME_PROGRESS;
    fs.pct = m.progress < 0 ? 0 : (m.progress > 100 ? 100 : m.progress);
    fs.color = toneColor(m.statusTone);
  } else if (strcmp(m.state, "prepare") == 0 || strcmp(m.state, "boot") == 0) {
    fs.kind = FRAME_INDETERMINATE;
    fs.color = g_pal.accent;
  } else if (strcmp(m.state, "error") == 0) {
    fs.kind = FRAME_SOLID;
    fs.color = g_pal.danger;
  } else if (strcmp(m.state, "wifi_connecting") == 0 ||
             strcmp(m.state, "printer_connecting") == 0) {
    if (m.busy) {
      fs.kind = FRAME_INDETERMINATE;
      fs.color = toneColor(m.statusTone);
    } else {
      fs.kind = FRAME_SOLID;
      fs.color = toneColor(m.statusTone);
    }
  }
  return fs;
}

// Repaints the complete frame band (track + progress/segment) in one pass.
static void drawFrame(const ScreenModel &m, uint32_t nowMs) {
  FrameSpec fs = frameSpecFor(m);
  const bool progKind = (fs.kind == FRAME_PROGRESS);
  const bool indKind = (fs.kind == FRAME_INDETERMINATE);
  const float sweep = progKind ? (FRAME_TOTAL * (float)fs.pct / 100.0f) : 0.0f;
  const float seg = FRAME_TOTAL * 0.22f;
  const float indEnd = indKind
      ? fmodf(((float)(nowMs % 4000UL) / 4000.0f) * FRAME_TOTAL, FRAME_TOTAL) + seg
      : 0.0f;
  const float indStart = indEnd - seg;

  for (int y = 2; y <= 237; y++) {
    const float py = (float)y + 0.5f;
    const float dyc = (py < 18.0f) ? (18.0f - py) : (py > 222.0f ? (py - 222.0f) : 0.0f);
    if (dyc > 16.5f) continue;

    const float dxo = sqrtf(272.25f - dyc * dyc);  // 16.5^2
    int xo0 = (int)ceilf(17.5f - dxo);
    int xo1 = (int)floorf(221.5f + dxo);
    if (xo0 < 2) xo0 = 2;
    if (xo1 > 237) xo1 = 237;

    // Inner hole (rounded rect [10,230) radius 8) shrinks towards the corners.
    int hi0 = 1, hi1 = 0;
    if (dyc < 7.5f) {
      const float dxi = sqrtf(56.25f - dyc * dyc);  // 7.5^2
      hi0 = (int)ceilf(17.5f - dxi);
      hi1 = (int)floorf(221.5f + dxi);
    }

    for (int part = 0; part < 2; part++) {
      int xs = xo0, xe = xo1;
      if (hi1 >= hi0) {
        if (part == 0) xe = hi0 - 1;
        else xs = hi1 + 1;
      } else if (part == 1) {
        break;
      }
      if (xs < xo0) xs = xo0;
      if (xe > xo1) xe = xo1;
      if (xs > xe) continue;

      int runX = -1, runW = 0;
      uint16_t runCol = 0;
      for (int x = xs; x <= xe; x++) {
        const float px = (float)x + 0.5f;
        const float dxc = (px < 18.0f) ? (18.0f - px) : (px > 222.0f ? (px - 222.0f) : 0.0f);
        const float dist = sqrtf(dxc * dxc + dyc * dyc);
        float covOut = 16.5f - dist;   // outer edge AA
        if (covOut > 1.0f) covOut = 1.0f;
        float covIn = dist - 7.5f;     // inner edge AA
        if (covIn > 1.0f) covIn = 1.0f;
        const float cov = covOut * covIn;
        if (cov <= 0.02f) {
          if (runX >= 0) { tft.drawFastHLine(runX, y, runW, runCol); runX = -1; runW = 0; }
          continue;
        }
        uint16_t col;
        if (fs.kind == FRAME_SOLID) {
          col = fs.color;
        } else if (progKind) {
          bool on = (fs.pct >= 100);
          if (!on && sweep > 0.0f) {
            const float s = framePathPos(px, py);
            on = (s >= 0.0f && s <= sweep);
          }
          col = on ? fs.color : g_pal.track;
        } else if (indKind) {
          const float s = framePathPos(px, py);
          bool on = false;
          if (s >= 0.0f) {
            if (indEnd <= FRAME_TOTAL) on = (s >= indStart && s < indEnd);
            else on = (s >= indStart || s < indEnd - FRAME_TOTAL);
          }
          col = on ? fs.color : g_pal.track;
        } else {
          col = g_pal.track;
        }
        if (cov < 0.999f) col = blend565(col, g_pal.bg, (uint8_t)(cov * 255.0f + 0.5f));
        if (runX >= 0 && col == runCol && runX + runW == x) {
          runW++;
        } else {
          if (runX >= 0) tft.drawFastHLine(runX, y, runW, runCol);
          runX = x; runW = 1; runCol = col;
        }
      }
      if (runX >= 0) tft.drawFastHLine(runX, y, runW, runCol);
    }
  }
}

// ─────────────────────────── views (240x240 square) ───────────────────────────
static void drawBootView(const ScreenModel &m) {
  (void)m;
  drawStatusRow("BOOTING", g_pal.accent, 36);
  drawCentered("BambuTagger", 102, 4, g_pal.accent, 14);
  drawCentered("MiniTV", 134, 2, g_pal.text, 12);
  drawCentered("v" MINITV_VERSION, 204, 2, g_pal.muted, 16);
}

static void drawSetupView(const ScreenModel &m) {
  drawStatusRow(m.status, g_pal.accent, 30);

  tft.fillRoundRect(20, 46, 200, 84, 12, g_pal.track);
  tft.drawRoundRect(20, 46, 200, 84, 12, g_pal.accent);
  drawCentered("BambuTagger", 77, 4, g_pal.accent, 14);
  drawCentered("MiniTV", 109, 2, g_pal.text, 12);

  char ap[48];
  snprintf(ap, sizeof(ap), "AP: %.32s", m.subtitle[0] ? m.subtitle : MINITV_AP_SSID);
  drawCentered(ap, 152, 2, g_pal.muted, 26);
  drawCentered("PW: " MINITV_AP_PASS, 172, 2, g_pal.muted, 24);
  drawCentered(m.footer, 202, 2, g_pal.accent, 26);
}

static void drawConnectView(const ScreenModel &m) {
  uint16_t color = toneColor(m.statusTone);
  drawStatusRow(m.status, color, 36);
  drawCentered(m.title, 110, 4, g_pal.text, 20);
  drawCentered(m.subtitle, 144, 2, g_pal.muted, 26);
  drawCentered(m.footer, 204, 2, g_pal.muted, 26);
}

static void drawNoPrinterView(const ScreenModel &m) {
  drawStatusRow(m.status, g_pal.accent, 36);
  drawCentered(m.title, 108, 4, g_pal.text, 14);
  drawCentered(m.subtitle, 146, 2, g_pal.muted, 24);
  tft.fillRoundRect(30, 172, 180, 2, 1, g_pal.track);
  drawCentered(m.footer, 204, 2, g_pal.accent, 26);
}

static void drawIdleView(const ScreenModel &m) {
  drawCentered(m.printerName, 34, 2, g_pal.muted, 26);
  bool clock = m.showClock && m.clock[0];
  if (clock) {
    drawCentered(m.clock, 102, 6, g_pal.text, 8);
    drawCentered(m.date, 148, 4, g_pal.muted, 16);
  } else {
    drawCentered("Ready", 102, 4, g_pal.text, 12);
    drawCentered("Waiting for a print", 142, 2, g_pal.muted, 24);
  }
  drawStatusRow(m.status, g_pal.success, 182);
  drawTempRow(m, 211);
}

static void drawPrepareView(const ScreenModel &m) {
  drawStatusRow(m.status, g_pal.accent, 36);
  if (m.showJob && m.job[0]) drawCentered(m.job, 62, 2, g_pal.muted, 26);
  drawCentered(m.title, 110, 4, g_pal.text, 20);
  drawCentered(m.subtitle, 144, 2, g_pal.muted, 26);
  drawTempRow(m, 211);
}

static void drawErrorView(const ScreenModel &m) {
  drawStatusRow(m.status, g_pal.danger, 36);
  if (m.showJob && m.job[0]) drawCentered(m.job, 62, 2, g_pal.muted, 26);
  drawCentered(m.title, 106, 4, g_pal.text, 16);
  drawWrappedCentered(m.subtitle, 140, 20, 2, g_pal.muted, 24, 3);
}

static void drawPrintView(const ScreenModel &m) {
  uint16_t ring = toneColor(m.statusTone);
  bool finished = strcmp(m.status, "FINISHED") == 0;
  int pct = m.progress;
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;

  drawStatusRow(m.status, ring, 36);
  if (m.showJob && m.job[0]) drawCentered(m.job, 62, 2, g_pal.muted, 26);
  if (m.plate[0]) drawCentered(m.plate, 79, 2, ring, 20);
  uint16_t valueCol = finished ? g_pal.success : g_pal.text;
  drawValueRow(pct, 120, 126, valueCol);
  uint16_t etaCol = finished ? g_pal.success : g_pal.text;
  drawCentered(m.eta, 164, 4, etaCol, 18);
  if (m.layer[0]) drawCentered(m.layer, 190, 2, g_pal.muted, 26);
  drawTempRow(m, 211);
}

static void drawDynamic(const ScreenModel &m) {
  if (strcmp(m.state, "printing") == 0 || strcmp(m.state, "paused") == 0 ||
      strcmp(m.state, "finished") == 0) {
    drawPrintView(m);
  } else if (strcmp(m.state, "prepare") == 0) {
    drawPrepareView(m);
  } else if (strcmp(m.state, "error") == 0) {
    drawErrorView(m);
  } else if (strcmp(m.state, "idle") == 0) {
    drawIdleView(m);
  } else if (strcmp(m.state, "setup") == 0) {
    drawSetupView(m);
  } else if (strcmp(m.state, "no_printer") == 0) {
    drawNoPrinterView(m);
  } else if (strcmp(m.state, "boot") == 0) {
    drawBootView(m);
  } else {
    drawConnectView(m);
  }
}

void displayShowModel(const ScreenModel &m, uint32_t nowMs) {
  if (!g_ready) return;
  bool changed = !g_hasLast || memcmp(&g_last, &m, sizeof(ScreenModel)) != 0;
  FrameSpec fs = frameSpecFor(m);
  bool animating = (fs.kind == FRAME_INDETERMINATE);

  if (changed) {
    bool full = !g_hasLast;
    if (g_hasLast) {
      if (strcmp(m.state, g_last.state) != 0 || strcmp(m.statusTone, g_last.statusTone) != 0 ||
          strcmp(m.status, g_last.status) != 0 || m.progress < g_last.progress) {
        full = true;
      }
    }
    if (full) tft.fillScreen(g_pal.bg);
    else tft.fillRect(12, 12, SCR_W - 24, SCR_H - 24, g_pal.bg);
    drawDynamic(m);
    drawFrame(m, nowMs);
    g_last = m;
    g_hasLast = true;
    g_lastAnimMs = nowMs;
  } else if (animating && (nowMs - g_lastAnimMs) >= 70) {
    g_lastAnimMs = nowMs;
    drawFrame(m, nowMs);  // only the frame band is repainted
  }
}
