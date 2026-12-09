#pragma once
#include <Arduino.h>

// =============================================================================
// Garden watering assistant - all settings in one place
// Target: ESP32-C3 SuperMini (Arduino IDE)
// =============================================================================

// 1 = serial debug console (debug.cpp). 0 = not compiled at all (smaller, quieter).
#define DEBUG_TOOLS 1

// ---------- pins ----------
#define SOIL1 4          // HW-390 #1 (ADC1)
#define SOIL2 3          // HW-390 #2 (ADC1)
#define SOIL3 1          // HW-390 #3 (ADC1)
#define I2C_SDA 8        // AHT10 + LCD
#define I2C_SCL 9
#define OPTO_ON 10       // optocoupler across the remote's ON button
#define OPTO_OFF 7       // optocoupler across the remote's OFF button
#define BUTTON_PIN 6     // control button to GND

// ---------- Wi-Fi ----------
// Normally the network is entered on the web page (saved in flash). If you want a
// default for the very first start, put it here. Leave empty to use the setup network.
#define WIFI_SSID_DEFAULT ""
#define WIFI_PASSWORD_DEFAULT ""
#define AP_SSID "Garden-Watering-AP"                // open network for first setup, page at 192.168.4.1
const uint32_t AP_AFTER_MS = 30UL * 1000UL;         // no router for this long -> open the setup network
const uint32_t AP_OFF_AFTER_MS = 15UL * 1000UL;     // router back for this long -> close it
const uint32_t WIFI_RETRY_MS = 30UL * 1000UL;       // how often to retry the router

// WiFi = "there is 220 V". Set to false for bench tests without WiFi.
const bool REQUIRE_WIFI_FOR_AUTOMATION = true;
const uint32_t OUTAGE_AFTER_MS = 2UL * 60UL * 1000UL;   // router gone this long = outage
const uint32_t RESTORE_DELAY_MS = 25UL * 1000UL;        // router back this long = power is back
const uint32_t OFF_RESEND_MS = 8UL * 1000UL;            // second OFF after power is back

// ---------- valve ----------
const uint16_t PRESS_MS = 500;          // optocoupler pulse length
const uint16_t PULSE_GAP_MS = 500;      // minimum pause between two pulses
const uint32_t MAX_WATERING_MS = 10UL * 60UL * 1000UL;   // hard limit, no mode can change it
const uint32_t COOLDOWN_MS = 30UL * 60UL * 1000UL;       // automatic pause after the limit was hit
const uint8_t MAX_BAD_READINGS = 3;

// ---------- sensors ----------
const uint32_t SENSOR_INTERVAL_MS = 5000;
// CALIBRATION: raw values from the web page (sensor card, "ADC"). DRY = in air, WET = in water to the mark.
const int SOIL_DRY_ADC[3] = {3200, 3200, 3200};
const int SOIL_WET_ADC[3] = {1300, 1300, 1300};
const int START_WATERING_PERCENT = 35;
const int STOP_WATERING_PERCENT = 55;
const uint8_t DEFAULT_HEAT_C = 35;      // heat warning threshold, changed on the web page

// ---------- time ----------
const long TZ_OFFSET_SEC = 4L * 3600L;  // Baku, UTC+4, no daylight saving
const uint32_t TIME_RETRY_MS = 60UL * 1000UL;

// ---------- weather (Open-Meteo, no key) ----------
const float WEATHER_LAT = 40.3636;      // Zira, Baku
const float WEATHER_LON = 50.2903;
const uint8_t WEATHER_LOOKAHEAD_H = 6;
const uint8_t FORECAST_DAYS = 7;        // the web page shows all days, the LCD only today and tomorrow
const uint32_t WEATHER_INTERVAL_MS = 30UL * 60UL * 1000UL;
const uint32_t WEATHER_RETRY_MS = 5UL * 60UL * 1000UL;
const uint32_t WEATHER_STALE_MS = 3UL * 60UL * 60UL * 1000UL;
const float RAIN_PROB_SKIP = 60.0f;     // % chance of rain within the lookahead
const float RAIN_MM_SKIP = 1.0f;        // mm expected within the lookahead
const float RAIN_NOW_MM = 0.2f;         // mm in the current hour = it is raining
const float FROST_SKIP_C = 3.0f;
const float WIND_SKIP_MS = 12.0f;       // m/s

// ---------- button and display ----------
const uint16_t DEBOUNCE_MS = 30;
const uint16_t LONG_PRESS_MS = 800;
const uint16_t DOUBLE_CLICK_MS = 350;
const uint32_t BACKLIGHT_TIMEOUT_MS = 30UL * 1000UL;
const uint32_t MENU_TIMEOUT_MS = 15UL * 1000UL;
const uint32_t MESSAGE_MS = 2000;
const uint32_t FORECAST_FLIP_MS = 3000; // today / tomorrow page switches by itself

// ---------- internet access (DuckDNS: the board tells the free name its current home IP) ----------
const uint32_t DDNS_INTERVAL_MS = 5UL * 60UL * 1000UL;
const uint32_t DDNS_RETRY_MS = 60UL * 1000UL;

// ---------- accounts ----------
const uint8_t ROLE_VIEWER = 0;          // only looks
const uint8_t ROLE_USER = 1;            // + picks a mode, starts / stops watering
const uint8_t ROLE_ADMIN = 2;           // everything: modes, settings, Wi-Fi, accounts
const uint8_t MAX_USERS = 6;
#define DEFAULT_ADMIN_NAME "admin"
#define DEFAULT_ADMIN_PASSWORD "admin1234"   // temporary: must be changed at the first login
const uint32_t AUTH_RESET_HOLD_MS = 10000;   // hold the button this long at power-on to reset the admin password
const uint32_t SESSION_MS = 12UL * 3600UL * 1000UL;
const uint8_t LOGIN_MAX_FAILS = 5;      // wrong passwords in a row, then a pause
const uint32_t LOGIN_LOCK_MS = 60UL * 1000UL;

// ---------- modes ----------
const uint8_t MAX_MODES = 8;
const uint8_t TRIG_NONE = 0;            // manual: nothing automatic
const uint8_t TRIG_SOIL = 1;            // continuous, by soil moisture
const uint8_t TRIG_TIME = 2;            // at up to 3 times of the day

// Button events
const uint8_t EV_SINGLE = 1;
const uint8_t EV_DOUBLE = 2;
const uint8_t EV_LONG = 3;
