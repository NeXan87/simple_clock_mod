#pragma once

#include "config.h"  // BuzzerNote, BuzzerMelody, BUZZER_GREETING_ENABLED

/// Суммарная длительность нот таблицы мелодии (мс). Общий помощник
/// static_assert-ов о длительности мелодий драйвера: уведомления
/// проверяются в buzzer.cpp, приветствие — в buzzer_greeting_melody.cpp.
/// Рекурсия вместо цикла: в C++11 constexpr-функции не поддерживают циклы.
template <uint8_t N>
constexpr uint32_t buzzerNotesTotalMs(const BuzzerNote (&notes)[N], uint8_t index = N) {
  return index == 0 ? 0 : notes[index - 1].durationMs + buzzerNotesTotalMs(notes, static_cast<uint8_t>(index - 1));
}

#if BUZZER_GREETING_ENABLED

/// @brief Возвращает мелодию-приветствие — тест буззера при старте.
///
/// Разовая мелодия, запускается из initBuzzer(). Суммарная длительность
/// не превосходит BUZZER_GREETING_MAX_MS — проверяется static_assert в
/// buzzer_greeting_melody.cpp.
///
/// @return Структура BuzzerMelody: указатель на таблицу нот и счётчик нот.
const BuzzerMelody& buzzerGreetingMelody();

#endif
