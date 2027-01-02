import { useState } from 'react';
import { ArrowRight, CircleStop, Pause, Play, SlidersHorizontal } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, Modal, ProgressBar, Segmented, Slider } from '../components/ui';
import { resolveReaction } from '../lib/screen';
import {
  STAGE_OPTIONS,
  formatDuration,
  formatEta,
  formatTemp,
  reactionLabelDe,
  relativeAge,
} from '../lib/format';
import { useFaceBuddy } from '../lib/store';
import { themes } from '../lib/themes';
import type { DemoControls } from '../lib/types';

function StatTile({ label, value, sub, tone }: { label: string; value: React.ReactNode; sub?: React.ReactNode; tone?: 'accent' | 'warning' | 'danger' }) {
  return (
    <div className="stat-tile">
      <div className="stat-label">{label}</div>
      <div className={`stat-value ${tone ? `tone-text-${tone}` : ''}`}>{value}</div>
      {sub && <div className="stat-sub">{sub}</div>}
    </div>
  );
}

const DEMO_STATES: { value: DemoControls['state']; label: string }[] = [
  { value: 'printing', label: 'Druckt' },
  { value: 'paused', label: 'Pausiert' },
  { value: 'prepare', label: 'Vorbereitung' },
  { value: 'idle', label: 'Bereit' },
  { value: 'finished', label: 'Fertig' },
  { value: 'failed', label: 'Fehlgeschlagen' },
];

export function OverviewPage() {
  const k = useFaceBuddy();
  const s = k.status;
  const p = s?.printer;
  const d = k.config?.display;
  const [confirmStop, setConfirmStop] = useState(false);
  if (!s || !p || !d) return <PageLoading />;

  const connected = p.link === 'connected';
  const reaction = connected ? resolveReaction(p) : 'idle';
  const badgeTone =
    reaction === 'printing' ? 'success' :
    reaction === 'paused' ? 'warning' :
    reaction === 'finished' ? 'accent' :
    reaction === 'failed' ? 'danger' :
    reaction === 'idle' ? 'neutral' : 'accent';
  const canPause = connected && p.state === 'RUNNING';
  const canResume = connected && p.state === 'PAUSE';
  const canStop = connected && ['RUNNING', 'PAUSE', 'PREPARE'].includes(p.state);
  const sim = k.demoSim;
  const linkHints: Record<string, string> = {
    auth: 'Der Zugangscode wurde abgelehnt. Du findest ihn am Drucker unter Einstellungen → LAN-Only-Modus bzw. WLAN.',
    host: 'Der Hostname konnte nicht aufgelöst werden. Prüfe die IP-Adresse des Druckers.',
    refused: 'Der Drucker hat die Verbindung abgelehnt. Ist der Drucker eingeschaltet und im selben Netzwerk?',
    timeout: 'Der Drucker antwortet nicht. Prüfe, ob LAN-Only-Modus aktiv ist und die IP stimmt.',
    tls: 'Der TLS-Handshake ist fehlgeschlagen. Prüfe die Drucker-Firmware.',
    network: 'Netzwerkfehler – bitte IP und WLAN prüfen.',
  };

  const applyDemoState = (state: DemoControls['state']) => {
    if (!sim) return;
    if (state === 'prepare') {
      k.setDemoSim({ state: 'prepare', stgCur: sim.stgCur || 7, progress: 0, nozzle: 184, nozzleTarget: 220, bed: 58.5, bedTarget: 60 });
    } else if (state === 'idle') {
      k.setDemoSim({ state: 'idle', progress: 0, nozzle: 28, nozzleTarget: 0, bed: 26, bedTarget: 0, layerCur: 0, remainingMin: 0 });
    } else if (state === 'finished') {
      k.setDemoSim({ state: 'finished', progress: 100, layerCur: sim.layerTotal, remainingMin: 0, nozzle: 212, nozzleTarget: 0, bed: 54, bedTarget: 0 });
    } else if (state === 'paused') {
      k.setDemoSim({ state: 'paused', nozzleTarget: 220, bedTarget: 60 });
    } else if (state === 'printing') {
      k.setDemoSim({ state: 'printing', nozzleTarget: 220, bedTarget: 60, nozzle: Math.min(sim.nozzle, 220), bed: Math.min(sim.bed, 60) });
    } else {
      k.setDemoSim({ state: 'failed' });
    }
  };

  const applyDemoStage = (stgCur: number) => {
    if (!sim) return;
    const presets: Record<number, Partial<DemoControls>> = {
      0: { nozzle: 150, nozzleTarget: 220, bed: 45, bedTarget: 60 },
      7: { nozzle: 184, nozzleTarget: 220, bed: 58, bedTarget: 60 },
      2: { nozzle: 92, nozzleTarget: 220, bed: 41, bedTarget: 60 },
      13: { nozzle: 219.8, nozzleTarget: 220, bed: 59.9, bedTarget: 60 },
      1: { nozzle: 219.5, nozzleTarget: 220, bed: 59.7, bedTarget: 60 },
      14: { nozzle: 219.4, nozzleTarget: 220, bed: 59.8, bedTarget: 60 },
      8: { nozzle: 219.6, nozzleTarget: 220, bed: 59.9, bedTarget: 60 },
      4: { nozzle: 218, nozzleTarget: 220, bed: 59.5, bedTarget: 60 },
      22: { nozzle: 219, nozzleTarget: 220, bed: 59.5, bedTarget: 60 },
      24: { nozzle: 219, nozzleTarget: 220, bed: 59.5, bedTarget: 60 },
      29: { nozzle: 120, nozzleTarget: 0, bed: 52, bedTarget: 0 },
    };
    k.setDemoSim({ state: 'prepare', stgCur, ...(presets[stgCur] ?? {}) });
  };

  return (
    <>
      <PageHeader
        eyebrow="ÜBERSICHT"
        title={
          <>
            Dein FaceBuddy. <span className="accent">Alles im Blick.</span>
          </>
        }
        lead="Live-Druckerdaten, Display-Steuerung und Vorschau – an einem Ort."
      />

      {!connected && (
        <Card className="hero-status">
          <div className="hero-status-top">
            <div>
              <div className="eyebrow">DRUCKER</div>
              <h2 className="hero-name">{p.configured ? p.name || 'Drucker' : 'Kein Drucker eingerichtet'}</h2>
              {p.configured && <div className="muted small">{p.host} · SN {p.serial}</div>}
            </div>
            <Badge tone={p.link === 'error' ? 'danger' : 'muted'} dot>
              {p.link === 'error' ? 'Verbindungsfehler' : p.link === 'connecting' ? 'Verbinde …' : 'Nicht konfiguriert'}
            </Badge>
          </div>
          {p.link === 'error' ? (
            <Callout tone="danger" title={`Verbindung fehlgeschlagen${p.errorDetail ? ` – ${p.errorDetail}` : ''}`}>
              {linkHints[p.error] ?? 'Bitte die Druckereinstellungen prüfen.'}{' '}
              <a className="inline-link" href="#/printer">
                Zu den Druckereinstellungen <ArrowRight size={13} />
              </a>
            </Callout>
          ) : !p.configured ? (
            <Callout tone="info" title="Noch kein Drucker verbunden">
              Verbinde deinen Bambu-Lab-Drucker über die Drucker-Seite – per LAN-Scan oder mit IP, Seriennummer und Zugangscode.{' '}
              <a className="inline-link" href="#/printer">
                Drucker einrichten <ArrowRight size={13} />
              </a>
            </Callout>
          ) : (
            <Callout tone="info" title="Warte auf Druckerdaten …">
              Die Verbindung zum Drucker wird aufgebaut.
            </Callout>
          )}
        </Card>
      )}

      {connected && (
        <>
          <Card className="hero-status">
            <div className="hero-status-top">
              <div>
                <div className="eyebrow">DRUCKER</div>
                <h2 className="hero-name">{p.name || 'Bambu Lab'}</h2>
                <div className="muted small">
                  {p.host} · SN {p.serial} · {relativeAge(p.updatedAgoSec)} aktualisiert
                </div>
              </div>
              <div className="hero-status-right">
                <Badge tone={badgeTone} dot>
                  {reactionLabelDe(reaction)}
                </Badge>
              </div>
            </div>

            {p.job && <div className="hero-job">{p.job}</div>}
            <div className="hero-progress-row">
              <ProgressBar value={p.progress} tone={p.state === 'PAUSE' ? 'warning' : p.state === 'FAILED' ? 'danger' : 'accent'} />
              <span className="hero-progress-num">{p.progress}%</span>
            </div>
            <div className="hero-meta-row">
              <span>{p.layerTotal > 0 ? `Schicht ${p.layerCur} / ${p.layerTotal}` : 'Keine Schichtdaten'}</span>
              <span>{p.state === 'FINISH' ? 'Druck abgeschlossen' : p.remainingMin > 0 ? `Restzeit ${formatDuration(p.remainingMin)}` : '–'}</span>
            </div>

            <div className="hero-actions">
              {canPause && (
                <Button variant="outline" icon={<Pause size={16} />} onClick={() => void k.printerCommand('pause')}>
                  Pausieren
                </Button>
              )}
              {canResume && (
                <Button icon={<Play size={16} />} onClick={() => void k.printerCommand('resume')}>
                  Fortsetzen
                </Button>
              )}
              {canStop && (
                <Button variant="danger" icon={<CircleStop size={16} />} onClick={() => setConfirmStop(true)}>
                  Abbrechen
                </Button>
              )}
              {!canPause && !canResume && !canStop && <span className="muted small">Der Drucker ist gerade nicht aktiv – keine Steuerung nötig.</span>}
            </div>
          </Card>

          <div className="stat-grid">
            <StatTile label="Fortschritt" value={`${p.progress}%`} sub={p.state === 'FINISH' ? 'Fertig' : `${p.layerCur} von ${p.layerTotal || '–'} Schichten`} />
            <StatTile label="Restzeit" value={p.remainingMin > 0 ? `${Math.floor(p.remainingMin / 60) > 0 ? `${Math.floor(p.remainingMin / 60)} h ` : ''}${p.remainingMin % 60} min` : '–'} sub={p.state === 'FINISH' ? 'Abgeschlossen' : 'Geschätzt'} />
            <StatTile label="Düse" value={formatTemp(p.nozzle)} sub={p.nozzleTarget > 0 ? `Ziel ${formatTemp(p.nozzleTarget)}` : 'Kein Ziel'} tone={p.nozzleTarget > p.nozzle + 2 ? 'warning' : undefined} />
            <StatTile label="Druckbett" value={formatTemp(p.bed)} sub={p.bedTarget > 0 ? `Ziel ${formatTemp(p.bedTarget)}` : 'Kein Ziel'} tone={p.bedTarget > p.bed + 2 ? 'warning' : undefined} />
            <StatTile label="Kammer" value={formatTemp(p.chamber)} sub="Innenraum" />
            <StatTile label="Tempo" value={`${p.speedPct}%`} sub="Geschwindigkeit" />
            <StatTile label="Signal" value={p.wifiSignal ? `${p.wifiSignal} dBm` : '–'} sub="Drucker-WLAN" />
            <StatTile label="Meldungen" value={String(p.msgCount)} sub={`${p.hmsCount} HMS aktiv`} tone={p.hmsCount > 0 ? 'danger' : undefined} />
          </div>

          {p.hmsCount > 0 && (
            <Callout tone="danger" title={`${p.hmsCount} HMS-Meldung${p.hmsCount > 1 ? 'en' : ''} vom Drucker`}>
              {p.hmsCode ? `Code ${p.hmsCode}` : 'Fehlercode unbekannt'}
              {p.hmsMsg ? ` – ${p.hmsMsg}` : ''}. Details in Bambu Studio oder Bambu Handy.
            </Callout>
          )}
        </>
      )}

      {p.ams.length > 0 && p.ams.some((a) => a.present) && (
        <Card eyebrow="AMS" title="Filamente" subtitle="Aktuell eingelegte Spulen">
          <div className="ams-grid">
            {p.ams.map((slot) => (
              <div key={slot.id} className={`ams-slot ${slot.present ? '' : 'is-empty'}`}>
                <div className="ams-swatch" style={{ background: slot.present ? slot.color : 'transparent' }} />
                <div className="ams-info">
                  <strong>{slot.present ? slot.type : 'Leer'}</strong>
                  <span className="muted small">Slot {slot.id + 1}{slot.present ? ` · ${slot.remain}%` : ''}</span>
                </div>
                {slot.present && <ProgressBar value={slot.remain} />}
              </div>
            ))}
          </div>
        </Card>
      )}

      <div className="two-col">
        <Card
          eyebrow="DISPLAY"
          title="Schnellzugriff"
          subtitle="Änderungen werden sofort auf dem Display angewendet."
          action={
            <a className="inline-link" href="#/design">
              Design <ArrowRight size={14} />
            </a>
          }
        >
          <div className="field-label">Design</div>
          <div className="theme-swatches">
            {themes.map((t) => (
              <button
                key={t.id}
                type="button"
                className={`theme-swatch ${d.theme === t.id ? 'is-active' : ''}`}
                style={{ background: `linear-gradient(140deg, ${t.bg0}, ${t.bg1} 55%, ${t.accent})` }}
                title={t.name}
                aria-label={`Design ${t.name}`}
                onClick={() => void k.updateDisplay({ theme: t.id })}
              />
            ))}
            <span className="swatch-label">{themes.find((t) => t.id === d.theme)?.name}</span>
          </div>
          <div className="spacer-sm" />
          <Slider
            label="Helligkeit"
            value={d.brightness}
            min={10}
            max={100}
            step={5}
            format={(v) => `${v}%`}
            onChange={(v) => void k.updateDisplay({ brightness: v })}
          />
        </Card>

        <Card eyebrow="ANZEIGE" title="Reaktionen & Vorschau" subtitle="Teste jeden Zustand direkt auf dem Display.">
          <p className="card-text">
            Wähle rechts in der Vorschau einen Zustand oder öffne die Reaktionsseite, um eigene GIFs für bis zu {16} Reaktionsplätze zu hinterlegen.
          </p>
          <div className="hero-actions">
            <a className="btn btn-primary btn-md" href="#/reactions">
              <span>Reaktionen bearbeiten</span>
            </a>
            <a className="btn btn-ghost btn-md" href="#/design">
              <span>Design &amp; Uhr</span>
            </a>
          </div>
        </Card>
      </div>

      {k.mode === 'demo' && sim && (
        <Card
          eyebrow="DEMO-MODUS"
          title="Live-Simulation"
          subtitle="Steuere den simulierten Drucker, um die Vorschau und alle Ansichten zu testen."
          action={<SlidersHorizontal size={18} className="muted" />}
        >
          <div className="field-label">Druckerzustand</div>
          <Segmented
            className="wrap"
            options={DEMO_STATES.map((x) => ({ value: x.value, label: x.label }))}
            value={sim.state}
            onChange={applyDemoState}
          />
          {sim.state === 'prepare' && (
            <div className="sim-stage">
              <label className="field">
                <span className="field-label">Vorbereitungsschritt</span>
                <select className="input" value={sim.stgCur} onChange={(e) => applyDemoStage(Number(e.target.value))}>
                  {STAGE_OPTIONS.map((o) => (
                    <option key={o.stgCur} value={o.stgCur}>
                      {o.label}
                    </option>
                  ))}
                </select>
              </label>
            </div>
          )}
          <div className="sim-grid">
            <Slider
              label="Fortschritt"
              value={sim.progress}
              min={0}
              max={100}
              format={(v) => `${v}%`}
              onChange={(v) => k.setDemoSim({ progress: v, layerCur: Math.round((v / 100) * sim.layerTotal) })}
            />
            <Slider label="Restzeit" value={sim.remainingMin} min={0} max={300} step={5} format={(v) => formatDuration(v)} onChange={(v) => k.setDemoSim({ remainingMin: v })} />
            <Slider label="Düsentemperatur" value={Math.round(sim.nozzle)} min={0} max={300} format={(v) => `${v} °C`} onChange={(v) => k.setDemoSim({ nozzle: v })} />
            <Slider label="Betttemperatur" value={Math.round(sim.bed)} min={0} max={110} format={(v) => `${v} °C`} onChange={(v) => k.setDemoSim({ bed: v })} />
          </div>
          <p className="field-hint">
            Hinweis: Im Demo-Modus bleiben Änderungen nur in diesem Browser gespeichert. Mit einem echten FaceBuddy verbindest du dich über „Gerät verbinden“ in der Seitenleiste.
          </p>
        </Card>
      )}

      <Modal
        open={confirmStop}
        title="Druck wirklich abbrechen?"
        onClose={() => setConfirmStop(false)}
        footer={
          <>
            <Button variant="ghost" onClick={() => setConfirmStop(false)}>
              Doch nicht
            </Button>
            <Button
              variant="danger"
              icon={<CircleStop size={16} />}
              onClick={() => {
                setConfirmStop(false);
                void k.printerCommand('stop');
              }}
            >
              Druck abbrechen
            </Button>
          </>
        }
      >
        <p>Der laufende Druck wird unwiderruflich beendet. Das Druckbett bleibt an seiner Position.</p>
      </Modal>
    </>
  );
}
