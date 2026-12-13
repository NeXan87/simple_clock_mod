
#pragma once

#include <stdint.h>

/// Нота мелодии будильника: частота и закодированная длительность.
struct BuzzerAlarmNote {
  uint16_t freqHz;  ///< частота, Гц; 0 = пауза
  int8_t divider;   ///< длительность: 1 = целая, 2 = половина, 4 = четверть, 8 = восьмая; < 0 — пунктирная (×1.5)
};

/// @brief Читает ноту мелодии будильника из flash (PROGMEM).
///
/// Прямой доступ к элементам таблицы невозможен — только через эту функцию.
///
/// @param[in] index Индекс ноты, от 0 до buzzerAlarmMelodyLength() - 1.
/// @return Нота: частота в Гц (0 = пауза) и закодированная длительность.
BuzzerAlarmNote buzzerAlarmNoteRead(uint16_t index);

/// @brief Возвращает количество нот мелодии будильника.
///
/// @return Число нот в таблице мелодии (равно BUZZER_ALARM_NOTE_COUNT
///         из config.h).
uint16_t buzzerAlarmMelodyLength();
