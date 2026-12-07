#pragma once

#include <stdint.h>

/// Режимы секундных точек.
enum class SecondDotsMode : uint8_t {
  OFF,     ///< полностью выключены
  BLINK,   ///< мигание с привязкой к секунде RTC (штатный режим)
  FORCE_ON ///< постоянное свечение
};

/// Инициализация драйвера: пин в OUTPUT, сразу активен режим мигания.
/// Вызывать ОДИН раз из setup() в main.cpp, после initDs3231().
void initSecondDots();

/// Движок мигания: пересчёт яркости ШИМ каждый цикл, перезапуск фазы по смене
/// секунды RTC (или по собственному таймеру при недоступном RTC).
/// Вызывать из loop() каждый цикл. Не блокирует выполнение.
void updateSecondDots();

/// Возвращает в штатный режим мигания, отменяет форс-режим и гашение.
void secondDotsBlinkOn();

/// Гасит точки полностью. Эффект совпадает с secondDotsForceOff();
/// различие только в намерении вызова.
void secondDotsBlinkOff();

/// Постоянное свечение яркостью SECOND_DOTS_FORCE_LEVEL (с учётом ночного
/// приглушения).
void secondDotsForceOn();

/// Принудительное отключение. Эффект совпадает с secondDotsBlinkOff().
void secondDotsForceOff();

/// Возвращает текущий режим точек.
SecondDotsMode secondDotsGetMode();

/// Включает/выключает ночное приглушение яркости (множитель
/// SECOND_DOTS_NIGHT_LEVEL). Применяется к миганию и форс-режиму;
/// изменение ступенчатое, с ближайшим пересчётом ШИМ.
/// @param on true — приглушение включено.
void secondDotsSetNightDim(bool on);
