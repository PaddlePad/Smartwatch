#pragma once

#include <stdint.h>
#include <string>
#include <time.h>

namespace TimeService {

void begin(
    const char* ntpServer = "pool.ntp.org",
    const char* timezone = "CET-1CEST-2,M3.5.0/02:00:00,M10.5.0/03:00:00"
);

bool sync(uint32_t timeoutSec = 10);
bool getLocalTime(tm& outTime);
std::string formatLocalTime(const char* format = "%Y-%m-%d %H:%M:%S");
time_t epoch();
bool isSynced();
time_t lastSyncEpoch();
unsigned long lastSyncMillis();

} // namespace TimeService
