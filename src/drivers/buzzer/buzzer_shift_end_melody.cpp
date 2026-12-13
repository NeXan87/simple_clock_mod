#include "./buzzer_shift_end_melody.h"

#include "config.h"

// Окончание смены — нисходящий «домой» (суммарно 640 мс)
static constexpr BuzzerNote BUZZER_SHIFT_END_MELODY[] = {
    {523, 120},
    {392, 120},
    {330, 150},
    {262, 250},
};

static_assert(buzzerNotesTotalMs(BUZZER_SHIFT_END_MELODY) <= BUZZER_MELODY_MAX_MS,
              "BUZZER_SHIFT_END_MELODY is longer than BUZZER_MELODY_MAX_MS");

// Формат для движка MELODY: {таблица нот, количество нот}
static constexpr BuzzerMelody BUZZER_SHIFT_END = {
    BUZZER_SHIFT_END_MELODY,
    sizeof(BUZZER_SHIFT_END_MELODY) / sizeof(BUZZER_SHIFT_END_MELODY[0]),
};

const BuzzerMelody& buzzerShiftEndMelody() {
  return BUZZER_SHIFT_END;
}
