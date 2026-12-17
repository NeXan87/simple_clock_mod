#include "./num_view.h"

#include "drivers/max72xx/max72xx.h"

// Формат «4 цифры + '\0'» для displaySetPrimaryOverride(): ведущие нули
// добираются делением, 705 → "0705".
void numViewShow(uint16_t value) {
  char buf[5];
  buf[0] = static_cast<char>('0' + ((value / 1000) % 10));
  buf[1] = static_cast<char>('0' + ((value / 100) % 10));
  buf[2] = static_cast<char>('0' + ((value / 10) % 10));
  buf[3] = static_cast<char>('0' + (value % 10));
  buf[4] = '\0';
  displaySetPrimaryOverride(buf);
}

void numViewShowPair(uint8_t high, uint8_t low) {
  numViewShow((static_cast<uint16_t>(high) * 100U) + low);
}