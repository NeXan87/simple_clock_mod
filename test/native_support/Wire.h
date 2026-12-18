#pragma once

#include <stdint.h>

// Хост-заглушка Wire.h для native-тестов: имитирует I2C-транспорт на уровне
// байтов. Тесты программируют карту регистров чипа и отказ шины через методы
// test*, драйвер видит обычный Arduino API.
class TwoWire {
 public:
  void begin();
  void beginTransmission(uint8_t address);
  void write(uint8_t value);
  uint8_t endTransmission(uint8_t stop = 1);
  uint8_t requestFrom(uint8_t address, uint8_t count);
  int available();
  int read();

  // ---- сервисные хуки тестов (не часть Arduino API) ----
  void testReset();                     // чистые регистры, исправная шина
  void testSetRegister(uint8_t reg, uint8_t value);
  uint8_t testGetRegister(uint8_t reg);
  void testSetBusFault(bool on);        // NACK на любую транзакцию
  uint8_t testGetWriteCount();          // успешные записи времени/даты (reg 0x00, 7 байт)

 private:
  static constexpr uint8_t REG_COUNT = 19;  // карта DS3231 0x00..0x12
  uint8_t registerMap[REG_COUNT] = {};
  uint8_t txBuffer[REG_COUNT] = {};
  uint8_t txLength = 0;
  uint8_t regPointer = 0;  // указатель регистров чипа, пишется первым байтом
  uint8_t readRemaining = 0;
  bool busFault = false;
  uint8_t writeCount = 0;
};

extern TwoWire Wire;