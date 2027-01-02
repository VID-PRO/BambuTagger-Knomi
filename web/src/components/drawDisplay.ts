import type { ScreenModel, Tone } from '../lib/types';
import type { ThemeColors } from '../lib/themes';
import { rgba } from '../lib/themes';

const CX = 120;
const CY = 120;
const FONT = 'Poppins, "Segoe UI", system-ui, sans-serif';

// Brand logo (Logo/bambutagger.png), preloaded once for the boot screen.
let logoImage: HTMLImageElement | null = null;
let logoWaiters: (() => void)[] = [];

export function preloadDisplayLogo(url: string) {
  if (typeof Image === 'undefined') return;
  const img = new Image();
  img.onload = () => {
    logoImage = img;
    logoWaiters.forEach((fn) => fn());
    logoWaiters = [];
  };
  img.src = url;
}

export function onDisplayLogoReady(fn: () => void) {
  if (logoImage) fn();
  else logoWaiters.push(fn);
}

export function toneColor(tone: Tone, theme: ThemeColors): string {
  switch (tone) {
    case 'accent':
      return theme.accent;
    case 'success':
      return theme.success;
    case 'warning':
      return theme.warning;
    case 'danger':
      return theme.danger;
    default:
      return theme.muted;
  }
}

function setFont(ctx: CanvasRenderingContext2D, size: number, weight = 600) {
  ctx.font = `${weight} ${size}px ${FONT}`;
}

function setSpacing(ctx: CanvasRenderingContext2D, spacing: number) {
  try {
    (ctx as unknown as { letterSpacing: string }).letterSpacing = `${spacing}px`;
  } catch {
    /* older browsers ignore letter spacing */
  }
}

function fitText(ctx: CanvasRenderingContext2D, text: string, maxWidth: number): string {
  if (ctx.measureText(text).width <= maxWidth) return text;
  let t = text;
  while (t.length > 1 && ctx.measureText(`${t}…`).width > maxWidth) t = t.slice(0, -1);
  return `${t.trimEnd()}…`;
}

interface TextOpts {
  size: number;
  color: string;
  weight?: number;
  align?: CanvasTextAlign;
  spacing?: number;
  maxWidth?: number;
  baseline?: CanvasTextBaseline;
}

function drawText(ctx: CanvasRenderingContext2D, str: string, x: number, y: number, o: TextOpts) {
  if (!str) return;
  ctx.save();
  setFont(ctx, o.size, o.weight ?? 600);
  setSpacing(ctx, o.spacing ?? 0);
  ctx.fillStyle = o.color;
  ctx.textAlign = o.align ?? 'center';
  ctx.textBaseline = o.baseline ?? 'middle';
  const text = o.maxWidth ? fitText(ctx, str, o.maxWidth) : str;
  ctx.fillText(text, x, y);
  ctx.restore();
}

function drawBackdrop(ctx: CanvasRenderingContext2D, theme: ThemeColors) {
  ctx.save();
  ctx.clearRect(0, 0, 240, 240);
  ctx.beginPath();
  ctx.arc(CX, CY, 120, 0, Math.PI * 2);
  ctx.clip();
  // Solid background colour, matching the device (no gradient).
  ctx.fillStyle = theme.bg0;
  ctx.fillRect(0, 0, 240, 240);
  ctx.restore();
}

function drawGlowArc(
  ctx: CanvasRenderingContext2D,
  radius: number,
  start: number,
  end: number,
  color: string,
  lineWidth: number,
  opts: { glow?: number; alpha?: number; blur?: number } = {},
) {
  const { glow = 0.1, alpha = 1, blur = 14 } = opts;
  ctx.save();
  ctx.lineCap = 'round';
  if (glow > 0) {
    ctx.beginPath();
    ctx.arc(CX, CY, radius, start, end);
    ctx.lineWidth = lineWidth + 14;
    ctx.strokeStyle = rgba(color, glow * alpha);
    ctx.stroke();
  }
  ctx.beginPath();
  ctx.arc(CX, CY, radius, start, end);
  ctx.lineWidth = lineWidth;
  ctx.strokeStyle = rgba(color, alpha);
  ctx.shadowColor = rgba(color, 0.65);
  ctx.shadowBlur = blur;
  ctx.stroke();
  ctx.restore();
}

function drawTrack(ctx: CanvasRenderingContext2D, radius: number, lineWidth: number, color: string, alpha = 1) {
  ctx.save();
  ctx.beginPath();
  ctx.arc(CX, CY, radius, 0, Math.PI * 2);
  ctx.lineWidth = lineWidth;
  ctx.strokeStyle = rgba(color, alpha);
  ctx.stroke();
  ctx.restore();
}

function drawStatusRow(ctx: CanvasRenderingContext2D, label: string, color: string, y: number, pulse: number) {
  if (!label) return;
  ctx.save();
  setFont(ctx, 10, 600);
  setSpacing(ctx, 1.4);
  const tw = ctx.measureText(label).width;
  const dot = 6;
  const gap = 7;
  const startX = CX - (dot + gap + tw) / 2;
  // pulsing dot
  ctx.beginPath();
  ctx.arc(startX + 3, y, 3, 0, Math.PI * 2);
  ctx.fillStyle = color;
  ctx.globalAlpha = pulse;
  ctx.shadowColor = color;
  ctx.shadowBlur = 8;
  ctx.fill();
  ctx.globalAlpha = 1;
  ctx.shadowBlur = 0;
  ctx.fillStyle = color;
  ctx.textAlign = 'left';
  ctx.textBaseline = 'middle';
  ctx.fillText(label, startX + dot + gap, y + 0.5);
  ctx.restore();
}

function drawTempRow(ctx: CanvasRenderingContext2D, pairs: { label: string; value: string }[], y: number, theme: ThemeColors) {
  const items = pairs.filter((p) => p.value);
  if (!items.length) return;
  ctx.save();
  ctx.textBaseline = 'middle';
  ctx.textAlign = 'left';
  const parts: { text: string; font: string; color: string; gapAfter: number }[] = [];
  items.forEach((p, i) => {
    parts.push({ text: p.label, font: `500 9.5px ${FONT}`, color: theme.muted, gapAfter: 3 });
    parts.push({ text: p.value, font: `600 12px ${FONT}`, color: theme.text, gapAfter: i < items.length - 1 ? 10 : 0 });
  });
  let total = 0;
  const widths = parts.map((p) => {
    ctx.font = p.font;
    const w = ctx.measureText(p.text).width;
    total += w + p.gapAfter;
    return w;
  });
  let x = CX - total / 2;
  parts.forEach((p, i) => {
    ctx.font = p.font;
    ctx.fillStyle = p.color;
    ctx.fillText(p.text, x, y + 0.5);
    x += widths[i] + p.gapAfter;
  });
  ctx.restore();
}

function progressArc(ctx: CanvasRenderingContext2D, radius: number, lw: number, pct: number, color: string, glow = 0.1) {
  const p = Math.max(0, Math.min(100, pct));
  if (p <= 0) return;
  const start = -Math.PI / 2;
  const end = start + Math.PI * 2 * (p / 100);
  drawGlowArc(ctx, radius, start, end, color, lw, { glow });
}

function drawSweep(ctx: CanvasRenderingContext2D, radius: number, lw: number, color: string, t: number, sweep = 1.55) {
  const rot = (t / 1400) * Math.PI * 2;
  drawGlowArc(ctx, radius, rot, rot + sweep, color, lw, { glow: 0.12 });
}

// ------------------------------------------------------------------ reaction FX
// Mirrors the firmware's integrated vector reactions (src/display/ui.cpp).

const DEG = Math.PI / 180;
const TWO_PI = Math.PI * 2;

function smooth01(u: number) {
  if (u <= 0) return 0;
  if (u >= 1) return 1;
  return u * u * (3 - 2 * u);
}

function fxArc(
  ctx: CanvasRenderingContext2D,
  radius: number,
  startDeg: number,
  spanDeg: number,
  width: number,
  color: string,
  alpha = 1,
  round = true,
) {
  if (spanDeg <= 0.1 || alpha <= 0 || width <= 0) return;
  ctx.save();
  ctx.lineCap = round ? 'round' : 'butt';
  ctx.beginPath();
  ctx.arc(CX, CY, radius, startDeg * DEG, (startDeg + spanDeg) * DEG);
  ctx.lineWidth = width;
  ctx.strokeStyle = rgba(color, Math.min(1, alpha));
  ctx.stroke();
  ctx.restore();
}

function glyphLine(
  ctx: CanvasRenderingContext2D,
  x1: number,
  y1: number,
  x2: number,
  y2: number,
  width: number,
  color: string,
  alpha: number,
  round = true,
) {
  if (alpha <= 0) return;
  ctx.save();
  ctx.lineCap = round ? 'round' : 'butt';
  ctx.beginPath();
  ctx.moveTo(x1, y1);
  ctx.lineTo(x2, y2);
  ctx.lineWidth = width;
  ctx.strokeStyle = rgba(color, Math.min(1, alpha));
  ctx.stroke();
  ctx.restore();
}

function glyphArc(
  ctx: CanvasRenderingContext2D,
  cx: number,
  cy: number,
  r: number,
  startDeg: number,
  spanDeg: number,
  width: number,
  color: string,
  alpha: number,
  round = true,
) {
  if (alpha <= 0 || spanDeg <= 0.1) return;
  ctx.save();
  ctx.lineCap = round ? 'round' : 'butt';
  ctx.beginPath();
  ctx.arc(cx, cy, r, startDeg * DEG, (startDeg + spanDeg) * DEG);
  ctx.lineWidth = width;
  ctx.strokeStyle = rgba(color, Math.min(1, alpha));
  ctx.stroke();
  ctx.restore();
}

function glyphDot(ctx: CanvasRenderingContext2D, cx: number, cy: number, r: number, color: string, alpha: number) {
  if (alpha <= 0 || r <= 0) return;
  ctx.save();
  ctx.beginPath();
  ctx.arc(cx, cy, r, 0, TWO_PI);
  ctx.fillStyle = rgba(color, Math.min(1, alpha));
  ctx.fill();
  ctx.restore();
}

function glyphTri(
  ctx: CanvasRenderingContext2D,
  x1: number,
  y1: number,
  x2: number,
  y2: number,
  x3: number,
  y3: number,
  color: string,
  alpha: number,
) {
  if (alpha <= 0) return;
  ctx.save();
  ctx.beginPath();
  ctx.moveTo(x1, y1);
  ctx.lineTo(x2, y2);
  ctx.lineTo(x3, y3);
  ctx.closePath();
  ctx.fillStyle = rgba(color, alpha > 1 ? 1 : alpha);
  ctx.fill();
  ctx.restore();
}

/** Rising wavy heat line (matches fxWave in ui.cpp). */
function glyphWave(
  ctx: CanvasRenderingContext2D,
  x0: number,
  yTop: number,
  yBottom: number,
  amp: number,
  wavelength: number,
  timePhase: number,
  width: number,
  color: string,
  alphaBottom: number,
  alphaTop: number,
) {
  const k = TWO_PI / wavelength;
  const span = yBottom - yTop;
  let xPrev = x0 + amp * Math.sin(k * yBottom + timePhase);
  let yPrev = yBottom;
  for (let y = yBottom - 2; y >= yTop - 0.01; y -= 2) {
    const x = x0 + amp * Math.sin(k * y + timePhase);
    const u = span > 0 ? (yBottom - y) / span : 0;
    glyphLine(ctx, xPrev, yPrev, x, y, width, color, alphaBottom + (alphaTop - alphaBottom) * u, true);
    xPrev = x;
    yPrev = y;
  }
}

function drawReactionRing(ctx: CanvasRenderingContext2D, reaction: string, theme: ThemeColors, t: number) {
  const s = t / 1000;
  const A = (start: number, span: number, color: string, alpha = 1, width = 10, radius = 98) =>
    fxArc(ctx, radius, start, span, width, color, alpha);

  switch (reaction) {
    case 'heating_nozzle': {
      A(0, 360, theme.warning, 18 / 255, 24);
      const base = s * 60;
      const alphas = [235 / 255, 180 / 255, 125 / 255];
      for (let i = 0; i < 3; i++) {
        const center = base + i * 120;
        const span = 44 + 10 * Math.sin(TWO_PI * (s / 1.2 - i * 0.12));
        A(center - span / 2, span, theme.warning, alphas[i]);
      }
      break;
    }
    case 'heating_bed': {
      const theta = 55 + 25 * Math.sin((TWO_PI * s) / 2);
      A(90 - theta, theta * 2, theme.warning, 20 / 255, 24);
      A(90 - theta, theta * 2, theme.warning, 235 / 255);
      const theta2 = theta * 0.62;
      A(90 - theta2, theta2 * 2, theme.warning, 165 / 255, 3, 84);
      break;
    }
    case 'homing': {
      const headEnd = s * (360 / 1.2);
      A(headEnd - 84, 46, theme.accent2, 105 / 255);
      A(headEnd - 38, 38, theme.accent, 1);
      break;
    }
    case 'bed_leveling': {
      const phase = ((s / 1.9) % 1 + 1) % 1;
      for (let j = 0; j < 8; j++) {
        const a = (-90 + j * 45) * DEG;
        const w = 0.5 + 0.5 * Math.cos(TWO_PI * (phase - j / 8));
        const hi = w * w * w;
        glyphDot(
          ctx,
          CX + Math.cos(a) * 98,
          CY + Math.sin(a) * 98,
          4,
          hi > 0.55 ? theme.accent2 : theme.accent,
          (55 + 200 * hi) / 255,
        );
      }
      break;
    }
    case 'nozzle_cleaning': {
      const center = 270 + 75 * Math.sin((TWO_PI * s) / 1.7);
      A(center - 48, 96, theme.accent2, 85 / 255);
      A(center - 28, 56, theme.accent, 22 / 255, 24);
      A(center - 28, 56, theme.accent, 1);
      break;
    }
    case 'calibrating': {
      A(-s * 112.5, 90, theme.accent2, 130 / 255, 3, 84);
      A(s * 150, 74, theme.accent, 240 / 255);
      A(-s * 225 - 19, 38, theme.accent2, 205 / 255);
      break;
    }
    case 'filament_change': {
      const base = s * 90;
      const sw = 0.5 + 0.5 * Math.sin((TWO_PI * s) / 1.8);
      A(base, 45 + 35 * sw, theme.accent, 245 / 255);
      A(base + 180, 45 + 35 * (1 - sw), theme.accent2, 225 / 255);
      break;
    }
    case 'filament_load':
    case 'filament_unload': {
      const load = reaction === 'filament_load';
      const col = load ? theme.accent : theme.accent2;
      const b = (load ? 1 : -1) * s * 160;
      const trailStart = load ? b - 16 : b + 28;
      A(trailStart, 16, col, 85 / 255);
      A(trailStart + 180, 16, col, 85 / 255);
      A(b, 28, col, 245 / 255);
      A(b + 180, 28, col, 245 / 255);
      break;
    }
    case 'cooling_chamber': {
      A(0, 360, theme.accent2, 14 / 255, 24);
      const base = s * 112.5;
      for (let i = 0; i < 4; i++) A(base + i * 90 - 27, 54, theme.accent2, 215 / 255);
      A(-s * 90, 100, theme.accent2, 120 / 255, 3, 84);
      break;
    }
    case 'prepare':
    default: {
      const start = s * (360 / 1.4);
      A(start, 64, theme.accent, 24 / 255, 24);
      A(start, 64, theme.accent, 1);
      break;
    }
  }
}

function drawReactionGlyph(ctx: CanvasRenderingContext2D, reaction: string, theme: ThemeColors, t: number) {
  const s = t / 1000;
  ctx.save();
  ctx.beginPath();
  ctx.rect(40, 146, 160, 24);
  ctx.clip();

  if (reaction === 'prepare') {
    const xs = [106, 120, 134];
    for (let i = 0; i < 3; i++) {
      const ph = 0.5 + 0.5 * Math.sin(TWO_PI * (s * 1.4 - i * 0.18));
      glyphDot(ctx, xs[i], 158, 3, theme.accent, (55 + 200 * ph) / 255);
    }
    ctx.restore();
    return;
  }

  if (reaction === 'heating_nozzle') {
    glyphLine(ctx, 101, 151, 101, 162, 7, theme.muted, 70 / 255);
    glyphDot(ctx, 101, 162.5, 5.8, theme.muted, 70 / 255);
    const fill = 0.35 + 0.45 * (0.5 + 0.5 * Math.sin(TWO_PI * (s / 2 - 0.25)));
    const topY = 161.5 - 11 * fill;
    glyphLine(ctx, 101, topY, 101, 162, 3.4, theme.warning, 1);
    glyphDot(ctx, 101, 162.5, 3.6, theme.warning, 1);
    glyphDot(ctx, 101, topY, 2, theme.warning, 1);
    for (let i = 0; i < 3; i++) {
      glyphWave(ctx, 121 + i * 10, 149, 165, 2, 11, s * 5 + i * 0.9, 2, theme.warning, 215 / 255, 70 / 255);
    }
  } else if (reaction === 'heating_bed') {
    glyphLine(ctx, 92, 164, 148, 164, 3, theme.warning, 1);
    glyphLine(ctx, 100, 164, 100, 168, 2, theme.warning, 140 / 255);
    glyphLine(ctx, 140, 164, 140, 168, 2, theme.warning, 140 / 255);
    for (let i = 0; i < 3; i++) {
      glyphWave(ctx, 106 + i * 14, 148, 161, 2, 11, s * 4.5 + i * 0.8, 2, theme.warning, 215 / 255, 65 / 255);
    }
  } else if (reaction === 'homing') {
    glyphLine(ctx, 94, 158, 146, 158, 2, theme.muted, 75 / 255);
    glyphLine(ctx, 120, 147, 120, 169, 2, theme.muted, 75 / 255);
    glyphDot(ctx, 94, 158, 1.5, theme.muted, 120 / 255);
    glyphDot(ctx, 146, 158, 1.5, theme.muted, 120 / 255);
    glyphDot(ctx, 120, 147, 1.5, theme.muted, 120 / 255);
    glyphDot(ctx, 120, 169, 1.5, theme.muted, 120 / 255);
    const pulse = 0.5 + 0.5 * Math.sin((TWO_PI * s) / 0.8);
    glyphArc(ctx, 120, 158, 6, 0, 360, 2, theme.accent2, (80 + 110 * pulse) / 255);
    const u = ((s / 1.8) % 1 + 1) % 1;
    const k = u > 0.72 ? 1 : smooth01(u / 0.72);
    glyphDot(ctx, 102 + 18 * k, 158, 3, theme.accent, 1);
    glyphDot(ctx, 120, 168 - 10 * k, 3, theme.accent2, 1);
  } else if (reaction === 'bed_leveling') {
    const xs = [106, 120, 134];
    const ys = [151.5, 158, 164.5];
    const phase = ((s / 1.8) % 1 + 1) % 1;
    let k = 0;
    for (let r = 0; r < 3; r++) {
      for (let c = 0; c < 3; c++, k++) {
        const w = 0.5 + 0.5 * Math.cos(TWO_PI * (phase - k / 9));
        const hi = w * w * w;
        glyphDot(ctx, xs[c], ys[r], 2 + hi, hi > 0.55 ? theme.accent2 : theme.accent, (45 + 210 * hi) / 255);
      }
    }
  } else if (reaction === 'nozzle_cleaning') {
    glyphLine(ctx, 93, 165, 147, 165, 2, theme.muted, 80 / 255);
    const ph = (TWO_PI * s) / 1.7;
    const x = 120 + 22 * Math.sin(ph);
    const dir = Math.cos(ph);
    glyphLine(ctx, x, 149, x, 165, 4, theme.accent, 1);
    glyphDot(ctx, x, 165, 2.2, theme.accent, 1);
    glyphDot(ctx, x - dir * 6, 154, 1.4, theme.accent2, 140 / 255);
    glyphDot(ctx, x - dir * 11, 159, 1.1, theme.accent2, 80 / 255);
  } else if (reaction === 'calibrating') {
    const cx = 120;
    const cy = 161;
    glyphArc(ctx, cx, cy, 13, 180, 180, 2, theme.muted, 85 / 255);
    const needle = 270 + 65 * Math.sin((TWO_PI * s) / 1.4);
    glyphArc(ctx, cx, cy, 13, 180, needle - 180, 3, theme.accent, 230 / 255);
    glyphLine(ctx, cx, cy, cx + Math.cos(needle * DEG) * 11, cy + Math.sin(needle * DEG) * 11, 2, theme.accent, 1);
    glyphDot(ctx, cx, cy, 2.8, theme.accent2, 1);
  } else if (reaction === 'filament_change') {
    const cx = 120;
    const cy = 158;
    const r = 8.6;
    const base = s * 70;
    for (let i = 0; i < 2; i++) {
      const start = base + i * 180;
      const end = start + 100;
      const col = i === 0 ? theme.accent : theme.accent2;
      glyphArc(ctx, cx, cy, r, start, 100, 2, col, 240 / 255);
      const aEnd = end * DEG;
      const aTip = (end + 26) * DEG;
      glyphTri(
        ctx,
        cx + Math.cos(aTip) * r,
        cy + Math.sin(aTip) * r,
        cx + Math.cos(aEnd) * (r - 3),
        cy + Math.sin(aEnd) * (r - 3),
        cx + Math.cos(aEnd) * (r + 3),
        cy + Math.sin(aEnd) * (r + 3),
        col,
        250 / 255,
      );
    }
  } else if (reaction === 'filament_load' || reaction === 'filament_unload') {
    const load = reaction === 'filament_load';
    const col = load ? theme.accent : theme.accent2;
    glyphLine(ctx, 120, 151, 120, 165, 1, theme.muted, 55 / 255);
    const phase = (s * 20) % 21;
    for (let k = 0; k < 3; k++) {
      if (load) {
        const y0 = 147 + (((phase + k * 7) % 21) + 21) % 21;
        if (y0 <= 160) glyphLine(ctx, 120, y0, 120, y0 + 4, 4, col, 250 / 255);
      } else {
        const y0 = 152 + (((-phase + k * 7 + 42) % 21) + 21) % 21;
        if (y0 >= 152 && y0 <= 165) glyphLine(ctx, 120, y0, 120, y0 + 4, 4, col, 250 / 255);
      }
    }
    if (load) glyphTri(ctx, 120, 168.5, 115, 163, 125, 163, col, 1);
    else glyphTri(ctx, 120, 147.5, 115, 153, 125, 153, col, 1);
  } else if (reaction === 'cooling_chamber') {
    const cx = 120;
    const cy = 158;
    const base = s * 240;
    for (let i = 0; i < 3; i++) {
      const rad = (base + i * 120) * DEG;
      glyphLine(ctx, cx + Math.cos(rad) * 3, cy + Math.sin(rad) * 3, cx + Math.cos(rad) * 10, cy + Math.sin(rad) * 10, 3, theme.accent2, 235 / 255);
    }
    glyphDot(ctx, cx, cy, 2.6, theme.accent, 1);
  }
  ctx.restore();
}

function drawOrbit(ctx: CanvasRenderingContext2D, t: number, theme: ThemeColors) {
  const base = -Math.PI / 2 + (t / 2400) * Math.PI * 2;
  const dots = [
    { size: 3.0, alpha: 1, angle: 0 },
    { size: 2.1, alpha: 0.55, angle: -0.11 },
    { size: 1.4, alpha: 0.28, angle: -0.22 },
  ];
  ctx.save();
  for (const d of dots) {
    const a = base + d.angle;
    const x = CX + Math.cos(a) * 110.5;
    const y = CY + Math.sin(a) * 110.5;
    ctx.beginPath();
    ctx.arc(x, y, d.size, 0, Math.PI * 2);
    ctx.fillStyle = rgba(theme.accent2, d.alpha);
    if (d.angle === 0) {
      ctx.shadowColor = rgba(theme.accent2, 0.8);
      ctx.shadowBlur = 8;
    }
    ctx.fill();
    ctx.shadowBlur = 0;
  }
  ctx.restore();
}

function drawValue(ctx: CanvasRenderingContext2D, value: string, x: number, y: number, size: number, color: string, percentSize: number, withPercent = true) {
  ctx.save();
  ctx.textBaseline = 'middle';
  setFont(ctx, size, 600);
  const numW = ctx.measureText(value).width;
  const pctW = withPercent ? percentSize * 0.62 : 0;
  const gap = withPercent ? 2 : 0;
  const total = numW + gap + pctW;
  const startX = x - total / 2;
  ctx.textAlign = 'left';
  ctx.fillStyle = color;
  ctx.fillText(value, startX, y);
  if (withPercent) {
    setFont(ctx, percentSize, 600);
    ctx.fillStyle = rgba(color, 0.8);
    ctx.fillText('%', startX + numW + gap, y + size * 0.16);
  }
  ctx.restore();
}

function drawPrintingLike(ctx: CanvasRenderingContext2D, m: ScreenModel, theme: ThemeColors, t: number) {
  const finished = m.state === 'finished';
  const paused = m.state === 'paused';
  const ringColor = paused ? theme.warning : finished ? theme.success : theme.accent;

  drawTrack(ctx, 98, 10, theme.track);
  progressArc(ctx, 98, 10, m.progress, ringColor, 0.1);
  if (m.state === 'printing') drawOrbit(ctx, t, theme);
  if (finished) {
    // gentle breathing glow around the completed ring
    const a = (40 + 16 * (0.5 + 0.5 * Math.sin(t / 650))) / 255;
    ctx.save();
    ctx.beginPath();
    ctx.arc(CX, CY, 98, 0, Math.PI * 2);
    ctx.lineWidth = 24;
    ctx.strokeStyle = rgba(ringColor, a);
    ctx.stroke();
    ctx.restore();
    // slow celebratory sparkles around the ring
    for (let i = 0; i < 3; i++) {
      const base = -Math.PI / 2 + (t / 7000) * 2 * Math.PI + (i === 0 ? 0 : i === 1 ? -0.15 : -0.3);
      const size = i === 0 ? 6 : i === 1 ? 4 : 3;
      const r = 110.5 + size / 2;
      const x = CX + Math.cos(base) * r;
      const y = CY + Math.sin(base) * r;
      const tw = 0.55 + 0.45 * (0.5 + 0.5 * Math.sin(t / 600 + i * 1.7));
      const baseAlpha = i === 0 ? 1 : i === 1 ? 150 / 255 : 85 / 255;
      ctx.save();
      ctx.beginPath();
      ctx.arc(x, y, size / 2, 0, Math.PI * 2);
      ctx.fillStyle = rgba(ringColor, baseAlpha * tw);
      ctx.fill();
      ctx.restore();
    }
  }
  if (paused) {
    const pulse = 0.5 + 0.5 * Math.sin(t / 700);
    const a = (24 + 30 * pulse) / 255;
    const p = Math.max(0, Math.min(100, m.progress));
    if (p > 0) {
      ctx.save();
      ctx.beginPath();
      ctx.arc(CX, CY, 98, -Math.PI / 2, -Math.PI / 2 + Math.PI * 2 * (p / 100));
      ctx.lineWidth = 24;
      ctx.strokeStyle = rgba(ringColor, a);
      ctx.stroke();
      ctx.restore();
    }
  }

  // Header: job name + "Plate N" below it, alternating every 5 s with a FaceBuddy
  // system error notice while one is active (mirrors the device).
  const showNotice = Boolean(m.notice) && Math.floor(t / 5000) % 2 === 1;
  if (showNotice) {
    drawText(ctx, m.notice!, CX, 63, { size: 10, color: theme.warning, maxWidth: 150 });
  } else if (m.showJob && m.job) {
    drawText(ctx, m.job, CX, 56, { size: 10, color: theme.muted, maxWidth: 150 });
    if (m.plate) drawText(ctx, m.plate, CX, 70, { size: 10, color: theme.accent, maxWidth: 136 });
  }
  const pulse = 0.7 + 0.3 * Math.sin(t / 380);
  const statusPulse = m.state === 'printing' ? pulse : paused ? 0.75 + 0.25 * Math.sin(t / 700) : finished ? 0.8 + 0.2 * Math.sin(t / 650) : 1;
  drawStatusRow(ctx, m.status, ringColor, 84, statusPulse);
  drawValue(ctx, String(m.progress), CX, 116, 44, finished ? theme.success : theme.text, 18);
  drawText(ctx, m.eta, CX, 148, { size: 12.5, color: finished ? theme.success : theme.text, maxWidth: 160 });
  drawText(ctx, m.layer, CX, 164, { size: 10, color: theme.muted, maxWidth: 150 });
  if (m.showTemps) {
    drawTempRow(
      ctx,
      [
        { label: 'Nozzle', value: m.nozzle },
        { label: 'Bed', value: m.bed },
      ],
      181,
      theme,
    );
  }
}

function drawPrepare(ctx: CanvasRenderingContext2D, m: ScreenModel, theme: ThemeColors, t: number) {
  drawTrack(ctx, 98, 10, theme.track);
  drawReactionRing(ctx, m.reaction, theme, t);
  if (m.showJob && m.job) drawText(ctx, m.job, CX, 63, { size: 10, color: theme.muted, maxWidth: 150 });
  drawStatusRow(ctx, m.status, theme.accent, 84, 0.7 + 0.3 * Math.sin(t / 380));
  drawText(ctx, m.title, CX, 115, { size: 16, color: theme.text, maxWidth: 162 });
  drawText(ctx, m.subtitle, CX, 136, { size: 10.5, color: theme.muted, maxWidth: 160 });
  drawReactionGlyph(ctx, m.reaction, theme, t);
  if (m.showTemps) {
    drawTempRow(
      ctx,
      [
        { label: 'Nozzle', value: m.nozzle },
        { label: 'Bed', value: m.bed },
      ],
      181,
      theme,
    );
  }
}

function drawError(ctx: CanvasRenderingContext2D, m: ScreenModel, theme: ThemeColors, t: number) {
  drawTrack(ctx, 98, 10, theme.track);
  // Double-beat "heartbeat" warning pulse (mirrors the firmware error view).
  const phase = ((t / 1600) % 1 + 1) % 1;
  const d1 = (phase - 0.12) / 0.055;
  const d2 = (phase - 0.3) / 0.07;
  const beat = Math.min(1, Math.exp(-d1 * d1) + 0.65 * Math.exp(-d2 * d2));
  const glowA = (4 + 24 * beat) / 255;
  const ringA = (95 + 160 * beat) / 255;
  ctx.save();
  ctx.beginPath();
  ctx.arc(CX, CY, 98, 0, Math.PI * 2);
  ctx.lineWidth = 24;
  ctx.strokeStyle = rgba(theme.danger, glowA);
  ctx.stroke();
  ctx.beginPath();
  ctx.arc(CX, CY, 98, 0, Math.PI * 2);
  ctx.lineWidth = 5;
  ctx.strokeStyle = rgba(theme.danger, ringA);
  ctx.shadowColor = rgba(theme.danger, 0.7 * beat);
  ctx.shadowBlur = 14 * beat;
  ctx.stroke();
  ctx.restore();

  if (m.showJob && m.job) drawText(ctx, m.job, CX, 63, { size: 10, color: theme.muted, maxWidth: 150 });
  drawStatusRow(ctx, m.status, theme.danger, 84, ringA);
  // Heading + wrapped error message (German HMS text, up to 3 lines) - mirrors
  // the firmware's error view layout.
  drawText(ctx, m.title, CX, 110, { size: 14, color: theme.text, maxWidth: 178 });
  drawWrappedText(ctx, m.subtitle, CX, 126, 150, 3, 10, theme.muted, 14);
}

function drawWrappedText(
  ctx: CanvasRenderingContext2D,
  str: string,
  x: number,
  topY: number,
  maxWidth: number,
  maxLines: number,
  size: number,
  color: string,
  lineHeight: number,
) {
  if (!str) return;
  ctx.save();
  setFont(ctx, size, 500);
  ctx.fillStyle = color;
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  const words = str.trim().split(/\s+/);
  const lines: string[] = [];
  let i = 0;
  while (i < words.length && lines.length < maxLines) {
    let cur = words[i++];
    while (i < words.length && ctx.measureText(`${cur} ${words[i]}`).width <= maxWidth) {
      cur += ` ${words[i++]}`;
    }
    if (lines.length === maxLines - 1 && i < words.length) {
      let t = `${cur} ${words[i]}`;
      while (t.length > 1 && ctx.measureText(`${t}…`).width > maxWidth) t = t.slice(0, -1);
      cur = `${t.trimEnd()}…`;
      i = words.length;
    }
    lines.push(cur);
  }
  lines.forEach((ln, idx) => ctx.fillText(ln, x, topY + size / 2 + idx * lineHeight));
  ctx.restore();
}

function drawIdle(ctx: CanvasRenderingContext2D, m: ScreenModel, theme: ThemeColors, t: number) {
  // thin outer ring with a calm accent highlight on top
  drawTrack(ctx, 104, 2, theme.track);
  const top = -Math.PI / 2;
  const pulse = 0.65 + 0.35 * Math.sin(t / 900);
  drawGlowArc(ctx, 104, top - 0.55, top + 0.55, theme.accent, 2.5, { glow: 0.0, alpha: pulse, blur: 10 });

  drawText(ctx, m.printerName, CX, 56, { size: 10, color: theme.muted, spacing: 1.5, maxWidth: 158 });

  if (m.showClock && m.clock) {
    drawText(ctx, m.clock, CX, 103, { size: 44, color: theme.text, maxWidth: 190 });
    drawText(ctx, m.date, CX, 140, { size: 11, color: theme.muted });
  } else {
    drawText(ctx, 'Ready', CX, 102, { size: 30, color: theme.text });
    drawText(ctx, 'Waiting for a print', CX, 136, { size: 10.5, color: theme.muted });
  }

  drawStatusRow(ctx, m.status, theme.success, 165, 0.8 + 0.2 * Math.sin(t / 900));
  if (m.showTemps) {
    drawTempRow(
      ctx,
      [
        { label: 'Nozzle', value: m.nozzle },
        { label: 'Bed', value: m.bed },
      ],
      187,
      theme,
    );
  }
}

function drawSpinnerState(
  ctx: CanvasRenderingContext2D,
  m: ScreenModel,
  theme: ThemeColors,
  t: number,
  o: { radius: number; centerY: number; lineWidth: number; eyebrowY?: number; footerY?: number; titleY?: number; subtitleY?: number},
) {
  const tone = toneColor(m.statusTone, theme);
  const color = m.statusTone === 'danger' ? theme.danger : theme.accent;
  drawTrack(ctx, o.radius, o.lineWidth, theme.track);
  if (m.busy) {
    const rot = (t / 1400) * Math.PI * 2;
    ctx.save();
    ctx.translate(0, o.centerY - CY);
    drawSweep(ctx, o.radius, o.lineWidth, color, t, 1.6);
    void rot;
    ctx.restore();
  } else {
    // static alert arc at the top
    const a = 0.55 + 0.3 * Math.sin(t / 360);
    ctx.save();
    ctx.translate(0, o.centerY - CY);
    drawGlowArc(ctx, o.radius, -Math.PI / 2 - 0.7, -Math.PI / 2 + 0.7, color, o.lineWidth, { glow: 0, alpha: a, blur: 12 });
    ctx.restore();
  }
  if (m.status) drawStatusRow(ctx, m.status, tone, o.eyebrowY ?? 38, m.busy ? 0.75 + 0.25 * Math.sin(t / 380) : 1);
  drawText(ctx, m.title, CX, o.titleY ?? 110, { size: 16, color: m.statusTone === 'danger' ? theme.text : theme.text, maxWidth: o.radius * 1.62 });
  drawText(ctx, m.subtitle, CX, o.subtitleY ?? 130, { size: 9.5, color: theme.muted, maxWidth: o.radius * 1.6 });
  drawText(ctx, m.footer, CX, o.footerY ?? 198, { size: 10, color: theme.muted, maxWidth: 156 });
}

function drawQrSetup(ctx: CanvasRenderingContext2D, m: ScreenModel, theme: ThemeColors, t: number) {
  drawStatusRow(ctx, m.status, theme.accent, 36, 0.8 + 0.2 * Math.sin(t / 900));
  const plate = 108;
  const px = CX - plate / 2;
  const py = 56;
  ctx.save();
  ctx.shadowColor = rgba(theme.accent, 0.25);
  ctx.shadowBlur = 18;
  ctx.fillStyle = '#F5F8F7';
  ctx.beginPath();
  ctx.roundRect(px, py, plate, plate, 14);
  ctx.fill();
  ctx.restore();

  const rows = m.qr ?? [];
  const n = rows.length;
  if (n > 0) {
    const mod = Math.max(1, Math.floor(84 / n));
    const size = mod * n;
    const ox = CX - size / 2;
    const oy = py + plate / 2 - size / 2;
    ctx.fillStyle = '#0B1411';
    for (let r = 0; r < n; r++) {
      const row = rows[r];
      let c = 0;
      while (c < n) {
        if (row.charCodeAt(c) === 49) {
          let run = 1;
          while (c + run < n && row.charCodeAt(c + run) === 49) run++;
          ctx.fillRect(Math.round(ox + c * mod), Math.round(oy + r * mod), run * mod, mod);
          c += run;
        } else {
          c++;
        }
      }
    }
  }
  drawText(ctx, m.subtitle, CX, 176, { size: 9, color: theme.muted, maxWidth: 166 });
  drawText(ctx, m.footer, CX, 192, { size: 13, color: theme.accent, maxWidth: 136 });
}

function drawOta(ctx: CanvasRenderingContext2D, m: ScreenModel, theme: ThemeColors, t: number) {
  drawStatusRow(ctx, m.status, theme.accent, 38, 0.75 + 0.25 * Math.sin(t / 380));
  drawTrack(ctx, 64, 8, theme.track);
  progressArc(ctx, 64, 8, m.otaProgress, theme.accent, 0.12);
  drawValue(ctx, String(Math.round(m.otaProgress)), CX, 116, 28, theme.text, 13);
  drawText(ctx, m.footer, CX, 198, { size: 10, color: theme.warning, maxWidth: 150 });
}

function drawBoot(ctx: CanvasRenderingContext2D, m: ScreenModel, theme: ThemeColors, t: number) {
  const oy = 96;
  ctx.save();
  ctx.translate(0, oy - CY);
  drawTrack(ctx, 44, 4, theme.track);
  drawSweep(ctx, 44, 4, theme.accent, t, 1.6);
  ctx.restore();
  if (logoImage) {
    const lw = 60;
    const lh = (lw * logoImage.height) / logoImage.width;
    ctx.drawImage(logoImage, CX - lw / 2, oy - lh / 2, lw, lh);
  }
  drawText(ctx, m.title, CX, 158, { size: 16, color: theme.text, spacing: 0.2 });
  drawText(ctx, m.subtitle, CX, 175, { size: 9.5, color: theme.accent, spacing: 2.6 });
  drawText(ctx, m.footer, CX, 199, { size: 9, color: theme.muted });
}

function drawSleep(ctx: CanvasRenderingContext2D, m: ScreenModel, theme: ThemeColors) {
  drawText(ctx, m.clock, CX, 111, { size: 42, color: rgba(theme.text, 0.78) });
  drawText(ctx, m.date, CX, 143, { size: 10, color: rgba(theme.muted, 0.8) });
}

/**
 * Draws the full 240x240 round display content into ctx. The caller must have
 * scaled ctx so that 1 unit == 1 logical display pixel.
 * `thumb` is the current print-job preview image and `cam` the latest live
 * camera still; both are drawn inside the progress ring only (~75 % opacity,
 * clipped to the ring's inner radius; mirrors the 200x200 RGB565A8 buffers on
 * the device).  In the printing states they alternate every 5 seconds, like on
 * the device.
 */
export function drawRoundDisplay(
  ctx: CanvasRenderingContext2D,
  model: ScreenModel,
  theme: ThemeColors,
  timeMs: number,
  thumb?: HTMLImageElement | null,
  cam?: HTMLImageElement | null,
) {
  drawBackdrop(ctx, theme);
  const printLike = model.state === 'printing' || model.state === 'paused' || model.state === 'finished';
  if (printLike) {
    // Mirror the device: alternate only while both images exist; without a
    // valid job thumbnail stay on the live camera continuously.
    const useCam = Boolean(cam) && (!thumb || Math.floor(timeMs / 5000) % 2 === 1);
    const bg = useCam ? cam : thumb;
    if (bg) {
      ctx.save();
      ctx.beginPath();
      ctx.arc(CX, CY, 93, 0, Math.PI * 2); // inner edge of the progress ring (r 98 +/- 5)
      ctx.clip();
      ctx.globalAlpha = 192 / 255; // ~75 % opacity, same as the device
      ctx.drawImage(bg, CX - 100, CY - 100, 200, 200);
      ctx.restore();
    }
  }
  switch (model.state) {
    case 'printing':
    case 'paused':
    case 'finished':
      drawPrintingLike(ctx, model, theme, timeMs);
      break;
    case 'prepare':
      drawPrepare(ctx, model, theme, timeMs);
      break;
    case 'error':
      drawError(ctx, model, theme, timeMs);
      break;
    case 'idle':
      drawIdle(ctx, model, theme, timeMs);
      break;
    case 'setup':
      drawQrSetup(ctx, model, theme, timeMs);
      break;
    case 'ota':
      drawOta(ctx, model, theme, timeMs);
      break;
    case 'boot':
      drawBoot(ctx, model, theme, timeMs);
      break;
    case 'sleep':
      drawSleep(ctx, model, theme);
      break;
    case 'no_printer':
      drawSpinnerState(ctx, model, theme, timeMs, {
        radius: 70,
        centerY: 114,
        lineWidth: 2,
        eyebrowY: 38,
        titleY: 108,
        subtitleY: 128,
        footerY: 189,
      });
      // footer is the URL: draw it in accent
      break;
    case 'wifi_connecting':
    case 'printer_connecting':
    default:
      drawSpinnerState(ctx, model, theme, timeMs, { radius: 64, centerY: 116, lineWidth: 7, eyebrowY: 38, titleY: 110, subtitleY: 130, footerY: 198 });
      break;
  }
  // accent footer for no_printer is drawn over the default muted line
  if (model.state === 'no_printer') {
    drawText(ctx, model.footer, CX, 189, { size: 12.5, color: theme.accent, maxWidth: 150 });
  }
}
