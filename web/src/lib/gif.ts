import { uiSpec } from '../generated/uiSpec';
import { formatBytes } from './format';

export interface GifInfo {
  width: number;
  height: number;
  frames: number;
  size: number;
}

export interface GifValidation {
  ok: boolean;
  error?: string;
  info?: GifInfo;
}

const GIF_LIMITS = uiSpec.gif;

/**
 * Reads the GIF header directly (GIF87a/GIF89a, logical screen descriptor).
 * Frame count is counted best-effort by scanning for image separators.
 */
export async function inspectGif(file: Blob, otherBytesUsed = 0): Promise<GifValidation> {
  if (file.size === 0) return { ok: false, error: 'Die Datei ist leer.' };
  if (file.size > GIF_LIMITS.maxFileBytes) {
    return {
      ok: false,
      error: `Das GIF ist ${formatBytes(file.size)} groß. Erlaubt sind maximal ${formatBytes(GIF_LIMITS.maxFileBytes)} pro Datei.`,
    };
  }
  const head = new Uint8Array(await file.slice(0, 10).arrayBuffer());
  const sig = String.fromCharCode(...head.slice(0, 6));
  if (sig !== 'GIF87a' && sig !== 'GIF89a') {
    return { ok: false, error: 'Das ist keine GIF-Datei (GIF87a/GIF89a erwartet).' };
  }
  const width = head[6] | (head[7] << 8);
  const height = head[8] | (head[9] << 8);
  if (width > GIF_LIMITS.maxWidth || height > GIF_LIMITS.maxHeight) {
    return {
      ok: false,
      error: `Das GIF ist ${width} × ${height} px groß. Das Display hat nur ${GIF_LIMITS.maxWidth} × ${GIF_LIMITS.maxHeight} px.`,
    };
  }
  const usedAfterReplace = otherBytesUsed + file.size;
  if (usedAfterReplace > GIF_LIMITS.totalBytes) {
    const free = Math.max(0, GIF_LIMITS.totalBytes - otherBytesUsed);
    return {
      ok: false,
      error: `Nicht genug Speicher: Das GIF benötigt ${formatBytes(file.size)}, frei sind noch ${formatBytes(free)} (Gesamtbudget ${formatBytes(GIF_LIMITS.totalBytes)}).`,
    };
  }
  let frames = 0;
  try {
    const buf = new Uint8Array(await file.arrayBuffer());
    for (let i = 0; i < buf.length - 1; i++) {
      if (buf[i] === 0x21 && buf[i + 1] === 0xf9) frames++;
    }
  } catch {
    frames = 0;
  }
  return { ok: true, info: { width, height, frames: frames || 1, size: file.size } };
}

export function gifLimits() {
  return GIF_LIMITS;
}
