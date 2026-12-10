#pragma once

/// Автоматическая яркость индикаторов по фоторезистору: слежение за состоянием
/// «полная темнота» из драйвера light_sensor (порог и гистерезис —
/// LIGHT_SENSOR_ADC_DARK / LIGHT_SENSOR_HYST_LEVEL), подтверждение смены
/// задержкой AUTO_BRIGHT_DELAY_MS и переключение день/ночь на табло (плавный
/// фейд за DISPLAY_FADE_MS между DISPLAY_BRIGHT_DAY и DISPLAY_BRIGHT_NIGHT
/// выполняет драйвер max72xx) и на секундных точках (secondDotsSetNightDim,
/// ночью яркость SECOND_DOTS_NIGHT_LEVEL).

/// Движок автояркости: опрос темноты, задержка подтверждения
/// AUTO_BRIGHT_DELAY_MS, переключение день/ночь на табло и секундных точках.
/// Вызывать из loop() каждый цикл ПОСЛЕ updateLightSensor().
void updateAutoBright();

/// Возвращает true, пока применено ночное приглушение табло и точек.
bool isAutoBrightNight();