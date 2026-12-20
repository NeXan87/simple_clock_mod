#pragma once

#include <stdint.h>

#define A3    17
#define INPUT 0

unsigned long millis();
int analogRead(uint8_t pin);
void pinMode(uint8_t pin, uint8_t mode);
