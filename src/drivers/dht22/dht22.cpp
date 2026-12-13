#include "./dht22.h"

#include <DHT.h>

#include "config.h"

#include "drivers/max72xx/max72xx.h"

static DHT dhtSensor(DHT22_PIN, DHT22);

// Состояние: последнее успешное чтение и флаги валидности.
// Флаги сбрасываются при первом же сбое чтения — драйвер не держит
// «протухшие» значения валидными вечно.
static bool s_tempValid = false;
static bool s_humValid = false;
static float s_temp = 0.0F;  // °C
static float s_hum = 0.0F;   // %
static uint32_t s_lastPollMs = 0;

// Десятые доли с корректным округлением для отрицательных значений
static int16_t toTenths(float v) {
  return (int16_t)((v >= 0.0F) ? ((v * 10.0F) + 0.5F) : ((v * 10.0F) - 0.5F));
}

void initDht22() {
  dhtSensor.begin();
  // первый опрос — после прогрева датчика, а не в первый же loop()
  s_lastPollMs = millis();
}

void updateDht22() {
  uint32_t now = millis();
  if (now - s_lastPollMs < DHT22_UPDATE_MS) {
    return;
  }
  s_lastPollMs = now;

  float t = dhtSensor.readTemperature();  // NaN при сбое
  float h = dhtSensor.readHumidity();     // NaN при сбое

  s_tempValid = (isnan(t) == 0) && t >= DHT22_TEMP_MIN && t <= DHT22_TEMP_MAX;
  s_humValid = (isnan(h) == 0) && h >= 0.0F && h <= 100.0F;

  if (s_tempValid) {
    s_temp = t;
    displaySetSecondary(SecondaryId::TEMP, toTenths(t));
    displaySetSecondaryError(SecondaryId::TEMP, false);
  } else {
    displaySetSecondaryError(SecondaryId::TEMP, true);
  }
  if (s_humValid) {
    s_hum = h;
    displaySetSecondary(SecondaryId::HUMID, toTenths(h));
    displaySetSecondaryError(SecondaryId::HUMID, false);
  } else {
    displaySetSecondaryError(SecondaryId::HUMID, true);
  }
}

float dht22GetTemp() {
  return s_temp;
}

int16_t dht22GetTempTenths() {
  return toTenths(s_temp);
}

float dht22GetHum() {
  return s_hum;
}

int16_t dht22GetHumTenths() {
  return toTenths(s_hum);
}

bool isDht22TempValid() {
  return s_tempValid;
}

bool isDht22HumValid() {
  return s_humValid;
}
