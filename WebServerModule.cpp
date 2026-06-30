#include "WebServerModule.h"
#include "WifiModule.h"
#include "TimeService.h"

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <Preferences.h>

namespace {

WebServer server(80);
Preferences prefs;
bool g_apRunning = false;
bool g_staConnected = false;
bool g_fsReady = false;
bool g_mdnsRunning = false;
String g_hostname = "smartwatch";
unsigned long g_staConnectedMillis = 0;
static constexpr unsigned long AP_SHUTDOWN_DELAY_MS = 60000; // 60s after STA connects
WebServerModule::TimeSyncCallback g_timeSyncCb = nullptr;

// ─── Credential Storage ────────────────────────────────────────────────────────

void saveCredentials(const char* ssid, const char* password) {
    prefs.begin("wifi", false);
    prefs.putString("ssid", ssid);
    prefs.putString("pass", password);
    prefs.end();
}

bool loadCredentials(String& ssid, String& password) {
    prefs.begin("wifi", true);
    ssid = prefs.getString("ssid", "");
    password = prefs.getString("pass", "");
    prefs.end();
    return ssid.length() > 0;
}

// ─── mDNS ──────────────────────────────────────────────────────────────────────

// Start (or restart) the mDNS responder so the device is reachable at
// "<hostname>.local". Idempotent: ends any existing responder first.
void startMdns() {
    if (g_mdnsRunning) {
        MDNS.end();
        g_mdnsRunning = false;
    }

    if (MDNS.begin(g_hostname.c_str())) {
        MDNS.addService("http", "tcp", 80);
        g_mdnsRunning = true;
    }
}


// ─── JSON Helpers (no external library needed) ──────────────────────────────────

String escapeJson(const String& input) {
    String out;
    out.reserve(input.length() + 8);
    for (unsigned int i = 0; i < input.length(); i++) {
        char c = input[i];
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:   out += c;      break;
        }
    }
    return out;
}

// ─── Route Handlers ────────────────────────────────────────────────────────────

void handleRoot() {
    if (g_fsReady && LittleFS.exists("/index.html")) {
        File f = LittleFS.open("/index.html", "r");
        server.streamFile(f, "text/html");
        f.close();
    } else {
        server.send(200, "text/html",
            "<!DOCTYPE html><html><body>"
            "<h1>Smartwatch WiFi Setup</h1>"
            "<p>Filesystem not available. Upload data/ to LittleFS.</p>"
            "</body></html>");
    }
}

void handleStaticFile(const char* path, const char* contentType) {
    if (g_fsReady && LittleFS.exists(path)) {
        File f = LittleFS.open(path, "r");
        server.streamFile(f, contentType);
        f.close();
    } else {
        server.send(404, "text/plain", "File not found");
    }
}

void handleStyle()   { handleStaticFile("/style.css", "text/css"); }
void handleScripts() { handleStaticFile("/scripts.js", "application/javascript"); }

void handleWifiScan() {
    std::vector<WifiModule::ScanResult> networks;
    WifiModule::scan(networks);

    String json = "{\"networks\":[";
    for (size_t i = 0; i < networks.size(); i++) {
        if (i > 0) json += ",";
        json += "{\"ssid\":\"" + escapeJson(String(networks[i].ssid.c_str())) + "\"";
        json += ",\"rssi\":" + String(networks[i].rssi);
        json += ",\"security\":" + String(networks[i].secure ? "true" : "false");
        json += "}";
    }
    json += "]}";

    server.send(200, "application/json", json);
}

void handleWifiConnect() {
    if (!server.hasArg("plain")) {
        server.send(400, "application/json", "{\"success\":false,\"message\":\"No body\"}");
        return;
    }

    String body = server.arg("plain");

    // Minimal JSON parsing for {ssid, password, remember}
    String ssid = "";
    String password = "";
    bool remember = true;

    // Extract "ssid":"value"
    int idx = body.indexOf("\"ssid\"");
    if (idx >= 0) {
        int colon = body.indexOf(':', idx);
        int qStart = body.indexOf('"', colon + 1);
        int qEnd = body.indexOf('"', qStart + 1);
        if (qStart >= 0 && qEnd > qStart) {
            ssid = body.substring(qStart + 1, qEnd);
        }
    }

    // Extract "password":"value"
    idx = body.indexOf("\"password\"");
    if (idx >= 0) {
        int colon = body.indexOf(':', idx);
        int qStart = body.indexOf('"', colon + 1);
        int qEnd = body.indexOf('"', qStart + 1);
        if (qStart >= 0 && qEnd > qStart) {
            password = body.substring(qStart + 1, qEnd);
        }
    }

    // Extract "remember":true/false
    idx = body.indexOf("\"remember\"");
    if (idx >= 0) {
        remember = body.indexOf("false", idx) < 0;
    }

    if (ssid.length() == 0) {
        server.send(400, "application/json", "{\"success\":false,\"message\":\"SSID required\"}");
        return;
    }

    // Switch to AP+STA so we can connect while keeping the config page accessible
    WiFi.mode(WIFI_AP_STA);

    bool connected = WifiModule::connect(ssid.c_str(), password.c_str(), 15000);

    if (connected) {
        if (remember) {
            saveCredentials(ssid.c_str(), password.c_str());
        }
        g_staConnected = true;
        g_staConnectedMillis = millis();
        startMdns();

        // Trigger NTP sync now that we have internet
        TimeService::begin();
        if (TimeService::sync(5) && g_timeSyncCb) {
            g_timeSyncCb();
        }

        String ip = WiFi.localIP().toString();
        server.send(200, "application/json",
            "{\"success\":true,\"message\":\"Connected\",\"ip\":\"" + ip + "\"}");
    } else {
        // Revert to AP-only
        WiFi.mode(WIFI_AP);
        server.send(200, "application/json",
            "{\"success\":false,\"message\":\"Connection failed. Check password.\"}");
    }
}

void handleWifiStatus() {
    WifiModule::ConnectionStatus st = WifiModule::getStatus();

    String json = "{";
    json += "\"connected\":" + String(st.connected ? "true" : "false");
    json += ",\"ssid\":\"" + escapeJson(String(st.ssid.c_str())) + "\"";
    json += ",\"ip\":\"" + escapeJson(String(st.ip.c_str())) + "\"";
    json += ",\"rssi\":" + String(st.rssi);
    json += ",\"mode\":\"" + escapeJson(String(st.mode.c_str())) + "\"";
    json += "}";

    server.send(200, "application/json", json);
}

void handleNotFound() {
    server.send(404, "text/plain", "Not found");
}

} // anonymous namespace

namespace WebServerModule {

void begin(const char* apSsid, const char* apPassword,
           const char* savedSsid, const char* savedPassword,
           const char* hostname) {

    if (hostname && hostname[0] != '\0') {
        g_hostname = hostname;
    }

    // Mount filesystem for serving web files
    g_fsReady = LittleFS.begin(false);
    if (!g_fsReady) {
        // Try formatting on first use
        g_fsReady = LittleFS.begin(true);
    }

    // Try loading saved credentials if none provided
    String storedSsid, storedPass;
    if ((!savedSsid || savedSsid[0] == '\0') && loadCredentials(storedSsid, storedPass)) {
        savedSsid = storedSsid.c_str();
        savedPassword = storedPass.c_str();
    }

    // Attempt STA connection with saved credentials
    if (savedSsid && savedSsid[0] != '\0') {
        WiFi.mode(WIFI_STA);
        g_staConnected = WifiModule::connect(savedSsid, savedPassword, 10000);

        if (g_staConnected) {
            startMdns();
            TimeService::begin();
            if (TimeService::sync(5) && g_timeSyncCb) {
                g_timeSyncCb();
            }
            g_staConnectedMillis = millis();
        }
    }

    // Start AP for configuration (AP-only if STA failed, AP+STA if connected)
    if (g_staConnected) {
        WiFi.mode(WIFI_AP_STA);
    } else {
        WiFi.mode(WIFI_AP);
    }

    if (apPassword && apPassword[0] != '\0') {
        WiFi.softAP(apSsid, apPassword);
    } else {
        WiFi.softAP(apSsid);
    }
    g_apRunning = true;

    // Register routes
    server.on("/", HTTP_GET, handleRoot);
    server.on("/style.css", HTTP_GET, handleStyle);
    server.on("/scripts.js", HTTP_GET, handleScripts);
    server.on("/api/wifi/scan", HTTP_GET, handleWifiScan);
    server.on("/api/wifi/connect", HTTP_POST, handleWifiConnect);
    server.on("/api/wifi/status", HTTP_GET, handleWifiStatus);
    server.onNotFound(handleNotFound);

    server.begin();
}

void handleClient() {
    server.handleClient();

    // Auto-shutdown AP after delay once STA is connected (saves power)
    if (g_apRunning && g_staConnected && g_staConnectedMillis > 0) {
        if (millis() - g_staConnectedMillis > AP_SHUTDOWN_DELAY_MS) {
            stopAP();
        }
    }
}

bool isStaConnected() {
    g_staConnected = WifiModule::isConnected();
    return g_staConnected;
}

void stopAP() {
    if (g_apRunning) {
        WiFi.softAPdisconnect(true);
        if (g_staConnected) {
            WiFi.mode(WIFI_STA);
            startMdns(); // re-bind to the STA-only interface
        }
        g_apRunning = false;
    }
}

void onTimeSynced(TimeSyncCallback cb) {
    g_timeSyncCb = cb;
}

} // namespace WebServerModule
