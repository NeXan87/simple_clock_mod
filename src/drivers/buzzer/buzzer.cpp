#include "./buzzer.h"

#include <Arduino.h>  // tone, noTone, pinMode, millis — в PlatformIO подключается явно

#include "config.h"

// Суммарная длительность нот таблицы мелодии (мс) для static_assert ниже.
// Рекурсия вместо цикла: в C++11 constexpr-функции не поддерживают циклы.
template <uint8_t N>
static constexpr uint32_t buzzerNotesTotalMs(const BuzzerNote (&notes)[N], uint8_t index = N) {
  return index == 0 ? 0 : notes[index - 1].durationMs + buzzerNotesTotalMs(notes, static_cast<uint8_t>(index - 1));
}

// Согласованность config.h и buzzer.h: таблица мелодий покрывает все значения
// NotificationId, каждая мелодия укладывается в BUZZER_MELODY_MAX_MS.
static_assert(sizeof(BUZZER_MELODIES) / sizeof(BUZZER_MELODIES[0]) == BUZZER_NOTIFICATION_COUNT,
              "BUZZER_MELODIES size must match BUZZER_NOTIFICATION_COUNT in config.h");
static_assert(static_cast<uint8_t>(NotificationId::SAVE_OK) + 1 == BUZZER_NOTIFICATION_COUNT,
              "NotificationId must have exactly BUZZER_NOTIFICATION_COUNT values");
static_assert(buzzerNotesTotalMs(BUZZER_MELODY_SHIFT_START) <= BUZZER_MELODY_MAX_MS,
              "BUZZER_MELODY_SHIFT_START is longer than BUZZER_MELODY_MAX_MS");
static_assert(buzzerNotesTotalMs(BUZZER_MELODY_LUNCH_START) <= BUZZER_MELODY_MAX_MS,
              "BUZZER_MELODY_LUNCH_START is longer than BUZZER_MELODY_MAX_MS");
static_assert(buzzerNotesTotalMs(BUZZER_MELODY_LUNCH_END) <= BUZZER_MELODY_MAX_MS,
              "BUZZER_MELODY_LUNCH_END is longer than BUZZER_MELODY_MAX_MS");
static_assert(buzzerNotesTotalMs(BUZZER_MELODY_SHIFT_END) <= BUZZER_MELODY_MAX_MS,
              "BUZZER_MELODY_SHIFT_END is longer than BUZZER_MELODY_MAX_MS");
static_assert(buzzerNotesTotalMs(BUZZER_MELODY_SAVE_OK) <= BUZZER_MELODY_MAX_MS,
              "BUZZER_MELODY_SAVE_OK is longer than BUZZER_MELODY_MAX_MS");

// ---- внутреннее состояние ----

// Режим воспроизведения: одновременно звучит только что-то одно.
enum class BuzzerMode : uint8_t {
  IDLE,    // тишина
  ALARM,   // прерывистый будильник
  MELODY,  // разовая мелодия-уведомление
};

static BuzzerMode s_mode = BuzzerMode::IDLE;       // при старте — тишина
static bool s_alarmSound = false;                  // фаза будильника: true = «звук»
static uint32_t s_alarmPhaseStartMs = 0;           // время начала текущей фазы будильника
static const BuzzerNote* s_melodyNotes = nullptr;  // ноты играющей мелодии
static uint8_t s_melodyNoteCount = 0;              // количество нот играющей мелодии
static uint8_t s_melodyNoteIndex = 0;              // индекс текущей ноты
static uint32_t s_noteStartMs = 0;                 // время начала текущей ноты

// Запуск текущей ноты мелодии: частота 0 = пауза.
static void buzzerPlayCurrentNote(uint32_t now) {
  const BuzzerNote& note = s_melodyNotes[s_melodyNoteIndex];
  if (note.freqHz == 0) {
    noTone(BUZZER_PIN);
  } else {
    tone(BUZZER_PIN, note.freqHz);
  }
  s_noteStartMs = now;
}

void initBuzzer() {
  pinMode(BUZZER_PIN, OUTPUT);
  noTone(BUZZER_PIN);
  // Явный сброс состояния, а не расчёт на статическую инициализацию:
  // при повторном вызове initBuzzer() иначе останется s_mode != IDLE со
  // старыми метками времени, и updateBuzzer() тут же оживит звук, хотя
  // noTone() его заглушил. После сброса драйвер гарантированно молчит.
  s_mode = BuzzerMode::IDLE;
  s_alarmSound = false;
  s_alarmPhaseStartMs = 0;
  s_melodyNotes = nullptr;
  s_melodyNoteCount = 0;
  s_melodyNoteIndex = 0;
  s_noteStartMs = 0;
}

void updateBuzzer() {
  uint32_t now = millis();

  if (s_mode == BuzzerMode::ALARM) {
    // смена фазы будильника по расписанию на millis(), без delay()
    uint32_t phaseMs = s_alarmSound ? BUZZER_ALARM_ON_MS : BUZZER_ALARM_OFF_MS;
    if (now - s_alarmPhaseStartMs >= phaseMs) {
      s_alarmSound = !s_alarmSound;
      s_alarmPhaseStartMs = now;
      if (s_alarmSound) {
        tone(BUZZER_PIN, BUZZER_ALARM_FREQ_HZ);
      } else {
        noTone(BUZZER_PIN);
      }
    }
  } else if (s_mode == BuzzerMode::MELODY) {
    // смена ноты по расписанию; после последней ноты — тишина
    if (now - s_noteStartMs >= s_melodyNotes[s_melodyNoteIndex].durationMs) {
      ++s_melodyNoteIndex;
      if (s_melodyNoteIndex >= s_melodyNoteCount) {
        noTone(BUZZER_PIN);
        s_mode = BuzzerMode::IDLE;
      } else {
        buzzerPlayCurrentNote(now);
      }
    }
  }
}

void buzzerAlarmOn() {
  if (s_mode == BuzzerMode::ALARM) {
    return;  // уже включён: повторные вызовы не сбивают ритм
  }
  // Будильник в приоритете: играющая мелодия прекращается без доигрывания
  s_mode = BuzzerMode::ALARM;
  s_alarmSound = true;
  s_alarmPhaseStartMs = millis();
  tone(BUZZER_PIN, BUZZER_ALARM_FREQ_HZ);
}

void buzzerAlarmOff() {
  if (s_mode == BuzzerMode::ALARM) {
    s_mode = BuzzerMode::IDLE;
    noTone(BUZZER_PIN);  // глушим немедленно
  }
}

void buzzerNotify(NotificationId id) {
  // Занят: активный будильник не перебивается уведомлением,
  // повторный вызов во время другой мелодии игнорируется
  if (isBuzzerBusy()) {
    return;
  }
  const BuzzerMelody& melody = BUZZER_MELODIES[static_cast<uint8_t>(id)];
  s_melodyNotes = melody.notes;
  s_melodyNoteCount = melody.count;
  s_melodyNoteIndex = 0;
  s_mode = BuzzerMode::MELODY;
  buzzerPlayCurrentNote(millis());  // первая нота стартует сразу
}

bool isBuzzerBusy() {
  return s_mode != BuzzerMode::IDLE;
}
