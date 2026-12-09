#include "app.h"

// Optocoupler pulses run from the main loop with timers: nothing ever waits.
// ON and OFF can never be active together, and there is a pause between pulses.
static bool pulseActive = false;
static uint8_t pulsePin = 0;
static uint32_t pulseEnd = 0;
static uint32_t gapUntil = 0;
static int8_t pending = -1;          // -1 nothing, 0 = OFF waiting, 1 = ON waiting

void valveInit() {
  digitalWrite(OPTO_ON, LOW);
  digitalWrite(OPTO_OFF, LOW);
  pinMode(OPTO_ON, OUTPUT);
  pinMode(OPTO_OFF, OUTPUT);
}

// A newer request replaces a waiting one, so OFF is never lost behind an old ON.
void valvePulse(bool on) {
  pending = on ? 1 : 0;
#if DEBUG_TOOLS
  Serial.printf("[valve] %s requested\n", on ? "ON" : "OFF");
#endif
}

void valveUpdate() {
  const uint32_t now = millis();
  if (pulseActive && (int32_t)(now - pulseEnd) >= 0) {
    digitalWrite(pulsePin, LOW);
    pulseActive = false;
    gapUntil = now + PULSE_GAP_MS;
  }
  if (!pulseActive && pending >= 0 && (int32_t)(now - gapUntil) >= 0) {
    pulsePin = pending ? OPTO_ON : OPTO_OFF;
    pending = -1;
    digitalWrite(pulsePin, HIGH);
    pulseActive = true;
    pulseEnd = now + PRESS_MS;
#if DEBUG_TOOLS
    Serial.printf("[valve] pulse %s sent\n", pulsePin == OPTO_ON ? "ON" : "OFF");
#endif
  }
}

void startWatering(const char *reason) {
  if (watering) return;
  watering = true;
  wateringStartedAt = millis();
  valvePulse(true);
  lastEvent = String("Watering started: ") + reason;
}

void stopWatering(const char *reason) {
  if (!watering) return;
  watering = false;
  manualStopAt = 0;
  valvePulse(false);
  lastEvent = String("Watering stopped: ") + reason;
}

void stopByTimeLimit() {
  stopWatering("maximum watering time reached");
  cooldown = true;
  cooldownStartedAt = millis();
}

void emergencyStop() {
  if (watering) stopWatering("button");
  else valvePulse(false);
  showMessage("Valve STOP", "OFF sent");
}

void startManualWatering(uint32_t seconds) {
  startWatering("manual command");
  manualStopAt = millis() + seconds * 1000UL;
}

// Called every loop: end of the requested duration and the hard 10-minute limit.
void valveWatchdog() {
  const uint32_t now = millis();
  if (watering && manualStopAt != 0 && (int32_t)(now - manualStopAt) >= 0) {
    stopWatering("set duration reached");
  } else if (watering && now - wateringStartedAt >= MAX_WATERING_MS) {
    stopByTimeLimit();
  }
}
