// Phase 1+2 kombiniert: MERACH-Explorer
//
// Flow:
//   1. BLE-Scan, sucht Geraete deren Name mit TARGET_NAME_PREFIX beginnt
//   2. Connect + GATT-Discovery, dumpt alle Services/Characteristics
//   3. Abonniert jede Characteristic die Notify/Indicate kann
//   4. Loggt jedes eingehende Notification-Paket als Hex-Dump mit Zeitstempel
//
// Ziel-Output in den Serial-Monitor, der direkt in docs/ergometer-protokoll.md
// bzw. captures/ eingeklebt werden kann. Das Log enthaelt alles was die
// Bridge-Firmware spaeter wissen muss.

#include <Arduino.h>
#include <NimBLEDevice.h>

static constexpr const char *TARGET_NAME_PREFIX = "MRK";   // fallback filter
static constexpr uint32_t      SCAN_DURATION_S  = 15;
static constexpr uint32_t      CONN_RETRY_MS    = 3000;

static NimBLEAddress               g_target;
static bool                        g_targetFound   = false;
static NimBLEClient               *g_client        = nullptr;
static NimBLERemoteCharacteristic *g_merachWrite   = nullptr; // 0xfff2
static uint32_t                    g_lastKeepalive = 0;
static uint8_t                     g_keepaliveIdx  = 0;

// ---------- Utility ----------

static void hexDump(const uint8_t *data, size_t len, char sep = ' ') {
    for (size_t i = 0; i < len; i++) {
        if (i) Serial.print(sep);
        if (data[i] < 0x10) Serial.print('0');
        Serial.print(data[i], HEX);
    }
}

static const char *propStr(NimBLERemoteCharacteristic *ch) {
    static char buf[8];
    buf[0] = ch->canRead()     ? 'R' : '-';
    buf[1] = ch->canWrite()    ? 'W' : '-';
    buf[2] = ch->canWriteNoResponse() ? 'w' : '-';
    buf[3] = ch->canNotify()   ? 'N' : '-';
    buf[4] = ch->canIndicate() ? 'I' : '-';
    buf[5] = 0;
    return buf;
}

// ---------- Notification-Callback ----------

static void onNotify(NimBLERemoteCharacteristic *ch, uint8_t *data,
                     size_t len, bool isNotify) {
    uint32_t t = millis();
    Serial.printf("[%10lu ms] %-36s  %s  len=%2u  hex=",
                  t,
                  ch->getUUID().toString().c_str(),
                  isNotify ? "NOTIFY" : "INDICATE",
                  (unsigned)len);
    hexDump(data, len);
    Serial.println();
}

// ---------- Scan-Callback ----------

class ScanCB : public NimBLEAdvertisedDeviceCallbacks {
    void onResult(NimBLEAdvertisedDevice *dev) override {
        std::string name = dev->getName();
        Serial.printf("[ADV] %s  rssi=%d  name=\"%s\"",
                      dev->getAddress().toString().c_str(),
                      dev->getRSSI(), name.c_str());
        for (int i = 0; i < dev->getServiceUUIDCount(); i++) {
            Serial.printf("  svc=%s",
                          dev->getServiceUUID(i).toString().c_str());
        }
        Serial.println();

        if (!g_targetFound &&
            name.rfind(TARGET_NAME_PREFIX, 0) == 0) {
            g_target      = dev->getAddress();
            g_targetFound = true;
            Serial.printf(">>> Target gefunden: %s (%s)\n",
                          name.c_str(),
                          g_target.toString().c_str());
            NimBLEDevice::getScan()->stop();
        }
    }
};

// ---------- GATT-Enumeration + Subscribe ----------

static bool connectAndExplore() {
    if (g_client) NimBLEDevice::deleteClient(g_client);
    g_client = NimBLEDevice::createClient();

    Serial.printf("\n=== Connect zu %s ===\n", g_target.toString().c_str());
    if (!g_client->connect(g_target)) {
        Serial.println("CONNECT FAILED");
        return false;
    }
    // MTU wird in setup() via NimBLEDevice::setMTU() global auf 247 gesetzt,
    // die eigentliche Aushandlung passiert automatisch beim Connect.
    Serial.printf("connected, MTU=%u, RSSI=%d\n",
                  g_client->getMTU(), g_client->getRssi());

    auto *services = g_client->getServices(true);
    Serial.printf("\n=== Services (%u) ===\n", services->size());
    for (auto *svc : *services) {
        Serial.printf("SERVICE %s\n", svc->getUUID().toString().c_str());
        auto *chars = svc->getCharacteristics(true);
        for (auto *ch : *chars) {
            Serial.printf("  CHAR %s  props=%s  handle=0x%04x\n",
                          ch->getUUID().toString().c_str(),
                          propStr(ch),
                          ch->getHandle());

            // Readable Characteristics einmal lesen
            if (ch->canRead()) {
                std::string val = ch->readValue();
                Serial.printf("    READ len=%u hex=", (unsigned)val.size());
                hexDump((const uint8_t *)val.data(), val.size());
                // Wenn es aussieht wie ASCII, auch als Text ausgeben
                bool printable = val.size() > 0;
                for (unsigned char c : val) {
                    if (c < 0x20 || c > 0x7e) { printable = false; break; }
                }
                if (printable) {
                    Serial.printf("  text=\"%s\"", val.c_str());
                }
                Serial.println();
            }

            // Notify/Indicate abonnieren — Daten laufen dann in onNotify()
            if (ch->canNotify() || ch->canIndicate()) {
                bool ok = ch->subscribe(ch->canNotify(), onNotify);
                Serial.printf("    subscribe %s\n", ok ? "OK" : "FAIL");
            }
        }
    }
    // FTMS-Start-Sequenz: Control Point 0x2ad9 unter Service 0x1826
    // Ohne diese Sequenz bleibt Training Status auf 0x01 (Idle) und der
    // Bike sendet keine Indoor Bike Data (0x2ad2) Notifications.
    auto *ftms = g_client->getService(NimBLEUUID((uint16_t)0x1826));
    if (ftms) {
        auto *cp = ftms->getCharacteristic(NimBLEUUID((uint16_t)0x2ad9));
        if (cp && cp->canWrite()) {
            Serial.println("\n=== FTMS Control-Point Start-Sequenz ===");
            uint8_t req[]   = { 0x00 };              // Request Control
            bool ok1 = cp->writeValue(req, sizeof(req), true);
            Serial.printf("  0x2ad9 <- 00 (Request Control)     %s\n",
                          ok1 ? "OK" : "FAIL");
            delay(400);  // der Bike antwortet per Indicate auf 0x2ad9
            uint8_t start[] = { 0x07 };              // Start or Resume
            bool ok2 = cp->writeValue(start, sizeof(start), true);
            Serial.printf("  0x2ad9 <- 07 (Start or Resume)     %s\n",
                          ok2 ? "OK" : "FAIL");
            delay(400);
        } else {
            Serial.println("!! FTMS Control Point (0x2ad9) nicht gefunden/nicht schreibbar");
        }
    }

    // Merach-Init-Sequenz (aus qdomyos-zwift fitplusbike.cpp extrahiert):
    // 5-Byte Magic-Paket auf 0xfff2, dann der Bike beginnt zu streamen ueber 0xfff1.
    auto *svcFFF0 = g_client->getService(NimBLEUUID((uint16_t)0xfff0));
    if (svcFFF0) {
        g_merachWrite = svcFFF0->getCharacteristic(NimBLEUUID((uint16_t)0xfff2));
        if (g_merachWrite && g_merachWrite->canWrite()) {
            Serial.println("\n=== Merach-Init (aus QZ-Reverse-Engineering) ===");
            uint8_t init[] = { 0xAA, 0x01, 0x00, 0x01, 0x55 };
            bool ok = g_merachWrite->writeValue(init, sizeof(init), true);
            Serial.printf("  0xfff2 <- AA 01 00 01 55 (Magic Init)     %s\n",
                          ok ? "OK" : "FAIL");
            g_lastKeepalive = millis();
        } else {
            Serial.println("!! 0xfff2 nicht schreibbar, Merach-Init uebersprungen");
        }
    }

    Serial.println("\n=== Discovery fertig, warte auf Notifications ===");
    Serial.println("    (jetzt am Ergometer pedalieren!)\n");
    return true;
}

// Keep-alive: alle 2s abwechselnd einen No-Op an 0xfff2 senden.
// Ohne das scheinen die Frames nach einiger Zeit auszubleiben (wie bei QZ).
static void merachKeepalive() {
    if (!g_merachWrite || !g_client || !g_client->isConnected()) return;
    if (millis() - g_lastKeepalive < 2000) return;

    static const uint8_t noop_a[] = { 0x02, 0x42, 0x42, 0x03 };
    static const uint8_t noop_b[] = { 0x02, 0x43, 0x01, 0x42, 0x03 };

    const uint8_t *buf = (g_keepaliveIdx ^= 1) ? noop_b : noop_a;
    size_t         len = (buf == noop_a) ? sizeof(noop_a) : sizeof(noop_b);

    g_merachWrite->writeValue(const_cast<uint8_t*>(buf), len, true);
    g_lastKeepalive = millis();
}

// ---------- Arduino-Setup/Loop ----------

void setup() {
    Serial.begin(115200);
    delay(500);
    Serial.println("\n\n=== ESP32USBC BLE Explorer — Merach MRK-S26 ===");
    Serial.printf("Filter: Name beginnt mit \"%s\"\n", TARGET_NAME_PREFIX);

    NimBLEDevice::init("ESP32USBC-Explorer");
    NimBLEDevice::setPower(ESP_PWR_LVL_P9);
    NimBLEDevice::setMTU(247);  // default 23 ist zu klein fuer FTMS Indoor Bike Data

    NimBLEScan *scan = NimBLEDevice::getScan();
    scan->setAdvertisedDeviceCallbacks(new ScanCB(), false);
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);

    while (!g_targetFound) {
        Serial.printf("\nScan (%lus)...\n", SCAN_DURATION_S);
        scan->start(SCAN_DURATION_S, false);
        scan->clearResults();
        if (!g_targetFound) {
            Serial.println("Kein MRK-* gefunden. Ergometer eingeschaltet? "
                           "Hersteller-App geschlossen?");
            delay(CONN_RETRY_MS);
        }
    }

    while (!connectAndExplore()) {
        Serial.printf("Retry in %lums...\n", CONN_RETRY_MS);
        delay(CONN_RETRY_MS);
    }
}

void loop() {
    // Reconnect-Watchdog
    if (g_client && !g_client->isConnected()) {
        Serial.println("\n*** Verbindung verloren, versuche Reconnect ***");
        g_merachWrite = nullptr;
        if (connectAndExplore()) {
            Serial.println("Reconnected.");
        } else {
            delay(CONN_RETRY_MS);
        }
    }
    merachKeepalive();
    delay(250);
}
