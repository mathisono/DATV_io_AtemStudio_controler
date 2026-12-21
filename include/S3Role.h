#pragma once

#include <stdint.h>

namespace datv {
// Only an explicit, steady IN7=HIGH, IN8=LOW at boot enables the network.
// An open selector, both optos in the same state, or bounce defaults to USB.
template <typename ReadHigh, typename WaitMs>
bool selectStandalone(uint8_t guard, uint8_t select, ReadHigh high, WaitMs wait) {
  wait(100);  // Allow the field inputs to settle after power-up.
  for (uint8_t i = 0; i < 20; ++i) {
    if (!high(guard) || high(select)) return false;
    wait(5);
  }
  return true;
}
}  // namespace datv
