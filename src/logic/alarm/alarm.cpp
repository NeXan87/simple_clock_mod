#include "./alarm.h"

#include <Arduino.h>

#include "config.h"

#include "drivers/at24/at24.h"
#include "drivers/buttons/buttons.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/max72xx/max72xx.h"
#include "utils/crc16/crc16.h"

// Слот будильника: магия + версия раскладки + флаг включённости + время + CRC.
// Пустая EEPROM (0xFF) отсекается магией, недописанная при сбое питания — CRC,
// случайное «валидное» значение — проверкой диапазона (те же три уровня
// проверки, что в settings). Слот лежит вне карты параметров PrNN.
static constexpr uint16_t ALARM_MAGIC = 0xA17A;
static constexpr uint8_t ALARM_LAYOUT_VERSION = 1;

// 23:59 в минутах суток — верхняя граница времени срабатывания
static constexpr uint16_t ALARM_MINUTES_MAX = (24U * 60U) - 1U;

// сентинел latch: не совпадает ни с одной минутой суток
static constexpr uint16_t ALARM_LATCH_NONE = 0xFFFF;

namespace {
struct AlarmEepromSlot {
  uint16_t magic;   // байты 0–1
  uint8_t version;  // байт 2
  uint8_t enabled;  // байт 3: 0/1
  uint16_t value;   // байты 4–5: минуты суток 0..1439
  uint16_t crc;     // байты 6–7: CRC-16/Modbus по байтам 0–5
};
}  // namespace

static_assert(sizeof(AlarmEepromSlot) == ALARM_EEPROM_SLOT_SIZE, "Slot layout must match ALARM_EEPROM_SLOT_SIZE");

// ---- состояние (ОЗУ; дефолт при невалидном слоте — 00:00, выключен) ----
static bool s_enabled = false;
static uint16_t s_value = 0;        // время срабатывания, минуты суток
static bool s_ringing = false;      // звучит сигнал
static uint32_t s_ringStartMs = 0;  // момент запуска сигнала
static bool s_suppressed = false;   // кнопки ушли на гашение в этом цикле
// latch «HH:MM последнего срабатывания» в минутах суток: не даёт
// перезапустить сигнал внутри той же минуты
static uint16_t s_lastFired = ALARM_LATCH_NONE;
static bool s_loadPending = false;
// редактор будильника открыт: запуск сигнала подавлен — время срабатывания
// правится прямо сейчас, звонок посреди настройки был бы ложной тревогой
static bool s_editorActive = false;

// Чтение слота: false — слота нет или он невалиден, работают дефолты.
static bool slotRead(bool& enabled, uint16_t& value) {
  AlarmEepromSlot slot{};
  if (!at24Read(ALARM_EEPROM_ADDR, &slot, sizeof(slot))) {
    return false;  // EEPROM молчит
  }
  if (slot.magic != ALARM_MAGIC || slot.version != ALARM_LAYOUT_VERSION) {
    return false;  // пустая EEPROM (0xFF) или чужая раскладка
  }
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&slot);
  if (crc16Modbus(p, sizeof(slot) - sizeof(slot.crc)) != slot.crc) {
    return false;  // запись оборвалась при сбое питания
  }
  if (slot.value > ALARM_MINUTES_MAX) {
    return false;
  }
  enabled = slot.enabled != 0;
  value = slot.value;
  return true;
}

static bool tryLoadAlarm() {
  if (!isAt24Ready()) {
    return false;
  }
  bool enabled = false;
  uint16_t value = 0;
  if (slotRead(enabled, value)) {
    s_enabled = enabled;
    s_value = value;
    displaySetAlarmIndicator(s_enabled);
  }
  return isAt24Ready();
}

void initAlarm() {
  s_loadPending = !tryLoadAlarm();
  // иначе — дефолт: 00:00, выключен (стартовые значения static).
  // Безопасно и до initDisplay(): функция только ставит флаг, рендер
  // индикатора выполняет updateDisplay()
  displaySetAlarmIndicator(s_enabled);
}

void updateAlarm() {
  if (s_loadPending && tryLoadAlarm()) {
    s_loadPending = false;
  }
  // флаг подавления живёт ровно один цикл loop(): редакторы читают его
  // уже после updateAlarm() и пропускают кнопки этого цикла
  s_suppressed = false;

  if (s_ringing) {
    // любой кнопкой глушим: клик, удержание или импульс удержания на любой
    // из BUTTONS_TOTAL кнопок; мультиклики покрываются тоже — click() по
    // механике EncButton срабатывает на каждое отпускание внутри серии
    bool anyButton = false;
    for (uint8_t i = 0; i < BUTTONS_TOTAL && !anyButton; i++) {
      ButtonId id = static_cast<ButtonId>(i);
      anyButton = buttonClicked(id) || buttonHeld(id) || buttonStep(id);
    }
    if (anyButton) {
      buzzerAlarmOff();
      s_ringing = false;
      // глушение кнопкой = полное выключение (как автоотключение): на
      // следующий день сам не заведётся, DP4 гаснет внутри alarmSetEnabled()
      alarmSetEnabled(false);
      alarmStore();
      s_suppressed = true;  // события кнопок «потрачены» на гашение
      return;
    }
    // автоотключение: будильник выключается совсем — на следующий день сам
    // не заведётся; индикатор гаснет внутри alarmSetEnabled()
    if (millis() - s_ringStartMs >= ALARM_AUTO_OFF_MS) {
      buzzerAlarmOff();
      s_ringing = false;
      alarmSetEnabled(false);
      alarmStore();
    }
    return;
  }

  // тишина: слежение за временем. Редактор будильника запуск отменяет:
  // время пишется в ОЗУ на каждом шаге, и звонок посреди настройки был бы
  // ложной тревогой — сработает после закрытия редактора (например,
  // сохранением длинным SELECT), если минута совпадения ещё не ушла. Прочие
  // режимы (time_set, param_set, показ даты и времени будильника)
  // срабатывание не отменяют. Без доступного RTC сравнивать нечего:
  // геттеры вернули бы ложные 00:00
  if (!s_enabled || !isDs3231Ok()) {
    return;
  }
  uint16_t now = (static_cast<uint16_t>(ds3231GetHour()) * 60U) + ds3231GetMinute();
  if (now != s_value) {
    // минута срабатывания ушла — взводим latch заново: на следующий день
    // совпадение сработает снова
    s_lastFired = ALARM_LATCH_NONE;
    return;
  }
  if (s_editorActive) {
    return;  // настройка будильника: запуск отложен до закрытия редактора
  }
  if (s_lastFired == now) {
    return;  // в этой минуте сигнал уже запускался
  }
  s_lastFired = now;
  s_ringing = true;
  s_ringStartMs = millis();
  buzzerAlarmOn();
}

bool alarmIsEnabled() {
  return s_enabled;
}

uint8_t alarmGetHour() {
  return static_cast<uint8_t>(s_value / 60U);
}

uint8_t alarmGetMinute() {
  return static_cast<uint8_t>(s_value % 60U);
}

void alarmSetTime(uint8_t h, uint8_t m) {
  // некорректное любое поле — игнорируем весь вызов: частичная запись
  // времени срабатывания смысла не имеет (границы — пределы сеттеров RTC)
  if (h > DS3231_MAX_HOUR || m > DS3231_MAX_MINUTE) {
    return;
  }
  s_loadPending = false;
  s_value = (static_cast<uint16_t>(h) * 60U) + m;
}

bool alarmStore() {
  if (!isAt24Ready()) {
    return false;  // EEPROM недоступна — сохранять некуда
  }
  AlarmEepromSlot slot{};
  slot.magic = ALARM_MAGIC;
  slot.version = ALARM_LAYOUT_VERSION;
  slot.enabled = s_enabled ? 1 : 0;
  slot.value = s_value;
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&slot);
  slot.crc = crc16Modbus(p, sizeof(slot) - sizeof(slot.crc));
  const bool stored = at24Write(ALARM_EEPROM_ADDR, &slot, sizeof(slot));
  if (stored) {
    s_loadPending = false;
  }
  return stored;
}

bool alarmResetDefaults() {
  alarmSetTime(0, 0);
  alarmSetEnabled(false);  // DP-индикатор гаснет немедленно
  return alarmStore();
}

void alarmSetEnabled(bool on) {
  s_loadPending = false;
  s_enabled = on;
  displaySetAlarmIndicator(s_enabled);  // индикатор — при каждом изменении
}

void alarmSetEditorActive(bool active) {
  s_editorActive = active;
}

bool alarmIsRinging() {
  return s_ringing;
}

bool alarmInputSuppressed() {
  return s_suppressed;
}
