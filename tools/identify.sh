#!/usr/bin/env bash
# Liest Chip-Typ, MAC und Flash-Info des angeschlossenen ESP32 aus.
set -euo pipefail

PORT="${PORT:-/dev/cu.usbserial-0001}"

if ! command -v esptool.py >/dev/null 2>&1; then
  echo "esptool.py nicht gefunden. Installieren mit:" >&2
  echo "  pip3 install --user esptool" >&2
  exit 1
fi

echo "=== chip_id ==="
esptool.py --port "$PORT" chip_id
echo
echo "=== flash_id ==="
esptool.py --port "$PORT" flash_id
