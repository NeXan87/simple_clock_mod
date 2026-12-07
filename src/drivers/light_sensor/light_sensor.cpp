#include "./light_sensor.h"

#include <Arduino.h> // pinMode, analogRead, millis, A3 — в PlatformIO подключается явно

#include "config.h"

// ---- внутреннее состояние ----
static uint16_t s_sum = 0;        // сумма выборок текущего цикла
static uint8_t s_sampleCount = 0; // собрано выборок в текущем цикле
static uint16_t s_level = 0;      // усреднённый уровень 0..1023
static uint8_t s_brightness = LIGHT_SENSOR_BRIGHT_MAX;
static bool s_dark = false;         // состояние «полная темнота» с гистерезисом
static bool s_valid = false;        // завершён хотя бы один полный цикл
static bool s_sampling = false;     // идёт набор выборок текущего цикла
static uint32_t s_lastSampleMs = 0; // время последней выборки
static uint32_t s_cycleStartMs = 0; // время старта текущего цикла

void initLightSensor() {
  pinMode(LIGHT_SENSOR_PIN, INPUT);
  s_sum = 0;
  s_sampleCount = 0;
  s_level = 0;
  s_brightness = LIGHT_SENSOR_BRIGHT_MAX;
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
    s_lastSampleMs = 0; // первая выборка цикла берётся сразу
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

  // гистерезис: вход в «темноту» при ADC >= LIGHT_SENSOR_ADC_DARK,
  // выход только при ADC < LIGHT_SENSOR_ADC_DARK - LIGHT_SENSOR_HYST_LEVEL
  if (avg >= LIGHT_SENSOR_ADC_DARK) {
    s_dark = true;
  } else if (avg < LIGHT_SENSOR_ADC_DARK - LIGHT_SENSOR_HYST_LEVEL) {
    s_dark = false;
  }

  if (avg <= LIGHT_SENSOR_ADC_BRIGHT) {
    s_brightness = LIGHT_SENSOR_BRIGHT_MAX;
  } else if (s_dark) {
    s_brightness = LIGHT_SENSOR_BRIGHT_MIN;
  } else {
    // линейное отображение ADC 40 -> 255 ... ADC 900 -> 10;
    // умножение в uint32_t: (900-40)*255 не влезает в uint16_t
    uint32_t span = (uint32_t)(avg - LIGHT_SENSOR_ADC_BRIGHT) *
                    (LIGHT_SENSOR_BRIGHT_MAX - LIGHT_SENSOR_BRIGHT_MIN);
    s_brightness =
        LIGHT_SENSOR_BRIGHT_MAX -
        (uint8_t)(span / (LIGHT_SENSOR_ADC_DARK - LIGHT_SENSOR_ADC_BRIGHT));
  }

  s_valid = true;
  s_sampling = false;
}

uint16_t getLightSensorLevel() { return s_level; }

uint8_t getLightSensorBrightness() { return s_brightness; }

bool isLightSensorDark() { return s_dark; }

bool isLightSensorValid() { return s_valid; }
