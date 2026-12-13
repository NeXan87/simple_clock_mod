#include "./buzzer_save_ok_melody.h"

#include "config.h"

// Подтверждение сохранения — короткий бип (частота и длительность — config.h)
static constexpr BuzzerNote BUZZER_SAVE_OK_MELODY[] = {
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
