#include "app.h"

#if DEBUG_TOOLS
// Serial debug console (Serial Monitor, 115200 baud, line ending "Newline").
// Type "help". Set DEBUG_TOOLS to 0 in config.h and none of this is compiled.

int dbgSoilPct = -1;
float dbgTemp = NAN;
static bool dbgWifiDownFlag = false;   // (the real flag lives in wifi_setup.cpp)
static String lineBuf;
static String lastSeenEvent;

static void printHelp() {
  Serial.println(F("--- debug commands ---"));
  Serial.println(F("status            one-line summary"));
  Serial.println(F("modes             list all modes"));
  Serial.println(F("mode N            select mode N (0 = Manual)"));
  Serial.println(F("water SEC         manual watering for SEC seconds (switches to Manual)"));
  Serial.println(F("stop              emergency stop"));
  Serial.println(F("time HH:MM        set the clock (today's date), to test schedules"));
  Serial.println(F("soil N | soil off pretend all soil sensors read N % | back to real sensors"));
  Serial.println(F("temp N | temp off pretend air temperature N C | back to real sensor"));
  Serial.println(F("wifi off | wifi on   simulate power loss / return (skips the 2 min and 25 s waits)"));
  Serial.println(F("weather           show the forecast data and the block reason"));
  Serial.println(F("heap              free memory"));
  Serial.println(F("reset             restart the board"));
}

static void printStatus() {
  struct tm t;
  char tb[12] = "no time";
  if (localNow(t)) snprintf(tb, sizeof(tb), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
  Serial.printf("time=%s mode=%u(%s) water=%d outage=%d wifi=%d ap=%d ip=%s\n", tb, activeMode,
                modes[activeMode].name, watering ? 1 : 0, outage ? 1 : 0, wifiConnected() ? 1 : 0,
                wifiApActive() ? 1 : 0, wifiIp().c_str());
  Serial.printf("soil=%d/%d/%d avg=%d%% valid=%d  air=%.1fC %.0f%% heat=%d(limit %d)\n", soil.percent[0],
                soil.percent[1], soil.percent[2], soil.averagePercent, soil.valid ? 1 : 0, airTemperature,
                airHumidity, heatActive ? 1 : 0, heatThresholdC);
  Serial.printf("overrides: soil=%d temp=%s wifiDown=%d\n", dbgSoilPct, isnan(dbgTemp) ? "off" : "on", dbgWifiDownFlag ? 1 : 0);
  Serial.printf("last event: %s\n", lastEvent.c_str());
}

static void printModes() {
  for (uint8_t i = 0; i < modeCount; ++i) {
    const Mode &m = modes[i];
    Serial.printf("%u%s %-12s trig=%u soil=%u(%u-%u) wx=%u win=%u(%u-%u) heat=%u dur=%us out=%u times:",
                  i, i == activeMode ? "*" : " ", m.name, m.trigger, m.useSoil, m.soilStart, m.soilStop,
                  m.useWeather, m.useWindow, m.winFrom, m.winTo, m.reserved[6], m.durationSec, m.afterOutage);
    for (uint8_t k = 0; k < m.timeCount; ++k) {
      const char *kind = m.reserved[k] == 1 ? "sunrise" : (m.reserved[k] == 2 ? "sunset" : "");
      if (m.reserved[k]) Serial.printf(" %s%+d", kind, (int)(int8_t)m.reserved[3 + k]);
      else Serial.printf(" %02u:%02u", m.timeMin[k] / 60, m.timeMin[k] % 60);
    }
    Serial.println();
  }
}

static void setClock(int hh, int mm) {
  struct tm t;
  if (!localNow(t)) {                    // no date yet: use a fixed one
    memset(&t, 0, sizeof(t));
    t.tm_year = 2026 - 1900;
    t.tm_mon = 11;
    t.tm_mday = 7;
  }
  t.tm_hour = hh;
  t.tm_min = mm;
  t.tm_sec = 0;
  t.tm_isdst = 0;
  struct timeval tv = {mktime(&t), 0};
  settimeofday(&tv, nullptr);
  Serial.printf("clock set to %02d:%02d (NTP may correct it later)\n", hh, mm);
}

static void handleLine(String s) {
  s.trim();
  if (s.length() == 0) return;
  const int sp = s.indexOf(' ');
  const String cmd = sp < 0 ? s : s.substring(0, sp);
  const String arg = sp < 0 ? "" : s.substring(sp + 1);

  if (cmd == "help") printHelp();
  else if (cmd == "status") printStatus();
  else if (cmd == "modes") printModes();
  else if (cmd == "mode") {
    const int n = arg.toInt();
    if (n >= 0 && n < modeCount) setActiveMode((uint8_t)n, true);
    else Serial.println(F("no such mode"));
  } else if (cmd == "water") {
    const int sec = arg.toInt();
    if (sec < 1 || sec > 600) { Serial.println(F("1..600 seconds")); return; }
    if (activeMode != 0) setActiveMode(0, true);
    startManualWatering(sec);
  } else if (cmd == "stop") emergencyStop();
  else if (cmd == "time") {
    const int c = arg.indexOf(':');
    const int hh = arg.toInt(), mm = c < 0 ? 0 : arg.substring(c + 1).toInt();
    if (c < 0 || hh < 0 || hh > 23 || mm < 0 || mm > 59) Serial.println(F("use: time HH:MM"));
    else setClock(hh, mm);
  } else if (cmd == "soil") {
    dbgSoilPct = (arg == "off") ? -1 : constrain(arg.toInt(), 0, 100);
    Serial.printf("soil override: %d\n", dbgSoilPct);
  } else if (cmd == "temp") {
    dbgTemp = (arg == "off") ? NAN : arg.toFloat();
    if (isnan(dbgTemp)) { airTemperature = NAN; aht10Available = false; }
    Serial.println(F("temperature override changed"));
  } else if (cmd == "wifi") {
    dbgWifiDownFlag = (arg == "off");
    dbgWifiDown = dbgWifiDownFlag;
    debugSkipWifiDelays();
    Serial.println(dbgWifiDown ? F("pretending the router is gone") : F("router is back"));
  } else if (cmd == "weather") {
    Serial.printf("valid=%d daily=%d now=%.1fC wind=%.1f rain6h=%.0f%% %.1fmm  today %.0f/%.0f tmrw %.0f/%.0f  block=%s\n",
                  weather.valid ? 1 : 0, weather.dailyValid ? 1 : 0, weather.temp, weather.wind, weather.rainProb,
                  weather.rainMm, weather.dMax[0], weather.dMin[0], weather.dMax[1], weather.dMin[1],
                  weatherBlockReason() ? weatherBlockReason() : "none");
  } else if (cmd == "heap") {
    Serial.printf("free heap %u, lowest %u\n", ESP.getFreeHeap(), ESP.getMinFreeHeap());
  } else if (cmd == "reset") {
    Serial.println(F("restarting..."));
    delay(200);
    ESP.restart();
  } else Serial.println(F("unknown command, type: help"));
}

void debugInit() {
  lastSeenEvent = lastEvent;
  Serial.println(F("[debug] console on, type: help"));
}

void debugUpdate() {
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\n' || c == '\r') {
      handleLine(lineBuf);
      lineBuf = "";
    } else if (lineBuf.length() < 80) {
      lineBuf += c;
    }
  }
  if (lastEvent != lastSeenEvent) {       // every event is logged with a time stamp
    lastSeenEvent = lastEvent;
    Serial.printf("[%lus] %s\n", millis() / 1000, lastEvent.c_str());
  }
}
#endif
