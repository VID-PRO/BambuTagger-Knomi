import type {
  ApUpdate,
  ConfigResponse,
  DemoControls,
  DeviceInfo,
  DiscoveredPrinter,
  DisplayConfig,
  LogLine,
  PrinterCommand,
  PrinterUpdate,
  ReactionOverride,
  ReleaseInfo,
  StatusResponse,
  WifiNetwork,
  WifiUpdate,
} from './types';
import type { ReactionId } from '../generated/uiSpec';

export interface Backend {
  kind: 'live' | 'remote' | 'demo';
  baseUrl: string;
  getStatus(): Promise<StatusResponse>;
  getConfig(): Promise<ConfigResponse>;
  getLogs(): Promise<LogLine[]>;
  updateDisplay(display: DisplayConfig): Promise<ConfigResponse>;
  updatePrinter(update: PrinterUpdate): Promise<{ config: ConfigResponse; rebootRequired: boolean }>;
  updateWifi(update: WifiUpdate): Promise<{ config: ConfigResponse; rebootRequired: boolean }>;
  updateAp(update: ApUpdate): Promise<{ config: ConfigResponse; rebootRequired: boolean }>;
  scanWifi(): Promise<WifiNetwork[]>;
  scanPrinters(): Promise<DiscoveredPrinter[]>;
  printerCommand(cmd: PrinterCommand): Promise<void>;
  setPreview(state: string | null): Promise<void>;
  uploadReaction(slot: ReactionId, file: Blob, filename: string): Promise<{ override: ReactionOverride; config?: ConfigResponse }>;
  deleteReaction(slot: ReactionId): Promise<void>;
  reactionUrl(slot: ReactionId, rev: number): string;
  uploadFirmware(file: File, onProgress: (pct: number) => void): Promise<void>;
  checkRelease(): Promise<ReleaseInfo>;
  updateFromGithub(): Promise<{ tag?: string }>;
  reboot(): Promise<void>;
  factoryReset(): Promise<void>;
  /** Demo only: mutate the simulated printer. */
  setDemoSim?(patch: Partial<DemoControls>): void;
}

export class ApiError extends Error {
  status: number;
  constructor(message: string, status = 0) {
    super(message);
    this.status = status;
  }
}

async function httpJson<T>(base: string, path: string, init: RequestInit = {}, timeoutMs = 9000): Promise<T> {
  const ctrl = new AbortController();
  const timer = window.setTimeout(() => ctrl.abort(), timeoutMs);
  const headers: Record<string, string> = { ...(init.headers as Record<string, string> | undefined) };
  if (typeof init.body === 'string' && !headers['Content-Type']) headers['Content-Type'] = 'application/json';
  try {
    const res = await fetch(base + path, { ...init, headers, signal: ctrl.signal, cache: 'no-store' });
    const text = await res.text();
    let data: unknown = null;
    try {
      data = text ? JSON.parse(text) : null;
    } catch {
      /* not json */
    }
    if (!res.ok) {
      const msg = (data as { error?: string } | null)?.error || `${res.status} ${res.statusText}`;
      throw new ApiError(msg, res.status);
    }
    return data as T;
  } catch (err) {
    if (err instanceof ApiError) throw err;
    if ((err as Error).name === 'AbortError') throw new ApiError('Zeitüberschreitung – Gerät antwortet nicht.');
    throw new ApiError((err as Error).message || 'Netzwerkfehler');
  } finally {
    window.clearTimeout(timer);
  }
}

export async function probeDevice(base: string, timeoutMs = 1500): Promise<DeviceInfo | null> {
  try {
    return await httpJson<DeviceInfo>(base, '/api/meta', {}, timeoutMs);
  } catch {
    return null;
  }
}

export class HttpBackend implements Backend {
  kind: 'live' | 'remote';
  baseUrl: string;

  constructor(baseUrl: string, kind: 'live' | 'remote') {
    this.baseUrl = baseUrl.replace(/\/+$/, '');
    this.kind = kind;
  }

  getStatus() {
    return httpJson<StatusResponse>(this.baseUrl, '/api/status', {}, 4000);
  }
  getConfig() {
    return httpJson<ConfigResponse>(this.baseUrl, '/api/config');
  }
  async getLogs() {
    const r = await httpJson<{ lines: LogLine[] }>(this.baseUrl, '/api/logs');
    return r.lines ?? [];
  }
  updateDisplay(display: DisplayConfig) {
    return httpJson<ConfigResponse>(this.baseUrl, '/api/config/display', { method: 'PUT', body: JSON.stringify(display) });
  }
  updatePrinter(update: PrinterUpdate) {
    return httpJson<{ config: ConfigResponse; rebootRequired: boolean }>(this.baseUrl, '/api/config/printer', {
      method: 'PUT',
      body: JSON.stringify(update),
    });
  }
  updateWifi(update: WifiUpdate) {
    return httpJson<{ config: ConfigResponse; rebootRequired: boolean }>(this.baseUrl, '/api/config/wifi', {
      method: 'PUT',
      body: JSON.stringify(update),
    });
  }
  updateAp(update: ApUpdate) {
    return httpJson<{ config: ConfigResponse; rebootRequired: boolean }>(this.baseUrl, '/api/config/ap', {
      method: 'PUT',
      body: JSON.stringify(update),
    });
  }
  async scanWifi() {
    const r = await httpJson<{ networks: WifiNetwork[] }>(this.baseUrl, '/api/wifi/scan', { method: 'POST' }, 20000);
    return r.networks ?? [];
  }
  async scanPrinters() {
    const r = await httpJson<{ printers: DiscoveredPrinter[] }>(this.baseUrl, '/api/printer/scan', { method: 'POST' }, 15000);
    return r.printers ?? [];
  }
  async printerCommand(cmd: PrinterCommand) {
    await httpJson(this.baseUrl, '/api/printer/command', { method: 'POST', body: JSON.stringify({ cmd }) });
  }
  async setPreview(state: string | null) {
    await httpJson(this.baseUrl, '/api/preview', { method: 'POST', body: JSON.stringify({ state }) });
  }
  async uploadReaction(slot: ReactionId, file: Blob, filename: string) {
    const form = new FormData();
    form.append('file', file, filename);
    const ctrl = new AbortController();
    const timer = window.setTimeout(() => ctrl.abort(), 60000);
    try {
      const res = await fetch(`${this.baseUrl}/api/reactions/${slot}`, { method: 'POST', body: form, signal: ctrl.signal });
      const text = await res.text();
      let data: { error?: string; override?: ReactionOverride } = {};
      try {
        data = text ? JSON.parse(text) : {};
      } catch {
        /* ignore */
      }
      if (!res.ok || !data.override) throw new ApiError(data.error || `${res.status} ${res.statusText}`, res.status);
      return { override: data.override };
    } catch (err) {
      if (err instanceof ApiError) throw err;
      if ((err as Error).name === 'AbortError') throw new ApiError('Zeitüberschreitung beim Hochladen.');
      throw new ApiError((err as Error).message || 'Upload fehlgeschlagen');
    } finally {
      window.clearTimeout(timer);
    }
  }
  async deleteReaction(slot: ReactionId) {
    await httpJson(this.baseUrl, `/api/reactions/${slot}`, { method: 'DELETE' });
  }
  reactionUrl(slot: ReactionId, rev: number) {
    return `${this.baseUrl}/api/reactions/${slot}.gif?rev=${rev}`;
  }
  uploadFirmware(file: File, onProgress: (pct: number) => void) {
    return new Promise<void>((resolve, reject) => {
      const xhr = new XMLHttpRequest();
      xhr.open('POST', `${this.baseUrl}/api/ota`);
      xhr.timeout = 180000;
      xhr.upload.onprogress = (e) => {
        if (e.lengthComputable) onProgress(Math.round((e.loaded / e.total) * 100));
      };
      xhr.onload = () => {
        let data: { error?: string } = {};
        try {
          data = JSON.parse(xhr.responseText || '{}');
        } catch {
          /* ignore */
        }
        if (xhr.status >= 200 && xhr.status < 300) resolve();
        else reject(new ApiError(data.error || `Update fehlgeschlagen (${xhr.status})`, xhr.status));
      };
      xhr.onerror = () => reject(new ApiError('Verbindung während des Updates unterbrochen.'));
      xhr.ontimeout = () => reject(new ApiError('Zeitüberschreitung beim Update.'));
      const form = new FormData();
      form.append('firmware', file, file.name);
      xhr.send(form);
    });
  }
  async checkRelease(): Promise<ReleaseInfo> {
    const raw = await httpJson<{
      ok?: boolean;
      current?: string;
      latest?: string;
      update?: boolean;
      size?: number;
      error?: string;
    }>(this.baseUrl, '/api/ota/check', {}, 25000);
    if (raw.ok === false) throw new ApiError(raw.error || 'GitHub-Release konnte nicht geprüft werden.');
    return {
      current: raw.current || '',
      latest: raw.latest || raw.current || '',
      update: Boolean(raw.update),
      size: raw.size,
    };
  }
  async updateFromGithub(): Promise<{ tag?: string }> {
    const raw = await httpJson<{ ok?: boolean; tag?: string; error?: string }>(
      this.baseUrl,
      '/api/ota/github',
      { method: 'POST' },
      180000,
    );
    if (raw.ok === false) throw new ApiError(raw.error || 'Update fehlgeschlagen.');
    return { tag: raw.tag };
  }
  async reboot() {
    await httpJson(this.baseUrl, '/api/system/reboot', { method: 'POST' }, 4000);
  }
  async factoryReset() {
    await httpJson(this.baseUrl, '/api/system/reset', { method: 'POST', body: JSON.stringify({ confirm: 'RESET' }) }, 8000);
  }
}
