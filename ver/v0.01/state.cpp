#include "app.h"

Preferences preferences;
String lastEvent = "Booted";
SoilReading soil;
float airTemperature = NAN;
float airHumidity = NAN;
bool aht10Available = false;
WeatherData weather;
bool weatherEnabled = true;
uint8_t heatThresholdC = DEFAULT_HEAT_C;
bool heatActive = false;
Mode modes[MAX_MODES];
uint8_t modeCount = 0;
uint8_t activeMode = 0;
int32_t slotDone[3] = {-1, -1, -1};   // day*1440+minute of the last start of each slot
bool watering = false;
uint32_t wateringStartedAt = 0;
uint32_t manualStopAt = 0;
bool cooldown = false;
uint32_t cooldownStartedAt = 0;
uint8_t badReadings = 0;
bool outage = REQUIRE_WIFI_FOR_AUTOMATION;
bool outageFromBoot = true;
bool pickedDuringOutage = false;
uint8_t uiMode = 0;
uint8_t uiPage = 0;
uint8_t menuIndex = 0;
uint32_t lastActivity = 0;

void settingsLoad() {
  weatherEnabled = preferences.getBool("wx", true);
  heatThresholdC = preferences.getUChar("heat", DEFAULT_HEAT_C);
}
