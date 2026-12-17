#include "./light_sensor.h"

#include <Arduino.h>  // pinMode, analogRead, millis, A3 — в PlatformIO подключается явно

#include "config.h"

// ---- калибровка (Pr04–Pr07): дефолты из config.h, правится сеттерами через
// settingsApplyAll() — в setup() он вызывается ДО initLightSensor(), поэтому
// init калибровку не сбрасывает ----
static uint8_t s_brightMax = LIGHT_SENSOR_BRIGHT_MAX;   // яркость при ярком свете (Pr04)
static uint8_t s_brightMin = LIGHT_SENSOR_BRIGHT_MIN;   // яркость в полной темноте (Pr05)
static uint16_t s_adcBright = LIGHT_SENSOR_ADC_BRIGHT;  // нижняя граница ADC «ярко» (Pr06)
static uint16_t s_adcDark = LIGHT_SENSOR_ADC_DARK;      // верхняя граница ADC «темно» (Pr07)

// ---- внутреннее состояние ----
static uint16_t s_sum = 0;         // сумма выборок текущего цикла
static uint8_t s_sampleCount = 0;  // собрано выборок в текущем цикле
static uint16_t s_level = 0;       // усреднённый уровень 0..1023
static uint8_t s_brightness = s_brightMax;
static bool s_dark = false;          // состояние «полная темнота» с гистерезисом
static bool s_valid = false;         // завершён хотя бы один полный цикл
static bool s_sampling = false;      // идёт набор выборок текущего цикла
static uint32_t s_lastSampleMs = 0;  // время последней выборки
static uint32_t s_cycleStartMs = 0;  // время старта текущего цикла

void initLightSensor() {
  pinMode(LIGHT_SENSOR_PIN, INPUT);
  s_sum = 0;
  s_sampleCount = 0;
  s_level = 0;
  s_brightness = s_brightMax;
  s_dark = false;
  s_valid = false;
  s_sampling = false;
  s_lastSampleMs = 0;
  s_cycleStartMs = 0;
}

void updateLightSensor() {
  uint32_t now = millis();

  if (!s_sampling) {
    // новый цикл стартует не чаще, чем раз в LIGHT_SENSOR_UPDATE_MS
    if (now - s_cycleStartMs < LIGHT_SENSOR_UPDATE_MS) {
      return;
    }
    s_sampling = true;
    s_sum = 0;
    s_sampleCount = 0;
    s_cycleStartMs = now;
    s_lastSampleMs = 0;  // первая выборка цикла берётся сразу
  }

  // пауза между выборками по millis(), без delay():
  // узел с C9 медленный (~47 мс), блокировать loop() нельзя
  if (now - s_lastSampleMs < LIGHT_SENSOR_SAMPLE_PAUSE_MS) {
    return;
  }

  s_sum += analogRead(LIGHT_SENSOR_PIN);
  s_lastSampleMs = now;
  ++s_sampleCount;

  if (s_sampleCount < LIGHT_SENSOR_SAMPLE_COUNT) {
    return;
  }

  // цикл завершён: среднее, гистерезис, яркость
  uint16_t avg = s_sum / LIGHT_SENSOR_SAMPLE_COUNT;
  s_level = avg;
  const uint16_t darkExitThreshold = (s_adcDark > LIGHT_SENSOR_HYST_LEVEL) ? s_adcDark - LIGHT_SENSOR_HYST_LEVEL : 1;

  // гистерезис: вход в «темноту» при ADC >= Pr07 (s_adcDark),
  // выход только при ADC < Pr07 - LIGHT_SENSOR_HYST_LEVEL
  if (avg >= s_adcDark) {
    s_dark = true;
  } else if (avg < darkExitThreshold) {
    s_dark = false;
  }

  if (avg <= s_adcBright) {
    s_brightness = s_brightMax;
  } else if (s_dark) {
    s_brightness = s_brightMin;
  } else {
    // линейное отображение adcBright -> brightMax ... adcDark -> brightMin;
    // умножение в uint32_t: (1020-0)*255 не влезает в uint16_t
    uint32_t span = (uint32_t)(avg - s_adcBright) * (s_brightMax - s_brightMin);
    s_brightness = s_brightMax - (uint8_t)(span / (s_adcDark - s_adcBright));
  }

  s_valid = true;
  s_sampling = false;
}

void lightSensorSetBrightMax(uint8_t level) {
  // Pr04 не может быть меньше Pr05: при конфликте подтягивается к минимуму
  s_brightMax = (level < s_brightMin) ? s_brightMin : level;
}

void lightSensorSetBrightMin(uint8_t level) {
  s_brightMin = level;
  if (s_brightMax < s_brightMin) {
    s_brightMax = s_brightMin;  // Pr04 подтягивается к Pr05
  }
}

void lightSensorSetAdcBright(uint16_t level) {
  // Pr07 должно оставаться строго выше Pr06: яркая граница не выше ADC_MAX - 1
  const uint16_t maxBright = static_cast<uint16_t>(LIGHT_SENSOR_ADC_MAX - 1);
  if (level > maxBright) {
    level = maxBright;
  }
  s_adcBright = level;
  const uint16_t minDark = static_cast<uint16_t>(s_adcBright + 1);
  if (s_adcDark < minDark) {
    s_adcDark = minDark;  // Pr07 подтягивается выше Pr06
  }
}

void lightSensorSetAdcDark(uint16_t level) {
  if (level > LIGHT_SENSOR_ADC_MAX) {
    level = LIGHT_SENSOR_ADC_MAX;
  }
  const uint16_t minDark = static_cast<uint16_t>(s_adcBright + 1);
  if (level < minDark) {
    level = minDark;  // строго выше Pr06: защита деления на ноль
  }
  s_adcDark = level;
}

uint16_t getLightSensorLevel() {
  return s_level;
}

uint8_t getLightSensorBrightness() {
  return s_brightness;
}

bool isLightSensorDark() {
  return s_dark;
}

bool isLightSensorValid() {
  return s_valid;
}
