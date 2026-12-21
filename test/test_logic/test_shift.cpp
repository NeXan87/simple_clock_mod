#include "test_support.h"

// Unity assertion macros expand to do-while statements by design.
// NOLINTBEGIN(cppcoreguidelines-avoid-do-while)
void testShiftInitializesDefaultsAndRejectsInvalidSlot() {
  shiftSetTime(ShiftSlot::WORK_START_1, 1, 2);
  initShift();

  TEST_ASSERT_EQUAL_UINT8(7, shiftGetHour(ShiftSlot::WORK_START_1));
  TEST_ASSERT_EQUAL_UINT8(0, shiftGetMinute(ShiftSlot::WORK_START_1));
  TEST_ASSERT_TRUE(shiftIsEnabled(ShiftSlot::WORK_START_1));
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::HOLIDAY_START_1));
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::HOLIDAY_START_2));
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::HOLIDAY_LUNCH_1));
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::HOLIDAY_LUNCH_2));
  TEST_ASSERT_TRUE(shiftIsEnabled(ShiftSlot::HOLIDAY_END_1));
  TEST_ASSERT_EQUAL_UINT8(0, shiftGetHour(ShiftSlot::COUNT));
  TEST_ASSERT_EQUAL_UINT8(0, shiftGetMinute(ShiftSlot::COUNT));
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::COUNT));
}

void testShiftSettersValidateSlotTimeAndEnableState() {
  shiftSetTime(ShiftSlot::WORK_START_1, 23, 59);
  TEST_ASSERT_EQUAL_UINT8(23, shiftGetHour(ShiftSlot::WORK_START_1));
  TEST_ASSERT_EQUAL_UINT8(59, shiftGetMinute(ShiftSlot::WORK_START_1));

  shiftSetTime(ShiftSlot::WORK_START_1, 24, 1);
  shiftSetTime(ShiftSlot::WORK_START_1, 1, 60);
  shiftSetTime(ShiftSlot::COUNT, 1, 1);
  TEST_ASSERT_EQUAL_UINT8(23, shiftGetHour(ShiftSlot::WORK_START_1));
  TEST_ASSERT_EQUAL_UINT8(59, shiftGetMinute(ShiftSlot::WORK_START_1));

  shiftSetEnabled(ShiftSlot::WORK_START_1, false);
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::WORK_START_1));
  shiftSetEnabled(ShiftSlot::WORK_START_1, true);
  TEST_ASSERT_TRUE(shiftIsEnabled(ShiftSlot::WORK_START_1));
  shiftSetEnabled(ShiftSlot::COUNT, false);
}

void testShiftStoreLoadsScheduleAndResetRestoresDefaults() {
  shiftSetTime(ShiftSlot::WORK_START_1, 5, 25);
  shiftSetEnabled(ShiftSlot::HOLIDAY_START_1, true);
  TEST_ASSERT_TRUE(shiftStore());

  initShift();
  TEST_ASSERT_EQUAL_UINT8(5, shiftGetHour(ShiftSlot::WORK_START_1));
  TEST_ASSERT_EQUAL_UINT8(25, shiftGetMinute(ShiftSlot::WORK_START_1));
  TEST_ASSERT_TRUE(shiftIsEnabled(ShiftSlot::HOLIDAY_START_1));

  TEST_ASSERT_TRUE(shiftResetDefaults());
  TEST_ASSERT_EQUAL_UINT8(7, shiftGetHour(ShiftSlot::WORK_START_1));
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::HOLIDAY_START_1));
}

void testShiftUpdateAppliesWeekdayRulesAndDeduplicatesEvents() {
  rtcSync(2026, 1, 5, 7, 0, 0);  // понедельник 07:00
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(1, s_notificationCount);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(NotificationId::SHIFT_START), static_cast<uint8_t>(s_lastNotification));
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(1, s_notificationCount);

  rtcSync(2026, 1, 8, 15, 42, 0);  // четверг 15:42 — WORK_END_1
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(2, s_notificationCount);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(NotificationId::SHIFT_END), static_cast<uint8_t>(s_lastNotification));

  rtcSync(2026, 1, 9, 14, 42, 0);  // пятница 14:42 — слот FRIDAY_END_1
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(3, s_notificationCount);

  rtcSync(2026, 1, 9, 15, 42, 0);  // пятница 15:42 — FRIDAY_END_2 вместо WEn2
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(4, s_notificationCount);

  rtcSync(2026, 1, 9, 16, 42, 0);  // пятница 16:42 — WEn2 молчит (в пт — FEn)
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(4, s_notificationCount);

  rtcSync(2026, 1, 10, 19, 30, 0);  // суббота 19:30 — HOLIDAY_END_1
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(5, s_notificationCount);

  rtcSync(2026, 1, 11, 7, 0, 0);  // воскресенье 07:00 — HSt1 выключен по умолчанию
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(5, s_notificationCount);

  rtcSync(2026, 1, 11, 12, 0, 0);  // воскресенье 12:00 — HLu1 выключен по умолчанию
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(5, s_notificationCount);
}

void testShiftUpdateSuppressesEventsInEditor() {
  shiftSetEditorActive(true);
  rtcSync(2026, 1, 5, 7, 0, 0);  // понедельник 07:00
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(0, s_notificationCount);
  shiftSetEditorActive(false);
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(1, s_notificationCount);
}

void testShiftNotificationsMasterSwitchSuppressesAllEvents() {
  shiftSetNotificationsEnabled(false);
  TEST_ASSERT_FALSE(shiftIsNotificationsEnabled());
  rtcSync(2026, 1, 5, 7, 0, 0);  // понедельник 07:00 — WSt1 включён по умолчанию
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(0, s_notificationCount);
  rtcSync(2026, 1, 8, 15, 42, 0);  // четверг 15:42 — WEn1 тоже молчит
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(0, s_notificationCount);

  shiftSetNotificationsEnabled(true);
  rtcSync(2026, 1, 8, 15, 42, 0);  // та же минута после включения — срабатывает
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(1, s_notificationCount);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(NotificationId::SHIFT_END), static_cast<uint8_t>(s_lastNotification));
}
// NOLINTEND(cppcoreguidelines-avoid-do-while)
