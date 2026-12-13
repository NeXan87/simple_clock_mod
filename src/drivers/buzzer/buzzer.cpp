#include "./buzzer.h"

#include <Arduino.h>  // tone, noTone, pinMode, millis — в PlatformIO подключается явно

#include "config.h"

#include "./buzzer_alarm_melody.h"
#include "./buzzer_greeting_melody.h"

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
  ALARM,   // мелодия будильника по кругу
  MELODY,  // разовая мелодия-уведомление
};

// Фаза ноты будильника: нота звучит BUZZER_ALARM_NOTE_FILL_PCT своей
// длительности, остаток — короткая тишина, разделяющая соседние ноты
enum class AlarmPhase : uint8_t {
  NOTE_SOUND,  // звучит текущая нота
  NOTE_TAIL,   // хвост ноты: тишина до конца её длительности
  REPEAT_GAP   // пауза BUZZER_ALARM_REPEAT_PAUSE_MS между повторами мелодии
};

static BuzzerMode s_mode = BuzzerMode::IDLE;              // при старте — тишина
static uint16_t s_alarmNoteIndex = 0;                     // индекс текущей ноты мелодии будильника
static AlarmPhase s_alarmPhase = AlarmPhase::NOTE_SOUND;  // фаза текущей ноты будильника
static uint32_t s_alarmPhaseStartMs = 0;                  // время начала текущей фазы будильника
static const BuzzerNote* s_melodyNotes = nullptr;         // ноты играющей мелодии
static uint8_t s_melodyNoteCount = 0;                     // количество нот играющей мелодии
static uint8_t s_melodyNoteIndex = 0;                     // индекс текущей ноты
static uint32_t s_noteStartMs = 0;                        // время начала текущей ноты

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

// ---- движок мелодии будильника ----

// Полная длительность ноты в мс: целая нота = 4 четверти при темпе
// BUZZER_ALARM_TEMPO, пунктирные (divider < 0) — в полтора раза дольше
static uint32_t alarmNoteDurationMs(const BuzzerAlarmNote& note) {
  const uint8_t divider = static_cast<uint8_t>(note.divider < 0 ? -note.divider : note.divider);
  const uint32_t wholeNoteMs = (60000UL * 4U) / BUZZER_ALARM_TEMPO;
  uint32_t durationMs = wholeNoteMs / divider;
  if (note.divider < 0) {
    durationMs += durationMs / 2U;
  }
  return durationMs;
}

// Запуск звучания ноты будильника s_alarmNoteIndex: частота 0 = пауза
static void alarmNoteStart(uint32_t now) {
  const BuzzerAlarmNote note = buzzerAlarmNoteRead(s_alarmNoteIndex);
  s_alarmPhase = AlarmPhase::NOTE_SOUND;
  s_alarmPhaseStartMs = now;
  if (note.freqHz == 0) {
    noTone(BUZZER_PIN);
  } else {
    tone(BUZZER_PIN, note.freqHz);
  }
}

void initBuzzer() {
  pinMode(BUZZER_PIN, OUTPUT);
  noTone(BUZZER_PIN);
  // Явный сброс состояния, а не расчёт на статическую инициализацию:
  // при повторном вызове initBuzzer() иначе останется s_mode != IDLE со
  // старыми метками времени, и updateBuzzer() тут же оживит звук, хотя
  // noTone() его заглушил. После сброса — тишина; нарушить её может только
  // запуск приветствия ниже.
  s_mode = BuzzerMode::IDLE;
  s_alarmNoteIndex = 0;
  s_alarmPhase = AlarmPhase::NOTE_SOUND;
  s_alarmPhaseStartMs = 0;
  s_melodyNotes = nullptr;
  s_melodyNoteCount = 0;
  s_melodyNoteIndex = 0;
  s_noteStartMs = 0;
#if BUZZER_GREETING_ENABLED
  // Тест буззера: мелодия-приветствие сразу после сброса. Играет
  // неблокирующе — движок MELODY доиграет её в updateBuzzer() из loop();
  // всё это время isBuzzerBusy() истинен, уведомления игнорируются.
  const BuzzerMelody& melody = buzzerGreetingMelody();
  s_melodyNotes = melody.notes;
  s_melodyNoteCount = melody.count;
  s_melodyNoteIndex = 0;
  s_mode = BuzzerMode::MELODY;
  buzzerPlayCurrentNote(millis());  // первая нота стартует сразу
#endif
}

void updateBuzzer() {
  uint32_t now = millis();

  if (s_mode == BuzzerMode::ALARM) {
    // смена фазы ноты/повтора по расписанию на millis(), без delay()
    uint32_t phaseMs = 0;
    if (s_alarmPhase == AlarmPhase::REPEAT_GAP) {
      phaseMs = BUZZER_ALARM_REPEAT_PAUSE_MS;
    } else {
      const uint32_t noteMs = alarmNoteDurationMs(buzzerAlarmNoteRead(s_alarmNoteIndex));
      const uint32_t soundMs = (noteMs * BUZZER_ALARM_NOTE_FILL_PCT) / 100U;
      phaseMs = (s_alarmPhase == AlarmPhase::NOTE_SOUND) ? soundMs : (noteMs - soundMs);
    }
    if (now - s_alarmPhaseStartMs >= phaseMs) {
      s_alarmPhaseStartMs = now;
      switch (s_alarmPhase) {
      case AlarmPhase::NOTE_SOUND:
        noTone(BUZZER_PIN);  // нота отзвучала — хвост-тишина до конца длительности
        s_alarmPhase = AlarmPhase::NOTE_TAIL;
        break;
      case AlarmPhase::NOTE_TAIL:
        ++s_alarmNoteIndex;
        if (s_alarmNoteIndex >= BUZZER_ALARM_NOTE_COUNT) {
          // мелодия доиграла до конца: пауза и новый круг
          s_alarmNoteIndex = 0;
          s_alarmPhase = AlarmPhase::REPEAT_GAP;
        } else {
          alarmNoteStart(now);
        }
        break;
      case AlarmPhase::REPEAT_GAP:
        alarmNoteStart(now);
        break;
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
  s_alarmNoteIndex = 0;
  alarmNoteStart(millis());  // первая нота стартует сразу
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
