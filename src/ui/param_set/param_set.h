#pragma once

#include <stdint.h>

/// Состояния редактора параметров
enum class ParamSetState : uint8_t {
  IDLE,  ///< редактор неактивен, табло в обычном режиме
  NUM,   ///< выбор номера параметра: «PrNN» на главных разрядах
  VALUE  ///< просмотр/правка значения выбранного параметра
};

/// Обновление редактора. Вызывать из loop() каждый цикл ПОСЛЕ updateButtons()
/// и ПОСЛЕ updateTimeSet() (оба претендуют на главные разряды и SELECT).
void updateParamSet();

/// Возвращает true, пока редактор активен (NUM или VALUE).
bool isParamSetActive();

/// Текущее состояние редактора (для отладки и мигания в будущем).
ParamSetState paramSetGetState();
