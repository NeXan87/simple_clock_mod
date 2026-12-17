#include "./at24.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"

static bool s_ready = false;
static uint32_t s_nextProbeMs = 0;

static void markAt24Unavailable() {
  s_ready = false;
  s_nextProbeMs = millis() + AT24_RETRY_MS;
}

static bool probeAt24() {
  Wire.beginTransmission(AT24_I2C_ADDR);
  s_ready = (Wire.endTransmission() == 0);
  s_nextProbeMs = millis() + AT24_RETRY_MS;
  return s_ready;
}

static bool at24IsRangeValid(uint16_t addr, uint16_t len) {
  return addr < AT24_CAPACITY_BYTES && len <= AT24_CAPACITY_BYTES - addr;
}

void initAt24() {
  probeAt24();
}

bool isAt24Ready() {
  if (!s_ready && static_cast<int32_t>(millis() - s_nextProbeMs) >= 0) {
    probeAt24();
  }
  return s_ready;
}

bool at24Read(uint16_t addr, void* buf, uint16_t len) {
  if (buf == nullptr || !at24IsRangeValid(addr, len) || !isAt24Ready()) {
    return false;
  }
  uint8_t* p = static_cast<uint8_t*>(buf);
  while (len > 0) {
    uint16_t chunk = len;
    if (chunk > AT24_WIRE_CHUNK) {
      chunk = AT24_WIRE_CHUNK;
    }
    Wire.beginTransmission(AT24_I2C_ADDR);
    Wire.write(static_cast<uint8_t>(addr >> 8));
    Wire.write(static_cast<uint8_t>(addr & 0xFF));
    if (Wire.endTransmission(0U) != 0) {  // repeated start
      markAt24Unavailable();
      return false;
    }
    if (Wire.requestFrom(AT24_I2C_ADDR, static_cast<int>(chunk)) != chunk) {
      markAt24Unavailable();
      return false;
    }
    for (uint16_t i = 0; i < chunk; ++i) {
      if (Wire.available() == 0) {
        markAt24Unavailable();
        return false;
      }
      p[i] = Wire.read();
    }
    p += chunk;
    addr += chunk;
    len -= chunk;
  }
  return true;
}

static bool at24WritePage(uint16_t addr, const uint8_t* data, uint16_t len) {
  Wire.beginTransmission(AT24_I2C_ADDR);
  Wire.write(static_cast<uint8_t>(addr >> 8));
  Wire.write(static_cast<uint8_t>(addr & 0xFF));
  Wire.write(data, len);
  if (Wire.endTransmission() != 0) {
    markAt24Unavailable();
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
  markAt24Unavailable();
  return false;
}

bool at24Write(uint16_t addr, const void* buf, uint16_t len) {
  if (buf == nullptr || !at24IsRangeValid(addr, len) || !isAt24Ready()) {
    return false;
  }
  const uint8_t* p = static_cast<const uint8_t*>(buf);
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
