#pragma once

#include <stdint.h>

/// Что сейчас показывается на дополнительных индикаторах 8888.
enum class SecondaryId : uint8_t {
  TEMP,      ///< температура, значение в десятых долях (23.5 → 235)
  HUMID,     ///< влажность, значение в десятых долях (45.2 → 452)
  PRESSURE,  ///< давление, целое 0..9999 (единицы — забота датчика),
  YEAR,      ///< год из RTC, всегда 4 цифры
  PARAM,     ///< произвольный параметр режима параметрирования, -999..9999
  DATE,      ///< дата дд.мм; value = день*100 + месяц (5 декабря → 512)
  TEXT,      ///< текст-метка из 4 символов шрифта (displaySetSecondaryText())
  COUNT      ///< служебное: число значений (не передавать в API!)
};

/// Какие разряды ЧЧ:ММ мигают в режиме настройки времени.
enum class DisplayBlink : uint8_t {
  NONE,     ///< ничего не мигает
  HOURS,    ///< мигают только разряды часов
  MINUTES,  ///< мигают только разряды минут
  ALL       ///< мигают все четыре разряда ЧЧ:ММ
};

/// Инициализация драйвера: SPI, конфигурация чипа, включение теста
/// индикаторов на DISPLAY_TEST_MS (завершается сам, без delay()).
/// Вызывать ОДИН раз из setup() в main.cpp, после initDs3231().
void initDisplay();

/// Движок табло: тест индикаторов, фейд яркости, мигание, ротация доп.
/// показаний, отрисовка времени из RTC. Вызывать из loop() каждый цикл.
/// Не блокирует выполнение.
void updateDisplay();

/// Устанавливает или снимает флаг ошибки для вторичного значения.
/// При установленном флаге соответствующие разряды показывают "Er"
/// вместо значения (приоритетнее прочерков и данных).
/// @param id Идентификатор вторичного значения.
/// @param on true — включить индикацию ошибки, false — вернуть обычный показ.
void displaySetSecondaryError(SecondaryId id, bool on);

/// Положить значение для доп. индикаторов.
/// @param id Что это за значение.
/// @param value Для TEMP/HUMID — в десятых долях (23.5 → 235);
///              для DATE — день*100 + месяц (5 декабря → 512);
///              для PRESSURE, YEAR, PARAM — целое.
void displaySetSecondary(SecondaryId id, int16_t value);

/// Задать, что показывать на 8888: TEMP/HUMID/PRESSURE включают ротацию этих
/// трёх по кругу, YEAR/PARAM показываются фиксированно, TEXT — текст,
/// заданный displaySetSecondaryText().
/// @param id Идентификатор показания.
void displaySetSecondaryActive(SecondaryId id);

/// Показать на 8888 произвольный текст из четырёх символов шрифта (цифры,
/// буквы, '-', ' ') — например, метку активного режима настройки. Показ
/// фиксированный, до следующего displaySetSecondaryActive().
/// @param symbols Четыре символа; неизвестный символ отображается пробелом.
void displaySetSecondaryText(const char symbols[4]);

/// Показать/скрыть блок 8888 целиком.
/// @param on true — дополнительные индикаторы светятся.
void displaySetSecondaryEnabled(bool on);

/// Перекрыть разряды ЧЧ:ММ четырьмя символами шрифта (цифры, буквы, '-', ' ')
/// — для режима параметрирования.
/// @param symbols Четыре символа; неизвестный символ отображается пробелом.
void displaySetPrimaryOverride(const char symbols[4]);

/// Вернуть показ времени из RTC на главных разрядах.
void displayClearPrimaryOverride();

/// Задать мигание настраиваемых разрядов ЧЧ:ММ. Действует и при override.
/// @param mode Режим мигания.
void displaySetBlink(DisplayBlink mode);

/// Управление десятичными точками (DP) главных разрядов при override.
/// Бит 0 — DP 1-го разряда, бит 1 — DP 2-го (точка после ДД), бит 2 — DP 3-го,
/// бит 3 — DP 4-го. Действует, пока активен override; снимается вместе с ним.
/// @param mask Битовая маска DP по разрядам.
void displaySetPrimaryDp(uint8_t mask);

/// Управляет индикатором будильника: DP на разряде M2 (4-й главный разряд).
/// Горит в режиме отображения времени и в режимах с override (ИЛИ с маской
/// displaySetPrimaryDp). @param on true — точка горит
void displaySetAlarmIndicator(bool on);

/// Включить/выключить ночную яркость с плавным переходом DISPLAY_FADE_MS.
/// Вызывается модулем автояркости.
/// @param on true — ночная яркость Pr12 (displaySetNightBright).
void displaySetNightDim(bool on);

/// Задаёт эффект анимации смены минуты на главных разрядах ЧЧ:ММ (Pr02).
/// Действует с последующих запусков; идущая анимация не прерывается.
/// @param code Код эффекта SegAnim (0..7, см. seg_anim.h); вне диапазона — NONE.
void displaySetPrimaryAnim(uint8_t code);

/// Задаёт эффект анимации ротации доп. показаний 8888 (Pr03). Действует с
/// последующих запусков; идущая анимация не прерывается.
/// @param code Код эффекта SegAnim (0..7, см. seg_anim.h); вне диапазона — NONE.
void displaySetSecondaryAnim(uint8_t code);

/// Задаёт дневную яркость табло (Pr11, шкала чипа 1..15). Значение ниже
/// текущей ночной яркости (Pr12) подтягивается к ней: день не бывает темнее
/// ночи. Дефолт — DISPLAY_BRIGHT_DAY из config.h, применяет settingsApplyAll().
/// Идущий фейд не прерывается — меняется только целевая яркость.
/// @param level Яркость 1..15.
void displaySetDayBright(uint8_t level);

/// Задаёт ночную яркость табло (Pr12, шкала чипа 1..15). Если значение выше
/// текущей дневной яркости (Pr11) — дневная подтягивается к нему. Дефолт —
/// DISPLAY_BRIGHT_NIGHT из config.h, применяет settingsApplyAll().
/// @param level Яркость 1..15.
void displaySetNightBright(uint8_t level);

/// Задаёт период ротации TEMP→HUMID→PRESSURE (Pr13). Дефолт —
/// DISPLAY_ROTATE_MS из config.h, применяет settingsApplyAll(); идущая
/// ротация не прерывается — новый период действует со следующей смены кадра.
/// @param seconds Период в секундах (1..99); 0 сводится к 1.
void displaySetRotatePeriod(uint8_t seconds);

/// Возвращает применённую яркость 0..15 — для отладки.
uint8_t displayGetBrightness();

/// Возвращает, что сейчас показывается на 8888 — для отладки.
SecondaryId displayGetSecondaryActive();
