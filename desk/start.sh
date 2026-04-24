#!/usr/bin/env bash
# Ein-Klick-Start fuer das Telemetrie-Dashboard.
# - legt (einmalig) eine Python-venv an
# - installiert Deps
# - startet die Dash-App
# - oeffnet den Browser

set -euo pipefail
cd "$(dirname "$0")"

VENV=".venv"

if [[ ! -d "$VENV" ]]; then
  echo "[setup] lege venv an..."
  python3 -m venv "$VENV"
fi

# shellcheck disable=SC1091
source "$VENV/bin/activate"

if ! python -c "import dash" 2>/dev/null; then
  echo "[setup] installiere Dependencies..."
  pip install --quiet --upgrade pip
  pip install --quiet -r requirements.txt
fi

# Port-Check: falls ESP32 nicht da ist, trotzdem starten (App zeigt Status)
if [[ ! -e /dev/cu.usbserial-0001 ]]; then
  echo "[warn] /dev/cu.usbserial-0001 nicht gefunden. Dashboard laeuft, "
  echo "       aber ohne Daten, bis der ESP32 eingesteckt ist."
fi

# Browser eine Sekunde verzoegert oeffnen (Server muss erst binden)
( sleep 1.2 && open "http://localhost:8050" ) &

exec python app.py
