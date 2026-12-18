#include "./weather_forecast.h"

#include <Arduino.h>
#include <string.h>

#include "config.h"

#include "drivers/bmp280/bmp280.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/max72xx/max72xx.h"

static bool s_enabled = SETTINGS_WEATHER_DEF != 0;
static bool s_restartPending = false;
static uint32_t s_samples[WEATHER_FORECAST_AVERAGE_COUNT] = {};
static uint32_t s_sampleSum = 0;
static uint8_t s_sampleCount = 0;
static uint8_t s_sampleWriteIdx = 0;
static uint8_t s_lastSampleId = 0;
static uint8_t s_lastForecastSampleId = 0;
static uint32_t s_pressureHistory[WEATHER_FORECAST_HISTORY_COUNT] = {};
static uint8_t s_historyCount = 0;
static uint32_t s_lastTrendMs = 0;
static int8_t s_zambrettiPercent = -1;

static_assert(WEATHER_FORECAST_HISTORY_COUNT == 6, "Least-squares coefficients require six history points");

static const uint8_t ZAMBRETTI_CODES[5][8] = {
    {2, 8, 15, 21, 22, 24, 24, 26},   // падение, зима
    {2, 8, 18, 21, 24, 24, 24, 26},   // падение, лето
    {1, 2, 6, 7, 10, 13, 17, 17},     // рост, зима
    {1, 2, 3, 7, 9, 12, 17, 17},      // рост, лето
    {1, 2, 11, 14, 19, 23, 24, 26}};  // стационарно
static_assert(sizeof(ZAMBRETTI_CODES) <= 64, "Zambretti lookup table must not exceed 64 bytes");

static void resetSamples() {
  s_sampleSum = 0;
  s_sampleCount = 0;
  s_sampleWriteIdx = 0;
}

static void restartTrend() {
  resetSamples();
  s_lastSampleId = bmp280GetPressureSampleId();
  s_lastForecastSampleId = s_lastSampleId;
  s_historyCount = 0;
  s_lastTrendMs = millis();
  s_zambrettiPercent = -1;
  displaySetSecondaryError(SecondaryId::RAIN, true);
  displaySetSecondaryError(SecondaryId::ZAM, true);
}

static uint32_t toSeaLevelPa(uint32_t pressurePa) {
  return pressurePa + ((pressurePa * WEATHER_FORECAST_ALTITUDE_M) / WEATHER_FORECAST_SEA_LEVEL_DIVISOR);
}

static int32_t weightedChange() {
  const int32_t edgeChange = static_cast<int32_t>(s_pressureHistory[5]) - static_cast<int32_t>(s_pressureHistory[0]);
  const int32_t innerChange = static_cast<int32_t>(s_pressureHistory[4]) - static_cast<int32_t>(s_pressureHistory[1]);
  const int32_t centerChange = static_cast<int32_t>(s_pressureHistory[3]) - static_cast<int32_t>(s_pressureHistory[2]);
  return (WEATHER_FORECAST_LS_EDGE_WEIGHT * edgeChange) + (WEATHER_FORECAST_LS_INNER_WEIGHT * innerChange) +
         centerChange;
}

static int16_t calculateRain() {
  const int32_t change = weightedChange();
  const int32_t deltaLimit = static_cast<int32_t>(WEATHER_FORECAST_LS_DELTA_LIMIT);
  if (change >= deltaLimit) {
    return -WEATHER_FORECAST_RAIN_SCALE;
  }
  if (change <= -deltaLimit) {
    return WEATHER_FORECAST_RAIN_SCALE;
  }

  // наклон (взвешенный) → изменение за час: делим на 35 (знаменатель),
  // умножаем на число интервалов в часе
  const int16_t weightedChangeNarrow = static_cast<int16_t>(change);
  const int16_t deltaPa = static_cast<int16_t>(
      (static_cast<int32_t>(weightedChangeNarrow) * static_cast<int32_t>(WEATHER_FORECAST_INTERVALS_PER_H)) /
      WEATHER_FORECAST_LS_DENOMINATOR);
  return static_cast<int16_t>((-deltaPa * WEATHER_FORECAST_RAIN_SCALE) / WEATHER_FORECAST_DELTA_LIMIT_PA);
}

static uint8_t calcZambretti(uint16_t pressureHpa, int8_t trend, uint8_t month) {
  uint8_t pressureBand = 0;
  if (pressureHpa >= 1030) {
    pressureBand = 0;
  } else if (pressureHpa >= 1020) {
    pressureBand = 1;
  } else if (pressureHpa >= 1010) {
    pressureBand = 2;
  } else if (pressureHpa >= 1000) {
    pressureBand = 3;
  } else if (pressureHpa >= 990) {
    pressureBand = 4;
  } else if (pressureHpa >= 980) {
    pressureBand = 5;
  } else if (pressureHpa >= 970) {
    pressureBand = 6;
  } else {
    pressureBand = 7;
  }

  const bool summer = month >= WEATHER_FORECAST_ZAM_SUMMER_START_MONTH &&
                      month <= WEATHER_FORECAST_ZAM_SUMMER_END_MONTH;
  uint8_t tableRow = 4;
  if (trend < 0) {
    tableRow = summer ? 1 : 0;
  } else if (trend > 0) {
    tableRow = summer ? 3 : 2;
  } else {
    tableRow = 4;
  }
  return ZAMBRETTI_CODES[tableRow][pressureBand];
}

static int8_t calculateZambrettiTrend() {
  const int32_t change = weightedChange();
  const int32_t deadband = static_cast<int32_t>(WEATHER_FORECAST_ZAM_LS_DEADBAND);
  if (change <= -deadband) {
    return -1;
  }
  if (change >= deadband) {
    return 1;
  }
  return 0;
}

static void storeTrendPoint(uint32_t averagePressure, uint8_t sampleId, uint32_t now) {
  const uint32_t seaLevelPressure = toSeaLevelPa(averagePressure);
  if (s_historyCount < WEATHER_FORECAST_HISTORY_COUNT) {
    s_pressureHistory[s_historyCount] = seaLevelPressure;
    ++s_historyCount;
  } else {
    memmove(s_pressureHistory, s_pressureHistory + 1,
            (WEATHER_FORECAST_HISTORY_COUNT - 1) * sizeof(s_pressureHistory[0]));
    s_pressureHistory[WEATHER_FORECAST_HISTORY_COUNT - 1] = seaLevelPressure;
  }

  s_lastTrendMs = now;
  s_lastForecastSampleId = sampleId;
  if (s_historyCount == WEATHER_FORECAST_HISTORY_COUNT) {
    displaySetSecondary(SecondaryId::RAIN, calculateRain());
    displaySetSecondaryError(SecondaryId::RAIN, false);
    const uint16_t pressureHpa = static_cast<uint16_t>(s_pressureHistory[WEATHER_FORECAST_HISTORY_COUNT - 1] / 100U);
    const uint8_t month = isDs3231Ok() ? ds3231GetMonth() : 0;
    const uint8_t zambretti = calcZambretti(pressureHpa, calculateZambrettiTrend(), month);
    s_zambrettiPercent = static_cast<int8_t>((zambretti - 1U) * WEATHER_FORECAST_ZAM_PERCENT_STEP);
    displaySetSecondary(SecondaryId::ZAM, s_zambrettiPercent);
    displaySetSecondaryError(SecondaryId::ZAM, false);
  }
}

void initWeatherForecast() {
  resetSamples();
  s_lastSampleId = bmp280GetPressureSampleId();
  s_lastForecastSampleId = s_lastSampleId;
  s_historyCount = 0;
  s_lastTrendMs = millis();
  s_restartPending = false;
  s_zambrettiPercent = -1;
  displaySetSecondaryError(SecondaryId::RAIN, true);
  displaySetSecondaryError(SecondaryId::ZAM, true);
  displaySetRainForecastEnabled(s_enabled);
}

void updateWeatherForecast() {
  if (!s_enabled) {
    return;
  }

  if (s_restartPending) {
    restartTrend();
    s_restartPending = false;
  }

  if (!isBmp280PressureValid()) {
    restartTrend();
    return;
  }

  const uint8_t sampleId = bmp280GetPressureSampleId();
  if (sampleId == s_lastSampleId) {
    return;
  }
  s_lastSampleId = sampleId;
  if (s_sampleCount == WEATHER_FORECAST_AVERAGE_COUNT) {
    s_sampleSum -= s_samples[s_sampleWriteIdx];
  } else {
    ++s_sampleCount;
  }
  s_samples[s_sampleWriteIdx] = bmp280GetPressurePa();
  s_sampleSum += s_samples[s_sampleWriteIdx];
  ++s_sampleWriteIdx;
  if (s_sampleWriteIdx >= WEATHER_FORECAST_AVERAGE_COUNT) {
    s_sampleWriteIdx = 0;
  }

  if (s_sampleCount < WEATHER_FORECAST_AVERAGE_COUNT) {
    return;
  }

  const uint32_t now = millis();
  const uint32_t averagePressure = s_sampleSum / WEATHER_FORECAST_AVERAGE_COUNT;
  if (s_historyCount == 0) {
    storeTrendPoint(averagePressure, sampleId, now);
    return;
  }
  if ((now - s_lastTrendMs) < WEATHER_FORECAST_SAMPLE_INTERVAL_MS || sampleId == s_lastForecastSampleId) {
    return;
  }

  storeTrendPoint(averagePressure, sampleId, now);
}

void weatherForecastSetEnabled(bool enabled) {
  if (s_enabled != enabled) {
    s_enabled = enabled;
    s_restartPending = true;
    s_zambrettiPercent = -1;
    displaySetSecondaryError(SecondaryId::RAIN, true);
    displaySetSecondaryError(SecondaryId::ZAM, true);
  }
  displaySetRainForecastEnabled(enabled);
}

int8_t weatherForecastGetZambrettiPercent() {
  return s_zambrettiPercent;
}
