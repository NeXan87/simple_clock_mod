#include "./shift_set.h"

#include <Arduino.h>
#include <stdint.h>

#include "config.h"

#include "drivers/buttons/buttons.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"
#include "logic/alarm/alarm.h"
#include "logic/shift/shift.h"
#include "ui/alarm_set/alarm_set.h"
#include "ui/alarm_view/alarm_view.h"
#include "ui/daily_extremes/daily_extremes.h"
#include "ui/date_view/date_view.h"
#include "ui/param_set/param_set.h"
#include "ui/time_set/time_set.h"
#include "utils/cycle_value/cycle_value.h"
#include "utils/edit_view/edit_view.h"
#include "utils/num_view/num_view.h"

// Метки времён на доп. индикаторах (SecondaryId::TEXT); индекс == ShiftSlot.
// Сточные 'u' и 'n' — глифы шрифта max72xx; 'H' и 'W' добавлены в шрифт
// (W — сегменты f, b, d).
static constexpr const char* const SHIFT_SET_LABELS[] = {
    "WSt1", "WSt2", "HSt1", "HSt2", "WLu1", "WLu2", "HLu1", "HLu2",
    "WEn1", "WEn2", "FEn1", "FEn2", "AEn1", "AEn2", "HEn1", "HEn2",
};
static_assert(sizeof(SHIFT_SET_LABELS) / sizeof(SHIFT_SET_LABELS[0]) == static_cast<uint8_t>(ShiftSlot::COUNT),
              "SHIFT_SET_LABELS must cover all ShiftSlot values");

static ShiftSetState s_state = ShiftSetState::IDLE;
static ShiftSlot s_slot = ShiftSlot::WORK_START_1;  // просматриваемое/правимое время
static uint8_t s_hour = 0;                          // редактируемые часы (ОЗУ-копия)
static uint8_t s_minute = 0;                        // редактируемые минуты (ОЗУ-копия)
static bool s_dirty = false;                        // время менялось — сохранить длинным SELECT
static uint32_t s_lastEventMs = 0;

// Следующее время циклически: WSt1 → … → HEn2 → WSt1.
static ShiftSlot slotNext(ShiftSlot slot) {
  uint8_t next = static_cast<uint8_t>(slot) + 1U;
  if (next >= static_cast<uint8_t>(ShiftSlot::COUNT)) {
    next = 0;
  }
  return static_cast<ShiftSlot>(next);
}

// Предыдущее время циклически: WSt1 ← … ← HEn2 ← WSt1.
static ShiftSlot slotPrevious(ShiftSlot slot) {
  uint8_t previous = static_cast<uint8_t>(slot);
  if (previous == 0) {
    previous = static_cast<uint8_t>(ShiftSlot::COUNT);
  }
  return static_cast<ShiftSlot>(previous - 1U);
}

// DP 4-го разряда — индикатор включённости текущего времени.
static void applyDpIndicator() {
  displaySetPrimaryDp(shiftIsEnabled(s_slot) ? SHIFT_SET_DP_ENABLED_MASK : EDIT_VIEW_NONE_DP_MASK);
}

// Кадр просмотра: ЧЧММ, метка времени, постоянное двоеточие, без мигания.
static void renderView() {
  numViewShowPair(shiftGetHour(s_slot), shiftGetMinute(s_slot));
  displaySetSecondaryText(SHIFT_SET_LABELS[static_cast<uint8_t>(s_slot)]);
  displaySetBlink(DisplayBlink::NONE);
  secondDotsForceOn();
  applyDpIndicator();
}

// Кадр правки: мигает редактируемое поле, метка та же. editViewApply гасит
// DP главных разрядов — после него возвращаем индикатор DP4.
static void renderEdit() {
  numViewShowPair(s_hour, s_minute);
  editViewApply((s_state == ShiftSetState::EDIT_HOURS) ? EditField::HOURS : EditField::MINUTES);
  applyDpIndicator();
}

// Вход в просмотр: подавить уведомления расписания, забрать DP4 у индикатора
// будильника — в этом режиме DP4 показывает включённость текущего времени.
static void enterView() {
  shiftSetEditorActive(true);
  displaySetAlarmIndicator(false);
  s_slot = ShiftSlot::WORK_START_1;
  s_state = ShiftSetState::VIEW;
  renderView();
}

// Полный выход в режим часов: вернуть DP будильника, ротацию доп. показаний
// и мигание секундных точек. Сохранение (если нужно) уже выполнено.
static void exitMode() {
  shiftSetEditorActive(false);
  displayClearPrimaryOverride();
  displaySetBlink(DisplayBlink::NONE);
  displaySetSecondaryActive(SecondaryId::TEMP);
  secondDotsForceOff();
  secondDotsBlinkOn();
  displaySetAlarmIndicator(alarmIsEnabled());
  s_state = ShiftSetState::IDLE;
}

// Вход в правку выбранного времени с часов.
static void enterEdit() {
  s_hour = shiftGetHour(s_slot);
  s_minute = shiftGetMinute(s_slot);
  s_dirty = false;
  s_state = ShiftSetState::EDIT_HOURS;
  renderEdit();
}

// Сохранение времени в EEPROM и возврат в просмотр того же времени.
static void saveEdit() {
  if (s_dirty && shiftStore()) {
    buzzerNotify(NotificationId::SAVE_OK);  // неудачная запись — без бипа
  }
  s_state = ShiftSetState::VIEW;
  renderView();
}

// Длинные UP/DOWN — переключение включённости текущего времени: запись в
// EEPROM сразу, бип подтверждения, DP4 немедленно. Действует и в просмотре,
// и в правке (как в alarm_set).
static void toggleEnabled() {
  shiftSetEnabled(s_slot, !shiftIsEnabled(s_slot));
  applyDpIndicator();
  if (shiftStore()) {
    buzzerNotify(NotificationId::SAVE_OK);  // неудачная запись — без бипа
  }
}

// Шаг поля с циклическим переносом (23↔0, 59↔0 — как в alarm_set). Правка
// сразу уходит в ОЗУ модуля shift: toggle и сохранение при выходе работают
// с актуальным временем. Автоповтор (buttonStep) намеренно не подключён:
// повтор нарушил бы toggle на длинном UP/DOWN.
static void stepValue(int8_t delta) {
  if (s_state == ShiftSetState::EDIT_HOURS) {
    s_hour = static_cast<uint8_t>(cycleValue(s_hour, 0, 23, delta));
  } else {
    s_minute = static_cast<uint8_t>(cycleValue(s_minute, 0, 59, delta));
  }
  s_dirty = true;
  shiftSetTime(s_slot, s_hour, s_minute);
  numViewShowPair(s_hour, s_minute);
}

void updateShiftSet() {
  // Пока звучит будильник или кнопка заглушила его в этом цикле — кнопки
  // не обрабатываем вообще (требование buttons.h)
  if (alarmIsRinging() || alarmInputSuppressed()) {
    return;
  }

  if (s_state == ShiftSetState::IDLE) {
    // Вход — одиночный клик SELECT: событие выдаётся по паузе
    // BUTTONS_CLICK_MS после отпускания, поэтому не пересекается с двойным
    // кликом (alarm_set) и тройным (param_set). Не входим поверх владельцев
    // табло: time_set, param_set, alarm_set, показ даты и показ будильника.
    if (isTimeSetActive() || isParamSetActive() || isAlarmSetActive() || isDateViewActive() || isAlarmViewActive() ||
        isDailyExtremesActive()) {
      return;
    }
    if (buttonMultiClicked(ButtonId::SELECT, 1) && shiftIsNotificationsEnabled()) {
      // при выключенных уведомлениях (Pr24) одиночный клик SELECT игнорируется:
      // настройка графика бессмысленна, пока функция полностью отключена
      s_lastEventMs = millis();
      enterView();
    }
    return;
  }

  uint32_t now = millis();

  // Длинный UP/DOWN — переключение enabled; состояние редактора не меняется
  if (buttonHeld(ButtonId::UP) || buttonHeld(ButtonId::DOWN)) {
    toggleEnabled();
    s_lastEventMs = now;
    return;
  }

  if (s_state == ShiftSetState::VIEW) {
    if (buttonHeld(ButtonId::SELECT)) {
      enterEdit();  // длинный SELECT — вход в правку текущего времени
      s_lastEventMs = now;
      return;
    }
    if (buttonClicked(ButtonId::UP)) {
      s_slot = slotNext(s_slot);  // следующее время по кругу
      renderView();
      s_lastEventMs = now;
      return;
    }
    if (buttonClicked(ButtonId::DOWN)) {
      s_slot = slotPrevious(s_slot);  // предыдущее время по кругу
      renderView();
      s_lastEventMs = now;
      return;
    }
    if (buttonMultiClicked(ButtonId::SELECT, 1)) {
      exitMode();  // одиночный SELECT — выход после определения числа кликов
      return;
    }
    if (buttonMultiClicked(ButtonId::SELECT, 2)) {
      exitMode();  // двойной SELECT передаём редактору будильника
      return;
    }
  } else {
    // EDIT_HOURS / EDIT_MINUTES
    if (buttonHeld(ButtonId::SELECT)) {
      saveEdit();  // длинный SELECT — сохранить и вернуться в просмотр
      s_lastEventMs = now;
      return;
    }
    if (buttonClicked(ButtonId::SELECT)) {
      // цикл поля: часы → минуты → часы
      s_state = (s_state == ShiftSetState::EDIT_HOURS) ? ShiftSetState::EDIT_MINUTES : ShiftSetState::EDIT_HOURS;
      renderEdit();
      s_lastEventMs = now;
      return;
    }
    if (buttonClicked(ButtonId::UP)) {
      stepValue(+1);
      s_lastEventMs = now;
      return;
    }
    if (buttonClicked(ButtonId::DOWN)) {
      stepValue(-1);
      s_lastEventMs = now;
      return;
    }
  }

  if (now - s_lastEventMs >= SHIFT_SET_IDLE_MS) {
    exitMode();  // без записи в EEPROM: правки ОЗУ остаются (как в alarm_set)
  }
}

bool isShiftSetActive() {
  return s_state != ShiftSetState::IDLE;
}
