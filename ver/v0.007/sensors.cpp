#include "app.h"
#include <Wire.h>

// ---------- soil (HW-390 on ADC1) ----------
static int soilPercentOf(uint8_t i, int raw) {
  long p = map(raw, SOIL_DRY_ADC[i], SOIL_WET_ADC[i], 0, 100);
  return constrain(p, 0L, 100L);
}

static bool readSoil() {
  const uint8_t pins[3] = {SOIL1, SOIL2, SOIL3};
  soil.valid = true;
  int total = 0;
  for (uint8_t i = 0; i < 3; ++i) {
    uint32_t sum = 0;
    for (uint8_t n = 0; n < 16; ++n) {
      sum += analogRead(pins[i]);
      delayMicroseconds(300);
    }
    soil.raw[i] = sum / 16;
    // A saturated or near-zero ADC value is treated as a fault.
    soil.fault[i] = soil.raw[i] < 20 || soil.raw[i] > 4080;
    if (soil.fault[i]) soil.valid = false;
    soil.percent[i] = soilPercentOf(i, soil.raw[i]);
    total += soil.percent[i];
  }
  soil.averagePercent = total / 3;
  return soil.valid;
}

// ---------- AHT10 (measurement is started, then read 80 ms later: no waiting) ----------
static bool ahtMeasuring = false;
static uint32_t ahtStartedAt = 0;

static void ahtInit() {
  Wire.beginTransmission(0x38);
  Wire.write(0xE1);
  Wire.write(0x08);
  Wire.write(0x00);
  Wire.endTransmission();
}

static void ahtFail() {
  aht10Available = false;
  airTemperature = NAN;
  airHumidity = NAN;
  ahtInit();
}

static void ahtStart() {
  Wire.beginTransmission(0x38);
  Wire.write(0xAC);
  Wire.write(0x33);
  Wire.write(0x00);
  if (Wire.endTransmission() != 0) {
    ahtFail();
    return;
  }
  ahtMeasuring = true;
  ahtStartedAt = millis();
}

static void ahtFinish() {
  if (Wire.requestFrom(0x38, 6) != 6) return ahtFail();
  uint8_t data[6];
  for (uint8_t i = 0; i < 6; ++i) data[i] = Wire.read();
  if ((data[0] & 0x80) || !(data[0] & 0x08)) return ahtFail();   // busy / not calibrated
  const uint32_t h = ((uint32_t)data[1] << 12) | ((uint32_t)data[2] << 4) | (data[3] >> 4);
  const uint32_t t = (((uint32_t)data[3] & 0x0F) << 16) | ((uint32_t)data[4] << 8) | data[5];
  const float hum = (h * 100.0f) / 1048576.0f;
  const float tmp = (t * 200.0f) / 1048576.0f - 50.0f;
  if (hum < 0 || hum > 100 || tmp < -50 || tmp > 100) return ahtFail();
  airHumidity = hum;
  airTemperature = tmp;
  aht10Available = true;
}

void sensorsInit() {
  analogReadResolution(12);
  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(100000);
  delay(40);
  ahtInit();
}

// ---------- heat warning ----------
void heatTick() {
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

void sensorsUpdate() {
  static uint32_t lastRead = 0;
  const uint32_t now = millis();
  if (ahtMeasuring && now - ahtStartedAt >= 80) {
    ahtMeasuring = false;
    ahtFinish();
  }
  if (lastRead != 0 && now - lastRead < SENSOR_INTERVAL_MS) return;
  lastRead = now;

  const bool soilOk = readSoil();
  ahtStart();
#if DEBUG_TOOLS
  if (dbgSoilPct >= 0) {                  // debug: pretend the soil has this moisture
    for (uint8_t i = 0; i < 3; ++i) {
      soil.percent[i] = dbgSoilPct;
      soil.fault[i] = false;
    }
    soil.averagePercent = dbgSoilPct;
    soil.valid = true;
  }
  if (!isnan(dbgTemp)) {                  // debug: pretend the air has this temperature
    airTemperature = dbgTemp;
    if (isnan(airHumidity)) airHumidity = 50;
    aht10Available = true;
  }
#endif
  if (!soil.valid && !soilOk) lastEvent = "Soil sensor fault detected";
  heatTick();
  evaluateAutomation();
}
