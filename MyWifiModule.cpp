#include "TimeService.h"
#include "WifiModule.h"
#include "HWCDC.h"

// Legacy compatibility shim.
// New code should include TimeService.h and WifiModule.h directly.

extern HWCDC USBSerial;

static tm g_legacyTimeInfo;
static time_t g_legacyNow = 0;
long unsigned lastNTPtime = 0;
unsigned long lastEntryTime = 0;

void showTime(tm localTime);

void setupWifi(char* ssid, char* password) {
	WifiModule::begin();
	if (WifiModule::connect(ssid, password, 20000)) {
		USBSerial.println("\n\nWiFi connected\n\n");
	} else {
		USBSerial.println("\n\nWiFi connect timeout\n\n");
	}
}

bool getNTPtime(int sec) {
	const bool synced = TimeService::sync(static_cast<uint32_t>(sec));
	if (!synced) {
		return false;
	}

	g_legacyNow = TimeService::epoch();
	TimeService::getLocalTime(g_legacyTimeInfo);

	USBSerial.print("now ");
	USBSerial.println(g_legacyNow);
	const std::string formatted = TimeService::formatLocalTime("%a  %d-%m-%y %T");
	USBSerial.println(formatted.c_str());
	USBSerial.println();

	return true;
}

void setupNTP() {
	USBSerial.printf("NTP Module needs Wifi!");
	TimeService::begin();

	if (!getNTPtime(10)) {
		USBSerial.println("Time not set");
	}

	showTime(g_legacyTimeInfo);
	lastNTPtime = static_cast<long unsigned>(TimeService::lastSyncEpoch());
	lastEntryTime = TimeService::lastSyncMillis();
}

void showTime(tm localTime) {
	USBSerial.printf(
		"%04d-%02d-%02d %02d:%02d:%02d, day %d, %s time\n",
		localTime.tm_year + 1900,
		localTime.tm_mon + 1,
		localTime.tm_mday,
		localTime.tm_hour,
		localTime.tm_min,
		localTime.tm_sec,
		(localTime.tm_wday > 0 ? localTime.tm_wday : 7),
		(localTime.tm_isdst == 1 ? "summer" : "standard")
	);
}