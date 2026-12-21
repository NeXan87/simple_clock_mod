#include "test_support.h"

#include <string.h>

uint8_t s_eeprom[4096];
bool s_at24Ready = true;
uint32_t s_nowMs = 0;
int s_adcValue = 0;
bool s_buttonClick[3] = {};
bool s_buttonHeld[3] = {};
bool s_buttonStep[3] = {};
bool s_buttonPressed[3] = {};
bool s_multiClick[3][4] = {};
// Драйвер DS3231 в native-сборке реальный (см. build_src_filter): состояние
// RTC живут в mock Wire (native_support/Wire.h), тесты программируют регистры
// чипа напрямую.
bool s_fakeAlarmIndicator = false;
bool s_fakeAlarmSound = false;
bool s_fakeBuzzerEnabled = true;
uint8_t s_notificationCount = 0;
NotificationId s_lastNotification = NotificationId::SHIFT_START;
char s_primaryOverride[5] = {};
char s_secondaryText[5] = {};
DisplayBlink s_displayBlink = DisplayBlink::NONE;
uint8_t s_primaryDp = 0;
bool s_dotsForceOn = false;
bool s_dotsBlinking = false;
bool s_nightDim = false;
bool s_dotsNightDim = false;
uint8_t s_appliedPrimaryAnim = 0;
uint8_t s_appliedSecondaryAnim = 0;
uint8_t s_appliedDotsBlink = 0;
uint8_t s_appliedDotsForce = 0;
uint8_t s_appliedDotsNight = 0;
uint8_t s_appliedDayBright = 0;
uint8_t s_appliedNightBright = 0;
uint8_t s_appliedRotatePeriod = 0;
uint8_t s_appliedDhtPeriod = 0;
int16_t s_appliedDhtCompT = 0;
uint8_t s_appliedBmpPeriod = 0;
uint8_t s_appliedDateDuration = 0;
uint8_t s_appliedAlarmDuration = 0;
bool s_appliedDateAuto = false;
uint8_t s_appliedDateAutoDuration = 0;
bool s_appliedRainForecastEnabled = true;
bool s_appliedZambrettiForecastEnabled = true;
SecondaryId s_secondaryActive = SecondaryId::TEMP;
int16_t s_displayRainValue = 0;
bool s_displayRainError = false;
int16_t s_displayZambrettiValue = 0;
bool s_displayZambrettiError = false;
bool s_fakeBmpPressureValid = false;
uint32_t s_fakeBmpPressurePa = 0;
uint8_t s_fakeBmpPressureSampleId = 0;
bool s_dateViewActive = false;
bool s_alarmViewActive = false;
bool s_alarmSetActive = false;
bool s_shiftSetActive = false;
bool s_paramSetActive = false;

unsigned long millis() {
  return s_nowMs;
}

int analogRead(uint8_t pin) {
  (void)pin;
  return s_adcValue;
}

void pinMode(uint8_t pin, uint8_t mode) {
  (void)pin;
  (void)mode;
}

bool isAt24Ready() {
  return s_at24Ready;
}

bool at24Read(uint16_t addr, void* buf, uint16_t len) {
  if (!s_at24Ready || static_cast<uint32_t>(addr) + len > sizeof(s_eeprom)) {
    return false;
  }
  memcpy(buf, &s_eeprom[addr], len);
  return true;
}

bool at24Write(uint16_t addr, const void* buf, uint16_t len) {
  if (!s_at24Ready || static_cast<uint32_t>(addr) + len > sizeof(s_eeprom)) {
    return false;
  }
  memcpy(&s_eeprom[addr], buf, len);
  return true;
}

bool buttonClicked(ButtonId id) {
  return s_buttonClick[static_cast<uint8_t>(id)];
}

bool buttonHeld(ButtonId id) {
  return s_buttonHeld[static_cast<uint8_t>(id)];
}

bool buttonStep(ButtonId id) {
  return s_buttonStep[static_cast<uint8_t>(id)];
}

bool isButtonPressed(ButtonId id) {
  return s_buttonPressed[static_cast<uint8_t>(id)];
}

bool buttonMultiClicked(ButtonId id, uint8_t clicks) {
  return clicks < 4 && s_multiClick[static_cast<uint8_t>(id)][clicks];
}

void buttonsSetEventsSuppressed(bool suppressed) {
  (void)suppressed;
}

void buzzerAlarmOn() {
  s_fakeAlarmSound = true;
}

void buzzerAlarmOff() {
  s_fakeAlarmSound = false;
}

void buzzerNotify(NotificationId id) {
  s_lastNotification = id;
  ++s_notificationCount;
}

void buzzerSetEnabled(bool on) {
  s_fakeBuzzerEnabled = on;
}

// ==== хелперы тестирования реального драйвера ds3231 поверх mock Wire ====
// Драйвер трактует регистры чипа как UTC; в setUp пояс сбрасывается в UTC±0,
// поэтому загруженные в регистры значения совпадают с локальным временем.

// BCD-кодирование для записи регистров mock-чипа
static uint8_t bcdEncode(uint8_t value) {
  return static_cast<uint8_t>(((value / 10) << 4) | (value % 10));
}

// Чтение BCD-регистра mock-чипа с декодированием в двоичное значение
uint8_t rtcRegValue(uint8_t reg) {
  const uint8_t raw = Wire.testGetRegister(reg);
  return static_cast<uint8_t>((raw & 0x0F) + ((raw >> 4) * 10));
}

// Загружает в mock-чип дату/время и синхронизирует драйвер через updateDs3231()
void rtcSync(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute, uint8_t second) {
  Wire.testSetRegister(0, bcdEncode(second));
  Wire.testSetRegister(1, bcdEncode(minute));
  Wire.testSetRegister(2, bcdEncode(hour));
  Wire.testSetRegister(3, 1);  // день недели драйвер вычисляет из даты сам
  Wire.testSetRegister(4, bcdEncode(day));
  Wire.testSetRegister(5, bcdEncode(month));
  Wire.testSetRegister(6, bcdEncode(static_cast<uint8_t>(year - 2000)));
  s_nowMs += DS3231_SYNC_PERIOD_S * 1000UL;  // гарантированно позже s_nextTryMs
  updateDs3231();
}

void displaySetAlarmIndicator(bool on) {
  s_fakeAlarmIndicator = on;
}

void displaySetPrimaryOverride(const char symbols[4]) {
  memcpy(s_primaryOverride, symbols, 4);
  s_primaryOverride[4] = '\0';
}

void displayClearPrimaryOverride() {
  memset(s_primaryOverride, 0, sizeof(s_primaryOverride));
}

void displaySetSecondaryText(const char symbols[4]) {
  memcpy(s_secondaryText, symbols, 4);
  s_secondaryText[4] = '\0';
}

void displaySetBlink(DisplayBlink mode) {
  s_displayBlink = mode;
}

void displaySetPrimaryDp(uint8_t mask) {
  s_primaryDp = mask;
}

void displaySetSecondaryActive(SecondaryId id) {
  s_secondaryActive = id;
}

void displaySetSecondary(SecondaryId id, int16_t value) {
  if (id == SecondaryId::RAIN) {
    s_displayRainValue = value;
  } else if (id == SecondaryId::ZAM) {
    s_displayZambrettiValue = value;
  }
}

void displaySetSecondaryError(SecondaryId id, bool on) {
  if (id == SecondaryId::RAIN) {
    s_displayRainError = on;
  } else if (id == SecondaryId::ZAM) {
    s_displayZambrettiError = on;
  }
}

void displaySetRainForecastEnabled(bool on) {
  s_appliedRainForecastEnabled = on;
}

void displaySetZambrettiForecastEnabled(bool on) {
  s_appliedZambrettiForecastEnabled = on;
}

SecondaryId displayGetSecondaryActive() {
  return s_secondaryActive;
}

void displaySetNightDim(bool on) {
  s_nightDim = on;
}

void displaySetPrimaryAnim(uint8_t code) {
  s_appliedPrimaryAnim = code;
}

void displaySetSecondaryAnim(uint8_t code) {
  s_appliedSecondaryAnim = code;
}

void displaySetDayBright(uint8_t level) {
  s_appliedDayBright = level;
}

void displaySetNightBright(uint8_t level) {
  s_appliedNightBright = level;
}

void displaySetRotatePeriod(uint8_t seconds) {
  s_appliedRotatePeriod = seconds;
}

void secondDotsForceOn() {
  s_dotsForceOn = true;
}

void secondDotsForceOff() {
  s_dotsForceOn = false;
}

void secondDotsBlinkOn() {
  s_dotsBlinking = true;
}

void secondDotsBlinkOff() {
  s_dotsBlinking = false;
}

void secondDotsSetNightDim(bool on) {
  s_dotsNightDim = on;
}

void secondDotsSetBlinkLevel(uint8_t level) {
  s_appliedDotsBlink = level;
}

void secondDotsSetForceLevel(uint8_t level) {
  s_appliedDotsForce = level;
}

void secondDotsSetNightLevel(uint8_t level) {
  s_appliedDotsNight = level;
}

void dht22SetUpdatePeriod(uint8_t seconds) {
  s_appliedDhtPeriod = seconds;
}

void dht22SetTempCompensationT(int16_t tenths) {
  s_appliedDhtCompT = tenths;
}

void bmp280SetUpdatePeriod(uint8_t seconds) {
  s_appliedBmpPeriod = seconds;
}

uint32_t bmp280GetPressurePa() {
  return s_fakeBmpPressurePa;
}

uint8_t bmp280GetPressureSampleId() {
  return s_fakeBmpPressureSampleId;
}

bool isBmp280PressureValid() {
  return s_fakeBmpPressureValid;
}

void dateViewSetShowDuration(uint8_t seconds) {
  s_appliedDateDuration = seconds;
}

void alarmViewSetShowDuration(uint8_t seconds) {
  s_appliedAlarmDuration = seconds;
}

void dateViewSetAutoEnabled(bool enabled) {
  s_appliedDateAuto = enabled;
}

void dateViewSetAutoShowDuration(uint8_t seconds) {
  s_appliedDateAutoDuration = seconds;
}

bool isDateViewActive() {
  return s_dateViewActive;
}

bool isAlarmViewActive() {
  return s_alarmViewActive;
}

bool isAlarmSetActive() {
  return s_alarmSetActive;
}

bool isShiftSetActive() {
  return s_shiftSetActive;
}

bool isParamSetActive() {
  return s_paramSetActive;
}

static void resetFakes() {
  memset(s_eeprom, 0xFF, sizeof(s_eeprom));
  memset(s_buttonClick, 0, sizeof(s_buttonClick));
  memset(s_buttonHeld, 0, sizeof(s_buttonHeld));
  memset(s_buttonStep, 0, sizeof(s_buttonStep));
  memset(s_buttonPressed, 0, sizeof(s_buttonPressed));
  memset(s_multiClick, 0, sizeof(s_multiClick));
  s_at24Ready = true;
  s_nowMs = 0;
  s_adcValue = 0;
  Wire.testReset();  // mock-чип: нулевые регистры, исправная шина
  s_fakeAlarmIndicator = false;
  s_fakeAlarmSound = false;
  s_fakeBuzzerEnabled = true;
  s_notificationCount = 0;
  s_lastNotification = NotificationId::SHIFT_START;
  memset(s_primaryOverride, 0, sizeof(s_primaryOverride));
  memset(s_secondaryText, 0, sizeof(s_secondaryText));
  s_displayBlink = DisplayBlink::NONE;
  s_primaryDp = 0;
  s_dotsForceOn = false;
  s_dotsBlinking = false;
  s_nightDim = false;
  s_dotsNightDim = false;
  s_appliedPrimaryAnim = 0;
  s_appliedSecondaryAnim = 0;
  s_appliedDotsBlink = 0;
  s_appliedDotsForce = 0;
  s_appliedDotsNight = 0;
  s_appliedDayBright = 0;
  s_appliedNightBright = 0;
  s_appliedRotatePeriod = 0;
  s_appliedDhtPeriod = 0;
  s_appliedDhtCompT = 0;
  s_appliedBmpPeriod = 0;
  s_appliedDateDuration = 0;
  s_appliedAlarmDuration = 0;
  s_appliedDateAuto = false;
  s_appliedDateAutoDuration = 0;
  s_appliedRainForecastEnabled = true;
  s_appliedZambrettiForecastEnabled = true;
  s_secondaryActive = SecondaryId::TEMP;
  s_displayRainValue = 0;
  s_displayRainError = false;
  s_displayZambrettiValue = 0;
  s_displayZambrettiError = false;
  s_fakeBmpPressureValid = false;
  s_fakeBmpPressurePa = 0;
  s_fakeBmpPressureSampleId = 0;
  s_dateViewActive = false;
  s_alarmViewActive = false;
  s_alarmSetActive = false;
  s_shiftSetActive = false;
  s_paramSetActive = false;
  initDailyExtremes();
  dailyExtremesSetFrameDuration(SETTINGS_DAILY_EXTREMES_DEF);
}

void sampleLightSensor(int value) {
  s_adcValue = value;
  s_nowMs = LIGHT_SENSOR_UPDATE_MS;
  updateLightSensor();
  for (uint8_t i = 1; i < LIGHT_SENSOR_SAMPLE_COUNT; ++i) {
    s_nowMs += LIGHT_SENSOR_SAMPLE_PAUSE_MS;
    updateLightSensor();
  }
}

void completeLightCycleAt(int value, uint32_t startMs) {
  s_adcValue = value;
  s_nowMs = startMs;
  updateLightSensor();
  for (uint8_t i = 1; i < LIGHT_SENSOR_SAMPLE_COUNT; ++i) {
    s_nowMs += LIGHT_SENSOR_SAMPLE_PAUSE_MS;
    updateLightSensor();
  }
}

void setUp() {
  if (isTimeSetActive()) {
    s_buttonHeld[static_cast<uint8_t>(ButtonId::SELECT)] = true;
    updateTimeSet();
  }
  if (alarmIsRinging()) {
    s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
    updateAlarm();
  }
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  alarmSetEditorActive(false);
  alarmSetEnabled(false);
  alarmSetTime(0, 0);

  resetFakes();
  initDs3231();          // реальный драйвер поверх свежего mock-чипа
  ds3231SetTimezone(0);  // в тестах регистры чипа == локальное время
  segAnimInit();
  initAlarm();
  initShift();
  shiftSetNotificationsEnabled(SETTINGS_SHIFTNOTIF_DEF != 0);
  initSettings();
  weatherForecastSetEnabled(true);
  weatherForecastSetZambrettiEnabled(true);
  initWeatherForecast();
  lightSensorSetBrightMax(LIGHT_SENSOR_BRIGHT_MAX);
  lightSensorSetBrightMin(LIGHT_SENSOR_BRIGHT_MIN);
  lightSensorSetAdcBright(LIGHT_SENSOR_ADC_BRIGHT);
  lightSensorSetAdcDark(LIGHT_SENSOR_ADC_DARK);
  initLightSensor();
  autoBrightSetDelay(1);
}

void tearDown() {
}

// Unity assertion macros expand to do-while statements by design.
// NOLINTBEGIN(cppcoreguidelines-avoid-do-while)
