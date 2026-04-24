# Hardware-Erkennung — 2026-04-23

## USB-Gerät (ioreg)

```
CP2102 USB to UART Bridge Controller
  idVendor:  0x10C4 (4292)   Silicon Labs
  idProduct: 0xEA60 (60000)  CP2102
  bcdDevice: 0x0100
  Serial:    0001
  USBSpeed:  Full Speed (12 Mbps)
  Device:    /dev/cu.usbserial-0001 (bzw. /dev/tty.usbserial-0001)
```

## Interpretation

- **CP2102** = externer UART-Bridge-Chip auf dem ESP32-Entwicklungsboard.
  Typische Boards mit CP2102: NodeMCU-32S, diverse AZ-Delivery / Lolin-Boards,
  viele No-Name ESP32-WROOM-Module.
- **Kein** nativer USB am ESP32-SoC selbst — der SoC "sieht" nur UART.
- Für USB-Protokoll-Arbeit brauchst du:
  - **ESP32-S2 / S3**: natives USB-OTG (Full Speed, HID/CDC/MSC möglich)
  - **ESP32-P4**: USB 2.0 High Speed (neuer)
  - Oder dedizierte Tools: Facedancer, GreatFET, USBProxy, tigard, Saleae Logic
  - Für **USB-C Power Delivery**: FUSB302 Breakout + ESP32 (I²C) — dafür reicht
    der aktuelle ESP32 mit CP2102 theoretisch aus, weil PD-Kommunikation nicht
    über die Datenleitungen sondern über CC läuft.

## Nächste Schritte zur Chip-Identifikation

```bash
# esptool installieren (falls noch nicht da)
pip3 install --user esptool

# Chip-Typ und MAC auslesen
esptool.py --port /dev/cu.usbserial-0001 chip_id

# Flash-Größe und -Modus
esptool.py --port /dev/cu.usbserial-0001 flash_id

# Komplettes Flash-Image sichern (Größe je nach flash_id anpassen)
esptool.py --port /dev/cu.usbserial-0001 read_flash 0 0x400000 ../captures/flash_dump.bin
```

## Häufige ESP32-Baudraten beim Boot

| Baud   | Zweck                                    |
|--------|------------------------------------------|
| 74880  | ROM-Bootloader-Log (ab Reset)            |
| 115200 | Arduino-/IDF-App-Standardausgabe         |
| 921600 | esptool Flash-Upload (fast)              |
