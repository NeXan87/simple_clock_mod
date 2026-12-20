#include "./shift.h"

#include "config.h"

#include "drivers/at24/at24.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/ds3231/ds3231.h"
#include "utils/crc16/crc16.h"

// Слот расписания в EEPROM: магия + версия раскладки + 16 времён + маска
// включённости + CRC (те же три уровня проверки, что в alarm: пустая EEPROM
// (0xFF) отсекается магией, недописанная при сбое питания — CRC, случайное
// «валидное» значение — проверкой диапазона).
static constexpr uint16_t SHIFT_MAGIC = 0x51F7;
static constexpr uint8_t SHIFT_LAYOUT_VERSION = 2;

// 23:59 в минутах суток — верхняя граница времени срабатывания
static constexpr uint16_t SHIFT_MINUTES_MAX = (24U * 60U) - 1U;

// сентинел latch: не совпадает ни с одной минутой суток
static constexpr uint16_t SHIFT_LATCH_NONE = 0xFFFF;

static constexpr uint8_t SHIFT_SLOT_COUNT = static_cast<uint8_t>(ShiftSlot::COUNT);

// Дефолтные времена (минуты суток) при пустой/невалидной EEPROM; индекс ==
// ShiftSlot. Выходные слоты HSt1/2 и HLu1/2 по умолчанию выключены (маска
// ниже), их времена повторяют будничные пары.
static constexpr uint16_t SHIFT_DEFAULT_TIME[SHIFT_SLOT_COUNT] = {
    (7U * 60U),           // WORK_START_1: 07:00
    (8U * 60U),           // WORK_START_2: 08:00
    (7U * 60U),           // HOLIDAY_START_1: 07:00 (выключено)
    (8U * 60U),           // HOLIDAY_START_2: 08:00 (выключено)
    (12U * 60U),          // WORK_LUNCH_1: 12:00
    ((12U * 60U) + 30U),  // WORK_LUNCH_2: 12:30
    (12U * 60U),          // HOLIDAY_LUNCH_1: 12:00 (выключено)
    ((12U * 60U) + 30U),  // HOLIDAY_LUNCH_2: 12:30 (выключено)
    ((15U * 60U) + 42U),  // WORK_END_1: 15:42
    ((16U * 60U) + 42U),  // WORK_END_2: 16:42
    ((14U * 60U) + 42U),  // FRIDAY_END_1: 14:42
    ((15U * 60U) + 42U),  // FRIDAY_END_2: 15:42
    ((19U * 60U) + 30U),  // WEEKDAY_END_1: 19:30
    ((20U * 60U) + 30U),  // WEEKDAY_END_2: 20:30
    ((19U * 60U) + 30U),  // HOLIDAY_END_1: 19:30
    ((20U * 60U) + 30U),  // HOLIDAY_END_2: 20:30
};

// Дефолтная маска включённости: все включены, кроме выходных слотов HSt1/2
// (биты 2–3) и HLu1/2 (биты 6–7). 16 слотов занимают весь uint16_t: сдвиг
// (1U << 16) на 16-битном int AVR не определён, поэтому маска задана явно.
static constexpr uint16_t SHIFT_DEFAULT_ENABLED = static_cast<uint16_t>(0xFF33U);

// Дни срабатывания: бит 0 = Пн … бит 6 = Вс (ds3231GetWeekDay(): 1..7)
static constexpr uint8_t SHIFT_DAYS_MON_FRI = 0x1F;  // будни пн–пт
static constexpr uint8_t SHIFT_DAYS_MON_THU = 0x0F;  // будни пн–чт (в пт — FEn)
static constexpr uint8_t SHIFT_DAYS_FRIDAY = 0x10;   // только пятница
static constexpr uint8_t SHIFT_DAYS_WEEKEND = 0x60;  // выходные сб–вс

// Правила слотов: дни срабатывания и мелодия события; индекс == ShiftSlot.
struct SlotRule {
  uint8_t days;           // маска дней недели
  NotificationId notify;  // мелодия-уведомление
};

static constexpr SlotRule SHIFT_RULES[SHIFT_SLOT_COUNT] = {
    {SHIFT_DAYS_MON_FRI, NotificationId::SHIFT_START},  // WORK_START_1..2
    {SHIFT_DAYS_MON_FRI, NotificationId::SHIFT_START},
    {SHIFT_DAYS_WEEKEND, NotificationId::SHIFT_START},  // HOLIDAY_START_1..2
    {SHIFT_DAYS_WEEKEND, NotificationId::SHIFT_START},
    {SHIFT_DAYS_MON_FRI, NotificationId::LUNCH_START},  // WORK_LUNCH_1..2
    {SHIFT_DAYS_MON_FRI, NotificationId::LUNCH_END},
    {SHIFT_DAYS_WEEKEND, NotificationId::LUNCH_START},  // HOLIDAY_LUNCH_1..2
    {SHIFT_DAYS_WEEKEND, NotificationId::LUNCH_END},
    {SHIFT_DAYS_MON_THU, NotificationId::SHIFT_END},  // WORK_END_1..2 (пн–чт)
    {SHIFT_DAYS_MON_THU, NotificationId::SHIFT_END},
    {SHIFT_DAYS_FRIDAY, NotificationId::SHIFT_END},  // FRIDAY_END_1..2
    {SHIFT_DAYS_FRIDAY, NotificationId::SHIFT_END},
    {SHIFT_DAYS_MON_FRI, NotificationId::SHIFT_END},  // WEEKDAY_END_1..2
    {SHIFT_DAYS_MON_FRI, NotificationId::SHIFT_END},
    {SHIFT_DAYS_WEEKEND, NotificationId::SHIFT_END},  // HOLIDAY_END_1..2
    {SHIFT_DAYS_WEEKEND, NotificationId::SHIFT_END},
};

// Слот расписания в EEPROM. Упаковка обязательна: 39 байт — нечётный размер
// при uint16_t-полях, AVR кладёт все типы по 1 байту и даёт 39 без прагмы, а
// хостовые компиляторы (clangd/IntelliSense на ПК) вставляют паддинг после
// version и округляют sizeof до 40 (чётному 8-байтовому слоту будильника в
// alarm.cpp прагма не нужна). #pragma pack поддерживают и avr-g++, и MSVC;
// на AVR это no-op, раскладку контролирует static_assert. Имя типа уникально
// (не «Slot»): у alarm.cpp свой Slot, одинаковые имена типов с разной
// раскладкой дают предупреждение ODR на этапе LTO-линковки.
#pragma pack(push, 1)
struct ShiftEepromSlot {
  uint16_t magic;                    // байты 0–1
  uint8_t version;                   // байт 2
  uint16_t times[SHIFT_SLOT_COUNT];  // байты 3–34: минуты суток 0..1439
  uint16_t enabled;                  // байты 35–36: бит i — время i включено
  uint16_t crc;                      // байты 37–38: CRC-16/Modbus по байтам 0–36
};
#pragma pack(pop)
static_assert(sizeof(ShiftEepromSlot) == SHIFT_EEPROM_SLOT_SIZE, "ShiftEepromSlot layout must match config.h");

// ---- состояние (ОЗУ; дефолт при невалидном слоте — таблицы выше) ----
static uint16_t s_time[SHIFT_SLOT_COUNT];       // времена срабатывания, минуты суток
static uint16_t s_enabledMask = 0;              // бит i — время i включено
static uint16_t s_lastFired[SHIFT_SLOT_COUNT];  // latch: минута последнего срабатывания
static bool s_editorActive = false;             // редактор расписания открыт
static bool s_notificationsEnabled = true;      // общий выключатель уведомлений (Pr24)
static bool s_loadPending = false;

// Чтение слота: false — слота нет или он невалиден, вызывающий оставляет дефолты
static bool slotRead(uint16_t (&times)[SHIFT_SLOT_COUNT], uint16_t& enabled) {
  ShiftEepromSlot slot{};
  if (!at24Read(SHIFT_EEPROM_ADDR, &slot, sizeof(slot))) {
    return false;  // EEPROM молчит
  }
  if (slot.magic != SHIFT_MAGIC || slot.version != SHIFT_LAYOUT_VERSION) {
    return false;  // пустая EEPROM (0xFF) или чужая раскладка
  }
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&slot);
  if (crc16Modbus(p, sizeof(slot) - sizeof(slot.crc)) != slot.crc) {
    return false;  // запись оборвалась при сбое питания
  }
  for (const uint16_t time : slot.times) {
    if (time > SHIFT_MINUTES_MAX) {
      return false;  // мусор вместо времени
    }
  }
  for (uint8_t i = 0; i < SHIFT_SLOT_COUNT; i++) {
    times[i] = slot.times[i];
  }
  // лишние биты маски (за пределами SHIFT_SLOT_COUNT) игнорируем; 16 слотов
  // занимают весь uint16_t, сдвиг (1U << 16) на 16-битном int AVR не определён
  enabled = slot.enabled & static_cast<uint16_t>(0xFFFFU);
  return true;
}

static bool tryLoadShift() {
  if (!isAt24Ready()) {
    return false;
  }
  slotRead(s_time, s_enabledMask);
  return isAt24Ready();
}

void initShift() {
  for (uint8_t i = 0; i < SHIFT_SLOT_COUNT; i++) {
    s_time[i] = SHIFT_DEFAULT_TIME[i];
    s_lastFired[i] = SHIFT_LATCH_NONE;  // 0 — валидная минута 00:00, не сентинел
  }
  s_enabledMask = SHIFT_DEFAULT_ENABLED;
  s_loadPending = !tryLoadShift();
}

void updateShift() {
  if (s_loadPending && tryLoadShift()) {
    s_loadPending = false;
  }
  // общий выключатель (Pr24): уведомления выключены — расписание молчит,
  // но слот EEPROM продолжает читаться, чтобы при включении времена были
  // актуальны; latch не взводится, поэтому совпадение в текущей минуте
  // сработает сразу после включения (как после закрытия редактора)
  if (!s_notificationsEnabled) {
    return;
  }
  // без доступного RTC сравнивать нечего: геттеры вернули бы ложные 00:00
  if (!isDs3231Ok()) {
    return;
  }
  const uint8_t weekDay = ds3231GetWeekDay();  // ISO: 1 — Пн … 7 — Вс
  if (weekDay < 1 || weekDay > 7) {
    return;
  }
  const uint16_t now = (static_cast<uint16_t>(ds3231GetHour()) * 60U) + ds3231GetMinute();
  for (uint8_t i = 0; i < SHIFT_SLOT_COUNT; i++) {
    if (s_time[i] != now) {
      // минута срабатывания ушла — взводим latch заново: на следующий день
      // совпадение сработает снова
      s_lastFired[i] = SHIFT_LATCH_NONE;
      continue;
    }
    if (((s_enabledMask >> i) & 1U) == 0U) {
      continue;  // время выключено
    }
    if (((SHIFT_RULES[i].days >> (weekDay - 1U)) & 1U) == 0U) {
      continue;  // день недели не подходит
    }
    if (s_editorActive) {
      continue;  // настройка расписания: запуск отложен до закрытия редактора
    }
    if (s_lastFired[i] == now) {
      continue;  // в этой минуте уведомление уже запускалось
    }
    s_lastFired[i] = now;
    // несколько совпадений в одну минуту: сыграет первое по таблице,
    // buzzerNotify() игнорирует вызов, пока буззер занят
    buzzerNotify(SHIFT_RULES[i].notify);
  }
}

uint8_t shiftGetHour(ShiftSlot slot) {
  if (static_cast<uint8_t>(slot) >= SHIFT_SLOT_COUNT) {
    return 0;
  }
  return static_cast<uint8_t>(s_time[static_cast<uint8_t>(slot)] / 60U);
}

uint8_t shiftGetMinute(ShiftSlot slot) {
  if (static_cast<uint8_t>(slot) >= SHIFT_SLOT_COUNT) {
    return 0;
  }
  return static_cast<uint8_t>(s_time[static_cast<uint8_t>(slot)] % 60U);
}

bool shiftIsEnabled(ShiftSlot slot) {
  if (static_cast<uint8_t>(slot) >= SHIFT_SLOT_COUNT) {
    return false;
  }
  return ((s_enabledMask >> static_cast<uint8_t>(slot)) & 1U) != 0U;
}

void shiftSetTime(ShiftSlot slot, uint8_t h, uint8_t m) {
  // некорректное любое поле — игнорируем весь вызов: частичная запись
  // времени срабатывания смысла не имеет (как alarmSetTime)
  if (static_cast<uint8_t>(slot) >= SHIFT_SLOT_COUNT || h > DS3231_MAX_HOUR || m > DS3231_MAX_MINUTE) {
    return;
  }
  s_loadPending = false;
  s_time[static_cast<uint8_t>(slot)] = (static_cast<uint16_t>(h) * 60U) + m;
}

void shiftSetEnabled(ShiftSlot slot, bool on) {
  const uint8_t i = static_cast<uint8_t>(slot);
  if (i >= SHIFT_SLOT_COUNT) {
    return;
  }
  s_loadPending = false;
  if (on) {
    s_enabledMask |= static_cast<uint16_t>(1U << i);
  } else {
    s_enabledMask &= static_cast<uint16_t>(~(1U << i));
  }
}

bool shiftStore() {
  if (!isAt24Ready()) {
    return false;  // EEPROM недоступна — сохранять некуда
  }
  ShiftEepromSlot slot{};
  slot.magic = SHIFT_MAGIC;
  slot.version = SHIFT_LAYOUT_VERSION;
  for (uint8_t i = 0; i < SHIFT_SLOT_COUNT; i++) {
    slot.times[i] = s_time[i];
  }
  slot.enabled = s_enabledMask;
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&slot);
  slot.crc = crc16Modbus(p, sizeof(slot) - sizeof(slot.crc));
  const bool stored = at24Write(SHIFT_EEPROM_ADDR, &slot, sizeof(slot));
  if (stored) {
    s_loadPending = false;
  }
  return stored;
}

bool shiftResetDefaults() {
  for (uint8_t i = 0; i < SHIFT_SLOT_COUNT; i++) {
    s_time[i] = SHIFT_DEFAULT_TIME[i];
  }
  s_enabledMask = SHIFT_DEFAULT_ENABLED;
  return shiftStore();
}

void shiftSetEditorActive(bool active) {
  s_editorActive = active;
}

void shiftSetNotificationsEnabled(bool on) {
  s_notificationsEnabled = on;
}

bool shiftIsNotificationsEnabled() {
  return s_notificationsEnabled;
}
