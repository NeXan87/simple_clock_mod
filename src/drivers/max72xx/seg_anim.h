#pragma once

#include <stdint.h>

/// Эффект анимации перехода содержимого разрядов индикатора.
///
/// Семантика повторяет SegEffect из GyverSegment в адаптации под
/// 7-сегментные разряды (прокрутка — половинами разряда, не пикселями).
enum class SegAnim : uint8_t {
  NONE = 0,     ///< без анимации — кадр меняется мгновенно
  BLINK,        ///< попеременное мигание старого/нового содержимого
  ROLL_UP,      ///< прокрутка вверх: старое уходит вверх, новое входит снизу
  ROLL_DOWN,    ///< прокрутка вниз: старое уходит вниз, новое входит сверху
  TWIST_FILL,   ///< новое значение заполняет сегменты по кольцу
  TWIST_CLEAR,  ///< старое значение гаснет по кольцу, затем появляется новое
  SLIDE_UP,     ///< старое уходит вверх, окно-пауза, новое входит снизу
  SLIDE_DOWN    ///< старое уходит вниз, окно-пауза, новое входит сверху
};

/// Преобразует код эффекта из config.h в SegAnim. Значение вне диапазона
/// enum (опечатка в config.h) трактуется как NONE.
/// @param[in] raw Код эффекта из макроса DISPLAY_*_ANIM.
/// @return Эффект анимации.
constexpr SegAnim segAnimFromConfig(uint8_t raw) {
  return (raw <= static_cast<uint8_t>(SegAnim::SLIDE_DOWN)) ? static_cast<SegAnim>(raw) : SegAnim::NONE;
}

/// Сбрасывает состояние движка анимаций в исходное. Вызывается один раз
/// из initDisplay() драйвера max72xx.
void segAnimInit();

/// @return true — анимация активна и рендерит кадры.
bool segAnimActive();

/// Запускает анимацию перехода для группы из 4 разрядов. Переход строится
/// между двумя кадровыми буферами: «было» — currentMasks, «станет» —
/// targetMasks. Разряды с неизменной маской не анимируются. Запуск при уже
/// идущей анимации вызывающая сторона проверяет через segAnimActive().
/// @param[in] kind Эффект анимации.
/// @param[in] groupDigits Индексы 4 разрядов анимируемой группы (0..7).
/// @param[in] currentMasks Маски всех 8 разрядов, показанные сейчас.
/// @param[in] targetMasks Маски всех 8 разрядов целевого кадра.
/// @param[in] targetDots Точки целевого кадра, 8 значений.
/// @param[in] now Текущее время millis().
/// @return true — анимация запущена; false — нечего анимировать (маски
///         группы совпадают, менялись только точки).
bool segAnimStart(SegAnim kind, const uint8_t groupDigits[4], const uint8_t currentMasks[8],
                  const uint8_t targetMasks[8], const bool targetDots[8], uint32_t now);

/// Собирает очередной кадр активной анимации. Вызов гейтится темпом кадров
/// DISPLAY_ANIM_FRAME_MS; по истечении DISPLAY_ANIM_MS выдаёт финальный
/// (целевой) кадр и гасит анимацию.
/// @param[out] masks Маски всех 8 разрядов кадра анимации.
/// @param[out] dots Точки всех 8 разрядов кадра анимации.
/// @param[in] now Текущее время millis().
/// @return true — кадр готов и его нужно записать в чип; false — рано,
///         до следующего кадра делать нечего.
bool segAnimRender(uint8_t masks[8], bool dots[8], uint32_t now);
