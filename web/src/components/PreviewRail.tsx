import { RotateCcw } from 'lucide-react';
import { uiSpec } from '../generated/uiSpec';
import { PREVIEW_STATE_LABELS } from '../lib/format';
import { useFaceBuddy } from '../lib/store';
import { RoundDisplay } from './RoundDisplay';
import { Badge, Spinner } from './ui';

const PREVIEW_STATES = uiSpec.previewStates as readonly string[];

const REACTION_LABELS: Record<string, string> = Object.fromEntries(uiSpec.reactions.map((r) => [r.id, r.de]));

export function stateNameDe(model: { state: string; reaction: string } | null): string {
  if (!model) return '–';
  switch (model.state) {
    case 'printing':
      return 'Druckt';
    case 'paused':
      return 'Pausiert';
    case 'finished':
      return 'Fertig';
    case 'prepare':
      return REACTION_LABELS[model.reaction] ?? 'Vorbereitung';
    case 'idle':
      return 'Bereit';
    case 'error':
      return 'Fehler';
    case 'setup':
      return 'Einrichtung (Hotspot)';
    case 'wifi_connecting':
      return 'WLAN verbinden';
    case 'no_printer':
      return 'Kein Drucker';
    case 'printer_connecting':
      return 'Drucker verbinden';
    case 'ota':
      return 'Firmware-Update';
    case 'boot':
      return 'Start';
    case 'sleep':
      return 'Ruhezustand';
    default:
      return model.state;
  }
}

export function ConnectionPill() {
  const k = useFaceBuddy();
  if (k.mode === 'demo') return <Badge tone="warning" dot>DEMO-MODUS</Badge>;
  if (!k.connected) return <Badge tone="danger" dot>GETRENNT</Badge>;
  return <Badge tone="accent" dot>{k.mode === 'remote' ? 'REMOTE ONLINE' : 'FACEBUDDY ONLINE'}</Badge>;
}

/** The large round display mockup with bezel. */
export function PreviewStage({ size = 292, fps = 30 }: { size?: number; fps?: number }) {
  const k = useFaceBuddy();
  const model = k.previewModel;
  const override = model ? k.status?.reactions.overrides[model.reaction] : undefined;
  if (!model) {
    return (
      <div className="preview-placeholder" style={{ width: size, height: size }}>
        <Spinner size={26} />
      </div>
    );
  }
  const thumbRev = k.status?.thumbRev ?? 0;
  const thumbValid = k.status?.thumbValid !== false;
  const thumbSrc = thumbValid && thumbRev > 0 && k.backend ? `${k.backend.baseUrl}/api/thumbnail.png?rev=${thumbRev}` : null;
  const camRev = k.status?.camRev ?? 0;
  const camValid = k.status?.camValid !== false;
  const camSrc = camValid && camRev > 0 && k.backend ? `${k.backend.baseUrl}/api/camera.jpg?rev=${camRev}` : null;
  return (
    <div className="bezel" style={{ width: size + 26, height: size + 26 }}>
      <RoundDisplay
        model={model}
        theme={k.theme}
        size={size}
        fps={fps}
        gifSrc={k.gifSrc}
        gifDims={override ? { w: override.width, h: override.height } : null}
        thumbSrc={thumbSrc}
        camSrc={camSrc}
      />
    </div>
  );
}

/** Sticky right-hand preview card (also used in the mobile drawer). */
export function PreviewRail({ compact = false }: { compact?: boolean }) {
  const k = useFaceBuddy();
  const model = k.previewModel;
  const forced = model?.forced ?? null;

  return (
    <aside className={`preview-card card ${compact ? 'is-compact' : ''}`} aria-label="Live-Vorschau">
      <header className="preview-head">
        <div>
          <div className="preview-kicker">WEB CONFIG</div>
          <div className="preview-title">{compact ? 'Vorschau' : 'Live-Vorschau'}</div>
        </div>
        <ConnectionPill />
      </header>

      <div className="preview-stage">
        <PreviewStage size={compact ? 236 : 286} />
      </div>

      <div className="preview-state-row">
        <div className="preview-state-copy">
          <span className="state-label">ZUSTAND</span>
          <strong>{stateNameDe(model)}</strong>
        </div>
        {forced ? (
          <Badge tone="accent">VORSCHAU</Badge>
        ) : model?.gif ? (
          <Badge tone="accent">EIGENES GIF</Badge>
        ) : (
          <Badge tone="neutral">{k.theme.name}</Badge>
        )}
      </div>

      <div className="preview-divider" />

      <div className="preview-controls">
        <div className="state-cloud" role="group" aria-label="Vorschau-Zustand wählen">
          <button
            type="button"
            className={`state-chip ${!forced ? 'is-active' : ''}`}
            onClick={() => void k.setPreview(null)}
            title="Echten Zustand vom Gerät anzeigen"
          >
            Live
          </button>
          {PREVIEW_STATES.map((s) => (
            <button
              type="button"
              key={s}
              className={`state-chip ${forced === s ? 'is-active' : ''}`}
              onClick={() => void k.setPreview(forced === s ? null : s)}
            >
              {PREVIEW_STATE_LABELS[s] ?? s}
            </button>
          ))}
        </div>
        {forced && (
          <button type="button" className="link-btn" onClick={() => void k.setPreview(null)}>
            <RotateCcw size={13} /> Vorschau beenden
          </button>
        )}
        <p className="preview-note">
          {forced
            ? k.mode === 'demo'
              ? 'Simulierte Vorschau – so würde dein Display diesen Zustand zeigen.'
              : 'Wird gerade auf dem FaceBuddy angezeigt.'
            : k.mode === 'demo'
              ? 'Live-Simulation im Browser. Über „Gerät verbinden“ spiegelst du ein echtes FaceBuddy.'
              : 'Spiegelt das Display deines FaceBuddy in Echtzeit.'}
        </p>
      </div>
    </aside>
  );
}
