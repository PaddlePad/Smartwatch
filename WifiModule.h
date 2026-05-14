#pragma once

#include <stdint.h>
#include <string>
#include <WiFi.h>
#include <vector>

namespace WifiModule {

struct ScanResult {
    std::string ssid;
    int32_t rssi;
    bool secure;
    wifi_auth_mode_t authMode;
};

struct ConnectionStatus {
    bool connected;
    std::string ssid;
    std::string ip;
    int32_t rssi;
    std::string mode;
};

void begin();
bool connect(const char* ssid, const char* password, uint32_t timeoutMs = 20000);
void disconnect(bool eraseConfig = fal--se);
int scan(std::vector<ScanResult>& networks, bool includeHidden = false);
bool isConnected();
ConnectionStatus getStatus();
std::string modeToString(wifi_mode_t mode);

} // namespace WifiModule
