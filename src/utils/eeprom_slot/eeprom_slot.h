#pragma once

#include <stdint.h>

/// Единый контракт раскладки слотов EEPROM проекта: магия — uint16_t в байтах
/// 0–1 (little-endian), версия раскладки — uint8_t в байте 2, CRC-16/Modbus —
/// два последних байта (little-endian); между ними — payload потребителя.
/// Этому контракту следуют слоты параметров PrNN, расписания смен и будильника.

/// Читает слот из EEPROM и проверяет целостность: магию, версию раскладки и
/// CRC. Пустая EEPROM (0xFF), чужая раскладка и недописанный при сбое питания
/// слот отсекаются. При отказе содержимое slot не гарантировано.
/// @param addr адрес слота в EEPROM
/// @param slot приёмный буфер слота
/// @param size полный размер слота в байтах (включая поле CRC)
/// @param magic ожидаемое магическое слово
/// @param version ожидаемая версия раскладки
/// @return true, если слот прочитан и все проверки пройдены
bool eepromSlotRead(uint16_t addr, void* slot, uint16_t size, uint16_t magic, uint8_t version);

/// Заполняет магию, версию раскладки и CRC слота (CRC считается по всем байтам
/// слота, кроме поля CRC) и записывает слот в EEPROM целиком (блокирующе,
/// ~10 мс на страницу AT24). При недоступной EEPROM возвращает false.
/// @param addr адрес слота в EEPROM
/// @param slot буфер слота; байты 0–2 и два последних перезаписываются
/// @param size полный размер слота в байтах (включая поле CRC)
/// @param magic магическое слово
/// @param version версия раскладки
/// @return true при успешной записи
bool eepromSlotWrite(uint16_t addr, void* slot, uint16_t size, uint16_t magic, uint8_t version);