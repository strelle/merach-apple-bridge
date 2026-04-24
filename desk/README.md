# Desk — Telemetrie-Dashboard

Lokales Web-Dashboard (nur auf diesem Rechner erreichbar), das die
ESP32-Bridge als Telemetrie-Quelle anzapft und Live-Werte,
Power-Zonen, Fortschritte und Norm-Metriken darstellt.

## Voraussetzung

- ESP32 eingesteckt und mit der aktuellen Bridge-Firmware geflasht
  (gibt JSON-Lines auf 115200 baud aus)
- Python 3.10+ auf dem Mac (kommt per Homebrew oder Xcode-Tools)

## Start

```bash
./start.sh
```

Das Script legt beim ersten Mal eine venv an, installiert die drei
Dependencies und oeffnet den Browser auf
[http://localhost:8050](http://localhost:8050).

Die Bridge auf dem ESP32 laeuft parallel weiter — Apple Watch sieht
weiterhin die `MRK Bridge` und bekommt Cadence + Power wie gehabt.

## Was das Dashboard zeigt

| Bereich | Daten | Norm/Quelle |
|---|---|---|
| Live-Kacheln | Leistung, Trittfrequenz, Geschwindigkeit, Widerstand | ESP32 / FTMS |
| Zonen-Streifen | Aktuelle Power-Zone 1-7 relativ zur FTP | Coggan, *Training and Racing with a Power Meter* |
| Verlauf | Wattleistung der letzten 10 Min mit FTP-Linie | — |
| Kumulative Werte | Dauer, Distanz, mechanische Arbeit (kJ), Kalorien | ACSM Metabolic Equations |
| MET | Metabolic Equivalent, plus WHO-Intensitaetsklasse | ACSM 10. Aufl., WHO 2020 |
| WHO-Fortschritt | Anteil am 150-Min-Moderat-Wochenziel in dieser Session | WHO 2020 |

FTP und Koerpergewicht laesst du oben rechts einstellen — sie gehen in
die Zonen- und MET-Berechnung ein. Defaults sind 150 W / 75 kg.

## Sessions

Jede Session wird live als CSV nach `sessions/` geschrieben:

```
sessions/session_2026-04-23_21-45-12.csv
```

## Architektur

```
ESP32 ──USB──┐
              │  JSON-Lines @ 2 Hz
              ▼
         serial_reader.py  (Thread, Ringbuffer 1 h)
              │
              ▼
           app.py   (Dash, updates 2× pro Sekunde)
              │
              ▼
         Browser auf http://localhost:8050
```

Die Daten verlassen den Rechner nicht.
