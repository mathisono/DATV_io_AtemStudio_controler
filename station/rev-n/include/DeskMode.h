#pragma once
#include <stdint.h>
namespace datv {
// Capture the first stable position without changing automatic startup.
// Only subsequent stable changes issue commands. A web override persists
// while the switch stays put, also across millis() rollover.
struct ModeSwitch {
  bool raw=false, ready=false, closed=false, initialized=false;
  uint32_t edge=0;
  bool changed(uint32_t now, bool contact) {
    if (!initialized || raw!=contact) { initialized=true; raw=contact; edge=now; return false; }
    if (uint32_t(now-edge)<50) return false;
    if (!ready) { closed=raw; ready=true; return false; }
    if (closed==raw) return false;
    closed=raw;
    return true;
  }
};
struct DeskMode {
  bool pending=false;
  uint32_t revision=0;
  const char *origin="Boot";
  void change(const char *who,bool wait=false) {origin=who; pending=wait; ++revision;}
  void boot(bool configured) { change("Boot",configured); }
  bool requested(bool automatic) const { return automatic || pending; }
};
}
