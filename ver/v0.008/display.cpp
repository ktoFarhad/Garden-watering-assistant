#include "app.h"
#include <Wire.h>

// LCD 1602 on a PCF8574 backpack. Pages and menu live here too.
static uint8_t lcdAddr = 0;
static uint8_t lcdBl = 0x08;          // PCF8574 backlight bit (0x08 on, 0x00 off)
static bool backlightOn = true;
static char msgA[20] = "", msgB[20] = "";
static uint32_t msgUntil = 0;
static uint32_t lastDraw = 0;
static bool forceDraw = true;

const uint8_t UI_INFO = 0;
const uint8_t UI_MENU = 1;
// pages: 0 soil, 1 air, 2 water, 3 rain check, 4 today/tomorrow, 5 time, 6 wifi
const uint8_t PAGE_COUNT = 7;

// ---------- driver ----------
static bool i2cPing(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

static void lcdNibble(uint8_t v) {
  Wire.beginTransmission(lcdAddr);
  Wire.write(v | lcdBl | 0x04);       // backlight + E=1
  Wire.endTransmission();
  Wire.beginTransmission(lcdAddr);
  Wire.write(v | lcdBl);               // backlight, E=0
  Wire.endTransmission();
  delayMicroseconds(60);
}

static void lcdSend(uint8_t v, uint8_t rs) {
  lcdNibble((v & 0xF0) | rs);
  lcdNibble(((v << 4) & 0xF0) | rs);
}

static void lcdCommand(uint8_t c) {
  lcdSend(c, 0);
  delay(2);
}

static void lcdLine(uint8_t row, const char *text) {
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

static bool lcdReady() {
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
  forceDraw = true;
}

void displayInit() {
  lastActivity = millis();
  if (lcdReady()) {
    lcdLine(0, "Garden assistant");
    lcdLine(1, "starting...");
  }
}

// ---------- menu ----------
// items: every mode, then Water 1 min, Water 5 min, STOP valve, Weather on/off
static uint8_t menuCount() { return modeCount + 4; }

static void runMenuItem(uint8_t item) {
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

// ---------- button events (called from buttons.cpp) ----------
void uiEvent(uint8_t ev) {
  lastActivity = millis();
  msgUntil = 0;                // a new press clears any status message
  forceDraw = true;
  if (!backlightOn) {          // first press only wakes the display
    lcdSetBacklight(true);
    return;
  }
  if (uiMode == UI_INFO) {
    if (ev == EV_SINGLE) {
      uiPage = (uiPage + 1) % PAGE_COUNT;
    } else if (ev == EV_DOUBLE) {
      uiMode = UI_MENU;
      menuIndex = activeMode < modeCount ? activeMode : 0;   // start on the current mode
    } else {
      emergencyStop();         // hold on an info screen = emergency STOP
    }
  } else {
    if (ev == EV_SINGLE) {
      menuIndex = (menuIndex + 1) % menuCount();
    } else if (ev == EV_DOUBLE) {
      uiMode = UI_INFO;
    } else {
      runMenuItem(menuIndex);
      uiMode = UI_INFO;
      uiPage = 2;              // show the water page after an action
    }
  }
}

// ---------- drawing ----------
static void drawForecast(char *a, char *b, size_t n) {
  if (!weatherEnabled) {
    snprintf(a, n, "Weather OFF");
    snprintf(b, n, "enable in menu");
  } else if (!weather.valid || !weather.dailyValid) {
    snprintf(a, n, "Forecast: none");
    snprintf(b, n, "waiting...");
  } else {
    const uint8_t d = (millis() / FORECAST_FLIP_MS) % 2;   // 0 today, 1 tomorrow
    const bool old = millis() - weather.updatedAt > WEATHER_STALE_MS;
    snprintf(a, n, "%s %.0f/%.0fC%s", d ? "Tmrw" : "Today", weather.dMax[d], weather.dMin[d], old ? " old" : "");
    snprintf(b, n, "Rain %.0f%% %s", weather.dRain[d], wxWord((int)weather.dCode[d]));
  }
}

static void drawPage(char *a, char *b, size_t n) {
  switch (uiPage) {
    case 0: {
      char p[3][5];
      for (uint8_t i = 0; i < 3; ++i) {
        if (soil.fault[i]) snprintf(p[i], 5, "---");
        else snprintf(p[i], 5, "%d", soil.percent[i]);
      }
      snprintf(a, n, "Soil%%%3s %3s %3s", p[0], p[1], p[2]);
      if (soil.valid) snprintf(b, n, "Avg %d%%  %.6s", soil.averagePercent, modes[activeMode].name);
      else snprintf(b, n, "SOIL FAULT %s%s%s", soil.fault[0] ? "1" : "", soil.fault[1] ? "2" : "", soil.fault[2] ? "3" : "");
      break;
    }
    case 1:
      if (aht10Available) {
        snprintf(a, n, "Temp: %.1f C", airTemperature);
        snprintf(b, n, "Humidity: %.0f %%", airHumidity);
      } else {
        snprintf(a, n, "AHT10 error");
        snprintf(b, n, "check wiring");
      }
      break;
    case 2:
      if (watering) snprintf(a, n, "Water ON %lus", (unsigned long)((millis() - wateringStartedAt) / 1000));
      else if (activeMode != 0 && cooldown) snprintf(a, n, "Water PAUSE");
      else snprintf(a, n, "Water OFF");
      if (outage) snprintf(b, n, "NO WIFI-valve?");
      else snprintf(b, n, "Mode:%.10s", modes[activeMode].name);
      break;
    case 3: {
      const char *block = weatherBlockReason();
      if (!weatherEnabled) {
        snprintf(a, n, "Weather OFF");
        snprintf(b, n, "enable in menu");
      } else if (!weather.valid) {
        snprintf(a, n, "Weather: no data");
        snprintf(b, n, "waiting...");
      } else {
        snprintf(a, n, "Rain %dh: %.0f%%", (int)WEATHER_LOOKAHEAD_H, weather.rainProb);
        snprintf(b, n, "T%.0fC W%.0fm/s %s", weather.temp, weather.wind, block ? "SKIP" : "OK");
      }
      break;
    }
    case 4:
      drawForecast(a, b, n);
      break;
    case 5: {
      struct tm t;
      if (localNow(t)) {
        snprintf(a, n, "%02d:%02d %.10s", t.tm_hour, t.tm_min, modes[activeMode].name);
        char nx[8];
        if (nextSlotText(nx, sizeof(nx))) snprintf(b, n, "Next %s %us", nx, modes[activeMode].durationSec);
        else snprintf(b, n, "%02d.%02d.%04d", t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);
      } else {
        snprintf(a, n, "No time (NTP)");
        snprintf(b, n, "waiting WiFi");
      }
      break;
    }
    default:
      if (wifiConnected()) {
        snprintf(a, n, outage ? "WiFi back, wait" : "WiFi connected");
        snprintf(b, n, "%s", wifiIp().c_str());
      } else if (wifiApActive()) {
        snprintf(a, n, "WiFi setup mode");
        snprintf(b, n, "%s", wifiIp().c_str());
      } else {
        snprintf(a, n, "WiFi offline");
        snprintf(b, n, "no connection");
      }
  }
}

void displayUpdate() {
  const uint32_t now = millis();
  if (uiMode == UI_MENU && now - lastActivity >= MENU_TIMEOUT_MS) uiMode = UI_INFO;
  if (backlightOn && now - lastActivity >= BACKLIGHT_TIMEOUT_MS) {
    uiMode = UI_INFO;
    lcdSetBacklight(false);
  }
  if (!forceDraw && now - lastDraw < 1000) return;
  forceDraw = false;
  lastDraw = now;
  if (!backlightOn || !lcdReady()) return;   // nobody is looking: no I2C traffic

  if (msgUntil != 0 && (int32_t)(now - msgUntil) < 0) {
    lcdLine(0, msgA);
    lcdLine(1, msgB);
    return;
  }
  msgUntil = 0;

  char a[32], b[32];
  const size_t n = sizeof(a);
  if (uiMode == UI_MENU) {
    const uint8_t c = modeCount;
    snprintf(a, n, "Menu %d/%d (hold)", menuIndex + 1, menuCount());
    if (menuIndex < c) snprintf(b, n, "> %.12s%s", modes[menuIndex].name, menuIndex == activeMode ? " *" : "");
    else if (menuIndex == c) snprintf(b, n, "> Water 1 min");
    else if (menuIndex == c + 1) snprintf(b, n, "> Water 5 min");
    else if (menuIndex == c + 2) snprintf(b, n, "> STOP valve");
    else snprintf(b, n, "> Weather %s", weatherEnabled ? "ON" : "OFF");
  } else {
    drawPage(a, b, n);
  }
  lcdLine(0, a);
  lcdLine(1, b);
}
