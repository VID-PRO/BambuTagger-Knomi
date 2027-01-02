import { useCallback, useEffect, useRef, useState } from 'react';
import { CloudDownload, Cpu, FileUp, HardDrive, RefreshCw, RotateCcw, ScrollText, ShieldAlert, Terminal, UploadCloud } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, MetaRow, Modal, ProgressBar, TextField, Toggle } from '../components/ui';
import { formatBytes, formatUptime } from '../lib/format';
import { useFaceBuddy } from '../lib/store';
import type { LogLine, ReleaseInfo } from '../lib/types';

const sleep = (ms: number) => new Promise<void>((r) => window.setTimeout(r, ms));
const MAX_FW_BYTES = 4.5 * 1024 * 1024;

type OtaPhase = 'idle' | 'uploading' | 'installing' | 'done' | 'error';
type GhPhase = 'idle' | 'checking' | 'starting' | 'installing' | 'done' | 'error';

export function FirmwarePage() {
  const k = useFaceBuddy();
  const s = k.status;

  const [file, setFile] = useState<File | null>(null);
  const [fileError, setFileError] = useState<string | null>(null);
  const [phase, setPhase] = useState<OtaPhase>('idle');
  const [progress, setProgress] = useState(0);
  const [otaError, setOtaError] = useState<string | null>(null);
  const [dragging, setDragging] = useState(false);
  const fileRef = useRef<HTMLInputElement>(null);

  const [ghRelease, setGhRelease] = useState<ReleaseInfo | null>(null);
  const [ghPhase, setGhPhase] = useState<GhPhase>('idle');
  const [ghError, setGhError] = useState<string | null>(null);

  const checkRelease = async (silent = false) => {
    if (!k.backend) return;
    if (!silent) setGhError(null);
    setGhPhase((p) => (p === 'installing' || p === 'starting' ? p : 'checking'));
    try {
      const r = await k.checkRelease();
      setGhRelease(r);
      setGhError(null);
      setGhPhase((p) => (p === 'installing' || p === 'starting' ? p : 'idle'));
    } catch (e) {
      setGhError(e instanceof Error ? e.message : String(e));
      setGhPhase((p) => (p === 'installing' || p === 'starting' ? p : 'error'));
    }
  };

  useEffect(() => {
    void checkRelease(true);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  const [rebootOpen, setRebootOpen] = useState(false);
  const [resetOpen, setResetOpen] = useState(false);
  const [resetText, setResetText] = useState('');
  const [resetting, setResetting] = useState(false);

  const [logs, setLogs] = useState<LogLine[] | null>(null);
  const [logsLoading, setLogsLoading] = useState(false);
  const [logsAuto, setLogsAuto] = useState(true);
  const [logsError, setLogsError] = useState<string | null>(null);
  const logBoxRef = useRef<HTMLPreElement>(null);

  const loadLogs = useCallback(async () => {
    setLogsLoading(true);
    setLogsError(null);
    try {
      const lines = await k.getLogs();
      setLogs(lines);
    } catch (e) {
      setLogsError(e instanceof Error ? e.message : String(e));
    } finally {
      setLogsLoading(false);
    }
  }, [k]);

  useEffect(() => {
    void loadLogs();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  useEffect(() => {
    if (!logsAuto) return;
    const t = window.setInterval(() => {
      if (!document.hidden) void loadLogs();
    }, 3000);
    return () => window.clearInterval(t);
  }, [logsAuto, loadLogs]);

  useEffect(() => {
    if (logBoxRef.current) logBoxRef.current.scrollTop = logBoxRef.current.scrollHeight;
  }, [logs]);

  if (!s) return <PageLoading />;
  const m = s.meta;
  const heapUsed = m.heapTotal - m.heapFree;
  const psramUsed = m.psramTotal - m.psramFree;

  const pickFile = (f: File | null | undefined) => {
    setOtaError(null);
    setFileError(null);
    if (f) {
      setFileError(null);
      if (!f.name.toLowerCase().endsWith('.bin')) {
        setFile(null);
        setFileError('Bitte eine Firmware-Datei im .bin-Format auswählen.');
        return;
      }
      if (f.size > MAX_FW_BYTES) {
        setFile(null);
        setFileError(`Die Datei ist ${formatBytes(f.size)} groß – maximal ${formatBytes(MAX_FW_BYTES)} sind möglich.`);
        return;
      }
      setFile(f);
      if (phase === 'done' || phase === 'error') {
        setPhase('idle');
        setProgress(0);
      }
    }
  };

  const startOta = async () => {
    if (!file || !k.backend) return;
    setPhase('uploading');
    setProgress(0);
    setOtaError(null);
    const backend = k.backend;
    try {
      await k.uploadFirmware(file, (p) => setProgress(p));
      setProgress(100);
      setPhase('installing');
      const t0 = Date.now();
      let sawOffline = false;
      let back = false;
      await sleep(1200);
      while (Date.now() - t0 < 90000) {
        try {
          await backend.getStatus();
          if (sawOffline || Date.now() - t0 > 6500) {
            back = true;
            break;
          }
        } catch {
          sawOffline = true;
        }
        await sleep(700);
      }
      if (!back) throw new Error('Das Gerät hat sich nach dem Update nicht wieder gemeldet. Bitte Strom prüfen und die Seite neu laden.');
      await k.refresh();
      setPhase('done');
      setFile(null);
      k.toast('Firmware-Update erfolgreich abgeschlossen', 'ok');
    } catch (e) {
      setOtaError(e instanceof Error ? e.message : String(e));
      setPhase('error');
    }
  };

  const ghBusy = ghPhase === 'starting' || ghPhase === 'installing';
  const ghStatusText =
    ghPhase === 'starting'
      ? 'Verbindung zu GitHub wird aufgebaut …'
      : ghPhase === 'installing'
        ? 'Update wird geladen und geschrieben, Gerät startet neu …'
        : '';

  const installFromGithub = async () => {
    const backend = k.backend;
    if (!backend) return;
    setGhError(null);
    setGhPhase('starting');
    try {
      await k.updateFromGithub();
      setGhPhase('installing');
      const t0 = Date.now();
      let sawOffline = false;
      let back = false;
      await sleep(1200);
      while (Date.now() - t0 < 90000) {
        try {
          await backend.getStatus();
          if (sawOffline || Date.now() - t0 > 6500) {
            back = true;
            break;
          }
        } catch {
          sawOffline = true;
        }
        await sleep(700);
      }
      if (!back) {
        throw new Error('Das Gerät hat sich nach dem Update nicht wieder gemeldet. Bitte Strom prüfen und die Seite neu laden.');
      }
      await k.refresh();
      setGhRelease((r) => (r ? { ...r, update: false } : r));
      setGhPhase('done');
      k.toast('Firmware-Update von GitHub erfolgreich abgeschlossen', 'ok');
    } catch (e) {
      setGhError(e instanceof Error ? e.message : String(e));
      setGhPhase('error');
      void k.refresh();
    }
  };

  const doReset = async () => {
    if (resetText.trim().toUpperCase() !== 'RESET') return;
    setResetting(true);
    try {
      await k.factoryReset();
      setResetOpen(false);
      setResetText('');
    } finally {
      setResetting(false);
    }
  };

  return (
    <>
      <PageHeader
        eyebrow="FIRMWARE · OTA & DIAGNOSE"
        title={
          <>
            Aktuell bleiben. <span className="accent">Ohne USB-Kabel.</span>
          </>
        }
        lead="Spiele neue Firmware direkt im Browser über OTA ein, prüfe Speicher und Laufzeit oder starte das Gerät neu. Deine Einstellungen und GIFs bleiben dabei erhalten."
      />

      <div className="two-col">
        <Card eyebrow="SYSTEM" title="Gerät & Version" action={<Badge tone="accent">v{m.version}</Badge>}>
          <div className="meta-grid">
            <MetaRow label="Firmware" value={`BambuTagger-FaceBuddy ${m.version}`} />
            <MetaRow label="Build" value={m.build} mono />
            <MetaRow label="Prozessor" value={m.chip} />
            <MetaRow label="MAC-Adresse" value={m.mac} mono />
            <MetaRow label="Laufzeit" value={formatUptime(m.uptimeSec)} />
            <MetaRow label="Hostname" value={`${s.network.hostname}.local`} />
          </div>
        </Card>

        <Card eyebrow="RESSOURCEN" title="Speicher">
          <div className="res-list">
            <div className="res-row">
              <div className="res-head">
                <span><Cpu size={14} /> Interner RAM</span>
                <span className="mono small">{formatBytes(heapUsed)} / {formatBytes(m.heapTotal)}</span>
              </div>
              <ProgressBar value={heapUsed} max={m.heapTotal} tone={heapUsed / m.heapTotal > 0.85 ? 'warning' : 'accent'} />
            </div>
            <div className="res-row">
              <div className="res-head">
                <span><HardDrive size={14} /> PSRAM</span>
                <span className="mono small">{formatBytes(psramUsed)} / {formatBytes(m.psramTotal)}</span>
              </div>
              <ProgressBar value={psramUsed} max={m.psramTotal} tone={psramUsed / m.psramTotal > 0.85 ? 'warning' : 'accent'} />
            </div>
            <div className="res-row">
              <div className="res-head">
                <span><FileUp size={14} /> App-Partition</span>
                <span className="mono small">{formatBytes(m.flashUsed)} / {formatBytes(m.flashTotal)}</span>
              </div>
              <ProgressBar value={m.flashUsed} max={m.flashTotal} tone="accent" />
            </div>
            <div className="res-row">
              <div className="res-head">
                <span><UploadCloud size={14} /> GIF-Speicher</span>
                <span className="mono small">{formatBytes(s.reactions.usedBytes)} / {formatBytes(s.reactions.budgetBytes)}</span>
              </div>
              <ProgressBar value={s.reactions.usedBytes} max={s.reactions.budgetBytes} tone="accent" />
            </div>
          </div>
        </Card>
      </div>

      <Card
        eyebrow="GITHUB-RELEASE"
        title="Ein-Klick-Update"
        subtitle="Prüft das neueste Release auf GitHub und installiert die passende firmware.bin direkt auf dem FaceBuddy."
        action={
          <Button
            variant="outline"
            size="sm"
            icon={<RefreshCw size={14} />}
            onClick={() => void checkRelease()}
            loading={ghPhase === 'checking'}
            disabled={ghBusy}
          >
            Erneut prüfen
          </Button>
        }
      >
        <div className="rel-row">
          <div className="rel-versions">
            <div className="rel-version">
              <span className="field-label">Installiert</span>
              <strong>v{m.version}</strong>
            </div>
            <div className="rel-version">
              <span className="field-label">Neuestes Release</span>
              <strong className="tone-text-accent">
                {ghRelease ? ghRelease.latest : ghPhase === 'checking' ? 'Prüfe …' : '—'}
              </strong>
            </div>
            {ghRelease && ghPhase !== 'checking' && (
              <Badge tone={ghRelease.update ? 'warning' : 'accent'} dot>
                {ghRelease.update ? 'Update verfügbar' : 'Aktuell'}
              </Badge>
            )}
          </div>
          {ghStatusText && (
            <div className="ota-progress">
              <div className="slider-head">
                <span className="field-label">{ghStatusText}</span>
                <span className="slider-value">Bitte warten</span>
              </div>
              <ProgressBar value={100} tone="accent" />
            </div>
          )}
          {ghError && (
            <Callout tone="danger" title="GitHub-Update nicht möglich">
              {ghError}
            </Callout>
          )}
          {ghPhase === 'done' && (
            <Callout tone="success" title="Update abgeschlossen">
              Das FaceBuddy läuft mit der neuen Firmware. Deine Einstellungen und Reaktionen bleiben erhalten.
            </Callout>
          )}
        </div>
        <div className="hero-actions">
          <Button
            icon={<CloudDownload size={16} />}
            onClick={() => void installFromGithub()}
            loading={ghBusy}
            disabled={ghBusy || !ghRelease || !ghRelease.update}
          >
            {ghBusy
              ? 'Update läuft …'
              : ghRelease?.update
                ? `Version ${ghRelease.latest} installieren`
                : 'Kein Update verfügbar'}
          </Button>
          <span className="muted small">Erfordert eine aktive WLAN-Verbindung mit Internetzugang zu GitHub.</span>
        </div>
      </Card>

      <Card
        eyebrow="FIRMWARE-UPDATE"
        title="OTA-Update"
        subtitle="Lade die passende .bin-Datei (z. B. aus einem GitHub-Release) hoch. Das Gerät prüft das Abbild, schreibt es in die freie Partition und startet neu."
        className={dragging ? 'is-dragging' : ''}
        onDragOver={(e) => {
          e.preventDefault();
          setDragging(true);
        }}
        onDragLeave={() => setDragging(false)}
        onDrop={(e) => {
          e.preventDefault();
          setDragging(false);
          pickFile(e.dataTransfer.files?.[0]);
        }}
      >
        <input
          ref={fileRef}
          type="file"
          accept=".bin,application/octet-stream"
          hidden
          onChange={(e) => {
            pickFile(e.target.files?.[0]);
            e.target.value = '';
          }}
        />
        <div className="ota-layout">
          <div className="ota-drop">
            <UploadCloud size={26} />
            <strong>{file ? file.name : 'Firmware-Datei hierher ziehen'}</strong>
            <span className="muted small">{file ? formatBytes(file.size) : 'oder auswählen (.bin, max. 4,5 MB)'}</span>
            <Button variant="outline" size="sm" onClick={() => fileRef.current?.click()} disabled={phase === 'uploading' || phase === 'installing'}>
              {file ? 'Andere Datei wählen' : 'Datei auswählen'}
            </Button>
          </div>
          <div className="ota-side">
            {fileError && (
              <Callout tone="danger" title="Datei nicht geeignet">
                {fileError}
              </Callout>
            )}
            {otaError && (
              <Callout tone="danger" title="Update fehlgeschlagen">
                {otaError}
              </Callout>
            )}
            {phase === 'done' && (
              <Callout tone="success" title="Update abgeschlossen">
                Das FaceBuddy läuft mit der neuen Firmware. Deine Einstellungen und Reaktionen bleiben erhalten.
              </Callout>
            )}
            {(phase === 'uploading' || phase === 'installing') && (
              <div className="ota-progress">
                <div className="slider-head">
                  <span className="field-label">{phase === 'uploading' ? 'Wird übertragen …' : 'Wird installiert, Gerät startet neu …'}</span>
                  <span className="slider-value">{phase === 'uploading' ? `${progress}%` : 'Bitte warten'}</span>
                </div>
                <ProgressBar value={phase === 'uploading' ? progress : 100} tone="accent" />
              </div>
            )}
            <ul className="ota-notes">
              <li>Das Gerät während des Updates nicht vom Strom trennen.</li>
              <li>Die Firmware wird vor dem Schreiben geprüft; ein beschädigtes Abbild wird abgelehnt.</li>
              <li>Nach dem Neustart ist das FaceBuddy unter derselben Adresse erreichbar.</li>
            </ul>
            <Button icon={<FileUp size={16} />} onClick={() => void startOta()} loading={phase === 'uploading' || phase === 'installing'} disabled={!file || phase === 'uploading' || phase === 'installing'}>
              {phase === 'uploading' ? 'Übertrage …' : phase === 'installing' ? 'Installiere …' : 'Firmware installieren'}
            </Button>
          </div>
        </div>
        {dragging && (
          <div className="drop-overlay">
            <UploadCloud size={22} /> Firmware hier ablegen
          </div>
        )}
      </Card>

      <div className="two-col">
        <Card eyebrow="NEUSTART" title="Gerät neu starten" subtitle="Beendet alle Verbindungen und startet das Display neu. Einstellungen bleiben erhalten.">
          <div className="danger-actions">
            <Button variant="outline" icon={<RotateCcw size={16} />} onClick={() => setRebootOpen(true)}>
              Neustart
            </Button>
            <Button variant="danger-ghost" icon={<ShieldAlert size={16} />} onClick={() => setResetOpen(true)}>
              Werkseinstellungen
            </Button>
          </div>
          <p className="field-hint">
            Ein Werksreset löscht WLAN, Druckerbindung, Design und eigene GIFs. Danach startet das FaceBuddy im Hotspot-Modus mit der Adresse <code>192.168.254.1</code>.
          </p>
        </Card>

        <Card
          eyebrow="PROTOKOLL"
          title="Systemprotokoll"
          subtitle="Die letzten Ereignisse seit dem Start – hilfreich bei der Fehlersuche."
          action={
            <Button variant="ghost" size="sm" icon={<RefreshCw size={14} />} onClick={() => void loadLogs()} loading={logsLoading}>
              Aktualisieren
            </Button>
          }
        >
          <div className="log-toolbar">
            <Toggle label="Automatisch aktualisieren" checked={logsAuto} onChange={setLogsAuto} />
            <span className="muted small inline-flex gap-xs"><Terminal size={13} /> {logs ? `${logs.length} Zeilen` : '–'}</span>
          </div>
          {logsError && <Callout tone="danger" title="Protokoll nicht verfügbar">{logsError}</Callout>}
          <pre className="log-view" ref={logBoxRef}>
            {logs === null
              ? 'Lade Protokoll …'
              : logs.length === 0
                ? 'Noch keine Einträge.'
                : logs
                    .map((l) => `[${String(Math.floor(l.t)).padStart(5, ' ')}s] ${l.level}  ${l.msg}`)
                    .join('\n')}
          </pre>
        </Card>
      </div>

      <Modal
        open={rebootOpen}
        title="FaceBuddy neu starten?"
        onClose={() => setRebootOpen(false)}
        footer={
          <>
            <Button variant="ghost" onClick={() => setRebootOpen(false)}>
              Abbrechen
            </Button>
            <Button
              icon={<RotateCcw size={16} />}
              onClick={() => {
                setRebootOpen(false);
                void k.reboot();
              }}
            >
              Jetzt neu starten
            </Button>
          </>
        }
      >
        <p>Das Display ist für einige Sekunden nicht erreichbar. Die Web-Oberfläche verbindet sich danach automatisch wieder.</p>
      </Modal>

      <Modal
        open={resetOpen}
        title="Auf Werkseinstellungen zurücksetzen?"
        onClose={() => {
          setResetOpen(false);
          setResetText('');
        }}
        footer={
          <>
            <Button
              variant="ghost"
              onClick={() => {
                setResetOpen(false);
                setResetText('');
              }}
            >
              Abbrechen
            </Button>
            <Button variant="danger" icon={<ShieldAlert size={16} />} disabled={resetText.trim().toUpperCase() !== 'RESET'} loading={resetting} onClick={() => void doReset()}>
              Alles löschen &amp; zurücksetzen
            </Button>
          </>
        }
      >
        <p>
          Dabei werden <strong>WLAN-Zugang, Druckerbindung, Design-Einstellungen und alle eigenen GIF-Reaktionen</strong> unwiderruflich gelöscht. Das FaceBuddy startet anschließend im Hotspot-Modus.
        </p>
        <TextField
          label="Zur Bestätigung RESET eingeben"
          placeholder="RESET"
          value={resetText}
          onChange={(e) => setResetText(e.target.value)}
          autoComplete="off"
          spellCheck={false}
        />
      </Modal>
    </>
  );
}
