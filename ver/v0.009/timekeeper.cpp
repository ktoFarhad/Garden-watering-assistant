#include "app.h"

static uint32_t lastTimeSync = 0;

bool timeValid() {
  return time(nullptr) > 1700000000L;
}

bool localNow(struct tm &t) {
  if (!timeValid()) return false;
  time_t n = time(nullptr);
  localtime_r(&n, &t);
  return true;
}

void timeInit() {
  configTime(TZ_OFFSET_SEC, 0, "pool.ntp.org", "time.google.com");
}

// NTP runs by itself once the clock is set (re-sync about hourly). Until the first
// sync we ask again every minute whenever the router is connected.
void timeMaintain() {
  if (timeValid() || !wifiConnected()) return;
  if (lastTimeSync != 0 && millis() - lastTimeSync < TIME_RETRY_MS) return;
  lastTimeSync = millis();
  timeInit();
}

// Classic almanac formula, accuracy about 1-2 minutes. No internet needed.
bool sunEvent(bool rising, int yday, int &minutes) {
  const double rad = PI / 180.0;
  const double lngHour = WEATHER_LON / 15.0;
  const double t = (yday + 1) + ((rising ? 6.0 : 18.0) - lngHour) / 24.0;
  const double M = 0.9856 * t - 3.289;
  double L = M + 1.916 * sin(M * rad) + 0.020 * sin(2 * M * rad) + 282.634;
  L = fmod(L + 720.0, 360.0);
  double RA = atan(0.91764 * tan(L * rad)) / rad;
  RA = fmod(RA + 720.0, 360.0);
  RA += (floor(L / 90.0) * 90.0) - (floor(RA / 90.0) * 90.0);
  RA /= 15.0;
  const double sinDec = 0.39782 * sin(L * rad);
  const double cosDec = cos(asin(sinDec));
  const double cosH = (cos(90.833 * rad) - sinDec * sin(WEATHER_LAT * rad)) / (cosDec * cos(WEATHER_LAT * rad));
  if (cosH > 1.0 || cosH < -1.0) return false;
  double H = acos(cosH) / rad;
  if (rising) H = 360.0 - H;
  H /= 15.0;
  const double T = H + RA - 0.06571 * t - 6.622;
  const double UT = fmod(T - lngHour + 48.0, 24.0);
  const double local = fmod(UT + TZ_OFFSET_SEC / 3600.0 + 24.0, 24.0);
  minutes = (int)(local * 60.0 + 0.5) % 1440;
  return true;
}

// Start minute of slot i of a mode for the given day (clock time or sun +- offset).
int slotMinute(const Mode &m, uint8_t i, int yday) {
  const uint8_t kind = m.reserved[i];
  if (kind == 0) return m.timeMin[i];
  int ev;
  if (!sunEvent(kind == 1, yday, ev)) return -1;
  const int v = ev + (int8_t)m.reserved[3 + i];
  return ((v % 1440) + 1440) % 1440;
}
