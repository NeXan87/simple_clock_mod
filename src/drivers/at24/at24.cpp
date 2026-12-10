#include "./at24.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"

static bool s_ready = false;

void initAt24() {
  Wire.beginTransmission(AT24_I2C_ADDR);
  s_ready = (Wire.endTransmission() == 0);
}

bool isAt24Ready() { return s_ready; }

bool at24Read(uint16_t addr, void *buf, uint16_t len) {
  if (!s_ready || buf == nullptr) {
    return false;
  }
  uint8_t *p = static_cast<uint8_t *>(buf);
  while (len > 0) {
    uint16_t chunk = len;
    if (chunk > AT24_WIRE_CHUNK) {
      chunk = AT24_WIRE_CHUNK;
    }
    Wire.beginTransmission(AT24_I2C_ADDR);
    Wire.write(static_cast<uint8_t>(addr >> 8));
    Wire.write(static_cast<uint8_t>(addr & 0xFF));
    if (Wire.endTransmission(false) != 0) { // repeated start
      return false;
    }
    if (Wire.requestFrom(static_cast<int>(AT24_I2C_ADDR),
                         static_cast<int>(chunk)) != chunk) {
      return false;
    }
    for (uint16_t i = 0; i < chunk; ++i) {
      p[i] = Wire.read();
    }
    p += chunk;
    addr += chunk;
    len -= chunk;
  }
  return true;
}

static bool at24WritePage(uint16_t addr, const uint8_t *data, uint16_t len) {
  Wire.beginTransmission(AT24_I2C_ADDR);
  Wire.write(static_cast<uint8_t>(addr >> 8));
  Wire.write(static_cast<uint8_t>(addr & 0xFF));
  Wire.write(data, len);
  if (Wire.endTransmission() != 0) {
    return false;
  }
  // ack-polling: чип NACKит шину, пока пишет страницу (до 10 мс)
  uint32_t start = millis();
  while (millis() - start < AT24_WRITE_TIMEOUT_MS) {
    Wire.beginTransmission(AT24_I2C_ADDR);
    if (Wire.endTransmission() == 0) {
      return true;
    }
  }
  return false;
}

bool at24Write(uint16_t addr, const void *buf, uint16_t len) {
  if (!s_ready || buf == nullptr) {
    return false;
  }
  const uint8_t *p = static_cast<const uint8_t *>(buf);
  while (len > 0) {
    // запись не переходит границу страницы: чип заворачивает адрес внутри
    // страницы
    uint16_t chunk = AT24_PAGE_SIZE - (addr % AT24_PAGE_SIZE);
    if (chunk > len) {
      chunk = len;
    }
    if (chunk > AT24_WIRE_CHUNK) {
      chunk = AT24_WIRE_CHUNK;
    }
    if (!at24WritePage(addr, p, chunk)) {
      return false;
    }
    p += chunk;
    addr += chunk;
    len -= chunk;
  }
  return true;
}
