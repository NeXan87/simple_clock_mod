#include "./buzzer_greeting_melody.h"

#include "config.h"

#if BUZZER_GREETING_ENABLED

// Мелодия-приветствие при старте — тест буззера: восходящее мажорное арпеджио
// C5–E5–G5–C6 (523..1047 Гц), паузы 30 мс — артикуляция, финальная нота
// длиннее остальных — акцент; суммарно 640 мс. Запускается из initBuzzer() и
// доигрывается движком MELODY в updateBuzzer() — setup() не блокируется.
static constexpr BuzzerNote BUZZER_GREETING_MELODY[] = {
    {523, 100},   // C5
    {0, 30},      // артикуляция
    {659, 100},   // E5
    {0, 30},      // артикуляция
    {784, 100},   // G5
    {0, 30},      // артикуляция
    {1047, 250},  // C6 — акцент
};

// Формат для движка MELODY: {таблица нот, количество нот}
static constexpr BuzzerMelody BUZZER_GREETING = {
    BUZZER_GREETING_MELODY,
    sizeof(BUZZER_GREETING_MELODY) / sizeof(BUZZER_GREETING_MELODY[0]),
};

// Требование теста: приветствие не длиннее BUZZER_GREETING_MAX_MS
static_assert(buzzerNotesTotalMs(BUZZER_GREETING_MELODY) <= BUZZER_GREETING_MAX_MS,
              "BUZZER_GREETING_MELODY is longer than BUZZER_GREETING_MAX_MS");

const BuzzerMelody& buzzerGreetingMelody() {
  return BUZZER_GREETING;
}

#endif
