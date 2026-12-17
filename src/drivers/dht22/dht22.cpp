#include "./dht22.h"

#include "config.h"

#include "drivers/max72xx/max72xx.h"

#include <Arduino.h>

// ---- состояние: последнее успешное чтение, только целые десятые ----
static int16_t s_tempT = 0;  // десятые доли °C
static int16_t s_humT = 0;   // десятые доли %
static bool s_tempValid = false;
static bool s_humValid = false;
static uint32_t s_lastPollMs = 0;
static uint32_t s_warmupStartMs = 0;
static uint32_t s_updatePeriodMs = DHT22_UPDATE_MS;  // Pr16: период опроса, мс

// Физминимум DHT22 между чтениями — 2 с: при более частом опросе датчик
// не успевает измерить и возвращает мусор (обычно всё нулями).
static_assert(DHT22_UPDATE_MS >= 2000U, "DHT22_UPDATE_MS must be at least 2000 ms (DHT22 minimum sampling period)");

// Длительность текущего уровня в циклах опроса. 0xFF — таймаут.
// Циклы вместо micros(): под noInterrupts() micros() отстаёт и даёт
// скачки ~1 мс на переполнении таймера0, ломая измерение фаз по 26-70 мкс.
static uint8_t levelCycles(uint8_t level, uint8_t maxCycles) {
  uint8_t n = 0;
  while (digitalRead(DHT22_PIN) == level) {
    if (++n >= maxCycles) {
      return 0xFFU;  // уровень не сменился — сенсор не отвечает
    }
  }
  return n;
}

// порог циклов на одну фазу: при digitalRead ~4 мкс за итерацию это
// перекрывает и фазы бита (26-70 мкс), и фазы ответа (~80 мкс) с запасом
static constexpr uint8_t DHT22_PHASE_MAX_CYCLES = 100U;

static bool readRaw() {
  uint8_t data[5] = {0U, 0U, 0U, 0U, 0U};

  noInterrupts();
  // старт: низ >=1 мс, короткий подъём, отпускаем линию
  pinMode(DHT22_PIN, OUTPUT);
  digitalWrite(DHT22_PIN, LOW);
  delay(1);
  digitalWrite(DHT22_PIN, HIGH);
  delayMicroseconds(30);
  pinMode(DHT22_PIN, INPUT_PULLUP);

  // ответ сенсора: низ ~80 мкс, высок ~80 мкс
  if (levelCycles(LOW, DHT22_PHASE_MAX_CYCLES) == 0xFFU || levelCycles(HIGH, DHT22_PHASE_MAX_CYCLES) == 0xFFU) {
    interrupts();
    return false;
  }

  // 40 бит: низкая фаза всегда ~50 мкс, высокая кодирует бит
  // (~26 мкс — 0, ~70 мкс — 1); сравнение ширин вместо порога по мкс
  for (uint8_t i = 0; i < 40; i++) {
    const uint8_t lowC = levelCycles(LOW, DHT22_PHASE_MAX_CYCLES);
    if (lowC == 0xFFU) {
      interrupts();
      return false;
    }
    const uint8_t highC = levelCycles(HIGH, DHT22_PHASE_MAX_CYCLES);
    if (highC == 0xFFU) {
      interrupts();
      return false;
    }
    data[i / 8] = static_cast<uint8_t>(data[i / 8] << 1U);
    if (highC > lowC) {
      data[i / 8] |= 1U;
    }
  }
  interrupts();

  // контрольная сумма — без изменений
  if (static_cast<uint8_t>(data[0] + data[1] + data[2] + data[3]) != data[4]) {
    return false;
  }
  // декодирование в десятые доли — без изменений
  const uint16_t hum = (static_cast<uint16_t>(data[0]) << 8U) | data[1];
  const uint16_t mag = (static_cast<uint16_t>(data[2] & 0x7F) << 8U) | data[3];
  const int16_t tempT = ((data[2] & 0x80) != 0U) ? -static_cast<int16_t>(mag) : static_cast<int16_t>(mag);
  if ((tempT < DHT22_TEMP_MIN_T) || (tempT > DHT22_TEMP_MAX_T) || (hum > 1000U)) {
    return false;
  }
  s_humT = static_cast<int16_t>(hum);
  s_tempT = tempT;
  return true;
}

void initDht22() {
  pinMode(DHT22_PIN, INPUT_PULLUP);
  s_lastPollMs = millis();
  s_warmupStartMs = s_lastPollMs;
}

void updateDht22() {
  const uint32_t now = millis();
  if (now - s_warmupStartMs < DHT22_WARMUP_MS) {
    return;
  }
  if ((now - s_lastPollMs) < s_updatePeriodMs) {
    return;
  }
  s_lastPollMs = now;

  if (readRaw()) {
    s_tempValid = true;
    s_humValid = true;
    displaySetSecondary(SecondaryId::TEMP, s_tempT);
    displaySetSecondaryError(SecondaryId::TEMP, false);
    displaySetSecondary(SecondaryId::HUMID, s_humT);
    displaySetSecondaryError(SecondaryId::HUMID, false);
  } else {
    s_tempValid = false;
    s_humValid = false;
    displaySetSecondaryError(SecondaryId::TEMP, true);
    displaySetSecondaryError(SecondaryId::HUMID, true);
  }
}

int16_t dht22GetTempTenths() {
  return s_tempT;
}

int16_t dht22GetHumTenths() {
  return s_humT;
}

bool isDht22TempValid() {
  return s_tempValid;
}

bool isDht22HumValid() {
  return s_humValid;
}

void dht22SetUpdatePeriod(uint8_t seconds) {
  // диапазон 2..99 гарантирован дескриптором параметра; мусор сводится
  // к физминимуму DHT22 — более частый опрос возвращает мусорные измерения
  if (seconds < 2) {
    seconds = 2;
  }
  s_updatePeriodMs = static_cast<uint32_t>(seconds) * 1000U;
}
