#pragma once

#include <stdint.h>

/// Инициализация модуля: чтение слотов из EEPROM поверх дефолтов из config.h.
/// Вызывать ОДИН раз из setup() в main.cpp ПОСЛЕ initAt24().
void initSettings();

/// Возвращает true, если EEPROM доступна и настройки инициализированы.
bool settingsIsReady();

/// Возвращает true, если параметр определён в таблице дескрипторов.
/// Номера соответствуют табло: Pr00..Pr99.
/// @param param номер параметра (0..SETTINGS_PARAMS_TOTAL-1)
bool settingsIsDefined(uint8_t param);

/// Возвращает true, если у параметра есть сохранённое значение (не дефолт).
/// @param param номер параметра
bool settingsIsStored(uint8_t param);

/// Возвращает актуальное значение параметра (сохранённое или дефолт).
/// Для неопределённого параметра возвращает 0.
/// @param param номер параметра
uint16_t settingsGetValue(uint8_t param);

/// Записывает значение в ОЗУ с ограничением по диапазону (без записи в EEPROM).
/// @param param номер параметра
/// @param value новое значение
void settingsSetValue(uint8_t param, uint16_t value);

/// Сохраняет текущее значение параметра в EEPROM (~15 мс, блокирующе).
/// @param param номер параметра
/// Возвращает true при успешной записи.
bool settingsSaveParam(uint8_t param);

/// Сбрасывает сохранённые параметры PrNN к дефолтам: ОЗУ и EEPROM (~15 мс на
/// параметр; Pr00 пропускается — его значение не хранится). Вызывается
/// заводским сбросом Pr00. Потребителей значений после сброса обновить
/// settingsApplyAll().
/// @return true, если все записи в EEPROM прошли
bool settingsResetDefaults();

/// Записывает допустимый диапазон параметра.
/// @param param номер параметра
/// @param minV минимальное значение
/// @param maxV максимальное значение
void settingsGetRange(uint8_t param, uint16_t& minV, uint16_t& maxV);

/// Возвращает шаг правки значения кнопками UP/DOWN в редакторе параметров
/// (1 — пошагово; 5 — калибровка датчика света Pr04–Pr07).
/// @param param номер параметра
uint16_t settingsGetStep(uint8_t param);

/// Возвращает true, если значение параметра — время суток (рендер ЧЧ:ММ).
/// @param param номер параметра
bool settingsIsTime(uint8_t param);

/// Применяет текущие ОЗУ-значения параметров к их потребителям (динамик:
/// Pr01, анимации табло: Pr02/Pr03, калибровка датчика света: Pr04–Pr07).
/// Вызывать из setup() ПОСЛЕ initSettings()
/// и ДО initBuzzer() (приветствие не прозвучит при выключенном звуке) и после
/// подтверждения значения в редакторе параметров.
void settingsApplyAll();
