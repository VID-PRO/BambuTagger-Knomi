import qrcode from 'qrcode-generator';
import type { ReactionId } from '../generated/uiSpec';
import { uiSpec } from '../generated/uiSpec';
import { formatClock, formatEta, formatTemp } from './format';
import type { DisplayConfig, LinkError, NetworkInfo, PrinterLive, ReactionOverride, ScreenModel } from './types';

export type OverrideMap = Partial<Record<ReactionId, ReactionOverride>>;

/** Mirrors resolveReactionId() in firmware/src/core/screen_model.cpp */
const STAGE_REACTIONS: Record<number, ReactionId> = {
  2: 'heating_bed',
  49: 'heating_bed',
  54: 'heating_bed',
  7: 'heating_nozzle',
  15: 'heating_nozzle',
  13: 'homing',
  59: 'homing',
  1: 'bed_leveling',
  40: 'bed_leveling',
  47: 'bed_leveling',
  48: 'bed_leveling',
  14: 'nozzle_cleaning',
  3: 'calibrating',
  8: 'calibrating',
  12: 'calibrating',
  18: 'calibrating',
  19: 'calibrating',
  25: 'calibrating',
  36: 'calibrating',
  37: 'calibrating',
  38: 'calibrating',
  39: 'calibrating',
  43: 'calibrating',
  46: 'calibrating',
  51: 'calibrating',
  53: 'calibrating',
  56: 'calibrating',
  57: 'calibrating',
  58: 'calibrating',
  60: 'calibrating',
  61: 'calibrating',
  9: 'bed_leveling',
  73: 'bed_leveling',
  74: 'bed_leveling',
  75: 'bed_leveling',
  64: 'heating_nozzle',
  69: 'cooling_chamber',
  77: 'filament_change',
  11: 'prepare',
  52: 'prepare',
  55: 'prepare',
  70: 'prepare',
  76: 'prepare',
  4: 'filament_change',
  22: 'filament_unload',
  24: 'filament_load',
  29: 'cooling_chamber',
  50: 'cooling_chamber',
};

/** Pause stage codes that represent an error/blocking condition, not a normal user pause. */
const PAUSE_ERROR_STAGES = new Set<number>([6, 17, 20, 21, 23, 26, 27, 28, 32, 33, 34, 35]);

export function resolveReaction(p: PrinterLive): ReactionId {
  if (p.state === 'FINISH') return 'finished';
  if (p.state === 'FAILED') return 'failed';
  if (p.state === 'PAUSE') {
    // A pause caused by an active HMS/print error (e.g. build plate marker not
    // detected) is shown as an error, not as a regular user pause.
    if (p.hmsCount > 0 || PAUSE_ERROR_STAGES.has(p.stgCur)) return 'failed';
    return 'paused';
  }
  if (p.state === 'RUNNING' || p.state === 'PREPARE') {
    // Newer printers (e.g. P2S) keep gcode_state = RUNNING during the whole
    // preparation sequence and only vary stg_cur. Honor dedicated stage codes
    // in both states so heating/homing/leveling/cleaning/etc. are shown.
    // Active heating always wins over non-heating prep stages: printers often
    // report a calibration/generic stage while the nozzle or bed is still far
    // below its target temperature. Explicit heating stage codes stay as-is.
    const stage = STAGE_REACTIONS[p.stgCur];
    const heatingStage = stage === 'heating_nozzle' || stage === 'heating_bed';
    if (!heatingStage) {
      if (p.nozzleTarget > 0 && p.nozzleTarget > p.nozzle + 5) return 'heating_nozzle';
      if (p.bedTarget > 0 && p.bedTarget > p.bed + 5) return 'heating_bed';
    }
    const prePrint = p.progress <= 0 && p.layerCur <= 0;
    if (stage && (stage !== 'prepare' || p.state === 'PREPARE' || prePrint)) return stage;
    if (p.state === 'RUNNING') return 'printing';
    return 'prepare';
  }
  if (p.hmsCount > 0) return 'failed';
  return 'idle';
}

export const PREPARE_COPY: Record<string, { title: string; subtitle: (p: PrinterLive) => string }> = {
  prepare: { title: 'Preparing print', subtitle: () => 'Getting everything ready' },
  heating_nozzle: { title: 'Heating nozzle', subtitle: (p) => `Target ${formatTemp(p.nozzleTarget)}` },
  heating_bed: { title: 'Heating bed', subtitle: (p) => `Target ${formatTemp(p.bedTarget)}` },
  homing: { title: 'Homing', subtitle: () => 'Finding the origin' },
  bed_leveling: { title: 'Bed leveling', subtitle: () => 'Probing the bed mesh' },
  nozzle_cleaning: { title: 'Cleaning nozzle', subtitle: () => 'Wiping the nozzle' },
  calibrating: { title: 'Calibrating', subtitle: () => 'Flow & vibration' },
  filament_change: { title: 'Changing filament', subtitle: () => 'Swapping filament' },
  filament_unload: { title: 'Unloading filament', subtitle: () => 'Retracting filament' },
  filament_load: { title: 'Loading filament', subtitle: () => 'Feeding new filament' },
  cooling_chamber: { title: 'Cooling chamber', subtitle: (p) => `Chamber ${formatTemp(p.chamber)}` },
};

export function makeQrRows(text: string): string[] {
  // Same version choice as the firmware (version 4 for <= 70 bytes, otherwise 5).
  let qr: ReturnType<typeof qrcode>;
  try {
    qr = qrcode(text.length <= 70 ? 4 : 5, 'L');
    qr.addData(text);
    qr.make();
  } catch {
    qr = qrcode(0, 'L');
    qr.addData(text);
    qr.make();
  }
  const n = qr.getModuleCount();
  const rows: string[] = [];
  for (let r = 0; r < n; r++) {
    let row = '';
    for (let c = 0; c < n; c++) row += qr.isDark(r, c) ? '1' : '0';
    rows.push(row);
  }
  return rows;
}

export function wifiQrPayload(ssid: string, pass: string): string {
  return `WIFI:T:WPA;S:${ssid};P:${pass};;`;
}

/** Demo printer state used for preview slots (and as the default simulation). */
export function demoPrinterFor(slot: string, base?: Partial<PrinterLive>): PrinterLive {
  const baseDemo: PrinterLive = {
    configured: true,
    link: 'connected',
    error: 'none',
    errorDetail: '',
    host: '192.168.1.50',
    serial: '01S00C123456789',
    name: 'X1 Carbon',
    state: 'RUNNING',
    stgCur: 0,
    progress: 42,
    remainingMin: 84,
    layerCur: 126,
    layerTotal: 300,
    plateNum: 2,
    job: 'Aurora Benchy.3mf',
    nozzle: 219.6,
    nozzleTarget: 220,
    bed: 59.8,
    bedTarget: 60,
    chamber: 38.4,
    speedPct: 100,
    wifiSignal: -52,
    hmsCount: 0,
    hmsCode: '',
    hmsMsg: '',
    ams: [],
    updatedAgoSec: 0,
    msgCount: 0,
  };
  const p: PrinterLive = { ...baseDemo, ...base };

  const stage: Record<string, { stgCur: number; nozzle: number; nozzleTarget: number; bed: number; bedTarget: number }> = {
    prepare: { stgCur: 0, nozzle: 219.6, nozzleTarget: 220, bed: 59.8, bedTarget: 60 },
    heating_nozzle: { stgCur: 7, nozzle: 184.2, nozzleTarget: 220, bed: 58.5, bedTarget: 60 },
    heating_bed: { stgCur: 2, nozzle: 92, nozzleTarget: 220, bed: 41.3, bedTarget: 60 },
    homing: { stgCur: 13, nozzle: 219.8, nozzleTarget: 220, bed: 59.9, bedTarget: 60 },
    bed_leveling: { stgCur: 1, nozzle: 219.5, nozzleTarget: 220, bed: 59.7, bedTarget: 60 },
    nozzle_cleaning: { stgCur: 14, nozzle: 219.4, nozzleTarget: 220, bed: 59.8, bedTarget: 60 },
    calibrating: { stgCur: 8, nozzle: 219.6, nozzleTarget: 220, bed: 59.9, bedTarget: 60 },
    filament_change: { stgCur: 4, nozzle: 218.0, nozzleTarget: 220, bed: 59.5, bedTarget: 60 },
    filament_unload: { stgCur: 22, nozzle: 219.0, nozzleTarget: 220, bed: 59.5, bedTarget: 60 },
    filament_load: { stgCur: 24, nozzle: 219.0, nozzleTarget: 220, bed: 59.5, bedTarget: 60 },
    cooling_chamber: { stgCur: 29, nozzle: 120, nozzleTarget: 0, bed: 52.0, bedTarget: 0 },
  };

  switch (slot as ReactionId | string) {
    case 'printing':
      break;
    case 'paused':
      p.state = 'PAUSE';
      break;
    case 'finished':
      p.state = 'FINISH';
      p.progress = 100;
      p.layerCur = 300;
      p.remainingMin = 0;
      p.nozzle = 212.4;
      p.nozzleTarget = 0;
      p.bed = 54.6;
      p.bedTarget = 0;
      break;
    case 'failed':
      p.state = 'FAILED';
      p.hmsCount = 1;
      p.hmsCode = '0300-0100';
      p.hmsMsg = 'Heatbed temperature malfunction';
      break;
    case 'idle':
      p.state = 'IDLE';
      p.progress = 0;
      p.job = '';
      p.layerCur = 0;
      p.layerTotal = 0;
      p.remainingMin = 0;
      p.nozzle = 28.4;
      p.nozzleTarget = 0;
      p.bed = 26.1;
      p.bedTarget = 0;
      p.chamber = 27.0;
      break;
    default: {
      const s = stage[slot];
      if (s) {
        p.state = 'PREPARE';
        p.stgCur = s.stgCur;
        p.nozzle = s.nozzle;
        p.nozzleTarget = s.nozzleTarget;
        p.bed = s.bed;
        p.bedTarget = s.bedTarget;
        p.progress = 0;
      }
      break;
    }
  }
  return p;
}

export interface BuildScreenOptions {
  now: number;
  display: DisplayConfig;
  printer: PrinterLive;
  network?: Partial<NetworkInfo>;
  forced?: string | null;
  gifVisible?: boolean;
  otaProgress?: number;
  version?: string;
  /** When true the printer link state decides between connecting/error/live (non-forced). */
  liveLink?: boolean;
}

function linkErrorCopy(error: LinkError, host: string, name: string, busy: boolean) {
  if (busy) {
    return {
      tone: 'accent' as const,
      busy: true,
      title: 'Connecting',
      subtitle: name ? `to ${name}` : 'to printer',
      footer: host || '',
    };
  }
  switch (error) {
    case 'auth':
      return { tone: 'danger' as const, busy: false, title: 'Access denied', subtitle: 'Check access code', footer: host };
    case 'host':
      return { tone: 'danger' as const, busy: false, title: 'Host not found', subtitle: 'Check printer IP', footer: host };
    case 'tls':
      return { tone: 'danger' as const, busy: false, title: 'Secure link failed', subtitle: 'Check printer firmware', footer: host };
    case 'refused':
    case 'timeout':
    case 'network':
    default:
      return {
        tone: 'danger' as const,
        busy: false,
        title: 'Printer unreachable',
        subtitle: 'Check IP and network',
        footer: host,
      };
  }
}

/**
 * TS mirror of the firmware screen-model builder. The web app only uses this
 * for the demo backend, gallery previews and forced-preview experiments; on a
 * live device the model comes straight from /api/status.
 */
export function buildScreenModel(opts: BuildScreenOptions): ScreenModel {
  const { now, display, printer, network = {}, forced = null, gifVisible = false, otaProgress = 0, version = '1.0.0' } = opts;
  const { clock, date } = formatClock(new Date(now), display.tzOffsetMin, display.use24h);

  const base: ScreenModel = {
    state: 'idle',
    reaction: 'idle',
    gif: false,
    busy: false,
    status: 'READY',
    statusTone: 'success',
    clock,
    date,
    printerName: (printer.name || 'Bambu Lab').toUpperCase(),
    job: '',
    plate: '',
    progress: 0,
    eta: '',
    layer: '',
    nozzle: formatTemp(printer.nozzle),
    bed: formatTemp(printer.bed),
    chamber: formatTemp(printer.chamber),
    title: '',
    subtitle: '',
    footer: '',
    notice: '',
    qr: null,
    otaProgress: 0,
    showTemps: display.showTemps,
    showJob: display.showJob,
    showClock: display.showClock,
    forced,
  };

  // ---- forced previews ----------------------------------------------------
  if (forced) {
    const apSsid = network.apSsid || 'BambuTagger-FaceBuddy_A1B2C3';
    const apPass = '987654321';
    const apIp = network.apIp || '192.168.254.1';
    switch (forced) {
      case 'setup':
        return {
          ...base,
          state: 'setup',
          status: 'SETUP MODE',
          statusTone: 'accent',
          qr: makeQrRows(wifiQrPayload(apSsid, apPass)),
          subtitle: apSsid,
          footer: apIp,
        };
      case 'wifi_connecting':
        return {
          ...base,
          state: 'wifi_connecting',
          status: 'WI-FI',
          statusTone: 'accent',
          busy: true,
          title: 'Connecting',
          subtitle: network.ssid || 'HomeNetwork',
          footer: 'Please wait',
        };
      case 'printer_connecting':
        return {
          ...base,
          state: 'printer_connecting',
          status: 'PRINTER',
          busy: true,
          statusTone: 'accent',
          title: 'Connecting',
          subtitle: `to ${printer.name || 'X1 Carbon'}`,
          footer: printer.host || '192.168.1.50',
        };
      case 'no_printer':
        return {
          ...base,
          state: 'no_printer',
          status: 'SET UP PRINTER',
          statusTone: 'accent',
          busy: false,
          title: 'No printer',
          subtitle: 'Open the web UI',
          footer: `http://${network.hostname || 'bambutagger-facebuddy'}.local`,
        };
      case 'ota':
        return {
          ...base,
          state: 'ota',
          status: 'FIRMWARE UPDATE',
          statusTone: 'accent',
          busy: true,
          progress: otaProgress || 63,
          otaProgress: otaProgress || 63,
          footer: 'Do not power off',
        };
      case 'boot':
        return {
          ...base,
          state: 'boot',
          status: 'BOOTING',
          statusTone: 'accent',
          busy: true,
          title: 'BambuTagger',
          subtitle: 'FACEBUDDY',
          footer: `v${version}`,
        };
      case 'sleep':
        return { ...base, state: 'sleep', status: '', busy: false };
      default:
        break;
    }
  }

  // ---- live system states -------------------------------------------------
  const live = !forced;
  if (live) {
    const sta = network.staConnected;
    if (opts.liveLink) {
      if (!printer.configured) {
        // fall through to network checks below, then no_printer
      }
    }
    if (network.mode === 'offline' || (network.mode === 'ap' && !sta)) {
      const apSsid = network.apSsid || 'BambuTagger-FaceBuddy_A1B2C3';
      return {
        ...base,
        state: 'setup',
        status: 'SETUP MODE',
        statusTone: 'accent',
        qr: makeQrRows(wifiQrPayload(apSsid, '987654321')),
        subtitle: apSsid,
        footer: network.apIp || '192.168.254.1',
      };
    }
    if (network.mode === 'ap_sta' && !sta) {
      return {
        ...base,
        state: 'wifi_connecting',
        status: 'WI-FI',
        statusTone: 'accent',
        busy: true,
        title: 'Connecting',
        subtitle: network.ssid || '',
        footer: 'Please wait',
      };
    }
    if (!printer.configured) {
      return {
        ...base,
        state: 'no_printer',
        status: 'SET UP PRINTER',
        statusTone: 'accent',
        busy: false,
        title: 'No printer',
        subtitle: 'Open the web UI',
        footer: `http://${network.hostname || 'bambutagger-facebuddy'}.local`,
      };
    }
    if (printer.link === 'connecting' || printer.link === 'error') {
      const c = linkErrorCopy(printer.error, printer.host, printer.name, printer.link === 'connecting');
      return {
        ...base,
        state: 'printer_connecting',
        status: 'PRINTER',
        statusTone: c.tone,
        busy: c.busy,
        title: c.title,
        subtitle: c.subtitle,
        footer: c.footer,
      };
    }
  }

  // ---- reaction pipeline --------------------------------------------------
  const p = live ? printer : demoPrinterFor(forced as string, { name: printer.name || undefined, host: printer.host, serial: printer.serial });
  const reaction = resolveReaction(p);
  const showGifAllowed = (live && gifVisible) || (!live && gifVisible);
  const useGif = showGifAllowed && display.reactionMode !== 'status' && !!opts.forced !== undefined;
  void useGif;

  let job = display.showJob ? p.job : '';
  let plateNum = p.plateNum ?? 0;
  {
    // Printer subtask names carry a "_plate_N" suffix for multi-plate prints;
    // strip it and show the plate number on its own line below the job name.
    const m = /_plate_(\d+)$/.exec(job);
    if (m) {
      job = job.slice(0, m.index);
      if (!plateNum) plateNum = parseInt(m[1], 10);
    }
  }
  const plate = display.showJob && plateNum > 0 ? `Plate ${plateNum}` : '';
  const layer = p.layerTotal > 0 ? `Layer ${p.layerCur} / ${p.layerTotal}` : '';

  if (reaction === 'printing' || reaction === 'paused' || reaction === 'finished') {
    const finished = reaction === 'finished';
    return {
      ...base,
      state: reaction,
      reaction,
      gif: gifVisible,
      status: reaction === 'printing' ? 'PRINTING' : reaction === 'paused' ? 'PAUSED' : 'FINISHED',
      statusTone: reaction === 'paused' ? 'warning' : finished ? 'success' : 'accent',
      job,
      plate,
      progress: finished ? 100 : Math.max(0, Math.min(100, Math.round(p.progress))),
      eta: finished ? 'Print complete' : formatEta(p.remainingMin),
      layer,
      nozzle: formatTemp(p.nozzle),
      bed: formatTemp(p.bed),
      chamber: formatTemp(p.chamber),
    };
  }

  if (reaction === 'failed') {
    const failedState = p.state === 'FAILED';
    const title = failedState ? 'Print failed' : p.hmsCode ? `HMS ${p.hmsCode}` : 'Attention';
    const subtitle = p.hmsMsg ? p.hmsMsg : 'Open Bambu Studio or Handy';
    return {
      ...base,
      state: 'error',
      reaction,
      gif: gifVisible,
      status: 'ERROR',
      statusTone: 'danger',
      job,
      title,
      subtitle: subtitle.length > 46 ? subtitle.slice(0, 45) + '…' : subtitle,
      nozzle: formatTemp(p.nozzle),
      bed: formatTemp(p.bed),
      chamber: formatTemp(p.chamber),
    };
  }

  if (reaction === 'idle') {
    return {
      ...base,
      state: 'idle',
      reaction,
      gif: gifVisible,
      status: 'READY',
      statusTone: 'success',
      nozzle: formatTemp(p.nozzle),
      bed: formatTemp(p.bed),
      chamber: formatTemp(p.chamber),
    };
  }

  // prepare family
  const copy = PREPARE_COPY[reaction] ?? PREPARE_COPY.prepare;
  return {
    ...base,
    state: 'prepare',
    reaction,
    gif: gifVisible,
    status: 'PREPARING',
    statusTone: 'accent',
    job: display.showJob ? p.job : '',
    title: copy.title,
    subtitle: copy.subtitle(p),
    nozzle: formatTemp(p.nozzle),
    bed: formatTemp(p.bed),
    chamber: formatTemp(p.chamber),
  };
}

export const PREVIEW_LABELS = Object.fromEntries(uiSpec.reactions.map((r) => [r.id, r.de])) as Record<string, string>;
