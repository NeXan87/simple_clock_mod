#pragma once

#include "config.h"  // BUZZER_GREETING_ENABLED

#include "./buzzer_melody.h"  // BuzzerMelody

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
