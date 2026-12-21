#include "ui/alarm_view/alarm_view.h"

#include <Arduino.h>
#include <stdint.h>

#include "config.h"

#include "drivers/buttons/buttons.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"
#include "logic/alarm/alarm.h"
#include "ui/alarm_set/alarm_set.h"
#include "ui/date_view/date_view.h"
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
static uint32_t s_showMs = ALARM_VIEW_SHOW_MS;  // Pr20: длительность показа, мс

// ЧЧММ времени будильника на главные разряды: override четырёх символов с
// ведущими нулями. Двоеточие между ЧЧ и ММ — секундные точки на своём пине,
// на время показа они горят постоянно (secondDotsForceOn в enterAlarmView).
// DP 4-го разряда в маске не задаём: индикатор включённости будильника
// ИЛИ-ится с маской в драйвере и горит в любом режиме, пока будильник
// включён.
static void showAlarmPrimary() {
  uint8_t hour = alarmGetHour();
  uint8_t minute = alarmGetMinute();
  numViewShowPair(hour, minute);  // ЧЧММ, ведущий ноль часов — норма
  displaySetPrimaryDp(ALARM_VIEW_PRIMARY_DP_MASK);
}

static void enterAlarmView() {
  s_savedSecondary = displayGetSecondaryActive();
  displaySetSecondaryText("ALAr");  // метка: показано время будильника
  showAlarmPrimary();
  secondDotsForceOn();  // двоеточие ЧЧ:ММ горит непрерывно на время показа
  s_startMs = millis();
  s_active = true;
}

static void exitAlarmView() {
  // прежнее стандартное состояние: ЧЧ:ММ из RTC на главных разрядах,
  // прежняя ротация TEMP → HUMID → PRESSURE на дополнительных,
  // мигающие секундные точки. Индикатор будильника (DP4) не трогаем:
  // им управляет модуль alarm, при включённом будильнике он продолжит
  // гореть и в режиме часов
  displayClearPrimaryOverride();
  displaySetSecondaryActive(s_savedSecondary);
  secondDotsBlinkOn();
  s_active = false;
}

void updateAlarmView() {
  // Пока звучит будильник или кнопка заглушила его в этом цикле — кнопки
  // не обрабатываем вообще (требование buttons.h)
  if (alarmIsRinging() || alarmInputSuppressed()) {
    return;
  }

  if (!s_active) {
    if (isTimeSetActive() || isParamSetActive() || isAlarmSetActive() || isShiftSetActive() || isDateViewActive() ||
        isDailyExtremesActive()) {
      return;  // идёт настройка времени/параметров/будильника/расписания или
               // показ даты — это не режим часов
    }
    if (buttonMultiClicked(ButtonId::UP, 2)) {
      enterAlarmView();
    }
    return;
  }

  // активны: повторные нажатия UP игнорируем — таймер не продлевается
  if (millis() - s_startMs >= s_showMs) {
    exitAlarmView();
  }
}

bool isAlarmViewActive() {
  return s_active;
}

void alarmViewSetShowDuration(uint8_t seconds) {
  // диапазон 1..99 гарантирован дескриптором параметра; 0 сводится к 1 с
  if (seconds == 0) {
    seconds = 1;
  }
  s_showMs = static_cast<uint32_t>(seconds) * 1000U;
}
