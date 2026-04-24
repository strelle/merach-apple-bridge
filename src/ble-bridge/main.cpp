// Merach-to-Apple-Bridge.
//
// Central-Rolle: verbindet sich mit MRK-S26, sendet YULU-Magic-Init, haelt
// per Keep-alive wach, parst FTMS Indoor Bike Data (0x2ad2).
//
// Peripheral-Rolle: exponiert die ermittelten Werte als Standard-Profile, die
// Apple Watch / Apple Fitness nativ erkennen:
//   - CSC (0x1816): Wheel & Crank Revolutions -> Indoor Cycling Workout
//   - CPS (0x1818): Instantaneous Power       -> Watt in der Watch
//
// Beide Rollen laufen gleichzeitig auf dem einen ESP32.

#include <Arduino.h>
#include <NimBLEDevice.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#include "web.h"

// ================= Konfiguration =================

static constexpr const char *TARGET_NAME_PREFIX = "MRK";
static constexpr const char *BRIDGE_NAME        = "MRK Bridge";
static constexpr uint16_t    WHEEL_CIRC_MM      = 2100;  // Indoor-Bike Standard
static constexpr uint16_t    APPEARANCE_CYCLING_BIKE = 0x0484;
static constexpr uint32_t    SCAN_DURATION_S    = 15;
static constexpr uint32_t    CONN_RETRY_MS      = 3000;
static constexpr uint32_t    NOTIFY_INTERVAL_MS = 500;
static constexpr uint32_t    KEEPALIVE_INTERVAL_MS = 2000;

// ================= Central-State (-> Merach) =================

static NimBLEAddress               g_target;
static bool                        g_targetFound   = false;
static NimBLEClient               *g_client        = nullptr;
static NimBLERemoteCharacteristic *g_merachWrite   = nullptr;    // 0xfff2
static NimBLERemoteCharacteristic *g_merachBike    = nullptr;    // 0x2ad2
static uint32_t                    g_lastKeepalive = 0;
static uint8_t                     g_keepaliveIdx  = 0;

// ================= Metrics aus FTMS =================

static uint16_t g_cadence_rpm     = 0;
static uint32_t g_distance_m      = 0;
static uint16_t g_resistance      = 1;
static int16_t  g_power_w         = 0;
static uint16_t g_speed_kmh_x100  = 0;

// ================= Heart-Rate-Client (optional) =================
//
// Scannt nach BLE-Peripherals mit Standard-HR-Service (0x180D) und verbindet
// sich zusaetzlich als zweiter Central. Funktioniert mit jedem BLE-HR-Sensor —
// inkl. Apple Watch wenn "HF uebertragen" im Workout aktiviert ist.
//
// Der ESP32 haelt damit bis zu drei BLE-Links gleichzeitig:
//   - Central #1: Merach (Bike-Daten lesen)
//   - Central #2: HR-Sensor (Puls lesen)     <- optional
//   - Peripheral: Apple Watch (CSC+CPS senden)

static NimBLEAddress               g_hrAddr;
static bool                        g_hrTargetFound = false;
static NimBLEClient               *g_hrClient      = nullptr;
static bool                        g_hrLinked      = false;
static uint8_t                     g_heart_rate_bpm = 0;
static uint32_t                    g_lastHrUpdateMs = 0;
static uint32_t                    g_lastHrScanMs   = 0;

// Kumulative Counter fuer CSC (Crank + Wheel)
static float    g_crankRevsAcc    = 0;
static float    g_wheelRevsAcc    = 0;
static uint16_t g_cumCrankRevs    = 0;
static uint32_t g_cumWheelRevs    = 0;
static uint16_t g_lastCrankEvent1024 = 0;
static uint16_t g_lastWheelEvent1024 = 0;
static uint32_t g_lastDerivedUpdateMs = 0;

// ================= Peripheral-State (-> Apple Watch) =================

static NimBLEServer         *g_server  = nullptr;
static NimBLECharacteristic *g_cscMeas = nullptr;  // 0x2A5B
static NimBLECharacteristic *g_cpsMeas = nullptr;  // 0x2A63
static bool                  g_centralLinked = false;
static uint32_t              g_lastNotifyMs  = 0;

// ================= Hex-Dump =================

static void hexDump(const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        if (i) Serial.print(' ');
        if (data[i] < 0x10) Serial.print('0');
        Serial.print(data[i], HEX);
    }
}

// ================= FTMS Indoor Bike Data Parser =================
//
// Reihenfolge-Rechnung gemaess Bluetooth SIG GATT Supplement.
// Wir brauchen: Speed, Cadence, Distance, Resistance, Power.

static void parseIndoorBikeData(const uint8_t *d, size_t n) {
    if (n < 2) return;
    uint16_t flags = (uint16_t)d[0] | ((uint16_t)d[1] << 8);
    size_t   i     = 2;
    auto need = [&](size_t k){ return i + k <= n; };

    // Bit 0: More Data (inverted: 0 = Inst. Speed present)
    if (!(flags & 0x0001)) {
        if (!need(2)) return;
        g_speed_kmh_x100 = d[i] | (d[i+1] << 8);
        i += 2;
    }
    if (flags & 0x0002) { if (!need(2)) return; i += 2; }           // Avg Speed
    if (flags & 0x0004) {                                           // Cadence
        if (!need(2)) return;
        uint16_t raw = d[i] | (d[i+1] << 8);
        g_cadence_rpm = raw / 2;
        i += 2;
    }
    if (flags & 0x0008) { if (!need(2)) return; i += 2; }           // Avg Cadence
    if (flags & 0x0010) {                                           // Total Distance
        if (!need(3)) return;
        g_distance_m = d[i] | (d[i+1] << 8) | (d[i+2] << 16);
        i += 3;
    }
    if (flags & 0x0020) {                                           // Resistance
        if (!need(2)) return;
        g_resistance = d[i] | (d[i+1] << 8);
        i += 2;
    }
    if (flags & 0x0040) {                                           // Inst. Power
        if (!need(2)) return;
        g_power_w = (int16_t)(d[i] | (d[i+1] << 8));
        i += 2;
    }
    // wir ignorieren Avg Power, Energy, HR, METs, Elapsed Time, Remaining Time
}

// ================= CSC/Wheel-Counter aus Metrics ableiten =================

static void updateDerivedCounters() {
    uint32_t now = millis();
    if (g_lastDerivedUpdateMs == 0) { g_lastDerivedUpdateMs = now; return; }
    float dt_s = (now - g_lastDerivedUpdateMs) / 1000.0f;
    g_lastDerivedUpdateMs = now;

    // Crank: rpm -> revs
    if (g_cadence_rpm > 0) {
        g_crankRevsAcc += (g_cadence_rpm / 60.0f) * dt_s;
        uint16_t newCum = (uint16_t)g_crankRevsAcc;
        if (newCum != g_cumCrankRevs) {
            g_cumCrankRevs = newCum;
            g_lastCrankEvent1024 = (uint16_t)((now * 1024UL / 1000UL) & 0xFFFF);
        }
    }
    // Wheel: km/h -> m/s -> revs via Umfang
    if (g_speed_kmh_x100 > 0) {
        float mps = (g_speed_kmh_x100 / 100.0f) / 3.6f;
        g_wheelRevsAcc += (mps / (WHEEL_CIRC_MM / 1000.0f)) * dt_s;
        uint32_t newCum = (uint32_t)g_wheelRevsAcc;
        if (newCum != g_cumWheelRevs) {
            g_cumWheelRevs = newCum;
            g_lastWheelEvent1024 = (uint16_t)((now * 1024UL / 1000UL) & 0xFFFF);
        }
    }
}

// ================= Peripheral Notifications senden =================

static void sendCscMeasurement() {
    if (!g_cscMeas) return;
    uint8_t buf[11];
    buf[0]  = 0x03;  // Flags: Wheel + Crank Revolution Data Present
    buf[1]  =  g_cumWheelRevs        & 0xFF;
    buf[2]  = (g_cumWheelRevs >> 8)  & 0xFF;
    buf[3]  = (g_cumWheelRevs >> 16) & 0xFF;
    buf[4]  = (g_cumWheelRevs >> 24) & 0xFF;
    buf[5]  =  g_lastWheelEvent1024        & 0xFF;
    buf[6]  = (g_lastWheelEvent1024 >> 8)  & 0xFF;
    buf[7]  =  g_cumCrankRevs        & 0xFF;
    buf[8]  = (g_cumCrankRevs >> 8)  & 0xFF;
    buf[9]  =  g_lastCrankEvent1024        & 0xFF;
    buf[10] = (g_lastCrankEvent1024 >> 8)  & 0xFF;
    g_cscMeas->setValue(buf, sizeof(buf));
    g_cscMeas->notify();
}

static void sendCpsMeasurement() {
    if (!g_cpsMeas) return;
    uint8_t buf[4];
    buf[0] = 0x00;                       // Flags low   (keine optionalen Felder)
    buf[1] = 0x00;                       // Flags high
    buf[2] =  (uint16_t)g_power_w        & 0xFF;
    buf[3] = ((uint16_t)g_power_w >> 8)  & 0xFF;
    g_cpsMeas->setValue(buf, sizeof(buf));
    g_cpsMeas->notify();
}

// ================= Central: Notification vom Merach =================

static void onMerachNotify(NimBLERemoteCharacteristic *ch, uint8_t *data,
                           size_t len, bool isNotify) {
    uint16_t uuid16 = ch->getUUID().getNative()->u16.value;
    if (uuid16 == 0x2AD2) {
        parseIndoorBikeData(data, len);
    }
    // 0xfff1 (prop) wird ignoriert, Daten kommen via FTMS
}

// ================= Scan-Debug fuer HR (letzte 10 interessante Advs) =================
//
// Damit der User im Dashboard sieht, ob der ESP32 ueberhaupt BLE-Devices in
// Reichweite wahrnimmt. Hilft zu diagnostizieren ob "HF uebertragen" auf
// der Watch aktiv ist.
struct ScanEcho { char name[24]; char addr[18]; int8_t rssi; bool hasHr; uint32_t lastSeen; };
static constexpr size_t SCAN_ECHO_MAX = 32;        // mehr Platz — grosse Wohnung, viele BLE-Geraete
static ScanEcho g_scanEcho[SCAN_ECHO_MAX] = {};
static size_t   g_scanEchoCnt = 0;

static void scanEchoPut(const std::string &name, const std::string &addr,
                        int8_t rssi, bool hasHr) {
    // Ignoriere stille, unbenannte, schwach empfangene Devices (sonst scrollt es zu)
    if (!hasHr && (name.empty() || rssi < -90)) return;
    uint32_t now = millis();
    // Update existing?
    for (size_t i = 0; i < g_scanEchoCnt; i++) {
        if (strncmp(g_scanEcho[i].addr, addr.c_str(), 18) == 0) {
            g_scanEcho[i].rssi = rssi;
            g_scanEcho[i].lastSeen = now;
            g_scanEcho[i].hasHr = hasHr || g_scanEcho[i].hasHr;
            return;
        }
    }
    // Neu einfuegen: wenn voll, den aeltesten Nicht-HR-Eintrag ersetzen
    size_t idx;
    if (g_scanEchoCnt < SCAN_ECHO_MAX) {
        idx = g_scanEchoCnt++;
    } else {
        idx = 0;
        uint32_t oldest = now;
        for (size_t i = 0; i < g_scanEchoCnt; i++) {
            if (g_scanEcho[i].hasHr) continue;         // HR-Geraete nie evictieren
            if (g_scanEcho[i].lastSeen < oldest) {
                oldest = g_scanEcho[i].lastSeen;
                idx = i;
            }
        }
    }
    strncpy(g_scanEcho[idx].name, name.c_str(), sizeof(g_scanEcho[idx].name)-1);
    g_scanEcho[idx].name[sizeof(g_scanEcho[idx].name)-1] = 0;
    strncpy(g_scanEcho[idx].addr, addr.c_str(), sizeof(g_scanEcho[idx].addr)-1);
    g_scanEcho[idx].addr[sizeof(g_scanEcho[idx].addr)-1] = 0;
    g_scanEcho[idx].rssi = rssi;
    g_scanEcho[idx].hasHr = hasHr;
    g_scanEcho[idx].lastSeen = now;
}

// Aufgerufen vom Webserver (/scan Endpoint). Gibt den Scan-Echo-Buffer als
// JSON zurueck — so kann der User im Dashboard sehen was in der Naehe ist.
String scanEchoJson() {
    String out = "[";
    uint32_t now = millis();
    bool first = true;
    for (size_t i = 0; i < g_scanEchoCnt; i++) {
        ScanEcho &e = g_scanEcho[i];
        uint32_t age = now - e.lastSeen;
        if (age > 30000) continue;                    // > 30 s alt: weglassen
        if (!first) out += ',';
        first = false;
        out += "{\"name\":\"";
        for (const char *p = e.name; *p; p++) {
            if (*p == '"' || *p == '\\') out += '\\';
            if ((uint8_t)*p >= 0x20) out += *p;
        }
        out += "\",\"addr\":\""; out += e.addr;
        out += "\",\"rssi\":";   out += (int)e.rssi;
        out += ",\"hr\":";       out += (e.hasHr ? "true" : "false");
        out += ",\"age\":";      out += (long)age;
        out += '}';
    }
    out += ']';
    return out;
}

// ================= HR-Sensor: parse 0x2A37 =================
//
// Format laut Bluetooth GATT Spec "Heart Rate Measurement":
//   byte 0: flags
//     bit 0 = HR Value Format (0 = uint8, 1 = uint16)
//     bit 1-2 = Sensor Contact Status
//     bit 3 = Energy Expended Present
//     bit 4 = RR-Interval Present
//   byte 1..: HR value (uint8 oder uint16 LE)
static void onHrNotify(NimBLERemoteCharacteristic *, uint8_t *data,
                       size_t len, bool) {
    if (len < 2) return;
    uint8_t flags = data[0];
    uint16_t bpm;
    if (flags & 0x01) {
        if (len < 3) return;
        bpm = (uint16_t)data[1] | ((uint16_t)data[2] << 8);
    } else {
        bpm = data[1];
    }
    if (bpm > 0 && bpm < 250) {
        g_heart_rate_bpm = (uint8_t)bpm;
        g_lastHrUpdateMs = millis();
    }
}

static bool connectAndInitHrSensor() {
    // Sicher sein dass Scan aus ist — sonst streiten Scan und Connect um den
    // BLE-Controller, beides schlaegt fehl.
    auto *sc = NimBLEDevice::getScan();
    if (sc->isScanning()) sc->stop();
    delay(50);

    if (g_hrClient) NimBLEDevice::deleteClient(g_hrClient);
    g_hrClient = NimBLEDevice::createClient();
    // Konservative Connection-Params: min/max interval, latency, timeout (4 s)
    g_hrClient->setConnectionParams(12, 24, 0, 400);
    g_hrClient->setConnectTimeout(6);
    Serial.printf("Connect zu HR-Sensor %s ... ", g_hrAddr.toString().c_str());
    if (!g_hrClient->connect(g_hrAddr)) {
        Serial.println("FAIL");
        return false;
    }
    auto *svc = g_hrClient->getService(NimBLEUUID((uint16_t)0x180D));
    if (!svc) { Serial.println("kein HR-Service"); return false; }
    auto *ch = svc->getCharacteristic(NimBLEUUID((uint16_t)0x2A37));
    if (!ch || !ch->canNotify()) { Serial.println("kein 0x2A37"); return false; }
    if (!ch->subscribe(true, onHrNotify)) {
        Serial.println("subscribe FAIL"); return false;
    }
    Serial.println("OK — HR-Stream aktiv");
    g_hrLinked = true;
    return true;
}

// ================= Central: Scan-Callback =================

class ScanCB : public NimBLEAdvertisedDeviceCallbacks {
    void onResult(NimBLEAdvertisedDevice *dev) override {
        std::string name = dev->getName();
        if (!g_targetFound && name.rfind(TARGET_NAME_PREFIX, 0) == 0) {
            g_target = dev->getAddress();
            g_targetFound = true;
            Serial.printf(">>> Merach gefunden: %s (%s)\n",
                          name.c_str(), g_target.toString().c_str());
            NimBLEDevice::getScan()->stop();
            return;
        }
        // Parallel: nach HR-Peripheral Ausschau halten (Standard-Service 0x180D)
        bool hasHr = false;
        for (int i = 0; i < dev->getServiceUUIDCount(); i++) {
            if (dev->getServiceUUID(i).equals(NimBLEUUID((uint16_t)0x180D))) {
                hasHr = true;
                break;
            }
        }
        // Scan-Echo fuer Dashboard-Debug merken (Name, MAC, RSSI, HR-Flag)
        scanEchoPut(name, dev->getAddress().toString(), dev->getRSSI(), hasHr);

        if (hasHr && !g_hrTargetFound && !g_hrLinked) {
            g_hrAddr = dev->getAddress();
            g_hrTargetFound = true;
            Serial.printf(">>> HR-Sensor gefunden: \"%s\" (%s) rssi=%d\n",
                          name.c_str(), g_hrAddr.toString().c_str(),
                          (int)dev->getRSSI());
            // Scan sofort stoppen — sonst kollidieren Scan und Connect-Versuch
            NimBLEDevice::getScan()->stop();
        }
    }
};

// ================= Central: Connect + Setup Merach =================

static bool connectAndInitMerach() {
    if (g_client) NimBLEDevice::deleteClient(g_client);
    g_client = NimBLEDevice::createClient();

    Serial.printf("Connect zu Merach %s ... ", g_target.toString().c_str());
    if (!g_client->connect(g_target)) {
        Serial.println("FAIL");
        return false;
    }
    Serial.printf("OK (MTU=%u)\n", g_client->getMTU());

    // FTMS-Service und Indoor Bike Data subscriben
    auto *ftms = g_client->getService(NimBLEUUID((uint16_t)0x1826));
    if (!ftms) { Serial.println("!! kein FTMS-Service"); return false; }
    g_merachBike = ftms->getCharacteristic(NimBLEUUID((uint16_t)0x2AD2));
    if (!g_merachBike || !g_merachBike->canNotify()) {
        Serial.println("!! kein 0x2AD2"); return false;
    }
    g_merachBike->subscribe(true, onMerachNotify);
    Serial.println("subscribed 0x2AD2 (Indoor Bike Data)");

    // Proprietaer 0xfff2 fuer Magic-Init + Keep-alive
    auto *fff0 = g_client->getService(NimBLEUUID((uint16_t)0xFFF0));
    if (!fff0) { Serial.println("!! kein 0xFFF0-Service"); return false; }
    g_merachWrite = fff0->getCharacteristic(NimBLEUUID((uint16_t)0xFFF2));
    if (!g_merachWrite || !g_merachWrite->canWrite()) {
        Serial.println("!! kein 0xFFF2"); return false;
    }

    // Auf FTMS Control Point den "Start"-Befehl noch schicken
    auto *cp = ftms->getCharacteristic(NimBLEUUID((uint16_t)0x2AD9));
    if (cp && cp->canWrite()) {
        uint8_t req[]   = { 0x00 };
        uint8_t start[] = { 0x07 };
        cp->writeValue(req,   1, true); delay(300);
        cp->writeValue(start, 1, true); delay(300);
    }

    // YULU Magic-Init (aus QZ fitplusbike.cpp extrahiert)
    uint8_t init[] = { 0xAA, 0x01, 0x00, 0x01, 0x55 };
    if (g_merachWrite->writeValue(init, sizeof(init), true)) {
        Serial.println("Magic-Init AA 01 00 01 55 gesendet");
    } else {
        Serial.println("Magic-Init FAIL");
    }

    g_lastKeepalive = millis();
    g_centralLinked = true;
    return true;
}

// ================= Central: Keep-alive (alle 2s) =================

static void merachKeepalive() {
    if (!g_merachWrite || !g_client || !g_client->isConnected()) return;
    if (millis() - g_lastKeepalive < KEEPALIVE_INTERVAL_MS) return;

    static const uint8_t A[] = { 0x02, 0x42, 0x42, 0x03 };
    static const uint8_t B[] = { 0x02, 0x43, 0x01, 0x42, 0x03 };
    const uint8_t *buf = (g_keepaliveIdx ^= 1) ? B : A;
    size_t         len = (buf == A) ? sizeof(A) : sizeof(B);
    g_merachWrite->writeValue(const_cast<uint8_t*>(buf), len, true);
    g_lastKeepalive = millis();
}

// ================= Peripheral Setup =================

class ServerCB : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *, ble_gap_conn_desc *) override {
        Serial.println("*** Apple-Client verbunden ***");
    }
    void onDisconnect(NimBLEServer *) override {
        Serial.println("*** Apple-Client getrennt, advertising neu ***");
        NimBLEDevice::startAdvertising();
    }
};

// GATT-Server + Advertising-Adverts aufbauen. Wird frueh in setup() aufgerufen,
// BEVOR der Scanner/Client lebt — sonst crasht NimBLE in ble_svc_gap_init.
// Das eigentliche Advertising-Start passiert erst, wenn die Merach-Verbindung
// etabliert ist (siehe startBridgeAdvertising()).
static void buildPeripheralGatt() {
    g_server = NimBLEDevice::createServer();
    g_server->setCallbacks(new ServerCB());

    // --- CSC Service (0x1816) ---
    auto *csc = g_server->createService(NimBLEUUID((uint16_t)0x1816));
    g_cscMeas = csc->createCharacteristic(NimBLEUUID((uint16_t)0x2A5B),
                                          NIMBLE_PROPERTY::NOTIFY);
    auto *cscFeat = csc->createCharacteristic(NimBLEUUID((uint16_t)0x2A5C),
                                              NIMBLE_PROPERTY::READ);
    uint16_t feat16 = 0x0003;
    cscFeat->setValue((uint8_t*)&feat16, 2);
    auto *cscLoc = csc->createCharacteristic(NimBLEUUID((uint16_t)0x2A5D),
                                             NIMBLE_PROPERTY::READ);
    uint8_t loc = 0x0C;
    cscLoc->setValue(&loc, 1);
    csc->start();

    // --- CPS Service (0x1818) ---
    auto *cps = g_server->createService(NimBLEUUID((uint16_t)0x1818));
    g_cpsMeas = cps->createCharacteristic(NimBLEUUID((uint16_t)0x2A63),
                                          NIMBLE_PROPERTY::NOTIFY);
    auto *cpsFeat = cps->createCharacteristic(NimBLEUUID((uint16_t)0x2A65),
                                              NIMBLE_PROPERTY::READ);
    uint32_t cpsFeat32 = 0x00000000;
    cpsFeat->setValue((uint8_t*)&cpsFeat32, 4);
    auto *cpsLoc = cps->createCharacteristic(NimBLEUUID((uint16_t)0x2A5D),
                                             NIMBLE_PROPERTY::READ);
    cpsLoc->setValue(&loc, 1);
    cps->start();

    // Advertising vorbereiten (nicht starten)
    auto *adv = NimBLEDevice::getAdvertising();
    adv->setAppearance(APPEARANCE_CYCLING_BIKE);
    adv->addServiceUUID(NimBLEUUID((uint16_t)0x1816));
    adv->addServiceUUID(NimBLEUUID((uint16_t)0x1818));
    adv->setScanResponse(true);
    adv->setMinPreferred(0x06);
    adv->setMaxPreferred(0x12);
}

static void startBridgeAdvertising() {
    NimBLEDevice::startAdvertising();
    Serial.printf("Peripheral advertising als \"%s\" (CSC + CPS)\n", BRIDGE_NAME);
}

// ================= Setup / Loop =================

void setup() {
    // Brownout-Detektor deaktivieren — Startup-Stromspitze bei gleichzeitigem
    // Hochfahren von BLE-Host + WiFi-AP ueberfordert manche USB-Ports.
    // Harmlos sobald der Chip stabil laeuft.
    WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);

    Serial.begin(115200);
    delay(500);
    Serial.println("\n=== Merach -> Apple BLE Bridge ===");

    NimBLEDevice::init(BRIDGE_NAME);
    NimBLEDevice::setPower(ESP_PWR_LVL_P9);
    NimBLEDevice::setMTU(247);

    // Server + Services aufbauen UND Advertising sofort starten — die Bridge
    // ist damit immer in den BT-Einstellungen sichtbar, unabhaengig vom Bike.
    // Echte Daten liefert sie natuerlich erst, wenn Merach connected ist.
    buildPeripheralGatt();
    startBridgeAdvertising();
    Serial.println("Bridge sichtbar. Suche parallel Merach...");

    // WiFi-AP + Captive Portal + Webserver starten
    web::begin();

    NimBLEScan *scan = NimBLEDevice::getScan();
    scan->setAdvertisedDeviceCallbacks(new ScanCB(), false);
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);
    // Nicht-blockierender Scan — laeuft weiter, bis g_targetFound in der
    // ScanCB gesetzt wird.
    scan->start(0, false);
}

// Scan-Restart fuer loop(): sollte seltener als die Notify-Schleife feuern.
static uint32_t g_lastScanKick = 0;

void loop() {
    uint32_t now = millis();

    // --- Merach-Management ---
    if (g_targetFound && !g_centralLinked) {
        // Scan stoppen und connect versuchen
        NimBLEDevice::getScan()->stop();
        if (!connectAndInitMerach()) {
            Serial.println("Merach-Connect fehlgeschlagen, Retry...");
            g_targetFound = false;
            NimBLEDevice::getScan()->start(0, false);
        }
    } else if (g_centralLinked && g_client && !g_client->isConnected()) {
        Serial.println("Merach-Link verloren, Scan neu starten...");
        g_centralLinked = false;
        g_targetFound   = false;
        g_merachWrite   = nullptr;
        g_merachBike    = nullptr;
        NimBLEDevice::getScan()->start(0, false);
    } else if (!g_targetFound && now - g_lastScanKick > 20000) {
        // Falls der Scan aus irgendeinem Grund gestoppt haette: periodisch kicken
        g_lastScanKick = now;
        auto *scan = NimBLEDevice::getScan();
        if (!scan->isScanning()) {
            scan->start(0, false);
        }
    }

    if (g_centralLinked) {
        merachKeepalive();
    }

    // --- HR-Sensor-Management (optional) ---
    if (g_hrTargetFound && !g_hrLinked) {
        if (!connectAndInitHrSensor()) {
            g_hrTargetFound = false;           // Retry via naechsten Scan
        }
    } else if (g_hrLinked && g_hrClient && !g_hrClient->isConnected()) {
        Serial.println("HR-Link verloren");
        g_hrLinked = false;
        g_hrTargetFound = false;
        g_heart_rate_bpm = 0;
    }
    // Aggressiv scannen bis ein HR-Sensor gefunden ist. Der ESP32 scannt
    // 8 s, pausiert 4 s (um BLE-Connections stabil zu halten), dann wieder
    // — das ergibt ~67 % Scan-Zeit, genug um Apple-Watch-HR-Advertisements
    // zuverlaessig zu fangen (Watch advertised typ. alle 200 ms).
    if (!g_hrLinked && now - g_lastHrScanMs > 12000) {
        g_lastHrScanMs = now;
        auto *scan = NimBLEDevice::getScan();
        if (!scan->isScanning()) {
            scan->start(8, false);
        }
    }
    // HR-Timeout: wenn >15s kein Update, Wert auf 0 setzen
    if (g_lastHrUpdateMs && now - g_lastHrUpdateMs > 15000) {
        g_heart_rate_bpm = 0;
    }

    updateDerivedCounters();
    web::loop();                           // DNS-Requests fuer Captive Portal

    // Notifications IMMER senden — auch mit 0-Werten, damit Apple Watch
    // die Verbindung nicht wegen "keine Daten" killt.
    if (now - g_lastNotifyMs >= NOTIFY_INTERVAL_MS) {
        g_lastNotifyMs = now;
        sendCscMeasurement();
        sendCpsMeasurement();
        // Telemetrie als JSON-Line — maschinenlesbar fuer die Desktop-App,
        // aber auch menschlich lesbar. Pro Tick genau 1 Zeile.
        Serial.printf("{\"ts\":%lu,\"rpm\":%u,\"spd\":%u.%02u,\"pw\":%d,"
                      "\"dst\":%lu,\"res\":%u,\"wrev\":%lu,\"crev\":%u,"
                      "\"hr\":%u,\"link\":%d,\"apple\":%d,\"hrlink\":%d}\n",
                      (unsigned long)now,
                      g_cadence_rpm,
                      g_speed_kmh_x100/100, g_speed_kmh_x100%100,
                      g_power_w,
                      (unsigned long)g_distance_m, g_resistance,
                      (unsigned long)g_cumWheelRevs, g_cumCrankRevs,
                      g_heart_rate_bpm,
                      g_centralLinked ? 1 : 0,
                      (g_server && g_server->getConnectedCount() > 0) ? 1 : 0,
                      g_hrLinked ? 1 : 0);
        // Gleicher Payload geht per Server-Sent Events an alle Browser, die
        // gerade mit dem ESP32-Hotspot verbunden sind.
        web::broadcast((uint32_t)now, g_cadence_rpm, g_speed_kmh_x100,
                       g_power_w, g_distance_m, g_resistance,
                       g_cumWheelRevs, g_cumCrankRevs,
                       g_heart_rate_bpm,
                       g_centralLinked,
                       g_server && g_server->getConnectedCount() > 0,
                       g_hrLinked);
    }

    delay(20);
}
