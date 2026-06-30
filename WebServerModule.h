#pragma once

#include <stdint.h>
#include <functional>

namespace WebServerModule {

// Callback invoked when NTP time is successfully synced (use to update RTC).
typedef std::function<void()> TimeSyncCallback;
void onTimeSynced(TimeSyncCallback cb);

// Start the web server in AP mode for WiFi configuration.
// If savedSsid/savedPassword are provided, attempts STA connection first.
// hostname sets the mDNS name, reachable as "<hostname>.local".
void begin(const char* apSsid = "Smartwatch-Setup",
           const char* apPassword = nullptr,
           const char* savedSsid = nullptr,
           const char* savedPassword = nullptr,
           const char* hostname = "smartwatch");

// Call in loop() — handles incoming HTTP clients (non-blocking).
// Also auto-shuts down AP after apTimeoutMs once STA is connected.
void handleClient();

// Returns true if the STA connection succeeded (either auto or via web UI).
bool isStaConnected();

// Stop AP mode (call after STA is confirmed connected and you want to save power).
void stopAP();

} // namespace WebServerModule
