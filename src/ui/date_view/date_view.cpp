#include "ui/date_view/date_view.h"

#include <Arduino.h>
#include <stdint.h>

#include "config.h"

#include "drivers/buttons/buttons.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"
#include "logic/alarm/alarm.h"
#include "ui/alarm_set/alarm_set.h"
#include "ui/alarm_view/alarm_view.h"
#include "ui/daily_extremes/daily_extremes.h"
#include "ui/param_set/param_set.h"
#include "ui/shift_set/shift_set.h"
#include "ui/time_set/time_set.h"
#include "utils/num_view/num_view.h"

// Что было активно на доп. индикаторах до входа — то и вернуть на выходе.
// В режиме часов это всегда член ROTATE_ORDER (TEMP/HUMID/PRESSURE),
// поэтому displaySetSecondaryActive() восстановит именно ротацию.
static SecondaryId s_savedSecondary = SecondaryId::TEMP;
static bool s_active = false;
static uint32_t s_startMs = 0;
static uint32_t s_manualShowMs = DATE_VIEW_SHOW_MS;
static uint32_t s_showMs = DATE_VIEW_SHOW_MS;
static uint32_t s_autoShowMs = DATE_VIEW_AUTO_SHOW_MS;
static uint16_t s_lastAutoMinuteKey = 0xFFFF;
static bool s_autoEnabled = false;

static bool hasOtherButtonEvent() {
  return buttonClicked(ButtonId::UP) || buttonHeld(ButtonId::UP) || buttonStep(ButtonId::UP) ||
         buttonClicked(ButtonId::SELECT) || buttonHeld(ButtonId::SELECT) || buttonStep(ButtonId::SELECT) ||
         buttonMultiClicked(ButtonId::SELECT, 1) || buttonMultiClicked(ButtonId::SELECT, 2) ||
         buttonMultiClicked(ButtonId::SELECT, 3);
}

// ДД.ММ. на главные разряды: override четырёх символов + точки после ДД и ММ
static void showDatePrimary() {
  uint8_t day = ds3231GetDay();
  uint8_t mon = ds3231GetMonth();
  numViewShowPair(day, mon);  // ДДММ, ведущий ноль даты — норма
  displaySetPrimaryDp(DATE_VIEW_PRIMARY_DP_MASK);
}

static void enterDateView(uint32_t showMs) {
  s_savedSecondary = displayGetSecondaryActive();
  displaySetSecondaryActive(SecondaryId::YEAR);  // ГГГГ на доп. индикаторах
  showDatePrimary();
  secondDotsBlinkOff();  // секундные точки гаснут на время показа
  s_startMs = millis();
  s_showMs = showMs;
  s_active = true;
}

static void exitDateView() {
  // прежнее стандартное состояние: ЧЧ:ММ из RTC на главных разрядах,
  // прежняя ротация TEMP → HUMID → PRESSURE на дополнительных,
  // мигающие секундные точки
  displayClearPrimaryOverride();
  displaySetSecondaryActive(s_savedSecondary);
  secondDotsBlinkOn();
  s_active = false;
}

void updateDateView() {
  // Пока звучит будильник или кнопка заглушила его в этом цикле — кнопки
  // не обрабатываем вообще (требование buttons.h)
  if (alarmIsRinging() || alarmInputSuppressed()) {
    return;
  }

  if (!s_active) {
    if (isTimeSetActive() || isParamSetActive() || isAlarmSetActive() || isShiftSetActive() || isAlarmViewActive() ||
        isDailyExtremesActive()) {
      return;  // идёт настройка времени/параметров/будильника/расписания или
               // показ времени будильника — это не режим часов
    }
    if (!isDs3231Ok()) {
      return;
    }
    if (buttonClicked(ButtonId::DOWN)) {
      enterDateView(s_manualShowMs);
      return;
    }

    const uint16_t minuteKey =
        (static_cast<uint16_t>(ds3231GetHour()) * DATE_VIEW_MINUTES_PER_HOUR) + ds3231GetMinute();
    if (s_autoEnabled && !hasOtherButtonEvent() && ds3231GetSecond() == DATE_VIEW_AUTO_SHOW_SECOND &&
        minuteKey != s_lastAutoMinuteKey) {
      s_lastAutoMinuteKey = minuteKey;
      enterDateView(s_autoShowMs);
    }
    return;
  }

  if (hasOtherButtonEvent()) {
    exitDateView();
    return;
  }

  // Нажатия DOWN во время показа игнорируются — таймер не продлевается.
  if (millis() - s_startMs >= s_showMs) {
    exitDateView();
  }
}

bool isDateViewActive() {
  return s_active;
}

void dateViewSetShowDuration(uint8_t seconds) {
  // диапазон 1..99 гарантирован дескриптором параметра; 0 сводится к 1 с
  if (seconds == 0) {
    seconds = 1;
  }
  s_manualShowMs = static_cast<uint32_t>(seconds) * 1000U;
}

void dateViewSetAutoEnabled(bool enabled) {
  s_autoEnabled = enabled;
}

void dateViewSetAutoShowDuration(uint8_t seconds) {
  if (seconds < SETTINGS_DATEAUTODUR_MIN) {
    seconds = SETTINGS_DATEAUTODUR_MIN;
  } else if (seconds > SETTINGS_DATEAUTODUR_MAX) {
    seconds = SETTINGS_DATEAUTODUR_MAX;
  }
  s_autoShowMs = static_cast<uint32_t>(seconds) * 1000U;
}
