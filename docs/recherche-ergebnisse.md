# Recherche-Ergebnisse — 2026-04-23

Vorrecherche zum Merach MRK-S26 vor dem eigentlichen Reverse Engineering.

## Was der Hersteller sagt

Laut [merachfit.com](https://merachfit.com/products/s26-exercise-bike) und
[merachus.com FAQ](https://merachus.com/a/faq):

- Merach-Bikes unterstuetzen **Bluetooth-Kopplung**.
- Kompatibel mit **Merach-App**, **Kinomap**, **Zwift**.
- Datensync mit **Apple Health** und **Google Fit**.
- **Apple Fitness (Live-Sensor) wird NICHT beworben** — das deckt sich mit
  dem beobachteten Problem.

## Was die Community berichtet

[Zwift-Forum — Merach S09](https://forums.zwift.com/t/merach-s09-indoor-bike-resistance/623614):

- Merach S09 sendet in Zwift nachweislich **Cadence + Output (Power)**.
- Das heisst: Das Geraet **spricht tatsaechlich FTMS** — zumindest so weit,
  dass Zwift es als Power-/Cadence-Sensor akzeptiert.
- Nutzer empfehlen **QZ (qdomyos-zwift)** als Bridge fuer "schwierige" Bikes.

[TrainerDay — Merach S09 Compatibility](https://forums.trainerday.com/t/merach-s09-compatibility/42118):
- Aehnlicher Befund — funktioniert mit Zwift, ERG-Mode (Widerstand steuern)
  geht aber nur ueber Merach-App, nicht ueber Dritt-Apps.

## Moegliche Shortcut-Loesung: QZ (qdomyos-zwift)

[GitHub cagnulein/qdomyos-zwift](https://github.com/cagnulein/qdomyos-zwift) —
Open-Source-App (auch im [App Store](https://apps.apple.com/us/app/qz-qdomyos-zwift/id1543684531)).

- Laeuft auf **iOS / Android / macOS / Linux**.
- Verbindet sich mit BLE-Fitness-Geraeten, re-broadcastet als sauberes
  FTMS/CSC/CPS an andere Apps.
- Hat explizit **[Apple Fitness+ Integration Wiki](https://github.com/cagnulein/qdomyos-zwift/wiki/Apple-Fitness-Plus-QZ-Integration)**.
- Merach ist **nicht explizit** in der Kompatibilitaetsliste, aber die App
  unterstuetzt beliebige FTMS-Geraete generisch.

**Empfehlung:** Zuerst QZ testen. Das ist Phase 0 dieses Projekts.
Ergebnisse dokumentieren:
- QZ erkennt das Bike? (ja/nein)
- Werte plausibel? (Speed, Cadence, Power)
- Apple Fitness erkennt das von QZ re-broadcastete Geraet? (ja/nein)

## Relevante FTMS-Bridge-Projekte auf ESP32

Falls QZ nicht reicht oder eine Hardware-only-Loesung bevorzugt wird:

- [Berg0162/simcline](https://github.com/Berg0162/simcline) — ESP32-WROOM
  (Adafruit HUZZAH32 Feather V2) als Arduino/NimBLE. Primaer Incline-Control,
  aber der BLE-Central-/Peripheral-Code ist als **Referenz nutzbar**.
- [OevreFlataeker/ftms_emu](https://github.com/OevreFlataeker/ftms_emu) —
  nRF52 SDK, nicht direkt portierbar, aber **Service-Strukturen und Data-Layout
  als Vorlage** brauchbar.

## Allgemeine BLE-RevEng-Anleitungen

- [Hacking the Domyos EL500 (jcjc-dev)](https://jcjc-dev.com/2023/03/19/reversing-domyos-el500-elliptical/)
  — sehr gutes praktisches Tutorial, vergleichbares Setup.
- [Reverse Engineering BLE Devices (readthedocs)](https://reverse-engineering-ble-devices.readthedocs.io/en/latest/)
  — Grundlagen, Tools.

## Entscheidungsbaum

```
1. QZ installieren, mit Merach koppeln.
   ├── funktioniert + Apple Fitness erkennt → Projekt gewonnen, ESP32 nur noch Kuer.
   ├── QZ findet Bike aber Apple Fitness nicht → Problem liegt bei Apples Filtern
   │       → ESP32 mit sauberem FTMS-Advertisement probieren.
   └── QZ findet Bike gar nicht → Protokoll ist proprietaer, volles Reverse
           Engineering noetig (Phase 1–4 wie geplant).
```
