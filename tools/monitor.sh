#!/usr/bin/env bash
# Serial Monitor für den ESP32 über CP2102
# Usage: ./monitor.sh [baud]   — default 115200
set -euo pipefail

PORT="${PORT:-/dev/cu.usbserial-0001}"
BAUD="${1:-115200}"

if [[ ! -e "$PORT" ]]; then
  echo "Port $PORT nicht gefunden. Ist der ESP32 angesteckt?" >&2
  exit 1
fi

echo "Monitoring $PORT @ $BAUD baud — Exit mit Ctrl-A, X (picocom) oder Ctrl-A, D (screen)"

if command -v picocom >/dev/null 2>&1; then
  exec picocom -b "$BAUD" --imap lfcrlf "$PORT"
elif command -v minicom >/dev/null 2>&1; then
  exec minicom -b "$BAUD" -D "$PORT"
else
  exec screen "$PORT" "$BAUD"
fi
