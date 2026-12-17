#include "./cycle_value.h"

int16_t cycleValue(int16_t value, int16_t minValue, int16_t maxValue, int8_t delta) {
  value += delta;
  if (value > maxValue) {
    return minValue;
  }
  if (value < minValue) {
    return maxValue;
  }
  return value;
}
