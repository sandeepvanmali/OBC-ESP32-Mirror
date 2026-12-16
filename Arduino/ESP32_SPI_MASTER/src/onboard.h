#pragma once
#include "activity.h"

#if OBC_ONBOARD_LED
namespace onboard {
// Producer calls. GPIO access is confined to the board adapter.
void ready();
void fault();
#if OBC_ONBOARD_ADDRESS
bool announce(uint8_t id);
#endif
// Single consumer, called by the ESP timer task. True means illuminated.
bool sample(uint32_t now);
} // namespace onboard
#endif
