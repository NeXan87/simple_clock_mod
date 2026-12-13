#pragma once

#include <stdint.h>  // uint8_t/uint16_t нужны таблицам мелодий BUZZER

// ================= ОТЛАДКА =================
// Общий выключатель отладочного вывода

#define DEBUG_MODE      1       // 1 = включена, 0 = выключена
#define DEBUG_BAUD_RATE 115200  // скорость Serial для отладки

// ================= КНОПКИ =================
// Три тактовые кнопки (UP, DOWN, SELECT), внешняя подтяжка 10 кОм к 5 В,
// кнопка замыкает на GND, RC-фильтр 100 нФ.

#define BUTTONS_UP_PIN     2  // D2, SW1
#define BUTTONS_DOWN_PIN   4  // D4, SW3
#define BUTTONS_SELECT_PIN 3  // D3, SW2
#define BUTTONS_TOTAL      3  // количество кнопок

#define BUTTONS_DEBOUNCE_MS 50   // антидребезг
#define BUTTONS_HOLD_MS     600  // таймаут удержания
#define BUTTONS_STEP_MS     200  // период импульсного удержания
#define BUTTONS_CLICK_MS    500  // таймаут ожидания повторных кликов

// ================= LIGHT SENSOR =================
// (фоторезистор на A3 — автоматическое приглушение индикаторов)

#define LIGHT_SENSOR_PIN             A3   // пин ADC: делитель 5В — R4 10к — A3 — фоторезистор — GND
#define LIGHT_SENSOR_UPDATE_MS       100  // период полного цикла усреднения, мс
#define LIGHT_SENSOR_SAMPLE_COUNT    8    // выборок на одно усреднение
#define LIGHT_SENSOR_SAMPLE_PAUSE_MS 5    // пауза между выборками (C9 медленный, ~47 мс)
#define LIGHT_SENSOR_BRIGHT_MAX      255  // яркость индикаторов при ярком свете
#define LIGHT_SENSOR_BRIGHT_MIN      10   // яркость в полной темноте
#define LIGHT_SENSOR_ADC_BRIGHT      40   // нижняя граница ADC (яркий свет)
#define LIGHT_SENSOR_ADC_DARK        800  // верхняя граница ADC (полная темнота)
#define LIGHT_SENSOR_HYST_LEVEL      100  // гистерезис выхода из состояния «полная темнота»

// ================= BUZZER =================
// Пассивный буззер BZ1: плюс на D9, минус на GND. Мелодия будильника (Super
// Mario Bros, Overworld — Koji Kondo) и мелодии-уведомления через встроенные
// tone()/noTone().
// Внимание: tone() на ATmega168 занимает Timer2, поэтому ШИМ на D3 и D11
// недоступен (analogWrite в проекте не используется, некритично).

#define BUZZER_PIN                   9     // D9, BZ1: плюс буззера, минус на GND
#define BUZZER_ALARM_TEMPO           200   // темп мелодии будильника, четвертей в минуту
#define BUZZER_ALARM_NOTE_FILL_PCT   90    // доля длительности ноты под звук, %
#define BUZZER_ALARM_REPEAT_PAUSE_MS 2000  // пауза между повторами мелодии будильника, мс
#define BUZZER_ALARM_NOTE_COUNT      321   // количество нот мелодии будильника (сверка таблицы)
#define BUZZER_SAVE_BEEP_FREQ_HZ     2000  // частота бипа сохранения параметра
#define BUZZER_SAVE_BEEP_MS          120   // длительность ноты бипа сохранения
#define BUZZER_GREETING_ENABLED      1     // 1 = мелодия-приветствие при старте (тест буззера), 0 = тишина
#define BUZZER_GREETING_MAX_MS       1000  // предел длительности мелодии-приветствия, мс

#define BUZZER_MELODY_MAX_MS      2000  // максимально допустимая длительность мелодии, мс
#define BUZZER_NOTIFICATION_COUNT 5     // количество мелодий-уведомлений (== значения NotificationId)

/// Нота мелодии буззера.
struct BuzzerNote {
  uint16_t freqHz;      ///< частота, Гц; 0 = пауза
  uint16_t durationMs;  ///< длительность ноты или паузы, мс
};

/// Мелодия-уведомление: последовательность нот.
struct BuzzerMelody {
  const BuzzerNote* notes;  ///< ноты мелодии
  uint8_t count;            ///< количество нот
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

// Подтверждение сохранения — короткий бип
constexpr BuzzerNote BUZZER_MELODY_SAVE_OK[] = {{BUZZER_SAVE_BEEP_FREQ_HZ, BUZZER_SAVE_BEEP_MS}};

// Таблица мелодий-уведомлений: индекс == NotificationId (buzzer.h);
// размер и длительности проверяются static_assert в buzzer.cpp
constexpr BuzzerMelody BUZZER_MELODIES[] = {
    {BUZZER_MELODY_SHIFT_START, sizeof(BUZZER_MELODY_SHIFT_START) / sizeof(BUZZER_MELODY_SHIFT_START[0])},
    {BUZZER_MELODY_LUNCH_START, sizeof(BUZZER_MELODY_LUNCH_START) / sizeof(BUZZER_MELODY_LUNCH_START[0])},
    {BUZZER_MELODY_LUNCH_END, sizeof(BUZZER_MELODY_LUNCH_END) / sizeof(BUZZER_MELODY_LUNCH_END[0])},
    {BUZZER_MELODY_SHIFT_END, sizeof(BUZZER_MELODY_SHIFT_END) / sizeof(BUZZER_MELODY_SHIFT_END[0])},
    {BUZZER_MELODY_SAVE_OK, sizeof(BUZZER_MELODY_SAVE_OK) / sizeof(BUZZER_MELODY_SAVE_OK[0])},
};

// ================= DS3231 =================
// (часы реального времени DS3231 по I2C — время, дата, расписание смен)

#define DS3231_SET_BUILD_TIME \
  0                                // 1 = при каждой прошивке ставить время компиляции в RTC; 0 = не трогать
                                   // никогда
#define DS3231_I2C_ADDR      0x68  // адрес DS3231 на шине I2C
#define DS3231_TIMEZONE_H    3     // часовой пояс, часов (UTC+3)
#define DS3231_SYNC_PERIOD_S 3600  // период синхронизации с RTC, секунд
#define DS3231_TIME_STR_LEN  9     // буфер «hh:mm:ss»: 8 символов + '\0'

// пределы валидации сеттеров
#define DS3231_MAX_HOUR   23
#define DS3231_MAX_MINUTE 59
#define DS3231_MAX_SECOND 59
#define DS3231_MIN_MONTH  1
#define DS3231_MAX_MONTH  12
#define DS3231_MIN_DAY    1

// ================= SECOND DOTS =================
// (секундные точки часов: мигание по секунде RTC, ШИМ-плавность)

#define SECOND_DOTS_PIN         5     // пин точек (аноды LED, ШИМ Timer0)
#define SECOND_DOTS_INIT_ON_MS  2000  // старт: горят непрерывно, потом мигают
#define SECOND_DOTS_FADE_IN_MS  200   // фаза нарастания, мс
#define SECOND_DOTS_HOLD_MS     150   // фаза плато полной яркости, мс
#define SECOND_DOTS_FADE_OUT_MS 200   // фаза затухания, мс
#define SECOND_DOTS_DARK_MS     450   // фаза темноты, мс (сумма фаз == 1000)
#define SECOND_DOTS_BLINK_LEVEL 20    // пиковая яркость мигания (0..255)
#define SECOND_DOTS_FORCE_LEVEL 20    // яркость принудительного включения
#define SECOND_DOTS_NIGHT_LEVEL 5     // яркость мигания и форса ночью
#define SECOND_DOTS_PWM_RES     8     // разрядность ШИМ analogWrite, бит

// ================= DISPLAY =================
// (8-разрядное табло на MAX7219/7221: ЧЧ:ММ + доп. 8888)

#define DISPLAY_LOAD_PIN          10         // LOAD/CS драйвера
#define DISPLAY_SPI_HZ            1000000UL  // скорость SPI (лимит чипа 10 МГц)
#define DISPLAY_TEST_MS           2000       // тест индикаторов при старте, мс
#define DISPLAY_UPDATE_MS         100        // период пересчёта буфера, мс
#define DISPLAY_ROTATE_MS         3000       // ротация TEMP/HUMID/PRESSURE, мс
#define DISPLAY_BLINK_ON_MS       500        // мигание: свечение, мс
#define DISPLAY_BLINK_OFF_MS      500        // мигание: гашение, мс
#define DISPLAY_FADE_MS           500        // плавный переход яркости, мс
#define DISPLAY_BRIGHT_DAY        15         // дневная яркость (шкала чипа 0..15)
#define DISPLAY_BRIGHT_NIGHT      3          // ночная яркость (0 — не полный отказ)
#define DISPLAY_TEMP_DECIMALS     0          // знаков после точки: 0 = целое, 1 = X.Y
#define DISPLAY_HUMID_DECIMALS    0
#define DISPLAY_PRESSURE_DECIMALS 0
#define DISPLAY_PARAM_DECIMALS    0
// маппинг ролей на физические разряды DIG0..DIG7
#define DISPLAY_DIGIT_H1 0  // часы, старший
#define DISPLAY_DIGIT_H2 1
#define DISPLAY_DIGIT_M1 2
#define DISPLAY_DIGIT_M2 3
#define DISPLAY_DIGIT_S1 4  // доп. блок, левый
#define DISPLAY_DIGIT_S2 5
#define DISPLAY_DIGIT_S3 6
#define DISPLAY_DIGIT_S4 7

// ================= DHT22 =================
// (датчик температуры и влажности DHT22, однопроводной протокол)

#define DHT22_PIN       8         // DATA датчика на D8
#define DHT22_UPDATE_MS 10000     // период опроса, мс (физминимум DHT22 — 2000)
#define DHT22_WARMUP_MS 2500      // задержка первого опроса после подачи питания
#define DHT22_TEMP_MIN  (-40.0f)  // рабочий диапазон DHT22, °C
#define DHT22_TEMP_MAX  (80.0f)

// ================= BMP280 =================
// (кратко: датчик атмосферного давления и температуры, режим без библиотеки)

#define BMP280_I2C_ADDR_1    0x76       // адрес при SDO -> GND
#define BMP280_I2C_ADDR_2    0x77       // адрес при SDO -> VCC
#define BMP280_UPDATE_MS     10000      // период опроса, мс
#define BMP280_PRESS_MIN_HPA 300        // нижняя граница давления, гПа
#define BMP280_PRESS_MAX_HPA 1100       // верхняя граница давления, гПа
#define BMP280_TEMP_MIN_C    (-40)      // нижняя граница температуры, °C
#define BMP280_TEMP_MAX_C    80         // верхняя граница температуры, °C
#define BMP280_HPA_TO_MMHG   0.750062f  // пересчёт гПа -> мм рт. ст.

// ================= TIME SET =================
// (кратко: настройка времени и даты кнопками)

#define TIME_SET_IDLE_MS  15000  // таймаут бездействия до выхода, мс
#define TIME_SET_YEAR_MIN 2000   // минимальный настраиваемый год (диапазон RTC)
#define TIME_SET_YEAR_MAX 2099   // максимальный настраиваемый год (диапазон RTC)

// ================= EDIT VIEW =================
// (мигание разрядов и точки при редактировании: ЧЧ:ММ / ДД.ММ / ГГГГ)

#define EDIT_VIEW_NONE_DP_MASK 0x00  // DP погашены: ЧЧ:ММ, ГГГГ
#define EDIT_VIEW_DATE_DP_MASK 0x02  // ДД.ММ: DP 2-го разряда — точка после ДД

// ================= DATE VIEW =================
// (показ даты ДД.ММ.ГГГГ по клику DOWN в режиме часов)

#define DATE_VIEW_SHOW_MS         5000  // длительность показа даты, мс
#define DATE_VIEW_PRIMARY_DP_MASK 0x0A  // DP главных разрядов: точка после ДД (бит 1) и после ММ (бит 3)

// ================= ALARM VIEW =================
// (показ времени будильника ЧЧ:ММ по клику UP в режиме часов)

#define ALARM_VIEW_SHOW_MS 5000  // длительность показа времени будильника, мс
// DP главных разрядов при показе: без точек. Двоеточие ЧЧ:ММ — это
// секундные точки (secondDotsForceOn), а DP4 — индикатор включённости
// будильника — управляется модулем alarm, ИЛИ-ится с маской в драйвере
// и горит в любом режиме, пока будильник включён
#define ALARM_VIEW_PRIMARY_DP_MASK 0x00

// ================= AUTO BRIGHT =================
// (автоматическое приглушение табло и секундных точек по фоторезистору)

#define AUTO_BRIGHT_DELAY_MS 1000  // устойчивые темнота/свет до переключения, мс

// ================= AT24 =================
// (EEPROM AT24C32 на модуле RTC: хранилище настроек)

#define AT24_I2C_ADDR         0x57  // адрес EEPROM (перемычки A0/A1/A2 модуля)
#define AT24_PAGE_SIZE        32    // размер страницы записи, байт
#define AT24_WIRE_CHUNK       28    // кусок за одну транзакцию (буфер Wire 32 − 2 адреса)
#define AT24_WRITE_TIMEOUT_MS 20    // таймаут ожидания готовности после записи

// ================= SETTINGS =================
// (сохранение параметров в EEPROM: слот 8 байт на параметр)

#define SETTINGS_PARAMS_TOTAL 100  // максимум параметров (Pr00..Pr99)
#define SETTINGS_SLOT_SIZE    8    // размер слота одного параметра, байт

// ================= PARAM_SET =================
// (редактор параметров на главных разрядах: тройной клик SELECT → PrNN →
// значение)

#define PARAM_SET_IDLE_MS 15000  // таймаут бездействия: выход без сохранения

// ================= ALARM =================
// (будильник: слот в EEPROM, срабатывание, автоотключение)

#define ALARM_EEPROM_ADDR \
  (SETTINGS_PARAMS_TOTAL * SETTINGS_SLOT_SIZE)  // слот после карты параметров
                                                // (адрес 800)
#define ALARM_IDLE_MS     15000                 // таймаут бездействия редактора будильника
#define ALARM_AUTO_OFF_MS 600000UL              // автоотключение сигнала, 10 минут
