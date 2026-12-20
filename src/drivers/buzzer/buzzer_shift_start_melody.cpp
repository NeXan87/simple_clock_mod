#include "./buzzer_shift_start_melody.h"

#include <avr/pgmspace.h>  // PROGMEM, pgm_read_*

#include "config.h"

// Начало смены — восходящий «бодрый старт» (суммарно 350 мс)
// Таблица во flash (PROGMEM): движок в buzzer.cpp читает ноты через pgm_read_word
static constexpr BuzzerNote BUZZER_SHIFT_START_MELODY[] PROGMEM = {
    {392, 100},  // G4
    {587, 100},  // D5
    {392, 100},  // G4
    {587, 100},  // D5
    {587, 220},  // D5 — «иди сюда», держим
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
