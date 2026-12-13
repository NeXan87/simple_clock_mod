#pragma once

#include <stdint.h>

/// Идентификаторы кнопок проекта.
/// Порядок значений обязан совпадать с порядком объектов в массиве
/// buttons[] в buttons.cpp.
enum class ButtonId : uint8_t {
  UP,     ///< кнопка «вверх» (SW1, D2)
  DOWN,   ///< кнопка «вниз» (SW3, D4)
  SELECT  ///< кнопка «выбор» (SW2, D3)
};

/// Инициализация драйвера: установка таймаутов EncButton из config.h.
/// Пины и режим INPUT настраивает конструктор массива кнопок
/// (подтяжка внешняя, 10 кОм к 5 В). Вызывать ОДИН раз из setup().
void initButtons();

/// Опрос всех кнопок EncButton.
/// Вызывать из loop() каждый цикл, РОВНО один раз: события v3 держатся
/// до следующего tick(), повторный tick() за цикл их сбрасывает.
void updateButtons();

/// Возвращает true один раз на клик (нажал-отпустил).
/// @param id Идентификатор кнопки (ButtonId).
bool buttonClicked(ButtonId id);

/// Возвращает true один раз при удержании дольше BUTTONS_HOLD_MS.
/// @param id Идентификатор кнопки (ButtonId).
bool buttonHeld(ButtonId id);

/// Возвращает true на каждый шаг импульсного удержания
/// с периодом BUTTONS_STEP_MS.
/// @param id Идентификатор кнопки (ButtonId).
bool buttonStep(ButtonId id);

/// Возвращает true, пока кнопка нажата в данный момент.
/// @param id Идентификатор кнопки (ButtonId).
bool isButtonPressed(ButtonId id);

/// Возвращает true один раз в момент N-кратного клика: серия закрывается по
/// паузе BUTTONS_CLICK_MS после последнего отпускания. При clicks > 1
/// одиночный click() внутри серии не срабатывает; clicks = 1 — одиночный
/// клик с задержкой BUTTONS_CLICK_MS (отличается от двойного/тройного);
/// серия «клик(и) + удержание» событием не считается: hasClicks() EncButton
/// гасится флагом удержания.
/// @param id идентификатор кнопки
/// @param clicks количество кликов, от 1
bool buttonMultiClicked(ButtonId id, uint8_t clicks);
