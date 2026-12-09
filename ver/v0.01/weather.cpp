#include "app.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

// Tiny JSON helpers on plain C strings (no external library needed).
static bool jsonNumber(const char *from, const char *key, float &out) {
  char k[40];
  snprintf(k, sizeof(k), "\"%s\":", key);
  const char *p = strstr(from, k);
  if (!p) return false;
  p += strlen(k);
  if (*p == 'n') return false;   // null
  out = atof(p);
  return true;
}

// Reads up to maxN numbers of "key":[...]. Returns how many were found.
static int jsonFloats(const char *from, const char *key, float *out, int maxN) {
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

static bool parseWeather(const char *body) {
  const char *c = strstr(body, "\"current\":{");
  const char *h = strstr(body, "\"hourly\":{");
  if (!c || !h) return false;
  WeatherData w;
  if (!jsonNumber(c, "temperature_2m", w.temp)) return false;
  jsonNumber(c, "wind_speed_10m", w.wind);
  jsonNumber(c, "precipitation", w.rainNow);

  float v[WEATHER_LOOKAHEAD_H];
  int n = jsonFloats(h, "precipitation_probability", v, WEATHER_LOOKAHEAD_H);
  for (int i = 0; i < n; ++i) if (v[i] > w.rainProb) w.rainProb = v[i];
  n = jsonFloats(h, "precipitation", v, WEATHER_LOOKAHEAD_H);
  for (int i = 0; i < n; ++i) w.rainMm += v[i];

  const char *d = strstr(body, "\"daily\":{");
  if (d) {
    w.dailyValid = jsonFloats(d, "temperature_2m_max", w.dMax, FORECAST_DAYS) == FORECAST_DAYS &&
                   jsonFloats(d, "temperature_2m_min", w.dMin, FORECAST_DAYS) == FORECAST_DAYS;
    jsonFloats(d, "precipitation_probability_max", w.dRain, FORECAST_DAYS);
    jsonFloats(d, "weather_code", w.dCode, FORECAST_DAYS);
  }
  w.valid = true;
  w.updatedAt = millis();
  weather = w;
  return true;
}

static bool fetchWeather() {
  WiFiClientSecure client;
  client.setInsecure();   // public weather data, no secrets are sent
  HTTPClient http;
  String url = String("https://api.open-meteo.com/v1/forecast?latitude=") + String(WEATHER_LAT, 4) +
               "&longitude=" + String(WEATHER_LON, 4) +
               "&current=temperature_2m,precipitation,wind_speed_10m" +
               "&hourly=precipitation_probability,precipitation" +
               "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max,weather_code" +
               "&forecast_days=" + String((int)FORECAST_DAYS) + "&forecast_hours=" + String((int)WEATHER_LOOKAHEAD_H) +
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

// One task does all the encrypted requests (weather and DuckDNS), one at a time:
// two TLS connections together would need too much memory.
static void weatherTask(void *) {
  uint32_t nextWeather = 10000;       // let Wi-Fi come up first
  uint32_t nextDdns = 20000;
  for (;;) {
    const uint32_t now = millis();
    if (wifiConnected()) {
      if (weatherEnabled && (int32_t)(now - nextWeather) >= 0)
        nextWeather = millis() + (fetchWeather() ? WEATHER_INTERVAL_MS : WEATHER_RETRY_MS);
      if (ddnsEnabled() && (int32_t)(millis() - nextDdns) >= 0)
        nextDdns = millis() + (ddnsUpdate() ? DDNS_INTERVAL_MS : DDNS_RETRY_MS);
    }
    vTaskDelay(pdMS_TO_TICKS(5000));
  }
}

void weatherStart() {
  xTaskCreate(weatherTask, "weather", 12288, nullptr, 1, nullptr);   // TLS needs a big stack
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
