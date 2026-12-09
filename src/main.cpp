#include <Arduino.h>

#include "drivers/buttons/buttons.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/light_sensor/light_sensor.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"
#include "utils/debug/debug.h"

// период отладочного вывода light_sensor
#define LIGHT_DEBUG_PERIOD_MS 1000

static uint32_t s_lastLightDebugMs = 0;

void setup() {
  initDebug();
  initDs3231();
  initSecondDots();
  initButtons();
  initLightSensor();
  initDisplay();
  displaySetSecondaryActive(SecondaryId::DATE);
  initBuzzer();
}

void loop() {
  updateDs3231();
  updateSecondDots();
  updateButtons();
  updateLightSensor();
  updateDisplay();
  updateBuzzer();

#if DEBUG_MODE
  // Дебаг буззера: клик SELECT — следующая мелодия по кругу (клик во время
  // звучания игнорируется), удержание UP — будильник вкл, удержание DOWN —
  // будильник выкл. «buzzer idle» печатается в момент окончания звука.
  static uint8_t s_debugMelodyId = 0; // индекс следующей мелодии для SELECT
  static bool s_debugBuzzerWasBusy = false; // прошлое состояние isBuzzerBusy()

  if (buttonClicked(ButtonId::SELECT)) {
    if (isBuzzerBusy()) {
      debugPrintlnF("buzzer busy, notify ignored");
    } else {
      NotificationId melody = static_cast<NotificationId>(s_debugMelodyId);
      switch (melody) {
      case NotificationId::SHIFT_START:
        debugPrintlnF("melody: shift start");
        break;
      case NotificationId::LUNCH_START:
        debugPrintlnF("melody: lunch start");
        break;
      case NotificationId::LUNCH_END:
        debugPrintlnF("melody: lunch end");
        break;
      case NotificationId::SHIFT_END:
        debugPrintlnF("melody: shift end");
        break;
      }
      buzzerNotify(melody);
      s_debugMelodyId = (s_debugMelodyId + 1) % BUZZER_NOTIFICATION_COUNT;
    }
  }
  if (buttonHeld(ButtonId::UP)) {
    debugPrintlnF("alarm on");
    buzzerAlarmOn();
  }
  if (buttonHeld(ButtonId::DOWN)) {
    debugPrintlnF("alarm off");
    buzzerAlarmOff();
  }
  bool buzzerBusy = isBuzzerBusy();
  if (s_debugBuzzerWasBusy && !buzzerBusy) {
    debugPrintlnF("buzzer idle");
  }
  s_debugBuzzerWasBusy = buzzerBusy;

  // отладочный вывод light_sensor
  if (millis() - s_lastLightDebugMs >= LIGHT_DEBUG_PERIOD_MS) {
    s_lastLightDebugMs = millis();
    debugPrint(F("light="));
    debugPrint(getLightSensorLevel());
    debugPrint(F(" bright="));
    debugPrint(getLightSensorBrightness());
    debugPrint(F(" dark="));
    debugPrintln(isLightSensorDark());

    char timeBuf[DS3231_TIME_STR_LEN];
    ds3231GetTimeString(timeBuf, sizeof(timeBuf));
    debugPrint(timeBuf);
    debugPrint(F(" ok="));
    debugPrint(isDs3231Ok());
    debugPrint(F(" reset="));
    debugPrintln(ds3231WasReset());
    debugPrint(F(" date="));
    debugPrint(ds3231GetDay());
    debugPrint(F("."));
    debugPrint(ds3231GetMonth());
    debugPrint(F("."));
    debugPrint(ds3231GetYear());
    debugPrint(F(" wd="));
    debugPrint(ds3231GetWeekDay());
  }
#endif
}
