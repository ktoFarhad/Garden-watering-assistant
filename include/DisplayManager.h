#pragma once

#include <Arduino.h>
#include <Wire.h>
#include "Config.h"
#include "SensorManager.h"
#include "ValveController.h"

/**
 * @brief Non-blocking I2C LCD 1602 controller for HW-061 (PCF8574) backpacks.
 *
 * Shares the I2C bus initialized by SensorManager and alternates between
 * climate/summary and per-sensor soil moisture views.
 */
class DisplayManager {
public:
  DisplayManager();

  bool begin();
  void update(const SensorManager& sensors, const ValveController& valve);

  bool isAvailable() const { return _available; }
  uint8_t getAddress() const { return _i2cAddr; }
  void setBacklight(bool on);

private:
  bool _available = false;
  uint8_t _i2cAddr = LCD_I2C_ADDR_PRIMARY;
  bool _backlight = true;
  uint8_t _currentPage = 0;
  uint32_t _lastRefreshTime = 0;
  uint32_t _lastPageSwitchTime = 0;
  char _prevLines[LCD_ROWS][LCD_COLS + 1];

  bool probeAddress(uint8_t addr);
  void initLcd();
  void createChar(uint8_t location, const uint8_t charmap[8]);
  void setCursor(uint8_t col, uint8_t row);
  void printLine(uint8_t row, const char* text);
  void renderPageClimateAndAvg(const SensorReadings& readings, const ValveController& valve);
  void renderPageSoilDetails(const SensorReadings& readings);
  void command(uint8_t value);
  void writeChar(uint8_t value);
  void send(uint8_t value, uint8_t mode);
  void write4Bits(uint8_t value);
  void expanderWrite(uint8_t data);
  void pulseEnable(uint8_t data);
};
