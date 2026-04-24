"""Ergometer-Telemetrie-Dashboard.

Startet einen lokalen Webserver (localhost:8050) und zeigt Live-Daten vom
ESP32 + Historie + Power-Zonen + Erklaerungen im Browser. Keine Cloud,
keine Aussenverbindung.

Start:
    python3 app.py
Danach im Browser:  http://localhost:8050
"""

from __future__ import annotations

import csv
import os
import time
from pathlib import Path

from dash import Dash, Input, Output, State, dcc, html
import plotly.graph_objs as go

from serial_reader import TelemetryReader, Sample
from standards import (
    DEFAULT_BODY_MASS_KG,
    DEFAULT_FTP_W,
    HUMAN_CYCLING_EFFICIENCY,
    POWER_ZONES,
    kcal_from_mechanical_kj,
    kjoules_mechanical,
    met_from_power,
    met_intensity_label,
    zone_for_power,
)


# =================================================================
# Setup
# =================================================================

SESSION_DIR = Path(__file__).parent / "sessions"
SESSION_DIR.mkdir(exist_ok=True)

reader = TelemetryReader()
reader.start()

app = Dash(__name__, update_title=None, title="Ergometer Telemetrie")


# =================================================================
# Layout
# =================================================================

_CARD = {
    "background": "#1f2430",
    "borderRadius": "12px",
    "padding": "18px 22px",
    "boxShadow": "0 2px 8px rgba(0,0,0,0.25)",
    "margin": "8px",
}
_LABEL = {"color": "#9aa4b1", "fontSize": "13px", "textTransform": "uppercase",
          "letterSpacing": "0.5px", "marginBottom": "4px"}
_VALUE = {"color": "#f0f4f8", "fontSize": "40px", "fontWeight": "600",
          "lineHeight": "1"}
_UNIT = {"color": "#9aa4b1", "fontSize": "16px", "marginLeft": "6px"}

app.layout = html.Div(
    style={
        "background": "#11151c",
        "minHeight": "100vh",
        "fontFamily": "-apple-system, BlinkMacSystemFont, Inter, sans-serif",
        "color": "#f0f4f8",
        "padding": "14px 22px",
    },
    children=[
        dcc.Interval(id="tick", interval=500, n_intervals=0),
        dcc.Store(id="store-ftp", data=DEFAULT_FTP_W),
        dcc.Store(id="store-mass", data=DEFAULT_BODY_MASS_KG),
        dcc.Store(id="store-session-start", data=None),

        # Header
        html.Div(
            style={"display": "flex", "alignItems": "center",
                   "justifyContent": "space-between", "marginBottom": "10px"},
            children=[
                html.Div([
                    html.H1("Ergometer Telemetrie",
                            style={"margin": 0, "fontSize": "22px"}),
                    html.Div(id="status-line",
                             style={"color": "#9aa4b1", "fontSize": "13px"}),
                ]),
                html.Div([
                    html.Label("FTP (W)", style={"color": "#9aa4b1",
                                                 "marginRight": "6px"}),
                    dcc.Input(id="ftp-input", type="number", value=DEFAULT_FTP_W,
                              min=50, max=500, step=5,
                              style={"width": "60px", "background": "#1f2430",
                                     "color": "#f0f4f8", "border": "1px solid #3a4250",
                                     "borderRadius": "6px", "padding": "4px 8px"}),
                    html.Label("Gewicht (kg)", style={"color": "#9aa4b1",
                                                      "marginLeft": "16px",
                                                      "marginRight": "6px"}),
                    dcc.Input(id="mass-input", type="number",
                              value=DEFAULT_BODY_MASS_KG,
                              min=30, max=200, step=1,
                              style={"width": "50px", "background": "#1f2430",
                                     "color": "#f0f4f8", "border": "1px solid #3a4250",
                                     "borderRadius": "6px", "padding": "4px 8px"}),
                ]),
            ],
        ),

        # Live-Kacheln (Power, Cadence, Speed, Resistance)
        html.Div(
            style={"display": "grid",
                   "gridTemplateColumns": "repeat(4, 1fr)", "gap": "0"},
            children=[
                html.Div(style=_CARD, children=[
                    html.Div("Leistung", style=_LABEL),
                    html.Div([
                        html.Span(id="kpi-power", children="—", style=_VALUE),
                        html.Span("W", style=_UNIT),
                    ]),
                    html.Div(id="kpi-power-sub", style={"color": "#9aa4b1",
                                                        "fontSize": "12px",
                                                        "marginTop": "6px"}),
                ]),
                html.Div(style=_CARD, children=[
                    html.Div("Trittfrequenz", style=_LABEL),
                    html.Div([
                        html.Span(id="kpi-cadence", children="—", style=_VALUE),
                        html.Span("rpm", style=_UNIT),
                    ]),
                    html.Div("ideal 80-100 rpm im Dauertraining",
                             style={"color": "#9aa4b1", "fontSize": "12px",
                                    "marginTop": "6px"}),
                ]),
                html.Div(style=_CARD, children=[
                    html.Div("Geschwindigkeit", style=_LABEL),
                    html.Div([
                        html.Span(id="kpi-speed", children="—", style=_VALUE),
                        html.Span("km/h", style=_UNIT),
                    ]),
                    html.Div("aus Leistung geschaetzt (nicht GPS)",
                             style={"color": "#9aa4b1", "fontSize": "12px",
                                    "marginTop": "6px"}),
                ]),
                html.Div(style=_CARD, children=[
                    html.Div("Widerstand", style=_LABEL),
                    html.Div([
                        html.Span(id="kpi-res", children="—", style=_VALUE),
                    ]),
                    html.Div("am Bike eingestellte Stufe",
                             style={"color": "#9aa4b1", "fontSize": "12px",
                                    "marginTop": "6px"}),
                ]),
            ],
        ),

        # Zonen-Balken
        html.Div(style=_CARD, children=[
            html.Div("Power-Zone nach Coggan (relativ zur FTP)", style=_LABEL),
            html.Div(id="zone-strip",
                     style={"display": "flex", "marginTop": "10px",
                            "borderRadius": "6px", "overflow": "hidden",
                            "height": "36px"}),
            html.Div(id="zone-active-name",
                     style={"marginTop": "10px", "fontSize": "18px",
                            "fontWeight": "600"}),
            html.Div(id="zone-explanation",
                     style={"color": "#9aa4b1", "fontSize": "13px",
                            "marginTop": "4px"}),
        ]),

        # Verlauf (Leistung)
        html.Div(style=_CARD, children=[
            html.Div("Leistungs-Verlauf (letzte 10 Minuten)", style=_LABEL),
            dcc.Graph(id="power-chart", config={"displayModeBar": False},
                      style={"height": "220px"}),
        ]),

        # Kumulative Stats
        html.Div(
            style={"display": "grid",
                   "gridTemplateColumns": "repeat(4, 1fr)", "gap": "0"},
            children=[
                html.Div(style=_CARD, children=[
                    html.Div("Session-Dauer", style=_LABEL),
                    html.Div(id="kpi-duration", style=_VALUE),
                ]),
                html.Div(style=_CARD, children=[
                    html.Div("Distanz", style=_LABEL),
                    html.Div([html.Span(id="kpi-distance", style=_VALUE),
                              html.Span("km", style=_UNIT)]),
                ]),
                html.Div(style=_CARD, children=[
                    html.Div("Mech. Arbeit", style=_LABEL),
                    html.Div([html.Span(id="kpi-kj", style=_VALUE),
                              html.Span("kJ", style=_UNIT)]),
                    html.Div("Watt × Zeit — reine Muskelarbeit",
                             style={"color": "#9aa4b1", "fontSize": "12px",
                                    "marginTop": "6px"}),
                ]),
                html.Div(style=_CARD, children=[
                    html.Div("Kalorien", style=_LABEL),
                    html.Div([html.Span(id="kpi-kcal", style=_VALUE),
                              html.Span("kcal", style=_UNIT)]),
                    html.Div("metabolisch (22 % Wirkungsgrad)",
                             style={"color": "#9aa4b1", "fontSize": "12px",
                                    "marginTop": "6px"}),
                ]),
            ],
        ),

        # Norm-Ebene: MET + WHO
        html.Div(
            style={"display": "grid",
                   "gridTemplateColumns": "1fr 1fr", "gap": "0"},
            children=[
                html.Div(style=_CARD, children=[
                    html.Div("MET (ACSM)", style=_LABEL),
                    html.Div(id="kpi-met", style=_VALUE),
                    html.Div(id="kpi-met-hint",
                             style={"color": "#9aa4b1", "fontSize": "13px",
                                    "marginTop": "6px"}),
                    html.Details([
                        html.Summary("Was ist das?",
                                     style={"cursor": "pointer",
                                            "color": "#6ba6ff",
                                            "fontSize": "12px",
                                            "marginTop": "8px"}),
                        html.Div(
                            "MET = Metabolic Equivalent of Task. 1 MET entspricht "
                            "dem Ruheenergieumsatz (ca. 3.5 ml O2 pro kg pro Minute, "
                            "~1 kcal/kg/h). Alltags-Spaziergang ~3 MET, ruhiges "
                            "Radeln ~6 MET, schnelles Radfahren 10+ MET. "
                            "Berechnung hier aus Wattleistung und Koerpergewicht "
                            "nach ACSM-Formel.",
                            style={"color": "#9aa4b1", "fontSize": "12px",
                                   "marginTop": "6px", "lineHeight": "1.5"}),
                    ]),
                ]),
                html.Div(style=_CARD, children=[
                    html.Div("WHO-Wochenziel (aktuelle Session)", style=_LABEL),
                    html.Div(id="kpi-who", style={"color": "#f0f4f8",
                                                  "fontSize": "18px",
                                                  "marginBottom": "6px"}),
                    html.Div(id="kpi-who-bar",
                             style={"height": "12px", "background": "#2a3040",
                                    "borderRadius": "6px",
                                    "overflow": "hidden"}),
                    html.Details([
                        html.Summary("Was ist das?",
                                     style={"cursor": "pointer",
                                            "color": "#6ba6ff",
                                            "fontSize": "12px",
                                            "marginTop": "8px"}),
                        html.Div(
                            "Die WHO empfiehlt pro Woche entweder 150 Minuten "
                            "moderate (3-6 MET) oder 75 Minuten intensive (>6 MET) "
                            "Aktivitaet — oder eine Kombination. Intensive "
                            "Einheiten zaehlen doppelt. Das hier zaehlt nur "
                            "die aktuelle Session; fuer die Wochensumme waere "
                            "Apple Health die Single-Source-of-Truth.",
                            style={"color": "#9aa4b1", "fontSize": "12px",
                                   "marginTop": "6px", "lineHeight": "1.5"}),
                    ]),
                ]),
            ],
        ),

        html.Div(
            style={"color": "#6a7582", "fontSize": "11px",
                   "textAlign": "center", "marginTop": "16px"},
            children=[
                "Lokale Telemetrie vom ESP32 via USB-Serial. ",
                "Werte ausschliesslich auf diesem Rechner.",
            ],
        ),
    ],
)


# =================================================================
# Hilfsfunktionen fuer Callbacks
# =================================================================

def _format_duration(seconds: float) -> str:
    seconds = int(max(0, seconds))
    h, rem = divmod(seconds, 3600)
    m, s = divmod(rem, 60)
    if h:
        return f"{h}:{m:02d}:{s:02d}"
    return f"{m:02d}:{s:02d}"


def _session_moderate_minutes(history: list[Sample], body_mass_kg: float) -> tuple[float, float]:
    """Zerlege die Session in moderate und intensive Minuten (MET-basiert)."""
    if len(history) < 2:
        return 0.0, 0.0
    mod_s = 0.0
    vig_s = 0.0
    for a, b in zip(history, history[1:]):
        dt = max(0.0, b.received_at - a.received_at)
        if dt > 5.0:           # grosse Pause ignorieren
            continue
        power_mid = 0.5 * (a.power_w + b.power_w)
        met = met_from_power(power_mid, body_mass_kg)
        if met >= 6.0:
            vig_s += dt
        elif met >= 3.0:
            mod_s += dt
    return mod_s / 60.0, vig_s / 60.0


# =================================================================
# Haupt-Callback — jede 500 ms
# =================================================================

@app.callback(
    [
        Output("status-line", "children"),
        Output("kpi-power", "children"),
        Output("kpi-power-sub", "children"),
        Output("kpi-cadence", "children"),
        Output("kpi-speed", "children"),
        Output("kpi-res", "children"),
        Output("zone-strip", "children"),
        Output("zone-active-name", "children"),
        Output("zone-explanation", "children"),
        Output("power-chart", "figure"),
        Output("kpi-duration", "children"),
        Output("kpi-distance", "children"),
        Output("kpi-kj", "children"),
        Output("kpi-kcal", "children"),
        Output("kpi-met", "children"),
        Output("kpi-met-hint", "children"),
        Output("kpi-who", "children"),
        Output("kpi-who-bar", "children"),
    ],
    [Input("tick", "n_intervals")],
    [State("store-ftp", "data"), State("store-mass", "data")],
)
def update(_n, ftp_w, mass_kg):
    ftp_w = float(ftp_w or DEFAULT_FTP_W)
    mass_kg = float(mass_kg or DEFAULT_BODY_MASS_KG)
    hist = reader.history()
    latest = reader.latest()
    status = reader.status()

    # Status-Zeile
    if status["connected"]:
        link_bike = bool(latest and latest.link_bike)
        link_apple = bool(latest and latest.link_apple)
        status_bits = [
            f"ESP32 auf {status['port']}: verbunden",
            f"Bike: {'verbunden' if link_bike else 'wartend'}",
            f"Apple-Client: {'verbunden' if link_apple else 'offen'}",
            f"{status['samples']} Samples im Buffer",
        ]
    else:
        status_bits = [
            f"ESP32 auf {status['port']}: nicht verbunden",
            f"Fehler: {status['error']}" if status["error"] else "Warte auf Port ...",
        ]
    status_line = "  •  ".join(status_bits)

    # Basiswerte
    pw = int(latest.power_w) if latest else 0
    rpm = int(latest.rpm) if latest else 0
    spd = float(latest.speed_kmh) if latest else 0.0
    res = int(latest.resistance) if latest else 0
    dist_m = int(latest.distance_m) if latest else 0

    # Power-Subtext (Anteil FTP)
    pct = pw / ftp_w * 100.0 if ftp_w > 0 else 0.0
    pw_sub = f"{pct:.0f} % der FTP ({ftp_w:.0f} W)"

    # Zonen-Streifen
    z_current = zone_for_power(pw, ftp_w)
    zone_strip = []
    for z in POWER_ZONES:
        is_active = z.number == z_current.number and pw > 0
        zone_strip.append(html.Div(
            children=f"Z{z.number}",
            style={
                "flex": "1",
                "background": z.color,
                "color": "white",
                "display": "flex",
                "alignItems": "center",
                "justifyContent": "center",
                "fontSize": "13px",
                "fontWeight": "600" if is_active else "400",
                "opacity": "1.0" if is_active else "0.45",
                "borderRight": "1px solid #11151c",
            },
        ))

    zone_name = f"Z{z_current.number} — {z_current.name_de}" if pw > 0 else "Ruhe"
    zone_expl = z_current.short_hint if pw > 0 else "Noch keine Leistung gemessen."

    # Verlaufs-Chart (letzte 600 s)
    cutoff = time.time() - 600
    recent = [s for s in hist if s.received_at >= cutoff]
    if recent:
        t0 = recent[0].received_at
        xs = [s.received_at - t0 for s in recent]
        ys = [s.power_w for s in recent]
    else:
        xs, ys = [], []

    fig = go.Figure(data=[go.Scatter(
        x=xs, y=ys, mode="lines",
        line=dict(color="#6ba6ff", width=2),
        fill="tozeroy", fillcolor="rgba(107,166,255,0.12)",
        hovertemplate="%{y:.0f} W<extra></extra>",
    )])
    fig.update_layout(
        margin=dict(l=40, r=10, t=10, b=30),
        paper_bgcolor="#1f2430", plot_bgcolor="#1f2430",
        font=dict(color="#9aa4b1", size=11),
        xaxis=dict(title="Sekunden", gridcolor="#2a3040", zeroline=False),
        yaxis=dict(title="Watt", gridcolor="#2a3040", zeroline=False,
                   rangemode="tozero"),
        showlegend=False,
    )
    # FTP-Linie
    if ftp_w > 0 and xs:
        fig.add_hline(y=ftp_w, line_dash="dash", line_color="#f08a24",
                      annotation_text=f"FTP {ftp_w:.0f} W",
                      annotation_position="top right",
                      annotation_font_color="#f08a24")

    # Kumulative Stats (Session = alle aktuellen Samples)
    if len(hist) >= 2:
        duration_s = hist[-1].received_at - hist[0].received_at
        # Distanz aus letztem kumulativ-Feld minus erstem
        dist_m_session = max(0, hist[-1].distance_m - hist[0].distance_m)
    else:
        duration_s = 0.0
        dist_m_session = 0

    # kJ (mechanisch) via numerische Integration
    power_series = [(s.received_at - hist[0].received_at, s.power_w)
                    for s in hist] if hist else []
    kj = kjoules_mechanical(power_series)
    kcal = kcal_from_mechanical_kj(kj, HUMAN_CYCLING_EFFICIENCY)

    # MET und Intensitaet
    met = met_from_power(pw, mass_kg)
    label, why = met_intensity_label(met)
    met_display = f"{met:.1f}"
    met_sub = f"{label} — {why}"

    # WHO-Anteil (nur Session)
    mod_min, vig_min = _session_moderate_minutes(hist, mass_kg)
    who_equiv = mod_min + 2.0 * vig_min   # Minuten-Aequivalent
    who_pct = min(100.0, 100.0 * who_equiv / 150.0)
    who_text = (f"{mod_min:.0f} Min moderat + {vig_min:.0f} Min intensiv  "
                f"≙ {who_equiv:.0f} Min / 150 Min  ({who_pct:.0f} %)")
    who_bar = html.Div(style={
        "width": f"{who_pct:.1f}%", "height": "100%",
        "background": "linear-gradient(90deg,#7ed321,#f5a623,#d0021b)",
    })

    return (
        status_line,
        f"{pw}", pw_sub,
        f"{rpm}",
        f"{spd:.1f}",
        f"{res}",
        zone_strip, zone_name, zone_expl,
        fig,
        _format_duration(duration_s),
        f"{dist_m_session / 1000.0:.2f}",
        f"{kj:.1f}",
        f"{kcal:.0f}",
        met_display, met_sub,
        who_text, who_bar,
    )


# =================================================================
# FTP & Gewicht synchron halten
# =================================================================

@app.callback(Output("store-ftp", "data"), [Input("ftp-input", "value")])
def _sync_ftp(v): return v or DEFAULT_FTP_W


@app.callback(Output("store-mass", "data"), [Input("mass-input", "value")])
def _sync_mass(v): return v or DEFAULT_BODY_MASS_KG


# =================================================================
# CSV-Session-Logger — schreibt alle 5 s die aktuelle History weg
# =================================================================

def _session_csv_path() -> Path:
    ts = time.strftime("%Y-%m-%d_%H-%M-%S")
    return SESSION_DIR / f"session_{ts}.csv"


_session_file: Path | None = None
_csv_last_idx = 0


@app.callback(Output("store-session-start", "data"),
              [Input("tick", "n_intervals")],
              [State("store-session-start", "data")])
def _log_session(_n, started):
    global _session_file, _csv_last_idx

    hist = reader.history()
    if not hist:
        return started

    # Neue Session wenn noch keine oder Luecke > 2 min
    if not started or (_session_file and not _session_file.exists()):
        _session_file = _session_csv_path()
        _csv_last_idx = 0
        with open(_session_file, "w", newline="", encoding="utf-8") as f:
            csv.writer(f).writerow([
                "ts", "esp_ts_ms", "rpm", "speed_kmh", "power_w",
                "distance_m", "resistance", "wheel_revs", "crank_revs",
                "link_bike", "link_apple",
            ])
        started = time.time()

    # Append new samples
    if _session_file:
        new = hist[_csv_last_idx:]
        if new:
            with open(_session_file, "a", newline="", encoding="utf-8") as f:
                w = csv.writer(f)
                for s in new:
                    w.writerow([s.received_at, s.esp_ts_ms, s.rpm, s.speed_kmh,
                                s.power_w, s.distance_m, s.resistance,
                                s.wheel_revs, s.crank_revs,
                                int(s.link_bike), int(s.link_apple)])
            _csv_last_idx = len(hist)
    return started


# =================================================================

if __name__ == "__main__":
    print("Dashboard: http://localhost:8050", flush=True)
    app.run_server(debug=False, host="127.0.0.1", port=8050)
