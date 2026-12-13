#pragma once

#include "./buzzer_melody.h"  // BuzzerMelody

/// @brief Возвращает мелодию «конец обеда» (NotificationId::LUNCH_END).
///
/// Восходящий «обед кончился». Суммарная длительность не превосходит
/// BUZZER_MELODY_MAX_MS — проверяется static_assert в
/// buzzer_lunch_end_melody.cpp.
///
/// @return Структура BuzzerMelody: указатель на таблицу нот и счётчик нот.
const BuzzerMelody& buzzerLunchEndMelody();
