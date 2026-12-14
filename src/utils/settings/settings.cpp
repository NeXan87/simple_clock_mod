#include "./settings.h"

#include <Arduino.h>

#include "drivers/at24/at24.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/light_sensor/light_sensor.h"
#include "drivers/max72xx/max72xx.h"

#include "config.h"

// Слот: магия + версия раскладки + значение + CRC. Пустая EEPROM (0xFF)
// отсекается магией, недописанная при сбое питания — CRC, случайное
// «валидное» значение старой версии — проверкой диапазона.
static constexpr uint16_t SETTINGS_MAGIC = 0x50A7;
static constexpr uint8_t SETTINGS_LAYOUT_VERSION = 1;

struct Slot {
  uint16_t magic;
  uint8_t version;
  uint8_t reserved;
  uint16_t value;
  uint16_t crc;
};
static_assert(sizeof(Slot) == SETTINGS_SLOT_SIZE, "Slot layout must match SETTINGS_SLOT_SIZE");

struct ParamDesc {
  uint16_t def;  // дефолт из config.h (копия define)
  uint16_t min;
  uint16_t max;
  bool isTime;
  uint16_t step;  // шаг правки кнопками UP/DOWN в редакторе
};

// Таблица параметров: порядок = номер на табло (Pr00..Pr99), записи
// заполнять ПОДРЯД с нулевого индекса. Формат записи:
// {ИМЯ_DEFINE_ИЗ_CONFIG, MIN, MAX, false, STEP} — число с шагом правки STEP;
// {.., true, 1} — время суток. Pr00 — служебный флаг сброса настроек
// param_set: дескриптор держит место, чтобы индексы совпадали с номерами
// табло, значение в EEPROM не пишется. Новые параметры добавлять ТОЛЬКО
// в конец таблицы (номер == адрес слота EEPROM).
static constexpr ParamDesc PARAMS[] = {
    {PARAM_SET_RESET_OFF, PARAM_SET_RESET_OFF, PARAM_SET_RESET_ON, false, 1},  // Pr00: флаг сброса (не хранится)
    {SETTINGS_SOUND_DEF, SETTINGS_SOUND_MIN, SETTINGS_SOUND_MAX, false, 1},    // Pr01: динамик вкл/выкл
    {SETTINGS_PRIM_ANIM_DEF, SETTINGS_ANIM_MIN, SETTINGS_ANIM_MAX, false, 1},  // Pr02: анимация главных разрядов
    {SETTINGS_SEC_ANIM_DEF, SETTINGS_ANIM_MIN, SETTINGS_ANIM_MAX, false, 1},   // Pr03: анимация доп. 8888
    {SETTINGS_LIGHT_BRMAX_DEF, SETTINGS_LIGHT_BRMIN, SETTINGS_LIGHT_BRMAX, false,
     SETTINGS_LIGHT_STEP},  // Pr04: яркость при ярком свете
    {SETTINGS_LIGHT_BRMIN_DEF, SETTINGS_LIGHT_BRMIN, SETTINGS_LIGHT_BRMAX, false,
     SETTINGS_LIGHT_STEP},  // Pr05: яркость в полной темноте
    {SETTINGS_LIGHT_ADCLO_DEF, SETTINGS_LIGHT_ADCMIN, SETTINGS_LIGHT_ADCMAX, false,
     SETTINGS_LIGHT_STEP},  // Pr06: нижняя граница ADC «ярко»
    {SETTINGS_LIGHT_ADCHI_DEF, SETTINGS_LIGHT_ADCMIN, SETTINGS_LIGHT_ADCMAX, false,
     SETTINGS_LIGHT_STEP},  // Pr07: верхняя граница ADC «темно»
};
#define PARAMS_COUNT (sizeof(PARAMS) / sizeof(PARAMS[0]))

static_assert(PARAMS_COUNT <= SETTINGS_PARAMS_TOTAL, "Params exceed slot map of SETTINGS_PARAMS_TOTAL");

// Индексы параметров в PARAMS (совпадают с номерами PrNN на табло);
// используются точками применения значений (settingsApplyAll)
static constexpr uint8_t SETTINGS_PARAM_SOUND = 1;        // Pr01: динамик вкл/выкл
static constexpr uint8_t SETTINGS_PARAM_PRIM_ANIM = 2;    // Pr02: анимация главных разрядов
static constexpr uint8_t SETTINGS_PARAM_SEC_ANIM = 3;     // Pr03: анимация ротации 8888
static constexpr uint8_t SETTINGS_PARAM_LIGHT_BRMAX = 4;  // Pr04: яркость при ярком свете
static constexpr uint8_t SETTINGS_PARAM_LIGHT_BRMIN = 5;  // Pr05: яркость в полной темноте
static constexpr uint8_t SETTINGS_PARAM_LIGHT_ADCLO = 6;  // Pr06: нижняя граница ADC «ярко»
static constexpr uint8_t SETTINGS_PARAM_LIGHT_ADCHI = 7;  // Pr07: верхняя граница ADC «темно»

// Кэш значений — только по реальным параметрам, не по 100 слотам:
// пустая таблица не тратит ОЗУ
static uint16_t s_values[PARAMS_COUNT];
static bool s_stored[PARAMS_COUNT];
static bool s_ready = false;

// CRC-16/Modbus (poly 0xA001) — без изменений
static uint16_t crc16(const uint8_t* data, uint16_t len) {
  uint16_t crc = 0xFFFF;
  while ((len--) != 0U) {
    crc ^= static_cast<uint16_t>(*data++);
    for (uint8_t i = 0; i < 8; ++i) {
      crc = ((crc & 1) != 0U) ? (crc >> 1) ^ 0xA001 : (crc >> 1);
    }
  }
  return crc;
}

static uint16_t slotAddr(uint8_t param) {
  return static_cast<uint16_t>(param) * SETTINGS_SLOT_SIZE;
}

static bool slotRead(uint8_t param, uint16_t& out) {
  if (param >= PARAMS_COUNT) {
    return false;
  }
  Slot slot{};
  if (!at24Read(slotAddr(param), &slot, sizeof(slot))) {
    return false;
  }
  if (slot.magic != SETTINGS_MAGIC || slot.version != SETTINGS_LAYOUT_VERSION) {
    return false;
  }
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&slot);
  if (crc16(p, sizeof(slot) - sizeof(slot.crc)) != slot.crc) {
    return false;
  }
  if (slot.value < PARAMS[param].min || slot.value > PARAMS[param].max) {
    return false;
  }
  out = slot.value;
  return true;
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

bool settingsSaveParam(uint8_t param) {
  if (!s_ready || param >= PARAMS_COUNT) {
    return false;
  }
  Slot slot{};
  slot.magic = SETTINGS_MAGIC;
  slot.version = SETTINGS_LAYOUT_VERSION;
  slot.reserved = 0;
  slot.value = s_values[param];
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&slot);
  slot.crc = crc16(p, sizeof(slot) - sizeof(slot.crc));

  if (!at24Write(slotAddr(param), &slot, sizeof(slot))) {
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

bool settingsIsTime(uint8_t param) {
  return (param < PARAMS_COUNT) ? PARAMS[param].isTime : false;
}

void settingsApplyAll() {
  // Pr01: динамик — 0 = выключен (гейт на выводе ноты в драйвере буззера)
  buzzerSetEnabled(settingsGetValue(SETTINGS_PARAM_SOUND) != 0);
  // Pr02/Pr03: коды эффектов SegAnim — к драйверу табло; диапазон 0..7
  // гарантирован таблицей PARAMS, segAnimFromConfig дополнительно сводит
  // мусорный код к NONE
  displaySetPrimaryAnim(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_PRIM_ANIM)));
  displaySetSecondaryAnim(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_SEC_ANIM)));
  // Pr04–Pr07: калибровка автояркости — копии к драйверу light_sensor;
  // сеттеры сами подтягивают верхнюю границу пары, если нижняя её превзошла
  lightSensorSetBrightMax(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_LIGHT_BRMAX)));
  lightSensorSetBrightMin(static_cast<uint8_t>(settingsGetValue(SETTINGS_PARAM_LIGHT_BRMIN)));
  lightSensorSetAdcBright(settingsGetValue(SETTINGS_PARAM_LIGHT_ADCLO));
  lightSensorSetAdcDark(settingsGetValue(SETTINGS_PARAM_LIGHT_ADCHI));
}

void initSettings() {
  for (uint16_t i = 0; i < PARAMS_COUNT; ++i) {
    s_values[i] = PARAMS[i].def;
    s_stored[i] = false;
    uint16_t stored = 0;
    if (slotRead(i, stored)) {
      s_values[i] = stored;
      s_stored[i] = true;
    }
  }
  s_ready = isAt24Ready();
}
