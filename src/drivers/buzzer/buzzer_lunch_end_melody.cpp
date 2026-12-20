#include "./buzzer_lunch_end_melody.h"

#include <avr/pgmspace.h>  // PROGMEM, pgm_read_*

#include "config.h"

// Конец обеда — восходящий «обед кончился» (суммарно 360 мс)

// Конец обеда — восходящий перезвон E5→G5→A5→C6, зеркально к началу (640 мс)
// Таблица во flash (PROGMEM): движок в buzzer.cpp читает ноты через pgm_read_word
static constexpr BuzzerNote BUZZER_LUNCH_END_MELODY[] PROGMEM = {
    {1047, 140},  // C6
    {880, 140},   // A5
    {784, 140},   // G5
    {659, 220},   // E5 — финальная нота подлиннее, «успокоились»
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
