import { useEffect, useState } from 'react';
import { KeyRound, Radar, Router, Save, Search, ShieldCheck } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, MetaRow, TextField } from '../components/ui';
import { reactionLabelDe, relativeAge, stateLabelDe } from '../lib/format';
import { resolveReaction } from '../lib/screen';
import { useFaceBuddy } from '../lib/store';
import type { DiscoveredPrinter } from '../lib/types';

export function PrinterPage() {
  const k = useFaceBuddy();
  const s = k.status;
  const cfg = k.config?.printer;

  const [host, setHost] = useState('');
  const [serial, setSerial] = useState('');
  const [name, setName] = useState('');
  const [previewHost, setPreviewHost] = useState('');
  const [code, setCode] = useState('');
  const [touched, setTouched] = useState(false);
  const [saving, setSaving] = useState(false);
  const [scanning, setScanning] = useState(false);
  const [found, setFound] = useState<DiscoveredPrinter[] | null>(null);
  const [scanError, setScanError] = useState<string | null>(null);

  useEffect(() => {
    if (!cfg) return;
    setHost(cfg.host);
    setSerial(cfg.serial);
    setName(cfg.name);
    setPreviewHost(cfg.previewHost ?? '');
  }, [cfg?.host, cfg?.serial, cfg?.name, cfg?.previewHost]);

  if (!s || !cfg) return <PageLoading />;
  const p = s.printer;

  const hostError = touched && !host.trim() ? 'Bitte IP-Adresse oder Hostname angeben.' : undefined;
  const serialError = touched && !serial.trim() ? 'Bitte die Seriennummer des Druckers angeben.' : undefined;
  const canSave = Boolean(host.trim() && serial.trim() && !saving);

  const save = async () => {
    setTouched(true);
    if (!host.trim() || !serial.trim()) return;
    setSaving(true);
    try {
      const payload: Parameters<typeof k.updatePrinter>[0] = {
        host: host.trim(),
        serial: serial.trim(),
        name: name.trim(),
        previewHost: previewHost.trim(),
      };
      if (code.trim()) payload.accessCode = code.trim();
      await k.updatePrinter(payload);
      setCode('');
    } catch {
      /* toast already shown */
    } finally {
      setSaving(false);
    }
  };

  const scan = async () => {
    setScanning(true);
    setScanError(null);
    setFound(null);
    try {
      const res = await k.scanPrinters();
      setFound(res);
    } catch (e) {
      setScanError(e instanceof Error ? e.message : String(e));
    } finally {
      setScanning(false);
    }
  };

  const applyFound = (pr: DiscoveredPrinter) => {
    setHost(pr.host);
    setSerial(pr.serial);
    setName(pr.name || pr.model);
    setTouched(false);
  };

  const linkBadge =
    p.link === 'connected' ? (
      <Badge tone="success" dot>Verbunden</Badge>
    ) : p.link === 'connecting' ? (
      <Badge tone="warning" dot>Verbinde …</Badge>
    ) : p.link === 'error' ? (
      <Badge tone="danger" dot>Fehler</Badge>
    ) : (
      <Badge tone="muted" dot>Nicht konfiguriert</Badge>
    );

  const hints: Record<string, string> = {
    auth: 'Der Zugangscode wurde abgelehnt (MQTT nicht autorisiert). Prüfe den 8-stelligen Code am Drucker.',
    host: 'Der Host konnte nicht aufgelöst werden. Bitte die IP-Adresse prüfen.',
    refused: 'Die Verbindung wurde abgelehnt. Ist der Drucker eingeschaltet und im selben WLAN?',
    timeout: 'Der Drucker antwortet nicht. LAN-Only-Modus aktiv? IP-Adresse korrekt?',
    tls: 'TLS-Handshake fehlgeschlagen. Prüfe die Firmware des Druckers.',
    network: 'Netzwerkfehler – bitte WLAN und IP prüfen.',
  };

  return (
    <>
      <PageHeader
        eyebrow="DRUCKER · GEFÜHRTE LAN-ERKENNUNG"
        title={
          <>
            Drucker <span className="accent">verbinden.</span>
          </>
        }
        lead="Finde deinen Bambu-Lab-Drucker im lokalen Netzwerk oder trage IP, Seriennummer und Zugangscode von Hand ein. Die Kommunikation bleibt vollständig im LAN."
      />

      <Card
        eyebrow="VERBINDUNGSSTATUS"
        title={p.configured ? p.name || 'Drucker' : 'Noch kein Drucker eingerichtet'}
        action={linkBadge}
      >
        {p.configured ? (
          <>
            <div className="meta-grid">
              <MetaRow label="Host" value={p.host} mono />
              <MetaRow label="Seriennummer" value={p.serial} mono />
              <MetaRow label="Zustand" value={p.link === 'connected' ? reactionLabelDe(resolveReaction(p), stateLabelDe(p.state)) : '-'} />
              <MetaRow label="Letzte Aktualisierung" value={p.link === 'connected' ? relativeAge(p.updatedAgoSec) : '–'} />
              <MetaRow label="Empfangene Nachrichten" value={String(p.msgCount)} />
              <MetaRow label="Zugangscode" value={cfg.accessCodeSet ? 'Gespeichert' : 'Nicht gesetzt'} />
            </div>
            {p.link === 'error' && (
              <Callout tone="danger" title={`Verbindung fehlgeschlagen${p.errorDetail ? ` – ${p.errorDetail}` : ''}`}>
                {hints[p.error] ?? 'Bitte die Einstellungen prüfen und erneut speichern.'}
              </Callout>
            )}
            {p.link === 'connected' && p.hmsCount > 0 && (
              <Callout tone="warning" title={`${p.hmsCount} HMS-Meldung${p.hmsCount > 1 ? 'en' : ''} aktiv`}>
                {p.hmsCode ? `Code ${p.hmsCode}` : ''} {p.hmsMsg ? `– ${p.hmsMsg}` : ''}
              </Callout>
            )}
          </>
        ) : (
          <Callout tone="info" title="So findet dein FaceBuddy den Drucker">
            Nach dem Speichern verbindet sich das Display per verschlüsseltem MQTT (Port 8883) mit dem Drucker. Dafür wird der Zugangscode aus dem LAN-Only-Modus benötigt.
          </Callout>
        )}
      </Card>

      <div className="stack-col">
        <Card
          eyebrow="MANUELLE EINGABE"
          title="Druckerdaten"
          subtitle="Der Zugangscode wird nur auf dem Gerät gespeichert und nie im Klartext an den Browser zurückgegeben."
        >
          <div className="form-grid">
            <TextField
              label="IP-Adresse oder Hostname"
              placeholder="z. B. 192.168.1.50"
              value={host}
              onChange={(e) => setHost(e.target.value)}
              error={hostError}
              autoComplete="off"
              spellCheck={false}
            />
            <TextField
              label="Seriennummer (SN)"
              placeholder="z. B. 01S00C123456789"
              value={serial}
              onChange={(e) => setSerial(e.target.value.toUpperCase())}
              error={serialError}
              autoComplete="off"
              spellCheck={false}
              className="mono-input"
            />
            <TextField
              label="Zugangscode"
              type="password"
              placeholder={cfg.accessCodeSet ? '•••••••• (gespeichert)' : '8-stelliger Zugangscode'}
              value={code}
              onChange={(e) => setCode(e.target.value)}
              autoComplete="new-password"
              hint="Leer lassen, um den gespeicherten Code nicht zu ändern."
            />
            <TextField
              label="Anzeigename (optional)"
              placeholder="z. B. X1 Carbon"
              value={name}
              onChange={(e) => setName(e.target.value)}
              hint="Wird auf dem Display im Bereitschaftsmodus angezeigt."
            />
            <TextField
              label="Vorschau-IP (optional)"
              placeholder="z. B. 192.168.1.50"
              value={previewHost}
              onChange={(e) => setPreviewHost(e.target.value)}
              hint="Direkte IP des Druckers für das Vorschaubild im Hintergrund der Druckt-Ansicht. Leer lassen, wenn das FaceBuddy direkt mit dem Drucker spricht; bei Gateway/Bifrost hier die Drucker-IP eintragen."
              autoComplete="off"
              spellCheck={false}
            />
          </div>
          <div className="hero-actions">
            <Button icon={<Save size={16} />} onClick={() => void save()} loading={saving} disabled={!canSave}>
              Speichern &amp; verbinden
            </Button>
            <span className="muted small">Änderungen werden sofort angewendet – kein Neustart nötig.</span>
          </div>

          <div className="help-grid">
            <div className="help-item">
              <span className="help-icon"><KeyRound size={16} /></span>
              <div>
                <strong>Wo finde ich den Zugangscode?</strong>
                <span className="muted small">A1-Reihe: Einstellungen → LAN-Only-Modus. P1-Reihe: Einstellungen → WLAN. X1-Reihe: Einstellungen → Allgemein.</span>
              </div>
            </div>
            <div className="help-item">
              <span className="help-icon"><ShieldCheck size={16} /></span>
              <div>
                <strong>Bleibt alles lokal?</strong>
                <span className="muted small">Ja. Das FaceBuddy liest nur Statusdaten über den lokalen MQTT-Broker des Druckers und benötigt keine Cloud-Anmeldung.</span>
              </div>
            </div>
          </div>
        </Card>

        <Card
          eyebrow="NETZWERKSCAN"
          title="Drucker im LAN finden"
          subtitle="Sendet eine Bambu-SSDP-Suche und sammelt Antworten von Druckern im gleichen Netzwerk."
          action={
            <Button variant="outline" size="sm" icon={<Search size={15} />} onClick={() => void scan()} loading={scanning}>
              {scanning ? 'Suche …' : 'Netzwerk scannen'}
            </Button>
          }
        >
          {scanError && (
            <Callout tone="danger" title="Scan fehlgeschlagen">
              {scanError}
            </Callout>
          )}
          {!found && !scanning && !scanError && (
            <div className="empty-panel">
              <Radar size={26} />
              <strong>Noch nicht gescannt</strong>
              <span className="muted small">Der Scan dauert einige Sekunden. Der Drucker muss eingeschaltet und im selben Netzwerk sein.</span>
            </div>
          )}
          {scanning && (
            <div className="empty-panel">
              <Radar size={26} className="spin-slow" />
              <strong>Suche läuft …</strong>
              <span className="muted small">Warte auf Antworten von Druckern im lokalen Netzwerk.</span>
            </div>
          )}
          {found && found.length === 0 && (
            <Callout tone="warning" title="Keine Drucker gefunden">
              Prüfe, ob sich der Drucker im gleichen WLAN befindet und die Geräte-Kommunikation im Router erlaubt ist. Alternativ kannst du die Daten manuell eingeben.
            </Callout>
          )}
          {found && found.length > 0 && (
            <div className="scan-list">
              {found.map((pr) => (
                <div key={`${pr.host}-${pr.serial}`} className="scan-item">
                  <span className="scan-icon"><Router size={17} /></span>
                  <div className="scan-copy">
                    <strong>{pr.name || pr.model}</strong>
                    <span className="muted small mono">
                      {pr.model} · {pr.host} · {pr.serial}
                    </span>
                  </div>
                  <Button variant="subtle" size="sm" onClick={() => applyFound(pr)}>
                    Übernehmen
                  </Button>
                </div>
              ))}
              <p className="field-hint">Nach „Übernehmen“ nur noch den Zugangscode eingeben und speichern.</p>
            </div>
          )}
        </Card>
      </div>
    </>
  );
}
