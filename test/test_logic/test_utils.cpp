#include "test_support.h"

// Unity assertion macros expand to do-while statements by design.
// NOLINTBEGIN(cppcoreguidelines-avoid-do-while)
static constexpr BuzzerNote TEST_NOTES[] = {{440, 100}, {0, 50}, {880, 250}};
static_assert(buzzerNotesTotalMs(TEST_NOTES) == 400, "melody duration must include rests");

void testCrc16ModbusMatchesStandardCheckValue() {
  const uint8_t data[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  TEST_ASSERT_EQUAL_HEX16(0x4B37, crc16Modbus(data, sizeof(data)));
}

void testCrc16ModbusReturnsInitialValueForEmptyInput() {
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, crc16Modbus(nullptr, 0));
}

void testCycleValueIncrementsDecrementsAndPreservesValue() {
  TEST_ASSERT_EQUAL_INT16(4, cycleValue(3, 0, 10, 1));
  TEST_ASSERT_EQUAL_INT16(2, cycleValue(3, 0, 10, -1));
  TEST_ASSERT_EQUAL_INT16(3, cycleValue(3, 0, 10, 0));
}

void testCycleValueWrapsBothRangeBoundaries() {
  TEST_ASSERT_EQUAL_INT16(0, cycleValue(10, 0, 10, 1));
  TEST_ASSERT_EQUAL_INT16(10, cycleValue(0, 0, 10, -1));
}

void testBuzzerNotesTotalMsCanSumTheWholeOrPrefix() {
  TEST_ASSERT_EQUAL_UINT32(400, buzzerNotesTotalMs(TEST_NOTES));
  TEST_ASSERT_EQUAL_UINT32(150, buzzerNotesTotalMs(TEST_NOTES, 2));
  TEST_ASSERT_EQUAL_UINT32(0, buzzerNotesTotalMs(TEST_NOTES, 0));
}

void testSegAnimFromConfigMapsAllEffectsAndRejectsInvalidCode() {
  for (uint8_t code = 0; code <= static_cast<uint8_t>(SegAnim::SLIDE_DOWN); ++code) {
    TEST_ASSERT_EQUAL_UINT8(code, static_cast<uint8_t>(segAnimFromConfig(code)));
  }
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SegAnim::NONE), static_cast<uint8_t>(segAnimFromConfig(255)));
}

void testSegAnimInitAndRenderWhenInactive() {
  uint8_t masks[8] = {};
  bool dots[8] = {};
  segAnimInit();

  TEST_ASSERT_FALSE(segAnimActive());
  TEST_ASSERT_FALSE(segAnimRender(masks, dots, 0));
}

void testSegAnimStartRejectsUnchangedMasksEvenWhenDotsDiffer() {
  const uint8_t digits[4] = {0, 1, 2, 3};
  const uint8_t masks[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  const bool currentDots[8] = {};
  const bool targetDots[8] = {true};

  TEST_ASSERT_FALSE(segAnimStart(SegAnim::ROLL_UP, digits, masks, masks, targetDots, 20));
  TEST_ASSERT_FALSE(segAnimActive());
  TEST_ASSERT_FALSE(segAnimStart(SegAnim::ROLL_UP, digits, masks, masks, currentDots, 20));
}

void testSegAnimRenderBuildsInitialAndFinalFrames() {
  const uint8_t digits[4] = {0, 1, 2, 3};
  const uint8_t current[8] = {};
  const uint8_t target[8] = {0xFF, 0xFF, 0xFF, 0xFF, 0x45, 0x46, 0x47, 0x48};
  const bool targetDots[8] = {true, false, true, false, true, false, true, false};
  uint8_t masks[8] = {};
  bool dots[8] = {};
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::NONE, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimActive());

  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(target, masks, 8);
  TEST_ASSERT_EQUAL_INT8_ARRAY(targetDots, dots, 8);
  TEST_ASSERT_TRUE(segAnimActive());
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100 + DISPLAY_ANIM_MS));
  TEST_ASSERT_FALSE(segAnimActive());
  TEST_ASSERT_FALSE(segAnimRender(masks, dots, 101));
}

void testSegAnimFrameRateGateLeavesOutputUntouched() {
  const uint8_t digits[4] = {0, 1, 2, 3};
  const uint8_t current[8] = {};
  const uint8_t target[8] = {0xFF, 0xFF, 0xFF, 0xFF, 4, 5, 6, 7};
  const bool targetDots[8] = {};
  uint8_t masks[8] = {9, 9, 9, 9, 9, 9, 9, 9};
  bool dots[8] = {true, true, true, true, true, true, true, true};
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::ROLL_UP, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));

  TEST_ASSERT_FALSE(segAnimRender(masks, dots, 100 + DISPLAY_ANIM_FRAME_MS - 1));
  TEST_ASSERT_EQUAL_UINT8(0, masks[0]);
  TEST_ASSERT_FALSE(dots[0]);
}

void testSegAnimRenderRollAndSlideEffectsAtPhaseBoundaries() {
  const uint8_t digits[4] = {0, 1, 2, 3};
  const uint8_t current[8] = {};
  const uint8_t target[8] = {0xFF, 0xFF, 0xFF, 0xFF, 4, 5, 6, 7};
  const bool targetDots[8] = {};
  uint8_t masks[8] = {};
  bool dots[8] = {};

  TEST_ASSERT_TRUE(segAnimStart(SegAnim::ROLL_UP, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_EQUAL_HEX8(0, masks[0]);
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100 + 99));
  TEST_ASSERT_EQUAL_HEX8(0x1D, masks[0]);

  segAnimInit();
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::ROLL_DOWN, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 199));
  TEST_ASSERT_EQUAL_HEX8(0x63, masks[0]);

  segAnimInit();
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::SLIDE_UP, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 199));
  TEST_ASSERT_EQUAL_HEX8(0, masks[0]);

  segAnimInit();
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::SLIDE_DOWN, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 199));
  TEST_ASSERT_EQUAL_HEX8(0, masks[0]);
}

void testSegAnimRenderBlinkTwistAndUnchangedDigits() {
  const uint8_t digits[4] = {0, 1, 2, 3};
  const uint8_t current[8] = {0x81, 0, 0, 0, 0, 0, 0, 0};
  const uint8_t target[8] = {0xFF, 0xFF, 0xFF, 0xFF, 0x45, 0x46, 0x47, 0x48};
  const bool targetDots[8] = {};
  uint8_t masks[8] = {};
  bool dots[8] = {};

  TEST_ASSERT_TRUE(segAnimStart(SegAnim::BLINK, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_EQUAL_HEX8(0x81, masks[0]);
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 175));
  TEST_ASSERT_EQUAL_HEX8(0xFF, masks[0]);

  segAnimInit();
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::TWIST_FILL, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 250));
  TEST_ASSERT_EQUAL_HEX8(0x61, masks[0]);
  TEST_ASSERT_EQUAL_HEX8(0x45, masks[4]);

  segAnimInit();
  TEST_ASSERT_TRUE(segAnimStart(SegAnim::TWIST_CLEAR, digits, current, target, targetDots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 100));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, 250));
  TEST_ASSERT_EQUAL_HEX8(0x81 & static_cast<uint8_t>(~0x79), masks[0]);
  TEST_ASSERT_EQUAL_HEX8(0x45, masks[4]);
}

void testSegAnimHandlesTimerWrapAndCompletionBoundary() {
  const uint8_t digits[4] = {0, 1, 2, 3};
  const uint8_t current[8] = {};
  const uint8_t target[8] = {0xFF, 0xFF, 0xFF, 0xFF, 4, 5, 6, 7};
  const bool targetDots[8] = {};
  uint8_t masks[8] = {};
  bool dots[8] = {};
  const uint32_t start = UINT32_MAX - 10U;

  TEST_ASSERT_TRUE(segAnimStart(SegAnim::ROLL_UP, digits, current, target, targetDots, start));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, start));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, start + DISPLAY_ANIM_MS - 1U));
  TEST_ASSERT_TRUE(segAnimRender(masks, dots, start + DISPLAY_ANIM_MS));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(target, masks, 8);
  TEST_ASSERT_FALSE(segAnimActive());
}
// NOLINTEND(cppcoreguidelines-avoid-do-while)
