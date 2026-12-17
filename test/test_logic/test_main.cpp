#include <unity.h>

#include "drivers/at24/at24.h"
#include "drivers/buttons/buttons.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/max72xx/max72xx.h"
#include "logic/alarm/alarm.h"
#include "utils/cycle_value/cycle_value.h"

bool fakeAlarmIndicator = false;

unsigned long millis() {
  return 0;
}

bool isAt24Ready() {
  return false;
}

bool at24Read(uint16_t addr, void* buf, uint16_t len) {
  return false;
}

bool at24Write(uint16_t addr, const void* buf, uint16_t len) {
  return false;
}

bool buttonClicked(ButtonId id) {
  return false;
}

bool buttonHeld(ButtonId id) {
  return false;
}

bool buttonStep(ButtonId id) {
  return false;
}

void buzzerAlarmOn() {
}

void buzzerAlarmOff() {
}

bool isDs3231Ok() {
  return false;
}

uint8_t ds3231GetHour() {
  return 0;
}

uint8_t ds3231GetMinute() {
  return 0;
}

void displaySetAlarmIndicator(bool on) {
  fakeAlarmIndicator = on;
}

void setUp() {
  alarmSetEnabled(false);
  alarmSetTime(0, 0);
  alarmSetEditorActive(false);
  fakeAlarmIndicator = false;
}

void tearDown() {
}

// Unity assertion macros expand to do-while statements by design.
// NOLINTBEGIN(cppcoreguidelines-avoid-do-while)
void testAlarmSetTimeAcceptsRegularTime() {
  alarmSetTime(17, 42);

  TEST_ASSERT_EQUAL_UINT8(17, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(42, alarmGetMinute());
}

void testAlarmSetTimeAcceptsDayBoundaries() {
  alarmSetTime(0, 0);
  TEST_ASSERT_EQUAL_UINT8(0, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(0, alarmGetMinute());

  alarmSetTime(23, 59);
  TEST_ASSERT_EQUAL_UINT8(23, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(59, alarmGetMinute());
}

void testAlarmSetTimeRejectsInvalidHourWithoutChangingTime() {
  alarmSetTime(8, 30);

  alarmSetTime(24, 15);

  TEST_ASSERT_EQUAL_UINT8(8, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(30, alarmGetMinute());
}

void testAlarmSetTimeRejectsInvalidMinuteWithoutChangingTime() {
  alarmSetTime(8, 30);

  alarmSetTime(9, 60);

  TEST_ASSERT_EQUAL_UINT8(8, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(30, alarmGetMinute());
}

void testAlarmSetEnabledUpdatesIndicator() {
  alarmSetEnabled(true);

  TEST_ASSERT_TRUE(alarmIsEnabled());
  TEST_ASSERT_TRUE(fakeAlarmIndicator);

  alarmSetEnabled(false);

  TEST_ASSERT_FALSE(alarmIsEnabled());
  TEST_ASSERT_FALSE(fakeAlarmIndicator);
}

void testCycleValueIncrementsWithinRange() {
  TEST_ASSERT_EQUAL_INT16(4, cycleValue(3, 0, 10, 1));
}

void testCycleValueDecrementsWithinRange() {
  TEST_ASSERT_EQUAL_INT16(2, cycleValue(3, 0, 10, -1));
}

void testCycleValueWrapsAtUpperBound() {
  TEST_ASSERT_EQUAL_INT16(0, cycleValue(10, 0, 10, 1));
}

void testCycleValueWrapsAtLowerBound() {
  TEST_ASSERT_EQUAL_INT16(10, cycleValue(0, 0, 10, -1));
}

void testCycleValuePreservesValueForZeroDelta() {
  TEST_ASSERT_EQUAL_INT16(3, cycleValue(3, 0, 10, 0));
}
// NOLINTEND(cppcoreguidelines-avoid-do-while)

int main() {
  UNITY_BEGIN();
  RUN_TEST(testAlarmSetTimeAcceptsRegularTime);
  RUN_TEST(testAlarmSetTimeAcceptsDayBoundaries);
  RUN_TEST(testAlarmSetTimeRejectsInvalidHourWithoutChangingTime);
  RUN_TEST(testAlarmSetTimeRejectsInvalidMinuteWithoutChangingTime);
  RUN_TEST(testAlarmSetEnabledUpdatesIndicator);
  RUN_TEST(testCycleValueIncrementsWithinRange);
  RUN_TEST(testCycleValueDecrementsWithinRange);
  RUN_TEST(testCycleValueWrapsAtUpperBound);
  RUN_TEST(testCycleValueWrapsAtLowerBound);
  RUN_TEST(testCycleValuePreservesValueForZeroDelta);
  return UNITY_END();
}
