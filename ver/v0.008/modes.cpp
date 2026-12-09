#include "app.h"

// ---------- storage ----------
void sanitizeMode(Mode &m) {
  m.name[12] = 0;
  for (uint8_t i = 0; m.name[i]; ++i) {
    const char c = m.name[i];
    if (!(isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_' || c == '+')) m.name[i] = '_';
  }
  if (m.name[0] == 0) strcpy(m.name, "Mode");
  if (m.trigger > TRIG_TIME) m.trigger = TRIG_NONE;
  if (m.timeCount > 3) m.timeCount = 3;
  for (uint8_t i = 0; i < 3; ++i) if (m.timeMin[i] >= 1440) m.timeMin[i] = 0;
  if (m.winFrom >= 1440) m.winFrom = 0;
  if (m.winTo >= 1440) m.winTo = 0;
  if (m.soilStart > 100) m.soilStart = 100;
  if (m.soilStop > 100) m.soilStop = 100;
  m.useSoil = m.useSoil ? 1 : 0;
  m.useWeather = m.useWeather ? 1 : 0;
  m.useWindow = m.useWindow ? 1 : 0;
  if (m.trigger == TRIG_SOIL) m.useSoil = 1;   // a soil mode without soil makes no sense
  if ((m.trigger == TRIG_SOIL || m.useSoil) && m.soilStop <= m.soilStart) m.soilStop = min(100, (int)m.soilStart + 10);
  if (m.durationSec < 5 || m.durationSec > 600) m.durationSec = 300;
  if (m.afterOutage > 1) m.afterOutage = 0;
  for (uint8_t i = 0; i < 3; ++i) if (m.reserved[i] > 2) m.reserved[i] = 0;
  m.reserved[6] = m.reserved[6] ? 1 : 0;
}

void setDefaultModes() {
  memset(modes, 0, sizeof(modes));
  // 0: Manual (built in, cannot be deleted)
  strcpy(modes[0].name, "Manual");
  modes[0].trigger = TRIG_NONE;
  // 1: Auto = the original behaviour
  strcpy(modes[1].name, "Auto");
  modes[1].trigger = TRIG_SOIL;
  modes[1].useSoil = 1;
  modes[1].soilStart = START_WATERING_PERCENT;
  modes[1].soilStop = STOP_WATERING_PERCENT;
  modes[1].useWeather = 1;
  // 2: morning + evening, only if the soil is not wet
  strcpy(modes[2].name, "Morn+Eve");
  modes[2].trigger = TRIG_TIME;
  modes[2].timeCount = 2;
  modes[2].timeMin[0] = 7 * 60;
  modes[2].timeMin[1] = 18 * 60;
  modes[2].durationSec = 300;
  modes[2].useSoil = 1;
  modes[2].soilStart = 45;
  modes[2].soilStop = 60;
  modes[2].useWeather = 1;
  for (uint8_t i = 0; i < 3; ++i) sanitizeMode(modes[i]);
  modeCount = 3;
  activeMode = 0;
}

void saveModes() {
  ModeStore s;
  memset(&s, 0, sizeof(s));
  s.version = 1;
  s.count = modeCount;
  memcpy(s.modes, modes, sizeof(modes));
  preferences.putBytes("modes", &s, sizeof(s));
}

static bool loadModes() {
  if (preferences.getBytesLength("modes") != sizeof(ModeStore)) return false;
  ModeStore s;
  preferences.getBytes("modes", &s, sizeof(s));
  if (s.version != 1 || s.count < 1 || s.count > MAX_MODES) return false;
  memcpy(modes, s.modes, sizeof(modes));
  modeCount = s.count;
  for (uint8_t i = 0; i < modeCount; ++i) sanitizeMode(modes[i]);
  memset(&modes[0], 0, sizeof(Mode));          // mode 0 is always Manual
  strcpy(modes[0].name, "Manual");
  sanitizeMode(modes[0]);
  return true;
}

void modesInit() {
  if (!loadModes()) {
    setDefaultModes();
    saveModes();
  }
  if (preferences.isKey("act")) activeMode = preferences.getUChar("act", 0);
  else activeMode = preferences.getBool("auto", false) ? 1 : 0;   // old firmware setting
  if (activeMode >= modeCount) activeMode = 0;
}

void setActiveMode(uint8_t idx, bool byUser) {
  if (idx >= modeCount) idx = 0;
  if (idx != activeMode) {
    stopWatering("mode changed");
    for (uint8_t i = 0; i < 3; ++i) slotDone[i] = -1;
    badReadings = 0;
  }
  activeMode = idx;
  preferences.putUChar("act", activeMode);
  if (byUser && outage) pickedDuringOutage = true;
  lastEvent = String("Mode: ") + modes[activeMode].name;
}

// ---------- engine ----------
// nullptr = nothing forbids watering right now.
static const char *blockReason(const Mode &m) {
  if (m.useWindow) {
    struct tm t;
    if (!localNow(t)) return "no time yet";
    const int mn = t.tm_hour * 60 + t.tm_min;
    const bool inside = (m.winFrom <= m.winTo) ? (mn >= m.winFrom && mn < m.winTo)
                                               : (mn >= m.winFrom || mn < m.winTo);
    if (!inside) return "outside time window";
  }
  if (m.reserved[6] && heatActive) return "heat";
  if (m.useWeather) return weatherBlockReason();
  return nullptr;
}

bool nextSlotText(char *buf, size_t n) {
  const Mode &m = modes[activeMode];
  struct tm t;
  if (m.trigger != TRIG_TIME || m.timeCount == 0 || !localNow(t)) return false;
  const int nowMin = t.tm_hour * 60 + t.tm_min;
  int best = 5000, bestMin = 0;
  for (uint8_t i = 0; i < m.timeCount; ++i) {
    const int sm = slotMinute(m, i, t.tm_yday);
    if (sm < 0) continue;
    int d = (sm - nowMin + 1440) % 1440;
    if (d == 0 && slotDone[i] == t.tm_yday * 1440 + nowMin) d = 1440;
    if (d < best) {
      best = d;
      bestMin = sm;
    }
  }
  if (best == 5000) return false;
  snprintf(buf, n, "%02d:%02d", bestMin / 60, bestMin % 60);
  return true;
}

void evaluateAutomation() {
  if (activeMode == 0) return;          // Manual: nothing automatic
  if (outage) return;                    // no WiFi = no 220 V: skip, mark nothing as done
  const Mode &m = modes[activeMode];
  if (m.trigger == TRIG_NONE) return;

  if (m.useSoil) {
    if (!soil.valid) {
      if (badReadings < MAX_BAD_READINGS) ++badReadings;
      if (badReadings >= MAX_BAD_READINGS) stopWatering("sensor fault");
      return;
    }
    badReadings = 0;
  }
  if (cooldown && millis() - cooldownStartedAt >= COOLDOWN_MS) cooldown = false;

  const char *block = blockReason(m);
  if (watering && millis() - wateringStartedAt >= MAX_WATERING_MS) {
    stopByTimeLimit();
    return;
  }
  if (watering && block) {
    stopWatering(block);
    return;
  }

  if (m.trigger == TRIG_SOIL) {
    if (!watering && !cooldown && soil.averagePercent <= m.soilStart) {
      if (block) lastEvent = String("Watering skipped: ") + block;
      else startWatering("soil is dry");
    } else if (watering && soil.averagePercent >= m.soilStop) {
      stopWatering("soil is wet");
    }
    return;
  }

  // TRIG_TIME
  if (watering) {
    if (m.useSoil && soil.averagePercent >= m.soilStop) stopWatering("soil is wet");
    return;   // otherwise the duration timer (valveWatchdog) stops it
  }
  struct tm t;
  if (!localNow(t)) return;               // no time = no timed watering
  const int nowMin = t.tm_hour * 60 + t.tm_min;
  const int32_t key = t.tm_yday * 1440 + nowMin;
  for (uint8_t i = 0; i < m.timeCount; ++i) {
    if (slotMinute(m, i, t.tm_yday) != nowMin || slotDone[i] == key) continue;
    slotDone[i] = key;                    // each slot fires once; missed slots are not caught up
    if (cooldown) lastEvent = "Schedule skipped: pause";
    else if (block) lastEvent = String("Schedule skipped: ") + block;
    else if (m.useSoil && soil.averagePercent > m.soilStart) lastEvent = "Schedule skipped: soil not dry";
    else {
      startWatering("schedule");
      uint32_t sec = m.durationSec;
      if (sec > MAX_WATERING_MS / 1000UL) sec = MAX_WATERING_MS / 1000UL;
      manualStopAt = millis() + sec * 1000UL;
    }
    break;
  }
}
