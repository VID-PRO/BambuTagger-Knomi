import { describe, expect, it } from 'vitest';
import { formatBytes, formatClock, formatEta, formatTemp } from '../format';
import { inspectGif } from '../gif';
import { buildScreenModel, demoPrinterFor, resolveReaction, wifiQrPayload } from '../screen';
import type { DisplayConfig, PrinterLive } from '../types';

const display: DisplayConfig = {
  theme: 'mint',
  accentOverride: '',
  brightness: 85,
  dimAfterSec: 120,
  rotation: 0,
  showClock: true,
  use24h: true,
  showTemps: true,
  showJob: true,
  tzOffsetMin: 60,
  reactionMode: 'alternate',
  reactionSeconds: 10,
};

function gifBlob(width: number, height: number, totalBytes = 64): Blob {
  const bytes = new Uint8Array(totalBytes);
  bytes.set([0x47, 0x49, 0x46, 0x38, 0x39, 0x61]); // GIF89a
  bytes[6] = width & 0xff;
  bytes[7] = (width >> 8) & 0xff;
  bytes[8] = height & 0xff;
  bytes[9] = (height >> 8) & 0xff;
  return new Blob([bytes], { type: 'image/gif' });
}

describe('format helpers', () => {
  it('formats remaining time like the firmware', () => {
    expect(formatEta(84)).toBe('1h 24m left');
    expect(formatEta(45)).toBe('45m left');
    expect(formatEta(0)).toBe('under 1m left');
    expect(formatEta(120)).toBe('2h left');
  });

  it('formats temperatures and byte sizes', () => {
    expect(formatTemp(219.6)).toBe('220°');
    expect(formatTemp(59.8)).toBe('60°');
    expect(formatBytes(1572864)).toBe('1.50 MB');
    expect(formatBytes(2048)).toBe('2.0 KB');
  });

  it('formats local clock and date with timezone offset', () => {
    const utc = new Date(Date.UTC(2026, 11, 18, 13, 32));
    expect(formatClock(utc, 60, true)).toEqual({ clock: '14:32', date: 'Fri, 18 Dec' });
    expect(formatClock(utc, 60, false).clock).toBe('2:32 PM');
    expect(formatClock(utc, -300, true).clock).toBe('08:32');
  });
});

describe('reaction resolution', () => {
  it('maps gcode states to reaction slots', () => {
    expect(resolveReaction(demoPrinterFor('printing'))).toBe('printing');
    expect(resolveReaction(demoPrinterFor('paused'))).toBe('paused');
    expect(resolveReaction(demoPrinterFor('finished'))).toBe('finished');
    expect(resolveReaction(demoPrinterFor('failed'))).toBe('failed');
    expect(resolveReaction(demoPrinterFor('idle'))).toBe('idle');
  });

  it('maps preparation stages to their slots', () => {
    expect(resolveReaction(demoPrinterFor('prepare'))).toBe('prepare');
    expect(resolveReaction(demoPrinterFor('heating_nozzle'))).toBe('heating_nozzle');
    expect(resolveReaction(demoPrinterFor('heating_bed'))).toBe('heating_bed');
    expect(resolveReaction(demoPrinterFor('homing'))).toBe('homing');
    expect(resolveReaction(demoPrinterFor('bed_leveling'))).toBe('bed_leveling');
    expect(resolveReaction(demoPrinterFor('nozzle_cleaning'))).toBe('nozzle_cleaning');
    expect(resolveReaction(demoPrinterFor('calibrating'))).toBe('calibrating');
    expect(resolveReaction(demoPrinterFor('filament_change'))).toBe('filament_change');
    expect(resolveReaction(demoPrinterFor('filament_unload'))).toBe('filament_unload');
    expect(resolveReaction(demoPrinterFor('filament_load'))).toBe('filament_load');
    expect(resolveReaction(demoPrinterFor('cooling_chamber'))).toBe('cooling_chamber');
  });

  it('falls back to heating slots when a target is far above the current temperature', () => {
    const p: PrinterLive = { ...demoPrinterFor('printing'), state: 'PREPARE', stgCur: 0, nozzle: 100, nozzleTarget: 220, bed: 30, bedTarget: 60 };
    expect(resolveReaction(p)).toBe('heating_nozzle');
    const q: PrinterLive = { ...p, nozzle: 220, bed: 30, bedTarget: 60 };
    expect(resolveReaction(q)).toBe('heating_bed');
  });

  it('maps preparation stages while gcode_state is RUNNING (P2S behavior)', () => {
    const p = demoPrinterFor('printing');
    expect(resolveReaction({ ...p, stgCur: 14 })).toBe('nozzle_cleaning');
    expect(resolveReaction({ ...p, stgCur: 1 })).toBe('bed_leveling');
    expect(resolveReaction({ ...p, stgCur: 2 })).toBe('heating_bed');
    expect(resolveReaction({ ...p, stgCur: 7 })).toBe('heating_nozzle');
    expect(resolveReaction({ ...p, stgCur: 4 })).toBe('filament_change');
    expect(resolveReaction({ ...p, stgCur: 0 })).toBe('printing');
    // Generic preparation stage is only shown before the first layer.
    expect(resolveReaction({ ...p, stgCur: 11, progress: 0, layerCur: 0 })).toBe('prepare');
    expect(resolveReaction({ ...p, stgCur: 11 })).toBe('printing');
  });

  it('prefers heating over calibration/prep stages while heaters are warming up', () => {
    const heating = { ...demoPrinterFor('printing'), state: 'RUNNING', stgCur: 8, nozzle: 120, nozzleTarget: 220, bed: 60, bedTarget: 60 };
    expect(resolveReaction(heating)).toBe('heating_nozzle');
    expect(resolveReaction({ ...heating, nozzle: 219 })).toBe('calibrating');
    const bedHeating = { ...heating, stgCur: 1, nozzle: 220, bed: 30, bedTarget: 60 };
    expect(resolveReaction(bedHeating)).toBe('heating_bed');
  });

  it('shows errors during PAUSE as failed instead of paused', () => {
    const paused = demoPrinterFor('paused');
    expect(resolveReaction(paused)).toBe('paused');
    // e.g. HMS 0500-4095 "build plate marker not detected" while paused
    expect(resolveReaction({ ...paused, hmsCount: 1, hmsCode: '0500-4095-0000-0000' })).toBe('failed');
    // Pause reason stages that indicate a malfunction/error
    expect(resolveReaction({ ...paused, stgCur: 20 })).toBe('failed');
    expect(resolveReaction({ ...paused, stgCur: 35 })).toBe('failed');
    // Regular user pauses stay paused
    expect(resolveReaction({ ...paused, stgCur: 16 })).toBe('paused');
  });
});

describe('screen model', () => {
  const now = Date.UTC(2026, 11, 18, 13, 32);
  const printer = demoPrinterFor('printing');

  it('renders the printing preview like the device', () => {
    const m = buildScreenModel({ now, display, printer, forced: 'printing' });
    expect(m.state).toBe('printing');
    expect(m.status).toBe('PRINTING');
    expect(m.progress).toBe(42);
    expect(m.eta).toBe('1h 24m left');
    expect(m.layer).toBe('Layer 126 / 300');
    expect(m.nozzle).toBe('220°');
    expect(m.bed).toBe('60°');
    expect(m.job).toBe('Aurora Benchy.3mf');
  });

  it('renders a preparation slot with stage copy', () => {
    const m = buildScreenModel({ now, display, printer, forced: 'heating_nozzle' });
    expect(m.state).toBe('prepare');
    expect(m.status).toBe('PREPARING');
    expect(m.title).toBe('Heating nozzle');
    expect(m.subtitle).toBe('Target 220°');
  });

  it('builds the setup screen with a scannable WiFi QR code', () => {
    const m = buildScreenModel({ now, display, printer, forced: 'setup', network: { apSsid: 'BambuTagger-FaceBuddy_A1B2C3', apIp: '192.168.254.1' } });
    expect(m.state).toBe('setup');
    expect(m.footer).toBe('192.168.254.1');
    expect(m.qr).not.toBeNull();
    expect([33, 37]).toContain(m.qr!.length);
    expect(m.qr!.every((row) => row.length === m.qr!.length)).toBe(true);
    expect(wifiQrPayload('Test', '12345678')).toBe('WIFI:T:WPA;S:Test;P:12345678;;');
  });

  it('hides the job name when disabled and shows errors', () => {
    const m = buildScreenModel({ now, display: { ...display, showJob: false }, printer, forced: 'printing' });
    expect(m.job).toBe('');
    const e = buildScreenModel({ now, display, printer, forced: 'failed' });
    expect(e.state).toBe('error');
    expect(e.status).toBe('ERROR');
    expect(e.title).toBe('Print failed');
  });
});

describe('GIF validation', () => {
  it('accepts a 240x240 GIF within limits', async () => {
    const v = await inspectGif(gifBlob(240, 240, 4096));
    expect(v.ok).toBe(true);
    expect(v.info).toMatchObject({ width: 240, height: 240, size: 4096 });
  });

  it('rejects non-GIF, oversized dimensions, files and total budget overflows', async () => {
    expect((await inspectGif(new Blob(['not a gif at all']))).ok).toBe(false);
    expect((await inspectGif(gifBlob(300, 240))).ok).toBe(false);
    const tooBig = gifBlob(240, 240, 1572865);
    expect((await inspectGif(tooBig)).error).toContain('1.50 MB');
    const budget = await inspectGif(gifBlob(240, 240, 1048576), 2500000);
    expect(budget.ok).toBe(false);
    expect(budget.error).toContain('Speicher');
  });
});
