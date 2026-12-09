#include "app.h"

// Router connection + own setup network + "outage" detection.
// WiFi lost = no 220 V = the valve cannot open. The setup network never stops the
// board from retrying the router, so it reconnects by itself when power returns.
static String staSsid, staPass;
static bool apOn = false;
static uint32_t upSince = 0, downSince = 0, lastRetry = 0;
static bool offResendPending = false;
static uint32_t offResendAt = 0;

#if DEBUG_TOOLS
bool dbgWifiDown = false;
#endif

bool wifiConnected() {
#if DEBUG_TOOLS
  if (dbgWifiDown) return false;
#endif
  return WiFi.status() == WL_CONNECTED;
}

bool wifiApActive() { return apOn; }
String wifiSsid() { return staSsid; }
String wifiIp() {
  if (wifiConnected()) return WiFi.localIP().toString();
  if (apOn) return WiFi.softAPIP().toString();
  return "0.0.0.0";
}

static void apStart() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID);
  apOn = true;
  lastEvent = "Setup network opened";
}

static void apStop() {
  WiFi.softAPdisconnect(true);
  apOn = false;
}

static void staBegin() {
  if (staSsid.length() == 0) return;
  WiFi.begin(staSsid.c_str(), staPass.c_str());
  WiFi.setTxPower(WIFI_POWER_8_5dBm);   // helps many C3 SuperMini boards
}

void wifiInit() {
  staSsid = preferences.getString("ssid", WIFI_SSID_DEFAULT);
  staPass = preferences.getString("pass", WIFI_PASSWORD_DEFAULT);
  WiFi.mode(WIFI_STA);
  staBegin();
  WiFi.setSleep(false);                 // modem sleep makes every web answer slow
  downSince = millis();
}

bool wifiSaveCredentials(const String &ssid, const String &pass) {
  if (ssid.length() < 1 || ssid.length() > 32 || pass.length() > 63) return false;
  if (pass.length() > 0 && pass.length() < 8) return false;
  preferences.putString("ssid", ssid);
  preferences.putString("pass", pass);
  staSsid = ssid;
  staPass = pass;
  WiFi.disconnect(false);
  staBegin();
  lastRetry = millis();
  downSince = millis();
  lastEvent = "WiFi settings saved";
  return true;
}

// ---------- outage ----------
void startOutage() {
  outage = true;
  outageFromBoot = false;
  pickedDuringOutage = false;
  if (watering) {
    // The OFF pulse would go nowhere. Just forget the run; OFF is sent when power is back.
    watering = false;
    manualStopAt = 0;
    lastEvent = "Watering interrupted: WiFi/power lost";
  } else {
    lastEvent = "WiFi lost: automation paused";
  }
}

void endOutage() {
  outage = false;
  if (watering && !outageFromBoot) {
    watering = false;                    // an interrupted run is not resumed
    manualStopAt = 0;
  }
  cooldown = false;
  if (!watering) {
    valvePulse(false);                   // start from a known state
    offResendPending = true;
    offResendAt = millis() + OFF_RESEND_MS;
  }
  if (!outageFromBoot) {
    lastEvent = "Power/WiFi back: valve OFF sent";
    if (modes[activeMode].afterOutage == 1 && activeMode != 0 && !pickedDuringOutage) {
      setActiveMode(0, false);
      lastEvent = "Power back: switched to Manual";
    }
  }
  outageFromBoot = false;
}

#if DEBUG_TOOLS
void debugSkipWifiDelays() {          // make the 2 min / 25 s waits pass at once
  downSince = millis() - OUTAGE_AFTER_MS - 1000;
  upSince = millis() - RESTORE_DELAY_MS - 1000;
}
#endif

void wifiUpdate() {
  const uint32_t now = millis();
  const bool up = wifiConnected();

  if (up) {
    downSince = 0;
    if (upSince == 0) upSince = now;
  } else {
    upSince = 0;
    if (downSince == 0) downSince = now;
    if (staSsid.length() && now - lastRetry >= WIFI_RETRY_MS) {   // keep trying the router
      lastRetry = now;
      staBegin();
    }
  }

  // own setup network: only when there is no router to talk to
  const bool needAp = staSsid.length() == 0 || (!up && now - downSince >= AP_AFTER_MS);
  if (needAp && !apOn) apStart();
  else if (apOn && !needAp && up && now - upSince >= AP_OFF_AFTER_MS) apStop();

  if (!REQUIRE_WIFI_FOR_AUTOMATION) {
    outage = false;
    return;
  }
  if (up) {
    if (outage && now - upSince >= RESTORE_DELAY_MS) endOutage();
  } else if (!outage && now - downSince >= OUTAGE_AFTER_MS) {
    startOutage();
  }
  if (offResendPending && (int32_t)(now - offResendAt) >= 0) {
    offResendPending = false;
    if (!watering) valvePulse(false);
  }
}
