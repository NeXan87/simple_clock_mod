#pragma once

#include <stdint.h>  // uint8_t/uint16_t — поля структур нот

/// Нота мелодии буззера.
struct BuzzerNote {
  uint16_t freqHz;      ///< частота, Гц; 0 = пауза
  uint16_t durationMs;  ///< длительность ноты или паузы, мс
};

/// Мелодия буззера: последовательность нот.
struct BuzzerMelody {
  const BuzzerNote* notes;  ///< ноты мелодии (во flash, PROGMEM)
  uint8_t count;            ///< количество нот
};

/// Суммарная длительность нот таблицы мелодии (мс) для static_assert-ов
/// о длительности: каждый модуль мелодии проверяет свой лимит в своём .cpp.
/// Рекурсия вместо цикла: в C++11 constexpr-функции не поддерживают циклы.
template <uint8_t N>
constexpr uint32_t buzzerNotesTotalMs(const BuzzerNote (&notes)[N], uint8_t index = N) {
  return index == 0 ? 0 : notes[index - 1].durationMs + buzzerNotesTotalMs(notes, static_cast<uint8_t>(index - 1));
}
