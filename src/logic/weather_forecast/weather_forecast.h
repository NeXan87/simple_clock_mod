#pragma once

#include <stdint.h>

/// Инициализирует сбор давления и начальный таймер прогноза.
/// Вызывать один раз из setup() после initBmp280().
void initWeatherForecast();

/// Обновляет усреднение измерений и прогноз. Вызывать из loop() после
/// updateBmp280(); функция не блокирует выполнение.
void updateWeatherForecast();

/// Включает или отключает RAIN (Pr22). Когда оба индекса выключены, при
/// следующем включении сбор истории начинается заново.
/// @param enabled true — вычислять и показывать RAIN.
void weatherForecastSetEnabled(bool enabled);

/// Включает или отключает индекс Замбретти ZAM (Pr23).
/// @param enabled true — вычислять и показывать ZAM.
void weatherForecastSetZambrettiEnabled(bool enabled);

/// Возвращает индекс Замбретти 0..100, либо -1 до готовности прогноза.
int8_t weatherForecastGetZambrettiPercent();
