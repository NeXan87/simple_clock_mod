#pragma once

#include "./buzzer_melody.h"  // BuzzerMelody

/// @brief Возвращает мелодию «окончание смены» (NotificationId::SHIFT_END).
///
/// Нисходящий «домой». Суммарная длительность не превосходит
/// BUZZER_MELODY_MAX_MS — проверяется static_assert в
/// buzzer_shift_end_melody.cpp.
///
/// @return Структура BuzzerMelody: указатель на таблицу нот и счётчик нот.
const BuzzerMelody& buzzerShiftEndMelody();
