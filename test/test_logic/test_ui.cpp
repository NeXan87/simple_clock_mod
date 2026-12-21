#include "test_support.h"

// Unity assertion macros expand to do-while statements by design.
// NOLINTBEGIN(cppcoreguidelines-avoid-do-while)
static void singleClickUp() {
  const uint8_t upIndex = static_cast<uint8_t>(ButtonId::UP);
  s_multiClick[upIndex][1] = true;
  updateDailyExtremes();
  s_multiClick[upIndex][1] = false;
}

void testNumViewFormatsFourDigitsAndPairs() {
  numViewShow(0);
  TEST_ASSERT_EQUAL_STRING("0000", s_primaryOverride);
  numViewShow(705);
  TEST_ASSERT_EQUAL_STRING("0705", s_primaryOverride);
  numViewShow(9999);
  TEST_ASSERT_EQUAL_STRING("9999", s_primaryOverride);
  numViewShowPair(5, 12);
  TEST_ASSERT_EQUAL_STRING("0512", s_primaryOverride);
}

void testDailyExtremesShowsFourFramesAndReturnsToClock() {
  rtcSync(2026, 1, 5, 12, 0, 0);
  dailyExtremesObserve(260, 450);
  dailyExtremesObserve(190, 550);
  singleClickUp();
  TEST_ASSERT_TRUE(isDailyExtremesActive());
  TEST_ASSERT_EQUAL_STRING("HI26", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("tEMP", s_secondaryText);
  TEST_ASSERT_FALSE(s_dotsBlinking);

  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("LO19", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("tEMP", s_secondaryText);

  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("HI55", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("HUMI", s_secondaryText);

  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("LO45", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("HUMI", s_secondaryText);

  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  TEST_ASSERT_FALSE(isDailyExtremesActive());
  TEST_ASSERT_EQUAL_STRING("", s_primaryOverride);
  TEST_ASSERT_TRUE(s_dotsBlinking);
}

void testDailyExtremesIgnoresAllButtonsDuringShow() {
  rtcSync(2026, 1, 5, 12, 0, 0);
  dailyExtremesObserve(260, 450);
  singleClickUp();
  TEST_ASSERT_TRUE(isDailyExtremesActive());

  for (uint8_t i = 0; i < 3; ++i) {
    s_buttonPressed[i] = true;
    s_buttonClick[i] = true;
    s_buttonHeld[i] = true;
    s_buttonStep[i] = true;
    s_multiClick[i][1] = true;
  }
  updateDailyExtremes();
  TEST_ASSERT_TRUE(isDailyExtremesActive());

  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("LO26", s_primaryOverride);
}

void testDailyExtremesIsNotEnteredOverOtherDisplayModes() {
  rtcSync(2026, 1, 5, 12, 0, 0);
  dailyExtremesObserve(260, 450);
  s_alarmViewActive = true;
  singleClickUp();
  TEST_ASSERT_FALSE(isDailyExtremesActive());
  TEST_ASSERT_EQUAL_STRING("", s_primaryOverride);
  s_alarmViewActive = false;

  singleClickUp();
  TEST_ASSERT_TRUE(isDailyExtremesActive());
}

void testDailyExtremesClampsHumidityToTwoDisplayedDigits() {
  rtcSync(2026, 1, 5, 12, 0, 0);
  dailyExtremesObserve(260, 1000);
  singleClickUp();

  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("HI99", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("HUMI", s_secondaryText);
}

void testDailyExtremesIgnoresTemperaturesBelowOperatingRange() {
  rtcSync(2026, 1, 6, 12, 0, 0);
  dailyExtremesObserve(-50, 450);
  singleClickUp();
  TEST_ASSERT_FALSE(isDailyExtremesActive());

  dailyExtremesObserve(0, 450);
  singleClickUp();
  TEST_ASSERT_TRUE(isDailyExtremesActive());
  TEST_ASSERT_EQUAL_STRING("HI00", s_primaryOverride);
}

void testDailyExtremesRequiresSamplesAndResetsAtMidnight() {
  rtcSync(2026, 1, 5, 23, 59, 59);
  s_multiClick[static_cast<uint8_t>(ButtonId::UP)][1] = true;
  updateDailyExtremes();
  TEST_ASSERT_FALSE(isDailyExtremesActive());

  dailyExtremesObserve(260, 450);
  rtcSync(2026, 1, 6, 0, 0, 0);
  updateDailyExtremes();
  singleClickUp();
  TEST_ASSERT_FALSE(isDailyExtremesActive());

  dailyExtremesObserve(210, 500);
  singleClickUp();
  updateDailyExtremes();
  TEST_ASSERT_TRUE(isDailyExtremesActive());
  TEST_ASSERT_EQUAL_STRING("HI21", s_primaryOverride);
}

void testDailyExtremesFrameDurationClampsAndApplies() {
  rtcSync(2026, 1, 5, 12, 0, 0);
  dailyExtremesObserve(260, 450);
  dailyExtremesSetFrameDuration(1);
  singleClickUp();
  TEST_ASSERT_TRUE(isDailyExtremesActive());
  s_nowMs += (SETTINGS_DAILY_EXTREMES_MIN * 1000U) - 1U;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("HI26", s_primaryOverride);
  s_nowMs++;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("LO26", s_primaryOverride);

  initDailyExtremes();
  dailyExtremesSetFrameDuration(255);
  dailyExtremesObserve(260, 450);
  singleClickUp();
  s_nowMs += (SETTINGS_DAILY_EXTREMES_MAX * 1000U) - 1U;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("HI26", s_primaryOverride);
  s_nowMs++;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("LO26", s_primaryOverride);
}

void testEditViewAppliesBlinkDotsAndDecimalPointByField() {
  editViewApply(EditField::HOURS);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DisplayBlink::HOURS), static_cast<uint8_t>(s_displayBlink));
  TEST_ASSERT_TRUE(s_dotsForceOn);
  TEST_ASSERT_EQUAL_UINT8(EDIT_VIEW_NONE_DP_MASK, s_primaryDp);

  editViewApply(EditField::MINUTES);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DisplayBlink::MINUTES), static_cast<uint8_t>(s_displayBlink));
  TEST_ASSERT_TRUE(s_dotsForceOn);

  editViewApply(EditField::DAY);
  TEST_ASSERT_FALSE(s_dotsForceOn);
  TEST_ASSERT_EQUAL_UINT8(EDIT_VIEW_DATE_DP_MASK, s_primaryDp);

  editViewApply(EditField::MONTH);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DisplayBlink::MINUTES), static_cast<uint8_t>(s_displayBlink));
  TEST_ASSERT_EQUAL_UINT8(EDIT_VIEW_DATE_DP_MASK, s_primaryDp);

  editViewApply(EditField::YEAR);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DisplayBlink::ALL), static_cast<uint8_t>(s_displayBlink));
  TEST_ASSERT_FALSE(s_dotsForceOn);
  TEST_ASSERT_EQUAL_UINT8(EDIT_VIEW_NONE_DP_MASK, s_primaryDp);
}

void testTimeSetStartLoadsRtcAndPreventsDuplicateEntry() {
  rtcSync(2024, 1, 31, 12, 34, 0);

  timeSetStart();
  TEST_ASSERT_TRUE(isTimeSetActive());
  TEST_ASSERT_EQUAL_STRING("1234", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("tIME", s_secondaryText);
  TEST_ASSERT_TRUE(s_dotsForceOn);

  timeSetStart();
  TEST_ASSERT_EQUAL_STRING("1234", s_primaryOverride);
}

void testTimeSetClampsLeapDayWhenChangingMonthAndYearThenSaves() {
  rtcSync(2024, 1, 31, 23, 59, 0);
  timeSetStart();

  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  TEST_ASSERT_EQUAL_STRING("0059", s_primaryOverride);

  for (uint8_t i = 0; i < 3; ++i) {
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = true;
    updateTimeSet();
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = false;
  }
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  TEST_ASSERT_EQUAL_STRING("2902", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("dAtE", s_secondaryText);

  s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = false;
  TEST_ASSERT_EQUAL_STRING("2024", s_primaryOverride);
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  TEST_ASSERT_EQUAL_STRING("2025", s_primaryOverride);

  s_buttonHeld[static_cast<uint8_t>(ButtonId::SELECT)] = true;
  updateTimeSet();
  TEST_ASSERT_FALSE(isTimeSetActive());
  TEST_ASSERT_EQUAL_UINT8(2, Wire.testGetWriteCount());   // записаны и время, и дата
  TEST_ASSERT_EQUAL_UINT8(0, rtcRegValue(0));             // секунды
  TEST_ASSERT_EQUAL_UINT8(59, rtcRegValue(1));            // минуты
  TEST_ASSERT_EQUAL_UINT8(0, rtcRegValue(2));             // часы
  TEST_ASSERT_EQUAL_UINT8(28, rtcRegValue(4));            // день
  TEST_ASSERT_EQUAL_UINT8(2, rtcRegValue(5));             // месяц
  TEST_ASSERT_EQUAL_UINT16(2025, 2000 + rtcRegValue(6));  // год
  TEST_ASSERT_EQUAL_UINT8(1, s_notificationCount);
}

void testTimeSetWrapsYearRangeAndRecognizesYear2000AsLeap() {
  rtcSync(2000, 2, 29, 0, 0, 0);
  timeSetStart();

  for (uint8_t i = 0; i < 4; ++i) {
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = true;
    updateTimeSet();
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = false;
  }
  TEST_ASSERT_EQUAL_STRING("2000", s_primaryOverride);

  s_buttonClick[static_cast<uint8_t>(ButtonId::DOWN)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::DOWN)] = false;
  TEST_ASSERT_EQUAL_STRING("2099", s_primaryOverride);

  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  TEST_ASSERT_EQUAL_STRING("2000", s_primaryOverride);

  for (uint8_t i = 0; i < 3; ++i) {
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = true;
    updateTimeSet();
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = false;
  }
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  TEST_ASSERT_EQUAL_STRING("2902", s_primaryOverride);

  s_buttonHeld[static_cast<uint8_t>(ButtonId::SELECT)] = true;
  updateTimeSet();
  TEST_ASSERT_EQUAL_UINT8(1, Wire.testGetWriteCount());  // время нетронуто, дата записана
  TEST_ASSERT_EQUAL_UINT8(29, rtcRegValue(4));
  TEST_ASSERT_EQUAL_UINT8(2, rtcRegValue(5));
  TEST_ASSERT_EQUAL_UINT16(2000, 2000 + rtcRegValue(6));
}

void testTimeSetSavesDateWithoutRewritingTime() {
  rtcSync(2026, 1, 31, 10, 20, 37);
  timeSetStart();

  for (uint8_t i = 0; i < 2; ++i) {
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = true;
    updateTimeSet();
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = false;
  }
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  TEST_ASSERT_EQUAL_STRING("0101", s_primaryOverride);

  s_buttonHeld[static_cast<uint8_t>(ButtonId::SELECT)] = true;
  updateTimeSet();
  TEST_ASSERT_EQUAL_UINT8(1, Wire.testGetWriteCount());  // только дата
  TEST_ASSERT_EQUAL_UINT8(10, rtcRegValue(2));           // время не перезаписано
  TEST_ASSERT_EQUAL_UINT8(20, rtcRegValue(1));
  TEST_ASSERT_EQUAL_UINT8(37, rtcRegValue(0));
  TEST_ASSERT_EQUAL_UINT8(1, rtcRegValue(4));
  TEST_ASSERT_EQUAL_UINT8(1, rtcRegValue(5));
  TEST_ASSERT_EQUAL_UINT16(2026, 2000 + rtcRegValue(6));
}

void testTimeSetTimeoutDiscardsChangesWithoutWritingRtc() {
  rtcSync(2026, 1, 31, 10, 20, 0);
  timeSetStart();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;

  s_nowMs += TIME_SET_IDLE_MS - 1U;
  updateTimeSet();
  TEST_ASSERT_TRUE(isTimeSetActive());

  s_nowMs++;
  updateTimeSet();

  TEST_ASSERT_FALSE(isTimeSetActive());
  TEST_ASSERT_EQUAL_UINT8(0, Wire.testGetWriteCount());  // ни времени, ни даты
  TEST_ASSERT_EQUAL_UINT8(10, rtcRegValue(2));
  TEST_ASSERT_EQUAL_UINT8(20, rtcRegValue(1));
}
// NOLINTEND(cppcoreguidelines-avoid-do-while)
