#include "app.h"
#include <WebServer.h>
#include "web_ui.h"      // INDEX_HTML_GZ: the page, gzip-compressed

static WebServer server(80);

// ---------- JSON ----------
static String jsonEscape(const String &s) {
  String o;
  for (size_t i = 0; i < s.length(); ++i) {
    const char c = s[i];
    if (c == '"' || c == '\\') o += '\\';
    if ((uint8_t)c >= 32) o += c;
  }
  return o;
}

static void appendMode(String &j, uint8_t i) {
  const Mode &m = modes[i];
  j += "{\"i\":" + String(i) + ",\"n\":\"" + String(m.name) + "\",\"t\":" + String(m.trigger) + ",\"times\":[";
  for (uint8_t k = 0; k < m.timeCount; ++k) j += (k ? "," : "") + String(m.timeMin[k]);
  j += "],\"k\":[";
  for (uint8_t k = 0; k < m.timeCount; ++k) j += (k ? "," : "") + String(m.reserved[k]);
  j += "],\"o\":[";
  for (uint8_t k = 0; k < m.timeCount; ++k) j += (k ? "," : "") + String((int)(int8_t)m.reserved[3 + k]);
  j += "],\"hb\":" + String(m.reserved[6]) + ",\"dur\":" + String(m.durationSec);
  j += ",\"soil\":" + String(m.useSoil) + ",\"s0\":" + String(m.soilStart) + ",\"s1\":" + String(m.soilStop);
  j += ",\"wx\":" + String(m.useWeather) + ",\"win\":" + String(m.useWindow);
  j += ",\"w0\":" + String(m.winFrom) + ",\"w1\":" + String(m.winTo) + ",\"ao\":" + String(m.afterOutage) + "}";
}

static String hhmm(int minutes) {
  char b[8];
  snprintf(b, sizeof(b), "%02d:%02d", minutes / 60, minutes % 60);
  return String(b);
}

String jsonStatus() {
  String j;
  j.reserve(2200);                       // one allocation instead of dozens
  j += "{\"modeId\":" + String(activeMode) + ",\"modeName\":\"" + String(modes[activeMode].name) + "\"";
  j += ",\"manual\":" + String(activeMode == 0 ? "true" : "false");
  j += ",\"watering\":" + String(watering ? "true" : "false");
  j += ",\"soilRaw\":[" + String(soil.raw[0]) + "," + String(soil.raw[1]) + "," + String(soil.raw[2]) + "]";
  j += ",\"soilPercent\":[" + String(soil.percent[0]) + "," + String(soil.percent[1]) + "," + String(soil.percent[2]) + "]";
  j += ",\"soilAverage\":" + String(soil.averagePercent);
  j += ",\"temperature\":" + (isnan(airTemperature) ? String("null") : String(airTemperature, 1));
  j += ",\"humidity\":" + (isnan(airHumidity) ? String("null") : String(airHumidity, 1));
  j += ",\"sensorValid\":" + String(soil.valid ? "true" : "false");
  j += ",\"weatherEnabled\":" + String(weatherEnabled ? "true" : "false");
  const char *block = weatherBlockReason();
  j += ",\"weatherBlock\":" + (block ? String("\"") + block + "\"" : String("null"));

  struct tm t;
  const bool haveTime = localNow(t);
  j += ",\"time\":" + (haveTime ? String("\"") + hhmm(t.tm_hour * 60 + t.tm_min) + "\"" : String("null"));
  char nx[8];
  j += ",\"next\":" + (nextSlotText(nx, sizeof(nx)) ? String("\"") + nx + "\"" : String("null"));
  j += ",\"outage\":" + String(outage ? "true" : "false");
  j += ",\"heat\":" + String(heatThresholdC) + ",\"heatActive\":" + String(heatActive ? "true" : "false");

  int sr, ss;
  if (haveTime && sunEvent(true, t.tm_yday, sr) && sunEvent(false, t.tm_yday, ss))
    j += ",\"sunrise\":\"" + hhmm(sr) + "\",\"sunset\":\"" + hhmm(ss) + "\"";
  else
    j += ",\"sunrise\":null,\"sunset\":null";

  if (weather.valid && weather.dailyValid) {
    j += ",\"forecast\":[";
    for (uint8_t k = 0; k < FORECAST_DAYS; ++k) {
      if (k) j += ",";
      j += "{\"max\":" + String(weather.dMax[k], 0) + ",\"min\":" + String(weather.dMin[k], 0) +
           ",\"rain\":" + String(weather.dRain[k], 0) + ",\"code\":" + String((int)weather.dCode[k]) + "}";
    }
    j += "]";
  }

  j += ",\"wifi\":{\"sta\":" + String(wifiConnected() ? "true" : "false") + ",\"ap\":" + String(wifiApActive() ? "true" : "false") +
       ",\"ssid\":\"" + jsonEscape(wifiSsid()) + "\",\"ip\":\"" + wifiIp() + "\",\"rssi\":" +
       String(wifiConnected() ? WiFi.RSSI() : 0) + "}";

  if (ddnsEnabled())
    j += ",\"ddns\":{\"domain\":\"" + ddnsDomain() + "\",\"ok\":" + String(ddnsLastOk() ? "true" : "false") +
         ",\"ago\":" + String(ddnsAgoSec()) + "}";
  j += ",\"modes\":[";
  for (uint8_t i = 0; i < modeCount; ++i) {
    if (i) j += ",";
    appendMode(j, i);
  }
  j += "],\"lastEvent\":\"" + jsonEscape(lastEvent) + "\"}";
  return j;
}

// ---------- helpers ----------
static void sendJsonResponse(int code, const String &body) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(code, "application/json", body);
}

static void sendError(int code, const char *msg) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(code, "text/plain", msg);
}

static void handleCORS() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "*");
  server.send(204);
}

static int parseCsv(const String &s, int *out, int maxN) {
  int n = 0;
  const char *p = s.c_str();
  while (*p && n < maxN) {
    out[n++] = atoi(p);
    while (*p && *p != ',') ++p;
    if (*p == ',') ++p;
  }
  return n;
}

static int idArg() {
  const String a = server.arg("id");
  return (a.length() > 0 && isDigit(a[0])) ? a.toInt() : -1;
}

// ---------- handlers ----------
static void handleRoot() {
  server.sendHeader("Content-Encoding", "gzip");
  server.send_P(200, "text/html", (PGM_P)INDEX_HTML_GZ, INDEX_HTML_GZ_LEN);
}

static void handleMode() {
  int requested = idArg();
  const String value = server.arg("value");   // old links: manual / auto
  if (requested < 0 && value == "manual") requested = 0;
  else if (requested < 0 && value == "auto") requested = 1;
  if (requested < 0 || requested >= modeCount) return sendError(400, "unknown mode id");
  setActiveMode((uint8_t)requested, true);
  sendJsonResponse(200, jsonStatus());
}

static void handleWater() {
  if (activeMode != 0) return sendError(409, "switch to Manual mode first");
  const uint32_t seconds = server.arg("seconds").toInt();
  if (seconds == 0 || seconds > 600) return sendError(400, "seconds must be 1..600");
  startManualWatering(seconds);
  sendJsonResponse(200, jsonStatus());
}

// POST /modes/save  id=new|1..7  name  t(1|2)  times  kinds  offs  hb  dur  soil s0 s1  wx  win w0 w1  ao
static void handleModeSave() {
  const String idText = server.arg("id");
  int id;
  if (idText == "new") {
    if (modeCount >= MAX_MODES) return sendError(409, "no free slots (max 8 modes)");
    id = modeCount;
  } else {
    id = idArg();
    if (id <= 0 || id >= modeCount) return sendError(400, "bad mode id (Manual cannot be edited)");
  }

  Mode m;
  memset(&m, 0, sizeof(m));
  String name = server.arg("name");
  name.trim();
  strncpy(m.name, name.c_str(), 12);
  m.trigger = (uint8_t)server.arg("t").toInt();
  if (m.trigger != TRIG_SOIL && m.trigger != TRIG_TIME) return sendError(400, "t must be 1 (soil) or 2 (time)");

  int tv[3] = {0, 0, 0}, kv[3] = {0, 0, 0}, ov[3] = {0, 0, 0};
  const int nt = parseCsv(server.arg("times"), tv, 3);
  parseCsv(server.arg("kinds"), kv, 3);   // 0 clock, 1 sunrise, 2 sunset
  parseCsv(server.arg("offs"), ov, 3);    // minutes, for sunrise/sunset
  for (int i = 0; i < nt && m.timeCount < 3; ++i) {
    const int kind = (kv[i] >= 0 && kv[i] <= 2) ? kv[i] : 0;
    if (kind == 0 && !(tv[i] >= 0 && tv[i] < 1440)) continue;
    m.timeMin[m.timeCount] = (kind == 0) ? (uint16_t)tv[i] : 0;
    m.reserved[m.timeCount] = (uint8_t)kind;
    m.reserved[3 + m.timeCount] = (uint8_t)(int8_t)constrain(ov[i], -120, 120);
    ++m.timeCount;
  }
  if (m.trigger == TRIG_TIME && m.timeCount == 0) return sendError(400, "at least one start time is needed");

  m.reserved[6] = server.arg("hb").toInt() ? 1 : 0;
  m.durationSec = (uint16_t)server.arg("dur").toInt();
  m.useSoil = server.arg("soil").toInt() ? 1 : 0;
  m.soilStart = (uint8_t)constrain(server.arg("s0").toInt(), 0, 100);
  m.soilStop = (uint8_t)constrain(server.arg("s1").toInt(), 0, 100);
  m.useWeather = server.arg("wx").toInt() ? 1 : 0;
  m.useWindow = server.arg("win").toInt() ? 1 : 0;
  m.winFrom = (uint16_t)constrain(server.arg("w0").toInt(), 0, 1439);
  m.winTo = (uint16_t)constrain(server.arg("w1").toInt(), 0, 1439);
  m.afterOutage = server.arg("ao").toInt() ? 1 : 0;
  sanitizeMode(m);   // the board has the last word: limits, thresholds, safe characters

  if (id == activeMode) {
    stopWatering("mode edited");
    for (uint8_t i = 0; i < 3; ++i) slotDone[i] = -1;
  }
  modes[id] = m;
  if (id == modeCount) ++modeCount;
  saveModes();
  lastEvent = String("Mode saved: ") + m.name;
  sendJsonResponse(200, jsonStatus());
}

static void handleModeDelete() {
  const int id = idArg();
  if (id <= 0 || id >= modeCount) return sendError(400, "bad mode id (Manual cannot be deleted)");
  if (id == activeMode) {
    stopWatering("mode deleted");
    activeMode = 0;
    for (uint8_t i = 0; i < 3; ++i) slotDone[i] = -1;
  } else if (activeMode > id) {
    --activeMode;
  }
  for (uint8_t i = id; i + 1 < modeCount; ++i) modes[i] = modes[i + 1];
  --modeCount;
  memset(&modes[modeCount], 0, sizeof(Mode));
  saveModes();
  preferences.putUChar("act", activeMode);
  lastEvent = "Mode deleted";
  sendJsonResponse(200, jsonStatus());
}

// Removes everything except Manual (used before importing a backup).
static void handleModesClear() {
  stopWatering("modes cleared");
  for (uint8_t i = 1; i < MAX_MODES; ++i) memset(&modes[i], 0, sizeof(Mode));
  modeCount = 1;
  activeMode = 0;
  for (uint8_t i = 0; i < 3; ++i) slotDone[i] = -1;
  saveModes();
  preferences.putUChar("act", 0);
  lastEvent = "Modes cleared";
  sendJsonResponse(200, jsonStatus());
}

static void handleModesReset() {
  stopWatering("modes reset");
  setDefaultModes();
  saveModes();
  preferences.putUChar("act", 0);
  lastEvent = "Modes reset to defaults";
  sendJsonResponse(200, jsonStatus());
}

static void handleHeat() {
  const String v = server.arg("value");
  if (v.length() > 0 && isDigit(v[0])) {
    heatThresholdC = (uint8_t)constrain(v.toInt(), 0, 60);
    preferences.putUChar("heat", heatThresholdC);
    if (heatThresholdC == 0) heatActive = false;
  }
  sendJsonResponse(200, jsonStatus());
}

// POST /wifi/save  ssid  pass
static void handleWifiSave() {
  if (!wifiSaveCredentials(server.arg("ssid"), server.arg("pass")))
    return sendError(400, "ssid 1-32 chars, password empty or 8-63 chars");
  sendJsonResponse(200, "{\"ok\":true}");
}

// ---------- accounts ----------
static String cookieToken() {
  const String c = server.header("Cookie");
  const int p = c.indexOf("sid=");
  if (p < 0) return "";
  int e = c.indexOf(';', p);
  if (e < 0) e = c.length();
  return c.substring(p + 4, e);
}

// true = request may continue. Otherwise the error answer has been sent already.
static bool authorize(uint8_t minRole, bool allowMustChange = false) {
  const int u = authSession(cookieToken());
  if (u < 0) { sendError(401, "login required"); return false; }
  if (authMustChange(u) && !allowMustChange) { sendError(403, "change the password first"); return false; }
  if (authRole(u) < minRole) { sendError(403, "not allowed for your account"); return false; }
  return true;
}

static String userJson(int u) {
  return String("{\"name\":\"") + authName(u) + "\",\"role\":" + String(authRole(u)) +
         ",\"mustChange\":" + String(authMustChange(u) ? "true" : "false") + "}";
}

static void handleLogin() {
  String token;
  const int u = authLogin(server.arg("name"), server.arg("pass"), token);
  if (u == -2) return sendError(429, "too many attempts, wait a minute");
  if (u < 0) return sendError(401, "wrong name or password");
  server.sendHeader("Set-Cookie", "sid=" + token + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=" + String(SESSION_MS / 1000));
  sendJsonResponse(200, userJson(u));
}

static void handleLogout() {
  authLogout(cookieToken());
  server.sendHeader("Set-Cookie", "sid=; Path=/; Max-Age=0");
  sendJsonResponse(200, "{\"ok\":true}");
}

static void handlePassword() {
  const int u = authSession(cookieToken());
  if (u < 0) return sendError(401, "login required");
  const char *err = "";
  if (!authChangePassword(u, server.arg("old"), server.arg("new"), &err)) return sendError(400, err);
  sendJsonResponse(200, userJson(u));
}

static String usersJson() {
  String j = "[";
  for (int i = 0; i < authUserCount(); ++i) {
    if (i) j += ",";
    j += userJson(i);
  }
  return j + "]";
}

static int actingUser() { return authSession(cookieToken()); }

static void handleUsersAdd() {
  const char *err = "";
  if (!authAddUser(server.arg("name"), server.arg("pass"), server.arg("role").toInt(), &err)) return sendError(400, err);
  sendJsonResponse(200, usersJson());
}

static void handleUsersDelete() {
  const char *err = "";
  if (!authDeleteUser(server.arg("name"), actingUser(), &err)) return sendError(400, err);
  sendJsonResponse(200, usersJson());
}

static void handleUsersRole() {
  const char *err = "";
  if (!authSetRole(server.arg("name"), server.arg("role").toInt(), actingUser(), &err)) return sendError(400, err);
  sendJsonResponse(200, usersJson());
}

static void handleUsersPass() {
  const char *err = "";
  if (!authResetUserPassword(server.arg("name"), server.arg("pass"), actingUser(), &err)) return sendError(400, err);
  sendJsonResponse(200, usersJson());
}

static void handleDdnsSave() {
  const char *err = "";
  if (!ddnsSet(server.arg("domain"), server.arg("token"), &err)) return sendError(400, err);
  sendJsonResponse(200, jsonStatus());
}

// Every page of the API needs a minimum role: viewer (look), user (control), admin (settings).
static void route(const char *path, HTTPMethod method, uint8_t minRole, void (*fn)()) {
  server.on(path, method, [fn, minRole]() {
    if (authorize(minRole)) fn();
  });
  server.on(path, HTTP_OPTIONS, handleCORS);
}

void webInit() {
  server.on("/", HTTP_GET, handleRoot);                 // the page itself holds no secrets
  server.on("/login", HTTP_POST, handleLogin);
  server.on("/logout", HTTP_GET, handleLogout);
  server.on("/password", HTTP_POST, handlePassword);
  server.on("/me", HTTP_GET, []() {
    if (authorize(ROLE_VIEWER, true)) sendJsonResponse(200, userJson(authSession(cookieToken())));
  });

  route("/status", HTTP_GET, ROLE_VIEWER, []() { sendJsonResponse(200, jsonStatus()); });
  route("/mode", HTTP_GET, ROLE_USER, handleMode);
  route("/water", HTTP_GET, ROLE_USER, handleWater);
  route("/stop", HTTP_GET, ROLE_USER, []() {
    if (watering) stopWatering("manual command");
    else valvePulse(false);
    sendJsonResponse(200, jsonStatus());
  });
  route("/weather", HTTP_GET, ROLE_ADMIN, []() {
    const String value = server.arg("value");
    if (value == "on") setWeatherEnabled(true);
    else if (value == "off") setWeatherEnabled(false);
    sendJsonResponse(200, jsonStatus());
  });
  route("/heat", HTTP_GET, ROLE_ADMIN, handleHeat);
  route("/modes/save", HTTP_POST, ROLE_ADMIN, handleModeSave);
  route("/modes/delete", HTTP_GET, ROLE_ADMIN, handleModeDelete);
  route("/modes/clear", HTTP_GET, ROLE_ADMIN, handleModesClear);
  route("/modes/reset", HTTP_GET, ROLE_ADMIN, handleModesReset);
  route("/wifi/save", HTTP_POST, ROLE_ADMIN, handleWifiSave);
  route("/ddns/save", HTTP_POST, ROLE_ADMIN, handleDdnsSave);
  route("/users", HTTP_GET, ROLE_ADMIN, []() { sendJsonResponse(200, usersJson()); });
  route("/users/add", HTTP_POST, ROLE_ADMIN, handleUsersAdd);
  route("/users/delete", HTTP_POST, ROLE_ADMIN, handleUsersDelete);
  route("/users/role", HTTP_POST, ROLE_ADMIN, handleUsersRole);
  route("/users/pass", HTTP_POST, ROLE_ADMIN, handleUsersPass);
  server.onNotFound([]() {
    if (server.method() == HTTP_OPTIONS) handleCORS();
    else sendError(404, "not found");
  });
  static const char *keys[] = {"Cookie"};
  server.collectHeaders(keys, 1);                        // needed to read the login cookie
  server.begin();
}

void webUpdate() {
  server.handleClient();
}
