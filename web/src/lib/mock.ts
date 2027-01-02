import { uiSpec, type ReactionId } from '../generated/uiSpec';
import { ApiError, type Backend } from './backend';
import { inspectGif } from './gif';
import { buildScreenModel, demoPrinterFor, PREPARE_COPY, resolveReaction } from './screen';
import type {
  ApUpdate,
  ConfigResponse,
  DemoControls,
  DiscoveredPrinter,
  DisplayConfig,
  LogLine,
  NetworkInfo,
  PrinterCommand,
  PrinterLive,
  PrinterUpdate,
  ReactionOverride,
  StatusResponse,
  WifiNetwork,
  WifiUpdate,
} from './types';

const CONFIG_KEY = 'knomi.mock.config.v1';
const REACTIONS_KEY = 'knomi.mock.reactions.v1';
const IDB_NAME = 'knomi-mock';
const IDB_STORE = 'gifs';

const defaultDisplay: DisplayConfig = {
  theme: uiSpec.defaults.theme,
  accentOverride: uiSpec.defaults.accentOverride,
  brightness: uiSpec.defaults.brightness,
  dimAfterSec: uiSpec.defaults.dimAfterSec,
  rotation: uiSpec.defaults.rotation,
  showClock: uiSpec.defaults.showClock,
  use24h: uiSpec.defaults.use24h,
  showTemps: uiSpec.defaults.showTemps,
  showJob: uiSpec.defaults.showJob,
  tzOffsetMin: uiSpec.defaults.tzOffsetMin,
  reactionMode: uiSpec.defaults.reactionMode as DisplayConfig['reactionMode'],
  reactionSeconds: uiSpec.defaults.reactionSeconds,
};

function demoConfig(): ConfigResponse {
  return {
    display: { ...defaultDisplay },
    printer: { host: '192.168.1.50', serial: '01S00C123456789', name: 'X1 Carbon', previewHost: '', accessCodeSet: true },
    wifi: {
      ssid: 'Werkstatt-WLAN',
      passSet: true,
      hostname: 'bambutagger-facebuddy',
      apAlwaysOn: false,
      apSsid: 'BambuTagger-FaceBuddy_A1B2C3',
      apPassSet: true,
      apIp: '192.168.254.1',
    },
  };
}

function freshConfig(): ConfigResponse {
  return {
    display: { ...defaultDisplay },
    printer: { host: '', serial: '', name: '', previewHost: '', accessCodeSet: false },
    wifi: {
      ssid: '',
      passSet: false,
      hostname: 'bambutagger-facebuddy',
      apAlwaysOn: true,
      apSsid: 'BambuTagger-FaceBuddy_A1B2C3',
      apPassSet: true,
      apIp: '192.168.254.1',
    },
  };
}

function idbOpen(): Promise<IDBDatabase> {
  return new Promise((resolve, reject) => {
    const req = indexedDB.open(IDB_NAME, 1);
    req.onupgradeneeded = () => {
      if (!req.result.objectStoreNames.contains(IDB_STORE)) req.result.createObjectStore(IDB_STORE);
    };
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error);
  });
}

async function idbPut(key: string, value: Blob): Promise<void> {
  const db = await idbOpen();
  await new Promise<void>((resolve, reject) => {
    const tx = db.transaction(IDB_STORE, 'readwrite');
    tx.objectStore(IDB_STORE).put(value, key);
    tx.oncomplete = () => resolve();
    tx.onerror = () => reject(tx.error);
  });
  db.close();
}

async function idbGet(key: string): Promise<Blob | undefined> {
  const db = await idbOpen();
  const blob = await new Promise<Blob | undefined>((resolve, reject) => {
    const tx = db.transaction(IDB_STORE, 'readonly');
    const req = tx.objectStore(IDB_STORE).get(key);
    req.onsuccess = () => resolve(req.result as Blob | undefined);
    req.onerror = () => reject(req.error);
  });
  db.close();
  return blob;
}

async function idbDelete(key: string): Promise<void> {
  const db = await idbOpen();
  await new Promise<void>((resolve, reject) => {
    const tx = db.transaction(IDB_STORE, 'readwrite');
    tx.objectStore(IDB_STORE).delete(key);
    tx.oncomplete = () => resolve();
    tx.onerror = () => reject(tx.error);
  });
  db.close();
}

async function idbClear(): Promise<void> {
  const db = await idbOpen();
  await new Promise<void>((resolve, reject) => {
    const tx = db.transaction(IDB_STORE, 'readwrite');
    tx.objectStore(IDB_STORE).clear();
    tx.oncomplete = () => resolve();
    tx.onerror = () => reject(tx.error);
  });
  db.close();
}

const wait = (ms: number) => new Promise<void>((r) => window.setTimeout(r, ms));

export class MockBackend implements Backend {
  kind = 'demo' as const;
  baseUrl = '';
  private config: ConfigResponse;
  private overrides: Partial<Record<ReactionId, ReactionOverride>> = {};
  private objectUrls = new Map<string, string>();
  private logs: LogLine[] = [];
  private startedAt = Date.now();
  private accessCode = '12345678';
  private linkError: { error: PrinterLive['error']; detail: string } | null = null;
  private wifiConnectingUntil = 0;
  private wifiPendingSsid = '';
  private offlineUntil = 0;
  private forced: string | null = null;
  private forcedSince = 0;
  private timelineKey = '';
  private timelineSince = Date.now();
  private listeners = new Set<() => void>();

  sim: DemoControls = {
    state: 'printing',
    stgCur: 0,
    progress: 42,
    nozzle: 219.6,
    nozzleTarget: 220,
    bed: 59.8,
    bedTarget: 60,
    remainingMin: 84,
    layerCur: 126,
    layerTotal: 300,
    job: 'Aurora Benchy.3mf',
  };

  private constructor() {
    this.config = demoConfig();
  }

  static async create(): Promise<MockBackend> {
    const m = new MockBackend();
    try {
      const raw = localStorage.getItem(CONFIG_KEY);
      if (raw) {
        const parsed = JSON.parse(raw) as Partial<ConfigResponse>;
        if (parsed.display) m.config.display = { ...defaultDisplay, ...parsed.display };
        if (parsed.printer) m.config.printer = { ...demoConfig().printer, ...parsed.printer };
        if (parsed.wifi) m.config.wifi = { ...demoConfig().wifi, ...parsed.wifi };
      }
      const rawR = localStorage.getItem(REACTIONS_KEY);
      if (rawR) m.overrides = JSON.parse(rawR) as Partial<Record<ReactionId, ReactionOverride>>;
    } catch {
      /* ignore corrupted demo storage */
    }
    for (const slot of Object.keys(m.overrides) as ReactionId[]) {
      try {
        const blob = await idbGet(slot);
        if (blob) m.objectUrls.set(slot, URL.createObjectURL(blob));
        else delete m.overrides[slot];
      } catch {
        delete m.overrides[slot];
      }
    }
    m.log(0, 'I', 'BambuTagger-FaceBuddy demo backend (Browser-Simulation)');
    m.log(0.4, 'I', 'Display GC9A01 240x240 bereit');
    m.log(0.8, 'I', 'WLAN verbunden: Werkstatt-WLAN (-58 dBm)');
    m.log(1.4, 'I', 'MQTT mit 192.168.1.50 verbunden');
    m.log(2.0, 'I', 'Status empfangen: RUNNING');
    return m;
  }

  private persist() {
    try {
      localStorage.setItem(CONFIG_KEY, JSON.stringify(this.config));
      localStorage.setItem(REACTIONS_KEY, JSON.stringify(this.overrides));
    } catch {
      /* storage may be unavailable */
    }
    this.listeners.forEach((l) => l());
  }

  private log(offsetSec: number, level: LogLine['level'], msg: string) {
    this.logs.push({ t: Math.round(((Date.now() - this.startedAt) / 1000 + offsetSec) * 10) / 10, level, msg });
    if (this.logs.length > 200) this.logs.shift();
  }

  private totalOverrideBytes(exceptSlot?: string): number {
    return Object.values(this.overrides).reduce((sum, o) => sum + (o && o.slot !== exceptSlot ? o.size : 0), 0);
  }

  private network(now: number): NetworkInfo {
    const wifi = this.config.wifi;
    const connecting = now < this.wifiConnectingUntil;
    const apActive = wifi.apAlwaysOn || !wifi.ssid || connecting;
    if (!wifi.ssid) {
      return {
        mode: 'ap',
        staConnected: false,
        ssid: '',
        ip: '',
        rssi: 0,
        hostname: wifi.hostname,
        apActive: true,
        apSsid: wifi.apSsid,
        apIp: wifi.apIp,
        apClients: 1,
      };
    }
    if (connecting) {
      return {
        mode: 'ap_sta',
        staConnected: false,
        ssid: this.wifiPendingSsid || wifi.ssid,
        ip: '',
        rssi: 0,
        hostname: wifi.hostname,
        apActive: true,
        apSsid: wifi.apSsid,
        apIp: wifi.apIp,
        apClients: 0,
      };
    }
    return {
      mode: apActive ? 'ap_sta' : 'sta',
      staConnected: true,
      ssid: wifi.ssid,
      ip: '192.168.1.87',
      rssi: -58,
      hostname: wifi.hostname,
      apActive,
      apSsid: wifi.apSsid,
      apIp: wifi.apIp,
      apClients: 0,
    };
  }

  private printerLive(net: NetworkInfo): PrinterLive {
    const pc = this.config.printer;
    const configured = Boolean(pc.host && pc.serial);
    const sim = this.sim;
    const stateMap: Record<DemoControls['state'], string> = {
      printing: 'RUNNING',
      paused: 'PAUSE',
      prepare: 'PREPARE',
      idle: 'IDLE',
      finished: 'FINISH',
      failed: 'FAILED',
    };
    let link: PrinterLive['link'] = configured ? 'connected' : 'disabled';
    let linkErr: PrinterLive['error'] = 'none';
    let detail = '';
    if (configured && !net.staConnected) {
      link = 'connecting';
    } else if (configured && this.linkError) {
      link = 'error';
      linkErr = this.linkError.error;
      detail = this.linkError.detail;
    }
    const demoAms = [
      { id: 0, present: true, type: 'PLA', color: '#1F2328', remain: 82 },
      { id: 1, present: true, type: 'PLA', color: '#F2F4F3', remain: 64 },
      { id: 2, present: true, type: 'PETG', color: '#2BD1A7', remain: 37 },
      { id: 3, present: false, type: '—', color: '#3A3F3D', remain: 0 },
    ];
    return {
      configured,
      link,
      error: linkErr,
      errorDetail: detail,
      host: pc.host,
      serial: pc.serial,
      name: pc.name || 'X1 Carbon',
      state: stateMap[sim.state],
      stgCur: sim.stgCur,
      progress: sim.progress,
      remainingMin: sim.remainingMin,
      layerCur: sim.layerCur,
      layerTotal: sim.layerTotal,
      job: sim.job,
      nozzle: sim.nozzle,
      nozzleTarget: sim.nozzleTarget,
      bed: sim.bed,
      bedTarget: sim.bedTarget,
      chamber: 38.4,
      speedPct: 100,
      wifiSignal: -58,
      hmsCount: sim.state === 'failed' ? 1 : 0,
      hmsCode: sim.state === 'failed' ? '0300-0100' : '',
      hmsMsg: sim.state === 'failed' ? 'Heatbed temperature malfunction' : '',
      ams: demoAms,
      updatedAgoSec: 0,
      msgCount: 412,
    };
  }

  private overridesInfo(activeSlot: ReactionId) {
    return {
      mode: this.config.display.reactionMode,
      seconds: this.config.display.reactionSeconds,
      activeSlot,
      usedBytes: this.totalOverrideBytes(),
      budgetBytes: uiSpec.gif.totalBytes,
      maxFileBytes: uiSpec.gif.maxFileBytes,
      overrides: { ...this.overrides },
    };
  }

  async getStatus(): Promise<StatusResponse> {
    const now = Date.now();
    if (now < this.offlineUntil) throw new ApiError('Gerät startet neu …');
    const net = this.network(now);
    const printer = this.printerLive(net);
    const display = this.config.display;
    const liveReaction: ReactionId = printer.link === 'connected' ? resolveReaction(printer) : 'idle';

    let screen;
    if (this.forced) {
      const sys = ['setup', 'wifi_connecting', 'printer_connecting', 'no_printer', 'ota', 'boot', 'sleep'];
      if (sys.includes(this.forced)) {
        screen = buildScreenModel({
          now,
          display,
          printer,
          network: { ...net, hostname: this.config.wifi.hostname },
          forced: this.forced,
          version: '1.0.0',
        });
      } else {
        const slot = this.forced as ReactionId;
        const hasOverride = Boolean(this.overrides[slot]);
        const gif = hasOverride && display.reactionMode !== 'status';
        const demoPrinter = demoPrinterFor(slot, { name: printer.name || 'X1 Carbon', host: printer.host, serial: printer.serial });
        screen = buildScreenModel({
          now,
          display,
          printer: demoPrinter,
          network: net,
          forced: slot,
          gifVisible: gif,
        });
      }
    } else {
      const key = `${liveReaction}|${display.reactionMode}|${display.reactionSeconds}`;
      if (key !== this.timelineKey) {
        this.timelineKey = key;
        this.timelineSince = now;
      }
      const hasOverride = Boolean(this.overrides[liveReaction]);
      let gifVisible = false;
      if (hasOverride && printer.link === 'connected' && display.reactionMode !== 'status') {
        if (display.reactionMode === 'gif') gifVisible = true;
        else {
          const phase = Math.floor((now - this.timelineSince) / (Math.max(1, display.reactionSeconds) * 1000)) % 2;
          gifVisible = phase === 0;
        }
      }
      screen = buildScreenModel({ now, display, printer, network: net, gifVisible, liveLink: true });
    }

    const activeSlot = this.forced && !['setup', 'wifi_connecting', 'printer_connecting', 'no_printer', 'ota', 'boot', 'sleep'].includes(this.forced)
      ? (this.forced as ReactionId)
      : liveReaction;

    return {
      meta: {
        name: 'BambuTagger-FaceBuddy',
        version: '1.0.0-demo',
        build: 'Web-Demo',
        chip: 'ESP32-WROVER (Simulation)',
        mac: 'A4:CF:12:9E:5B:01',
        uptimeSec: Math.floor((now - this.startedAt) / 1000),
        heapFree: 168 * 1024,
        heapTotal: 320 * 1024,
        psramFree: 2.83 * 1024 * 1024,
        psramTotal: 4 * 1024 * 1024,
        flashUsed: 1.51 * 1024 * 1024,
        flashTotal: 4.5 * 1024 * 1024,
      },
      network: net,
      printer,
      screen,
      reactions: this.overridesInfo(activeSlot),
      ota: { active: false, progress: 0, error: '' },
      preview: this.forced,
      nowMs: now,
      thumbRev: 0,
    };
  }

  async getConfig() {
    return JSON.parse(JSON.stringify(this.config)) as ConfigResponse;
  }

  async getLogs() {
    return [...this.logs];
  }

  async updateDisplay(display: DisplayConfig) {
    const old = this.config.display;
    this.config.display = { ...old, ...display };
    if (old.reactionMode !== this.config.display.reactionMode || old.reactionSeconds !== this.config.display.reactionSeconds) {
      this.timelineKey = '';
    }
    this.persist();
    return this.getConfig();
  }

  async updatePrinter(update: PrinterUpdate) {
    const pc = this.config.printer;
    pc.host = update.host.trim();
    pc.serial = update.serial.trim().toUpperCase();
    pc.name = update.name.trim();
    if (update.previewHost !== undefined) pc.previewHost = update.previewHost.trim();
    if (update.accessCode && update.accessCode.trim().length > 0) {
      this.accessCode = update.accessCode.trim();
      pc.accessCodeSet = true;
    }
    this.linkError = null;
    if (pc.host.toLowerCase().endsWith('.invalid')) {
      this.linkError = { error: 'host', detail: 'DNS lookup failed (Demo)' };
    } else if (this.accessCode.length !== 8) {
      this.linkError = { error: 'auth', detail: 'MQTT CONNACK 0x05: not authorized (Demo)' };
    }
    this.log(0, 'I', `Drucker gespeichert: ${pc.host} (${pc.serial})`);
    this.persist();
    return { config: await this.getConfig(), rebootRequired: false };
  }

  async updateWifi(update: WifiUpdate) {
    const w = this.config.wifi;
    const ssidChanged = update.ssid.trim() !== w.ssid;
    w.ssid = update.ssid.trim();
    if (update.pass !== undefined && update.pass.length > 0) w.passSet = true;
    if (update.hostname !== undefined && update.hostname.trim().length > 0) w.hostname = update.hostname.trim();
    if (ssidChanged && w.ssid) {
      this.wifiPendingSsid = w.ssid;
      this.wifiConnectingUntil = Date.now() + 2600;
    }
    this.log(0, 'I', `WLAN-Konfiguration gespeichert: ${w.ssid || '(leer)'}`);
    this.persist();
    return { config: await this.getConfig(), rebootRequired: false };
  }

  async updateAp(update: ApUpdate) {
    const w = this.config.wifi;
    w.apAlwaysOn = update.apAlwaysOn;
    if (update.apSsid.trim()) w.apSsid = update.apSsid.trim();
    if (update.apPass !== undefined && update.apPass.length > 0) w.apPassSet = true;
    if (update.apIp.trim()) w.apIp = update.apIp.trim();
    this.log(0, 'I', `Hotspot-Konfiguration gespeichert: ${w.apSsid} @ ${w.apIp}`);
    this.persist();
    return { config: await this.getConfig(), rebootRequired: false };
  }

  async scanWifi(): Promise<WifiNetwork[]> {
    await wait(1100);
    return [
      { ssid: 'Werkstatt-WLAN', rssi: -58, auth: 3, channel: 6 },
      { ssid: 'Keller-5G', rssi: -71, auth: 3, channel: 36 },
      { ssid: 'Gast', rssi: -79, auth: 0, channel: 11 },
      { ssid: 'Printer-Cam', rssi: -84, auth: 4, channel: 1 },
    ];
  }

  async scanPrinters(): Promise<DiscoveredPrinter[]> {
    await wait(1500);
    return [
      { host: '192.168.1.50', serial: '01S00C123456789', model: 'X1 Carbon', name: 'Werkstatt-X1C' },
      { host: '192.168.1.61', serial: '01P00A987654321', model: 'P1S', name: 'P1S-AMS' },
    ];
  }

  async printerCommand(cmd: PrinterCommand) {
    if (cmd === 'pause') {
      this.sim.state = 'paused';
      this.log(0, 'I', 'Befehl gesendet: pause');
    } else if (cmd === 'resume') {
      this.sim.state = 'printing';
      this.log(0, 'I', 'Befehl gesendet: resume');
    } else {
      this.sim.state = 'idle';
      this.sim.progress = 0;
      this.sim.layerCur = 0;
      this.log(0, 'I', 'Befehl gesendet: stop');
    }
    this.persist();
  }

  async setPreview(state: string | null) {
    this.forced = state;
    this.forcedSince = Date.now();
    this.log(0, 'I', state ? `Vorschau auf Display: ${state}` : 'Vorschau beendet');
    this.persist();
  }

  async uploadReaction(slot: ReactionId, file: Blob, filename: string) {
    const other = this.totalOverrideBytes(slot);
    const v = await inspectGif(file, other);
    if (!v.ok || !v.info) throw new ApiError(v.error || 'Ungültige GIF-Datei.');
    await idbPut(slot, file);
    const prevUrl = this.objectUrls.get(slot);
    if (prevUrl) URL.revokeObjectURL(prevUrl);
    const url = URL.createObjectURL(file);
    this.objectUrls.set(slot, url);
    const prev = this.overrides[slot];
    const override: ReactionOverride = {
      slot,
      file: filename || `${slot}.gif`,
      size: v.info.size,
      width: v.info.width,
      height: v.info.height,
      rev: (prev?.rev ?? 0) + 1,
    };
    this.overrides[slot] = override;
    this.timelineKey = '';
    this.log(0, 'I', `Reaktion ${slot}: ${override.file} gespeichert (${v.info.size} Bytes)`);
    this.persist();
    return { override };
  }

  async deleteReaction(slot: ReactionId) {
    const prev = this.overrides[slot];
    delete this.overrides[slot];
    const url = this.objectUrls.get(slot);
    if (url) URL.revokeObjectURL(url);
    this.objectUrls.delete(slot);
    try {
      await idbDelete(slot);
    } catch {
      /* ignore */
    }
    if (prev) this.log(0, 'I', `Reaktion ${slot}: eigene Überschreibung zurückgesetzt`);
    this.timelineKey = '';
    this.persist();
  }

  reactionUrl(slot: ReactionId, _rev: number) {
    return this.objectUrls.get(slot) ?? '';
  }

  async uploadFirmware(file: File, onProgress: (pct: number) => void) {
    if (!file.name.toLowerCase().endsWith('.bin')) throw new ApiError('Nur .bin-Firmwaredateien werden akzeptiert.');
    if (file.size > 4.5 * 1024 * 1024) throw new ApiError('Die Firmware ist größer als die OTA-Partition (4,5 MB).');
    for (let p = 0; p <= 100; p += 4) {
      await wait(45);
      onProgress(Math.min(100, p));
    }
    this.log(0, 'I', `OTA abgeschlossen: ${file.name} (${file.size} Bytes) – Neustart`);
    this.offlineUntil = Date.now() + 2200;
  }

  async checkRelease() {
    await wait(400);
    return { current: 'v1.0.0', latest: '1.0.0', update: false, size: 0 };
  }

  async updateFromGithub(): Promise<{ tag?: string }> {
    await wait(800);
    throw new ApiError('Bereits aktuell (Demo).');
  }

  async reboot() {
    this.offlineUntil = Date.now() + 2200;
  }

  async factoryReset() {
    this.config = freshConfig();
    for (const url of this.objectUrls.values()) URL.revokeObjectURL(url);
    this.objectUrls.clear();
    this.overrides = {};
    this.linkError = null;
    this.forced = null;
    this.wifiConnectingUntil = 0;
    this.accessCode = '';
    this.sim = { ...this.sim, state: 'idle', progress: 0 };
    try {
      await idbClear();
    } catch {
      /* ignore */
    }
    this.persist();
    this.offlineUntil = Date.now() + 1800;
    this.log(0, 'I', 'Werkseinstellungen wiederhergestellt – Neustart');
    this.startedAt = Date.now() + 1800;
    setTimeout(() => {
      this.log(0, 'I', 'BambuTagger-FaceBuddy gestartet (Hotspot-Modus)');
    }, 1900);
  }

  setDemoSim(patch: Partial<DemoControls>) {
    this.sim = { ...this.sim, ...patch };
    this.timelineKey = '';
    this.persist();
  }
}

/** Static copy so the UI can explain prepare slots without the device. */
export function prepareSlotHint(slot: string): string {
  const copy = PREPARE_COPY[slot];
  if (copy) return copy.title;
  return '';
}
