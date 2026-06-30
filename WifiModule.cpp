#include "WifiModule.h"
#include <string>

namespace WifiModule {

void begin() {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.persistent(false);
}

bool connect(const char* ssid, const char* password, uint32_t timeoutMs) {
    if (!ssid || ssid[0] == '\0') {
        return false;
    }

    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid, password ? password : "");

    const uint8_t result = WiFi.waitForConnectResult(timeoutMs);
    return result == WL_CONNECTED;
}

void disconnect(bool eraseConfig) {
    WiFi.disconnect(eraseConfig);
}

int scan(std::vector<ScanResult>& networks, bool includeHidden) {
    networks.clear();

    const int count = WiFi.scanNetworks(false, includeHidden);
    if (count <= 0) {
        WiFi.scanDelete();
        return 0;
    }

    networks.reserve(static_cast<size_t>(count));

    for (int i = 0; i < count; ++i) {
        ScanResult result;
        result.ssid = std::string(WiFi.SSID(i).c_str());
        result.rssi = WiFi.RSSI(i);
        result.authMode = WiFi.encryptionType(i);
        result.secure = result.authMode != WIFI_AUTH_OPEN;
        networks.push_back(result);
    }

    WiFi.scanDelete();
    return count;
}

bool isConnected() {
    return WiFi.status() == WL_CONNECTED;
}

ConnectionStatus getStatus() {
    ConnectionStatus status;
    status.connected = isConnected();
    status.ssid = status.connected ? std::string(WiFi.SSID().c_str()) : std::string("-");
    status.ip = status.connected ? std::string(WiFi.localIP().toString().c_str()) : std::string("-");
    status.rssi = status.connected ? WiFi.RSSI() : -127;
    status.mode = modeToString(WiFi.getMode());
    return status;
}

std::string modeToString(wifi_mode_t mode) {
    switch (mode) {
        case WIFI_MODE_STA:
            return "STA";
        case WIFI_MODE_AP:
            return "AP";
        case WIFI_MODE_APSTA:
            return "APSTA";
        default:
            return "OFF";
    }
}

} // namespace WifiModule
