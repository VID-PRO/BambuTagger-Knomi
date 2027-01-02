import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { Eye, EyeOff, Film, MonitorPlay, RotateCcw, Trash2, UploadCloud } from 'lucide-react';
import { uiSpec, type ReactionId } from '../generated/uiSpec';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { RoundDisplay } from '../components/RoundDisplay';
import { Badge, Button, Callout, Card, ProgressBar, Slider } from '../components/ui';
import { formatBytes } from '../lib/format';
import { inspectGif, type GifInfo } from '../lib/gif';
import { buildScreenModel, demoPrinterFor } from '../lib/screen';
import { useFaceBuddy } from '../lib/store';
import type { DisplayConfig } from '../lib/types';

const REACTIONS = uiSpec.reactions;
const MODES = uiSpec.reactionModes;

const SLOT_HINTS: Record<string, string> = {
  idle: 'Der Drucker ist bereit und wartet auf den nächsten Auftrag.',
  prepare: 'Allgemeine Vorbereitung, wenn kein spezieller Schritt erkannt wird.',
  heating_nozzle: 'Die Düse wird aufgeheizt (z. B. Statusstufe 7 oder 15).',
  heating_bed: 'Das Druckbett oder die Kammer wird aufgeheizt (Statusstufe 2, 49, 54).',
  homing: 'Die Achsen werden referenziert (Statusstufe 13, 59).',
  bed_leveling: 'Das Druckbett wird nivelliert / vermessen (Statusstufe 1, 40, 47, 48).',
  nozzle_cleaning: 'Die Düse wird gereinigt (Statusstufe 14).',
  calibrating: 'Kalibrierung von Fluss, Resonanz oder Motorgeräusch.',
  filament_change: 'Filamentwechsel während der Vorbereitung (Statusstufe 4).',
  filament_unload: 'Filament wird entladen (Statusstufe 22).',
  filament_load: 'Neues Filament wird geladen (Statusstufe 24).',
  cooling_chamber: 'Die Kammer kühlt ab (Statusstufe 29, 50).',
  printing: 'Es wird gerade gedruckt (gcode_state = RUNNING).',
  paused: 'Der Druck ist pausiert (gcode_state = PAUSE).',
  finished: 'Der Druck ist fertig (gcode_state = FINISH).',
  failed: 'Der Druck ist fehlgeschlagen oder der Drucker meldet einen HMS-Fehler.',
};

function reactionLabel(id: string): string {
  return REACTIONS.find((r) => r.id === id)?.de ?? id;
}

interface StagedFile {
  file: File;
  name: string;
  url: string;
  info: GifInfo;
}

export function ReactionsPage() {
  const k = useFaceBuddy();
  const s = k.status;
  const cfg = k.config;
  const [slot, setSlot] = useState<ReactionId>('printing');
  const [staged, setStaged] = useState<StagedFile | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [uploading, setUploading] = useState(false);
  const [deleting, setDeleting] = useState(false);
  const [dragging, setDragging] = useState(false);
  const fileRef = useRef<HTMLInputElement>(null);
  const stagedRef = useRef<StagedFile | null>(null);
  stagedRef.current = staged;

  useEffect(() => {
    return () => {
      if (stagedRef.current) URL.revokeObjectURL(stagedRef.current.url);
    };
  }, []);

  const clearStaged = useCallback(() => {
    setStaged((prev) => {
      if (prev) URL.revokeObjectURL(prev.url);
      return null;
    });
  }, []);

  useEffect(() => {
    clearStaged();
    setError(null);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [slot]);

  const used = s?.reactions.usedBytes ?? 0;
  const budget = s?.reactions.budgetBytes ?? uiSpec.gif.totalBytes;
  const maxFile = s?.reactions.maxFileBytes ?? uiSpec.gif.maxFileBytes;
  const overrides = s?.reactions.overrides ?? {};
  const activeOverride = overrides[slot];
  const display = cfg?.display;

  const handleFile = useCallback(
    async (file: File | null | undefined) => {
      if (!file || !display) return;
      setError(null);
      const existing = overrides[slot];
      const otherUsed = used - (existing?.size ?? 0);
      const v = await inspectGif(file, otherUsed);
      if (!v.ok || !v.info) {
        setError(v.error ?? 'Das GIF konnte nicht gelesen werden.');
        return;
      }
      clearStaged();
      const url = URL.createObjectURL(file);
      setStaged({ file, name: file.name, url, info: v.info });
    },
    [clearStaged, display, overrides, slot, used],
  );

  const onPickFile = (e: React.ChangeEvent<HTMLInputElement>) => {
    const f = e.target.files?.[0];
    e.target.value = '';
    void handleFile(f);
  };

  const onDrop = (e: React.DragEvent) => {
    e.preventDefault();
    setDragging(false);
    const f = e.dataTransfer.files?.[0];
    void handleFile(f);
  };

  const applyStaged = async () => {
    if (!staged) return;
    setUploading(true);
    setError(null);
    try {
      await k.uploadReaction(slot, staged.file, staged.name);
      clearStaged();
    } catch (err) {
      setError(err instanceof Error ? err.message : String(err));
    } finally {
      setUploading(false);
    }
  };

  const resetOverride = async () => {
    setDeleting(true);
    setError(null);
    try {
      await k.deleteReaction(slot);
      clearStaged();
    } finally {
      setDeleting(false);
    }
  };

  // Wall clock for the mini previews (device `nowMs` is only its uptime in ms).
  const now = Date.now();
  const demoPrinter = useMemo(
    () => demoPrinterFor(slot, { name: s?.printer.name || 'X1 Carbon', host: s?.printer.host || '192.168.1.50' }),
    [slot, s?.printer.name, s?.printer.host],
  );

  const editorModel = useMemo(() => {
    if (!display) return null;
    const gif = staged ? true : Boolean(activeOverride) && display.reactionMode !== 'status';
    return buildScreenModel({
      now,
      display,
      printer: demoPrinter,
      forced: slot,
      gifVisible: gif,
      version: s?.meta.version,
      network: {
        apSsid: cfg?.wifi.apSsid,
        apIp: cfg?.wifi.apIp,
        hostname: cfg?.wifi.hostname,
      },
    });
  }, [activeOverride, cfg?.wifi, demoPrinter, display, now, s?.meta.version, slot, staged]);

  if (!s || !cfg || !display || !editorModel) return <PageLoading />;

  const editorGifSrc = staged ? staged.url : activeOverride && display.reactionMode !== 'status' ? k.backend?.reactionUrl(slot, activeOverride.rev) ?? null : null;
  const editorGifDims = staged ? { w: staged.info.width, h: staged.info.height } : activeOverride ? { w: activeOverride.width, h: activeOverride.height } : null;
  const isForced = s.preview === slot;
  const gifBlockedByMode = Boolean(activeOverride) && display.reactionMode === 'status';
  const freeBytes = budget - used;

  const setDisplay = (patch: Partial<DisplayConfig>) => void k.updateDisplay(patch);

  return (
    <>
      <PageHeader
        eyebrow="REAKTIONEN · DEINE BILDSPRACHE"
        title={
          <>
            Eigene GIFs, <span className="accent">ohne Firmware-Projekt.</span>
          </>
        }
        lead="Passe jeden Reaktionsplatz an, prüfe die Vorschau vor dem Anwenden und setze jede Überschreibung jederzeit zurück. Welche Reaktion erscheint, hängt vom Zustand ab, den dein Drucker meldet."
      />

      <Card
        eyebrow="ANZEIGEMODUS"
        title="Reaktion und Status"
        subtitle="Bestimme, wie eigene GIFs und die integrierten Statusansichten zusammenspielen."
        action={<Badge tone={used > budget * 0.9 ? 'warning' : 'neutral'}>{formatBytes(freeBytes)} frei</Badge>}
      >
        <div className="mode-grid">
          {MODES.map((m) => (
            <button
              key={m.id}
              type="button"
              className={`mode-option ${display.reactionMode === m.id ? 'is-active' : ''}`}
              onClick={() => setDisplay({ reactionMode: m.id as DisplayConfig['reactionMode'] })}
            >
              <span className="mode-title">{m.de}</span>
              <span className="mode-hint">{m.hint}</span>
            </button>
          ))}
        </div>
        {display.reactionMode === 'alternate' && (
          <div className="mode-slider">
            <Slider
              label="Sekunden pro Wechsel"
              value={display.reactionSeconds}
              min={4}
              max={30}
              format={(v) => `${v} s`}
              onChange={(v) => setDisplay({ reactionSeconds: v })}
              hint="Nach dieser Zeit wechselt das Display zwischen deinem GIF und der Statusanzeige."
            />
          </div>
        )}
        <div className="storage-row">
          <div className="storage-copy">
            <span className="field-label">GIF-Speicher</span>
            <span className="muted small">
              {formatBytes(used)} von {formatBytes(budget)} belegt · max. {formatBytes(maxFile)} pro GIF · 240 × 240 px
            </span>
          </div>
          <ProgressBar value={used} max={budget} tone={used > budget * 0.9 ? 'warning' : 'accent'} />
        </div>
      </Card>

      <Card
        eyebrow="REAKTIONSPLÄTZE"
        title="Wähle einen Reaktionsplatz"
        subtitle="Klicke auf eine Karte, um die integrierte Reaktion anzusehen oder durch ein eigenes GIF zu ersetzen."
      >
        <div className="reaction-gallery">
          {REACTIONS.map((r) => {
            const ov = overrides[r.id];
            const gifActive = Boolean(ov) && display.reactionMode !== 'status';
            const miniPrinter = demoPrinterFor(r.id, { name: s.printer.name || 'X1 Carbon', host: s.printer.host });
            const miniModel = buildScreenModel({
              now,
              display,
              printer: miniPrinter,
              forced: r.id,
              gifVisible: gifActive,
              version: s.meta.version,
              network: { apSsid: cfg.wifi.apSsid, apIp: cfg.wifi.apIp, hostname: cfg.wifi.hostname },
            });
            const miniGif = gifActive && ov && k.backend ? k.backend.reactionUrl(r.id, ov.rev) : null;
            return (
              <button
                key={r.id}
                type="button"
                className={`reaction-card ${slot === r.id ? 'is-active' : ''}`}
                onClick={() => setSlot(r.id as ReactionId)}
                title={SLOT_HINTS[r.id]}
              >
                <span className="reaction-mini">
                  <RoundDisplay
                    model={miniModel}
                    theme={k.theme}
                    size={104}
                    fps={10}
                    gifSrc={miniGif}
                    gifDims={ov ? { w: ov.width, h: ov.height } : null}
                  />
                </span>
                <span className="reaction-name">{r.de}</span>
                <span className={`reaction-kind ${ov ? 'is-custom' : ''}`}>{ov ? 'Eigenes GIF' : 'Integriert'}</span>
              </button>
            );
          })}
        </div>
      </Card>

      <Card
        className={`studio-card ${dragging ? 'is-dragging' : ''}`}
        onDragOver={(e) => {
          e.preventDefault();
          setDragging(true);
        }}
        onDragLeave={() => setDragging(false)}
        onDrop={onDrop}
      >
        <input ref={fileRef} type="file" accept="image/gif,.gif" hidden onChange={onPickFile} />
        <header className="studio-head">
          <div className="studio-head-left">
            <span className="state-label">ZUSTAND</span>
            <strong className="studio-slot">{reactionLabel(slot)}</strong>
          </div>
          <Badge tone={activeOverride ? 'accent' : 'neutral'}>{activeOverride ? 'EIGENE ÜBERSCHREIBUNG' : 'INTEGRIERTE REAKTION'}</Badge>
        </header>

        <div className="studio-grid">
          <div className="studio-preview">
            <div className="bezel bezel-sm">
              <RoundDisplay model={editorModel} theme={k.theme} size={248} fps={30} gifSrc={editorGifSrc} gifDims={editorGifDims} />
            </div>
            <div className="studio-preview-actions">
              <Button variant={isForced ? 'outline' : 'subtle'} size="sm" icon={isForced ? <EyeOff size={15} /> : <MonitorPlay size={15} />} onClick={() => void k.setPreview(isForced ? null : slot)}>
                {isForced ? 'Vorschau beenden' : 'Auf Display testen'}
              </Button>
            </div>
            <p className="studio-preview-note">{SLOT_HINTS[slot]}</p>
          </div>

          <div className="studio-controls">
            {staged ? (
              <>
                <div className="file-box">
                  <span className="file-name">
                    <Film size={15} /> {staged.name}
                  </span>
                  <span className="file-ready">Vorschau bereit</span>
                </div>
                <div className="file-meta muted small">
                  {staged.info.width} × {staged.info.height} px · {formatBytes(staged.info.size)} · {staged.info.frames} Frame{staged.info.frames === 1 ? '' : 's'}
                </div>
                <div className="studio-buttons">
                  <Button variant="ghost" icon={<UploadCloud size={16} />} onClick={() => fileRef.current?.click()} disabled={uploading}>
                    Anderes GIF
                  </Button>
                  <Button icon={<Film size={16} />} onClick={() => void applyStaged()} loading={uploading}>
                    {uploading ? 'Wird übertragen …' : 'Dieses GIF verwenden'}
                  </Button>
                </div>
              </>
            ) : activeOverride ? (
              <>
                <div className="file-box">
                  <span className="file-name">
                    <Film size={15} /> {activeOverride.file}
                  </span>
                  <span className="file-ready">{gifBlockedByMode ? 'GIF pausiert' : 'Aktiv'}</span>
                </div>
                <div className="file-meta muted small">
                  {activeOverride.width} × {activeOverride.height} px · {formatBytes(activeOverride.size)}
                </div>
                {gifBlockedByMode && <Callout tone="warning" title="Anzeigemodus „Nur Statusanzeige“ ist aktiv">Das GIF ist gespeichert, wird aber nicht abgespielt, solange du keine Reaktion zulässt.</Callout>}
                <div className="studio-buttons">
                  <Button variant="ghost" icon={<UploadCloud size={16} />} onClick={() => fileRef.current?.click()} disabled={deleting || uploading}>
                    GIF ersetzen
                  </Button>
                  <Button variant="danger-ghost" icon={<RotateCcw size={16} />} onClick={() => void resetOverride()} loading={deleting}>
                    Zurücksetzen
                  </Button>
                </div>
              </>
            ) : (
              <>
                <p className="card-text">
                  Für diesen Zustand ist die <strong>integrierte Reaktion</strong> aktiv. Wähle eine GIF-Datei auf deinem Computer oder ziehe sie hierher, um sie zu ersetzen.
                </p>
                <div className="studio-buttons">
                  <Button icon={<UploadCloud size={16} />} onClick={() => fileRef.current?.click()}>
                    GIF auswählen
                  </Button>
                </div>
              </>
            )}

            {error && (
              <Callout tone="danger" title="GIF nicht verwendet">
                {error}
              </Callout>
            )}

            {dragging && (
              <div className="drop-overlay">
                <UploadCloud size={22} /> GIF hier ablegen
              </div>
            )}

            <div className="studio-tips">
              <div className="eyebrow">GUT ZU WISSEN</div>
              <ul>
                <li>Format: animiertes GIF, maximal 240 × 240 px und {formatBytes(maxFile)} pro Datei.</li>
                <li>Gesamtbudget aller GIFs: {formatBytes(budget)} – aktuell noch {formatBytes(freeBytes)} frei.</li>
                <li>Transparente GIFs laufen auf schwarzem Hintergrund; der letzte Frame sollte zum ersten passen.</li>
                <li>Die Prüfung erfolgt zusätzlich auf dem Gerät, bevor ein GIF gespeichert wird.</li>
              </ul>
            </div>

            {activeOverride && (
              <button type="button" className="link-btn danger-link" onClick={() => void resetOverride()} disabled={deleting}>
                <Trash2 size={13} /> Überschreibung entfernen und integrierte Reaktion nutzen
              </button>
            )}
          </div>
        </div>
      </Card>
    </>
  );
}
