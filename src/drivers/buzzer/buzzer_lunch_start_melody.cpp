#include "./buzzer_lunch_start_melody.h"

#include "config.h"

// Начало обеда — нисходящий «на обед» (суммарно 360 мс)
static constexpr BuzzerNote BUZZER_LUNCH_START_MELODY[] = {
    {784, 150},
    {0, 60},
    {659, 150},
};

static_assert(buzzerNotesTotalMs(BUZZER_LUNCH_START_MELODY) <= BUZZER_MELODY_MAX_MS,
              "BUZZER_LUNCH_START_MELODY is longer than BUZZER_MELODY_MAX_MS");

// Формат для движка MELODY: {таблица нот, количество нот}
static constexpr BuzzerMelody BUZZER_LUNCH_START = {
    BUZZER_LUNCH_START_MELODY,
    sizeof(BUZZER_LUNCH_START_MELODY) / sizeof(BUZZER_LUNCH_START_MELODY[0]),
};

const BuzzerMelody& buzzerLunchStartMelody() {
  return BUZZER_LUNCH_START;
}
