#include "./buzzer_shift_start_melody.h"

#include "config.h"

// Начало смены — восходящий «бодрый старт» (суммарно 350 мс)
static constexpr BuzzerNote BUZZER_SHIFT_START_MELODY[] = {
    {523, 100},
    {659, 100},
    {784, 150},
};

static_assert(buzzerNotesTotalMs(BUZZER_SHIFT_START_MELODY) <= BUZZER_MELODY_MAX_MS,
              "BUZZER_SHIFT_START_MELODY is longer than BUZZER_MELODY_MAX_MS");

// Формат для движка MELODY: {таблица нот, количество нот}
static constexpr BuzzerMelody BUZZER_SHIFT_START = {
    BUZZER_SHIFT_START_MELODY,
    sizeof(BUZZER_SHIFT_START_MELODY) / sizeof(BUZZER_SHIFT_START_MELODY[0]),
};

const BuzzerMelody& buzzerShiftStartMelody() {
  return BUZZER_SHIFT_START;
}
