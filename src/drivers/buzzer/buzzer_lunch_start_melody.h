#pragma once

#include "./buzzer_melody.h"  // BuzzerMelody

/// @brief Возвращает мелодию «начало обеда» (NotificationId::LUNCH_START).
///
/// Нисходящий «на обед». Суммарная длительность не превосходит
/// BUZZER_MELODY_MAX_MS — проверяется static_assert в
/// buzzer_lunch_start_melody.cpp.
///
/// @return Структура BuzzerMelody: указатель на таблицу нот и счётчик нот.
const BuzzerMelody& buzzerLunchStartMelody();
