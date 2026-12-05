#include "utils/debug/debug.h"

#include "config.h"

void initDebug() {
#if DEBUG_MODE
  Serial.begin(DEBUG_BAUD_RATE);
#endif
}
