import React, { createContext, useCallback, useContext, useEffect, useMemo, useRef, useState } from 'react';
import type { ReactionId } from '../generated/uiSpec';
import { HttpBackend, probeDevice, type Backend } from './backend';
import { MockBackend } from './mock';
import { resolveTheme, type ThemeColors } from './themes';
import type {
  ApUpdate,
  ConfigResponse,
  DemoControls,
  DiscoveredPrinter,
  DisplayConfig,
  LogLine,
  PrinterCommand,
  PrinterUpdate,
  ReactionOverride,
  ScreenModel,
  StatusResponse,
  WifiNetwork,
  WifiUpdate,
} from './types';

const DEVICE_KEY = 'knomi.remoteDevice';

export interface ToastItem {
  id: number;
  kind: 'ok' | 'error' | 'info';
  text: string;
}

interface FaceBuddyContextValue {
  ready: boolean;
  backend: Backend | null;
  mode: 'live' | 'remote' | 'demo';
  status: StatusResponse | null;
  config: ConfigResponse | null;
  connected: boolean;
  lastError: string | null;
  toasts: ToastItem[];
  toast(text: string, kind?: ToastItem['kind']): void;
  dismissToast(id: number): void;
  refresh(): Promise<void>;
  setPreview(state: string | null): Promise<void>;
  updateDisplay(patch: Partial<DisplayConfig>): Promise<void>;
  updatePrinter(update: PrinterUpdate): Promise<{ rebootRequired: boolean }>;
  updateWifi(update: WifiUpdate): Promise<{ rebootRequired: boolean }>;
  updateAp(update: ApUpdate): Promise<{ rebootRequired: boolean }>;
  scanWifi(): Promise<WifiNetwork[]>;
  scanPrinters(): Promise<DiscoveredPrinter[]>;
  printerCommand(cmd: PrinterCommand): Promise<void>;
  uploadReaction(slot: ReactionId, file: Blob, filename: string): Promise<ReactionOverride>;
  deleteReaction(slot: ReactionId): Promise<void>;
  uploadFirmware(file: File, onProgress: (pct: number) => void): Promise<void>;
  checkRelease(): Promise<import('./types').ReleaseInfo>;
  updateFromGithub(): Promise<{ tag?: string }>;
  reboot(): Promise<void>;
  factoryReset(): Promise<void>;
  getLogs(): Promise<LogLine[]>;
  connectRemote(url: string): Promise<boolean>;
  switchToDemo(): void;
  demoSim: DemoControls | null;
  setDemoSim(patch: Partial<DemoControls>): void;
  theme: ThemeColors;
  previewModel: ScreenModel | null;
  gifSrc: string | null;
}

const FaceBuddyContext = createContext<FaceBuddyContextValue | null>(null);

function errText(e: unknown): string {
  return e instanceof Error ? e.message : String(e);
}

export function FaceBuddyProvider({ children }: { children: React.ReactNode }) {
  const [backend, setBackend] = useState<Backend | null>(null);
  const [status, setStatus] = useState<StatusResponse | null>(null);
  const [config, setConfig] = useState<ConfigResponse | null>(null);
  const [connected, setConnected] = useState(true);
  const [lastError, setLastError] = useState<string | null>(null);
  const [ready, setReady] = useState(false);
  const [toasts, setToasts] = useState<ToastItem[]>([]);
  const [demoSim, setDemoSimState] = useState<DemoControls | null>(null);
  const failRef = useRef(0);
  const displaySeq = useRef(0);
  const toastId = useRef(1);
  const backendRef = useRef<Backend | null>(null);
  backendRef.current = backend;

  const toast = useCallback((text: string, kind: ToastItem['kind'] = 'info') => {
    const id = toastId.current++;
    setToasts((t) => [...t.slice(-3), { id, kind, text }]);
    window.setTimeout(() => setToasts((t) => t.filter((x) => x.id !== id)), kind === 'error' ? 7000 : 4200);
  }, []);

  const dismissToast = useCallback((id: number) => {
    setToasts((t) => t.filter((x) => x.id !== id));
  }, []);

  // ---- backend detection -------------------------------------------------
  useEffect(() => {
    let cancelled = false;
    (async () => {
      const params = new URLSearchParams(window.location.search);
      const forcedDemo = params.get('demo') === '1';
      const paramDevice = params.get('device');
      try {
        if (paramDevice) localStorage.setItem(DEVICE_KEY, paramDevice);
        if (forcedDemo) localStorage.removeItem(DEVICE_KEY);
      } catch {
        /* ignore */
      }
      let saved: string | null = null;
      try {
        saved = localStorage.getItem(DEVICE_KEY);
      } catch {
        /* ignore */
      }
      const candidates: { base: string; kind: 'remote' | 'live' }[] = [];
      if (saved && !forcedDemo) candidates.push({ base: saved, kind: 'remote' });
      if (/^https?:$/.test(window.location.protocol) && !forcedDemo) candidates.push({ base: '', kind: 'live' });

      let found: Backend | null = null;
      for (const c of candidates) {
        if (c.base && c.base.replace(/\/+$/, '') === window.location.origin) continue;
        const meta = await probeDevice(c.base, c.kind === 'live' ? 2500 : 1600);
        if (meta) {
          found = new HttpBackend(c.base, c.kind);
          break;
        }
      }
      if (!found) {
        const mock = await MockBackend.create();
        found = mock;
        if (!cancelled) setDemoSimState(mock.sim);
      }
      if (!cancelled) setBackend(found);
    })();
    return () => {
      cancelled = true;
    };
  }, []);

  // ---- initial load + polling --------------------------------------------
  useEffect(() => {
    if (!backend) return;
    let cancelled = false;
    failRef.current = 0;
    (async () => {
      try {
        const cfg = await backend.getConfig();
        if (!cancelled) setConfig(cfg);
      } catch (e) {
        if (!cancelled) setLastError(errText(e));
      }
      try {
        const st = await backend.getStatus();
        if (!cancelled) {
          setStatus(st);
          setConnected(true);
        }
      } catch (e) {
        if (!cancelled) setLastError(errText(e));
      }
      if (!cancelled) setReady(true);
    })();

    let stopped = false;
    let timer = 0;
    const tick = async () => {
      if (stopped) return;
      if (document.hidden) {
        timer = window.setTimeout(tick, 600);
        return;
      }
      try {
        const s = await backend.getStatus();
        if (stopped) return;
        failRef.current = 0;
        setStatus(s);
        setConnected(true);
        setLastError(null);
      } catch (e) {
        failRef.current++;
        if (failRef.current >= 2 && !stopped) {
          setConnected(false);
          setLastError(errText(e));
        }
      }
      if (!stopped) timer = window.setTimeout(tick, backend.kind === 'demo' ? 250 : 400);
    };
    timer = window.setTimeout(tick, 250);
    const onVisible = () => {
      if (!document.hidden) {
        window.clearTimeout(timer);
        void tick();
      }
    };
    document.addEventListener('visibilitychange', onVisible);
    return () => {
      cancelled = true;
      stopped = true;
      window.clearTimeout(timer);
      document.removeEventListener('visibilitychange', onVisible);
    };
  }, [backend]);

  const refresh = useCallback(async () => {
    const b = backendRef.current;
    if (!b) return;
    try {
      const s = await b.getStatus();
      setStatus(s);
      setConnected(true);
      setLastError(null);
    } catch (e) {
      setLastError(errText(e));
    }
  }, []);

  const theme = useMemo(() => {
    const d = config?.display;
    return resolveTheme(d?.theme ?? 'mint', d?.accentOverride);
  }, [config?.display?.theme, config?.display?.accentOverride]);

  const withToast = useCallback(
    async <T,>(fn: () => Promise<T>, okMsg?: string): Promise<T> => {
      try {
        const r = await fn();
        if (okMsg) toast(okMsg, 'ok');
        return r;
      } catch (e) {
        toast(errText(e), 'error');
        throw e;
      }
    },
    [toast],
  );

  const requireBackend = useCallback((): Backend => {
    if (!backendRef.current) throw new Error('Backend nicht bereit');
    return backendRef.current;
  }, []);

  const setPreview = useCallback(
    async (state: string | null) => {
      const b = requireBackend();
      try {
        await b.setPreview(state);
        await refresh();
      } catch (e) {
        toast(errText(e), 'error');
      }
    },
    [refresh, requireBackend, toast],
  );

  const updateDisplay = useCallback(
    async (patch: Partial<DisplayConfig>) => {
      const b = requireBackend();
      const seq = ++displaySeq.current;
      let previous: DisplayConfig | null = null;
      setConfig((c) => {
        if (!c) return c;
        previous = c.display;
        return { ...c, display: { ...c.display, ...patch } };
      });
      const base = (previous as DisplayConfig | null) ?? (await b.getConfig()).display;
      const next: DisplayConfig = { ...base, ...patch };
      try {
        const cfg = await b.updateDisplay(next);
        if (seq === displaySeq.current) setConfig(cfg);
      } catch (e) {
        if (seq === displaySeq.current) {
          setConfig((c) => (c && previous ? { ...c, display: previous } : c));
        }
        toast(errText(e), 'error');
      }
    },
    [requireBackend, toast],
  );

  const updatePrinter = useCallback(
    async (update: PrinterUpdate) => {
      const b = requireBackend();
      const r = await withToast(() => b.updatePrinter(update), 'Drucker gespeichert');
      setConfig(r.config);
      await refresh();
      return { rebootRequired: r.rebootRequired };
    },
    [refresh, requireBackend, withToast],
  );

  const updateWifi = useCallback(
    async (update: WifiUpdate) => {
      const b = requireBackend();
      const r = await withToast(() => b.updateWifi(update), 'WLAN gespeichert');
      setConfig(r.config);
      await refresh();
      return { rebootRequired: r.rebootRequired };
    },
    [refresh, requireBackend, withToast],
  );

  const updateAp = useCallback(
    async (update: ApUpdate) => {
      const b = requireBackend();
      const r = await withToast(() => b.updateAp(update), 'Hotspot gespeichert');
      setConfig(r.config);
      await refresh();
      return { rebootRequired: r.rebootRequired };
    },
    [refresh, requireBackend, withToast],
  );

  const scanWifi = useCallback(() => requireBackend().scanWifi(), [requireBackend]);
  const scanPrinters = useCallback(() => requireBackend().scanPrinters(), [requireBackend]);

  const printerCommand = useCallback(
    async (cmd: PrinterCommand) => {
      const b = requireBackend();
      try {
        await b.printerCommand(cmd);
        const labels: Record<PrinterCommand, string> = { pause: 'Druck pausiert', resume: 'Druck fortgesetzt', stop: 'Druck abgebrochen' };
        toast(labels[cmd], 'ok');
        window.setTimeout(() => void refresh(), 300);
      } catch (e) {
        toast(errText(e), 'error');
      }
    },
    [refresh, requireBackend, toast],
  );

  const uploadReaction = useCallback(
    async (slot: ReactionId, file: Blob, filename: string) => {
      const b = requireBackend();
      const r = await b.uploadReaction(slot, file, filename);
      toast(`Reaktion „${slot}“ gespeichert`, 'ok');
      await refresh();
      return r.override;
    },
    [refresh, requireBackend, toast],
  );

  const deleteReaction = useCallback(
    async (slot: ReactionId) => {
      const b = requireBackend();
      await withToast(() => b.deleteReaction(slot), 'Eigene Reaktion zurückgesetzt');
      await refresh();
    },
    [refresh, requireBackend, withToast],
  );

  const uploadFirmware = useCallback(
    async (file: File, onProgress: (pct: number) => void) => {
      const b = requireBackend();
      await b.uploadFirmware(file, onProgress);
    },
    [requireBackend],
  );

  const checkRelease = useCallback(
    () => requireBackend().checkRelease(),
    [requireBackend],
  );

  const updateFromGithub = useCallback(
    () => requireBackend().updateFromGithub(),
    [requireBackend],
  );

  const reboot = useCallback(async () => {
    const b = requireBackend();
    try {
      await b.reboot();
      toast('Neustart wird durchgeführt …', 'info');
    } catch (e) {
      toast(errText(e), 'error');
    }
  }, [requireBackend, toast]);

  const factoryReset = useCallback(async () => {
    const b = requireBackend();
    try {
      await b.factoryReset();
      displaySeq.current++;
      try {
        const [cfg, st] = await Promise.all([b.getConfig(), b.getStatus()]);
        setConfig(cfg);
        setStatus(st);
      } catch {
        /* device is rebooting */
      }
      if (b instanceof MockBackend) setDemoSimState(b.sim);
      toast('Werkseinstellungen wiederhergestellt – Gerät startet neu', 'ok');
    } catch (e) {
      toast(errText(e), 'error');
    }
  }, [requireBackend, toast]);

  const getLogs = useCallback(() => requireBackend().getLogs(), [requireBackend]);

  const connectRemote = useCallback(
    async (url: string) => {
      const cleaned = url.trim().replace(/\/+$/, '');
      if (!/^https?:\/\//i.test(cleaned)) {
        toast('Bitte eine vollständige Adresse angeben, z. B. http://192.168.1.87', 'error');
        return false;
      }
      const meta = await probeDevice(cleaned, 2500);
      if (!meta) {
        toast(`Kein FaceBuddy unter ${cleaned} erreichbar.`, 'error');
        return false;
      }
      try {
        localStorage.setItem(DEVICE_KEY, cleaned);
      } catch {
        /* ignore */
      }
      const b = new HttpBackend(cleaned, 'remote');
      setReady(false);
      setStatus(null);
      setDemoSimState(null);
      setBackend(b);
      toast(`Mit ${meta.name} unter ${cleaned} verbunden`, 'ok');
      return true;
    },
    [toast],
  );

  const switchToDemo = useCallback(() => {
    try {
      localStorage.removeItem(DEVICE_KEY);
    } catch {
      /* ignore */
    }
    (async () => {
      const mock = await MockBackend.create();
      setReady(false);
      setStatus(null);
      setDemoSimState(mock.sim);
      setBackend(mock);
    })();
  }, []);

  const setDemoSim = useCallback(
    (patch: Partial<DemoControls>) => {
      const b = backendRef.current;
      if (b instanceof MockBackend) {
        b.setDemoSim(patch);
        setDemoSimState({ ...b.sim });
        window.setTimeout(() => void refresh(), 30);
      }
    },
    [refresh],
  );

  const previewModel = status?.screen ?? null;

  const gifSrc = useMemo(() => {
    if (!status || !backend || !previewModel || !previewModel.gif) return null;
    const ov = status.reactions.overrides[previewModel.reaction];
    if (!ov) return null;
    return backend.reactionUrl(previewModel.reaction, ov.rev);
  }, [status, backend, previewModel]);

  const value: FaceBuddyContextValue = {
    ready,
    backend,
    mode: backend?.kind ?? 'demo',
    status,
    config,
    connected,
    lastError,
    toasts,
    toast,
    dismissToast,
    refresh,
    setPreview,
    updateDisplay,
    updatePrinter,
    updateWifi,
    updateAp,
    scanWifi,
    scanPrinters,
    printerCommand,
    uploadReaction,
    deleteReaction,
    uploadFirmware,
    checkRelease,
    updateFromGithub,
    reboot,
    factoryReset,
    getLogs,
    connectRemote,
    switchToDemo,
    demoSim,
    setDemoSim,
    theme,
    previewModel,
    gifSrc,
  };

  return <FaceBuddyContext.Provider value={value}>{children}</FaceBuddyContext.Provider>;
}

export function useFaceBuddy(): FaceBuddyContextValue {
  const ctx = useContext(FaceBuddyContext);
  if (!ctx) throw new Error('useFaceBuddy must be used inside FaceBuddyProvider');
  return ctx;
}
