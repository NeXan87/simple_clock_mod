#include "./bmp280.h"

#include <Wire.h>
#include <stdint.h>
#include "config.h"

#include <Arduino.h>
#include "drivers/max72xx/max72xx.h"

// ---------- Регистры BMP280 (даташит Bosch BST-BMP280-DS001) ----------
#define BMP280_REG_ID        0xD0  // chip ID, должен быть 0x58
#define BMP280_REG_RESET     0xE0  // программный сброс
#define BMP280_REG_CTRL_MEAS 0xF4  // режим и передискретизация
#define BMP280_REG_CONFIG    0xF5  // standby / фильтр
#define BMP280_REG_DATA      0xF7  // 6 байт: P[3], T[3], MSB сначала
#define BMP280_REG_CAL       0x88  // 26 байт калибровки (0x88..0xA1)

#define BMP280_CHIP_ID_VAL 0x58
#define BMP280_RESET_CMD   0xB6

// ctrl_meas: osrs_t = x1 (001), osrs_p = x8 (100), mode = normal (11)
#define BMP280_CTRL_MEAS 0x33
// config: t_sb = 1000 мс (100), фильтр выкл, SPI3W = 0 (для I2C обязателен 0)
#define BMP280_CONFIG 0x80

// ---------- Калибровочные коэффициенты ----------
// Имена полей — в нижнем регистре (стиль проекта), индексы совпадают с
// обозначениями даташита (t1..t3, p1..p9), чтобы сверять формулы с DS001.
struct Bmp280Cal {
  uint16_t t1;  // беззнаковый — единственный из температурной калибровки
  int16_t t2;
  int16_t t3;
  uint16_t p1;  // тоже беззнаковый
  int16_t p2;
  int16_t p3;
  int16_t p4;
  int16_t p5;
  int16_t p6;
  int16_t p7;
  int16_t p8;
  int16_t p9;
};

static Bmp280Cal s_cal;
static uint8_t s_sensorAddr = 0;
static bool s_sensorFound = false;
static uint16_t s_pressureMmHg = 0;
static uint32_t s_pressurePa = 0;
static uint8_t s_pressureSampleId = 0;
static bool s_pressureValid = false;
static int8_t s_tempC = 0;
static bool s_tempValid = false;
static uint32_t s_lastPollMs = 0;
static uint32_t s_updatePeriodMs = BMP280_UPDATE_MS;  // Pr17: период опроса, мс
static int32_t s_tFine = 0;                           // t_fine нужен давлению для компенсации

// ---------- Низкоуровневый I2C ----------

static bool readRegs(uint8_t addr, uint8_t reg, uint8_t* buf, uint8_t len) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(0U) != 0) {  // repeated start
    return false;
  }
  if (Wire.requestFrom(addr, len) != len) {
    return false;
  }
  for (uint8_t i = 0; i < len; i++) {
    buf[i] = Wire.read();
  }
  return true;
}

static bool writeReg(uint8_t addr, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

// little-endian: младший байт первый — так в BMP280 лежит вся калибровка
static uint16_t leU16(const uint8_t* b) {
  return (uint16_t)b[0] | ((uint16_t)b[1] << 8);
}
static int16_t leI16(const uint8_t* b) {
  return (int16_t)leU16(b);
}

// ---------- Поиск и настройка ----------
// Адрес неизвестен заранее (зависит от перемычки SDO), поэтому ищем по обоим
// допустимым адресам. Дешёвые чтения регистров без выделения памяти, так что
// перебор безопасно повторять хоть каждые 10 секунд — в отличие от
// библиотечного begin(), который аллоцировал объект на каждую попытку.
static bool findSensor() {
  const uint8_t addrs[2] = {BMP280_I2C_ADDR_1, BMP280_I2C_ADDR_2};
  for (const uint8_t addr : addrs) {
    uint8_t id = 0;
    if (!readRegs(addr, BMP280_REG_ID, &id, 1) || id != BMP280_CHIP_ID_VAL) {
      continue;
    }
    s_sensorAddr = addr;
    // Программный сброс: датчик начинает с чистого состояния,
    // настройки после него нужно записать заново.
    if (!writeReg(s_sensorAddr, BMP280_REG_RESET, BMP280_RESET_CMD)) {
      s_sensorFound = false;
      return false;
    }
    delay(2);  // по даташиту старт после сброса ~2 мс
    if (!writeReg(s_sensorAddr, BMP280_REG_CTRL_MEAS, BMP280_CTRL_MEAS) ||
        !writeReg(s_sensorAddr, BMP280_REG_CONFIG, BMP280_CONFIG)) {
      s_sensorFound = false;
      return false;
    }
    // Калибровка: 26 байт с 0x88
    uint8_t cal[26];
    if (!readRegs(s_sensorAddr, BMP280_REG_CAL, cal, 26)) {
      s_sensorFound = false;
      return false;
    }
    s_cal.t1 = leU16(cal + 0);
    s_cal.t2 = leI16(cal + 2);
    s_cal.t3 = leI16(cal + 4);
    s_cal.p1 = leU16(cal + 6);
    s_cal.p2 = leI16(cal + 8);
    s_cal.p3 = leI16(cal + 10);
    s_cal.p4 = leI16(cal + 12);
    s_cal.p5 = leI16(cal + 14);
    s_cal.p6 = leI16(cal + 16);
    s_cal.p7 = leI16(cal + 18);
    s_cal.p8 = leI16(cal + 20);
    s_cal.p9 = leI16(cal + 22);
    return true;
  }
  return false;
}

// ---------- Компенсация по даташиту (приложение 8.2) ----------

// Температура: результат в 0.01 °C (целочисленная версия из даташита)
static int32_t compensateTemp(int32_t adcT) {
  int32_t var1 = (((adcT >> 3) - ((int32_t)s_cal.t1 << 1)) * (int32_t)s_cal.t2) >> 11;
  int32_t var2 =
      (((((adcT >> 4) - (int32_t)s_cal.t1) * ((adcT >> 4) - (int32_t)s_cal.t1)) >> 12) * (int32_t)s_cal.t3) >> 14;
  s_tFine = var1 + var2;
  return ((s_tFine * 5) + 128) >> 8;
}

// Давление: 32-битная версия из даташита (BST-BMP280-DS001-19, раздел 8.2),
// результат сразу в целых Па ("96386" = 96386 Pa). Заменяет 64-битную версию
// (8.3.1 старых ревизий даташита): не тянет рантайм 64-битной математики
// (__muldi3/__udivmod64, ~0.6 КБ flash). Точность относительно float-эталона —
// typically 1 Pa (1-sigma) по даташиту (фактически до 7 Па в диапазоне
// 0..+40 C); на дисплее в целых мм рт. ст. (1 мм = 133 Па) неотличима.
//
// ОСОБЕННОСТЬ (принято осознанно): промежуточное произведение p2*var1
// считается в int32 и при температурах ниже ~-25 C (порог зависит от
// калибровки конкретного чипа) ПЕРЕПОЛНЯЕТСЯ — обёртывание по модулю даёт
// мусорный результат (выброс на сотни гПа). Часы эксплуатируются только
// в помещении (до ~+40 C), поэтому ограничение допустимо. Если устройство
// планируется выносить на мороз — вернуться на 64-битную формулу.
static uint32_t compensatePressure(int32_t adcP) {
  int32_t var1 = (s_tFine >> 1) - 64000;
  int32_t var2 = (((var1 >> 2) * (var1 >> 2)) >> 11) * (int32_t)s_cal.p6;
  var2 = var2 + ((var1 * (int32_t)s_cal.p5) << 1);
  var2 = (var2 >> 2) + ((int32_t)s_cal.p4 << 16);
  var1 = (((s_cal.p3 * (((var1 >> 2) * (var1 >> 2)) >> 13)) >> 3) + (((int32_t)s_cal.p2 * var1) >> 1)) >> 18;
  var1 = ((32768 + var1) * (int32_t)s_cal.p1) >> 15;
  if (var1 == 0) {
    return 0;  // защита от деления на ноль при вырожденной калибровке
  }
  uint32_t p = ((uint32_t)(1048576 - adcP) - (uint32_t)(var2 >> 12)) * 3125U;
  if (p < 0x80000000UL) {
    p = (p << 1) / (uint32_t)var1;
  } else {
    p = (p / (uint32_t)var1) * 2U;
  }
  var1 = ((int32_t)s_cal.p9 * (int32_t)(((p >> 3) * (p >> 3)) >> 13)) >> 12;
  var2 = ((int32_t)(p >> 2) * (int32_t)s_cal.p8) >> 13;
  p = (uint32_t)((int32_t)p + ((var1 + var2 + (int32_t)s_cal.p7) >> 4));
  return p;
}

// ---------- Публичный API ----------

void initBmp280() {
  s_sensorFound = findSensor();
  s_pressureSampleId = 0;
  s_pressureValid = false;
  s_tempValid = false;
}

void updateBmp280() {
  uint32_t now = millis();
  if (now - s_lastPollMs < s_updatePeriodMs) {
    return;
  }
  s_lastPollMs = now;

  if (!s_sensorFound) {
    s_sensorFound = findSensor();  // датчик могли подключить после старта
    s_pressureValid = false;
    s_tempValid = false;
    if (!s_sensorFound) {
      displaySetSecondaryError(SecondaryId::PRESSURE, true);
      return;
    }
  }

  uint8_t buf[6];
  if (!readRegs(s_sensorAddr, BMP280_REG_DATA, buf, 6)) {
    // Шина не ответила: помечаем оба канала невалидными и пробуем
    // найти датчик заново в следующий период (могли переткнуть).
    s_sensorFound = false;
    s_pressureValid = false;
    s_tempValid = false;
    displaySetSecondaryError(SecondaryId::PRESSURE, true);
    return;
  }

  int32_t adcP = ((int32_t)buf[0] << 12) | ((int32_t)buf[1] << 4) | (buf[2] >> 4);
  int32_t adcT = ((int32_t)buf[3] << 12) | ((int32_t)buf[4] << 4) | (buf[5] >> 4);

  int32_t tempCenti = compensateTemp(adcT);
  uint32_t pressPa = compensatePressure(adcP);

  // Валидация в целых числах: tempCenti — сотые доли °C, pressPa — целые Па
  // (границы config.h приведены умножением на 100); float-арифметика ради
  // проверки границ не нужна — без неё из flash не тянется float-библиотека
  bool tempOk = (tempCenti != 0) &&  // 0 сырого кода физически невозможен
                (tempCenti >= static_cast<int32_t>(BMP280_TEMP_MIN_C) * 100) &&
                (tempCenti <= static_cast<int32_t>(BMP280_TEMP_MAX_C) * 100);
  bool pressureOk =
      (pressPa != 0) && (pressPa >= BMP280_PRESS_MIN_HPA * 100UL) && (pressPa <= BMP280_PRESS_MAX_HPA * 100UL);

  if (tempOk) {
    // Округление к ближайшему целому; сдвиг вниз нужен, потому что
    // приведение к int отбрасывает дробную часть.
    s_tempC = (int8_t)((tempCenti + (tempCenti >= 0 ? 50 : -50)) / 100);
  }
  if (pressureOk) {
    // hPa → мм рт. ст.: ×0.750062, округление через +0.5 в целых числах
    s_pressureMmHg = (uint16_t)(((pressPa * 75UL) + 5000UL) / 10000UL);
    s_pressurePa = pressPa;
    ++s_pressureSampleId;
  }
  s_tempValid = tempOk;
  s_pressureValid = pressureOk;

  displaySetSecondary(SecondaryId::PRESSURE, static_cast<int16_t>(s_pressureMmHg));
  displaySetSecondaryError(SecondaryId::PRESSURE, !pressureOk);
}

uint16_t bmp280GetPressureMmHg() {
  return s_pressureMmHg;
}

bool isBmp280PressureValid() {
  return s_pressureValid;
}

uint32_t bmp280GetPressurePa() {
  return s_pressurePa;
}

uint8_t bmp280GetPressureSampleId() {
  return s_pressureSampleId;
}

int8_t bmp280GetTempC() {
  return s_tempC;
}

bool isBmp280TempValid() {
  return s_tempValid;
}

bool isBmp280SensorFound() {
  return s_sensorFound;
}

void bmp280SetUpdatePeriod(uint8_t seconds) {
  // диапазон 1..99 гарантирован дескриптором параметра; 0 сводится к 1 с
  if (seconds == 0) {
    seconds = 1;
  }
  s_updatePeriodMs = static_cast<uint32_t>(seconds) * 1000U;
}
