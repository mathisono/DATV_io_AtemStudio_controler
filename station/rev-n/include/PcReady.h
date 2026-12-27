#pragma once
#include <stdint.h>
namespace datv {
// Called in the same loop as GPIO sampling. Time differences handle millis() rollover.
struct PcReady {
  static constexpr uint32_t ttl=3000;
  uint32_t last=0;
  bool held=false;
  void clear() { held=false; }
  bool active(uint32_t now, bool running, bool session) {
    if (!running || !session || uint32_t(now-last)>=ttl) clear();
    return held;
  }
  bool pulse(uint32_t now, bool running, bool session) {
    if (!running || !session) { clear(); return false; }
    last=now;
    return held=true;
  }
};
}
