/*
 * Garden watering assistant  -  STAGE 2
 * Target: ESP32-C3 SuperMini, Arduino framework
 *
 * The valve is controlled by two optocouplers wired across the ON and OFF
 * buttons of the remote. There is no feedback: the state is assumed.
 * LCD 1602 (HW-061) and AHT10 share I2C; power both from 3.3 V.
 *
 * STAGE 1 adds:
 *  - time from NTP (Baku, UTC+4)
 *  - modes as DATA (up to 8, saved in flash). Mode 0 "Manual" is built in and
 *    cannot be deleted. Defaults: Manual, Auto (soil), Morn+Eve (07:00 + 18:00)
 *  - WiFi lost for 2 min = "outage": automatic modes pause, nothing is marked
 *    as done. WiFi back for 25 s = valve OFF is sent, modes continue.
 *  - mode selection from the LCD menu and from the web page
 *
 * One control button (GPIO6 -> GND, internal pull-up):
 *   info screens : click = next page, double click = open menu,
 *                  hold = STOP the valve
 *   menu         : click = next item, double click = exit,
 *                  hold = run the selected item
 *
 * Hard limits that no mode can change: 10 min max watering, pause after it,
 * stop on soil sensor fault, emergency STOP by holding the button.
 */
 
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include "web_ui.h"
 
#define SOIL1 4
#define SOIL2 3
#define SOIL3 1
#define AHT10_SDA 8
#define AHT10_SCL 9
#define OPTO_ON 10
#define OPTO_OFF 7
#define BUTTON_PIN 6
 
const char *WIFI_SSID = "YOUR_WIFI_SSID";
const char *WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
 
const uint16_t PRESS_MS = 500;   // button press duration
 
const uint32_t SENSOR_INTERVAL_MS = 5000;
const uint32_t STATUS_INTERVAL_MS = 10000;
const uint32_t MAX_WATERING_MS = 10UL * 60UL * 1000UL;
const uint8_t MAX_BAD_READINGS = 3;
// Pause for automatic watering after the time limit was hit.
const uint32_t COOLDOWN_MS = 30UL * 60UL * 1000UL;
 
// Button timings
const uint16_t DEBOUNCE_MS = 30;
const uint16_t LONG_PRESS_MS = 800;
const uint16_t DOUBLE_CLICK_MS = 350;
 
// Time (Baku has no daylight saving: UTC+4 all year)
const long TZ_OFFSET_SEC = 4L * 3600L;
const uint32_t TIME_RETRY_MS = 60UL * 1000UL;
 
// WiFi = "there is 220 V". Set to false for bench tests without WiFi.
const bool REQUIRE_WIFI_FOR_AUTOMATION = true;
const uint32_t OUTAGE_AFTER_MS = 2UL * 60UL * 1000UL;   // WiFi must be gone this long
const uint32_t RESTORE_DELAY_MS = 25UL * 1000UL;        // WiFi must be back this long
const uint32_t OFF_RESEND_MS = 8UL * 1000UL;            // second OFF after restore
 
// Weather (Zira, Baku)
const float WEATHER_LAT = 40.3636;
const float WEATHER_LON = 50.2903;
const uint8_t WEATHER_LOOKAHEAD_H = 6;                 // hours of forecast to check
const uint32_t WEATHER_INTERVAL_MS = 30UL * 60UL * 1000UL;
const uint32_t WEATHER_RETRY_MS = 5UL * 60UL * 1000UL;
const uint32_t WEATHER_STALE_MS = 3UL * 60UL * 60UL * 1000UL;  // older data is ignored
const float RAIN_PROB_SKIP = 60.0f;   // % chance of rain within the lookahead
const float RAIN_MM_SKIP = 1.0f;      // mm expected within the lookahead
const float RAIN_NOW_MM = 0.2f;       // mm in the current hour = it is raining
const float FROST_SKIP_C = 3.0f;      // do not water below this temperature
const float WIND_SKIP_MS = 12.0f;     // m/s
 
// Display behaviour
const uint32_t BACKLIGHT_TIMEOUT_MS = 30UL * 1000UL;
const uint32_t MENU_TIMEOUT_MS = 15UL * 1000UL;
const uint32_t MESSAGE_MS = 2000;
 
// CALIBRATION: put your own raw values here (LCD page 2, line "R").
// DRY = sensor in air, WET = sensor in water up to the mark.
const int SOIL_DRY_ADC[3] = {3200, 3200, 3200};
const int SOIL_WET_ADC[3] = {1300, 1300, 1300};
const int START_WATERING_PERCENT = 35;
const int STOP_WATERING_PERCENT = 55;
 
// ---------- modes (data, not code) ----------
const uint8_t MAX_MODES = 8;
const uint8_t TRIG_NONE = 0;   // manual: nothing automatic
const uint8_t TRIG_SOIL = 1;   // continuous: checked every 5 s by soil moisture
const uint8_t TRIG_TIME = 2;   // at up to 3 times of the day
 
struct Mode {
  char name[13];
  uint8_t trigger;
  uint8_t timeCount;      // 0..3
  uint8_t useSoil;        // SOIL: start/stop thresholds. TIME: run only if soil <= soilStart
  uint8_t useWeather;     // skip on rain / frost / wind
  uint8_t useWindow;      // allowed time window (no watering in the midday heat)
  uint8_t soilStart;      // %
  uint8_t soilStop;       // %
  uint8_t afterOutage;    // 0 = continue, 1 = switch to Manual after a power outage
  uint16_t timeMin[3];    // minutes since midnight
  uint16_t winFrom;       // minutes since midnight
  uint16_t winTo;
  uint16_t durationSec;   // TIME: how long to water
  uint8_t reserved[8];    // [0..2] start kind per slot (0 clock, 1 sunrise, 2 sunset),
                          // [3..5] offset in minutes (int8), [6] 1 = no watering in heat
};
 
struct ModeStore {
  uint8_t version;
  uint8_t count;
  Mode modes[MAX_MODES];
};
 
Mode modes[MAX_MODES];
uint8_t modeCount = 0;
uint8_t activeMode = 0;
int32_t slotDone[3] = {-1, -1, -1};   // day*1440+minute of the last start of each slot
 
WebServer server(80);
Preferences preferences;
 
struct SoilReading {
  int raw[3] = {0, 0, 0};
  int percent[3] = {0, 0, 0};
  int averagePercent = 0;
  bool valid = false;
  bool fault[3] = {false, false, false};
};
 
SoilReading soil;
float airTemperature = NAN;
float airHumidity = NAN;
bool aht10Available = false;
bool watering = false;
uint32_t wateringStartedAt = 0;
uint32_t manualStopAt = 0;
uint8_t badReadings = 0;
String lastEvent = "Booted";
uint32_t lastSensorRead = 0;
uint32_t lastStatusPrint = 0;
bool cooldown = false;
uint32_t cooldownStartedAt = 0;
uint32_t lastDisplayUpdate = 0;
uint8_t lcdAddr = 0;
uint8_t lcdBl = 0x08;          // PCF8574 backlight bit (0x08 on, 0x00 off)
bool backlightOn = true;
 
// Outage state (WiFi gone = no 220 V = the valve cannot open)
bool outage = REQUIRE_WIFI_FOR_AUTOMATION;
bool outageFromBoot = true;
bool pickedDuringOutage = false;
uint32_t wifiUpSince = 0;
uint32_t wifiDownSince = 0;
bool offResendPending = false;
uint32_t offResendAt = 0;
uint32_t lastReconnect = 0;
uint32_t lastTimeSync = 0;
uint8_t heatThresholdC = 35;           // 0 = heat warning off
bool heatActive = false;
const uint32_t WEEK_STEP_MS = 3000;    // week page: next day every 3 s
const uint32_t WEEK_PAUSE_MS = 20000;  // a click freezes the page for 20 s
uint8_t weekDay = 0;
uint32_t weekPausedUntil = 0;
uint32_t weekLastStep = 0;
 
// Button events (plain constants, no enum: avoids Arduino prototype issues)
const uint8_t EV_SINGLE = 1;
const uint8_t EV_DOUBLE = 2;
const uint8_t EV_LONG = 3;
QueueHandle_t buttonQueue;
 
// UI state
const uint8_t UI_INFO = 0;
const uint8_t UI_MENU = 1;
const uint8_t PAGE_COUNT = 10;  // soil %, raw, air, water, wifi, rain check, time, today, week, sun
uint8_t uiMode = UI_INFO;
uint8_t uiPage = 0;
uint8_t menuIndex = 0;
uint32_t lastActivity = 0;
char msgA[20] = "", msgB[20] = "";
uint32_t msgUntil = 0;
 
// ---------- time ----------
bool timeValid() {
  return time(nullptr) > 1700000000L;
}
 
bool localNow(struct tm &t) {
  if (!timeValid()) return false;
  time_t n = time(nullptr);
  localtime_r(&n, &t);
  return true;
}
 
void maintainTime() {
  if (timeValid() || WiFi.status() != WL_CONNECTED) return;
  if (lastTimeSync != 0 && millis() - lastTimeSync < TIME_RETRY_MS) return;
  lastTimeSync = millis();
  configTime(TZ_OFFSET_SEC, 0, "pool.ntp.org", "time.google.com");
}
 
// ---------- sunrise / sunset (computed on the board, no internet needed) ----------
// Classic almanac formula, accuracy about 1-2 minutes. Result: minutes since local midnight.
bool sunEvent(bool rising, int yday, int &minutes) {
  const double rad = PI / 180.0;
  const double lngHour = WEATHER_LON / 15.0;
  const double t = (yday + 1) + ((rising ? 6.0 : 18.0) - lngHour) / 24.0;
  const double M = 0.9856 * t - 3.289;
  double L = M + 1.916 * sin(M * rad) + 0.020 * sin(2 * M * rad) + 282.634;
  L = fmod(L + 720.0, 360.0);
  double RA = atan(0.91764 * tan(L * rad)) / rad;
  RA = fmod(RA + 720.0, 360.0);
  RA += (floor(L / 90.0) * 90.0) - (floor(RA / 90.0) * 90.0);
  RA /= 15.0;
  const double sinDec = 0.39782 * sin(L * rad);
  const double cosDec = cos(asin(sinDec));
  const double cosH = (cos(90.833 * rad) - sinDec * sin(WEATHER_LAT * rad)) / (cosDec * cos(WEATHER_LAT * rad));
  if (cosH > 1.0 || cosH < -1.0) return false;
  double H = acos(cosH) / rad;
  if (rising) H = 360.0 - H;
  H /= 15.0;
  const double T = H + RA - 0.06571 * t - 6.622;
  const double UT = fmod(T - lngHour + 48.0, 24.0);
  const double local = fmod(UT + TZ_OFFSET_SEC / 3600.0 + 24.0, 24.0);
  minutes = (int)(local * 60.0 + 0.5) % 1440;
  return true;
}
 
// Start minute of slot i of a mode for the given day (clock time or sun +- offset). -1 = unknown.
int slotMinute(const Mode &m, uint8_t i, int yday) {
  const uint8_t kind = m.reserved[i];
  if (kind == 0) return m.timeMin[i];
  int ev;
  if (!sunEvent(kind == 1, yday, ev)) return -1;
  const int v = ev + (int8_t)m.reserved[3 + i];
  return ((v % 1440) + 1440) % 1440;
}
 
// WMO weather code -> short English word for the LCD
const char *wxWord(int c) {
  if (c == 0) return "Clear";
  if (c <= 3) return "Cloudy";
  if (c == 45 || c == 48) return "Fog";
  if (c >= 51 && c <= 67) return "Rain";
  if (c >= 71 && c <= 77) return "Snow";
  if (c >= 80 && c <= 82) return "Showers";
  if (c >= 85 && c <= 86) return "Snow";
  if (c >= 95) return "Storm";
  return "Cloudy";
}
 
// ---------- weather ----------
struct WeatherData {
  bool valid = false;
  float temp = 0;        // C
  float wind = 0;        // m/s
  float rainNow = 0;     // mm in the current hour
  float rainProb = 0;    // max % within the lookahead
  float rainMm = 0;      // total mm within the lookahead
  bool dailyValid = false;   // 7-day forecast, index 0 = today
  float dMax[7] = {0};
  float dMin[7] = {0};
  float dRain[7] = {0};      // max rain probability, %
  float dCode[7] = {0};      // WMO weather code
  uint32_t updatedAt = 0;
};
WeatherData weather;
bool weatherEnabled = true;
 
// Tiny JSON helpers on plain C strings (no external library needed).
bool jsonNumber(const char *from, const char *key, float &out) {
  char k[40];
  snprintf(k, sizeof(k), "\"%s\":", key);
  const char *p = strstr(from, k);
  if (!p) return false;
  p += strlen(k);
  if (*p == 'n') return false;   // null
  out = atof(p);
  return true;
}
 
bool jsonArray(const char *from, const char *key, float &maxv, float &sum) {
  char k[48];
  snprintf(k, sizeof(k), "\"%s\":[", key);
  const char *p = strstr(from, k);
  if (!p) return false;
  p += strlen(k);
  maxv = 0;
  sum = 0;
  while (*p && *p != ']') {
    if (*p != 'n') {
      float v = atof(p);
      if (v > maxv) maxv = v;
      sum += v;
    }
    while (*p && *p != ',' && *p != ']') ++p;   // next element
    if (*p == ',') ++p;
  }
  return true;
}
 
int jsonFloats(const char *from, const char *key, float *out, int maxN) {
  char k[48];
  snprintf(k, sizeof(k), "\"%s\":[", key);
  const char *p = strstr(from, k);
  if (!p) return 0;
  p += strlen(k);
  int n = 0;
  while (*p && *p != ']' && n < maxN) {
    out[n++] = (*p == 'n') ? 0 : atof(p);
    while (*p && *p != ',' && *p != ']') ++p;
    if (*p == ',') ++p;
  }
  return n;
}
 
bool parseWeather(const char *body) {
  const char *c = strstr(body, "\"current\":{");
  const char *h = strstr(body, "\"hourly\":{");
  if (!c || !h) return false;
  WeatherData w;
  float dummy = 0;
  if (!jsonNumber(c, "temperature_2m", w.temp)) return false;
  jsonNumber(c, "wind_speed_10m", w.wind);
  jsonNumber(c, "precipitation", w.rainNow);
  if (!jsonArray(h, "precipitation_probability", w.rainProb, dummy)) w.rainProb = 0;
  if (!jsonArray(h, "precipitation", dummy, w.rainMm)) w.rainMm = 0;
  const char *d = strstr(body, "\"daily\":{");
  if (d) {
    w.dailyValid = jsonFloats(d, "temperature_2m_max", w.dMax, 7) == 7 &&
                   jsonFloats(d, "temperature_2m_min", w.dMin, 7) == 7;
    jsonFloats(d, "precipitation_probability_max", w.dRain, 7);
    jsonFloats(d, "weather_code", w.dCode, 7);
  }
  w.valid = true;
  w.updatedAt = millis();
  weather = w;
  return true;
}
 
bool fetchWeather() {
  WiFiClientSecure client;
  client.setInsecure();   // public weather data, no secrets are sent
  HTTPClient http;
  String url = String("https://api.open-meteo.com/v1/forecast?latitude=") + String(WEATHER_LAT, 4) +
               "&longitude=" + String(WEATHER_LON, 4) +
               "&current=temperature_2m,precipitation,wind_speed_10m" +
               "&hourly=precipitation_probability,precipitation" +
               "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max,weather_code&forecast_days=7" +
               "&forecast_hours=" + String((int)WEATHER_LOOKAHEAD_H) +
               "&wind_speed_unit=ms&timezone=auto";
  http.setTimeout(8000);
  if (!http.begin(client, url)) return false;
  const int code = http.GET();
  if (code != 200) {
    http.end();
    return false;
  }
  String body = http.getString();
  http.end();
  return parseWeather(body.c_str());
}
 
void weatherTask(void *) {
  vTaskDelay(pdMS_TO_TICKS(10000));   // let Wi-Fi come up
  for (;;) {
    uint32_t wait = 60000;            // disabled: check the switch every minute
    if (weatherEnabled && WiFi.status() == WL_CONNECTED) {
      wait = fetchWeather() ? WEATHER_INTERVAL_MS : WEATHER_RETRY_MS;
    }
    vTaskDelay(pdMS_TO_TICKS(wait));
  }
}
 
// nullptr = weather does not forbid watering (or is unknown/disabled/stale).
const char *weatherBlockReason() {
  if (!weatherEnabled || !weather.valid) return nullptr;
  if (millis() - weather.updatedAt > WEATHER_STALE_MS) return nullptr;
  if (weather.temp < FROST_SKIP_C) return "frost";
  if (weather.rainNow >= RAIN_NOW_MM || weather.rainMm >= RAIN_MM_SKIP) return "raining";
  if (weather.rainProb >= RAIN_PROB_SKIP) return "rain expected";
  if (weather.wind >= WIND_SKIP_MS) return "strong wind";
  return nullptr;
}
 
void setWeatherEnabled(bool on) {
  weatherEnabled = on;
  preferences.putBool("wx", on);
  lastEvent = String("Weather logic ") + (on ? "enabled" : "disabled");
}
 
// ---------- sensors ----------
int soilPercent(uint8_t i, int raw) {
  long p = map(raw, SOIL_DRY_ADC[i], SOIL_WET_ADC[i], 0, 100);
  return constrain(p, 0L, 100L);
}
 
bool readSoilSensors() {
  const uint8_t pins[3] = {SOIL1, SOIL2, SOIL3};
  soil.valid = true;
  int total = 0;
  for (uint8_t i = 0; i < 3; ++i) {
    uint32_t sum = 0;
    for (uint8_t n = 0; n < 16; ++n) {
      sum += analogRead(pins[i]);
      delay(2);
    }
    soil.raw[i] = sum / 16;
    // A saturated or near-zero ADC value is treated as a fault.
    soil.fault[i] = soil.raw[i] < 20 || soil.raw[i] > 4080;
    if (soil.fault[i]) soil.valid = false;
    soil.percent[i] = soilPercent(i, soil.raw[i]);
    total += soil.percent[i];
  }
  soil.averagePercent = total / 3;
  return soil.valid;
}
 
void initAHT10() {
  Wire.beginTransmission(0x38);
  Wire.write(0xE1);
  Wire.write(0x08);
  Wire.write(0x00);
  Wire.endTransmission();
  delay(20);
}
 
bool readAHT10() {
  Wire.beginTransmission(0x38);
  Wire.write(0xAC);
  Wire.write(0x33);
  Wire.write(0x00);
  if (Wire.endTransmission() != 0) return false;
 
  delay(80);
  if (Wire.requestFrom(0x38, 6) != 6) return false;
 
  uint8_t data[6];
  for (uint8_t i = 0; i < 6; ++i) data[i] = Wire.read();
  if (data[0] & 0x80) return false;    // still measuring
  if (!(data[0] & 0x08)) return false; // not calibrated
 
  uint32_t humidityRaw = ((uint32_t)data[1] << 12) |
                         ((uint32_t)data[2] << 4) | (data[3] >> 4);
  uint32_t temperatureRaw = (((uint32_t)data[3] & 0x0F) << 16) |
                            ((uint32_t)data[4] << 8) | data[5];
  airHumidity = (humidityRaw * 100.0f) / 1048576.0f;
  airTemperature = (temperatureRaw * 200.0f) / 1048576.0f - 50.0f;
  return airHumidity >= 0 && airHumidity <= 100 && airTemperature > -50 && airTemperature < 100;
}
 
// ---------- LCD 1602 + PCF8574 ----------
bool i2cPing(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}
 
void lcdNibble(uint8_t v) {
  Wire.beginTransmission(lcdAddr);
  Wire.write(v | lcdBl | 0x04);       // backlight + E=1
  Wire.endTransmission();
  Wire.beginTransmission(lcdAddr);
  Wire.write(v | lcdBl);               // backlight, E=0
  Wire.endTransmission();
  delayMicroseconds(60);
}
 
void lcdSend(uint8_t v, uint8_t rs) {
  lcdNibble((v & 0xF0) | rs);
  lcdNibble(((v << 4) & 0xF0) | rs);
}
 
void lcdCommand(uint8_t c) {
  lcdSend(c, 0);
  delay(2);
}
 
void lcdLine(uint8_t row, const char *text) {
  if (!lcdAddr) return;
  lcdCommand(row ? 0xC0 : 0x80);
  for (uint8_t i = 0; i < 16; ++i) lcdSend(*text ? *text++ : ' ', 1);
}
 
void lcdSetBacklight(bool on) {
  backlightOn = on;
  lcdBl = on ? 0x08 : 0x00;
  if (!lcdAddr) return;
  Wire.beginTransmission(lcdAddr);
  Wire.write(lcdBl);
  Wire.endTransmission();
}
 
bool lcdReady() {
  if (lcdAddr && i2cPing(lcdAddr)) return true;
  lcdAddr = 0;
  uint8_t found = i2cPing(0x27) ? 0x27 : (i2cPing(0x3F) ? 0x3F : 0);
  if (!found) return false;
  lcdAddr = found;
  delay(50);
  lcdNibble(0x30); delay(5);
  lcdNibble(0x30); delay(1);
  lcdNibble(0x30); delay(1);
  lcdNibble(0x20); delay(1);
  lcdCommand(0x28);
  lcdCommand(0x0C);
  lcdCommand(0x01);
  lcdCommand(0x06);
  return true;
}
 
void showMessage(const char *a, const char *b) {
  snprintf(msgA, sizeof(msgA), "%s", a);
  snprintf(msgB, sizeof(msgB), "%s", b);
  msgUntil = millis() + MESSAGE_MS;
}
 
// ---------- optocouplers ----------
void pressButton(uint8_t pin) {
  digitalWrite(pin, HIGH);
  delay(PRESS_MS);
  digitalWrite(pin, LOW);
}
 
void sendValveCommand(bool on) {
  pressButton(on ? OPTO_ON : OPTO_OFF);
}
 
void startWatering(const char *reason) {
  if (watering) return;
  watering = true;
  wateringStartedAt = millis();
  sendValveCommand(true);
  lastEvent = String("Watering started: ") + reason;
}
 
void stopWatering(const char *reason) {
  if (!watering) return;
  watering = false;
  manualStopAt = 0;
  sendValveCommand(false);
  lastEvent = String("Watering stopped: ") + reason;
}
 
void stopByTimeLimit() {
  stopWatering("maximum watering time reached");
  cooldown = true;
  cooldownStartedAt = millis();
}
 
void emergencyStop() {
  if (watering) stopWatering("button");
  else sendValveCommand(false);
  showMessage("Valve STOP", "OFF sent");
}
 
// ---------- mode storage ----------
void sanitizeMode(Mode &m) {
  m.name[12] = 0;
  for (uint8_t i = 0; m.name[i]; ++i) {
    const char c = m.name[i];
    if (!(isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_' || c == '+')) m.name[i] = '_';
  }
  if (m.name[0] == 0) strcpy(m.name, "Mode");
  if (m.trigger > TRIG_TIME) m.trigger = TRIG_NONE;
  if (m.timeCount > 3) m.timeCount = 3;
  for (uint8_t i = 0; i < 3; ++i) if (m.timeMin[i] >= 1440) m.timeMin[i] = 0;
  if (m.winFrom >= 1440) m.winFrom = 0;
  if (m.winTo >= 1440) m.winTo = 0;
  if (m.soilStart > 100) m.soilStart = 100;
  if (m.soilStop > 100) m.soilStop = 100;
  if ((m.trigger == TRIG_SOIL || m.useSoil) && m.soilStop <= m.soilStart) m.soilStop = min(100, (int)m.soilStart + 10);
  if (m.durationSec < 5 || m.durationSec > 600) m.durationSec = 300;
  if (m.afterOutage > 1) m.afterOutage = 0;
  for (uint8_t i = 0; i < 3; ++i) if (m.reserved[i] > 2) m.reserved[i] = 0;
  m.reserved[6] = m.reserved[6] ? 1 : 0;
  m.useSoil = m.useSoil ? 1 : 0;
  m.useWeather = m.useWeather ? 1 : 0;
  m.useWindow = m.useWindow ? 1 : 0;
  if (m.trigger == TRIG_SOIL) m.useSoil = 1;   // a soil mode without soil makes no sense
}
 
void setDefaultModes() {
  memset(modes, 0, sizeof(modes));
  // 0: Manual (built in)
  strcpy(modes[0].name, "Manual");
  modes[0].trigger = TRIG_NONE;
  // 1: Auto = the old behaviour
  strcpy(modes[1].name, "Auto");
  modes[1].trigger = TRIG_SOIL;
  modes[1].useSoil = 1;
  modes[1].soilStart = START_WATERING_PERCENT;
  modes[1].soilStop = STOP_WATERING_PERCENT;
  modes[1].useWeather = 1;
  modes[1].afterOutage = 0;
  // 2: morning + evening, only if the soil is not wet
  strcpy(modes[2].name, "Morn+Eve");
  modes[2].trigger = TRIG_TIME;
  modes[2].timeCount = 2;
  modes[2].timeMin[0] = 7 * 60;
  modes[2].timeMin[1] = 18 * 60;
  modes[2].durationSec = 300;
  modes[2].useSoil = 1;
  modes[2].soilStart = 45;
  modes[2].soilStop = 60;
  modes[2].useWeather = 1;
  modes[2].afterOutage = 0;
  for (uint8_t i = 0; i < 3; ++i) sanitizeMode(modes[i]);
  modeCount = 3;
  activeMode = 0;
}
 
void saveModes() {
  ModeStore s;
  memset(&s, 0, sizeof(s));
  s.version = 1;
  s.count = modeCount;
  memcpy(s.modes, modes, sizeof(modes));
  preferences.putBytes("modes", &s, sizeof(s));
}
 
bool loadModes() {
  if (preferences.getBytesLength("modes") != sizeof(ModeStore)) return false;
  ModeStore s;
  preferences.getBytes("modes", &s, sizeof(s));
  if (s.version != 1 || s.count < 1 || s.count > MAX_MODES) return false;
  memcpy(modes, s.modes, sizeof(modes));
  modeCount = s.count;
  for (uint8_t i = 0; i < modeCount; ++i) sanitizeMode(modes[i]);
  // Mode 0 is always Manual
  memset(&modes[0], 0, sizeof(Mode));
  strcpy(modes[0].name, "Manual");
  modes[0].trigger = TRIG_NONE;
  sanitizeMode(modes[0]);
  return true;
}
 
void setActiveMode(uint8_t idx, bool byUser) {
  if (idx >= modeCount) idx = 0;
  if (idx != activeMode) {
    stopWatering("mode changed");
    for (uint8_t i = 0; i < 3; ++i) slotDone[i] = -1;
    badReadings = 0;
  }
  activeMode = idx;
  preferences.putUChar("act", activeMode);
  if (byUser && outage) pickedDuringOutage = true;
  lastEvent = String("Mode: ") + modes[activeMode].name;
}
 
// ---------- mode engine ----------
// nullptr = nothing forbids watering right now.
const char *blockReason(const Mode &m) {
  if (m.useWindow) {
    struct tm t;
    if (!localNow(t)) return "no time yet";
    const int mn = t.tm_hour * 60 + t.tm_min;
    const bool inside = (m.winFrom <= m.winTo) ? (mn >= m.winFrom && mn < m.winTo)
                                               : (mn >= m.winFrom || mn < m.winTo);
    if (!inside) return "outside time window";
  }
  if (m.reserved[6] && heatActive) return "heat";
  if (m.useWeather) return weatherBlockReason();
  return nullptr;
}
 
bool nextSlotText(char *buf, size_t n) {
  const Mode &m = modes[activeMode];
  struct tm t;
  if (m.trigger != TRIG_TIME || m.timeCount == 0 || !localNow(t)) return false;
  const int nowMin = t.tm_hour * 60 + t.tm_min;
  int best = 5000, bestMin = 0;
  for (uint8_t i = 0; i < m.timeCount; ++i) {
    const int sm = slotMinute(m, i, t.tm_yday);
    if (sm < 0) continue;
    int d = (sm - nowMin + 1440) % 1440;
    if (d == 0 && slotDone[i] == t.tm_yday * 1440 + nowMin) d = 1440;
    if (d < best) {
      best = d;
      bestMin = sm;
    }
  }
  if (best == 5000) return false;
  snprintf(buf, n, "%02d:%02d", bestMin / 60, bestMin % 60);
  return true;
}
 
void evaluateAutomation() {
  if (activeMode == 0) return;          // Manual: nothing automatic
  if (outage) return;                    // no WiFi = no 220 V: skip, mark nothing as done
  const Mode &m = modes[activeMode];
  if (m.trigger == TRIG_NONE) return;
 
  if (m.useSoil) {
    if (!soil.valid) {
      if (badReadings < MAX_BAD_READINGS) ++badReadings;
      if (badReadings >= MAX_BAD_READINGS) stopWatering("sensor fault");
      return;
    }
    badReadings = 0;
  }
  if (cooldown && millis() - cooldownStartedAt >= COOLDOWN_MS) cooldown = false;
 
  const char *block = blockReason(m);
  if (watering && millis() - wateringStartedAt >= MAX_WATERING_MS) {
    stopByTimeLimit();
    return;
  }
  if (watering && block) {
    stopWatering(block);
    return;
  }
 
  if (m.trigger == TRIG_SOIL) {
    if (!watering && !cooldown && soil.averagePercent <= m.soilStart) {
      if (block) lastEvent = String("Watering skipped: ") + block;
      else startWatering("soil is dry");
    } else if (watering && soil.averagePercent >= m.soilStop) {
      stopWatering("soil is wet");
    }
    return;
  }
 
  // TRIG_TIME
  if (watering) {
    if (m.useSoil && soil.averagePercent >= m.soilStop) stopWatering("soil is wet");
    return;   // otherwise the duration timer in loop() stops it
  }
  struct tm t;
  if (!localNow(t)) return;               // no time = no timed watering
  const int nowMin = t.tm_hour * 60 + t.tm_min;
  const int32_t key = t.tm_yday * 1440 + nowMin;
  for (uint8_t i = 0; i < m.timeCount; ++i) {
    if (slotMinute(m, i, t.tm_yday) != nowMin || slotDone[i] == key) continue;
    slotDone[i] = key;                    // each slot fires once; missed slots are not caught up
    if (cooldown) lastEvent = "Schedule skipped: pause";
    else if (block) lastEvent = String("Schedule skipped: ") + block;
    else if (m.useSoil && soil.averagePercent > m.soilStart) lastEvent = "Schedule skipped: soil not dry";
    else {
      startWatering("schedule");
      uint32_t sec = m.durationSec;
      if (sec > MAX_WATERING_MS / 1000UL) sec = MAX_WATERING_MS / 1000UL;
      manualStopAt = millis() + sec * 1000UL;
    }
    break;
  }
}
 
void startManualWatering(uint32_t seconds) {
  startWatering("manual command");
  manualStopAt = millis() + seconds * 1000UL;
}
 
// ---------- outage logic ----------
void startOutage() {
  outage = true;
  outageFromBoot = false;
  pickedDuringOutage = false;
  if (watering) {
    // The OFF pulse would go nowhere. Just forget the run; OFF is sent when power is back.
    watering = false;
    manualStopAt = 0;
    lastEvent = "Watering interrupted: WiFi/power lost";
  } else {
    lastEvent = "WiFi lost: automation paused";
  }
}
 
void endOutage() {
  outage = false;
  if (watering && !outageFromBoot) {
    watering = false;                    // an interrupted run is not resumed
    manualStopAt = 0;
  }
  cooldown = false;
  if (!watering) {
    sendValveCommand(false);             // start from a known state
    offResendPending = true;
    offResendAt = millis() + OFF_RESEND_MS;
  }
  if (!outageFromBoot) {
    lastEvent = "Power/WiFi back: valve OFF sent";
    if (modes[activeMode].afterOutage == 1 && activeMode != 0 && !pickedDuringOutage) {
      setActiveMode(0, false);
      lastEvent = "Power back: switched to Manual";
    }
  }
  outageFromBoot = false;
}
 
void updateWifiState() {
  const uint32_t now = millis();
  if (WiFi.status() != WL_CONNECTED && now - lastReconnect >= 30000UL) {
    lastReconnect = now;
    WiFi.reconnect();
  }
  if (!REQUIRE_WIFI_FOR_AUTOMATION) {
    outage = false;
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    wifiDownSince = 0;
    if (wifiUpSince == 0) wifiUpSince = now;
    if (outage && now - wifiUpSince >= RESTORE_DELAY_MS) endOutage();
  } else {
    wifiUpSince = 0;
    if (wifiDownSince == 0) wifiDownSince = now;
    if (!outage && now - wifiDownSince >= OUTAGE_AFTER_MS) startOutage();
  }
  if (offResendPending && (int32_t)(now - offResendAt) >= 0) {
    offResendPending = false;
    if (!watering) sendValveCommand(false);
  }
}
 
// ---------- heat warning and week page ----------
void tickHeat() {
  if (heatThresholdC == 0 || !aht10Available) {
    heatActive = false;
    return;
  }
  if (!heatActive && airTemperature >= heatThresholdC) {
    heatActive = true;
    lastActivity = millis();
    lcdSetBacklight(true);               // wake the screen once per hot spell
    char b[20];
    snprintf(b, sizeof(b), "HEAT %.0fC", airTemperature);
    showMessage("HOT WEATHER!", b);
    lastEvent = String("Heat warning ") + String(airTemperature, 0) + " C";
  } else if (heatActive && airTemperature < heatThresholdC - 1) {
    heatActive = false;
  }
}
 
void tickWeekPage() {
  static uint8_t lastPage = 255;
  const uint32_t now = millis();
  if (uiMode == UI_INFO && uiPage == 8 && lastPage != 8) {
    weekDay = 0;
    weekPausedUntil = 0;
    weekLastStep = now;
  }
  lastPage = (uiMode == UI_INFO) ? uiPage : 255;
  if (uiPage != 8 || uiMode != UI_INFO) return;
  if (weekPausedUntil != 0) {
    if ((int32_t)(now - weekPausedUntil) < 0) return;
    weekPausedUntil = 0;                 // pause is over: scroll again
    weekLastStep = now;
  }
  if (now - weekLastStep >= WEEK_STEP_MS) {
    weekLastStep = now;
    weekDay = (weekDay + 1) % 7;
  }
}
 
// ---------- menu ----------
uint8_t menuCount() {
  return modeCount + 4;   // modes..., Water 1 min, Water 5 min, STOP valve, Weather on/off
}
 
void runMenuItem(uint8_t item) {
  const uint8_t n = modeCount;
  if (item < n) {
    setActiveMode(item, true);
    showMessage("Mode selected:", modes[item].name);
  } else if (item == n || item == n + 1) {
    const uint32_t seconds = (item == n) ? 60 : 300;
    if (activeMode != 0) setActiveMode(0, true);   // manual watering needs Manual
    startManualWatering(seconds);
    showMessage("MANUAL mode", item == n ? "Watering 1 min" : "Watering 5 min");
  } else if (item == n + 2) {
    emergencyStop();
  } else {
    setWeatherEnabled(!weatherEnabled);
    showMessage("Weather logic", weatherEnabled ? "ON" : "OFF");
  }
}
 
void updateDisplay() {
  if (!backlightOn) return;   // nobody is looking: no I2C traffic
  if (!lcdReady()) return;
  char a[32], b[32];
 
  if (msgUntil != 0 && (int32_t)(millis() - msgUntil) < 0) {
    lcdLine(0, msgA);
    lcdLine(1, msgB);
    return;
  }
  msgUntil = 0;
 
  const uint8_t n = modeCount;
  if (uiMode == UI_MENU) {
    snprintf(a, sizeof(a), "Menu %d/%d (hold)", menuIndex + 1, menuCount());
    if (menuIndex < n) snprintf(b, sizeof(b), "> %.12s%s", modes[menuIndex].name, menuIndex == activeMode ? " *" : "");
    else if (menuIndex == n) snprintf(b, sizeof(b), "> Water 1 min");
    else if (menuIndex == n + 1) snprintf(b, sizeof(b), "> Water 5 min");
    else if (menuIndex == n + 2) snprintf(b, sizeof(b), "> STOP valve");
    else snprintf(b, sizeof(b), "> Weather %s", weatherEnabled ? "ON" : "OFF");
  } else if (uiPage == 0) {
    char p[3][5];
    for (uint8_t i = 0; i < 3; ++i) {
      if (soil.fault[i]) snprintf(p[i], 5, "---");
      else snprintf(p[i], 5, "%d", soil.percent[i]);
    }
    snprintf(a, sizeof(a), "Soil%%%3s %3s %3s", p[0], p[1], p[2]);
    if (soil.valid) snprintf(b, sizeof(b), "Avg %d%%  %.6s", soil.averagePercent, modes[activeMode].name);
    else snprintf(b, sizeof(b), "SOIL FAULT %s%s%s", soil.fault[0] ? "1" : "",
                  soil.fault[1] ? "2" : "", soil.fault[2] ? "3" : "");
  } else if (uiPage == 1) {
    snprintf(a, sizeof(a), "Raw ADC values");
    snprintf(b, sizeof(b), "%4d %4d %4d", soil.raw[0], soil.raw[1], soil.raw[2]);
  } else if (uiPage == 2) {
    if (aht10Available) {
      snprintf(a, sizeof(a), "Temp: %.1f C", airTemperature);
      snprintf(b, sizeof(b), "Humidity: %.0f %%", airHumidity);
    } else {
      snprintf(a, sizeof(a), "AHT10 error");
      snprintf(b, sizeof(b), "check wiring");
    }
  } else if (uiPage == 3) {
    if (watering) {
      snprintf(a, sizeof(a), "Water ON %lus", (unsigned long)((millis() - wateringStartedAt) / 1000));
    } else if (activeMode != 0 && cooldown) {
      snprintf(a, sizeof(a), "Water PAUSE");
    } else {
      snprintf(a, sizeof(a), "Water OFF");
    }
    if (outage) snprintf(b, sizeof(b), "NO WIFI-valve?");
    else snprintf(b, sizeof(b), "Mode:%.10s", modes[activeMode].name);
  } else if (uiPage == 5) {
    const char *block = weatherBlockReason();
    if (!weatherEnabled) {
      snprintf(a, sizeof(a), "Weather OFF");
      snprintf(b, sizeof(b), "enable in menu");
    } else if (!weather.valid) {
      snprintf(a, sizeof(a), "Weather: no data");
      snprintf(b, sizeof(b), "waiting...");
    } else {
      snprintf(a, sizeof(a), "Rain %.0f%% in %dh", weather.rainProb, (int)WEATHER_LOOKAHEAD_H);
      snprintf(b, sizeof(b), "T%.0fC W%.0fm/s %s", weather.temp, weather.wind, block ? "SKIP" : "OK");
    }
  } else if (uiPage == 6) {
    struct tm t;
    if (localNow(t)) {
      snprintf(a, sizeof(a), "%02d:%02d %.10s", t.tm_hour, t.tm_min, modes[activeMode].name);
      char nx[8];
      if (nextSlotText(nx, sizeof(nx))) snprintf(b, sizeof(b), "Next %s %us", nx, modes[activeMode].durationSec);
      else snprintf(b, sizeof(b), "%02d.%02d.%04d", t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);
    } else {
      snprintf(a, sizeof(a), "No time (NTP)");
      snprintf(b, sizeof(b), "waiting WiFi");
    }
  } else if (uiPage == 7 || uiPage == 8) {
    const bool old = weather.valid && millis() - weather.updatedAt > WEATHER_STALE_MS;
    if (!weatherEnabled) {
      snprintf(a, sizeof(a), "Weather OFF");
      snprintf(b, sizeof(b), "enable in menu");
    } else if (!weather.valid || !weather.dailyValid) {
      snprintf(a, sizeof(a), "Forecast: none");
      snprintf(b, sizeof(b), "waiting...");
    } else if (uiPage == 7) {
      snprintf(a, sizeof(a), "Today %.0f/%.0fC%s", weather.dMax[0], weather.dMin[0], old ? " old" : "");
      snprintf(b, sizeof(b), "Rain %.0f%% %s", weather.dRain[0], wxWord((int)weather.dCode[0]));
    } else {
      static const char *DN[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
      struct tm t;
      char dn[8];
      if (localNow(t)) snprintf(dn, sizeof(dn), "%s", DN[(t.tm_wday + weekDay) % 7]);
      else snprintf(dn, sizeof(dn), "D+%d", weekDay);
      snprintf(a, sizeof(a), "%s %.0f/%.0fC%s", dn, weather.dMax[weekDay], weather.dMin[weekDay],
               weekPausedUntil ? " ||" : (old ? " old" : ""));
      snprintf(b, sizeof(b), "Rain %.0f%% %s", weather.dRain[weekDay], wxWord((int)weather.dCode[weekDay]));
    }
  } else if (uiPage == 9) {
    struct tm t;
    int sr, ss;
    if (localNow(t) && sunEvent(true, t.tm_yday, sr) && sunEvent(false, t.tm_yday, ss)) {
      snprintf(a, sizeof(a), "Sunrise %02d:%02d", sr / 60, sr % 60);
      snprintf(b, sizeof(b), "Sunset  %02d:%02d", ss / 60, ss % 60);
    } else {
      snprintf(a, sizeof(a), "Sun: no time");
      snprintf(b, sizeof(b), "waiting WiFi");
    }
  } else {
    if (WiFi.status() == WL_CONNECTED) {
      snprintf(a, sizeof(a), outage ? "WiFi back, wait" : "WiFi connected");
      snprintf(b, sizeof(b), "%s", WiFi.localIP().toString().c_str());
    } else {
      snprintf(a, sizeof(a), "WiFi offline");
      snprintf(b, sizeof(b), "no connection");
    }
  }
  lcdLine(0, a);
  lcdLine(1, b);
}
 
// ---------- single control button ----------
// Runs in its own task, so a press is not lost while loop() is busy
// (sensor reads, 500 ms optocoupler pulses). Events go to a queue.
void sendButtonEvent(uint8_t ev) {
  xQueueSend(buttonQueue, &ev, 0);
}
 
void buttonTask(void *) {
  bool raw = digitalRead(BUTTON_PIN);
  bool lastRaw = raw;
  bool stable = raw;
  uint32_t rawChangedAt = millis();
  uint32_t pressedAt = millis();
  uint32_t releasedAt = 0;
  uint8_t clicks = 0;
  // If the button is already held at boot, ignore it until released.
  bool longSent = (raw == LOW);
 
  for (;;) {
    const uint32_t now = millis();
    raw = digitalRead(BUTTON_PIN);
    if (raw != lastRaw) {
      lastRaw = raw;
      rawChangedAt = now;
    }
    if (raw != stable && now - rawChangedAt >= DEBOUNCE_MS) {
      stable = raw;
      if (stable == LOW) {
        pressedAt = now;
      } else {
        if (!longSent) {
          ++clicks;
          releasedAt = now;
        }
        longSent = false;
      }
    }
    if (stable == LOW && !longSent && now - pressedAt >= LONG_PRESS_MS) {
      longSent = true;
      clicks = 0;
      sendButtonEvent(EV_LONG);
    }
    if (stable == HIGH && clicks > 0 && now - releasedAt >= DOUBLE_CLICK_MS) {
      sendButtonEvent(clicks >= 2 ? EV_DOUBLE : EV_SINGLE);
      clicks = 0;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
 
void handleButtonEvents() {
  uint8_t ev;
  bool changed = false;
  while (xQueueReceive(buttonQueue, &ev, 0) == pdTRUE) {
    lastActivity = millis();
    changed = true;
    msgUntil = 0;                // a new press clears any status message
    if (!backlightOn) {          // first press only wakes the display
      lcdSetBacklight(true);
      continue;
    }
    if (uiMode == UI_INFO) {
      if (ev == EV_SINGLE) {
        if (uiPage == 8 && weather.valid && weather.dailyValid) {
          // week page: the first click freezes the day, further clicks step through the days
          const uint32_t t0 = millis();
          if (weekPausedUntil == 0 || (int32_t)(t0 - weekPausedUntil) >= 0) {
            weekPausedUntil = t0 + WEEK_PAUSE_MS;
          } else if (++weekDay >= 7) {
            weekDay = 0;
            weekPausedUntil = 0;
            uiPage = (uiPage + 1) % PAGE_COUNT;
          } else {
            weekPausedUntil = t0 + WEEK_PAUSE_MS;
          }
        } else {
          uiPage = (uiPage + 1) % PAGE_COUNT;
        }
      } else if (ev == EV_DOUBLE) {
        uiMode = UI_MENU;
        menuIndex = activeMode < modeCount ? activeMode : 0;   // start on the current mode
      } else {
        emergencyStop();         // hold on info screen = emergency STOP
      }
    } else {
      if (ev == EV_SINGLE) {
        menuIndex = (menuIndex + 1) % menuCount();
      } else if (ev == EV_DOUBLE) {
        uiMode = UI_INFO;
      } else {
        runMenuItem(menuIndex);
        uiMode = UI_INFO;
        uiPage = 3;              // show the water page after an action
      }
    }
  }
  if (changed) {
    updateDisplay();
    lastDisplayUpdate = millis();
  }
}
 
void handleDisplayTimeouts() {
  const uint32_t now = millis();
  if (uiMode == UI_MENU && now - lastActivity >= MENU_TIMEOUT_MS) uiMode = UI_INFO;
  if (backlightOn && now - lastActivity >= BACKLIGHT_TIMEOUT_MS) {
    uiMode = UI_INFO;
    lcdSetBacklight(false);
  }
}
 
// ---------- web ----------
String jsonStatus() {
  const Mode &am = modes[activeMode];
  String json = "{";
  json += "\"modeId\":" + String(activeMode) + ",";
  json += "\"modeName\":\"" + String(am.name) + "\",";
  json += "\"manual\":" + String(activeMode == 0 ? "true" : "false") + ",";
  json += "\"watering\":" + String(watering ? "true" : "false") + ",";
  json += "\"soilRaw\":[" + String(soil.raw[0]) + "," + String(soil.raw[1]) + "," + String(soil.raw[2]) + "],";
  json += "\"soilPercent\":[" + String(soil.percent[0]) + "," + String(soil.percent[1]) + "," + String(soil.percent[2]) + "],";
  json += "\"soilAverage\":" + String(soil.averagePercent) + ",";
  json += "\"temperature\":" + (isnan(airTemperature) ? String("null") : String(airTemperature, 1));
  json += ",\"humidity\":" + (isnan(airHumidity) ? String("null") : String(airHumidity, 1)) + ",";
  json += "\"sensorValid\":" + String(soil.valid ? "true" : "false") + ",";
  const char *block = weatherBlockReason();
  json += "\"weatherEnabled\":" + String(weatherEnabled ? "true" : "false") + ",";
  json += "\"weatherValid\":" + String(weather.valid ? "true" : "false") + ",";
  if (weather.valid) {
    json += "\"weather\":{\"temp\":" + String(weather.temp, 1) + ",\"wind\":" + String(weather.wind, 1) +
            ",\"rainProb\":" + String(weather.rainProb, 0) + ",\"rainMm\":" + String(weather.rainMm, 1) + "},";
  }
  json += "\"weatherBlock\":" + (block ? String("\"") + block + "\"" : String("null")) + ",";
 
  struct tm t;
  if (localNow(t)) {
    char tb[8];
    snprintf(tb, sizeof(tb), "%02d:%02d", t.tm_hour, t.tm_min);
    json += "\"time\":\"" + String(tb) + "\",";
  } else {
    json += "\"time\":null,";
  }
  char nx[8];
  json += "\"next\":" + (nextSlotText(nx, sizeof(nx)) ? String("\"") + nx + "\"" : String("null")) + ",";
  json += "\"outage\":" + String(outage ? "true" : "false") + ",";
 
  json += "\"heat\":" + String(heatThresholdC) + ",\"heatActive\":" + String(heatActive ? "true" : "false") + ",";
  int sr, ss;
  if (localNow(t) && sunEvent(true, t.tm_yday, sr) && sunEvent(false, t.tm_yday, ss)) {
    char sb[8];
    snprintf(sb, sizeof(sb), "%02d:%02d", sr / 60, sr % 60);
    json += "\"sunrise\":\"" + String(sb) + "\",";
    snprintf(sb, sizeof(sb), "%02d:%02d", ss / 60, ss % 60);
    json += "\"sunset\":\"" + String(sb) + "\",";
  } else {
    json += "\"sunrise\":null,\"sunset\":null,";
  }
  if (weather.valid && weather.dailyValid) {
    json += "\"forecast\":[";
    for (uint8_t k = 0; k < 7; ++k) {
      if (k) json += ",";
      json += "{\"max\":" + String(weather.dMax[k], 0) + ",\"min\":" + String(weather.dMin[k], 0) +
              ",\"rain\":" + String(weather.dRain[k], 0) + ",\"code\":" + String((int)weather.dCode[k]) + "}";
    }
    json += "],";
  }
  json += "\"modes\":[";
  for (uint8_t i = 0; i < modeCount; ++i) {
    const Mode &m = modes[i];
    if (i) json += ",";
    json += "{\"i\":" + String(i) + ",\"n\":\"" + String(m.name) + "\",\"t\":" + String(m.trigger);
    json += ",\"times\":[";
    for (uint8_t k = 0; k < m.timeCount; ++k) json += (k ? "," : "") + String(m.timeMin[k]);
    json += "],\"k\":[";
    for (uint8_t k = 0; k < m.timeCount; ++k) json += (k ? "," : "") + String(m.reserved[k]);
    json += "],\"o\":[";
    for (uint8_t k = 0; k < m.timeCount; ++k) json += (k ? "," : "") + String((int)(int8_t)m.reserved[3 + k]);
    json += "],\"hb\":" + String(m.reserved[6]) + ",\"dur\":" + String(m.durationSec);
    json += ",\"soil\":" + String(m.useSoil) + ",\"s0\":" + String(m.soilStart) + ",\"s1\":" + String(m.soilStop);
    json += ",\"wx\":" + String(m.useWeather) + ",\"win\":" + String(m.useWindow);
    json += ",\"w0\":" + String(m.winFrom) + ",\"w1\":" + String(m.winTo) + ",\"ao\":" + String(m.afterOutage) + "}";
  }
  json += "],";
  json += "\"lastEvent\":\"" + lastEvent + "\"}";
  return json;
}
 
void sendJsonResponse(int code, const String &body) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "*");
  server.send(code, "application/json", body);
}
 
void handleCORS() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "*");
  server.send(204);
}
 
void handleRoot() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send_P(200, "text/html", INDEX_HTML);
}
 
void handleMode() {
  const String id = server.arg("id");
  const String value = server.arg("value");   // old links: manual / auto
  int requested = -1;
  if (id.length() > 0 && isDigit(id[0])) requested = id.toInt();
  else if (value == "manual") requested = 0;
  else if (value == "auto") requested = 1;
  if (requested < 0 || requested >= modeCount) {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(400, "text/plain", "unknown mode id");
    return;
  }
  setActiveMode((uint8_t)requested, true);
  sendJsonResponse(200, jsonStatus());
}
 
void handleWater() {
  if (activeMode != 0) {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(409, "text/plain", "switch to Manual mode first");
    return;
  }
  uint32_t seconds = server.arg("seconds").toInt();
  if (seconds == 0 || seconds > 600) {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(400, "text/plain", "seconds must be 1..600");
    return;
  }
  startManualWatering(seconds);
  sendJsonResponse(200, jsonStatus());
}
 
int parseCsv(const String &s, int *out, int maxN) {
  int n = 0;
  const char *p = s.c_str();
  while (*p && n < maxN) {
    out[n++] = atoi(p);
    while (*p && *p != ',') ++p;
    if (*p == ',') ++p;
  }
  return n;
}
 
void sendError(int code, const char *msg) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(code, "text/plain", msg);
}
 
// POST /modes/save  id=new|1..7  name  t(1|2)  times("420,1080")  dur(sec)
//                   soil s0 s1  wx  win w0 w1  ao
void handleModeSave() {
  const String idArg = server.arg("id");
  int id;
  if (idArg == "new") {
    if (modeCount >= MAX_MODES) return sendError(409, "no free slots (max 8 modes)");
    id = modeCount;
  } else if (idArg.length() > 0 && isDigit(idArg[0])) {
    id = idArg.toInt();
    if (id <= 0 || id >= modeCount) return sendError(400, "bad mode id (Manual cannot be edited)");
  } else {
    return sendError(400, "id required");
  }
 
  Mode m;
  memset(&m, 0, sizeof(m));
  String name = server.arg("name");
  name.trim();
  strncpy(m.name, name.c_str(), 12);
  m.trigger = (uint8_t)server.arg("t").toInt();
  if (m.trigger != TRIG_SOIL && m.trigger != TRIG_TIME) return sendError(400, "t must be 1 (soil) or 2 (time)");
 
  int tv[3] = {0, 0, 0}, kv[3] = {0, 0, 0}, ov[3] = {0, 0, 0};
  const int nt = parseCsv(server.arg("times"), tv, 3);
  parseCsv(server.arg("kinds"), kv, 3);   // 0 clock, 1 sunrise, 2 sunset
  parseCsv(server.arg("offs"), ov, 3);    // minutes, for sunrise/sunset
  for (int i = 0; i < nt && m.timeCount < 3; ++i) {
    const int kind = (kv[i] >= 0 && kv[i] <= 2) ? kv[i] : 0;
    if (kind == 0 && !(tv[i] >= 0 && tv[i] < 1440)) continue;
    m.timeMin[m.timeCount] = (kind == 0) ? (uint16_t)tv[i] : 0;
    m.reserved[m.timeCount] = (uint8_t)kind;
    m.reserved[3 + m.timeCount] = (uint8_t)(int8_t)constrain(ov[i], -120, 120);
    ++m.timeCount;
  }
  m.reserved[6] = server.arg("hb").toInt() ? 1 : 0;
  if (m.trigger == TRIG_TIME && m.timeCount == 0) return sendError(400, "at least one start time is needed");
 
  m.durationSec = (uint16_t)server.arg("dur").toInt();
  m.useSoil = server.arg("soil").toInt() ? 1 : 0;
  m.soilStart = (uint8_t)constrain(server.arg("s0").toInt(), 0, 100);
  m.soilStop = (uint8_t)constrain(server.arg("s1").toInt(), 0, 100);
  m.useWeather = server.arg("wx").toInt() ? 1 : 0;
  m.useWindow = server.arg("win").toInt() ? 1 : 0;
  m.winFrom = (uint16_t)constrain(server.arg("w0").toInt(), 0, 1439);
  m.winTo = (uint16_t)constrain(server.arg("w1").toInt(), 0, 1439);
  m.afterOutage = server.arg("ao").toInt() ? 1 : 0;
  sanitizeMode(m);   // the board has the last word: limits, thresholds, safe characters
 
  if (id == activeMode) {
    stopWatering("mode edited");
    for (uint8_t i = 0; i < 3; ++i) slotDone[i] = -1;
  }
  modes[id] = m;
  if (id == modeCount) ++modeCount;
  saveModes();
  lastEvent = String("Mode saved: ") + m.name;
  sendJsonResponse(200, jsonStatus());
}
 
void handleModeDelete() {
  const String idArg = server.arg("id");
  const int id = (idArg.length() > 0 && isDigit(idArg[0])) ? idArg.toInt() : -1;
  if (id <= 0 || id >= modeCount) return sendError(400, "bad mode id (Manual cannot be deleted)");
  if (id == activeMode) {
    stopWatering("mode deleted");
    activeMode = 0;
    for (uint8_t i = 0; i < 3; ++i) slotDone[i] = -1;
  } else if (activeMode > id) {
    --activeMode;
  }
  for (uint8_t i = id; i + 1 < modeCount; ++i) modes[i] = modes[i + 1];
  --modeCount;
  memset(&modes[modeCount], 0, sizeof(Mode));
  saveModes();
  preferences.putUChar("act", activeMode);
  lastEvent = "Mode deleted";
  sendJsonResponse(200, jsonStatus());
}
 
// Removes everything except Manual (used before importing a backup).
void handleModesClear() {
  stopWatering("modes cleared");
  for (uint8_t i = 1; i < MAX_MODES; ++i) memset(&modes[i], 0, sizeof(Mode));
  modeCount = 1;
  activeMode = 0;
  for (uint8_t i = 0; i < 3; ++i) slotDone[i] = -1;
  saveModes();
  preferences.putUChar("act", 0);
  lastEvent = "Modes cleared";
  sendJsonResponse(200, jsonStatus());
}
 
void setupWebServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/status", HTTP_GET, []() { sendJsonResponse(200, jsonStatus()); });
  server.on("/status", HTTP_OPTIONS, handleCORS);
  server.on("/mode", HTTP_GET, handleMode);
  server.on("/mode", HTTP_OPTIONS, handleCORS);
  server.on("/modes/reset", HTTP_GET, []() {
    stopWatering("modes reset");
    setDefaultModes();
    saveModes();
    preferences.putUChar("act", 0);
    lastEvent = "Modes reset to defaults";
    sendJsonResponse(200, jsonStatus());
  });
  server.on("/modes/reset", HTTP_OPTIONS, handleCORS);
  server.on("/modes/save", HTTP_POST, handleModeSave);
  server.on("/modes/save", HTTP_OPTIONS, handleCORS);
  server.on("/modes/delete", HTTP_GET, handleModeDelete);
  server.on("/modes/delete", HTTP_OPTIONS, handleCORS);
  server.on("/modes/clear", HTTP_GET, handleModesClear);
  server.on("/modes/clear", HTTP_OPTIONS, handleCORS);
  server.on("/heat", HTTP_GET, []() {
    const String v = server.arg("value");
    if (v.length() > 0 && isDigit(v[0])) {
      heatThresholdC = (uint8_t)constrain(v.toInt(), 0, 60);
      preferences.putUChar("heat", heatThresholdC);
      if (heatThresholdC == 0) heatActive = false;
    }
    sendJsonResponse(200, jsonStatus());
  });
  server.on("/heat", HTTP_OPTIONS, handleCORS);
  server.on("/water", HTTP_GET, handleWater);
  server.on("/water", HTTP_OPTIONS, handleCORS);
  server.on("/weather", HTTP_GET, []() {
    const String value = server.arg("value");
    if (value == "on") setWeatherEnabled(true);
    else if (value == "off") setWeatherEnabled(false);
    sendJsonResponse(200, jsonStatus());
  });
  server.on("/weather", HTTP_OPTIONS, handleCORS);
  server.on("/stop", HTTP_GET, []() {
    if (watering) stopWatering("manual command");
    else sendValveCommand(false);
    sendJsonResponse(200, jsonStatus());
  });
  server.on("/stop", HTTP_OPTIONS, handleCORS);
  server.onNotFound([]() {
    if (server.method() == HTTP_OPTIONS) {
      handleCORS();
    } else {
      server.sendHeader("Access-Control-Allow-Origin", "*");
      server.send(404, "text/plain", "not found");
    }
  });
  server.begin();
}
 
void setup() {
  Serial.begin(115200);
  delay(500);
  digitalWrite(OPTO_ON, LOW);
  digitalWrite(OPTO_OFF, LOW);
  pinMode(OPTO_ON, OUTPUT);
  pinMode(OPTO_OFF, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  sendValveCommand(false);   // known state after reboot: valve closed
  analogReadResolution(12);
  Wire.begin(AHT10_SDA, AHT10_SCL);
  Wire.setClock(100000);
  delay(40);
  initAHT10();
  if (lcdReady()) {
    lcdLine(0, "Garden assistant");
    lcdLine(1, "WiFi...");
  }
  preferences.begin("watering", false);
  if (!loadModes()) {
    setDefaultModes();
    saveModes();
  }
  if (preferences.isKey("act")) activeMode = preferences.getUChar("act", 0);
  else activeMode = preferences.getBool("auto", false) ? 1 : 0;   // migrate the old setting
  if (activeMode >= modeCount) activeMode = 0;
  weatherEnabled = preferences.getBool("wx", true);
  heatThresholdC = preferences.getUChar("heat", 35);
 
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // helps many C3 SuperMini boards
  WiFi.setSleep(false);                // modem sleep makes every web answer slow
  setupWebServer();                    // works also if WiFi connects later
  uint8_t attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts++ < 20) delay(500);
  configTime(TZ_OFFSET_SEC, 0, "pool.ntp.org", "time.google.com");
 
  lastActivity = millis();
  buttonQueue = xQueueCreate(8, sizeof(uint8_t));
  xTaskCreate(buttonTask, "button", 2048, nullptr, 1, nullptr);
  xTaskCreate(weatherTask, "weather", 12288, nullptr, 1, nullptr);   // TLS needs a big stack
 
  Serial.println("Garden watering assistant ready");
  Serial.println(WiFi.status() == WL_CONNECTED ? WiFi.localIP() : IPAddress(0, 0, 0, 0));
}
 
void loop() {
  const uint32_t now = millis();
  updateWifiState();
  maintainTime();
  if (WiFi.status() == WL_CONNECTED) server.handleClient();
  if (now - lastSensorRead >= SENSOR_INTERVAL_MS || lastSensorRead == 0) {
    lastSensorRead = now;
    bool soilOk = readSoilSensors();
    aht10Available = readAHT10();
    if (!aht10Available) {
      airTemperature = NAN;
      airHumidity = NAN;
      initAHT10();
    }
    if (!soilOk) lastEvent = "Soil sensor fault detected";
    tickHeat();
    evaluateAutomation();
  }
  if (watering && manualStopAt != 0 && (int32_t)(now - manualStopAt) >= 0) {
    stopWatering("set duration reached");
  } else if (watering && millis() - wateringStartedAt >= MAX_WATERING_MS) {
    stopByTimeLimit();
  }
  tickWeekPage();
  handleButtonEvents();
  handleDisplayTimeouts();
  if (millis() - lastDisplayUpdate >= 1000) {
    lastDisplayUpdate = millis();
    updateDisplay();
  }
  if (now - lastStatusPrint >= STATUS_INTERVAL_MS) {
    lastStatusPrint = now;
    Serial.printf("mode=%s watering=%d soil=%d%% outage=%d wifi=%d\n", modes[activeMode].name,
                  watering ? 1 : 0, soil.averagePercent, outage ? 1 : 0, WiFi.status() == WL_CONNECTED ? 1 : 0);
  }
  if (WiFi.status() == WL_CONNECTED) server.handleClient();
}
 
