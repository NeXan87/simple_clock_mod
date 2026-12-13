#include "./alarm_set.h"

#include <Arduino.h>
#include <stdint.h>

#include "config.h"

#include "drivers/buttons/buttons.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"
#include "logic/alarm/alarm.h"
#include "ui/alarm_view/alarm_view.h"
#include "ui/date_view/date_view.h"
#include "ui/param_set/param_set.h"
#include "ui/time_set/time_set.h"
#include "utils/edit_view/edit_view.h"

static AlarmSetState s_state = AlarmSetState::IDLE;
static uint8_t s_hour = 0;
static uint8_t s_minute = 0;
static bool s_dirty = false;  // время менялось — сохранить при выходе
static uint32_t s_lastEventMs = 0;

// ЧЧММ времени будильника на главные разряды (override с ведущими нулями).
static void showAlarmTime() {
  char buf[5];
  buf[0] = static_cast<char>('0' + (s_hour / 10));
  buf[1] = static_cast<char>('0' + (s_hour % 10));
  buf[2] = static_cast<char>('0' + (s_minute / 10));
  buf[3] = static_cast<char>('0' + (s_minute % 10));
  buf[4] = '\0';
  displaySetPrimaryOverride(buf);
}

static void enterEditor() {
  alarmSetEditorActive(true);  // пока редактор открыт, сигнал не запускается
  // при пустой/невалидной EEPROM alarmGet* вернут дефолт 00:00
  s_hour = alarmGetHour();
  s_minute = alarmGetMinute();
  s_dirty = false;
  s_lastEventMs = millis();
  s_state = AlarmSetState::HOURS;
  showAlarmTime();
  editViewApply(EditField::HOURS);  // мигание часов, постоянные средние точки
  displaySetSecondaryText("ALAr");  // метка режима: ALARM без M — 4 разряда
}

// Выход: снять override, мигание и метку на 8888, вернуть секундным точкам
// мигание. Сохранение (если нужно) уже выполнено вызывающим.
static void exitEditor() {
  alarmSetEditorActive(false);  // сигнал снова может запускаться
  displayClearPrimaryOverride();
  displaySetBlink(DisplayBlink::NONE);
  displaySetSecondaryActive(SecondaryId::TEMP);  // снять метку — вернуть ротацию доп. показаний
  secondDotsForceOff();
  secondDotsBlinkOn();
  s_state = AlarmSetState::IDLE;
}

// Шаг поля с циклическим переносом (23↔0, 59↔0 — как в time_set). Правка
// сразу уходит в ОЗУ модуля alarm (как stepValue в param_set): toggle и
// сохранение при выходе работают с актуальным временем.
// Автоповтор (buttonStep) намеренно не подключён: повтор нарушил бы
// toggle на длинном UP/DOWN — короткий клик и удержание не пересекаются.
static void stepValue(int8_t delta) {
  if (s_state == AlarmSetState::HOURS) {
    s_hour = static_cast<uint8_t>((s_hour + 24 + delta) % 24);
  } else {
    s_minute = static_cast<uint8_t>((s_minute + 60 + delta) % 60);
  }
  s_dirty = true;
  alarmSetTime(s_hour, s_minute);
  showAlarmTime();
}

void updateAlarmSet() {
  // Пока звучит будильник или кнопка заглушила его в этом цикле — кнопки
  // не обрабатываем вообще (требование buttons.h)
  if (alarmIsRinging() || alarmInputSuppressed()) {
    return;
  }

  if (s_state == AlarmSetState::IDLE) {
    // Вход — двойной клик SELECT. Не входим поверх владельцев табло:
    // time_set, param_set, показ даты и показ времени будильника (как
    // time_set не входит поверх даты)
    if (isTimeSetActive() || isParamSetActive() || isDateViewActive() || isAlarmViewActive()) {
      return;
    }
    if (buttonMultiClicked(ButtonId::SELECT, 2)) {
      enterEditor();
    }
    return;
  }

  uint32_t now = millis();

  // Длинное UP/DOWN — переключение enabled; состояние редактора не меняется
  if (buttonHeld(ButtonId::UP) || buttonHeld(ButtonId::DOWN)) {
    alarmSetEnabled(!alarmIsEnabled());  // DP4 гаснет/загорается немедленно
    if (alarmStore()) {
      buzzerNotify(NotificationId::SAVE_OK);  // неудачная запись — без бипа
    }
    s_lastEventMs = now;
    return;
  }

  // Длинный SELECT — выход: сохранить время, если оно менялось
  if (buttonHeld(ButtonId::SELECT)) {
    if (s_dirty && alarmStore()) {
      buzzerNotify(NotificationId::SAVE_OK);
    }
    exitEditor();
    return;
  }

  bool anyEvent = false;
  if (buttonClicked(ButtonId::UP)) {
    stepValue(+1);
    anyEvent = true;
  }
  if (buttonClicked(ButtonId::DOWN)) {
    stepValue(-1);
    anyEvent = true;
  }
  if (buttonClicked(ButtonId::SELECT)) {
    // цикл поля: часы → минуты → часы
    s_state = (s_state == AlarmSetState::HOURS) ? AlarmSetState::MINUTES : AlarmSetState::HOURS;
    editViewApply((s_state == AlarmSetState::HOURS) ? EditField::HOURS : EditField::MINUTES);
    anyEvent = true;
  }

  if (anyEvent) {
    s_lastEventMs = now;
    return;
  }
  if (now - s_lastEventMs >= ALARM_IDLE_MS) {
    exitEditor();  // без сохранения
  }
}

bool isAlarmSetActive() {
  return s_state != AlarmSetState::IDLE;
}
