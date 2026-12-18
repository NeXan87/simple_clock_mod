#pragma once

#include <stdint.h>

// Хост-заглушка <avr/pgmspace.h>: на хосте PROGMEM-таблицы лежат в обычной
// памяти, чтение — прямое разыменование адреса.
#ifndef PROGMEM
#define PROGMEM
#endif

// Имя совпадает с API avr-libc (lower snake case): драйверы используют один
// и тот же код чтения PROGMEM на AVR и на хосте. camelBack здесь намеренно
// не применяется — это исключение для совместимости с avr-libc.
inline uint8_t pgm_read_byte(const void* address) {  // NOLINT(readability-identifier-naming)
  return *static_cast<const uint8_t*>(address);
}