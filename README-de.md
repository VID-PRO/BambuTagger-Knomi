<p align="center">
  <img src="Logo/klein.png" alt="BambuTagger" width="220">
</p>

<h1 align="center">BambuTagger-FaceBuddy</h1>

<p align="center">
  <strong>Moderne Firmware für das BIGTREETECH Panda Knomi Display</strong><br>
  Web-Konfiguration · Live-Vorschau im Browser · eigene GIF-Reaktionen für jeden Druckerzustand
</p>

<p align="center">
  <a href="https://www.bambutagger.de"><img alt="BambuTagger" src="https://img.shields.io/badge/BambuTagger-Project-00C64D?style=flat-square"></a>
  <img alt="Platform" src="https://img.shields.io/badge/Platform-ESP32-2D2D2D?style=flat-square">
  <img alt="Framework" src="https://img.shields.io/badge/Framework-Arduino-2D2D2D?style=flat-square">
  <img alt="Web UI" src="https://img.shields.io/badge/Web_UI-React_%2B_Vite-61DAFB?style=flat-square">
  <a href="LICENSE"><img alt="License" src="https://img.shields.io/badge/License-AGPL--3.0-blue?style=flat-square"></a>
  <a href="https://ko-fi.com/bambutagger"><img alt="Ko-fi" src="https://img.shields.io/badge/Ko--fi-Support-FF5E5B?style=flat-square&logo=ko-fi&logoColor=white"></a>
</p>

[English](README.md) | **Deutsch**

<p align="center">
  <a href="docs/screenshots/overview.png"><img src="docs/screenshots/overview.png" alt="BambuTagger-FaceBuddy Web-Oberfläche: Übersicht mit Live-Vorschau des runden Displays" width="760"></a><br>
  <sub><b>Web UI · Übersicht</b> — Live-Vorschau des runden Displays mit Zustands-Chips, Steuerung und Statusleiste.</sub>
</p>

> [!NOTE]
> Kein offizielles Produkt von Bambu Lab oder BIGTREETECH. Die Firmware nutzt ausschließlich die lokalen, nicht-kritischen Statusdaten des Druckers (MQTT im LAN) und benötigt keine Cloud-Anmeldung.

---

## Screenshots

<table>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/reactions.png"><img src="docs/screenshots/reactions.png" alt="Reaktionsplätze mit runden Mini-Vorschauen" width="380"></a><br>
      <sub><b>Reaktionen &amp; GIF-Studio</b> — alle 16 Reaktionsplätze und das GIF-Studio</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/design.png"><img src="docs/screenshots/design.png" alt="Design-Auswahl mit runden Display-Vorschauen" width="380"></a><br>
      <sub><b>Design &amp; Farbwelten</b> — 6 Designs, Akzentfarbe, Helligkeit und Ruhemodus</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/reaction-studio.png"><img src="docs/screenshots/reaction-studio.png" alt="Reaktions-Studio mit großer Vorschau und GIF-Auswahl" width="380"></a><br>
      <sub><b>Reaktions-Studio</b> — eigene GIFs hochladen, prüfen und zuweisen</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/preview-states.png"><img src="docs/screenshots/preview-states.png" alt="Alle Zustände der Live-Vorschau" width="380"></a><br>
      <sub><b>Live-Vorschau</b> — jeder Zustand direkt auf dem echten Display testen</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/printer.png"><img src="docs/screenshots/printer.png" alt="Drucker-Konfiguration mit Zugangscode, Seriennummer und MQTT" width="380"></a><br>
      <sub><b>Drucker &amp; MQTT</b> — SSDP-Scan, Zugangscode, Vorschau-IP und MQTT</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/network.png"><img src="docs/screenshots/network.png" alt="Netzwerk mit WLAN-Scan, Hostname und Hotspot" width="380"></a><br>
      <sub><b>Netzwerk &amp; Hotspot</b> — WLAN-Scan, Hostname und Hotspot-Einstellungen</sub>
    </td>
  </tr>
  <tr>
    <td align="center" colspan="2">
      <a href="docs/screenshots/firmware.png"><img src="docs/screenshots/firmware.png" alt="Firmware-Seite mit Systeminfo, GitHub-Update und Protokoll" width="380"></a><br>
      <sub><b>Firmware &amp; OTA</b> — Systeminfo, OTA-Upload, Protokoll und Werkseinstellungen</sub>
    </td>
  </tr>
</table>

---


## Display-Screenshots

Display-Aufnahmen des runden 240×240-Displays für die wichtigsten Druckerzustände (gerendert aus demselben Display-Modell wie die Firmware).

<table>
  <tr>
    <td align="center" width="50%">
      <a href="docs/images/display/display-printing.png"><img src="docs/images/display/display-printing.png" alt="Display im Zustand Druckt mit Fortschrittsring, Auftragsname, Restzeit und Temperaturen" width="220"></a><br>
      <sub><b>Druckt</b> &ndash; Fortschrittsring, Auftragsname, Restzeit und Temperaturen</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/images/display/display-paused.png"><img src="docs/images/display/display-paused.png" alt="Display im Zustand Pausiert mit bernsteinfarbenem Fortschrittsring" width="220"></a><br>
      <sub><b>Pausiert</b> &ndash; pausierter Zustand mit bernsteinfarbenem Fortschrittsring</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/images/display/display-heating.png"><img src="docs/images/display/display-heating.png" alt="Display beim Aufheizen der Düse mit Zieltemperatur" width="220"></a><br>
      <sub><b>Düse heizt</b> &ndash; Zustand Düse heizt mit Zieltemperatur</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/images/display/display-idle.png"><img src="docs/images/display/display-idle.png" alt="Display im Zustand Bereit mit Uhrzeit, Druckername und Bereit-Status" width="220"></a><br>
      <sub><b>Bereit</b> &ndash; Uhrzeit, Druckername und Status Bereit</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/images/display/display-finished.png"><img src="docs/images/display/display-finished.png" alt="Display nach abgeschlossenem Druck mit 100-Prozent-Fortschrittsring" width="220"></a><br>
      <sub><b>Fertig</b> &ndash; abgeschlossener Druck mit 100-%-Fortschrittsring</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/images/display/display-error.png"><img src="docs/images/display/display-error.png" alt="Display im Fehlerzustand mit Warnmeldung" width="220"></a><br>
      <sub><b>Fehler</b> &ndash; Fehlerzustand mit Warnmeldung</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/images/display/display-setup.png"><img src="docs/images/display/display-setup.png" alt="Display im Hotspot-Einrichtungsmodus mit WLAN-QR-Code und IP-Adresse" width="220"></a><br>
      <sub><b>Einrichtung</b> &ndash; Hotspot-/Einrichtungsbildschirm mit WLAN-QR-Code und IP-Adresse</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/images/display/display-update.png"><img src="docs/images/display/display-update.png" alt="Display während eines Firmware-Updates mit OTA-Fortschritt in Prozent" width="220"></a><br>
      <sub><b>Firmware-Update</b> &ndash; OTA-Fortschritt mit Prozentanzeige</sub>
    </td>
  </tr>
</table>

Die Aufnahmen wurden aus der Web-Vorschau gerendert und entsprechen der 240 × 240-Display-UI auf dem Gerät.

---

## Was ist neu?

Die Stock-Firmware des Panda Knomi zeigt GIFs für feste Zustände. **BambuTagger-FaceBuddy** behält diese Idee bei, denkt sie aber neu:

| Bereich | Details |
| --- | --- |
| **Modernes Vektor-UI** | 6 Designs (Mint, Aurora, Ember, Violet, Bambu Green, Mono), eigene Akzentfarbe, Uhr, Temperaturen, Auftragsname, 180°-Drehung, Helligkeit und Ruhemodus – gestochen scharf auf dem 240 × 240 runden Display gerendert |
| **Druckjob-Vorschau im Hintergrund** | In der "Druckt"-Ansicht wird das Vorschaubild des aktuellen Druckauftrags (Plate-Preview) halbtransparent (ca. 75 % Deckkraft) ausschließlich innerhalb des Fortschrittsrings angezeigt - der Bereich außerhalb des Rings bleibt transparent. Das Bild wird direkt vom Drucker geladen (LAN-HTTP `/i1/get_preview.png` oder FTPS Port 990, wie bei Bambu Studio) und erscheint ebenso in der Web-Live-Vorschau |
| **16 Reaktionsplätze** | Jeder Zustand (Bereit, Vorbereitung, Düse heizen, Druckbett heizen, Referenzieren, Nivellieren, Düse reinigen, Kalibrierung, Filamentwechsel/-laden/-entladen, Kammer kühlen, Druckt, Pausiert, Fertig, Fehlgeschlagen) hat eine integrierte, animierte Vektor-Reaktion |
| **Eigene GIFs** | Jede Reaktion lässt sich durch ein eigenes GIF ersetzen: auswählen, **vor dem Anwenden ansehen**, verwenden oder jederzeit auf die integrierte Reaktion zurücksetzen. Prüfung im Browser **und** auf dem Gerät (GIF-Header, max. 240 × 240 px, 1,5 MB pro GIF, 3 MB gesamt) |
| **Live-Kamera im Wechsel** | In der Druckt-Ansicht wechselt das Bild im Fortschrittsring alle 5 Sekunden zwischen dem Druckjob-Vorschaubild und einem aktuellen Kamerabild des Druckers (JPEG-Standbild über den TLS-Dienst auf Port 6000, `mem:/26`, wie die „Printer Preview" in Bambu Studio). Läuft der Drucker nicht oder ist die Kamera nicht erreichbar, bleibt das Vorschaubild dauerhaft sichtbar. Auch die Web-Live-Vorschau zeigt den Wechsel |
| **Fehlermeldungen auf dem Display** | Druckerfehler (HMS- und `print_error`-Codes) werden mit deutschem Klartext aus der P2S-HMS-Datenbank (Modell 22E, `scripts/gen_hms.py`) angezeigt – mehrzeilig in der Fehleransicht. FaceBuddy-Systemfehler (Kamera nicht erreichbar, Vorschau nicht verfügbar) wechseln in der Druckt-Ansicht alle 5 Sekunden mit dem Auftragsnamen (darunter „Plate N“) als gelbe Hinweiszeile ab, bis sie behoben sind |
| **Live-Vorschau** | Die Web-Oberfläche spiegelt das echte Display in Echtzeit. Jeder Zustand kann per Klick auf dem Gerät getestet werden („Auf Display testen“) |
| **Demo-Modus** | Ohne Hardware: Die Web-App simuliert einen X1 Carbon samt Zuständen, Fortschritt, Temperaturen und Restzeit – ideal zum Ausprobieren von Designs und Reaktionen |
| **Bambu Lab MQTT** | Lokale Verbindung per TLS (Port 8883, Benutzer `bblp`, Zugangscode), automatischer Reconnect, große Push-Frames (64 KB Puffer, X1C mit 4 AMS / H2D), HMS-Fehler, AMS-Filamente, Pause / Fortsetzen / Abbrechen direkt aus der Web-Oberfläche |
| **Geführte Einrichtung** | SSDP-Netzwerkscan nach Druckern, WLAN-Scan, Hotspot-Fallback mit Captive Portal, mDNS (`http://bambutagger-facebuddy.local`), änderbarer Hostname |
| **Wartung** | OTA-Update direkt im Browser, Systemprotokoll, Neustart, Werkseinstellungen (Web oder BOOT-Taste 5 s) |
| **Deutsch & responsiv** | Vollständig deutschsprachige Web-Oberfläche, funktioniert auf Smartphone, Tablet und Desktop |

---

## Hardware

Die Firmware ist für das **BIGTREETECH Panda Knomi** (ESP32-WROVER) ausgelegt:

| Bauteil | Details |
| --- | --- |
| MCU | ESP32-WROVER, 240 MHz, 16 MB Flash, 8 MB PSRAM |
| Display | GC9A01, 1,28 Zoll, 240 × 240 px, rund, SPI |
| Bedienung | BOOT-Taste (GPIO0): kurzer Druck weckt das Display, 5 s halten = Werkseinstellungen |
| Anschluss | SPI: MOSI/SDA GPIO23, SCLK GPIO18, CS GPIO5, DC GPIO19, RST GPIO4, Backlight GPIO2 |
| Netzwerk | 2,4 GHz WLAN (STA + eigener Hotspot als Fallback) |

> [!NOTE]
> Die Firmware nutzt die **identische Partitionstabelle** wie die Stock-Firmware (`nvs`, `otadata`, `app0` @ 0x10000, `app1` @ 0x490000, `spiffs` @ 0x910000, `coredump`). Dadurch lässt sie sich auch über die OTA-Seite der Stock-Firmware installieren. Die Asset-Partition wird beim ersten Start als LittleFS formatiert – vorhandene Stock-GIFs werden dabei ersetzt.


> [!TIP]
> **Auf echter Hardware getestet:** Panda Knomi (ESP32-D0WD-V3, 8 MB PSRAM) an einem Bambu Lab P2S – WLAN, Captive-Portal-Hotspot, mDNS (`bambutagger-facebuddy.local`), MQTT/TLS, Live-Status inkl. AMS-Daten, Web-Oberfläche, Vorschau-Umschaltung und GIF-Upload/Reset auf dem Gerät wurden verifiziert.

> [!NOTE]
> **ESP Mini TV / SmallTV (ESP8266):** Für das kleine 240×240-Display mit ESP-12F (4 MB Flash, keine Tasten) gibt es den schlanken, eigenständigen FaceBuddy-Port **[minitv/](minitv/README.md)** – mit derselben FaceBuddy-Optik im quadratischen Layout, direkter MQTT/TLS-Verbindung zum Drucker und Web-Konfiguration inklusive Live-Vorschau.

---

## Installation

### Variante A: OTA über die Stock-Firmware (empfohlen für Umsteiger)

1. Lade die Release-Datei `firmware.bin` (App-Image) herunter.
2. Öffne die Web-Oberfläche deines Panda Knomi (Stock-Firmware), z. B. `http://pandaknomi.local`.
3. Gehe zu **Settings → Firmware Update**, wähle die `firmware.bin` und starte das Update.
4. Nach dem Neustart läuft BambuTagger-FaceBuddy. Die bisherigen Einstellungen werden nicht übernommen – richte WLAN und Drucker einmal neu ein.

### Variante B: USB-C / seriell (Erstinstallation oder von Stock-Restore)

Voraussetzung: PlatformIO (`pip install platformio`) oder `esptool.py`.

```bash
# 1. Repository klonen und Firmware bauen
git clone <repo-url> BambuTagger-FaceBuddy
cd BambuTagger-FaceBuddy
pio run -e panda_knomi

# 2. FaceBuddy im Download-Modus anschließen: BOOT-Taste halten, USB-C verbinden
pio run -e panda_knomi -t upload --upload-port COM5   # Port anpassen (Linux: /dev/ttyUSB0)
```

Alternativ mit `esptool` (Dateien aus `.pio/build/panda_knomi/`). Wichtig: Das Panda Knomi hat **keinen Auto-Reset** – halte die **BOOT-Taste gedrückt**, während du das USB-C-Kabel anschließt, und lass sie danach los. Das Gerät bleibt dann im Download-Modus:

```bash
# Nur Firmware aktualisieren (Einstellungen & GIFs bleiben erhalten):
python -m esptool --chip esp32 --port COM5 --baud 460800 \
  --before no-reset --after hard-reset write-flash \
  --flash-mode dio --flash-freq 80m --flash-size 16MB \
  0x10000 .pio/build/panda_knomi/firmware.bin

# Komplette Neuinstallation (löscht alles, Gerät startet im Hotspot-Modus):
python -m esptool --chip esp32 --port COM5 --baud 460800 \
  --before no-reset --after hard-reset write-flash \
  --flash-mode dio --flash-freq 80m --flash-size 16MB --erase-all \
  0x1000  .pio/build/panda_knomi/bootloader.bin \
  0x8000  .pio/build/panda_knomi/partitions.bin \
  0x10000 .pio/build/panda_knomi/firmware.bin
```

Nach dem Flashen das USB-C-Kabel kurz abziehen und ohne BOOT wieder anstecken, damit die neue Firmware startet. Unter Windows ist für den USB-Seriell-Wandler ggf. der CH340-Treiber nötig. Eine bereits laufende BambuTagger-FaceBuddy-Firmware aktualisierst du bequem per **OTA** in der Web-Oberfläche (Seite *Firmware*).

### Variante C: Factory-Image `BambuTagger-FaceBuddy.bin` aus einem Release

Jedes neue GitHub-Release enthält die fertige Factory-Image-Datei **`BambuTagger-FaceBuddy.bin`** (Bootloader + Partitionstabelle + Firmware in einer Datei, geflasht ab Adresse `0x0`), das App-Image **`firmware.bin`** für das GitHub-Ein-Klick-OTA in der Weboberfläche sowie **`BambuTagger-MiniTV.bin`** für das ESP8266-MiniTV-OTA. Sie wird automatisch von der GitHub Action *Release Firmware* gebaut und an das Release angehängt.

1. `BambuTagger-FaceBuddy.bin` aus den [Releases](https://github.com/VID-PRO/BambuTagger-FaceBuddy/releases) herunterladen.
2. FaceBuddy in den Download-Modus versetzen: BOOT-Taste halten, USB-C-Kabel anstecken, BOOT loslassen.
3. Factory-Image flashen:

   ```bash
   python -m esptool --chip esp32 --port COM5 --baud 460800 \
     --before no-reset --after hard-reset write-flash \
     --flash-mode dio --flash-freq 80m --flash-size 16MB \
     0x0 BambuTagger-FaceBuddy.bin
   ```

4. USB-C-Kabel kurz abziehen und ohne BOOT wieder anstecken.

Das Factory-Image enthält keine WLAN- oder Druckerdaten – nach dem Flashen startet das FaceBuddy im Hotspot-Modus (siehe *Erste Einrichtung*).

---

## Erste Einrichtung

1. Nach dem ersten Start (oder nach einem Werksreset) öffnet das FaceBuddy seinen Hotspot:
   - **WLAN:** `BambuTagger-FaceBuddy_xxxxxx` (die 6 Zeichen sind die MAC-Adresse)
   - **Passwort:** `987654321`
   - **Adresse:** `http://192.168.254.1`
   Das Display zeigt denselben Namen, ein WLAN-QR-Code zum Beitreten und die Adresse direkt an.
2. Verbinde dein Smartphone oder deinen PC mit dem Hotspot. Die Anmeldeseite (Captive Portal) öffnet sich meist automatisch – sonst im Browser `http://192.168.254.1` aufrufen.
3. **Netzwerk:** WLAN auswählen (2,4 GHz), Passwort eingeben, speichern. Verbinde dich danach wieder mit deinem Heimnetzwerk.
4. **Drucker:** Auf der Seite *Drucker* „Netzwerk scannen“ ausführen oder IP-Adresse, Seriennummer und Zugangscode (8-stellig, aus dem LAN-Only-Modus des Druckers) eintragen und speichern.
5. Fertig! Das FaceBuddy ist nun unter `http://bambutagger-facebuddy.local` (oder seiner IP-Adresse) erreichbar und zeigt den Druckstatus an.

Fällt das Heim-WLAN aus oder sind die Zugangsdaten falsch, öffnet das FaceBuddy automatisch wieder seinen Hotspot – du kannst die WLAN-Daten also jederzeit korrigieren.

---

## Web-Konfiguration

| Seite | Funktionen |
| --- | --- |
| **Übersicht** | Live-Status (Fortschritt, Restzeit, Schicht, Düse, Bett, Kammer, Tempo, Signal, HMS-Meldungen), AMS-Filamente, Pause / Fortsetzen / Abbrechen, Design-Schnellwechsel, Helligkeit; im Demo-Modus eine Live-Simulation |
| **Reaktionen** | Anzeigemodus (Reaktion & Status abwechseln / Nur Reaktion / Nur Statusanzeige), Wechselintervall, Speicherbelegung, Galerie aller 16 Reaktionsplätze und das Reaktions-Studio zum Hochladen und Vorschauen eigener GIFs |
| **Design** | 6 Farbwelten, eigene Akzentfarbe, Helligkeit, Drehung 0°/180°, Uhr/24h, Temperaturen, Auftragsname, Zeitzone, Ruhemodus |
| **Drucker** | Verbindungsstatus, SSDP-Netzwerkscan, manuelle Eingabe von IP, Seriennummer, Zugangscode, Anzeigename und optionaler **Vorschau-IP** (direkte Drucker-IP für das Hintergrund-Vorschaubild, z. B. wenn das FaceBuddy über ein Gateway wie Panda Bifrost mit dem Drucker spricht), Hilfe zur Code-Findung |
| **Netzwerk** | WLAN-Scan und -Wechsel, Hostname, Hotspot-Einstellungen (immer aktiv, SSID, Passwort, IP), aktuelle IP/mDNS-Infos |
| **Firmware** | Version, Speicherverbrauch, OTA-Upload mit Fortschritt, Systemprotokoll, Neustart, Werkseinstellungen |

### Live-Vorschau

Die Vorschau-Karte rechts (auf schmalen Bildschirmen über den Button **Vorschau** unten rechts) zeigt jederzeit das, was das Display gerade anzeigt:

- **Live** (Standard): Spiegelt den echten Zustand des Geräts.
- **Zustand-Chips** (Druckt, Pausiert, Vorbereitung, Düse heizt, Bett heizt, Bereit, Fertig, Fehler, Verbinden, Einrichtung, Update): Setzen das **echte Display** vorübergehend in den gewählten Zustand – ideal, um Designs und GIF-Reaktionen zu testen. Erneuter Klick oder „Vorschau beenden“ stellt den Live-Betrieb wieder her.
- **Eigene GIFs** werden auch in der Vorschau abgespielt, sobald sie auf dem Gerät aktiv sind.

### Demo-Modus

Ohne angeschlossenes FaceBuddy (z. B. beim lokalen Entwickeln oder auf einem gehosteten Build) startet die Web-App automatisch im **Demo-Modus**: Ein simulierter X1 Carbon liefert alle Zustände, und die Seite *Übersicht* enthält Regler für Zustand, Vorbereitungsschritt, Fortschritt, Temperaturen und Restzeit. Eigenen GIFs werden im Demo-Modus im Browser (IndexedDB) gespeichert und in der Vorschau abgespielt.

Über **Gerät verbinden** (Seitenleiste oder Demo-Banner) kann sich die Demo-Oberfläche auch mit einem echten FaceBuddy im selben Netzwerk verbinden, z. B. `http://bambutagger-facebuddy.local`.

---

## Reaktionen & eigene GIFs

### Reaktionsplätze

Welcher Platz erscheint, leitet die Firmware aus `gcode_state` und `stg_cur` ab. Neuere Drucker (z. B. P2S) lassen `gcode_state` während der gesamten Vorbereitung auf `RUNNING`; deshalb werden die Statusstufen sowohl bei `PREPARE` als auch bei `RUNNING` ausgewertet. `PAUSE`, `FINISH` und `FAILED` haben Vorrang. Solange Düse oder Bett mehr als 5 °C unter ihrem Zielwert liegen, haben die Heiz-Reaktionen Vorrang vor anderen Vorbereitungsstufen (z. B. Kalibrierung).

| Reaktionsplatz | Auslöser |
| --- | --- |
| Bereit | `gcode_state = IDLE` (ohne HMS-Meldungen) |
| Vorbereitung | `gcode_state = PREPARE` (oder `RUNNING` vor dem ersten Layer), kein spezieller Schritt erkannt |
| Düse heizen | `stg_cur` 7, 15 (oder Düsenziel > Ist + 3 °C) |
| Druckbett heizen | `stg_cur` 2, 49, 54 (oder Bettziel > Ist + 3 °C) |
| Referenzieren | `stg_cur` 13, 59 |
| Druckbett nivellieren | `stg_cur` 1, 40, 47, 48 |
| Düse reinigen | `stg_cur` 14 |
| Kalibrierung | `stg_cur` 3, 8, 12, 18, 19, 25, 36–39, 43, 46, 56–58, 60, 61 |
| Filamentwechsel | `stg_cur` 4 |
| Filament entladen | `stg_cur` 22 |
| Filament laden | `stg_cur` 24 |
| Kammer kühlen | `stg_cur` 29, 50 |
| Druckt | `gcode_state = RUNNING`, kein spezieller `stg_cur`-Schritt aktiv (z. B. `0`/`255`) |
| Pausiert | `gcode_state = PAUSE` |
| Fertig | `gcode_state = FINISH` (bleibt 30 Minuten sichtbar) |
| Fehlgeschlagen | `gcode_state = FAILED`, HMS-/Druckfehler im Pausenzustand (z. B. Druckplatte nicht erkannt), Fehler-Pausenstatus (`stg_cur` 6, 17, 20, 21, 23, 26–28, 32–35) oder HMS-Meldungen im Bereitschaftszustand |

Jeder Reaktionsplatz hat eine eigene, zur Drucker-Aktion passende Vektor-Animation, die auch die Web-Vorschau spiegelt: Düse heizen (Thermometer mit aufsteigenden Hitzewellen), Bett heizen (beheizte Platte mit Wärmewellen), Referenzieren (Achsenkreuz mit einfahrenden Positionspunkten), Nivellieren (wandernde Probepunkte am Ring und 3×3-Mesh), Düse reinigen (hin- und herfahrender Wischer), Kalibrierung (Zeigerinstrument), Filamentwechsel (rotierende Tauschpfeile), Filament laden/entladen (gerichtete Filamentstriche mit Pfeil), Kammer kühlen (rotierender Lüfter), Druckt (umlaufende Punkte am Fortschrittsring), Pausiert (atmender Warnring), Fertig (Glühen mit Funken) und Fehlgeschlagen (pulsierender Herzschlag-Ring).

### Anzeigemodi

- **Reaktion & Status abwechseln** (Standard): Hat ein Zustand ein eigenes GIF, wechselt das Display alle *N* Sekunden (4–30 s, Standard 10 s) zwischen GIF und integrierter Vektor-Statusansicht. Ohne eigenes GIF bleibt die Vektoransicht stehen.
- **Nur Reaktion**: eigene GIFs laufen im Vollbild, solange der Zustand aktiv ist.
- **Nur Statusanzeige**: Eigene GIFs bleiben gespeichert, werden aber nicht abgespielt.

### GIF-Anforderungen

- Format: GIF87a/GIF89a, maximal **240 × 240 px**
- Maximal **1,5 MB** pro GIF, insgesamt höchstens **3 MB** für alle Reaktionen
- Werte werden sowohl im Browser (sofortige Rückmeldung) als auch auf dem Gerät (GIF-Header beim Upload) geprüft
- Transparente GIFs werden – wie bei der Stock-Firmware – auf schwarzem Hintergrund dargestellt; der letzte Frame sollte zum ersten passen
- GIFs werden im LittleFS der Asset-Partition gespeichert und überleben OTA-Updates; ein Werksreset entfernt sie

---

## API (Auszug)

Alle Endpunkte liegen unter `/api/` und senden CORS-Header (`Access-Control-Allow-Origin: *`), damit die gehostete Demo sich verbinden kann.

| Methode & Pfad | Beschreibung |
| --- | --- |
| `GET /api/meta` | Geräteinfo (Version, Chip, MAC, Speicher) |
| `GET /api/status` | Kompletter Status inkl. Displaymodell (`screen`), Reaktionen, OTA-Status |
| `GET /api/config` | Konfiguration (Passwörter werden nur als `…Set`-Flags ausgegeben) |
| `PUT /api/config/display` | Design, Helligkeit, Uhr, Ruhemodus, Reaktionsmodus … |
| `PUT /api/config/printer` | Drucker-Host, Seriennummer, Anzeigename, optional Zugangscode |
| `PUT /api/config/wifi` | WLAN (SSID, optional Passwort, optional Hostname) |
| `PUT /api/config/ap` | Hotspot-Einstellungen (Neustart erforderlich) |
| `POST /api/wifi/scan` | WLAN-Scan |
| `POST /api/printer/scan` | Bambu-SSDP-Scan im LAN |
| `POST /api/printer/command` | `pause`, `resume`, `stop` |
| `POST /api/preview` | `{ "state": "printing" \| … \| null }` – Vorschauzustand auf dem Display |
| `GET /api/thumbnail.png` | Zuletzt geladenes Druckjob-Vorschaubild (PNG, für die Web-Vorschau) |
| `GET /api/camera.jpg` | Aktuellstes Kamerabild des Druckers (JPEG, für die Web-Vorschau) |
| `GET /api/reactions/<slot>.gif` | Gespeichertes GIF eines Reaktionsplatzes |
| `POST /api/reactions/<slot>` | GIF-Upload (multipart, Feld `file`) |
| `DELETE /api/reactions/<slot>` | Eigene Reaktion zurücksetzen |
| `POST /api/ota` | Firmware-Upload (multipart, Feld `firmware`) |
| `GET /api/ota/check` | Neuestes GitHub-Release prüfen (`firmware.bin`, Vergleich mit `FACEBUDDY_VERSION`) |
| `POST /api/ota/github` | Firmware vom GitHub-Release laden und installieren, danach Neustart |
| `POST /api/system/reboot` / `POST /api/system/reset` | Neustart / Werkseinstellungen (`{ "confirm": "RESET" }`) |
| `GET /api/logs` | Systemprotokoll (Ringpuffer, 160 Zeilen) |

---

## Selbst bauen

Voraussetzungen: **Node.js 20+**, **Python 3.10+** (mit Pillow für das Logo-Skript), **PlatformIO Core** (Python-Paket `platformio`).

```bash
# 1. Gemeinsame UI-Spezifikation -> Firmware-Header + TypeScript
python scripts/gen_ui_spec.py

# 2. Web-Oberfläche bauen
cd web
npm install
npm run build          # erzeugt web/dist
cd ..

# 3. Web-Assets (gzip) in die Firmware einbetten
python scripts/embed_web.py

# 4. Firmware bauen
pio run -e panda_knomi
```

Optional (generierte Dateien sind bereits im Repository):

```bash
node scripts/gen_fonts.mjs      # Poppins-Fonts (LVGL C-Dateien) aus assets/fonts/Poppins-SemiBold.ttf
python scripts/gen_logo.py      # Logo/bambutagger.png -> LVGL-Bild + Web-Assets
```

### Web-App entwickeln

```bash
cd web
npm run dev        # Vite-Dev-Server auf http://127.0.0.1:5173 (Demo-Modus)
npm run preview    # gebaute App lokal unter http://127.0.0.1:4173
npm test           # Unit-Tests (Vitest)
npm run shots      # Screenshots für die Doku (Chrome/Edge erforderlich, Preview-Server muss laufen)
npm run test:e2e -- <ordner-mit-testdateien>   # optionaler End-to-End-Smoke-Test im Demo-Modus
```

---

## Releases & GitHub Actions

| Workflow | Auslöser | Ergebnis |
| --- | --- | --- |
| `.github/workflows/build.yml` | Push / Pull Request | Tests und Build der Web-App sowie der Firmware (Artifacts: `firmware.bin`, `bootloader.bin`, `partitions.bin`) |
| `.github/workflows/release.yml` | Neues Release (*published*) oder manuell | Baut das Factory-Image **`BambuTagger-FaceBuddy.bin`** (flashbar ab `0x0`, ca. 1,8 MB) und hängt es an das Release an; bei manuellem Start steht es als Workflow-Artifact bereit |

**Neues Release veröffentlichen:** GitHub → *Releases* → *Draft a new release* → Tag setzen (z. B. `v1.0.1`) → *Publish release*. Die Action *Release Firmware* startet automatisch, baut die Firmware aus dem Tag inklusive Web-App und lädt `BambuTagger-FaceBuddy.bin` als Release-Asset hoch (`gh release upload ... --clobber`, also auch bei erneutem Lauf sicher ersetzbar).

## Projektstruktur

```text
BambuTagger-FaceBuddy/
├─ Logo/                     Branding (bambutagger.png, Favicon, …)
├─ assets/fonts/             Poppins-SemiBold.ttf + OFL-Lizenz
├─ boards/panda_knomi.json   PlatformIO-Board (ESP32-WROVER, 16 MB)
├─ partitions.csv            Partitionstabelle (identisch zur Stock-Firmware)
├─ platformio.ini            Build-Konfiguration
├─ shared/ui-spec.json       Single Source of Truth: Designs, Reaktionen, Grenzwerte
├─ .github/workflows/
│  ├─ build.yml              CI: Web-Tests + Firmware-Build (Push/PR)
│  └─ release.yml            Release: Factory-Image BambuTagger-FaceBuddy.bin bauen & anhängen
├─ scripts/
│  ├─ gen_ui_spec.py         ui-spec.json -> include/ui_spec.h + web/src/generated/uiSpec.ts
│  ├─ gen_fonts.mjs          Poppins -> LVGL-Fonts (src/fonts/*.c)
│  ├─ gen_logo.py            Logo -> LVGL-Bild + Web-Assets
│  └─ embed_web.py           web/dist -> src/web_assets.cpp (gzip)
├─ src/
│  ├─ main.cpp               Setup, Core-1-Loop (LVGL)
│  ├─ config.*               App-Konfiguration (NVS/Preferences)
│  ├─ state.*                Gemeinsamer Zustand (Mutex-geschützt)
│  ├─ logbuf.*               Ringpuffer für das Systemprotokoll
│  ├─ core/screen_model.*    Displaymodell: Reaktionen, Texte, QR, Vorschau-Daten
│  ├─ display/               LovyanGFX + LVGL: Display, UI-Ansichten, GIF-Wiedergabe, Logo
│  ├─ printer/               Bambu-MQTT-Client (TLS) + SSDP-Discovery
│  ├─ net/                   Netzwerk-Task (AP/STA, mDNS, SNTP) + Webserver/API
│  ├─ storage/               LittleFS + Reaktions-Metadaten
│  ├─ fonts/                 Generierte Poppins-Fonts
│  └─ web_assets.*           Generierte Web-Assets
└─ web/                      React + TypeScript + Vite Web-Oberfläche
   ├─ src/lib/               Typen, Backend (HTTP + Demo), Screen-Modell, Themes
   ├─ src/components/        RoundDisplay (Canvas), Vorschau-Leiste, UI-Bausteine
   ├─ src/pages/             Übersicht, Reaktionen, Design, Drucker, Netzwerk, Firmware
   └─ scripts/shots.mjs      Screenshot-Automatisierung
```

### Architektur in Kürze

- **Core 1 (Arduino `loop`)**: LVGL-Rendering, Animationen, Tastenauswertung, Ruhemodus. Die UI baut ca. 10-mal pro Sekunde aus dem gemeinsamen Zustand ein `ScreenModel` und veröffentlicht es für die Web-API.
- **Core 0, Netzwerk-Task**: WLAN-Zustandsmaschine (AP/STA, Fallback-Hotspot), SNTP, mDNS und der Bambu-MQTT-Client (TLS, PubSubClient mit 64-KB-Puffer).
- **Core 0, Web-Task**: Synchroner `WebServer` mit REST-API, Captive-Portal-DNS, Asset-Auslieferung (gzip) sowie streamenden Uploads für GIFs und OTA.
- **Vorschau**: Die Web-App rendert dasselbe `ScreenModel` wie die Firmware – auf einem Canvas (Poppins, identische Farben/Geometrie) und optional mit dem gespeicherten GIF. Dadurch stimmt die Vorschau ohne Bildstreaming mit dem Display überein.
- **Gemeinsame Spezifikation**: Designs, Reaktionsnamen und GIF-Grenzwerte werden aus `shared/ui-spec.json` sowohl nach C++ als auch nach TypeScript generiert.

---

## Fehlerbehebung

| Problem | Lösung |
| --- | --- |
| Display bleibt dunkel | Helligkeit in der Web-Oberfläche prüfen; Firmware neu flashen (Variante B); 5 V/24 V Versorgung und Stecker prüfen |
| Kein Hotspot sichtbar | Kurz warten (AP startet nach ca. 2 s); BOOT-Taste 5 s halten für Werksreset; USB-Stromversorgung prüfen |
| Hotspot-Passwort vergessen | Werksreset (BOOT 5 s) stellt `BambuTagger-FaceBuddy_xxxxxx` / `987654321` wieder her |
| Web-Oberfläche nicht erreichbar | `http://bambutagger-facebuddy.local` oder IP versuchen; Hotspot-Fallback nutzen; bei Gastnetzwerken Geräte-Kommunikation erlauben |
| Drucker verbindet nicht | LAN-Only-Modus am Drucker aktiv? IP und Zugangscode prüfen; Drucker und FaceBuddy im selben 2,4-GHz-Netz? |
| „Access denied“ | Zugangscode falsch – Code am Drucker unter Einstellungen → LAN-Only-Modus/WLAN/Allgemein nachsehen |
| GIF wird abgelehnt | Max. 240 × 240 px, 1,5 MB pro Datei, 3 MB gesamt; Datei mit einem GIF-Optimierer verkleinern |
| Nach Stock-OTA fehlen alte GIFs | Die Asset-Partition wird für LittleFS neu formatiert; GIFs über die Seite *Reaktionen* neu hochladen |
| Seite wirkt veraltet | Browser-Cache leeren (Strg+F5) oder Gerät neu starten |

Das **Systemprotokoll** auf der Seite *Firmware* zeigt die letzten Ereignisse (WLAN, MQTT, Uploads, Fehler) und hilft bei der Diagnose. Über den seriellen Anschluss (115200 Baud) werden dieselben Logzeilen ausgegeben.

---

## Lizenz & Credits

- Firmware und Web-Oberfläche: **GNU Affero General Public License v3.0 (AGPL-3.0)** – siehe [`LICENSE`](LICENSE).
- Schriftart **Poppins**: SIL Open Font License 1.1 ([`assets/fonts/OFL.txt`](assets/fonts/OFL.txt)).
- Bibliotheken: LovyanGFX (FreeBSD), LVGL (MIT), ArduinoJson (MIT), PubSubClient (MIT), QRCode (MIT), React, Vite, Lucide Icons (ISC), Poppins via Fontsource.
- Inspiration für die Bildsprache: [PrintDeck](https://www.printdeck.xyz/de/knomi/) – unabhängiges Projekt, keine Verbindung zu BambuTagger.
- Danke an die Bambu-Lab- und Knomi-Community für Protokolldokumentation und Hardware-Infos.


---

<p align="center">
  <sub>Mit ♥ für die 3D-Druck-Community gebaut · <a href="https://www.bambutagger.de">bambutagger.de</a> · <a href="https://ko-fi.com/bambutagger">Unterstützung via Ko-fi</a></sub>
</p>
