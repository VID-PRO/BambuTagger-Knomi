# BambuTagger-FaceBuddy MiniTV (ESP8266)

Eigenständiger FaceBuddy-Port für das **ESP Mini TV / SmallTV** mit **ESP-12F (ESP8266, 4 MB Flash)** und **240×240-ST7789-Display**. Das Display nutzt die komplette quadratische Fläche, übernimmt aber die FaceBuddy-Optik: sechs Designs (Mint, Aurora, Ember, Violet, Bambu Green, Mono), große Fortschrittsanzeige, Zustandsansichten und optionale Akzentfarbe. Keine Tasten – die Einrichtung läuft komplett über die Weboberfläche.

## Funktionen

- **Eigenständig:** direkte Verbindung zum Bambu-Lab-Drucker per **MQTT/TLS** (Port 8883, Benutzer `bblp`, Zugangscode) – keine Cloud, keine Bridge, kein Console-Server
- **FaceBuddy-Ansichten im Quadrat:** Boot, Setup, WLAN verbinden, Drucker verbinden, kein Drucker, Bereit (mit optionaler Uhr), Vorbereitung (Düse/Bett heizen, Homing, Leveling, Kalibrierung, Filamentwechsel …), Druckt, Pausiert, Fertig, Fehler
- **Live-Daten:** Auftragsname, Platte, Fortschritt in %, Restzeit, Layer, Düse/Bett-Temperatur, HMS-/Fehlercode
- **Fortschrittsbalken am Displayrand:** Der Fortschritt läuft als abgerundeter Balken außen um das gesamte Display (Start 12 Uhr, im Uhrzeigersinn); beim Vorbereiten/Verbinden wandert ein Segment um den Rand, bei Fehlern leuchtet der Rahmen rot. Die Web-Live-Vorschau zeigt das identisch.
- **6 Designs + eigene Akzentfarbe**, Helligkeit (PWM), 180°-Drehung, Uhr/Datum (NTP, UTC-Offset), Temperaturen/Auftrag/Uhr ein-/ausblendbar
- **Web-Konfiguration mit Live-Vorschau:** Status, WLAN, Drucker, Display-Einstellungen, Vorschau-Buttons für alle Zustände, Neustart und Werkseinstellungen – mit BambuTagger-Logo und Favicon
- **OTA-Firmwareupdate:** neue `.bin` direkt in der Weboberfläche hochladen (oder per ArduinoOTA auf Port 8266) – danach startet das MiniTV automatisch neu
- **Hotspot-Fallback:** ohne WLAN öffnet das MiniTV den WPA2-Hotspot `BambuTagger-MiniTV` (Passwort `987654321`) unter `http://192.168.4.1`
- **mDNS:** im WLAN erreichbar unter `http://<hostname>.local` (Standard `bambutagger-minitv.local`)

## Hardware & Pinbelegung

Standard-**ESP Mini TV / GeekMagic SmallTV** (ESP-12F, 1,54" 240×240 ST7789 IPS, 4 MB Flash, keine Tasten):

| Signal | ESP8266-Pin | GPIO |
| --- | --- | --- |
| SPI SCLK | D5 | 14 (HW-SPI) |
| SPI MOSI | D7 | 13 (HW-SPI) |
| Display DC | D3 | 0 |
| Display RST | D4 | 2 |
| Display CS | D8 | 15 |
| Backlight | D1 | 5 (aktiv LOW, PWM) |

Die Pins stehen als `TFT_*`-Flags in `platformio.ini` und können für abweichende Boards dort angepasst werden. Der ST7789 wird über `ST7789_2_DRIVER` angesprochen; bei einem anderen Panel ggf. auf `ST7789_DRIVER` wechseln.

## Speicher & Grenzen

Der ESP8266 hat nur ca. 80 KB RAM (kein PSRAM). Deshalb ist der Port bewusst schlank:

- kein LVGL, keine GIF-Reaktionen, keine Kamera-/Thumbnail-Vorschau, keine HMS-Klartextdatenbank, kein Live-Web-UI-Spiegeln der Kamera
- MQTT/TLS nutzt kleine TLS-Puffer (512 Byte) und einen **4096-Byte-Empfangspuffer**. Sehr große `pushall`-Frames (z. B. X1C mit 4 AMS) werden verworfen; die periodischen `push_status`-Frames des Druckers werden ausgewertet. Reicht das im eigenen Setup nicht aus, muss der Puffer in `src/printer.cpp` (`setBufferSize(...)`) angepasst werden – mehr Puffer bedeutet weniger freien Heap.
- Die Weboberfläche (inkl. Logo und Favicon als Data-URI) wird gzip-komprimiert eingebettet (~22 KB), die Einstellungen liegen in Flash-EEPROM (kein Dateisystem nötig).

## Build & Flashen

Voraussetzungen: PlatformIO, Node.js nicht nötig (Web-UI ist bereits eingebettet; nach Änderungen an `web/index.html` `python scripts/embed_ui.py` ausführen).

```
cd BambuTagger-FaceBuddy/minitv
pio run
pio run -t upload --upload-port COM5   # Port anpassen
```

Das ESP-12F hat keinen automatischen Reset über den seriellen Bootloader wie ein ESP32; zum Flashen ggf. `GPIO0` beim Einschalten/Reset auf GND ziehen (Flash-Modus) oder den vorhandenen USB-Seriell-Adapter des Mini-TV-Boards verwenden. Das ist nur für den ersten Flash nötig – ab dieser Version läuft das Update per OTA.

### Firmware-Update per OTA

- **Web-UI:** Karte **Firmware-Update (OTA)** → `.bin` aus `.pio/build/mini_tv/firmware.bin` auswählen → **Firmware hochladen**. Der Upload läuft mit Fortschrittsbalken über `POST /api/ota`, wird direkt ins Flash geschrieben (ESP8266-Updater/eboot) und das MiniTV startet danach automatisch neu. Funktioniert auch im Setup-Hotspot unter `http://192.168.4.1`.
- **ArduinoOTA:** Im WLAN lauscht das Gerät zusätzlich auf TCP-Port **8266** (Hostname = konfigurierter mDNS-Name, z. B. `bambutagger-minitv.local` bzw. Port 8266). Damit lässt sich z. B. mit `espota.py` oder PlatformIO (`upload_protocol = espota`) flashen.
- Während des Updates werden Drucker-MQTT und Display-Rendering pausiert, damit genug Heap für die Flash-Schreibvorgänge frei ist; schlägt der Upload fehl, verbindet sich das MiniTV automatisch wieder mit dem Drucker.
- Das Update ist **nicht passwortgeschützt** – nur im vertrauenswürdigen lokalen Netzwerk verwenden.

Nach dem ersten Start:

1. Mit dem Hotspot **BambuTagger-MiniTV** (Passwort `987654321`) verbinden und `http://192.168.4.1` öffnen.
2. WLAN, Drucker-IP/Hostname, Seriennummer, Zugangscode und Anzeigenamen eintragen und speichern – das Gerät startet neu und verbindet sich mit dem WLAN.
3. Im WLAN die Oberfläche unter `http://bambutagger-minitv.local` (oder der angezeigten IP) öffnen.

## Weboberfläche

- **Live-Vorschau:** quadratisches 240×240-Abbild des Displays mit Theme-Farben, Aktualisierung alle 1,5 s
- **Vorschau-Buttons:** Live, Druckt, Pausiert, Fertig, Fehler, Bereit, Düse heizt, Bett heizt
- **Einstellungen:** WLAN, Drucker (MQTT/TLS), Design, Akzentfarbe, Helligkeit, Drehung, UTC-Offset, Uhr/Temperaturen/Auftrag
- **Aktionen:** Speichern (Design-Einstellungen sofort live, Netzwerk-/Druckeränderungen mit Neustart), Neu starten, Werkseinstellungen, Firmware-Update per OTA
