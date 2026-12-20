#include "Wire.h"

// Реализация mock-транспорта I2C: единственный экземпляр Wire живёт здесь,
// ds3231.cpp и тесты используют его через extern-объявление в Wire.h.

namespace {
constexpr uint8_t TIME_WRITE_REG = 0x00;
constexpr uint8_t TIME_WRITE_BYTES = 8;  // указатель регистра + 7 байт времени
}  // namespace

void TwoWire::begin() {
  txLength = 0;
  readRemaining = 0;
}

void TwoWire::beginTransmission(uint8_t address) {
  (void)address;
  txLength = 0;
}

void TwoWire::write(uint8_t value) {
  if (txLength < REG_COUNT) {
    txBuffer[txLength++] = value;
  }
}

uint8_t TwoWire::endTransmission(uint8_t stop) {
  (void)stop;
  if (busFault || txLength == 0) {
    return 2;  // NACK: транзакция не принята
  }
  const uint8_t start = txBuffer[0];
  for (uint8_t i = 1; i < txLength; ++i) {
    registerMap[(start + i - 1) % REG_COUNT] = txBuffer[i];
  }
  regPointer = (start + txLength - 1) % REG_COUNT;
  if (start == TIME_WRITE_REG && txLength == TIME_WRITE_BYTES) {
    ++writeCount;
  }
  return 0;
}

uint8_t TwoWire::requestFrom(uint8_t address, uint8_t count) {
  (void)address;
  if (busFault) {
    return 0;
  }
  readRemaining = count;
  return count;
}

int TwoWire::available() const {
  return readRemaining;
}

int TwoWire::read() {
  if (readRemaining == 0) {
    return -1;
  }
  --readRemaining;
  const uint8_t value = registerMap[regPointer];
  regPointer = (regPointer + 1) % REG_COUNT;
  return value;
}

void TwoWire::testReset() {
  for (uint8_t& reg : registerMap) {
    reg = 0;
  }
  txLength = 0;
  readRemaining = 0;
  regPointer = 0;
  busFault = false;
  writeCount = 0;
}

void TwoWire::testSetRegister(uint8_t reg, uint8_t value) {
  if (reg < REG_COUNT) {
    registerMap[reg] = value;
  }
}

uint8_t TwoWire::testGetRegister(uint8_t reg) {
  return reg < REG_COUNT ? registerMap[reg] : 0;
}

void TwoWire::testSetBusFault(bool on) {
  busFault = on;
}

uint8_t TwoWire::testGetWriteCount() const {
  return writeCount;
}

TwoWire Wire;