#include <Arduino.h>

#include "drivers/buttons/buttons.h"
#include "utils/debug/debug.h"

void setup() {
  initDebug();
  initButtons();
}

void loop() {
  updateButtons();

  if (buttonClicked(ButtonId::SELECT)) {
    debugPrintlnF("SELECT clicked");
  }
  if (buttonHeld(ButtonId::UP)) {
    debugPrintlnF("UP held");
  }
  if (buttonStep(ButtonId::DOWN)) {
    debugPrintlnF("DOWN step");
  }
}
