#include "utils/edit_dots/edit_dots.h"

#include "config.h"

#include "drivers/max72xx/max72xx.h"
#include "drivers/second_dots/second_dots.h"

void editDotsApply(EditDotsMode mode) {
  switch (mode) {
  case EditDotsMode::TIME:
    secondDotsForceOn();
    displaySetPrimaryDp(EDIT_DOTS_NONE_DP_MASK);
    break;
  case EditDotsMode::DATE:
    secondDotsForceOff();
    displaySetPrimaryDp(EDIT_DOTS_DATE_DP_MASK);
    break;
  case EditDotsMode::YEAR:
    secondDotsForceOff();
    displaySetPrimaryDp(EDIT_DOTS_NONE_DP_MASK);
    break;
  }
}
