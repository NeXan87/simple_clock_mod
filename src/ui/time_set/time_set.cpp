#include "./time_set.h"

#include <stdint.h>

#include "config.h"

#include <Arduino.h>
#include "drivers/buttons/buttons.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"  // путь к драйверу секундных точек
#include "logic/alarm/alarm.h"
#include "ui/alarm_set/alarm_set.h"
#include "ui/alarm_view/alarm_view.h"
#include "ui/date_view/date_view.h"
#include "ui/param_set/param_set.h"
#include "ui/shift_set/shift_set.h"
#include "utils/edit_view/edit_view.h"
#include "utils/num_view/num_view.h"

static bool s_active = false;
// Редактируемое поле — EditField из utils/edit_view. Порядок переключения
// кликом SELECT: часы → минуты → день → месяц → год.
static EditField s_field = EditField::HOURS;
static uint8_t s_hour = 0;
static uint8_t s_minute = 0;
static uint8_t s_day = 1;
static uint8_t s_month = 1;
static uint16_t s_year = TIME_SET_YEAR_MIN;
static bool s_timeDirty = false;  // трогались ли поля времени (запись времени при выходе)
static bool s_dateDirty = false;  // трогались ли поля даты (запись даты при выходе)
static uint32_t s_lastEventMs = 0;

// Число дней в месяцах; февраль корректируется по году.
static const uint8_t kDaysInMonth[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
static_assert(sizeof(kDaysInMonth) / sizeof(kDaysInMonth[0]) == 12, "kDaysInMonth must have 12 entries");

// Циклический шаг: hi -> lo, lo -> hi.
static int16_t wrapValue(int16_t v, int16_t lo, int16_t hi, int8_t delta) {
  v += delta;
  if (v > hi) {
    return lo;
  }
  if (v < lo) {
    return hi;
  }
  return v;
}

static bool isLeapYear(uint16_t y) {
  return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static uint8_t daysInMonth(uint8_t month, uint16_t year) {
  if (month == 2 && isLeapYear(year)) {
    return 29;
  }
  return kDaysInMonth[month - 1];
}

// День не может превышать число дней выбранного месяца/года: иначе
// ds3231SetDate() молча отклонит запись (см. его документацию).
static void clampDay() {
  uint8_t maxDay = daysInMonth(s_month, s_year);
  if (s_day > maxDay) {
    s_day = maxDay;
  }
}

// Что показано на главных разрядах — по текущему полю.
static void refreshShownValue() {
  switch (s_field) {
  case EditField::HOURS:
  case EditField::MINUTES:
    numViewShow(((uint16_t)s_hour * 100) + s_minute);
    break;
  case EditField::DAY:
  case EditField::MONTH:
    numViewShow(((uint16_t)s_day * 100) + s_month);
    break;
  case EditField::YEAR:
    numViewShow(s_year);
    break;
  }
}

// Метка режима на доп. индикаторах 8888: tIME при правке времени, dAtE — даты.
static void refreshSecondaryLabel() {
  switch (s_field) {
  case EditField::HOURS:
  case EditField::MINUTES:
    displaySetSecondaryText("tIME");
    break;
  case EditField::DAY:
  case EditField::MONTH:
  case EditField::YEAR:
    displaySetSecondaryText("dAtE");
    break;
  }
}

static void stepField(int8_t delta) {
  switch (s_field) {
  case EditField::HOURS:
    s_hour = (uint8_t)((s_hour + 24 + delta) % 24);
    s_timeDirty = true;  // время менялось — записать при выходе
    break;
  case EditField::MINUTES:
    s_minute = (uint8_t)((s_minute + 60 + delta) % 60);
    s_timeDirty = true;  // время менялось — записать при выходе
    break;
  case EditField::DAY:
    // шаг только в пределах реального числа дней выбранного месяца/года,
    // иначе ds3231SetDate() молча отклонит запись (см. clampDay)
    s_day = (uint8_t)wrapValue(s_day, 1, daysInMonth(s_month, s_year), delta);
    s_dateDirty = true;  // день менялся — дату нужно записать при выходе
    break;
  case EditField::MONTH:
    s_month = (uint8_t)wrapValue(s_month, 1, 12, delta);
    s_dateDirty = true;
    clampDay();
    break;
  case EditField::YEAR:
    s_year = (uint16_t)wrapValue((int16_t)s_year, TIME_SET_YEAR_MIN, TIME_SET_YEAR_MAX, delta);
    s_dateDirty = true;
    clampDay();
    break;
  }
  refreshShownValue();
}

static void nextField() {
  switch (s_field) {
  case EditField::HOURS:
    s_field = EditField::MINUTES;
    break;
  case EditField::MINUTES:
    s_field = EditField::DAY;
    break;
  case EditField::DAY:
    s_field = EditField::MONTH;
    break;
  case EditField::MONTH:
    s_field = EditField::YEAR;
    break;
  case EditField::YEAR:
    s_field = EditField::HOURS;
    break;
  }
  editViewApply(s_field);  // мигание и точки нового поля
  refreshShownValue();
  refreshSecondaryLabel();  // tIME / dAtE по группе нового поля
}

// Выход из режима: с записью (save=true — по удержанию SELECT) или без
// (save=false — по таймауту бездействия). Записываются только реально
// изменённые поля; секунды обнуляются при записи времени согласно заданию.
// Успешная запись времени или даты подтверждается бипом (NotificationId::SAVE_OK).
static void exitTimeSet(bool save) {
  if (save) {
    bool savedAny = false;  // прошла запись времени или даты — бип подтверждения
    // Писать нетронутое время нельзя: ds3231SetTime() обнуляет секунды, и
    // кэш GyverDS3231 до 30 с плавно «дотягивает» время назад — секунда
    // замирает, мигание секундных точек гаснет (StampKeeper::sync).
    if (s_timeDirty && ds3231SetTime(s_hour, s_minute, 0)) {  // дата сохраняется прежней
      savedAny = true;
    }
    if (s_dateDirty && ds3231SetDate(s_day, s_month, s_year)) {  // время сохраняется текущим
      savedAny = true;
    }
    // Подтверждение сохранения (как в alarm_set): бип играет, если прошла
    // запись времени ИЛИ даты; без бипа, когда записей не было или обе не прошли
    if (savedAny) {
      buzzerNotify(NotificationId::SAVE_OK);
    }
  }
  displaySetBlink(DisplayBlink::NONE);
  displayClearPrimaryOverride();
  displaySetSecondaryActive(SecondaryId::TEMP);  // снять метку — вернуть ротацию доп. показаний
  secondDotsForceOff();
  secondDotsBlinkOn();
  s_active = false;
}

void timeSetStart() {
  if (s_active) {
    return;  // защита от повторного входа (например, программного)
  }

  s_hour = ds3231GetHour();
  s_minute = ds3231GetMinute();
  s_day = ds3231GetDay();
  s_month = ds3231GetMonth();
  s_year = ds3231GetYear();
  s_timeDirty = false;
  s_dateDirty = false;
  s_field = EditField::HOURS;
  s_active = true;
  s_lastEventMs = millis();

  numViewShow(((uint16_t)s_hour * 100) + s_minute);  // замороженное ЧЧ:ММ
  editViewApply(s_field);                               // мигание часов и постоянные средние точки
  refreshSecondaryLabel();                              // метка tIME на доп. индикаторах
}

void updateTimeSet() {
  // Будильник: пока звучит сигнал или кнопка заглушила его в этом цикле —
  // кнопки не обрабатываем вообще (требование buttons.h)
  if (alarmIsRinging() || alarmInputSuppressed()) {
    return;
  }

  if (buttonHeld(ButtonId::SELECT)) {
    if (!s_active) {
      // не запускать настройку поверх показа даты, показа времени будильника
      // и редакторов параметров, будильника и расписания смен: эти режимы
      // владеют главными разрядами и SELECT
      if (!isDateViewActive() && !isAlarmViewActive() && !isAlarmSetActive() && !isShiftSetActive() &&
          !isParamSetActive()) {
        timeSetStart();
      }
    } else {
      exitTimeSet(true);
    }
    return;  // held-событие этого цикла обработано, дальше не читаем
  }

  if (!s_active) {
    return;
  }
  uint32_t now = millis();

  bool anyEvent = false;
  if (buttonClicked(ButtonId::UP) || buttonStep(ButtonId::UP)) {
    stepField(+1);
    anyEvent = true;
  }
  if (buttonClicked(ButtonId::DOWN) || buttonStep(ButtonId::DOWN)) {
    stepField(-1);
    anyEvent = true;
  }
  if (buttonHeld(ButtonId::SELECT)) {
    exitTimeSet(true);  // запись в RTC при выходе удержанием
    return;
  }
  if (buttonClicked(ButtonId::SELECT)) {
    nextField();
    anyEvent = true;
  }

  if (anyEvent) {
    s_lastEventMs = now;
    return;
  }
  if (now - s_lastEventMs >= TIME_SET_IDLE_MS) {
    exitTimeSet(false);  // без записи: время в RTC не менялось
  }
}

bool isTimeSetActive() {
  return s_active;
}
