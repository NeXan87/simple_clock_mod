#include "./buzzer_lunch_start_melody.h"

#include <avr/pgmspace.h>  // PROGMEM, pgm_read_*

#include "config.h"

// Начало обеда — нисходящий «на обед» (суммарно 360 мс)
// Начало обеда — нисходящий перезвон C6→A5→G5→E5 (суммарно 640 мс)
// Таблица во flash (PROGMEM): движок в buzzer.cpp читает ноты через pgm_read_word
static constexpr BuzzerNote BUZZER_LUNCH_START_MELODY[] PROGMEM = {
    {659, 140},   // E5
    {784, 140},   // G5
    {880, 140},   // A5
    {1047, 220},  // C6 — финальная нота подлиннее, «поднялись»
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
