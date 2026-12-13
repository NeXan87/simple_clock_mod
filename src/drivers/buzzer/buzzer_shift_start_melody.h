#pragma once

#include "./buzzer_melody.h"  // BuzzerMelody

/// @brief Возвращает мелодию «начало смены» (NotificationId::SHIFT_START).
///
/// Восходящий «бодрый старт». Суммарная длительность не превосходит
/// BUZZER_MELODY_MAX_MS — проверяется static_assert в
/// buzzer_shift_start_melody.cpp.
///
/// @return Структура BuzzerMelody: указатель на таблицу нот и счётчик нот.
const BuzzerMelody& buzzerShiftStartMelody();
