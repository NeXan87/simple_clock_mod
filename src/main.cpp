#include <Arduino.h>

#include "drivers/buttons/buttons.h"

void setup() {
  Serial.begin(115200);
  initButtons();
}

void loop() {
  updateButtons();

  if (buttonClicked(ButtonId::SELECT)) {
    Serial.println("SELECT clicked");
  }
  if (buttonHeld(ButtonId::UP)) {
    Serial.println("UP held");
  }
  if (buttonStep(ButtonId::DOWN)) {
    Serial.println("DOWN step");
  }
}
