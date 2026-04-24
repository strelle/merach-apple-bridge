// WiFi-AP + Captive Portal + Mini-Webserver fuer das Live-Dashboard.
//
// Aktiviert einen offenen WLAN-Hotspot "MRKBridge", faengt alle DNS-Anfragen
// ab (Captive Portal) und serviert ein einziges HTML-Dokument. Live-Werte
// gehen via Server-Sent Events an alle verbundenen Browser.
//
// Keine Persistenz, keine Authentifizierung — bewusst minimal.

#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <Preferences.h>

// Forward-Deklaration: Scan-Echo-JSON wird in main.cpp (global) gebaut.
extern String scanEchoJson();

namespace web {

static constexpr const char *AP_SSID      = "MRKBridge";
static constexpr const char *MDNS_NAME    = "MRKBridge";
static constexpr uint16_t    DNS_PORT     = 53;
static constexpr uint16_t    HTTP_PORT    = 80;

static AsyncWebServer   server(HTTP_PORT);
static AsyncEventSource events("/events");
static DNSServer        dns;

// Der Dashboard-HTML-Blob liegt in einer separaten Datei, damit die Main-Logik
// nicht durch ein 8-KB-String-Literal unlesbar wird.
extern const char DASHBOARD_HTML[] PROGMEM;

// Captive-Portal-Handler: diverse Pfade die iOS/Android pruefen, um auf
// "Internetzugang vorhanden?" zu antworten. Wir leiten immer auf / um —
// das triggert den Captive-Portal-Dialog und zeigt die Seite sofort an.
static void captiveRedirect(AsyncWebServerRequest *r) {
    r->redirect("/");
}

static String loadString(Preferences &p, const char *key) {
    return p.getString(key, "");
}

static void begin() {
    // AP immer aktiv (Fallback). Station zusaetzlich wenn SSID+PW in NVS.
    Preferences prefs;
    prefs.begin("wifi", true);
    String staSsid = loadString(prefs, "ssid");
    String staPass = loadString(prefs, "pw");
    prefs.end();

    WiFi.setSleep(false);                      // keine Schlafphasen -> BLE stabiler
    WiFi.setTxPower(WIFI_POWER_11dBm);         // Stromspitze reduzieren

    if (staSsid.length() > 0) {
        WiFi.mode(WIFI_AP_STA);
        WiFi.begin(staSsid.c_str(), staPass.c_str());
        Serial.printf("[web] STA: versuche \"%s\" ...\n", staSsid.c_str());
    } else {
        WiFi.mode(WIFI_AP);
    }

    bool ok = WiFi.softAP(AP_SSID, nullptr, 1, /*hidden*/false, /*max_conn*/4);
    if (!ok) {
        Serial.println("[web] softAP FAIL");
        return;
    }
    IPAddress apIP = WiFi.softAPIP();
    Serial.printf("[web] AP \"%s\" auf %s\n", AP_SSID, apIP.toString().c_str());

    if (MDNS.begin(MDNS_NAME)) {
        MDNS.addService("http", "tcp", HTTP_PORT);
        Serial.printf("[web] mDNS: http://%s.local/\n", MDNS_NAME);
    }

    // DNS: beantworte alles mit der ESP32-IP -> Captive Portal trigger
    dns.setErrorReplyCode(DNSReplyCode::NoError);
    dns.start(DNS_PORT, "*", apIP);

    // Bekannte Captive-Portal-Erkennungs-URLs -> alle redirecten auf /
    server.on("/generate_204",              HTTP_GET, captiveRedirect);  // Android
    server.on("/gen_204",                   HTTP_GET, captiveRedirect);  // Android (alt)
    server.on("/hotspot-detect.html",       HTTP_GET, captiveRedirect);  // iOS, macOS
    server.on("/library/test/success.html", HTTP_GET, captiveRedirect);  // iOS (alt)
    server.on("/connectivity-check.html",   HTTP_GET, captiveRedirect);  // Firefox
    server.on("/ncsi.txt",                  HTTP_GET, captiveRedirect);  // Windows
    server.on("/connecttest.txt",           HTTP_GET, captiveRedirect);  // Windows 10

    // Die eigentliche Seite — ein einziger Flash-Blob
    server.on("/", HTTP_GET, [](AsyncWebServerRequest *r) {
        auto *resp = r->beginResponse_P(200, "text/html; charset=utf-8",
                                        (const uint8_t *)DASHBOARD_HTML,
                                        strlen_P(DASHBOARD_HTML));
        resp->addHeader("Cache-Control", "no-cache");
        r->send(resp);
    });

    // Server-Sent-Events: Browser abonniert /events, bekommt Updates gepusht
    events.onConnect([](AsyncEventSourceClient *client) {
        client->send("hello", "boot", millis(), 2000);
    });
    server.addHandler(&events);

    // Debug: GET /scan -> JSON der zuletzt gesehenen BLE-Devices. Hilft dem
    // User zu sehen, ob die Apple Watch im HR-Broadcast-Modus sichtbar ist.
    // Die tatsaechliche Liste wird in main.cpp (globales ::scanEchoJson) gebaut.
    server.on("/scan", HTTP_GET, [](AsyncWebServerRequest *r) {
        r->send(200, "application/json", ::scanEchoJson());
    });

    // GET /status — aktueller Netzwerk-Status (Hybrid-Mode Info)
    server.on("/status", HTTP_GET, [](AsyncWebServerRequest *r) {
        String s = "{\"ap\":\"" + String(AP_SSID) + "\",\"apIp\":\""
                 + WiFi.softAPIP().toString() + "\",\"staConnected\":"
                 + (WiFi.status() == WL_CONNECTED ? "true" : "false")
                 + ",\"staSsid\":\"" + WiFi.SSID() + "\",\"staIp\":\""
                 + WiFi.localIP().toString() + "\",\"rssi\":"
                 + String(WiFi.RSSI()) + "}";
        r->send(200, "application/json", s);
    });

    // POST /wifi — SSID/Passwort in NVS speichern + Reboot
    // Body ist einfaches x-www-form-urlencoded: "ssid=...&pw=..."
    server.on("/wifi", HTTP_POST, [](AsyncWebServerRequest *r) {
        String ssid = r->hasParam("ssid", true) ? r->getParam("ssid", true)->value() : "";
        String pw   = r->hasParam("pw",   true) ? r->getParam("pw",   true)->value() : "";
        Preferences p; p.begin("wifi", false);
        if (ssid.length() == 0) {
            p.clear();
            r->send(200, "application/json",
                    "{\"ok\":true,\"msg\":\"WLAN entfernt, reboot in 2s\"}");
        } else {
            p.putString("ssid", ssid);
            p.putString("pw",   pw);
            r->send(200, "application/json",
                    "{\"ok\":true,\"msg\":\"gespeichert, reboot in 2s\"}");
        }
        p.end();
        // Async reboot nach 2 s (via Event-Timer)
        static AsyncWebServerRequest *rebootPending = nullptr; rebootPending = r;
        xTaskCreatePinnedToCore([](void*){ vTaskDelay(2000/portTICK_PERIOD_MS); ESP.restart(); },
                                "reboot", 2048, nullptr, 1, nullptr, 1);
    });

    // Alles andere -> Redirect auf Startseite (fuer Captive-Portal-Trigger)
    server.onNotFound([](AsyncWebServerRequest *r) { r->redirect("/"); });

    server.begin();
    Serial.println("[web] HTTP-Server bereit");
}

static void loop() {
    dns.processNextRequest();
}

// Vom Haupt-Loop regelmaessig aufrufbar: broadcastet die aktuelle Telemetrie
// an alle verbundenen Browser.
static void broadcast(uint32_t esp_ts_ms, uint16_t rpm, uint16_t spd_kmh_x100,
                      int16_t power_w, uint32_t distance_m, uint16_t resistance,
                      uint32_t wheel_revs, uint16_t crank_revs,
                      uint8_t heart_rate_bpm,
                      bool link_bike, bool link_apple, bool link_hr) {
    if (!events.count()) return;              // niemand lauscht -> Arbeit sparen
    char buf[300];
    int n = snprintf(buf, sizeof(buf),
                     "{\"ts\":%lu,\"rpm\":%u,\"spd\":%u.%02u,\"pw\":%d,"
                     "\"dst\":%lu,\"res\":%u,\"wrev\":%lu,\"crev\":%u,"
                     "\"hr\":%u,\"link\":%d,\"apple\":%d,\"hrlink\":%d}",
                     (unsigned long)esp_ts_ms, rpm,
                     spd_kmh_x100/100, spd_kmh_x100%100,
                     power_w, (unsigned long)distance_m, resistance,
                     (unsigned long)wheel_revs, crank_revs,
                     heart_rate_bpm,
                     link_bike ? 1 : 0, link_apple ? 1 : 0,
                     link_hr ? 1 : 0);
    if (n > 0) {
        events.send(buf, "m", millis());
    }
}

}  // namespace web
