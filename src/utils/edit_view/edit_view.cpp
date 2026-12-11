#include "./edit_view.h"

#include "config.h"

#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"

// Мигание и точки под редактируемое поле: часы и день — первые два
// разряда, минуты и месяц — последние два, год — все четыре; точки
// ЧЧ:ММ — средние горят постоянно, ДД.ММ — DP после ДД, ГГГГ — погашены.
void editViewApply(EditField field) {
  switch (field) {
  case EditField::HOURS:
    displaySetBlink(DisplayBlink::HOURS);
    secondDotsForceOn();
    displaySetPrimaryDp(EDIT_VIEW_NONE_DP_MASK);
    break;
  case EditField::MINUTES:
    displaySetBlink(DisplayBlink::MINUTES);
    secondDotsForceOn();
    displaySetPrimaryDp(EDIT_VIEW_NONE_DP_MASK);
    break;
  case EditField::DAY:
    displaySetBlink(DisplayBlink::HOURS);
    secondDotsForceOff();
    displaySetPrimaryDp(EDIT_VIEW_DATE_DP_MASK);
    break;
  case EditField::MONTH:
    displaySetBlink(DisplayBlink::MINUTES);
    secondDotsForceOff();
    displaySetPrimaryDp(EDIT_VIEW_DATE_DP_MASK);
    break;
  case EditField::YEAR:
    displaySetBlink(DisplayBlink::ALL);
    secondDotsForceOff();
    displaySetPrimaryDp(EDIT_VIEW_NONE_DP_MASK);
    break;
  }
}
