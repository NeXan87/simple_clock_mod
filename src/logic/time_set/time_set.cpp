#include "logic/time_set/time_set.h"

#include <stdint.h>

#include "config.h"

#include "drivers/buttons/buttons.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h" // путь к драйверу секундных точек
#include "ui/date_view/date_view.h"
#include <Arduino.h>

// Редактируемые поля в порядке переключения кликом SELECT.
enum class Field : uint8_t {
  HOUR,   ///< часы ЧЧ
  MINUTE, ///< минуты ММ
  DAY,    ///< день ДД (на дате)
  MONTH,  ///< месяц ММ (на дате)
  YEAR    ///< год ГГГГ
};

static bool s_active = false;
static Field s_field = Field::HOUR;
static uint8_t s_hour = 0;
static uint8_t s_minute = 0;
static uint8_t s_day = 1;
static uint8_t s_month = 1;
static uint16_t s_year = TIME_SET_YEAR_MIN;
static bool s_timeDirty =
    false; // трогались ли поля времени (запись времени при выходе)
static bool s_dateDirty =
    false; // трогались ли поля даты (запись даты при выходе)
static uint32_t s_lastEventMs = 0;

// Число дней в месяцах; февраль корректируется по году.
static const uint8_t kDaysInMonth[12] = {31, 28, 31, 30, 31, 30,
                                         31, 31, 30, 31, 30, 31};
static_assert(sizeof(kDaysInMonth) / sizeof(kDaysInMonth[0]) == 12,
              "kDaysInMonth must have 12 entries");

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

// Вывод четырёхзначного числа на главные разряды (замороженное значение).
static void overrideNumber(uint16_t v) {
  char buf[5];
  buf[0] = (char)('0' + (v / 1000) % 10);
  buf[1] = (char)('0' + (v / 100) % 10);
  buf[2] = (char)('0' + (v / 10) % 10);
  buf[3] = (char)('0' + v % 10);
  buf[4] = '\0';
  displaySetPrimaryOverride(buf);
}

// Что показано на главных разрядах — по текущему полю.
static void refreshShownValue() {
  switch (s_field) {
  case Field::HOUR:
  case Field::MINUTE:
    overrideNumber((uint16_t)s_hour * 100 + s_minute);
    break;
  case Field::DAY:
  case Field::MONTH:
    overrideNumber((uint16_t)s_day * 100 + s_month);
    break;
  case Field::YEAR:
    overrideNumber(s_year);
    break;
  }
}

// Мигание настраиваемого поля: часы и день — первые два разряда,
// минуты и месяц — последние два, год — все четыре.
static void applyBlink() {
  switch (s_field) {
  case Field::HOUR:
  case Field::DAY:
    displaySetBlink(DisplayBlink::HOURS);
    break;
  case Field::MINUTE:
  case Field::MONTH:
    displaySetBlink(DisplayBlink::MINUTES);
    break;
  case Field::YEAR:
    displaySetBlink(DisplayBlink::ALL);
    break;
  }
}

static void stepField(int8_t delta) {
  switch (s_field) {
  case Field::HOUR:
    s_hour = (uint8_t)((s_hour + 24 + delta) % 24);
    s_timeDirty = true; // время менялось — записать при выходе
    break;
  case Field::MINUTE:
    s_minute = (uint8_t)((s_minute + 60 + delta) % 60);
    s_timeDirty = true; // время менялось — записать при выходе
    break;
  case Field::DAY:
    // шаг только в пределах реального числа дней выбранного месяца/года,
    // иначе ds3231SetDate() молча отклонит запись (см. clampDay)
    s_day =
        (uint8_t)wrapValue(s_day, 1, daysInMonth(s_month, s_year), delta);
    s_dateDirty = true; // день менялся — дату нужно записать при выходе
    break;
  case Field::MONTH:
    s_month = (uint8_t)wrapValue(s_month, 1, 12, delta);
    s_dateDirty = true;
    clampDay();
    break;
  case Field::YEAR:
    s_year = (uint16_t)wrapValue((int16_t)s_year, TIME_SET_YEAR_MIN,
                                 TIME_SET_YEAR_MAX, delta);
    s_dateDirty = true;
    clampDay();
    break;
  }
  refreshShownValue();
}

// Точки под текущее поле: ЧЧ:ММ — средние точки горят постоянно, DP погашены;
// ДД.ММ — средние точки погашены, светится DP после ДД (второй разряд);
// ГГГГ — средние точки погашены, DP погашены.
static void applyDots() {
  if (s_field == Field::HOUR || s_field == Field::MINUTE) {
    secondDotsForceOn();
    displaySetPrimaryDp(0x00);
  } else if (s_field == Field::DAY || s_field == Field::MONTH) {
    secondDotsForceOff();
    displaySetPrimaryDp(0x02); // DP 2-го разряда — точка после ДД
  } else {                     // YEAR
    secondDotsForceOff();
    displaySetPrimaryDp(0x00);
  }
}

static void nextField() {
  switch (s_field) {
  case Field::HOUR:
    s_field = Field::MINUTE;
    break;
  case Field::MINUTE:
    s_field = Field::DAY;
    break;
  case Field::DAY:
    s_field = Field::MONTH;
    break;
  case Field::MONTH:
    s_field = Field::YEAR;
    break;
  case Field::YEAR:
    s_field = Field::HOUR;
    break;
  }
  applyDots();
  applyBlink();
  refreshShownValue();
}

// Выход из режима: с записью (save=true — по удержанию SELECT) или без
// (save=false — по таймауту бездействия). Записываются только реально
// изменённые поля; секунды обнуляются при записи времени согласно заданию.
static void exitTimeSet(bool save) {
  if (save) {
    // Писать нетронутое время нельзя: ds3231SetTime() обнуляет секунды, и
    // кэш GyverDS3231 до 30 с плавно «дотягивает» время назад — секунда
    // замирает, мигание секундных точек гаснет (StampKeeper::sync).
    if (s_timeDirty) {
      ds3231SetTime(s_hour, s_minute, 0); // дата сохраняется прежней
    }
    if (s_dateDirty) {
      ds3231SetDate(s_day, s_month, s_year); // время сохраняется текущим
    }
  }
  displaySetBlink(DisplayBlink::NONE);
  displayClearPrimaryOverride();
  secondDotsForceOff();
  secondDotsBlinkOn();
  s_active = false;
}

void timeSetStart() {
  if (s_active) {
    return; // защита от повторного входа (например, программного)
  }

  s_hour = ds3231GetHour();
  s_minute = ds3231GetMinute();
  s_day = ds3231GetDay();
  s_month = ds3231GetMonth();
  s_year = ds3231GetYear();
  s_timeDirty = false;
  s_dateDirty = false;
  s_field = Field::HOUR;
  s_active = true;
  s_lastEventMs = millis();

  overrideNumber((uint16_t)s_hour * 100 + s_minute); // замороженное ЧЧ:ММ
  applyBlink();
  secondDotsForceOn();
}

void updateTimeSet() {
  if (buttonHeld(ButtonId::SELECT)) {
    if (!s_active) {
      // не запускать настройку поверх показа даты: оба режима владеют табло
      if (!isDateViewActive()) {
        timeSetStart();
      }
    } else {
      exitTimeSet(true);
    }
    return; // held-событие этого цикла обработано, дальше не читаем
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
    exitTimeSet(true); // запись в RTC при выходе удержанием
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
    exitTimeSet(false); // без записи: время в RTC не менялось
  }
}

bool isTimeSetActive() { return s_active; }
