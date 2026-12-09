#pragma once
#include <Arduino.h>
#include "config.h"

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

struct SoilReading {
  int raw[3] = {0, 0, 0};
  int percent[3] = {0, 0, 0};
  int averagePercent = 0;
  bool valid = false;
  bool fault[3] = {false, false, false};
};

struct WeatherData {
  bool valid = false;
  float temp = 0;        // C
  float wind = 0;        // m/s
  float rainNow = 0;     // mm in the current hour
  float rainProb = 0;    // max % within the lookahead
  float rainMm = 0;      // total mm within the lookahead
  bool dailyValid = false;   // index 0 = today, 1 = tomorrow, ...
  float dMax[FORECAST_DAYS] = {0};
  float dMin[FORECAST_DAYS] = {0};
  float dRain[FORECAST_DAYS] = {0};   // max rain probability, %
  float dCode[FORECAST_DAYS] = {0};   // WMO weather code
  uint32_t updatedAt = 0;
};
