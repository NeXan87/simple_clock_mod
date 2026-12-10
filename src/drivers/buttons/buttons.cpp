#include "./buttons.h"

#include <EncButton.h>

#include "config.h"

// Порядок объектов обязан совпадать с порядком ButtonId в buttons.h.
// Режим INPUT, а не INPUT_PULLUP: подтяжка внешняя (10 кОм к 5 В),
// внутренняя включилась бы параллельно и сместила уровень покоя.
// Нажатие = уровень LOW.
static Button buttons[] = {
    Button(BUTTONS_UP_PIN, INPUT, LOW),
    Button(BUTTONS_DOWN_PIN, INPUT, LOW),
    Button(BUTTONS_SELECT_PIN, INPUT, LOW),
};

static_assert(sizeof(buttons) / sizeof(buttons[0]) == BUTTONS_TOTAL,
              "buttons[] size must match BUTTONS_TOTAL in config.h");

void initButtons() {
  // Значения по умолчанию EncButton v3 совпадают с нашими, но задаём
  // явно из config.h, чтобы тайминги не зависели от версии библиотеки
  for (Button &b : buttons) {
    b.setDebTimeout(BUTTONS_DEBOUNCE_MS);
    b.setHoldTimeout(BUTTONS_HOLD_MS);
    b.setStepTimeout(BUTTONS_STEP_MS);
    b.setClickTimeout(BUTTONS_CLICK_MS);
  }
}

void updateButtons() {
  for (Button &b : buttons) {
    b.tick();
  }
}

bool buttonClicked(ButtonId id) {
  return buttons[static_cast<uint8_t>(id)].click();
}

bool buttonHeld(ButtonId id) {
  return buttons[static_cast<uint8_t>(id)].hold();
}

bool buttonStep(ButtonId id) {
  return buttons[static_cast<uint8_t>(id)].step();
}

bool isButtonPressed(ButtonId id) {
  return buttons[static_cast<uint8_t>(id)].pressing();
}

bool buttonMultiClicked(ButtonId id, uint8_t clicks) {
  return buttons[static_cast<uint8_t>(id)].hasClicks(clicks);
}
