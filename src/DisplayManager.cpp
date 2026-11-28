#include "DisplayManager.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

// HW-061 (PCF8574 -> HD44780) standard pin mapping
constexpr uint8_t PCF_RS = 0x01;
constexpr uint8_t PCF_RW = 0x02;
constexpr uint8_t PCF_EN = 0x04;
constexpr uint8_t PCF_BL = 0x08;

// Store degree symbol in CGRAM slot 1 (avoid slot 0 so 0x00 never terminates C strings)
constexpr uint8_t LCD_CHAR_DEGREE = 1;
constexpr uint8_t DEGREE_CHAR[8] = {
    0x06, 0x09, 0x09, 0x06, 0x00, 0x00, 0x00, 0x00
};

void formatSoilPct(bool valid, int percent, char buf[4]) {
  if (!valid) {
    snprintf(buf, 4, " --");
    return;
  }
  int clamped = constrain(percent, 0, 100);
  snprintf(buf, 4, "%3d", clamped);
}

}  // namespace

DisplayManager::DisplayManager() {
  memset(_prevLines, 0xFF, sizeof(_prevLines));
}

bool DisplayManager::begin() {
  if (probeAddress(LCD_I2C_ADDR_PRIMARY)) {
    _i2cAddr = LCD_I2C_ADDR_PRIMARY;
    _available = true;
  } else if (probeAddress(LCD_I2C_ADDR_FALLBACK)) {
    _i2cAddr = LCD_I2C_ADDR_FALLBACK;
    _available = true;
  } else {
    _available = false;
    Serial.println("[DisplayManager] LCD 1602 (HW-061) not detected on I2C (0x27/0x3F). Continuing headless.");
    return false;
  }

  initLcd();
  printLine(0, "Smart Garden");
  printLine(1, "Initializing...");

  Serial.printf("[DisplayManager] LCD 1602 initialized at I2C 0x%02X.\n", _i2cAddr);
  return true;
}

void DisplayManager::update(const SensorManager& sensors, const ValveController& valve) {
  if (!_available) {
    return;
  }

  const uint32_t now = millis();
  bool needsRedraw = (_lastRefreshTime == 0);

  if (_lastPageSwitchTime == 0) {
    _lastPageSwitchTime = now;
  } else if (now - _lastPageSwitchTime >= DEFAULT_LCD_PAGE_MS) {
    _currentPage = (_currentPage + 1) % 2;
    _lastPageSwitchTime = now;
    needsRedraw = true;
  }

  if (needsRedraw || (now - _lastRefreshTime >= DEFAULT_LCD_REFRESH_MS)) {
    _lastRefreshTime = now;
    const SensorReadings& readings = sensors.getReadings();
    if (_currentPage == 0) {
      renderPageClimateAndAvg(readings, valve);
    } else {
      renderPageSoilDetails(readings);
    }
  }
}

void DisplayManager::setBacklight(bool on) {
  _backlight = on;
  if (_available) {
    expanderWrite(0);
  }
}

bool DisplayManager::probeAddress(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

void DisplayManager::initLcd() {
  delay(50);
  expanderWrite(0);
  delay(10);

  // HD44780 4-bit initialization sequence
  write4Bits(0x30);
  delayMicroseconds(4500);
  write4Bits(0x30);
  delayMicroseconds(4500);
  write4Bits(0x30);
  delayMicroseconds(150);
  write4Bits(0x20);
  delayMicroseconds(150);

  command(0x28);  // 4-bit mode, 2 lines, 5x8 font
  command(0x0C);  // Display ON, cursor OFF, blink OFF
  command(0x01);  // Clear display
  delay(2);
  command(0x06);  // Entry mode: increment left-to-right

  createChar(LCD_CHAR_DEGREE, DEGREE_CHAR);
  command(0x02);  // Return home (switches address counter back to DDRAM)
  delay(2);

  // Force first printLine() calls to write every character
  memset(_prevLines, 0xFF, sizeof(_prevLines));
}

void DisplayManager::createChar(uint8_t location, const uint8_t charmap[8]) {
  location &= 0x07;
  command(0x40 | (location << 3));
  for (uint8_t i = 0; i < 8; i++) {
    writeChar(charmap[i]);
  }
}

void DisplayManager::setCursor(uint8_t col, uint8_t row) {
  static constexpr uint8_t ROW_OFFSETS[2] = {0x00, 0x40};
  if (row >= LCD_ROWS) {
    row = LCD_ROWS - 1;
  }
  command(0x80 | (col + ROW_OFFSETS[row]));
}

void DisplayManager::printLine(uint8_t row, const char* text) {
  if (row >= LCD_ROWS) {
    return;
  }

  char padded[LCD_COLS + 1];
  memset(padded, ' ', LCD_COLS);
  padded[LCD_COLS] = '\0';

  if (text != nullptr) {
    for (uint8_t i = 0; i < LCD_COLS && text[i] != '\0'; i++) {
      padded[i] = text[i];
    }
  }

  if (memcmp(padded, _prevLines[row], LCD_COLS) == 0) {
    return;
  }

  memcpy(_prevLines[row], padded, LCD_COLS + 1);
  setCursor(0, row);
  for (uint8_t i = 0; i < LCD_COLS; i++) {
    writeChar(static_cast<uint8_t>(padded[i]));
  }
}

void DisplayManager::renderPageClimateAndAvg(const SensorReadings& readings, const ValveController& valve) {
  char line0[LCD_COLS + 1];
  char line1[LCD_COLS + 1];

  if (readings.climate.valid && !isnan(readings.climate.temperature) && !isnan(readings.climate.humidity)) {
    snprintf(line0, sizeof(line0), "T:%4.1f%cC H:%3.0f%%",
             readings.climate.temperature,
             static_cast<char>(LCD_CHAR_DEGREE),
             readings.climate.humidity);
  } else {
    snprintf(line0, sizeof(line0), "Air: --.-%cC  --%%",
             static_cast<char>(LCD_CHAR_DEGREE));
  }

  const char* valveStr = valve.isOpen() ? "ON" : "OFF";
  if (readings.anySoilValid) {
    snprintf(line1, sizeof(line1), "Soil:%3d%%  V:%s",
             constrain(readings.soilAverage, 0, 100),
             valveStr);
  } else {
    snprintf(line1, sizeof(line1), "Soil: ERR  V:%s", valveStr);
  }

  printLine(0, line0);
  printLine(1, line1);
}

void DisplayManager::renderPageSoilDetails(const SensorReadings& readings) {
  char line0[LCD_COLS + 1];
  char line1[LCD_COLS + 1];
  char s1[4], s2[4], s3[4], avg[4];

  formatSoilPct(readings.soil[0].valid, readings.soil[0].percent, s1);
  formatSoilPct(readings.soil[1].valid, readings.soil[1].percent, s2);
  formatSoilPct(readings.soil[2].valid, readings.soil[2].percent, s3);
  formatSoilPct(readings.anySoilValid, readings.soilAverage, avg);

  snprintf(line0, sizeof(line0), "S1:%s%%  S2:%s%%", s1, s2);
  snprintf(line1, sizeof(line1), "S3:%s%% Avg:%s%%", s3, avg);

  printLine(0, line0);
  printLine(1, line1);
}

void DisplayManager::command(uint8_t value) {
  send(value, 0);
}

void DisplayManager::writeChar(uint8_t value) {
  send(value, PCF_RS);
}

void DisplayManager::send(uint8_t value, uint8_t mode) {
  uint8_t highNibble = value & 0xF0;
  uint8_t lowNibble = (value << 4) & 0xF0;
  write4Bits(highNibble | mode);
  write4Bits(lowNibble | mode);
}

void DisplayManager::write4Bits(uint8_t value) {
  expanderWrite(value);
  pulseEnable(value);
}

void DisplayManager::expanderWrite(uint8_t data) {
  uint8_t out = data | (_backlight ? PCF_BL : 0);
  Wire.beginTransmission(_i2cAddr);
  Wire.write(out & ~PCF_RW);
  Wire.endTransmission();
}

void DisplayManager::pulseEnable(uint8_t data) {
  expanderWrite(data | PCF_EN);
  delayMicroseconds(1);
  expanderWrite(data & ~PCF_EN);
  delayMicroseconds(50);
}
