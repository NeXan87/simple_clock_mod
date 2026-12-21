#include "test_support.h"

// Unity assertion macros expand to do-while statements by design.
// NOLINTBEGIN(cppcoreguidelines-avoid-do-while)
void testAlarmStartsDisabledWithDefaultTimeAndIndicatorOff() {
  TEST_ASSERT_EQUAL_UINT8(0, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(0, alarmGetMinute());
  TEST_ASSERT_FALSE(alarmIsEnabled());
  TEST_ASSERT_FALSE(s_fakeAlarmIndicator);
}

void testAlarmSetTimeAcceptsBoundariesAndRejectsInvalidFieldsAtomically() {
  alarmSetTime(23, 59);
  TEST_ASSERT_EQUAL_UINT8(23, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(59, alarmGetMinute());

  alarmSetTime(24, 10);
  TEST_ASSERT_EQUAL_UINT8(23, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(59, alarmGetMinute());

  alarmSetTime(10, 60);
  TEST_ASSERT_EQUAL_UINT8(23, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(59, alarmGetMinute());
}

void testAlarmStoreLoadsSavedTimeAndEnabledFlag() {
  alarmSetTime(6, 27);
  alarmSetEnabled(true);
  TEST_ASSERT_TRUE(alarmStore());

  alarmSetTime(0, 0);
  alarmSetEnabled(false);
  initAlarm();

  TEST_ASSERT_EQUAL_UINT8(6, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(27, alarmGetMinute());
  TEST_ASSERT_TRUE(alarmIsEnabled());
  TEST_ASSERT_TRUE(s_fakeAlarmIndicator);
}

void testAlarmStoreRejectsUnavailableEepromAndBadCrc() {
  alarmSetTime(6, 27);
  s_at24Ready = false;
  TEST_ASSERT_FALSE(alarmStore());

  s_at24Ready = true;
  TEST_ASSERT_TRUE(alarmStore());
  s_eeprom[ALARM_EEPROM_ADDR + 7] ^= 0x01;
  alarmSetTime(2, 3);
  initAlarm();
  TEST_ASSERT_EQUAL_UINT8(2, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(3, alarmGetMinute());
}

void testAlarmResetDefaultsClearsSavedState() {
  alarmSetTime(20, 45);
  alarmSetEnabled(true);
  TEST_ASSERT_TRUE(alarmResetDefaults());

  TEST_ASSERT_EQUAL_UINT8(0, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(0, alarmGetMinute());
  TEST_ASSERT_FALSE(alarmIsEnabled());
  TEST_ASSERT_FALSE(s_fakeAlarmIndicator);
}

void testAlarmUpdateFiresOncePerMinuteAndRespectsEditor() {
  alarmSetTime(7, 0);
  alarmSetEnabled(true);
  rtcSync(2026, 1, 5, 7, 0, 0);  // понедельник 07:00
  alarmSetEditorActive(true);
  updateAlarm();
  TEST_ASSERT_FALSE(alarmIsRinging());

  alarmSetEditorActive(false);
  s_nowMs += 500;
  updateAlarm();
  TEST_ASSERT_TRUE(alarmIsRinging());
  TEST_ASSERT_TRUE(s_fakeAlarmSound);
  updateAlarm();
  TEST_ASSERT_TRUE(alarmIsRinging());

  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateAlarm();
  TEST_ASSERT_FALSE(alarmIsRinging());
  TEST_ASSERT_FALSE(alarmIsEnabled());
  TEST_ASSERT_TRUE(alarmInputSuppressed());
  TEST_ASSERT_FALSE(s_fakeAlarmSound);
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  updateAlarm();
  TEST_ASSERT_FALSE(alarmInputSuppressed());
}

void testAlarmAutoOffDisablesAfterConfiguredDuration() {
  alarmSetTime(8, 1);
  alarmSetEnabled(true);
  rtcSync(2026, 1, 5, 8, 1, 0);  // регистры чипа: 08:01
  s_nowMs = UINT32_MAX - 100U;   // время уходит за границу uint32_t millis()
  initDs3231();                  // ре-инициализация у границы: init синхронизируется без сравнения с s_nextTryMs
  updateAlarm();
  TEST_ASSERT_TRUE(alarmIsRinging());

  s_nowMs += ALARM_AUTO_OFF_MS - 1U;
  updateAlarm();
  TEST_ASSERT_TRUE(alarmIsRinging());
  s_nowMs++;
  updateAlarm();
  TEST_ASSERT_FALSE(alarmIsRinging());
  TEST_ASSERT_FALSE(alarmIsEnabled());
}
// NOLINTEND(cppcoreguidelines-avoid-do-while)
