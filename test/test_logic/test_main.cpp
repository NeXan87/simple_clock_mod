#include <unity.h>

#include <Wire.h>
#include <string.h>

#include "config.h"
#include "drivers/at24/at24.h"
#include "drivers/bmp280/bmp280.h"
#include "drivers/buttons/buttons.h"
#include "drivers/buzzer/buzzer.h"
#include "drivers/buzzer/buzzer_melody.h"
#include "drivers/ds3231/ds3231.h"
#include "drivers/light_sensor/light_sensor.h"
#include "drivers/max72xx/max72xx.h"
#include "drivers/max72xx/seg_anim.h"
#include "drivers/second_dots/second_dots.h"
#include "logic/alarm/alarm.h"
#include "logic/auto_bright/auto_bright.h"
#include "logic/shift/shift.h"
#include "logic/weather_forecast/weather_forecast.h"
#include "ui/alarm_view/alarm_view.h"
#include "ui/daily_extremes/daily_extremes.h"
#include "ui/date_view/date_view.h"
#include "ui/time_set/time_set.h"
#include "utils/crc16/crc16.h"
#include "utils/cycle_value/cycle_value.h"
#include "utils/edit_view/edit_view.h"
#include "utils/num_view/num_view.h"
#include "utils/settings/settings.h"

static uint8_t s_eeprom[4096];
static bool s_at24Ready = true;
static uint32_t s_nowMs = 0;
static int s_adcValue = 0;
static bool s_buttonClick[3] = {};
static bool s_buttonHeld[3] = {};
static bool s_buttonStep[3] = {};
static bool s_buttonPressed[3] = {};
static bool s_multiClick[3][4] = {};
// Драйвер DS3231 в native-сборке реальный (см. build_src_filter): состояние
// RTC живут в mock Wire (native_support/Wire.h), тесты программируют регистры
// чипа напрямую.
static bool s_fakeAlarmIndicator = false;
static bool s_fakeAlarmSound = false;
static bool s_fakeBuzzerEnabled = true;
static uint8_t s_notificationCount = 0;
static NotificationId s_lastNotification = NotificationId::SHIFT_START;
static char s_primaryOverride[5] = {};
static char s_secondaryText[5] = {};
static DisplayBlink s_displayBlink = DisplayBlink::NONE;
static uint8_t s_primaryDp = 0;
static bool s_dotsForceOn = false;
static bool s_dotsBlinking = false;
static bool s_nightDim = false;
static bool s_dotsNightDim = false;
static uint8_t s_appliedPrimaryAnim = 0;
static uint8_t s_appliedSecondaryAnim = 0;
static uint8_t s_appliedDotsBlink = 0;
static uint8_t s_appliedDotsForce = 0;
static uint8_t s_appliedDotsNight = 0;
static uint8_t s_appliedDayBright = 0;
static uint8_t s_appliedNightBright = 0;
static uint8_t s_appliedRotatePeriod = 0;
static uint8_t s_appliedDhtPeriod = 0;
static int16_t s_appliedDhtCompT = 0;
static uint8_t s_appliedBmpPeriod = 0;
static uint8_t s_appliedDateDuration = 0;
static uint8_t s_appliedAlarmDuration = 0;
static bool s_appliedDateAuto = false;
static uint8_t s_appliedDateAutoDuration = 0;
static bool s_appliedRainForecastEnabled = true;
static bool s_appliedZambrettiForecastEnabled = true;
static SecondaryId s_secondaryActive = SecondaryId::TEMP;
static int16_t s_displayRainValue = 0;
static bool s_displayRainError = false;
static int16_t s_displayZambrettiValue = 0;
static bool s_displayZambrettiError = false;
static bool s_fakeBmpPressureValid = false;
static uint32_t s_fakeBmpPressurePa = 0;
static uint8_t s_fakeBmpPressureSampleId = 0;
static bool s_dateViewActive = false;
static bool s_alarmViewActive = false;
static bool s_alarmSetActive = false;
static bool s_shiftSetActive = false;
static bool s_paramSetActive = false;

static constexpr BuzzerNote TEST_NOTES[] = {{440, 100}, {0, 50}, {880, 250}};
static_assert(buzzerNotesTotalMs(TEST_NOTES) == 400, "melody duration must include rests");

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
static uint8_t rtcRegValue(uint8_t reg) {
  const uint8_t raw = Wire.testGetRegister(reg);
  return static_cast<uint8_t>((raw & 0x0F) + ((raw >> 4) * 10));
}

// Загружает в mock-чип дату/время и синхронизирует драйвер через updateDs3231()
static void rtcSync(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute, uint8_t second) {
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

static void sampleLightSensor(int value) {
  s_adcValue = value;
  s_nowMs = LIGHT_SENSOR_UPDATE_MS;
  updateLightSensor();
  for (uint8_t i = 1; i < LIGHT_SENSOR_SAMPLE_COUNT; ++i) {
    s_nowMs += LIGHT_SENSOR_SAMPLE_PAUSE_MS;
    updateLightSensor();
  }
}

static void completeLightCycleAt(int value, uint32_t startMs) {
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
void testCrc16ModbusMatchesStandardCheckValue() {
  const uint8_t data[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  TEST_ASSERT_EQUAL_HEX16(0x4B37, crc16Modbus(data, sizeof(data)));
}

void testCrc16ModbusReturnsInitialValueForEmptyInput() {
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, crc16Modbus(nullptr, 0));
}

void testCycleValueIncrementsDecrementsAndPreservesValue() {
  TEST_ASSERT_EQUAL_INT16(4, cycleValue(3, 0, 10, 1));
  TEST_ASSERT_EQUAL_INT16(2, cycleValue(3, 0, 10, -1));
  TEST_ASSERT_EQUAL_INT16(3, cycleValue(3, 0, 10, 0));
}

void testCycleValueWrapsBothRangeBoundaries() {
  TEST_ASSERT_EQUAL_INT16(0, cycleValue(10, 0, 10, 1));
  TEST_ASSERT_EQUAL_INT16(10, cycleValue(0, 0, 10, -1));
}

void testBuzzerNotesTotalMsCanSumTheWholeOrPrefix() {
  TEST_ASSERT_EQUAL_UINT32(400, buzzerNotesTotalMs(TEST_NOTES));
  TEST_ASSERT_EQUAL_UINT32(150, buzzerNotesTotalMs(TEST_NOTES, 2));
  TEST_ASSERT_EQUAL_UINT32(0, buzzerNotesTotalMs(TEST_NOTES, 0));
}

void testSegAnimFromConfigMapsAllEffectsAndRejectsInvalidCode() {
  for (uint8_t code = 0; code <= static_cast<uint8_t>(SegAnim::SLIDE_DOWN); ++code) {
    TEST_ASSERT_EQUAL_UINT8(code, static_cast<uint8_t>(segAnimFromConfig(code)));
  }
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SegAnim::NONE), static_cast<uint8_t>(segAnimFromConfig(255)));
}

void testSegAnimInitAndRenderWhenInactive() {
  uint8_t masks[8] = {};
  bool dots[8] = {};
  segAnimInit();

  TEST_ASSERT_FALSE(segAnimActive());
  TEST_ASSERT_FALSE(segAnimRender(masks, dots, 0));
}

void testSegAnimStartRejectsUnchangedMasksEvenWhenDotsDiffer() {
  const uint8_t digits[4] = {0, 1, 2, 3};
  const uint8_t masks[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  const bool currentDots[8] = {};
  const bool targetDots[8] = {true};

  TEST_ASSERT_FALSE(segAnimStart(SegAnim::ROLL_UP, digits, masks, masks, targetDots, 20));
  TEST_ASSERT_FALSE(segAnimActive());
  TEST_ASSERT_FALSE(segAnimStart(SegAnim::ROLL_UP, digits, masks, masks, currentDots, 20));
}

void testSegAnimRenderBuildsInitialAndFinalFrames() {
  const uint8_t digits[4] = {0, 1, 2, 3};
  const uint8_t current[8] = {};
  const uint8_t target[8] = {0xFF, 0xFF, 0xFF, 0xFF, 0x45, 0x46, 0x47, 0x48};
  const bool targetDots[8] = {true, false, true, false, true, false, true, false};
  uint8_t masks[8] = {};
  bool dots[8] = {};
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::NONE, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimActive());

  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(target, masks, 8);
  TEST_ASSERT_EQUAL_INT8_ARRAY(targetDots, dots, 8);
  TEST_ASSERT_TRUE(segAnimActive());
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100 + DISPLAY_ANIM_MS));
  TEST_ASSERT_FALSE(segAnimActive());
  TEST_ASSERT_FALSE(segAnimRender(masks, dots, 101));
}

void testSegAnimFrameRateGateLeavesOutputUntouched() {
  const uint8_t digits[4] = {0, 1, 2, 3};
  const uint8_t current[8] = {};
  const uint8_t target[8] = {0xFF, 0xFF, 0xFF, 0xFF, 4, 5, 6, 7};
  const bool targetDots[8] = {};
  uint8_t masks[8] = {9, 9, 9, 9, 9, 9, 9, 9};
  bool dots[8] = {true, true, true, true, true, true, true, true};
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::ROLL_UP, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));

  TEST_ASSERT_FALSE(segAnimRender(masks, dots, 100 + DISPLAY_ANIM_FRAME_MS - 1));
  TEST_ASSERT_EQUAL_UINT8(0, masks[0]);
  TEST_ASSERT_FALSE(dots[0]);
}

void testSegAnimRenderRollAndSlideEffectsAtPhaseBoundaries() {
  const uint8_t digits[4] = {0, 1, 2, 3};
  const uint8_t current[8] = {};
  const uint8_t target[8] = {0xFF, 0xFF, 0xFF, 0xFF, 4, 5, 6, 7};
  const bool targetDots[8] = {};
  uint8_t masks[8] = {};
  bool dots[8] = {};

  TEST_ASSERT_TRUE(segAnimStart(SegAnim::ROLL_UP, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_EQUAL_HEX8(0, masks[0]);
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100 + 99));
  TEST_ASSERT_EQUAL_HEX8(0x1D, masks[0]);

  segAnimInit();
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::ROLL_DOWN, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 199));
  TEST_ASSERT_EQUAL_HEX8(0x63, masks[0]);

  segAnimInit();
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::SLIDE_UP, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 199));
  TEST_ASSERT_EQUAL_HEX8(0, masks[0]);

  segAnimInit();
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::SLIDE_DOWN, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 199));
  TEST_ASSERT_EQUAL_HEX8(0, masks[0]);
}

void testSegAnimRenderBlinkTwistAndUnchangedDigits() {
  const uint8_t digits[4] = {0, 1, 2, 3};
  const uint8_t current[8] = {0x81, 0, 0, 0, 0, 0, 0, 0};
  const uint8_t target[8] = {0xFF, 0xFF, 0xFF, 0xFF, 0x45, 0x46, 0x47, 0x48};
  const bool targetDots[8] = {};
  uint8_t masks[8] = {};
  bool dots[8] = {};

  TEST_ASSERT_TRUE(segAnimStart(SegAnim::BLINK, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_EQUAL_HEX8(0x81, masks[0]);
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 175));
  TEST_ASSERT_EQUAL_HEX8(0xFF, masks[0]);

  segAnimInit();
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::TWIST_FILL, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 250));
  TEST_ASSERT_EQUAL_HEX8(0x61, masks[0]);
  TEST_ASSERT_EQUAL_HEX8(0x45, masks[4]);

  segAnimInit();
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::TWIST_CLEAR, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 250));
  TEST_ASSERT_EQUAL_HEX8(0x81 & static_cast<uint8_t>(~0x79), masks[0]);
  TEST_ASSERT_EQUAL_HEX8(0x45, masks[4]);
}

void testSegAnimHandlesTimerWrapAndCompletionBoundary() {
  const uint8_t digits[4] = {0, 1, 2, 3};
  const uint8_t current[8] = {};
  const uint8_t target[8] = {0xFF, 0xFF, 0xFF, 0xFF, 4, 5, 6, 7};
  const bool targetDots[8] = {};
  uint8_t masks[8] = {};
  bool dots[8] = {};
  const uint32_t start = UINT32_MAX - 10U;

  TEST_ASSERT_TRUE(segAnimStart(SegAnim::ROLL_UP, digits, current, target, targetDots, start));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, start));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, start + DISPLAY_ANIM_MS - 1U));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, start + DISPLAY_ANIM_MS));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(target, masks, 8);
  TEST_ASSERT_FALSE(segAnimActive());
}

void testAlarmStartsDisabledWithDefaultTimeAndIndicatorOff() {
  TEST_ASSERT_EQUAL_UINT8(0, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(0, alarmGetMinute());
  TEST_ASSERT_FALSE(alarmIsEnabled());
  TEST_ASSERT_FALSE(s_fakeAlarmIndicator);
}

void testAlarmSetTimeAcceptsBoundariesAndRejectsInvalidFieldsAtomically() {
  alarmSetTime(23, 59);
  TEST_ASSERT_EQUAL_UINT8(23, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(59, alarmGetMinute());

  alarmSetTime(24, 10);
  TEST_ASSERT_EQUAL_UINT8(23, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(59, alarmGetMinute());

  alarmSetTime(10, 60);
  TEST_ASSERT_EQUAL_UINT8(23, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(59, alarmGetMinute());
}

void testAlarmStoreLoadsSavedTimeAndEnabledFlag() {
  alarmSetTime(6, 27);
  alarmSetEnabled(true);
  TEST_ASSERT_TRUE(alarmStore());

  alarmSetTime(0, 0);
  alarmSetEnabled(false);
  initAlarm();

  TEST_ASSERT_EQUAL_UINT8(6, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(27, alarmGetMinute());
  TEST_ASSERT_TRUE(alarmIsEnabled());
  TEST_ASSERT_TRUE(s_fakeAlarmIndicator);
}

void testAlarmStoreRejectsUnavailableEepromAndBadCrc() {
  alarmSetTime(6, 27);
  s_at24Ready = false;
  TEST_ASSERT_FALSE(alarmStore());

  s_at24Ready = true;
  TEST_ASSERT_TRUE(alarmStore());
  s_eeprom[ALARM_EEPROM_ADDR + 7] ^= 0x01;
  alarmSetTime(2, 3);
  initAlarm();
  TEST_ASSERT_EQUAL_UINT8(2, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(3, alarmGetMinute());
}

void testAlarmResetDefaultsClearsSavedState() {
  alarmSetTime(20, 45);
  alarmSetEnabled(true);
  TEST_ASSERT_TRUE(alarmResetDefaults());

  TEST_ASSERT_EQUAL_UINT8(0, alarmGetHour());
  TEST_ASSERT_EQUAL_UINT8(0, alarmGetMinute());
  TEST_ASSERT_FALSE(alarmIsEnabled());
  TEST_ASSERT_FALSE(s_fakeAlarmIndicator);
}

void testAlarmUpdateFiresOncePerMinuteAndRespectsEditor() {
  alarmSetTime(7, 0);
  alarmSetEnabled(true);
  rtcSync(2026, 1, 5, 7, 0, 0);  // понедельник 07:00
  alarmSetEditorActive(true);
  updateAlarm();
  TEST_ASSERT_FALSE(alarmIsRinging());

  alarmSetEditorActive(false);
  s_nowMs += 500;
  updateAlarm();
  TEST_ASSERT_TRUE(alarmIsRinging());
  TEST_ASSERT_TRUE(s_fakeAlarmSound);
  updateAlarm();
  TEST_ASSERT_TRUE(alarmIsRinging());

  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateAlarm();
  TEST_ASSERT_FALSE(alarmIsRinging());
  TEST_ASSERT_FALSE(alarmIsEnabled());
  TEST_ASSERT_TRUE(alarmInputSuppressed());
  TEST_ASSERT_FALSE(s_fakeAlarmSound);
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  updateAlarm();
  TEST_ASSERT_FALSE(alarmInputSuppressed());
}

void testAlarmAutoOffDisablesAfterConfiguredDuration() {
  alarmSetTime(8, 1);
  alarmSetEnabled(true);
  rtcSync(2026, 1, 5, 8, 1, 0);  // регистры чипа: 08:01
  s_nowMs = UINT32_MAX - 100U;   // время уходит за границу uint32_t millis()
  initDs3231();                  // ре-инициализация у границы: init синхронизируется без сравнения с s_nextTryMs
  updateAlarm();
  TEST_ASSERT_TRUE(alarmIsRinging());

  s_nowMs += ALARM_AUTO_OFF_MS - 1U;
  updateAlarm();
  TEST_ASSERT_TRUE(alarmIsRinging());
  s_nowMs++;
  updateAlarm();
  TEST_ASSERT_FALSE(alarmIsRinging());
  TEST_ASSERT_FALSE(alarmIsEnabled());
}

void testShiftInitializesDefaultsAndRejectsInvalidSlot() {
  shiftSetTime(ShiftSlot::WORK_START_1, 1, 2);
  initShift();

  TEST_ASSERT_EQUAL_UINT8(7, shiftGetHour(ShiftSlot::WORK_START_1));
  TEST_ASSERT_EQUAL_UINT8(0, shiftGetMinute(ShiftSlot::WORK_START_1));
  TEST_ASSERT_TRUE(shiftIsEnabled(ShiftSlot::WORK_START_1));
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::HOLIDAY_START_1));
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::HOLIDAY_START_2));
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::HOLIDAY_LUNCH_1));
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::HOLIDAY_LUNCH_2));
  TEST_ASSERT_TRUE(shiftIsEnabled(ShiftSlot::HOLIDAY_END_1));
  TEST_ASSERT_EQUAL_UINT8(0, shiftGetHour(ShiftSlot::COUNT));
  TEST_ASSERT_EQUAL_UINT8(0, shiftGetMinute(ShiftSlot::COUNT));
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::COUNT));
}

void testShiftSettersValidateSlotTimeAndEnableState() {
  shiftSetTime(ShiftSlot::WORK_START_1, 23, 59);
  TEST_ASSERT_EQUAL_UINT8(23, shiftGetHour(ShiftSlot::WORK_START_1));
  TEST_ASSERT_EQUAL_UINT8(59, shiftGetMinute(ShiftSlot::WORK_START_1));

  shiftSetTime(ShiftSlot::WORK_START_1, 24, 1);
  shiftSetTime(ShiftSlot::WORK_START_1, 1, 60);
  shiftSetTime(ShiftSlot::COUNT, 1, 1);
  TEST_ASSERT_EQUAL_UINT8(23, shiftGetHour(ShiftSlot::WORK_START_1));
  TEST_ASSERT_EQUAL_UINT8(59, shiftGetMinute(ShiftSlot::WORK_START_1));

  shiftSetEnabled(ShiftSlot::WORK_START_1, false);
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::WORK_START_1));
  shiftSetEnabled(ShiftSlot::WORK_START_1, true);
  TEST_ASSERT_TRUE(shiftIsEnabled(ShiftSlot::WORK_START_1));
  shiftSetEnabled(ShiftSlot::COUNT, false);
}

void testShiftStoreLoadsScheduleAndResetRestoresDefaults() {
  shiftSetTime(ShiftSlot::WORK_START_1, 5, 25);
  shiftSetEnabled(ShiftSlot::HOLIDAY_START_1, true);
  TEST_ASSERT_TRUE(shiftStore());

  initShift();
  TEST_ASSERT_EQUAL_UINT8(5, shiftGetHour(ShiftSlot::WORK_START_1));
  TEST_ASSERT_EQUAL_UINT8(25, shiftGetMinute(ShiftSlot::WORK_START_1));
  TEST_ASSERT_TRUE(shiftIsEnabled(ShiftSlot::HOLIDAY_START_1));

  TEST_ASSERT_TRUE(shiftResetDefaults());
  TEST_ASSERT_EQUAL_UINT8(7, shiftGetHour(ShiftSlot::WORK_START_1));
  TEST_ASSERT_FALSE(shiftIsEnabled(ShiftSlot::HOLIDAY_START_1));
}

void testShiftUpdateAppliesWeekdayRulesAndDeduplicatesEvents() {
  rtcSync(2026, 1, 5, 7, 0, 0);  // понедельник 07:00
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(1, s_notificationCount);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(NotificationId::SHIFT_START), static_cast<uint8_t>(s_lastNotification));
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(1, s_notificationCount);

  rtcSync(2026, 1, 8, 15, 42, 0);  // четверг 15:42 — WORK_END_1
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(2, s_notificationCount);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(NotificationId::SHIFT_END), static_cast<uint8_t>(s_lastNotification));

  rtcSync(2026, 1, 9, 14, 42, 0);  // пятница 14:42 — слот FRIDAY_END_1
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(3, s_notificationCount);

  rtcSync(2026, 1, 9, 15, 42, 0);  // пятница 15:42 — FRIDAY_END_2 вместо WEn2
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(4, s_notificationCount);

  rtcSync(2026, 1, 9, 16, 42, 0);  // пятница 16:42 — WEn2 молчит (в пт — FEn)
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(4, s_notificationCount);

  rtcSync(2026, 1, 10, 19, 30, 0);  // суббота 19:30 — HOLIDAY_END_1
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(5, s_notificationCount);

  rtcSync(2026, 1, 11, 7, 0, 0);  // воскресенье 07:00 — HSt1 выключен по умолчанию
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(5, s_notificationCount);

  rtcSync(2026, 1, 11, 12, 0, 0);  // воскресенье 12:00 — HLu1 выключен по умолчанию
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(5, s_notificationCount);
}

void testShiftUpdateSuppressesEventsInEditor() {
  shiftSetEditorActive(true);
  rtcSync(2026, 1, 5, 7, 0, 0);  // понедельник 07:00
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(0, s_notificationCount);
  shiftSetEditorActive(false);
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(1, s_notificationCount);
}

void testShiftNotificationsMasterSwitchSuppressesAllEvents() {
  shiftSetNotificationsEnabled(false);
  TEST_ASSERT_FALSE(shiftIsNotificationsEnabled());
  rtcSync(2026, 1, 5, 7, 0, 0);  // понедельник 07:00 — WSt1 включён по умолчанию
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(0, s_notificationCount);
  rtcSync(2026, 1, 8, 15, 42, 0);  // четверг 15:42 — WEn1 тоже молчит
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(0, s_notificationCount);

  shiftSetNotificationsEnabled(true);
  rtcSync(2026, 1, 8, 15, 42, 0);  // та же минута после включения — срабатывает
  updateShift();
  TEST_ASSERT_EQUAL_UINT8(1, s_notificationCount);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(NotificationId::SHIFT_END), static_cast<uint8_t>(s_lastNotification));
}

void testSettingsExposeDefaultsRangesStepsBiasAndInvalidIndices() {
  TEST_ASSERT_TRUE(settingsIsReady());
  TEST_ASSERT_TRUE(settingsIsDefined(23));
  TEST_ASSERT_TRUE(settingsIsDefined(24));
  TEST_ASSERT_TRUE(settingsIsDefined(25));
  TEST_ASSERT_TRUE(settingsIsDefined(26));
  TEST_ASSERT_FALSE(settingsIsDefined(27));
  TEST_ASSERT_FALSE(settingsIsStored(1));
  TEST_ASSERT_FALSE(settingsIsStored(25));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SOUND_DEF, settingsGetValue(1));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_DEF, settingsGetValue(17));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_RAIN_DEF, settingsGetValue(23));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_ZAM_DEF, settingsGetValue(24));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SHIFTNOTIF_DEF, settingsGetValue(25));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DAILY_EXTREMES_DEF, settingsGetValue(26));
  TEST_ASSERT_EQUAL_UINT16(1, settingsGetStep(1));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_STEP, settingsGetStep(17));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_LIGHT_STEP, settingsGetStep(4));
  TEST_ASSERT_EQUAL_UINT16(1, settingsGetStep(255));
  TEST_ASSERT_EQUAL_INT16(SETTINGS_TIMEZONE_BIAS, settingsGetValueBias(15));
  TEST_ASSERT_EQUAL_INT16(SETTINGS_DHTCOMP_BIAS, settingsGetValueBias(17));
  TEST_ASSERT_EQUAL_INT16(0, settingsGetValueBias(23));
  TEST_ASSERT_EQUAL_INT16(0, settingsGetValueBias(24));
  TEST_ASSERT_EQUAL_UINT8(1, settingsGetDecimals(17));
  TEST_ASSERT_EQUAL_UINT8(0, settingsGetDecimals(15));
  TEST_ASSERT_EQUAL_UINT8(0, settingsGetDecimals(255));
  TEST_ASSERT_FALSE(settingsIsTime(1));
  TEST_ASSERT_FALSE(settingsIsTime(255));

  uint16_t minValue = 0;
  uint16_t maxValue = 0;
  settingsGetRange(15, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_TIMEZONE_MIN, minValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_TIMEZONE_MAX, maxValue);
  settingsGetRange(17, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_MIN, minValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_MAX, maxValue);
  settingsGetRange(23, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_RAIN_MIN, minValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_RAIN_MAX, maxValue);
  settingsGetRange(24, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_ZAM_MIN, minValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_ZAM_MAX, maxValue);
  settingsGetRange(25, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SHIFTNOTIF_MIN, minValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SHIFTNOTIF_MAX, maxValue);
  settingsGetRange(26, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DAILY_EXTREMES_MIN, minValue);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DAILY_EXTREMES_MAX, maxValue);
  settingsGetRange(255, minValue, maxValue);
  TEST_ASSERT_EQUAL_UINT16(0, minValue);
  TEST_ASSERT_EQUAL_UINT16(0, maxValue);
}

void testSettingsSetValueClampsValuesAndIgnoresUndefinedParam() {
  settingsSetValue(15, 0);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_TIMEZONE_MIN, settingsGetValue(15));
  settingsSetValue(15, 100);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_TIMEZONE_MAX, settingsGetValue(15));
  settingsSetValue(17, 255);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_MAX, settingsGetValue(17));
  settingsSetValue(23, 7);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_RAIN_MAX, settingsGetValue(23));
  settingsSetValue(24, 7);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_ZAM_MAX, settingsGetValue(24));
  settingsSetValue(25, 7);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SHIFTNOTIF_MAX, settingsGetValue(25));
  settingsSetValue(26, 1);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DAILY_EXTREMES_MIN, settingsGetValue(26));
  settingsSetValue(26, 255);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DAILY_EXTREMES_MAX, settingsGetValue(26));
  TEST_ASSERT_EQUAL_UINT16(0, settingsGetValue(27));
}

void testSettingsParamsStaySequentialWithoutMigratingPr17() {
  TEST_ASSERT_EQUAL_UINT16(AT24_CAPACITY_BYTES - ALARM_EEPROM_SLOT_SIZE, ALARM_EEPROM_ADDR);
  TEST_ASSERT_EQUAL_UINT16(ALARM_EEPROM_ADDR - SHIFT_EEPROM_SLOT_SIZE, SHIFT_EEPROM_ADDR);
  TEST_ASSERT_EQUAL_UINT16(AT24_CAPACITY_BYTES, ALARM_EEPROM_ADDR + ALARM_EEPROM_SLOT_SIZE);
  TEST_ASSERT_TRUE(SETTINGS_PARAMS_TOTAL * SETTINGS_SLOT_SIZE <= SHIFT_EEPROM_ADDR);

  s_eeprom[ALARM_EEPROM_ADDR] = 0xA5;
  s_eeprom[SHIFT_EEPROM_ADDR] = 0x5A;
  settingsSetValue(17, SETTINGS_DHTCOMP_MAX);
  TEST_ASSERT_TRUE(settingsSaveParam(17));
  initSettings();

  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_MAX, settingsGetValue(17));
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_BMP_DEF, settingsGetValue(18));
  TEST_ASSERT_FALSE(settingsIsStored(18));

  settingsSetValue(18, 5);
  TEST_ASSERT_TRUE(settingsSaveParam(18));
  // clang-tidy: умножение в int неявно расширяется до ptrdiff_t в индексе
  // 64-битного массива на хосте — считаем адрес в ptrdiff_t явно.
  TEST_ASSERT_NOT_EQUAL(0xFF, s_eeprom[static_cast<ptrdiff_t>(18) * SETTINGS_SLOT_SIZE]);
  TEST_ASSERT_EQUAL_UINT8(0xA5, s_eeprom[ALARM_EEPROM_ADDR]);
  TEST_ASSERT_EQUAL_UINT8(0x5A, s_eeprom[SHIFT_EEPROM_ADDR]);
  initSettings();
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_DHTCOMP_MAX, settingsGetValue(17));
  TEST_ASSERT_EQUAL_UINT16(5, settingsGetValue(18));
  TEST_ASSERT_TRUE(settingsIsStored(18));
}

void testSettingsSaveReloadAndRejectsCorruptCrc() {
  settingsSetValue(1, 0);
  TEST_ASSERT_TRUE(settingsSaveParam(1));
  TEST_ASSERT_TRUE(settingsIsStored(1));
  initSettings();
  TEST_ASSERT_EQUAL_UINT16(0, settingsGetValue(1));
  TEST_ASSERT_TRUE(settingsIsStored(1));

  s_eeprom[SETTINGS_SLOT_SIZE + SETTINGS_SLOT_SIZE - 1] ^= 0x01;
  initSettings();
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SOUND_DEF, settingsGetValue(1));
  TEST_ASSERT_FALSE(settingsIsStored(1));
}

void testSettingsSaveRejectsUnavailableAndOutOfRangeParams() {
  s_at24Ready = false;
  initSettings();
  TEST_ASSERT_FALSE(settingsIsReady());
  TEST_ASSERT_FALSE(settingsSaveParam(1));
  TEST_ASSERT_FALSE(settingsSaveParam(255));
}

void testSettingsRetriesEepromAndAppliesLoadedValues() {
  settingsSetValue(1, 0);
  TEST_ASSERT_TRUE(settingsSaveParam(1));

  s_at24Ready = false;
  initSettings();
  TEST_ASSERT_FALSE(settingsIsReady());
  s_nowMs = AT24_RETRY_MS - 1;
  updateSettings();
  TEST_ASSERT_FALSE(settingsIsReady());

  s_at24Ready = true;
  s_nowMs++;
  updateSettings();
  TEST_ASSERT_TRUE(settingsIsReady());
  TEST_ASSERT_EQUAL_UINT16(0, settingsGetValue(1));
  TEST_ASSERT_FALSE(s_fakeBuzzerEnabled);
}

void testSettingsRetriesEepromAcrossMillisWrap() {
  settingsSetValue(1, 0);
  TEST_ASSERT_TRUE(settingsSaveParam(1));

  s_at24Ready = false;
  s_nowMs = UINT32_MAX - (AT24_RETRY_MS / 2U);
  initSettings();
  TEST_ASSERT_FALSE(settingsIsReady());
  const uint32_t retryAt = s_nowMs + AT24_RETRY_MS;

  s_at24Ready = true;
  s_nowMs = retryAt - 1U;
  updateSettings();
  TEST_ASSERT_FALSE(settingsIsReady());

  s_nowMs++;
  updateSettings();
  TEST_ASSERT_TRUE(settingsIsReady());
  TEST_ASSERT_EQUAL_UINT16(0, settingsGetValue(1));
}

void testSettingsResetDefaultsWritesAllStorableParams() {
  settingsSetValue(1, 0);
  TEST_ASSERT_TRUE(settingsResetDefaults());
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SOUND_DEF, settingsGetValue(1));
  TEST_ASSERT_FALSE(settingsIsStored(0));
  for (uint8_t param = 1; param <= 26; ++param) {
    TEST_ASSERT_TRUE(settingsIsStored(param));
  }
  initSettings();
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_SOUND_DEF, settingsGetValue(1));
}

void testSettingsApplyAllDispatchesConfiguredValuesToConsumers() {
  settingsSetValue(1, 0);
  settingsSetValue(2, 5);
  settingsSetValue(3, 6);
  settingsSetValue(4, 200);
  settingsSetValue(5, 20);
  settingsSetValue(6, 100);
  settingsSetValue(7, 900);
  settingsSetValue(8, 120);
  settingsSetValue(9, 80);
  settingsSetValue(10, 30);
  settingsSetValue(11, 12);
  settingsSetValue(12, 4);
  settingsSetValue(13, 9);
  settingsSetValue(14, 7);
  settingsSetValue(15, 0);
  settingsSetValue(16, 11);
  settingsSetValue(17, SETTINGS_DHTCOMP_BIAS + 20);  // Pr17: +2,0 °C
  settingsSetValue(18, 12);
  settingsSetValue(19, 8);
  settingsSetValue(20, 6);
  settingsSetValue(21, 0);
  settingsSetValue(22, 5);
  settingsSetValue(23, 0);
  settingsSetValue(24, 1);
  settingsSetValue(25, 0);
  settingsSetValue(26, 7);
  settingsApplyAll();

  TEST_ASSERT_FALSE(s_fakeBuzzerEnabled);
  TEST_ASSERT_EQUAL_UINT8(5, s_appliedPrimaryAnim);
  TEST_ASSERT_EQUAL_UINT8(6, s_appliedSecondaryAnim);
  TEST_ASSERT_EQUAL_UINT8(120, s_appliedDotsBlink);
  TEST_ASSERT_EQUAL_UINT8(80, s_appliedDotsForce);
  TEST_ASSERT_EQUAL_UINT8(30, s_appliedDotsNight);
  TEST_ASSERT_EQUAL_UINT8(12, s_appliedDayBright);
  TEST_ASSERT_EQUAL_UINT8(4, s_appliedNightBright);
  TEST_ASSERT_EQUAL_UINT8(9, s_appliedRotatePeriod);
  TEST_ASSERT_EQUAL_UINT8(11, s_appliedDhtPeriod);
  TEST_ASSERT_EQUAL_INT16(20, s_appliedDhtCompT);
  TEST_ASSERT_EQUAL_UINT8(12, s_appliedBmpPeriod);
  TEST_ASSERT_EQUAL_UINT8(8, s_appliedDateDuration);
  TEST_ASSERT_EQUAL_UINT8(6, s_appliedAlarmDuration);
  TEST_ASSERT_FALSE(s_appliedDateAuto);
  TEST_ASSERT_EQUAL_UINT8(5, s_appliedDateAutoDuration);
  TEST_ASSERT_FALSE(s_appliedRainForecastEnabled);
  TEST_ASSERT_TRUE(s_appliedZambrettiForecastEnabled);
  TEST_ASSERT_FALSE(shiftIsNotificationsEnabled());  // Pr24=0 дошёл до модуля shift

  initLightSensor();
  sampleLightSensor(100);
  TEST_ASSERT_EQUAL_UINT8(200, getLightSensorBrightness());
  initLightSensor();
  sampleLightSensor(900);
  TEST_ASSERT_TRUE(isLightSensorDark());
  TEST_ASSERT_EQUAL_UINT8(20, getLightSensorBrightness());

  // Pr15=0 (UTC−12) дошёл до реального драйвера: чип 12:00 → 00:00 на табло
  rtcSync(2026, 1, 5, 12, 0, 0);
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetHour());
  TEST_ASSERT_EQUAL_UINT8(5, ds3231GetDay());
}

void testWeatherForecastWaitsForTenFreshSamplesAndAveragesAnOutlier() {
  for (uint8_t index = 0; index < WEATHER_FORECAST_AVERAGE_COUNT - 1; ++index) {
    s_fakeBmpPressurePa = 100000;
    s_fakeBmpPressureValid = true;
    ++s_fakeBmpPressureSampleId;
    updateWeatherForecast();
  }
  TEST_ASSERT_TRUE(s_displayRainError);
  TEST_ASSERT_TRUE(s_displayZambrettiError);
  TEST_ASSERT_EQUAL_INT8(-1, weatherForecastGetZambrettiPercent());

  s_fakeBmpPressurePa = 100100;
  ++s_fakeBmpPressureSampleId;
  updateWeatherForecast();
  TEST_ASSERT_TRUE(s_displayRainError);
  TEST_ASSERT_EQUAL_INT16(0, s_displayRainValue);

  for (uint8_t point = 1; point < WEATHER_FORECAST_HISTORY_COUNT; ++point) {
    s_nowMs += WEATHER_FORECAST_SAMPLE_INTERVAL_MS;
    ++s_fakeBmpPressureSampleId;
    for (uint8_t index = 0; index < WEATHER_FORECAST_AVERAGE_COUNT; ++index) {
      s_fakeBmpPressurePa = 100000;
      if (index != 0) {
        ++s_fakeBmpPressureSampleId;
      }
      updateWeatherForecast();
    }
    TEST_ASSERT_EQUAL(point < WEATHER_FORECAST_HISTORY_COUNT - 1, s_displayRainError);
  }
  TEST_ASSERT_FALSE(s_displayRainError);
  TEST_ASSERT_FALSE(s_displayZambrettiError);
  TEST_ASSERT_EQUAL_INT16(1, s_displayRainValue);
  TEST_ASSERT_EQUAL_INT8(s_displayZambrettiValue, weatherForecastGetZambrettiPercent());
}

static void runZambrettiScenario(uint8_t month, int16_t pressureStepPa, bool rtcReady) {
  s_fakeBmpPressureSampleId = 0;
  s_fakeBmpPressureValid = true;
  Wire.testSetBusFault(!rtcReady);  // недоступный RTC имитируется отказом шины
  if (rtcReady) {
    rtcSync(2026, month, 1, 12, 0, 0);  // месяц сезона; день и время не важны
  } else {
    s_nowMs += DS3231_SYNC_PERIOD_S * 1000UL;
    updateDs3231();  // шина неисправна — драйвер остаётся недоступным
  }
  initWeatherForecast();

  const int32_t transitionLag =
      static_cast<int32_t>(pressureStepPa) * (WEATHER_FORECAST_AVERAGE_COUNT - 1) / WEATHER_FORECAST_AVERAGE_COUNT;
  const int32_t sourceEndPressure = 100702L + transitionLag;
  const int32_t firstPressure =
      sourceEndPressure - (static_cast<int32_t>(pressureStepPa) * (WEATHER_FORECAST_HISTORY_COUNT - 1));
  for (uint8_t point = 0; point < WEATHER_FORECAST_HISTORY_COUNT; ++point) {
    if (point > 0) {
      s_nowMs += WEATHER_FORECAST_SAMPLE_INTERVAL_MS;
    }
    const uint32_t pressure = static_cast<uint32_t>(firstPressure + (static_cast<int32_t>(pressureStepPa * point)));
    for (uint8_t sample = 0; sample < WEATHER_FORECAST_AVERAGE_COUNT; ++sample) {
      s_fakeBmpPressurePa = pressure;
      ++s_fakeBmpPressureSampleId;
      updateWeatherForecast();
    }
  }
}

void testWeatherForecastZambrettiUsesSeaLevelPressureSeasonAndRtcFallback() {
  runZambrettiScenario(1, -20, true);            // январь: падение, без сезонной поправки
  TEST_ASSERT_EQUAL_UINT8(1, ds3231GetMonth());  // сценарный месяц дошёл до Замбретти через реальный драйвер
  TEST_ASSERT_EQUAL_INT8(56, weatherForecastGetZambrettiPercent());

  runZambrettiScenario(7, -20, true);  // июль: падение с летней поправкой −3,2 гПа
  TEST_ASSERT_EQUAL_INT8(68, weatherForecastGetZambrettiPercent());

  runZambrettiScenario(1, 20, true);  // январь: рост, без сезонной поправки
  TEST_ASSERT_EQUAL_INT8(20, weatherForecastGetZambrettiPercent());

  runZambrettiScenario(7, 20, true);  // июль: рост с летней поправкой +3,2 гПа
  TEST_ASSERT_EQUAL_INT8(8, weatherForecastGetZambrettiPercent());

  runZambrettiScenario(1, 0, true);  // стационарно: поправка не применяется
  TEST_ASSERT_EQUAL_INT8(40, weatherForecastGetZambrettiPercent());

  runZambrettiScenario(7, 0, true);
  TEST_ASSERT_EQUAL_INT8(40, weatherForecastGetZambrettiPercent());

  runZambrettiScenario(7, -20, false);  // RTC недоступен: месяц 0 — как зимняя ветка
  TEST_ASSERT_EQUAL_INT8(56, weatherForecastGetZambrettiPercent());

  s_fakeBmpPressureValid = false;
  updateWeatherForecast();
  TEST_ASSERT_TRUE(s_displayRainError);
  TEST_ASSERT_TRUE(s_displayZambrettiError);
  TEST_ASSERT_EQUAL_INT8(-1, weatherForecastGetZambrettiPercent());
}

void testWeatherForecastPr22DisablesRainWithoutDisablingZambretti() {
  runZambrettiScenario(1, 0, true);
  TEST_ASSERT_FALSE(s_displayZambrettiError);

  weatherForecastSetEnabled(false);
  TEST_ASSERT_FALSE(s_appliedRainForecastEnabled);
  TEST_ASSERT_TRUE(s_appliedZambrettiForecastEnabled);
  TEST_ASSERT_FALSE(s_displayZambrettiError);
  TEST_ASSERT_EQUAL_INT8(40, weatherForecastGetZambrettiPercent());
  s_fakeBmpPressureValid = true;
  for (uint8_t index = 0; index < WEATHER_FORECAST_AVERAGE_COUNT; ++index) {
    ++s_fakeBmpPressureSampleId;
    updateWeatherForecast();
  }
  TEST_ASSERT_FALSE(s_displayRainError);

  weatherForecastSetEnabled(true);
  TEST_ASSERT_TRUE(s_appliedRainForecastEnabled);
  updateWeatherForecast();
  TEST_ASSERT_FALSE(s_displayRainError);
  TEST_ASSERT_FALSE(s_displayZambrettiError);
}

void testWeatherForecastPr23DisablesOnlyZambretti() {
  runZambrettiScenario(1, 0, true);
  weatherForecastSetZambrettiEnabled(false);
  TEST_ASSERT_TRUE(s_appliedRainForecastEnabled);
  TEST_ASSERT_FALSE(s_appliedZambrettiForecastEnabled);
  TEST_ASSERT_FALSE(s_displayRainError);

  weatherForecastSetZambrettiEnabled(true);
  TEST_ASSERT_TRUE(s_appliedZambrettiForecastEnabled);
  TEST_ASSERT_EQUAL_INT8(40, weatherForecastGetZambrettiPercent());

  weatherForecastSetEnabled(false);
  weatherForecastSetZambrettiEnabled(false);
  TEST_ASSERT_EQUAL_INT8(-1, weatherForecastGetZambrettiPercent());
  weatherForecastSetZambrettiEnabled(true);
  updateWeatherForecast();
  TEST_ASSERT_TRUE(s_displayRainError);
  TEST_ASSERT_TRUE(s_displayZambrettiError);
}

void testLightSensorWaitsForCompleteAveragingCycle() {
  updateLightSensor();
  TEST_ASSERT_FALSE(isLightSensorValid());
  s_nowMs = LIGHT_SENSOR_UPDATE_MS - 1;
  updateLightSensor();
  TEST_ASSERT_FALSE(isLightSensorValid());

  sampleLightSensor(120);
  TEST_ASSERT_TRUE(isLightSensorValid());
  TEST_ASSERT_EQUAL_UINT16(120, getLightSensorLevel());
}

void testLightSensorMapsBrightIntermediateAndDarkLevels() {
  sampleLightSensor(LIGHT_SENSOR_ADC_BRIGHT);
  TEST_ASSERT_EQUAL_UINT8(LIGHT_SENSOR_BRIGHT_MAX, getLightSensorBrightness());
  TEST_ASSERT_FALSE(isLightSensorDark());

  initLightSensor();
  sampleLightSensor((LIGHT_SENSOR_ADC_BRIGHT + LIGHT_SENSOR_ADC_DARK) / 2);
  TEST_ASSERT_EQUAL_UINT8(133, getLightSensorBrightness());
  TEST_ASSERT_FALSE(isLightSensorDark());

  initLightSensor();
  sampleLightSensor(LIGHT_SENSOR_ADC_DARK);
  TEST_ASSERT_TRUE(isLightSensorDark());
  TEST_ASSERT_EQUAL_UINT8(LIGHT_SENSOR_BRIGHT_MIN, getLightSensorBrightness());
}

void testLightSensorUsesDarkHysteresisAtExitThreshold() {
  completeLightCycleAt(LIGHT_SENSOR_ADC_DARK, LIGHT_SENSOR_UPDATE_MS);
  TEST_ASSERT_TRUE(isLightSensorDark());

  completeLightCycleAt(LIGHT_SENSOR_ADC_DARK - LIGHT_SENSOR_HYST_LEVEL,
                       static_cast<uint32_t>(2 * LIGHT_SENSOR_UPDATE_MS));
  TEST_ASSERT_TRUE(isLightSensorDark());

  completeLightCycleAt(LIGHT_SENSOR_ADC_DARK - LIGHT_SENSOR_HYST_LEVEL - 1,
                       static_cast<uint32_t>(3 * LIGHT_SENSOR_UPDATE_MS));
  TEST_ASSERT_FALSE(isLightSensorDark());
}

void testLightSensorCalibrationMaintainsValidRanges() {
  lightSensorSetBrightMin(200);
  lightSensorSetBrightMax(100);
  lightSensorSetAdcBright(UINT16_MAX);
  lightSensorSetAdcDark(0);
  initLightSensor();
  sampleLightSensor(LIGHT_SENSOR_ADC_MAX);

  TEST_ASSERT_EQUAL_UINT8(200, getLightSensorBrightness());
  TEST_ASSERT_TRUE(isLightSensorDark());
}

void testAutoBrightRequiresValidStableDarknessAndCancelsReversal() {
  autoBrightSetDelay(0);
  completeLightCycleAt(900, LIGHT_SENSOR_UPDATE_MS);
  updateAutoBright();
  TEST_ASSERT_FALSE(isAutoBrightNight());

  s_nowMs += 999;
  updateAutoBright();
  TEST_ASSERT_FALSE(isAutoBrightNight());
  s_nowMs++;
  updateAutoBright();
  TEST_ASSERT_TRUE(isAutoBrightNight());
  TEST_ASSERT_TRUE(s_nightDim);
  TEST_ASSERT_TRUE(s_dotsNightDim);

  completeLightCycleAt(40, s_nowMs + LIGHT_SENSOR_UPDATE_MS);
  updateAutoBright();
  TEST_ASSERT_TRUE(isAutoBrightNight());

  s_nowMs += 500;
  completeLightCycleAt(900, s_nowMs + LIGHT_SENSOR_UPDATE_MS);
  updateAutoBright();

  completeLightCycleAt(40, s_nowMs + LIGHT_SENSOR_UPDATE_MS);
  updateAutoBright();
  s_nowMs += 999;
  updateAutoBright();
  TEST_ASSERT_TRUE(isAutoBrightNight());
  s_nowMs++;
  updateAutoBright();
  TEST_ASSERT_FALSE(isAutoBrightNight());
  TEST_ASSERT_FALSE(s_nightDim);
  TEST_ASSERT_FALSE(s_dotsNightDim);
}

void testAutoBrightConfirmsDarknessAcrossMillisWrap() {
  autoBrightSetDelay(1);
  const uint32_t sampleTailMs = static_cast<uint32_t>(LIGHT_SENSOR_SAMPLE_COUNT - 1U) * LIGHT_SENSOR_SAMPLE_PAUSE_MS;
  completeLightCycleAt(900, static_cast<uint32_t>(UINT32_MAX - 500U - sampleTailMs));
  TEST_ASSERT_TRUE(isLightSensorValid());

  updateAutoBright();
  TEST_ASSERT_FALSE(isAutoBrightNight());
  s_nowMs = 499U;
  updateAutoBright();
  TEST_ASSERT_TRUE(isAutoBrightNight());
  TEST_ASSERT_TRUE(s_nightDim);
  TEST_ASSERT_TRUE(s_dotsNightDim);

  completeLightCycleAt(40, s_nowMs + LIGHT_SENSOR_UPDATE_MS);
  updateAutoBright();
  s_nowMs += 1000U;
  updateAutoBright();
  TEST_ASSERT_FALSE(isAutoBrightNight());
}

void testNumViewFormatsFourDigitsAndPairs() {
  numViewShow(0);
  TEST_ASSERT_EQUAL_STRING("0000", s_primaryOverride);
  numViewShow(705);
  TEST_ASSERT_EQUAL_STRING("0705", s_primaryOverride);
  numViewShow(9999);
  TEST_ASSERT_EQUAL_STRING("9999", s_primaryOverride);
  numViewShowPair(5, 12);
  TEST_ASSERT_EQUAL_STRING("0512", s_primaryOverride);
}

static void singleClickUp() {
  const uint8_t upIndex = static_cast<uint8_t>(ButtonId::UP);
  s_multiClick[upIndex][1] = true;
  updateDailyExtremes();
  s_multiClick[upIndex][1] = false;
}

void testDailyExtremesShowsFourFramesAndReturnsToClock() {
  rtcSync(2026, 1, 5, 12, 0, 0);
  dailyExtremesObserve(260, 450);
  dailyExtremesObserve(190, 550);
  singleClickUp();
  TEST_ASSERT_TRUE(isDailyExtremesActive());
  TEST_ASSERT_EQUAL_STRING("HI26", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("tEMP", s_secondaryText);
  TEST_ASSERT_FALSE(s_dotsBlinking);

  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("LO19", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("tEMP", s_secondaryText);

  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("HI55", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("HUMI", s_secondaryText);

  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("LO45", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("HUMI", s_secondaryText);

  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  TEST_ASSERT_FALSE(isDailyExtremesActive());
  TEST_ASSERT_EQUAL_STRING("", s_primaryOverride);
  TEST_ASSERT_TRUE(s_dotsBlinking);
}

void testDailyExtremesIsNotEnteredOverOtherDisplayModes() {
  rtcSync(2026, 1, 5, 12, 0, 0);
  dailyExtremesObserve(260, 450);
  s_alarmViewActive = true;
  singleClickUp();
  TEST_ASSERT_FALSE(isDailyExtremesActive());
  TEST_ASSERT_EQUAL_STRING("", s_primaryOverride);
  s_alarmViewActive = false;

  singleClickUp();
  TEST_ASSERT_TRUE(isDailyExtremesActive());
}

void testDailyExtremesClampsHumidityToTwoDisplayedDigits() {
  rtcSync(2026, 1, 5, 12, 0, 0);
  dailyExtremesObserve(260, 1000);
  singleClickUp();

  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  s_nowMs += DISPLAY_DAILY_EXTREMES_FRAME_MS;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("HI99", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("HUMI", s_secondaryText);
}

void testDailyExtremesIgnoresTemperaturesBelowOperatingRange() {
  rtcSync(2026, 1, 6, 12, 0, 0);
  dailyExtremesObserve(-50, 450);
  singleClickUp();
  TEST_ASSERT_FALSE(isDailyExtremesActive());

  dailyExtremesObserve(0, 450);
  singleClickUp();
  TEST_ASSERT_TRUE(isDailyExtremesActive());
  TEST_ASSERT_EQUAL_STRING("HI00", s_primaryOverride);
}

void testDailyExtremesRequiresSamplesAndResetsAtMidnight() {
  rtcSync(2026, 1, 5, 23, 59, 59);
  s_multiClick[static_cast<uint8_t>(ButtonId::UP)][1] = true;
  updateDailyExtremes();
  TEST_ASSERT_FALSE(isDailyExtremesActive());

  dailyExtremesObserve(260, 450);
  rtcSync(2026, 1, 6, 0, 0, 0);
  updateDailyExtremes();
  singleClickUp();
  TEST_ASSERT_FALSE(isDailyExtremesActive());

  dailyExtremesObserve(210, 500);
  singleClickUp();
  updateDailyExtremes();
  TEST_ASSERT_TRUE(isDailyExtremesActive());
  TEST_ASSERT_EQUAL_STRING("HI21", s_primaryOverride);
}

void testDailyExtremesFrameDurationClampsAndApplies() {
  rtcSync(2026, 1, 5, 12, 0, 0);
  dailyExtremesObserve(260, 450);
  dailyExtremesSetFrameDuration(1);
  singleClickUp();
  TEST_ASSERT_TRUE(isDailyExtremesActive());
  s_nowMs += (SETTINGS_DAILY_EXTREMES_MIN * 1000U) - 1U;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("HI26", s_primaryOverride);
  s_nowMs++;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("LO26", s_primaryOverride);

  initDailyExtremes();
  dailyExtremesSetFrameDuration(255);
  dailyExtremesObserve(260, 450);
  singleClickUp();
  s_nowMs += (SETTINGS_DAILY_EXTREMES_MAX * 1000U) - 1U;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("HI26", s_primaryOverride);
  s_nowMs++;
  updateDailyExtremes();
  TEST_ASSERT_EQUAL_STRING("LO26", s_primaryOverride);
}

void testEditViewAppliesBlinkDotsAndDecimalPointByField() {
  editViewApply(EditField::HOURS);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DisplayBlink::HOURS), static_cast<uint8_t>(s_displayBlink));
  TEST_ASSERT_TRUE(s_dotsForceOn);
  TEST_ASSERT_EQUAL_UINT8(EDIT_VIEW_NONE_DP_MASK, s_primaryDp);

  editViewApply(EditField::MINUTES);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DisplayBlink::MINUTES), static_cast<uint8_t>(s_displayBlink));
  TEST_ASSERT_TRUE(s_dotsForceOn);

  editViewApply(EditField::DAY);
  TEST_ASSERT_FALSE(s_dotsForceOn);
  TEST_ASSERT_EQUAL_UINT8(EDIT_VIEW_DATE_DP_MASK, s_primaryDp);

  editViewApply(EditField::MONTH);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DisplayBlink::MINUTES), static_cast<uint8_t>(s_displayBlink));
  TEST_ASSERT_EQUAL_UINT8(EDIT_VIEW_DATE_DP_MASK, s_primaryDp);

  editViewApply(EditField::YEAR);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DisplayBlink::ALL), static_cast<uint8_t>(s_displayBlink));
  TEST_ASSERT_FALSE(s_dotsForceOn);
  TEST_ASSERT_EQUAL_UINT8(EDIT_VIEW_NONE_DP_MASK, s_primaryDp);
}

void testTimeSetStartLoadsRtcAndPreventsDuplicateEntry() {
  rtcSync(2024, 1, 31, 12, 34, 0);

  timeSetStart();
  TEST_ASSERT_TRUE(isTimeSetActive());
  TEST_ASSERT_EQUAL_STRING("1234", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("tIME", s_secondaryText);
  TEST_ASSERT_TRUE(s_dotsForceOn);

  timeSetStart();
  TEST_ASSERT_EQUAL_STRING("1234", s_primaryOverride);
}

void testTimeSetClampsLeapDayWhenChangingMonthAndYearThenSaves() {
  rtcSync(2024, 1, 31, 23, 59, 0);
  timeSetStart();

  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  TEST_ASSERT_EQUAL_STRING("0059", s_primaryOverride);

  for (uint8_t i = 0; i < 3; ++i) {
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = true;
    updateTimeSet();
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = false;
  }
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  TEST_ASSERT_EQUAL_STRING("2902", s_primaryOverride);
  TEST_ASSERT_EQUAL_STRING("dAtE", s_secondaryText);

  s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = false;
  TEST_ASSERT_EQUAL_STRING("2024", s_primaryOverride);
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  TEST_ASSERT_EQUAL_STRING("2025", s_primaryOverride);

  s_buttonHeld[static_cast<uint8_t>(ButtonId::SELECT)] = true;
  updateTimeSet();
  TEST_ASSERT_FALSE(isTimeSetActive());
  TEST_ASSERT_EQUAL_UINT8(2, Wire.testGetWriteCount());   // записаны и время, и дата
  TEST_ASSERT_EQUAL_UINT8(0, rtcRegValue(0));             // секунды
  TEST_ASSERT_EQUAL_UINT8(59, rtcRegValue(1));            // минуты
  TEST_ASSERT_EQUAL_UINT8(0, rtcRegValue(2));             // часы
  TEST_ASSERT_EQUAL_UINT8(28, rtcRegValue(4));            // день
  TEST_ASSERT_EQUAL_UINT8(2, rtcRegValue(5));             // месяц
  TEST_ASSERT_EQUAL_UINT16(2025, 2000 + rtcRegValue(6));  // год
  TEST_ASSERT_EQUAL_UINT8(1, s_notificationCount);
}

void testTimeSetWrapsYearRangeAndRecognizesYear2000AsLeap() {
  rtcSync(2000, 2, 29, 0, 0, 0);
  timeSetStart();

  for (uint8_t i = 0; i < 4; ++i) {
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = true;
    updateTimeSet();
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = false;
  }
  TEST_ASSERT_EQUAL_STRING("2000", s_primaryOverride);

  s_buttonClick[static_cast<uint8_t>(ButtonId::DOWN)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::DOWN)] = false;
  TEST_ASSERT_EQUAL_STRING("2099", s_primaryOverride);

  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  TEST_ASSERT_EQUAL_STRING("2000", s_primaryOverride);

  for (uint8_t i = 0; i < 3; ++i) {
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = true;
    updateTimeSet();
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = false;
  }
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  TEST_ASSERT_EQUAL_STRING("2902", s_primaryOverride);

  s_buttonHeld[static_cast<uint8_t>(ButtonId::SELECT)] = true;
  updateTimeSet();
  TEST_ASSERT_EQUAL_UINT8(1, Wire.testGetWriteCount());  // время нетронуто, дата записана
  TEST_ASSERT_EQUAL_UINT8(29, rtcRegValue(4));
  TEST_ASSERT_EQUAL_UINT8(2, rtcRegValue(5));
  TEST_ASSERT_EQUAL_UINT16(2000, 2000 + rtcRegValue(6));
}

void testTimeSetSavesDateWithoutRewritingTime() {
  rtcSync(2026, 1, 31, 10, 20, 37);
  timeSetStart();

  for (uint8_t i = 0; i < 2; ++i) {
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = true;
    updateTimeSet();
    s_buttonClick[static_cast<uint8_t>(ButtonId::SELECT)] = false;
  }
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;
  TEST_ASSERT_EQUAL_STRING("0101", s_primaryOverride);

  s_buttonHeld[static_cast<uint8_t>(ButtonId::SELECT)] = true;
  updateTimeSet();
  TEST_ASSERT_EQUAL_UINT8(1, Wire.testGetWriteCount());  // только дата
  TEST_ASSERT_EQUAL_UINT8(10, rtcRegValue(2));           // время не перезаписано
  TEST_ASSERT_EQUAL_UINT8(20, rtcRegValue(1));
  TEST_ASSERT_EQUAL_UINT8(37, rtcRegValue(0));
  TEST_ASSERT_EQUAL_UINT8(1, rtcRegValue(4));
  TEST_ASSERT_EQUAL_UINT8(1, rtcRegValue(5));
  TEST_ASSERT_EQUAL_UINT16(2026, 2000 + rtcRegValue(6));
}

void testTimeSetTimeoutDiscardsChangesWithoutWritingRtc() {
  rtcSync(2026, 1, 31, 10, 20, 0);
  timeSetStart();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = true;
  updateTimeSet();
  s_buttonClick[static_cast<uint8_t>(ButtonId::UP)] = false;

  s_nowMs += TIME_SET_IDLE_MS - 1U;
  updateTimeSet();
  TEST_ASSERT_TRUE(isTimeSetActive());

  s_nowMs++;
  updateTimeSet();

  TEST_ASSERT_FALSE(isTimeSetActive());
  TEST_ASSERT_EQUAL_UINT8(0, Wire.testGetWriteCount());  // ни времени, ни даты
  TEST_ASSERT_EQUAL_UINT8(10, rtcRegValue(2));
  TEST_ASSERT_EQUAL_UINT8(20, rtcRegValue(1));
}
void testDs3231KeepsJanuaryFebruaryAndLeapDates() {
  rtcSync(2026, 1, 15, 10, 0, 0);  // регрессия: январь уводил кэш на год вперёд
  TEST_ASSERT_TRUE(isDs3231Ok());
  TEST_ASSERT_EQUAL_UINT16(2026, ds3231GetYear());
  TEST_ASSERT_EQUAL_UINT8(1, ds3231GetMonth());
  TEST_ASSERT_EQUAL_UINT8(15, ds3231GetDay());
  TEST_ASSERT_EQUAL_UINT8(4, ds3231GetWeekDay());  // 2026-01-15 — четверг

  rtcSync(2026, 2, 28, 10, 0, 0);  // регрессия: февраль уводил кэш на год вперёд
  TEST_ASSERT_EQUAL_UINT16(2026, ds3231GetYear());
  TEST_ASSERT_EQUAL_UINT8(2, ds3231GetMonth());
  TEST_ASSERT_EQUAL_UINT8(28, ds3231GetDay());

  rtcSync(2024, 2, 29, 10, 0, 0);  // високосный февраль
  TEST_ASSERT_EQUAL_UINT16(2024, ds3231GetYear());
  TEST_ASSERT_EQUAL_UINT8(2, ds3231GetMonth());
  TEST_ASSERT_EQUAL_UINT8(29, ds3231GetDay());
}

void testDs3231GettersReturnZeroWhenChipUnavailable() {
  Wire.testSetBusFault(true);
  s_nowMs += DS3231_SYNC_PERIOD_S * 1000UL;
  updateDs3231();  // отказ шины — драйвер недоступен
  TEST_ASSERT_FALSE(isDs3231Ok());

  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetHour());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetMinute());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetSecond());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetDay());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetMonth());
  TEST_ASSERT_EQUAL_UINT16(0, ds3231GetYear());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetWeekDay());

  char buf[DS3231_TIME_STR_LEN];
  ds3231GetTimeString(buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("", buf);
}

void testDs3231RejectsInvalidChipRegisters() {
  Wire.testSetRegister(4, 0x00);  // день 0 вне диапазона 1..31 — мусор в регистрах
  s_nowMs += DS3231_SYNC_PERIOD_S * 1000UL;
  updateDs3231();
  TEST_ASSERT_FALSE(isDs3231Ok());
}

void testDs3231DetectsPowerLossThroughOsfBit() {
  Wire.testSetRegister(0x0F, 0x80);  // OSF: питание RTC терялось
  rtcSync(2026, 1, 5, 7, 0, 0);

  TEST_ASSERT_TRUE(ds3231WasReset());
  TEST_ASSERT_FALSE(isDs3231Ok());                                // после OSF время недостоверно до записи
  TEST_ASSERT_EQUAL_UINT8(0, Wire.testGetRegister(0x0F) & 0x80);  // бит сброшен драйвером

  ds3231ClearResetFlag();
  TEST_ASSERT_FALSE(ds3231WasReset());

  TEST_ASSERT_TRUE(ds3231SetTime(7, 0, 0));  // запись подтверждает достоверность
  TEST_ASSERT_TRUE(isDs3231Ok());
  TEST_ASSERT_EQUAL_UINT8(7, ds3231GetHour());
}

void testDs3231SetTimeAndDateWriteBcdRegisters() {
  rtcSync(2026, 1, 5, 12, 0, 0);

  TEST_ASSERT_TRUE(ds3231SetTime(8, 30, 15));
  TEST_ASSERT_EQUAL_UINT8(0x15, Wire.testGetRegister(0));  // BCD 15
  TEST_ASSERT_EQUAL_UINT8(0x30, Wire.testGetRegister(1));  // BCD 30
  TEST_ASSERT_EQUAL_UINT8(0x08, Wire.testGetRegister(2));  // BCD 08

  TEST_ASSERT_TRUE(ds3231SetDate(15, 1, 2026));            // 2026-01-15 — четверг
  TEST_ASSERT_EQUAL_UINT8(0x15, Wire.testGetRegister(4));  // BCD 15
  TEST_ASSERT_EQUAL_UINT8(0x01, Wire.testGetRegister(5));  // BCD 01
  TEST_ASSERT_EQUAL_UINT8(0x26, Wire.testGetRegister(6));  // BCD 26 (2026−2000)
  TEST_ASSERT_EQUAL_UINT8(0x05, Wire.testGetRegister(3));  // регистр дня недели: 1=ВС…7=СБ
  TEST_ASSERT_EQUAL_UINT8(0x08, Wire.testGetRegister(2));  // время сохранено из кэша
}

void testDs3231TimezoneShiftsDisplayedTimeImmediately() {
  rtcSync(2026, 1, 5, 12, 0, 0);  // UTC±0: чип == локальное время
  TEST_ASSERT_EQUAL_UINT8(12, ds3231GetHour());

  ds3231SetTimezone(3);  // UTC+3 без ожидания очередной синхронизации
  TEST_ASSERT_EQUAL_UINT8(15, ds3231GetHour());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetMinute());
  TEST_ASSERT_EQUAL_UINT8(5, ds3231GetDay());

  ds3231SetTimezone(-5);  // UTC−5 от UTC+3: сдвиг кэша на −8 часов
  TEST_ASSERT_EQUAL_UINT8(7, ds3231GetHour());

  rtcSync(2026, 1, 5, 12, 0, 0);  // повторная синхронизация при UTC−5
  TEST_ASSERT_EQUAL_UINT8(7, ds3231GetHour());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetMinute());
}

void testDs3231AdvancesTimeAcrossYearBoundaryBetweenSyncs() {
  rtcSync(2025, 12, 31, 23, 59, 50);
  s_nowMs += 15000UL;  // 15 с по millis() без обращения к чипу

  TEST_ASSERT_EQUAL_UINT8(5, ds3231GetSecond());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetMinute());
  TEST_ASSERT_EQUAL_UINT8(0, ds3231GetHour());
  TEST_ASSERT_EQUAL_UINT8(1, ds3231GetDay());
  TEST_ASSERT_EQUAL_UINT8(1, ds3231GetMonth());
  TEST_ASSERT_EQUAL_UINT16(2026, ds3231GetYear());  // 2025-12-31 23:59:50 + 15 c
}

void testDs3231RecoversAfterBusFailure() {
  rtcSync(2026, 1, 5, 7, 0, 0);
  TEST_ASSERT_TRUE(isDs3231Ok());

  Wire.testSetBusFault(true);
  s_nowMs += DS3231_SYNC_PERIOD_S * 1000UL;
  updateDs3231();
  TEST_ASSERT_FALSE(isDs3231Ok());

  Wire.testSetBusFault(false);
  rtcSync(2026, 1, 5, 7, 30, 0);
  TEST_ASSERT_TRUE(isDs3231Ok());
  TEST_ASSERT_EQUAL_UINT8(30, ds3231GetMinute());
}
// NOLINTEND(cppcoreguidelines-avoid-do-while)

int main() {
  UNITY_BEGIN();
  RUN_TEST(testCrc16ModbusMatchesStandardCheckValue);
  RUN_TEST(testCrc16ModbusReturnsInitialValueForEmptyInput);
  RUN_TEST(testCycleValueIncrementsDecrementsAndPreservesValue);
  RUN_TEST(testCycleValueWrapsBothRangeBoundaries);
  RUN_TEST(testBuzzerNotesTotalMsCanSumTheWholeOrPrefix);
  RUN_TEST(testSegAnimFromConfigMapsAllEffectsAndRejectsInvalidCode);
  RUN_TEST(testSegAnimInitAndRenderWhenInactive);
  RUN_TEST(testSegAnimStartRejectsUnchangedMasksEvenWhenDotsDiffer);
  RUN_TEST(testSegAnimRenderBuildsInitialAndFinalFrames);
  RUN_TEST(testSegAnimFrameRateGateLeavesOutputUntouched);
  RUN_TEST(testSegAnimRenderRollAndSlideEffectsAtPhaseBoundaries);
  RUN_TEST(testSegAnimRenderBlinkTwistAndUnchangedDigits);
  RUN_TEST(testSegAnimHandlesTimerWrapAndCompletionBoundary);
  RUN_TEST(testAlarmStartsDisabledWithDefaultTimeAndIndicatorOff);
  RUN_TEST(testAlarmSetTimeAcceptsBoundariesAndRejectsInvalidFieldsAtomically);
  RUN_TEST(testAlarmStoreLoadsSavedTimeAndEnabledFlag);
  RUN_TEST(testAlarmStoreRejectsUnavailableEepromAndBadCrc);
  RUN_TEST(testAlarmResetDefaultsClearsSavedState);
  RUN_TEST(testAlarmUpdateFiresOncePerMinuteAndRespectsEditor);
  RUN_TEST(testAlarmAutoOffDisablesAfterConfiguredDuration);
  RUN_TEST(testShiftInitializesDefaultsAndRejectsInvalidSlot);
  RUN_TEST(testShiftSettersValidateSlotTimeAndEnableState);
  RUN_TEST(testShiftStoreLoadsScheduleAndResetRestoresDefaults);
  RUN_TEST(testShiftUpdateAppliesWeekdayRulesAndDeduplicatesEvents);
  RUN_TEST(testShiftUpdateSuppressesEventsInEditor);
  RUN_TEST(testShiftNotificationsMasterSwitchSuppressesAllEvents);
  RUN_TEST(testSettingsExposeDefaultsRangesStepsBiasAndInvalidIndices);
  RUN_TEST(testSettingsSetValueClampsValuesAndIgnoresUndefinedParam);
  RUN_TEST(testSettingsParamsStaySequentialWithoutMigratingPr17);
  RUN_TEST(testSettingsSaveReloadAndRejectsCorruptCrc);
  RUN_TEST(testSettingsSaveRejectsUnavailableAndOutOfRangeParams);
  RUN_TEST(testSettingsRetriesEepromAndAppliesLoadedValues);
  RUN_TEST(testSettingsRetriesEepromAcrossMillisWrap);
  RUN_TEST(testSettingsResetDefaultsWritesAllStorableParams);
  RUN_TEST(testSettingsApplyAllDispatchesConfiguredValuesToConsumers);
  RUN_TEST(testWeatherForecastWaitsForTenFreshSamplesAndAveragesAnOutlier);
  RUN_TEST(testWeatherForecastZambrettiUsesSeaLevelPressureSeasonAndRtcFallback);
  RUN_TEST(testWeatherForecastPr22DisablesRainWithoutDisablingZambretti);
  RUN_TEST(testWeatherForecastPr23DisablesOnlyZambretti);
  RUN_TEST(testLightSensorWaitsForCompleteAveragingCycle);
  RUN_TEST(testLightSensorMapsBrightIntermediateAndDarkLevels);
  RUN_TEST(testLightSensorUsesDarkHysteresisAtExitThreshold);
  RUN_TEST(testLightSensorCalibrationMaintainsValidRanges);
  RUN_TEST(testAutoBrightRequiresValidStableDarknessAndCancelsReversal);
  RUN_TEST(testAutoBrightConfirmsDarknessAcrossMillisWrap);
  RUN_TEST(testNumViewFormatsFourDigitsAndPairs);
  RUN_TEST(testDailyExtremesShowsFourFramesAndReturnsToClock);
  RUN_TEST(testDailyExtremesRequiresSamplesAndResetsAtMidnight);
  RUN_TEST(testDailyExtremesFrameDurationClampsAndApplies);
  RUN_TEST(testDailyExtremesIsNotEnteredOverOtherDisplayModes);
  RUN_TEST(testDailyExtremesClampsHumidityToTwoDisplayedDigits);
  RUN_TEST(testDailyExtremesIgnoresTemperaturesBelowOperatingRange);
  RUN_TEST(testEditViewAppliesBlinkDotsAndDecimalPointByField);
  RUN_TEST(testTimeSetStartLoadsRtcAndPreventsDuplicateEntry);
  RUN_TEST(testTimeSetClampsLeapDayWhenChangingMonthAndYearThenSaves);
  RUN_TEST(testTimeSetWrapsYearRangeAndRecognizesYear2000AsLeap);
  RUN_TEST(testTimeSetSavesDateWithoutRewritingTime);
  RUN_TEST(testTimeSetTimeoutDiscardsChangesWithoutWritingRtc);
  RUN_TEST(testDs3231KeepsJanuaryFebruaryAndLeapDates);
  RUN_TEST(testDs3231GettersReturnZeroWhenChipUnavailable);
  RUN_TEST(testDs3231RejectsInvalidChipRegisters);
  RUN_TEST(testDs3231DetectsPowerLossThroughOsfBit);
  RUN_TEST(testDs3231SetTimeAndDateWriteBcdRegisters);
  RUN_TEST(testDs3231TimezoneShiftsDisplayedTimeImmediately);
  RUN_TEST(testDs3231AdvancesTimeAcrossYearBoundaryBetweenSyncs);
  RUN_TEST(testDs3231RecoversAfterBusFailure);
  return UNITY_END();
}
