#include "test_support.h"

// Unity assertion macros expand to do-while statements by design.
// NOLINTBEGIN(cppcoreguidelines-avoid-do-while)
void testSettingsExposeDefaultsRangesStepsBiasAndInvalidIndices() {
  TEST_ASSERT_TRUE(settingsIsReady());
  TEST_ASSERT_TRUE(settingsIsDefined(23));
  TEST_ASSERT_TRUE(settingsIsDefined(24));
  TEST_ASSERT_TRUE(settingsIsDefined(25));
  TEST_ASSERT_TRUE(settingsIsDefined(26));
  TEST_ASSERT_FALSE(settingsIsDefined(27));
  TEST_ASSERT_FALSE(settingsIsStored(1));
  TEST_ASSERT_FALSE(settingsIsStored(25));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SOUND_DEF, settingsGetValue(1));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_DEF, settingsGetValue(17));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_RAIN_DEF, settingsGetValue(23));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_ZAM_DEF, settingsGetValue(24));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SHIFTNOTIF_DEF, settingsGetValue(25));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DAILY_EXTREMES_DEF, settingsGetValue(26));
  TEST_ASSERT_EQUAL_UINT16(1, settingsGetStep(1));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_STEP, settingsGetStep(17));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_LIGHT_STEP, settingsGetStep(4));
  TEST_ASSERT_EQUAL_UINT16(1, settingsGetStep(255));
  TEST_ASSERT_EQUAL_INT16(SETTINGS_TIMEZONE_BIAS, settingsGetValueBias(15));
  TEST_ASSERT_EQUAL_INT16(SETTINGS_DHTCOMP_BIAS, settingsGetValueBias(17));
  TEST_ASSERT_EQUAL_INT16(0, settingsGetValueBias(23));
  TEST_ASSERT_EQUAL_INT16(0, settingsGetValueBias(24));
  TEST_ASSERT_EQUAL_UINT8(1, settingsGetDecimals(17));
  TEST_ASSERT_EQUAL_UINT8(0, settingsGetDecimals(15));
  TEST_ASSERT_EQUAL_UINT8(0, settingsGetDecimals(255));
  TEST_ASSERT_FALSE(settingsIsTime(1));
  TEST_ASSERT_FALSE(settingsIsTime(255));

  uint16_t minValue = 0;
  uint16_t maxValue = 0;
  settingsGetRange(15, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_TIMEZONE_MIN, minValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_TIMEZONE_MAX, maxValue);
  settingsGetRange(17, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_MIN, minValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_MAX, maxValue);
  settingsGetRange(23, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_RAIN_MIN, minValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_RAIN_MAX, maxValue);
  settingsGetRange(24, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_ZAM_MIN, minValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_ZAM_MAX, maxValue);
  settingsGetRange(25, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SHIFTNOTIF_MIN, minValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SHIFTNOTIF_MAX, maxValue);
  settingsGetRange(26, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DAILY_EXTREMES_MIN, minValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DAILY_EXTREMES_MAX, maxValue);
  settingsGetRange(255, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(0, minValue);
  TEST_ASSERT_EQUAL_UINT16(0, maxValue);
}

void testSettingsSetValueClampsValuesAndIgnoresUndefinedParam() {
  settingsSetValue(15, 0);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_TIMEZONE_MIN, settingsGetValue(15));
  settingsSetValue(15, 100);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_TIMEZONE_MAX, settingsGetValue(15));
  settingsSetValue(17, 255);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_MAX, settingsGetValue(17));
  settingsSetValue(23, 7);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_RAIN_MAX, settingsGetValue(23));
  settingsSetValue(24, 7);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_ZAM_MAX, settingsGetValue(24));
  settingsSetValue(25, 7);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SHIFTNOTIF_MAX, settingsGetValue(25));
  settingsSetValue(26, 1);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DAILY_EXTREMES_MIN, settingsGetValue(26));
  settingsSetValue(26, 255);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DAILY_EXTREMES_MAX, settingsGetValue(26));
  TEST_ASSERT_EQUAL_UINT16(0, settingsGetValue(27));
}

void testSettingsParamsStaySequentialWithoutMigratingPr17() {
  TEST_ASSERT_EQUAL_UINT16(AT24_CAPACITY_BYTES - ALARM_EEPROM_SLOT_SIZE, ALARM_EEPROM_ADDR);
  TEST_ASSERT_EQUAL_UINT16(ALARM_EEPROM_ADDR - SHIFT_EEPROM_SLOT_SIZE, SHIFT_EEPROM_ADDR);
  TEST_ASSERT_EQUAL_UINT16(AT24_CAPACITY_BYTES, ALARM_EEPROM_ADDR + ALARM_EEPROM_SLOT_SIZE);
  TEST_ASSERT_TRUE(SETTINGS_PARAMS_TOTAL * SETTINGS_SLOT_SIZE <= SHIFT_EEPROM_ADDR);

  s_eeprom[ALARM_EEPROM_ADDR] = 0xA5;
  s_eeprom[SHIFT_EEPROM_ADDR] = 0x5A;
  settingsSetValue(17, SETTINGS_DHTCOMP_MAX);
  TEST_ASSERT_TRUE(settingsSaveParam(17));
  initSettings();

  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_MAX, settingsGetValue(17));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_BMP_DEF, settingsGetValue(18));
  TEST_ASSERT_FALSE(settingsIsStored(18));

  settingsSetValue(18, 5);
  TEST_ASSERT_TRUE(settingsSaveParam(18));
  // clang-tidy: умножение в int неявно расширяется до ptrdiff_t в индексе
  // 64-битного массива на хосте — считаем адрес в ptrdiff_t явно.
  TEST_ASSERT_NOT_EQUAL(0xFF, s_eeprom[static_cast<ptrdiff_t>(18) * SETTINGS_SLOT_SIZE]);
  TEST_ASSERT_EQUAL_UINT8(0xA5, s_eeprom[ALARM_EEPROM_ADDR]);
  TEST_ASSERT_EQUAL_UINT8(0x5A, s_eeprom[SHIFT_EEPROM_ADDR]);
  initSettings();
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_MAX, settingsGetValue(17));
  TEST_ASSERT_EQUAL_UINT16(5, settingsGetValue(18));
  TEST_ASSERT_TRUE(settingsIsStored(18));
}

void testSettingsSaveReloadAndRejectsCorruptCrc() {
  settingsSetValue(1, 0);
  TEST_ASSERT_TRUE(settingsSaveParam(1));
  TEST_ASSERT_TRUE(settingsIsStored(1));
  initSettings();
  TEST_ASSERT_EQUAL_UINT16(0, settingsGetValue(1));
  TEST_ASSERT_TRUE(settingsIsStored(1));

  s_eeprom[SETTINGS_SLOT_SIZE + SETTINGS_SLOT_SIZE - 1] ^= 0x01;
  initSettings();
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SOUND_DEF, settingsGetValue(1));
  TEST_ASSERT_FALSE(settingsIsStored(1));
}

void testSettingsSaveRejectsUnavailableAndOutOfRangeParams() {
  s_at24Ready = false;
  initSettings();
  TEST_ASSERT_FALSE(settingsIsReady());
  TEST_ASSERT_FALSE(settingsSaveParam(1));
  TEST_ASSERT_FALSE(settingsSaveParam(255));
}

void testSettingsRetriesEepromAndAppliesLoadedValues() {
  settingsSetValue(1, 0);
  TEST_ASSERT_TRUE(settingsSaveParam(1));

  s_at24Ready = false;
  initSettings();
  TEST_ASSERT_FALSE(settingsIsReady());
  s_nowMs = AT24_RETRY_MS - 1;
  updateSettings();
  TEST_ASSERT_FALSE(settingsIsReady());

  s_at24Ready = true;
  s_nowMs++;
  updateSettings();
  TEST_ASSERT_TRUE(settingsIsReady());
  TEST_ASSERT_EQUAL_UINT16(0, settingsGetValue(1));
  TEST_ASSERT_FALSE(s_fakeBuzzerEnabled);
}

void testSettingsRetriesEepromAcrossMillisWrap() {
  settingsSetValue(1, 0);
  TEST_ASSERT_TRUE(settingsSaveParam(1));

  s_at24Ready = false;
  s_nowMs = UINT32_MAX - (AT24_RETRY_MS / 2U);
  initSettings();
  TEST_ASSERT_FALSE(settingsIsReady());
  const uint32_t retryAt = s_nowMs + AT24_RETRY_MS;

  s_at24Ready = true;
  s_nowMs = retryAt - 1U;
  updateSettings();
  TEST_ASSERT_FALSE(settingsIsReady());

  s_nowMs++;
  updateSettings();
  TEST_ASSERT_TRUE(settingsIsReady());
  TEST_ASSERT_EQUAL_UINT16(0, settingsGetValue(1));
}

void testSettingsResetDefaultsWritesAllStorableParams() {
  settingsSetValue(1, 0);
  TEST_ASSERT_TRUE(settingsResetDefaults());
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SOUND_DEF, settingsGetValue(1));
  TEST_ASSERT_FALSE(settingsIsStored(0));
  for (uint8_t param = 1; param <= 26; ++param) {
    TEST_ASSERT_TRUE(settingsIsStored(param));
  }
  initSettings();
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SOUND_DEF, settingsGetValue(1));
}

void testSettingsApplyAllDispatchesConfiguredValuesToConsumers() {
  settingsSetValue(1, 0);
  settingsSetValue(2, 5);
  settingsSetValue(3, 6);
  settingsSetValue(4, 200);
  settingsSetValue(5, 20);
  settingsSetValue(6, 100);
  settingsSetValue(7, 900);
  settingsSetValue(8, 120);
  settingsSetValue(9, 80);
  settingsSetValue(10, 30);
  settingsSetValue(11, 12);
  settingsSetValue(12, 4);
  settingsSetValue(13, 9);
  settingsSetValue(14, 7);
  settingsSetValue(15, 0);
  settingsSetValue(16, 11);
  settingsSetValue(17, SETTINGS_DHTCOMP_BIAS + 20);  // Pr17: +2,0 °C
  settingsSetValue(18, 12);
  settingsSetValue(19, 8);
  settingsSetValue(20, 6);
  settingsSetValue(21, 0);
  settingsSetValue(22, 5);
  settingsSetValue(23, 0);
  settingsSetValue(24, 1);
  settingsSetValue(25, 0);
  settingsSetValue(26, 7);
  settingsApplyAll();

  TEST_ASSERT_FALSE(s_fakeBuzzerEnabled);
  TEST_ASSERT_EQUAL_UINT8(5, s_appliedPrimaryAnim);
  TEST_ASSERT_EQUAL_UINT8(6, s_appliedSecondaryAnim);
  TEST_ASSERT_EQUAL_UINT8(120, s_appliedDotsBlink);
  TEST_ASSERT_EQUAL_UINT8(80, s_appliedDotsForce);
  TEST_ASSERT_EQUAL_UINT8(30, s_appliedDotsNight);
  TEST_ASSERT_EQUAL_UINT8(12, s_appliedDayBright);
  TEST_ASSERT_EQUAL_UINT8(4, s_appliedNightBright);
  TEST_ASSERT_EQUAL_UINT8(9, s_appliedRotatePeriod);
  TEST_ASSERT_EQUAL_UINT8(11, s_appliedDhtPeriod);
  TEST_ASSERT_EQUAL_INT16(20, s_appliedDhtCompT);
  TEST_ASSERT_EQUAL_UINT8(12, s_appliedBmpPeriod);
  TEST_ASSERT_EQUAL_UINT8(8, s_appliedDateDuration);
  TEST_ASSERT_EQUAL_UINT8(6, s_appliedAlarmDuration);
  TEST_ASSERT_FALSE(s_appliedDateAuto);
  TEST_ASSERT_EQUAL_UINT8(5, s_appliedDateAutoDuration);
  TEST_ASSERT_FALSE(s_appliedRainForecastEnabled);
  TEST_ASSERT_TRUE(s_appliedZambrettiForecastEnabled);
  TEST_ASSERT_FALSE(shiftIsNotificationsEnabled());  // Pr24=0 дошёл до модуля shift

  initLightSensor();
  sampleLightSensor(100);
  TEST_ASSERT_EQUAL_UINT8(200, getLightSensorBrightness());
  initLightSensor();
  sampleLightSensor(900);
  TEST_ASSERT_TRUE(isLightSensorDark());
  TEST_ASSERT_EQUAL_UINT8(20, getLightSensorBrightness());

  // Pr15=0 (UTC−12) дошёл до реального драйвера: чип 12:00 → 00:00 на табло
  rtcSync(2026, 1, 5, 12, 0, 0);
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetHour());
  TEST_ASSERT_EQUAL_UINT8(5, ds3231GetDay());
}
// NOLINTEND(cppcoreguidelines-avoid-do-while)
