#include "test_support.h"

// Unity assertion macros expand to do-while statements by design.
// NOLINTBEGIN(cppcoreguidelines-avoid-do-while)
void testLightSensorWaitsForCompleteAveragingCycle() {
  updateLightSensor();
  TEST_ASSERT_FALSE(isLightSensorValid());
  s_nowMs = LIGHT_SENSOR_UPDATE_MS - 1;
  updateLightSensor();
  TEST_ASSERT_FALSE(isLightSensorValid());

  sampleLightSensor(120);
  TEST_ASSERT_TRUE(isLightSensorValid());
  TEST_ASSERT_EQUAL_UINT16(120, getLightSensorLevel());
}

void testLightSensorMapsBrightIntermediateAndDarkLevels() {
  sampleLightSensor(LIGHT_SENSOR_ADC_BRIGHT);
  TEST_ASSERT_EQUAL_UINT8(LIGHT_SENSOR_BRIGHT_MAX, getLightSensorBrightness());
  TEST_ASSERT_FALSE(isLightSensorDark());

  initLightSensor();
  sampleLightSensor((LIGHT_SENSOR_ADC_BRIGHT + LIGHT_SENSOR_ADC_DARK) / 2);
  TEST_ASSERT_EQUAL_UINT8(133, getLightSensorBrightness());
  TEST_ASSERT_FALSE(isLightSensorDark());

  initLightSensor();
  sampleLightSensor(LIGHT_SENSOR_ADC_DARK);
  TEST_ASSERT_TRUE(isLightSensorDark());
  TEST_ASSERT_EQUAL_UINT8(LIGHT_SENSOR_BRIGHT_MIN, getLightSensorBrightness());
}

void testLightSensorUsesDarkHysteresisAtExitThreshold() {
  completeLightCycleAt(LIGHT_SENSOR_ADC_DARK, LIGHT_SENSOR_UPDATE_MS);
  TEST_ASSERT_TRUE(isLightSensorDark());

  completeLightCycleAt(LIGHT_SENSOR_ADC_DARK - LIGHT_SENSOR_HYST_LEVEL,
                       static_cast<uint32_t>(2 * LIGHT_SENSOR_UPDATE_MS));
  TEST_ASSERT_TRUE(isLightSensorDark());

  completeLightCycleAt(LIGHT_SENSOR_ADC_DARK - LIGHT_SENSOR_HYST_LEVEL - 1,
                       static_cast<uint32_t>(3 * LIGHT_SENSOR_UPDATE_MS));
  TEST_ASSERT_FALSE(isLightSensorDark());
}

void testLightSensorCalibrationMaintainsValidRanges() {
  lightSensorSetBrightMin(200);
  lightSensorSetBrightMax(100);
  lightSensorSetAdcBright(UINT16_MAX);
  lightSensorSetAdcDark(0);
  initLightSensor();
  sampleLightSensor(LIGHT_SENSOR_ADC_MAX);

  TEST_ASSERT_EQUAL_UINT8(200, getLightSensorBrightness());
  TEST_ASSERT_TRUE(isLightSensorDark());
}

void testAutoBrightRequiresValidStableDarknessAndCancelsReversal() {
  autoBrightSetDelay(0);
  completeLightCycleAt(900, LIGHT_SENSOR_UPDATE_MS);
  updateAutoBright();
  TEST_ASSERT_FALSE(isAutoBrightNight());

  s_nowMs += 999;
  updateAutoBright();
  TEST_ASSERT_FALSE(isAutoBrightNight());
  s_nowMs++;
  updateAutoBright();
  TEST_ASSERT_TRUE(isAutoBrightNight());
  TEST_ASSERT_TRUE(s_nightDim);
  TEST_ASSERT_TRUE(s_dotsNightDim);

  completeLightCycleAt(40, s_nowMs + LIGHT_SENSOR_UPDATE_MS);
  updateAutoBright();
  TEST_ASSERT_TRUE(isAutoBrightNight());

  s_nowMs += 500;
  completeLightCycleAt(900, s_nowMs + LIGHT_SENSOR_UPDATE_MS);
  updateAutoBright();

  completeLightCycleAt(40, s_nowMs + LIGHT_SENSOR_UPDATE_MS);
  updateAutoBright();
  s_nowMs += 999;
  updateAutoBright();
  TEST_ASSERT_TRUE(isAutoBrightNight());
  s_nowMs++;
  updateAutoBright();
  TEST_ASSERT_FALSE(isAutoBrightNight());
  TEST_ASSERT_FALSE(s_nightDim);
  TEST_ASSERT_FALSE(s_dotsNightDim);
}

void testAutoBrightConfirmsDarknessAcrossMillisWrap() {
  autoBrightSetDelay(1);
  const uint32_t sampleTailMs = static_cast<uint32_t>(LIGHT_SENSOR_SAMPLE_COUNT - 1U) * LIGHT_SENSOR_SAMPLE_PAUSE_MS;
  completeLightCycleAt(900, static_cast<uint32_t>(UINT32_MAX - 500U - sampleTailMs));
  TEST_ASSERT_TRUE(isLightSensorValid());

  updateAutoBright();
  TEST_ASSERT_FALSE(isAutoBrightNight());
  s_nowMs = 499U;
  updateAutoBright();
  TEST_ASSERT_TRUE(isAutoBrightNight());
  TEST_ASSERT_TRUE(s_nightDim);
  TEST_ASSERT_TRUE(s_dotsNightDim);

  completeLightCycleAt(40, s_nowMs + LIGHT_SENSOR_UPDATE_MS);
  updateAutoBright();
  s_nowMs += 1000U;
  updateAutoBright();
  TEST_ASSERT_FALSE(isAutoBrightNight());
}
// NOLINTEND(cppcoreguidelines-avoid-do-while)
