#pragma once
#include <stdint.h>

namespace datv {
// This lease supervises the switching loop, not the length of a transmission.
// Only continuous qualified input can extend the idle deadline.
struct TxGuard {
  static constexpr uint32_t heartbeatMs = 500;
  static constexpr uint32_t maxPollGapMs = 100;
  bool armed = false, requested = false, fault = false;
  uint32_t beat = 0, remaining = 0;

  static bool staleInputs(uint32_t now, uint32_t lastPoll) {
    return now - lastPoll >= maxPollGapMs;
  }
  void stop(bool failed = false) {
    armed = requested = false;
    // Pause and repeated release requests must not erase a supervision fault.
    fault = fault || failed;
    remaining = 0;
  }
  void arm(uint32_t now) {
    stop();
    fault = false;
    beat = now;
    armed = true;
  }
  void check(uint32_t now) {
    if (!armed) return;
    if (now - beat >= heartbeatMs) stop(true);
    else if (remaining && now - beat >= remaining) stop();
  }
  void renew(uint32_t now, bool demand, uint32_t idleLeft) {
    check(now); // A delayed loop must not revive an expired lease.
    if (!armed) return;
    if (requested && !demand) { stop(); return; }
    // Repeated samples of the same idle period cannot move its deadline out.
    // Zero while demanding means a qualified receiver has returned.
    if (idleLeft && remaining && idleLeft > remaining - (now - beat))
      idleLeft = remaining - (now - beat);
    beat = now;
    requested = demand;
    remaining = idleLeft;
  }
};
}  // namespace datv
