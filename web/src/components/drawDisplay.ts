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
    const a = 0.16 + 0.08 * Math.sin(t / 650);
    ctx.save();
    ctx.beginPath();
    ctx.arc(CX, CY, 98, 0, Math.PI * 2);
    ctx.lineWidth = 24;
    ctx.strokeStyle = rgba(ringColor, a);
    ctx.stroke();
    ctx.restore();
  }

  // Header: job name + "Plate N" below it, alternating every 5 s with a Knomi
  // system error notice while one is active (mirrors the device).
  const showNotice = Boolean(m.notice) && Math.floor(t / 5000) % 2 === 1;
  if (showNotice) {
    drawText(ctx, m.notice!, CX, 63, { size: 10, color: theme.warning, maxWidth: 150 });
  } else if (m.showJob && m.job) {
    drawText(ctx, m.job, CX, 56, { size: 10, color: theme.muted, maxWidth: 150 });
    if (m.plate) drawText(ctx, m.plate, CX, 70, { size: 10, color: theme.accent, maxWidth: 136 });
  }
  const pulse = 0.7 + 0.3 * Math.sin(t / 380);
  drawStatusRow(ctx, m.status, ringColor, 84, m.state === 'printing' ? pulse : finished ? 0.8 + 0.2 * Math.sin(t / 650) : 1);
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
  drawSweep(ctx, 98, 10, theme.accent, t);
  if (m.showJob && m.job) drawText(ctx, m.job, CX, 63, { size: 10, color: theme.muted, maxWidth: 150 });
  drawStatusRow(ctx, m.status, theme.accent, 84, 0.7 + 0.3 * Math.sin(t / 380));
  drawText(ctx, m.title, CX, 115, { size: 16, color: theme.text, maxWidth: 162 });
  drawText(ctx, m.subtitle, CX, 136, { size: 10.5, color: theme.muted, maxWidth: 160 });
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
  const a = 0.55 + 0.3 * Math.sin(t / 360);
  ctx.save();
  ctx.beginPath();
  ctx.arc(CX, CY, 98, -Math.PI / 2, -Math.PI / 2 + Math.PI * 2);
  ctx.lineWidth = 5;
  ctx.strokeStyle = rgba(theme.danger, a);
  ctx.shadowColor = rgba(theme.danger, 0.7);
  ctx.shadowBlur = 14;
  ctx.stroke();
  ctx.restore();

  if (m.showJob && m.job) drawText(ctx, m.job, CX, 63, { size: 10, color: theme.muted, maxWidth: 150 });
  drawStatusRow(ctx, m.status, theme.danger, 84, a);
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
