#include "ui/daily_extremes/daily_extremes.h"

#include <Arduino.h>

#include "config.h"

#include "drivers/buttons/buttons.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"
#include "logic/alarm/alarm.h"
#include "ui/alarm_set/alarm_set.h"
#include "ui/alarm_view/alarm_view.h"
#include "ui/date_view/date_view.h"
#include "ui/param_set/param_set.h"
#include "ui/shift_set/shift_set.h"
#include "ui/time_set/time_set.h"

static_assert(sizeof(uint8_t) + sizeof(uint8_t) + sizeof(uint8_t) + sizeof(uint8_t) == 4,
              "Daily extremes must use exactly four bytes of value storage");

// Все значения неотрицательны: температуры ниже 0 °C отсекаются при вводе
// (вне рабочего диапазона часов), влажность при выводе ограничена 99.
static uint8_t s_tempHi = 0;
static uint8_t s_tempLo = 0;
static uint8_t s_humHi = 0;
static uint8_t s_humLo = 0;
static bool s_haveSample = false;
static uint16_t s_dateKey = 0xFFFF;
static bool s_active = false;
static uint8_t s_frame = 0;
static uint32_t s_frameStartMs = 0;
static uint32_t s_frameDurationMs = static_cast<uint32_t>(DISPLAY_DAILY_EXTREMES_FRAME_MS);

static void resetExtremes(uint16_t dateKey) {
  s_haveSample = false;
  s_dateKey = dateKey;
}

void initDailyExtremes() {
  s_tempHi = 0;
  s_tempLo = 0;
  s_humHi = 0;
  s_humLo = 0;
  s_dateKey = 0xFFFF;
  s_haveSample = false;
  s_active = false;
  s_frame = 0;
  s_frameStartMs = 0;
}

static uint16_t currentDateKey() {
  return static_cast<uint16_t>(((ds3231GetYear() % 100U) * 512U) + (ds3231GetMonth() * 32U) + ds3231GetDay());
}

static void renderFrame() {
  const bool temperature = (s_frame < 2);
  const bool high = (s_frame == 0 || s_frame == 2);
  uint8_t value = 0;
  if (temperature) {
    value = high ? s_tempHi : s_tempLo;
  } else {
    value = high ? s_humHi : s_humLo;
  }
  if (!temperature && value > 99U) {
    value = 99U;
  }
  char symbols[4] = {high ? 'H' : 'L', high ? 'I' : 'O', '0', '0'};
  if (value >= 100U) {
    symbols[2] = static_cast<char>('0' + (value / 100U));
    symbols[3] = static_cast<char>('0' + ((value / 10U) % 10U));
  } else {
    symbols[2] = static_cast<char>('0' + ((value / 10U) % 10U));
    symbols[3] = static_cast<char>('0' + (value % 10U));
  }
  displaySetPrimaryOverride(symbols);
  displaySetPrimaryDp(0);
  displaySetBlink(DisplayBlink::NONE);
  displaySetSecondaryText(temperature ? "tEMP" : "HUMI");
}

static void exitView() {
  displayClearPrimaryOverride();
  displaySetSecondaryActive(SecondaryId::TEMP);
  secondDotsBlinkOn();
  s_active = false;
}

static bool isClockMode() {
  return !isTimeSetActive() && !isParamSetActive() && !isAlarmSetActive() && !isShiftSetActive() &&
         !isDateViewActive() && !isAlarmViewActive() && !isDailyExtremesActive() && !alarmIsRinging() &&
         !alarmInputSuppressed();
}

void dailyExtremesObserve(int16_t tempTenths, int16_t humidityTenths) {
  if (!isDs3231Ok()) {
    return;
  }
  // Часы предназначены для помещений с температурой не ниже 0 °C;
  // отрицательные измерения не входят в статистику.
  if (tempTenths < 0) {
    return;
  }
  const uint16_t dateKey = currentDateKey();
  if (dateKey != s_dateKey) {
    resetExtremes(dateKey);
  }
  const uint8_t temp = static_cast<uint8_t>((tempTenths + 5) / 10);
  const uint8_t humidity = static_cast<uint8_t>((humidityTenths >= 985) ? 99 : (humidityTenths + 5) / 10);
  if (!s_haveSample) {
    s_tempHi = temp;
    s_tempLo = temp;
    s_humHi = humidity;
    s_humLo = humidity;
    s_haveSample = true;
    return;
  }
  if (temp > s_tempHi) {
    s_tempHi = temp;
  }
  if (temp < s_tempLo) {
    s_tempLo = temp;
  }
  if (humidity > s_humHi) {
    s_humHi = humidity;
  }
  if (humidity < s_humLo) {
    s_humLo = humidity;
  }
}

void updateDailyExtremes() {
  if (isDs3231Ok()) {
    const uint16_t dateKey = currentDateKey();
    if (dateKey != s_dateKey) {
      resetExtremes(dateKey);
      if (s_active) {
        exitView();
        return;
      }
    }
  }
  if (s_active && !isDs3231Ok()) {
    exitView();
    return;
  }
  if (alarmIsRinging() || alarmInputSuppressed()) {
    return;
  }
  if (s_active) {
    if (isButtonPressed(ButtonId::UP) || isButtonPressed(ButtonId::DOWN) || isButtonPressed(ButtonId::SELECT)) {
      exitView();
      return;
    }
  }
  if (!s_active) {
    if (!buttonMultiClicked(ButtonId::UP, 1) || !s_haveSample || !isClockMode()) {
      return;
    }
    s_frame = 0;
    s_frameStartMs = millis();
    s_active = true;
    secondDotsBlinkOff();
    renderFrame();
    return;
  }
  if (millis() - s_frameStartMs >= s_frameDurationMs) {
    s_frameStartMs = millis();
    ++s_frame;
    if (s_frame >= 4) {
      exitView();
    } else {
      renderFrame();
    }
    return;
  }
}

void dailyExtremesSetFrameDuration(uint8_t seconds) {
  if (seconds < SETTINGS_DAILY_EXTREMES_MIN) {
    seconds = SETTINGS_DAILY_EXTREMES_MIN;
  } else if (seconds > SETTINGS_DAILY_EXTREMES_MAX) {
    seconds = SETTINGS_DAILY_EXTREMES_MAX;
  }
  s_frameDurationMs = static_cast<uint32_t>(seconds) * 1000U;
}

bool isDailyExtremesActive() {
  return s_active;
}
