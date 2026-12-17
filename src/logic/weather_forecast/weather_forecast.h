#pragma once

/// Инициализирует сбор давления и начальный таймер прогноза.
/// Вызывать один раз из setup() после initBmp280().
void initWeatherForecast();

/// Обновляет усреднение измерений и прогноз. Вызывать из loop() после
/// updateBmp280(); функция не блокирует выполнение.
void updateWeatherForecast();

/// Включает или отключает прогноз (Pr22). При включении сбор истории
/// начинается заново.
/// @param enabled true — вычислять и показывать прогноз.
void weatherForecastSetEnabled(bool enabled);
