#include "./buzzer.h"

#include <Arduino.h>  // tone, noTone, pinMode, millis — в PlatformIO подключается явно

#include <avr/pgmspace.h>  // PROGMEM, pgm_read_*

#include "config.h"

#include "./buzzer_alarm_melody.h"
#include "./buzzer_greeting_melody.h"
#include "./buzzer_lunch_end_melody.h"
#include "./buzzer_lunch_start_melody.h"
#include "./buzzer_save_ok_melody.h"
#include "./buzzer_shift_end_melody.h"
#include "./buzzer_shift_start_melody.h"

// ---- мелодии-уведомления ----

// Таблица мелодий-уведомлений: индекс == NotificationId (buzzer.h). Ноты
// каждой мелодии живут в своём модуле buzzer_*_melody во flash (PROGMEM,
// читаются в этом файле через pgm_read_word), там же static_assert
// о длительности (лимит BUZZER_MELODY_MAX_MS из config.h). Заполняется до
// main() копиями BuzzerMelody {указатель, счётчик} из аксессоров модулей.
static const BuzzerMelody s_notificationMelodies[] = {
    buzzerShiftStartMelody(), buzzerLunchStartMelody(), buzzerLunchEndMelody(),
    buzzerShiftEndMelody(),   buzzerSaveOkMelody(),
};

// Согласованность таблицы и enum: мелодий ровно столько, сколько значений
// NotificationId — иначе индексация в buzzerNotify() выйдет за границу
static_assert(sizeof(s_notificationMelodies) / sizeof(s_notificationMelodies[0]) ==
                  static_cast<uint8_t>(NotificationId::SAVE_OK) + 1,
              "s_notificationMelodies must cover all NotificationId values");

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
static bool s_enabled = true;  // динамик включён; применяется settingsApplyAll() до initBuzzer()

// Единая точка вывода звука: при выключенном динамике (Pr01) запуск ноты
// игнорируется, глушение выполняется всегда. Включение слышно со следующей
// ноты: заглушённая нота не возобновляется.
static void buzzerSoundOn(uint16_t freqHz) {
  if (s_enabled) {
    tone(BUZZER_PIN, freqHz);
  }
}

static void buzzerSoundOff() {
  noTone(BUZZER_PIN);
}

// Запуск текущей ноты мелодии: частота 0 = пауза. Ноты лежат во flash
// (PROGMEM) — чтение только через pgm_read_word по адресу поля.
static void buzzerPlayCurrentNote(uint32_t now) {
  const uint16_t freqHz = pgm_read_word(&s_melodyNotes[s_melodyNoteIndex].freqHz);
  if (freqHz == 0) {
    buzzerSoundOff();
  } else {
    buzzerSoundOn(freqHz);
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
    buzzerSoundOff();
  } else {
    buzzerSoundOn(note.freqHz);
  }
}

void initBuzzer() {
  pinMode(BUZZER_PIN, OUTPUT);
  buzzerSoundOff();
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
  if (isBuzzerEnabled()) {
    // Тест буззера: мелодия-приветствие сразу после сброса. Играет
    // неблокирующе — движок MELODY доиграет её в updateBuzzer() из loop();
    // всё это время isBuzzerBusy() истинен, уведомления игнорируются.
    // При выключенном динамике (Pr01) приветствие не запускаем вовсе.
    const BuzzerMelody& melody = buzzerGreetingMelody();
    s_melodyNotes = melody.notes;
    s_melodyNoteCount = melody.count;
    s_melodyNoteIndex = 0;
    s_mode = BuzzerMode::MELODY;
    buzzerPlayCurrentNote(millis());  // первая нота стартует сразу
  }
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
        buzzerSoundOff();  // нота отзвучала — хвост-тишина до конца длительности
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
    if (now - s_noteStartMs >= pgm_read_word(&s_melodyNotes[s_melodyNoteIndex].durationMs)) {
      ++s_melodyNoteIndex;
      if (s_melodyNoteIndex >= s_melodyNoteCount) {
        buzzerSoundOff();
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
    buzzerSoundOff();  // глушим немедленно
  }
}

void buzzerNotify(NotificationId id) {
  // Занят: активный будильник не перебивается уведомлением,
  // повторный вызов во время другой мелодии игнорируется
  if (isBuzzerBusy()) {
    return;
  }
  const BuzzerMelody& melody = s_notificationMelodies[static_cast<uint8_t>(id)];
  s_melodyNotes = melody.notes;
  s_melodyNoteCount = melody.count;
  s_melodyNoteIndex = 0;
  s_mode = BuzzerMode::MELODY;
  buzzerPlayCurrentNote(millis());  // первая нота стартует сразу
}

void buzzerSetEnabled(bool on) {
  s_enabled = on;
  if (!on) {
    buzzerSoundOff();  // играющий звук глушится немедленно
  }
}

bool isBuzzerEnabled() {
  return s_enabled;
}

bool isBuzzerBusy() {
  return s_mode != BuzzerMode::IDLE;
}
