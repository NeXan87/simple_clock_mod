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
static uint32_t s_showMs = DATE_VIEW_SHOW_MS;  // Pr18: длительность показа, мс

// ДД.ММ. на главные разряды: override четырёх символов + точки после ДД и ММ
static void showDatePrimary() {
  uint8_t day = ds3231GetDay();
  uint8_t mon = ds3231GetMonth();
  numViewShow(((uint16_t)day * 100) + mon);  // ДДММ, ведущий ноль даты — норма
  displaySetPrimaryDp(DATE_VIEW_PRIMARY_DP_MASK);
}

static void enterDateView() {
  s_savedSecondary = displayGetSecondaryActive();
  displaySetSecondaryActive(SecondaryId::YEAR);  // ГГГГ на доп. индикаторах
  showDatePrimary();
  secondDotsBlinkOff();  // секундные точки гаснут на время показа
  s_startMs = millis();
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
    if (isTimeSetActive() || isParamSetActive() || isAlarmSetActive() || isShiftSetActive() || isAlarmViewActive()) {
      return;  // идёт настройка времени/параметров/будильника/расписания или
               // показ времени будильника — это не режим часов
    }
    if (buttonClicked(ButtonId::DOWN) && isDs3231Ok()) {
      enterDateView();
    }
    return;
  }

  // активны: повторные нажатия DOWN игнорируем — таймер не продлевается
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
  s_showMs = static_cast<uint32_t>(seconds) * 1000U;
}
