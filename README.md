<p align="center">
  <img src="Logo/klein.png" alt="BambuTagger" width="220">
</p>

<h1 align="center">BambuTagger-FaceBuddy</h1>

<p align="center">
  <strong>Modern firmware for the BIGTREETECH Panda Knomi display</strong><br>
  Web configuration · Live preview in the browser · Custom GIF reactions for every printer state
</p>

<p align="center">
  <a href="https://www.bambutagger.de"><img alt="BambuTagger" src="https://img.shields.io/badge/BambuTagger-Project-00C64D?style=flat-square"></a>
  <img alt="Platform" src="https://img.shields.io/badge/Platform-ESP32-2D2D2D?style=flat-square">
  <img alt="Framework" src="https://img.shields.io/badge/Framework-Arduino-2D2D2D?style=flat-square">
  <img alt="Web UI" src="https://img.shields.io/badge/Web_UI-React_%2B_Vite-61DAFB?style=flat-square">
  <a href="LICENSE"><img alt="License" src="https://img.shields.io/badge/License-AGPL--3.0-blue?style=flat-square"></a>
  <a href="https://ko-fi.com/bambutagger"><img alt="Ko-fi" src="https://img.shields.io/badge/Ko--fi-Support-FF5E5B?style=flat-square&logo=ko-fi&logoColor=white"></a>
</p>

**English** | [Deutsch](README-de.md)

<p align="center">
  <a href="docs/screenshots/overview.png"><img src="docs/screenshots/overview.png" alt="BambuTagger-FaceBuddy web interface: overview with live preview of the round display" width="760"></a><br>
  <sub><b>Web UI · Overview</b> — Live preview of the round display with state chips, controls and status bar.</sub>
</p>

> [!NOTE]
> Not an official product of Bambu Lab or BIGTREETECH. The firmware uses only the printer's local, non-critical status data (MQTT on the LAN) and requires no cloud login.

---

## Screenshots

<table>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/reactions.png"><img src="docs/screenshots/reactions.png" alt="Reaction slots with round mini previews" width="380"></a><br>
      <sub><b>Reactions &amp; GIF studio</b> — all 16 reaction slots and the GIF studio</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/design.png"><img src="docs/screenshots/design.png" alt="Design selection with round display previews" width="380"></a><br>
      <sub><b>Design &amp; color themes</b> — 6 designs, accent color, brightness and sleep mode</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/reaction-studio.png"><img src="docs/screenshots/reaction-studio.png" alt="Reaction studio with large preview and GIF selection" width="380"></a><br>
      <sub><b>Reaction studio</b> — upload, check and assign custom GIFs</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/preview-states.png"><img src="docs/screenshots/preview-states.png" alt="All states of the live preview" width="380"></a><br>
      <sub><b>Live preview</b> — test every state directly on the real display</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/printer.png"><img src="docs/screenshots/printer.png" alt="Printer configuration with access code, serial number and MQTT" width="380"></a><br>
      <sub><b>Printer &amp; MQTT</b> — SSDP scan, access code, preview IP and MQTT</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/network.png"><img src="docs/screenshots/network.png" alt="Network with Wi-Fi scan, hostname and hotspot" width="380"></a><br>
      <sub><b>Network &amp; hotspot</b> — Wi-Fi scan, hostname and hotspot settings</sub>
    </td>
  </tr>
  <tr>
    <td align="center" colspan="2">
      <a href="docs/screenshots/firmware.png"><img src="docs/screenshots/firmware.png" alt="Firmware page with system info, GitHub update and log" width="380"></a><br>
      <sub><b>Firmware &amp; OTA</b> — system info, OTA upload, log and factory settings</sub>
    </td>
  </tr>
</table>

---


## Display screenshots

On-device 240×240 round display screenshots for the most important printer states (rendered from the same display model as the firmware).

<table>
  <tr>
    <td align="center" width="50%">
      <a href="docs/images/display/display-printing.png"><img src="docs/images/display/display-printing.png" alt="Display in printing state with progress ring, job name, remaining time and temperatures" width="220"></a><br>
      <sub><b>Printing</b> &ndash; progress ring, job name, remaining time and temperatures</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/images/display/display-paused.png"><img src="docs/images/display/display-paused.png" alt="Display in paused state with amber progress ring" width="220"></a><br>
      <sub><b>Paused</b> &ndash; paused state with amber progress ring</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/images/display/display-heating.png"><img src="docs/images/display/display-heating.png" alt="Display heating nozzle with target temperature" width="220"></a><br>
      <sub><b>Heating nozzle</b> &ndash; nozzle heating state with target temperature</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/images/display/display-idle.png"><img src="docs/images/display/display-idle.png" alt="Display in idle state with clock, printer name and ready status" width="220"></a><br>
      <sub><b>Idle</b> &ndash; clock, printer name and ready status</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/images/display/display-finished.png"><img src="docs/images/display/display-finished.png" alt="Display after a finished print with 100 percent progress ring" width="220"></a><br>
      <sub><b>Finished</b> &ndash; completed print with 100 % progress ring</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/images/display/display-error.png"><img src="docs/images/display/display-error.png" alt="Display in error state with warning message" width="220"></a><br>
      <sub><b>Error</b> &ndash; error state with warning message</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/images/display/display-setup.png"><img src="docs/images/display/display-setup.png" alt="Display in hotspot setup mode with Wi-Fi QR code and IP address" width="220"></a><br>
      <sub><b>Setup</b> &ndash; hotspot/setup screen with Wi-Fi QR code and IP address</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/images/display/display-update.png"><img src="docs/images/display/display-update.png" alt="Display during firmware update with OTA progress percentage" width="220"></a><br>
      <sub><b>Firmware update</b> &ndash; OTA progress with percentage</sub>
    </td>
  </tr>
</table>

The screenshots are rendered from the web preview and match the 240 × 240 on-device UI.

---

## What's new?

The stock firmware of the Panda Knomi shows GIFs for fixed states. **BambuTagger-FaceBuddy** keeps this idea but rethinks it:

| Area | Details |
| --- | --- |
| **Modern vector UI** | 6 designs (Mint, Aurora, Ember, Violet, Bambu Green, Mono), custom accent color, clock, temperatures, job name, 180° rotation, brightness and sleep mode – rendered razor-sharp on the 240 × 240 round display |
| **Print job preview in the background** | In the "Printing" view, the preview image of the current print job (plate preview) is shown semi-transparently (approx. 75 % opacity) exclusively inside the progress ring – the area outside the ring remains transparent. The image is loaded directly from the printer (LAN HTTP `/i1/get_preview.png` or FTPS port 990, as with Bambu Studio) and also appears in the web live preview |
| **16 reaction slots** | Every state (Idle, Preparing, Heating nozzle, Heating bed, Homing, Leveling, Cleaning nozzle, Calibration, Filament change/load/unload, Cooling chamber, Printing, Paused, Finished, Failed) has a built-in animated vector reaction |
| **Custom GIFs** | Every reaction can be replaced by a custom GIF: select, **preview before applying**, use, or reset to the built-in reaction at any time. Validation in the browser **and** on the device (GIF header, max. 240 × 240 px, 1.5 MB per GIF, 3 MB total) |
| **Live camera alternating** | In the printing view, the image in the progress ring alternates every 5 seconds between the print job preview image and a current camera image from the printer (JPEG still via the TLS service on port 6000, `mem:/26`, like the "Printer Preview" in Bambu Studio). If the printer is not running or the camera is unreachable, the preview image remains visible. The web live preview also shows the alternation |
| **Error messages on the display** | Printer errors (HMS and `print_error` codes) are shown with German plain text from the P2S HMS database (model 22E, `scripts/gen_hms.py`) – multi-line in the error view. FaceBuddy system errors (camera unreachable, preview unavailable) cycle in the printing view every 5 seconds with the job name (below it "Plate N") as a yellow notice line until they are resolved |
| **Live preview** | The web interface mirrors the real display in real time. Every state can be tested on the device with a click ("Test on display") |
| **Demo mode** | Without hardware: the web app simulates an X1 Carbon including states, progress, temperatures and remaining time – ideal for trying out designs and reactions |
| **Bambu Lab MQTT** | Local connection via TLS (port 8883, user `bblp`, access code), automatic reconnect, large push frames (64 KB buffer, X1C with 4 AMS / H2D), HMS errors, AMS filaments, pause / resume / cancel directly from the web interface |
| **Guided setup** | SSDP network scan for printers, Wi-Fi scan, hotspot fallback with captive portal, mDNS (`http://bambutagger-facebuddy.local`), changeable hostname |
| **Maintenance** | OTA update directly in the browser, system log, reboot, factory settings (web or BOOT button 5 s) |
| **German & responsive** | Fully German-language web interface, works on smartphone, tablet and desktop |

---

## Hardware

The firmware is designed for the **BIGTREETECH Panda Knomi** (ESP32-WROVER):

| Component | Details |
| --- | --- |
| MCU | ESP32-WROVER, 240 MHz, 16 MB flash, 8 MB PSRAM |
| Display | GC9A01, 1.28 inch, 240 × 240 px, round, SPI |
| Controls | BOOT button (GPIO0): short press wakes the display, hold 5 s = factory settings |
| Connection | SPI: MOSI/SDA GPIO23, SCLK GPIO18, CS GPIO5, DC GPIO19, RST GPIO4, backlight GPIO2 |
| Network | 2.4 GHz Wi-Fi (STA + own hotspot as fallback) |

> [!NOTE]
> The firmware uses the **identical partition table** as the stock firmware (`nvs`, `otadata`, `app0` @ 0x10000, `app1` @ 0x490000, `spiffs` @ 0x910000, `coredump`). As a result, it can also be installed via the stock firmware's OTA page. The asset partition is formatted as LittleFS on first start – existing stock GIFs are replaced in the process.


> [!TIP]
> **Tested on real hardware:** Panda Knomi (ESP32-D0WD-V3, 8 MB PSRAM) on a Bambu Lab P2S – Wi-Fi, captive-portal hotspot, mDNS (`bambutagger-facebuddy.local`), MQTT/TLS, live status including AMS data, web interface, preview switching and GIF upload/reset on the device were verified.

> [!NOTE]
> **ESP Mini TV / SmallTV (ESP8266):** For the small 240×240 display with ESP-12F (4 MB flash, no buttons), there is the slim, standalone FaceBuddy port **[minitv/](minitv/README.md)** – with the same FaceBuddy look in a square layout, direct MQTT/TLS connection to the printer and web configuration including live preview.

---

## Installation

### Option A: OTA via the stock firmware (recommended for switchers)

1. Download the release file `firmware.bin` (app image).
2. Open the web interface of your Panda Knomi (stock firmware), e.g. `http://pandaknomi.local`.
3. Go to **Settings → Firmware Update**, select `firmware.bin` and start the update.
4. After the reboot, BambuTagger-FaceBuddy is running. Previous settings are not carried over – set up Wi-Fi and printer once again.

### Option B: USB-C / serial (initial installation or from stock restore)

Prerequisite: PlatformIO (`pip install platformio`) or `esptool.py`.

```bash
# 1. Clone the repository and build the firmware
git clone <repo-url> BambuTagger-FaceBuddy
cd BambuTagger-FaceBuddy
pio run -e panda_knomi

# 2. Connect the FaceBuddy in download mode: hold the BOOT button, connect USB-C
pio run -e panda_knomi -t upload --upload-port COM5   # adjust port (Linux: /dev/ttyUSB0)
```

Alternatively with `esptool` (files from `.pio/build/panda_knomi/`). Important: the Panda Knomi has **no auto-reset** – hold down the **BOOT button** while connecting the USB-C cable, then release it. The device then remains in download mode:

```bash
# Update firmware only (settings & GIFs are preserved):
python -m esptool --chip esp32 --port COM5 --baud 460800 \
  --before no-reset --after hard-reset write-flash \
  --flash-mode dio --flash-freq 80m --flash-size 16MB \
  0x10000 .pio/build/panda_knomi/firmware.bin

# Complete fresh installation (erases everything, device starts in hotspot mode):
python -m esptool --chip esp32 --port COM5 --baud 460800 \
  --before no-reset --after hard-reset write-flash \
  --flash-mode dio --flash-freq 80m --flash-size 16MB --erase-all \
  0x1000  .pio/build/panda_knomi/bootloader.bin \
  0x8000  .pio/build/panda_knomi/partitions.bin \
  0x10000 .pio/build/panda_knomi/firmware.bin
```

After flashing, briefly unplug the USB-C cable and plug it back in without holding BOOT so the new firmware starts. On Windows, the CH340 driver may be required for the USB-to-serial adapter. You can conveniently update an already running BambuTagger-FaceBuddy firmware via **OTA** in the web interface (page *Firmware*).

### Option C: Factory image `BambuTagger-FaceBuddy.bin` from a release

Every new GitHub release includes the finished factory image file **`BambuTagger-FaceBuddy.bin`** (bootloader + partition table + firmware in one file, flashed from address `0x0`), the app image **`firmware.bin`** for GitHub one-click OTA in the web interface, and **`BambuTagger-MiniTV.bin`** for ESP8266 MiniTV OTA. It is built automatically by the GitHub Action *Release Firmware* and attached to the release.

1. Download `BambuTagger-FaceBuddy.bin` from the [releases](https://github.com/VID-PRO/BambuTagger-FaceBuddy/releases).
2. Put the FaceBuddy into download mode: hold the BOOT button, connect the USB-C cable, release BOOT.
3. Flash the factory image:

   ```bash
   python -m esptool --chip esp32 --port COM5 --baud 460800 \
     --before no-reset --after hard-reset write-flash \
     --flash-mode dio --flash-freq 80m --flash-size 16MB \
     0x0 BambuTagger-FaceBuddy.bin
   ```

4. Briefly unplug the USB-C cable and plug it back in without holding BOOT.

The factory image contains no Wi-Fi or printer data – after flashing, the FaceBuddy starts in hotspot mode (see *Initial setup*).

---

## Initial setup

1. After the first start (or after a factory reset), the FaceBuddy opens its hotspot:
   - **Wi-Fi:** `BambuTagger-FaceBuddy_xxxxxx` (the 6 characters are the MAC address)
   - **Password:** `987654321`
   - **Address:** `http://192.168.254.1`
   The display shows the same name, a Wi-Fi QR code to join and the address directly.
2. Connect your smartphone or PC to the hotspot. The login page (captive portal) usually opens automatically – otherwise open `http://192.168.254.1` in a browser.
3. **Network:** select Wi-Fi (2.4 GHz), enter the password, save. Then reconnect to your home network.
4. **Printer:** On the *Printer* page, run "Scan network" or enter the IP address, serial number and access code (8 digits, from the printer's LAN-only mode) and save.
5. Done! The FaceBuddy is now reachable at `http://bambutagger-facebuddy.local` (or its IP address) and shows the print status.

If the home Wi-Fi fails or the credentials are wrong, the FaceBuddy automatically reopens its hotspot – so you can correct the Wi-Fi data at any time.

---

## Web configuration

| Page | Functions |
| --- | --- |
| **Overview** | Live status (progress, remaining time, layer, nozzle, bed, chamber, speed, signal, HMS messages), AMS filaments, pause / resume / cancel, quick design switch, brightness; in demo mode a live simulation |
| **Reactions** | Display mode (alternate reaction & status / reaction only / status display only), interval, memory usage, gallery of all 16 reaction slots and the reaction studio for uploading and previewing custom GIFs |
| **Design** | 6 color themes, custom accent color, brightness, rotation 0°/180°, clock/24h, temperatures, job name, time zone, sleep mode |
| **Printer** | Connection status, SSDP network scan, manual entry of IP, serial number, access code, display name and optional **preview IP** (direct printer IP for the background preview image, e.g. when the FaceBuddy communicates with the printer via a gateway such as Panda Bifrost), help on finding the code |
| **Network** | Wi-Fi scan and switching, hostname, hotspot settings (always active, SSID, password, IP), current IP/mDNS info |
| **Firmware** | Version, memory usage, OTA upload with progress, system log, reboot, factory settings |

### Live preview

The preview card on the right (on narrow screens via the **Preview** button at the bottom right) always shows what the display is currently showing:

- **Live** (default): Mirrors the real state of the device.
- **State chips** (Printing, Paused, Preparing, Heating nozzle, Heating bed, Idle, Finished, Error, Connecting, Setup, Update): Temporarily put the **real display** into the selected state – ideal for testing designs and GIF reactions. Another click or "End preview" restores live operation.
- **Custom GIFs** are also played in the preview as soon as they are active on the device.

### Demo mode

Without a connected FaceBuddy (e.g. during local development or on a hosted build), the web app starts automatically in **demo mode**: a simulated X1 Carbon provides all states, and the *Overview* page contains controls for state, preparation step, progress, temperatures and remaining time. Custom GIFs are stored in the browser (IndexedDB) in demo mode and played in the preview.

Via **Connect device** (sidebar or demo banner), the demo interface can also connect to a real FaceBuddy on the same network, e.g. `http://bambutagger-facebuddy.local`.

---

## Reactions & custom GIFs

### Reaction slots

Which slot appears is derived by the firmware from `gcode_state` and `stg_cur`. Newer printers (e.g. P2S) leave `gcode_state` at `RUNNING` throughout preparation; therefore the status stages are evaluated for both `PREPARE` and `RUNNING`. `PAUSE`, `FINISH` and `FAILED` take precedence. As long as the nozzle or bed is more than 5 °C below its target value, the heating reactions take precedence over other preparation stages (e.g. calibration).

| Reaction slot | Trigger |
| --- | --- |
| Idle | `gcode_state = IDLE` (without HMS messages) |
| Preparing | `gcode_state = PREPARE` (or `RUNNING` before the first layer), no special step detected |
| Heating nozzle | `stg_cur` 7, 15 (or nozzle target > actual + 3 °C) |
| Heating bed | `stg_cur` 2, 49, 54 (or bed target > actual + 3 °C) |
| Homing | `stg_cur` 13, 59 |
| Bed leveling | `stg_cur` 1, 40, 47, 48 |
| Cleaning nozzle | `stg_cur` 14 |
| Calibration | `stg_cur` 3, 8, 12, 18, 19, 25, 36–39, 43, 46, 56–58, 60, 61 |
| Filament change | `stg_cur` 4 |
| Filament unload | `stg_cur` 22 |
| Filament load | `stg_cur` 24 |
| Cooling chamber | `stg_cur` 29, 50 |
| Printing | `gcode_state = RUNNING`, no special `stg_cur` step active (e.g. `0`/`255`) |
| Paused | `gcode_state = PAUSE` |
| Finished | `gcode_state = FINISH` (remains visible for 30 minutes) |
| Failed | `gcode_state = FAILED`, HMS/print errors in pause state (e.g. build plate not detected), error pause status (`stg_cur` 6, 17, 20, 21, 23, 26–28, 32–35) or HMS messages in idle state |

Every reaction slot has its own vector animation matching the printer action, which the web preview also mirrors: Heating nozzle (thermometer with rising heat waves), Heating bed (heated plate with heat waves), Homing (axis cross with moving position dots), Leveling (wandering probe points on the ring and 3×3 mesh), Cleaning nozzle (wiper moving back and forth), Calibration (dial gauge), Filament change (rotating swap arrows), Filament load/unload (directed filament strokes with arrow), Cooling chamber (rotating fan), Printing (orbiting dots on the progress ring), Paused (breathing warning ring), Finished (glow with sparks) and Failed (pulsing heartbeat ring).

### Display modes

- **Alternate reaction & status** (default): If a state has its own GIF, the display alternates every *N* seconds (4–30 s, default 10 s) between the GIF and the built-in vector status view. Without a custom GIF, the vector view remains.
- **Reaction only**: Custom GIFs run full-screen as long as the state is active.
- **Status display only**: Custom GIFs remain stored but are not played.

### GIF requirements

- Format: GIF87a/GIF89a, max. **240 × 240 px**
- Max. **1.5 MB** per GIF, at most **3 MB** total for all reactions
- Values are checked both in the browser (immediate feedback) and on the device (GIF header during upload)
- Transparent GIFs are shown on a black background – as with the stock firmware; the last frame should match the first
- GIFs are stored in the LittleFS of the asset partition and survive OTA updates; a factory reset removes them

---

## API (excerpt)

All endpoints are under `/api/` and send CORS headers (`Access-Control-Allow-Origin: *`) so the hosted demo can connect.

| Method & path | Description |
| --- | --- |
| `GET /api/meta` | Device info (version, chip, MAC, memory) |
| `GET /api/status` | Complete status including display model (`screen`), reactions, OTA status |
| `GET /api/config` | Configuration (passwords are output only as `…Set` flags) |
| `PUT /api/config/display` | Design, brightness, clock, sleep mode, reaction mode … |
| `PUT /api/config/printer` | Printer host, serial number, display name, optional access code |
| `PUT /api/config/wifi` | Wi-Fi (SSID, optional password, optional hostname) |
| `PUT /api/config/ap` | Hotspot settings (restart required) |
| `POST /api/wifi/scan` | Wi-Fi scan |
| `POST /api/printer/scan` | Bambu SSDP scan on the LAN |
| `POST /api/printer/command` | `pause`, `resume`, `stop` |
| `POST /api/preview` | `{ "state": "printing" \| … \| null }` – preview state on the display |
| `GET /api/thumbnail.png` | Last loaded print job preview image (PNG, for the web preview) |
| `GET /api/camera.jpg` | Most recent camera image from the printer (JPEG, for the web preview) |
| `GET /api/reactions/<slot>.gif` | Stored GIF of a reaction slot |
| `POST /api/reactions/<slot>` | GIF upload (multipart, field `file`) |
| `DELETE /api/reactions/<slot>` | Reset custom reaction |
| `POST /api/ota` | Firmware upload (multipart, field `firmware`) |
| `GET /api/ota/check` | Check latest GitHub release (`firmware.bin`, comparison with `FACEBUDDY_VERSION`) |
| `POST /api/ota/github` | Download and install firmware from the GitHub release, then reboot |
| `POST /api/system/reboot` / `POST /api/system/reset` | Reboot / factory settings (`{ "confirm": "RESET" }`) |
| `GET /api/logs` | System log (ring buffer, 160 lines) |

---

## Building it yourself

Prerequisites: **Node.js 20+**, **Python 3.10+** (with Pillow for the logo script), **PlatformIO Core** (Python package `platformio`).

```bash
# 1. Shared UI specification -> firmware header + TypeScript
python scripts/gen_ui_spec.py

# 2. Build the web interface
cd web
npm install
npm run build          # creates web/dist
cd ..

# 3. Embed web assets (gzip) into the firmware
python scripts/embed_web.py

# 4. Build the firmware
pio run -e panda_knomi
```

Optional (generated files are already in the repository):

```bash
node scripts/gen_fonts.mjs      # Poppins fonts (LVGL C files) from assets/fonts/Poppins-SemiBold.ttf
python scripts/gen_logo.py      # Logo/bambutagger.png -> LVGL image + web assets
```

### Developing the web app

```bash
cd web
npm run dev        # Vite dev server at http://127.0.0.1:5173 (demo mode)
npm run preview    # built app locally at http://127.0.0.1:4173
npm test           # unit tests (Vitest)
npm run shots      # screenshots for the docs (Chrome/Edge required, preview server must be running)
npm run test:e2e -- <folder-with-test-files>   # optional end-to-end smoke test in demo mode
```

---

## Releases & GitHub Actions

| Workflow | Trigger | Result |
| --- | --- | --- |
| `.github/workflows/build.yml` | Push / pull request | Tests and build of the web app as well as the firmware (artifacts: `firmware.bin`, `bootloader.bin`, `partitions.bin`) |
| `.github/workflows/release.yml` | New release (*published*) or manual | Builds the factory image **`BambuTagger-FaceBuddy.bin`** (flashable from `0x0`, approx. 1.8 MB) and attaches it to the release; when started manually, it is available as a workflow artifact |

**Publishing a new release:** GitHub → *Releases* → *Draft a new release* → set tag (e.g. `v1.0.1`) → *Publish release*. The *Release Firmware* action starts automatically, builds the firmware from the tag including the web app, and uploads `BambuTagger-FaceBuddy.bin` as a release asset (`gh release upload ... --clobber`, so it can be safely replaced on a re-run).

## Project structure

```text
BambuTagger-FaceBuddy/
├─ Logo/                     Branding (bambutagger.png, favicon, …)
├─ assets/fonts/             Poppins-SemiBold.ttf + OFL license
├─ boards/panda_knomi.json   PlatformIO board (ESP32-WROVER, 16 MB)
├─ partitions.csv            Partition table (identical to stock firmware)
├─ platformio.ini            Build configuration
├─ shared/ui-spec.json       Single source of truth: designs, reactions, limits
├─ .github/workflows/
│  ├─ build.yml              CI: web tests + firmware build (push/PR)
│  └─ release.yml            Release: build & attach factory image BambuTagger-FaceBuddy.bin
├─ scripts/
│  ├─ gen_ui_spec.py         ui-spec.json -> include/ui_spec.h + web/src/generated/uiSpec.ts
│  ├─ gen_fonts.mjs          Poppins -> LVGL fonts (src/fonts/*.c)
│  ├─ gen_logo.py            Logo -> LVGL image + web assets
│  └─ embed_web.py           web/dist -> src/web_assets.cpp (gzip)
├─ src/
│  ├─ main.cpp               Setup, core 1 loop (LVGL)
│  ├─ config.*               App configuration (NVS/Preferences)
│  ├─ state.*                Shared state (mutex-protected)
│  ├─ logbuf.*               Ring buffer for the system log
│  ├─ core/screen_model.*    Display model: reactions, texts, QR, preview data
│  ├─ display/               LovyanGFX + LVGL: display, UI views, GIF playback, logo
│  ├─ printer/               Bambu MQTT client (TLS) + SSDP discovery
│  ├─ net/                   Network task (AP/STA, mDNS, SNTP) + web server/API
│  ├─ storage/               LittleFS + reaction metadata
│  ├─ fonts/                 Generated Poppins fonts
│  └─ web_assets.*           Generated web assets
└─ web/                      React + TypeScript + Vite web interface
   ├─ src/lib/               Types, backend (HTTP + demo), screen model, themes
   ├─ src/components/        RoundDisplay (Canvas), preview bar, UI building blocks
   ├─ src/pages/             Overview, Reactions, Design, Printer, Network, Firmware
   └─ scripts/shots.mjs      Screenshot automation
```

### Architecture in brief

- **Core 1 (Arduino `loop`)**: LVGL rendering, animations, button evaluation, sleep mode. The UI builds a `ScreenModel` from the shared state about 10 times per second and publishes it for the web API.
- **Core 0, network task**: Wi-Fi state machine (AP/STA, fallback hotspot), SNTP, mDNS and the Bambu MQTT client (TLS, PubSubClient with 64 KB buffer).
- **Core 0, web task**: Synchronous `WebServer` with REST API, captive portal DNS, asset delivery (gzip) as well as streaming uploads for GIFs and OTA.
- **Preview**: The web app renders the same `ScreenModel` as the firmware – on a canvas (Poppins, identical colors/geometry) and optionally with the stored GIF. This makes the preview match the display without image streaming.
- **Shared specification**: Designs, reaction names and GIF limits are generated from `shared/ui-spec.json` into both C++ and TypeScript.

---

## Troubleshooting

| Problem | Solution |
| --- | --- |
| Display stays dark | Check brightness in the web interface; reflash firmware (option B); check 5 V/24 V supply and connector |
| No hotspot visible | Wait briefly (AP starts after approx. 2 s); hold BOOT button for 5 s for factory reset; check USB power supply |
| Forgot hotspot password | Factory reset (BOOT 5 s) restores `BambuTagger-FaceBuddy_xxxxxx` / `987654321` |
| Web interface unreachable | Try `http://bambutagger-facebuddy.local` or IP; use hotspot fallback; allow device communication on guest networks |
| Printer does not connect | LAN-only mode active on the printer? Check IP and access code; printer and FaceBuddy on the same 2.4 GHz network? |
| "Access denied" | Wrong access code – check the code on the printer under Settings → LAN-only mode/Wi-Fi/General |
| GIF rejected | Max. 240 × 240 px, 1.5 MB per file, 3 MB total; shrink the file with a GIF optimizer |
| Old GIFs missing after stock OTA | The asset partition is reformatted for LittleFS; re-upload GIFs via the *Reactions* page |
| Page appears outdated | Clear browser cache (Ctrl+F5) or restart the device |

The **system log** on the *Firmware* page shows the latest events (Wi-Fi, MQTT, uploads, errors) and helps with diagnosis. The same log lines are output via the serial connection (115200 baud).

---

## License & credits

- Firmware and web interface: **GNU Affero General Public License v3.0 (AGPL-3.0)** – see [`LICENSE`](LICENSE).
- **Poppins** font: SIL Open Font License 1.1 ([`assets/fonts/OFL.txt`](assets/fonts/OFL.txt)).
- Libraries: LovyanGFX (FreeBSD), LVGL (MIT), ArduinoJson (MIT), PubSubClient (MIT), QRCode (MIT), React, Vite, Lucide Icons (ISC), Poppins via Fontsource.
- Inspiration for the visual language: [PrintDeck](https://www.printdeck.xyz/de/knomi/) – independent project, no connection to BambuTagger.
- Thanks to the Bambu Lab and FaceBuddy communities for protocol documentation and hardware info.


---

<p align="center">
  <sub>Built with ♥ for the 3D printing community · <a href="https://www.bambutagger.de">bambutagger.de</a> · <a href="https://ko-fi.com/bambutagger">Support via Ko-fi</a></sub>
</p>
