#include "utils/drivers_debug/drivers_debug.h"

#include "config.h"  // до #if DEBUG_MODE: макрос должен быть определён к моменту проверки

#if DEBUG_MODE

// Остальные включения — под DEBUG_MODE: при выключенном дебаге функция
// пуста, и эти заголовки не используются (clangd помечал бы их как
// неиспользуемые).
#include <Arduino.h>

#include "drivers/at24/at24.h"
#include "drivers/bmp280/bmp280.h"
#include "drivers/buttons/buttons.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/dht22/dht22.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/light_sensor/light_sensor.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"
#include "utils/debug/debug.h"

// static-состояние: момент последнего вывода состояния драйверов
static uint32_t s_lastDebugMs = 0;

// RTC DS3231: валидность, затем время и дата — только при отвечающем чипе
static void debugDs3231() {
  bool dsOk = isDs3231Ok();
  debugPrintF("ds3231 ok=");
  debugPrint(dsOk);
  debugPrintF(" rs=");
  debugPrint(ds3231WasReset());
  if (dsOk) {
    debugPrintF(" t=");
    char timeStr[DS3231_TIME_STR_LEN];
    ds3231GetTimeString(timeStr, sizeof(timeStr));
    debugPrint(timeStr);
    debugPrintF(" d=");
    debugPrint(ds3231GetDay());
    debugPrintF("/");
    debugPrint(ds3231GetMonth());
    debugPrintF("/");
    debugPrint(ds3231GetYear());
  }
  debugPrintln();
}

// Секундные точки: режим
static void debugSecondDots() {
  debugPrintF("dots m=");
  debugPrintln(static_cast<uint8_t>(secondDotsGetMode()));
}

// EEPROM AT24C32: готовность
static void debugAt24() {
  debugPrintF("at24 rdy=");
  debugPrintln(isAt24Ready());
}

// Кнопки: текущее нажатие
static void debugButtons() {
  debugPrintF("btn u=");
  debugPrint(isButtonPressed(ButtonId::UP));
  debugPrintF(" d=");
  debugPrint(isButtonPressed(ButtonId::DOWN));
  debugPrintF(" s=");
  debugPrintln(isButtonPressed(ButtonId::SELECT));
}

// Фоторезистор: валидность, затем уровень, яркость и флаг темноты —
// только после первого полного цикла усреднения
static void debugLightSensor() {
  bool lsValid = isLightSensorValid();
  debugPrintF("light v=");
  debugPrint(lsValid);
  if (lsValid) {
    debugPrintF(" adc=");
    debugPrint(getLightSensorLevel());
    debugPrintF(" br=");
    debugPrint(getLightSensorBrightness());
    debugPrintF(" dk=");
    debugPrint(isLightSensorDark());
  }
  debugPrintln();
}

// Табло MAX72xx: применённая яркость и активное вторичное показание
static void debugMax72xx() {
  debugPrintF("disp br=");
  debugPrint(displayGetBrightness());
  debugPrintF(" sec=");
  debugPrintln(static_cast<uint8_t>(displayGetSecondaryActive()));
}

// DHT22: валидность, затем температура и влажность (десятые доли) —
// только при успешном последнем чтении (валидность у t/h общая)
static void debugDht22() {
  bool dhtValid = isDht22TempValid();
  debugPrintF("dht22 tv=");
  debugPrint(dhtValid);
  if (dhtValid) {
    debugPrintF(" t=");
    debugPrint(dht22GetTempTenths());
    debugPrintF(" h=");
    debugPrint(dht22GetHumTenths());
  }
  debugPrintln();
}

// BMP280: валидность сенсора, затем давление и температура чипа — каждое
// только при валидной выборке, и всё только при отвечающем датчике
static void debugBmp280() {
  bool bmpFound = isBmp280SensorFound();
  debugPrintF("bmp280 f=");
  debugPrint(bmpFound);
  if (bmpFound) {
    bool pValid = isBmp280PressureValid();
    debugPrintF(" pv=");
    debugPrint(pValid);
    if (pValid) {
      debugPrintF(" mm=");
      debugPrint(bmp280GetPressureMmHg());
    }
    bool tValid = isBmp280TempValid();
    debugPrintF(" tv=");
    debugPrint(tValid);
    if (tValid) {
      debugPrintF(" t=");
      debugPrint(bmp280GetTempC());
    }
  }
  debugPrintln();
}

// Буззер: звук включён / что-то играет
static void debugBuzzer() {
  debugPrintF("buzzer en=");
  debugPrint(isBuzzerEnabled());
  debugPrintF(" bsy=");
  debugPrintln(isBuzzerBusy());
}

void updateDriversDebug() {
  uint32_t now = millis();
  if (now - s_lastDebugMs < DEBUG_DRIVERS_MS) {
    return;
  }
  s_lastDebugMs = now;

  debugDs3231();
  debugSecondDots();
  debugAt24();
  debugButtons();
  debugLightSensor();
  debugMax72xx();
  debugDht22();
  debugBmp280();
  debugBuzzer();
}

#else

void updateDriversDebug() {
}

#endif
