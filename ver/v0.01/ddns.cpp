#include "app.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

// DuckDNS: the free name yourname.duckdns.org always points to your home internet address.
// The board sends its update from inside the router, so no extra device is needed.
static String domain, token;
static bool lastOk = false;
static uint32_t lastSuccess = 0;

void ddnsInit() {
  domain = preferences.getString("ddnsd", "");
  token = preferences.getString("ddnst", "");
}

bool ddnsEnabled() { return domain.length() > 0 && token.length() > 0; }
String ddnsDomain() { return domain; }
bool ddnsLastOk() { return lastOk; }
uint32_t ddnsAgoSec() { return lastSuccess == 0 ? 0 : (millis() - lastSuccess) / 1000; }

static bool tokenValid(const String &t) {
  if (t.length() != 36) return false;
  for (size_t i = 0; i < t.length(); ++i) {
    const char c = t[i];
    if (!(isxdigit((unsigned char)c) || c == '-')) return false;
  }
  return true;
}

// Empty domain and token = switch it off. Empty token with a domain = keep the saved token.
bool ddnsSet(const String &domainIn, const String &tokenIn, const char **err) {
  String d = domainIn;
  d.trim();
  d.toLowerCase();
  if (d.endsWith(".duckdns.org")) d = d.substring(0, d.length() - 12);
  String t = tokenIn;
  t.trim();
  if (d.length() == 0 && t.length() == 0) {
    domain = "";
    token = "";
    preferences.putString("ddnsd", "");
    preferences.putString("ddnst", "");
    lastOk = false;
    lastEvent = "DuckDNS switched off";
    return true;
  }
  if (d.length() < 1 || d.length() > 30) { *err = "name: 1-30 characters"; return false; }
  for (size_t i = 0; i < d.length(); ++i) {
    const char c = d[i];
    if (!(isalnum((unsigned char)c) || c == '-')) { *err = "name: only letters, digits and -"; return false; }
  }
  if (t.length() == 0) t = token;                    // keep the old token
  if (!tokenValid(t)) { *err = "the token is 36 characters (from duckdns.org)"; return false; }
  domain = d;
  token = t;
  preferences.putString("ddnsd", domain);
  preferences.putString("ddnst", token);
  lastOk = false;
  lastSuccess = 0;
  lastEvent = "DuckDNS settings saved";
  return true;
}

bool ddnsUpdate() {
  if (!ddnsEnabled()) return false;
  WiFiClientSecure client;
  client.setInsecure();                              // encrypted; the server is not verified (a later step)
  HTTPClient http;
  const String url = "https://www.duckdns.org/update?domains=" + domain + "&token=" + token + "&ip=";
  http.setTimeout(8000);
  if (!http.begin(client, url)) { lastOk = false; return false; }
  const int code = http.GET();
  const String body = (code == 200) ? http.getString() : String("");
  http.end();
  lastOk = body.startsWith("OK");
  if (lastOk) lastSuccess = millis();
  return lastOk;
}
