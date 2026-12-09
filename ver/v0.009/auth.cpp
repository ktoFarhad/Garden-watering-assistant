#include "app.h"
#include "mbedtls/sha256.h"
#include <esp_system.h>
#if __has_include(<esp_random.h>)
#include <esp_random.h>
#endif

// Accounts live in flash. Passwords are never stored: only a salted SHA-256 hash
// (1000 rounds). Sessions live in RAM, so a reboot logs everybody out.
struct User {
  char name[13];
  uint8_t role;
  uint8_t mustChange;      // 1 = only a password change is allowed
  uint8_t salt[8];
  uint8_t hash[32];
};

struct UserStore {
  uint8_t version;
  uint8_t count;
  User users[MAX_USERS];
};

struct Session {
  char token[33];
  int8_t user;             // -1 = free slot
  uint32_t lastUse;
};

static UserStore store;
static Session sessions[4];
static uint8_t loginFails = 0;
static uint32_t lockedUntil = 0;

static void saveUsers() {
  preferences.putBytes("users", &store, sizeof(store));
}

static void hashPass(const uint8_t *salt, const String &pass, uint8_t *out) {
  uint8_t buf[8 + 64];
  const size_t plen = min((size_t)pass.length(), (size_t)64);
  memcpy(buf, salt, 8);
  memcpy(buf + 8, pass.c_str(), plen);
  mbedtls_sha256(buf, 8 + plen, out, 0);
  for (int i = 0; i < 1000; ++i) {
    uint8_t b2[40];
    memcpy(b2, out, 32);
    memcpy(b2 + 32, salt, 8);
    mbedtls_sha256(b2, 40, out, 0);
  }
}

static void setPassword(User &u, const String &pass) {
  for (uint8_t i = 0; i < 8; i += 4) {
    const uint32_t r = esp_random();
    memcpy(u.salt + i, &r, 4);
  }
  hashPass(u.salt, pass, u.hash);
}

static bool passwordOk(const User &u, const String &pass) {
  uint8_t h[32];
  hashPass(u.salt, pass, h);
  uint8_t diff = 0;                      // compare without stopping at the first difference
  for (uint8_t i = 0; i < 32; ++i) diff |= h[i] ^ u.hash[i];
  return diff == 0;
}

// (Re)creates the built-in admin with the temporary password. Other accounts stay.
static void resetAdmin() {
  int idx = -1;
  for (uint8_t i = 0; i < store.count; ++i) if (strcmp(store.users[i].name, DEFAULT_ADMIN_NAME) == 0) idx = i;
  if (idx < 0) {
    if (store.count >= MAX_USERS) idx = 0;           // full: the first account is replaced
    else idx = store.count++;
  }
  User &u = store.users[idx];
  memset(&u, 0, sizeof(u));
  strcpy(u.name, DEFAULT_ADMIN_NAME);
  u.role = ROLE_ADMIN;
  u.mustChange = 1;
  setPassword(u, DEFAULT_ADMIN_PASSWORD);
  saveUsers();
  lastEvent = "Admin password reset";
}

void authInit() {
  memset(&store, 0, sizeof(store));
  for (uint8_t i = 0; i < 4; ++i) sessions[i].user = -1;
  const bool ok = preferences.getBytesLength("users") == sizeof(store);
  if (ok) preferences.getBytes("users", &store, sizeof(store));
  if (!ok || store.version != 1 || store.count < 1 || store.count > MAX_USERS) {
    memset(&store, 0, sizeof(store));
    store.version = 1;
    resetAdmin();                                    // first start
  }
}

// Holding the control button while the board powers up for 10 s resets the admin password.
void authCheckResetButton() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  if (digitalRead(BUTTON_PIN) != LOW) return;
  const uint32_t t0 = millis();
  uint32_t lastShown = 99;
  while (digitalRead(BUTTON_PIN) == LOW) {
    const uint32_t held = millis() - t0;
    if (held >= AUTH_RESET_HOLD_MS) {
      resetAdmin();
      showMessage("Admin password", "reset: admin1234");
      displayUpdate();
      while (digitalRead(BUTTON_PIN) == LOW) delay(50);   // wait for release
      return;
    }
    const uint32_t left = (AUTH_RESET_HOLD_MS - held) / 1000 + 1;
    if (left != lastShown) {
      lastShown = left;
      char b[20];
      snprintf(b, sizeof(b), "keep holding %lus", (unsigned long)left);
      showMessage("Reset admin pwd?", b);
      displayUpdate();
    }
    delay(50);
  }
  showMessage("Reset cancelled", "");
  displayUpdate();
}

// ---------- login / sessions ----------
static void newToken(char *out) {
  static const char hex[] = "0123456789abcdef";
  for (uint8_t i = 0; i < 32; i += 8) {
    const uint32_t r = esp_random();
    for (uint8_t k = 0; k < 8; ++k) out[i + k] = hex[(r >> (4 * k)) & 0xF];
  }
  out[32] = 0;
}

int authLogin(const String &name, const String &pass, String &token) {
  const uint32_t now = millis();
  if (lockedUntil != 0 && (int32_t)(now - lockedUntil) < 0) return -2;
  int idx = -1;
  for (uint8_t i = 0; i < store.count; ++i) if (name == store.users[i].name) idx = i;
  bool ok = false;
  if (idx >= 0) ok = passwordOk(store.users[idx], pass);
  else { uint8_t d[32]; hashPass(store.users[0].salt, pass, d); }   // same time for unknown names
  if (!ok) {
    if (++loginFails >= LOGIN_MAX_FAILS) {
      loginFails = 0;
      lockedUntil = now + LOGIN_LOCK_MS;
      lastEvent = "Login locked: too many wrong passwords";
    }
    return -1;
  }
  loginFails = 0;
  int slot = -1;
  for (uint8_t i = 0; i < 4; ++i) if (sessions[i].user < 0) { slot = i; break; }
  if (slot < 0) {                                    // all busy: replace the oldest
    slot = 0;
    for (uint8_t i = 1; i < 4; ++i) if (now - sessions[i].lastUse > now - sessions[slot].lastUse) slot = i;
  }
  newToken(sessions[slot].token);
  sessions[slot].user = idx;
  sessions[slot].lastUse = now;
  token = sessions[slot].token;
  return idx;
}

int authSession(const String &token) {
  if (token.length() != 32) return -1;
  const uint32_t now = millis();
  for (uint8_t i = 0; i < 4; ++i) {
    if (sessions[i].user < 0 || token != sessions[i].token) continue;
    if (now - sessions[i].lastUse > SESSION_MS) { sessions[i].user = -1; return -1; }
    sessions[i].lastUse = now;
    return sessions[i].user;
  }
  return -1;
}

void authLogout(const String &token) {
  for (uint8_t i = 0; i < 4; ++i) if (sessions[i].user >= 0 && token == sessions[i].token) sessions[i].user = -1;
}

uint8_t authRole(int idx) { return (idx >= 0 && idx < store.count) ? store.users[idx].role : 0; }
const char *authName(int idx) { return (idx >= 0 && idx < store.count) ? store.users[idx].name : ""; }
bool authMustChange(int idx) { return idx >= 0 && idx < store.count && store.users[idx].mustChange; }

bool authChangePassword(int idx, const String &oldPass, const String &newPass, const char **err) {
  if (idx < 0 || idx >= store.count) { *err = "no such user"; return false; }
  User &u = store.users[idx];
  if (!passwordOk(u, oldPass)) { *err = "current password is wrong"; return false; }
  if (newPass.length() < 8 || newPass.length() > 32) { *err = "new password must be 8-32 characters"; return false; }
  if (newPass == DEFAULT_ADMIN_PASSWORD) { *err = "choose a different password"; return false; }
  setPassword(u, newPass);
  u.mustChange = 0;
  saveUsers();
  lastEvent = String("Password changed: ") + u.name;
  return true;
}

// ---------- account management ----------
int authUserCount() { return store.count; }

static bool validName(const String &n) {
  if (n.length() < 1 || n.length() > 12) return false;
  for (size_t i = 0; i < n.length(); ++i) {
    const char c = n[i];
    if (!(isalnum((unsigned char)c) || c == '_' || c == '-')) return false;
  }
  return true;
}

static int findUser(const String &n) {        // case-insensitive: "Admin" is the same account as "admin"
  for (uint8_t i = 0; i < store.count; ++i) if (strcasecmp(store.users[i].name, n.c_str()) == 0) return i;
  return -1;
}

static bool isBuiltin(int idx) { return strcmp(store.users[idx].name, DEFAULT_ADMIN_NAME) == 0; }

static bool passwordAllowed(const String &p, const char **err) {
  if (p.length() < 8 || p.length() > 32) { *err = "password must be 8-32 characters"; return false; }
  if (p == DEFAULT_ADMIN_PASSWORD) { *err = "choose a different password"; return false; }
  return true;
}

static void endSessionsOf(int idx) {          // log the user out everywhere
  for (uint8_t i = 0; i < 4; ++i) if (sessions[i].user == idx) sessions[i].user = -1;
}

// New accounts start with a temporary password the admin chooses: the user must change it at the first login.
bool authAddUser(const String &name, const String &pass, int role, const char **err) {
  if (!validName(name)) { *err = "name: 1-12 letters, digits, - or _"; return false; }
  if (findUser(name) >= 0) { *err = "this name is already taken"; return false; }
  if (store.count >= MAX_USERS) { *err = "no free slots (max 6 accounts)"; return false; }
  if (role < ROLE_VIEWER || role > ROLE_ADMIN) { *err = "unknown role"; return false; }
  if (!passwordAllowed(pass, err)) return false;
  User &u = store.users[store.count];
  memset(&u, 0, sizeof(u));
  strncpy(u.name, name.c_str(), 12);
  u.role = (uint8_t)role;
  u.mustChange = 1;
  setPassword(u, pass);
  ++store.count;
  saveUsers();
  lastEvent = String("Account added: ") + name;
  return true;
}

bool authDeleteUser(const String &name, int acting, const char **err) {
  const int idx = findUser(name);
  if (idx < 0) { *err = "no such account"; return false; }
  if (isBuiltin(idx)) { *err = "the built-in admin cannot be deleted"; return false; }
  if (idx == acting) { *err = "you cannot delete your own account"; return false; }
  for (uint8_t i = 0; i < 4; ++i) {           // session numbers shift with the list
    if (sessions[i].user == idx) sessions[i].user = -1;
    else if (sessions[i].user > idx) --sessions[i].user;
  }
  for (uint8_t i = idx; i + 1 < store.count; ++i) store.users[i] = store.users[i + 1];
  --store.count;
  memset(&store.users[store.count], 0, sizeof(User));
  saveUsers();
  lastEvent = "Account deleted";
  return true;
}

bool authSetRole(const String &name, int role, int acting, const char **err) {
  const int idx = findUser(name);
  if (idx < 0) { *err = "no such account"; return false; }
  if (isBuiltin(idx)) { *err = "the role of the built-in admin cannot be changed"; return false; }
  if (idx == acting) { *err = "you cannot change your own role"; return false; }
  if (role < ROLE_VIEWER || role > ROLE_ADMIN) { *err = "unknown role"; return false; }
  store.users[idx].role = (uint8_t)role;
  saveUsers();
  lastEvent = String("Role changed: ") + store.users[idx].name;
  return true;
}

bool authResetUserPassword(const String &name, const String &pass, int acting, const char **err) {
  const int idx = findUser(name);
  if (idx < 0) { *err = "no such account"; return false; }
  if (isBuiltin(idx)) { *err = "the built-in admin is reset with the board button"; return false; }
  if (idx == acting) { *err = "use Change password for your own account"; return false; }
  if (!passwordAllowed(pass, err)) return false;
  setPassword(store.users[idx], pass);
  store.users[idx].mustChange = 1;
  endSessionsOf(idx);
  saveUsers();
  lastEvent = String("Password reset: ") + store.users[idx].name;
  return true;
}
