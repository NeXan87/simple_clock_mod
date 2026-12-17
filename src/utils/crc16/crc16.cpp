#include "./crc16.h"

uint16_t crc16Modbus(const uint8_t* data, uint16_t len) {
  uint16_t crc = 0xFFFF;
  while ((len--) != 0U) {
    crc ^= static_cast<uint16_t>(*data++);
    for (uint8_t i = 0; i < 8; ++i) {
      crc = ((crc & 1) != 0U) ? (crc >> 1) ^ 0xA001 : (crc >> 1);
    }
  }
  return crc;
}
