#include "./buzzer_save_ok_melody.h"

#include <avr/pgmspace.h>  // PROGMEM, pgm_read_*

#include "config.h"

// Подтверждение сохранения — короткий бип (частота и длительность — config.h)
// Таблица во flash (PROGMEM): движок в buzzer.cpp читает ноты через pgm_read_word
static constexpr BuzzerNote BUZZER_SAVE_OK_MELODY[] PROGMEM = {
    {BUZZER_SAVE_BEEP_FREQ_HZ, BUZZER_SAVE_BEEP_MS},
};

static_assert(buzzerNotesTotalMs(BUZZER_SAVE_OK_MELODY) <= BUZZER_MELODY_MAX_MS,
              "BUZZER_SAVE_OK_MELODY is longer than BUZZER_MELODY_MAX_MS");

// Формат для движка MELODY: {таблица нот, количество нот}
static constexpr BuzzerMelody BUZZER_SAVE_OK = {
    BUZZER_SAVE_OK_MELODY,
    sizeof(BUZZER_SAVE_OK_MELODY) / sizeof(BUZZER_SAVE_OK_MELODY[0]),
};

const BuzzerMelody& buzzerSaveOkMelody() {
  return BUZZER_SAVE_OK;
}
