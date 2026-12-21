#pragma once

#include <stdint.h>

/// Учитывает очередное валидное измерение DHT22 и сбрасывает дневные экстремумы при смене даты.
/// @param tempTenths Температура в десятых долях °C.
/// @param humidityTenths Влажность в десятых долях процента.
void dailyExtremesObserve(int16_t tempTenths, int16_t humidityTenths);

/// Инициализирует экстремумы как ещё не имеющие измерений.
void initDailyExtremes();

/// Показывает четыре кадра HI/LO температуры и влажности по одиночному UP в режиме часов.
void updateDailyExtremes();

/// Задаёт длительность каждого кадра (Pr26), в секундах.
/// @param seconds Значение 2..10; вне диапазона ограничивается.
void dailyExtremesSetFrameDuration(uint8_t seconds);

/// Возвращает true, пока отображается цикл суточных экстремумов.
bool isDailyExtremesActive();