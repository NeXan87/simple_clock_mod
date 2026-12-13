#include "./param_set.h"

#include <Arduino.h>

#include "config.h"

#include "drivers/buttons/buttons.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"

#include "logic/alarm/alarm.h"
#include "ui/alarm_set/alarm_set.h"
#include "ui/alarm_view/alarm_view.h"
#include "ui/date_view/date_view.h"
#include "ui/shift_set/shift_set.h"
#include "ui/time_set/time_set.h"
#include "utils/num_view/num_view.h"
#include "utils/settings/settings.h"

// ---------- внутреннее состояние ----------
static ParamSetState s_state = ParamSetState::IDLE;
static uint8_t s_param = 0;   // текущий номер Pr00..Pr99
static uint16_t s_value = 0;  // редактируемое значение (время — минуты суток)
static uint32_t s_activityMs = 0;

static void noteActivity() {
  s_activityMs = millis();
}

static void renderNum() {
  char sym[4];
  sym[0] = 'P';
  sym[1] = 'r';
  sym[2] = static_cast<char>('0' + (s_param / 10));
  sym[3] = static_cast<char>('0' + (s_param % 10));
  displaySetPrimaryOverride(sym);
  displaySetPrimaryDp(0);
  displaySetBlink(DisplayBlink::NONE);
}

static void renderValue() {
  uint8_t dp = 0;
  if (settingsIsTime(s_param)) {
    // минуты суток → ЧЧММ с ведущим нулём
    uint8_t h = static_cast<uint8_t>(s_value / 60);
    uint8_t m = static_cast<uint8_t>(s_value % 60);
    numViewShow(((uint16_t)h * 100) + m);
    dp = 0x02;  // точка после второй цифры — разделитель часов и минут
  } else {
    // число до 9999: без ведущих нулей, выравнивание вправо
    char sym[4];
    uint16_t v = s_value;
    sym[3] = static_cast<char>('0' + (v % 10));
    v /= 10;
    sym[2] = (v > 0) ? static_cast<char>('0' + (v % 10)) : ' ';
    v /= 10;
    sym[1] = (v > 0) ? static_cast<char>('0' + (v % 10)) : ' ';
    v /= 10;
    sym[0] = (v > 0) ? static_cast<char>('0' + v) : ' ';
    displaySetPrimaryOverride(sym);
  }
  displaySetPrimaryDp(dp);
  displaySetBlink(DisplayBlink::NONE);
}

static void enterNum() {
  s_state = ParamSetState::NUM;
  renderNum();
}

// Вход в редактор из режима часов: табло занято PrNN и значениями, время не
// показывается — секундные точки гаснут на всю правку (как в показе даты)
static void enterEditor() {
  s_param = 0;
  secondDotsBlinkOff();
  enterNum();
}

static void exitEditor() {
  s_state = ParamSetState::IDLE;
  displayClearPrimaryOverride();
  displaySetBlink(DisplayBlink::NONE);
  secondDotsBlinkOn();  // вернуть мигание точек в режиме часов
}

static void openValue() {
  s_state = ParamSetState::VALUE;
  s_value = settingsGetValue(s_param);
  renderValue();
}

static void stepValue(int8_t dir) {
  uint16_t minV = 0;
  uint16_t maxV = 0;
  settingsGetRange(s_param, minV, maxV);
  if (minV == maxV) {
    return;
  }
  // циклический ход внутри диапазона: у времени — переход через полночь
  if (dir > 0) {
    s_value = (s_value >= maxV) ? minV : static_cast<uint16_t>(s_value + 1);
  } else {
    s_value = (s_value <= minV) ? maxV : static_cast<uint16_t>(s_value - 1);
  }
  settingsSetValue(s_param, s_value);  // ограничение уже соблюдено
  renderValue();
}

void updateParamSet() {
  // Будильник: пока звучит сигнал или кнопка заглушила его в этом цикле —
  // кнопки не обрабатываем вообще (требование buttons.h)
  if (alarmIsRinging() || alarmInputSuppressed()) {
    return;
  }

  uint32_t now = millis();

  if (s_state == ParamSetState::IDLE) {
    // Вход: тройной клик SELECT. При активном time_set/alarm_set/shift_set
    // и показах даты/времени будильника не входим — они владеют главными
    // разрядами и SELECT.
    if (isTimeSetActive() || isAlarmSetActive() || isShiftSetActive() || isDateViewActive() || isAlarmViewActive()) {
      return;
    }
    if (buttonMultiClicked(ButtonId::SELECT, 3)) {
      noteActivity();
      enterEditor();
    }
    return;
  }

  // таймаут бездействия: выход без сохранения (как короткий SELECT в VALUE)
  if (now - s_activityMs >= PARAM_SET_IDLE_MS) {
    exitEditor();
    return;
  }

  if (s_state == ParamSetState::NUM) {
    if (buttonClicked(ButtonId::UP)) {
      s_param = (s_param < SETTINGS_PARAMS_TOTAL - 1) ? static_cast<uint8_t>(s_param + 1) : 0;
      noteActivity();
      renderNum();
    }
    if (buttonClicked(ButtonId::DOWN)) {
      s_param = (s_param > 0) ? static_cast<uint8_t>(s_param - 1) : static_cast<uint8_t>(SETTINGS_PARAMS_TOTAL - 1);
      noteActivity();
      renderNum();
    }
    if (buttonClicked(ButtonId::SELECT)) {
      noteActivity();
      if (settingsIsDefined(s_param)) {
        openValue();
      }
      // неопределённый параметр: остаёмся на PrNN, значение не открываем
    }
    return;
  }

  // ---- VALUE ----
  if (buttonClicked(ButtonId::UP)) {
    noteActivity();
    stepValue(1);
  }
  if (buttonClicked(ButtonId::DOWN)) {
    noteActivity();
    stepValue(-1);
  }
  if (buttonClicked(ButtonId::SELECT)) {
    // короткий — назад к номеру без сохранения
    noteActivity();
    enterNum();
    return;
  }
  if (buttonHeld(ButtonId::SELECT)) {
    // длинный — сохранить, подтвердить бипом при успехе, вернуться к номеру
    noteActivity();
    if (settingsSaveParam(s_param)) {
      buzzerNotify(NotificationId::SAVE_OK);
    }
    enterNum();
  }
}

bool isParamSetActive() {
  return s_state != ParamSetState::IDLE;
}

ParamSetState paramSetGetState() {
  return s_state;
}
