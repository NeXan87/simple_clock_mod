#include "./max72xx.h"
#include "./seg_anim.h"

#include <Arduino.h>
#include <SPI.h>
#include <shMAX72xxMini.h>

#include "config.h"

#include "drivers/ds3231/ds3231.h"

// Маппинг разрядов обязан покрывать все 8 физических без повторов
static_assert(((1U << DISPLAY_DIGIT_H1) | (1U << DISPLAY_DIGIT_H2) | (1U << DISPLAY_DIGIT_M1) |
               (1U << DISPLAY_DIGIT_M2) | (1U << DISPLAY_DIGIT_S1) | (1U << DISPLAY_DIGIT_S2) |
               (1U << DISPLAY_DIGIT_S3) | (1U << DISPLAY_DIGIT_S4)) == 0xFF,
              "DISPLAY_DIGIT_* mapping must cover 0..7 without duplicates");

// ---------- тонкая обёртка над shMAX72xxMini ----------
// Если в вашей версии библиотеки имена методов отличаются — править только
// этот блок, остальной код к библиотеке не привязан.
static shMAX72xx7Segment<DISPLAY_LOAD_PIN, 1, 8> disp;

static void halSend(uint8_t reg, uint8_t val) {
  SPI.beginTransaction(SPISettings(DISPLAY_SPI_HZ, MSBFIRST, SPI_MODE0));
  digitalWrite(DISPLAY_LOAD_PIN, LOW);
  SPI.transfer(reg);
  SPI.transfer(val);
  digitalWrite(DISPLAY_LOAD_PIN, HIGH);
  SPI.endTransaction();
}

static void halSetDigit(uint8_t physDigit, uint8_t mask, bool dot) {
  // точка — старший бит маски сегментов; если у библиотеки есть отдельный
  // showDot(), можно перейти на него, инвариант тот же
  disp.setChar(physDigit, mask | (dot ? 0x80 : 0x00));
}

static void halFlush() {
  disp.update();
}

// ---------- регистры MAX7219/7221 (протокол одинаков) ----------
static constexpr uint8_t REG_DECODE_MODE = 0x09;
static constexpr uint8_t REG_INTENSITY = 0x0A;
static constexpr uint8_t REG_SCAN_LIMIT = 0x0B;
static constexpr uint8_t REG_SHUTDOWN = 0x0C;
static constexpr uint8_t REG_DISPLAY_TEST = 0x0F;

// ---------- шрифт (маски сегментов в порядке битов MAX7219: бит6=A ... бит0=G,
// бит7=DP; цифры обязаны идти первыми — на это завязан digitGlyph()) ----------
struct Glyph {
  char ch;
  uint8_t mask;
};
static constexpr Glyph FONT[] = {
    {'0', 0x7E}, {'1', 0x30}, {'2', 0x6D}, {'3', 0x79}, {'4', 0x33}, {'5', 0x5B}, {'6', 0x5F}, {'7', 0x70},
    {'8', 0x7F}, {'9', 0x7B}, {'A', 0x77}, {'B', 0x1F}, {'C', 0x4E}, {'D', 0x3F}, {'E', 0x4F}, {'F', 0x47},
    {'G', 0x5E}, {'H', 0x37}, {'h', 0x17}, {'I', 0x30}, {'J', 0x3C}, {'L', 0x0E}, {'M', 0x76}, {'N', 0x15},
    {'O', 0x3F}, {'P', 0x67}, {'S', 0x5B}, {'T', 0x0F}, {'U', 0x3E}, {'Y', 0x3B}, {'-', 0x01}, {' ', 0x00},
    {'r', 0x05}, {'d', 0x3D}, {'t', 0x0F}, {'u', 0x1C}, {'n', 0x15}};
// M — «П» (настоящей M на 7 сегментах нет); d, t, u, n — строчные формы

static uint8_t glyphForChar(char ch) {
  for (const Glyph& g : FONT) {
    if (g.ch == ch) {
      return g.mask;
    }
  }
  return 0x00;  // неизвестный символ — гасим разряд
}

static uint8_t digitGlyph(uint8_t d) {
  return FONT[d].mask;  // цифры 0..9 — первые элементы таблицы
}

// спецсимволы — в аппаратном порядке битов MAX7219 (бит7=DP, бит6=A ... бит0=G)
static constexpr uint8_t GLYPH_DEG = 0x63;        // A,B,F,G — градусовое кольцо
static constexpr uint8_t GLYPH_PERCENT_1 = 0x63;  // A,B,F,G
static constexpr uint8_t GLYPH_PERCENT_2 = 0x1D;  // G,C,D,E — нижнее кольцо

// ---------- состояние ----------
static bool s_testActive = false;
static uint32_t s_testStartMs = 0;

static bool s_secEnabled = true;
static constexpr uint8_t SEC_ID_COUNT = (uint8_t)SecondaryId::COUNT;
static bool s_secValid[SEC_ID_COUNT] = {};
static bool s_secError[SEC_ID_COUNT] = {};
static int16_t s_secValue[SEC_ID_COUNT] = {};
static SecondaryId s_secActive = SecondaryId::TEMP;
static uint8_t s_secTextMasks[4] = {0, 0, 0, 0};  // глифы SecondaryId::TEXT
static bool s_secRotate = true;
static uint8_t s_rotateIdx = 0;  // 0=TEMP, 1=HUMID, 2=PRESSURE
static constexpr SecondaryId ROTATE_ORDER[3] = {SecondaryId::TEMP, SecondaryId::HUMID, SecondaryId::PRESSURE};
static uint8_t s_primaryDpMask = 0;  // DP главных разрядов при override
static bool s_primaryOverride = false;
static uint8_t s_overrideMasks[4] = {0, 0, 0, 0};
static bool s_alarmIndicator = false;  // DP разряда M2 — индикатор будильника

static DisplayBlink s_blink = DisplayBlink::NONE;
static bool s_blinkOn = true;
static uint32_t s_lastBlinkMs = 0;

static bool s_nightDim = false;
static uint8_t s_curBright = DISPLAY_BRIGHT_DAY;

static uint32_t s_lastUpdateMs = 0;
static uint32_t s_lastRotateMs = 0;
static uint32_t s_lastFadeMs = 0;

// ---------- анимации перехода: движок в seg_anim.cpp, здесь — триггеры ----------
// Группы разрядов: «primary» — часы/минуты, «secondary» — вторичные показания.
// Индексы берутся из config.h, поэтому таблицы живут здесь, а не в seg_anim.
static constexpr uint8_t PRIM_DIGITS[4] = {DISPLAY_DIGIT_H1, DISPLAY_DIGIT_H2, DISPLAY_DIGIT_M1, DISPLAY_DIGIT_M2};
static constexpr uint8_t SEC_DIGITS[4] = {DISPLAY_DIGIT_S1, DISPLAY_DIGIT_S2, DISPLAY_DIGIT_S3, DISPLAY_DIGIT_S4};

static SegAnim s_primAnim = segAnimFromConfig(DISPLAY_PRIMARY_ANIM);
static SegAnim s_secAnim = segAnimFromConfig(DISPLAY_SECONDARY_ANIM);
static uint8_t s_lastWritten[8] = {0, 0, 0, 0, 0, 0, 0, 0};  // последний записанный кадр
static uint16_t s_lastTimeKey = 0xFFFF;                      // минута суток 0..1439; 0xFFFF = ещё не считали
static SecondaryId s_lastSecShown = SecondaryId::COUNT;      // COUNT = ещё не показывали

// ---------- рендер ----------
static void setDashes(uint8_t masks[4]) {
  for (uint8_t i = 0; i < 4; i++) {
    masks[i] = glyphForChar('-');
  }
}

// Число в n разрядов с гашением ведущих нулей и знаком перед старшей цифрой.
// Возвращает false, если число со знаком не влезает в n разрядов.
static bool numToN(uint8_t* out, uint8_t n, int32_t value) {
  if (n == 0) {
    return true;
  }
  bool neg = (value < 0);
  // модуль считаем беззнаково: -(INT32_MIN) переполнил бы int32
  uint32_t uv = neg ? (uint32_t)(-(value + 1)) + 1U : (uint32_t)value;

  // определяем число значащих цифр и вес старшей из них
  uint32_t p10 = 1;
  uint8_t digits = 1;
  while (digits < n && uv >= p10 * 10) {
    p10 *= 10;
    digits++;
  }
  if (uv >= p10 * 10) {
    return false;  // не влезает в n разрядов
  }
  if (neg && digits == n) {
    return false;  // некуда ставить знак
  }

  // раскладываем разряды: p10 уже стоит на весе старшей значащей цифры,
  // всё левее — ведущие позиции, гасим их
  uint8_t first = (uint8_t)(n - digits);
  for (uint8_t i = 0; i < n; i++) {
    if (i < first) {
      out[i] = 0x00;  // ведущий разряд погашен
    } else {
      // приведение к uint8_t — строго ПОСЛЕ % 10:
      // иначе байт переполняется и последняя цифра искажается
      out[i] = digitGlyph((uint8_t)((uv / p10) % 10));
      p10 /= 10;
    }
  }
  if (neg) {
    // знак — в разряд перед старшей значащей цифрой (guaranteed: first >= 1)
    out[first - 1] = glyphForChar('-');
  }
  return true;
}

// Температура/влажность: 2 разряда значения + флаг точки на первом.
static bool twoDigitValue(SecondaryId id, uint8_t out[2], bool& dot) {
  int16_t v = s_secValue[(uint8_t)id];
  // При равных DISPLAY_TEMP_DECIMALS и DISPLAY_HUMID_DECIMALS (обе 0) ветки
  // совпадают после подстановки макросов config.h — это не клон кода.
  // NOLINTNEXTLINE(bugprone-branch-clone)
  uint8_t decimals = (id == SecondaryId::TEMP) ? DISPLAY_TEMP_DECIMALS : DISPLAY_HUMID_DECIMALS;
  if (id == SecondaryId::HUMID && v < 0) {
    return false;  // влажность отрицательной не бывает
  }
  if (decimals >= 1) {
    // формат X.Y: целая часть — одна цифра (|value| <= 99 десятых),
    // знак не отображается (нет третьего разряда под него)
    if (v < 0 || v > 99) {
      return false;
    }
    out[0] = digitGlyph((uint8_t)(v / 10));
    out[1] = digitGlyph((uint8_t)(v % 10));
    dot = true;
    return true;
  }
  int16_t whole = v / 10;
  if (whole < -9 || whole > 99) {
    return false;
  }
  if (whole < 0) {
    out[0] = glyphForChar('-');
    out[1] = digitGlyph((uint8_t)(-whole));
  } else {
    out[0] = (whole >= 10) ? digitGlyph((uint8_t)(whole / 10)) : 0x00;
    out[1] = digitGlyph((uint8_t)(whole % 10));
  }
  dot = false;
  return true;
}

static void renderPrimary(uint8_t masks[8], bool dots[8], bool blinkOn) {
  uint8_t m[4];
  if (s_primaryOverride) {
    for (uint8_t i = 0; i < 4; i++) {
      m[i] = s_overrideMasks[i];
    }
  } else if (isDs3231Ok()) {
    uint8_t h = ds3231GetHour();
    uint8_t mi = ds3231GetMinute();
    m[0] = digitGlyph(h / 10);
    m[1] = digitGlyph(h % 10);
    m[2] = digitGlyph(mi / 10);
    m[3] = digitGlyph(mi % 10);
  } else {
    setDashes(m);  // RTC недоступен — «--:--»
  }
  if (!blinkOn) {
    switch (s_blink) {
    case DisplayBlink::HOURS:
      m[0] = 0x00;
      m[1] = 0x00;
      break;
    case DisplayBlink::MINUTES:
      m[2] = 0x00;
      m[3] = 0x00;
      break;
    case DisplayBlink::ALL:
      m[0] = m[1] = m[2] = m[3] = 0x00;
      break;
    case DisplayBlink::NONE:
      break;
    }
  }
  masks[DISPLAY_DIGIT_H1] = m[0];
  masks[DISPLAY_DIGIT_H2] = m[1];
  masks[DISPLAY_DIGIT_M1] = m[2];
  masks[DISPLAY_DIGIT_M2] = m[3];
  // DP главных разрядов: без override — всегда погашены, кроме индикатора
  // будильника на M2 (штатные средние точки, двоеточие, живут в драйвере
  // second_dots на своём пине); при override — по маске из
  // displaySetPrimaryDp() (например, точка после ДД); индикатор будильника
  // ИЛИ-ится с маской и горит в любом режиме
  dots[DISPLAY_DIGIT_H1] = s_primaryOverride && ((s_primaryDpMask & 0x01) != 0);
  dots[DISPLAY_DIGIT_H2] = s_primaryOverride && ((s_primaryDpMask & 0x02) != 0);
  dots[DISPLAY_DIGIT_M1] = s_primaryOverride && ((s_primaryDpMask & 0x04) != 0);
  dots[DISPLAY_DIGIT_M2] = (s_primaryOverride && ((s_primaryDpMask & 0x08) != 0)) || s_alarmIndicator;
}

static void renderSecondary(uint8_t masks[8], bool dots[8]) {
  uint8_t m[4];
  bool dot = false;
  if (!s_secEnabled) {
    masks[DISPLAY_DIGIT_S1] = 0x00;
    masks[DISPLAY_DIGIT_S2] = 0x00;
    masks[DISPLAY_DIGIT_S3] = 0x00;
    masks[DISPLAY_DIGIT_S4] = 0x00;
    return;
  }
  SecondaryId shown = s_secRotate ? ROTATE_ORDER[s_rotateIdx] : s_secActive;
  switch (shown) {
  case SecondaryId::TEMP: {
    if (s_secError[(uint8_t)SecondaryId::TEMP]) {
      masks[DISPLAY_DIGIT_S1] = glyphForChar('E');
      masks[DISPLAY_DIGIT_S2] = glyphForChar('r');
      masks[DISPLAY_DIGIT_S3] = GLYPH_DEG;
      masks[DISPLAY_DIGIT_S4] = glyphForChar('C');
      dots[DISPLAY_DIGIT_S1] = false;
    } else {
      bool ok = s_secValid[(uint8_t)SecondaryId::TEMP] && twoDigitValue(SecondaryId::TEMP, m, dot);
      if (ok) {
        masks[DISPLAY_DIGIT_S1] = m[0];
        masks[DISPLAY_DIGIT_S2] = m[1];
        masks[DISPLAY_DIGIT_S3] = GLYPH_DEG;
        masks[DISPLAY_DIGIT_S4] = glyphForChar('C');
        dots[DISPLAY_DIGIT_S1] = dot;
      } else {
        setDashes(m);
        masks[DISPLAY_DIGIT_S1] = m[0];
        masks[DISPLAY_DIGIT_S2] = m[1];
        masks[DISPLAY_DIGIT_S3] = m[2];
        masks[DISPLAY_DIGIT_S4] = m[3];
      }
    }
    break;
  }
  case SecondaryId::HUMID: {
    if (s_secError[(uint8_t)SecondaryId::HUMID]) {
      masks[DISPLAY_DIGIT_S1] = glyphForChar('E');
      masks[DISPLAY_DIGIT_S2] = glyphForChar('r');
      masks[DISPLAY_DIGIT_S3] = GLYPH_PERCENT_1;
      masks[DISPLAY_DIGIT_S4] = GLYPH_PERCENT_2;
      dots[DISPLAY_DIGIT_S1] = false;
    } else {
      bool ok = s_secValid[(uint8_t)SecondaryId::HUMID] && twoDigitValue(SecondaryId::HUMID, m, dot);
      if (ok) {
        masks[DISPLAY_DIGIT_S1] = m[0];
        masks[DISPLAY_DIGIT_S2] = m[1];
        masks[DISPLAY_DIGIT_S3] = GLYPH_PERCENT_1;
        masks[DISPLAY_DIGIT_S4] = GLYPH_PERCENT_2;
        dots[DISPLAY_DIGIT_S1] = dot;
      } else {
        setDashes(m);
        masks[DISPLAY_DIGIT_S1] = m[0];
        masks[DISPLAY_DIGIT_S2] = m[1];
        masks[DISPLAY_DIGIT_S3] = m[2];
        masks[DISPLAY_DIGIT_S4] = m[3];
      }
    }
    break;
  }
  case SecondaryId::PRESSURE: {
    if (s_secError[(uint8_t)SecondaryId::PRESSURE]) {
      masks[DISPLAY_DIGIT_S1] = glyphForChar('E');
      masks[DISPLAY_DIGIT_S2] = glyphForChar('r');
      masks[DISPLAY_DIGIT_S3] = 0x00;
      masks[DISPLAY_DIGIT_S4] = glyphForChar('P');
      dots[DISPLAY_DIGIT_S1] = false;
    } else {
      bool ok = s_secValid[(uint8_t)SecondaryId::PRESSURE] && numToN(m, 3, s_secValue[(uint8_t)SecondaryId::PRESSURE]);
      if (ok) {
        masks[DISPLAY_DIGIT_S1] = m[0];
        masks[DISPLAY_DIGIT_S2] = m[1];
        masks[DISPLAY_DIGIT_S3] = m[2];
        masks[DISPLAY_DIGIT_S4] = glyphForChar('P');
        dots[DISPLAY_DIGIT_S1] = false;
      } else {
        setDashes(m);
        masks[DISPLAY_DIGIT_S1] = m[0];
        masks[DISPLAY_DIGIT_S2] = m[1];
        masks[DISPLAY_DIGIT_S3] = m[2];
        masks[DISPLAY_DIGIT_S4] = m[3];
      }
    }
    break;
  }
  case SecondaryId::DATE: {
    if (!isDs3231Ok()) {
      setDashes(m);
    } else {
      uint8_t day = ds3231GetDay();
      uint8_t mon = ds3231GetMonth();
      if (day < 1 || day > 31 || mon < 1 || mon > 12) {
        setDashes(m);
      } else {
        m[0] = digitGlyph(day / 10);  // ведущий ноль для даты — норма
        m[1] = digitGlyph(day % 10);
        m[2] = digitGlyph(mon / 10);
        m[3] = digitGlyph(mon % 10);
      }
    }
    for (uint8_t i = 0; i < 4; i++) {
      masks[DISPLAY_DIGIT_S1 + i] = m[i];
    }
    dots[DISPLAY_DIGIT_S2] = (m[0] != glyphForChar('-'));  // точка на валидной дате
    break;
  }

  case SecondaryId::YEAR: {
    if (!isDs3231Ok()) {
      setDashes(m);
    } else {
      numToN(m, 4, (int32_t)ds3231GetYear());
    }
    for (uint8_t i = 0; i < 4; i++) {
      masks[DISPLAY_DIGIT_S1 + i] = m[i];
    }
    break;
  }
  case SecondaryId::PARAM: {
    bool ok = s_secValid[(uint8_t)SecondaryId::PARAM] && numToN(m, 4, s_secValue[(uint8_t)SecondaryId::PARAM]);
    if (ok) {
      for (uint8_t i = 0; i < 4; i++) {
        masks[DISPLAY_DIGIT_S1 + i] = m[i];
      }
    } else {
      setDashes(m);
      for (uint8_t i = 0; i < 4; i++) {
        masks[DISPLAY_DIGIT_S1 + i] = m[i];
      }
    }
    break;
  }
  case SecondaryId::TEXT: {
    for (uint8_t i = 0; i < 4; i++) {
      masks[DISPLAY_DIGIT_S1 + i] = s_secTextMasks[i];
    }
    break;
  }
  case SecondaryId::COUNT:  // служебное значение — не показывается
    setDashes(m);
    for (uint8_t i = 0; i < 4; i++) {
      masks[DISPLAY_DIGIT_S1 + i] = m[i];
    }
    break;
  }
  dots[DISPLAY_DIGIT_S3] = false;
  dots[DISPLAY_DIGIT_S4] = false;
}

// Запись кадра в чип и запоминание его как «последнего показанного»
static void writeFrame(const uint8_t masks[8], const bool dots[8]) {
  for (uint8_t d = 0; d < 8; d++) {
    halSetDigit(d, masks[d], dots[d]);
    s_lastWritten[d] = masks[d];
  }
  halFlush();
}

// Триггер главных разрядов: смена минуты. При активном мигании (DisplayBlink)
// и override маски меняются каждый такт — там анимацию не запускаем, иначе
// она перезапускалась бы сама с собой.
static void maybeStartPrimaryAnim(const uint8_t masks[8], const bool dots[8], uint32_t now) {
  if (s_primAnim == SegAnim::NONE || segAnimActive() || s_primaryOverride || s_blink != DisplayBlink::NONE ||
      !isDs3231Ok()) {
    return;
  }
  const uint16_t key = (static_cast<uint16_t>(ds3231GetHour()) * 60U) + ds3231GetMinute();
  if (key == s_lastTimeKey) {
    return;
  }
  const bool firstFrame = (s_lastTimeKey == 0xFFFF);  // после старта/теста — без анимации
  s_lastTimeKey = key;
  if (!firstFrame) {
    segAnimStart(s_primAnim, PRIM_DIGITS, s_lastWritten, masks, dots, now);
  }
}

// Триггер вторичных разрядов: смена показываемого SecondaryId (ротация
// TEMP → HUMID → PRESSURE, перевод в DATE/YEAR/PARAM/TEXT)
static void maybeStartSecondaryAnim(const uint8_t masks[8], const bool dots[8], uint32_t now) {
  if (s_secAnim == SegAnim::NONE || segAnimActive()) {
    return;
  }
  const SecondaryId shown = s_secRotate ? ROTATE_ORDER[s_rotateIdx] : s_secActive;
  if (shown == s_lastSecShown) {
    return;
  }
  const bool firstFrame = (s_lastSecShown == SecondaryId::COUNT);
  s_lastSecShown = shown;
  if (!firstFrame) {
    segAnimStart(s_secAnim, SEC_DIGITS, s_lastWritten, masks, dots, now);
  }
}

// ---------- API ----------
void initDisplay() {
  SPI.begin();
  pinMode(DISPLAY_LOAD_PIN, OUTPUT);
  digitalWrite(DISPLAY_LOAD_PIN, HIGH);

  halSend(REG_DISPLAY_TEST, 0x00);
  halSend(REG_DECODE_MODE, 0x00);  // no-decode — маски сегментов
  halSend(REG_SCAN_LIMIT, 0x07);   // все 8 разрядов
  halSend(REG_SHUTDOWN,
          0x01);  // нормальная работа (после подачи питания чип в shutdown)
  halSend(REG_INTENSITY, DISPLAY_BRIGHT_DAY);

  for (uint8_t d = 0; d < 8; d++) {
    halSetDigit(d, 0x00, false);
  }
  halFlush();

  // тест индикаторов: все сегменты и точки, максимум яркости;
  // выключение — в updateDisplay() по истечении DISPLAY_TEST_MS
  halSend(REG_DISPLAY_TEST, 0x01);
  s_testActive = true;
  s_testStartMs = millis();
  segAnimInit();
  s_lastTimeKey = 0xFFFF;
  s_lastSecShown = SecondaryId::COUNT;
}

void updateDisplay() {
  uint32_t now = millis();

  // пока идёт тест — ничего другого не рисуем
  if (s_testActive) {
    if (now - s_testStartMs < DISPLAY_TEST_MS) {
      return;
    }
    halSend(REG_DISPLAY_TEST, 0x00);
    s_testActive = false;
    // ступенчатый переход тест → дневная яркость считается нормой
    s_curBright = DISPLAY_BRIGHT_DAY;
    halSend(REG_INTENSITY, s_curBright);
    s_lastUpdateMs = 0;  // перерисоваться немедленно
    s_lastRotateMs = now;
    s_lastBlinkMs = now;
    s_lastFadeMs = now;
  }

  // плавный фейд яркости день ↔ ночь (16 ступеней чипа)
  uint8_t target = s_nightDim ? DISPLAY_BRIGHT_NIGHT : DISPLAY_BRIGHT_DAY;
  if (s_curBright != target) {
    int8_t diff = (int8_t)((int8_t)target - (int8_t)s_curBright);
    uint8_t absDiff = (diff < 0) ? (uint8_t)(-diff) : (uint8_t)diff;
    uint32_t interval = (DISPLAY_FADE_MS / absDiff) > 0 ? (DISPLAY_FADE_MS / absDiff) : 1;
    if (now - s_lastFadeMs >= interval) {
      s_lastFadeMs = now;
      s_curBright += (target > s_curBright) ? 1 : (uint8_t)-1;
      halSend(REG_INTENSITY, s_curBright);
    }
  }

  // ---- активная анимация: кадры идут своим темпом, мимо DISPLAY_UPDATE_MS ----
  if (segAnimActive()) {
    uint8_t masks[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    bool dots[8] = {false, false, false, false, false, false, false, false};
    if (segAnimRender(masks, dots, now)) {
      writeFrame(masks, dots);
    }
    return;  // до следующего кадра анимации делать нечего
  }

  if (now - s_lastUpdateMs < DISPLAY_UPDATE_MS) {
    return;
  }
  s_lastUpdateMs = now;

  // мигание настраиваемых разрядов
  if (s_blinkOn && now - s_lastBlinkMs >= DISPLAY_BLINK_ON_MS) {
    s_blinkOn = false;
    s_lastBlinkMs = now;
  } else if (!s_blinkOn && now - s_lastBlinkMs >= DISPLAY_BLINK_OFF_MS) {
    s_blinkOn = true;
    s_lastBlinkMs = now;
  }

  // ротация TEMP → HUMID → PRESSURE
  if (s_secRotate && now - s_lastRotateMs >= DISPLAY_ROTATE_MS) {
    s_lastRotateMs = now;
    s_rotateIdx = (s_rotateIdx + 1) % 3;
  }

  uint8_t masks[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  bool dots[8] = {false, false, false, false, false, false, false, false};
  renderPrimary(masks, dots, s_blinkOn);
  renderSecondary(masks, dots);

  // триггеры анимаций — до записи кадра, пока «было» ещё на экране
  maybeStartPrimaryAnim(masks, dots, now);
  maybeStartSecondaryAnim(masks, dots, now);

  if (segAnimActive()) {
    uint8_t animMasks[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    bool animDots[8] = {false, false, false, false, false, false, false, false};
    if (segAnimRender(animMasks, animDots, now)) {
      writeFrame(animMasks, animDots);  // первый кадр анимации — немедленно
      return;
    }
  }

  writeFrame(masks, dots);
}

void displaySetSecondaryError(SecondaryId id, bool on) {
  if (id == SecondaryId::COUNT) {
    return;
  }
  s_secError[(uint8_t)id] = on;
}

void displaySetSecondary(SecondaryId id, int16_t value) {
  if (id == SecondaryId::COUNT) {
    return;
  }
  s_secValue[(uint8_t)id] = value;
  s_secValid[(uint8_t)id] = true;
}

void displaySetSecondaryActive(SecondaryId id) {
  if (id == SecondaryId::COUNT) {
    return;
  }
  if (id == SecondaryId::TEMP || id == SecondaryId::HUMID || id == SecondaryId::PRESSURE) {
    s_secRotate = true;
  } else {
    s_secRotate = false;
    s_secActive = id;
  }
  s_lastRotateMs = millis();
}

void displaySetSecondaryText(const char symbols[4]) {
  for (uint8_t i = 0; i < 4; i++) {
    s_secTextMasks[i] = glyphForChar(symbols[i]);
  }
  s_secRotate = false;
  s_secActive = SecondaryId::TEXT;
  s_lastRotateMs = millis();
}

void displaySetSecondaryEnabled(bool on) {
  s_secEnabled = on;
}

void displaySetPrimaryOverride(const char symbols[4]) {
  for (uint8_t i = 0; i < 4; i++) {
    s_overrideMasks[i] = glyphForChar(symbols[i]);
  }
  s_primaryOverride = true;
}

void displayClearPrimaryOverride() {
  s_primaryOverride = false;
  s_primaryDpMask = 0;
}

void displaySetPrimaryDp(uint8_t mask) {
  s_primaryDpMask = mask;
}

void displaySetAlarmIndicator(bool on) {
  s_alarmIndicator = on;
}

void displaySetBlink(DisplayBlink mode) {
  s_blink = mode;
  s_blinkOn = true;
  s_lastBlinkMs = millis();
}

void displaySetNightDim(bool on) {
  s_nightDim = on;
}

uint8_t displayGetBrightness() {
  return s_curBright;
}

SecondaryId displayGetSecondaryActive() {
  return s_secRotate ? ROTATE_ORDER[s_rotateIdx] : s_secActive;
}

void displaySetPrimaryAnim(uint8_t code) {
  s_primAnim = segAnimFromConfig(code);
}

void displaySetSecondaryAnim(uint8_t code) {
  s_secAnim = segAnimFromConfig(code);
}
