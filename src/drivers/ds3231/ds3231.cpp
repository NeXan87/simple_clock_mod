#include "./ds3231.h"

#include <Arduino.h>
#include <Wire.h>
#include <avr/pgmspace.h>  // PROGMEM, pgm_read_byte — таблицы лежат во flash

#include "config.h"

// Регистры DS3231 по даташиту (раздел "Register Summary")
static constexpr uint8_t REG_SECONDS = 0x00;
static constexpr uint8_t REG_STATUS = 0x0F;  // также 0x0E (control), 0x00…0x06 (время)

// Биты регистра статуса 0x0F: OSF — генератор останавливался (сбой питания)
static constexpr uint8_t STATUS_OSF = 0x80;

// Смещение часового пояса в секундах (Pr15, целые часы): дефолт —
// DS3231_TIMEZONE_H из config.h, правится ds3231SetTimezone() через
// settingsApplyAll() — в setup() он вызывается ПОСЛЕ initDs3231(), поэтому
// init пояс не сбрасывает. Дробные пояса (например UTC+5:30) не поддерживаются.
static int32_t s_zoneOffsetS = static_cast<int32_t>(DS3231_TIMEZONE_H) * 3600;

// границы пояса из config.h не должны выходить за известный диапазон UTC
static_assert(DS3231_TIMEZONE_MIN >= -12 && DS3231_TIMEZONE_MAX <= 14,
              "Timezone bounds must stay within the known UTC range (-12..+14)");

/// Дата/время в календарном виде; хранится как локальное (с учётом пояса)
struct RtcDateTime {
  uint8_t second = 0;
  uint8_t minute = 0;
  uint8_t hour = 0;
  uint8_t day = 1;
  uint8_t month = 1;
  uint16_t year = 2000;
};

static bool s_ready = false;         // init прошёл успешно, чип отвечал
static bool s_isOk = false;          // последняя синхронизация прошла успешно
static bool s_resetFlag = false;     // обнаружен сброс питания RTC
static bool s_timeNeedsSet = false;  // OSF: RTC нельзя считать синхронизированным до записи даты/времени
static bool s_haveCache = false;     // кэш заполнен хотя бы раз
static uint32_t s_lastSyncMs = 0;    // момент последней успешной синхронизации
static uint32_t s_nextTryMs = 0;     // момент следующей попытки синхронизации

// Кэш локального времени: геттеры не ходят на шину I2C, между синхронизациями
// время наращивается по millis()
static RtcDateTime s_cache;

// Таблица во flash (PROGMEM): в ОЗУ занимала бы 12 байт, чтение — через pgm_read_byte()
static const uint8_t DAYS_IN_MONTH[12] PROGMEM = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

static uint8_t bcdToBin(uint8_t value) {
  return static_cast<uint8_t>((value & 0x0F) + ((value >> 4) * 10));
}

static bool isValidBcd(uint8_t value) {
  return (value & 0x0F) <= 9 && ((value >> 4) & 0x0F) <= 9;
}

static uint8_t binToBcd(uint8_t value) {
  return static_cast<uint8_t>(((value / 10) << 4) | (value % 10));
}

static uint8_t daysInMonth(uint8_t month, uint16_t year) {
  if (month == 2) {
    const bool leap = (year % 4 == 0) && ((year % 100 != 0) || (year % 400 == 0));
    return leap ? 29 : 28;
  }
  return pgm_read_byte(&DAYS_IN_MONTH[month - 1]);
}

// Конвертация даты в дни от 1970-01-01 по алгоритму Ховарда Хиннанта
// (days_from_civil): без таблиц, корректны високосные годы и смена века (2100)
static int32_t daysFromCivil(uint16_t year, uint8_t month, uint8_t day) {
  int32_t y = year;
  if (month <= 2) {
    --y;  // алгоритм Хиннанта: январь и февраль относятся к предыдущему году
  }
  const int32_t era = (y >= 0 ? y : y - 399) / 400;
  const int32_t yoe = y - (era * 400);  // год в эре, 0…399
  const int32_t doy = (((153 * (month + (month > 2 ? -3 : 9))) + 2) / 5) + day - 1;
  const int32_t doe = (yoe * 365) + (yoe / 4) - (yoe / 100) + doy;
  return (era * 146097) + doe - 719468;
}

// Обратная конвертация дней от эпохи в дату (civil_from_days, Хиннант)
static void civilFromDays(int32_t z, uint16_t& year, uint8_t& month, uint8_t& day) {
  z += 719468;
  const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int32_t doe = z - (era * 146097);                                              // 0…146096
  const int32_t yoe = (doe - (doe / 1460) + (doe / 36524) - (doe / 146096)) / 365;     // 0…399
  const int32_t doy = doe - ((365 * yoe) + (yoe / 4) - (yoe / 100));                   // 0…365
  const int32_t mp = ((5 * doy) + 2) / 153;                                            // 0…11
  day = static_cast<uint8_t>(doy - (((153 * mp) + 2) / 5) + 1);                        // 1…31
  month = static_cast<uint8_t>(mp < 10 ? mp + 3 : mp - 9);                             // 1…12
  year = static_cast<uint16_t>(yoe + (era * 400) + static_cast<int32_t>(month <= 2));  // month до смены года
}

// День недели по дате: 1 — воскресенье … 7 — суббота (формат регистра DS3231)
static uint8_t weekdayDs3231(uint16_t year, uint8_t month, uint8_t day) {
  const int32_t z = daysFromCivil(year, month, day);
  const int32_t wd = (z >= -4 ? (z + 4) % 7 : ((z + 5) % 7) + 6);
  return static_cast<uint8_t>(wd + 1);
}

static void epochToDateTime(uint32_t epoch, RtcDateTime& out) {
  const int32_t days = static_cast<int32_t>(epoch / 86400UL);
  const uint32_t rem = epoch % 86400UL;
  out.hour = static_cast<uint8_t>(rem / 3600UL);
  out.minute = static_cast<uint8_t>((rem % 3600UL) / 60UL);
  out.second = static_cast<uint8_t>(rem % 60UL);
  civilFromDays(days, out.year, out.month, out.day);
}

static uint32_t dateTimeToEpoch(const RtcDateTime& dt) {
  const uint32_t days = static_cast<uint32_t>(daysFromCivil(dt.year, dt.month, dt.day));
  return (days * 86400UL) + (static_cast<uint32_t>(dt.hour) * 3600UL) + (static_cast<uint32_t>(dt.minute) * 60UL) +
         dt.second;
}

// Локальное время → UTC-эпоха. При отрицательном поясе вычитание через
// беззнаковую арифметику корректно по модулю 2^32 для реальных диапазонов дат
static uint32_t localToUtcEpoch(const RtcDateTime& local) {
  return dateTimeToEpoch(local) - static_cast<uint32_t>(s_zoneOffsetS);
}

// UTC-эпоха → локальное время
static void utcEpochToLocal(uint32_t utcEpoch, RtcDateTime& local) {
  epochToDateTime(utcEpoch + static_cast<uint32_t>(s_zoneOffsetS), local);
}

static bool readRegs(uint8_t startReg, uint8_t* buffer, uint8_t count) {
  Wire.beginTransmission(DS3231_I2C_ADDR);
  Wire.write(startReg);
  if (Wire.endTransmission(0U) != 0) {
    return false;
  }
  if (Wire.requestFrom(static_cast<uint8_t>(DS3231_I2C_ADDR), count) != count) {
    return false;
  }
  // requestFrom() вернул count: байты гарантированно есть в буфере Wire
  for (uint8_t i = 0; i < count; i++) {
    buffer[i] = static_cast<uint8_t>(Wire.read());
  }
  return true;
}

static bool writeRegs(uint8_t startReg, const uint8_t* data, uint8_t count) {
  Wire.beginTransmission(DS3231_I2C_ADDR);
  Wire.write(startReg);
  for (uint8_t i = 0; i < count; i++) {
    Wire.write(data[i]);
  }
  return Wire.endTransmission() == 0;
}

// Чтение 7 регистров времени (0x00…0x06), формат BCD; формат часов — 24-часовой
static bool readDateTime(RtcDateTime& out) {
  uint8_t buffer[7];
  if (!readRegs(REG_SECONDS, buffer, 7)) {
    return false;
  }
  if ((buffer[0] & 0x80) != 0 || !isValidBcd(buffer[0]) || (buffer[1] & 0x80) != 0 || !isValidBcd(buffer[1]) ||
      (buffer[2] & 0xC0) != 0 || !isValidBcd(buffer[2]) || (buffer[4] & 0xC0) != 0 || !isValidBcd(buffer[4]) ||
      (buffer[5] & 0xE0) != 0 || !isValidBcd(static_cast<uint8_t>(buffer[5] & 0x1F)) || !isValidBcd(buffer[6])) {
    return false;
  }
  out.second = bcdToBin(buffer[0]);
  out.minute = bcdToBin(buffer[1]);
  out.hour = bcdToBin(buffer[2]);  // поддерживается только 24-часовой формат
  out.day = bcdToBin(buffer[4]);
  out.month = bcdToBin(static_cast<uint8_t>(buffer[5] & 0x1F));  // сбрасываем бит века
  out.year = static_cast<uint16_t>(2000 + bcdToBin(buffer[6]));
  if (out.second > DS3231_MAX_SECOND || out.minute > DS3231_MAX_MINUTE || out.hour > DS3231_MAX_HOUR ||
      out.month < DS3231_MIN_MONTH || out.month > DS3231_MAX_MONTH || out.day < DS3231_MIN_DAY) {
    return false;
  }
  return out.day <= daysInMonth(out.month, out.year);
}

// Запись времени в чип; бит века в регистре месяцев остаётся 0 (2000-е годы)
static bool writeDateTime(const RtcDateTime& utc) {
  uint8_t buffer[7];
  buffer[0] = binToBcd(utc.second);
  buffer[1] = binToBcd(utc.minute);
  buffer[2] = binToBcd(utc.hour);
  buffer[3] = binToBcd(weekdayDs3231(utc.year, utc.month, utc.day));
  buffer[4] = binToBcd(utc.day);
  buffer[5] = binToBcd(utc.month);
  buffer[6] = binToBcd(static_cast<uint8_t>(utc.year - 2000));
  return writeRegs(REG_SECONDS, buffer, 7);
}

// Текущее локальное время: кэш + прошедшее с синхронизации время по millis()
static RtcDateTime nowLocal() {
  RtcDateTime local = s_cache;
  if (s_haveCache) {
    const uint32_t elapsedS = (millis() - s_lastSyncMs) / 1000UL;
    if (elapsedS > 0) {
      epochToDateTime(dateTimeToEpoch(local) + elapsedS, local);
    }
  }
  return local;
}

// Запись локального времени в чип; при успехе кэш сразу выравнивается
// по записанному значению, чтобы сеттер и геттеры не разошлись
static bool writeLocal(const RtcDateTime& local) {
  RtcDateTime utc;
  epochToDateTime(localToUtcEpoch(local), utc);
  if (!writeDateTime(utc)) {
    return false;
  }
  uint8_t status = 0;
  if (!readRegs(REG_STATUS, &status, 1)) {
    return false;
  }
  if ((status & STATUS_OSF) != 0) {
    status = static_cast<uint8_t>(status & ~STATUS_OSF);
    if (!writeRegs(REG_STATUS, &status, 1)) {
      return false;
    }
  }
  s_cache = local;
  s_lastSyncMs = millis();
  s_nextTryMs = s_lastSyncMs + (static_cast<uint32_t>(DS3231_SYNC_PERIOD_S) * 1000UL);
  s_haveCache = true;
  s_timeNeedsSet = false;
  s_isOk = true;
  return true;
}

#if DS3231_SET_BUILD_TIME
// Название месяца из __DATE__ ("Mmm DD YYYY"); сравнение по трём буквам
static uint8_t monthFromName(const char* name) {
  static const char NAMES[] PROGMEM = "JANFEBMARAPRMAYJUNJULAUGSEPOCTNOVDEC";
  for (uint8_t i = 0; i < 12; i++) {
    const char* entry = &NAMES[i * 3];  // во flash: чтение только через pgm_read_byte
    if (name[0] == static_cast<char>(pgm_read_byte(entry)) &&
        name[1] == static_cast<char>(pgm_read_byte(entry + 1)) &&
        name[2] == static_cast<char>(pgm_read_byte(entry + 2))) {
      return static_cast<uint8_t>(i + 1);
    }
  }
  return 0;
}

// Разбор __DATE__/__TIME__ компилятора в локальную дату/время
static bool parseBuildTime(RtcDateTime& out) {
  const uint8_t month = monthFromName(__DATE__);
  if (month == 0) {
    return false;
  }
  const int dayTens = __DATE__[4] == ' ' ? 0 : __DATE__[4] - '0';
  out.month = month;
  out.day = static_cast<uint8_t>(dayTens * 10 + (__DATE__[5] - '0'));
  out.year = static_cast<uint16_t>((__DATE__[7] - '0') * 1000 + (__DATE__[8] - '0') * 100 + (__DATE__[9] - '0') * 10 +
                                   (__DATE__[10] - '0'));
  out.hour = static_cast<uint8_t>((__TIME__[0] - '0') * 10 + (__TIME__[1] - '0'));
  out.minute = static_cast<uint8_t>((__TIME__[3] - '0') * 10 + (__TIME__[4] - '0'));
  out.second = static_cast<uint8_t>((__TIME__[6] - '0') * 10 + (__TIME__[7] - '0'));
  return true;
}
#endif

// Общая синхронизация с чипом для init и update: чтение статуса → обработка
// отказа шины → обработка OSF → чтение времени → обновление кэша → расчёт
// s_nextTryMs (s_isOk=true — период DS3231_SYNC_PERIOD_S, иначе DS3231_RETRY_S).
static void syncFromChip(uint32_t nowMs) {
  uint8_t status = 0;
  if (!readRegs(REG_STATUS, &status, 1)) {
    s_ready = false;
    s_isOk = false;
    s_nextTryMs = nowMs + (static_cast<uint32_t>(DS3231_RETRY_S) * 1000UL);
    return;
  }
  s_ready = true;
  if ((status & STATUS_OSF) != 0) {
    s_resetFlag = true;
    s_timeNeedsSet = true;
    s_isOk = false;
    status = static_cast<uint8_t>(status & ~STATUS_OSF);
    writeRegs(REG_STATUS, &status, 1);
  }
  RtcDateTime utc;
  if (readDateTime(utc)) {
    utcEpochToLocal(dateTimeToEpoch(utc), s_cache);
    s_lastSyncMs = nowMs;
    s_haveCache = true;
    s_isOk = !s_timeNeedsSet;
  } else {
    s_isOk = false;
  }
  s_nextTryMs = nowMs + (s_isOk ? static_cast<uint32_t>(DS3231_SYNC_PERIOD_S) * 1000UL
                                : static_cast<uint32_t>(DS3231_RETRY_S) * 1000UL);
}

// Инициализация/восстановление после сбоя шины: общая синхронизация плюс
// (при включённой фиче) установка времени сборки прошивки
static void tryInitDs3231(uint32_t nowMs) {
  syncFromChip(nowMs);
#if DS3231_SET_BUILD_TIME
  // после прошивки время перезаписывается временем компиляции всегда,
  // а не только после сброса питания; время компиляции трактуется как локальное
  RtcDateTime local;
  if (parseBuildTime(local) && !writeLocal(local)) {
    s_ready = false;  // запись не прошла — шина неисправна
    s_isOk = false;
    s_nextTryMs = nowMs + (static_cast<uint32_t>(DS3231_RETRY_S) * 1000UL);
  }
#endif
}

void initDs3231() {
  Wire.begin();
  s_ready = false;
  s_isOk = false;
  s_resetFlag = false;
  s_timeNeedsSet = false;
  s_haveCache = false;
  const uint32_t nowMs = millis();
  s_nextTryMs = nowMs;
  tryInitDs3231(nowMs);
}

void updateDs3231() {
  const uint32_t nowMs = millis();
  // wrap-безопасная проверка: разность unsigned корректна и при переполнении
  // millis(), пока интервалы много меньше половины периода счётчика
  if (static_cast<int32_t>(nowMs - s_nextTryMs) < 0) {
    return;
  }
  if (!s_ready) {
    tryInitDs3231(nowMs);
    return;
  }
  syncFromChip(nowMs);
}

bool isDs3231Ok() {
  return s_ready && s_isOk;
}

bool ds3231WasReset() {
  return s_resetFlag;
}

void ds3231ClearResetFlag() {
  s_resetFlag = false;
}

void ds3231SetTimezone(int8_t hoursOffset) {
  int8_t hours = hoursOffset;
  if (hours < DS3231_TIMEZONE_MIN) {
    hours = DS3231_TIMEZONE_MIN;
  }
  if (hours > DS3231_TIMEZONE_MAX) {
    hours = DS3231_TIMEZONE_MAX;
  }
  const int32_t newOffsetS = static_cast<int32_t>(hours) * 3600;
  const int32_t deltaS = newOffsetS - s_zoneOffsetS;
  if (deltaS == 0) {
    return;
  }
  s_zoneOffsetS = newOffsetS;
  if (s_haveCache) {
    // кэш хранит локальное время старого пояса: сдвигаем на разницу зон,
    // чтобы табло переключилось на новый пояс немедленно, без ожидания
    // очередной синхронизации (раз в DS3231_SYNC_PERIOD_S)
    epochToDateTime(dateTimeToEpoch(s_cache) + static_cast<uint32_t>(deltaS), s_cache);
  }
}

uint8_t ds3231GetHour() {
  return s_ready ? nowLocal().hour : 0;
}

uint8_t ds3231GetMinute() {
  return s_ready ? nowLocal().minute : 0;
}

uint8_t ds3231GetSecond() {
  return s_ready ? nowLocal().second : 0;
}

uint8_t ds3231GetDay() {
  return s_ready ? nowLocal().day : 0;
}

uint8_t ds3231GetMonth() {
  return s_ready ? nowLocal().month : 0;
}

uint16_t ds3231GetYear() {
  return s_ready ? nowLocal().year : 0;
}

uint8_t ds3231GetWeekDay() {
  if (!s_ready) {
    return 0;
  }
  const RtcDateTime local = nowLocal();
  const uint8_t wd = weekdayDs3231(local.year, local.month, local.day);  // 1=ВС…7=СБ
  return static_cast<uint8_t>(wd == 1 ? 7 : wd - 1);                     // API: 1=ПН…7=ВС
}

void ds3231GetTimeString(char* buf, uint8_t size) {
  if (buf == nullptr || size < DS3231_TIME_STR_LEN) {
    return;
  }
  buf[0] = '\0';
  if (!s_ready) {
    return;
  }
  const RtcDateTime local = nowLocal();
  buf[0] = static_cast<char>('0' + (local.hour / 10));
  buf[1] = static_cast<char>('0' + (local.hour % 10));
  buf[2] = ':';
  buf[3] = static_cast<char>('0' + (local.minute / 10));
  buf[4] = static_cast<char>('0' + (local.minute % 10));
  buf[5] = ':';
  buf[6] = static_cast<char>('0' + (local.second / 10));
  buf[7] = static_cast<char>('0' + (local.second % 10));
  buf[8] = '\0';
}

bool ds3231SetTime(uint8_t hour, uint8_t minute, uint8_t second) {
  if (!s_ready) {
    return false;
  }
  if (hour > DS3231_MAX_HOUR || minute > DS3231_MAX_MINUTE || second > DS3231_MAX_SECOND) {
    return false;
  }
  RtcDateTime updated = nowLocal();  // дата сохраняется текущей
  updated.hour = hour;
  updated.minute = minute;
  updated.second = second;
  return writeLocal(updated);
}

bool ds3231SetDate(uint8_t day, uint8_t month, uint16_t year) {
  if (!s_ready) {
    return false;
  }
  if (year < DS3231_MIN_YEAR || year > DS3231_MAX_YEAR) {
    return false;  // чип хранит год как 00–99 + бит века: за пределами 2000–2099 дата запишется с искажением
  }
  if (month < DS3231_MIN_MONTH || month > DS3231_MAX_MONTH || day < DS3231_MIN_DAY) {
    return false;
  }
  // верхняя граница дня — по реальному календарю (високосный год учтён)
  if (day > daysInMonth(month, year)) {
    return false;
  }
  RtcDateTime updated = nowLocal();  // время сохраняется текущим
  updated.day = day;
  updated.month = month;
  updated.year = year;
  return writeLocal(updated);
}
