---
name: esp32-timeservice
description: 'Work with the TimeService module for NTP time sync and timekeeping on the ESP32-S3 Smartwatch. Use when adding, debugging, or changing time/NTP/clock/timezone/RTC code, syncing time over WiFi, formatting local time, or persisting time to the PCF85063 RTC. Covers ESP32-S3 specifics: configTzTime/SNTP startup, POSIX TZ strings, DST, blocking sync, and internal vs battery-backed RTC.'
---

# ESP32-S3 TimeService

How to use the `TimeService` namespace (TimeService.h / TimeService.cpp) to get and keep accurate time on the Smartwatch.

## When to Use
- Adding or debugging NTP time sync over WiFi
- Formatting/displaying local time on the LVGL UI
- Setting or changing the timezone / DST behavior
- Persisting time to the external PCF85063 RTC so it survives power loss
- Diagnosing "time not synced" / wrong-time / stuck-at-1970 issues

## API (TimeService.h)

```cpp
namespace TimeService {
  void begin(const char* ntpServer = "pool.ntp.org",
             const char* timezone  = "CET-1CEST-2,M3.5.0/02:00:00,M10.5.0/03:00:00");
  bool sync(uint32_t timeoutSec = 10);            // blocks until valid or timeout
  bool getLocalTime(tm& outTime);                 // false if not yet synced
  std::string formatLocalTime(const char* fmt = "%Y-%m-%d %H:%M:%S");
  time_t epoch();
  bool isSynced();
  time_t lastSyncEpoch();
  unsigned long lastSyncMillis();                 // CLOCK_MONOTONIC based
}
```

## Standard Procedure

1. **Connect WiFi first.** NTP needs an active STA connection with internet. In this
   project, `WebServerModule` already calls `TimeService::begin()` + `sync()` after STA
   connects, so usually you do NOT call them yourself.
2. **`begin()` starts SNTP.** It stores the server/timezone and calls `configTzTime()`,
   which kicks off the background SNTP client. Calling `sync()` without `begin()` first
   means SNTP was never started and `sync()` will always time out.
3. **`sync(timeoutSec)`** polls until the year is >= 2020 or the timeout elapses. It is
   **blocking** (uses `delay()`); call it from `setup()` or a dedicated task — never from
   a tight UI/render loop.
4. **Read time** with `getLocalTime(tm&)` or `formatLocalTime(...)`. Both return a
   "not synced" sentinel until the first successful sync.

## ESP32-S3 Specialties (critical)

- **`configTzTime()` is mandatory.** It is the SNTP startup call. It lives in `begin()`.
  Without it, `time()` never advances past 1970 and `sync()` times out. This was the
  original bug in this repo.
- **2.4 GHz WiFi only.** The ESP32-S3 has no 5 GHz radio. NTP fails if the only path to
  the internet is a 5 GHz-only SSID.
- **POSIX TZ string, not an offset.** The timezone uses the POSIX format
  (`CET-1CEST-2,M3.5.0/02:00:00,M10.5.0/03:00:00`). This encodes DST rules, so the clock
  switches summer/winter automatically. Do **not** hardcode `gmtOffset_sec` math — change
  the TZ string instead. (The `gmtOffset_sec`/`daylightOffset_sec` globals in
  HelloWorld.ino are legacy and unused by TimeService.)
- **Two different clocks:**
  - The **SoC internal RTC** (read via `time()`/`localtime()`) keeps time while powered
    and across *light* sleep, but **loses it on full power-off / battery removal**.
  - The **PCF85063** is the **battery-backed** clock that survives power loss. After NTP
    sync, write the time to it so the watch shows correct time on next cold boot before
    WiFi is up. See the `onTimeSynced` callback wired in HelloWorld.ino:
    ```cpp
    WebServerModule::onTimeSynced([]() {
      tm t;
      if (TimeService::getLocalTime(t)) {
        rtc.setDateTime(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
                        t.tm_hour, t.tm_min, t.tm_sec);
      }
    });
    ```
- **On cold boot, seed from the PCF85063.** Read the PCF85063 into the system clock at
  startup (e.g. `settimeofday`) so local time is correct before/without NTP. NTP then
  refines it once WiFi connects.
- **No external libraries.** Time/NTP uses the ESP32 core (`time.h`, `esp_sntp.h`,
  `configTzTime`). Do not add an NTP library.

## Common Issues

| Symptom | Cause | Fix |
|---|---|---|
| `sync()` always times out | `begin()` not called → SNTP never started | Call `TimeService::begin()` first |
| Time resets to 1970 after unplug | Read from SoC RTC only | Seed from PCF85063 on boot; write to it after sync |
| Time off by 1 hour seasonally | Fixed offset instead of TZ rules | Use a POSIX TZ string with DST rules |
| NTP never resolves | 5 GHz-only SSID or no internet | Use 2.4 GHz SSID with internet access |
| UI stutters during sync | `sync()` called in render loop | Move to `setup()` or a task |

## Related
- WiFi/web server integration: see the `esp32-webserver` skill.
- Files: [TimeService.h](../../../TimeService.h), [TimeService.cpp](../../../TimeService.cpp)
