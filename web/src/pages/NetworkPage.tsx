import { useEffect, useRef, useState } from 'react';
import { ExternalLink, Globe, Lock, RefreshCw, Router, Save, Signal, Wifi, WifiOff } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, MetaRow, TextField, Toggle } from '../components/ui';
import { useFaceBuddy } from '../lib/store';
import type { WifiNetwork } from '../lib/types';

function signalBars(rssi: number) {
  const level = rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -78 ? 2 : rssi >= -90 ? 1 : 0;
  return (
    <span className="signal-bars" data-level={level} aria-label={`Signal ${rssi} dBm`}>
      {[1, 2, 3, 4].map((i) => (
        <i key={i} className={i <= level ? 'on' : ''} style={{ height: 4 + i * 3 }} />
      ))}
    </span>
  );
}

function authLabel(auth: number): string {
  if (auth === 0) return 'Offen';
  if (auth >= 4) return 'WPA2/WPA3';
  if (auth === 3) return 'WPA2';
  return 'Verschlüsselt';
}

const IP_RE = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/;
function validIp(ip: string): boolean {
  const m = IP_RE.exec(ip.trim());
  if (!m) return false;
  return m.slice(1).every((p) => Number(p) >= 0 && Number(p) <= 255);
}
const HOST_RE = /^[A-Za-z][A-Za-z0-9-]{2,31}$/;

export function NetworkPage() {
  const k = useFaceBuddy();
  const s = k.status;
  const w = k.config?.wifi;

  const [ssid, setSsid] = useState('');
  const [pass, setPass] = useState('');
  const [hostname, setHostname] = useState('');
  const [apOn, setApOn] = useState(true);
  const [apSsid, setApSsid] = useState('');
  const [apPass, setApPass] = useState('');
  const [apIp, setApIp] = useState('');
  const [wifiTouched, setWifiTouched] = useState(false);
  const [hostTouched, setHostTouched] = useState(false);
  const [apTouched, setApTouched] = useState(false);
  const [savingWifi, setSavingWifi] = useState(false);
  const [savingHost, setSavingHost] = useState(false);
  const [savingAp, setSavingAp] = useState(false);
  const [scanning, setScanning] = useState(false);
  const [networks, setNetworks] = useState<WifiNetwork[] | null>(null);
  const [scanError, setScanError] = useState<string | null>(null);
  const passRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    if (!w) return;
    setSsid(w.ssid);
    setHostname(w.hostname);
    setApOn(w.apAlwaysOn);
    setApSsid(w.apSsid);
    setApIp(w.apIp);
  }, [w?.ssid, w?.hostname, w?.apAlwaysOn, w?.apSsid, w?.apIp]);

  if (!s || !w) return <PageLoading />;
  const n = s.network;

  const ssidError = wifiTouched && !ssid.trim() ? 'Bitte ein WLAN auswählen oder den Namen eingeben.' : undefined;
  const hostError = !hostname.trim()
    ? 'Hostname darf nicht leer sein.'
    : !HOST_RE.test(hostname.trim())
      ? '3–32 Zeichen: Buchstaben, Ziffern und Bindestriche; muss mit einem Buchstaben beginnen.'
      : undefined;
  const apIpError = !validIp(apIp) ? 'Bitte eine gültige IPv4-Adresse eingeben, z. B. 192.168.254.1.' : undefined;
  const apSsidError = !apSsid.trim() ? 'Der Hotspot-Name darf nicht leer sein.' : apSsid.trim().length < 8 ? 'Mindestens 8 Zeichen für einen Hotspot-Namen.' : undefined;
  const apPassError = apPass.length > 0 && apPass.length < 8 ? 'Das Passwort muss mindestens 8 Zeichen lang sein.' : undefined;

  const scan = async () => {
    setScanning(true);
    setScanError(null);
    try {
      const list = await k.scanWifi();
      setNetworks(list);
    } catch (e) {
      setScanError(e instanceof Error ? e.message : String(e));
    } finally {
      setScanning(false);
    }
  };

  const saveWifi = async () => {
    setWifiTouched(true);
    if (!ssid.trim()) return;
    setSavingWifi(true);
    try {
      const res = await k.updateWifi({ ssid: ssid.trim(), pass: pass.length > 0 ? pass : undefined });
      setPass('');
      if (res.rebootRequired) k.toast('Gerät startet neu, um die neue WLAN-Konfiguration zu übernehmen …', 'info');
    } catch {
      /* handled */
    } finally {
      setSavingWifi(false);
    }
  };

  const saveHost = async () => {
    setHostTouched(true);
    if (hostError) return;
    setSavingHost(true);
    try {
      const res = await k.updateWifi({ ssid: w.ssid, hostname: hostname.trim() });
      if (res.rebootRequired) k.toast('Hostname gespeichert – das Gerät startet neu.', 'info');
    } catch {
      /* handled */
    } finally {
      setSavingHost(false);
    }
  };

  const saveAp = async () => {
    setApTouched(true);
    if (apIpError || apSsidError || apPassError) return;
    setSavingAp(true);
    try {
      const res = await k.updateAp({ apAlwaysOn: apOn, apSsid: apSsid.trim(), apPass: apPass.length > 0 ? apPass : undefined, apIp: apIp.trim() });
      setApPass('');
      if (res.rebootRequired) k.toast('Hotspot gespeichert – das Gerät startet neu, um die Einstellungen zu übernehmen.', 'info');
    } catch {
      /* handled */
    } finally {
      setSavingAp(false);
    }
  };

  return (
    <>
      <PageHeader
        eyebrow="NETZWERK · WLAN & HOTSPOT"
        title={
          <>
            Verbunden. <span className="accent">Und immer erreichbar.</span>
          </>
        }
        lead="Der FaceBuddy arbeitet im 2,4-GHz-WLAN. Fällt dein Heimnetz aus, schaltet er automatisch seinen eigenen Hotspot frei, damit du ihn weiter konfigurieren kannst."
      />

      <Card eyebrow="AKTUELLER STATUS" title={n.staConnected ? n.ssid || 'WLAN verbunden' : n.mode === 'ap' ? 'Hotspot-Modus' : 'Verbinde mit WLAN …'} action={n.staConnected ? <Badge tone="success" dot>WLAN verbunden</Badge> : <Badge tone="warning" dot>{n.mode === 'ap' ? 'Einrichtungsmodus' : 'Verbinde …'}</Badge>}>
        <div className="meta-grid">
          <MetaRow label="WLAN" value={n.staConnected ? n.ssid : '–'} />
          <MetaRow label="IP-Adresse" value={n.staConnected ? n.ip : '–'} mono />
          <MetaRow label="Signal" value={n.staConnected ? <span className="inline-flex">{signalBars(n.rssi)} {n.rssi} dBm</span> : '–'} />
          <MetaRow
            label="Hostname"
            value={
              n.staConnected ? (
                <a className="inline-link" href={`http://${w.hostname}.local`} target="_blank" rel="noreferrer">
                  http://{w.hostname}.local <ExternalLink size={12} />
                </a>
              ) : (
                `${w.hostname}.local`
              )
            }
          />
          <MetaRow label="Hotspot" value={n.apActive ? `Aktiv · ${n.apSsid}` : 'Deaktiviert'} />
          <MetaRow label="Hotspot-IP" value={n.apIp} mono />
          <MetaRow label="Hotspot-Clients" value={String(n.apClients)} />
          <MetaRow label="Modus" value={n.mode === 'sta' ? 'Nur WLAN (STA)' : n.mode === 'ap_sta' ? 'WLAN + Hotspot (AP+STA)' : n.mode === 'ap' ? 'Nur Hotspot (AP)' : 'Offline'} />
        </div>
        {!n.staConnected && n.mode !== 'sta' && (
          <Callout tone="info" title="So erreichst du das FaceBuddy im Hotspot-Modus">
            Verbinde dein Gerät mit dem WLAN <strong>{n.apSsid}</strong> (Standardpasswort <code>987654321</code>, falls nicht geändert) und öffne <code>http://{n.apIp}</code> im Browser.
          </Callout>
        )}
        {n.staConnected && n.apActive && (
          <Callout tone="info" title="Hotspot ist zusätzlich aktiv">
            Das FaceBuddy strahlt weiterhin <strong>{n.apSsid}</strong> auf <code>{n.apIp}</code> aus. Du kannst den Hotspot unten deaktivieren – bei WLAN-Problemen schaltet sich das FaceBuddy automatisch wieder darüber frei.
          </Callout>
        )}
      </Card>

      <div className="stack-col">
        <Card
          eyebrow="WLAN WECHSELN"
          title="Heimnetzwerk"
          subtitle="Wähle das 2,4-GHz-Netzwerk, in dem auch dein Drucker hängt."
          action={
            <Button variant="outline" size="sm" icon={<RefreshCw size={14} />} onClick={() => void scan()} loading={scanning}>
              {scanning ? 'Suche …' : 'Netzwerke scannen'}
            </Button>
          }
        >
          {scanError && (
            <Callout tone="danger" title="WLAN-Scan fehlgeschlagen">
              {scanError}
            </Callout>
          )}
          {networks && (
            <div className="wifi-list">
              {networks.length === 0 && <span className="muted small">Keine Netzwerke gefunden. Versuche es erneut.</span>}
              {networks.map((net) => (
                <button
                  key={`${net.ssid}-${net.channel}`}
                  type="button"
                  className={`wifi-item ${ssid === net.ssid ? 'is-active' : ''}`}
                  onClick={() => {
                    setSsid(net.ssid);
                    if (net.auth !== 0) passRef.current?.focus();
                  }}
                >
                  <span className="wifi-item-icon">{net.auth === 0 ? <Wifi size={16} /> : <Lock size={15} />}</span>
                  <span className="wifi-item-copy">
                    <strong>{net.ssid}</strong>
                    <span className="muted small">
                      {authLabel(net.auth)} · Kanal {net.channel}
                    </span>
                  </span>
                  <span className="wifi-item-signal">
                    {signalBars(net.rssi)}
                    <span className="muted small">{net.rssi}</span>
                  </span>
                </button>
              ))}
            </div>
          )}

          <div className="form-grid">
            <TextField label="Netzwerkname (SSID)" value={ssid} onChange={(e) => setSsid(e.target.value)} error={ssidError} placeholder="Name deines WLANs" autoComplete="off" spellCheck={false} />
            <TextField
              ref={passRef}
              label="WLAN-Passwort"
              type="password"
              value={pass}
              onChange={(e) => setPass(e.target.value)}
              placeholder={w.passSet ? '•••••••• (gespeichert)' : 'Passwort eingeben'}
              autoComplete="new-password"
              hint="Nur 2,4 GHz wird unterstützt. Leer lassen, um das gespeicherte Passwort zu behalten."
            />
          </div>
          <div className="hero-actions">
            <Button icon={<Wifi size={16} />} onClick={() => void saveWifi()} loading={savingWifi}>
              Speichern &amp; verbinden
            </Button>
            <span className="muted small">Die Verbindung wird sofort umgeschaltet.</span>
          </div>
        </Card>

        <Card eyebrow="HOSTNAME" title="Name im Netzwerk" subtitle="Unter diesem Namen erreichst du das FaceBuddy per mDNS im Browser.">
          <TextField
            label="Hostname"
            value={hostname}
            onChange={(e) => setHostname(e.target.value.toLowerCase())}
            error={hostTouched ? hostError : undefined}
            hint={`Aufrufbar unter http://${hostname || 'bambutagger-facebuddy'}.local`}
            autoComplete="off"
            spellCheck={false}
          />
          <div className="hero-actions">
            <Button variant="outline" icon={<Globe size={16} />} onClick={() => void saveHost()} loading={savingHost} disabled={Boolean(hostError)}>
              Hostname speichern
            </Button>
          </div>
          <Callout tone="info" title="Hinweis">
            Nach einer Hostname-Änderung startet das Gerät möglicherweise neu. Die Web-Oberfläche ist danach unter dem neuen Namen erreichbar.
          </Callout>
        </Card>
      </div>

      <Card
        eyebrow="HOTSPOT"
        title="Eigener Access Point"
        subtitle="Der Hotspot dient als Rettungsnetz: Ist das Heim-WLAN nicht erreichbar, wird er automatisch aktiv."
        action={<Badge tone={n.apActive ? 'accent' : 'neutral'} dot>{n.apActive ? 'Aktiv' : 'Inaktiv'}</Badge>}
      >
        <Toggle
          label="Hotspot immer aktiv lassen"
          hint="Empfohlen für die Ersteinrichtung und als Absicherung. Bei reinem WLAN-Betrieb kannst du ihn ausschalten."
          checked={apOn}
          onChange={setApOn}
        />
        <div className="form-grid form-grid-3">
          <TextField label="Hotspot-Name (SSID)" value={apSsid} onChange={(e) => setApSsid(e.target.value)} error={apTouched ? apSsidError : undefined} autoComplete="off" spellCheck={false} />
          <TextField
            label="Hotspot-Passwort"
            type="password"
            value={apPass}
            onChange={(e) => setApPass(e.target.value)}
            placeholder={w.apPassSet ? '•••••••• (gespeichert)' : 'Mindestens 8 Zeichen'}
            error={apTouched ? apPassError : undefined}
            hint="Standard: 987654321"
            autoComplete="new-password"
          />
          <TextField label="Hotspot-IP-Adresse" value={apIp} onChange={(e) => setApIp(e.target.value)} error={apTouched ? apIpError : undefined} hint="Muss sich vom Heimnetz unterscheiden." autoComplete="off" spellCheck={false} />
        </div>
        <div className="hero-actions">
          <Button icon={<Save size={16} />} onClick={() => void saveAp()} loading={savingAp}>
            Hotspot speichern
          </Button>
          <span className="muted small">Änderungen an Hotspot-Name, Passwort oder IP werden nach einem Neustart aktiv.</span>
        </div>
        {apOn && (
          <div className="ap-preview">
            <Router size={16} />
            <span>
              Hotspot: <strong>{apSsid || '–'}</strong> · IP <code>{apIp || '–'}</code> · {w.apPassSet ? 'Passwort gesetzt' : 'Kein Passwort'}
            </span>
          </div>
        )}
        {!n.staConnected && n.mode !== 'sta' && (
          <Callout tone="warning" title="Du bist gerade über den Hotspot verbunden?">
            Ein Neustart oder eine Änderung der Hotspot-Einstellungen trennt kurzzeitig die Verbindung. Verbinde dich danach erneut mit dem Hotspot.
          </Callout>
        )}
        <div className="inline-flex gap-sm muted small">
          <WifiOff size={14} /> Tipp: Bei Gastnetzwerken muss die Geräte-Kommunikation erlaubt sein, damit das FaceBuddy den Drucker erreicht.
        </div>
      </Card>
    </>
  );
}
