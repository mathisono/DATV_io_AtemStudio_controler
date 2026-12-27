#pragma once
#include "AtemProtocol.h"

namespace atem {
// Cooperative M/E 1 overlay transactions. Does not own the routing coordinator,
// output guard, Program, Preview, or either downstream key.
class Upstream {
 public:
  explicit Upstream(Session& s) : link_(s) {}
  enum class Op { Cut, Fill, Fade };
  enum class Phase { Idle, Confirm, Prepare, Moving, Restore };
  bool live(uint32_t now) const {
    return link_.connected() && now - link_.state().lastRxMs < 1000u;
  }
  // Cross-check an independent GVG read before accepting a Hybrid edit.
  // It detects disagreement, but equal buses cannot prove device identity.
  bool sameBuses(const AtemState& main) const {
    const auto& network = link_.state();
    return main.programValid && network.programValid && main.program == network.program &&
           main.previewValid && network.previewValid && main.preview == network.preview;
  }
  bool busy() const { return phase_ != Phase::Idle; }
  bool ready(uint32_t now) const {
    return live(now) && !busy() && !link_.pendingCommands() && !link_.state().inTransition;
  }
  uint32_t generation() const { return link_.state().connectionGeneration; }
  int32_t air(unsigned key) const { return read("uskAir", key); }
  int32_t fill(unsigned key) const { return read("uskFill", key); }
  const char* error() const { return error_; }
  unsigned target() const { return busy() ? key_ : 0; }
  const char* phase() const;
  bool canFade() const;
  size_t routingPending() const { return link_.routingPending(); }
  bool overlay(uint8_t mask, uint8_t on, uint32_t now);
  bool idleWire() const { return !link_.pendingCommands(); }
  Result start(Op op, unsigned key, int32_t value, int32_t expected, unsigned frames,
               uint32_t generation, uint32_t now, bool routingFree);
  void tick(uint32_t now, bool routingFree);
 private:
  Session& link_;
  Phase phase_ = Phase::Idle;
  Op op_ = Op::Cut;
  uint32_t started_ = 0, generation_ = 0;
  unsigned key_ = 0;
  int32_t wanted_ = 0, previous_ = 0;
  struct Mix { int32_t style, layers, frames; } saved_{}, solo_{};
  const char* error_ = "";
  int32_t read(const char* field, unsigned key = 1) const {
    return link_.production().value(field, key);
  }
  Mix current() const { return {read("style"), read("layers"), read("mixRate")}; }
  bool matches(const Mix& m) const;
  bool prepare(const Mix& m, uint32_t now);
  void finish(const char* reason = "") { phase_ = Phase::Idle; error_ = reason; }
  void restore(uint32_t now, const char* reason);
};
}  // namespace atem
