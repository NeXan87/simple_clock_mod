#include "./second_dots.h"

#include <Arduino.h>

#include "drivers/ds3231/ds3231.h"

#include "config.h"

// Полный цикл мигания обязан занимать ровно одну секунду
static_assert(SECOND_DOTS_FADE_IN_MS + SECOND_DOTS_HOLD_MS + SECOND_DOTS_FADE_OUT_MS + SECOND_DOTS_DARK_MS == 1000,
              "Second dots cycle phases must sum to 1000 ms");

static_assert(SECOND_DOTS_PWM_RES == 8, "Second dots driver assumes 8-bit analogWrite");

// дефолты калибровки (Pr08–Pr10): пик мигания обязан быть ненулевым — ночное
// приглушение делит на него; ночь не может быть ярче дня. Для правимых в
// редакторе параметров значений те же инварианты соблюдают сеттеры уровней
// и dotsApplyNightDim()
static_assert(SECOND_DOTS_BLINK_LEVEL > 0, "Default SECOND_DOTS_BLINK_LEVEL must be positive");
static_assert(SECOND_DOTS_NIGHT_LEVEL <= SECOND_DOTS_BLINK_LEVEL,
              "Default night level must not exceed day blink level");

static constexpr uint16_t SECOND_DOTS_CYCLE_MS =
    SECOND_DOTS_FADE_IN_MS + SECOND_DOTS_HOLD_MS + SECOND_DOTS_FADE_OUT_MS + SECOND_DOTS_DARK_MS;

// ---- калибровка (Pr08–Pr10): дефолты из config.h, правится сеттерами через
// settingsApplyAll() — в setup() он вызывается ПОСЛЕ initSecondDots(), поэтому
// init уровни не сбрасывает; применяется с ближайшим пересчётом ШИМ ----
static uint8_t s_blinkLevel = SECOND_DOTS_BLINK_LEVEL;  // пиковая яркость мигания (Pr08)
static uint8_t s_forceLevel = SECOND_DOTS_FORCE_LEVEL;  // яркость форс-режима (Pr09)
static uint8_t s_nightLevel = SECOND_DOTS_NIGHT_LEVEL;  // ночная яркость мигания/форса (Pr10)

static SecondDotsMode s_mode = SecondDotsMode::FORCE_ON;  // старт: горят
static bool s_startHold = true;                           // стартовая фаза «непрерывно светиться»
static uint32_t s_holdStartMs = 0;
static bool s_nightDim = false;
static uint32_t s_cycleStartMs = 0;  // старт текущего цикла мигания
static uint8_t s_lastSecond = 255;   // 255 — «секунду ещё не читали»

// Яркость мигания в текущий момент цикла (линейные фазы, 0 на тёмной фазе)
static uint8_t dotsBlinkLevel(uint32_t elapsed) {
  if (elapsed < SECOND_DOTS_FADE_IN_MS) {
    return (uint8_t)((uint16_t)s_blinkLevel * elapsed / SECOND_DOTS_FADE_IN_MS);
  }
  elapsed -= SECOND_DOTS_FADE_IN_MS;
  if (elapsed < SECOND_DOTS_HOLD_MS) {
    return s_blinkLevel;
  }
  elapsed -= SECOND_DOTS_HOLD_MS;
  if (elapsed < SECOND_DOTS_FADE_OUT_MS) {
    return (uint8_t)((uint16_t)s_blinkLevel * (SECOND_DOTS_FADE_OUT_MS - elapsed) / SECOND_DOTS_FADE_OUT_MS);
  }
  return 0;  // тёмная фаза
}

// Ночное приглушение: кривая яркости (дневной пик — s_blinkLevel (Pr08) или
// s_forceLevel (Pr09)) пропорционально приводится к ночному пику s_nightLevel
// (Pr10) — точки и ночью мигают, только тусклее. Умножение в uint16_t:
// 255 * 255 < 65536, переполнения нет. Нулевой дневной пик даёт нулевой
// ночной масштаб (защита деления на ноль: параметр Pr08 правится).
static uint8_t dotsApplyNightDim(uint8_t level) {
  if (!s_nightDim) {
    return level;
  }
  if (s_blinkLevel == 0) {
    return 0;  // дневной пик нулевой — ночной масштаб тоже нулевой
  }
  return (uint8_t)((uint16_t)level * s_nightLevel / s_blinkLevel);
}

// Вывод: чистый LOW вместо analogWrite(0), чтобы ШИМ-генератор не гонялся
// вхолостую
static void dotsWrite(uint8_t level) {
  if (level == 0) {
    digitalWrite(SECOND_DOTS_PIN, LOW);
  } else {
    analogWrite(SECOND_DOTS_PIN, level);
  }
}

void initSecondDots() {
  pinMode(SECOND_DOTS_PIN, OUTPUT);
  s_mode = SecondDotsMode::FORCE_ON;
  s_startHold = true;
  s_holdStartMs = millis();
  s_nightDim = false;
  s_cycleStartMs = millis();
  s_lastSecond = 255;
  dotsWrite(s_forceLevel);  // светим не дожидаясь первого update()
}

void updateSecondDots() {
  switch (s_mode) {
  case SecondDotsMode::OFF:
    dotsWrite(0);
    break;

  case SecondDotsMode::FORCE_ON:
    if (s_startHold && millis() - s_holdStartMs >= SECOND_DOTS_INIT_ON_MS) {
      s_startHold = false;
      s_mode = SecondDotsMode::BLINK;
      s_lastSecond = 255;  // цикл начнётся со следующей секундой RTC
      s_cycleStartMs = millis();
    } else {
      dotsWrite(dotsApplyNightDim(s_forceLevel));
    }
    break;

  case SecondDotsMode::BLINK: {
    // перезапуск цикла: по смене секунды RTC, а без RTC — по своему таймеру
    if (isDs3231Ok()) {
      uint8_t sec = ds3231GetSecond();
      if (sec != s_lastSecond) {
        s_lastSecond = sec;
        s_cycleStartMs = millis();
      }
    } else {
      // 255 вернёт первый же прочитанный RTC-секундный отсчёт —
      // цикл перезапустится и синхронизация возобновится сама
      s_lastSecond = 255;
      if (millis() - s_cycleStartMs >= SECOND_DOTS_CYCLE_MS) {
        s_cycleStartMs = millis();
      }
    }
    uint32_t elapsed = millis() - s_cycleStartMs;
    dotsWrite(dotsApplyNightDim(dotsBlinkLevel(elapsed)));
    break;
  }
  }
}

void secondDotsBlinkOn() {
  if (s_mode != SecondDotsMode::BLINK) {
    s_mode = SecondDotsMode::BLINK;
    s_lastSecond = 255;  // цикл начнётся заново со следующей секундой RTC
    s_cycleStartMs = millis();
  }
  s_startHold = false;
}

void secondDotsBlinkOff() {
  if (s_mode != SecondDotsMode::OFF) {
    s_mode = SecondDotsMode::OFF;
  }
  s_startHold = false;
}

void secondDotsForceOn() {
  if (s_mode != SecondDotsMode::FORCE_ON) {
    s_mode = SecondDotsMode::FORCE_ON;
  }
  s_startHold = false;
}

void secondDotsForceOff() {
  secondDotsBlinkOff();
}

SecondDotsMode secondDotsGetMode() {
  return s_mode;
}

void secondDotsSetNightDim(bool on) {
  s_nightDim = on;
}

void secondDotsSetBlinkLevel(uint8_t level) {
  // Pr08 не может быть меньше Pr10 (ночь не ярче дня): подтягивается вверх
  s_blinkLevel = (level < s_nightLevel) ? s_nightLevel : level;
}

void secondDotsSetForceLevel(uint8_t level) {
  s_forceLevel = level;
}

void secondDotsSetNightLevel(uint8_t level) {
  s_nightLevel = level;
  if (s_blinkLevel < s_nightLevel) {
    s_blinkLevel = s_nightLevel;  // дневной пик подтягивается к ночной яркости
  }
}
