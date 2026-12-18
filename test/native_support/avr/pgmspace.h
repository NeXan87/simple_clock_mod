#pragma once

#include <stdint.h>

// Хост-заглушка <avr/pgmspace.h>: на хосте PROGMEM-таблицы лежат в обычной
// памяти, чтение — прямое разыменование адреса.
#ifndef PROGMEM
#define PROGMEM
#endif

inline uint8_t pgm_read_byte(const void* address) {
  return *static_cast<const uint8_t*>(address);
}