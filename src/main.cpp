#include "drivers/at24/at24.h"
#include "drivers/bmp280/bmp280.h"
#include "drivers/buttons/buttons.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/dht22/dht22.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/light_sensor/light_sensor.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"
#include "logic/alarm/alarm.h"
#include "logic/auto_bright/auto_bright.h"
#include "ui/alarm_set/alarm_set.h"
#include "ui/alarm_view/alarm_view.h"
#include "ui/date_view/date_view.h"
#include "ui/param_set/param_set.h"
#include "ui/time_set/time_set.h"
#include "utils/debug/debug.h"
#include "utils/settings/settings.h"
#include <Arduino.h>

// период отладочного вывода light_sensor
#define LIGHT_DEBUG_PERIOD_MS 1000

static uint32_t s_lastLightDebugMs = 0;

void setup() {
  initDebug();
  initDs3231();
  initSecondDots();
  initAt24();
  initSettings();
  initAlarm();
  initButtons();
  initLightSensor();
  initDisplay();
  initDht22();
  initBmp280();
  initBuzzer();
}

void loop() {
  updateDs3231();
  updateSecondDots();
  updateButtons();
  updateLightSensor();
  updateAutoBright();
  updateDht22();
  updateBmp280();
  updateBuzzer();
  // порядок важен: будильник опрашивается после источников (кнопки, RTC) и
  // до редакторов — они видят флаги звонка и подавления кнопок
  updateAlarm();
  updateTimeSet();
  updateParamSet();
  updateAlarmSet();
  updateDateView();
  updateAlarmView();
  updateDisplay();

  // #if DEBUG_MODE
  //   // Дебаг буззера: клик SELECT — следующая мелодия по кругу (клик во время
  //   // звучания игнорируется), удержание UP — будильник вкл, удержание DOWN —
  //   // будильник выкл. «buzzer idle» печатается в момент окончания звука.
  //   static uint8_t s_debugMelodyId = 0; // индекс следующей мелодии для
  //   SELECT static bool s_debugBuzzerWasBusy = false; // прошлое состояние
  //   isBuzzerBusy()

  //   if (buttonClicked(ButtonId::SELECT)) {
  //     if (isBuzzerBusy()) {
  //       debugPrintlnF("buzzer busy, notify ignored");
  //     } else {
  //       NotificationId melody = static_cast<NotificationId>(s_debugMelodyId);
  //       switch (melody) {
  //       case NotificationId::SHIFT_START:
  //         debugPrintlnF("melody: shift start");
  //         break;
  //       case NotificationId::LUNCH_START:
  //         debugPrintlnF("melody: lunch start");
  //         break;
  //       case NotificationId::LUNCH_END:
  //         debugPrintlnF("melody: lunch end");
  //         break;
  //       case NotificationId::SHIFT_END:
  //         debugPrintlnF("melody: shift end");
  //         break;
  //       }
  //       buzzerNotify(melody);
  //       s_debugMelodyId = (s_debugMelodyId + 1) % BUZZER_NOTIFICATION_COUNT;
  //     }
  //   }
  //   if (buttonHeld(ButtonId::UP)) {
  //     debugPrintlnF("alarm on");
  //     buzzerAlarmOn();
  //   }
  //   if (buttonHeld(ButtonId::DOWN)) {
  //     debugPrintlnF("alarm off");
  //     buzzerAlarmOff();
  //   }
  //   bool buzzerBusy = isBuzzerBusy();
  //   if (s_debugBuzzerWasBusy && !buzzerBusy) {
  //     debugPrintlnF("buzzer idle");
  //   }
  //   s_debugBuzzerWasBusy = buzzerBusy;

  //   // отладочный вывод light_sensor
  //   if (millis() - s_lastLightDebugMs >= LIGHT_DEBUG_PERIOD_MS) {
  //     s_lastLightDebugMs = millis();
  //     debugPrint(F("light="));
  //     debugPrint(getLightSensorLevel());
  //     debugPrint(F(" bright="));
  //     debugPrint(getLightSensorBrightness());
  //     debugPrint(F(" dark="));
  //     debugPrintln(isLightSensorDark());

  //     debugPrint(F("t="));
  //     debugPrint(dht22GetTemp(), 1);
  //     debugPrint(F(" h="));
  //     debugPrint(dht22GetHum(), 1);
  //     debugPrint(F(" tOk="));
  //     debugPrint(isDht22TempValid() ? 1 : 0);
  //     debugPrint(F(" hOk="));
  //     debugPrintln(isDht22HumValid() ? 1 : 0);
  //   }
  // #endif
}
