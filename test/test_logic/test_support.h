#pragma once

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

extern uint8_t s_eeprom[4096];
extern bool s_at24Ready;
extern uint32_t s_nowMs;
extern int s_adcValue;
extern bool s_buttonClick[3];
extern bool s_buttonHeld[3];
extern bool s_buttonStep[3];
extern bool s_buttonPressed[3];
extern bool s_multiClick[3][4];
extern bool s_fakeAlarmIndicator;
extern bool s_fakeAlarmSound;
extern bool s_fakeBuzzerEnabled;
extern uint8_t s_notificationCount;
extern NotificationId s_lastNotification;
extern char s_primaryOverride[5];
extern char s_secondaryText[5];
extern DisplayBlink s_displayBlink;
extern uint8_t s_primaryDp;
extern bool s_dotsForceOn;
extern bool s_dotsBlinking;
extern bool s_nightDim;
extern bool s_dotsNightDim;
extern uint8_t s_appliedPrimaryAnim;
extern uint8_t s_appliedSecondaryAnim;
extern uint8_t s_appliedDotsBlink;
extern uint8_t s_appliedDotsForce;
extern uint8_t s_appliedDotsNight;
extern uint8_t s_appliedDayBright;
extern uint8_t s_appliedNightBright;
extern uint8_t s_appliedRotatePeriod;
extern uint8_t s_appliedDhtPeriod;
extern int16_t s_appliedDhtCompT;
extern uint8_t s_appliedBmpPeriod;
extern uint8_t s_appliedDateDuration;
extern uint8_t s_appliedAlarmDuration;
extern bool s_appliedDateAuto;
extern uint8_t s_appliedDateAutoDuration;
extern bool s_appliedRainForecastEnabled;
extern bool s_appliedZambrettiForecastEnabled;
extern SecondaryId s_secondaryActive;
extern int16_t s_displayRainValue;
extern bool s_displayRainError;
extern int16_t s_displayZambrettiValue;
extern bool s_displayZambrettiError;
extern bool s_fakeBmpPressureValid;
extern uint32_t s_fakeBmpPressurePa;
extern uint8_t s_fakeBmpPressureSampleId;
extern bool s_dateViewActive;
extern bool s_alarmViewActive;
extern bool s_alarmSetActive;
extern bool s_shiftSetActive;
extern bool s_paramSetActive;

void rtcSync(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute, uint8_t second);
uint8_t rtcRegValue(uint8_t reg);
void sampleLightSensor(int value);
void completeLightCycleAt(int value, uint32_t startMs);
