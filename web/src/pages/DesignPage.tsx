import { useMemo } from 'react';
import { Check, Clock3, Moon, RotateCcw } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { RoundDisplay } from '../components/RoundDisplay';
import { Button, Card, Segmented, Slider, Toggle } from '../components/ui';
import { buildScreenModel, demoPrinterFor } from '../lib/screen';
import { useFaceBuddy } from '../lib/store';
import { accentPresets, resolveTheme, themes } from '../lib/themes';
import type { DisplayConfig } from '../lib/types';

const TZ_OPTIONS: [number, string][] = [
  [-720, 'UTC−12:00 · Bakerinsel'],
  [-600, 'UTC−10:00 · Hawaii'],
  [-480, 'UTC−08:00 · Los Angeles'],
  [-420, 'UTC−07:00 · Denver'],
  [-360, 'UTC−06:00 · Chicago'],
  [-300, 'UTC−05:00 · New York'],
  [-240, 'UTC−04:00 · Halifax'],
  [-180, 'UTC−03:00 · São Paulo'],
  [0, 'UTC±00:00 · London, Lissabon'],
  [60, 'UTC+01:00 · Berlin, Paris, Rom'],
  [120, 'UTC+02:00 · Athen, Kairo'],
  [180, 'UTC+03:00 · Moskau, Istanbul'],
  [240, 'UTC+04:00 · Dubai'],
  [300, 'UTC+05:00 · Karatschi'],
  [330, 'UTC+05:30 · Mumbai, Delhi'],
  [360, 'UTC+06:00 · Dhaka'],
  [420, 'UTC+07:00 · Bangkok, Jakarta'],
  [480, 'UTC+08:00 · Peking, Singapur'],
  [540, 'UTC+09:00 · Tokio, Seoul'],
  [570, 'UTC+09:30 · Adelaide'],
  [600, 'UTC+10:00 · Sydney'],
  [660, 'UTC+11:00 · Nouméa'],
  [720, 'UTC+12:00 · Auckland'],
  [780, 'UTC+13:00 · Tonga'],
  [840, 'UTC+14:00 · Kiritimati'],
];

const DIM_OPTIONS: { value: number; label: string }[] = [
  { value: 0, label: 'Aus' },
  { value: 30, label: '30 Sek' },
  { value: 60, label: '1 Min' },
  { value: 120, label: '2 Min' },
  { value: 300, label: '5 Min' },
  { value: 600, label: '10 Min' },
];

export function DesignPage() {
  const k = useFaceBuddy();
  const s = k.status;
  const d = k.config?.display;
  // Wall clock for the theme previews (device `nowMs` is only its uptime in ms).
  const now = Date.now();

  const previewPrinter = useMemo(() => demoPrinterFor('idle', { name: s?.printer.name || 'X1 Carbon' }), [s?.printer.name]);
  const miniModels = useMemo(() => {
    if (!d) return {};
    const out: Record<string, ReturnType<typeof buildScreenModel>> = {};
    for (const t of themes) {
      out[t.id] = buildScreenModel({ now, display: { ...d, theme: t.id, accentOverride: '' }, printer: previewPrinter, forced: 'idle' });
    }
    return out;
  }, [d, now, previewPrinter]);

  if (!s || !d) return <PageLoading />;

  const set = (patch: Partial<DisplayConfig>) => void k.updateDisplay(patch);
  const accent = d.accentOverride || resolveTheme(d.theme).accent;
  const overrideActive = Boolean(d.accentOverride);

  return (
    <>
      <PageHeader
        eyebrow="DESIGN · ANPASSBARE ANSICHTEN"
        title={
          <>
            Ein Display. <span className="accent">Dein Look.</span>
          </>
        }
        lead="Wähle ein Design, feile an Akzentfarbe, Helligkeit und Uhrzeit – jede Änderung erscheint sofort in der Vorschau und auf dem Display."
      />

      <Card
        eyebrow="DESIGNS"
        title="Farbwelten"
        subtitle="Jedes Design bringt einen abgestimmten Hintergrund, Akzentfarben und Statusfarben mit."
        action={overrideActive ? <Button variant="ghost" size="sm" icon={<RotateCcw size={14} />} onClick={() => set({ accentOverride: '' })}>Akzent zurücksetzen</Button> : undefined}
      >
        <div className="theme-grid">
          {themes.map((t) => {
            const model = miniModels[t.id];
            if (!model) return null;
            const active = d.theme === t.id;
            return (
              <button
                key={t.id}
                type="button"
                className={`theme-card ${active ? 'is-active' : ''}`}
                onClick={() => set({ theme: t.id })}
                style={{ ['--card-accent' as string]: t.accent, ['--card-bg' as string]: t.bg0 }}
              >
                <span className="theme-card-screen">
                  <RoundDisplay model={model} theme={t} size={128} fps={12} />
                </span>
                <span className="theme-card-foot">
                  <span className="theme-card-name">{t.name}</span>
                  {active ? <span className="theme-check"><Check size={14} /></span> : <span className="theme-dots"><i style={{ background: t.accent }} /><i style={{ background: t.accent2 }} /></span>}
                </span>
              </button>
            );
          })}
        </div>

        <div className="accent-row">
          <div>
            <div className="field-label">Akzentfarbe</div>
            <div className="field-hint">Überschreibt die Hauptfarbe des Designs (Fortschrittsring, Status, Icons).</div>
          </div>
          <div className="accent-controls">
            {accentPresets.map((c) => (
              <button
                key={c}
                type="button"
                className={`color-dot ${accent.toUpperCase() === c.toUpperCase() ? 'is-active' : ''}`}
                style={{ background: c }}
                aria-label={`Akzentfarbe ${c}`}
                onClick={() => set({ accentOverride: c })}
              />
            ))}
            <label className="color-picker" title="Eigene Farbe">
              <input type="color" value={accent} onChange={(e) => set({ accentOverride: e.target.value.toUpperCase() })} />
              <span>Eigene</span>
            </label>
          </div>
        </div>
      </Card>

      <div className="two-col">
        <Card eyebrow="ANZEIGE" title="Bildschirm" subtitle="Helligkeit, Ausrichtung und was auf dem Display zu sehen ist.">
          <Slider label="Helligkeit" value={d.brightness} min={10} max={100} step={5} format={(v) => `${v}%`} onChange={(v) => set({ brightness: v })} />
          <div className="setting-row">
            <div>
              <div className="field-label">Ausrichtung</div>
              <div className="field-hint">Dreht das Display um 180° – praktisch für Montage über Kopf.</div>
            </div>
            <Segmented
              options={[
                { value: 0, label: '0°' },
                { value: 180, label: '180°' },
              ]}
              value={d.rotation}
              onChange={(v) => set({ rotation: v })}
            />
          </div>
          <div className="switch-stack">
            <Toggle label="Uhrzeit anzeigen" hint="Große Uhr im Bereitschaftsmodus." checked={d.showClock} onChange={(v) => set({ showClock: v })} />
            <Toggle label="24-Stunden-Format" hint="Aus = 12-Stunden-Anzeige mit AM/PM." checked={d.use24h} onChange={(v) => set({ use24h: v })} />
            <Toggle label="Temperaturen anzeigen" hint="Düse und Druckbett am unteren Rand der Statusansicht." checked={d.showTemps} onChange={(v) => set({ showTemps: v })} />
            <Toggle label="Auftragsnamen anzeigen" hint="Dateiname des Druckauftrags oberhalb des Fortschritts." checked={d.showJob} onChange={(v) => set({ showJob: v })} />
          </div>
        </Card>

        <Card eyebrow="ZEIT & RUHE" title="Uhrzeit und Bildschirmschoner" subtitle="Für den Bereitschaftsmodus und zum Schutz vor einbrennbaren Bildern.">
          <label className="field">
            <span className="field-label">Zeitzone</span>
            <select className="input" value={d.tzOffsetMin} onChange={(e) => set({ tzOffsetMin: Number(e.target.value) })}>
              {TZ_OPTIONS.map(([min, label]) => (
                <option key={min} value={min}>
                  {label}
                </option>
              ))}
            </select>
            <span className="field-hint">Die Uhrzeit wird per NTP aus dem Internet synchronisiert und lokal angezeigt.</span>
          </label>

          <div className="setting-row">
            <div>
              <div className="field-label">Ruhemodus</div>
              <div className="field-hint">Nach dieser Zeit ohne Zustandswechsel wird das Display dunkel und zeigt nur die Uhr.</div>
            </div>
            <select className="input input-sm" value={d.dimAfterSec} onChange={(e) => set({ dimAfterSec: Number(e.target.value) })}>
              {DIM_OPTIONS.map((o) => (
                <option key={o.value} value={o.value}>
                  {o.label}
                </option>
              ))}
            </select>
          </div>

          <div className="info-tiles">
            <div className="info-tile">
              <Clock3 size={16} />
              <div>
                <strong>Uhrzeit</strong>
                <span className="muted small">{s.screen.clock} · {s.screen.date}</span>
              </div>
            </div>
            <div className="info-tile">
              <Moon size={16} />
              <div>
                <strong>Ruhezustand</strong>
                <span className="muted small">{d.dimAfterSec === 0 ? 'Deaktiviert' : `nach ${DIM_OPTIONS.find((o) => o.value === d.dimAfterSec)?.label ?? `${d.dimAfterSec} s`}`}</span>
              </div>
            </div>
          </div>

          <p className="field-hint">
            Tipp: Der Ruhemodus greift nur, wenn gerade nicht gedruckt wird. Jeder neue Druckstatus weckt das Display automatisch.
          </p>
        </Card>
      </div>
    </>
  );
}
