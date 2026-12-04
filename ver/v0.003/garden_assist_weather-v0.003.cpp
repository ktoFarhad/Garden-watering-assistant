/*
 * Garden watering assistant
 * Target: ESP32-C3 SuperMini, Arduino framework
 *
 * The valve is controlled by two optocouplers wired across the ON and OFF
 * buttons of the remote. There is no feedback: the state is assumed.
 * LCD 1602 (HW-061) and AHT10 share I2C; power both from 3.3 V.
 *
 * One control button (GPIO6 -> GND, internal pull-up):
 *   info screens : click = next page, double click = open menu,
 *                  hold = STOP the valve
 *   menu         : click = next item, double click = exit,
 *                  hold = run the selected item
 * The LCD backlight turns off after BACKLIGHT_TIMEOUT_MS without button
 * presses; the first press only wakes it up.
 *
 * Weather (Open-Meteo, no API key): every 30 minutes the sketch downloads the
 * forecast for the garden. In AUTO mode it does NOT start (and stops) watering
 * when rain, frost or strong wind is expected. If the forecast is unavailable
 * the sketch simply works by soil moisture, as before.
 */
 
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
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
const uint32_t STATUS_INTERVAL_MS = 1000;
const uint32_t MAX_WATERING_MS = 10UL * 60UL * 1000UL;
const uint8_t MAX_BAD_READINGS = 3;
// Pause for automatic watering after the time limit was hit.
const uint32_t COOLDOWN_MS = 30UL * 60UL * 1000UL;
 
// Button timings
const uint16_t DEBOUNCE_MS = 30;
const uint16_t LONG_PRESS_MS = 800;
const uint16_t DOUBLE_CLICK_MS = 350;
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
bool automaticMode = false;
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
 
// Button events (plain constants, no enum: avoids Arduino prototype issues)
const uint8_t EV_SINGLE = 1;
const uint8_t EV_DOUBLE = 2;
const uint8_t EV_LONG = 3;
QueueHandle_t buttonQueue;
 
// UI state
const uint8_t UI_INFO = 0;
const uint8_t UI_MENU = 1;
const uint8_t PAGE_COUNT = 6;   // soil %, raw, air, water, wifi, weather
const uint8_t MENU_COUNT = 6;   // last item = weather on/off
const char *MENU_NAMES[5] = {"AUTO mode", "MANUAL mode", "Water 1 min", "Water 5 min", "STOP valve"};
uint8_t uiMode = UI_INFO;
uint8_t uiPage = 0;
uint8_t menuIndex = 0;
uint32_t lastActivity = 0;
char msgA[20] = "", msgB[20] = "";
uint32_t msgUntil = 0;
 
// ---------- weather ----------
struct WeatherData {
  bool valid = false;
  float temp = 0;        // C
  float wind = 0;        // m/s
  float rainNow = 0;     // mm in the current hour
  float rainProb = 0;    // max % within the lookahead
  float rainMm = 0;      // total mm within the lookahead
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
 
void updateDisplay() {
  if (!backlightOn) return;   // nobody is looking: no I2C traffic
  if (!lcdReady()) return;
  char a[24], b[24];
 
  if (msgUntil != 0 && (int32_t)(millis() - msgUntil) < 0) {
    lcdLine(0, msgA);
    lcdLine(1, msgB);
    return;
  }
  msgUntil = 0;
 
  if (uiMode == UI_MENU) {
    snprintf(a, sizeof(a), "Menu %d/%d hold=OK", menuIndex + 1, MENU_COUNT);
    if (menuIndex < 5) snprintf(b, sizeof(b), "> %s", MENU_NAMES[menuIndex]);
    else snprintf(b, sizeof(b), "> Weather %s", weatherEnabled ? "ON" : "OFF");
  } else if (uiPage == 0) {
    char p[3][5];
    for (uint8_t i = 0; i < 3; ++i) {
      if (soil.fault[i]) snprintf(p[i], 5, "---");
      else snprintf(p[i], 5, "%d", soil.percent[i]);
    }
    snprintf(a, sizeof(a), "Soil%%%3s %3s %3s", p[0], p[1], p[2]);
    if (soil.valid) snprintf(b, sizeof(b), "Avg %d%%  %s", soil.averagePercent, automaticMode ? "AUTO" : "MAN");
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
    } else if (automaticMode && cooldown) {
      snprintf(a, sizeof(a), "Water PAUSE");
    } else {
      snprintf(a, sizeof(a), "Water OFF");
    }
    snprintf(b, sizeof(b), "Mode: %s", automaticMode ? "AUTO" : "MANUAL");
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
  } else {
    if (WiFi.status() == WL_CONNECTED) {
      snprintf(a, sizeof(a), "WiFi connected");
      snprintf(b, sizeof(b), "%s", WiFi.localIP().toString().c_str());
    } else {
      snprintf(a, sizeof(a), "WiFi offline");
      snprintf(b, sizeof(b), "no connection");
    }
  }
  lcdLine(0, a);
  lcdLine(1, b);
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
 
void evaluateAutomaticWatering() {
  if (!automaticMode) return;
  if (!soil.valid) {
    if (badReadings < MAX_BAD_READINGS) ++badReadings;
    if (badReadings >= MAX_BAD_READINGS) stopWatering("sensor fault");
    return;
  }
  badReadings = 0;
  if (cooldown && millis() - cooldownStartedAt >= COOLDOWN_MS) cooldown = false;
 
  const char *block = weatherBlockReason();
  if (watering && millis() - wateringStartedAt >= MAX_WATERING_MS) {
    stopByTimeLimit();
  } else if (watering && block) {
    stopWatering(block);
  } else if (!watering && !cooldown && soil.averagePercent <= START_WATERING_PERCENT) {
    if (block) lastEvent = String("Watering skipped: ") + block;
    else startWatering("soil is dry");
  } else if (watering && soil.averagePercent >= STOP_WATERING_PERCENT) {
    stopWatering("soil is wet");
  }
}
 
void setMode(bool automatic) {
  if (automatic != automaticMode) stopWatering("mode changed");
  automaticMode = automatic;
  preferences.putBool("auto", automaticMode);
  lastEvent = String("Mode changed to ") + (automaticMode ? "automatic" : "manual");
}
 
void startManualWatering(uint32_t seconds) {
  startWatering("manual command");
  manualStopAt = millis() + seconds * 1000UL;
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
 
void runMenuItem(uint8_t item) {
  if (item == 0) {
    setMode(true);
    showMessage("Mode: AUTO", "saved");
  } else if (item == 1) {
    setMode(false);
    showMessage("Mode: MANUAL", "saved");
  } else if (item == 2 || item == 3) {
    const uint32_t seconds = (item == 2) ? 60 : 300;
    if (automaticMode) setMode(false);   // manual watering needs manual mode
    startManualWatering(seconds);
    showMessage("MANUAL mode", item == 2 ? "Watering 1 min" : "Watering 5 min");
  } else if (item == 4) {
    if (watering) stopWatering("button");
    else sendValveCommand(false);
    showMessage("Valve STOP", "OFF sent");
  } else {
    setWeatherEnabled(!weatherEnabled);
    showMessage("Weather logic", weatherEnabled ? "ON" : "OFF");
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
        uiPage = (uiPage + 1) % PAGE_COUNT;
      } else if (ev == EV_DOUBLE) {
        uiMode = UI_MENU;
        menuIndex = 0;
      } else {
        runMenuItem(4);          // hold on info screen = emergency STOP
      }
    } else {
      if (ev == EV_SINGLE) {
        menuIndex = (menuIndex + 1) % MENU_COUNT;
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
 
String jsonStatus() {
  String json = "{";
  json += "\"mode\":\"" + String(automaticMode ? "auto" : "manual") + "\",";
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
  String value = server.arg("value");
  bool requested;
  if (value == "auto") requested = true;
  else if (value == "manual") requested = false;
  else {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(400, "text/plain", "value must be auto or manual");
    return;
  }
  setMode(requested);
  sendJsonResponse(200, jsonStatus());
}
 
void handleWater() {
  if (automaticMode) {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(409, "text/plain", "switch to manual mode first");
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
 
void setupWebServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/status", HTTP_GET, []() { sendJsonResponse(200, jsonStatus()); });
  server.on("/status", HTTP_OPTIONS, handleCORS);
  server.on("/mode", HTTP_GET, handleMode);
  server.on("/mode", HTTP_OPTIONS, handleCORS);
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
  automaticMode = preferences.getBool("auto", false);  // first start: manual
  weatherEnabled = preferences.getBool("wx", true);
 
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // helps many C3 SuperMini boards
  setupWebServer();                    // works also if WiFi connects later
  uint8_t attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts++ < 20) delay(500);
 
  lastActivity = millis();
  buttonQueue = xQueueCreate(8, sizeof(uint8_t));
  xTaskCreate(buttonTask, "button", 2048, nullptr, 1, nullptr);
  xTaskCreate(weatherTask, "weather", 12288, nullptr, 1, nullptr);   // TLS needs a big stack
 
  Serial.println("Garden watering assistant ready");
  Serial.println(WiFi.status() == WL_CONNECTED ? WiFi.localIP() : IPAddress(0, 0, 0, 0));
}
 
void loop() {
  const uint32_t now = millis();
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
    evaluateAutomaticWatering();
  }
  if (watering && !automaticMode && manualStopAt != 0 && (int32_t)(now - manualStopAt) >= 0) {
    stopWatering("manual watering duration reached");
  } else if (watering && millis() - wateringStartedAt >= MAX_WATERING_MS) {
    stopByTimeLimit();
  }
  handleButtonEvents();
  handleDisplayTimeouts();
  if (millis() - lastDisplayUpdate >= 1000) {
    lastDisplayUpdate = millis();
    updateDisplay();
  }
  if (now - lastStatusPrint >= STATUS_INTERVAL_MS) {
    lastStatusPrint = now;
    Serial.println(jsonStatus());
  }
  if (WiFi.status() == WL_CONNECTED) server.handleClient();
}
