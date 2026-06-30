---
name: esp32-webserver
description: 'Work with the WebServerModule (WiFi config portal, REST API, mDNS, LittleFS) on the ESP32-S3 Smartwatch. Use when adding, debugging, or changing the web server, HTTP routes/endpoints, WiFi AP/STA mode, network scanning, credential storage, captive portal, mDNS (smartwatch.local), or serving the data/ web UI from flash. Covers ESP32-S3 specifics: synchronous WebServer.h loop timing, 2.4GHz-only WiFi, AP+STA channel coupling, PSRAM, LittleFS partition, and ADC2 conflicts.'
---

# ESP32-S3 WebServerModule

How to use the `WebServerModule` namespace (WebServerModule.h / .cpp) — a WiFi
configuration web server that serves the `data/` UI from LittleFS and exposes a small
REST API. Built entirely on the ESP32 Arduino core; **no external libraries**.

## When to Use
- Adding/changing HTTP routes or the JSON API
- Debugging WiFi AP/STA mode, scanning, or connection from the web UI
- Working with credential persistence (Preferences/NVS)
- Working with mDNS (`smartwatch.local`)
- Serving or updating the `data/index.html` / `scripts.js` / `style.css` files
- Diagnosing "can't reach the page", sluggish UI, or mount failures

## API (WebServerModule.h)

```cpp
namespace WebServerModule {
  using TimeSyncCallback = std::function<void()>;
  void onTimeSynced(TimeSyncCallback cb);  // fired after NTP sync (e.g. update RTC)

  void begin(const char* apSsid    = "Smartwatch-Setup",
             const char* apPassword = nullptr,
             const char* savedSsid  = nullptr,    // nullptr → load from NVS
             const char* savedPassword = nullptr,
             const char* hostname   = "smartwatch"); // mDNS: <hostname>.local

  void handleClient();      // call EVERY loop() iteration (non-blocking)
  bool isStaConnected();
  void stopAP();            // drop AP, keep STA (auto-called 60s after STA connect)
}
```

## Architecture

- **Boot flow:** `begin()` mounts LittleFS → loads saved credentials from NVS → tries STA
  connect → starts SoftAP (AP-only if STA failed, AP+STA if connected) → starts mDNS →
  registers routes → `server.begin()`.
- **Runtime:** `handleClient()` services HTTP and auto-shuts the AP 60 s after STA connects
  (battery saving). On STA connect it also triggers `TimeService` NTP sync and the
  `onTimeSynced` callback.
- **REST API / JSON contract** (matches `data/scripts.js`):
  | Route | Method | Returns / Accepts |
  |---|---|---|
  | `/` `/style.css` `/scripts.js` | GET | static files from LittleFS |
  | `/api/wifi/scan` | GET | `{"networks":[{"ssid","rssi","security"}]}` |
  | `/api/wifi/connect` | POST | body `{ssid,password,remember}` → `{success,message,ip}` |
  | `/api/wifi/status` | GET | `{connected,ssid,ip,rssi,mode}` |

  JSON is built/parsed by hand (no ArduinoJson) to avoid a dependency. Keep responses in
  this exact shape or update `scripts.js` to match.

## Integration (HelloWorld.ino)

```cpp
void setup() {
  // ... register RTC update callback BEFORE begin() ...
  WebServerModule::onTimeSynced([]{ /* write tm to PCF85063 */ });
  WebServerModule::begin();                 // AP "Smartwatch-Setup", mDNS smartwatch.local
}
void loop() {
  WebServerModule::handleClient();          // MUST run often — see timing below
  // ... LVGL + sensor work ...
}
```

## ESP32-S3 Specialties (critical)

- **Synchronous server → loop timing matters.** `<WebServer.h>` is blocking/poll-based.
  `handleClient()` only processes requests when called. The display/sensor code in
  `loop()` must **not** block for long (no long `delay()`, no busy `while` waits) or the
  web UI becomes unresponsive and connects time out. Keep per-iteration work short.
- **`WiFi.scanNetworks()` blocks (~1.5–2.5 s).** During `/api/wifi/scan` the whole loop
  stalls, so the UI freezes briefly. Acceptable for a config portal; don't scan on a timer.
- **2.4 GHz only.** The ESP32-S3 radio has no 5 GHz. Scans/joins only see 2.4 GHz APs.
- **AP+STA share one radio + channel.** When both are active the SoftAP is forced onto the
  STA's channel. Expect the AP to "hop" channel when STA connects; clients may briefly drop.
  This is why the module shuts the AP down shortly after STA succeeds.
- **PSRAM must be enabled.** The AMOLED framebuffer (~412 KB) is allocated
  `MALLOC_CAP_INTERNAL` first and competes with WiFi's internal RAM. Arduino IDE →
  Tools → PSRAM: **OPI PSRAM**. Without it, WiFi init or the framebuffer can fail to alloc.
- **LittleFS needs a data partition.** Tools → Partition Scheme must include a SPIFFS/FAT
  region. Upload the `data/` folder as a filesystem image (ESP32 Sketch Data Upload /
  LittleFS upload). If mount fails, the module serves a tiny fallback page only.
- **mDNS needs no `update()` on ESP32.** Unlike ESP8266, `ESPmDNS` runs in the background.
  The module restarts mDNS on each STA (re)connect and after `stopAP()` to rebind the
  interface. Reach the device at `http://smartwatch.local` once on STA.
  - `.local` resolution over the **SoftAP** works on iOS/macOS but **not** stock Android.
    Over the home WiFi (STA) it works broadly.
- **WiFi uses ADC2.** While WiFi is active, ADC2-bound GPIOs can't do analog reads. Keep
  analog sensing on ADC1 pins if you add any.
- **Credentials in NVS, never in code/serial.** Stored via `Preferences` ("wifi" namespace).
  Don't print passwords. To "forget" a network, clear those keys.

## Common Issues

| Symptom | Cause | Fix |
|---|---|---|
| Page won't load on AP | LittleFS not mounted / not uploaded | Set partition w/ data region; upload `data/` |
| UI sluggish / requests time out | `loop()` blocks between `handleClient()` calls | Remove long delays/while-loops in loop |
| `smartwatch.local` fails on phone | Android over AP doesn't resolve `.local` | Use STA, or the AP IP `192.168.4.1` |
| WiFi init / framebuffer alloc fails | PSRAM disabled | Enable OPI PSRAM |
| Scan returns nothing | 5 GHz-only environment | Use 2.4 GHz APs |
| AP disappears after ~1 min | By design (`stopAP()` after STA) | Expected; reconnect via STA/mDNS |

## Related
- Time/NTP/RTC details: see the `esp32-timeservice` skill.
- Files: [WebServerModule.h](../../../WebServerModule.h),
  [WebServerModule.cpp](../../../WebServerModule.cpp),
  [WifiModule.h](../../../WifiModule.h), [data/scripts.js](../../../data/scripts.js)
