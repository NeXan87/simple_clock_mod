#include "./buzzer.h"

#include <Arduino.h>  // tone, noTone, pinMode, millis, pgm_read_* — в PlatformIO подключается явно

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

// ---- мелодия будильника: Super Mario Bros (Overworld), Koji Kondo ----
// Перенос аранжировки Robson Couto (github.com/robsoncouto/arduino-songs),
// финал — «game over»-фраза. 321 нота занимает ~1 КБ, поэтому таблица
// хранится во flash (PROGMEM): в ОЗУ ATmega328 она заняла бы половину
// памяти. Длительности — делители целой ноты: 1 = целая, 2 = половина,
// 4 = четверть, 8 = восьмая; отрицательное значение — пунктирная нота
// (длится в полтора раза дольше). Частота 0 — пауза.

/// Нота мелодии будильника: частота и закодированная длительность.
struct BuzzerAlarmNote {
  uint16_t freqHz;  ///< частота, Гц; 0 = пауза
  int8_t divider;   ///< длительность: 1 = целая, 2 = половина, 4 = четверть, 8 = восьмая; < 0 — пунктирная (×1.5)
};

// частоты нот мелодии будильника, Гц (используемые октавы 4–5)
static constexpr uint16_t BUZZER_ALARM_NOTE_REST = 0;
static constexpr uint16_t BUZZER_ALARM_NOTE_C4 = 262;
static constexpr uint16_t BUZZER_ALARM_NOTE_D4 = 294;
static constexpr uint16_t BUZZER_ALARM_NOTE_E4 = 330;
static constexpr uint16_t BUZZER_ALARM_NOTE_G4 = 392;
static constexpr uint16_t BUZZER_ALARM_NOTE_GS4 = 415;
static constexpr uint16_t BUZZER_ALARM_NOTE_A4 = 440;
static constexpr uint16_t BUZZER_ALARM_NOTE_AS4 = 466;
static constexpr uint16_t BUZZER_ALARM_NOTE_B4 = 494;
static constexpr uint16_t BUZZER_ALARM_NOTE_C5 = 523;
static constexpr uint16_t BUZZER_ALARM_NOTE_D5 = 587;
static constexpr uint16_t BUZZER_ALARM_NOTE_DS5 = 622;
static constexpr uint16_t BUZZER_ALARM_NOTE_E5 = 659;
static constexpr uint16_t BUZZER_ALARM_NOTE_F5 = 698;
static constexpr uint16_t BUZZER_ALARM_NOTE_FS5 = 740;
static constexpr uint16_t BUZZER_ALARM_NOTE_G5 = 784;
static constexpr uint16_t BUZZER_ALARM_NOTE_A5 = 880;

// Таблица нот: {частота, длительность}. Лежит во flash — чтение только через
// alarmNoteRead(), прямой доступ к элементам невозможен
static const BuzzerAlarmNote BUZZER_ALARM_MELODY[] PROGMEM = {
    // такт 1: главная фраза
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_G5, 4},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    // такты 3–6
    {BUZZER_ALARM_NOTE_C5, -4},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_E4, -4},
    {BUZZER_ALARM_NOTE_A4, 4},
    {BUZZER_ALARM_NOTE_B4, 4},
    {BUZZER_ALARM_NOTE_AS4, 8},
    {BUZZER_ALARM_NOTE_A4, 4},
    {BUZZER_ALARM_NOTE_G4, -8},
    {BUZZER_ALARM_NOTE_E5, -8},
    {BUZZER_ALARM_NOTE_G5, -8},
    {BUZZER_ALARM_NOTE_A5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_G5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_E5, 4},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_D5, 8},
    {BUZZER_ALARM_NOTE_B4, -4},
    // такты 3–6 (повтор)
    {BUZZER_ALARM_NOTE_C5, -4},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_E4, -4},
    {BUZZER_ALARM_NOTE_A4, 4},
    {BUZZER_ALARM_NOTE_B4, 4},
    {BUZZER_ALARM_NOTE_AS4, 8},
    {BUZZER_ALARM_NOTE_A4, 4},
    {BUZZER_ALARM_NOTE_G4, -8},
    {BUZZER_ALARM_NOTE_E5, -8},
    {BUZZER_ALARM_NOTE_G5, -8},
    {BUZZER_ALARM_NOTE_A5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_G5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_E5, 4},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_D5, 8},
    {BUZZER_ALARM_NOTE_B4, -4},
    // такты 7–10
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_G5, 8},
    {BUZZER_ALARM_NOTE_FS5, 8},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_DS5, 4},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_GS4, 8},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_C4, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_D5, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_DS5, 4},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_D5, -4},
    {BUZZER_ALARM_NOTE_C5, 2},
    {BUZZER_ALARM_NOTE_REST, 2},
    // такты 7–10 (повтор)
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_G5, 8},
    {BUZZER_ALARM_NOTE_FS5, 8},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_DS5, 4},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_GS4, 8},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_C4, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_D5, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_DS5, 4},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_D5, -4},
    {BUZZER_ALARM_NOTE_C5, 2},
    {BUZZER_ALARM_NOTE_REST, 2},
    // такты 11–12
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_D5, 4},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_G4, 2},
    // такты 13–18
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_D5, 8},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_REST, 1},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_D5, 4},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_G4, 2},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_E5, 4},
    {BUZZER_ALARM_NOTE_G5, 4},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    // такты 19–22
    {BUZZER_ALARM_NOTE_C5, -4},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_E4, -4},
    {BUZZER_ALARM_NOTE_A4, 4},
    {BUZZER_ALARM_NOTE_B4, 4},
    {BUZZER_ALARM_NOTE_AS4, 8},
    {BUZZER_ALARM_NOTE_A4, 4},
    {BUZZER_ALARM_NOTE_G4, -8},
    {BUZZER_ALARM_NOTE_E5, -8},
    {BUZZER_ALARM_NOTE_G5, -8},
    {BUZZER_ALARM_NOTE_A5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_G5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_E5, 4},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_D5, 8},
    {BUZZER_ALARM_NOTE_B4, -4},
    // такты 19–22 (повтор)
    {BUZZER_ALARM_NOTE_C5, -4},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_E4, -4},
    {BUZZER_ALARM_NOTE_A4, 4},
    {BUZZER_ALARM_NOTE_B4, 4},
    {BUZZER_ALARM_NOTE_AS4, 8},
    {BUZZER_ALARM_NOTE_A4, 4},
    {BUZZER_ALARM_NOTE_G4, -8},
    {BUZZER_ALARM_NOTE_E5, -8},
    {BUZZER_ALARM_NOTE_G5, -8},
    {BUZZER_ALARM_NOTE_A5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_G5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_E5, 4},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_D5, 8},
    {BUZZER_ALARM_NOTE_B4, -4},
    // такты 23–30
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_GS4, 4},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_F5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_A4, 2},
    {BUZZER_ALARM_NOTE_D5, -8},
    {BUZZER_ALARM_NOTE_A5, -8},
    {BUZZER_ALARM_NOTE_A5, -8},
    {BUZZER_ALARM_NOTE_A5, -8},
    {BUZZER_ALARM_NOTE_G5, -8},
    {BUZZER_ALARM_NOTE_F5, -8},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_G4, 2},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_GS4, 4},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_F5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_A4, 2},
    {BUZZER_ALARM_NOTE_B4, 8},
    {BUZZER_ALARM_NOTE_F5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_F5, -8},
    {BUZZER_ALARM_NOTE_E5, -8},
    {BUZZER_ALARM_NOTE_D5, -8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_E4, 4},
    {BUZZER_ALARM_NOTE_E4, 8},
    {BUZZER_ALARM_NOTE_C4, 2},
    // такты 23–30 (повтор)
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_GS4, 4},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_F5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_A4, 2},
    {BUZZER_ALARM_NOTE_D5, -8},
    {BUZZER_ALARM_NOTE_A5, -8},
    {BUZZER_ALARM_NOTE_A5, -8},
    {BUZZER_ALARM_NOTE_A5, -8},
    {BUZZER_ALARM_NOTE_G5, -8},
    {BUZZER_ALARM_NOTE_F5, -8},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_G4, 2},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_GS4, 4},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_F5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_A4, 2},
    {BUZZER_ALARM_NOTE_B4, 8},
    {BUZZER_ALARM_NOTE_F5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_F5, -8},
    {BUZZER_ALARM_NOTE_E5, -8},
    {BUZZER_ALARM_NOTE_D5, -8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_E4, 4},
    {BUZZER_ALARM_NOTE_E4, 8},
    {BUZZER_ALARM_NOTE_C4, 2},
    // такты 31–44: реприза
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_D5, 8},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_REST, 1},
    // такт 33
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_D5, 4},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_G4, 2},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_REST, 8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_E5, 4},
    {BUZZER_ALARM_NOTE_G5, 4},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_G4, 4},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_GS4, 4},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_F5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_A4, 2},
    {BUZZER_ALARM_NOTE_D5, -8},
    {BUZZER_ALARM_NOTE_A5, -8},
    {BUZZER_ALARM_NOTE_A5, -8},
    {BUZZER_ALARM_NOTE_A5, -8},
    {BUZZER_ALARM_NOTE_G5, -8},
    {BUZZER_ALARM_NOTE_F5, -8},
    // такт 40
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_G4, 2},
    {BUZZER_ALARM_NOTE_E5, 8},
    {BUZZER_ALARM_NOTE_C5, 4},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_REST, 4},
    {BUZZER_ALARM_NOTE_GS4, 4},
    {BUZZER_ALARM_NOTE_A4, 8},
    {BUZZER_ALARM_NOTE_F5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_A4, 2},
    {BUZZER_ALARM_NOTE_B4, 8},
    {BUZZER_ALARM_NOTE_F5, 4},
    {BUZZER_ALARM_NOTE_F5, 8},
    {BUZZER_ALARM_NOTE_F5, -8},
    {BUZZER_ALARM_NOTE_E5, -8},
    {BUZZER_ALARM_NOTE_D5, -8},
    {BUZZER_ALARM_NOTE_C5, 8},
    {BUZZER_ALARM_NOTE_E4, 4},
    {BUZZER_ALARM_NOTE_E4, 8},
    {BUZZER_ALARM_NOTE_C4, 2},
    // «game over»: финальная фраза
    {BUZZER_ALARM_NOTE_C5, -4},
    {BUZZER_ALARM_NOTE_G4, -4},
    {BUZZER_ALARM_NOTE_E4, 4},
    {BUZZER_ALARM_NOTE_A4, -8},
    {BUZZER_ALARM_NOTE_B4, -8},
    {BUZZER_ALARM_NOTE_A4, -8},
    {BUZZER_ALARM_NOTE_GS4, -8},
    {BUZZER_ALARM_NOTE_AS4, -8},
    {BUZZER_ALARM_NOTE_GS4, -8},
    {BUZZER_ALARM_NOTE_G4, 8},
    {BUZZER_ALARM_NOTE_D4, 8},
    {BUZZER_ALARM_NOTE_E4, -2},
};

static_assert(sizeof(BUZZER_ALARM_MELODY) / sizeof(BUZZER_ALARM_MELODY[0]) == BUZZER_ALARM_NOTE_COUNT,
              "BUZZER_ALARM_MELODY size must match BUZZER_ALARM_NOTE_COUNT in config.h");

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

// Чтение ноты мелодии будильника из PROGMEM.
static BuzzerAlarmNote alarmNoteRead(uint16_t index) {
  BuzzerAlarmNote note{};
  note.freqHz = pgm_read_word(&BUZZER_ALARM_MELODY[index].freqHz);
  note.divider = static_cast<int8_t>(pgm_read_byte(&BUZZER_ALARM_MELODY[index].divider));
  return note;
}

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
  const BuzzerAlarmNote note = alarmNoteRead(s_alarmNoteIndex);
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
  // noTone() его заглушил. После сброса драйвер гарантированно молчит.
  s_mode = BuzzerMode::IDLE;
  s_alarmNoteIndex = 0;
  s_alarmPhase = AlarmPhase::NOTE_SOUND;
  s_alarmPhaseStartMs = 0;
  s_melodyNotes = nullptr;
  s_melodyNoteCount = 0;
  s_melodyNoteIndex = 0;
  s_noteStartMs = 0;
}

void updateBuzzer() {
  uint32_t now = millis();

  if (s_mode == BuzzerMode::ALARM) {
    // смена фазы ноты/повтора по расписанию на millis(), без delay()
    uint32_t phaseMs = 0;
    if (s_alarmPhase == AlarmPhase::REPEAT_GAP) {
      phaseMs = BUZZER_ALARM_REPEAT_PAUSE_MS;
    } else {
      const uint32_t noteMs = alarmNoteDurationMs(alarmNoteRead(s_alarmNoteIndex));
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
