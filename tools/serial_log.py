#!/usr/bin/env python3
"""Liest einen Serial-Port zeilenweise und gibt alles auf stdout aus.
Funktioniert ohne TTY — taugt fuer Redirect in Logfile.

Nutzung:  ./serial_log.py [port] [baud]
          Default: /dev/cu.usbserial-0001 @ 115200
"""
import sys
import time

try:
    import serial
except ImportError:
    print("pyserial fehlt. Installieren mit:", file=sys.stderr)
    print("  ~/.local/pipx/venvs/platformio/bin/python -m pip install pyserial",
          file=sys.stderr)
    sys.exit(1)

port = sys.argv[1] if len(sys.argv) > 1 else "/dev/cu.usbserial-0001"
baud = int(sys.argv[2]) if len(sys.argv) > 2 else 115200

# DTR/RTS duerfen NICHT aktiv sein, sonst haelt das den ESP32 im Reset.
# Deshalb Serial() ohne port oeffnen, flags setzen, dann open().
ser = serial.Serial()
ser.port = port
ser.baudrate = baud
ser.timeout = 1
ser.dtr = False
ser.rts = False
ser.open()
sys.stderr.write(f"[serial_log] {port} @ {baud} baud (DTR/RTS low)\n")

try:
    while True:
        data = ser.readline()
        if data:
            ts = time.strftime("%H:%M:%S")
            sys.stdout.write(f"{ts}  " + data.decode("utf-8", "replace"))
            sys.stdout.flush()
except KeyboardInterrupt:
    sys.stderr.write("\n[serial_log] interrupt\n")
finally:
    ser.close()
