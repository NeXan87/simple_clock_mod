#include "./settings.h"

#include <Arduino.h>

#include "drivers/at24/at24.h"
#include "drivers/bmp280/bmp280.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/dht22/dht22.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/light_sensor/light_sensor.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"
#include "logic/auto_bright/auto_bright.h"
#include "logic/shift/shift.h"
#include "logic/weather_forecast/weather_forecast.h"
#include "ui/alarm_view/alarm_view.h"
#include "ui/date_view/date_view.h"
#include "ui/daily_extremes/daily_extremes.h"
#include "utils/eeprom_slot/eeprom_slot.h"

#include "config.h"

// Слот: магия + версия раскладки + значение + CRC. Пустая EEPROM (0xFF)
// отсекается магией, недописанная при сбое питания — CRC, случайное
// «валидное» значение старой версии — проверкой диапазона.
static constexpr uint16_t SETTINGS_MAGIC = 0x50A7;
// Версия 2: вставка Pr17 (компенсация DHT22) сдвинула номера и адреса слотов —
// записи версии 1 отбраковываются, до перезаписи/сброса применяются дефолты.
static constexpr uint8_t SETTINGS_LAYOUT_VERSION = 2;

struct Slot {
  uint16_t magic;
  uint8_t version;
  uint8_t reserved;
  uint16_t value;
  uint16_t crc;
};
static_assert(sizeof(Slot) == SETTINGS_SLOT_SIZE, "Slot layout must match SETTINGS_SLOT_SIZE");

// Упаковка убирает выравнивание uint16_t на хосте и сохраняет размер AVR.
#pragma pack(push, 1)
struct ParamDesc {
  uint16_t def;  // дефолт из config.h (копия define)
  uint16_t min;
  uint16_t max;
  bool isTime;
  uint8_t step;      // шаг правки кнопками UP/DOWN в редакторе
  int8_t bias;       // смещение отображения: на табло показывается value − bias
  uint8_t decimals;  // знаки после точки в редакторе: 0 — целое, 1 — десятые
};
#pragma pack(pop)
static_assert(sizeof(ParamDesc) == 10, "ParamDesc should stay compact");

// Таблица параметров: порядок = номер на табло (Pr00..Pr99), записи
// заполнять ПОДРЯД с нулевого индекса. Формат записи:
// {ИМЯ_DEFINE_ИЗ_CONFIG, MIN, MAX, false, STEP, BIAS, DECIMALS} — число с
// шагом правки STEP; на табло показывается value − BIAS (0 — как есть;
// Pr15 хранит 0..26, показывает −12…+14); DECIMALS — знаки после точки в
// редакторе (0 — целое, 1 — десятые: Pr17 показывает −7.0…+7.0).
// {.., true, 1, 0, 0} — время суток. Pr00 —
// служебный флаг сброса настроек param_set: дескриптор держит место, чтобы
// индексы совпадали с номерами табло, значение в EEPROM не пишется. Остальные
// параметры добавлять только в конец таблицы: адрес слота — param * SETTINGS_SLOT_SIZE.
// Исключение (согласовано с пользователем): Pr17 вставлен в середину — раскладка
// слотов помечена новой SETTINGS_LAYOUT_VERSION, записи прежней версии отбраковываются.
static constexpr ParamDesc PARAMS[] = {
    {PARAM_SET_RESET_OFF, PARAM_SET_RESET_OFF, PARAM_SET_RESET_ON, false, 1, 0, 0},  // Pr00: флаг сброса (не хранится)
    {SETTINGS_SOUND_DEF, SETTINGS_SOUND_MIN, SETTINGS_SOUND_MAX, false, 1, 0, 0},    // Pr01: динамик вкл/выкл
    {SETTINGS_PRIM_ANIM_DEF, SETTINGS_ANIM_MIN, SETTINGS_ANIM_MAX, false, 1, 0, 0},  // Pr02: анимация главных разрядов
    {SETTINGS_SEC_ANIM_DEF, SETTINGS_ANIM_MIN, SETTINGS_ANIM_MAX, false, 1, 0, 0},   // Pr03: анимация доп. 8888
    {SETTINGS_LIGHT_BRMAX_DEF, SETTINGS_LIGHT_BRMIN, SETTINGS_LIGHT_BRMAX, false, SETTINGS_LIGHT_STEP, 0,
     0},  // Pr04: яркость при ярком свете
    {SETTINGS_LIGHT_BRMIN_DEF, SETTINGS_LIGHT_BRMIN, SETTINGS_LIGHT_BRMAX, false, SETTINGS_LIGHT_STEP, 0,
     0},  // Pr05: яркость в полной темноте
    {SETTINGS_LIGHT_ADCLO_DEF, SETTINGS_LIGHT_ADCMIN, SETTINGS_LIGHT_ADCMAX, false, SETTINGS_LIGHT_STEP, 0,
     0},  // Pr06: нижняя граница ADC «ярко»
    {SETTINGS_LIGHT_ADCHI_DEF, SETTINGS_LIGHT_ADCMIN, SETTINGS_LIGHT_ADCMAX, false, SETTINGS_LIGHT_STEP, 0,
     0},  // Pr07: верхняя граница ADC «темно»
    {SETTINGS_DOTS_BLINK_DEF, SETTINGS_DOTS_MIN, SETTINGS_DOTS_MAX, false, SETTINGS_DOTS_STEP, 0,
     0},  // Pr08: пиковая яркость мигания точек
    {SETTINGS_DOTS_FORCE_DEF, SETTINGS_DOTS_MIN, SETTINGS_DOTS_MAX, false, SETTINGS_DOTS_STEP, 0,
     0},  // Pr09: яркость форс-режима точек
    {SETTINGS_DOTS_NIGHT_DEF, SETTINGS_DOTS_MIN, SETTINGS_DOTS_MAX, false, SETTINGS_DOTS_STEP, 0,
     0},                                                                       // Pr10: ночная яркость мигания/форса
    {SETTINGS_BRDAY_DEF, SETTINGS_BR_MIN, SETTINGS_BR_MAX, false, 1, 0, 0},    // Pr11: дневная яркость табло
    {SETTINGS_BRNIGHT_DEF, SETTINGS_BR_MIN, SETTINGS_BR_MAX, false, 1, 0, 0},  // Pr12: ночная яркость табло
    {SETTINGS_ROTATE_DEF, SETTINGS_ROTATE_MIN, SETTINGS_ROTATE_MAX, false, 1, 0,
     0},  // Pr13: период ротации 8888, секунд
    {SETTINGS_AUTOBRIGHT_DEF, SETTINGS_AUTOBRIGHT_MIN, SETTINGS_AUTOBRIGHT_MAX, false, 1, 0,
     0},  // Pr14: задержка автояркости, секунд
    {SETTINGS_TIMEZONE_DEF, SETTINGS_TIMEZONE_MIN, SETTINGS_TIMEZONE_MAX, false, 1, SETTINGS_TIMEZONE_BIAS,
     0},  // Pr15: часовой пояс (−12…+14, хранится +12)
    {SETTINGS_DHT_DEF, SETTINGS_DHT_MIN, SETTINGS_DHT_MAX, false, 1, 0, 0},  // Pr16: период опроса DHT22, секунд
    {SETTINGS_DHTCOMP_DEF, SETTINGS_DHTCOMP_MIN, SETTINGS_DHTCOMP_MAX, false, SETTINGS_DHTCOMP_STEP,
     SETTINGS_DHTCOMP_BIAS, 1},  // Pr17: компенсация температуры DHT22, десятых °C (−7.0…+7.0, хранится +70)
    {SETTINGS_BMP_DEF, SETTINGS_BMP_MIN, SETTINGS_BMP_MAX, false, 1, 0, 0},  // Pr18: период опроса BMP280, секунд
    {SETTINGS_DATEVIEW_DEF, SETTINGS_DATEVIEW_MIN, SETTINGS_DATEVIEW_MAX, false, 1, 0,
     0},  // Pr19: длительность показа даты, секунд
    {SETTINGS_ALARMVIEW_DEF, SETTINGS_ALARMVIEW_MIN, SETTINGS_ALARMVIEW_MAX, false, 1, 0,
     0},  // Pr20: длительность показа будильника, секунд
    {SETTINGS_DATEAUTO_DEF, SETTINGS_DATEAUTO_MIN, SETTINGS_DATEAUTO_MAX, false, 1, 0,
     0},  // Pr21: автопоказ даты вкл/выкл
    {SETTINGS_DATEAUTODUR_DEF, SETTINGS_DATEAUTODUR_MIN, SETTINGS_DATEAUTODUR_MAX, false, 1, 0,
     0},  // Pr22: длительность автопоказа даты, секунд
    {SETTINGS_RAIN_DEF, SETTINGS_RAIN_MIN, SETTINGS_RAIN_MAX, false, 1, 0, 0},  // Pr23: RAIN вкл/выкл
    {SETTINGS_ZAM_DEF, SETTINGS_ZAM_MIN, SETTINGS_ZAM_MAX, false, 1, 0, 0},     // Pr24: ZAM вкл/выкл
    {SETTINGS_SHIFTNOTIF_DEF, SETTINGS_SHIFTNOTIF_MIN, SETTINGS_SHIFTNOTIF_MAX, false, 1, 0,
     0},  // Pr25: уведомления расписания смен вкл/выкл
    {SETTINGS_DAILY_EXTREMES_DEF, SETTINGS_DAILY_EXTREMES_MIN, SETTINGS_DAILY_EXTREMES_MAX, false, 1, 0,
     0},  // Pr26: длительность кадра суточных экстремумов, секунд
};
#define PARAMS_COUNT (sizeof(PARAMS) / sizeof(PARAMS[0]))

static_assert(PARAMS_COUNT == SETTINGS_PARAMS_TOTAL, "Param table must match SETTINGS_PARAMS_TOTAL");
static_assert(PARAMS_COUNT * SETTINGS_SLOT_SIZE <= SHIFT_EEPROM_ADDR, "Params must not overlap reserved EEPROM slots");
static_assert(SHIFT_EEPROM_ADDR + SHIFT_EEPROM_SLOT_SIZE == ALARM_EEPROM_ADDR,
              "Shift and alarm EEPROM slots must be adjacent");
static_assert(ALARM_EEPROM_ADDR + ALARM_EEPROM_SLOT_SIZE == AT24_CAPACITY_BYTES,
              "Alarm EEPROM slot must end at EEPROM capacity");

// Дефолты секундных параметров (Pr13/Pr14, Pr16, Pr18–Pr20, Pr22, Pr26) алиасят
// миллисекундные константы config.h делением на 1000 — значения обязаны
// быть целыми секундами
static_assert(DISPLAY_ROTATE_MS % 1000 == 0, "DISPLAY_ROTATE_MS must be a whole number of seconds");
static_assert(AUTO_BRIGHT_DELAY_MS % 1000 == 0, "AUTO_BRIGHT_DELAY_MS must be a whole number of seconds");
static_assert(DHT22_UPDATE_MS % 1000 == 0, "DHT22_UPDATE_MS must be a whole number of seconds");
static_assert(BMP280_UPDATE_MS % 1000 == 0, "BMP280_UPDATE_MS must be a whole number of seconds");
static_assert(DATE_VIEW_SHOW_MS % 1000 == 0, "DATE_VIEW_SHOW_MS must be a whole number of seconds");
static_assert(DATE_VIEW_AUTO_SHOW_MS % 1000 == 0, "DATE_VIEW_AUTO_SHOW_MS must be a whole number of seconds");
static_assert(ALARM_VIEW_SHOW_MS % 1000 == 0, "ALARM_VIEW_SHOW_MS must be a whole number of seconds");
static_assert(DISPLAY_DAILY_EXTREMES_FRAME_MS % 1000 == 0,
              "DISPLAY_DAILY_EXTREMES_FRAME_MS must be a whole number of seconds");

// Индексы параметров в PARAMS (совпадают с номерами PrNN на табло);
// используются точками применения значений (settingsApplyAll)
static constexpr uint8_t SETTINGS_PARAM_SOUND = 1;         // Pr01: динамик вкл/выкл
static constexpr uint8_t SETTINGS_PARAM_PRIM_ANIM = 2;     // Pr02: анимация главных разрядов
static constexpr uint8_t SETTINGS_PARAM_SEC_ANIM = 3;      // Pr03: анимация ротации 8888
static constexpr uint8_t SETTINGS_PARAM_LIGHT_BRMAX = 4;   // Pr04: яркость при ярком свете
static constexpr uint8_t SETTINGS_PARAM_LIGHT_BRMIN = 5;   // Pr05: яркость в полной темноте
static constexpr uint8_t SETTINGS_PARAM_LIGHT_ADCLO = 6;   // Pr06: нижняя граница ADC «ярко»
static constexpr uint8_t SETTINGS_PARAM_LIGHT_ADCHI = 7;   // Pr07: верхняя граница ADC «темно»
static constexpr uint8_t SETTINGS_PARAM_DOTS_BLINK = 8;    // Pr08: пиковая яркость мигания точек
static constexpr uint8_t SETTINGS_PARAM_DOTS_FORCE = 9;    // Pr09: яркость форс-режима точек
static constexpr uint8_t SETTINGS_PARAM_DOTS_NIGHT = 10;   // Pr10: ночная яркость мигания/форса
static constexpr uint8_t SETTINGS_PARAM_BRDAY = 11;        // Pr11: дневная яркость табло
static constexpr uint8_t SETTINGS_PARAM_BRNIGHT = 12;      // Pr12: ночная яркость табло
static constexpr uint8_t SETTINGS_PARAM_ROTATE = 13;       // Pr13: период ротации 8888, секунд
static constexpr uint8_t SETTINGS_PARAM_AUTOBRIGHT = 14;   // Pr14: задержка автояркости, секунд
static constexpr uint8_t SETTINGS_PARAM_TIMEZONE = 15;     // Pr15: часовой пояс (смещение UTC−12)
static constexpr uint8_t SETTINGS_PARAM_DHT = 16;          // Pr16: период опроса DHT22, секунд
static constexpr uint8_t SETTINGS_PARAM_DHTCOMP = 17;      // Pr17: компенсация температуры DHT22
static constexpr uint8_t SETTINGS_PARAM_BMP = 18;          // Pr18: период опроса BMP280, секунд
static constexpr uint8_t SETTINGS_PARAM_DATEVIEW = 19;     // Pr19: длительность показа даты, секунд
static constexpr uint8_t SETTINGS_PARAM_ALARMVIEW = 20;    // Pr20: длительность показа будильника, секунд
static constexpr uint8_t SETTINGS_PARAM_DATEAUTO = 21;     // Pr21: автопоказ даты вкл/выкл
static constexpr uint8_t SETTINGS_PARAM_DATEAUTODUR = 22;  // Pr22: длительность автопоказа даты, секунд
static constexpr uint8_t SETTINGS_PARAM_RAIN = 23;         // Pr23: индекс RAIN
static constexpr uint8_t SETTINGS_PARAM_ZAM = 24;          // Pr24: индекс ZAM
static constexpr uint8_t SETTINGS_PARAM_SHIFTNOTIF = 25;   // Pr25: уведомления расписания смен
static constexpr uint8_t SETTINGS_PARAM_DAILY_EXTREMES = 26;  // Pr26: длительность кадра экстремумов

// Кэш значений — только по реальным параметрам, не по 100 слотам:
// пустая таблица не тратит ОЗУ
static uint16_t s_values[PARAMS_COUNT];
static bool s_stored[PARAMS_COUNT];
static bool s_ready = false;
static uint32_t s_nextRetryMs = 0;

static uint16_t slotAddr(uint8_t param) {
  return static_cast<uint16_t>(param) * SETTINGS_SLOT_SIZE;
}

// Сырое чтение слота: магия, версия раскладки и CRC — через eepromSlotRead,
// без проверки диапазона (диапазон зависит от текущего дескриптора).
static bool slotReadRaw(uint16_t address, uint16_t& out) {
  Slot slot{};
  if (!eepromSlotRead(address, &slot, static_cast<uint16_t>(sizeof(slot)), SETTINGS_MAGIC, SETTINGS_LAYOUT_VERSION)) {
    return false;
  }
  out = slot.value;
  return true;
}

static bool slotRead(uint8_t param, uint16_t& out) {
  uint16_t value = 0;
  if (param >= PARAMS_COUNT || !slotReadRaw(slotAddr(param), value)) {
    return false;
  }
  if (value < PARAMS[param].min || value > PARAMS[param].max) {
    return false;
  }
  out = value;
  return true;
}

static void loadSettings(bool readStoredValues) {
  for (uint16_t i = 0; i < PARAMS_COUNT; ++i) {
    s_values[i] = PARAMS[i].def;
    s_stored[i] = false;
    uint16_t stored = 0;
    if (readStoredValues && slotRead(static_cast<uint8_t>(i), stored)) {
      s_values[i] = stored;
      s_stored[i] = true;
    }
  }
}

bool settingsIsReady() {
  return s_ready;
}

bool settingsIsDefined(uint8_t param) {
  return param < PARAMS_COUNT;
}

bool settingsIsStored(uint8_t param) {
  return (param < PARAMS_COUNT) ? s_stored[param] : false;
}

uint16_t settingsGetValue(uint8_t param) {
  return (param < PARAMS_COUNT) ? s_values[param] : 0;
}

void settingsSetValue(uint8_t param, uint16_t value) {
  if (param >= PARAMS_COUNT) {
    return;
  }
  const ParamDesc& d = PARAMS[param];
  if (value < d.min) {
    value = d.min;
  }
  if (value > d.max) {
    value = d.max;
  }
  s_values[param] = value;
}

// Запись слота: payload заполняет потребитель, магия/версия/CRC — eepromSlotWrite.
static bool slotWrite(uint8_t param, uint16_t value) {
  Slot slot{};
  slot.value = value;
  return eepromSlotWrite(slotAddr(param), &slot, static_cast<uint16_t>(sizeof(slot)), SETTINGS_MAGIC,
                         SETTINGS_LAYOUT_VERSION);
}

bool settingsSaveParam(uint8_t param) {
  if (!s_ready || param >= PARAMS_COUNT) {
    return false;
  }
  if (!slotWrite(param, s_values[param])) {
    return false;
  }
  s_stored[param] = true;
  return true;
}

bool settingsResetDefaults() {
  bool allOk = true;
  for (uint16_t i = 0; i < PARAMS_COUNT; ++i) {
    const uint8_t param = static_cast<uint8_t>(i);
    s_values[i] = PARAMS[i].def;
    // Pr00 — флаг сброса: значение не хранится, слот остаётся пустым
    if (param != PARAM_SET_RESET_PARAM && !settingsSaveParam(param)) {
      allOk = false;
    }
  }
  return allOk;
}

void settingsGetRange(uint8_t param, uint16_t& minV, uint16_t& maxV) {
  if (param >= PARAMS_COUNT) {
    minV = 0;
    maxV = 0;
    return;
  }
  minV = PARAMS[param].min;
  maxV = PARAMS[param].max;
}

uint16_t settingsGetStep(uint8_t param) {
  return (param < PARAMS_COUNT) ? PARAMS[param].step : 1;
}

int16_t settingsGetValueBias(uint8_t param) {
  return (param < PARAMS_COUNT) ? PARAMS[param].bias : 0;
}

uint8_t settingsGetDecimals(uint8_t param) {
  return (param < PARAMS_COUNT) ? PARAMS[param].decimals : 0;
}

bool settingsIsTime(uint8_t param) {
  return (param < PARAMS_COUNT) ? PARAMS[param].isTime : false;
}

void settingsApplyAll() {
  // Pr01: динамик — 0 = выключен (гейт на выводе ноты в драйвере буззера)
  buzzerSetEnabled(settingsGetValue(SETTINGS_PARAM_SOUND) != 0);
  // Pr02/Pr03: коды эффектов SegAnim — к драйверу табло; диапазон 0..8
  // гарантирован таблицей PARAMS (8 — автоцикл эффектов 1..7), сеттер
  // драйвера дополнительно сводит мусорный код к NONE
  displaySetPrimaryAnim(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_PRIM_ANIM)));
  displaySetSecondaryAnim(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_SEC_ANIM)));
  // Pr04–Pr07: калибровка автояркости — копии к драйверу light_sensor;
  // сеттеры сами подтягивают верхнюю границу пары, если нижняя её превзошла
  lightSensorSetBrightMax(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_LIGHT_BRMAX)));
  lightSensorSetBrightMin(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_LIGHT_BRMIN)));
  lightSensorSetAdcBright(settingsGetValue(SETTINGS_PARAM_LIGHT_ADCLO));
  lightSensorSetAdcDark(settingsGetValue(SETTINGS_PARAM_LIGHT_ADCHI));
  // Pr08–Pr10: яркости точек — к драйверу second_dots; сеттер пары
  // «день/ночь» подтягивает дневной пик мигания, если ночь его превзошла
  secondDotsSetBlinkLevel(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_DOTS_BLINK)));
  secondDotsSetForceLevel(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_DOTS_FORCE)));
  secondDotsSetNightLevel(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_DOTS_NIGHT)));
  // Pr11/Pr12: яркости табло день/ночь — к драйверу max72xx; сеттеры пары
  // «день/ночь» подтягивают дневную яркость, если ночь оказалась ярче
  displaySetDayBright(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_BRDAY)));
  displaySetNightBright(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_BRNIGHT)));
  // Pr13: период ротации вторичных показаний — параметр в секундах, драйвер хранит миллисекунды
  displaySetRotatePeriod(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_ROTATE)));
  // Pr14: задержка подтверждения день/ночь — параметр в секундах, модуль
  // хранит миллисекунды
  autoBrightSetDelay(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_AUTOBRIGHT)));
  // Pr15: часовой пояс — 0..26 (хранится со смещением SETTINGS_TIMEZONE_BIAS
  // от UTC−12) → −12…+14 часов; сеттер немедленно пересчитывает кэш локального
  // времени под новый пояс
  ds3231SetTimezone(static_cast<int8_t>(settingsGetValue(SETTINGS_PARAM_TIMEZONE) - SETTINGS_TIMEZONE_BIAS));
  // Pr16: период опроса DHT22 — параметр в секундах, драйвер хранит
  // миллисекунды; сеттер не опускает период ниже физминимума датчика
  dht22SetUpdatePeriod(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_DHT)));
  // Pr17: компенсация температуры DHT22 — хранится со смещением
  // SETTINGS_DHTCOMP_BIAS, потребителю уходит как десятые доли °C со знаком
  dht22SetTempCompensationT(static_cast<int16_t>(settingsGetValue(SETTINGS_PARAM_DHTCOMP) - SETTINGS_DHTCOMP_BIAS));
  // Pr18: период опроса BMP280 — параметр в секундах, драйвер хранит миллисекунды
  bmp280SetUpdatePeriod(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_BMP)));
  // Pr19/Pr20: длительности показов даты и времени будильника — параметры
  // в секундах
  dateViewSetShowDuration(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_DATEVIEW)));
  alarmViewSetShowDuration(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_ALARMVIEW)));
  // Pr21/Pr22: автоматический показ даты — флаг и длительность в секундах
  dateViewSetAutoEnabled(settingsGetValue(SETTINGS_PARAM_DATEAUTO) != 0);
  dateViewSetAutoShowDuration(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_DATEAUTODUR)));
  // Pr23/Pr24: независимое включение индексов RAIN и ZAM
  weatherForecastSetEnabled(settingsGetValue(SETTINGS_PARAM_RAIN) != 0);
  weatherForecastSetZambrettiEnabled(settingsGetValue(SETTINGS_PARAM_ZAM) != 0);
  // Pr25: общий выключатель уведомлений расписания смен (и входа в его редактор)
  shiftSetNotificationsEnabled(settingsGetValue(SETTINGS_PARAM_SHIFTNOTIF) != 0);
  dailyExtremesSetFrameDuration(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_DAILY_EXTREMES)));
}

void initSettings() {
  s_ready = isAt24Ready();
  loadSettings(s_ready);
  s_nextRetryMs = millis() + AT24_RETRY_MS;
}

void updateSettings() {
  if (s_ready) {
    return;
  }
  const uint32_t nowMs = millis();
  if (static_cast<int32_t>(nowMs - s_nextRetryMs) < 0) {
    return;
  }
  s_nextRetryMs = nowMs + AT24_RETRY_MS;
  if (!isAt24Ready()) {
    return;
  }
  loadSettings(true);
  s_ready = true;
  settingsApplyAll();
}
