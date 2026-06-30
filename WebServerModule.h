#pragma once

#include <stdint.h>

namespace WebServerModule {

// Start the web server in AP mode for WiFi configuration.
// If savedSsid/savedPassword are provided, attempts STA connection first.
void begin(const char* apSsid = "Smartwatch-Setup",
           const char* apPassword = nullptr,
           const char* savedSsid = nullptr,
           const char* savedPassword = nullptr);

// Call in loop() — handles incoming HTTP clients (non-blocking).
void handleClient();

// Returns true if the STA connection succeeded (either auto or via web UI).
bool isStaConnected();

// Stop AP mode (call after STA is confirmed connected and you want to save power).
void stopAP();

} // namespace WebServerModule
