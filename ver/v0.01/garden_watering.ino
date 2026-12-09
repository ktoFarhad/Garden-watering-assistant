/*
 * Garden watering assistant - ESP32-C3 SuperMini
 *
 * The valve is controlled by two optocouplers wired across the ON and OFF buttons of
 * the remote. There is no feedback: the state is assumed.
 *
 * Files (keep them all in this folder):
 *   config.h         pins, limits, thresholds, calibration  <- edit settings here
 *   types.h, app.h   shared data types and the list of functions
 *   state.cpp        shared variables
 *   sensors.cpp      soil sensors, AHT10, heat warning
 *   valve.cpp        optocoupler pulses, watering control, 10-minute limit
 *   modes.cpp        watering modes (data in flash) and the engine
 *   timekeeper.cpp   NTP clock, sunrise / sunset
 *   weather.cpp      Open-Meteo forecast and rain / frost / wind check
 *   wifi_setup.cpp   router connection, setup network, power-outage logic
 *   display.cpp      LCD pages and menu
 *   buttons.cpp      the control button
 *   web_server.cpp   web page and its API
 *   web_ui.h         the web page (generated from web_ui.html, do not edit by hand)
 *   ddns.cpp         DuckDNS updater (name for access from the internet)
 *   auth.cpp         accounts, roles (viewer / user / admin), login sessions
 *   debug.cpp        serial debug console (switch in config.h)
 *
 * Hard limits no mode can change: 10 min max watering, pause after it, stop on a
 * soil sensor fault, emergency STOP by holding the button.
 */
#include "app.h"

void setup() {
  Serial.begin(115200);
  delay(300);
  valveInit();              // optocoupler pins LOW first
  valvePulse(false);        // known state after reboot: valve closed
  sensorsInit();
  displayInit();
  preferences.begin("watering", false);
  settingsLoad();
  authInit();
  authCheckResetButton();   // hold the button 10 s at power-on: admin password back to admin1234
  modesInit();
  ddnsInit();
  wifiInit();
  timeInit();
  webInit();
  weatherStart();
  buttonsInit();
#if DEBUG_TOOLS
  debugInit();
#endif
}

void loop() {
  valveUpdate();
  wifiUpdate();
  timeMaintain();
  webUpdate();
  sensorsUpdate();
  valveWatchdog();
  buttonsUpdate();
  displayUpdate();
  webUpdate();
#if DEBUG_TOOLS
  debugUpdate();
#endif
}
