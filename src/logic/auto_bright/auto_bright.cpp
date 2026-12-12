#include "logic/auto_bright/auto_bright.h"

#include <Arduino.h>
#include <stdint.h>

#include "config.h"

#include "drivers/light_sensor/light_sensor.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"

// Применённое состояние: false = день. Старт совпадает с драйверами: табло
// стартует с дневной яркости, точки — без приглушения.
static bool s_night = false;
static bool s_pending = false;         // идёт отсчёт задержки подтверждения
static bool s_pendingNight = false;    // целевое состояние в ожидании
static uint32_t s_pendingStartMs = 0;  // момент старта отсчёта

void updateAutoBright() {
  // до первого полного цикла усреднения данные датчика недостоверны
  if (!isLightSensorValid()) {
    return;
  }

  bool dark = isLightSensorDark();

  if (!s_pending) {
    if (dark == s_night) {
      return;  // состояние не менялось — подтверждать нечего
    }
    // смена день/ночь: стартуем отсчёт задержки подтверждения
    s_pending = true;
    s_pendingNight = dark;
    s_pendingStartMs = millis();
    return;
  }

  // Инвариант ожидания: s_pendingNight == !s_night, поэтому любое отличие
  // dark от целевого — это откат к уже применённому состоянию.
  if (dark != s_pendingNight) {
    s_pending = false;  // не додержал задержку — отменяем переключение
    return;
  }

  if (millis() - s_pendingStartMs < AUTO_BRIGHT_DELAY_MS) {
    return;  // ещё не подтверждено
  }

  // Новое состояние держится дольше задержки — применяем день/ночь.
  s_night = s_pendingNight;
  s_pending = false;
  displaySetNightDim(s_night);     // плавный фейд табло делает драйвер max72xx
  secondDotsSetNightDim(s_night);  // точки ночью — SECOND_DOTS_NIGHT_LEVEL
}

bool isAutoBrightNight() {
  return s_night;
}