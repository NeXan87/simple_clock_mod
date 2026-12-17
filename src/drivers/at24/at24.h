#pragma once

#include <stdint.h>

/// Инициализация драйвера: первичная проверка отклика EEPROM на шине I2C.
/// Вызывать ОДИН раз из setup() в main.cpp ПОСЛЕ initDs3231() (там
/// Wire.begin()). После сбоя готовность повторно проверяется при следующих
/// вызовах API.
void initAt24();

/// Возвращает true, если EEPROM отвечает на шине.
bool isAt24Ready();

/// Чтение len байт с адреса addr в буфер buf.
/// @param addr адрес в EEPROM (0..4095)
/// @param buf приёмный буфер
/// @param len количество байт
/// Возвращает true при полном успешном чтении.
bool at24Read(uint16_t addr, void* buf, uint16_t len);

/// Запись len байт по адресу addr (блокирующе, ~10 мс на страницу).
/// @param addr адрес в EEPROM (0..4095)
/// @param buf исходный буфер
/// @param len количество байт
/// Возвращает true при полном успешной записи.
bool at24Write(uint16_t addr, const void* buf, uint16_t len);
