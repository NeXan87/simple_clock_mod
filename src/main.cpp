#include <Arduino.h>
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
#include "logic/shift/shift.h"
#include "logic/weather_forecast/weather_forecast.h"
#include "ui/alarm_set/alarm_set.h"
#include "ui/alarm_view/alarm_view.h"
#include "ui/date_view/date_view.h"
#include "ui/daily_extremes/daily_extremes.h"
#include "ui/param_set/param_set.h"
#include "ui/shift_set/shift_set.h"
#include "ui/time_set/time_set.h"
#include "utils/debug/debug.h"
#include "utils/drivers_debug/drivers_debug.h"
#include "utils/settings/settings.h"

void setup() {
  initDebug();
  initDs3231();
  initSecondDots();
  initAt24();
  initSettings();
  settingsApplyAll();  // динамик (Pr01) — до initBuzzer(): приветствие молчит при выключенном звуке;
                       // анимации (Pr02/Pr03) — до initDisplay(): сеттеры max72xx пишут static-состояние
  initAlarm();
  initShift();
  initButtons();
  initLightSensor();
  initDisplay();
  initDht22();
  initDailyExtremes();
  initBmp280();
  initWeatherForecast();
  initBuzzer();
}

void loop() {
  updateDs3231();
  updateSettings();
  updateSecondDots();
  updateButtons();
  updateLightSensor();
  updateAutoBright();
  updateDht22();
  updateBmp280();
  updateWeatherForecast();
  updateBuzzer();
  updateAlarm();
  updateDailyExtremes();
  updateDateView();
  updateShift();
  updateTimeSet();
  updateShiftSet();  // сначала: завершённый SELECT из param_set не должен открыть расписание
  updateParamSet();
  updateAlarmSet();
  updateAlarmView();
  updateDriversDebug();
  updateDisplay();
}
