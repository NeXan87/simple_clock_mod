#pragma once

#include <stdint.h>

/// Автоматическая яркость индикаторов по фоторезистору: слежение за состоянием
/// «полная темнота» из драйвера light_sensor (порог и гистерезис —
/// LIGHT_SENSOR_ADC_DARK / LIGHT_SENSOR_HYST_LEVEL), подтверждение смены
/// задержкой AUTO_BRIGHT_DELAY_MS (Pr14 — параметр в секундах) и переключение
/// день/ночь на табло (плавный фейд за DISPLAY_FADE_MS между Pr11 и Pr12
/// выполняет драйвер max72xx) и на секундных точках (secondDotsSetNightDim,
/// ночью яркость SECOND_DOTS_NIGHT_LEVEL).

/// Движок автояркости: опрос темноты, задержка подтверждения
/// AUTO_BRIGHT_DELAY_MS (Pr14), переключение день/ночь на табло и точках.
/// Вызывать из loop() каждый цикл ПОСЛЕ updateLightSensor().
void updateAutoBright();

/// Возвращает true, пока применено ночное приглушение табло и точек.
bool isAutoBrightNight();

/// Задаёт задержку подтверждения смены день/ночь (Pr14). Дефолт —
/// AUTO_BRIGHT_DELAY_MS из config.h; значение применяет settingsApplyAll().
/// Сеттер только пишет static-состояние: безопасен до init, идущий отсчёт
/// задержки не прерывается.
/// @param seconds Задержка в секундах (1..99); 0 сводится к 1.
void autoBrightSetDelay(uint8_t seconds);