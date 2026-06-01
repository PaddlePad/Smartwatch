#include <Arduino.h>
#include "Arduino_GFX_Library.h"
#include "pin_config.h"
#include <Wire.h>
#include "HWCDC.h"
#include "color_565.h"

// for simpleTime demo
#include <lvgl.h>
#include "Arduino_DriveBus_Library.h"
#include "lv_conf.h"
#include "SensorPCF85063.hpp"
#include "SensorQMI8658.hpp"
#include "XPowersLib.h"
// #include <demos/lv_demos.h>
// SD Card test
#include <SPI.h>
#include <FS.h>
#include <SD_MMC.h>
#if __has_include(<LITTLEFS.h>)
	#include <LITTLEFS.h>
	#define LITTLEFS_HEADER_FOUND 1
#else
	#define LITTLEFS_HEADER_FOUND 0
#endif

#if __has_include(<SPIFFS.h>)
	#include <SPIFFS.h>
	#define SPIFFS_HEADER_FOUND 1
#else
	#define SPIFFS_HEADER_FOUND 0
#endif
// Audio Test
#include "ESP_I2S.h"
#include "esp_check.h"
#include "es8311.h"
#include "canon.h"
#include "TimeService.h"
#include "WifiModule.h"

#include "time.h"
#include <WiFi.h>
// Always use this BUS
HWCDC USBSerial;

Arduino_DataBus *bus = new Arduino_ESP32QSPI(
  LCD_CS /* CS */, LCD_SCLK /* SCK */, LCD_SDIO0 /* SDIO0 */, LCD_SDIO1 /* SDIO1 */,
  LCD_SDIO2 /* SDIO2 */, LCD_SDIO3 /* SDIO3 */);

Arduino_GFX *gfx = new Arduino_CO5300(bus, LCD_RESET /* RST */,
                                      0 /* rotation */, LCD_WIDTH, LCD_HEIGHT,
                                      22 /* col_offset1 */,
                                      0 /* row_offset1 */,
                                      0 /* col_offset2 */,
                                      0 /* row_offset2 */);

// For time demo
uint32_t screenWidth;
uint32_t screenHeight;
uint32_t bufSize;
lv_display_t *disp;
lv_color_t *disp_draw_buf;
lv_obj_t *label;  					// Global label object
lv_obj_t *chart;                  	// Global chart object
uint32_t lastMillis;

// NTP settings
const char* ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 3600;  		// Adjust for your timezone
const int daylightOffset_sec = 3600;

// Sensors
SensorPCF85063 rtc;
SensorQMI8658 qmi;
XPowersPMU power;
IMUdata acc;
IMUdata gyr;

// IMU test
lv_chart_series_t *acc_series_x;  // Acceleration X series
lv_chart_series_t *acc_series_y;  // Acceleration Y series
lv_chart_series_t *acc_series_z;  // Acceleration Z series
// Wrist shake wakeup
float accelThreshold = 0.3;
unsigned long lastShake = 0;
bool touchedDisplay = false;
unsigned long displayTimeout = 5000; // 5 seconds
unsigned long displayTimeoutTouched = 30000;
const unsigned long shakeDebounce = 300; // ms between shake detections

// Power test
bool adc_switch = false;
lv_obj_t *info_label;

// For audio demo
I2SClass i2s;
const char *TAG = "esp32s3_i2s_es8311";
#define EXAMPLE_SAMPLE_RATE     16000
#define EXAMPLE_VOICE_VOLUME    85 // 0 - 100
#define EXAMPLE_MIC_GAIN        (es8311_mic_gain_t)(3) // 0 - 7

#define I2C_NUM                 0

#define DIRECT_RENDER_MODE

std::shared_ptr<Arduino_IIC_DriveBus> IIC_Bus = std::make_shared<Arduino_HWIIC>(IIC_SDA, IIC_SCL, &Wire);
void Arduino_IIC_Touch_Interrupt(void);
std::unique_ptr<Arduino_IIC> FT3168(new Arduino_FT3x68(IIC_Bus, FT3168_DEVICE_ADDRESS,
                                                       DRIVEBUS_DEFAULT_VALUE, TP_INT, Arduino_IIC_Touch_Interrupt));

void Arduino_IIC_Touch_Interrupt(void) {
  	FT3168->IIC_Interrupt_Flag = true;
}

void wifiTimeCompileCheck() {
	USBSerial.println("[CHECK] WifiModule + TimeService smoke test");

	WifiModule::begin();
	WifiModule::ConnectionStatus wifiStatus = WifiModule::getStatus();

	USBSerial.print("[CHECK] WiFi mode: ");
	USBSerial.println(wifiStatus.mode.c_str());
	USBSerial.print("[CHECK] WiFi connected: ");
	USBSerial.println(wifiStatus.connected ? "yes" : "no");

	if (!wifiStatus.connected) {
		USBSerial.println("[CHECK] Time sync skipped (WiFi not connected)");
		return;
	}

	TimeService::begin();
	if (TimeService::sync(3)) {
		const std::string nowStr = TimeService::formatLocalTime();
		USBSerial.print("[CHECK] Local time: ");
		USBSerial.println(nowStr.c_str());
	} else {
		USBSerial.println("[CHECK] Time sync failed");
	}
}

// Throws this error:
// The output i get is this: [CHECK] LittleFS header not found in this build environment
// [CHECK] Install/enable ESP32 LittleFS support, or use SPIFFS temporarily
// [CHECK] SPIFFS header also not found
// FT3168 initialization fail
// FT3168 initialization successfully
// E (2939) i2c.master: I2C transaction unexpected nack detected
// E (2940) i2c.master: s_i2c_synchronous_transaction(924): I2C transaction failed
// E (2941) i2c.master: i2c_master_multi_buffer_transmit(1186): I2C transaction failed
// Setup done

// Check the demo for help
void littleFsCompileAndMountCheck() {
	USBSerial.println("[CHECK] LittleFS smoke test");

#if LITTLEFS_HEADER_FOUND
	USBSerial.println("[CHECK] LittleFS header found");
	if (LittleFS.begin(false)) {
		USBSerial.println("[CHECK] LittleFS mounted successfully");
		LittleFS.end();
	} else {
		USBSerial.println("[CHECK] LittleFS mount failed (partition may be missing/unformatted)");
	}
#else
	USBSerial.println("[CHECK] LittleFS header not found in this build environment");
	USBSerial.println("[CHECK] Install/enable ESP32 LittleFS support, or use SPIFFS temporarily");

	#if SPIFFS_HEADER_FOUND
		USBSerial.println("[CHECK] SPIFFS header found, testing SPIFFS mount...");
		if (SPIFFS.begin(false)) {
			USBSerial.println("[CHECK] SPIFFS mounted successfully (fallback available)");
			SPIFFS.end();
		} else {
			USBSerial.println("[CHECK] SPIFFS mount failed too");
		}
	#else
		USBSerial.println("[CHECK] SPIFFS header also not found");
	#endif
#endif
}

#if LV_USE_LOG != 0
	void my_print(lv_log_level_t level, const char *buf) {
		LV_UNUSED(level);
		USBSerial.println(buf);
		USBSerial.flush();
	}
#endif

void setup(void) {

	#ifdef DEV_DEVICE_INIT
		DEV_DEVICE_INIT();
	#endif

	USBSerial.begin(115200);
	// USBSerial.setDebugOutput(true);
	// while(!USBSerial);
	USBSerial.println("Arduino_GFX Demo Playground ");
	littleFsCompileAndMountCheck();
	// wifiTimeCompileCheck();

	#ifdef GFX_EXTRA_PRE_INIT
		GFX_EXTRA_PRE_INIT();
	#endif

	// Init Display
	if (!gfx->begin()) {
		USBSerial.println("gfx->begin() failed!");
	}

	gfx->displayOn();
	gfx->fillScreen(BLACK);

	// helloWorldSetup();
	// asciiTableSetup();
	// simpleTimeSetup();
	accelerometerDemoSetup();
	// powerDemoSetup();
	// widgetDemoSetup();	//Doesnt work bc of the demo include
	// sdCardSetup();		// Untested bc of to big sd card
	// audioSetup();
}

void loop() {
	loopSetup(); //wait for gui to update?

	// Only one loop can run at a time, they interfer with eachother
  	// helloWorld();
	// simpleTimeLoop();
	accelerometerLoop();
	checkWakeup();
	// powerLoop();
	// widgetDemoLoop();	// Doesnt work bc of the demo include	
	// audioLoop();			
}

// Code that happens in every loop before the actual thing
void loopSetup(){
	lv_task_handler(); /* let the GUI do its work */

	#ifdef DIRECT_RENDER_MODE
		#if defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)
			gfx->flush();
		#else   // !(defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
			gfx->draw16bitRGBBitmap(0, 0, (uint16_t *)disp_draw_buf, screenWidth, screenHeight);
		#endif  // !(defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
	#else   // !DIRECT_RENDER_MODE
		#ifdef CANVAS
			gfx->flush();
		#endif
	#endif  // !DIRECT_RENDER_MODE

  	delay(5);
}


// 	Methods that every demo required:
uint32_t millis_cb(void) {
  return millis();
}
/* LVGL calls it when a rendered image needs to copied to the display*/
void my_disp_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
	#ifndef DIRECT_RENDER_MODE
		uint32_t w = lv_area_get_width(area);
		uint32_t h = lv_area_get_height(area);

		gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)px_map, w, h);
	#endif  // #ifndef DIRECT_RENDER_MODE

	/*Call it to tell LVGL you are ready*/
	lv_disp_flush_ready(disp);
}
/*Read the touchpad*/
void my_touchpad_read(lv_indev_t *indev, lv_indev_data_t *data) {
	int32_t touchX = FT3168->IIC_Read_Device_Value(FT3168->Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_X);
	int32_t touchY = FT3168->IIC_Read_Device_Value(FT3168->Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_Y);

	if (FT3168->IIC_Interrupt_Flag == true) {
		FT3168->IIC_Interrupt_Flag = false;
		data->state = LV_INDEV_STATE_PR;

		/*Set the coordinates*/
		data->point.x = touchX;
		data->point.y = touchY;

		USBSerial.print("Data x ");
		USBSerial.print(touchX);

		USBSerial.print("Data y ");
		USBSerial.println(touchY);
	} else {
		data->state = LV_INDEV_STATE_REL;
	}
}
void rounder_event_cb(lv_event_t *e) {
  lv_area_t *area = (lv_area_t *)lv_event_get_param(e);
  uint16_t x1 = area->x1;
  uint16_t x2 = area->x2;

  uint16_t y1 = area->y1;
  uint16_t y2 = area->y2;

  // round the start of coordinate down to the nearest 2M number
  area->x1 = (x1 >> 1) << 1;
  area->y1 = (y1 >> 1) << 1;
  // round the end of coordinate up to the nearest 2N+1 number
  area->x2 = ((x2 >> 1) << 1) + 1;
  area->y2 = ((y2 >> 1) << 1) + 1;
}

//DEMOS

// Hello world example to print that onto the serial monitor
void helloWorldSetup() {
  gfx->displayOn();
  gfx->fillScreen(BLACK);
  gfx->setCursor(10, 10);
  gfx->setTextColor(RED);
  gfx->println("Hello World!");

  delay(2000);
}
void helloWorld() {
  gfx->setCursor(random(gfx->width()), random(gfx->height()));
  gfx->setTextColor(random(0xffff), random(0xffff));
  gfx->setTextSize(random(6) /* x scale */, random(6) /* y scale */, random(2) /* pixel_margin */);
  gfx->println("Hello World!");

  delay(200);
}

void asciiTableSetup() {
    int numCols = LCD_WIDTH / 8;
	int numRows = LCD_HEIGHT / 10;
	gfx->setTextSize(5,5,2);	// newly added

	gfx->setTextColor(GREEN);
    for (int x = 0; x < numRows; x++) {
		gfx->setCursor(10 + x * 8, 2);
		gfx->print(x, 16);
    }
    gfx->setTextColor(BLUE);
    for (int y = 0; y < numCols; y++) {
		gfx->setCursor(2, 12 + y * 10);
		gfx->print(y, 16);
    }

    char c = 0;
    for (int y = 0; y < numRows; y++) {
		for (int x = 0; x < numCols; x++) {
			gfx->drawChar(10 + x * 8, 12 + y * 10, c++, WHITE, BLACK);
		}
    }

    delay(5000);  // 5 seconds
}

// The Time Demo
void simpleTimeSetup() {
	
	String LVGL_Arduino = String('V') + lv_version_major() + "." + lv_version_minor() + "." + lv_version_patch();
	USBSerial.println(LVGL_Arduino);

	// Begin setting up the data BUS
	Wire.begin(IIC_SDA, IIC_SCL);
	while (FT3168->begin() == false) {
		USBSerial.println("FT3168 initialization fail");
		delay(2000);
  	}
  	USBSerial.println("FT3168 initialization successfully");

	FT3168->IIC_Write_Device_State(FT3168->Arduino_IIC_Touch::Device::TOUCH_POWER_MODE,
                                 FT3168->Arduino_IIC_Touch::Device_Mode::TOUCH_POWER_MONITOR);

	//	Time: Random initialisation
	uint16_t year = 2026;
	uint8_t month = 1;
	uint8_t day = 25;
	uint8_t hour = 14;
	uint8_t minute = 44;
	uint8_t second = 41;
	rtc.setDateTime(year, month, day, hour, minute, second);

	if (!rtc.begin(Wire, IIC_SDA, IIC_SCL)) {
		USBSerial.println("Failed to find PCF8563 - check your wiring!");
		while (1) {
			delay(1000);
		}
	}
	// first part of rtc specific complete

	lv_init();
	/*Set a tick source so that LVGL will know how much time elapsed. */
  	lv_tick_set_cb(millis_cb);

	/* register print function for debugging */
	#if LV_USE_LOG != 0
		lv_log_register_print_cb(my_print);
	#endif

	screenWidth = gfx->width();
	screenHeight = gfx->height();

	#ifdef DIRECT_RENDER_MODE
		bufSize = screenWidth * screenHeight;
	#else
		bufSize = screenWidth * 50;
	#endif

	#ifdef ESP32
		#if defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
			disp_draw_buf = (lv_color_t *)gfx->getFramebuffer();
		#else   // !(defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)))
			disp_draw_buf = (lv_color_t *)heap_caps_malloc(bufSize * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
			if (!disp_draw_buf) {
				// remove MALLOC_CAP_INTERNAL flag try again
				disp_draw_buf = (lv_color_t *)heap_caps_malloc(bufSize * 2, MALLOC_CAP_8BIT);
			}
		#endif  // !(defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)))
	#else   // !ESP32
		USBSerial.println("LVGL disp_draw_buf heap_caps_malloc failed! malloc again...");
		disp_draw_buf = (lv_color_t *)malloc(bufSize * 2);
	#endif  // !ESP32
		if (!disp_draw_buf) {
			USBSerial.println("LVGL disp_draw_buf allocate failed!");
		} else {
			disp = lv_display_create(screenWidth, screenHeight);
			lv_display_set_flush_cb(disp, my_disp_flush);
	
			#ifdef DIRECT_RENDER_MODE
				lv_display_set_buffers(disp, disp_draw_buf, NULL, bufSize * 2, LV_DISPLAY_RENDER_MODE_DIRECT);
			#else
				lv_display_set_buffers(disp, disp_draw_buf, NULL, bufSize * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);
			#endif

			lv_indev_t *indev = lv_indev_create();
			lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
			lv_indev_set_read_cb(indev, my_touchpad_read);
			lv_display_add_event_cb(disp, rounder_event_cb, LV_EVENT_INVALIDATE_AREA, NULL);

			// lv_obj_t *label = lv_label_create(lv_scr_act());
			// lv_label_set_text(label, "Hello Arduino, I'm LVGL!(V" GFX_STR(LVGL_VERSION_MAJOR) "." GFX_STR(LVGL_VERSION_MINOR) "." GFX_STR(LVGL_VERSION_PATCH) ")");
			// lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);

			label = lv_label_create(lv_scr_act());
			lv_label_set_text(label, "Initializing...");
			lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
	}

	USBSerial.println("Setup done");
}
void simpleTimeLoop() {
	// lv_task_handler(); /* let the GUI do its work */

	// #ifdef DIRECT_RENDER_MODE
	// 	#if defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)
	// 		gfx->flush();
	// 	#else   // !(defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
	// 		gfx->draw16bitRGBBitmap(0, 0, (uint16_t *)disp_draw_buf, screenWidth, screenHeight);
	// 	#endif  // !(defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
	// #else   // !DIRECT_RENDER_MODE
	// 	#ifdef CANVAS
	// 	gfx->flush();
	// 	#endif
	// #endif  // !DIRECT_RENDER_MODE

	// delay(5);

	if (millis() - lastMillis > 1000) {
		lastMillis = millis();
		RTC_DateTime datetime = rtc.getDateTime();
		USBSerial.printf(" Year :");
		USBSerial.print(datetime.getYear());
		USBSerial.printf(" Month:");
		USBSerial.print(datetime.getMonth());
		USBSerial.printf(" Day :");
		USBSerial.print(datetime.getDay());
		USBSerial.printf(" Hour:");
		USBSerial.print(datetime.getHour());
		USBSerial.printf(" Minute:");
		USBSerial.print(datetime.getMinute());
		USBSerial.printf(" Sec :");
		USBSerial.println(datetime.getSecond());

		char buf[32];
		snprintf(buf, sizeof(buf), "%02d:%02d:%02d\n%02d-%02d-%04d",
				datetime.getHour(), datetime.getMinute(), datetime.getSecond(),
				datetime.getDay(), datetime.getMonth(), datetime.getYear());

		// Update label with current time
		lv_label_set_text(label, buf);
		lv_obj_set_style_text_font(label, &lv_font_montserrat_40, LV_PART_MAIN);
	}
}

void updateTime(){
	// update the time lable, used from wakeup, but before display is woken up
}

// The accelerometer Demo
void accelerometerDemoSetup(){
	Wire.begin(IIC_SDA, IIC_SCL);

	while (FT3168->begin() == false) {
		USBSerial.println("FT3168 initialization fail");
		delay(2000);
	}
	USBSerial.println("FT3168 initialization successfully");

	FT3168->IIC_Write_Device_State(FT3168->Arduino_IIC_Touch::Device::TOUCH_POWER_MODE,
									FT3168->Arduino_IIC_Touch::Device_Mode::TOUCH_POWER_MONITOR);
	if (!qmi.begin(Wire, QMI8658_L_SLAVE_ADDRESS, IIC_SDA, IIC_SCL)) {
		Serial.println("Failed to find QMI8658 - check your wiring!");
		while (1) {
			delay(1000);
		}
	}

	qmi.configAccelerometer(SensorQMI8658::ACC_RANGE_4G, SensorQMI8658::ACC_ODR_1000Hz, SensorQMI8658::LPF_MODE_0);
	qmi.enableAccelerometer();
	
	lv_init();

	/*Set a tick source so that LVGL will know how much time elapsed. */
	lv_tick_set_cb(millis_cb);

	/* register print function for debugging */
	#if LV_USE_LOG != 0
		lv_log_register_print_cb(my_print);
	#endif

	screenWidth = gfx->width();
	screenHeight = gfx->height();

	#ifdef DIRECT_RENDER_MODE
	bufSize = screenWidth * screenHeight;
	#else
	bufSize = screenWidth * 50;
	#endif

	#ifdef ESP32
	#if defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
	disp_draw_buf = (lv_color_t *)gfx->getFramebuffer();
	#else   // !(defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)))
	disp_draw_buf = (lv_color_t *)heap_caps_malloc(bufSize * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
	if (!disp_draw_buf) {
		// remove MALLOC_CAP_INTERNAL flag try again
		disp_draw_buf = (lv_color_t *)heap_caps_malloc(bufSize * 2, MALLOC_CAP_8BIT);
	}
	#endif  // !(defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)))
	#else   // !ESP32
	USBSerial.println("LVGL disp_draw_buf heap_caps_malloc failed! malloc again...");
	disp_draw_buf = (lv_color_t *)malloc(bufSize * 2);
	#endif  // !ESP32
	if (!disp_draw_buf) {
		USBSerial.println("LVGL disp_draw_buf allocate failed!");
	} else {
		disp = lv_display_create(screenWidth, screenHeight);
		lv_display_set_flush_cb(disp, my_disp_flush);
	#ifdef DIRECT_RENDER_MODE
		lv_display_set_buffers(disp, disp_draw_buf, NULL, bufSize * 2, LV_DISPLAY_RENDER_MODE_DIRECT);
	#else
		lv_display_set_buffers(disp, disp_draw_buf, NULL, bufSize * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);
	#endif

		lv_indev_t *indev = lv_indev_create();
		lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
		lv_indev_set_read_cb(indev, my_touchpad_read);
		lv_display_add_event_cb(disp, rounder_event_cb, LV_EVENT_INVALIDATE_AREA, NULL);

		// lv_obj_t *label = lv_label_create(lv_scr_act());
		// lv_label_set_text(label, "Hello Arduino, I'm LVGL!(V" GFX_STR(LVGL_VERSION_MAJOR) "." GFX_STR(LVGL_VERSION_MINOR) "." GFX_STR(LVGL_VERSION_PATCH) ")");
		// lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);

		chart = lv_chart_create(lv_scr_act());
		lv_obj_set_size(chart, 240, 280);
		lv_obj_align(chart, LV_ALIGN_CENTER, 0, 0);
		lv_chart_set_type(chart, LV_CHART_TYPE_LINE);              /* Set the type to line */
		lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, -5, 5); /* Set the range of y axis */
		lv_chart_set_point_count(chart, 20);                       /* Set the number of data points */
		acc_series_x = lv_chart_add_series(chart, lv_palette_main(LV_PALETTE_RED), LV_CHART_AXIS_PRIMARY_Y);
		acc_series_y = lv_chart_add_series(chart, lv_palette_main(LV_PALETTE_GREEN), LV_CHART_AXIS_PRIMARY_Y);
		acc_series_z = lv_chart_add_series(chart, lv_palette_main(LV_PALETTE_BLUE), LV_CHART_AXIS_PRIMARY_Y);
	}

	USBSerial.println("Setup done");
	
}

void accelerometerLoop(){
	// lv_task_handler(); /* let the GUI do its work */

	// #ifdef DIRECT_RENDER_MODE
	// 	#if defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)
	// 		gfx->flush();
	// 	#else   // !(defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
	// 		gfx->draw16bitRGBBitmap(0, 0, (uint16_t *)disp_draw_buf, screenWidth, screenHeight);
	// 	#endif  // !(defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
	// #else   // !DIRECT_RENDER_MODE
	// 	#ifdef CANVAS
	// 		gfx->flush();
	// 	#endif
	// #endif  // !DIRECT_RENDER_MODE

  	// delay(5);

	// apperently the nacks come from accessing the bus when not ready, solved by a semaphore access pattern

	if (qmi.getDataReady()) {
		if (qmi.getAccelerometer(acc.x, acc.y, acc.z)) {
			// USBSerial.print("{ACCEL: ");
			// USBSerial.print(acc.x);
			// USBSerial.print(",");
			// USBSerial.print(acc.y);
			// USBSerial.print(",");
			// USBSerial.print(acc.z);
			// USBSerial.println("}");

			// Update chart with new accelerometer data
			lv_chart_set_next_value(chart, acc_series_x, acc.x);
			lv_chart_set_next_value(chart, acc_series_y, acc.y);
			lv_chart_set_next_value(chart, acc_series_z, acc.z);
		}

		if (qmi.getGyroscope(gyr.x, gyr.y, gyr.z)) {
			USBSerial.print("{GYRO: ");
			USBSerial.print(gyr.x);
			USBSerial.print(",");
			USBSerial.print(gyr.y);
			USBSerial.print(",");
			USBSerial.print(gyr.z);
			USBSerial.println("}");
		}
  	}

	delay(50);
}

void checkWakeup(){
	if (qmi.getDataReady()) {
		if (qmi.getAccelerometer(acc.x, acc.y, acc.z)) {
			float totalAccel = sqrt(acc.x*acc.x + acc.y*acc.y + acc.z*acc.z);

			if (abs(totalAccel - 1.0) > accelThreshold) {
				lastShake = millis();
				activateDisplay(true);
			}
			
			if (millis() - lastShake > displayTimeout) {
				activateDisplay(false);
			}
		}
	}
	else
	{
		USBSerial.println("No accerlerometer data ready");
	}

	delay(50);
}

void activateDisplay(bool active){
	if(active){
		gfx->displayOn();
	}
	else
	{
		gfx->displayOff();
	}
}

void adcOn() {
  power.enableTemperatureMeasure();
  // Enable internal ADC detection
  power.enableBattDetection();
  power.enableVbusVoltageMeasure();
  power.enableBattVoltageMeasure();
  power.enableSystemVoltageMeasure();
}

void adcOff() {
  power.disableTemperatureMeasure();
  // Enable internal ADC detection
  power.disableBattDetection();
  power.disableVbusVoltageMeasure();
  power.disableBattVoltageMeasure();
  power.disableSystemVoltageMeasure();
}

void powerDemoSetup() {
	Wire.begin(IIC_SDA, IIC_SCL);

	while (FT3168->begin() == false) {
		USBSerial.println("FT3168 initialization fail");
		delay(2000);
	}
	USBSerial.println("FT3168 initialization successfully");

	FT3168->IIC_Write_Device_State(FT3168->Arduino_IIC_Touch::Device::TOUCH_POWER_MODE,
									FT3168->Arduino_IIC_Touch::Device_Mode::TOUCH_POWER_MONITOR);

	power.disableIRQ(XPOWERS_AXP2101_ALL_IRQ);
	power.setChargeTargetVoltage(3);
	// Clear all interrupt flags
	power.clearIrqStatus();
	// Enable the required interrupt function
	power.enableIRQ(
		XPOWERS_AXP2101_PKEY_SHORT_IRQ  //POWER KEY
	);

	adcOn();

	lv_init();

	/*Set a tick source so that LVGL will know how much time elapsed. */
	lv_tick_set_cb(millis_cb);

	/* register print function for debugging */
	#if LV_USE_LOG != 0
	lv_log_register_print_cb(my_print);
	#endif

	screenWidth = gfx->width();
	screenHeight = gfx->height();

	#ifdef DIRECT_RENDER_MODE
	bufSize = screenWidth * screenHeight;
	#else
	bufSize = screenWidth * 50;
	#endif

	#ifdef ESP32
	#if defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
	disp_draw_buf = (lv_color_t *)gfx->getFramebuffer();
	#else   // !(defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)))
	disp_draw_buf = (lv_color_t *)heap_caps_malloc(bufSize * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
	if (!disp_draw_buf) {
		// remove MALLOC_CAP_INTERNAL flag try again
		disp_draw_buf = (lv_color_t *)heap_caps_malloc(bufSize * 2, MALLOC_CAP_8BIT);
	}
	#endif  // !(defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)))
	#else   // !ESP32
	USBSerial.println("LVGL disp_draw_buf heap_caps_malloc failed! malloc again...");
	disp_draw_buf = (lv_color_t *)malloc(bufSize * 2);
	#endif  // !ESP32
	if (!disp_draw_buf) {
		USBSerial.println("LVGL disp_draw_buf allocate failed!");
	} else {
		disp = lv_display_create(screenWidth, screenHeight);
		lv_display_set_flush_cb(disp, my_disp_flush);
	#ifdef DIRECT_RENDER_MODE
		lv_display_set_buffers(disp, disp_draw_buf, NULL, bufSize * 2, LV_DISPLAY_RENDER_MODE_DIRECT);
	#else
		lv_display_set_buffers(disp, disp_draw_buf, NULL, bufSize * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);
	#endif

		lv_indev_t *indev = lv_indev_create();
		lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
		lv_indev_set_read_cb(indev, my_touchpad_read);
		lv_display_add_event_cb(disp, rounder_event_cb, LV_EVENT_INVALIDATE_AREA, NULL);

		// lv_obj_t *label = lv_label_create(lv_scr_act());
		// lv_label_set_text(label, "Hello Arduino, I'm LVGL!(V" GFX_STR(LVGL_VERSION_MAJOR) "." GFX_STR(LVGL_VERSION_MINOR) "." GFX_STR(LVGL_VERSION_PATCH) ")");
		// lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);

		info_label = lv_label_create(lv_scr_act());
		lv_label_set_text(info_label, "Initializing...");
		lv_obj_align(info_label, LV_ALIGN_CENTER, 0, 0);

	}

	USBSerial.println("Setup done");
}

void powerLoop() {
	lv_task_handler(); /* let the GUI do its work */

	#ifdef DIRECT_RENDER_MODE
	#if defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)
	gfx->flush();
	#else   // !(defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
	gfx->draw16bitRGBBitmap(0, 0, (uint16_t *)disp_draw_buf, screenWidth, screenHeight);
	#endif  // !(defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
	#else   // !DIRECT_RENDER_MODE
	#ifdef CANVAS
	gfx->flush();
	#endif
	#endif  // !DIRECT_RENDER_MODE

	delay(5);

	String info = "";

	uint8_t charge_status = power.getChargerStatus();

	info += "power Temperature: " + String(power.getTemperature()) + "*C\n";
	info += "isCharging: " + String(power.isCharging() ? "YES" : "NO") + "\n";
	info += "isDischarge: " + String(power.isDischarge() ? "YES" : "NO") + "\n";
	info += "isStandby: " + String(power.isStandby() ? "YES" : "NO") + "\n";
	info += "isVbusIn: " + String(power.isVbusIn() ? "YES" : "NO") + "\n";
	info += "isVbusGood: " + String(power.isVbusGood() ? "YES" : "NO") + "\n";

	switch (charge_status) {
		case XPOWERS_AXP2101_CHG_TRI_STATE:
		info += "Charger Status: tri_charge\n";
		break;
		case XPOWERS_AXP2101_CHG_PRE_STATE:
		info += "Charger Status: pre_charge\n";
		break;
		case XPOWERS_AXP2101_CHG_CC_STATE:
		info += "Charger Status: constant charge\n";
		break;
		case XPOWERS_AXP2101_CHG_CV_STATE:
		info += "Charger Status: constant voltage\n";
		break;
		case XPOWERS_AXP2101_CHG_DONE_STATE:
		info += "Charger Status: charge done\n";
		break;
		case XPOWERS_AXP2101_CHG_STOP_STATE:
		info += "Charger Status: not charging\n";
		break;
	}

	info += "Battery Voltage: " + String(power.getBattVoltage()) + "mV\n";
	info += "Vbus Voltage: " + String(power.getVbusVoltage()) + "mV\n";
	info += "System Voltage: " + String(power.getSystemVoltage()) + "mV\n";

	if (power.isBatteryConnect()) {
		info += "Battery Percent: " + String(power.getBatteryPercent()) + "%\n";
	}

	lv_label_set_text(info_label, info.c_str());
	lv_obj_set_style_text_font(info_label, &lv_font_montserrat_20, LV_PART_MAIN);
}

void widgetDemoSetup() {
	Wire.begin(IIC_SDA, IIC_SCL);

	while (FT3168->begin() == false) {
		USBSerial.println("FT3168 initialization fail");
		delay(2000);
	}
	USBSerial.println("FT3168 initialization successfully");

	FT3168->IIC_Write_Device_State(FT3168->Arduino_IIC_Touch::Device::TOUCH_POWER_MODE,
									FT3168->Arduino_IIC_Touch::Device_Mode::TOUCH_POWER_MONITOR);

	lv_init();

	/*Set a tick source so that LVGL will know how much time elapsed. */
	lv_tick_set_cb(millis_cb);

	/* register print function for debugging */
	#if LV_USE_LOG != 0
	lv_log_register_print_cb(my_print);
	#endif

	screenWidth = gfx->width();
	screenHeight = gfx->height();

	#ifdef DIRECT_RENDER_MODE
	bufSize = screenWidth * screenHeight;
	#else
	bufSize = screenWidth * 50;
	#endif

	#ifdef ESP32
	#if defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
	disp_draw_buf = (lv_color_t *)gfx->getFramebuffer();
	#else   // !(defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)))
	disp_draw_buf = (lv_color_t *)heap_caps_malloc(bufSize * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
	if (!disp_draw_buf) {
		// remove MALLOC_CAP_INTERNAL flag try again
		disp_draw_buf = (lv_color_t *)heap_caps_malloc(bufSize * 2, MALLOC_CAP_8BIT);
	}
	#endif  // !(defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)))
	#else   // !ESP32
	USBSerial.println("LVGL disp_draw_buf heap_caps_malloc failed! malloc again...");
	disp_draw_buf = (lv_color_t *)malloc(bufSize * 2);
	#endif  // !ESP32
	if (!disp_draw_buf) {
		USBSerial.println("LVGL disp_draw_buf allocate failed!");
	} else {
		disp = lv_display_create(screenWidth, screenHeight);
		lv_display_set_flush_cb(disp, my_disp_flush);
	#ifdef DIRECT_RENDER_MODE
		lv_display_set_buffers(disp, disp_draw_buf, NULL, bufSize * 2, LV_DISPLAY_RENDER_MODE_DIRECT);
	#else
		lv_display_set_buffers(disp, disp_draw_buf, NULL, bufSize * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);
	#endif

		lv_indev_t *indev = lv_indev_create();
		lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
		lv_indev_set_read_cb(indev, my_touchpad_read);
		lv_display_add_event_cb(disp, rounder_event_cb, LV_EVENT_INVALIDATE_AREA, NULL);

		lv_obj_t *label = lv_label_create(lv_scr_act());
		lv_label_set_text(label, "Hello Arduino, I'm LVGL!(V" GFX_STR(LVGL_VERSION_MAJOR) "." GFX_STR(LVGL_VERSION_MINOR) "." GFX_STR(LVGL_VERSION_PATCH) ")");
		lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);

		// TODO: Comment in this when really testing
		// lv_demo_widgets();
		// lv_demo_benchmark();
		// lv_demo_keypad_encoder();
		// lv_demo_music();
		// lv_demo_stress();
	}

	USBSerial.println("Setup done");
}

void widgetDemoLoop() {
	lv_task_handler(); /* let the GUI do its work */

	#ifdef DIRECT_RENDER_MODE
		#if defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)
			gfx->flush();
		#else   // !(defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
			gfx->draw16bitRGBBitmap(0, 0, (uint16_t *)disp_draw_buf, screenWidth, screenHeight);
		#endif  // !(defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
	#else   // !DIRECT_RENDER_MODE
		#ifdef CANVAS
			gfx->flush();
		#endif
	#endif  // !DIRECT_RENDER_MODE

  delay(5);
}

String listDir(fs::FS &fs, const char *dirname, uint8_t levels) {
	USBSerial.println("Listing directory: " + String(dirname));

	String dirContent = "Listing directory: " + String(dirname) + "\n";

	File root = fs.open(dirname);
	if (!root) {
		USBSerial.println("Failed to open directory");
		return "Failed to open directory\n";
	}
	if (!root.isDirectory()) {
		USBSerial.println("Not a directory");
		return "Not a directory\n";
	}

	File file = root.openNextFile();
	while (file) {
		if (file.isDirectory()) {
			String dirName = "  DIR : " + String(file.name()) + "\n";
			USBSerial.print(dirName);
			dirContent += dirName;
		if (levels) {
			dirContent += listDir(fs, file.path(), levels - 1);
		}
		} else {
			String fileInfo = "  FILE: " + String(file.name()) + "  SIZE: " + String(file.size()) + "\n";
			USBSerial.print(fileInfo);
			dirContent += fileInfo;
		}
		file = root.openNextFile();
	}
	return dirContent;
}

void sdCardSetup() {
	Wire.begin(IIC_SDA, IIC_SCL);

	while (FT3168->begin() == false) {
		USBSerial.println("FT3168 initialization fail");
		delay(2000);
	}
	USBSerial.println("FT3168 initialization successfully");

	FT3168->IIC_Write_Device_State(FT3168->Arduino_IIC_Touch::Device::TOUCH_POWER_MODE,
									FT3168->Arduino_IIC_Touch::Device_Mode::TOUCH_POWER_MONITOR);

	lv_init();

	/*Set a tick source so that LVGL will know how much time elapsed. */
	lv_tick_set_cb(millis_cb);

	/* register print function for debugging */
	#if LV_USE_LOG != 0
	lv_log_register_print_cb(my_print);
	#endif

	screenWidth = gfx->width();
	screenHeight = gfx->height();

	#ifdef DIRECT_RENDER_MODE
	bufSize = screenWidth * screenHeight;
	#else
	bufSize = screenWidth * 50;
	#endif

	#ifdef ESP32
	#if defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL))
	disp_draw_buf = (lv_color_t *)gfx->getFramebuffer();
	#else   // !(defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)))
	disp_draw_buf = (lv_color_t *)heap_caps_malloc(bufSize * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
	if (!disp_draw_buf) {
		// remove MALLOC_CAP_INTERNAL flag try again
		disp_draw_buf = (lv_color_t *)heap_caps_malloc(bufSize * 2, MALLOC_CAP_8BIT);
	}
	#endif  // !(defined(DIRECT_RENDER_MODE) && (defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)))
	#else   // !ESP32
	USBSerial.println("LVGL disp_draw_buf heap_caps_malloc failed! malloc again...");
	disp_draw_buf = (lv_color_t *)malloc(bufSize * 2);
	#endif  // !ESP32
	if (!disp_draw_buf) {
		USBSerial.println("LVGL disp_draw_buf allocate failed!");
	} else {
		disp = lv_display_create(screenWidth, screenHeight);
		lv_display_set_flush_cb(disp, my_disp_flush);
	#ifdef DIRECT_RENDER_MODE
		lv_display_set_buffers(disp, disp_draw_buf, NULL, bufSize * 2, LV_DISPLAY_RENDER_MODE_DIRECT);
	#else
		lv_display_set_buffers(disp, disp_draw_buf, NULL, bufSize * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);
	#endif

		lv_indev_t *indev = lv_indev_create();
		lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
		lv_indev_set_read_cb(indev, my_touchpad_read);
		lv_display_add_event_cb(disp, rounder_event_cb, LV_EVENT_INVALIDATE_AREA, NULL);

		SD_MMC.setPins(SDMMC_CLK, SDMMC_CMD, SDMMC_DATA);
		lv_obj_t *sd_info_label = lv_label_create(lv_scr_act());
		lv_label_set_long_mode(sd_info_label, LV_LABEL_LONG_WRAP);
		lv_obj_set_width(sd_info_label, 300);
		lv_obj_align(sd_info_label, LV_ALIGN_CENTER, 0, 0);

		if (!SD_MMC.begin("/sdcard", true)) {
			USBSerial.println("Card Mount Failed");
			lv_label_set_text(sd_info_label, "Card Mount Failed");
		}

		uint8_t cardType = SD_MMC.cardType();
		if (cardType == CARD_NONE) {
			USBSerial.println("No SD_MMC card attached");
			lv_label_set_text(sd_info_label, "No SD_MMC card attached");
		}

		USBSerial.print("SD_MMC Card Type: ");
		if (cardType == CARD_MMC) {
			USBSerial.println("MMC");
		} else if (cardType == CARD_SD) {
			USBSerial.println("SDSC");
		} else if (cardType == CARD_SDHC) {
			USBSerial.println("SDHC");
		} else {
			USBSerial.println("UNKNOWN");
		}

		uint64_t cardSize = SD_MMC.cardSize() / (1024 * 1024);
		USBSerial.println("SD_MMC Card Size: " + String(cardSize) + "MB");

		char sd_info[256];
		snprintf(sd_info, sizeof(sd_info), "SD_MMC Card Type: %s\nSD_MMC Card Size: %lluMB\n",
				cardType == CARD_MMC ? "MMC" : cardType == CARD_SD   ? "SDSC"
											: cardType == CARD_SDHC ? "SDHC"
																	: "UNKNOWN",
				cardSize);

		String dirList = listDir(SD_MMC, "/", 0);
		strncat(sd_info, dirList.c_str(), sizeof(sd_info) - strlen(sd_info) - 1);

		lv_label_set_text(sd_info_label, sd_info);
	}
}	

//Audio demo
esp_err_t es8311_codec_init(void) {
    es8311_handle_t es_handle = es8311_create(I2C_NUM, ES8311_ADDRRES_0);
    ESP_RETURN_ON_FALSE(es_handle, ESP_FAIL, TAG, "es8311 create failed");
    const es8311_clock_config_t es_clk = {
        .mclk_inverted = false,
        .sclk_inverted = false,
        .mclk_from_mclk_pin = true,
        .mclk_frequency = EXAMPLE_SAMPLE_RATE * 256,
        .sample_frequency = EXAMPLE_SAMPLE_RATE
    };

    ESP_ERROR_CHECK(es8311_init(es_handle, &es_clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16));
    ESP_RETURN_ON_ERROR(es8311_sample_frequency_config(es_handle, es_clk.mclk_frequency, es_clk.sample_frequency), TAG, "set es8311 sample frequency failed");
    ESP_RETURN_ON_ERROR(es8311_microphone_config(es_handle, false), TAG, "set es8311 microphone failed");
    
    ESP_RETURN_ON_ERROR(es8311_voice_volume_set(es_handle, EXAMPLE_VOICE_VOLUME, NULL), TAG, "set es8311 volume failed");
    ESP_RETURN_ON_ERROR(es8311_microphone_gain_set(es_handle, EXAMPLE_MIC_GAIN), TAG, "set es8311 microphone gain failed");
    return ESP_OK;
}

void audioSetup(){
	USBSerial.begin(115200);
	USBSerial.setDebugOutput(true);

	i2s.setPins(41, 45, 40, 42, 16);
	if (!i2s.begin(I2S_MODE_STD, EXAMPLE_SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
		USBSerial.println("Failed to initialize I2S bus!");
		return;
	}

	Wire.begin(IIC_SDA, IIC_SCL);

	pinMode(46, OUTPUT);
	digitalWrite(46, HIGH);

	es8311_codec_init();

	i2s.write((uint8_t *)canon_pcm, canon_pcm_len);
	USBSerial.println("[echo] Echo start");
}

#define EXAMPLE_RECV_BUF_SIZE   (10000)

void audioLoop() {
	static uint8_t mic_data[EXAMPLE_RECV_BUF_SIZE];
	size_t bytes_read = i2s.readBytes((char *)mic_data, EXAMPLE_RECV_BUF_SIZE);
	if (!bytes_read) {
		Serial.println("[echo] i2s read failed");
		return;
	}
	size_t bytes_write = i2s.write((const uint8_t *)mic_data, bytes_read);
	if (!bytes_write) {
		Serial.println("[echo] i2s write failed");
		return;
	}
}