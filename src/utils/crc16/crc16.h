#pragma once

#include <stdint.h>

/// Вычисляет контрольную сумму CRC-16/Modbus.
/// @param data Байты для проверки.
/// @param len Количество байт.
/// @return Контрольная сумма.
uint16_t crc16Modbus(const uint8_t* data, uint16_t len);
