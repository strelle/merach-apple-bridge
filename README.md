# Merach → Apple BLE Bridge

ESP32-Firmware, die ein **Merach MRK-Serie Indoor Bike** (ThinkFIT/YULU-OEM)
in einen sauberen BLE-Fitness-Sensor übersetzt, den Apple Watch, Apple Fitness,
Zwift und alle anderen Standard-konformen Apps erkennen.

**Warum:** Merach-Bikes sprechen zwar FTMS, senden die Daten aber erst nach
einem proprietären Magic-Init-Paket. Apple Fitness schickt dieses Paket nicht —
deshalb sieht die Watch das Bike nie. Dieses Projekt füllt die Lücke.

---

## Features (v0.1)

**BLE-Bridge**
- Verbindet sich als Central mit dem Merach, sendet das YULU-Magic-Init
  (`AA 01 00 01 55`), hält per Keep-alive die Verbindung
- Liest FTMS Indoor Bike Data (Service `0x1826`, Char `0x2AD2`) und dekodiert
  Cadence, Power, Speed, Distance, Resistance
- Stellt dieselben Werte als Standard-Profile **CSC** (`0x1816`) + **CPS**
  (`0x1818`) als eigenes BLE-Peripheral bereit → Apple Watch koppelt direkt

**Optionaler Heart-Rate-Link**
- Zusätzlicher BLE-Central-Kanal für Standard-HR-Sensoren (`0x180D`)
- Funktioniert generisch: Polar H10, Wahoo Tickr, Apple Watch (Workout „HF
  übertragen") etc.

**Live-Dashboard im Browser** (offline, ohne Cloud)
- ESP32 spannt Hotspot `MRKBridge` auf + mDNS `MRKBridge.local`
- Captive-Portal-Trigger für iOS/Android — Dashboard öffnet automatisch
- **Hybrid-Mode**: parallel Station im Heim-WLAN, damit das Handy sein
  Internet behält
- Dark-Futurism-Design, Server-Sent-Events, Chart.js-freier Canvas-Sparkline

**Industrie-Standard-Metriken**
- Power-Zonen nach Andrew Coggan (Z1 Erholung bis Z7 Sprint, FTP-basiert)
- HR-Zonen nach klassischem 5-Zonen-Modell (HRmax = 220 − Alter)
- MET nach ACSM-Formel + WHO-Intensitätsklassifikation
- Kalorienschätzung via mechanische Arbeit / 22 % Wirkungsgrad

**Desktop-Begleit-App** (`desk/`, Python + Dash)
- Liest JSON-Telemetrie über USB-Serial parallel zum BLE-Betrieb
- Session-Logs als CSV, WHO-Wochen-Progress, größere Charts

---

## Architektur

```
┌─────────────┐  YULU-proprietär       ┌───────────────────┐
│ Merach      │◄──────────────────────►│                   │   CSC + CPS    ┌─────────────┐
│ MRK-S26 etc │    BLE (Central)       │                   │◄─────────────►│ Apple Watch │
└─────────────┘                        │                   │                └─────────────┘
                                       │       ESP32       │   HR (0x180D)
┌─────────────┐  Heart Rate Service    │  (NimBLE + WiFi)  │◄──────────────┐
│ Pulsgurt /  │◄──────────────────────►│                   │                │
│ Apple Watch │    BLE (Central)       │                   │       ┌────────┴────────┐
└─────────────┘                        │                   │       │ Polar / Wahoo / │
                                       │                   │       │ Apple HF-Bcast  │
                                       │                   │       └─────────────────┘
                                       │                   │
                                       │                   │   HTTP + SSE   ┌─────────────┐
                                       │                   │◄──────────────►│ Handy /     │
                                       │                   │   WiFi (AP+STA)│ Tablet      │
                                       │                   │                └─────────────┘
                                       │                   │
                                       │                   │   JSON-Lines   ┌─────────────┐
                                       │                   │◄──────────────►│ Desktop-App │
                                       └───────────────────┘   USB-Serial   └─────────────┘
```

---

## Hardware

Entwickelt und getestet auf einem **ESP32-D0WD-V3** auf generischem
WROOM-32-Dev-Board mit CP2102 USB-UART. Sollte auf jedem ESP32 mit
Bluetooth Classic + BLE laufen.

Getestet mit:
- **Merach MRK-S26S** (FW 4.0.3)

Protokoll ist ThinkFIT/YULU-OEM-basiert — dürfte daher auch mit anderen
Merach-Modellen (S09, …) und artverwandten Bikes funktionieren. Pull Requests
willkommen, wenn jemand ein weiteres Modell identifiziert.

---

## Build & Flash

Voraussetzung: [PlatformIO](https://platformio.org/install/cli) (`pipx install platformio`).

```bash
# Bridge bauen und flashen
pio run -e ble-bridge -t upload

# Serial-Monitor (optional)
pio device monitor -b 115200
```

Port wird in `platformio.ini` als `/dev/cu.usbserial-0001` angenommen —
anpassen falls nötig.

---

## Dashboard nutzen

### Option A — ESP32-Webdashboard (kein Mac nötig)

1. Am Handy mit WLAN **MRKBridge** verbinden (offener Hotspot, kein Passwort)
2. Captive-Portal triggert automatisch → Dashboard öffnet sich
3. Alternativ: Browser auf `http://MRKBridge.local` oder `http://192.168.4.1`
4. Unten im Panel "Netzwerk" optional SSID+Passwort des Heim-WLANs eintragen
   → ESP32 hängt sich zusätzlich ins Heim-WLAN (Hybrid-Mode), Handy behält
   Internet

### Option B — Desktop-App (detailliertere Analyse)

```bash
cd desk
./start.sh          # legt venv an, installiert Deps, öffnet Browser
```

Läuft auf `http://localhost:8050`, schreibt Session-Logs als CSV nach
`desk/sessions/`.

---

## Environments in der Firmware

| Env         | Zweck |
|-------------|-------|
| `ble-bridge` | **v0.1 Hauptversion** — komplette Bridge inkl. Webserver |
| `ble-scanner` | Diagnostik-Firmware für BLE-Exploration (v0-Vorarbeit) |
| `ble-sniffer` | Platzhalter für erweiterte Capture-Firmware |

---

## Technischer Hintergrund

Die Reverse-Engineering-Arbeit des Merach-Protokolls stützt sich auf die
vorhandene Python/C++-Implementierung in
[qdomyos-zwift](https://github.com/cagnulein/qdomyos-zwift)
(`src/devices/fitplusbike/fitplusbike.cpp`). Die Magic-Init-Sequenz, die
Keep-alive-Pakete und das FTMS-Parser-Skelett sind dort bereits dokumentiert.
Dieses Projekt portiert das auf **nackten ESP32 ohne Qt-Abhängigkeit** und
erweitert es um Apple-spezifisches CSC+CPS-Peripheral-Bridging.

Details im Ordner `docs/`:
- `hardware-erkennung.md` — wie der Chip identifiziert wurde (esptool)
- `ble-grundlagen.md` — FTMS/CSC/CPS UUIDs + Payload-Formate
- `ergometer-protokoll.md` — Merach-Frame-Strukturen
- `recherche-ergebnisse.md` — Literatur und Quellen

---

## Status

**v0.1** — funktional vollständig, produktiv genutzt. Freie Einladung zum
Erweitern.

**Bekannte Einschränkungen**
- Widerstandssteuerung (ERG-Mode) noch nicht implementiert — nur Lese-Zugriff
- FTMS-Service am ESP32-Peripheral noch nicht exponiert (nur CSC+CPS), weil
  Apple FTMS nicht zuverlässig liest
- mDNS-Auflösung klappt primär auf iOS/macOS, bei Android je nach Version/
  Launcher unsicher — die IP bleibt aber stabil

---

## Lizenz

[MIT](LICENSE) — nutzen, forken, modifizieren frei. Keine Gewährleistung.

Kein Merach/ThinkFIT/YULU-Logo, kein Apple-SDK, kein MFi. Reines
Reverse-Engineering zu privaten Zwecken.
