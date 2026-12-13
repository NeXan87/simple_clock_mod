#include "./buzzer_lunch_end_melody.h"

#include "config.h"

// Конец обеда — восходящий «обед кончился» (суммарно 360 мс)
static constexpr BuzzerNote BUZZER_LUNCH_END_MELODY[] = {
    {659, 150},
    {0, 60},
    {784, 150},
};

static_assert(buzzerNotesTotalMs(BUZZER_LUNCH_END_MELODY) <= BUZZER_MELODY_MAX_MS,
              "BUZZER_LUNCH_END_MELODY is longer than BUZZER_MELODY_MAX_MS");

// Формат для движка MELODY: {таблица нот, количество нот}
static constexpr BuzzerMelody BUZZER_LUNCH_END = {
    BUZZER_LUNCH_END_MELODY,
    sizeof(BUZZER_LUNCH_END_MELODY) / sizeof(BUZZER_LUNCH_END_MELODY[0]),
};

const BuzzerMelody& buzzerLunchEndMelody() {
  return BUZZER_LUNCH_END;
}
