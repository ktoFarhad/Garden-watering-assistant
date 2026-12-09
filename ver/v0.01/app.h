#pragma once
// Shared state and the functions each module offers to the others.
#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <time.h>
#include "config.h"
#include "types.h"

// ---------- shared state (defined in state.cpp) ----------
extern Preferences preferences;
extern String lastEvent;
extern SoilReading soil;
extern float airTemperature, airHumidity;
extern bool aht10Available;
extern WeatherData weather;
extern bool weatherEnabled;
extern uint8_t heatThresholdC;
extern bool heatActive;
extern Mode modes[MAX_MODES];
extern uint8_t modeCount, activeMode;
extern int32_t slotDone[3];
extern bool watering;
extern uint32_t wateringStartedAt, manualStopAt;
extern bool cooldown;
extern uint32_t cooldownStartedAt;
extern uint8_t badReadings;
extern bool outage, outageFromBoot, pickedDuringOutage;
extern uint8_t uiMode, uiPage, menuIndex;
extern uint32_t lastActivity;
void settingsLoad();

// ---------- timekeeper.cpp ----------
void timeInit();
void timeMaintain();
bool timeValid();
bool localNow(struct tm &t);
bool sunEvent(bool rising, int yday, int &minutes);    // minutes since local midnight
int slotMinute(const Mode &m, uint8_t i, int yday);    // -1 = unknown

// ---------- weather.cpp ----------
void weatherStart();
const char *weatherBlockReason();
void setWeatherEnabled(bool on);
const char *wxWord(int code);

// ---------- sensors.cpp ----------
void sensorsInit();
void sensorsUpdate();
void heatTick();

// ---------- valve.cpp ----------
void valveInit();
void valveUpdate();                    // non-blocking optocoupler pulses
void valvePulse(bool on);
void valveWatchdog();                  // duration and 10-minute limit
void startWatering(const char *reason);
void stopWatering(const char *reason);
void stopByTimeLimit();
void emergencyStop();
void startManualWatering(uint32_t seconds);

// ---------- modes.cpp ----------
void modesInit();
void saveModes();
void setDefaultModes();
void sanitizeMode(Mode &m);
void setActiveMode(uint8_t idx, bool byUser);
void evaluateAutomation();
bool nextSlotText(char *buf, size_t n);

// ---------- wifi_setup.cpp ----------
void wifiInit();
void wifiUpdate();                     // router connection, setup network, outage logic
bool wifiConnected();
bool wifiApActive();
String wifiSsid();
String wifiIp();
bool wifiSaveCredentials(const String &ssid, const String &pass);
void startOutage();
void endOutage();

// ---------- display.cpp / buttons.cpp ----------
void displayInit();
void displayUpdate();
void showMessage(const char *a, const char *b);
void lcdSetBacklight(bool on);
void uiEvent(uint8_t ev);
void buttonsInit();
void buttonsUpdate();

// ---------- ddns.cpp ----------
void ddnsInit();
bool ddnsEnabled();
bool ddnsUpdate();                     // true = DuckDNS answered OK
bool ddnsSet(const String &domain, const String &token, const char **err);
String ddnsDomain();
bool ddnsLastOk();
uint32_t ddnsAgoSec();                 // seconds since the last successful update

// ---------- auth.cpp ----------
void authInit();
void authCheckResetButton();           // call at boot: holding the button 10 s resets the admin password
int authLogin(const String &name, const String &pass, String &token);   // user index, -1 wrong, -2 locked
int authSession(const String &token);  // user index or -1
void authLogout(const String &token);
uint8_t authRole(int idx);
const char *authName(int idx);
bool authMustChange(int idx);
bool authChangePassword(int idx, const String &oldPass, const String &newPass, const char **err);
// account management (admin only; "acting" = index of the admin who asks)
int authUserCount();
bool authAddUser(const String &name, const String &pass, int role, const char **err);
bool authDeleteUser(const String &name, int acting, const char **err);
bool authSetRole(const String &name, int role, int acting, const char **err);
bool authResetUserPassword(const String &name, const String &pass, int acting, const char **err);

// ---------- web_server.cpp ----------
void webInit();
void webUpdate();
String jsonStatus();

// ---------- debug.cpp ----------
#if DEBUG_TOOLS
extern int dbgSoilPct;                 // -1 = real sensors
extern float dbgTemp;                  // NAN = real sensor
extern bool dbgWifiDown;
void debugInit();
void debugUpdate();
void debugSkipWifiDelays();
#endif
