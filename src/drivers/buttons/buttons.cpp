#include "./buttons.h"

#include <Arduino.h>

#include "config.h"

// Порядок констант обязан совпадать с порядком ButtonId в buttons.h.
// Режим INPUT, а не INPUT_PULLUP: подтяжка внешняя (10 кОм к 5 В),
// внутренняя включилась бы параллельно и сместила уровень покоя.
// Нажатие = уровень LOW.
static constexpr uint8_t BTN_PINS[BUTTONS_TOTAL] = {BUTTONS_UP_PIN, BUTTONS_DOWN_PIN, BUTTONS_SELECT_PIN};
static_assert(sizeof(BTN_PINS) / sizeof(BTN_PINS[0]) == BUTTONS_TOTAL,
              "BTN_PINS[] size must match BUTTONS_TOTAL in config.h");

// Состояние одной кнопки: дребезг, клик, удержание, импульсное удержание,
// серия кликов. События (ev*) живут от updateButtons() до следующего
// вызова — по соглашению проекта «событие один раз на тик».
struct BtnState {
  bool pressed;     // состояние после гашения дребезга
  bool raw;         // последний опрошенный уровень пина
  bool debouncing;  // идёт отсчёт стабилизации нового уровня
  bool holdFired;   // hold в текущем нажатии уже сработал
  bool waiting;     // серия кликов не закрыта, ждём следующий клик
  bool multiAvail;  // серия закрыта, multiCount валиден до следующего тика
  bool evClick;
  bool evHold;
  bool evStep;
  uint8_t clicks;       // кликов в незакрытой серии
  uint8_t multiCount;   // кликов в закрытой серии
  uint32_t debStart;    // момент смены уровня пина
  uint32_t pressStart;  // момент фиксации нажатия
  uint32_t waitStart;   // момент последнего отпускания в серии
  uint32_t stepMark;    // база отсчёта следующего степа
};

static BtnState s_st[BUTTONS_TOTAL] = {};
static bool s_eventsSuppressed = false;

void initButtons() {
  const uint32_t now = millis();
  for (uint8_t i = 0; i < BUTTONS_TOTAL; i++) {
    pinMode(BTN_PINS[i], INPUT);
    s_st[i].raw = (digitalRead(BTN_PINS[i]) == LOW);
    s_st[i].pressed = s_st[i].raw;
    // кнопка, зажатая на момент старта, не должна выдать ложный hold сразу
    // после включения: база отсчёта — момент init
    s_st[i].pressStart = now;
  }
}

void updateButtons() {
  const uint32_t now = millis();

  for (uint8_t i = 0; i < BUTTONS_TOTAL; i++) {
    BtnState& s = s_st[i];

    // события прошлой итерации живут до этого места — сброс в начале тика
    s.evClick = false;
    s.evHold = false;
    s.evStep = false;
    s.multiAvail = false;

    // дребезг: смена уровня стартует отсчёт стабилизации нового уровня
    const bool raw = (digitalRead(BTN_PINS[i]) == LOW);
    if (raw != s.raw) {
      s.raw = raw;
      s.debStart = now;
      s.debouncing = true;
    }
    if (s.debouncing && (now - s.debStart) >= BUTTONS_DEBOUNCE_MS) {
      s.debouncing = false;
      if (raw != s.pressed) {
        if (raw) {
          // нажатие: незакрытая серия продолжается (клик в неё допишется)
          s.pressed = true;
          s.pressStart = now;
          s.holdFired = false;
          s.waiting = false;
        } else {
          // отпускание
          s.pressed = false;
          if ((now - s.pressStart) < BUTTONS_HOLD_MS) {
            s.clicks++;
            s.evClick = true;
            s.waitStart = now;
            s.waiting = true;
          } else {
            // отпускание после удержания: серия закрыта без мультиклика
            s.clicks = 0;
            s.waiting = false;
          }
        }
      }
    }

    if (s.pressed) {
      if (!s.holdFired && (now - s.pressStart) >= BUTTONS_HOLD_MS) {
        s.holdFired = true;
        s.evHold = true;
        s.clicks = 0;  // удержание гасит серию кликов
        s.waiting = false;
        s.stepMark = now;  // первый степ — через BUTTONS_STEP_MS после hold
      }
      if (s.holdFired && (now - s.stepMark) >= BUTTONS_STEP_MS) {
        s.stepMark = now;
        s.evStep = true;
      }
    } else if (s.waiting && (now - s.waitStart) >= BUTTONS_CLICK_MS) {
      // серия закрыта по паузе: стало известно точное число кликов
      s.waiting = false;
      s.multiAvail = true;
      s.multiCount = s.clicks;
      s.clicks = 0;
    }
  }
}

void buttonsSetEventsSuppressed(bool suppressed) {
  s_eventsSuppressed = suppressed;
  for (uint8_t i = 0; i < BUTTONS_TOTAL; i++) {
    BtnState& state = s_st[i];
    state.evClick = false;
    state.evHold = false;
    state.evStep = false;
    state.clicks = 0;
    state.multiCount = 0;
    state.multiAvail = false;
    state.waiting = false;
    if (state.pressed) {
      state.holdFired = true;
    }
  }
}

bool buttonClicked(ButtonId id) {
  return !s_eventsSuppressed && s_st[static_cast<uint8_t>(id)].evClick;
}

bool buttonHeld(ButtonId id) {
  return !s_eventsSuppressed && s_st[static_cast<uint8_t>(id)].evHold;
}

bool buttonStep(ButtonId id) {
  return !s_eventsSuppressed && s_st[static_cast<uint8_t>(id)].evStep;
}

bool isButtonPressed(ButtonId id) {
  return s_st[static_cast<uint8_t>(id)].pressed;
}

bool buttonMultiClicked(ButtonId id, uint8_t clicks) {
  const BtnState& s = s_st[static_cast<uint8_t>(id)];
  return !s_eventsSuppressed && s.multiAvail && (s.multiCount == clicks);
}
