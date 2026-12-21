#pragma once

// ================= ОТЛАДКА =================
// Общий выключатель отладочного вывода

#define DEBUG_MODE       0       // 1 = включена, 0 = выключена
#define DEBUG_BAUD_RATE  115200  // скорость Serial для отладки
#define DEBUG_DRIVERS_MS 1000    // период вывода состояния драйверов, мс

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
// Калибровка автояркости — дефолты параметров Pr04–Pr07: правятся в редакторе
// параметров, заводской сброс Pr00 возвращает их. Драйвер использует копии,
// применяемые settingsApplyAll() через сеттеры (см. light_sensor.h).
#define LIGHT_SENSOR_BRIGHT_MAX 255   // Pr04: яркость индикаторов при ярком свете
#define LIGHT_SENSOR_BRIGHT_MIN 10    // Pr05: яркость в полной темноте
#define LIGHT_SENSOR_ADC_BRIGHT 40    // Pr06: нижняя граница ADC (яркий свет)
#define LIGHT_SENSOR_ADC_DARK   800   // Pr07: верхняя граница ADC (полная темнота)
#define LIGHT_SENSOR_ADC_MAX    1020  // верх порогов ADC Pr06/Pr07: 1023 − 3 = 1020, кратен шагу 5
#define LIGHT_SENSOR_HYST_LEVEL 100   // гистерезис выхода из состояния «полная темнота»

// ================= BUZZER =================
// Пассивный буззер BZ1: плюс на D9, минус на GND. Мелодия будильника (Super
// Mario Bros, Overworld — Koji Kondo), приветствие и мелодии-уведомления
// через встроенные tone()/noTone(). Ноты каждой мелодии — в своём модуле
// buzzer_*_melody внутри папки драйвера (src/drivers/buzzer).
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
#define BUZZER_MELODY_MAX_MS         2000  // максимально допустимая длительность мелодии-уведомления, мс

// ================= DS3231 =================
// (часы реального времени DS3231 по I2C — время, дата, расписание смен)

#define DS3231_SET_BUILD_TIME \
  0                                 // 1 = при каждой прошивке ставить время компиляции в RTC; 0 = не трогать
                                    // никогда
#define DS3231_I2C_ADDR      0x68   // адрес DS3231 на шине I2C
#define DS3231_TIMEZONE_H    3      // Pr15: дефолт часового пояса, часов (UTC+3)
#define DS3231_TIMEZONE_MIN  (-12)  // нижняя граница пояса: UTC−12
#define DS3231_TIMEZONE_MAX  14     // верхняя граница пояса: UTC+14
#define DS3231_SYNC_PERIOD_S 3600   // период синхронизации с RTC, секунд
#define DS3231_TIME_STR_LEN  9      // буфер «hh:mm:ss»: 8 символов + '\0'
#define DS3231_RETRY_S       1      // пауза до повторной попытки чтения после ошибки I2C

// пределы валидации сеттеров
#define DS3231_MAX_HOUR   23    // верхняя граница часа (0..23)
#define DS3231_MAX_MINUTE 59    // верхняя граница минут (0..59)
#define DS3231_MAX_SECOND 59    // верхняя граница секунд (0..59)
#define DS3231_MIN_MONTH  1     // нижняя граница месяца (1..12)
#define DS3231_MAX_MONTH  12    // верхняя граница месяца (1..12)
#define DS3231_MIN_DAY    1     // нижняя граница дня месяца
#define DS3231_MIN_YEAR   2000  // нижняя граница года для сеттера (чип хранит 00–99)
#define DS3231_MAX_YEAR   2099  // верхняя граница: бит века в регистре месяцев, следующий переворот — 2100

// ================= SECOND DOTS =================
// (секундные точки часов: мигание по секунде RTC, ШИМ-плавность)

#define SECOND_DOTS_PIN         5     // пин точек (аноды LED, ШИМ Timer0)
#define SECOND_DOTS_INIT_ON_MS  2000  // старт: горят непрерывно, потом мигают
#define SECOND_DOTS_FADE_IN_MS  200   // фаза нарастания, мс
#define SECOND_DOTS_HOLD_MS     150   // фаза плато полной яркости, мс
#define SECOND_DOTS_FADE_OUT_MS 200   // фаза затухания, мс
#define SECOND_DOTS_DARK_MS     450   // фаза темноты, мс (сумма фаз == 1000)
#define SECOND_DOTS_BLINK_LEVEL 20    // Pr08: пиковая яркость мигания (0..255), дефолт параметра
#define SECOND_DOTS_FORCE_LEVEL 20    // Pr09: яркость принудительного включения, дефолт параметра
#define SECOND_DOTS_NIGHT_LEVEL 5     // Pr10: ночная яркость мигания/форса, дефолт параметра
#define SECOND_DOTS_PWM_RES     8     // разрядность ШИМ analogWrite, бит

// ================= DISPLAY =================
// (8-разрядное табло на MAX7219/7221: ЧЧ:ММ + доп. 8888)

#define DISPLAY_LOAD_PIN                    10         // LOAD/CS драйвера
#define DISPLAY_SPI_HZ                      1000000UL  // скорость SPI (лимит чипа 10 МГц)
#define DISPLAY_TEST_MS                     2000       // тест индикаторов при старте, мс
#define DISPLAY_UPDATE_MS                   100        // период пересчёта буфера, мс
#define DISPLAY_ROTATE_MS                   4000      // ротация вторичных показаний, мс (Pr13: параметр хранит секунды)
#define DISPLAY_DAILY_EXTREMES_FRAME_MS     3000      // дефолт кадра суточных экстремумов, мс
#define DAILY_EXTREMES_INVALID_DATE_KEY     0xFFFF    // sentinel даты до первого валидного RTC
#define DAILY_EXTREMES_YEAR_KEY_MODULUS     100       // в RTC сохраняются две последние цифры года
#define DAILY_EXTREMES_YEAR_KEY_MULTIPLIER  512       // множитель года в компактном ключе даты
#define DAILY_EXTREMES_MONTH_KEY_MULTIPLIER 32        // множитель месяца в компактном ключе даты
#define DAILY_EXTREMES_FRAME_COUNT          4         // HI/LO температуры и влажности
#define DAILY_EXTREMES_TEMP_FRAME_COUNT     2         // сначала два кадра температуры
#define DAILY_EXTREMES_HIGH_FRAME_INDEX     0         // индекс HI первого типа измерения
#define DAILY_EXTREMES_HUMIDITY_HIGH_FRAME_INDEX 2    // индекс HI влажности
#define DAILY_EXTREMES_SYMBOL_COUNT              4    // символа главного индикатора
#define DAILY_EXTREMES_DECIMAL_BASE              10   // основание десятичной системы
#define DAILY_EXTREMES_HUMIDITY_MAX              99   // предел отображения влажности, %
#define DAILY_EXTREMES_ROUNDING_OFFSET_TENTHS    5    // округление десятых до целого
#define DAILY_EXTREMES_HUMIDITY_MAX_TENTHS       985  // порог округления влажности до 99 %
#define DAILY_EXTREMES_MS_PER_SECOND             1000UL  // миллисекунд в секунде
#define DISPLAY_SECONDARY_ROTATE_COUNT           5       // TEMP, HUMID, PRESSURE, RAIN и ZAM
#define DISPLAY_BLINK_ON_MS                      500     // мигание: свечение, мс
#define DISPLAY_BLINK_OFF_MS                     500     // мигание: гашение, мс
#define DISPLAY_FADE_MS                          500     // плавный переход яркости, мс
#define DISPLAY_BRIGHT_DAY                       15      // дневная яркость (Pr11: дефолт параметра, шкала чипа 0..15)
#define DISPLAY_BRIGHT_NIGHT                     3       // ночная яркость (Pr12: дефолт параметра, 0 — не полный отказ)
#define DISPLAY_TEMP_DECIMALS                    0       // знаков после точки: 0 = целое, 1 = X.Y
#define DISPLAY_HUMID_DECIMALS                   0       // знаков после точки при отображении влажности
#define DISPLAY_PRESSURE_DECIMALS                0       // знаков после точки при отображении давления
#define DISPLAY_PARAM_DECIMALS                   0       // знаков после точки при отображении значения параметра
// маппинг ролей на физические разряды DIG0..DIG7
#define DISPLAY_DIGIT_H1 0  // часы, старший
#define DISPLAY_DIGIT_H2 1  // часы, младший
#define DISPLAY_DIGIT_M1 2  // минуты, старший
#define DISPLAY_DIGIT_M2 3  // минуты, младший
#define DISPLAY_DIGIT_S1 4  // доп. блок, левый
#define DISPLAY_DIGIT_S2 5  // доп. блок, второй слева
#define DISPLAY_DIGIT_S3 6  // доп. блок, третий слева
#define DISPLAY_DIGIT_S4 7  // доп. блок, правый

// ================= SEG_ANIM =================
// Движок анимаций перехода сегментов; используется драйвером max72xx.
// Коды эффектов совпадают со значениями SegAnim (seg_anim.h):
// 0 NONE, 1 BLINK, 2 ROLL_UP, 3 ROLL_DOWN, 4 TWIST_FILL,
// 5 TWIST_CLEAR, 6 SLIDE_UP, 7 SLIDE_DOWN. Код 8 — не эффект, а режим
// «автоцикл» для Pr02/Pr03: каждый запущенный переход берёт следующий
// эффект по кругу 1..7.

#define DISPLAY_ANIM_MS        300U  // длительность анимации перехода, мс
#define DISPLAY_ANIM_FRAME_MS  40U   // шаг кадров анимации, мс (~25 кадров/с)
#define DISPLAY_PRIMARY_ANIM   2U    // смена минуты на ЧЧ:ММ: ROLL_UP (параметр Pr02)
#define DISPLAY_SECONDARY_ANIM 3U    // ротация вторичных показаний: TWIST_FILL (параметр Pr03)
#define DISPLAY_ANIM_AUTO      8U    // код автоцикла (Pr02/Pr03): эффекты 1..7 по очереди

// ================= DHT22 =================
// (датчик температуры и влажности DHT22, однопроводной протокол)

#define DHT22_PIN             8       // DATA датчика на D8
#define DHT22_UPDATE_MS       10000   // период опроса, мс (Pr16: параметр хранит секунды; физминимум DHT22 — 2000)
#define DHT22_WARMUP_MS       2500    // задержка первого опроса после подачи питания
#define DHT22_TEMP_MIN_T      (-400)  // рабочий диапазон DHT22, десятые доли °C (−40,0)
#define DHT22_TEMP_MAX_T      (800)   // +80,0 °C
#define DHT22_SMOOTH_K        4       // сглаживание EMA: доля рассогласования 1/K за опрос; 1 — без сглаживания
#define DHT22_TEMP_COMP_DEF_T 0       // Pr17: дефолт компенсации температуры, десятые доли °C
#define DHT22_TEMP_COMP_MIN_T (-70)   // Pr17: предел компенсации, десятые доли °C (−7,0 °C)
#define DHT22_TEMP_COMP_MAX_T (70)    // Pr17: предел компенсации, десятые доли °C (+7,0 °C)

// ================= BMP280 =================
// (кратко: датчик атмосферного давления и температуры, режим без библиотеки)

#define BMP280_I2C_ADDR_1    0x76   // адрес при SDO -> GND
#define BMP280_I2C_ADDR_2    0x77   // адрес при SDO -> VCC
#define BMP280_UPDATE_MS     10000  // период опроса, мс (Pr17: параметр хранит секунды)
#define BMP280_PRESS_MIN_HPA 300    // нижняя граница давления, гПа
#define BMP280_PRESS_MAX_HPA 1100   // верхняя граница давления, гПа
#define BMP280_TEMP_MIN_C    (-40)  // нижняя граница температуры, °C
#define BMP280_TEMP_MAX_C    80     // верхняя граница температуры, °C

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

#define DATE_VIEW_SHOW_MS          5000  // длительность показа даты, мс (Pr18: параметр хранит секунды)
#define DATE_VIEW_AUTO_SHOW_MS     3000  // длительность автоматического показа даты, мс (Pr21)
#define DATE_VIEW_AUTO_SHOW_SECOND 30    // секунда каждой минуты для автоматического показа
#define DATE_VIEW_MINUTES_PER_HOUR 60    // минут в часе для отслеживания автопоказа
#define DATE_VIEW_PRIMARY_DP_MASK  0x0A  // DP главных разрядов: точка после ДД (бит 1) и после ММ (бит 3)

// ================= ALARM VIEW =================
// (показ времени будильника ЧЧ:ММ по двойному клику UP в режиме часов)

#define ALARM_VIEW_SHOW_MS 5000  // длительность показа времени будильника, мс (Pr20: параметр хранит секунды)
// DP главных разрядов при показе: без точек. Двоеточие ЧЧ:ММ — это
// секундные точки (secondDotsForceOn), а DP4 — индикатор включённости
// будильника — управляется модулем alarm, ИЛИ-ится с маской в драйвере
// и горит в любом режиме, пока будильник включён
#define ALARM_VIEW_PRIMARY_DP_MASK 0x00  // маска точек главных разрядов: все точки выключены

// ================= AUTO BRIGHT =================
// (автоматическое приглушение табло и секундных точек по фоторезистору)

#define AUTO_BRIGHT_DELAY_MS 1000  // устойчивые темнота/свет до переключения, мс (Pr14: параметр хранит секунды)

// ================= AT24 =================
// (EEPROM AT24C32 на модуле RTC: хранилище настроек)

#define AT24_I2C_ADDR         0x57  // адрес EEPROM (перемычки A0/A1/A2 модуля)
#define AT24_CAPACITY_BYTES   4096  // объём AT24C32, байт
#define AT24_PAGE_SIZE        32    // размер страницы записи, байт
#define AT24_WIRE_CHUNK       28    // кусок за одну транзакцию (буфер Wire 32 − 2 адреса)
#define AT24_WRITE_TIMEOUT_MS 20    // таймаут ожидания готовности после записи
#define AT24_RETRY_MS         1000  // интервал повторной проверки доступности EEPROM

// ================= SETTINGS =================
// Pr00–Pr26 используют последовательные 8-байтовые слоты.
// Будильник и расписание занимают фиксированные слоты в конце EEPROM.

#define SETTINGS_PARAMS_TOTAL 27  // число параметров Pr00..Pr26
#define SETTINGS_SLOT_SIZE    8   // размер слота одного параметра, байт

// Дескрипторы параметров для таблицы PARAMS в settings.cpp:
// Pr00 — флаг сброса настроек (значение не хранится, см. PARAM_SET_RESET_*),
// Pr01 — динамик (дефолт включён).
// Pr02 — код анимации смены минуты на ЧЧ:ММ (см. SegAnim в seg_anim.h).
// Pr03 — код анимации ротации TEMP/HUMID/PRESSURE/RAIN/ZAM (см. SegAnim).
// Коды SegAnim: 0 NONE, 1 BLINK, 2 ROLL_UP, 3 ROLL_DOWN, 4 TWIST_FILL,
// 5 TWIST_CLEAR, 6 SLIDE_UP, 7 SLIDE_DOWN; код 8 — автоцикл: эффекты 1..7
// сменяются по очереди (см. DISPLAY_ANIM_AUTO).
// Pr04 — яркость индикаторов при ярком свете (дефолт LIGHT_SENSOR_BRIGHT_MAX).
// Pr05 — яркость индикаторов в темноте (дефолт LIGHT_SENSOR_BRIGHT_MIN).
// Pr06 — нижняя граница ADC при ярком свете (дефолт LIGHT_SENSOR_ADC_BRIGHT).
// Pr07 — верхняя граница ADC в темноте (дефолт LIGHT_SENSOR_ADC_DARK).
// Для Pr04/Pr05 диапазон общий; для Pr06/Pr07 диапазон общий.
// Шаг настройки Pr04–Pr07 задаётся SETTINGS_LIGHT_STEP.
// Pr08 — пиковая яркость мигания секундных точек (дефолт SECOND_DOTS_BLINK_LEVEL).
// Pr09 — яркость принудительного включения точек (дефолт SECOND_DOTS_FORCE_LEVEL).
// Pr10 — ночная яркость точек (дефолт SECOND_DOTS_NIGHT_LEVEL).
// Диапазон настройки Pr08–Pr10 общий; шаг задаётся SETTINGS_DOTS_STEP.
// Pr11 — дневная яркость табло (дефолт DISPLAY_BRIGHT_DAY).
// Pr12 — ночная яркость табло (дефолт DISPLAY_BRIGHT_NIGHT).
// Диапазон настройки Pr11/Pr12 общий по шкале MAX7219; шаг настройки — 1.
// Pr13 — период ротации дополнительных показаний, секунд (дефолт DISPLAY_ROTATE_MS).
// Pr14 — задержка подтверждения день/ночь автояркостью, секунд
// (дефолт AUTO_BRIGHT_DELAY_MS).
// Pr13 и Pr14 хранят секунды; дефолты берутся из миллисекундных констант.
// Шаг настройки Pr13 и Pr14 — 1 секунда.
// Pr15 — часовой пояс (дефолт DS3231_TIMEZONE_H из секции DS3231).
// Pr16 — период опроса DHT22, секунд (дефолт DHT22_UPDATE_MS).
// Pr17 — компенсация температуры DHT22, десятые доли °C: на табло −7.0…+7.0
// с точкой после целого разряда, в EEPROM хранится со смещением
// SETTINGS_DHTCOMP_BIAS, шаг правки — SETTINGS_DHTCOMP_STEP (0,5 °C).
// Pr18 — период опроса BMP280, секунд (дефолт BMP280_UPDATE_MS).
// Pr19 — длительность показа даты по DOWN, секунд (дефолт DATE_VIEW_SHOW_MS).
// Pr20 — длительность показа времени будильника, секунд (дефолт ALARM_VIEW_SHOW_MS).
// Pr21 — автоматический показ даты: 0 = выключен, 1 = включён (дефолт 1).
// Pr22 — длительность автоматического показа даты, секунд
// (дефолт DATE_VIEW_AUTO_SHOW_MS).
// Pr23 — индекс RAIN: 0 = выключен, 1 = включен.
// Pr24 — индекс Замбретти ZAM: 0 = выключен, 1 = включен.
// Pr25 — уведомления расписания смен: 0 = выключены (мелодии молчат и вход
// в редактор расписания одиночным SELECT закрыт), 1 = включены.
// Pr26 — длительность каждого кадра показа экстремумов температуры/влажности, секунд.
// Pr16 и Pr18–Pr20, Pr22, Pr26 хранят секунды (Pr21 — флаг вкл/выкл); дефолты
// секундных берутся из миллисекундных констант, шаг настройки — 1 секунда.
// Для Pr16 минимум — 2 секунды (физический минимум DHT22 между чтениями,
// см. DHT22_UPDATE_MS).
#define SETTINGS_SOUND_DEF     1                       // Pr01: динамик включён по умолчанию
#define SETTINGS_SOUND_MIN     0                       // Pr01: 0 — выключен (мелодии и сигналы молчат)
#define SETTINGS_SOUND_MAX     1                       // Pr01: 1 — включён
#define SETTINGS_PRIM_ANIM_DEF DISPLAY_PRIMARY_ANIM    // Pr02: анимация смены минуты на ЧЧ:ММ
#define SETTINGS_SEC_ANIM_DEF  DISPLAY_SECONDARY_ANIM  // Pr03: анимация ротации TEMP/HUMID/PRESSURE/RAIN/ZAM
#define SETTINGS_ANIM_MIN      0                       // мин. код эффекта анимации (NONE)
#define SETTINGS_ANIM_MAX      DISPLAY_ANIM_AUTO       // макс. код: 7 (SLIDE_DOWN) или 8 (автоцикл)

// Pr04–Pr07: калибровка автояркости. Дефолты алиасят константы секции
// LIGHT SENSOR; диапазоны правки в редакторе — общие для пар (Pr04/Pr05 и
// Pr06/Pr07), шаг правки — SETTINGS_LIGHT_STEP.
#define SETTINGS_LIGHT_BRMAX_DEF LIGHT_SENSOR_BRIGHT_MAX  // Pr04: яркость при ярком свете
#define SETTINGS_LIGHT_BRMIN_DEF LIGHT_SENSOR_BRIGHT_MIN  // Pr05: яркость в полной темноте
#define SETTINGS_LIGHT_ADCLO_DEF LIGHT_SENSOR_ADC_BRIGHT  // Pr06: нижняя граница ADC (яркий свет)
#define SETTINGS_LIGHT_ADCHI_DEF LIGHT_SENSOR_ADC_DARK    // Pr07: верхняя граница ADC (полная темнота)
#define SETTINGS_LIGHT_BRMIN     10                       // мин. яркость индикаторов (диапазон Pr04/Pr05)
#define SETTINGS_LIGHT_BRMAX     255                      // макс. яркость индикаторов (диапазон Pr04/Pr05)
#define SETTINGS_LIGHT_ADCMIN    0                        // мин. порог ADC (диапазон Pr06/Pr07)
#define SETTINGS_LIGHT_ADCMAX    LIGHT_SENSOR_ADC_MAX     // макс. порог ADC (диапазон Pr06/Pr07)
#define SETTINGS_LIGHT_STEP      5                        // шаг правки Pr04–Pr07 кнопками UP/DOWN

// Pr08–Pr10: яркости секундных точек (диапазон общий, шаг правки —
// SETTINGS_DOTS_STEP).
#define SETTINGS_DOTS_BLINK_DEF SECOND_DOTS_BLINK_LEVEL  // Pr08: пиковая яркость мигания точек
#define SETTINGS_DOTS_FORCE_DEF SECOND_DOTS_FORCE_LEVEL  // Pr09: яркость форс-режима точек
#define SETTINGS_DOTS_NIGHT_DEF SECOND_DOTS_NIGHT_LEVEL  // Pr10: ночная яркость мигания/форса
#define SETTINGS_DOTS_MIN       0                        // мин. яркость точек (диапазон Pr08–Pr10)
#define SETTINGS_DOTS_MAX       255                      // макс. яркость точек (диапазон Pr08–Pr10)
#define SETTINGS_DOTS_STEP      5                        // шаг правки Pr08–Pr10 кнопками UP/DOWN

// Pr11/Pr12: яркости табло день/ночь по шкале чипа MAX7219 (диапазон общий,
// шаг правки — 1); Pr13: период ротации вторичных показаний и Pr14: задержка
// подтверждения день/ночь в автояркости — оба хранят СЕКУНДЫ (дефолты
// алиасят миллисекундные константы), шаг правки — 1.
#define SETTINGS_BRDAY_DEF      DISPLAY_BRIGHT_DAY             // Pr11: дневная яркость табло
#define SETTINGS_BRNIGHT_DEF    DISPLAY_BRIGHT_NIGHT           // Pr12: ночная яркость табло
#define SETTINGS_BR_MIN         1                              // мин. яркость табло (диапазон Pr11/Pr12)
#define SETTINGS_BR_MAX         15                             // макс. яркость табло (шкала чипа 0..15)
#define SETTINGS_ROTATE_DEF     (DISPLAY_ROTATE_MS / 1000)     // Pr13: ротация доп. показаний, секунд
#define SETTINGS_ROTATE_MIN     1                              // мин. период ротации, секунд
#define SETTINGS_ROTATE_MAX     99                             // макс. период ротации, секунд
#define SETTINGS_AUTOBRIGHT_DEF (AUTO_BRIGHT_DELAY_MS / 1000)  // Pr14: задержка автояркости, секунд
#define SETTINGS_AUTOBRIGHT_MIN 1                              // мин. задержка автояркости, секунд
#define SETTINGS_AUTOBRIGHT_MAX 99                             // макс. задержка автояркости, секунд

// Pr16 и Pr18–Pr20, Pr22: периоды опроса датчиков и длительности показов —
// хранят СЕКУНДЫ (дефолты алиасят миллисекундные константы), шаг правки — 1.
// Минимум Pr16 — 2 с: физминимум DHT22 между чтениями (см. DHT22_UPDATE_MS).
#define SETTINGS_DHT_DEF (DHT22_UPDATE_MS / 1000)  // Pr16: опрос DHT22, секунд
#define SETTINGS_DHT_MIN 2                         // мин. период опроса DHT22, секунд (физминимум)
#define SETTINGS_DHT_MAX 99                        // макс. период опроса DHT22, секунд

// Pr17: компенсация температуры DHT22 — десятые доли °C; на табло −7.0…+7.0
// с точкой (в EEPROM хранится со смещением SETTINGS_DHTCOMP_BIAS, как Pr15).
// Шаг правки — SETTINGS_DHTCOMP_STEP: 0,5 °C достаточно для сдвига на
// внутренний нагрев корпуса.
#define SETTINGS_DHTCOMP_DEF  (DHT22_TEMP_COMP_DEF_T + SETTINGS_DHTCOMP_BIAS)  // Pr17: без компенсации (0.0 °C)
#define SETTINGS_DHTCOMP_MIN  (DHT22_TEMP_COMP_MIN_T + SETTINGS_DHTCOMP_BIAS)  // Pr17: −7,0 °C
#define SETTINGS_DHTCOMP_MAX  (DHT22_TEMP_COMP_MAX_T + SETTINGS_DHTCOMP_BIAS)  // Pr17: +7,0 °C
#define SETTINGS_DHTCOMP_BIAS 70                                               // Pr17: на табло показывается value − 70
#define SETTINGS_DHTCOMP_STEP 5                                                // шаг правки Pr17: 0,5 °C

#define SETTINGS_BMP_DEF            (BMP280_UPDATE_MS / 1000)        // Pr18: опрос BMP280, секунд
#define SETTINGS_BMP_MIN            1                                // мин. период опроса BMP280, секунд
#define SETTINGS_BMP_MAX            99                               // макс. период опроса BMP280, секунд
#define SETTINGS_DATEVIEW_DEF       (DATE_VIEW_SHOW_MS / 1000)       // Pr19: показ даты, секунд
#define SETTINGS_DATEVIEW_MIN       1                                // мин. длительность показа даты, секунд
#define SETTINGS_DATEVIEW_MAX       99                               // макс. длительность показа даты, секунд
#define SETTINGS_ALARMVIEW_DEF      (ALARM_VIEW_SHOW_MS / 1000)      // Pr20: показ будильника, секунд
#define SETTINGS_ALARMVIEW_MIN      1                                // мин. длительность показа будильника, секунд
#define SETTINGS_ALARMVIEW_MAX      99                               // макс. длительность показа будильника, секунд
#define SETTINGS_DATEAUTO_DEF       1                                // Pr21: автопоказ даты включён
#define SETTINGS_DATEAUTO_MIN       0                                // Pr21: отключить автопоказ даты
#define SETTINGS_DATEAUTO_MAX       1                                // Pr21: включить автопоказ даты
#define SETTINGS_DATEAUTODUR_DEF    (DATE_VIEW_AUTO_SHOW_MS / 1000)  // Pr22: автопоказ даты, секунд
#define SETTINGS_DATEAUTODUR_MIN    1                                // Pr22: мин. длительность автопоказа, секунд
#define SETTINGS_DATEAUTODUR_MAX    10                               // Pr22: макс. длительность автопоказа, секунд
#define SETTINGS_RAIN_DEF           1                                // Pr23: индекс RAIN включён
#define SETTINGS_RAIN_MIN           0                                // Pr23: индекс RAIN выключен
#define SETTINGS_RAIN_MAX           1                                // Pr23: индекс RAIN включён
#define SETTINGS_ZAM_DEF            1                                // Pr24: индекс ZAM включён
#define SETTINGS_ZAM_MIN            0                                // Pr24: индекс ZAM выключен
#define SETTINGS_ZAM_MAX            1                                // Pr24: индекс ZAM включён
#define SETTINGS_SHIFTNOTIF_DEF     1                                // Pr25: уведомления расписания включены
#define SETTINGS_SHIFTNOTIF_MIN     0                                // Pr25: уведомления расписания выключены
#define SETTINGS_SHIFTNOTIF_MAX     1                                // Pr25: уведомления расписания включены
#define SETTINGS_DAILY_EXTREMES_DEF (DISPLAY_DAILY_EXTREMES_FRAME_MS / 1000)  // Pr26: длительность кадра, секунд
#define SETTINGS_DAILY_EXTREMES_MIN 2                                         // Pr26: минимум секунд на кадр
#define SETTINGS_DAILY_EXTREMES_MAX 10                                        // Pr26: максимум секунд на кадр

// Pr15: часовой пояс, на табло отображается со знаком (UTC−12…UTC+14),
// хранится со смещением SETTINGS_TIMEZONE_BIAS: 0 = UTC−12, 12 = UTC±0,
// 15 = UTC+3, 26 = UTC+14 (известный диапазон поясов).
#define SETTINGS_TIMEZONE_DEF  (DS3231_TIMEZONE_H + 12)    // Pr15: UTC+3 → 15
#define SETTINGS_TIMEZONE_MIN  (DS3231_TIMEZONE_MIN + 12)  // Pr15: 0 = UTC−12
#define SETTINGS_TIMEZONE_MAX  (DS3231_TIMEZONE_MAX + 12)  // Pr15: 26 = UTC+14
#define SETTINGS_TIMEZONE_BIAS 12                          // Pr15: на табло показывается value − 12

// ================= PARAM_SET =================
// (редактор параметров на главных разрядах: тройной клик SELECT → PrNN →
// значение; Pr00 — флаг сброса настроек на заводские)

#define PARAM_SET_IDLE_MS     15000  // таймаут бездействия: выход без сохранения
#define PARAM_SET_RESET_PARAM 0      // номер служебного параметра: Pr00
#define PARAM_SET_RESET_OFF   0      // значение флага Pr00: сброса нет
#define PARAM_SET_RESET_ON    1      // значение флага Pr00: сбросить настройки

// ================= ALARM =================
// (будильник: слот в EEPROM, срабатывание, автоотключение)

#define ALARM_EEPROM_SLOT_SIZE SETTINGS_SLOT_SIZE
#define ALARM_EEPROM_ADDR      (AT24_CAPACITY_BYTES - ALARM_EEPROM_SLOT_SIZE)  // фиксированный адрес: 4088
#define ALARM_IDLE_MS          15000     // таймаут бездействия редактора будильника
#define ALARM_AUTO_OFF_MS      600000UL  // автоотключение сигнала, 10 минут

// ================= SHIFT =================
// (расписание смен: уведомления начала и конца смены и обеда)

#define SHIFT_EEPROM_SLOT_SIZE 39                                              // размер записи 16 времён и маски, байт
#define SHIFT_EEPROM_ADDR      (ALARM_EEPROM_ADDR - (SHIFT_EEPROM_SLOT_SIZE))  // фиксированный адрес: 4049

// ================= SHIFT SET =================
// (редактор времён расписания: вход кликом SELECT, перебор времён, правка)

#define SHIFT_SET_IDLE_MS         15000  // таймаут бездействия: выход в режим часов, мс
#define SHIFT_SET_DP_ENABLED_MASK 0x08   // DP 4-го разряда — «время включено»

// ================= WEATHER FORECAST =================
// (индексы изменения давления и Замбретти на дополнительном индикаторе)

#define WEATHER_FORECAST_SAMPLE_INTERVAL_MS 1800000UL  // интервал точек тренда: 30 минут
#define WEATHER_FORECAST_AVERAGE_COUNT      10         // измерений в скользящем среднем
#define WEATHER_FORECAST_HISTORY_COUNT      6          // точек для аппроксимации (окно 150 минут)
#define WEATHER_FORECAST_DELTA_LIMIT_PA     250        // порог значимого изменения за час, Па
#define WEATHER_FORECAST_LS_EDGE_WEIGHT     5          // коэффициент крайних пар для 6 точек
#define WEATHER_FORECAST_LS_INNER_WEIGHT    3          // коэффициент внутренних пар для 6 точек
#define WEATHER_FORECAST_LS_DENOMINATOR     35         // знаменатель наклона для 6 равноотстоящих точек
#define WEATHER_FORECAST_INTERVALS_PER_H    (3600000UL / WEATHER_FORECAST_SAMPLE_INTERVAL_MS)  // интервалов в часе
#define WEATHER_FORECAST_LS_DELTA_LIMIT                                         \
  (((1UL * WEATHER_FORECAST_DELTA_LIMIT_PA * WEATHER_FORECAST_LS_DENOMINATOR) + \
    (WEATHER_FORECAST_INTERVALS_PER_H - 1)) /                                   \
   WEATHER_FORECAST_INTERVALS_PER_H)     // порог в единицах взвешенного наклона
#define WEATHER_FORECAST_RAIN_SCALE 100  // предел шкалы прогноза −100..100
// приведение к уровню моря: P0 = P + P / DIVISOR, где DIVISOR = 8432 / ALTITUDE_M
// (при 25 м — 337); погрешность аппроксимации < 1 Па на диапазоне 970..1040 гПа
#define WEATHER_FORECAST_ALTITUDE_M        25UL  // высота над уровнем моря; уточнить для места установки
#define WEATHER_FORECAST_SEA_LEVEL_FACTOR  8432UL
#define WEATHER_FORECAST_SEA_LEVEL_DIVISOR (WEATHER_FORECAST_SEA_LEVEL_FACTOR / WEATHER_FORECAST_ALTITUDE_M)
#define WEATHER_FORECAST_ZAM_DEADBAND      30UL  // мёртвая зона тренда Замбретти, Па/час
#define WEATHER_FORECAST_ZAM_LS_DEADBAND                                      \
  (((1UL * WEATHER_FORECAST_ZAM_DEADBAND * WEATHER_FORECAST_LS_DENOMINATOR) + \
    (WEATHER_FORECAST_INTERVALS_PER_H - 1)) /                                 \
   WEATHER_FORECAST_INTERVALS_PER_H)  // порог в единицах взвешенного наклона
// буква Замбретти переводится в процент шкалы: (номер буквы − 1) * PERCENT_STEP
#define WEATHER_FORECAST_ZAM_SUMMER_START_MONTH 4    // начало летнего сезона
#define WEATHER_FORECAST_ZAM_SUMMER_END_MONTH   9    // конец летнего сезона
#define WEATHER_FORECAST_ZAM_INDEX_MAX          26   // максимальный индекс Замбретти
#define WEATHER_FORECAST_ZAM_PERCENT_MAX        100  // максимум шкалы прогноза, %
#define WEATHER_FORECAST_ZAM_PERCENT_STEP \
  (WEATHER_FORECAST_ZAM_PERCENT_MAX / (WEATHER_FORECAST_ZAM_INDEX_MAX - 1U))  // 100/25 = 4
