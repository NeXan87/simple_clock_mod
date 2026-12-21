#pragma once

#include <Arduino.h>

#include "config.h"

/// Инициализация отладочного вывода: Serial.begin(DEBUG_BAUD_RATE).
/// Вызывать ОДИН раз из setup() в main.cpp. При DEBUG_MODE = 0 не делает
/// ничего.
void initDebug();

#if DEBUG_MODE

/// Вывод в Serial с переносом строки. Работает и со строками, и с числами.
#define debugPrintln(...) Serial.println(__VA_ARGS__)

/// Вывод в Serial без переноса строки.
#define debugPrint(...) Serial.print(__VA_ARGS__)

/// Вывод строкового литерала из флеш-памяти без переноса строки
/// (экономит RAM на AVR).
#define debugPrintF(str) Serial.print(F(str))

/// Вывод строкового литерала из флеш-памяти (экономит RAM на AVR).
#define debugPrintlnF(str) Serial.println(F(str))

#else

/// Заглушки: при DEBUG_MODE = 0 вызовы разворачиваются в пустоту.
#define debugPrint(...)    ((void)0)
#define debugPrintln(...)  ((void)0)
#define debugPrintF(str)   ((void)0)
#define debugPrintlnF(str) ((void)0)

#endif
