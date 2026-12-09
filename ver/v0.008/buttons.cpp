#include "app.h"

// One control button (GPIO6 -> GND, internal pull-up):
//   info screens : click = next page, double click = menu, hold = STOP the valve
//   menu         : click = next item, double click = exit, hold = run the item
// It runs in its own task, so a press is not lost while loop() is busy.
// Events go to a queue and are handled in buttonsUpdate().
static QueueHandle_t buttonQueue;

static void sendButtonEvent(uint8_t ev) {
  xQueueSend(buttonQueue, &ev, 0);
}

static void buttonTask(void *) {
  bool raw = digitalRead(BUTTON_PIN);
  bool lastRaw = raw;
  bool stable = raw;
  uint32_t rawChangedAt = millis();
  uint32_t pressedAt = millis();
  uint32_t releasedAt = 0;
  uint8_t clicks = 0;
  bool longSent = (raw == LOW);   // held at boot: ignore until released

  for (;;) {
    const uint32_t now = millis();
    raw = digitalRead(BUTTON_PIN);
    if (raw != lastRaw) {
      lastRaw = raw;
      rawChangedAt = now;
    }
    if (raw != stable && now - rawChangedAt >= DEBOUNCE_MS) {
      stable = raw;
      if (stable == LOW) {
        pressedAt = now;
      } else {
        if (!longSent) {
          ++clicks;
          releasedAt = now;
        }
        longSent = false;
      }
    }
    if (stable == LOW && !longSent && now - pressedAt >= LONG_PRESS_MS) {
      longSent = true;
      clicks = 0;
      sendButtonEvent(EV_LONG);
    }
    if (stable == HIGH && clicks > 0 && now - releasedAt >= DOUBLE_CLICK_MS) {
      sendButtonEvent(clicks >= 2 ? EV_DOUBLE : EV_SINGLE);
      clicks = 0;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void buttonsInit() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  buttonQueue = xQueueCreate(8, sizeof(uint8_t));
  xTaskCreate(buttonTask, "button", 2048, nullptr, 1, nullptr);
}

void buttonsUpdate() {
  uint8_t ev;
  while (xQueueReceive(buttonQueue, &ev, 0) == pdTRUE) uiEvent(ev);
}
