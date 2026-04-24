// Dashboard-HTML als PROGMEM-Konstante. Aus der Firmware ausgelagert, damit
// main.cpp / web.h lesbar bleiben.
//
// Design-Prinzipien:
//   * Single-file, keine externen Assets (offline-first, wir haben kein Internet im AP)
//   * Dark futuristisch: cyan-magenta Neon-Akzente, Glassmorph-Kacheln, Monospace-Zahlen
//   * SVG-Icons inline, Power-Sparkline selbst gezeichnet
//   * Vanilla JS, kein Framework, ca. 12 KB gesamt

#include <Arduino.h>
#include "web.h"

namespace web {

extern const char DASHBOARD_HTML[] PROGMEM = R"RAW(<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#05070a">
<title>MRK Bridge</title>
<style>
:root{
  --bg0:#05070a; --bg1:#0a1019; --bg2:#121c2b;
  --fg:#e6f4ff; --muted:#6b7a93;
  --cyan:#00e5ff; --magenta:#ff2e9c; --amber:#ffb547;
  --z1:#3fa7ff; --z2:#7ed321; --z3:#f5a623;
  --z4:#f08a24; --z5:#e04444; --z6:#b62a2a; --z7:#7a14aa;
  --glass:rgba(255,255,255,.04); --glass-brd:rgba(255,255,255,.06);
}
*{box-sizing:border-box;margin:0;padding:0}
html,body{height:100%}
body{
  font-family:-apple-system,BlinkMacSystemFont,'SF Pro Display','Inter',system-ui,sans-serif;
  background:
    radial-gradient(circle at 20% 0%, rgba(0,229,255,.08), transparent 45%),
    radial-gradient(circle at 85% 100%, rgba(255,46,156,.06), transparent 45%),
    linear-gradient(180deg, var(--bg0), var(--bg1));
  color:var(--fg); min-height:100vh; overflow-x:hidden;
  -webkit-font-smoothing:antialiased;
  padding:16px 14px 40px;
}
body::before{
  content:''; position:fixed; inset:0; pointer-events:none;
  background-image:linear-gradient(rgba(0,229,255,.015) 1px,transparent 1px);
  background-size:100% 3px; opacity:.6; z-index:0;
}
main{max-width:760px; margin:0 auto; position:relative; z-index:1}

/* Header */
.head{display:flex; align-items:center; justify-content:space-between; margin-bottom:14px}
.brand{font-size:13px; letter-spacing:.3em; color:var(--cyan); text-transform:uppercase;
       text-shadow:0 0 12px rgba(0,229,255,.4)}
.dots{display:flex; gap:12px; font-size:11px; color:var(--muted); letter-spacing:.08em}
.dot{display:inline-flex; align-items:center; gap:6px}
.dot::before{content:''; width:8px;height:8px;border-radius:50%; background:#2a3040;
             box-shadow:0 0 0 3px rgba(0,0,0,.4) inset; transition:.3s}
.dot.on::before{background:var(--cyan); box-shadow:0 0 10px var(--cyan)}
.dot.warn::before{background:var(--amber)}

/* Cards / Glass */
.card{
  background:linear-gradient(180deg, rgba(255,255,255,.03), rgba(255,255,255,.01));
  border:1px solid var(--glass-brd);
  backdrop-filter:blur(14px); -webkit-backdrop-filter:blur(14px);
  border-radius:18px; padding:18px 20px;
  box-shadow:0 10px 30px rgba(0,0,0,.35), inset 0 1px 0 rgba(255,255,255,.04);
}
.grid{display:grid; gap:10px}
.g-main{grid-template-columns:1fr; margin-bottom:10px}
.g-kpi{grid-template-columns:1fr 1fr; margin-bottom:10px}
.g-foot{grid-template-columns:1fr 1fr 1fr; margin-bottom:10px}

/* Hero: Power */
.hero{position:relative; overflow:hidden}
.hero .lbl{font-size:11px; letter-spacing:.25em; color:var(--muted); text-transform:uppercase}
.hero .val{
  font-family:'SF Mono','JetBrains Mono',Menlo,monospace;
  font-size:clamp(72px, 16vw, 128px); font-weight:600; line-height:1;
  margin:8px 0 6px; color:var(--fg);
  text-shadow:0 0 28px rgba(0,229,255,.25);
  transition:color .3s, text-shadow .3s;
}
.hero .val.active{color:var(--cyan); text-shadow:0 0 36px rgba(0,229,255,.55)}
.hero .unit{font-size:18px; color:var(--muted); font-weight:400; margin-left:8px}
.hero .sub{font-size:12px; color:var(--muted); letter-spacing:.1em}
.hero .pct{float:right; font-size:13px; color:var(--cyan); font-family:inherit}

/* KPI */
.kpi .lbl{font-size:10px; letter-spacing:.2em; color:var(--muted); text-transform:uppercase}
.kpi .val{font-family:'SF Mono',Menlo,monospace; font-size:42px; font-weight:500;
          color:var(--fg); margin-top:6px; line-height:1}
.kpi .val.accent{color:var(--magenta)}
.kpi .unit{font-size:14px; color:var(--muted); margin-left:4px}
.kpi .hint{font-size:10px; color:var(--muted); margin-top:6px; letter-spacing:.05em}

/* Zone strip */
.zonewrap{margin-top:8px}
.zonewrap .lbl{font-size:11px; color:var(--muted); letter-spacing:.2em;
               text-transform:uppercase; margin-bottom:10px}
.zones{display:flex; gap:2px; height:36px; border-radius:8px; overflow:hidden}
.zone{flex:1; display:flex; align-items:center; justify-content:center;
      color:#fff; font-size:11px; font-weight:600; letter-spacing:.1em;
      opacity:.35; transition:.3s; font-family:inherit;
      background:var(--color)}
.zone.active{opacity:1; transform:scaleY(1.08); box-shadow:0 0 18px var(--color)}
.zone.active::after{content:''; position:absolute; left:50%; top:0;
      width:2px; height:6px; background:#fff; transform:translate(-50%,0)}
.zonemeta{margin-top:14px; display:flex; justify-content:space-between; align-items:baseline}
.zonemeta .name{font-size:16px; font-weight:600; color:var(--fg)}
.zonemeta .pct{font-size:12px; color:var(--muted); font-family:'SF Mono',monospace}
.zonemeta .hint{font-size:12px; color:var(--muted); margin-top:4px; max-width:100%; line-height:1.45}

/* Chart */
.chartwrap{position:relative; height:130px; margin-top:12px}
canvas{width:100%; height:100%; display:block}
.ftpline{position:absolute; right:6px; top:0; font-size:10px; color:var(--amber); letter-spacing:.05em}

/* Settings */
.settings{display:flex; gap:12px; flex-wrap:wrap; margin-top:10px}
.settings label{font-size:11px; color:var(--muted); letter-spacing:.15em; text-transform:uppercase}
.settings input{
  background:rgba(255,255,255,.04); border:1px solid var(--glass-brd);
  border-radius:8px; padding:6px 10px; width:72px; color:var(--fg);
  font-family:inherit; font-size:14px; text-align:right;
}
.settings input:focus{outline:none; border-color:var(--cyan); box-shadow:0 0 0 2px rgba(0,229,255,.15)}

/* Footer */
.foot{text-align:center; color:var(--muted); font-size:10px; letter-spacing:.2em;
      text-transform:uppercase; margin-top:18px}
.footsep{color:var(--cyan); margin:0 6px}

/* Details (Expl.) */
details{margin-top:8px; font-size:11px; color:var(--muted)}
details summary{cursor:pointer; color:var(--cyan); font-size:10px; letter-spacing:.2em;
                text-transform:uppercase; outline:none}
details[open] summary{margin-bottom:6px}
details p{line-height:1.5; color:var(--muted)}
</style>
</head>
<body>
<main>
  <div class="head">
    <div class="brand">⟨ MRK BRIDGE ⟩</div>
    <div class="dots">
      <span class="dot" id="dot-bike">BIKE</span>
      <span class="dot" id="dot-apple">APPLE</span>
      <span class="dot" id="dot-hr">HR</span>
    </div>
  </div>

  <!-- HERO: Power -->
  <div class="card hero">
    <span class="lbl">Leistung</span><span class="pct" id="pct">— % FTP</span>
    <div class="val" id="v-pw">—<span class="unit">W</span></div>
    <div class="sub" id="v-pw-zone">warte auf Daten</div>
    <div class="chartwrap"><canvas id="chart"></canvas><span class="ftpline" id="ftp-label"></span></div>
  </div>

  <!-- KPI grid: Cadence + Speed -->
  <div class="grid g-kpi">
    <div class="card kpi">
      <div class="lbl">Trittfrequenz</div>
      <div><span class="val accent" id="v-rpm">—</span><span class="unit">rpm</span></div>
      <div class="hint">Ziel 80–100 rpm im Dauertraining</div>
    </div>
    <div class="card kpi">
      <div class="lbl">Geschwindigkeit</div>
      <div><span class="val" id="v-spd">—</span><span class="unit">km/h</span></div>
      <div class="hint">aus Leistung geschätzt, kein GPS</div>
    </div>
  </div>

  <!-- Zones -->
  <div class="card zonewrap">
    <div class="lbl">Power-Zone (Coggan)</div>
    <div class="zones" id="zones"></div>
    <div class="zonemeta">
      <div class="name" id="z-name">—</div>
      <div class="pct" id="z-range"></div>
    </div>
    <div class="zonemeta"><div class="hint" id="z-hint">Fahr los, dann erscheint hier deine aktuelle Zone.</div></div>
    <details><summary>Was ist eine Zone?</summary><p>
      Power-Zonen teilen die Belastung in sieben Stufen relativ zu deiner FTP (Functional
      Threshold Power, ca. die Leistung, die du 60 Minuten aufrechterhalten kannst).
      Z1 = aktive Erholung, Z4 = direkt an der Schwelle, Z5–Z7 = kurze, harte Intervalle.
      Modell nach Andrew Coggan.
    </p></details>
    <div class="settings">
      <div><label>FTP (W)</label><br><input type="number" id="in-ftp" min="50" max="500" step="5" value="150"></div>
      <div><label>Gewicht (kg)</label><br><input type="number" id="in-mass" min="30" max="200" step="1" value="75"></div>
      <div><label>Alter</label><br><input type="number" id="in-age" min="10" max="100" step="1" value="35"></div>
    </div>
  </div>

  <!-- Herzfrequenz -->
  <div class="card kpi" id="hr-card">
    <div class="lbl">Herzfrequenz · <span id="v-hr-zone-name">warte auf Sensor</span></div>
    <div><span class="val accent" id="v-hr" style="font-size:56px">—</span><span class="unit">bpm</span>
         <span class="pct" id="v-hr-pct" style="float:right;color:var(--magenta);font-family:'SF Mono',monospace;font-size:13px"></span></div>
    <div class="zones" id="hr-zones" style="margin-top:10px"></div>
    <div class="hint" id="v-hr-hint" style="margin-top:8px">Workout-App an der Watch → "HF übertragen" aktivieren, oder beliebigen BLE-Pulsgurt anlegen.</div>
    <details><summary>HR-Zonen erklärt</summary><p>
      Fünf Zonen relativ zur HRmax (Faustformel: 220 − Alter).
      Z1 Erholung · Z2 Fettverbrennung · Z3 Aerob · Z4 Schwelle · Z5 Maximum.
      Präzisere Werte per Laktatdiagnostik oder Karvonen-Formel möglich.
    </p></details>
  </div>

  <!-- Foot: duration, distance, kcal -->
  <div class="grid g-foot">
    <div class="card kpi">
      <div class="lbl">Dauer</div>
      <div class="val" id="v-dur" style="font-size:32px">—</div>
    </div>
    <div class="card kpi">
      <div class="lbl">Distanz</div>
      <div><span class="val" id="v-dist" style="font-size:32px">—</span><span class="unit">km</span></div>
    </div>
    <div class="card kpi">
      <div class="lbl">Kalorien</div>
      <div><span class="val" id="v-kcal" style="font-size:32px">—</span><span class="unit">kcal</span></div>
      <div class="hint">η = 22 % (ACSM)</div>
    </div>
  </div>

  <!-- MET/WHO -->
  <div class="card kpi">
    <div class="lbl">MET (ACSM) · <span id="v-met-cat">—</span></div>
    <div><span class="val" id="v-met" style="font-size:40px">—</span></div>
    <div class="hint" id="v-met-hint">—</div>
    <details><summary>Was ist MET?</summary><p>
      MET = Metabolisches Äquivalent. 1 MET = Ruheumsatz (ca. 3.5 ml O₂/kg/min ≈ 1 kcal/kg/h).
      Moderate Aktivität (3–6 MET) zählt einfach, intensive (&gt;6 MET) doppelt zum
      WHO-Wochenziel von 150 moderaten Minuten.
    </p></details>
  </div>

  <!-- BLE-Scanner-Debug -->
  <div class="card kpi">
    <div class="lbl">BLE-Scan · <span id="scan-count">—</span></div>
    <div class="hint" id="scan-note" style="margin-bottom:8px">
      Was der ESP32 gerade sieht. HR-fähige Geräte sind hervorgehoben.
    </div>
    <div id="scan-list" style="font-family:'SF Mono',Menlo,monospace;font-size:11px;color:var(--muted);line-height:1.8"></div>
    <details><summary>So koppelst du die Apple Watch</summary><p>
      1. Auf der Watch Workout starten (Indoor-Radfahren).<br>
      2. Nach rechts wischen bis zum "Mehr …" / "Weitere" Panel.<br>
      3. "HF übertragen" antippen.<br>
      Die Watch sollte dann hier in der Scan-Liste mit <b>HR</b>-Tag auftauchen.
      Falls nicht: ein Standard-BLE-Pulsgurt funktioniert auch.
    </p></details>
  </div>

  <!-- WLAN Konfiguration (Hybrid-Mode) -->
  <div class="card kpi">
    <div class="lbl">Netzwerk · <span id="net-mode">—</span></div>
    <div class="hint" id="net-info" style="margin:6px 0 12px">—</div>
    <div class="settings" style="align-items:flex-end">
      <div style="flex:1;min-width:140px">
        <label>Heim-SSID</label><br>
        <input id="in-ssid" type="text" placeholder="z.B. FRITZBox7530"
               style="width:100%;text-align:left"></div>
      <div style="flex:1;min-width:140px">
        <label>Passwort</label><br>
        <input id="in-pw" type="password" placeholder="••••••••"
               style="width:100%;text-align:left"></div>
      <div>
        <button id="btn-wifi" style="background:var(--cyan);color:#05070a;
                font-weight:700;border:none;border-radius:8px;padding:8px 14px;
                cursor:pointer;font-family:inherit;letter-spacing:.05em">
          Verbinden &amp; Reboot
        </button></div>
    </div>
    <div id="wifi-msg" style="margin-top:8px;font-size:12px;color:var(--amber)"></div>
    <details><summary>Wie funktioniert das?</summary><p>
      Wenn du SSID + Passwort eingibst, speichert der ESP32 sie dauerhaft
      und hängt sich nach dem Reboot ins Heim-WLAN ein. Der offene Hotspot
      "MRKBridge" bleibt als Fallback bestehen. So hast du im Browser
      weiter das Dashboard <b>und</b> Internet am Handy.
      Leeres Feld + Verbinden → vergisst das gespeicherte WLAN.
    </p></details>
  </div>

  <div class="foot">
    ESP32 · <span id="foot-endpoint">192.168.4.1</span><span class="footsep">·</span>
    offline-only<span class="footsep">·</span>MRKBridge.local
  </div>
</main>

<script>
(() => {
  const $ = id => document.getElementById(id);
  const ZONES = [
    {n:1, lo:0.00, hi:0.55, name:'Aktive Erholung', c:'#3fa7ff',
     hint:'Sehr leicht — Regeneration, Unterhaltungstempo.'},
    {n:2, lo:0.56, hi:0.75, name:'Grundlagenausdauer', c:'#7ed321',
     hint:'Leicht — Fettstoffwechsel, lange Einheiten.'},
    {n:3, lo:0.76, hi:0.90, name:'Tempo', c:'#f5a623',
     hint:'Mittel — komfortabel schnell, 30–90 Min.'},
    {n:4, lo:0.91, hi:1.05, name:'Schwelle', c:'#f08a24',
     hint:'Intensiv — an der FTP, Laktat-Training.'},
    {n:5, lo:1.06, hi:1.20, name:'VO2max', c:'#e04444',
     hint:'Sehr hart — 3–8 Min-Intervalle.'},
    {n:6, lo:1.21, hi:1.50, name:'Anaerob', c:'#b62a2a',
     hint:'Extrem — kurze harte Intervalle.'},
    {n:7, lo:1.51, hi:99,   name:'Sprint', c:'#7a14aa',
     hint:'Sprint — wenige Sekunden Maximalkraft.'},
  ];

  // HR-Zonen (prozentual zur HRmax, klassisches 5-Zonen-Modell)
  const HRZ = [
    {n:1, lo:0.50, hi:0.60, name:'Erholung',       c:'#3fa7ff'},
    {n:2, lo:0.60, hi:0.70, name:'Fettstoffwechsel',c:'#7ed321'},
    {n:3, lo:0.70, hi:0.80, name:'Aerob',           c:'#f5a623'},
    {n:4, lo:0.80, hi:0.90, name:'Schwelle',        c:'#e04444'},
    {n:5, lo:0.90, hi:2.00, name:'Maximum',         c:'#b62a2a'},
  ];

  // Zonen-Strips aufbauen (Power + HR)
  function buildStrip(boxId, zones) {
    const box = $(boxId);
    box.innerHTML = '';
    zones.forEach(z => {
      const el = document.createElement('div');
      el.className = 'zone';
      el.style.setProperty('--color', z.c);
      el.id = boxId + '-' + z.n;
      el.textContent = 'Z' + z.n;
      box.appendChild(el);
    });
  }
  buildStrip('zones', ZONES);
  buildStrip('hr-zones', HRZ);

  // Settings
  let ftp = +localStorage.getItem('ftp') || 150;
  let mass = +localStorage.getItem('mass') || 75;
  let age = +localStorage.getItem('age') || 35;
  $('in-ftp').value = ftp; $('in-mass').value = mass; $('in-age').value = age;
  $('in-ftp').addEventListener('change', e => { ftp = +e.target.value || 150; localStorage.setItem('ftp', ftp); });
  $('in-mass').addEventListener('change', e => { mass = +e.target.value || 75; localStorage.setItem('mass', mass); });
  $('in-age').addEventListener('change', e => { age = +e.target.value || 35; localStorage.setItem('age', age); });

  // Power-Sparkline: Ring-Buffer mit 120 Samples (~60 s bei 2 Hz)
  const BUF = 120;
  const hist = [];
  const canvas = $('chart');
  const ctx = canvas.getContext('2d');
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  function resizeCanvas() {
    canvas.width = canvas.clientWidth * dpr;
    canvas.height = canvas.clientHeight * dpr;
    ctx.setTransform(dpr,0,0,dpr,0,0);
  }
  window.addEventListener('resize', resizeCanvas);
  resizeCanvas();

  function drawChart() {
    const W = canvas.clientWidth, H = canvas.clientHeight;
    ctx.clearRect(0,0,W,H);
    if (hist.length < 2) return;
    const max = Math.max(ftp*1.3, ...hist) || 1;
    // Grid
    ctx.strokeStyle = 'rgba(255,255,255,.04)';
    ctx.lineWidth = 1;
    for (let i=0;i<=4;i++){
      const y = H * (i/4);
      ctx.beginPath(); ctx.moveTo(0,y); ctx.lineTo(W,y); ctx.stroke();
    }
    // FTP line
    if (ftp > 0 && ftp < max) {
      const y = H - (ftp/max)*H;
      ctx.strokeStyle = 'rgba(255,181,71,.6)';
      ctx.setLineDash([4,4]);
      ctx.beginPath(); ctx.moveTo(0,y); ctx.lineTo(W,y); ctx.stroke();
      ctx.setLineDash([]);
    }
    // Area fill
    ctx.fillStyle = 'rgba(0,229,255,.14)';
    ctx.beginPath();
    ctx.moveTo(0, H);
    for (let i=0;i<hist.length;i++){
      const x = (i/(BUF-1))*W;
      const y = H - (hist[i]/max)*H;
      ctx.lineTo(x,y);
    }
    ctx.lineTo(W, H); ctx.closePath(); ctx.fill();
    // Line
    ctx.strokeStyle = '#00e5ff';
    ctx.lineWidth = 2;
    ctx.beginPath();
    for (let i=0;i<hist.length;i++){
      const x = (i/(BUF-1))*W;
      const y = H - (hist[i]/max)*H;
      if (i===0) ctx.moveTo(x,y); else ctx.lineTo(x,y);
    }
    ctx.stroke();
  }

  // Session-Akkumulatoren
  let sessionStart = null;
  let lastMs = null;
  let kjoule = 0;     // mechanische Arbeit
  let modSec = 0, vigSec = 0;  // WHO Minuten
  let distStart = null;

  function fmtDuration(s){
    s = Math.max(0, s|0);
    const h = (s/3600)|0, m=((s%3600)/60)|0, ss=s%60;
    return (h?h+':':'') + (h?String(m).padStart(2,'0'):m) + ':' + String(ss).padStart(2,'0');
  }

  function setZone(ratio, power){
    ZONES.forEach(z => $('z-'+z.n).classList.remove('active'));
    ZONES.forEach(z => { const el = $('zones-'+z.n); if (el) el.classList.remove('active'); });
    if (power <= 0) {
      $('z-name').textContent = 'Ruhe';
      $('z-range').textContent = '';
      $('z-hint').textContent  = 'Trete an — Zone wird sichtbar, sobald Watt > 0.';
      return null;
    }
    let z = ZONES[0];
    for (const zz of ZONES) if (ratio >= zz.lo && ratio <= zz.hi) { z = zz; break; }
    const el = $('zones-'+z.n); if (el) el.classList.add('active');
    $('z-name').textContent = 'Z' + z.n + ' — ' + z.name;
    $('z-range').textContent = (z.lo*100|0) + '–' + (z.hi >= 10 ? '∞' : (z.hi*100|0)) + ' % FTP';
    $('z-hint').textContent = z.hint;
    return z;
  }

  function setHrZone(bpm){
    HRZ.forEach(z => { const el = $('hr-zones-'+z.n); if (el) el.classList.remove('active'); });
    const hrmax = Math.max(100, 220 - age);
    if (bpm <= 0) {
      $('v-hr-zone-name').textContent = 'warte auf Sensor';
      $('v-hr-pct').textContent = '';
      $('v-hr-hint').textContent = 'Workout → "HF übertragen" auf der Watch, oder beliebigen BLE-Pulsgurt anlegen.';
      return;
    }
    const ratio = bpm / hrmax;
    let z = HRZ[0];
    for (const zz of HRZ) if (ratio >= zz.lo && ratio < zz.hi) { z = zz; break; }
    const el = $('hr-zones-'+z.n); if (el) el.classList.add('active');
    $('v-hr-zone-name').textContent = 'Z' + z.n + ' — ' + z.name;
    $('v-hr-pct').textContent = (ratio*100|0) + ' % HRmax (' + hrmax + ')';
    $('v-hr-hint').textContent = 'HRmax ' + hrmax + ' bpm (220 − Alter).';
  }

  function metFromPower(p){
    if (mass <= 0) return 0;
    return (1.8*p/mass + 7.0) / 3.5;
  }
  function metLabel(m){
    if (m < 3) return ['Leicht',  'unterhalb WHO-Zählgrenze'];
    if (m < 6) return ['Moderat', 'zählt zu 150 Min / Woche'];
    return ['Intensiv', 'zählt doppelt zum WHO-Ziel'];
  }

  function render(d){
    // Dots
    $('dot-bike').classList.toggle('on', !!d.link);
    $('dot-apple').classList.toggle('on', !!d.apple);
    $('dot-hr').classList.toggle('on', !!d.hrlink);

    // Hero power
    const pw = +d.pw || 0;
    const ratio = ftp > 0 ? pw/ftp : 0;
    $('v-pw').innerHTML = pw + '<span class="unit">W</span>';
    $('v-pw').classList.toggle('active', pw > 0);
    $('pct').textContent = (ratio*100|0) + ' % FTP';
    $('v-pw-zone').textContent = ftp + ' W FTP · ' + mass + ' kg';
    $('ftp-label').textContent = 'FTP ' + ftp + ' W';

    // KPIs
    $('v-rpm').textContent = d.rpm || 0;
    $('v-spd').textContent = (typeof d.spd === 'number' ? d.spd : 0).toFixed(1);

    // Zone
    setZone(ratio, pw);

    // History + Chart
    hist.push(pw);
    if (hist.length > BUF) hist.shift();
    drawChart();

    // Session-Akkumulatoren
    const now = performance.now();
    if (sessionStart === null) sessionStart = now;
    if (distStart === null) distStart = d.dst || 0;
    if (lastMs !== null) {
      const dt = Math.min(5, (now - lastMs)/1000);
      kjoule += pw * dt / 1000;
      const met = metFromPower(pw);
      if (met >= 6)      vigSec += dt;
      else if (met >= 3) modSec += dt;
    }
    lastMs = now;

    // Footer-Werte
    $('v-dur').textContent = fmtDuration((now - sessionStart)/1000);
    $('v-dist').textContent = (((d.dst||0) - distStart)/1000).toFixed(2);
    const kcal = kjoule / 0.22 / 4.184;
    $('v-kcal').textContent = kcal.toFixed(0);

    // MET
    const met = metFromPower(pw);
    const [lab, why] = metLabel(met);
    $('v-met').textContent = met.toFixed(1);
    $('v-met-cat').textContent = lab;
    $('v-met-hint').textContent = why;

    // HR
    const bpm = +d.hr || 0;
    $('v-hr').textContent = bpm > 0 ? bpm : '—';
    setHrZone(bpm);
  }

  // SSE
  const es = new EventSource('/events');
  es.addEventListener('m', e => {
    try { render(JSON.parse(e.data)); } catch(_){}
  });
  es.addEventListener('error', () => {
    $('dot-bike').classList.remove('on');
    $('dot-apple').classList.remove('on');
  });
  // Netzwerkstatus alle 5s
  async function pollStatus(){
    try {
      const r = await fetch('/status', {cache:'no-store'});
      const s = await r.json();
      if (s.staConnected) {
        $('net-mode').textContent = 'HYBRID (AP + WLAN)';
        $('net-info').innerHTML = 'Im Heim-WLAN <b>' + s.staSsid + '</b> als '
          + s.staIp + ' · RSSI ' + s.rssi + ' dBm · AP-Fallback ' + s.apIp;
        $('foot-endpoint').textContent = s.staIp + ' / MRKBridge.local';
      } else {
        $('net-mode').textContent = 'Nur AP-Mode';
        $('net-info').innerHTML = 'Offener Hotspot <b>' + s.ap + '</b> auf '
          + s.apIp + '. Im Feld unten Heim-WLAN konfigurieren für parallel Internet.';
        $('foot-endpoint').textContent = s.apIp;
      }
    } catch(_){}
  }
  setInterval(pollStatus, 5000); pollStatus();

  // WiFi-Setup-Button
  $('btn-wifi').addEventListener('click', async () => {
    const ssid = $('in-ssid').value.trim();
    const pw = $('in-pw').value;
    const msg = $('wifi-msg');
    if (!ssid && !confirm('Leeres Feld: gespeichertes WLAN wirklich vergessen?')) return;
    msg.textContent = 'Speichere...';
    try {
      const body = 'ssid=' + encodeURIComponent(ssid) + '&pw=' + encodeURIComponent(pw);
      const r = await fetch('/wifi', {method:'POST', body,
        headers:{'Content-Type':'application/x-www-form-urlencoded'}});
      const j = await r.json();
      msg.textContent = j.msg + '. Nach Reboot: neu verbinden oder MRKBridge.local aufrufen.';
    } catch(e){ msg.textContent = 'Fehler: ' + e; }
  });

  // Scan-Debug: alle 3s /scan fetchen und Liste rendern
  async function pollScan(){
    try {
      const r = await fetch('/scan', {cache:'no-store'});
      const arr = await r.json();
      arr.sort((a,b) => (b.hr - a.hr) || (b.rssi - a.rssi));
      $('scan-count').textContent = arr.length + ' Geräte in Sichtweite';
      const list = $('scan-list');
      list.innerHTML = '';
      if (arr.length === 0) {
        list.innerHTML = '<div style="color:var(--muted)">—</div>';
      }
      for (const d of arr) {
        const row = document.createElement('div');
        const nm = d.name || '(ohne Name)';
        const rs = d.rssi + ' dBm';
        const hr = d.hr ? '<span style="color:var(--magenta);font-weight:600">♥ HR</span>  ' : '';
        row.innerHTML = hr + '<span style="color:var(--fg)">' + nm + '</span>  '
                        + '<span style="color:var(--muted)">' + d.addr + '  ' + rs + '</span>';
        list.appendChild(row);
      }
    } catch(_){}
  }
  setInterval(pollScan, 3000); pollScan();
})();
</script>
</body>
</html>
)RAW";

}  // namespace web
