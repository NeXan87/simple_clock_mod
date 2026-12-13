#include "./seg_anim.h"

#include "config.h"  // DISPLAY_ANIM_MS, DISPLAY_ANIM_FRAME_MS

// бит7=DP, бит6=A, бит5=B, бит4=C, бит3=D, бит2=E, бит1=F, бит0=G
static constexpr uint8_t SEG_UPPER_HALF = 0x40 | 0x20 | 0x02 | 0x01;  // A,B,F,G — верх разряда
static constexpr uint8_t SEG_LOWER_HALF = 0x10 | 0x08 | 0x04 | 0x01;  // C,D,E,G — низ разряда
// Порядок «закрутки» — по кольцу от среднего сегмента: G, A, B, C, D, E, F
static constexpr uint8_t SEG_TWIST_ORDER[7] = {0x01, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02};
static_assert(sizeof(SEG_TWIST_ORDER) == 7, "SEG_TWIST_ORDER must cover all 7 segments");

// static-состояние движка: активная анимация и её буферы
static bool s_active = false;               // идёт ли анимация
static SegAnim s_kind = SegAnim::NONE;      // эффект активной анимации
static uint8_t s_digits[4] = {0, 0, 0, 0};  // индексы анимируемых разрядов группы
static uint8_t s_fromMasks[8] = {};         // маски «было»
static uint8_t s_toMasks[8] = {};           // маски «станет»
static bool s_toDots[8] = {};               // точки целевого кадра
static uint32_t s_startMs = 0;              // время старта анимации
static uint32_t s_lastFrameMs = 0;          // время последнего собранного кадра

// ИЛИ первых k сегментов порядка закрутки
static uint8_t twistPrefix(uint8_t k) {
  uint8_t mask = 0;
  for (uint8_t i = 0; i < 7 && i < k; i++) {
    mask |= SEG_TWIST_ORDER[i];
  }
  return mask;
}

// Кадр анимации одного разряда: маска «было» o → «станет» n, прогресс p (0..100)
static uint8_t blendMask(SegAnim kind, uint8_t o, uint8_t n, uint8_t p) {
  if (o == n) {
    return n;  // неизменные разряды не дёргаются — анимация только на изменённых
  }
  switch (kind) {
  case SegAnim::BLINK:
    // фазы по 25%: старое, новое, старое, новое — к концу остаёмся на новом
    return (((static_cast<uint16_t>(p) * 4U) / 100U) % 2U == 0U) ? o : n;
  case SegAnim::ROLL_UP:
    // старое уходит вверх (остаётся верхняя половина), новое входит снизу
    if (p < 33) {
      return static_cast<uint8_t>(o & SEG_UPPER_HALF);
    }
    if (p < 66) {
      return static_cast<uint8_t>(n & SEG_LOWER_HALF);
    }
    return n;
  case SegAnim::ROLL_DOWN:
    if (p < 33) {
      return static_cast<uint8_t>(o & SEG_LOWER_HALF);
    }
    if (p < 66) {
      return static_cast<uint8_t>(n & SEG_UPPER_HALF);
    }
    return n;
  case SegAnim::SLIDE_UP:
    // как прокрутка, но между старым и новым — окно-пауза из погашенных сегментов
    if (p < 33) {
      return static_cast<uint8_t>(o & SEG_UPPER_HALF);
    }
    if (p < 66) {
      return 0x00;
    }
    return n;
  case SegAnim::SLIDE_DOWN:
    if (p < 33) {
      return static_cast<uint8_t>(o & SEG_LOWER_HALF);
    }
    if (p < 66) {
      return 0x00;
    }
    return n;
  case SegAnim::TWIST_FILL: {
    // до 25% — старое, затем новое заполняется сегмент за сегментом по кольцу
    if (p < 25) {
      return o;
    }
    const uint8_t k = static_cast<uint8_t>((((static_cast<uint16_t>(p) - 25U) * 7U) + 74U) / 75U);
    return static_cast<uint8_t>(n & twistPrefix(k));
  }
  case SegAnim::TWIST_CLEAR: {
    // до 75% — старое гаснет по кольцу, затем появляется новое целиком
    if (p >= 75) {
      return n;
    }
    const uint8_t k = static_cast<uint8_t>(((static_cast<uint16_t>(p) * 7U) + 74U) / 75U);
    return static_cast<uint8_t>(o & static_cast<uint8_t>(~twistPrefix(k)));
  }
  case SegAnim::NONE:
    return n;
  }
  return n;
}

void segAnimInit() {
  s_active = false;
  s_kind = SegAnim::NONE;
  for (uint8_t& digit : s_digits) {
    digit = 0;
  }
  for (uint8_t d = 0; d < 8; d++) {
    s_fromMasks[d] = 0;
    s_toMasks[d] = 0;
    s_toDots[d] = false;
  }
  s_startMs = 0;
  s_lastFrameMs = 0;
}

bool segAnimActive() {
  return s_active;
}

bool segAnimStart(SegAnim kind, const uint8_t groupDigits[4], const uint8_t currentMasks[8],
                  const uint8_t targetMasks[8], const bool targetDots[8], uint32_t now) {
  bool anyChange = false;
  for (uint8_t i = 0; i < 4; i++) {
    if (currentMasks[groupDigits[i]] != targetMasks[groupDigits[i]]) {
      anyChange = true;
    }
  }
  if (!anyChange) {
    return false;  // маски группы не изменились (только точки) — анимировать нечего
  }
  s_active = true;
  s_kind = kind;
  s_startMs = now;
  s_lastFrameMs = 0;  // первый кадр — немедленно
  for (uint8_t i = 0; i < 4; i++) {
    s_digits[i] = groupDigits[i];
  }
  for (uint8_t d = 0; d < 8; d++) {
    s_fromMasks[d] = currentMasks[d];
    s_toMasks[d] = targetMasks[d];
    s_toDots[d] = targetDots[d];
  }
  return true;
}

bool segAnimRender(uint8_t masks[8], bool dots[8], uint32_t now) {
  if (!s_active) {
    return false;
  }
  const uint32_t elapsed = now - s_startMs;
  const bool finished = elapsed >= DISPLAY_ANIM_MS;
  if (!finished && (now - s_lastFrameMs < DISPLAY_ANIM_FRAME_MS)) {
    return false;  // до следующего кадра рано
  }
  s_lastFrameMs = now;
  // база кадра — целевой кадр; эффект накладывается только на группу
  for (uint8_t d = 0; d < 8; d++) {
    masks[d] = s_toMasks[d];
    dots[d] = s_toDots[d];
  }
  if (finished) {
    s_active = false;  // финальный кадр = целевой, анимация завершена
    return true;
  }
  const uint8_t p = static_cast<uint8_t>((elapsed * 100U) / DISPLAY_ANIM_MS);
  for (const uint8_t d : s_digits) {
    masks[d] = blendMask(s_kind, s_fromMasks[d], s_toMasks[d], p);
  }
  return true;
}
