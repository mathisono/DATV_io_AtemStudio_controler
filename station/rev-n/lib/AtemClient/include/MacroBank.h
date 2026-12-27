#pragma once
#include "Upstream.h"

namespace atem {
// Bit zero is KEY 1 here (not the M/E transition mask). A timed key is
// removed only if it was initially off and this run actually took it.
struct Pad {
  char name[33] = {};
  uint8_t show=0, hide=0, pulse=0, seconds=0, slot=0, trigger=0;
  unsigned keys() const { return show | hide | pulse; }
  bool valid() const {
    if (slot > 100 || trigger > 8 || keys() > 15 || (show & hide) ||
        (show & pulse) || (hide & pulse)) return false;
    if (slot) return name[0] && !keys() && !seconds && !trigger;
    if (!keys()) return !name[0] && !seconds && !trigger;
    return name[0] && (pulse ? seconds >= 1 && seconds <= 60 : !seconds);
  }
};
// Both native entry points pass this same gate. Stop may be requested
// during automation to halt a macro started from an external panel.
inline bool nativeAllowed(int value, bool manualReleased, bool pending, bool overlayActive) {
  return !overlayActive && (value == 0 || (manualReleased && !pending));
}
struct Bank {
  Pad pads[8]{};
  uint32_t revision=1;
  bool valid() const {
    unsigned used=0;
    for (const auto& p : pads) {
      if (!p.valid()) return false;
      if (p.trigger && (used & (1u << p.trigger))) return false;
      used |= 1u << p.trigger;
    }
    return revision != 0;
  }
};

class Overlay {
 public:
  explicit Overlay(Upstream& keys): keys_(keys) {}
  bool busy() const { return active_ != 0; }
  uint8_t active() const { return active_; }
  uint32_t token() const { return token_; }
  const char* detail() const { return detail_; }
  uint32_t remaining(uint32_t now) const {
    return phase_ == Hold && now - since_ < hold_ ? hold_ - (now - since_) : 0;
  }
  bool start(const Pad& pad, unsigned button, uint32_t now);
  void tick(uint32_t now, bool canEdit, bool nativeActive);
  bool stop(uint32_t token);
 private:
  enum Phase { Idle, Taking, Hold, Removing };
  Phase phase_=Idle;
  Upstream& keys_;
  uint8_t active_=0, touched_=0, wanted_=0, owned_=0;
  uint32_t since_=0, generation_=0, token_=0, hold_=0;
  const char* detail_="Ready";
  bool stopping_=false;
  void finish(const char* message) { active_=0; phase_=Idle; detail_=message; }
  bool snapshot(uint8_t mask, uint8_t& on) const;
};

// Only rising edges can trigger a run. Seed high levels on arm/reconnect
// without replaying a receiver or timer event that happened while offline.
struct Triggers {
  uint16_t last=0;
  bool primed=false;
  uint32_t generation=0;
  uint16_t sample(bool enabled, uint32_t gen, uint16_t bits) {
    uint16_t rising = enabled && primed && gen == generation ? bits & ~last : 0;
    primed=enabled;
    generation=gen;
    last=bits;
    return rising;
  }
};
}  // namespace atem
