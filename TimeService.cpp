#include "TimeService.h"
#include <Arduino.h>
#include <string>
#include "time.h"
#include "esp_sntp.h"

namespace {
const char* g_ntpServer = "pool.ntp.org";
const char* g_timezone = "CET-1CEST-2,M3.5.0/02:00:00,M10.5.0/03:00:00";

bool g_synced = false;
time_t g_lastSyncEpoch = 0;
unsigned long g_lastSyncMillis = 0;

constexpr int kMinValidYear = 2020;

unsigned long monotonicMillis() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    const unsigned long secMs = static_cast<unsigned long>(ts.tv_sec) * 1000UL;
    const unsigned long nsecMs = static_cast<unsigned long>(ts.tv_nsec / 1000000UL);
    return secMs + nsecMs;
}
}

namespace TimeService {

void begin(const char* ntpServer, const char* timezone) {
    if (ntpServer && ntpServer[0] != '\0') {
        g_ntpServer = ntpServer;
    }

    if (timezone && timezone[0] != '\0') {
        g_timezone = timezone;
    }

    configTzTime(g_timezone, g_ntpServer);
}

bool sync(uint32_t timeoutSec) {
    time_t now = time(nullptr);
    tm localTime{};
    const time_t start = now;

    do {
        now = time(nullptr);
        tm* p = localtime(&now);
        if (p != nullptr) {
            localTime = *p;
        }

        if ((localTime.tm_year + 1900) >= kMinValidYear) {
            break;
        }

        delay(1000);
    } while (static_cast<uint32_t>(time(nullptr) - start) <= timeoutSec);

    g_synced = (localTime.tm_year + 1900) >= kMinValidYear;
    if (g_synced) {
        g_lastSyncEpoch = now;
        g_lastSyncMillis = monotonicMillis();
    }

    return g_synced;
}

bool getLocalTime(tm& outTime) {
    time_t now = 0;
    time(&now);
    tm* p = localtime(&now);
    if (p == nullptr) {
        return false;
    }
    outTime = *p;
    return (outTime.tm_year + 1900) >= kMinValidYear;
}

std::string formatLocalTime(const char* format) {
    tm localTime{};
    if (!getLocalTime(localTime)) {
        return std::string("Time not synced");
    }

    char buffer[48];
    strftime(buffer, sizeof(buffer), format ? format : "%Y-%m-%d %H:%M:%S", &localTime);
    return std::string(buffer);
}

time_t epoch() {
    time_t now = 0;
    time(&now);
    return now;
}

bool isSynced() {
    return g_synced;
}

time_t lastSyncEpoch() {
    return g_lastSyncEpoch;
}

unsigned long lastSyncMillis() {
    return g_lastSyncMillis;
}

} // namespace TimeService
