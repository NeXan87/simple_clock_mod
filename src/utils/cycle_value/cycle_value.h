#pragma once

#include <stdint.h>

/// Увеличивает или уменьшает значение с циклическим переходом между границами.
/// @param value Текущее значение.
/// @param minValue Нижняя граница диапазона.
/// @param maxValue Верхняя граница диапазона.
/// @param delta Шаг изменения.
/// @return Новое значение с учётом циклического перехода.
int16_t cycleValue(int16_t value, int16_t minValue, int16_t maxValue, int8_t delta);
