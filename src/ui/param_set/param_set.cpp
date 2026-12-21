#include "./param_set.h"

#include <Arduino.h>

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
#include "ui/shift_set/shift_set.h"
#include "ui/time_set/time_set.h"
#include "utils/num_view/num_view.h"
#include "utils/settings/settings.h"

// ---------- внутреннее состояние ----------
static ParamSetState s_state = ParamSetState::IDLE;
static uint8_t s_param = 0;        // текущий номер Pr00..Pr99
static uint16_t s_value = 0;       // редактируемое значение (время — минуты суток)
static uint16_t s_savedValue = 0;  // значение на входе в VALUE: точка отката при выходе без сохранения
static uint32_t s_activityMs = 0;

static void noteActivity() {
  s_activityMs = millis();
}

// Pr00 — служебный флаг «сбросить настройки на заводские», а не параметр
// настройки: в EEPROM не хранится, поведение задаёт этот модуль
static bool isResetParam() {
  return s_param == PARAM_SET_RESET_PARAM;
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

// Число со знаком в 4 разряда табло: знак '-' — сегмент перед старшей
// значащей цифрой (глиф есть в шрифте max72xx), ведущие позиции гасятся.
// Для значений >= 0 результат совпадает со старым беззнаковым рендером.
// Возвращает false, если число со знаком не влезает в 4 разряда.
static bool signedToSym(char sym[4], int32_t value) {
  const bool neg = value < 0;
  // модуль считаем беззнаково: -(INT32_MIN) переполнил бы int32
  const uint32_t uv = neg ? (uint32_t)(-(value + 1)) + 1U : (uint32_t)value;
  uint32_t p10 = 1;
  uint8_t digits = 1;
  while (digits < 4 && uv >= p10 * 10) {
    p10 *= 10;
    digits++;
  }
  if (uv >= p10 * 10) {
    return false;  // больше 4 цифр
  }
  if (neg && digits == 4) {
    return false;  // минусу некуда встать
  }
  const uint8_t first = static_cast<uint8_t>(4 - digits - (neg ? 1 : 0));
  for (uint8_t i = 0; i < 4; i++) {
    if (i < first) {
      sym[i] = ' ';
    } else if (neg && i == first) {
      sym[i] = '-';
    } else {
      // приведение к char — строго ПОСЛЕ % 10, иначе байт переполняется
      sym[i] = static_cast<char>('0' + ((uv / p10) % 10));
      p10 /= 10;
    }
  }
  return true;
}

// Значение в десятых долях со знаком (−99…+99) в 4 разряда: целая часть —
// всегда один разряд с ведущим нулём, знак — перед ней, точка — DP после
// целого разряда (маска 0x04). Возвращает false, если модуль не влезает.
static bool decimalToSym(char sym[4], int32_t value) {
  const bool neg = value < 0;
  // модуль считаем беззнаково: -(INT32_MIN) переполнял бы int32
  const uint32_t uv = neg ? (uint32_t)(-(value + 1)) + 1U : (uint32_t)value;
  if (uv > 99) {
    return false;
  }
  sym[0] = ' ';
  sym[1] = neg ? '-' : ' ';
  // приведение к char — строго ПОСЛЕ / 10 и % 10, иначе байт переполняется
  sym[2] = static_cast<char>('0' + (uv / 10));
  sym[3] = static_cast<char>('0' + (uv % 10));
  return true;
}

static void renderValue() {
  uint8_t dp = 0;
  if (settingsIsTime(s_param)) {
    // минуты суток → ЧЧММ с ведущим нулём
    uint8_t h = static_cast<uint8_t>(s_value / 60);
    uint8_t m = static_cast<uint8_t>(s_value % 60);
    numViewShowPair(h, m);
    dp = 0x02;  // точка после второй цифры — разделитель часов и минут
  } else {
    const int32_t shown = static_cast<int32_t>(s_value) - settingsGetValueBias(s_param);
    char sym[4];
    if (settingsGetDecimals(s_param) == 1) {
      // число в десятых долях (Pr17: хранится 0..140 со смещением +70,
      // показывается −7.0…+7.0 с точкой после целого разряда)
      if (decimalToSym(sym, shown)) {
        displaySetPrimaryOverride(sym);
        dp = 0x04;  // точка после целого разряда
      } else {
        displaySetPrimaryOverride("----");  // не влезло в 4 разряда
      }
    } else if (signedToSym(sym, shown)) {
      // число со смещением отображения (Pr15: хранится 0..26, показывается
      // −12…+14 со знаком); без смещения — обычное число 0..9999
      displaySetPrimaryOverride(sym);
    } else {
      displaySetPrimaryOverride("----");  // не влезло в 4 разряда
    }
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
  displaySetSecondaryText("PArA");  // метка режима на доп. индикаторах
  enterNum();
}

static void exitEditor() {
  s_state = ParamSetState::IDLE;
  displayClearPrimaryOverride();
  displaySetBlink(DisplayBlink::NONE);
  displaySetSecondaryActive(SecondaryId::TEMP);  // снять метку — вернуть ротацию доп. показаний
  secondDotsBlinkOn();                           // вернуть мигание точек в режиме часов
}

static void openValue() {
  s_state = ParamSetState::VALUE;
  // Pr00 — флаг мгновенного действия: всегда открывается на 0, «1» нигде
  // не хранится и при повторном входе не показывается
  s_value = isResetParam() ? PARAM_SET_RESET_OFF : settingsGetValue(s_param);
  s_savedValue = s_value;  // сюда откатится правка при выходе без сохранения
  renderValue();
}

// Выход из VALUE без сохранения: ОЗУ-значение возвращается к тому, что было
// на входе в редактор (сохранённое в EEPROM или дефолт). Промежуточные
// значения потребителям не применялись (settingsApplyAll() — только при
// подтверждении), поэтому применять откат не нужно.
static void discardValue() {
  settingsSetValue(s_param, s_savedValue);
}

static void stepValue(int8_t dir) {
  uint16_t minV = 0;
  uint16_t maxV = 0;
  settingsGetRange(s_param, minV, maxV);
  if (minV == maxV) {
    return;
  }
  // шаг правки из дескриптора параметра: 1 — время и коды, 5 — Pr04–Pr07
  const uint16_t step = settingsGetStep(s_param);
  // циклический ход внутри диапазона: у времени — переход через полночь;
  // у края диапазона крайнее значение досчитывается шагом, затем перенос
  if (dir > 0) {
    if (s_value >= maxV) {
      s_value = minV;
    } else if (maxV - s_value > step) {
      s_value = static_cast<uint16_t>(s_value + step);
    } else {
      s_value = maxV;
    }
  } else {
    if (s_value <= minV) {
      s_value = maxV;
    } else if (s_value - minV > step) {
      s_value = static_cast<uint16_t>(s_value - step);
    } else {
      s_value = minV;
    }
  }
  settingsSetValue(s_param, s_value);  // ограничение уже соблюдено
  renderValue();
}

// Сброс настроек на заводские: параметры PrNN (сейчас Pr01–Pr26: динамик,
// анимации, калибровка датчика света, яркости точек, яркости табло день/ночь,
// период ротации и задержка автояркости, часовой пояс, периоды опроса
// датчиков, компенсация температуры, длительности показов, автопоказ даты
// и индексы погоды — все возвращаются к дефолтам из config.h),
// будильник и расписание смен. Бип —
// если прошла хотя бы одна запись (как в time_set).
static void factoryReset() {
  bool saved = settingsResetDefaults();
  saved = alarmResetDefaults() || saved;
  saved = shiftResetDefaults() || saved;
  settingsApplyAll();  // сброшенные значения — к потребителям (динамик вернётся к дефолту)
  if (saved) {
    buzzerNotify(NotificationId::SAVE_OK);
  }
}

// Подтверждение значения в VALUE: обычный параметр применяется к потребителям
// и пишется в EEPROM (~15 мс) с бипом при успехе; Pr00 — флаг действия: 1
// запускает сброс настроек, 0 ничего не делает.
static void commitValue() {
  if (isResetParam()) {
    if (s_value == PARAM_SET_RESET_ON) {
      factoryReset();
    }
    enterNum();
    return;
  }
  settingsApplyAll();  // значение — потребителям сразу (ОЗУ-значение актуально и при сбое записи)
  if (settingsSaveParam(s_param)) {
    buzzerNotify(NotificationId::SAVE_OK);  // бип при Pr01=0 не слышен — динамик только что выключен
  }
  enterNum();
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
    if (isTimeSetActive() || isAlarmSetActive() || isShiftSetActive() || isDateViewActive() || isAlarmViewActive() ||
        isDailyExtremesActive()) {
      return;
    }
    if (buttonMultiClicked(ButtonId::SELECT, 3)) {
      noteActivity();
      enterEditor();
    }
    return;
  }

  // таймаут бездействия: выход без сохранения из выбора номера или значения
  if (now - s_activityMs >= PARAM_SET_IDLE_MS) {
    if (s_state == ParamSetState::VALUE) {
      discardValue();  // неподтверждённая правка откатывается к прежнему значению
    }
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
    if (buttonHeld(ButtonId::SELECT)) {
      noteActivity();
      if (settingsIsDefined(s_param)) {
        openValue();
      }
      // неопределённый параметр: остаёмся на PrNN, значение не открываем
      return;
    }
    if (buttonMultiClicked(ButtonId::SELECT, 1)) {
      exitEditor();  // подтверждённый одиночный SELECT — выход без сохранения
      return;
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
    noteActivity();
    if (isResetParam()) {
      commitValue();  // Pr00: хранить нечего — короткий SELECT подтверждает действие
    } else {
      discardValue();  // короткий — назад к номеру без сохранения: правка откатывается
      enterNum();
    }
    return;
  }
  if (buttonHeld(ButtonId::SELECT)) {
    // длинный — записать значение в EEPROM (Pr00: выполнить действие) и
    // вернуться к номеру
    noteActivity();
    commitValue();
  }
}

bool isParamSetActive() {
  return s_state != ParamSetState::IDLE;
}

ParamSetState paramSetGetState() {
  return s_state;
}
