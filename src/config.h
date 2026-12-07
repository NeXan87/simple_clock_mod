#pragma once

#include <stdint.h> // uint8_t/uint16_t нужны таблицам мелодий BUZZER

// ================= ОТЛАДКА =================
// Общий выключатель отладочного вывода

#define DEBUG_MODE 1           // 1 = включена, 0 = выключена
#define DEBUG_BAUD_RATE 115200 // скорость Serial для отладки

// ================= КНОПКИ =================
// Три тактовые кнопки (UP, DOWN, SELECT), внешняя подтяжка 10 кОм к 5 В,
// кнопка замыкает на GND, RC-фильтр 100 нФ.

#define BUTTONS_UP_PIN 2     // D2, SW1
#define BUTTONS_DOWN_PIN 4   // D4, SW3
#define BUTTONS_SELECT_PIN 3 // D3, SW2
#define BUTTONS_TOTAL 3      // количество кнопок

#define BUTTONS_DEBOUNCE_MS 50 // антидребезг
#define BUTTONS_HOLD_MS 600    // таймаут удержания
#define BUTTONS_STEP_MS 200    // период импульсного удержания
#define BUTTONS_CLICK_MS 500   // таймаут ожидания повторных кликов

// ================= LIGHT SENSOR =================
// (фоторезистор на A3 — автоматическое приглушение индикаторов)

#define LIGHT_SENSOR_PIN                                                       \
  A3 // пин ADC: делитель 5В — R4 10к — A3 — фоторезистор — GND
#define LIGHT_SENSOR_UPDATE_MS 100  // период полного цикла усреднения, мс
#define LIGHT_SENSOR_SAMPLE_COUNT 8 // выборок на одно усреднение
#define LIGHT_SENSOR_SAMPLE_PAUSE_MS                                           \
  5 // пауза между выборками (C9 медленный, ~47 мс)
#define LIGHT_SENSOR_BRIGHT_MAX 255 // яркость индикаторов при ярком свете
#define LIGHT_SENSOR_BRIGHT_MIN 10  // яркость в полной темноте
#define LIGHT_SENSOR_ADC_BRIGHT 40  // нижняя граница ADC (яркий свет)
#define LIGHT_SENSOR_ADC_DARK 900   // верхняя граница ADC (полная темнота)
#define LIGHT_SENSOR_HYST_LEVEL                                                \
  100 // гистерезис выхода из состояния «полная темнота»

// ================= BUZZER =================
// Пассивный буззер BZ1: плюс на D9, минус на GND. Прерывистый сигнал будильника
// и мелодии-уведомления через встроенные tone()/noTone().
// Внимание: tone() на ATmega168 занимает Timer2, поэтому ШИМ на D3 и D11
// недоступен (analogWrite в проекте не используется, некритично).

#define BUZZER_PIN 9              // D9, BZ1: плюс буззера, минус на GND
#define BUZZER_ALARM_FREQ_HZ 1000 // частота прерывистого сигнала будильника, Гц
#define BUZZER_ALARM_ON_MS 200    // фаза «звук» будильника, мс
#define BUZZER_ALARM_OFF_MS 200   // фаза «тишина» будильника, мс

#define BUZZER_MELODY_MAX_MS                                                   \
  2000 // максимально допустимая длительность мелодии, мс
#define BUZZER_NOTIFICATION_COUNT                                              \
  4 // количество мелодий-уведомлений (== значения NotificationId)

/// Нота мелодии буззера.
struct BuzzerNote {
  uint16_t freqHz;     ///< частота, Гц; 0 = пауза
  uint16_t durationMs; ///< длительность ноты или паузы, мс
};

/// Мелодия-уведомление: последовательность нот.
struct BuzzerMelody {
  const BuzzerNote *notes; ///< ноты мелодии
  uint8_t count;           ///< количество нот
};

// Таблицы нот мелодий: {частота Гц, длительность мс}; частота 0 = пауза.

// Начало смены — восходящий «бодрый старт» (суммарно 350 мс)
constexpr BuzzerNote BUZZER_MELODY_SHIFT_START[] = {
    {523, 100},
    {659, 100},
    {784, 150},
};

// Начало обеда — нисходящий «на обед» (суммарно 360 мс)
constexpr BuzzerNote BUZZER_MELODY_LUNCH_START[] = {
    {784, 150},
    {0, 60},
    {659, 150},
};

// Конец обеда — восходящий «обед кончился» (суммарно 360 мс)
constexpr BuzzerNote BUZZER_MELODY_LUNCH_END[] = {
    {659, 150},
    {0, 60},
    {784, 150},
};

// Окончание смены — нисходящий «домой» (суммарно 640 мс)
constexpr BuzzerNote BUZZER_MELODY_SHIFT_END[] = {
    {523, 120},
    {392, 120},
    {330, 150},
    {262, 250},
};

// Таблица мелодий-уведомлений: индекс == NotificationId (buzzer.h);
// размер и длительности проверяются static_assert в buzzer.cpp
constexpr BuzzerMelody BUZZER_MELODIES[] = {
    {BUZZER_MELODY_SHIFT_START,
     sizeof(BUZZER_MELODY_SHIFT_START) / sizeof(BUZZER_MELODY_SHIFT_START[0])},
    {BUZZER_MELODY_LUNCH_START,
     sizeof(BUZZER_MELODY_LUNCH_START) / sizeof(BUZZER_MELODY_LUNCH_START[0])},
    {BUZZER_MELODY_LUNCH_END,
     sizeof(BUZZER_MELODY_LUNCH_END) / sizeof(BUZZER_MELODY_LUNCH_END[0])},
    {BUZZER_MELODY_SHIFT_END,
     sizeof(BUZZER_MELODY_SHIFT_END) / sizeof(BUZZER_MELODY_SHIFT_END[0])},
};

// ================= DS3231 =================
// (часы реального времени DS3231 по I2C — время, дата, расписание смен)

#define DS3231_I2C_ADDR 0x68      // адрес DS3231 на шине I2C
#define DS3231_TIMEZONE_H 3       // часовой пояс, часов (UTC+3)
#define DS3231_SYNC_PERIOD_S 3600 // период синхронизации с RTC, секунд
#define DS3231_TIME_STR_LEN 9     // буфер «hh:mm:ss»: 8 символов + '\0'

// пределы валидации сеттеров
#define DS3231_MAX_HOUR 23
#define DS3231_MAX_MINUTE 59
#define DS3231_MAX_SECOND 59
#define DS3231_MIN_MONTH 1
#define DS3231_MAX_MONTH 12
#define DS3231_MIN_DAY 1

// ================= SECOND DOTS =================
// (секундные точки часов: мигание по секунде RTC, ШИМ-плавность)

#define SECOND_DOTS_PIN 5           // пин точек (аноды LED, ШИМ Timer0)
#define SECOND_DOTS_FADE_IN_MS 200  // фаза нарастания, мс
#define SECOND_DOTS_HOLD_MS 150     // фаза плато полной яркости, мс
#define SECOND_DOTS_FADE_OUT_MS 200 // фаза затухания, мс
#define SECOND_DOTS_DARK_MS 450     // фаза темноты, мс (сумма фаз == 1000)
#define SECOND_DOTS_BLINK_LEVEL 255 // пиковая яркость мигания (0..255)
#define SECOND_DOTS_FORCE_LEVEL 255 // яркость принудительного включения
#define SECOND_DOTS_NIGHT_LEVEL 40  // множитель ночного приглушения (0..255)
#define SECOND_DOTS_PWM_RES 8       // разрядность ШИМ analogWrite, бит
