#include <Arduino.h>

#include "drivers/buttons/buttons.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/light_sensor/light_sensor.h"
#include "utils/debug/debug.h"

// период отладочного вывода light_sensor
#define LIGHT_DEBUG_PERIOD_MS 1000

static uint32_t s_lastLightDebugMs = 0;

void setup() {
  initDebug();
  initButtons();
  initLightSensor();
  initBuzzer();
}

void loop() {
  updateButtons();
  updateLightSensor();
  updateBuzzer();

  if (buttonClicked(ButtonId::SELECT)) {
    debugPrintlnF("SELECT clicked");
  }
  if (buttonHeld(ButtonId::UP)) {
    debugPrintlnF("UP held");
  }
  if (buttonStep(ButtonId::DOWN)) {
    debugPrintlnF("DOWN step");
  }

#if DEBUG_MODE
  if (millis() - s_lastLightDebugMs >= LIGHT_DEBUG_PERIOD_MS) {
    s_lastLightDebugMs = millis();
    debugPrint(F("light="));
    debugPrint(getLightSensorLevel());
    debugPrint(F(" bright="));
    debugPrint(getLightSensorBrightness());
    debugPrint(F(" dark="));
    debugPrintln(isLightSensorDark());
  }
#endif
}
