#include "./weather_forecast.h"

#include <Arduino.h>

#include "config.h"

// Буквы Замбретти лежат во flash (PROGMEM): на AVR чтение только через
// pgm_read_byte(); в нативных тестах таблица обычная — читается разыменованием.
#ifdef ARDUINO_ARCH_AVR
#include <avr/pgmspace.h>
#define ZAMBRETTI_TABLE_PROGMEM       PROGMEM
#define ZAMBRETTI_TABLE_READ(pointer) pgm_read_byte(pointer)
#else
#define ZAMBRETTI_TABLE_PROGMEM
#define ZAMBRETTI_TABLE_READ(pointer) (*(pointer))
#endif

#include "drivers/bmp280/bmp280.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/max72xx/max72xx.h"

static bool s_rainEnabled = SETTINGS_RAIN_DEF != 0;
static bool s_zambrettiEnabled = SETTINGS_ZAM_DEF != 0;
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

// Буквы способа №2 (гайд monatkodenis): индекс = целая часть Z.
// Рост:      A B B C F G I J L M M Q T Y          (14 букв)
// Падение:   B D H O R U V X X Z                  (10 букв)
// Стационар: A B B B E K N N P P S W W W X X X Z  (18 букв)
static const char ZAM_LETTERS_RISE[] ZAMBRETTI_TABLE_PROGMEM = "ABBCFGIJLMMQTY";
static const char ZAM_LETTERS_FALL[] ZAMBRETTI_TABLE_PROGMEM = "BDHORUVXXZ";
static const char ZAM_LETTERS_STEADY[] ZAMBRETTI_TABLE_PROGMEM = "ABBBEKNNPPSWWXXXZ";

static void setForecastErrors(bool error) {
  displaySetSecondaryError(SecondaryId::RAIN, error);
  displaySetSecondaryError(SecondaryId::ZAM, error);
}

static void updateForecastAvailability(bool wasEnabled) {
  const bool isEnabled = s_rainEnabled || s_zambrettiEnabled;
  if (wasEnabled == isEnabled) {
    return;
  }
  s_restartPending = isEnabled;
  s_zambrettiPercent = -1;
  setForecastErrors(true);
}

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
  setForecastErrors(true);
}

// линейная аппроксимация приведения к уровню моря без умножения:
// P0 = P + P * ALTITUDE_M / 8432  ≡  P + P / (8432 / ALTITUDE_M);
// WEATHER_FORECAST_SEA_LEVEL_DIVISOR = 8432 / ALTITUDE_M (при 25 м — 337),
// погрешность < 1 Па на всём диапазоне 970..1040 гПа
static uint32_t toSeaLevelPa(uint32_t pressurePa) {
  return pressurePa + (pressurePa / WEATHER_FORECAST_SEA_LEVEL_DIVISOR);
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

// Способ №2 из гайда monatkodenis: Z = k*(P0 − P) + 0,5, целая часть Z —
// индекс буквы. Сезонная поправка (лето: растущее +3,2 гПа, падающее −3,2;
// стационар без поправки). Арифметика целочисленная: давление в сотых долях
// гПа (p100), коэффициенты умножены на 10^6 — без float, тот же результат,
// что у формул с float. Поправка по ветру (±0,9…±11,5 гПа) не применяется —
// анемометра в схеме нет. При выходе за диапазон индекс зажимается на
// крайних буквах (вместо пересчёта шкалы под местность, как в гайде).
static uint8_t calcZambretti(uint16_t pressureHpa, int8_t trend, uint8_t month) {
  const bool summer =
      month >= WEATHER_FORECAST_ZAM_SUMMER_START_MONTH && month <= WEATHER_FORECAST_ZAM_SUMMER_END_MONTH;

  int32_t p100 = static_cast<int32_t>(pressureHpa) * 100;
  if (summer) {
    if (trend > 0) {
      p100 += 320;  // летний рост: +3,2 гПа
    } else if (trend < 0) {
      p100 -= 320;  // летнее падение: −3,2 гПа
    }
  }

  const char* letters = nullptr;
  uint8_t count = 0;
  int32_t idx = 0;
  if (trend > 0) {
    idx = ((1740L * (103140L - p100)) + 500000L) / 1000000L;
    letters = ZAM_LETTERS_RISE;
    count = static_cast<uint8_t>(sizeof(ZAM_LETTERS_RISE) - 1);
  } else if (trend < 0) {
    idx = ((1553L * (102995L - p100)) + 500000L) / 1000000L;
    letters = ZAM_LETTERS_FALL;
    count = static_cast<uint8_t>(sizeof(ZAM_LETTERS_FALL) - 1);
  } else {
    idx = ((2314L * (103081L - p100)) + 500000L) / 1000000L;
    letters = ZAM_LETTERS_STEADY;
    count = static_cast<uint8_t>(sizeof(ZAM_LETTERS_STEADY) - 1);
  }
  if (idx < 0) {
    idx = 0;
  } else if (idx >= count) {
    idx = count - 1;
  }
  // буква 'A'..'Z' → процент шкалы: (номер буквы − 1)
  return static_cast<uint8_t>(ZAMBRETTI_TABLE_READ(&letters[idx]) - 'A' + 1U);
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
    for (uint8_t i = 0; i < (WEATHER_FORECAST_HISTORY_COUNT - 1U); ++i) {
      s_pressureHistory[i] = s_pressureHistory[i + 1];
    }
    s_pressureHistory[WEATHER_FORECAST_HISTORY_COUNT - 1U] = seaLevelPressure;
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
  restartTrend();
  s_restartPending = false;
  displaySetRainForecastEnabled(s_rainEnabled);
  displaySetZambrettiForecastEnabled(s_zambrettiEnabled);
}

void updateWeatherForecast() {
  if (!s_rainEnabled && !s_zambrettiEnabled) {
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
  const bool wasEnabled = s_rainEnabled || s_zambrettiEnabled;
  s_rainEnabled = enabled;
  updateForecastAvailability(wasEnabled);
  displaySetRainForecastEnabled(enabled);
}

void weatherForecastSetZambrettiEnabled(bool enabled) {
  const bool wasEnabled = s_rainEnabled || s_zambrettiEnabled;
  s_zambrettiEnabled = enabled;
  updateForecastAvailability(wasEnabled);
  displaySetZambrettiForecastEnabled(enabled);
}

int8_t weatherForecastGetZambrettiPercent() {
  return s_zambrettiPercent;
}
