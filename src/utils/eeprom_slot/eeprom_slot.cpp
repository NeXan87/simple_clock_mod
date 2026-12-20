#include "./eeprom_slot.h"

#include "drivers/at24/at24.h"
#include "utils/crc16/crc16.h"

// Минимальный слот по контракту: magic (2) + version (1) + CRC (2)
static constexpr uint16_t EEPROM_SLOT_MIN_SIZE = 5;

// Смещения полей заголовка слота (см. контракт в eeprom_slot.h)
static constexpr uint8_t EEPROM_SLOT_MAGIC_LO = 0;
static constexpr uint8_t EEPROM_SLOT_MAGIC_HI = 1;
static constexpr uint8_t EEPROM_SLOT_VERSION = 2;

// Читает uint16_t из пары байт little-endian: доступ по байтам не зависит от
// выравнивания и упаковки структур потребителей слота
static uint16_t slotLe16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

bool eepromSlotRead(uint16_t addr, void* slot, uint16_t size, uint16_t magic, uint8_t version) {
  if (slot == nullptr || size < EEPROM_SLOT_MIN_SIZE || !at24Read(addr, slot, size)) {
    return false;
  }
  const uint8_t* p = static_cast<const uint8_t*>(slot);
  if (slotLe16(p) != magic || p[EEPROM_SLOT_VERSION] != version) {
    return false;  // пустая EEPROM (0xFF) или чужая раскладка
  }
  if (slotLe16(p + size - 2) != crc16Modbus(p, static_cast<uint16_t>(size - 2))) {
    return false;  // запись оборвалась при сбое питания
  }
  return true;
}

bool eepromSlotWrite(uint16_t addr, void* slot, uint16_t size, uint16_t magic, uint8_t version) {
  if (slot == nullptr || size < EEPROM_SLOT_MIN_SIZE) {
    return false;
  }
  uint8_t* p = static_cast<uint8_t*>(slot);
  p[EEPROM_SLOT_MAGIC_LO] = static_cast<uint8_t>(magic & 0xFFU);
  p[EEPROM_SLOT_MAGIC_HI] = static_cast<uint8_t>(magic >> 8);
  p[EEPROM_SLOT_VERSION] = version;
  const uint16_t crc = crc16Modbus(p, static_cast<uint16_t>(size - 2));
  p[size - 2] = static_cast<uint8_t>(crc & 0xFFU);
  p[size - 1] = static_cast<uint8_t>(crc >> 8);
  return at24Write(addr, slot, size);
}