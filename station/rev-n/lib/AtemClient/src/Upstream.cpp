#include "Upstream.h"

namespace atem {
// Closed command set. A controller overlay can only set absolute on-air
// states. It never borrows Next Transition or runs a recorded ATEM slot.
bool Upstream::overlay(uint8_t mask, uint8_t on, uint32_t now) {
  if (!mask || mask > 15 || (on & ~mask) || !ready(now)) return false;
  Command blocks[4]{};
  size_t count = 0;
  for (uint8_t i = 0; i < 4; ++i) {
    const uint8_t bit = 1u << i;
    if (!(mask & bit)) continue;
    if (air(i+1) != 0 && air(i+1) != 1) return false;
    blocks[count++] = {"CKOn", {0, i, uint8_t((on & bit) != 0), 0}};
  }
  if (!link_.commands(blocks, count, now)) return false;
  link_.pending_[link_.pendingCount_-1].overlay = true;
  return true;
}

const char* Upstream::phase() const {
  switch (phase_) {
    case Phase::Confirm: return "Checking feedback";
    case Phase::Prepare: return "Checking key selection";
    case Phase::Moving: return "Fading";
    case Phase::Restore: return "Restoring transition";
    default: return "Idle";
  }
}

bool Upstream::matches(const Mix& m) const {
  const auto v = current();
  const auto& s = link_.state();
  return v.style == m.style && v.layers == m.layers && v.frames == m.frames &&
         s.currentStyle == m.style && s.currentLayers == m.layers;
}

bool Upstream::canFade() const {
  const auto& s = link_.state();
  const Mix m = current();
  if (!s.transitionValid || s.inTransition || !s.fadeToBlackValid || s.fadeToBlack ||
      s.fadeToBlackTransitioning || read("rehearse") != 0 || read("position") != 0 ||
      m.frames < 1 || m.frames > 250 || m.style < 0 || m.style > 4 ||
      m.layers < 1 || m.layers > 31 || !matches(m)) return false;
  for (const auto& d : s.dsk)
    if (!d.valid || !d.tieValid || d.tied || d.transitioning) return false;
  return true;
}

bool Upstream::prepare(const Mix& m, uint32_t now) {
  const Command setup[] = {
    {"CTTp", {3, 0, uint8_t(m.style), uint8_t(m.layers)}},
    {"CTMx", {0, uint8_t(m.frames), 0, 0}}
  };
  return link_.commands(setup, 2, now);
}

Result Upstream::start(Op op, unsigned key, int32_t value, int32_t expected, unsigned frames,
                       uint32_t generation, uint32_t now, bool routingFree) {
  if (key < 1 || key > 4 || (op != Op::Fill && value != 0 && value != 1) ||
      (op == Op::Fade && (frames < 1 || frames > 12))) return Result::Invalid;
  if (!ready(now) || generation != this->generation() ||
      (air(key) != 0 && air(key) != 1)) return Result::Unavailable;
  const auto observed = op == Op::Fill ? fill(key) : air(key);
  if (observed == Production::unknown || observed != expected || value == observed) return Result::Unavailable;
  if (op == Op::Fade) {
    if (!routingFree || !canFade()) return Result::Unavailable;
    saved_ = current();
    solo_ = {0, int32_t(1u << key), int32_t(frames)}; // MIX. Bit zero (background) is always clear.
    if (!prepare(solo_, now)) return Result::Unavailable;
    phase_ = Phase::Prepare;
  } else {
    const auto result = link_.adjust(op == Op::Fill ? "uskFill" : "uskAir", key, value, now);
    if (result != Result::Accepted) return result;
    phase_ = Phase::Confirm;
  }
  error_ = "";
  op_ = op; key_ = key; wanted_ = value; previous_ = observed;
  started_ = now; generation_ = generation;
  return Result::Accepted;
}

void Upstream::restore(uint32_t now, const char* reason) {
  // Never overwrite a different operator's layer selection or rate.
  if (matches(saved_)) return finish(reason);
  if (!matches(solo_) || !prepare(saved_, now))
    return finish("Check Next Transition and MIX rate on the ATEM.");
  phase_ = Phase::Restore;
  error_ = reason;
  started_ = now;
}

void Upstream::tick(uint32_t now, bool routingFree) {
  if (!busy()) return;
  if (!live(now) || generation_ != generation())
    return finish("Key link interrupted. Check tally and Next Transition.");
  const auto elapsed = now - started_;
  if (link_.pendingCommands()) {
    if (elapsed >= 1500) finish("Key command unconfirmed. Check ATEM.");
    return;
  }
  if (phase_ == Phase::Confirm) {
    if ((op_ == Op::Fill ? fill(key_) : air(key_)) == wanted_) return finish();
    if (elapsed >= 1500) finish("No matching key readback. Check ATEM.");
    return;
  }
  if (phase_ == Phase::Restore) {
    if (matches(saved_)) return finish(error_);
    if (elapsed >= 1500) finish("Restore unconfirmed. Check Next Transition.");
    return;
  }
  if (phase_ == Phase::Prepare) {
    if (link_.state().inTransition) return finish("External transition detected. Check ATEM.");
    if (!matches(solo_)) {
      if (elapsed >= 900) finish("Key selection unconfirmed. Check Next Transition.");
      return;
    }
    if (elapsed >= 900 || !routingFree || !canFade() || air(key_) != previous_)
      return restore(now, "Fade cancelled. Check routing and key feedback.");
    // Reassert the verified solo mask in the same ordered datagram as AUTO.
    // No background bit, Program, Preview, tie or DSK writes. Never repeat
    // a toggle at the application layer, including after a lost session.
    const Command fade[] = {{"CTTp", {3, 0, 0, uint8_t(solo_.layers)}}, {"DAut", {0,0,0,0}}};
    if (!link_.commands(fade, 2, now)) return finish("Fade send failed. Check ATEM.");
    phase_ = Phase::Moving;
    started_ = now;
    return;
  }
  if (elapsed >= 2500) {
    if (!link_.state().inTransition && matches(solo_))
      return restore(now, "Fade unconfirmed. Check key tally.");
    return finish("Fade unconfirmed. Check ATEM and Next Transition.");
  }
  if (!link_.state().inTransition && read("position") == 0 && air(key_) == wanted_)
    restore(now, "");
}
}  // namespace atem
