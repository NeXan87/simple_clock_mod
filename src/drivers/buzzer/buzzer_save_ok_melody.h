#pragma once

#include "./buzzer_melody.h"  // BuzzerMelody

/// @brief Возвращает мелодию «сохранение прошло» (NotificationId::SAVE_OK).
///
/// Короткий бип; частота и длительность — BUZZER_SAVE_BEEP_FREQ_HZ и
/// BUZZER_SAVE_BEEP_MS из config.h. Суммарная длительность не превосходит
/// BUZZER_MELODY_MAX_MS — проверяется static_assert в
/// buzzer_save_ok_melody.cpp.
///
/// @return Структура BuzzerMelody: указатель на таблицу нот и счётчик нот.
const BuzzerMelody& buzzerSaveOkMelody();
