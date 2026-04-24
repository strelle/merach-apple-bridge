# Ergometer-Protokoll — Reverse Engineering Log

> Dieses Dokument wird waehrend Phase 1–3 gefuellt.
> Es ist der Single Point of Truth fuer das Datenformat, das die Bridge
> spaeter in FTMS/CSC/CPS uebersetzt.

## Hardware

- **Marke / Modell**: Merach MRK-S26 (Unit-ID: `MRK-S26S-67CF`)
- **Firmware-Version**: 4.0.3
- **Begleit-App (iOS/Android)**: MERACH App (auch Kinomap, Zwift laut Hersteller)
- **BLE-MAC**: _TBD (aus Phase 1 Scan — vermutlich endet auf `67:CF`)_
- **BLE-Name (Advertisement)**: _TBD (vermutlich "MRK-S26S-67CF" oder "MERACH …")_

## Vorwissen aus Recherche (2026-04-23)

- **Merach-Modellreihen S09, S26 und ihre Verwandten senden laut Community
  FTMS-Daten** (Cadence + Power werden in Zwift erfolgreich gesehen).
  Das heisst: Service `0x1826` ist wahrscheinlich vorhanden — wir muessen
  "nur" noch herausfinden warum Apple Fitness sie nicht als Sensor akzeptiert.
- **Mutmassliche Ursachen:**
  1. Service-UUIDs fehlen im **Advertisement** (Apple Watch filtert strenger als Zwift).
  2. FTMS-Flags/Payload-Format geringfuegig nicht-konform.
  3. Appearance-Field (`0x0485` = Indoor Bike) fehlt.
- Siehe auch: `recherche-ergebnisse.md`.

## Services (Phase 1)

| UUID | Standard / proprietaer? | Zweck (Vermutung) |
|---|---|---|
| _TBD_ | | |

## Characteristics (Phase 1)

| Service | Char-UUID | Props (R/W/N/I) | Zweck (Vermutung) |
|---|---|---|---|
| | | | |

## Notification-Payloads (Phase 2)

Roh-Hex-Dumps pro Characteristic, waehrend Ergometer aktiv ist.
Notation: `HH:MM:SS.mmm  <UUID>  <hex>  # annotation`

```
(noch leer — wird ueber ble-sniffer bzw. nRF-Connect-Log gefuellt)
```

## Decode-Tabelle (Phase 3)

Welches Byte/Bit = welche physikalische Groesse? Formel, Skalierung, Endianness.

| Offset | Typ | Feld | Einheit | Formel / Skalierung |
|---|---|---|---|---|
| | | | | |

## Offene Fragen

- Sendet das Geraet Distanz kumulativ oder pro Intervall?
- Wie werden Umdrehungen (Wheel vs. Crank) getrennt oder gemeinsam gemeldet?
- Bei welcher Trittfrequenz wird welcher Wert? (Kalibrier-Tabelle mit Notizen)
