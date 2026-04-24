"""Serial-Reader: laeuft als Daemon-Thread, liest JSON-Lines vom ESP32 und
schreibt sie in einen In-Memory Ringbuffer, den das Dashboard alle 500ms
abfragt.

Keine eigene Persistenz — die CSV-Session-Logs erledigt app.py, sobald ein
Workout startet."""

from __future__ import annotations

import json
import threading
import time
from collections import deque
from dataclasses import dataclass, field
from typing import Any

try:
    import serial  # pyserial
except ImportError as e:
    raise SystemExit("pyserial fehlt. `pip install -r requirements.txt`") from e


DEFAULT_PORT = "/dev/cu.usbserial-0001"
DEFAULT_BAUD = 115200
BUFFER_SECONDS = 3600  # bei 2 Hz sind das ~7200 Samples (reicht fuer 1 h)


@dataclass
class Sample:
    """Ein einzelner Telemetrie-Eintrag, normalisiert."""
    received_at: float           # Unix-Timestamp des Host-Rechners
    esp_ts_ms: int               # millis() vom ESP32
    rpm: int                     # Trittfrequenz
    speed_kmh: float             # Geschwindigkeit
    power_w: int                 # Leistung
    distance_m: int              # Distanz (kumulativ)
    resistance: int              # Widerstandsstufe
    wheel_revs: int              # Radumdrehungen (kumulativ)
    crank_revs: int              # Kurbelumdrehungen (kumulativ)
    link_bike: bool              # ESP32 <-> Bike verbunden?
    link_apple: bool             # Apple Watch / iPhone gekoppelt?


class TelemetryReader:
    def __init__(self, port: str = DEFAULT_PORT, baud: int = DEFAULT_BAUD) -> None:
        self.port = port
        self.baud = baud
        self._lock = threading.Lock()
        self._history: deque[Sample] = deque(maxlen=BUFFER_SECONDS * 2)
        self._latest: Sample | None = None
        self._running = False
        self._thread: threading.Thread | None = None
        self._last_error: str = ""
        self._connected: bool = False

    # ---------- public API ----------

    def start(self) -> None:
        if self._thread and self._thread.is_alive():
            return
        self._running = True
        self._thread = threading.Thread(target=self._loop, daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self._running = False

    def latest(self) -> Sample | None:
        with self._lock:
            return self._latest

    def history(self) -> list[Sample]:
        with self._lock:
            return list(self._history)

    def status(self) -> dict[str, Any]:
        with self._lock:
            return {
                "connected": self._connected,
                "error": self._last_error,
                "samples": len(self._history),
                "port": self.port,
            }

    # ---------- internal ----------

    def _loop(self) -> None:
        while self._running:
            try:
                ser = serial.Serial()
                ser.port = self.port
                ser.baudrate = self.baud
                ser.timeout = 1.0
                ser.dtr = False
                ser.rts = False
                ser.open()
                with self._lock:
                    self._connected = True
                    self._last_error = ""
                self._read_forever(ser)
            except Exception as e:  # pylint: disable=broad-except
                with self._lock:
                    self._connected = False
                    self._last_error = f"{type(e).__name__}: {e}"
                time.sleep(2.0)

    def _read_forever(self, ser: "serial.Serial") -> None:
        while self._running:
            raw = ser.readline()
            if not raw:
                continue
            line = raw.decode("utf-8", "replace").strip()
            if not (line.startswith("{") and line.endswith("}")):
                continue
            try:
                data = json.loads(line)
            except json.JSONDecodeError:
                continue
            try:
                sample = Sample(
                    received_at=time.time(),
                    esp_ts_ms=int(data.get("ts", 0)),
                    rpm=int(data.get("rpm", 0)),
                    speed_kmh=float(data.get("spd", 0.0)),
                    power_w=int(data.get("pw", 0)),
                    distance_m=int(data.get("dst", 0)),
                    resistance=int(data.get("res", 0)),
                    wheel_revs=int(data.get("wrev", 0)),
                    crank_revs=int(data.get("crev", 0)),
                    link_bike=bool(data.get("link", 0)),
                    link_apple=bool(data.get("apple", 0)),
                )
            except (TypeError, ValueError):
                continue
            with self._lock:
                self._history.append(sample)
                self._latest = sample
