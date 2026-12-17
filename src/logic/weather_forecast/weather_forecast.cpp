#include "./weather_forecast.h"

#include <Arduino.h>
#include <string.h>

#include "config.h"

#include "drivers/bmp280/bmp280.h"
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

static_assert(WEATHER_FORECAST_HISTORY_COUNT == 6, "Least-squares coefficients require six history points");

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
  displaySetSecondaryError(SecondaryId::RAIN, true);
}

static int16_t calculateRain() {
  const int32_t edgeChange = static_cast<int32_t>(s_pressureHistory[5]) - static_cast<int32_t>(s_pressureHistory[0]);
  const int32_t innerChange = static_cast<int32_t>(s_pressureHistory[4]) - static_cast<int32_t>(s_pressureHistory[1]);
  const int32_t centerChange = static_cast<int32_t>(s_pressureHistory[3]) - static_cast<int32_t>(s_pressureHistory[2]);
  const int32_t weightedChange =
      (WEATHER_FORECAST_LS_EDGE_WEIGHT * edgeChange) + (WEATHER_FORECAST_LS_INNER_WEIGHT * innerChange) + centerChange;
  const int32_t deltaLimit = static_cast<int32_t>(WEATHER_FORECAST_LS_DELTA_LIMIT);
  if (weightedChange >= deltaLimit) {
    return -WEATHER_FORECAST_RAIN_SCALE;
  }
  if (weightedChange <= -deltaLimit) {
    return WEATHER_FORECAST_RAIN_SCALE;
  }

  // наклон (взвешенный) → изменение за час: делим на 35 (знаменатель),
  // умножаем на число интервалов в часе
  const int16_t weightedChangeNarrow = static_cast<int16_t>(weightedChange);
  const int16_t deltaPa = static_cast<int16_t>(
      (static_cast<int32_t>(weightedChangeNarrow) * static_cast<int32_t>(WEATHER_FORECAST_INTERVALS_PER_H)) /
      WEATHER_FORECAST_LS_DENOMINATOR);
  return static_cast<int16_t>((-deltaPa * WEATHER_FORECAST_RAIN_SCALE) / WEATHER_FORECAST_DELTA_LIMIT_PA);
}

static void storeTrendPoint(uint32_t averagePressure, uint8_t sampleId, uint32_t now) {
  if (s_historyCount < WEATHER_FORECAST_HISTORY_COUNT) {
    s_pressureHistory[s_historyCount] = averagePressure;
    ++s_historyCount;
  } else {
    memmove(s_pressureHistory, s_pressureHistory + 1,
            (WEATHER_FORECAST_HISTORY_COUNT - 1) * sizeof(s_pressureHistory[0]));
    s_pressureHistory[WEATHER_FORECAST_HISTORY_COUNT - 1] = averagePressure;
  }

  s_lastTrendMs = now;
  s_lastForecastSampleId = sampleId;
  if (s_historyCount == WEATHER_FORECAST_HISTORY_COUNT) {
    displaySetSecondary(SecondaryId::RAIN, calculateRain());
    displaySetSecondaryError(SecondaryId::RAIN, false);
  }
}

void initWeatherForecast() {
  resetSamples();
  s_lastSampleId = bmp280GetPressureSampleId();
  s_lastForecastSampleId = s_lastSampleId;
  s_historyCount = 0;
  s_lastTrendMs = millis();
  s_restartPending = false;
  displaySetSecondaryError(SecondaryId::RAIN, true);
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
    displaySetSecondaryError(SecondaryId::RAIN, true);
  }
  displaySetRainForecastEnabled(enabled);
}
