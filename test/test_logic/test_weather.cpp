#include "test_support.h"

// Unity assertion macros expand to do-while statements by design.
// NOLINTBEGIN(cppcoreguidelines-avoid-do-while)
static void runZambrettiScenario(uint8_t month, int16_t pressureStepPa, bool rtcReady) {
  s_fakeBmpPressureSampleId = 0;
  s_fakeBmpPressureValid = true;
  Wire.testSetBusFault(!rtcReady);  // недоступный RTC имитируется отказом шины
  if (rtcReady) {
    rtcSync(2026, month, 1, 12, 0, 0);  // месяц сезона; день и время не важны
  } else {
    s_nowMs += DS3231_SYNC_PERIOD_S * 1000UL;
    updateDs3231();  // шина неисправна — драйвер остаётся недоступным
  }
  initWeatherForecast();

  const int32_t transitionLag =
      static_cast<int32_t>(pressureStepPa) * (WEATHER_FORECAST_AVERAGE_COUNT - 1) / WEATHER_FORECAST_AVERAGE_COUNT;
  const int32_t sourceEndPressure = 100702L + transitionLag;
  const int32_t firstPressure =
      sourceEndPressure - (static_cast<int32_t>(pressureStepPa) * (WEATHER_FORECAST_HISTORY_COUNT - 1));
  for (uint8_t point = 0; point < WEATHER_FORECAST_HISTORY_COUNT; ++point) {
    if (point > 0) {
      s_nowMs += WEATHER_FORECAST_SAMPLE_INTERVAL_MS;
    }
    const uint32_t pressure = static_cast<uint32_t>(firstPressure + (static_cast<int32_t>(pressureStepPa * point)));
    for (uint8_t sample = 0; sample < WEATHER_FORECAST_AVERAGE_COUNT; ++sample) {
      s_fakeBmpPressurePa = pressure;
      ++s_fakeBmpPressureSampleId;
      updateWeatherForecast();
    }
  }
}

void testWeatherForecastWaitsForTenFreshSamplesAndAveragesAnOutlier() {
  for (uint8_t index = 0; index < WEATHER_FORECAST_AVERAGE_COUNT - 1; ++index) {
    s_fakeBmpPressurePa = 100000;
    s_fakeBmpPressureValid = true;
    ++s_fakeBmpPressureSampleId;
    updateWeatherForecast();
  }
  TEST_ASSERT_TRUE(s_displayRainError);
  TEST_ASSERT_TRUE(s_displayZambrettiError);
  TEST_ASSERT_EQUAL_INT8(-1, weatherForecastGetZambrettiPercent());

  s_fakeBmpPressurePa = 100100;
  ++s_fakeBmpPressureSampleId;
  updateWeatherForecast();
  TEST_ASSERT_TRUE(s_displayRainError);
  TEST_ASSERT_EQUAL_INT16(0, s_displayRainValue);

  for (uint8_t point = 1; point < WEATHER_FORECAST_HISTORY_COUNT; ++point) {
    s_nowMs += WEATHER_FORECAST_SAMPLE_INTERVAL_MS;
    ++s_fakeBmpPressureSampleId;
    for (uint8_t index = 0; index < WEATHER_FORECAST_AVERAGE_COUNT; ++index) {
      s_fakeBmpPressurePa = 100000;
      if (index != 0) {
        ++s_fakeBmpPressureSampleId;
      }
      updateWeatherForecast();
    }
    TEST_ASSERT_EQUAL(point < WEATHER_FORECAST_HISTORY_COUNT - 1, s_displayRainError);
  }
  TEST_ASSERT_FALSE(s_displayRainError);
  TEST_ASSERT_FALSE(s_displayZambrettiError);
  TEST_ASSERT_EQUAL_INT16(1, s_displayRainValue);
  TEST_ASSERT_EQUAL_INT8(s_displayZambrettiValue, weatherForecastGetZambrettiPercent());
}

void testWeatherForecastZambrettiUsesSeaLevelPressureSeasonAndRtcFallback() {
  runZambrettiScenario(1, -20, true);            // январь: падение, без сезонной поправки
  TEST_ASSERT_EQUAL_UINT8(1, ds3231GetMonth());  // сценарный месяц дошёл до Замбретти через реальный драйвер
  TEST_ASSERT_EQUAL_INT8(56, weatherForecastGetZambrettiPercent());

  runZambrettiScenario(7, -20, true);  // июль: падение с летней поправкой −3,2 гПа
  TEST_ASSERT_EQUAL_INT8(68, weatherForecastGetZambrettiPercent());

  runZambrettiScenario(1, 20, true);  // январь: рост, без сезонной поправки
  TEST_ASSERT_EQUAL_INT8(20, weatherForecastGetZambrettiPercent());

  runZambrettiScenario(7, 20, true);  // июль: рост с летней поправкой +3,2 гПа
  TEST_ASSERT_EQUAL_INT8(8, weatherForecastGetZambrettiPercent());

  runZambrettiScenario(1, 0, true);  // стационарно: поправка не применяется
  TEST_ASSERT_EQUAL_INT8(40, weatherForecastGetZambrettiPercent());

  runZambrettiScenario(7, 0, true);
  TEST_ASSERT_EQUAL_INT8(40, weatherForecastGetZambrettiPercent());

  runZambrettiScenario(7, -20, false);  // RTC недоступен: месяц 0 — как зимняя ветка
  TEST_ASSERT_EQUAL_INT8(56, weatherForecastGetZambrettiPercent());

  s_fakeBmpPressureValid = false;
  updateWeatherForecast();
  TEST_ASSERT_TRUE(s_displayRainError);
  TEST_ASSERT_TRUE(s_displayZambrettiError);
  TEST_ASSERT_EQUAL_INT8(-1, weatherForecastGetZambrettiPercent());
}

void testWeatherForecastPr22DisablesRainWithoutDisablingZambretti() {
  runZambrettiScenario(1, 0, true);
  TEST_ASSERT_FALSE(s_displayZambrettiError);

  weatherForecastSetEnabled(false);
  TEST_ASSERT_FALSE(s_appliedRainForecastEnabled);
  TEST_ASSERT_TRUE(s_appliedZambrettiForecastEnabled);
  TEST_ASSERT_FALSE(s_displayZambrettiError);
  TEST_ASSERT_EQUAL_INT8(40, weatherForecastGetZambrettiPercent());
  s_fakeBmpPressureValid = true;
  for (uint8_t index = 0; index < WEATHER_FORECAST_AVERAGE_COUNT; ++index) {
    ++s_fakeBmpPressureSampleId;
    updateWeatherForecast();
  }
  TEST_ASSERT_FALSE(s_displayRainError);

  weatherForecastSetEnabled(true);
  TEST_ASSERT_TRUE(s_appliedRainForecastEnabled);
  updateWeatherForecast();
  TEST_ASSERT_FALSE(s_displayRainError);
  TEST_ASSERT_FALSE(s_displayZambrettiError);
}

void testWeatherForecastPr23DisablesOnlyZambretti() {
  runZambrettiScenario(1, 0, true);
  weatherForecastSetZambrettiEnabled(false);
  TEST_ASSERT_TRUE(s_appliedRainForecastEnabled);
  TEST_ASSERT_FALSE(s_appliedZambrettiForecastEnabled);
  TEST_ASSERT_FALSE(s_displayRainError);

  weatherForecastSetZambrettiEnabled(true);
  TEST_ASSERT_TRUE(s_appliedZambrettiForecastEnabled);
  TEST_ASSERT_EQUAL_INT8(40, weatherForecastGetZambrettiPercent());

  weatherForecastSetEnabled(false);
  weatherForecastSetZambrettiEnabled(false);
  TEST_ASSERT_EQUAL_INT8(-1, weatherForecastGetZambrettiPercent());
  weatherForecastSetZambrettiEnabled(true);
  updateWeatherForecast();
  TEST_ASSERT_TRUE(s_displayRainError);
  TEST_ASSERT_TRUE(s_displayZambrettiError);
}
// NOLINTEND(cppcoreguidelines-avoid-do-while)
