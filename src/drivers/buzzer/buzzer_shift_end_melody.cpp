#include "./buzzer_shift_end_melody.h"

#include <avr/pgmspace.h>  // PROGMEM, pgm_read_*

#include "config.h"

// Окончание смены — нисходящий «домой» (суммарно 640 мс)
// Таблица во flash (PROGMEM): движок в buzzer.cpp читает ноты через pgm_read_word
static constexpr BuzzerNote BUZZER_SHIFT_END_MELODY[] PROGMEM = {
    {587, 100},  // D5
    {392, 100},  // G4
    {587, 100},  // D5
    {392, 100},  // G4
    {392, 220},  // G4 — «пришли», держим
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
