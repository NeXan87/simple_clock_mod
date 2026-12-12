#include "./ds3231.h"

#include <Arduino.h>
#include <GyverDS3231.h>  // тянет Stamp (Datime, StampUtils)

#include "config.h"

// период синхронизации задаётся конструктором (у библиотеки это setPeriod,
// одно и то же)
static GyverDS3231 rtc(DS3231_SYNC_PERIOD_S);

static bool s_ready = false;      // begin() прошёл успешно
static bool s_resetFlag = false;  // обнаружен сброс питания RTC

// Текущие локальные дата/время: дешёвое преобразование из StampKeeper,
// без обращения к шине I2C (rtc.getTime() ходит на чип — не используем)
static Datime ds3231Now() {
  Datime dt = rtc;
  return dt;
}

void initDs3231() {
  // часовой пояс — глобальная настройка Stamp, до любых действий со временем
  setStampZone(DS3231_TIMEZONE_H);

  Wire.begin();
  bool ok = rtc.begin(&Wire, DS3231_I2C_ADDR);

  // флаг сброса питания фиксируем в обоих режимах — вызова ds3231WasReset()
  // это не касается, поведение уведомления не меняется
  s_resetFlag = rtc.isReset();

#if DS3231_SET_BUILD_TIME
  // После прошивки время в чипе перезаписывается временем компиляции
  // всегда, а не только после сброса питания. Успех записи заодно служит
  // проверкой шины: если I2C жив, запись проходит, чип считается готовым
  if (ok || rtc.isReset()) {
    ok = rtc.setBuildTime();
  }
#endif

  s_ready = ok;
}

void updateDs3231() {
  rtc.tick();
}

bool isDs3231Ok() {
  return s_ready && rtc.isOK();
}

bool ds3231WasReset() {
  return s_resetFlag;
}

void ds3231ClearResetFlag() {
  s_resetFlag = false;
}

uint8_t ds3231GetHour() {
  return s_ready ? ds3231Now().hour : 0;
}

uint8_t ds3231GetMinute() {
  return s_ready ? ds3231Now().minute : 0;
}

uint8_t ds3231GetSecond() {
  return s_ready ? ds3231Now().second : 0;
}

uint8_t ds3231GetDay() {
  return s_ready ? ds3231Now().day : 0;
}

uint8_t ds3231GetMonth() {
  return s_ready ? ds3231Now().month : 0;
}

uint16_t ds3231GetYear() {
  return s_ready ? ds3231Now().year : 0;
}

uint8_t ds3231GetWeekDay() {
  return s_ready ? ds3231Now().weekDay() : 0;
}

void ds3231GetTimeString(char* buf, uint8_t size) {
  if (buf == nullptr || size < DS3231_TIME_STR_LEN) {
    return;
  }
  buf[0] = '\0';
  if (s_ready) {
    ds3231Now().timeToChar(buf);  // пишет "hh:mm:ss" + '\0'
  }
}

bool ds3231SetTime(uint8_t hour, uint8_t minute, uint8_t second) {
  if (!s_ready) {
    return false;
  }
  if (hour > DS3231_MAX_HOUR || minute > DS3231_MAX_MINUTE || second > DS3231_MAX_SECOND) {
    return false;
  }
  Datime dt = ds3231Now();  // дата сохраняется текущей
  return rtc.setTime(dt.year, dt.month, dt.day, hour, minute, second);
}

bool ds3231SetDate(uint8_t day, uint8_t month, uint16_t year) {
  if (!s_ready) {
    return false;
  }
  if (month < DS3231_MIN_MONTH || month > DS3231_MAX_MONTH || day < DS3231_MIN_DAY) {
    return false;
  }
  // верхняя граница дня — по реальному календарю (високосный год учтён)
  if (day > StampUtils::daysInMonth(month, year)) {
    return false;
  }
  Datime dt = ds3231Now();  // время сохраняется текущим
  return rtc.setTime(year, month, day, dt.hour, dt.minute, dt.second);
}
