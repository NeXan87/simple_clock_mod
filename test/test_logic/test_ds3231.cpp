#include "test_support.h"

// Unity assertion macros expand to do-while statements by design.
// NOLINTBEGIN(cppcoreguidelines-avoid-do-while)
void testDs3231KeepsJanuaryFebruaryAndLeapDates() {
  rtcSync(2026, 1, 15, 10, 0, 0);  // регрессия: январь уводил кэш на год вперёд
  TEST_ASSERT_TRUE(isDs3231Ok());
  TEST_ASSERT_EQUAL_UINT16(2026, ds3231GetYear());
  TEST_ASSERT_EQUAL_UINT8(1, ds3231GetMonth());
  TEST_ASSERT_EQUAL_UINT8(15, ds3231GetDay());
  TEST_ASSERT_EQUAL_UINT8(4, ds3231GetWeekDay());  // 2026-01-15 — четверг

  rtcSync(2026, 2, 28, 10, 0, 0);  // регрессия: февраль уводил кэш на год вперёд
  TEST_ASSERT_EQUAL_UINT16(2026, ds3231GetYear());
  TEST_ASSERT_EQUAL_UINT8(2, ds3231GetMonth());
  TEST_ASSERT_EQUAL_UINT8(28, ds3231GetDay());

  rtcSync(2024, 2, 29, 10, 0, 0);  // високосный февраль
  TEST_ASSERT_EQUAL_UINT16(2024, ds3231GetYear());
  TEST_ASSERT_EQUAL_UINT8(2, ds3231GetMonth());
  TEST_ASSERT_EQUAL_UINT8(29, ds3231GetDay());
}

void testDs3231GettersReturnZeroWhenChipUnavailable() {
  Wire.testSetBusFault(true);
  s_nowMs += DS3231_SYNC_PERIOD_S * 1000UL;
  updateDs3231();  // отказ шины — драйвер недоступен
  TEST_ASSERT_FALSE(isDs3231Ok());

  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetHour());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetMinute());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetSecond());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetDay());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetMonth());
  TEST_ASSERT_EQUAL_UINT16(0, ds3231GetYear());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetWeekDay());

  char buf[DS3231_TIME_STR_LEN];
  ds3231GetTimeString(buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("", buf);
}

void testDs3231RejectsInvalidChipRegisters() {
  Wire.testSetRegister(4, 0x00);  // день 0 вне диапазона 1..31 — мусор в регистрах
  s_nowMs += DS3231_SYNC_PERIOD_S * 1000UL;
  updateDs3231();
  TEST_ASSERT_FALSE(isDs3231Ok());
}

void testDs3231DetectsPowerLossThroughOsfBit() {
  Wire.testSetRegister(0x0F, 0x80);  // OSF: питание RTC терялось
  rtcSync(2026, 1, 5, 7, 0, 0);

  TEST_ASSERT_TRUE(ds3231WasReset());
  TEST_ASSERT_FALSE(isDs3231Ok());                                // после OSF время недостоверно до записи
  TEST_ASSERT_EQUAL_UINT8(0, Wire.testGetRegister(0x0F) & 0x80);  // бит сброшен драйвером

  ds3231ClearResetFlag();
  TEST_ASSERT_FALSE(ds3231WasReset());

  TEST_ASSERT_TRUE(ds3231SetTime(7, 0, 0));  // запись подтверждает достоверность
  TEST_ASSERT_TRUE(isDs3231Ok());
  TEST_ASSERT_EQUAL_UINT8(7, ds3231GetHour());
}

void testDs3231SetTimeAndDateWriteBcdRegisters() {
  rtcSync(2026, 1, 5, 12, 0, 0);

  TEST_ASSERT_TRUE(ds3231SetTime(8, 30, 15));
  TEST_ASSERT_EQUAL_UINT8(0x15, Wire.testGetRegister(0));  // BCD 15
  TEST_ASSERT_EQUAL_UINT8(0x30, Wire.testGetRegister(1));  // BCD 30
  TEST_ASSERT_EQUAL_UINT8(0x08, Wire.testGetRegister(2));  // BCD 08

  TEST_ASSERT_TRUE(ds3231SetDate(15, 1, 2026));            // 2026-01-15 — четверг
  TEST_ASSERT_EQUAL_UINT8(0x15, Wire.testGetRegister(4));  // BCD 15
  TEST_ASSERT_EQUAL_UINT8(0x01, Wire.testGetRegister(5));  // BCD 01
  TEST_ASSERT_EQUAL_UINT8(0x26, Wire.testGetRegister(6));  // BCD 26 (2026−2000)
  TEST_ASSERT_EQUAL_UINT8(0x05, Wire.testGetRegister(3));  // регистр дня недели: 1=ВС…7=СБ
  TEST_ASSERT_EQUAL_UINT8(0x08, Wire.testGetRegister(2));  // время сохранено из кэша
}

void testDs3231TimezoneShiftsDisplayedTimeImmediately() {
  rtcSync(2026, 1, 5, 12, 0, 0);  // UTC±0: чип == локальное время
  TEST_ASSERT_EQUAL_UINT8(12, ds3231GetHour());

  ds3231SetTimezone(3);  // UTC+3 без ожидания очередной синхронизации
  TEST_ASSERT_EQUAL_UINT8(15, ds3231GetHour());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetMinute());
  TEST_ASSERT_EQUAL_UINT8(5, ds3231GetDay());

  ds3231SetTimezone(-5);  // UTC−5 от UTC+3: сдвиг кэша на −8 часов
  TEST_ASSERT_EQUAL_UINT8(7, ds3231GetHour());

  rtcSync(2026, 1, 5, 12, 0, 0);  // повторная синхронизация при UTC−5
  TEST_ASSERT_EQUAL_UINT8(7, ds3231GetHour());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetMinute());
}

void testDs3231AdvancesTimeAcrossYearBoundaryBetweenSyncs() {
  rtcSync(2025, 12, 31, 23, 59, 50);
  s_nowMs += 15000UL;  // 15 с по millis() без обращения к чипу

  TEST_ASSERT_EQUAL_UINT8(5, ds3231GetSecond());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetMinute());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetHour());
  TEST_ASSERT_EQUAL_UINT8(1, ds3231GetDay());
  TEST_ASSERT_EQUAL_UINT8(1, ds3231GetMonth());
  TEST_ASSERT_EQUAL_UINT16(2026, ds3231GetYear());  // 2025-12-31 23:59:50 + 15 c
}

void testDs3231RecoversAfterBusFailure() {
  rtcSync(2026, 1, 5, 7, 0, 0);
  TEST_ASSERT_TRUE(isDs3231Ok());

  Wire.testSetBusFault(true);
  s_nowMs += DS3231_SYNC_PERIOD_S * 1000UL;
  updateDs3231();
  TEST_ASSERT_FALSE(isDs3231Ok());

  Wire.testSetBusFault(false);
  rtcSync(2026, 1, 5, 7, 30, 0);
  TEST_ASSERT_TRUE(isDs3231Ok());
  TEST_ASSERT_EQUAL_UINT8(30, ds3231GetMinute());
}
// NOLINTEND(cppcoreguidelines-avoid-do-while)
