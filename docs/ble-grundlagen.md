# BLE-Grundlagen für das Bridge-Projekt

## Relevante Standard-Services

Apple Fitness erkennt Indoor-Bikes, wenn das BLE-Peripheral diese Services
anbietet. Je mehr, desto bessere Metriken in der Watch.

| Service | UUID (16-Bit) | Inhalt | Pflicht für Apple? |
|---|---|---|---|
| **FTMS** (Fitness Machine) | `0x1826` | Bike-Daten bundle: Speed, Cadence, Power, Resistance, Time | ✅ primär |
| **CSC** (Cycling Speed & Cadence) | `0x1816` | Wheel revs + Crank revs mit Timestamps | ⚠️ Fallback |
| **CPS** (Cycling Power Service) | `0x1818` | Instantaneous Power in Watt | ✅ für Watt-Metrik |
| **HRS** (Heart Rate) | `0x180D` | HR in bpm | optional (Watch hat eigene) |
| **DIS** (Device Information) | `0x180A` | Manufacturer, Model, FW-Version | nice-to-have |
| **Battery** | `0x180F` | % | nice-to-have |

## FTMS — Indoor Bike Data (`0x2AD2`)

Notification-basiert. Erstes Feld ist ein **Flags-Bitfeld (uint16, LE)**, das
festlegt welche Felder danach kommen. Beispiel-Layout:

```
uint16 flags        (bit 0=1 → InstantaneousSpeed weggelassen, inverted logic!)
uint16 speed        (km/h * 100)           falls flags.bit0 == 0
uint16 avg_speed    (km/h * 100)           falls flags.bit1
uint16 cadence      (rpm * 2, also 0.5rpm) falls flags.bit2
uint16 avg_cadence  (rpm * 2)              falls flags.bit3
uint24 total_dist   (m)                    falls flags.bit4
uint16 resistance   (unitless)             falls flags.bit5
int16  inst_power   (W)                    falls flags.bit6
…
```

Vollständige Feld-Tabelle: **GATT Specification Supplement (GSS)**,
Bluetooth SIG, Abschnitt "Indoor Bike Data".

## CSC — Measurement (`0x2A5B`)

Einfacher, reicht für Speed+Cadence ohne Power:

```
uint8  flags           (bit0=WheelRevPresent, bit1=CrankRevPresent)
uint32 cumWheelRevs    (falls bit0)
uint16 lastWheelEvent  (1/1024 s, rollt über)  (falls bit0)
uint16 cumCrankRevs    (falls bit1)
uint16 lastCrankEvent  (1/1024 s, rollt über)  (falls bit1)
```

Apple Fitness rechnet Speed = (ΔRevs × Wheel-Circumference) / ΔTime.
Wheel-Circumference muss in Apple-Einstellungen gesetzt werden oder über
FTMS-Metadaten.

## CPS — Measurement (`0x2A63`)

```
uint16 flags
int16  inst_power   (W)
…                    (restliche Felder optional, meist irrelevant)
```

## Apple-spezifische Eigenheiten

- Apple Fitness bindet **neue** Sensoren nur in bestimmten Workout-Typen ein.
  Für "Outdoor Cycle" wird oft Cadence/Power erkannt, für "Indoor Cycle"
  bevorzugt FTMS.
- **Pairing**: Apple erwartet meistens *Just Works* (no-bond) oder LE Secure.
  Der ESP32 kann das — default NimBLE-Setup reicht.
- **Advertisement**: Service-UUIDs müssen im Adv-Paket stehen, sonst findet
  die Watch das Gerät nicht.
- **Appearance-Field**: `0x0485` (Cycling: Indoor Bike) hilft, ist aber nicht
  strikt nötig.

## Tools zum Scannen / Sniffen

| Tool | Plattform | Zweck |
|---|---|---|
| nRF Connect | iOS/Android | GATT-Browser, schreibt Characteristic-Logs als JSON |
| LightBlue | iOS/macOS | Alternative zu nRF Connect |
| PacketLogger | macOS (Xcode Add.) | HCI-Logs von Mac + via "Bluetooth Debug Profile" auch vom iPhone |
| btmon / hcidump | Linux | Live-Trace |
| **ESP32-Scanner** | hier in `src/ble-scanner/` | eigene Scans, automatisierbar |
