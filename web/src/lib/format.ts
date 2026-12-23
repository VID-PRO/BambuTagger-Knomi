import { uiSpec } from '../generated/uiSpec';

/** Formatting helpers that deliberately mirror the firmware's C++ formatters. */

export function formatEta(minutes: number): string {
  const m = Math.max(0, Math.round(minutes));
  if (m < 1) return 'under 1m left';
  if (m < 60) return `${m}m left`;
  const h = Math.floor(m / 60);
  const rest = m % 60;
  return rest === 0 ? `${h}h left` : `${h}h ${rest}m left`;
}

export function formatDuration(minutes: number): string {
  const m = Math.max(0, Math.round(minutes));
  if (m < 60) return `${m} min`;
  const h = Math.floor(m / 60);
  const rest = m % 60;
  return rest === 0 ? `${h} h` : `${h} h ${rest} min`;
}

export function formatTemp(value: number): string {
  if (!Number.isFinite(value)) return '–';
  return `${Math.round(value)}°`;
}

export function formatTempPrecise(value: number): string {
  if (!Number.isFinite(value)) return '–';
  return `${(Math.round(value * 10) / 10).toFixed(1)} °C`;
}

export function formatBytes(bytes: number): string {
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
}

export function formatUptime(sec: number): string {
  const s = Math.max(0, Math.floor(sec));
  const d = Math.floor(s / 86400);
  const h = Math.floor((s % 86400) / 3600);
  const m = Math.floor((s % 3600) / 60);
  if (d > 0) return `${d} T ${h} Std`;
  if (h > 0) return `${h} Std ${m} Min`;
  return `${m} Min ${s % 60} Sek`;
}

export function formatClock(now: Date, tzOffsetMin: number, use24h: boolean): { clock: string; date: string } {
  const shifted = new Date(now.getTime() + tzOffsetMin * 60_000);
  const h24 = shifted.getUTCHours();
  const min = String(shifted.getUTCMinutes()).padStart(2, '0');
  let clock: string;
  if (use24h) {
    clock = `${String(h24).padStart(2, '0')}:${min}`;
  } else {
    const h12 = h24 % 12 === 0 ? 12 : h24 % 12;
    clock = `${h12}:${min} ${h24 < 12 ? 'AM' : 'PM'}`;
  }
  const days = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'];
  const months = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
  const date = `${days[shifted.getUTCDay()]}, ${shifted.getUTCDate()} ${months[shifted.getUTCMonth()]}`;
  return { clock, date };
}

export function relativeAge(seconds: number): string {
  if (seconds < 2) return 'gerade eben';
  if (seconds < 60) return `vor ${Math.round(seconds)} Sek`;
  const m = Math.floor(seconds / 60);
  if (m < 60) return `vor ${m} Min`;
  return `vor ${Math.floor(m / 60)} Std`;
}

export function stateLabelDe(state: string): string {
  switch (state) {
    case 'IDLE':
      return 'Bereit';
    case 'PREPARE':
      return 'Vorbereitung';
    case 'RUNNING':
      return 'Druckt';
    case 'PAUSE':
      return 'Pausiert';
    case 'FINISH':
      return 'Fertig';
    case 'FAILED':
      return 'Fehlgeschlagen';
    default:
      return state || 'Unbekannt';
  }
}

const REACTION_LABELS: Record<string, string> = Object.fromEntries(uiSpec.reactions.map((r) => [r.id, r.de]));

/** German label for a reaction slot (e.g. "heating_nozzle" -> "Düse heizen"). */
export function reactionLabelDe(reaction: string, fallback?: string): string {
  return REACTION_LABELS[reaction] ?? fallback ?? reaction;
}

export function stateTone(state: string): 'idle' | 'running' | 'pause' | 'finish' | 'failed' | 'prepare' | 'unknown' {
  switch (state) {
    case 'IDLE':
      return 'idle';
    case 'RUNNING':
      return 'running';
    case 'PAUSE':
      return 'pause';
    case 'FINISH':
      return 'finish';
    case 'FAILED':
      return 'failed';
    case 'PREPARE':
      return 'prepare';
    default:
      return 'unknown';
  }
}

export const PREVIEW_STATE_LABELS: Record<string, string> = {
  printing: 'Druckt',
  paused: 'Pausiert',
  prepare: 'Vorbereitung',
  heating_nozzle: 'Düse heizt',
  heating_bed: 'Bett heizt',
  idle: 'Bereit',
  finished: 'Fertig',
  failed: 'Fehler',
  printer_connecting: 'Verbinden',
  setup: 'Einrichtung',
  ota: 'Update',
  boot: 'Start',
  no_printer: 'Kein Drucker',
  wifi_connecting: 'WLAN',
};

export const STAGE_OPTIONS: { stgCur: number; label: string }[] = [
  { stgCur: 0, label: 'Vorbereitung (allgemein)' },
  { stgCur: 7, label: 'Düse heizen' },
  { stgCur: 2, label: 'Druckbett heizen' },
  { stgCur: 13, label: 'Referenzieren' },
  { stgCur: 1, label: 'Druckbett nivellieren' },
  { stgCur: 14, label: 'Düse reinigen' },
  { stgCur: 8, label: 'Kalibrierung' },
  { stgCur: 4, label: 'Filamentwechsel' },
  { stgCur: 22, label: 'Filament entladen' },
  { stgCur: 24, label: 'Filament laden' },
  { stgCur: 29, label: 'Kammer kühlen' },
];
