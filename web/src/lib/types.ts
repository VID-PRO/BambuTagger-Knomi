import type { ReactionId } from '../generated/uiSpec';

export type ScreenState =
  | 'boot'
  | 'setup'
  | 'wifi_connecting'
  | 'no_printer'
  | 'printer_connecting'
  | 'idle'
  | 'prepare'
  | 'printing'
  | 'paused'
  | 'finished'
  | 'error'
  | 'ota'
  | 'sleep';

export type Tone = 'accent' | 'success' | 'warning' | 'danger' | 'muted';

/** Authoritative description of what the round display currently shows. */
export interface ScreenModel {
  state: ScreenState;
  reaction: ReactionId;
  gif: boolean;
  busy: boolean;
  status: string;
  statusTone: Tone;
  clock: string;
  date: string;
  printerName: string;
  job: string;
  /** "Plate N" shown below the job name (empty when unknown). */
  plate?: string;
  progress: number;
  eta: string;
  layer: string;
  nozzle: string;
  bed: string;
  chamber: string;
  title: string;
  subtitle: string;
  footer: string;
  /** FaceBuddy system notice (camera/preview error) shown in the printing view. */
  notice?: string;
  qr: string[] | null;
  otaProgress: number;
  showTemps: boolean;
  showJob: boolean;
  showClock: boolean;
  forced: string | null;
}

export type ReactionMode = 'alternate' | 'gif' | 'status';

export interface DisplayConfig {
  theme: string;
  accentOverride: string;
  brightness: number;
  dimAfterSec: number;
  rotation: number;
  showClock: boolean;
  use24h: boolean;
  showTemps: boolean;
  showJob: boolean;
  tzOffsetMin: number;
  reactionMode: ReactionMode;
  reactionSeconds: number;
}

export interface PrinterPublicConfig {
  host: string;
  serial: string;
  name: string;
  /** Optional direct printer IP for the print preview thumbnail (empty = same as host). */
  previewHost: string;
  accessCodeSet: boolean;
}

export interface WifiPublicConfig {
  ssid: string;
  passSet: boolean;
  hostname: string;
  apAlwaysOn: boolean;
  apSsid: string;
  apPassSet: boolean;
  apIp: string;
}

export interface ConfigResponse {
  display: DisplayConfig;
  printer: PrinterPublicConfig;
  wifi: WifiPublicConfig;
}

export type LinkError = 'none' | 'auth' | 'timeout' | 'refused' | 'tls' | 'network' | 'host';

export interface AmsSlot {
  id: number;
  present: boolean;
  type: string;
  color: string;
  remain: number;
}

export interface PrinterLive {
  configured: boolean;
  link: 'disabled' | 'connecting' | 'connected' | 'error';
  error: LinkError;
  errorDetail: string;
  host: string;
  serial: string;
  name: string;
  state: string;
  stgCur: number;
  progress: number;
  remainingMin: number;
  layerCur: number;
  layerTotal: number;
  plateNum?: number;
  job: string;
  nozzle: number;
  nozzleTarget: number;
  bed: number;
  bedTarget: number;
  chamber: number;
  speedPct: number;
  wifiSignal: number;
  hmsCount: number;
  hmsCode: string;
  hmsMsg: string;
  ams: AmsSlot[];
  updatedAgoSec: number;
  msgCount: number;
}

export interface ReleaseInfo {
  current: string;
  latest: string;
  update: boolean;
  size?: number;
}

export interface DeviceInfo {
  name: string;
  version: string;
  build: string;
  chip: string;
  mac: string;
  uptimeSec: number;
  heapFree: number;
  heapTotal: number;
  psramFree: number;
  psramTotal: number;
  flashUsed: number;
  flashTotal: number;
}

export interface NetworkInfo {
  mode: 'sta' | 'ap' | 'ap_sta' | 'offline';
  staConnected: boolean;
  ssid: string;
  ip: string;
  rssi: number;
  hostname: string;
  apActive: boolean;
  apSsid: string;
  apIp: string;
  apClients: number;
}

export interface ReactionOverride {
  slot: string;
  file: string;
  size: number;
  width: number;
  height: number;
  rev: number;
}

export interface ReactionsInfo {
  mode: ReactionMode;
  seconds: number;
  activeSlot: ReactionId;
  usedBytes: number;
  budgetBytes: number;
  maxFileBytes: number;
  overrides: Partial<Record<ReactionId, ReactionOverride>>;
}

export interface StatusResponse {
  meta: DeviceInfo;
  network: NetworkInfo;
  printer: PrinterLive;
  screen: ScreenModel;
  reactions: ReactionsInfo;
  ota: { active: boolean; progress: number; error: string };
  preview: string | null;
  nowMs: number;
  /** Increments whenever the device has decoded a new print-job preview thumbnail. */
  thumbRev?: number;
  /** True only while the stored thumbnail belongs to the current print job. */
  thumbValid?: boolean;
  /** True only while the stored camera still belongs to the current print job. */
  camValid?: boolean;
  /** Increments whenever the device has decoded a new live-camera still. */
  camRev?: number;
}

export interface WifiNetwork {
  ssid: string;
  rssi: number;
  auth: number;
  channel: number;
}

export interface DiscoveredPrinter {
  host: string;
  serial: string;
  model: string;
  name: string;
}

export type PrinterCommand = 'pause' | 'resume' | 'stop';

export interface PrinterUpdate {
  host: string;
  serial: string;
  name: string;
  accessCode?: string;
  previewHost?: string;
}

export interface WifiUpdate {
  ssid: string;
  pass?: string;
  hostname?: string;
}

export interface ApUpdate {
  apAlwaysOn: boolean;
  apSsid: string;
  apPass?: string;
  apIp: string;
}

export interface LogLine {
  t: number;
  level: 'I' | 'W' | 'E';
  msg: string;
}

export interface DemoControls {
  state: 'printing' | 'paused' | 'prepare' | 'idle' | 'finished' | 'failed';
  stgCur: number;
  progress: number;
  nozzle: number;
  nozzleTarget: number;
  bed: number;
  bedTarget: number;
  remainingMin: number;
  layerCur: number;
  layerTotal: number;
  job: string;
}
